#include "flood_msg.h"
#include "flood_cfg.h"
#include "crc32.h"
#include "rt_util.h"
#include "../test_assert.h"
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    int channel;
    int pulse_coid;
    int server;
    struct sigevent event;
} subscriber_t;

static void pause_ms(long ms)
{
    struct timespec delay = {ms / 1000, (ms % 1000) * 1000000L};
    while (nanosleep(&delay, &delay) == -1) assert(errno == EINTR);
}

static int independent_connection(int coid)
{
    struct _server_info server_info;
    assert(ConnectServerInfo(0, coid, &server_info) >= 0);
    return ConnectAttach(server_info.nd, server_info.pid, server_info.chid,
                         _NTO_SIDE_CHANNEL, _NTO_COF_NOSHARE);
}

static void subscribe(subscriber_t *subscriber, uint32_t seq, int expected)
{
    if (subscriber->server < 0) {
        subscriber->channel = ChannelCreate(0);
        assert(subscriber->channel >= 0);
        subscriber->pulse_coid = ConnectAttach(0, 0, subscriber->channel,
                                                _NTO_SIDE_CHANNEL, 0);
        assert(subscriber->pulse_coid >= 0);
        subscriber->server = name_open(BROKER_NAME, 0);
        assert(subscriber->server >= 0);
        int independent = independent_connection(subscriber->server);
        assert(independent >= 0);
        assert(!ConnectDetach(subscriber->server));
        subscriber->server = independent;
        SIGEV_PULSE_INIT(&subscriber->event, subscriber->pulse_coid, 10,
                         PULSE_ANOMALY, 0);
        SIGEV_MAKE_UPDATEABLE(&subscriber->event);
        assert(!MsgRegisterEvent(&subscriber->event, subscriber->server));
    }

    flood_subscribe_msg_t message = {0};
    message.h = (flood_hdr_t){.type = FLOOD_MSG_TYPE, .version = 1,
        .kind = MSG_SUBSCRIBE, .src_id = SRC_TELEMETRY, .seq = seq,
        .token = 0x735433, .len = sizeof(message.event)};
    message.event = subscriber->event;
    assert(!rt_now_ns(&message.h.ts_ns));
    assert(!flood_message_crc(&message.h, &message.event,
                              sizeof(message.event), &message.h.crc));
    flood_reply_t reply = {0};
    int rc = MsgSend(subscriber->server, &message, sizeof(message),
                     &reply, sizeof(reply));
    int actual = rc == -1 ? errno : reply.status;
    printf("CASE subscribe_seq_%u expected=%d actual=%d %s\n", seq,
           expected, actual, actual == expected ? "PASS" : "FAIL");
    assert(actual == expected);
}

static int send_record(int coid, uint32_t seq, int level, int risk, int fault)
{
    flood_sensor_msg_t message = {0};
    message.h = (flood_hdr_t){.type = FLOOD_MSG_TYPE, .version = 1,
        .kind = MSG_SENSOR, .src_id = SRC_SENSOR, .seq = seq,
        .token = 0x735431, .len = sizeof(message.rec)};
    assert(!rt_now_ns(&message.h.ts_ns));
    message.rec = (sensor_rec_t){.sample_ts_ns = message.h.ts_ns,
        .seq = seq, .level_mm = level, .risk = (uint8_t)risk};
    if (fault == 1) message.h.token = 0;
    if (fault == 2) message.rec.sample_ts_ns -= STALE_NS + 1000000ULL;
    assert(!flood_message_crc(&message.h, &message.rec,
                              sizeof(message.rec), &message.h.crc));
    flood_reply_t reply = {0};
    assert(!MsgSend(coid, &message, sizeof(message), &reply, sizeof(reply)));
    printf("CASE record_seq_%u expected_fault=%d actual=%d\n", seq,
           fault, reply.status);
    if (fault == 1) assert(reply.status == E_TOKEN);
    else if (fault == 2) assert(reply.status == E_STALE);
    else if (fault == 3) assert(reply.status == -5); /* E_REPLAY */
    else assert(reply.status == 0 && reply.seq_ack == seq);
    return reply.status;
}

static void anomaly_pair(int coid, uint32_t seq, int level, int reverse)
{
    uint64_t packed = ((uint64_t)seq << 32) | (uint32_t)level;
    long payload;
    assert(sizeof(payload) == sizeof(packed));
    memcpy(&payload, &packed, sizeof(payload));
    if (reverse) {
        assert(!MsgSendPulse(coid, 10, PULSE_ANOMALY, level));
        assert(!MsgSendPulse(coid, 10, PULSE_ANOMALY_SEQ, payload));
    } else {
        assert(!MsgSendPulse(coid, 10, PULSE_ANOMALY_SEQ, payload));
        assert(!MsgSendPulse(coid, 10, PULSE_ANOMALY, level));
    }
}

static void expect_pulse(subscriber_t *subscriber, int expected, int value)
{
    uint64_t timeout = expected ? 1000000000ULL : 80000000ULL;
    assert(!TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL,
                         &timeout, NULL));
    struct _pulse pulse;
    int rc = MsgReceivePulse(subscriber->channel, &pulse, sizeof(pulse), NULL);
    if (expected) {
        assert(!rc && pulse.code == PULSE_ANOMALY &&
               pulse.value.sival_int == value);
    } else {
        assert(rc == -1 && errno == ETIMEDOUT);
    }
    printf("CASE notification expected=%d value=%d actual=%s PASS\n",
           expected, value, expected ? "pulse" : "no_pulse");
}

typedef struct {
    int coid;
    uint32_t seq;
    int status;
} race_request_t;

static void *send_duplicate_race(void *argument)
{
    race_request_t *request = argument;
    flood_sensor_msg_t message = {0};
    flood_reply_t reply = {0};

    message.h = (flood_hdr_t){.type = FLOOD_MSG_TYPE, .version = 1,
        .kind = MSG_SENSOR, .src_id = SRC_SENSOR, .seq = request->seq,
        .token = 0x735431, .len = sizeof(message.rec)};
    assert(!rt_now_ns(&message.h.ts_ns));
    message.rec = (sensor_rec_t){.sample_ts_ns = message.h.ts_ns,
        .seq = request->seq, .level_mm = 4005, .risk = 3};
    assert(!flood_message_crc(&message.h, &message.rec,
                              sizeof(message.rec), &message.h.crc));
    assert(!MsgSend(request->coid, &message, sizeof(message), &reply,
                    sizeof(reply)));
    request->status = reply.status;
    return NULL;
}

static void unauthorized_subscribe(subscriber_t *subscriber)
{
    flood_subscribe_msg_t message = {0};
    flood_reply_t reply = {0};

    message.h = (flood_hdr_t){.type = FLOOD_MSG_TYPE, .version = 1,
        .kind = MSG_SUBSCRIBE, .src_id = SRC_ACTUATOR, .seq = 1,
        .token = 0x735432, .len = sizeof(message.event)};
    message.event = subscriber->event;
    assert(!rt_now_ns(&message.h.ts_ns));
    assert(!flood_message_crc(&message.h, &message.event,
                              sizeof(message.event), &message.h.crc));
    assert(!MsgSend(subscriber->server, &message, sizeof(message), &reply,
                    sizeof(reply)));
    assert(reply.status == E_POLICY);
    puts("CASE unauthorized_subscription expected=E_POLICY actual=E_POLICY PASS");
}

static void close_subscriber(subscriber_t *subscriber)
{
    assert(!MsgUnregisterEvent(&subscriber->event));
    assert(!ConnectDetach(subscriber->server));
    assert(!ConnectDetach(subscriber->pulse_coid));
    assert(!ChannelDestroy(subscriber->channel));
    subscriber->server = -1;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    assert(!rt_set_sched(SCHED_FIFO, 10));
    subscriber_t subscribers[9];
    memset(subscribers, 0, sizeof(subscribers));
    for (int i = 0; i < 9; ++i) subscribers[i].server = -1;
    subscribe(&subscribers[0], 1, 0);

    if (argc > 1 && !strcmp(argv[1], "hold")) {
        puts("SUBSCRIBER_READY");
        for (int i = 0; i < 300; ++i) pause_ms(100);
        return 0;
    }

    int sensor = name_open(BROKER_NAME, 0);
    assert(sensor >= 0);
    int other = independent_connection(sensor);
    assert(other >= 0);
    unauthorized_subscribe(&subscribers[0]);
    assert(!MsgSendPulse(sensor, 10, PULSE_ANOMALY, 2450));
    assert(!MsgSendPulse(sensor, 10, PULSE_ANOMALY, 2450));
    expect_pulse(&subscribers[0], 0, 0);

    /* The first accepted elevated state is itself an escalation. */
    send_record(sensor, 1, 1000, 1, 0);
    expect_pulse(&subscribers[0], 1, 1000);

    /* A valid 200 mm rapid rise, with risk unchanged, notifies after the
       exact accepted sample is already in broker state. */
    send_record(sensor, 2, 1200, 1, 0);
    anomaly_pair(sensor, 2, 1200, 0);
    expect_pulse(&subscribers[0], 1, 1200);
    expect_pulse(&subscribers[0], 0, 0);

    /* An accepted risk escalation remains sufficient without anomaly marks. */
    send_record(sensor, 3, 1300, 2, 0);
    expect_pulse(&subscribers[0], 1, 1300);

    /* Risk escalation and anomaly marks for one sample coalesce to one pulse. */
    send_record(sensor, 4, 3000, 3, 0);
    expect_pulse(&subscribers[0], 1, 3000);
    anomaly_pair(sensor, 4, 3000, 0);
    expect_pulse(&subscribers[0], 0, 0);

    /* Pulses may precede acceptance, and the two pulse codes may be reversed. */
    anomaly_pair(sensor, 5, 1400, 0);
    send_record(sensor, 5, 1400, 3, 0);
    expect_pulse(&subscribers[0], 1, 1400);
    send_record(sensor, 6, 1500, 3, 0);
    anomaly_pair(sensor, 6, 1500, 1);
    expect_pulse(&subscribers[0], 1, 1500);

    /* A different sequence or a different connection cannot authenticate a
       valid record. */
    anomaly_pair(sensor, 99, 1600, 0);
    send_record(sensor, 7, 1600, 3, 0);
    expect_pulse(&subscribers[0], 0, 0);
    anomaly_pair(other, 8, 1700, 0);
    send_record(sensor, 8, 1700, 3, 0);
    expect_pulse(&subscribers[0], 0, 0);
    anomaly_pair(other, 7, 1600, 0);
    (void)send_record(other, 7, 1600, 3, 3);
    anomaly_pair(other, 7, 1600, 0);
    expect_pulse(&subscribers[0], 0, 0);

    anomaly_pair(sensor, 9, 1800, 0);
    (void)send_record(sensor, 9, 1800, 3, 1);
    expect_pulse(&subscribers[0], 0, 0);
    send_record(sensor, 9, 1800, 3, 0);
    expect_pulse(&subscribers[0], 0, 0);

    anomaly_pair(sensor, 10, 1900, 0);
    (void)send_record(sensor, 10, 1900, 3, 2);
    expect_pulse(&subscribers[0], 0, 0);
    send_record(sensor, 10, 1900, 3, 0);
    expect_pulse(&subscribers[0], 0, 0);

    send_record(sensor, 11, 1900, 3, 0);
    expect_pulse(&subscribers[0], 0, 0);
    (void)send_record(sensor, 11, 1900, 3, 3);
    anomaly_pair(sensor, 11, 1900, 0);
    /* A replay cannot revoke the earlier accepted exact record. */
    expect_pulse(&subscribers[0], 1, 1900);

    anomaly_pair(other, 12, 2000, 0);
    assert(!ConnectDetach(other));
    pause_ms(100);
    send_record(sensor, 12, 2000, 3, 0);
    expect_pulse(&subscribers[0], 0, 0);

    anomaly_pair(sensor, 13, 2100, 0);
    pause_ms(600);
    send_record(sensor, 13, 2100, 3, 0);
    expect_pulse(&subscribers[0], 0, 0);

    subscribe(&subscribers[0], 2, 0);
    send_record(sensor, 14, 3002, 4, 0);
    expect_pulse(&subscribers[0], 1, 3002);
    send_record(sensor, 15, 3003, 4, 0);
    expect_pulse(&subscribers[0], 0, 0);
    send_record(sensor, 16, 3004, 3, 0);
    expect_pulse(&subscribers[0], 1, 3004);
    send_record(sensor, 17, 3005, 0, 0);
    expect_pulse(&subscribers[0], 0, 0);

    /* Two independent connections race on one sequence. Exactly one record
       commits and only that accepted transition generates a notification. */
    race_request_t first = {independent_connection(sensor), 18u, 99};
    race_request_t second = {independent_connection(sensor), 18u, 99};
    pthread_t first_thread;
    pthread_t second_thread;
    assert(first.coid >= 0 && second.coid >= 0);
    assert(!pthread_create(&first_thread, NULL, send_duplicate_race, &first));
    assert(!pthread_create(&second_thread, NULL, send_duplicate_race, &second));
    assert(!pthread_join(first_thread, NULL));
    assert(!pthread_join(second_thread, NULL));
    assert((first.status == 0 && second.status == -5) ||
           (second.status == 0 && first.status == -5));
    expect_pulse(&subscribers[0], 1, 4005);
    assert(!name_close(first.coid));
    assert(!name_close(second.coid));
    send_record(sensor, 19, 4006, 3, 0);
    expect_pulse(&subscribers[0], 0, 0);
    pause_ms(600);
    anomaly_pair(sensor, 19, 4006, 0);
    expect_pulse(&subscribers[0], 0, 0);

    for (int i = 1; i < 8; ++i) {
        subscribe(&subscribers[i], (uint32_t)i + 2, 0);
    }
    subscribe(&subscribers[8], 10, ENOSPC);
    close_subscriber(&subscribers[1]);
    pause_ms(100);
    subscribe(&subscribers[8], 10, 0);
    for (int i = 0; i < 9; ++i) {
        if (subscribers[i].server >= 0) close_subscriber(&subscribers[i]);
    }
    assert(!name_close(sensor));
    puts("PASS sequence-correlated events, replay/reject isolation, deduplication, bounded subscriptions and disconnect cleanup");
    return 0;
}
