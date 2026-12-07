#ifndef FLOOD_CFG_H
#define FLOOD_CFG_H
#include "flood_msg.h"
#define PRIO_ACTUATOR   30
#define PRIO_FUSION     28
#define PRIO_BROKER     25
#define PRIO_WATCHDOG   24
#define PRIO_CPA_TRIGGER 29  /* CP-A controlled test trigger only */
#define PRIO_HOG        22   /* baseline / stress tests only */
#define PRIO_SAMPLER    20
#define PRIO_UPLINK     15
#define PRIO_TELEMETRY  10

#define PERIOD_SAMPLER_NS   100000000ULL   /* 100 ms */
#define PERIOD_WATCHDOG_NS  250000000ULL   /* 250 ms */
#define PERIOD_TELEM_NS    1000000000ULL   /* 1 s */
#define DEADLINE_ACT_NS      20000000ULL   /* 20 ms */

/* Dashboard address: DEFAULTS ONLY. Never hardcode an IP elsewhere;
   telemetry_genai_client takes --host=<ip> --port=<n> to override. */
#define HOST_UDP_IP_DEFAULT    "192.168.56.1"   /* Windows host on VirtualBox Host-Only (NAT users: 10.0.2.2) */
#define HOST_UDP_PORT_DEFAULT  5005             /* dashboard.py listens here */

/* Risk thresholds (simulated scenario values, mm) */
#define LVL_ADVISORY_MM     1500
#define LVL_WARNING_MM      2000
#define LVL_WARNING_RAIN_MM 1700   /* with rain >= 30 mm/h */
#define LVL_CRITICAL_MM     2500   /* compared with VALIDATED RAW level */
#define LVL_CRIT_CLEAR_MM   2300
#define LVL_MAX_MM         10000   /* physical range check */
#define JUMP_CONFIRM_MM      500   /* > 50 cm in one period needs 1 confirming sample */
#define STALE_NS       500000000ULL

/* CP-A controlled test (see Section 8.1) */
#define CPA_TRIAL_PERIOD_NS 500000000ULL  /* one trial every 500 ms -> 120 trials per 60 s run */
#define CPA_LOCK_HOLD_NS     40000000ULL  /* uplink formatting inside the lock (baseline, pi_only) */
#define CPA_HOG_BUSY_NS      60000000ULL  /* in-process hog busy time per trial */
#define CPA_TRIGGER_DELAY_NS  2000000ULL  /* trigger fires 2 ms after the hog starts */
#define CPU_RUNMASK          0x1          /* pin all sensor_node threads to CPU 0 */

typedef enum { MODE_BASELINE = 0, MODE_PI_ONLY = 1, MODE_RESOLUTION = 2 } run_mode_t;

/* No token values are shipped as approved credentials. Supply the same nonzero
 * per-source demonstration values to all builds, outside version control. */
#if defined(FLOOD_TOKEN_SENSOR) && FLOOD_TOKEN_SENSOR == 0
#error "FLOOD_TOKEN_SENSOR must be nonzero"
#endif
#if defined(FLOOD_TOKEN_ACTUATOR) && FLOOD_TOKEN_ACTUATOR == 0
#error "FLOOD_TOKEN_ACTUATOR must be nonzero"
#endif
#if defined(FLOOD_TOKEN_TELEMETRY) && FLOOD_TOKEN_TELEMETRY == 0
#error "FLOOD_TOKEN_TELEMETRY must be nonzero"
#endif
#if defined(FLOOD_TOKEN_HARNESS) && FLOOD_TOKEN_HARNESS == 0
#error "FLOOD_TOKEN_HARNESS must be nonzero"
#endif
#endif
