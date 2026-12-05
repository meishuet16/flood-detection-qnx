#include "app.h"

#include "p1_runtime.h"
#include "p1_cpb.h"
#include "p1_log.h"
#include "p1_options.h"
#include "p1_sensor_logic.h"
#include "ringbuf.h"
#include "watchdog.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/neutrino.h>
#include <time.h>

static uint64_t monotonic_ns(void)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
           (uint64_t)now.tv_nsec;
}

static int is_stall_window(const app_cfg_t *app, uint64_t elapsed_ns)
{
    return strcmp(app->scenario, "stall_sampler") == 0 &&
           elapsed_ns >= UINT64_C(2000000000) &&
           elapsed_ns < UINT64_C(3000000000);
}

void *sampler_thread(void *argument)
{
    app_cfg_t *app = argument;
    p1_simulator_t simulator;
    p1_fault_rates_t fault_rates;
    struct sigevent event;
    struct itimerspec timer_spec;
    timer_t timer;
    struct _pulse pulse;
    uint64_t start_ns;
    uint64_t previous_sample_ns = 0;
    uint64_t interval_total_ns = 0;
    uint64_t interval_min_ns = UINT64_MAX;
    uint64_t interval_max_ns = 0;
    uint64_t sample_count = 0;
    uint64_t overrun_count = 0;
    uint64_t timer_ticks = 0;
    uint32_t seq = 0;
    int timer_created = 0;

    if (app == NULL || p1_thread_startup("sampler", PRIO_SAMPLER) != 0) {
        return NULL;
    }
    if (p1_runtime_channel_id() == -1 || p1_runtime_connection_id() == -1) {
        p1_runtime_fail(ENOTCONN);
        return NULL;
    }
    if (p1_simulator_init(&simulator, app->seed, app->scenario) != 0) {
        p1_runtime_fail(EINVAL);
        return NULL;
    }
    fault_rates = p1_options_get_fault_rates();
    if (rb_init() != 0) {
        p1_runtime_fail(EIO);
        return NULL;
    }

    /* PRIO_INHERIT selects the process's initial priority on QNX (10 here),
       which would demote this priority-20 receiver after its first timer pulse. */
    SIGEV_PULSE_INIT(&event, p1_runtime_connection_id(),
                     PRIO_SAMPLER, PULSE_TIMER, 0);
    if (timer_create(CLOCK_MONOTONIC, &event, &timer) == -1) {
        p1_runtime_fail(errno);
        return NULL;
    }
    timer_created = 1;
    memset(&timer_spec, 0, sizeof(timer_spec));
    timer_spec.it_value.tv_nsec = (long)PERIOD_SAMPLER_NS;
    timer_spec.it_interval.tv_nsec = (long)PERIOD_SAMPLER_NS;
    if (timer_settime(timer, 0, &timer_spec, NULL) == -1) {
        p1_runtime_fail(errno);
        (void)timer_delete(timer);
        return NULL;
    }
    start_ns = monotonic_ns();
    if (start_ns == 0u) {
        p1_runtime_fail(errno == 0 ? EIO : errno);
        (void)timer_delete(timer);
        return NULL;
    }

    while (!atomic_load_explicit(&app->stop, memory_order_acquire)) {
        int received = MsgReceivePulse(p1_runtime_channel_id(), &pulse,
                                       sizeof(pulse), NULL);
        if (received == -1) {
            if (errno == EINTR) {
                continue;
            }
            p1_runtime_fail(errno);
            break;
        }
        if (pulse.code == PULSE_SHUTDOWN) {
            break;
        }
        if (pulse.code != PULSE_TIMER) {
            continue;
        }
        ++timer_ticks;
        {
            int overruns = timer_getoverrun(timer);
            if (overruns > 0) {
                overrun_count += (uint64_t)overruns;
            } else if (overruns == -1) {
                p1_runtime_fail(errno);
                break;
            }
        }
        {
            uint64_t logical_elapsed = (timer_ticks - 1u) * PERIOD_SAMPLER_NS;
            p1_sensor_values_t values;
            sensor_rec_t rec;
            uint64_t sample_ns;
            char sample_note[96];

            if (is_stall_window(app, logical_elapsed)) {
                continue;
            }
            sample_ns = monotonic_ns();
            if (sample_ns == 0u) {
                p1_runtime_fail(errno == 0 ? EIO : errno);
                break;
            }
            if (p1_simulator_sample(&simulator, logical_elapsed, &values) != 0 ||
                p1_simulator_apply_faults(&simulator, seq + 1u,
                                          &fault_rates, &values) != 0) {
                p1_runtime_fail(EINVAL);
                break;
            }

            memset(&rec, 0, sizeof(rec));
            rec.seq = ++seq;
            rec.sample_ts_ns = sample_ns;
            rec.level_mm = values.level_mm;
            rec.rain_um_h = values.rain_um_h;
            rec.flow_mlps = values.flow_mlps;
            rec.temp_dc = values.temp_dc;
            rec.hum_dpct = values.hum_dpct;
            rec.quality = values.quality;
            rec.risk = 0u;
            if (app->mode == MODE_BASELINE) {
                if (p1_cpb_publish_split(&rec) != 0) {
                    p1_runtime_fail(errno == 0 ? EIO : errno);
                    break;
                }
            } else {
                rb_push(&rec);
            }
            wd_kick(WD_SAMPLER);
            (void)snprintf(sample_note, sizeof(sample_note),
                "flow_mlps=%d temp_dc=%d hum_dpct=%u quality=0x%04x",
                rec.flow_mlps, rec.temp_dc, (unsigned)rec.hum_dpct,
                (unsigned)rec.quality);
            p1_log_emit_at("sampler", "SAMPLE", sample_ns, rec.seq,
                           rec.level_mm, rec.rain_um_h, sample_note);

            if (previous_sample_ns != 0u) {
                uint64_t interval = sample_ns - previous_sample_ns;
                interval_total_ns += interval;
                if (interval < interval_min_ns) {
                    interval_min_ns = interval;
                }
                if (interval > interval_max_ns) {
                    interval_max_ns = interval;
                }
            }
            previous_sample_ns = sample_ns;
            ++sample_count;
        }
    }

    if (timer_created && timer_delete(timer) == -1) {
        p1_runtime_fail(errno);
    }
    if (sample_count > 1u) {
        uint64_t interval_count = sample_count - 1u;
        uint64_t mean = interval_total_ns / interval_count;
        uint64_t jitter = interval_max_ns - interval_min_ns;
        fprintf(stderr,
                "SAMPLER_SUMMARY samples=%llu mean_interval_ns=%llu "
                "min_interval_ns=%llu max_interval_ns=%llu jitter_ns=%llu "
                "overruns=%llu\n",
                (unsigned long long)sample_count,
                (unsigned long long)mean,
                (unsigned long long)interval_min_ns,
                (unsigned long long)interval_max_ns,
                (unsigned long long)jitter,
                (unsigned long long)overrun_count);
    } else {
        fprintf(stderr, "SAMPLER_SUMMARY samples=%llu intervals=0 overruns=%llu\n",
                (unsigned long long)sample_count,
                (unsigned long long)overrun_count);
    }
    return NULL;
}
