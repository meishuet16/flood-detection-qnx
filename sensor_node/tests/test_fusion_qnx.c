#include "../app.h"
#include "../p1_anomaly.h"
#include "../p1_runtime.h"
#include "../ringbuf.h"
#include "shared_state.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>

static name_attach_t *fake_broker;
static _Atomic int pulse_code_seen = -1;
static _Atomic int pulse_level_seen;
static _Atomic int sequence_pulse_code_seen = -1;
static _Atomic long sequence_pulse_value_seen;

static void *fake_broker_thread(void *unused)
{
    struct _pulse pulse;
    (void)unused;

    if (MsgReceivePulse(fake_broker->chid, &pulse, sizeof(pulse), NULL) == -1) {
        atomic_store_explicit(&pulse_code_seen, -2, memory_order_release);
        return NULL;
    }
    atomic_store_explicit(&pulse_level_seen, pulse.value.sival_int,
                          memory_order_relaxed);
    atomic_store_explicit(&pulse_code_seen, pulse.code, memory_order_release);
    if (MsgReceivePulse(fake_broker->chid, &pulse, sizeof(pulse), NULL) == -1) {
        atomic_store_explicit(&sequence_pulse_code_seen, -2,
                              memory_order_release);
        return NULL;
    }
    atomic_store_explicit(&sequence_pulse_value_seen, pulse.value.sival_long,
                          memory_order_relaxed);
    atomic_store_explicit(&sequence_pulse_code_seen, pulse.code,
                          memory_order_release);
    return NULL;
}

static uint64_t monotonic_ns(void)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
           (uint64_t)now.tv_nsec;
}

static void push_level(uint32_t seq, int32_t level_mm)
{
    sensor_rec_t rec;

    memset(&rec, 0, sizeof(rec));
    rec.seq = seq;
    rec.sample_ts_ns = monotonic_ns();
    rec.level_mm = level_mm;
    rec.rain_um_h = 5000;
    rb_push(&rec);
}

int main(void)
{
    app_cfg_t app;
    pthread_attr_t attributes;
    struct sched_param scheduling;
    pthread_t fusion;
    pthread_t broker;
    alarm_state_t alarm;
    struct timespec pause = {0, 20000000L};
    int attributes_initialized = 0;
    int broker_connection;
    int error;

    memset(&app, 0, sizeof(app));
    app.mode = MODE_RESOLUTION;
    app.seed = 3143u;
    (void)strncpy(app.scenario, "flash", sizeof(app.scenario) - 1u);
    atomic_init(&app.stop, 0);
    fake_broker = name_attach(NULL, BROKER_NAME, 0u);
    if (fake_broker == NULL) {
        puts("FAIL fake broker attach");
        return 1;
    }
    broker_connection = name_open(BROKER_NAME, 0);
    if (broker_connection == -1 || rb_init() != 0 ||
        shared_state_init(app.mode) != 0) {
        puts("FAIL fusion test initialization");
        (void)name_detach(fake_broker, 0u);
        return 1;
    }
    error = pthread_create(&broker, NULL, fake_broker_thread, NULL);
    if (error != 0) {
        (void)name_close(broker_connection);
        (void)name_detach(fake_broker, 0u);
        printf("FAIL fake broker thread creation: %d\n", error);
        return 1;
    }

    error = pthread_attr_init(&attributes);
    if (error == 0) attributes_initialized = 1;
    if (error == 0) error = pthread_attr_setinheritsched(&attributes,
                                                          PTHREAD_EXPLICIT_SCHED);
    if (error == 0) error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    scheduling.sched_priority = PRIO_FUSION;
    if (error == 0) error = pthread_attr_setschedparam(&attributes, &scheduling);
    if (error == 0) error = pthread_create(&fusion, &attributes, fusion_thread, &app);
    if (attributes_initialized) (void)pthread_attr_destroy(&attributes);
    if (error != 0) {
        printf("FAIL fusion thread creation: %d\n", error);
        (void)MsgSendPulse(broker_connection, SIGEV_PULSE_PRIO_INHERIT,
                           PULSE_SHUTDOWN, 0);
        (void)pthread_join(broker, NULL);
        (void)name_close(broker_connection);
        (void)name_detach(fake_broker, 0u);
        return 1;
    }

    push_level(1u, 1000);
    (void)nanosleep(&pause, NULL);
    push_level(2u, 1000);
    (void)nanosleep(&pause, NULL);
    push_level(3u, 2600);
    (void)nanosleep(&pause, NULL);
    push_level(4u, 2600);
    (void)nanosleep(&pause, NULL);
    shared_state_get(&alarm);
    atomic_store_explicit(&app.stop, 1, memory_order_release);
    error = pthread_join(fusion, NULL);
    if (error == 0) {
        uint32_t sent_seq = 0u;
        int32_t sent_level = 0;
        /* The fake uplink accepts the final critical sample. Older queued
           anomaly samples are discarded as superseded. */
        p1_anomaly_record_accepted(4u);
        if (p1_anomaly_flush(broker_connection, &sent_seq, &sent_level) != 1 ||
            sent_seq != 4u || sent_level != 2600) error = -1;
    }
    if (error == 0) {
        (void)MsgSendPulse(broker_connection, SIGEV_PULSE_PRIO_INHERIT,
                           PULSE_SHUTDOWN, 0);
        error = pthread_join(broker, NULL);
    }
    (void)p1_anomaly_close();
    (void)name_close(broker_connection);
    (void)name_detach(fake_broker, 0u);
    uint64_t expected_packed = ((uint64_t)4u << 32) | 2600u;
    uint64_t actual_packed = (uint64_t)atomic_load_explicit(
        &sequence_pulse_value_seen, memory_order_relaxed);
    if (error != 0 || alarm.risk != RISK_CRITICAL || alarm.seq != 4u ||
        p1_runtime_error() != 0 ||
        atomic_load_explicit(&pulse_code_seen, memory_order_acquire) !=
            PULSE_ANOMALY ||
        atomic_load_explicit(&pulse_level_seen, memory_order_relaxed) != 2600 ||
        atomic_load_explicit(&sequence_pulse_code_seen, memory_order_acquire) !=
            PULSE_ANOMALY_SEQ || actual_packed != expected_packed) {
        printf("FAIL fusion flash risk=%u seq=%u runtime_error=%d join=%d\n",
               (unsigned)alarm.risk, alarm.seq, p1_runtime_error(), error);
        return 1;
    }
    printf("PASS fusion flash confirmation risk=%u seq=%u pulse_level=%d\n",
           (unsigned)alarm.risk, alarm.seq,
           atomic_load_explicit(&pulse_level_seen, memory_order_relaxed));
    return 0;
}
