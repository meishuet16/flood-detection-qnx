#include "flood_msg.h"
#include "flood_cfg.h"
#include "crc32.h"
#include "rt_util.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    int channel;
    int pulse_coid;
    int server;
    int registered;
    struct sigevent event;
} test_client_t;

static void wait_file(const char *directory, const char *name)
{
    char path[512];
    int n = snprintf(path, sizeof(path), "%s/%s", directory, name);
    assert(n >= 0 && (size_t)n < sizeof(path));
    const struct timespec tick = {0, 1000000L};
    for (unsigned i = 0; i < 3000u; ++i) {
        if (access(path, F_OK) == 0) return;
        while (nanosleep(&tick, NULL) == -1) assert(errno == EINTR);
    }
    fprintf(stderr, "timed out waiting for %s\n", path);
    abort();
}

static void open_event_channel(test_client_t *client)
{
    memset(client, 0, sizeof(*client));
    client->server = -1;
    client->channel = ChannelCreate(0);
    assert(client->channel >= 0);
    client->pulse_coid = ConnectAttach(0, getpid(), client->channel,
                                       _NTO_SIDE_CHANNEL, 0);
    assert(client->pulse_coid >= 0);
}

static void connect_server(test_client_t *client)
{
    client->server = name_open(BROKER_NAME, 0);
    assert(client->server >= 0);
}

static void register_event(test_client_t *client)
{
    SIGEV_PULSE_INIT(&client->event, client->pulse_coid, 10,
                     PULSE_ANOMALY, 0);
    SIGEV_MAKE_UPDATEABLE(&client->event);
    assert(!MsgRegisterEvent(&client->event, client->server));
    client->registered = 1;
}

static int subscribe_status(test_client_t *client, uint32_t sequence)
{
    flood_subscribe_msg_t request = {0};
    request.h = (flood_hdr_t){.type = FLOOD_MSG_TYPE, .version = FLOOD_VERSION,
        .kind = MSG_SUBSCRIBE, .src_id = SRC_TELEMETRY, .seq = sequence,
        .token = 0x735433, .len = sizeof(request.event)};
    request.event = client->event;
    assert(!rt_now_ns(&request.h.ts_ns));
    assert(!flood_message_crc(&request.h, &request.event,
                              sizeof(request.event), &request.h.crc));
    flood_reply_t reply = {0};
    if (MsgSend(client->server, &request, sizeof(request),
                &reply, sizeof(reply)) == -1) return errno;
    assert(reply.status == 0 && reply.seq_ack == sequence);
    return 0;
}

static void subscribe(test_client_t *client, uint32_t sequence)
{
    assert(subscribe_status(client, sequence) == 0);
}

static void send_sensor(int server, uint32_t sequence, int level, int risk)
{
    flood_sensor_msg_t request = {0};
    request.h = (flood_hdr_t){.type = FLOOD_MSG_TYPE, .version = FLOOD_VERSION,
        .kind = MSG_SENSOR, .src_id = SRC_SENSOR, .seq = sequence,
        .token = 0x735431, .len = sizeof(request.rec)};
    assert(!rt_now_ns(&request.h.ts_ns));
    request.rec = (sensor_rec_t){.sample_ts_ns = request.h.ts_ns,
        .seq = sequence, .level_mm = level, .risk = (uint8_t)risk};
    assert(!flood_message_crc(&request.h, &request.rec,
                              sizeof(request.rec), &request.h.crc));
    flood_reply_t reply = {0};
    assert(!MsgSend(server, &request, sizeof(request), &reply, sizeof(reply)));
    assert(reply.status == 0 && reply.seq_ack == sequence);
}

static void send_anomaly_marker(int server, uint32_t sequence, int level)
{
    uint64_t packed = ((uint64_t)sequence << 32) | (uint32_t)level;
    long value;
    assert(sizeof(value) == sizeof(packed));
    memcpy(&value, &packed, sizeof(value));
    assert(!MsgSendPulse(server, 10, PULSE_ANOMALY, level));
    assert(!MsgSendPulse(server, 10, PULSE_ANOMALY_SEQ, value));
}

static void expect_level(test_client_t *client, int expected)
{
    uint64_t timeout = 2000000000ULL;
    assert(!TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL,
                         &timeout, NULL));
    struct _pulse pulse;
    assert(MsgReceivePulse(client->channel, &pulse, sizeof(pulse), NULL) == 0);
    printf("EVENT_RECEIVED expected=%d code=%d actual=%d\n", expected,
           pulse.code, pulse.value.sival_int);
    fflush(stdout);
    assert(pulse.code == PULSE_ANOMALY && pulse.value.sival_int == expected);
}

static void close_client(test_client_t *client)
{
    if (client->registered) assert(!MsgUnregisterEvent(&client->event));
    if (client->server >= 0) assert(!name_close(client->server));
    assert(!ConnectDetach(client->pulse_coid));
    assert(!ChannelDestroy(client->channel));
}

static void hold_for_exit(const char *directory)
{
    test_client_t client;
    open_event_channel(&client);
    connect_server(&client);
    register_event(&client);
    subscribe(&client, 1);
    send_sensor(client.server, 1, 1200, 1);
    puts("SUBSCRIBER_READY");
    (void)directory;
    for (;;) pause();
}

static void retry_same_connection(const char *directory)
{
    test_client_t client;
    open_event_channel(&client);
    connect_server(&client);
    register_event(&client);
    subscribe(&client, 1);
    send_sensor(client.server, 1, 1200, 1);
    wait_file(directory, "calling");
    assert(subscribe_status(&client, 2u) == EBUSY);
    puts("BUSY_RETRY_READY");
    fflush(stdout);
    wait_file(directory, "retry");
    expect_level(&client, 1200);
    subscribe(&client, 2u);
    send_sensor(client.server, 2u, 1400, 2);
    expect_level(&client, 1400);
    close_client(&client);
    puts("PASS EBUSY did not accept or advance the subscription sequence");
}

static void replacement_connection(void)
{
    test_client_t client;
    open_event_channel(&client);
    connect_server(&client);
    register_event(&client);
    subscribe(&client, 2u);
    send_sensor(client.server, 2u, 1400, 2);
    puts("REPLACEMENT_READY");
    fflush(stdout);
    expect_level(&client, 1400);
    close_client(&client);
    puts("PASS replacement on a distinct broker connection received only current data");
}

static void scan_connection_reuse(void)
{
    test_client_t client;
    open_event_channel(&client);
    int sensor = name_open(BROKER_NAME, 0);
    assert(sensor >= 0);
    for (uint32_t sequence = 1; sequence <= 128; ++sequence) {
        connect_server(&client);
        register_event(&client);
        subscribe(&client, sequence);
        int level = 1200 + (int)(sequence % 1000u);
        send_sensor(sensor, sequence, level, 1);
        send_anomaly_marker(sensor, sequence, level);
        expect_level(&client, level);
        assert(!MsgUnregisterEvent(&client.event));
        client.registered = 0;
        assert(!name_close(client.server));
        client.server = -1;
    }
    assert(!name_close(sensor));
    assert(!ConnectDetach(client.pulse_coid));
    assert(!ChannelDestroy(client.channel));
    puts("PASS 128 rapidly recycled subscriptions each received its correlated event");
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    assert(!rt_set_sched(SCHED_FIFO, 15));
    if (!strcmp(argv[1], "hold")) hold_for_exit(argv[2]);
    if (!strcmp(argv[1], "busy")) {
        retry_same_connection(argv[2]);
        return 0;
    }
    if (!strcmp(argv[1], "replacement")) {
        replacement_connection();
        return 0;
    }
    if (!strcmp(argv[1], "reuse")) {
        scan_connection_reuse();
        return 0;
    }
    fprintf(stderr, "unknown lifecycle mode: %s\n", argv[1]);
    return 2;
}
