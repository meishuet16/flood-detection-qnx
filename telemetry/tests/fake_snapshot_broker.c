#include "crc32.h"
#include "flood_cfg.h"
#include "rt_util.h"

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>

#ifndef FLOOD_TOKEN_TELEMETRY
#error "Build the fake broker with the same FLOOD_TOKEN_TELEMETRY as P4"
#endif

static volatile sig_atomic_t stopping;
static uint32_t telemetry_high_seq;
static uint32_t sensor_seq;
static uint64_t accepted_count;
static rcvid_t subscriber_rcvid = -1;
static struct sigevent subscriber_event;
static int anomaly_sent;

static void stop_signal(int signal_number)
{
    (void)signal_number;
    stopping = 1;
}

static int send_ack(rcvid_t rcvid, int32_t status, uint32_t sequence)
{
    flood_reply_t reply = {.status = status, .seq_ack = status ? 0u : sequence};
    return MsgReply(rcvid, 0, &reply, sizeof(reply)) == -1 ? -errno : 0;
}

static int reject(rcvid_t rcvid, int32_t status)
{
    return send_ack(rcvid, status, 0u);
}

static int valid_header(const flood_hdr_t *header, const void *payload,
                        size_t payload_size)
{
    uint32_t actual_crc = 0;
    if (header->type != FLOOD_MSG_TYPE || header->version != FLOOD_VERSION ||
        header->src_id != SRC_TELEMETRY ||
        header->token != (uint32_t)FLOOD_TOKEN_TELEMETRY ||
        header->len != payload_size || header->seq <= telemetry_high_seq)
        return 0;
    if (flood_message_crc(header, payload, payload_size, &actual_crc) != 0 ||
        actual_crc != header->crc)
        return 0;
    return 1;
}

static int fill_snapshot(const flood_hdr_t *request,
                         flood_telemetry_reply_t *snapshot)
{
    uint64_t now = 0;
    if (rt_now_ns(&now)) return -EIO;
    ++sensor_seq;
    ++accepted_count;
    int32_t level = 1000 + (int32_t)((sensor_seq % 200u) * 25u);
    uint8_t risk = level >= LVL_CRITICAL_MM ? 3u :
                   level >= LVL_WARNING_MM ? 2u :
                   level >= LVL_ADVISORY_MM ? 1u : 0u;
    *snapshot = (flood_telemetry_reply_t){0};
    snapshot->reply = (flood_reply_t){.status = 0, .seq_ack = request->seq};
    snapshot->snapshot_version = 1u;
    snapshot->snapshot_bytes = sizeof(*snapshot);
    snapshot->snapshot_ts_ns = now;
    snapshot->has_sensor = 1u;
    snapshot->latest_sensor = (sensor_rec_t){
        .sample_ts_ns = now,
        .seq = sensor_seq,
        .level_mm = level,
        .rain_um_h = 12000,
        .flow_mlps = 800,
        .temp_dc = 240,
        .hum_dpct = 650,
        .quality = 0u,
        .risk = risk,
        .pad = 0u
    };
    snapshot->high_seq[0] = sensor_seq;
    snapshot->high_seq[2] = request->seq;
    snapshot->accepted = accepted_count;
    return 0;
}

static int deliver_fake_anomaly(int32_t level_mm)
{
    if (subscriber_rcvid < 0 || anomaly_sent) return 0;
    struct sigevent event = subscriber_event;
    event.sigev_value.sival_int = level_mm;
    if (MsgDeliverEvent(subscriber_rcvid, &event) == -1) return -errno;
    anomaly_sent = 1;
    puts("FAKE_BROKER_ANOMALY_SENT");
    fflush(stdout);
    return 0;
}

int main(void)
{
    union {
        struct _pulse pulse;
        uint16_t type;
        unsigned char bytes[sizeof(flood_subscribe_msg_t)];
    } request;
    struct _msg_info info;
    struct sigaction action;
    name_attach_t *service;
    int result = 0;

    memset(&action, 0, sizeof(action));
    action.sa_handler = stop_signal;
    (void)sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) return 1;

    service = name_attach(NULL, BROKER_NAME, 0);
    if (!service) {
        perror("fake snapshot broker name_attach");
        return 1;
    }
    puts("FAKE_BROKER_READY name=flood_broker");
    fflush(stdout);

    while (!stopping) {
        memset(&request, 0, sizeof(request));
        memset(&info, 0, sizeof(info));
        rcvid_t rcvid = MsgReceive(service->chid, &request,
                                   sizeof(request.bytes), &info);
        if (rcvid == -1) {
            if (errno == EINTR) continue;
            perror("fake snapshot broker MsgReceive");
            result = 1;
            break;
        }
        if (rcvid == 0) continue;

        if (info.msglen < (ssize_t)sizeof(uint16_t)) {
            (void)reject(rcvid, E_LEN);
            continue;
        }
        if (request.type <= _IO_MAX) {
            if (MsgReply(rcvid, 0, NULL, 0) == -1) result = 1;
            continue;
        }
        if (info.msglen < (ssize_t)sizeof(flood_hdr_t)) {
            (void)reject(rcvid, E_LEN);
            continue;
        }

        flood_hdr_t header;
        memcpy(&header, request.bytes, sizeof(header));
        size_t payload_size = (size_t)info.msglen - sizeof(header);
        const unsigned char *payload = request.bytes + sizeof(header);
        if (payload_size > sizeof(request.bytes) - sizeof(header) ||
            !valid_header(&header, payload, payload_size)) {
            (void)reject(rcvid, E_CRC);
            continue;
        }
        if (header.kind == MSG_SUBSCRIBE &&
            payload_size == sizeof(struct sigevent)) {
            telemetry_high_seq = header.seq;
            ++accepted_count;
            subscriber_rcvid = rcvid;
            memcpy(&subscriber_event, payload, sizeof(subscriber_event));
            if (send_ack(rcvid, 0, header.seq) != 0) result = 1;
            puts("FAKE_BROKER_SUBSCRIBED");
            fflush(stdout);
        } else if (header.kind == MSG_TELEMETRY_REQ && payload_size == 0u) {
            flood_telemetry_reply_t snapshot;
            telemetry_high_seq = header.seq;
            if (fill_snapshot(&header, &snapshot) != 0 ||
                MsgReply(rcvid, 0, &snapshot, sizeof(snapshot)) == -1) {
                result = 1;
                break;
            }
            if (deliver_fake_anomaly(snapshot.latest_sensor.level_mm) != 0)
                puts("FAKE_BROKER_ANOMALY_DELIVERY_FAILED");
        } else {
            (void)reject(rcvid, ENOTSUP);
        }
    }

    if (name_detach(service, 0) == -1) result = 1;
    printf("FAKE_BROKER_STOP result=%d queries=%u accepted=%llu\n",
           result, sensor_seq, (unsigned long long)accepted_count);
    return result;
}
