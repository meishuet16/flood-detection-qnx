#include "../app.h"
#include "../p1_cpa_sync.h"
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
static _Atomic int message_received;
static _Atomic int trigger_finished;
static uint64_t message_received_ns;
static uint64_t trigger_started_ns;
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

static void *broker_once(void *unused)
{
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
        {
            flood_reply_t reply = {0, message.h.seq};
            message_received_ns = monotonic_ns();
            if (MsgReply(rcvid, 0, &reply, sizeof(reply)) == -1) {
                broker_error = errno;
                return NULL;
            }
        }
        atomic_store_explicit(&message_received, 1, memory_order_release);
        return NULL;
    }
}

static void *p2_trigger_once(void *unused)
{
    (void)unused;
    if (p1_thread_startup("cpa_test", PRIO_CPA_TRIGGER) != 0) return NULL;
    trigger_started_ns = monotonic_ns();
    p1_cpa_post_start();
    if (p1_cpa_wait_locked() == 0) {
        atomic_store_explicit(&trigger_finished, 1, memory_order_release);
    }
    return NULL;
}

static int start_fifo(pthread_t *thread, void *(*entry)(void *),
                      void *argument, int priority)
{
    pthread_attr_t attributes;
    struct sched_param scheduling;
    int error = pthread_attr_init(&attributes);
    int ready = error == 0;
    if (error == 0) error = pthread_attr_setinheritsched(&attributes,
                                                          PTHREAD_EXPLICIT_SCHED);
    if (error == 0) error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    scheduling.sched_priority = priority;
    if (error == 0) error = pthread_attr_setschedparam(&attributes, &scheduling);
    if (error == 0) error = pthread_create(thread, &attributes, entry, argument);
    if (ready) (void)pthread_attr_destroy(&attributes);
    return error;
}

static int lock_rel_ns(const char *path, uint64_t *duration)
{
    FILE *file = fopen(path, "r");
    char line[256];
    if (file == NULL) return -1;
    while (fgets(line, sizeof(line), file) != NULL) {
        char event[24];
        long long value1;
        if (sscanf(line, "%*[^,],%*[^,],%*[^,],\"%23[^\"]\",%*u,%lld",
                   event, &value1) == 2 && strcmp(event, "LOCK_REL") == 0) {
            *duration = (uint64_t)value1;
            (void)fclose(file);
            return 0;
        }
    }
    (void)fclose(file);
    return -1;
}

int main(int argc, char **argv)
{
    app_cfg_t app;
    sensor_rec_t record;
    pthread_t uplink;
    pthread_t broker_thread;
    pthread_t trigger;
    int control_coid = -1;
    run_mode_t mode = MODE_BASELINE;
    const char *log_dir = "/tmp/p1_cpa_baseline";
    char log_file[128];
    uint64_t measured_lock_ns = 0u;
    uint64_t send_delay_ns;
    struct timespec poll = {0, 10000000L};
    unsigned tries;
    int error;

    if (argc > 1 && strcmp(argv[1], "resolution") == 0) {
        mode = MODE_RESOLUTION;
        log_dir = "/tmp/p1_cpa_resolution";
    }
    memset(&app, 0, sizeof(app));
    app.mode = mode;
    (void)strncpy(app.scenario, "cpa_controlled", sizeof(app.scenario) - 1u);
    atomic_init(&app.stop, 0);
    atomic_init(&message_received, 0);
    atomic_init(&trigger_finished, 0);
    memset(&record, 0, sizeof(record));
    record.seq = 1u;
    record.sample_ts_ns = monotonic_ns();
    record.level_mm = 1000;
    record.rain_um_h = 6000;
    if (record.sample_ts_ns == 0u || rb_init() != 0 ||
        shared_state_init(mode) != 0 || p1_cpa_sync_init() != 0) return 1;
    p1_cpb_init();
    if (mode == MODE_BASELINE) (void)p1_cpb_publish_split(&record);
    else rb_push(&record);
    error = p1_log_init(log_dir);
    if (error != 0) return 1;
    broker = name_attach(NULL, BROKER_NAME, 0u);
    if (broker == NULL) return 1;
    control_coid = ConnectAttach(ND_LOCAL_NODE, getpid(), broker->chid,
                                  _NTO_SIDE_CHANNEL, 0);
    if (control_coid == -1) return 1;
    error = pthread_create(&broker_thread, NULL, broker_once, NULL);
    if (error == 0) error = start_fifo(&uplink, uplink_thread, &app, PRIO_UPLINK);
    if (error == 0) error = start_fifo(&trigger, p2_trigger_once, NULL,
                                       PRIO_CPA_TRIGGER);
    if (error != 0) return 1;

    for (tries = 0u; tries < 300u &&
         !atomic_load_explicit(&message_received, memory_order_acquire);
         ++tries) (void)nanosleep(&poll, NULL);
    atomic_store_explicit(&app.stop, 1, memory_order_release);
    p1_cpa_sync_stop();
    (void)rb_signal_event();
    (void)pthread_join(trigger, NULL);
    (void)pthread_join(uplink, NULL);
    if (control_coid != -1) {
        (void)MsgSendPulse(control_coid, SIGEV_PULSE_PRIO_INHERIT,
                           PULSE_SHUTDOWN, 0);
        (void)ConnectDetach(control_coid);
    }
    (void)pthread_join(broker_thread, NULL);
    (void)name_detach(broker, 0u);
    (void)p1_cpa_sync_destroy();
    error = p1_log_shutdown();
    (void)snprintf(log_file, sizeof(log_file), "%s/sensor.csv", log_dir);
    if (error != 0 || broker_error != 0 || p1_runtime_error() != 0 ||
        !atomic_load_explicit(&message_received, memory_order_acquire) ||
        !atomic_load_explicit(&trigger_finished, memory_order_acquire) ||
        lock_rel_ns(log_file, &measured_lock_ns) != 0) {
        printf("FAIL CP-A hook mode=%s broker=%d runtime=%d\n",
               mode == MODE_BASELINE ? "baseline" : "resolution",
               broker_error, p1_runtime_error());
        return 1;
    }
    send_delay_ns = message_received_ns - trigger_started_ns;
    if ((mode == MODE_BASELINE && measured_lock_ns < UINT64_C(35000000)) ||
        (mode == MODE_RESOLUTION && measured_lock_ns > UINT64_C(20000000))) {
        printf("FAIL CP-A timing mode=%s lock_ns=%llu\n",
               mode == MODE_BASELINE ? "baseline" : "resolution",
               (unsigned long long)measured_lock_ns);
        return 1;
    }
    printf("PASS CP-A uplink hook mode=%s message_delay_ns=%llu lock_rel_ns=%llu\n",
           mode == MODE_BASELINE ? "baseline" : "resolution",
           (unsigned long long)send_delay_ns,
           (unsigned long long)measured_lock_ns);
    return 0;
}
