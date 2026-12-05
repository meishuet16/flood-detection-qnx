#include "p1_sensor_logic.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

static unsigned random_below(p1_simulator_t *sim, unsigned limit)
{
    return limit == 0u ? 0u : (unsigned)rand_r(&sim->rng) % limit;
}

static int scenario_from_name(const char *name, p1_scenario_t *scenario)
{
    if (name == NULL || scenario == NULL) {
        return EINVAL;
    }
    if (strcmp(name, "normal") == 0) {
        *scenario = P1_SCENARIO_NORMAL;
    } else if (strcmp(name, "flood_rise") == 0) {
        *scenario = P1_SCENARIO_FLOOD_RISE;
    } else if (strcmp(name, "flash") == 0) {
        *scenario = P1_SCENARIO_FLASH;
    } else if (strcmp(name, "stall_sampler") == 0) {
        *scenario = P1_SCENARIO_STALL_SAMPLER;
    } else if (strcmp(name, "cpa_controlled") == 0) {
        *scenario = P1_SCENARIO_CPA_CONTROLLED;
    } else {
        return EINVAL;
    }
    return 0;
}

int p1_simulator_init(p1_simulator_t *sim, unsigned seed, const char *scenario)
{
    p1_scenario_t parsed;
    int error;

    if (sim == NULL) {
        return EINVAL;
    }
    error = scenario_from_name(scenario, &parsed);
    if (error != 0) {
        return error;
    }
    memset(sim, 0, sizeof(*sim));
    sim->rng = seed;
    sim->scenario = parsed;
    return 0;
}

static int32_t base_level_mm(const p1_simulator_t *sim, uint64_t elapsed_ns)
{
    uint64_t rise_ns;

    switch (sim->scenario) {
    case P1_SCENARIO_FLOOD_RISE:
        rise_ns = elapsed_ns > UINT64_C(60000000000)
                      ? UINT64_C(60000000000)
                      : elapsed_ns;
        return 1000 + (int32_t)(1800u * rise_ns / UINT64_C(60000000000));
    case P1_SCENARIO_FLASH:
        return elapsed_ns >= UINT64_C(1000000000) ? 2600 : 1000;
    case P1_SCENARIO_NORMAL:
    case P1_SCENARIO_STALL_SAMPLER:
    case P1_SCENARIO_CPA_CONTROLLED:
    default:
        return 1000;
    }
}

static int32_t approximate_gaussian_noise_mm(p1_simulator_t *sim)
{
    int sum = 0;
    unsigned i;

    /* Twelve uniforms approximate a normal distribution without libm. */
    for (i = 0; i < 12u; ++i) {
        sum += (int)random_below(sim, 1000u);
    }
    return (sum - 6000) / 100;
}

int p1_simulator_sample(p1_simulator_t *sim, uint64_t elapsed_ns,
                        p1_sensor_values_t *out)
{
    int32_t base;
    uint64_t rise_ns;

    if (sim == NULL || out == NULL) {
        return EINVAL;
    }

    base = base_level_mm(sim, elapsed_ns);
    out->level_mm = base + approximate_gaussian_noise_mm(sim);
    if (out->level_mm < 0) {
        out->level_mm = 0;
    }
    if (out->level_mm > 10000) {
        out->level_mm = 10000;
    }
    sim->generated_level_mm = out->level_mm;

    rise_ns = elapsed_ns > UINT64_C(60000000000)
                  ? UINT64_C(60000000000)
                  : elapsed_ns;
    if (sim->scenario == P1_SCENARIO_FLOOD_RISE) {
        out->rain_um_h = 5000 + (int32_t)(30000u * rise_ns / UINT64_C(60000000000));
        out->flow_mlps = 3000 + (int32_t)(6000u * rise_ns / UINT64_C(60000000000));
    } else if (sim->scenario == P1_SCENARIO_FLASH &&
               elapsed_ns >= UINT64_C(1000000000)) {
        out->rain_um_h = 30000;
        out->flow_mlps = 8000;
    } else {
        out->rain_um_h = 5000 + (int32_t)random_below(sim, 3001u);
        out->flow_mlps = 2500 + (int32_t)random_below(sim, 1001u);
    }

    out->temp_dc = (int16_t)(250 + (int)random_below(sim, 11u) - 5);
    out->hum_dpct = (uint16_t)(700 + (int)random_below(sim, 51u) - 25);
    out->quality = 0;
    return 0;
}

static int fault_selected(p1_simulator_t *sim, unsigned probability_pct)
{
    return probability_pct != 0u && random_below(sim, 100u) < probability_pct;
}

int p1_simulator_apply_faults(p1_simulator_t *sim, uint32_t seq,
                              const p1_fault_rates_t *rates,
                              p1_sensor_values_t *values)
{
    int stuck;

    if (sim == NULL || rates == NULL || values == NULL || seq == 0u ||
        rates->spike_pct > 100u || rates->missing_pct > 100u ||
        rates->stuck_pct > 100u || rates->out_of_range_pct > 100u) {
        return EINVAL;
    }

    if (fault_selected(sim, rates->missing_pct)) {
        values->quality |= P1_QUALITY_MISSING;
        values->level_mm = 0;
        return 0;
    }

    stuck = fault_selected(sim, rates->stuck_pct);
    if (stuck && sim->has_previous_level) {
        values->level_mm = sim->previous_level_mm;
    } else if (fault_selected(sim, rates->spike_pct)) {
        values->level_mm += 1600;
        values->quality |= P1_QUALITY_INJECTED_NOISE;
    }

    if (fault_selected(sim, rates->out_of_range_pct)) {
        values->level_mm = 11000;
        values->quality |= P1_QUALITY_OUT_OF_RANGE;
    }

    sim->previous_level_mm = values->level_mm;
    sim->has_previous_level = 1;
    return 0;
}

static int32_t absolute_delta(int32_t a, int32_t b)
{
    int64_t delta = (int64_t)a - (int64_t)b;

    if (delta < 0) {
        delta = -delta;
    }
    return (int32_t)delta;
}

static int32_t median_level(const p1_fusion_state_t *state)
{
    int32_t ordered[P1_FILTER_WINDOW];
    unsigned i;
    unsigned j;

    for (i = 0; i < state->level_count; ++i) {
        int32_t value = state->levels[i];
        j = i;
        while (j > 0u && ordered[j - 1u] > value) {
            ordered[j] = ordered[j - 1u];
            --j;
        }
        ordered[j] = value;
    }
    if ((state->level_count & 1u) != 0u) {
        return ordered[state->level_count / 2u];
    }
    return (ordered[state->level_count / 2u - 1u] +
            ordered[state->level_count / 2u]) / 2;
}

static void insert_level(p1_fusion_state_t *state, int32_t level_mm)
{
    state->levels[state->level_next] = level_mm;
    state->level_next = (state->level_next + 1u) % P1_FILTER_WINDOW;
    if (state->level_count < P1_FILTER_WINDOW) {
        ++state->level_count;
    }
}

static int update_rise_history(p1_fusion_state_t *state, uint64_t sample_ts_ns,
                               int32_t filtered_level_mm)
{
    unsigned i;
    int rising = 0;

    for (i = 0; i < state->rise_count; ++i) {
        unsigned index = (state->rise_next + P1_RISE_HISTORY - state->rise_count + i) %
                         P1_RISE_HISTORY;
        uint64_t earlier_ts = state->rise_times_ns[index];
        if (sample_ts_ns >= earlier_ts &&
            sample_ts_ns - earlier_ts <= UINT64_C(1000000000) &&
            filtered_level_mm - state->rise_levels_mm[index] >= 50) {
            rising = 1;
            break;
        }
    }

    state->rise_levels_mm[state->rise_next] = filtered_level_mm;
    state->rise_times_ns[state->rise_next] = sample_ts_ns;
    state->rise_next = (state->rise_next + 1u) % P1_RISE_HISTORY;
    if (state->rise_count < P1_RISE_HISTORY) {
        ++state->rise_count;
    }
    return rising;
}

static p1_risk_t risk_from_values(int raw_valid, int32_t raw_level_mm,
                                  int32_t filtered_level_mm, int32_t rain_um_h,
                                  int rising)
{
    if (raw_valid && raw_level_mm >= 2500) {
        return P1_RISK_CRITICAL;
    }
    if (filtered_level_mm >= 2000 ||
        (filtered_level_mm >= 1700 && rain_um_h >= 30000)) {
        return P1_RISK_WARNING;
    }
    if (filtered_level_mm >= 1500 || rising) {
        return P1_RISK_ADVISORY;
    }
    return P1_RISK_NORMAL;
}

static void check_degraded_timeout(p1_fusion_state_t *state, uint64_t now_ns)
{
    uint64_t last_data_ns = state->has_valid_sample
                                ? state->last_valid_ts_ns
                                : state->started_ts_ns;

    if (state->risk != P1_RISK_CRITICAL && now_ns >= last_data_ns &&
        now_ns - last_data_ns > P1_STALE_LIMIT_NS) {
        state->risk = P1_RISK_DEGRADED;
        state->recovery_count = 0;
    }
}

void p1_fusion_init(p1_fusion_state_t *state, uint64_t started_ts_ns)
{
    if (state == NULL) {
        return;
    }
    memset(state, 0, sizeof(*state));
    state->started_ts_ns = started_ts_ns;
    state->risk = P1_RISK_NORMAL;
}

int p1_fusion_update(p1_fusion_state_t *state, const p1_sample_view_t *sample,
                     uint64_t now_ns, int critical_acknowledged,
                     p1_fusion_result_t *out)
{
    int usable;
    int rising;
    int warning_entry;
    int previously_valid;
    uint64_t previous_valid_ts;

    if (state == NULL || sample == NULL || out == NULL || sample->seq == 0u) {
        return EINVAL;
    }
    memset(out, 0, sizeof(*out));

    if (state->has_last_seq && sample->seq != state->last_seq + 1u) {
        out->sequence_gap = 1;
        state->has_pending_jump = 0;
    }
    state->last_seq = sample->seq;
    state->has_last_seq = 1;

    out->missing = (sample->quality & P1_QUALITY_MISSING) != 0u;
    out->stale = (sample->quality & P1_QUALITY_STALE) != 0u ||
                 sample->sample_ts_ns > now_ns ||
                 (state->has_valid_sample &&
                  sample->sample_ts_ns < state->last_valid_ts_ns) ||
                 now_ns - sample->sample_ts_ns > P1_STALE_LIMIT_NS;
    out->out_of_range = (sample->quality & P1_QUALITY_OUT_OF_RANGE) != 0u ||
                        sample->level_mm < 0 || sample->level_mm > 10000;
    usable = !out->missing && !out->stale && !out->out_of_range;
    if (!usable) {
        state->stuck_count = 0;
        state->has_pending_jump = 0;
        state->recovery_count = 0;
        check_degraded_timeout(state, now_ns);
        out->risk = state->risk;
        if (state->level_count > 0u) {
            out->filtered_level_mm = median_level(state);
            out->has_filtered_level = 1;
        }
        return 0;
    }

    if (state->has_pending_jump) {
        int confirms = sample->seq == state->pending_jump_seq + 1u &&
                       absolute_delta(sample->level_mm,
                                      state->pending_jump_level_mm) <= 100;
        if (confirms) {
            out->jump_confirmed = 1;
            if (sample->sample_ts_ns >= state->pending_jump_ts_ns) {
                out->jump_confirmation_delay_ns =
                    sample->sample_ts_ns - state->pending_jump_ts_ns;
            }
        }
        state->has_pending_jump = 0;
    }

    if (!out->jump_confirmed && state->has_confirmed_level &&
        absolute_delta(sample->level_mm, state->last_confirmed_level_mm) > 500) {
        state->pending_jump_seq = sample->seq;
        state->pending_jump_ts_ns = sample->sample_ts_ns;
        state->pending_jump_level_mm = sample->level_mm;
        state->has_pending_jump = 1;
        state->stuck_count = 0;
        out->jump_pending = 1;
        check_degraded_timeout(state, now_ns);
        out->risk = state->risk;
        if (state->level_count > 0u) {
            out->filtered_level_mm = median_level(state);
            out->has_filtered_level = 1;
        }
        return 0;
    }

    if (state->has_confirmed_level &&
        sample->level_mm == state->last_confirmed_level_mm) {
        ++state->stuck_count;
    } else {
        state->stuck_count = 1u;
    }
    if (state->stuck_count >= 10u) {
        out->stuck = 1;
        state->recovery_count = 0;
        check_degraded_timeout(state, now_ns);
        out->risk = state->risk;
        if (state->level_count > 0u) {
            out->filtered_level_mm = median_level(state);
            out->has_filtered_level = 1;
        }
        return 0;
    }

    out->raw_valid = 1;
    insert_level(state, sample->level_mm);
    out->filtered_level_mm = median_level(state);
    out->has_filtered_level = 1;
    rising = update_rise_history(state, sample->sample_ts_ns,
                                 out->filtered_level_mm);

    previously_valid = state->has_valid_sample;
    previous_valid_ts = state->last_valid_ts_ns;
    if (previously_valid && sample->sample_ts_ns > previous_valid_ts &&
        sample->sample_ts_ns - previous_valid_ts <= UINT64_C(1000000000) &&
        sample->level_mm - state->last_valid_level_mm >= 200) {
        out->anomaly_rise = 1;
    }
    if (state->risk != P1_RISK_CRITICAL && previously_valid &&
        sample->sample_ts_ns > previous_valid_ts &&
        sample->sample_ts_ns - previous_valid_ts > P1_STALE_LIMIT_NS) {
        state->risk = P1_RISK_DEGRADED;
        state->recovery_count = 0;
    }
    state->has_valid_sample = 1;
    state->last_valid_ts_ns = sample->sample_ts_ns;
    state->last_valid_level_mm = sample->level_mm;
    state->last_confirmed_level_mm = sample->level_mm;
    state->has_confirmed_level = 1;

    warning_entry = out->filtered_level_mm >= 2000 ||
                    (out->filtered_level_mm >= 1700 &&
                     sample->rain_um_h >= 30000);
    if (state->risk == P1_RISK_CRITICAL) {
        if (sample->level_mm >= 2500) {
            state->hysteresis_count = 0;
        } else if (critical_acknowledged &&
                   out->filtered_level_mm < 2300) {
            state->risk = risk_from_values(1, sample->level_mm,
                                           out->filtered_level_mm,
                                           sample->rain_um_h, rising);
            state->hysteresis_count = 0;
        }
    } else if (sample->level_mm >= 2500) {
        state->risk = P1_RISK_CRITICAL;
        state->hysteresis_count = 0;
        state->recovery_count = 0;
    } else if (state->risk == P1_RISK_DEGRADED) {
        ++state->recovery_count;
        if (state->recovery_count >= 5u) {
            state->risk = risk_from_values(1, sample->level_mm,
                                           out->filtered_level_mm,
                                           sample->rain_um_h, rising);
            state->recovery_count = 0;
        }
    } else if (warning_entry) {
        state->risk = P1_RISK_WARNING;
        state->hysteresis_count = 0;
    } else if (state->risk == P1_RISK_NORMAL) {
        if (out->filtered_level_mm >= 1500 || rising) {
            state->risk = P1_RISK_ADVISORY;
            state->hysteresis_count = 0;
        }
    } else if (state->risk == P1_RISK_ADVISORY) {
        if (out->filtered_level_mm < 1400) {
            ++state->hysteresis_count;
            if (state->hysteresis_count >= 10u) {
                state->risk = P1_RISK_NORMAL;
                state->hysteresis_count = 0;
            }
        } else {
            state->hysteresis_count = 0;
        }
    } else if (state->risk == P1_RISK_WARNING) {
        if (out->filtered_level_mm < 1900) {
            ++state->hysteresis_count;
            if (state->hysteresis_count >= 10u) {
                state->risk = (out->filtered_level_mm >= 1400 || rising)
                                  ? P1_RISK_ADVISORY
                                  : P1_RISK_NORMAL;
                state->hysteresis_count = 0;
            }
        } else {
            state->hysteresis_count = 0;
        }
    }

    out->risk = state->risk;
    return 0;
}

int p1_fusion_timeout(p1_fusion_state_t *state, uint64_t now_ns,
                      p1_fusion_result_t *out)
{
    if (state == NULL || out == NULL) {
        return EINVAL;
    }
    memset(out, 0, sizeof(*out));
    check_degraded_timeout(state, now_ns);
    if (state->level_count > 0u) {
        out->filtered_level_mm = median_level(state);
        out->has_filtered_level = 1;
    }
    out->risk = state->risk;
    return 0;
}

