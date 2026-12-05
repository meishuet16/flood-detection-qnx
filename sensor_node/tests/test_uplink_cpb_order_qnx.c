#include "../app.h"
#include "../p1_cpb.h"
#include "../p1_log.h"
#include "../p1_runtime.h"
#include "../ringbuf.h"
#include "shared_state.h"
#include "watchdog.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

static name_attach_t *broker;
static _Atomic unsigned messages_seen;
static uint32_t received_seq[2];
static int rejection_seen;
static int broker_error;

void wd_init(void) {}
void wd_kick(wd_id_t id) { (void)id; }

static uint64_t monotonic_ns(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0u;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
           (uint64_t)now.tv_nsec;
}

static void *broker_loop(void *unused)
{
    unsigned count = 0u;
    (void)unused;
    while (count < 2u) {
        flood_sensor_msg_t message;
        struct _msg_info info;
        uint16_t type;
        int rcvid = MsgReceive(broker->chid, &message, sizeof(message), &info);
        if (rcvid == -1) {
            broker_error = errno;
            return NULL;
        }
        if (rcvid == 0) {
            if (((struct _pulse *)&message)->code == PULSE_SHUTDOWN) return NULL;
            continue;
        }
        memcpy(&type, &message, sizeof(type));
        if (type == _IO_CONNECT) {
            if (MsgReply(rcvid, 0, NULL, 0u) == -1) broker_error = errno;
            continue;
        }
        if (type != FLOOD_MSG_TYPE || info.msglen != sizeof(message)) {
            broker_error = EPROTO;
            (void)MsgError(rcvid, EPROTO);
            return NULL;
        }
        received_seq[count] = message.h.seq;
        if (count == 0u) {
            flood_reply_t reply = {0, message.h.seq};
            (void)MsgReply(rcvid, 0, &reply, sizeof(reply));
        } else {
            flood_reply_t reply = {-5, message.h.seq};
            (void)MsgReply(rcvid, 0, &reply, sizeof(reply));
            rejection_seen = 1;
        }
        ++count;
        atomic_store_explicit(&messages_seen, count, memory_order_release);
    }
    return NULL;
}

static int start_uplink(pthread_t *thread, app_cfg_t *app)
{
    pthread_attr_t attributes;
    struct sched_param scheduling;
    int error = pthread_attr_init(&attributes);
    int ready = error == 0;
    if (error == 0) error = pthread_attr_setinheritsched(&attributes,
                                                          PTHREAD_EXPLICIT_SCHED);
    if (error == 0) error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    scheduling.sched_priority = PRIO_UPLINK;
    if (error == 0) error = pthread_attr_setschedparam(&attributes, &scheduling);
    if (error == 0) error = pthread_create(thread, &attributes, uplink_thread, app);
    if (ready) (void)pthread_attr_destroy(&attributes);
    return error;
}

static void publish_record(uint32_t seq)
{
    sensor_rec_t record;
    memset(&record, 0, sizeof(record));
    record.seq = seq;
    record.sample_ts_ns = monotonic_ns();
    record.level_mm = 900 + (int32_t)seq;
    record.rain_um_h = 5000;
    (void)p1_cpb_publish_split(&record);
}

int main(void)
{
    app_cfg_t app;
    pthread_t uplink;
    pthread_t server;
    int control_coid;
    struct timespec gap = {0, 200000000L};
    struct timespec poll = {0, 10000000L};
    unsigned tries;
    int error;

    memset(&app, 0, sizeof(app));
    app.mode = MODE_BASELINE;
    (void)strncpy(app.scenario, "flood_rise", sizeof(app.scenario) - 1u);
    atomic_init(&app.stop, 0);
    atomic_init(&messages_seen, 0u);
    if (rb_init() != 0 || shared_state_init(app.mode) != 0) return 1;
    p1_cpb_init();
    error = p1_log_init("/tmp/p1_uplink_cpb_order");
    if (error != 0) return 1;
    broker = name_attach(NULL, BROKER_NAME, 0u);
    if (broker == NULL) return 1;
    control_coid = ConnectAttach(ND_LOCAL_NODE, getpid(), broker->chid,
                                  _NTO_SIDE_CHANNEL, 0);
    if (control_coid == -1) return 1;
    error = pthread_create(&server, NULL, broker_loop, NULL);
    if (error == 0) error = start_uplink(&uplink, &app);
    if (error != 0) return 1;

    publish_record(1u);
    (void)nanosleep(&gap, NULL);
    publish_record(2u);
    for (tries = 0u; tries < 300u &&
         atomic_load_explicit(&messages_seen, memory_order_acquire) < 2u;
         ++tries) (void)nanosleep(&poll, NULL);
    atomic_store_explicit(&app.stop, 1, memory_order_release);
    (void)rb_signal_event();
    (void)pthread_join(uplink, NULL);
    (void)MsgSendPulse(control_coid, SIGEV_PULSE_PRIO_INHERIT,
                       PULSE_SHUTDOWN, 0);
    (void)pthread_join(server, NULL);
    (void)ConnectDetach(control_coid);
    (void)name_detach(broker, 0u);
    error = p1_log_shutdown();
    if (error != 0 || broker_error != 0 || p1_runtime_error() != 0 ||
        atomic_load_explicit(&messages_seen, memory_order_acquire) != 2u ||
        received_seq[0] != 2u || received_seq[1] != 1u || !rejection_seen) {
        printf("FAIL CP-B order first=%u second=%u rejects=%d broker=%d\n",
               received_seq[0], received_seq[1], rejection_seen, broker_error);
        return 1;
    }
    puts("PASS CP-B baseline sent seq=2 before held seq=1; fake broker rejected replay");
    return 0;
}
