# Formal L4 results — Smart Flood Detection QNX

**Run record.** 11 Dec 2026, QNX SDP 8.0 (Neutrino 8.0.0 x86_64), Oracle VirtualBox VM `vbox-qnx800-x86_64`, **1 vCPU, 1024 MiB, host-only**. Source `main` @ `f189a79` (C sources unmodified; production `make all`, `-Wall -Wextra -Werror`). Seed 42. Concurrency: **10 s warm-up + 60 s measured**; faults: **normally 5 s warm-up + 30 s measured**, sampler-stall zero warm-up, process order broker → sensor_node → telemetry, one `.kev` per run (`tracelogger -n 0 -s 10`). Historical token metadata records approval pending at execution; the shared demo configuration was subsequently confirmed and distributed. Raw logs + `.kev`: `demo/results/formal_raw/<run_id>/` included in the submission branch and source ZIP; each run retains its original `run_info.txt`. Analyzer output: `demo/results/analysis/` (`host/analyze.py`). Wide-mode traces: `evidence/formal-L4-recovered-archive/wide_traces/`.

> All values are **maximum observed under the declared load** on a virtual target — not proven WCET.

## Table 4.1 — CP-A priority inversion (`--scenario=cpa_controlled`, 3 × 60 s per mode)

| Metric | Baseline (PRIO_NONE, 40 ms lock) | PI-only (PRIO_INHERIT, 40 ms lock) | Resolution (PRIO_INHERIT, copy-only lock) |
|---|---|---|---|
| Runs / trials (measured window) | 3 / 360 | 3 / 360 | 3 / 360 |
| Trigger-to-output latency min / mean (ms) | 78.33 / 92.63 | 40.03 / 40.06 | 0.0045 / 0.0124 |
| P95 / P99 (ms) — range over the 3 runs | 96.94–97.61 / 97.74–98.60 | 40.06–40.10 / 40.09–40.26 | 0.017–0.019 / 0.020–0.037 |
| Maximum (ms) | 98.99 | 42.30 | 0.049 |
| Deadline misses (> 20 ms) | **360 / 360** | **360 / 360** | **0 / 360** |
| Publisher lock blocking, mean / max (ms)¹ | 93.35 / 99.90 | 40.81 / 44.00 | 0.69 / 2.42 |
| Telemetry queue high-water / drops | 1 / 0 | 1 / 0 | 1 / 0 |
| Trace | `demo/results/formal_raw/*baseline_cpa_controlled_r{1,2,3}/traces/system.kev` | `demo/results/formal_raw/*pi_only_cpa_controlled_r{1,2,3}/…` | `demo/results/formal_raw/*resolution_cpa_controlled_r{1,2,3}/…` |

¹ From the `CPA_TRIGGER` event (`value2` = publish blocked ns), whole process lifetime (164 trials per run, including warm-up).

**Interpretation.** Baseline → PI-only removes the hog's ~60 ms (priority inheritance boosts the uplink above the priority-22 hog), but the 40 ms critical section remains, so every trial still misses 20 ms. PI-only → Resolution removes the lock-hold time: latency falls to ~12 µs with zero misses. Both mechanisms are needed. Box plot: `analysis/cp-a_latency_boxplot.png`.

## Table 4.2 — CP-B race condition (`--scenario=flood_rise`, 3 × 60 s per mode)

| Metric | Baseline | Resolution |
|---|---|---|
| Runs / samples (measured window) | 3 / 1,800 | 3 / 1,800 |
| Inconsistent snapshots (`RACE_DETECTED`) | **1,800** (600 per run) | **0** |
| Wrong state transitions | 0 (ADVISORY/WARNING/CRITICAL at seq 169/337/499 in every run) | 0 (same seq 169/337/499) |
| Broker replay rejects (`E_REPLAY`) | **900** (300 per run) | **0** |
| Sample-to-output latency mean / max (ms), 9 outputs | 2.16 / 2.88² | 0.034 / 0.037 |
| Deadline misses | 0 | 0 |
| Queue high-water / drops | 1 / 0 | 1 / 0 |
| Trace | `demo/results/formal_raw/*baseline_flood_rise_r*/traces/system.kev` | `demo/results/formal_raw/*resolution_flood_rise_r*/…` |

² Baseline includes the deliberate 2 ms split-update window.

## Table 4.3 — Budget vs maximum observed (from formal runs)

| Task | Ci budget | Maximum observed execution (elapsed; CPU not separately established) | Di | Max response observed |
|---|---|---|---|---|
| τ2 actuator | 2 ms | 0.034 ms (max `ACTUATOR_SUMMARY exec_max_ns` over all runs) | 20 ms | 0.049 ms (CP-A resolution); 98.99 ms CP-A baseline |
| τ5 watchdog | 1 ms | 0.026 ms in CP-A/CP-B runs; **1.161 ms elapsed in `stall_sampler`** (above the numerical 1 ms allocation; CPU-budget compliance cannot be inferred from elapsed time) | 100 ms | HB_MISS → fail-safe output 0.501 ms |
| τ1 sampler | 5 ms | not instrumented | 50 ms | sampling interval: mean 100.000 ms, 0 overruns in the recorded runs; release-to-completion response not measured |
| τ3 broker / τ4 fusion / τ6 uplink / τ7 telemetry | 3 / 4 / 3 / 50 ms | not separately instrumented in these runs | 30 / 20 / 100 / 500 ms | — |

## Table 4.4 — Fault-injection (resolution unless stated; 5 s warm-up + 30 s)

| Scenario | Acceptance criterion | Result |
|---|---|---|
| `cpu_hog` (baseline + resolution) | System stays up; resolution 0 misses | Harness thread FIFO 22 confirmed. 0 deadline misses, 0 timer overruns, 0 HB_MISS in both. Sampler interval stretched to max 357.6 ms (jitter 355.6 ms) because the hog (22) outranks the sampler (20) — mean stays 100.000 ms. Normal scenario has no actuator events, so actuator latency is not exercised here (CP-A covers it). |
| `bad_msg` | 8 invalid messages rejected with correct code | **8/8 PASS**: E_VERSION −1, E_LEN −2, E_CRC −3, E_TOKEN −4, E_REPLAY −5, E_STALE −6, E_RANGE −7, ACTUATE→E_POLICY −8; sensor stream 470/470 accepted alongside |
| `burst` | 200 req/s; broker responsive | **PASS**: 200 requests, 0 failed, completed in 2.60 ms; broker 707 replies, 0 errors, 0 drops; sensor 470/470 accepted, 0 overruns |
| `kill_broker` | Local alarm continues; uplink reconnects | **PASS**: broker killed at 10 s, restarted 10 s later (gen2). sensor_node kept sampling (470 samples, SHUTDOWN_OK); uplink 10 disconnect/retry cycles then reconnected; 369/370 sent records accepted across both generations (samples produced while the broker was down were not sent); telemetry 9 reconnect retries, 0 UDP failures |
| `kill_telemetry` | DISCONNECT cleanup; broker keeps running | **PASS**: broker logged `DISCONNECT … kernel disconnect` (_PULSE_CODE_DISCONNECT), kept serving the sensor (470/470 accepted), `BROKER_STOP result=0`, 0 errors |
| `stall_sampler` | 1 s stall; HB_MISS and DEGRADED; safe output | **PASS**: watchdog `HB_MISS thread=sampler` → actuator `NORMAL+WD_DEGRADED, siren=YELLOW` **0.501 ms** after HB_MISS → state DEGRADED (seq 20, data age 504.8 ms, not a deadline event) → heartbeats recovered → NORMAL at seq 25. 410/410 accepted. Note: watchdog elapsed execution max was 1.161 ms; this is not a CPU execution measurement |
| `host_down` | Telemetry does not hang | Interactive (requires closing the dashboard); demonstrated live in the video — see guide P4 step 2 |


## Submission clarification
Trace coverage is listed in ../../evidence/INDEX.md. Supplementary runs are separate. The watchdog 1.161 ms observation is elapsed execution, not established CPU time. Sampling interval is not release-to-completion response. Original run_info.txt files are unchanged.


## Statistical scopes and supplementary host loss
Table 4.1 P95/P99 ranges are the minimum and maximum of three independently calculated per-run percentiles; they are not pooled percentiles. Table 4.2 aggregate counts sum the three runs. Supplementary statistics pool raw complete jobs using linear percentile interpolation over the declared measurement windows; see evidence/analysis/supplementary-results.md (relative to repository root). These scopes must not be compared as if they were identical.

The separate 12 December host-down run supp_flood_rise_r1 stopped the dashboard for 30.434265404 s. Local outputs at sequence 337 and 499 continued (0.031289 and 0.051997 ms sample-to-output), 32 bridge completions occurred during host absence, and dashboard reception recovered. UDP send completion alone does not prove reception; host-event and recovery logs supply that evidence. No historical formal result has been replaced.
