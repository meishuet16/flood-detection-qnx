#include "../app.h"
#include "../p1_runtime.h"
#include "../ringbuf.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

int main(void)
{
    app_cfg_t app;
    pthread_attr_t attributes;
    struct sched_param scheduling;
    pthread_t sampler;
    sensor_rec_t latest = {0};
    int attributes_initialized = 0;
    int error;

    memset(&app, 0, sizeof(app));
    app.mode = MODE_RESOLUTION;
    app.duration_s = 2;
    app.seed = 3143u;
    (void)strncpy(app.scenario, "normal", sizeof(app.scenario) - 1u);
    atomic_init(&app.stop, 0);

    if (rb_init() != 0 || p1_runtime_create_channel() != 0) {
        puts("FAIL sampler test initialization");
        return 1;
    }
    error = pthread_attr_init(&attributes);
    if (error == 0) attributes_initialized = 1;
    if (error == 0) {
        error = pthread_attr_setinheritsched(&attributes, PTHREAD_EXPLICIT_SCHED);
    }
    if (error == 0) {
        error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    }
    scheduling.sched_priority = PRIO_SAMPLER;
    if (error == 0) {
        error = pthread_attr_setschedparam(&attributes, &scheduling);
    }
    if (error == 0) {
        error = pthread_create(&sampler, &attributes, sampler_thread, &app);
    }
    if (attributes_initialized) (void)pthread_attr_destroy(&attributes);
    if (error != 0) {
        printf("FAIL sampler thread creation: %d\n", error);
        (void)p1_runtime_destroy_channel();
        return 1;
    }

    {
        struct timespec run_for = {2, 500000000L};
        while (nanosleep(&run_for, &run_for) != 0) {
        }
    }
    atomic_store_explicit(&app.stop, 1, memory_order_release);
    if (p1_runtime_request_shutdown() != 0 || pthread_join(sampler, NULL) != 0) {
        puts("FAIL sampler shutdown");
        (void)p1_runtime_destroy_channel();
        return 1;
    }
    if (rb_latest(&latest) != 0 || latest.seq < 15u ||
        p1_runtime_error() != 0) {
        printf("FAIL sampler output seq=%u error=%d\n", latest.seq,
               p1_runtime_error());
        (void)p1_runtime_destroy_channel();
        return 1;
    }
    if (p1_runtime_destroy_channel() != 0) {
        puts("FAIL sampler channel cleanup");
        return 1;
    }
    printf("PASS sampler timer test latest_seq=%u\n", latest.seq);
    return 0;
}
