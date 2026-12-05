#include "../app.h"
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
static _Atomic int saw_reject;
static _Atomic int saw_silent_request;
static _Atomic int saw_accept;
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
    int pending_rcvid = -1;
    (void)unused;
    for (;;) {
        flood_sensor_msg_t message;
        struct _msg_info info;
        uint16_t type;
        int rcvid = MsgReceive(broker->chid, &message, sizeof(message), &info);
        if (rcvid == -1) {
            broker_error = errno;
            return NULL;
        }
        if (rcvid == 0) {
            struct _pulse *pulse = (struct _pulse *)&message;
            if (pulse->code == PULSE_SHUTDOWN) return NULL;
            if (pulse->code == _PULSE_CODE_UNBLOCK && pending_rcvid != -1 &&
                pulse->value.sival_int == pending_rcvid) {
                if (MsgError(pending_rcvid, ETIMEDOUT) == -1) {
                    broker_error = errno;
                }
                pending_rcvid = -1;
            }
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
        if (message.h.seq == 1u) {
            flood_reply_t reply = {-5, 1u};
            (void)MsgReply(rcvid, 0, &reply, sizeof(reply));
            atomic_store_explicit(&saw_reject, 1, memory_order_release);
        } else if (message.h.seq == 2u) {
            /* Deliberately withhold MsgReply so TimerTimeout must bound send. */
            pending_rcvid = rcvid;
            atomic_store_explicit(&saw_silent_request, 1, memory_order_release);
        } else if (message.h.seq == 3u) {
            flood_reply_t reply = {0, 3u};
            (void)MsgReply(rcvid, 0, &reply, sizeof(reply));
            atomic_store_explicit(&saw_accept, 1, memory_order_release);
        } else {
            flood_reply_t reply = {0, message.h.seq};
            (void)MsgReply(rcvid, 0, &reply, sizeof(reply));
        }
    }
}

static int wait_flag(_Atomic int *flag, unsigned limit)
{
    unsigned i;
    struct timespec pause = {0, 10000000L};
    for (i = 0u; i < limit; ++i) {
        if (atomic_load_explicit(flag, memory_order_acquire)) return 1;
        (void)nanosleep(&pause, NULL);
    }
    return 0;
}

static int start_uplink(pthread_t *thread, app_cfg_t *app)
{
    pthread_attr_t attributes;
    struct sched_param scheduling;
    int error = pthread_attr_init(&attributes);
    int attributes_ready = error == 0;
    if (error == 0) error = pthread_attr_setinheritsched(&attributes,
                                                          PTHREAD_EXPLICIT_SCHED);
    if (error == 0) error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    scheduling.sched_priority = PRIO_UPLINK;
    if (error == 0) error = pthread_attr_setschedparam(&attributes, &scheduling);
    if (error == 0) error = pthread_create(thread, &attributes, uplink_thread, app);
    if (attributes_ready) (void)pthread_attr_destroy(&attributes);
    return error;
}

static void push_record(uint32_t seq)
{
    sensor_rec_t record;
    memset(&record, 0, sizeof(record));
    record.seq = seq;
    record.sample_ts_ns = monotonic_ns();
    record.level_mm = 1100 + (int32_t)seq;
    record.rain_um_h = 8000;
    rb_push(&record);
}

static int check_log(void)
{
    FILE *file = fopen("/tmp/p1_uplink_reconnect/sensor.csv", "r");
    char line[256];
    unsigned rejections = 0u;
    unsigned disconnects = 0u;
    unsigned reconnects = 0u;
    unsigned accepted = 0u;
    unsigned timeouts = 0u;
    if (file == NULL) return -1;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strstr(line, ",\"MSG_REJ\",") != NULL) ++rejections;
        if (strstr(line, ",\"DISCONNECT\",") != NULL) ++disconnects;
        if (strstr(line, ",\"RECONNECT\",") != NULL) ++reconnects;
        if (strstr(line, ",\"MSG_OK\",") != NULL) ++accepted;
        if (strstr(line, ",\"MSG_TIMEOUT\",") != NULL) ++timeouts;
    }
    (void)fclose(file);
    return rejections >= 1u && disconnects >= 1u && reconnects >= 2u &&
           accepted >= 1u && timeouts >= 1u ? 0 : -1;
}

static int wait_log_event(const char *event, unsigned limit)
{
    unsigned i;
    struct timespec pause = {0, 10000000L};
    for (i = 0u; i < limit; ++i) {
        FILE *file = fopen("/tmp/p1_uplink_reconnect/sensor.csv", "r");
        char line[256];
        int found = 0;
        if (file != NULL) {
            while (fgets(line, sizeof(line), file) != NULL) {
                if (strstr(line, event) != NULL) { found = 1; break; }
            }
            (void)fclose(file);
        }
        if (found) return 1;
        (void)nanosleep(&pause, NULL);
    }
    return 0;
}

int main(void)
{
    app_cfg_t app;
    pthread_t uplink;
    pthread_t server;
    int control_coid = -1;
    int error;

    memset(&app, 0, sizeof(app));
    app.mode = MODE_RESOLUTION;
    (void)strncpy(app.scenario, "normal", sizeof(app.scenario) - 1u);
    atomic_init(&app.stop, 0);
    atomic_init(&saw_reject, 0);
    atomic_init(&saw_silent_request, 0);
    atomic_init(&saw_accept, 0);
    if (rb_init() != 0 || shared_state_init(app.mode) != 0) return 1;
    error = p1_log_init("/tmp/p1_uplink_reconnect");
    if (error != 0) {
        printf("FAIL logger init=%d\n", error);
        return 1;
    }
    broker = name_attach(NULL, BROKER_NAME, 0u);
    if (broker == NULL) {
        printf("FAIL fake broker attach errno=%d\n", errno);
        (void)p1_log_shutdown();
        return 1;
    }
    control_coid = ConnectAttach(ND_LOCAL_NODE, getpid(), broker->chid,
                                  _NTO_SIDE_CHANNEL, 0);
    error = pthread_create(&server, NULL, broker_loop, NULL);
    if (error == 0) error = start_uplink(&uplink, &app);
    if (error != 0) {
        printf("FAIL thread setup=%d\n", error);
        atomic_store_explicit(&app.stop, 1, memory_order_release);
        (void)rb_signal_event();
        if (control_coid != -1) {
            (void)MsgSendPulse(control_coid, SIGEV_PULSE_PRIO_INHERIT,
                               PULSE_SHUTDOWN, 0);
            (void)ConnectDetach(control_coid);
        }
        (void)pthread_join(server, NULL);
        (void)name_detach(broker, 0u);
        (void)p1_log_shutdown();
        return 1;
    }

    push_record(1u);
    if (!wait_flag(&saw_reject, 300u)) goto fail;
    push_record(2u);
    if (!wait_flag(&saw_silent_request, 300u) ||
        !wait_log_event(",\"MSG_TIMEOUT\",", 300u) ||
        !wait_log_event(",\"DISCONNECT\",", 300u)) goto fail;
    {
        struct timespec retry_delay = {1, 150000000L};
        (void)nanosleep(&retry_delay, NULL);
    }
    push_record(3u);
    if (!wait_flag(&saw_accept, 300u)) goto fail;

    atomic_store_explicit(&app.stop, 1, memory_order_release);
    (void)rb_signal_event();
    (void)pthread_join(uplink, NULL);
    if (control_coid != -1) {
        (void)MsgSendPulse(control_coid, SIGEV_PULSE_PRIO_INHERIT,
                           PULSE_SHUTDOWN, 0);
        (void)ConnectDetach(control_coid);
    }
    (void)pthread_join(server, NULL);
    (void)name_detach(broker, 0u);
    error = p1_log_shutdown();
    if (error != 0 || broker_error != 0 || p1_runtime_error() != 0 ||
        check_log() != 0) {
        printf("FAIL reconnect logging=%d broker=%d runtime=%d\n",
               error, broker_error, p1_runtime_error());
        return 1;
    }
    puts("PASS uplink reject, bounded timeout, 1s reconnect and ACK");
    return 0;

fail:
    atomic_store_explicit(&app.stop, 1, memory_order_release);
    (void)rb_signal_event();
    (void)pthread_join(uplink, NULL);
    if (control_coid != -1) {
        (void)MsgSendPulse(control_coid, SIGEV_PULSE_PRIO_INHERIT,
                           PULSE_SHUTDOWN, 0);
        (void)ConnectDetach(control_coid);
    }
    (void)pthread_join(server, NULL);
    (void)name_detach(broker, 0u);
    (void)p1_log_shutdown();
    printf("FAIL reject=%d timed_request=%d accept=%d broker=%d\n",
           atomic_load_explicit(&saw_reject, memory_order_relaxed),
           atomic_load_explicit(&saw_silent_request, memory_order_relaxed),
           atomic_load_explicit(&saw_accept, memory_order_relaxed), broker_error);
    return 1;
}
