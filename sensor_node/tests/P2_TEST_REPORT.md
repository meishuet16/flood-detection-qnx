# P2 test report: actuator, watchdog, shared_state, CP-A

Target: QNX Neutrino 8.0.0 x86_64, Oracle VirtualBox, 1 vCPU, 2048 MB, all
`sensor_node` threads pinned to CPU 0. Built with
`qcc -Vgcc_ntox86_64 -std=c11 -D_QNX_SOURCE -Wall -Wextra` (no warnings) against
a local, uncommitted copy of the file-01 `common/` headers (P3's `common/` not on
`main` yet). Date: 7 Dec 2026. Short runs (20 s); the official 60 s x 3 runs
are still to be done with P4's scripts.

## P2 files

| File | Requirement |
|---|---|
| `shared_state.h/.c` | P2-01, P2-02 (NONE in baseline, INHERIT otherwise, read back and printed) |
| `watchdog.h/.c` | P2-08 (250 ms timer pulse, atomic counters, 2 missed periods -> HB_MISS -> DEGRADED) |
| `actuator.c` | P2-03..P2-07 (FIFO 30, while-loop condvar wait, pump/siren/gate, latency, DEADLINE_MISS, ClockCycles WCET) |
| `cpa_test.c` | CP-A controlled trial (file 01 §8.1): trigger 29, hog 22, 500 ms trials |

P2-09 self-test uses P1's `p1_thread_startup()` (reads back policy/priority,
fails the run on mismatch).

## Results

### Start-up priorities (resolution, flood_rise)

sampler 20, fusion 28, uplink 15, actuator 30, watchdog 24 (all SCHED_FIFO),
cpa_test 29, cpa_hog 22 - all match file 01 §1.4.

### CP-A controlled, 20 s, 40 trials per mode

| Mode | Mutex protocol | Latency max | DEADLINE_MISS |
|---|---|---|---|
| baseline | PTHREAD_PRIO_NONE | 97.9 ms | 40 / 40 |
| pi_only | PTHREAD_PRIO_INHERIT | 40.2 ms | 39 / 40 |
| resolution | PTHREAD_PRIO_INHERIT | 0.021 ms | 0 / 40 |

baseline -> pi_only removes the hog's 60 ms (priority inheritance);
pi_only -> resolution removes the 40 ms lock hold (short critical section).

### Actuator execution time (wake -> output)

Max observed 1.99 us (baseline run), budget Ci = 2 ms.

### Scenarios

- `flood_rise`, 45 s: NORMAL -> ADVISORY -> WARNING, YELLOW siren, latency 0.04 ms, 0 misses.
- `flash`, 12 s: CRITICAL at seq 12, pump ON / siren RED / gate CLOSED,
  latency 0.036 ms; `ack` accepted, CRITICAL held because level stays high.
- Watchdog max execution 3.3 us (budget 1 ms).

### Unit tests on QNX (`tests/p2_build_test.sh`)

- `test_watchdog_qnx` (P2-08): sampler heartbeat stopped 1 s -> `HB_MISS sampler`,
  DEGRADED on, recovered after kicks resume. PASS. Max tick 0.27 ms.
- `test_selftest_qnx` (P2-09): priority 21 instead of 30 reported as error
  (EPROTO), correct priority passes. PASS.
- `cpc_deadlock_qnx` (P2-10, optional), 5 s each: baseline (opposite lock
  order) 47 iterations / 47 timeouts recovered, never hung; resolution
  (uniform order) 1626 iterations / 0 timeouts.

### Safety interlock (P2-07)

All runs above had **no broker running**; CRITICAL still fired locally in
`flash` (0.036 ms). A run with a real broker killed mid-run waits for P3.

### Integrated build (main + p1-sensor d9ba71f + p2-actuator, real common/)

Compiled with P3's `common/` and P1's fail-fast runtime, no warnings; 10 s runs on QNX:
CP-A baseline 97.2 ms / 20 of 20 missed, pi_only 40.1 ms / 19 of 20,
resolution 0.023 ms / 0 of 20. `--scenario=stall_sampler`: `HB_MISS sampler`
then recovered, using P2's real watchdog.

## Not yet tested

- CRITICAL with a real broker killed mid-run (needs P3's broker).
- 60 s x 3 runs, `.kev` traces and System Profiler screenshots.

## Reproduce

```sh
./sensor_node --mode=baseline   --duration=60 --seed=42 --scenario=cpa_controlled --log=/tmp/cpa_baseline
./sensor_node --mode=pi_only    --duration=60 --seed=42 --scenario=cpa_controlled --log=/tmp/cpa_pi_only
./sensor_node --mode=resolution --duration=60 --seed=42 --scenario=cpa_controlled --log=/tmp/cpa_resolution
```
