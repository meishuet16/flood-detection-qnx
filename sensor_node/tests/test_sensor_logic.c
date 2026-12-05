#include "../p1_sensor_logic.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static int same_values(const p1_sensor_values_t *a, const p1_sensor_values_t *b)
{
    return a->level_mm == b->level_mm && a->rain_um_h == b->rain_um_h &&
           a->flow_mlps == b->flow_mlps && a->temp_dc == b->temp_dc &&
           a->hum_dpct == b->hum_dpct && a->quality == b->quality;
}

static p1_sample_view_t make_sample(uint32_t seq, uint64_t ts_ns,
                                    int32_t level_mm, uint16_t quality)
{
    p1_sample_view_t sample;

    memset(&sample, 0, sizeof(sample));
    sample.seq = seq;
    sample.sample_ts_ns = ts_ns;
    sample.level_mm = level_mm;
    sample.rain_um_h = 5000;
    sample.quality = quality;
    return sample;
}

static void feed_level(p1_fusion_state_t *state, uint32_t seq,
                       uint64_t ts_ns, int32_t level_mm,
                       int acknowledged, p1_fusion_result_t *result)
{
    p1_sample_view_t sample = make_sample(seq, ts_ns, level_mm, 0u);
    (void)p1_fusion_update(state, &sample, ts_ns, acknowledged, result);
}

static int test_same_seed_repeats_five_channels(void)
{
    p1_simulator_t first;
    p1_simulator_t second;
    p1_sensor_values_t a;
    p1_sensor_values_t b;
    unsigned i;

    CHECK(p1_simulator_init(&first, 3143u, "flood_rise") == 0);
    CHECK(p1_simulator_init(&second, 3143u, "flood_rise") == 0);
    for (i = 0; i < 20u; ++i) {
        uint64_t elapsed = (uint64_t)i * UINT64_C(100000000);
        CHECK(p1_simulator_sample(&first, elapsed, &a) == 0);
        CHECK(p1_simulator_sample(&second, elapsed, &b) == 0);
        CHECK(same_values(&a, &b));
        CHECK(a.level_mm >= 0 && a.level_mm <= 10000);
        CHECK(a.rain_um_h >= 0);
        CHECK(a.flow_mlps >= 0);
        CHECK(a.temp_dc >= -500 && a.temp_dc <= 800);
        CHECK(a.hum_dpct <= 1000);
    }
    return 0;
}

static int test_flood_rise_endpoints_and_flash(void)
{
    p1_simulator_t rise;
    p1_simulator_t flash;
    p1_sensor_values_t start;
    p1_sensor_values_t end;
    p1_sensor_values_t before;
    p1_sensor_values_t after;

    CHECK(p1_simulator_init(&rise, 9u, "flood_rise") == 0);
    CHECK(p1_simulator_sample(&rise, 0, &start) == 0);
    CHECK(p1_simulator_sample(&rise, UINT64_C(60000000000), &end) == 0);
    CHECK(abs(start.level_mm - 1000) <= 30);
    CHECK(abs(end.level_mm - 2800) <= 30);

    CHECK(p1_simulator_init(&flash, 10u, "flash") == 0);
    CHECK(p1_simulator_sample(&flash, 0, &before) == 0);
    CHECK(p1_simulator_sample(&flash, UINT64_C(1000000000), &after) == 0);
    CHECK(abs(before.level_mm - 1000) <= 30);
    CHECK(abs(after.level_mm - 2600) <= 30);
    return 0;
}

static int test_unknown_scenario_is_rejected(void)
{
    p1_simulator_t sim;

    CHECK(p1_simulator_init(&sim, 1u, "invented") != 0);
    return 0;
}

static int test_fault_injection_flags_invalid_readings(void)
{
    p1_simulator_t sim;
    p1_sensor_values_t values;
    p1_fault_rates_t rates = {0u, 100u, 0u, 0u};

    CHECK(p1_simulator_init(&sim, 22u, "normal") == 0);
    CHECK(p1_simulator_sample(&sim, 0, &values) == 0);
    CHECK(p1_simulator_apply_faults(&sim, 1u, &rates, &values) == 0);
    CHECK((values.quality & P1_QUALITY_MISSING) != 0u);
    CHECK(values.level_mm == 0);

    rates.missing_pct = 0u;
    rates.out_of_range_pct = 100u;
    CHECK(p1_simulator_sample(&sim, UINT64_C(100000000), &values) == 0);
    CHECK(p1_simulator_apply_faults(&sim, 2u, &rates, &values) == 0);
    CHECK((values.quality & P1_QUALITY_OUT_OF_RANGE) != 0u);
    CHECK(values.level_mm > 10000);

    rates.out_of_range_pct = 0u;
    rates.spike_pct = 100u;
    CHECK(p1_simulator_sample(&sim, UINT64_C(200000000), &values) == 0);
    CHECK(p1_simulator_apply_faults(&sim, 3u, &rates, &values) == 0);
    CHECK((values.quality & P1_QUALITY_INJECTED_NOISE) != 0u);
    CHECK(values.level_mm > 2500);
    return 0;
}

static int test_stuck_fault_repeats_previous_emitted_value(void)
{
    p1_simulator_t sim;
    p1_sensor_values_t first;
    p1_sensor_values_t second;
    p1_fault_rates_t no_faults = {0u, 0u, 0u, 0u};
    p1_fault_rates_t stuck = {0u, 0u, 100u, 0u};

    CHECK(p1_simulator_init(&sim, 23u, "flood_rise") == 0);
    CHECK(p1_simulator_sample(&sim, 0, &first) == 0);
    CHECK(p1_simulator_apply_faults(&sim, 1u, &no_faults, &first) == 0);
    CHECK(p1_simulator_sample(&sim, UINT64_C(10000000000), &second) == 0);
    CHECK(p1_simulator_apply_faults(&sim, 2u, &stuck, &second) == 0);
    CHECK(second.level_mm == first.level_mm);
    return 0;
}

static int test_fault_probability_is_bounded(void)
{
    p1_simulator_t sim;
    p1_sensor_values_t values;
    p1_fault_rates_t invalid = {101u, 0u, 0u, 0u};

    CHECK(p1_simulator_init(&sim, 1u, "normal") == 0);
    CHECK(p1_simulator_sample(&sim, 0, &values) == 0);
    CHECK(p1_simulator_apply_faults(&sim, 1u, &invalid, &values) != 0);
    return 0;
}

static int test_five_sample_median_rejects_one_small_spike(void)
{
    p1_fusion_state_t state;
    p1_fusion_result_t result;
    unsigned i;

    p1_fusion_init(&state, 0);
    for (i = 0; i < 4u; ++i) {
        feed_level(&state, i + 1u, (uint64_t)i * UINT64_C(100000000),
                   1000, 0, &result);
    }
    feed_level(&state, 5u, UINT64_C(400000000), 1050, 0, &result);
    CHECK(result.raw_valid);
    CHECK(result.has_filtered_level);
    CHECK(result.filtered_level_mm == 1000);
    return 0;
}

static int test_flash_jump_needs_next_sample_and_uses_confirming_sample(void)
{
    p1_fusion_state_t spike_state;
    p1_fusion_state_t flash_state;
    p1_fusion_result_t result;
    p1_sample_view_t sample;

    p1_fusion_init(&spike_state, 0);
    feed_level(&spike_state, 1u, 0, 1000, 0, &result);
    sample = make_sample(2u, UINT64_C(100000000), 2600,
                         P1_QUALITY_INJECTED_NOISE);
    CHECK(p1_fusion_update(&spike_state, &sample, sample.sample_ts_ns, 0,
                           &result) == 0);
    CHECK(!result.raw_valid && result.jump_pending);
    sample = make_sample(3u, UINT64_C(200000000), 1000,
                         P1_QUALITY_INJECTED_NOISE);
    CHECK(p1_fusion_update(&spike_state, &sample, sample.sample_ts_ns, 0,
                           &result) == 0);
    CHECK(result.raw_valid && !result.jump_confirmed);
    CHECK(result.risk != P1_RISK_CRITICAL);

    p1_fusion_init(&flash_state, 0);
    feed_level(&flash_state, 1u, 0, 1000, 0, &result);
    sample = make_sample(2u, UINT64_C(100000000), 2600,
                         P1_QUALITY_INJECTED_NOISE);
    CHECK(p1_fusion_update(&flash_state, &sample, sample.sample_ts_ns, 0,
                           &result) == 0);
    sample = make_sample(3u, UINT64_C(200000000), 2605,
                         P1_QUALITY_INJECTED_NOISE);
    CHECK(p1_fusion_update(&flash_state, &sample, sample.sample_ts_ns, 0,
                           &result) == 0);
    CHECK(result.raw_valid && result.jump_confirmed);
    CHECK(result.jump_confirmation_delay_ns == UINT64_C(100000000));
    CHECK(result.risk == P1_RISK_CRITICAL);
    return 0;
}

static int test_stale_missing_range_and_stuck_samples_are_invalid(void)
{
    p1_fusion_state_t state;
    p1_fusion_result_t result;
    p1_sample_view_t sample;
    unsigned i;

    p1_fusion_init(&state, 0);
    sample = make_sample(1u, 0, 1000, 0u);
    CHECK(p1_fusion_update(&state, &sample, P1_STALE_LIMIT_NS + 1u, 0,
                           &result) == 0);
    CHECK(result.stale && !result.raw_valid);

    sample = make_sample(2u, UINT64_C(600000000), 1000,
                         P1_QUALITY_MISSING);
    CHECK(p1_fusion_update(&state, &sample, sample.sample_ts_ns, 0,
                           &result) == 0);
    CHECK(result.missing && !result.raw_valid);

    sample = make_sample(3u, UINT64_C(700000000), 11000,
                         P1_QUALITY_OUT_OF_RANGE);
    CHECK(p1_fusion_update(&state, &sample, sample.sample_ts_ns, 0,
                           &result) == 0);
    CHECK(result.out_of_range && !result.raw_valid);

    p1_fusion_init(&state, 0);
    for (i = 0; i < 10u; ++i) {
        sample = make_sample(i + 1u, (uint64_t)i * UINT64_C(100000000),
                             1000, 0u);
        CHECK(p1_fusion_update(&state, &sample, sample.sample_ts_ns, 0,
                               &result) == 0);
    }
    CHECK(result.stuck && !result.raw_valid);
    return 0;
}

static int test_degraded_state_requires_five_valid_samples_to_recover(void)
{
    p1_fusion_state_t state;
    p1_fusion_result_t result;
    p1_sample_view_t sample;
    unsigned i;

    p1_fusion_init(&state, 0);
    sample = make_sample(1u, 0, 1000, 0u);
    CHECK(p1_fusion_update(&state, &sample, 0, 0, &result) == 0);
    sample = make_sample(2u, UINT64_C(100000000), 1000, 0u);
    CHECK(p1_fusion_update(&state, &sample, UINT64_C(700000001), 0,
                           &result) == 0);
    CHECK(result.risk == P1_RISK_DEGRADED);

    for (i = 0; i < 5u; ++i) {
        uint32_t seq = i + 3u;
        uint64_t ts = UINT64_C(800000000) + (uint64_t)i * UINT64_C(100000000);
        feed_level(&state, seq, ts, 1000, 0, &result);
        if (i < 4u) {
            CHECK(result.risk == P1_RISK_DEGRADED);
        }
    }
    CHECK(result.risk == P1_RISK_NORMAL);
    return 0;
}

static int test_risk_entry_hysteresis_and_critical_ack(void)
{
    p1_fusion_state_t state;
    p1_fusion_result_t result;
    p1_sample_view_t sample;
    unsigned i;

    p1_fusion_init(&state, 0);
    feed_level(&state, 1u, 0, 1500, 0, &result);
    CHECK(result.risk == P1_RISK_ADVISORY);
    for (i = 0; i < 10u; ++i) {
        feed_level(&state, i + 2u,
                   UINT64_C(100000000) + (uint64_t)i * UINT64_C(100000000),
                   1000 + (int32_t)i, 0, &result);
    }
    CHECK(result.risk == P1_RISK_NORMAL);

    p1_fusion_init(&state, 0);
    feed_level(&state, 1u, 0, 2200, 0, &result);
    CHECK(result.risk == P1_RISK_WARNING);
    sample = make_sample(2u, UINT64_C(100000000), 2600, 0u);
    CHECK(p1_fusion_update(&state, &sample, sample.sample_ts_ns, 0,
                           &result) == 0);
    sample = make_sample(3u, UINT64_C(200000000), 2600, 0u);
    CHECK(p1_fusion_update(&state, &sample, sample.sample_ts_ns, 0,
                           &result) == 0);
    CHECK(result.risk == P1_RISK_CRITICAL);
    for (i = 0; i < 5u; ++i) {
        feed_level(&state, i + 4u,
                   UINT64_C(300000000) + (uint64_t)i * UINT64_C(100000000),
                   2200, i == 4u, &result);
    }
    CHECK(result.has_filtered_level && result.filtered_level_mm < 2300);
    CHECK(result.risk == P1_RISK_WARNING);
    return 0;
}

static int test_rise_rate_triggers_advisory_without_high_absolute_level(void)
{
    p1_fusion_state_t state;
    p1_fusion_result_t result;
    unsigned i;

    p1_fusion_init(&state, 0);
    for (i = 0; i <= 10u; ++i) {
        feed_level(&state, i + 1u,
                   (uint64_t)i * UINT64_C(100000000),
                   1000 + (int32_t)i * 10, 0, &result);
    }
    CHECK(result.risk == P1_RISK_ADVISORY);
    CHECK(result.filtered_level_mm < 1500);
    return 0;
}

static int test_twenty_centimeter_raw_rise_is_an_anomaly(void)
{
    p1_fusion_state_t state;
    p1_fusion_result_t result;
    p1_sample_view_t sample;

    p1_fusion_init(&state, 0);
    feed_level(&state, 1u, 0, 1000, 0, &result);
    sample = make_sample(2u, UINT64_C(100000000), 1200, 0u);
    CHECK(p1_fusion_update(&state, &sample, sample.sample_ts_ns, 0,
                           &result) == 0);
    CHECK(result.raw_valid);
    CHECK(result.anomaly_rise);
    return 0;
}

static int test_fusion_timeout_marks_data_degraded_without_new_record(void)
{
    p1_fusion_state_t state;
    p1_fusion_result_t result;

    p1_fusion_init(&state, 0);
    feed_level(&state, 1u, 0, 1000, 0, &result);
    CHECK(p1_fusion_timeout(&state, P1_STALE_LIMIT_NS + 1u, &result) == 0);
    CHECK(result.risk == P1_RISK_DEGRADED);

    p1_fusion_init(&state, 0);
    feed_level(&state, 1u, 0, 2600, 0, &result);
    CHECK(result.risk == P1_RISK_CRITICAL);
    CHECK(p1_fusion_timeout(&state, P1_STALE_LIMIT_NS + 1u, &result) == 0);
    CHECK(result.risk == P1_RISK_CRITICAL);
    return 0;
}

int main(void)
{
    CHECK(test_same_seed_repeats_five_channels() == 0);
    CHECK(test_flood_rise_endpoints_and_flash() == 0);
    CHECK(test_unknown_scenario_is_rejected() == 0);
    CHECK(test_fault_injection_flags_invalid_readings() == 0);
    CHECK(test_stuck_fault_repeats_previous_emitted_value() == 0);
    CHECK(test_fault_probability_is_bounded() == 0);
    CHECK(test_five_sample_median_rejects_one_small_spike() == 0);
    CHECK(test_flash_jump_needs_next_sample_and_uses_confirming_sample() == 0);
    CHECK(test_stale_missing_range_and_stuck_samples_are_invalid() == 0);
    CHECK(test_degraded_state_requires_five_valid_samples_to_recover() == 0);
    CHECK(test_risk_entry_hysteresis_and_critical_ack() == 0);
    CHECK(test_rise_rate_triggers_advisory_without_high_absolute_level() == 0);
    CHECK(test_twenty_centimeter_raw_rise_is_an_anomaly() == 0);
    CHECK(test_fusion_timeout_marks_data_degraded_without_new_record() == 0);
    puts("PASS sensor logic tests");
    return 0;
}
