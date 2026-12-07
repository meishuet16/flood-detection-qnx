# P2 timing analysis (Ti, Ci, Di, Pi) — draft for report Ch1.7 / Ch2

Single CPU (1 vCPU, all `sensor_node` threads pinned to CPU 0). QNX: larger
number = higher priority. Numbers in ms. Source of measurements: 20 s CP-A
runs and scenario runs on 7 Dec 2026 (see `P2_TEST_REPORT.md`). These are
**maximum observed under the declared load**, not proven WCET. Replace with
the official 60 s × 3 results when P4's scripts have run.

## 1. Utilisation (planning check)

U = 5/100 + 4/100 + 1/250 + 3/100 + 50/1000 = **17.4 %** < RM bound 69 %
(periodic tasks τ1, τ4, τ5, τ6, τ7).

## 2. Blocking term Bi (measured)

Only one shared lock matters for the actuator: the `alarm_state` mutex.

| Mode | uplink lock hold max | trigger blocked in publish max | Bi used |
|---|---|---|---|
| baseline (PRIO_NONE) | 107.6 | 98.2 | unbounded (hog 60 + hold 40) |
| pi_only (PRIO_INHERIT) | 53.2 | 41.7 | ≈ lock hold 40 |
| resolution (PRIO_INHERIT, copy only) | ≈ 0 (copy) | — | **0.01** (lock wait ≤ 7.9 µs) |

In resolution the 0.89 ms measured around `shared_state_publish()` is the
actuator (priority 30) pre-empting the caller to run and log, not blocking.

## 3. Response-time analysis (resolution)

Ri = Ci + Bi + Σ_{j ∈ hp(i)} ⌈Ri/Tj⌉·Cj, with Ci = budgets from file 01 §1.4
and Bi = 0.01. The broker (other process) is included as interference
because it shares the CPU. The CP-A trigger (29) and hog (22) exist only in
the test scenario and are excluded.

| Task | Pi | Ti | Ci | Di | Higher-priority interference | Ri | Ri ≤ Di |
|---|---|---|---|---|---|---|---|
| τ2 actuator | 30 | ≥100 | 2 | 20 | — | 2.01 | yes |
| τ4 fusion | 28 | 100 | 4 | 20 | actuator 2 | 6.01 | yes |
| τ3 broker | 25 | 100 (burst 10/s) | 3 | 30 | 2 + 4 | 9.01 | yes |
| τ5 watchdog | 24 | 250 | 1 | 100 | 2 + 4 + 3 | 10.01 | yes |
| τ1 sampler | 20 | 100 | 5 | 50 | 2 + 4 + 3 + 1 | 15.01 | yes |
| τ6 uplink | 15 | 100 | 3 | 100 | 2 + 4 + 3 + 1 + 5 | 18.01 | yes |
| τ7 telemetry | 10 | 1000 | 50 | 500 | 2 + 4 + 3 + 1 + 5 + 3 | 68.01 | yes |

In baseline, the actuator's Bi is not bounded by any lower task's critical
section: a medium-priority task (hog, 22) can run while the low-priority lock
holder (uplink, 15) is pre-empted. Measured R = 97.9 > 20 → every trial missed.
In pi_only, Bi ≈ 40 (the full lock hold) → R ≈ 42 > 20 → still missed.

## 4. Budget vs maximum observed (P2 tasks)

| Task | Ci budget | Max observed execution | Di | Max observed response |
|---|---|---|---|---|
| τ2 actuator (wake → output) | 2 ms | 0.002 ms | 20 ms | 0.040 ms (flood_rise), 0.021 ms (CP-A resolution) |
| τ5 watchdog (per tick) | 1 ms | 0.267 ms | 100 ms | — |

The other tasks' "max observed" values come from P1 (sampler, fusion, uplink),
P3 (broker) and P4 (telemetry) logs.
