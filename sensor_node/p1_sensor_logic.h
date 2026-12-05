#ifndef P1_SENSOR_LOGIC_H
#define P1_SENSOR_LOGIC_H

#include <stdint.h>

#define P1_QUALITY_STALE          0x0001u
#define P1_QUALITY_OUT_OF_RANGE   0x0002u
#define P1_QUALITY_INJECTED_NOISE 0x0004u
#define P1_QUALITY_MISSING        0x0008u

#define P1_FILTER_WINDOW 5u
#define P1_RISE_HISTORY 16u
#define P1_STALE_LIMIT_NS UINT64_C(500000000)

typedef enum {
    P1_RISK_NORMAL = 0,
    P1_RISK_ADVISORY = 1,
    P1_RISK_WARNING = 2,
    P1_RISK_CRITICAL = 3,
    P1_RISK_DEGRADED = 4
} p1_risk_t;

typedef enum {
    P1_SCENARIO_NORMAL,
    P1_SCENARIO_FLOOD_RISE,
    P1_SCENARIO_FLASH,
    P1_SCENARIO_STALL_SAMPLER,
    P1_SCENARIO_CPA_CONTROLLED
} p1_scenario_t;

typedef struct {
    int32_t level_mm;
    int32_t rain_um_h;
    int32_t flow_mlps;
    int16_t temp_dc;
    uint16_t hum_dpct;
    uint16_t quality;
} p1_sensor_values_t;

typedef struct {
    unsigned rng;
    int32_t previous_level_mm;
    int32_t generated_level_mm;
    int has_previous_level;
    p1_scenario_t scenario;
} p1_simulator_t;

typedef struct {
    unsigned spike_pct;
    unsigned missing_pct;
    unsigned stuck_pct;
    unsigned out_of_range_pct;
} p1_fault_rates_t;

typedef struct {
    uint32_t seq;
    uint64_t sample_ts_ns;
    int32_t level_mm;
    int32_t rain_um_h;
    uint16_t quality;
} p1_sample_view_t;

typedef struct {
    int32_t levels[P1_FILTER_WINDOW];
    unsigned level_count;
    unsigned level_next;
    uint32_t last_seq;
    int has_last_seq;
    int32_t last_confirmed_level_mm;
    int has_confirmed_level;
    uint32_t pending_jump_seq;
    uint64_t pending_jump_ts_ns;
    int32_t pending_jump_level_mm;
    int has_pending_jump;
    int32_t last_valid_level_mm;
    uint64_t last_valid_ts_ns;
    int has_valid_sample;
    uint64_t started_ts_ns;
    unsigned stuck_count;
    unsigned recovery_count;
    unsigned hysteresis_count;
    int32_t rise_levels_mm[P1_RISE_HISTORY];
    uint64_t rise_times_ns[P1_RISE_HISTORY];
    unsigned rise_count;
    unsigned rise_next;
    p1_risk_t risk;
} p1_fusion_state_t;

typedef struct {
    int raw_valid;
    int stale;
    int missing;
    int out_of_range;
    int stuck;
    int sequence_gap;
    int jump_pending;
    int jump_confirmed;
    int anomaly_rise;
    uint64_t jump_confirmation_delay_ns;
    int32_t filtered_level_mm;
    int has_filtered_level;
    p1_risk_t risk;
} p1_fusion_result_t;

int p1_simulator_init(p1_simulator_t *sim, unsigned seed, const char *scenario);
int p1_simulator_sample(p1_simulator_t *sim, uint64_t elapsed_ns,
                        p1_sensor_values_t *out);
int p1_simulator_apply_faults(p1_simulator_t *sim, uint32_t seq,
                              const p1_fault_rates_t *rates,
                              p1_sensor_values_t *values);

void p1_fusion_init(p1_fusion_state_t *state, uint64_t started_ts_ns);
int p1_fusion_update(p1_fusion_state_t *state, const p1_sample_view_t *sample,
                     uint64_t now_ns, int critical_acknowledged,
                     p1_fusion_result_t *out);
int p1_fusion_timeout(p1_fusion_state_t *state, uint64_t now_ns,
                      p1_fusion_result_t *out);

#endif
