#ifndef P4_TELEMETRY_H
#define P4_TELEMETRY_H

#include "flood_cfg.h"
#include "flood_msg.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>

#define P4_QUEUE_CAPACITY 64u
#define P4_HISTORY_CAPACITY 60u
#define P4_MAX_HOST 64u
#define P4_MAX_SCENARIO 32u
#define P4_MAX_LOG_DIR 256u
#define P4_IPC_TIMEOUT_NS 100000000ULL

enum {
    P4_SENSOR_NO_DATA = 0,
    P4_SENSOR_CURRENT = 1,
    P4_SENSOR_STALE = 2,
    P4_SENSOR_UNKNOWN = 3
};

typedef struct {
    uint32_t seq;
    uint32_t source_seq;
    uint64_t ts_ns;
    uint64_t sample_ts_ns;
    uint8_t risk;
    uint8_t sensor_state;
    int32_t level_mm;
    int32_t mean_level_mm;
    int32_t max_level_mm_1m;
    int64_t rise_rate_mm_s;
    uint64_t accepted;
    uint64_t rejected;
    uint64_t rejected_by_code[8];
    uint64_t queue_drops;
    uint32_t queue_high_water;
    int has_sensor;
    int anomaly;
} p4_dashboard_row_t;

typedef struct {
    run_mode_t mode;
    unsigned duration;
    unsigned seed;
    unsigned port;
    char scenario[P4_MAX_SCENARIO];
    char log_dir[P4_MAX_LOG_DIR];
    char host[P4_MAX_HOST];
} p4_options_t;

typedef struct {
    p4_options_t options;
    pthread_mutex_t queue_mutex;
    pthread_cond_t queue_ready;
    pthread_mutex_t ipc_mutex;
    p4_dashboard_row_t queue[P4_QUEUE_CAPACITY];
    unsigned queue_head;
    unsigned queue_count;
    unsigned queue_high_water;
    uint64_t queue_drops;
    uint32_t latest_sensor_seq;
    uint64_t latest_accepted;
    uint64_t latest_rejected;
    uint64_t latest_rejected_by_code[8];
    int broker_coid;
    int event_channel;
    int event_pulse_coid;
    int timer_channel;
    int timer_pulse_coid;
    struct sigevent event;
    int event_registered;
    int event_subscribed;
    uint32_t next_seq;
    uint32_t last_query_seq;
    uint32_t dashboard_seq;
    _Atomic int stopping;
    _Atomic int worker_error;
    _Atomic uint64_t udp_sent;
    _Atomic uint64_t udp_failures;
    _Atomic uint64_t broker_retries;
    pthread_t aggregator_thread;
    pthread_t bridge_thread;
    pthread_t event_thread;
    pthread_t harness_thread;
    int aggregator_started;
    int bridge_started;
    int event_started;
    int harness_started;
} p4_runtime_t;

const char *p4_risk_name(uint8_t risk);
int p4_queue_push(p4_runtime_t *runtime, const p4_dashboard_row_t *row);
int p4_queue_pop(p4_runtime_t *runtime, p4_dashboard_row_t *row);
void *p4_bridge_main(void *argument);
void *p4_event_main(void *argument);
void *p4_aggregator_main(void *argument);
void *p4_harness_main(void *argument);
int p4_send_telemetry_query(p4_runtime_t *runtime,
                            flood_telemetry_reply_t *reply);
int p4_wait_for_broker(p4_runtime_t *runtime, unsigned timeout_seconds);

#endif
