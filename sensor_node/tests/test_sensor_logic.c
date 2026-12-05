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

int main(void)
{
    CHECK(test_same_seed_repeats_five_channels() == 0);
    CHECK(test_flood_rise_endpoints_and_flash() == 0);
    CHECK(test_unknown_scenario_is_rejected() == 0);
    puts("PASS sensor logic tests");
    return 0;
}
