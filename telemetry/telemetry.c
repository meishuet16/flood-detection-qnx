#include "p4_telemetry.h"

#include "crc32.h"
#include "rt_util.h"
#include "tlog.h"

#include <arpa/inet.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/dispatch.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef FLOOD_TOKEN_TELEMETRY
#error "Build P4 with FLOOD_TOKEN_TELEMETRY supplied by the local build environment"
#endif

static p4_runtime_t app = {
    .queue_mutex = PTHREAD_MUTEX_INITIALIZER,
    .queue_ready = PTHREAD_COND_INITIALIZER,
    .ipc_mutex = PTHREAD_MUTEX_INITIALIZER,
    .broker_coid = -1,
    .event_channel = -1,
    .event_pulse_coid = -1,
    .timer_channel = -1,
    .timer_pulse_coid = -1,
    .stopping = ATOMIC_VAR_INIT(0),
    .worker_error = ATOMIC_VAR_INIT(0),
    .udp_sent = ATOMIC_VAR_INIT(0),
    .udp_failures = ATOMIC_VAR_INIT(0),
    .broker_retries = ATOMIC_VAR_INIT(0)
};

static volatile sig_atomic_t signal_stop;

static void stop_signal(int signal_number)
{
    (void)signal_number;
    signal_stop = 1;
}

static int parse_unsigned(const char *text, unsigned maximum, unsigned *out)
{
    char *end = NULL;
    unsigned long value;
    if (!text || !*text || *text == '-') return -EINVAL;
    errno = 0;
    value = strtoul(text, &end, 10);
    if (errno || !end || *end || value > maximum) return -EINVAL;
    *out = (unsigned)value;
    return 0;
}

static int copy_option(char *destination, size_t capacity, const char *value)
{
    size_t length;
    if (!value || !*value) return -EINVAL;
    length = strlen(value);
    if (length >= capacity) return -ENAMETOOLONG;
    memcpy(destination, value, length + 1u);
    return 0;
}

static int parse_options(int argc, char **argv, p4_options_t *options)
{
    *options = (p4_options_t){
        .mode = MODE_RESOLUTION,
        .duration = 60,
        .seed = 42,
        .port = HOST_UDP_PORT_DEFAULT,
        .scenario = "normal",
        .log_dir = "/tmp/flood_logs",
        .host = HOST_UDP_IP_DEFAULT
    };

    for (int i = 1; i < argc; ++i) {
        const char *argument = argv[i];
        if (!strncmp(argument, "--mode=", 7)) {
            const char *mode = argument + 7;
            if (!strcmp(mode, "baseline")) options->mode = MODE_BASELINE;
            else if (!strcmp(mode, "pi_only")) options->mode = MODE_PI_ONLY;
            else if (!strcmp(mode, "resolution")) options->mode = MODE_RESOLUTION;
            else return -EINVAL;
        } else if (!strncmp(argument, "--duration=", 11)) {
            if (parse_unsigned(argument + 11, 3600, &options->duration) ||
                options->duration == 0) return -EINVAL;
        } else if (!strncmp(argument, "--seed=", 7)) {
            if (parse_unsigned(argument + 7, UINT_MAX, &options->seed)) return -EINVAL;
        } else if (!strncmp(argument, "--scenario=", 11)) {
            if (copy_option(options->scenario, sizeof(options->scenario), argument + 11)) return -EINVAL;
        } else if (!strncmp(argument, "--log=", 6)) {
            if (copy_option(options->log_dir, sizeof(options->log_dir), argument + 6)) return -EINVAL;
        } else if (!strncmp(argument, "--host=", 7)) {
            if (copy_option(options->host, sizeof(options->host), argument + 7)) return -EINVAL;
        } else if (!strncmp(argument, "--port=", 7)) {
            if (parse_unsigned(argument + 7, 65535, &options->port) || options->port == 0) return -EINVAL;
        } else {
            return -EINVAL;
        }
    }

    struct in_addr parsed_address;
    if (inet_pton(AF_INET, options->host, &parsed_address) != 1) return -EINVAL;
    return 0;
}

static int is_fault_scenario(const char *scenario)
{
    static const char *const scenarios[] = {
        "cpu_hog", "bad_msg", "burst", "kill_broker", "kill_telemetry",
        "stall_sampler", "host_down", "deadlock"
    };
    for (size_t i = 0; i < sizeof(scenarios) / sizeof(scenarios[0]); ++i)
        if (!strcmp(scenario, scenarios[i])) return 1;
    return 0;
}

static int make_log_directory(const char *path)
{
    if (mkdir(path, 0700) == 0 || errno == EEXIST) return 0;
    return -errno;
}

static int send_locked(p4_runtime_t *runtime, const void *message,
                       size_t message_size, void *reply, size_t reply_size)
{
    uint64_t timeout = P4_IPC_TIMEOUT_NS;
    int rc;
    if (runtime->broker_coid < 0) return -ENOTCONN;
    if (TimerTimeout(CLOCK_MONOTONIC,
                     _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                     NULL, &timeout, NULL) == -1) return -errno;
    rc = MsgSend(runtime->broker_coid, message, message_size, reply, reply_size);
    return rc == -1 ? -errno : 0;
}

static int next_sequence_locked(p4_runtime_t *runtime, uint32_t *sequence)
{
    if (runtime->next_seq == UINT32_MAX) return -EOVERFLOW;
    *sequence = ++runtime->next_seq;
    return 0;
}

static void disconnect_locked(p4_runtime_t *runtime)
{
    if (runtime->event_registered) {
        (void)MsgUnregisterEvent(&runtime->event);
        runtime->event_registered = 0;
    }
    runtime->event_subscribed = 0;
    if (runtime->broker_coid >= 0) {
        (void)name_close(runtime->broker_coid);
        runtime->broker_coid = -1;
    }
}

static int subscribe_locked(p4_runtime_t *runtime)
{
    flood_subscribe_msg_t request = {0};
    flood_reply_t reply = {0};
    uint32_t sequence;
    int error;

    SIGEV_PULSE_INIT(&runtime->event, runtime->event_pulse_coid,
                     PRIO_TELEMETRY, PULSE_ANOMALY, 0);
    SIGEV_MAKE_UPDATEABLE(&runtime->event);
    if (MsgRegisterEvent(&runtime->event, runtime->broker_coid) == -1)
        return -errno;
    runtime->event_registered = 1;

    error = next_sequence_locked(runtime, &sequence);
    if (error) return error;
    request.h = (flood_hdr_t){
        .type = FLOOD_MSG_TYPE,
        .version = FLOOD_VERSION,
        .kind = MSG_SUBSCRIBE,
        .src_id = SRC_TELEMETRY,
        .seq = sequence,
        .token = (uint32_t)FLOOD_TOKEN_TELEMETRY,
        .len = sizeof(request.event)
    };
    request.event = runtime->event;
    if (rt_now_ns(&request.h.ts_ns)) return -EIO;
    if (flood_message_crc(&request.h, &request.event,
                          sizeof(request.event), &request.h.crc)) return -EINVAL;

    error = send_locked(runtime, &request, sizeof(request), &reply, sizeof(reply));
    if (error) return error;
    if (reply.status) return reply.status;
    if (reply.seq_ack != sequence) return -EPROTO;
    runtime->event_subscribed = 1;
    (void)tlog_emit("aggregator", "SUBSCRIBED", sequence, 0, 0,
                    "registered anomaly pulse accepted by broker");
    return 0;
}

static int connect_locked(p4_runtime_t *runtime)
{
    if (runtime->broker_coid >= 0 && runtime->event_subscribed) return 0;
    if (runtime->broker_coid < 0) {
        runtime->broker_coid = name_open(BROKER_NAME, 0);
        if (runtime->broker_coid < 0) {
            int error = errno;
            atomic_fetch_add(&runtime->broker_retries, 1);
            (void)tlog_emit("aggregator", "CONNECT_RETRY", 0, error, 0,
                            "broker unavailable; retrying on next one-second tick");
            return -error;
        }
    }
    int error = subscribe_locked(runtime);
    if (error) {
        (void)tlog_emit("aggregator", "SUBSCRIBE_FAIL", 0, error, 0,
                        "subscription will be retried on next one-second tick");
        disconnect_locked(runtime);
        return error;
    }
    (void)tlog_emit("aggregator", "BROKER_CONNECTED", 0, 0, 0,
                    "name_open and registered-event subscription succeeded");
    return 0;
}

int p4_wait_for_broker(p4_runtime_t *runtime, unsigned timeout_seconds)
{
    for (unsigned i = 0; i < timeout_seconds * 10u; ++i) {
        int connected;
        pthread_mutex_lock(&runtime->ipc_mutex);
        connected = runtime->broker_coid >= 0 && runtime->event_subscribed;
        pthread_mutex_unlock(&runtime->ipc_mutex);
        if (connected) return 0;
        if (atomic_load(&runtime->stopping)) return -ESHUTDOWN;
        struct timespec delay = {0, 100000000L};
        (void)nanosleep(&delay, NULL);
    }
    return -ETIMEDOUT;
}

int p4_send_telemetry_query(p4_runtime_t *runtime,
                            flood_telemetry_reply_t *snapshot)
{
    flood_hdr_t request = {0};
    flood_telemetry_reply_t response = {0};
    uint32_t sequence;
    int error;

    if (!snapshot) return -EINVAL;
    pthread_mutex_lock(&runtime->ipc_mutex);
    error = connect_locked(runtime);
    if (error) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return error;
    }
    error = next_sequence_locked(runtime, &sequence);
    if (error) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return error;
    }
    request = (flood_hdr_t){
        .type = FLOOD_MSG_TYPE,
        .version = FLOOD_VERSION,
        .kind = MSG_TELEMETRY_REQ,
        .src_id = SRC_TELEMETRY,
        .seq = sequence,
        .token = (uint32_t)FLOOD_TOKEN_TELEMETRY,
        .len = 0
    };
    error = rt_now_ns(&request.ts_ns);
    if (!error) error = flood_message_crc(&request, NULL, 0, &request.crc);
    if (error) {
        pthread_mutex_unlock(&runtime->ipc_mutex);
        return error < 0 ? error : -EINVAL;
    }
    error = send_locked(runtime, &request, sizeof(request),
                        &response, sizeof(response));
    if (!error && response.reply.status) error = response.reply.status;
    if (!error && response.reply.seq_ack != sequence) error = -EPROTO;
    if (!error && (response.snapshot_version != 1u ||
                   response.snapshot_bytes != sizeof(response) ||
                   response.reserved0 != 0u || response.reserved1 != 0u ||
                   response.has_sensor > 1u)) error = -EPROTO;
    if (!error) runtime->last_query_seq = sequence;
    if (error == -EPIPE || error == -ETIMEDOUT || error == -ENXIO ||
        error == -EBADF || error == -ESRCH) disconnect_locked(runtime);
    pthread_mutex_unlock(&runtime->ipc_mutex);

    if (!error) *snapshot = response;
    return error;
}

static void queue_snapshot(p4_runtime_t *runtime,
                           const flood_telemetry_reply_t *snapshot,
                           int32_t mean_mm, int32_t max_mm,
                           int64_t rise_rate_mm_s, unsigned samples)
{
    p4_dashboard_row_t row = {0};
    uint64_t drops;
    unsigned high_water;
    if (snapshot->has_sensor) {
        row.has_sensor = 1;
        row.source_seq = snapshot->latest_sensor.seq;
        row.risk = snapshot->latest_sensor.risk;
        row.level_mm = snapshot->latest_sensor.level_mm;
        if (samples == 0u) {
            mean_mm = row.level_mm;
            max_mm = row.level_mm;
        }
    } else {
        row.risk = UINT8_MAX;
    }
    row.ts_ns = snapshot->snapshot_ts_ns;
    if (snapshot->has_sensor) {
        row.sample_ts_ns = snapshot->latest_sensor.sample_ts_ns;
        row.sensor_state = row.sample_ts_ns != 0u &&
                           row.ts_ns >= row.sample_ts_ns &&
                           row.ts_ns - row.sample_ts_ns <= STALE_NS
                         ? P4_SENSOR_CURRENT : P4_SENSOR_STALE;
    } else {
        row.sample_ts_ns = 0u;
        row.sensor_state = P4_SENSOR_NO_DATA;
    }
    row.mean_level_mm = mean_mm;
    row.max_level_mm_1m = max_mm;
    row.rise_rate_mm_s = rise_rate_mm_s;
    row.accepted = snapshot->accepted;
    row.rejected = snapshot->rejected;
    memcpy(row.rejected_by_code, snapshot->rejected_by_code,
           sizeof(row.rejected_by_code));

    pthread_mutex_lock(&runtime->queue_mutex);
    row.seq = ++runtime->dashboard_seq;
    runtime->latest_sensor_seq = row.source_seq;
    runtime->latest_accepted = row.accepted;
    runtime->latest_rejected = row.rejected;
    memcpy(runtime->latest_rejected_by_code, row.rejected_by_code,
           sizeof(runtime->latest_rejected_by_code));
    drops = runtime->queue_drops;
    high_water = runtime->queue_high_water;
    pthread_mutex_unlock(&runtime->queue_mutex);
    row.queue_drops = drops;
    row.queue_high_water = high_water;
    int queue_status = p4_queue_push(runtime, &row);
    if (queue_status > 0)
        (void)tlog_emit("aggregator", "QUEUE_DROP", row.source_seq,
                        1, (int64_t)drops, "oldest telemetry row dropped");
    else if (queue_status < 0 && queue_status != -ESHUTDOWN)
        atomic_store(&runtime->worker_error, -queue_status);
}

static void add_history(sensor_rec_t history[P4_HISTORY_CAPACITY],
                        unsigned *count, unsigned *head,
                        const sensor_rec_t *record)
{
    if (*count < P4_HISTORY_CAPACITY) {
        unsigned index = (*head + *count) % P4_HISTORY_CAPACITY;
        history[index] = *record;
        ++*count;
    } else {
        history[*head] = *record;
        *head = (*head + 1u) % P4_HISTORY_CAPACITY;
    }
}

static void history_summary(const sensor_rec_t history[P4_HISTORY_CAPACITY],
                            unsigned count, unsigned head,
                            int32_t *mean, int32_t *maximum,
                            int64_t *rise_rate)
{
    int64_t sum = 0;
    int32_t max_value = 0;
    *mean = 0;
    *maximum = 0;
    *rise_rate = 0;
    if (!count) return;
    for (unsigned i = 0; i < count; ++i) {
        int32_t level = history[(head + i) % P4_HISTORY_CAPACITY].level_mm;
        sum += level;
        if (i == 0 || level > max_value) max_value = level;
    }
    *mean = (int32_t)(sum / (int64_t)count);
    *maximum = max_value;
    if (count > 1u) {
        const sensor_rec_t *first = &history[head];
        const sensor_rec_t *last = &history[(head + count - 1u) % P4_HISTORY_CAPACITY];
        uint64_t elapsed = last->sample_ts_ns - first->sample_ts_ns;
        if (elapsed) *rise_rate = (int64_t)(last->level_mm - first->level_mm) * 1000000000LL / (int64_t)elapsed;
    }
}

void *p4_aggregator_main(void *argument)
{
    p4_runtime_t *runtime = argument;
    timer_t timer;
    sensor_rec_t history[P4_HISTORY_CAPACITY] = {{0}};
    unsigned history_count = 0, history_head = 0;
    uint32_t last_sample_seq = 0;
    int error = rt_set_sched(SCHED_RR, PRIO_TELEMETRY);
    if (!error) error = rt_print_self("aggregator", SCHED_RR, PRIO_TELEMETRY);
    if (error) {
        atomic_store(&runtime->worker_error, -error);
        return NULL;
    }
    runtime->timer_channel = ChannelCreate(0);
    if (runtime->timer_channel < 0) {
        atomic_store(&runtime->worker_error, errno);
        return NULL;
    }
    runtime->timer_pulse_coid = ConnectAttach(0, 0, runtime->timer_channel,
                                               _NTO_SIDE_CHANNEL, 0);
    if (runtime->timer_pulse_coid < 0) {
        atomic_store(&runtime->worker_error, errno);
        (void)ChannelDestroy(runtime->timer_channel);
        runtime->timer_channel = -1;
        return NULL;
    }
    error = rt_periodic_pulse(&timer, runtime->timer_pulse_coid,
                              PRIO_TELEMETRY, PULSE_TIMER, PERIOD_TELEM_NS);
    if (error) {
        atomic_store(&runtime->worker_error, -error);
        (void)ConnectDetach(runtime->timer_pulse_coid);
        (void)ChannelDestroy(runtime->timer_channel);
        runtime->timer_pulse_coid = runtime->timer_channel = -1;
        return NULL;
    }

    while (!atomic_load(&runtime->stopping)) {
        struct _pulse pulse;
        uint64_t timeout = 1500000000ULL;
        if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE,
                         NULL, &timeout, NULL) == -1) {
            if (errno == EINTR) continue;
            atomic_store(&runtime->worker_error, errno);
            break;
        }
        int rc = MsgReceivePulse(runtime->timer_channel, &pulse, sizeof(pulse), NULL);
        if (rc == -1) {
            if (errno == ETIMEDOUT || errno == EINTR) continue;
            atomic_store(&runtime->worker_error, errno);
            break;
        }
        if (pulse.code == PULSE_SHUTDOWN) break;
        if (pulse.code != PULSE_TIMER) continue;

        flood_telemetry_reply_t snapshot;
        error = p4_send_telemetry_query(runtime, &snapshot);
        if (error) {
            (void)tlog_emit("aggregator", "QUERY_FAIL", 0, error, 0,
                            "snapshot unavailable; next timer tick retries");
            continue;
        }
        if (snapshot.has_sensor &&
            snapshot.latest_sensor.seq != last_sample_seq) {
            add_history(history, &history_count, &history_head,
                        &snapshot.latest_sensor);
            last_sample_seq = snapshot.latest_sensor.seq;
        }
        int32_t mean = 0, maximum = 0;
        int64_t rise_rate = 0;
        char reject_note[160];
        history_summary(history, history_count, history_head,
                        &mean, &maximum, &rise_rate);
        int note_length = snprintf(reject_note, sizeof(reject_note),
            "codes=%016llx,%016llx,%016llx,%016llx,%016llx,%016llx,%016llx,%016llx",
            (unsigned long long)snapshot.rejected_by_code[0],
            (unsigned long long)snapshot.rejected_by_code[1],
            (unsigned long long)snapshot.rejected_by_code[2],
            (unsigned long long)snapshot.rejected_by_code[3],
            (unsigned long long)snapshot.rejected_by_code[4],
            (unsigned long long)snapshot.rejected_by_code[5],
            (unsigned long long)snapshot.rejected_by_code[6],
            (unsigned long long)snapshot.rejected_by_code[7]);
        if (note_length < 0 || (size_t)note_length >= sizeof(reject_note)) {
            atomic_store(&runtime->worker_error, EOVERFLOW);
            break;
        }
        (void)tlog_emit_at("aggregator", "BROKER_STATS",
                           snapshot.snapshot_ts_ns,
                           snapshot.has_sensor ? snapshot.latest_sensor.seq : 0u,
                           (int64_t)snapshot.accepted,
                           (int64_t)snapshot.rejected,
                           reject_note);
        (void)tlog_emit_at("aggregator", "AGGREGATE",
                           snapshot.snapshot_ts_ns,
                           snapshot.has_sensor ? snapshot.latest_sensor.seq : 0u,
                           snapshot.has_sensor ? snapshot.latest_sensor.level_mm : -1,
                           (int64_t)snapshot.accepted,
                           snapshot.has_sensor ? p4_risk_name(snapshot.latest_sensor.risk) : "UNKNOWN");
        queue_snapshot(runtime, &snapshot, mean, maximum,
                       rise_rate, history_count);
    }

    (void)rt_timer_delete(timer);
    if (runtime->timer_pulse_coid >= 0) (void)ConnectDetach(runtime->timer_pulse_coid);
    if (runtime->timer_channel >= 0) (void)ChannelDestroy(runtime->timer_channel);
    runtime->timer_pulse_coid = runtime->timer_channel = -1;
    return NULL;
}

void *p4_event_main(void *argument)
{
    p4_runtime_t *runtime = argument;
    int error = rt_set_sched(SCHED_RR, PRIO_TELEMETRY);
    if (!error) error = rt_print_self("anomaly_receiver", SCHED_RR, PRIO_TELEMETRY);
    if (error) {
        atomic_store(&runtime->worker_error, -error);
        return NULL;
    }
    while (!atomic_load(&runtime->stopping)) {
        struct _pulse pulse;
        uint64_t timeout = 1000000000ULL;
        if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE,
                         NULL, &timeout, NULL) == -1) {
            if (errno == EINTR) continue;
            atomic_store(&runtime->worker_error, errno);
            break;
        }
        int rc = MsgReceivePulse(runtime->event_channel, &pulse, sizeof(pulse), NULL);
        if (rc == -1) {
            if (errno == ETIMEDOUT || errno == EINTR) continue;
            atomic_store(&runtime->worker_error, errno);
            break;
        }
        if (pulse.code == PULSE_SHUTDOWN) break;
        if (pulse.code != PULSE_ANOMALY) continue;

        uint64_t now = 0;
        (void)rt_now_ns(&now);
        p4_dashboard_row_t row = {0};
        row.ts_ns = now;
        row.sample_ts_ns = 0u;
        row.sensor_state = P4_SENSOR_UNKNOWN;
        row.has_sensor = 1;
        row.level_mm = pulse.value.sival_int;
        /* The pulse carries a level, not a risk enum. Keep the event prompt
         * and honest; the bounded snapshot query below refreshes the actual
         * risk/counters for the next periodic dashboard row. */
        row.risk = UINT8_MAX;
        row.anomaly = 1;
        pthread_mutex_lock(&runtime->queue_mutex);
        row.seq = ++runtime->dashboard_seq;
        row.source_seq = runtime->latest_sensor_seq;
        row.accepted = runtime->latest_accepted;
        row.rejected = runtime->latest_rejected;
        memcpy(row.rejected_by_code, runtime->latest_rejected_by_code,
               sizeof(row.rejected_by_code));
        row.queue_drops = runtime->queue_drops;
        row.queue_high_water = runtime->queue_high_water;
        pthread_mutex_unlock(&runtime->queue_mutex);
        (void)tlog_emit_at("anomaly_receiver", "ANOMALY",
                           now, row.seq, row.level_mm, row.risk,
                           "registered broker pulse; high-priority dashboard row");
        int queue_status = p4_queue_push(runtime, &row);
        if (queue_status > 0)
            (void)tlog_emit("anomaly_receiver", "QUEUE_DROP", row.source_seq,
                            1, 0,
                            "oldest queued row dropped for anomaly update");
        else if (queue_status < 0 && queue_status != -ESHUTDOWN)
            atomic_store(&runtime->worker_error, -queue_status);

        /* First queue the event so the bridge can send it without waiting for
         * IPC. Then fetch the full accepted sensor/risk/security snapshot. */
        flood_telemetry_reply_t snapshot = {0};
        int query_error = p4_send_telemetry_query(runtime, &snapshot);
        if (query_error) {
            (void)tlog_emit("anomaly_receiver", "ANOMALY_QUERY_FAIL", 0,
                            query_error, 0,
                            "pulse already queued; full snapshot unavailable");
            continue;
        }
        pthread_mutex_lock(&runtime->queue_mutex);
        runtime->latest_sensor_seq = snapshot.has_sensor
                                   ? snapshot.latest_sensor.seq : 0u;
        runtime->latest_accepted = snapshot.accepted;
        runtime->latest_rejected = snapshot.rejected;
        memcpy(runtime->latest_rejected_by_code, snapshot.rejected_by_code,
               sizeof(runtime->latest_rejected_by_code));
        pthread_mutex_unlock(&runtime->queue_mutex);
        (void)tlog_emit_at("anomaly_receiver", "ANOMALY_SNAPSHOT",
                           snapshot.snapshot_ts_ns,
                           snapshot.has_sensor ? snapshot.latest_sensor.seq : 0u,
                           snapshot.has_sensor ? snapshot.latest_sensor.risk : UINT8_MAX,
                           (int64_t)snapshot.rejected,
                           "full snapshot retrieved after pulse; accepted/reject counters refreshed");
    }
    return NULL;
}

const char *p4_risk_name(uint8_t risk)
{
    switch (risk) {
    case 0: return "NORMAL";
    case 1: return "ADVISORY";
    case 2: return "WARNING";
    case 3: return "CRITICAL";
    case 4: return "DEGRADED";
    default: return "UNKNOWN";
    }
}

int main(int argc, char **argv)
{
    struct sigaction action;
    uint64_t start_ns = 0, now_ns = 0;
    int result = 0;
    int e;

    if (parse_options(argc, argv, &app.options)) {
        fprintf(stderr, "usage: telemetry_genai_client [--mode=baseline|pi_only|resolution] [--duration=n] [--seed=n] [--scenario=name] [--log=dir] [--host=IPv4] [--port=n]\n");
        return 2;
    }
    e = rt_set_sched(SCHED_RR, PRIO_TELEMETRY);
    if (e || rt_print_self("telemetry_main", SCHED_RR, PRIO_TELEMETRY)) {
        fprintf(stderr, "cannot establish telemetry scheduling policy: %d\n", e);
        return 1;
    }
    e = make_log_directory(app.options.log_dir);
    if (e) {
        fprintf(stderr, "cannot create log directory %s: %s\n",
                app.options.log_dir, strerror(-e));
        return 1;
    }
    e = tlog_init(app.options.log_dir, "telemetry");
    if (e) {
        fprintf(stderr, "tlog_init failed: %d\n", e);
        return 1;
    }
    memset(&action, 0, sizeof(action));
    action.sa_handler = stop_signal;
    (void)sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        result = errno;
        goto shutdown_log;
    }
    app.event_channel = ChannelCreate(0);
    if (app.event_channel < 0) {
        result = errno;
        goto shutdown_log;
    }
    app.event_pulse_coid = ConnectAttach(0, 0, app.event_channel,
                                         _NTO_SIDE_CHANNEL, 0);
    if (app.event_pulse_coid < 0) {
        result = errno;
        goto shutdown_channel;
    }
    if (rt_now_ns(&start_ns)) {
        result = EIO;
        goto shutdown_channel;
    }
    (void)tlog_emit_at("main", "RUN_START", start_ns, 0,
                       app.options.mode, app.options.seed,
                       app.options.scenario);
    printf("TELEMETRY_START pid=%ld broker=%s host=%s port=%u mode=%d duration=%u scenario=%s\n",
           (long)getpid(), BROKER_NAME, app.options.host, app.options.port,
           (int)app.options.mode, app.options.duration,
           app.options.scenario);
    fflush(stdout);

    e = pthread_create(&app.bridge_thread, NULL, p4_bridge_main, &app);
    if (e) { result = e; goto stop_workers; }
    app.bridge_started = 1;
    e = pthread_create(&app.event_thread, NULL, p4_event_main, &app);
    if (e) { result = e; goto stop_workers; }
    app.event_started = 1;
    e = pthread_create(&app.aggregator_thread, NULL, p4_aggregator_main, &app);
    if (e) { result = e; goto stop_workers; }
    app.aggregator_started = 1;
    if (is_fault_scenario(app.options.scenario)) {
        e = pthread_create(&app.harness_thread, NULL, p4_harness_main, &app);
        if (e) { result = e; goto stop_workers; }
        app.harness_started = 1;
    }

    while (!signal_stop && !atomic_load(&app.worker_error)) {
        if (rt_now_ns(&now_ns)) { result = EIO; break; }
        if (now_ns - start_ns >= (uint64_t)app.options.duration * 1000000000ULL) break;
        struct timespec delay = {0, 100000000L};
        if (nanosleep(&delay, NULL) == -1 && errno != EINTR) {
            result = errno;
            break;
        }
    }

stop_workers:
    atomic_store(&app.stopping, 1);
    pthread_mutex_lock(&app.queue_mutex);
    (void)pthread_cond_broadcast(&app.queue_ready);
    pthread_mutex_unlock(&app.queue_mutex);
    if (app.event_pulse_coid >= 0)
        (void)MsgSendPulse(app.event_pulse_coid, PRIO_TELEMETRY, PULSE_SHUTDOWN, 0);
    if (app.harness_started) (void)pthread_join(app.harness_thread, NULL);
    if (app.aggregator_started) (void)pthread_join(app.aggregator_thread, NULL);
    if (app.event_started) (void)pthread_join(app.event_thread, NULL);
    if (app.bridge_started) (void)pthread_join(app.bridge_thread, NULL);
    /* The event thread may query the broker while handling a pulse. Keep the
     * subscription alive until every IPC-using worker has exited, then
     * unregister and close it once from the owner thread. */
    pthread_mutex_lock(&app.ipc_mutex);
    disconnect_locked(&app);
    pthread_mutex_unlock(&app.ipc_mutex);
    if (atomic_load(&app.worker_error) && !result) result = atomic_load(&app.worker_error);
    (void)tlog_emit("main", "QUEUE_FINAL", 0,
                    (int64_t)app.queue_high_water,
                    (int64_t)app.queue_drops,
                    "value1=queue_high_water value2=queue_drops");
    printf("TELEMETRY_COUNTS udp_sent=%llu udp_failures=%llu broker_retries=%llu queue_high_water=%u queue_drops=%llu\n",
           (unsigned long long)atomic_load(&app.udp_sent),
           (unsigned long long)atomic_load(&app.udp_failures),
           (unsigned long long)atomic_load(&app.broker_retries),
           app.queue_high_water,
           (unsigned long long)app.queue_drops);
    if (app.event_pulse_coid >= 0) (void)ConnectDetach(app.event_pulse_coid);
shutdown_channel:
    if (app.event_channel >= 0) (void)ChannelDestroy(app.event_channel);
shutdown_log:
    if (tlog_shutdown() && !result) result = EIO;
    printf("TELEMETRY_STOP result=%d\n", result);
    return result ? 1 : 0;
}
