# Shared configuration and pulse checklist

Baseline: final requirements section 3.3. All entries below are checked by broker/tests/test_cfg.c against the actual common header. No timings were changed.

| Constant | Required expression | Coverage |
|---|---|---|
| PRIO_ACTUATOR | `30` | QNX assertion |
| PRIO_FUSION | `28` | QNX assertion |
| PRIO_BROKER | `25` | QNX assertion |
| PRIO_WATCHDOG | `24` | QNX assertion |
| PRIO_CPA_TRIGGER | `29` | QNX assertion |
| PRIO_HOG | `22` | QNX assertion |
| PRIO_SAMPLER | `20` | QNX assertion |
| PRIO_UPLINK | `15` | QNX assertion |
| PRIO_TELEMETRY | `10` | QNX assertion |
| PERIOD_SAMPLER_NS | `100000000ULL` | QNX assertion |
| PERIOD_WATCHDOG_NS | `250000000ULL` | QNX assertion |
| PERIOD_TELEM_NS | `1000000000ULL` | QNX assertion |
| DEADLINE_ACT_NS | `20000000ULL` | QNX assertion |
| HOST_UDP_IP_DEFAULT | `"192.168.56.1"` | QNX assertion |
| HOST_UDP_PORT_DEFAULT | `5005` | QNX assertion |
| LVL_ADVISORY_MM | `1500` | QNX assertion |
| LVL_WARNING_MM | `2000` | QNX assertion |
| LVL_WARNING_RAIN_MM | `1700` | QNX assertion |
| LVL_CRITICAL_MM | `2500` | QNX assertion |
| LVL_CRIT_CLEAR_MM | `2300` | QNX assertion |
| LVL_MAX_MM | `10000` | QNX assertion |
| JUMP_CONFIRM_MM | `500` | QNX assertion |
| STALE_NS | `500000000ULL` | QNX assertion |
| CPA_TRIAL_PERIOD_NS | `500000000ULL` | QNX assertion |
| CPA_LOCK_HOLD_NS | `40000000ULL` | QNX assertion |
| CPA_HOG_BUSY_NS | `60000000ULL` | QNX assertion |
| CPA_TRIGGER_DELAY_NS | `2000000ULL` | QNX assertion |
| CPU_RUNMASK | `0x1` | QNX assertion |

run_mode_t values: MODE_BASELINE=0, MODE_PI_ONLY=1, MODE_RESOLUTION=2.

Single authoritative pulse enum: common/flood_msg.h. common/flood_cfg.h includes it; reverse include is absent. broker/tests/test_headers.c compiles each header alone and both include orders, checking TIMER/ANOMALY/TELEM_READY/SHUTDOWN against MINAVAIL+0/1/2/3. Existing P1/P2 production files were compiled together without source edits in the isolated branch review.
