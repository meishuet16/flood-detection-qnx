#include "../app.h"
#include "../p1_options.h"
#include "../p1_runtime.h"
#include "../p1_sensor_logic.h"
#include "../ringbuf.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int select_fault(const char *name, p1_fault_rates_t *rates)
{
    memset(rates, 0, sizeof(*rates));
    if (strcmp(name, "spike") == 0) rates->spike_pct = 100u;
    else if (strcmp(name, "missing") == 0) rates->missing_pct = 100u;
    else if (strcmp(name, "stuck") == 0) rates->stuck_pct = 100u;
    else if (strcmp(name, "range") == 0) rates->out_of_range_pct = 100u;
    else return -1;
    return 0;
}

static int start_sampler(pthread_t *thread, app_cfg_t *app)
{
    pthread_attr_t attributes;
    struct sched_param scheduling;
    int error = pthread_attr_init(&attributes);

    if (error != 0) return error;
    error = pthread_attr_setinheritsched(&attributes, PTHREAD_EXPLICIT_SCHED);
    if (error == 0) error = pthread_attr_setschedpolicy(&attributes, SCHED_FIFO);
    scheduling.sched_priority = PRIO_SAMPLER;
    if (error == 0) error = pthread_attr_setschedparam(&attributes, &scheduling);
    if (error == 0) error = pthread_create(thread, &attributes, sampler_thread, app);
    (void)pthread_attr_destroy(&attributes);
    return error;
}

int main(int argc, char **argv)
{
    app_cfg_t app;
    p1_fault_rates_t rates;
    pthread_t sampler;
    sensor_rec_t latest = {0};
    struct timespec duration = {1, 200000000L};
    int error;

    if (argc != 2 || select_fault(argv[1], &rates) != 0) {
        puts("usage: test_sampler_faults_qnx spike|missing|stuck|range");
        return 2;
    }
    memset(&app, 0, sizeof(app));
    app.mode = MODE_RESOLUTION;
    app.duration_s = 2;
    app.seed = 3143u;
    (void)strncpy(app.scenario, "normal", sizeof(app.scenario) - 1u);
    atomic_init(&app.stop, 0);
    p1_options_set_fault_rates(&rates);
    if (rb_init() != 0 || p1_runtime_create_channel() != 0) {
        puts("FAIL sampler fault test initialization");
        return 1;
    }
    error = start_sampler(&sampler, &app);
    if (error != 0) {
        printf("FAIL sampler thread creation: %d\n", error);
        (void)p1_runtime_destroy_channel();
        return 1;
    }
    while (nanosleep(&duration, &duration) != 0) {
    }
    atomic_store_explicit(&app.stop, 1, memory_order_release);
    error = p1_runtime_request_shutdown();
    if (error == 0) error = pthread_join(sampler, NULL);
    if (error != 0) {
        printf("FAIL sampler fault test shutdown: %d\n", error);
        (void)p1_runtime_destroy_channel();
        return 1;
    }
    if (rb_latest(&latest) != 0 || latest.seq < 10u ||
        p1_runtime_error() != 0) {
        printf("FAIL sampler fault output seq=%u runtime_error=%d\n",
               latest.seq, p1_runtime_error());
        (void)p1_runtime_destroy_channel();
        return 1;
    }

    if (strcmp(argv[1], "spike") == 0 &&
        (latest.quality & P1_QUALITY_INJECTED_NOISE) == 0u) {
        puts("FAIL spike quality flag");
        return 1;
    }
    if (strcmp(argv[1], "missing") == 0 &&
        (latest.quality & P1_QUALITY_MISSING) == 0u) {
        puts("FAIL missing quality flag");
        return 1;
    }
    if (strcmp(argv[1], "range") == 0 &&
        ((latest.quality & P1_QUALITY_OUT_OF_RANGE) == 0u ||
         latest.level_mm != 11000)) {
        puts("FAIL out-of-range quality flag");
        return 1;
    }
    if (strcmp(argv[1], "stuck") == 0) {
        uint32_t cursor = 0u;
        int32_t first_level = 0;
        unsigned read_count = 0u;

        while (cursor < latest.seq) {
            sensor_rec_t record;
            uint32_t skipped = 0u;
            if (rb_wait_next(&record, &cursor, NULL, &skipped) != 0 ||
                skipped != 0u) {
                puts("FAIL stuck sample sequence");
                return 1;
            }
            if (read_count == 0u) first_level = record.level_mm;
            if (record.level_mm != first_level) {
                puts("FAIL stuck level changed");
                return 1;
            }
            ++read_count;
        }
        if (read_count < 10u) {
            puts("FAIL insufficient stuck samples");
            return 1;
        }
    }

    if (p1_runtime_destroy_channel() != 0) {
        puts("FAIL sampler fault test cleanup");
        return 1;
    }
    printf("PASS sampler fault=%s seq=%u quality=0x%04x\n",
           argv[1], latest.seq, latest.quality);
    return 0;
}
