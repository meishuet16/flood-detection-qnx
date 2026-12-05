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

