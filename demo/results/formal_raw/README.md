# Formal L4 raw results — 11 December 2026

Executed by **P2 (Wong Jia Hui)** on the P2 workstation with `demo/campaign.sh`.
Source `f189a79` (clean), seed 42, QNX SDP 8.0 VM (1 vCPU, 1 GiB). Each run: 10 s warm-up + 60 s measured window.
Summary and interpretation: [`../FORMAL_RESULTS.md`](../FORMAL_RESULTS.md). Analyzer output: [`../analysis/`](../analysis/).

Each folder holds `run_info.txt`, `sensor.csv`, `telemetry.csv`, broker logs, process stdout logs and `traces/system.kev`.
No token values are stored (`token_source` records only where the token came from).

## 15 comparison runs (CP-A × 9, CP-B × 6)

| # | Run folder | Mode | Scenario | Samples (measured) | Mean / max latency (ms) | Deadline misses | Races |
|---|---|---|---|---|---|---|---|
| 1 | [`20261211_033500_baseline_cpa_controlled_r1`](20261211_033500_baseline_cpa_controlled_r1/) | baseline | cpa_controlled | 120 | 92.51 / 98.99 | 120 | 600 |
| 2 | [`20261211_033626_pi_only_cpa_controlled_r1`](20261211_033626_pi_only_cpa_controlled_r1/) | pi_only | cpa_controlled | 120 | 40.05 / 40.37 | 120 | 0 |
| 3 | [`20261211_033751_resolution_cpa_controlled_r1`](20261211_033751_resolution_cpa_controlled_r1/) | resolution | cpa_controlled | 120 | 0.01374 / 0.04886 | 0 | 0 |
| 4 | [`20261211_033916_baseline_flood_rise_r1`](20261211_033916_baseline_flood_rise_r1/) | baseline | flood_rise | 600 | 2.336 / 2.877 | 0 | 600 |
| 5 | [`20261211_034041_resolution_flood_rise_r1`](20261211_034041_resolution_flood_rise_r1/) | resolution | flood_rise | 600 | 0.03619 / 0.03708 | 0 | 0 |
| 6 | [`20261211_034206_baseline_cpa_controlled_r2`](20261211_034206_baseline_cpa_controlled_r2/) | baseline | cpa_controlled | 120 | 92.83 / 98.84 | 120 | 600 |
| 7 | [`20261211_034331_pi_only_cpa_controlled_r2`](20261211_034331_pi_only_cpa_controlled_r2/) | pi_only | cpa_controlled | 120 | 40.05 / 40.4 | 120 | 0 |
| 8 | [`20261211_034456_resolution_cpa_controlled_r2`](20261211_034456_resolution_cpa_controlled_r2/) | resolution | cpa_controlled | 120 | 0.01264 / 0.0417 | 0 | 0 |
| 9 | [`20261211_034622_baseline_flood_rise_r2`](20261211_034622_baseline_flood_rise_r2/) | baseline | flood_rise | 600 | 2.068 / 2.069 | 0 | 600 |
| 10 | [`20261211_034747_resolution_flood_rise_r2`](20261211_034747_resolution_flood_rise_r2/) | resolution | flood_rise | 600 | 0.03093 / 0.03615 | 0 | 0 |
| 11 | [`20261211_034912_baseline_cpa_controlled_r3`](20261211_034912_baseline_cpa_controlled_r3/) | baseline | cpa_controlled | 120 | 92.56 / 98.14 | 120 | 600 |
| 12 | [`20261211_035037_pi_only_cpa_controlled_r3`](20261211_035037_pi_only_cpa_controlled_r3/) | pi_only | cpa_controlled | 120 | 40.07 / 42.3 | 120 | 0 |
| 13 | [`20261211_035202_resolution_cpa_controlled_r3`](20261211_035202_resolution_cpa_controlled_r3/) | resolution | cpa_controlled | 120 | 0.01083 / 0.02413 | 0 | 0 |
| 14 | [`20261211_035327_baseline_flood_rise_r3`](20261211_035327_baseline_flood_rise_r3/) | baseline | flood_rise | 600 | 2.064 / 2.067 | 0 | 600 |
| 15 | [`20261211_035452_resolution_flood_rise_r3`](20261211_035452_resolution_flood_rise_r3/) | resolution | flood_rise | 600 | 0.03505 / 0.03543 | 0 | 0 |

## 7 fault-injection runs

| Run folder | Result |
|---|---|
| [`20261211_035618_baseline_cpu_hog_r1`](20261211_035618_baseline_cpu_hog_r1/) | 0 misses / overruns / HB_MISS (max sampler interval in FORMAL_RESULTS.md) |
| [`20261211_035708_resolution_cpu_hog_r1`](20261211_035708_resolution_cpu_hog_r1/) | 0 misses / overruns / HB_MISS |
| [`20261211_035758_resolution_bad_msg_r1`](20261211_035758_resolution_bad_msg_r1/) | 8/8 invalid cases rejected with the expected code; 470/470 sensor accepts |
| [`20261211_035848_resolution_burst_r1`](20261211_035848_resolution_burst_r1/) | 200 requests, 0 failures, 2.60 ms batch |
| [`20261211_035938_resolution_kill_broker_r1`](20261211_035938_resolution_kill_broker_r1/) | broker restarted after 10 s; 369/370 accepted; reconnected (not lossless) |
| [`20261211_040051_resolution_kill_telemetry_r1`](20261211_040051_resolution_kill_telemetry_r1/) | kernel DISCONNECT cleanup; 470/470 sensor accepts |
| [`20261211_040141_resolution_stall_sampler_r1`](20261211_040141_resolution_stall_sampler_r1/) | HB_MISS → DEGRADED → fail-safe output in 0.501 ms; recovered; 410/410 accepted |

Process-lifetime counters in `*.stdout.log` (for example `CPA_TEST_SUMMARY trials=164`) include warm-up and shutdown;
the table above uses the 60 s measured window from `analysis_summary.csv` (120 CP-A trials / 600 CP-B samples per run).

Re-analyse: `python host/analyze.py demo/results/formal_raw/<run folders> --output report_analysis --warmup 10`

Notes: CP-A latency is trigger-to-actuator output (20 ms deadline). CP-B latency covers the 3 state-change outputs per run, not every sample. The `baseline` mode also enables the CP-B split publication, so CP-A baseline runs show races as well; CP-A itself is judged on latency and deadline misses.
