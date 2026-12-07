#include "app.h"

#include "p1_runtime.h"
#include "p1_anomaly.h"
#include "p1_cpb.h"
#include "p1_fusion_metrics.h"
#include "p1_log.h"
#include "p1_sensor_logic.h"
#include "ringbuf.h"
#include "shared_state.h"
#include "watchdog.h"

#include <errno.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>

static _Atomic uint64_t detected_races;

uint64_t p1_fusion_race_count(void)
{
    return atomic_load_explicit(&detected_races, memory_order_acquire);
}

static uint64_t monotonic_ns(void)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) +
           (uint64_t)now.tv_nsec;
}

static risk_t shared_risk(p1_risk_t risk)
{
    return (risk_t)risk;
}

static void publish_if_changed(p1_fusion_state_t *state,
                               p1_risk_t *last_published,
                               const sensor_rec_t *cause)
{
    if (state->risk == *last_published) {
        return;
    }
    shared_state_publish(shared_risk(state->risk), cause->seq,
                         cause->sample_ts_ns, cause->level_mm);
    fprintf(stderr, "STATE seq=%u risk=%u level_mm=%d\n", cause->seq,
            (unsigned)state->risk, cause->level_mm);
    p1_log_emit("fusion", "STATE", cause->seq, state->risk,
                cause->level_mm, "risk transition");
    *last_published = state->risk;
}

void *fusion_thread(void *argument)
{
    app_cfg_t *app = argument;
    p1_fusion_state_t state;
    p1_risk_t last_published = P1_RISK_NORMAL;
    sensor_rec_t latest = {0};
    uint32_t last_seq = 0u;
    uint64_t records_processed = 0u;
    uint64_t skipped_records = 0u;
    uint64_t invalid_records = 0u;
    uint64_t event_generation = 0u;

    if (app == NULL || p1_thread_startup("fusion", PRIO_FUSION) != 0) {
        return NULL;
    }
    atomic_store_explicit(&detected_races, 0u, memory_order_release);
    if (rb_init() != 0) {
        p1_runtime_fail(EIO);
        return NULL;
    }
    p1_fusion_init(&state, monotonic_ns());
    p1_log_emit("fusion", "STATE", 0u, P1_RISK_NORMAL, 0,
                "initial state");
    fprintf(stderr, "STATE seq=0 risk=%u level_mm=0\n",
            (unsigned)P1_RISK_NORMAL);

    while (!atomic_load_explicit(&app->stop, memory_order_acquire)) {
        sensor_rec_t rec;
        uint32_t skipped = 0u;
        int received;
        uint64_t now_ns;
        p1_fusion_result_t result;

        if (app->mode == MODE_BASELINE) {
            received = rb_wait_event(&event_generation, &app->stop);
            if (received == 0) {
                uint32_t seq_level;
                uint32_t seq_rain;
                int consistent = p1_cpb_snapshot(&rec, &seq_level, &seq_rain);

                if (consistent < 0) {
                    p1_runtime_fail(errno == 0 ? EIO : errno);
                    break;
                }
                if (consistent == 0) {
                    atomic_fetch_add_explicit(&detected_races, 1u,
                                              memory_order_release);
                    p1_log_emit("fusion", "RACE_DETECTED", seq_level,
                                seq_level, seq_rain, "split CPB snapshot");
                    wd_kick(WD_FUSION);
                    continue;
                }
                last_seq = rec.seq;
            }
        } else {
            received = rb_wait_next(&rec, &last_seq, &app->stop, &skipped);
        }
        now_ns = monotonic_ns();

        if (now_ns == 0u) {
            p1_runtime_fail(errno == 0 ? EIO : errno);
            break;
        }
        if (received == -1) {
            p1_runtime_fail(errno == 0 ? EIO : errno);
            break;
        }
        if (received == 0) {
            p1_sample_view_t sample;
            alarm_state_t alarm;
            p1_risk_t previous_risk = state.risk;

            sample.seq = rec.seq;
            sample.sample_ts_ns = rec.sample_ts_ns;
            sample.level_mm = rec.level_mm;
            sample.rain_um_h = rec.rain_um_h;
            sample.quality = rec.quality;
            shared_state_get(&alarm);
            if (p1_fusion_update(&state, &sample, now_ns, alarm.acked,
                                 &result) != 0) {
                p1_runtime_fail(EINVAL);
                break;
            }
            latest = rec;
            ++records_processed;
            skipped_records += skipped;
            if (!result.raw_valid) ++invalid_records;
            {
                char note[96];
                (void)snprintf(note, sizeof(note),
                    "raw_valid=%d filtered_mm=%d jump_confirmed=%d",
                    result.raw_valid, result.has_filtered_level
                        ? result.filtered_level_mm : -1,
                    result.jump_confirmed);
                p1_log_emit("fusion", "FUSE", rec.seq, result.risk,
                            result.has_filtered_level
                                ? result.filtered_level_mm : -1, note);
            }
            publish_if_changed(&state, &last_published, &latest);
            if (result.anomaly_rise ||
                (previous_risk != P1_RISK_CRITICAL &&
                 result.risk == P1_RISK_CRITICAL)) {
                if (p1_anomaly_send(rec.seq, rec.level_mm,
                                    rec.sample_ts_ns) == 0) {
                    fprintf(stderr, "PULSE seq=%u level_mm=%d\n",
                            rec.seq, rec.level_mm);
                    p1_log_emit("fusion", "PULSE", rec.seq, rec.level_mm,
                                result.risk, "anomaly pulse queued");
                } else {
                    fprintf(stderr, "PULSE_FAIL seq=%u\n", rec.seq);
                    p1_log_emit("fusion", "PULSE", rec.seq, rec.level_mm,
                                errno, "anomaly pulse unavailable");
                }
            }
        } else if (p1_fusion_timeout(&state, now_ns, &result) != 0) {
            p1_runtime_fail(EINVAL);
            break;
        } else {
            publish_if_changed(&state, &last_published, &latest);
        }

        wd_kick(WD_FUSION);
    }
    fprintf(stderr,
            "FUSION_SUMMARY records=%llu skipped=%llu invalid=%llu\n",
            (unsigned long long)records_processed,
            (unsigned long long)skipped_records,
            (unsigned long long)invalid_records);
    fprintf(stderr, "RACE_DETECTED count=%llu\n",
            (unsigned long long)p1_fusion_race_count());
    return NULL;
}
