#include "../app.h"
#include "../p1_runtime.h"
#include "../ringbuf.h"
#include "shared_state.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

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
    alarm_state_t alarm;
    struct timespec pause = {0, 20000000L};
    int attributes_initialized = 0;
    int error;

    memset(&app, 0, sizeof(app));
    app.mode = MODE_RESOLUTION;
    app.seed = 3143u;
    (void)strncpy(app.scenario, "flash", sizeof(app.scenario) - 1u);
    atomic_init(&app.stop, 0);
    if (rb_init() != 0 || shared_state_init(app.mode) != 0) {
        puts("FAIL fusion test initialization");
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
    if (error != 0 || alarm.risk != RISK_CRITICAL || alarm.seq != 4u ||
        p1_runtime_error() != 0) {
        printf("FAIL fusion flash risk=%u seq=%u runtime_error=%d join=%d\n",
               (unsigned)alarm.risk, alarm.seq, p1_runtime_error(), error);
        return 1;
    }
    printf("PASS fusion flash confirmation risk=%u seq=%u\n",
           (unsigned)alarm.risk, alarm.seq);
    return 0;
}
