#include "p4_telemetry.h"

#include "rt_util.h"
#include "tlog.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <arpa/inet.h>

int p4_queue_push(p4_runtime_t *runtime, const p4_dashboard_row_t *row)
{
    p4_dashboard_row_t queued;
    int dropped = 0;
    if (!runtime || !row) return -EINVAL;
    queued = *row;
    pthread_mutex_lock(&runtime->queue_mutex);
    if (atomic_load(&runtime->stopping)) {
        pthread_mutex_unlock(&runtime->queue_mutex);
        return -ESHUTDOWN;
    }
    if (runtime->queue_count == P4_QUEUE_CAPACITY) {
        runtime->queue_head = (runtime->queue_head + 1u) % P4_QUEUE_CAPACITY;
        --runtime->queue_count;
        ++runtime->queue_drops;
        dropped = 1;
    }
    queued.queue_drops = runtime->queue_drops;
    queued.queue_high_water = runtime->queue_high_water > runtime->queue_count + 1u
                            ? runtime->queue_high_water : runtime->queue_count + 1u;
    if (row->anomaly) {
        runtime->queue_head = (runtime->queue_head + P4_QUEUE_CAPACITY - 1u) % P4_QUEUE_CAPACITY;
        runtime->queue[runtime->queue_head] = queued;
    } else {
        unsigned tail = (runtime->queue_head + runtime->queue_count) % P4_QUEUE_CAPACITY;
        runtime->queue[tail] = queued;
    }
    ++runtime->queue_count;
    if (runtime->queue_count > runtime->queue_high_water)
        runtime->queue_high_water = runtime->queue_count;
    (void)pthread_cond_signal(&runtime->queue_ready);
    pthread_mutex_unlock(&runtime->queue_mutex);
    return dropped;
}

int p4_queue_pop(p4_runtime_t *runtime, p4_dashboard_row_t *row)
{
    if (!runtime || !row) return -EINVAL;
    pthread_mutex_lock(&runtime->queue_mutex);
    while (!runtime->queue_count && !atomic_load(&runtime->stopping))
        (void)pthread_cond_wait(&runtime->queue_ready, &runtime->queue_mutex);
    if (!runtime->queue_count) {
        pthread_mutex_unlock(&runtime->queue_mutex);
        return 1;
    }
    *row = runtime->queue[runtime->queue_head];
    runtime->queue_head = (runtime->queue_head + 1u) % P4_QUEUE_CAPACITY;
    --runtime->queue_count;
    pthread_mutex_unlock(&runtime->queue_mutex);
    return 0;
}

static int encode_json(const p4_dashboard_row_t *row, char *buffer,
                       size_t capacity)
{
    int length;
    char rejection_counts[192];
    int used = snprintf(rejection_counts, sizeof(rejection_counts),
                        "[%" PRIu64, row->rejected_by_code[0]);
    if (used < 0 || (size_t)used >= sizeof(rejection_counts)) return -EMSGSIZE;
    for (unsigned i = 1; i < 8u; ++i) {
        int added = snprintf(rejection_counts + used,
                             sizeof(rejection_counts) - (size_t)used,
                             ",%" PRIu64, row->rejected_by_code[i]);
        if (added < 0 || (size_t)added >= sizeof(rejection_counts) - (size_t)used)
            return -EMSGSIZE;
        used += added;
    }
    if ((size_t)used + 2u >= sizeof(rejection_counts)) return -EMSGSIZE;
    rejection_counts[used++] = ']';
    rejection_counts[used] = '\0';
    const char *risk = p4_risk_name(row->risk);
    const char *sensor_state = "UNKNOWN";
    switch (row->sensor_state) {
    case P4_SENSOR_NO_DATA: sensor_state = "NO_DATA"; break;
    case P4_SENSOR_CURRENT: sensor_state = "CURRENT"; break;
    case P4_SENSOR_STALE: sensor_state = "STALE"; break;
    case P4_SENSOR_UNKNOWN: sensor_state = "UNKNOWN"; break;
    default: break;
    }
    if (row->has_sensor) {
        length = snprintf(buffer, capacity,
            "{\"seq\":%" PRIu32 ",\"source_seq\":%" PRIu32
            ",\"ts_ns\":%" PRIu64 ",\"sample_ts_ns\":%" PRIu64
            ",\"sensor_state\":\"%s\",\"risk\":\"%s\",\"level_mm\":%" PRId32
            ",\"mean_level_mm\":%" PRId32 ",\"max_level_mm_1m\":%" PRId32
            ",\"rise_rate_mm_s\":%" PRId64 ",\"accepted\":%" PRIu64
            ",\"rejected\":%" PRIu64 ",\"rejected_by_code\":%s,\"queue_drops\":%" PRIu64
            ",\"queue_high_water\":%" PRIu32 ",\"anomaly\":%s}",
            row->seq, row->source_seq, row->ts_ns, row->sample_ts_ns,
            sensor_state, risk, row->level_mm,
            row->mean_level_mm, row->max_level_mm_1m, row->rise_rate_mm_s,
            row->accepted, row->rejected, rejection_counts, row->queue_drops,
            row->queue_high_water, row->anomaly ? "true" : "false");
    } else {
        length = snprintf(buffer, capacity,
            "{\"seq\":%" PRIu32 ",\"source_seq\":null,\"ts_ns\":%" PRIu64
            ",\"sample_ts_ns\":null,\"sensor_state\":\"NO_DATA\""
            ",\"risk\":\"UNKNOWN\",\"level_mm\":null,\"mean_level_mm\":null"
            ",\"max_level_mm_1m\":null,\"rise_rate_mm_s\":null"
            ",\"accepted\":%" PRIu64 ",\"rejected\":%" PRIu64
            ",\"rejected_by_code\":%s"
            ",\"queue_drops\":%" PRIu64 ",\"queue_high_water\":%" PRIu32
            ",\"anomaly\":false}",
            row->seq, row->ts_ns, row->accepted, row->rejected,
            rejection_counts,
            row->queue_drops, row->queue_high_water);
    }
    if (length < 0 || (size_t)length >= capacity) return -EMSGSIZE;
    return length;
}

void *p4_bridge_main(void *argument)
{
    p4_runtime_t *runtime = argument;
    struct sockaddr_in destination;
    int socket_fd = -1;
    int error = rt_set_sched(SCHED_RR, PRIO_TELEMETRY);
    if (!error) error = rt_print_self("bridge", SCHED_RR, PRIO_TELEMETRY);
    if (error) {
        atomic_store(&runtime->worker_error, -error);
        return NULL;
    }
    socket_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd < 0) {
        atomic_store(&runtime->worker_error, errno);
        return NULL;
    }
    int flags = fcntl(socket_fd, F_GETFL, 0);
    if (flags < 0 || fcntl(socket_fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        atomic_store(&runtime->worker_error, errno);
        (void)close(socket_fd);
        return NULL;
    }
    memset(&destination, 0, sizeof(destination));
    destination.sin_family = AF_INET;
    destination.sin_port = htons((uint16_t)runtime->options.port);
    if (inet_pton(AF_INET, runtime->options.host, &destination.sin_addr) != 1) {
        atomic_store(&runtime->worker_error, EINVAL);
        (void)close(socket_fd);
        return NULL;
    }

    for (;;) {
        p4_dashboard_row_t row;
        char message[768];
        int status = p4_queue_pop(runtime, &row);
        if (status == 1) break;
        if (status < 0) {
            atomic_store(&runtime->worker_error, -status);
            break;
        }
        int length = encode_json(&row, message, sizeof(message));
        if (length < 0) {
            atomic_fetch_add(&runtime->udp_failures, 1);
            (void)tlog_emit("bridge", "UDP_ERROR", row.source_seq,
                            length, errno, "JSON encoding failed; row counted and dropped");
            continue;
        }
        ssize_t sent = sendto(socket_fd, message, (size_t)length, 0,
                              (const struct sockaddr *)&destination,
                              sizeof(destination));
        if (sent == length) {
            atomic_fetch_add(&runtime->udp_sent, 1);
            (void)tlog_emit_at("bridge", "UDP_SENT", row.ts_ns,
                               row.source_seq, (int64_t)sent,
                               row.anomaly, row.anomaly ? "priority anomaly" : "periodic telemetry");
        } else {
            int error_code = sent < 0 ? errno : EIO;
            uint64_t failures = atomic_fetch_add(&runtime->udp_failures, 1) + 1u;
            /* Count every send failure, but rate-limit logging under sustained host loss. */
            if (failures == 1u || failures % 10u == 0u)
                (void)tlog_emit("bridge", "UDP_ERROR", row.source_seq,
                                error_code, (int64_t)failures,
                                "nonblocking send failed; no retry performed");
        }
    }
    (void)close(socket_fd);
    return NULL;
}
