#include "flood_cfg.h"
#include "crc32.h"
#include "flood_msg.h"
#include "rt_util.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/stat.h>

#ifndef FLOOD_TOKEN_TELEMETRY
#error "Set FLOOD_TOKEN_TELEMETRY to the group's configured demonstration token"
#endif

#define BROKER_PATH "/dev/name/local/" BROKER_NAME
#define SEND_TIMEOUT_NS 500000000ULL
#define WAIT_RETRY_NS 500000000ULL

typedef struct {
    int channel;
    int pulse_coid;
    int broker_coid;
    int event_registered;
    int ever_connected;
    uint32_t sequence;
    uint32_t interval_ms;
    uint32_t duration_s;
    unsigned transport_errors;
    unsigned reconnects;
    unsigned anomaly_count;
    int have_anomaly;
    int32_t anomaly_level_mm;
    struct sigevent event;
} monitor_t;

static volatile sig_atomic_t stopping;

static void on_signal(int signal_number)
{
    (void)signal_number;
    stopping = 1;
}

static int parse_number(const char *text, uint32_t limit, uint32_t *value)
{
    char *end = NULL;
    errno = 0;
    unsigned long parsed = strtoul(text, &end, 10);
    if (errno || !text[0] || !end || *end || parsed > limit) return -1;
    *value = (uint32_t)parsed;
    return 0;
}

static int next_sequence(monitor_t *monitor, uint32_t *sequence)
{
    if (monitor->sequence == UINT32_MAX) return -1;
    *sequence = ++monitor->sequence;
    return 0;
}

static int begin_send(void)
{
    uint64_t timeout = SEND_TIMEOUT_NS;
    return TimerTimeout(CLOCK_MONOTONIC,
                       _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                       NULL, &timeout, NULL);
}

static int make_header(monitor_t *monitor, uint16_t kind, uint32_t payload_len,
                       flood_hdr_t *header)
{
    memset(header, 0, sizeof(*header));
    header->type = FLOOD_MSG_TYPE;
    header->version = FLOOD_VERSION;
    header->kind = kind;
    header->src_id = SRC_TELEMETRY;
    header->token = FLOOD_TOKEN_TELEMETRY;
    header->len = payload_len;
    if (next_sequence(monitor, &header->seq) || rt_now_ns(&header->ts_ns))
        return -1;
    return 0;
}

static void close_broker(monitor_t *monitor)
{
    if (monitor->event_registered) {
        (void)MsgUnregisterEvent(&monitor->event);
        monitor->event_registered = 0;
    }
    if (monitor->broker_coid >= 0) {
        (void)name_close(monitor->broker_coid);
        monitor->broker_coid = -1;
    }
}

static int attach_broker(monitor_t *monitor)
{
    struct stat service;
    if (stat(BROKER_PATH, &service) == -1) return errno;

    int connection = name_open(BROKER_NAME, 0);
    if (connection == -1) return errno;
    monitor->broker_coid = connection;

    if (MsgRegisterEvent(&monitor->event, connection) == -1) {
        int error = errno;
        close_broker(monitor);
        return error;
    }
    monitor->event_registered = 1;

    flood_subscribe_msg_t request;
    memset(&request, 0, sizeof(request));
    if (make_header(monitor, MSG_SUBSCRIBE, sizeof(request.event),
                    &request.h) == -1) {
        close_broker(monitor);
        return EOVERFLOW;
    }
    request.event = monitor->event;
    if (flood_message_crc(&request.h, &request.event, sizeof(request.event),
                          &request.h.crc)) {
        close_broker(monitor);
        return EIO;
    }

    flood_reply_t reply;
    memset(&reply, 0, sizeof(reply));
    if (begin_send() == -1 ||
        MsgSend(connection, &request, sizeof(request), &reply, sizeof(reply))
            == -1) {
        int error = errno;
        close_broker(monitor);
        return error;
    }
    if (reply.status != 0) {
        int status = reply.status;
        close_broker(monitor);
        return status < 0 ? -status : status;
    }

    printf("BROKER_STATUS=CONNECTED service=%s subscription=READY seq=%u\n",
           BROKER_PATH, request.h.seq);
    fflush(stdout);
    return 0;
}

static const char *risk_name(uint8_t risk)
{
    static const char *const names[] = {
        "NORMAL", "ADVISORY", "WARNING", "CRITICAL", "DEGRADED"
    };
    return risk < sizeof(names) / sizeof(names[0]) ? names[risk] : "INVALID";
}

static void quality_text(uint16_t quality, char *text, size_t capacity)
{
    static const char *const names[] = {
        "STALE", "OUT_OF_RANGE", "INJECTED_NOISE", "MISSING"
    };
    size_t used = 0;
    text[0] = '\0';
    for (unsigned bit = 0; bit < 4; ++bit) {
        if (!(quality & (uint16_t)(1u << bit))) continue;
        int n = snprintf(text + used, capacity - used, "%s%s",
                         used ? "|" : "", names[bit]);
        if (n < 0 || (size_t)n >= capacity - used) break;
        used += (size_t)n;
    }
    if (!used) (void)snprintf(text, capacity, "NONE");
}

static void print_snapshot(monitor_t *monitor,
                           const flood_telemetry_reply_t *snapshot)
{
    uint64_t now = 0;
    const sensor_rec_t *sensor = &snapshot->latest_sensor;
    const char *freshness = "NO DATA";
    uint64_t age = 0;
    if (snapshot->has_sensor) {
        if (rt_now_ns(&now) || sensor->sample_ts_ns == 0 ||
            sensor->sample_ts_ns > now) {
            freshness = "STALE DATA";
        } else {
            age = now - sensor->sample_ts_ns;
            freshness = age <= STALE_NS ? "FRESH" : "STALE DATA";
        }
    }

    char quality[80];
    quality_text(sensor->quality, quality, sizeof(quality));
    if (!snapshot->has_sensor) {
        printf("MONITOR_SNAPSHOT status=%s broker=CONNECTED accepted_messages=%llu rejected_messages=%llu ",
               freshness, (unsigned long long)snapshot->accepted,
               (unsigned long long)snapshot->rejected);
    } else {
        int temperature = sensor->temp_dc;
        unsigned magnitude = (unsigned)(temperature < 0 ? -temperature : temperature);
        printf("MONITOR_SNAPSHOT status=%s sample_seq=%u sample_ts_ns=%llu age_ms=%llu "
               "water_level_mm=%d rainfall_um_h=%d flow_mlps=%d temperature_c=%s%u.%u "
               "humidity_pct=%u.%u risk=%s quality=%s accepted_messages=%llu rejected_messages=%llu ",
               freshness, sensor->seq,
               (unsigned long long)sensor->sample_ts_ns,
               (unsigned long long)(age / 1000000ULL), sensor->level_mm,
               sensor->rain_um_h, sensor->flow_mlps,
               temperature < 0 ? "-" : "", magnitude / 10u, magnitude % 10u,
               sensor->hum_dpct / 10u, sensor->hum_dpct % 10u,
               risk_name(sensor->risk), quality,
               (unsigned long long)snapshot->accepted,
               (unsigned long long)snapshot->rejected);
    }
    printf("rejections=[E_VERSION:%llu,E_LEN:%llu,E_CRC:%llu,E_TOKEN:%llu,"
           "E_REPLAY:%llu,E_STALE:%llu,E_RANGE:%llu,E_POLICY:%llu] ",
           (unsigned long long)snapshot->rejected_by_code[0],
           (unsigned long long)snapshot->rejected_by_code[1],
           (unsigned long long)snapshot->rejected_by_code[2],
           (unsigned long long)snapshot->rejected_by_code[3],
           (unsigned long long)snapshot->rejected_by_code[4],
           (unsigned long long)snapshot->rejected_by_code[5],
           (unsigned long long)snapshot->rejected_by_code[6],
           (unsigned long long)snapshot->rejected_by_code[7]);
    if (monitor->have_anomaly)
        printf("latest_anomaly_water_mm=%d anomaly_events=%u ",
               monitor->anomaly_level_mm, monitor->anomaly_count);
    else
        printf("latest_anomaly=none anomaly_events=0 ");
    printf("transport_errors=%u reconnects=%u connection=CONNECTED\n",
           monitor->transport_errors, monitor->reconnects);
    fflush(stdout);
}

static int query_snapshot(monitor_t *monitor)
{
    flood_hdr_t request;
    if (make_header(monitor, MSG_TELEMETRY_REQ, 0, &request) == -1)
        return EOVERFLOW;
    if (flood_message_crc(&request, NULL, 0, &request.crc)) return EIO;

    flood_telemetry_reply_t reply;
    memset(&reply, 0, sizeof(reply));
    if (begin_send() == -1 ||
        MsgSend(monitor->broker_coid, &request, sizeof(request),
                &reply, sizeof(reply)) == -1)
        return errno;
    if (reply.reply.status != 0) {
        printf("MONITOR_APPLICATION_REJECTION status=%d seq=%u\n",
               reply.reply.status, request.seq);
        fflush(stdout);
        return 0;
    }
    if (reply.snapshot_version != 1 ||
        reply.snapshot_bytes != sizeof(reply)) return EPROTO;

    print_snapshot(monitor, &reply);
    return 0;
}

static int wait_for_event(monitor_t *monitor, uint64_t wait_ns)
{
    uint64_t timeout = wait_ns;
    if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL,
                     &timeout, NULL) == -1) return errno;
    struct _pulse pulse;
    int rc = MsgReceivePulse(monitor->channel, &pulse, sizeof(pulse), NULL);
    if (rc == -1) return errno == ETIMEDOUT || errno == EINTR ? 0 : errno;
    if (pulse.code == PULSE_ANOMALY) {
        monitor->have_anomaly = 1;
        monitor->anomaly_level_mm = pulse.value.sival_int;
        ++monitor->anomaly_count;
        printf("MONITOR_EVENT code=PULSE_ANOMALY water_level_mm=%d received=%u\n",
               monitor->anomaly_level_mm, monitor->anomaly_count);
        fflush(stdout);
    } else {
        printf("MONITOR_EVENT ignored_code=%d\n", pulse.code);
        fflush(stdout);
    }
    return 0;
}

int main(int argc, char **argv)
{
    monitor_t monitor;
    memset(&monitor, 0, sizeof(monitor));
    monitor.channel = -1;
    monitor.pulse_coid = -1;
    monitor.broker_coid = -1;
    monitor.interval_ms = 1000;
    monitor.duration_s = 60;

    for (int i = 1; i < argc; ++i) {
        if (!strncmp(argv[i], "--duration=", 11)) {
            if (parse_number(argv[i] + 11, 3600, &monitor.duration_s) ||
                monitor.duration_s == 0) {
                fprintf(stderr, "invalid --duration (1..3600 seconds)\n");
                return 2;
            }
        } else if (!strncmp(argv[i], "--interval-ms=", 14)) {
            if (parse_number(argv[i] + 14, 60000, &monitor.interval_ms) ||
                monitor.interval_ms < 250) {
                fprintf(stderr, "invalid --interval-ms (250..60000)\n");
                return 2;
            }
        } else {
            fprintf(stderr, "usage: p3_monitor [--duration=1..3600] [--interval-ms=250..60000]\n");
            return 2;
        }
    }

    (void)signal(SIGINT, on_signal);
    (void)signal(SIGTERM, on_signal);
    monitor.channel = ChannelCreate(0);
    if (monitor.channel == -1) { perror("ChannelCreate"); return 1; }
    monitor.pulse_coid = ConnectAttach(0, 0, monitor.channel,
                                       _NTO_SIDE_CHANNEL, 0);
    if (monitor.pulse_coid == -1) {
        perror("ConnectAttach");
        (void)ChannelDestroy(monitor.channel);
        return 1;
    }
    memset(&monitor.event, 0, sizeof(monitor.event));
    SIGEV_PULSE_INIT(&monitor.event, monitor.pulse_coid, PRIO_TELEMETRY,
                     PULSE_ANOMALY, 0);
    SIGEV_MAKE_UPDATEABLE(&monitor.event);

    uint64_t now = 0;
    if (rt_now_ns(&now)) {
        fprintf(stderr, "CLOCK_MONOTONIC unavailable\n");
        close_broker(&monitor);
        if (monitor.pulse_coid >= 0) (void)ConnectDetach(monitor.pulse_coid);
        if (monitor.channel >= 0) (void)ChannelDestroy(monitor.channel);
        return 1;
    }
    uint64_t end = now + (uint64_t)monitor.duration_s * 1000000000ULL;
    uint64_t next_query = now;
    printf("P3_DIAGNOSTIC_MONITOR duration_s=%u interval_ms=%u uses_native_qnx_ipc=1\n",
           monitor.duration_s, monitor.interval_ms);

    while (!stopping) {
        if (rt_now_ns(&now)) { fprintf(stderr, "CLOCK_MONOTONIC failed\n"); break; }
        if (now >= end) break;

        if (monitor.broker_coid == -1) {
            int error = attach_broker(&monitor);
            if (!error) {
                if (monitor.ever_connected) ++monitor.reconnects;
                monitor.ever_connected = 1;
                next_query = now;
            } else {
                printf("BROKER_STATUS=DISCONNECTED error=%d reconnect=scheduled transport_errors=%u\n",
                       error, monitor.transport_errors);
                fflush(stdout);
                if (wait_for_event(&monitor, WAIT_RETRY_NS)) break;
                continue;
            }
        }

        if (now >= next_query) {
            int error = query_snapshot(&monitor);
            if (error) {
                ++monitor.transport_errors;
                printf("BROKER_STATUS=DISCONNECTED error=%d reconnect=scheduled transport_errors=%u\n",
                       error, monitor.transport_errors);
                fflush(stdout);
                close_broker(&monitor);
                continue;
            }
            next_query = now + (uint64_t)monitor.interval_ms * 1000000ULL;
            continue;
        }

        uint64_t wait_ns = next_query - now;
        if (wait_ns > end - now) wait_ns = end - now;
        if (wait_for_event(&monitor, wait_ns)) {
            ++monitor.transport_errors;
            close_broker(&monitor);
        }
    }

    close_broker(&monitor);
    if (monitor.pulse_coid >= 0) (void)ConnectDetach(monitor.pulse_coid);
    if (monitor.channel >= 0) (void)ChannelDestroy(monitor.channel);
    printf("P3_MONITOR_STOP transport_errors=%u reconnects=%u anomaly_events=%u\n",
           monitor.transport_errors, monitor.reconnects,
           monitor.anomaly_count);
    return 0;
}
