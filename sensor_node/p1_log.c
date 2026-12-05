#include "p1_log.h"

#include "p1_runtime.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/stat.h>
#include <sys/trace.h>
#include <time.h>
#include <unistd.h>

#define P1_LOG_CAPACITY 1024u
#define P1_LOG_NAME_SIZE 24u
#define P1_LOG_NOTE_SIZE 96u
#define P1_LOG_PRIORITY 1
#define P1_LOG_POLL_NS 10000000L

typedef struct {
    uint64_t ts_ns;
    uint32_t seq;
    int64_t value1;
    int64_t value2;
    char thread[P1_LOG_NAME_SIZE];
    char event[P1_LOG_NAME_SIZE];
    char note[P1_LOG_NOTE_SIZE];
} log_record_t;

typedef struct {
    _Atomic size_t sequence;
    log_record_t record;
} log_slot_t;

static log_slot_t slots[P1_LOG_CAPACITY];
static _Atomic size_t enqueue_pos;
static _Atomic size_t dequeue_pos;
static _Atomic uint64_t dropped_count;
static _Atomic int stopping;
static _Atomic int log_ready;
static pthread_t logger_thread;
static int logger_started;
static int log_fd = -1;

static uint64_t monotonic_ns(void)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0u;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
           (uint64_t)now.tv_nsec;
}

static int queue_push(const log_record_t *record)
{
    size_t position = atomic_load_explicit(&enqueue_pos, memory_order_relaxed);

    for (;;) {
        log_slot_t *slot = &slots[position % P1_LOG_CAPACITY];
        size_t sequence = atomic_load_explicit(&slot->sequence,
                                               memory_order_acquire);
        intptr_t difference = (intptr_t)sequence - (intptr_t)position;
        if (difference == 0) {
            if (atomic_compare_exchange_weak_explicit(&enqueue_pos, &position,
                    position + 1u, memory_order_relaxed, memory_order_relaxed)) {
                slot->record = *record;
                atomic_store_explicit(&slot->sequence, position + 1u,
                                      memory_order_release);
                return 0;
            }
        } else if (difference < 0) {
            atomic_fetch_add_explicit(&dropped_count, 1u, memory_order_relaxed);
            return -1;
        } else {
            position = atomic_load_explicit(&enqueue_pos, memory_order_relaxed);
        }
    }
}

static int queue_pop(log_record_t *record)
{
    size_t position = atomic_load_explicit(&dequeue_pos, memory_order_relaxed);

    for (;;) {
        log_slot_t *slot = &slots[position % P1_LOG_CAPACITY];
        size_t sequence = atomic_load_explicit(&slot->sequence,
                                               memory_order_acquire);
        intptr_t difference = (intptr_t)sequence - (intptr_t)(position + 1u);
        if (difference == 0) {
            if (atomic_compare_exchange_weak_explicit(&dequeue_pos, &position,
                    position + 1u, memory_order_relaxed, memory_order_relaxed)) {
                *record = slot->record;
                atomic_store_explicit(&slot->sequence,
                                      position + P1_LOG_CAPACITY,
                                      memory_order_release);
                return 1;
            }
        } else if (difference < 0) {
            return 0;
        } else {
            position = atomic_load_explicit(&dequeue_pos, memory_order_relaxed);
        }
    }
}

static int append_csv_text(char *line, size_t capacity, size_t *used,
                           const char *text, int comma_after)
{
    const char *cursor = text;
    if (*used + 1u >= capacity) return -1;
    line[(*used)++] = '"';
    while (*cursor != '\0') {
        if (*cursor == '"') {
            if (*used + 2u >= capacity) return -1;
            line[(*used)++] = '"';
            line[(*used)++] = '"';
        } else {
            if (*used + 1u >= capacity) return -1;
            line[(*used)++] = *cursor;
        }
        ++cursor;
    }
    if (*used + (comma_after ? 2u : 1u) >= capacity) return -1;
    line[(*used)++] = '"';
    if (comma_after) line[(*used)++] = ',';
    return 0;
}

static int write_record(const log_record_t *record)
{
    char line[256];
    size_t used = 0u;
    size_t offset = 0u;
    int length;

    length = snprintf(line, sizeof(line), "%llu,sensor,",
                      (unsigned long long)record->ts_ns);
    if (length < 0 || (size_t)length >= sizeof(line)) return -1;
    used = (size_t)length;
    if (append_csv_text(line, sizeof(line), &used, record->thread, 1) != 0 ||
        append_csv_text(line, sizeof(line), &used, record->event, 1) != 0) return -1;
    length = snprintf(line + used, sizeof(line) - used, "%u,%lld,%lld,",
                      record->seq, (long long)record->value1,
                      (long long)record->value2);
    if (length < 0 || (size_t)length >= sizeof(line) - used) return -1;
    used += (size_t)length;
    if (append_csv_text(line, sizeof(line), &used, record->note, 0) != 0 ||
        used + 1u >= sizeof(line)) return -1;
    line[used++] = '\n';
    while (offset < used) {
        ssize_t written = write(log_fd, line + offset, used - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return -1;
        offset += (size_t)written;
    }
    return 0;
}

static void *logger_main(void *unused)
{
    struct timespec pause = {0, P1_LOG_POLL_NS};
    (void)unused;

    if (p1_thread_startup("logger", P1_LOG_PRIORITY) != 0) return NULL;
    for (;;) {
        log_record_t record;
        int did_work = 0;
        while (queue_pop(&record)) {
            did_work = 1;
            if (write_record(&record) != 0) p1_runtime_fail(errno == 0 ? EIO : errno);
        }
        if (atomic_load_explicit(&stopping, memory_order_acquire) && !did_work) {
            if (atomic_load_explicit(&dequeue_pos, memory_order_acquire) ==
                atomic_load_explicit(&enqueue_pos, memory_order_acquire)) break;
        }
        if (!did_work) (void)nanosleep(&pause, NULL);
    }
    return NULL;
}

static unsigned trace_event_id(const char *event)
{
    static const char *const names[] = {
        "SAMPLE", "FUSE", "STATE", "ACT_WAKE", "OUTPUT", "LOCK_REQ",
        "LOCK_GOT", "LOCK_REL", "MSG_RX", "MSG_OK", "MSG_REJ",
        "PULSE", "DISCONNECT", "HB_MISS", "DEADLINE_MISS",
        "RACE_DETECTED", "MSG_TIMEOUT", "RECONNECT", "CPB_ORDER"
    };
    unsigned i;

    for (i = 0u; i < sizeof(names) / sizeof(names[0]); ++i) {
        if (strcmp(names[i], event) == 0) return 0x80u + i;
    }
    return 0x1ffu;
}

int p1_log_init(const char *directory)
{
    char path[256];
    pthread_attr_t attributes;
    struct sched_param scheduling;
    unsigned i;
    int path_length;
    int error;

    if (directory == NULL || *directory == '\0') return EINVAL;
    if (mkdir(directory, 0775) == -1 && errno != EEXIST) return errno;
    path_length = snprintf(path, sizeof(path), "%s/sensor.csv", directory);
    if (path_length < 0 || (size_t)path_length >= sizeof(path)) return ENAMETOOLONG;
    log_fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, 0664);
    if (log_fd == -1) return errno;
    {
        static const char header[] =
            "ts_ns,module,thread,event,seq,value1,value2,note\n";
        if (write(log_fd, header, sizeof(header) - 1u) !=
            (ssize_t)(sizeof(header) - 1u)) {
            error = errno == 0 ? EIO : errno;
            (void)close(log_fd);
            log_fd = -1;
            return error;
        }
    }
    for (i = 0u; i < P1_LOG_CAPACITY; ++i) {
        atomic_init(&slots[i].sequence, i);
    }
    atomic_init(&enqueue_pos, 0u);
    atomic_init(&dequeue_pos, 0u);
    atomic_init(&dropped_count, 0u);
    atomic_init(&stopping, 0);
    atomic_store_explicit(&log_ready, 0, memory_order_release);
    error = pthread_attr_init(&attributes);
    if (error != 0) goto fail_fd;
    error = pthread_attr_setinheritsched(&attributes, PTHREAD_EXPLICIT_SCHED);
    if (error == 0) error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    scheduling.sched_priority = P1_LOG_PRIORITY;
    if (error == 0) error = pthread_attr_setschedparam(&attributes, &scheduling);
    if (error == 0) error = pthread_create(&logger_thread, &attributes,
                                            logger_main, NULL);
    (void)pthread_attr_destroy(&attributes);
    if (error != 0) goto fail_fd;
    logger_started = 1;
    atomic_store_explicit(&log_ready, 1, memory_order_release);
    return 0;

fail_fd:
    (void)close(log_fd);
    log_fd = -1;
    return error;
}

void p1_log_emit_at(const char *thread, const char *event, uint64_t ts_ns,
                    uint32_t seq, int64_t value1, int64_t value2,
                    const char *note)
{
    log_record_t record;
    char trace_text[160];
    unsigned event_id;

    if (!atomic_load_explicit(&log_ready, memory_order_acquire) ||
        thread == NULL || event == NULL || ts_ns == 0u) return;
    memset(&record, 0, sizeof(record));
    record.ts_ns = ts_ns;
    record.seq = seq;
    record.value1 = value1;
    record.value2 = value2;
    (void)snprintf(record.thread, sizeof(record.thread), "%s", thread);
    (void)snprintf(record.event, sizeof(record.event), "%s", event);
    if (note != NULL) (void)snprintf(record.note, sizeof(record.note), "%s", note);
    (void)queue_push(&record);

    event_id = trace_event_id(event);
    (void)snprintf(trace_text, sizeof(trace_text),
                   "%s ts_ns=%llu seq=%u value1=%lld value2=%lld note=%s",
                   event, (unsigned long long)ts_ns, seq,
                   (long long)value1, (long long)value2,
                   note == NULL ? "" : note);
    (void)TraceEvent(_NTO_TRACE_INSERTUSRSTREVENT, event_id, trace_text);
}

void p1_log_emit(const char *thread, const char *event, uint32_t seq,
                 int64_t value1, int64_t value2, const char *note)
{
    p1_log_emit_at(thread, event, monotonic_ns(), seq, value1, value2, note);
}

int p1_log_shutdown(void)
{
    int error = 0;
    atomic_store_explicit(&log_ready, 0, memory_order_release);
    if (logger_started) {
        atomic_store_explicit(&stopping, 1, memory_order_release);
        error = pthread_join(logger_thread, NULL);
        logger_started = 0;
    }
    if (log_fd != -1 && fsync(log_fd) == -1 && error == 0) error = errno;
    if (log_fd != -1 && close(log_fd) == -1 && error == 0) error = errno;
    log_fd = -1;
    return error;
}

uint64_t p1_log_dropped(void)
{
    return atomic_load_explicit(&dropped_count, memory_order_relaxed);
}
