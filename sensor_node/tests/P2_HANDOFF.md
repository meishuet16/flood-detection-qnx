# P2 handoff: what P1, P3 and P4 need from / for P2

Branch `p2-actuator`, PR #3. P2 files: `sensor_node/shared_state.h/.c`,
`watchdog.h/.c`, `actuator.c`, `cpa_test.c`, tests under `sensor_node/tests/`
(`test_watchdog_qnx.c`, `test_selftest_qnx.c`, `cpc_deadlock_qnx.c`,
`p2_build_test.sh`).

## For P3 (common/ and top-level Makefile)

1. Add the P2 sources to the `sensor_node` target:
   `sensor_node/shared_state.c sensor_node/watchdog.c sensor_node/actuator.c sensor_node/cpa_test.c`
   with `-std=c11 -D_QNX_SOURCE -Wall` (C11 atomics, `nanospin_ns`,
   `sem_timedwait_monotonic`, `pthread_mutex_timedlock_monotonic`).
2. `common/flood_cfg.h` must contain everything in file 01 §3.3, including
   `PRIO_CPA_TRIGGER 29`, `PRIO_HOG 22`, all `CPA_*` constants, `CPU_RUNMASK`,
   `DEADLINE_ACT_NS`, `PERIOD_WATCHDOG_NS` and `run_mode_t`.
3. Pulse codes: P1's `p1_anomaly.c` and P2's `watchdog.c` get `PULSE_TIMER` /
   `PULSE_ANOMALY` through `flood_cfg.h` / `flood_msg.h` respectively, but the
   spec defines them only in `flood_msg.h`. Either include `flood_msg.h` from
   `flood_cfg.h` or guard-define them in both.
4. VM SSH from Windows OpenSSH fails with "Corrupted MAC on input" on the
   VirtualBox adapter; use `ssh -c aes256-ctr -m hmac-sha2-256` (same for scp
   with `-o MACs=hmac-sha2-256`).

## For P4 (scripts, analyze.py, fault harness)

### Run CP-A (file 01 §8.1)

```sh
sensor_node --mode=baseline   --duration=60 --seed=42 --scenario=cpa_controlled --log=<dir>
sensor_node --mode=pi_only    --duration=60 --seed=42 --scenario=cpa_controlled --log=<dir>
sensor_node --mode=resolution --duration=60 --seed=42 --scenario=cpa_controlled --log=<dir>
```

`cpa_test_thread` starts its own hog (priority 22); your external `cpu_hog`
is only the extra stress test. Expect 120 trials per 60 s run.

### Log events written by P2 (CSV `ts_ns,module,thread,event,seq,value1,value2,note`)

| thread | event | seq | value1 | value2 |
|---|---|---|---|---|
| actuator | `ACT_WAKE` | cause seq | risk | state version |
| actuator | `OUTPUT` | cause seq | risk | **latency_ns** (−1 = no new cause, e.g. ack) |
| actuator | `EXEC` | cause seq | exec_ns (wake → output) | siren 0/1/2 |
| actuator | `DEADLINE_MISS` | cause seq | latency_ns | 20000000 |
| actuator | `DEGRADED_OUT` | last good seq | data age ns (≥ 500 ms by definition) | 500000000 |
| actuator | `WCET` (at exit) | 0 | exec max ns | exec mean ns |
| watchdog | `HB_MISS` | 0 | thread id (0 sampler, 1 fusion, 2 uplink) | missed periods |
| watchdog | `STATE` | 0 | 4 (DEGRADED) | 1 on / 0 off |
| watchdog | `WCET` (at exit) | 0 | max tick ns | ticks |
| cpa_test | `TRIAL` | trial no | mode | 0 |
| cpa_test | `CPA_TRIGGER` | trial no | test risk | ns spent in publish |
| cpa_hog | `HOG_START` / `HOG_END` | trial no | 22 | busy ns |

DEGRADED is entered because data has been missing for > 500 ms, so its cause
record is the last good sample. Its age is logged as `DEGRADED_OUT` and is
**not** counted as a 20 ms `DEADLINE_MISS` (that was the 505 ms "miss" in
P3's stall run). Measure the fail-safe reaction as watchdog `HB_MISS` →
next actuator `OUTPUT` (≈ 0.3 ms on QNX). Exclude `DEGRADED_OUT` from the
latency statistics.

In CP-A runs the actuator `OUTPUT.seq` is the **trial number** (latency
start = trigger time), so analyse CP-A latency from `OUTPUT.value2` directly;
for scenario runs join `OUTPUT.seq` with P1's `SAMPLE.seq`. Lock blocking
(`LOCK_REQ` / `LOCK_GOT` / `LOCK_REL`) is logged by P1's uplink.

Stderr summary lines: `ACTUATOR_SUMMARY`, `ACTUATOR_EXEC_HIST_0.1ms`,
`WATCHDOG_SUMMARY`, `CPA_TEST_SUMMARY`.

### Fault scenarios that touch P2

- `stall_sampler`: use P1's `--scenario=stall_sampler`; verified with P2's
  watchdog (`HB_MISS sampler`, YELLOW, recovered).
- Broker killed → CRITICAL must still fire: already seen with no broker
  running (`flash` scenario, CRITICAL 0.036 ms).
- Optional CP-C: `cpc_deadlock_qnx --mode=baseline|resolution --duration=5`.

## Already done by teammates

- P3: P2 sources are in the top-level Makefile; `common/` is on main.
- P1: fail-fast on a bad thread priority (`d9ba71f`); `--scenario=stall_sampler`
  works with P2's watchdog. Timer leak in `watchdog.c` they spotted is fixed.

## For P1

- Nothing open for P2.
