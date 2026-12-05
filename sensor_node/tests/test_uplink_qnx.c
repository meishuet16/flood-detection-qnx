#include "../app.h"
#include "../p1_runtime.h"
#include "../p1_log.h"
#include "../ringbuf.h"
#include "shared_state.h"
#include "watchdog.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

#ifndef P1_SENSOR_TOKEN_VALUE
#error "The test build must set the isolated P1 test token"
#endif

static name_attach_t *fake_broker;
static flood_sensor_msg_t captured_message;
static int broker_error;
static _Atomic int message_received;
static _Atomic unsigned uplink_heartbeats;

void wd_init(void)
{
}

void wd_kick(wd_id_t id)
{
    if (id == WD_UPLINK) {
        atomic_fetch_add_explicit(&uplink_heartbeats, 1u,
                                  memory_order_relaxed);
    }
}

static uint32_t reference_crc32(const flood_sensor_msg_t *message)
{
    const unsigned char *parts[2];
    size_t lengths[2];
    uint32_t crc = UINT32_C(0xffffffff);
    size_t part;

    parts[0] = (const unsigned char *)&message->h;
    lengths[0] = offsetof(flood_hdr_t, crc);
    parts[1] = (const unsigned char *)&message->rec;
    lengths[1] = sizeof(message->rec);
    for (part = 0u; part < 2u; ++part) {
        size_t i;
        for (i = 0u; i < lengths[part]; ++i) {
            unsigned bit;
            crc ^= parts[part][i];
            for (bit = 0u; bit < 8u; ++bit) {
                uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
                crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & mask);
            }
        }
    }
    return crc ^ UINT32_C(0xffffffff);
}

static void *broker_once(void *unused)
{
    struct _msg_info info;
    (void)unused;

    for (;;) {
        flood_sensor_msg_t message;
        uint16_t type;
        int rcvid;

        memset(&message, 0, sizeof(message));
        rcvid = MsgReceive(fake_broker->chid, &message, sizeof(message), &info);
        if (rcvid == -1) {
            broker_error = errno;
            return NULL;
        }
        if (rcvid == 0) {
            if (((struct _pulse *)&message)->code == PULSE_SHUTDOWN) {
                broker_error = ETIMEDOUT;
                return NULL;
            }
            continue;
        }
        memcpy(&type, &message, sizeof(type));
        if (type == _IO_CONNECT) {
            if (MsgReply(rcvid, 0, NULL, 0u) == -1) {
                broker_error = errno;
                return NULL;
            }
            continue;
        }
        if (type != FLOOD_MSG_TYPE || info.msglen != sizeof(message)) {
            broker_error = EPROTO;
            (void)MsgError(rcvid, EPROTO);
            return NULL;
        }
        captured_message = message;
        {
            flood_reply_t reply;
            reply.status = 0;
            reply.seq_ack = message.h.seq;
            if (MsgReply(rcvid, 0, &reply, sizeof(reply)) == -1) {
                broker_error = errno;
                return NULL;
            }
        }
        atomic_store_explicit(&message_received, 1, memory_order_release);
        return NULL;
    }
}

static uint64_t monotonic_ns(void)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0u;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
           (uint64_t)now.tv_nsec;
}

int main(void)
{
    app_cfg_t app;
    sensor_rec_t record;
    pthread_attr_t attributes;
    struct sched_param scheduling;
    pthread_t uplink;
    pthread_t broker;
    int attr_ready = 0;
    int error;
    unsigned tries;

    memset(&app, 0, sizeof(app));
    app.mode = MODE_RESOLUTION;
    app.duration_s = 1;
    app.seed = 42u;
    (void)strncpy(app.scenario, "normal", sizeof(app.scenario) - 1u);
    (void)strncpy(app.log_dir, "/tmp/flood_logs", sizeof(app.log_dir) - 1u);
    atomic_init(&app.stop, 0);
    atomic_init(&message_received, 0);
    atomic_init(&uplink_heartbeats, 0u);
    memset(&record, 0, sizeof(record));
    record.sample_ts_ns = monotonic_ns();
    record.seq = 7u;
    record.level_mm = 1842;
    record.rain_um_h = 32000;
    record.flow_mlps = 135;
    record.temp_dc = 247;
    record.hum_dpct = 713;
    record.quality = 0u;

    if (record.sample_ts_ns == 0u || rb_init() != 0 ||
        shared_state_init(app.mode) != 0) {
        puts("FAIL uplink test initialization");
        return 1;
    }
    error = p1_log_init("/tmp/p1_uplink_test_logs");
    if (error != 0) {
        printf("FAIL logger initialization error=%d\n", error);
        return 1;
    }
    fake_broker = name_attach(NULL, BROKER_NAME, 0u);
    if (fake_broker == NULL) {
        printf("FAIL fake broker attach errno=%d\n", errno);
        return 1;
    }
    error = pthread_create(&broker, NULL, broker_once, NULL);
    if (error != 0) {
        (void)name_detach(fake_broker, 0u);
        printf("FAIL fake broker thread error=%d\n", error);
        return 1;
    }
    shared_state_publish(RISK_WARNING, record.seq, record.sample_ts_ns,
                         record.level_mm);
    rb_push(&record);

    error = pthread_attr_init(&attributes);
    if (error == 0) attr_ready = 1;
    if (error == 0) {
        error = pthread_attr_setinheritsched(&attributes, PTHREAD_EXPLICIT_SCHED);
    }
    if (error == 0) error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    scheduling.sched_priority = PRIO_UPLINK;
    if (error == 0) error = pthread_attr_setschedparam(&attributes, &scheduling);
    if (error == 0) error = pthread_create(&uplink, &attributes, uplink_thread,
                                            &app);
    if (attr_ready) (void)pthread_attr_destroy(&attributes);
    if (error != 0) {
        int interrupt_coid = ConnectAttach(ND_LOCAL_NODE, getpid(),
                                          fake_broker->chid,
                                          _NTO_SIDE_CHANNEL, 0);
        if (interrupt_coid != -1) {
            (void)MsgSendPulse(interrupt_coid, SIGEV_PULSE_PRIO_INHERIT,
                               PULSE_SHUTDOWN, 0);
            (void)ConnectDetach(interrupt_coid);
        }
        (void)pthread_join(broker, NULL);
        (void)name_detach(fake_broker, 0u);
        printf("FAIL uplink thread creation error=%d\n", error);
        return 1;
    }

    for (tries = 0u; tries < 300u &&
         !atomic_load_explicit(&message_received, memory_order_acquire);
         ++tries) {
        struct timespec delay = {0, 10000000L};
        (void)nanosleep(&delay, NULL);
    }
    if (!atomic_load_explicit(&message_received, memory_order_acquire)) {
        int interrupt_coid = ConnectAttach(ND_LOCAL_NODE, getpid(),
                                          fake_broker->chid,
                                          _NTO_SIDE_CHANNEL, 0);
        if (interrupt_coid != -1) {
            (void)MsgSendPulse(interrupt_coid, SIGEV_PULSE_PRIO_INHERIT,
                               PULSE_SHUTDOWN, 0);
            (void)ConnectDetach(interrupt_coid);
        }
    }
    (void)pthread_join(broker, NULL);
    atomic_store_explicit(&app.stop, 1, memory_order_release);
    (void)rb_signal_event();
    error = pthread_join(uplink, NULL);
    if (p1_log_shutdown() != 0) {
        (void)name_detach(fake_broker, 0u);
        puts("FAIL logger shutdown");
        return 1;
    }
    if (p1_runtime_error() != 0 || error != 0 || broker_error != 0 ||
        !atomic_load_explicit(&message_received, memory_order_acquire)) {
        (void)name_detach(fake_broker, 0u);
        printf("FAIL uplink send runtime=%d join=%d broker=%d\n",
               p1_runtime_error(), error, broker_error);
        return 1;
    }
    if (captured_message.h.type != FLOOD_MSG_TYPE ||
        captured_message.h.version != FLOOD_VERSION ||
        captured_message.h.kind != MSG_SENSOR ||
        captured_message.h.src_id != SRC_SENSOR ||
        captured_message.h.seq != record.seq ||
        captured_message.h.token != P1_SENSOR_TOKEN_VALUE ||
        captured_message.h.ts_ns < record.sample_ts_ns ||
        captured_message.h.len != sizeof(sensor_rec_t) ||
        captured_message.h.crc != reference_crc32(&captured_message) ||
        captured_message.rec.seq != record.seq ||
        captured_message.rec.sample_ts_ns != record.sample_ts_ns ||
        captured_message.rec.risk != RISK_WARNING ||
        atomic_load_explicit(&uplink_heartbeats, memory_order_relaxed) == 0u) {
        (void)name_detach(fake_broker, 0u);
        puts("FAIL uplink message header, payload, CRC or heartbeat");
        return 1;
    }
    if (name_detach(fake_broker, 0u) != 0) {
        puts("FAIL fake broker detach");
        return 1;
    }
    puts("PASS uplink sent FINAL sensor message and received fake-broker ACK");
    return 0;
}
