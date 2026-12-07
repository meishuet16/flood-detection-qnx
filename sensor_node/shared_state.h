#ifndef SENSOR_NODE_SHARED_STATE_H
#define SENSOR_NODE_SHARED_STATE_H

/* Owner: P2. Contract from file 01, Section 3.7 (confirmed with P1).
 * One mutex + one condition variable protect alarm_state_t.
 * Rules: inside the lock only copy / update / signal - no IPC, no logging. */

#include <stdint.h>

#include "flood_cfg.h"

typedef enum {
    RISK_NORMAL = 0,
    RISK_ADVISORY,
    RISK_WARNING,
    RISK_CRITICAL,
    RISK_DEGRADED
} risk_t;

typedef struct {
    uint8_t  risk;          /* risk_t */
    uint8_t  acked;         /* 1 after operator ack while CRITICAL */
    uint8_t  degraded;      /* set by watchdog */
    uint8_t  pad;
    uint32_t seq;           /* rec.seq that caused this state */
    uint64_t sample_ts_ns;  /* rec.sample_ts_ns that caused this state = latency start */
    int32_t  level_mm;      /* validated raw level at that moment */
    uint32_t version;       /* +1 on every publish; actuator waits for it to change */
} alarm_state_t;

/* main.c, before any thread starts. baseline -> PTHREAD_PRIO_NONE,
 * pi_only / resolution -> PTHREAD_PRIO_INHERIT. Returns 0 or -errno. */
int  shared_state_init(run_mode_t mode);

/* fusion, only on a risk change (and cpa_test_thread in cpa_controlled). */
void shared_state_publish(risk_t risk, uint32_t seq, uint64_t sample_ts_ns,
                          int32_t level_mm);

/* any thread: copy under the lock, nothing else. */
void shared_state_get(alarm_state_t *copy);

/* actuator only: waits while version == last_ver. Returns after at most
 * ~100 ms even without a change so the caller can check its stop flag;
 * the caller compares copy->version with last_ver. */
void shared_state_wait(alarm_state_t *copy, uint32_t last_ver);

void shared_state_ack(void);              /* operator 'ack' command */
void shared_state_set_degraded(int on);   /* watchdog */

/* CP-A only: uplink in baseline / pi_only holds the lock for 40 ms.
 * Never used in resolution. */
void shared_state_lock(void);
void shared_state_unlock(void);

#endif
