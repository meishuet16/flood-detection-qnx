#include "ringbuf.h"

#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <time.h>

#define RB_WAIT_NS UINT64_C(100000000)

static sensor_rec_t records[RB_CAPACITY];
static unsigned head;
static unsigned count;
static uint32_t overwrite_count;
static uint64_t event_generation;
static pthread_mutex_t rb_mutex;
static pthread_cond_t rb_changed;
static pthread_once_t rb_once = PTHREAD_ONCE_INIT;
static int rb_init_error;

static void initialize_ringbuf(void)
{
    pthread_condattr_t attributes;
    int error;

    error = pthread_mutex_init(&rb_mutex, NULL);
    if (error != 0) {
        rb_init_error = error;
        return;
    }
    error = pthread_condattr_init(&attributes);
    if (error != 0) {
        (void)pthread_mutex_destroy(&rb_mutex);
        rb_init_error = error;
        return;
    }
    error = pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC);
    if (error == 0) {
        error = pthread_cond_init(&rb_changed, &attributes);
    }
    (void)pthread_condattr_destroy(&attributes);
    if (error != 0) {
        (void)pthread_mutex_destroy(&rb_mutex);
        rb_init_error = error;
        return;
    }
    memset(records, 0, sizeof(records));
    head = 0u;
    count = 0u;
    overwrite_count = 0u;
    event_generation = 0u;
    rb_init_error = 0;
}

int rb_init(void)
{
    int error = pthread_once(&rb_once, initialize_ringbuf);

    if (error != 0) {
        return -error;
    }
    return rb_init_error == 0 ? 0 : -rb_init_error;
}

void rb_push(const sensor_rec_t *rec)
{
    unsigned tail;
    int error;

    if (rec == NULL || rb_init() != 0) {
        return;
    }
    error = pthread_mutex_lock(&rb_mutex);
    if (error != 0) {
        return;
    }

    if (count == RB_CAPACITY) {
        head = (head + 1u) % RB_CAPACITY;
        tail = (head + count - 1u) % RB_CAPACITY;
        ++overwrite_count;
    } else {
        tail = (head + count) % RB_CAPACITY;
        ++count;
    }
    records[tail] = *rec;
    (void)pthread_cond_signal(&rb_changed);
    (void)pthread_mutex_unlock(&rb_mutex);
}

int rb_latest(sensor_rec_t *out)
{
    unsigned newest;
    int error;

    if (out == NULL || rb_init() != 0) {
        return -1;
    }
    error = pthread_mutex_lock(&rb_mutex);
    if (error != 0) {
        return -1;
    }
    if (count == 0u) {
        (void)pthread_mutex_unlock(&rb_mutex);
        return -1;
    }
    newest = (head + count - 1u) % RB_CAPACITY;
    *out = records[newest];
    error = pthread_mutex_unlock(&rb_mutex);
    return error == 0 ? 0 : -1;
}

uint32_t rb_overwrites(void)
{
    uint32_t result;

    if (rb_init() != 0 || pthread_mutex_lock(&rb_mutex) != 0) {
        return 0u;
    }
    result = overwrite_count;
    (void)pthread_mutex_unlock(&rb_mutex);
    return result;
}

static int next_deadline(struct timespec *deadline)
{
    if (clock_gettime(CLOCK_MONOTONIC, deadline) != 0) {
        return errno;
    }
    deadline->tv_nsec += (long)RB_WAIT_NS;
    if (deadline->tv_nsec >= 1000000000L) {
        deadline->tv_nsec -= 1000000000L;
        ++deadline->tv_sec;
    }
    return 0;
}

static int find_next(uint32_t last_seq, unsigned *index, uint32_t *gap)
{
    unsigned offset;

    for (offset = 0; offset < count; ++offset) {
        unsigned candidate = (head + offset) % RB_CAPACITY;
        uint32_t candidate_seq = records[candidate].seq;
        if (candidate_seq > last_seq) {
            *index = candidate;
            if (gap != NULL) {
                *gap = candidate_seq > last_seq + 1u
                           ? candidate_seq - last_seq - 1u
                           : 0u;
            }
            return 1;
        }
    }
    return 0;
}

int rb_wait_next(sensor_rec_t *out, uint32_t *last_seq,
                 const _Atomic int *stop, uint32_t *skipped)
{
    struct timespec deadline;
    int error;

    if (out == NULL || last_seq == NULL || rb_init() != 0) {
        return -1;
    }
    error = next_deadline(&deadline);
    if (error != 0) {
        errno = error;
        return -1;
    }
    error = pthread_mutex_lock(&rb_mutex);
    if (error != 0) {
        errno = error;
        return -1;
    }

    for (;;) {
        unsigned next_index;
        uint32_t gap = 0u;

        if (stop != NULL && atomic_load_explicit(stop, memory_order_acquire)) {
            (void)pthread_mutex_unlock(&rb_mutex);
            return 1;
        }
        if (find_next(*last_seq, &next_index, &gap)) {
            *out = records[next_index];
            *last_seq = out->seq;
            if (skipped != NULL) {
                *skipped = gap;
            }
            error = pthread_mutex_unlock(&rb_mutex);
            return error == 0 ? 0 : -1;
        }
        error = pthread_cond_timedwait(&rb_changed, &rb_mutex, &deadline);
        if (error == ETIMEDOUT) {
            (void)pthread_mutex_unlock(&rb_mutex);
            return 1;
        }
        if (error != 0) {
            (void)pthread_mutex_unlock(&rb_mutex);
            errno = error;
            return -1;
        }
    }
}

int rb_signal_event(void)
{
    int error;

    if (rb_init() != 0) {
        errno = EIO;
        return -1;
    }
    error = pthread_mutex_lock(&rb_mutex);
    if (error != 0) {
        errno = error;
        return -1;
    }
    ++event_generation;
    error = pthread_cond_broadcast(&rb_changed);
    if (error != 0) {
        (void)pthread_mutex_unlock(&rb_mutex);
        errno = error;
        return -1;
    }
    error = pthread_mutex_unlock(&rb_mutex);
    if (error != 0) {
        errno = error;
        return -1;
    }
    return 0;
}

int rb_wait_event(uint64_t *generation, const _Atomic int *stop)
{
    struct timespec deadline;
    int error;

    if (generation == NULL || rb_init() != 0) {
        errno = EINVAL;
        return -1;
    }
    error = next_deadline(&deadline);
    if (error != 0) {
        errno = error;
        return -1;
    }
    error = pthread_mutex_lock(&rb_mutex);
    if (error != 0) {
        errno = error;
        return -1;
    }
    while (*generation == event_generation &&
           !(stop != NULL && atomic_load_explicit(stop, memory_order_acquire))) {
        error = pthread_cond_timedwait(&rb_changed, &rb_mutex, &deadline);
        if (error == ETIMEDOUT) {
            (void)pthread_mutex_unlock(&rb_mutex);
            return 1;
        }
        if (error != 0) {
            (void)pthread_mutex_unlock(&rb_mutex);
            errno = error;
            return -1;
        }
    }
    if (stop != NULL && atomic_load_explicit(stop, memory_order_acquire)) {
        (void)pthread_mutex_unlock(&rb_mutex);
        return 1;
    }
    *generation = event_generation;
    error = pthread_mutex_unlock(&rb_mutex);
    if (error != 0) {
        errno = error;
        return -1;
    }
    return 0;
}
