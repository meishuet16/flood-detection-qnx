#include "../app.h"
#include "../p1_cpb.h"
#include "../p1_fusion_metrics.h"
#include "../p1_runtime.h"
#include "../ringbuf.h"
#include "shared_state.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int create_fifo_thread(pthread_t *thread, void *(*entry)(void *),
                              app_cfg_t *app, int priority)
{
    pthread_attr_t attributes;
    struct sched_param scheduling;
    int error = pthread_attr_init(&attributes);

    if (error != 0) return error;
    error = pthread_attr_setinheritsched(&attributes, PTHREAD_EXPLICIT_SCHED);
    if (error == 0) error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    scheduling.sched_priority = priority;
    if (error == 0) error = pthread_attr_setschedparam(&attributes, &scheduling);
    if (error == 0) error = pthread_create(thread, &attributes, entry, app);
    (void)pthread_attr_destroy(&attributes);
    return error;
}

int main(void)
{
    app_cfg_t app;
    pthread_t sampler;
    pthread_t fusion;
    struct timespec duration = {1, 0};
    uint64_t races;
    int sampler_started = 0;
    int fusion_started = 0;
    int error;

    memset(&app, 0, sizeof(app));
    app.mode = MODE_BASELINE;
    app.duration_s = 1;
    app.seed = 3143u;
    (void)strncpy(app.scenario, "normal", sizeof(app.scenario) - 1u);
    atomic_init(&app.stop, 0);
    p1_cpb_init();
    error = rb_init();
    if (error == 0) error = shared_state_init(app.mode);
    if (error == 0) error = p1_runtime_create_channel();
    if (error != 0) {
        puts("FAIL CP-B initialization");
        return 1;
    }
    error = create_fifo_thread(&sampler, sampler_thread, &app, PRIO_SAMPLER);
    if (error == 0) sampler_started = 1;
    if (error == 0) error = create_fifo_thread(&fusion, fusion_thread, &app,
                                               PRIO_FUSION);
    if (error == 0) fusion_started = 1;
    if (error != 0) {
        atomic_store_explicit(&app.stop, 1, memory_order_release);
        (void)p1_runtime_request_shutdown();
        if (sampler_started) (void)pthread_join(sampler, NULL);
        if (fusion_started) (void)pthread_join(fusion, NULL);
        (void)p1_runtime_destroy_channel();
        printf("FAIL CP-B thread creation: %d\n", error);
        return 1;
    }

    while (nanosleep(&duration, &duration) != 0 && errno == EINTR) {
    }
    atomic_store_explicit(&app.stop, 1, memory_order_release);
    (void)p1_runtime_request_shutdown();
    error = pthread_join(sampler, NULL);
    {
        int fusion_error = pthread_join(fusion, NULL);
        if (error == 0) error = fusion_error;
    }
    if (p1_runtime_destroy_channel() != 0 && error == 0) error = EIO;
    races = p1_fusion_race_count();
    if (error != 0 || races == 0u || rb_overwrites() != 0u ||
        p1_runtime_error() != 0) {
        printf("FAIL CP-B races=%llu overwrites=%u runtime_error=%d join=%d\n",
               (unsigned long long)races, rb_overwrites(),
               p1_runtime_error(), error);
        return 1;
    }
    printf("PASS CP-B baseline race detection races=%llu\n",
           (unsigned long long)races);
    return 0;
}
