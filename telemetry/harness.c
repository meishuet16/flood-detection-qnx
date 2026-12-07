#include "p4_telemetry.h"

#include "crc32.h"
#include "rt_util.h"
#include "tlog.h"

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifndef FLOOD_TOKEN_HARNESS
#error "Build P4 with FLOOD_TOKEN_HARNESS supplied by the local build environment"
#endif

#ifndef FLOOD_TOKEN_TELEMETRY
#error "Build P4 with FLOOD_TOKEN_TELEMETRY supplied by the local build environment"
#endif

#ifndef FLOOD_TOKEN_SENSOR
#error "Build P4 with FLOOD_TOKEN_SENSOR supplied by the local build environment"
#endif

static int allocate_sequence_locked(p4_runtime_t *runtime, uint32_t *sequence)
{
    if (runtime->next_seq == UINT32_MAX) return -EOVERFLOW;
    *sequence = ++runtime->next_seq;
    return 0;
}

static int send_fault_locked(p4_runtime_t *runtime, const void *message,
                             size_t message_size, flood_reply_t *reply)
{
    uint64_t timeout = P4_IPC_TIMEOUT_NS;
    unsigned char response[sizeof(flood_telemetry_reply_t)] = {0};
    if (runtime->broker_coid < 0) return -ENOTCONN;
    if (TimerTimeout(CLOCK_MONOTONIC,
                     _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                     NULL, &timeout, NULL) == -1) return -errno;
    if (MsgSend(runtime->broker_coid, message, message_size,
                response, sizeof(response)) == -1) return -errno;
    memcpy(reply, response, sizeof(*reply));
    return 0;
}

static int build_header(flood_hdr_t *header, uint16_t kind,
                        uint32_t sequence, uint32_t token)
{
    *header = (flood_hdr_t){
        .type = FLOOD_MSG_TYPE,
        .version = FLOOD_VERSION,
        .kind = kind,
        .src_id = SRC_TELEMETRY,
        .seq = sequence,
        .token = token,
        .len = 0
    };
    if (rt_now_ns(&header->ts_ns)) return -EIO;
    return 0;
}

static int run_bad_message_cases(p4_runtime_t *runtime)
{
    static const char *const names[8] = {
        "wrong_version", "wrong_length", "wrong_crc", "wrong_token",
        "replayed_old_sequence", "stale_timestamp", "out_of_range_value",
        "actuate_policy"
    };
    static const int expected[8] = {
        E_VERSION, E_LEN, E_CRC, E_TOKEN, E_REPLAY, E_STALE, E_RANGE, E_POLICY
    };
    int actual[8] = {0};
    int failures = 0;
    flood_telemetry_reply_t latest = {0};
    flood_hdr_t header;
    uint32_t sequence;
    flood_reply_t reply;
    int transport;

    /* The range probe must use the sensor identity: P3 policy rejects
     * MSG_SENSOR from telemetry before it could exercise E_RANGE. */
    if (p4_send_telemetry_query(runtime, &latest)) return -EIO;

    pthread_mutex_lock(&runtime->ipc_mutex);
    if (allocate_sequence_locked(runtime, &sequence) || build_header(&header, MSG_TELEMETRY_REQ, sequence, (uint32_t)FLOOD_TOKEN_TELEMETRY)) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return -EIO;
    }
    header.version = FLOOD_VERSION + 1u;
    (void)flood_message_crc(&header, NULL, 0, &header.crc);
    memset(&reply, 0, sizeof(reply));
    transport = send_fault_locked(runtime, &header, sizeof(header), &reply);
    actual[0] = transport ? transport : reply.status;

    if (allocate_sequence_locked(runtime, &sequence) || build_header(&header, MSG_TELEMETRY_REQ, sequence, (uint32_t)FLOOD_TOKEN_TELEMETRY)) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return -EIO;
    }
    header.len = 1u;
    memset(&reply, 0, sizeof(reply));
    transport = send_fault_locked(runtime, &header, sizeof(header), &reply);
    actual[1] = transport ? transport : reply.status;

    if (allocate_sequence_locked(runtime, &sequence) || build_header(&header, MSG_TELEMETRY_REQ, sequence, (uint32_t)FLOOD_TOKEN_TELEMETRY)) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return -EIO;
    }
    (void)flood_message_crc(&header, NULL, 0, &header.crc);
    header.crc ^= 1u;
    memset(&reply, 0, sizeof(reply));
    transport = send_fault_locked(runtime, &header, sizeof(header), &reply);
    actual[2] = transport ? transport : reply.status;

    if (allocate_sequence_locked(runtime, &sequence) || build_header(&header, MSG_TELEMETRY_REQ, sequence, ((uint32_t)FLOOD_TOKEN_TELEMETRY) ^ 0x1u)) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return -EIO;
    }
    (void)flood_message_crc(&header, NULL, 0, &header.crc);
    memset(&reply, 0, sizeof(reply));
    transport = send_fault_locked(runtime, &header, sizeof(header), &reply);
    actual[3] = transport ? transport : reply.status;

    uint32_t replay_sequence = runtime->last_query_seq;
    int replay_ready = replay_sequence != 0u &&
                       build_header(&header, MSG_TELEMETRY_REQ, replay_sequence,
                                    (uint32_t)FLOOD_TOKEN_TELEMETRY) == 0;
    if (!replay_ready) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return -EAGAIN;
    }
    (void)flood_message_crc(&header, NULL, 0, &header.crc);
    memset(&reply, 0, sizeof(reply));
    transport = send_fault_locked(runtime, &header, sizeof(header), &reply);
    actual[4] = transport ? transport : reply.status;

    if (allocate_sequence_locked(runtime, &sequence) || build_header(&header, MSG_TELEMETRY_REQ, sequence, (uint32_t)FLOOD_TOKEN_TELEMETRY)) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return -EIO;
    }
    header.ts_ns -= STALE_NS + 1u;
    (void)flood_message_crc(&header, NULL, 0, &header.crc);
    memset(&reply, 0, sizeof(reply));
    transport = send_fault_locked(runtime, &header, sizeof(header), &reply);
    actual[5] = transport ? transport : reply.status;

    flood_sensor_msg_t out_of_range = {0};
    /* Leave headroom over live samples that may arrive while the probe runs.
     * The rejected range probe does not advance the broker's sensor sequence. */
    if (latest.high_seq[0] > UINT32_MAX - 1024u) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return -EOVERFLOW;
    }
    out_of_range.h = (flood_hdr_t){
        .type = FLOOD_MSG_TYPE, .version = FLOOD_VERSION,
        .kind = MSG_SENSOR, .src_id = SRC_SENSOR,
        .seq = latest.high_seq[0] + 1024u,
        .token = (uint32_t)FLOOD_TOKEN_SENSOR,
        .len = sizeof(out_of_range.rec)
    };
    (void)rt_now_ns(&out_of_range.h.ts_ns);
    out_of_range.rec = (sensor_rec_t){
        .sample_ts_ns = out_of_range.h.ts_ns,
        .seq = out_of_range.h.seq, .level_mm = LVL_MAX_MM + 1000
    };
    (void)flood_message_crc(&out_of_range.h, &out_of_range.rec,
                            sizeof(out_of_range.rec), &out_of_range.h.crc);
    memset(&reply, 0, sizeof(reply));
    transport = send_fault_locked(runtime, &out_of_range, sizeof(out_of_range), &reply);
    actual[6] = transport ? transport : reply.status;

    if (allocate_sequence_locked(runtime, &sequence) || build_header(&header, MSG_ACTUATE, sequence, (uint32_t)FLOOD_TOKEN_HARNESS)) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return -EIO;
    }
    header.src_id = SRC_HARNESS;
    (void)flood_message_crc(&header, NULL, 0, &header.crc);
    memset(&reply, 0, sizeof(reply));
    transport = send_fault_locked(runtime, &header, sizeof(header), &reply);
    actual[7] = transport ? transport : reply.status;
    pthread_mutex_unlock(&runtime->ipc_mutex);

    for (unsigned i = 0; i < 8u; ++i) {
        (void)tlog_emit("fault_harness", "FAULT_CASE", 0,
                        expected[i], actual[i], names[i]);
        printf("FAULT_CASE scenario=bad_msg case=%s expected=%d actual=%d %s\n",
               names[i], expected[i], actual[i],
               actual[i] == expected[i] ? "PASS" : "FAIL");
        if (actual[i] != expected[i]) ++failures;
    }

    (void)tlog_emit("fault_harness", "BAD_MSG_SUMMARY", 0,
                    failures, 8, failures ? "one or more rejection codes differed" : "all eight reject codes matched");
    return failures ? -EPROTO : 0;
}

static int run_burst(p4_runtime_t *runtime)
{
    uint64_t begin = 0, end = 0;
    unsigned succeeded = 0;
    unsigned failed = 0;
    if (rt_now_ns(&begin)) return -EIO;
    for (unsigned i = 0; i < 200u && !atomic_load(&runtime->stopping); ++i) {
        flood_telemetry_reply_t snapshot;
        if (p4_send_telemetry_query(runtime, &snapshot) == 0) ++succeeded;
        else ++failed;
    }
    if (rt_now_ns(&end)) return -EIO;
    uint64_t elapsed = end - begin;
    (void)tlog_emit("fault_harness", "BURST_RESULT", 0,
                    succeeded, (int64_t)elapsed,
                    failed ? "200 requests attempted; inspect failures" : "200 telemetry requests completed");
    printf("BURST_RESULT requests=%u failed=%u elapsed_ns=%" PRIu64 "\n",
           succeeded, failed, elapsed);
    if (failed) return -EIO;
    return elapsed < 1000000000ULL ? 0 : -ETIMEDOUT;
}

static void run_cpu_hog(p4_runtime_t *runtime)
{
    while (!atomic_load(&runtime->stopping)) {
        uint64_t begin = 0, now = 0;
        if (rt_now_ns(&begin)) break;
        do {
            if (rt_now_ns(&now)) return;
        } while (now - begin < 300000000ULL && !atomic_load(&runtime->stopping));
        if (atomic_load(&runtime->stopping)) break;
        struct timespec pause = {0, 700000000L};
        while (nanosleep(&pause, &pause) == -1 && errno == EINTR &&
               !atomic_load(&runtime->stopping)) {}
        (void)tlog_emit("fault_harness", "CPU_HOG", 0,
                        300, 1000, "priority-22 busy interval in extra stress scenario");
    }
}

void *p4_harness_main(void *argument)
{
    p4_runtime_t *runtime = argument;
    int hog = !strcmp(runtime->options.scenario, "cpu_hog");
    int error = rt_set_sched(hog ? SCHED_FIFO : SCHED_RR,
                             hog ? PRIO_HOG : PRIO_TELEMETRY);
    if (!error) error = rt_print_self("fault_harness",
                                     hog ? SCHED_FIFO : SCHED_RR,
                                     hog ? PRIO_HOG : PRIO_TELEMETRY);
    if (error) {
        atomic_store(&runtime->worker_error, -error);
        return NULL;
    }
    if (hog) {
        run_cpu_hog(runtime);
        return NULL;
    }
    if (!strcmp(runtime->options.scenario, "bad_msg") ||
        !strcmp(runtime->options.scenario, "burst")) {
        error = p4_wait_for_broker(runtime, runtime->options.duration);
        if (error) {
            (void)tlog_emit("fault_harness", "HARNESS_WAIT_FAIL", 0,
                            error, 0, "broker was not available before harness timeout");
            return NULL;
        }
        error = !strcmp(runtime->options.scenario, "bad_msg")
              ? run_bad_message_cases(runtime) : run_burst(runtime);
        if (error) {
            (void)tlog_emit("fault_harness", "HARNESS_FAIL", 0,
                            error, 0, runtime->options.scenario);
            atomic_store(&runtime->worker_error, -error);
        }
        return NULL;
    }
    (void)tlog_emit("fault_harness", "HARNESS_EXTERNAL", 0, 0, 0,
                    runtime->options.scenario);
    printf("HARNESS_EXTERNAL scenario=%s action=orchestrated_by_scripts\n",
           runtime->options.scenario);
    while (!atomic_load(&runtime->stopping)) {
        struct timespec pause = {0, 100000000L};
        (void)nanosleep(&pause, NULL);
    }
    return NULL;
}
