# P3 QNX timing and trace verification

## Historical P3 broker acceptance

The measurements below are the P3-only broker acceptance evidence from commit 4a383ead9f27b1b868f45c42f4fe3d2596fc517a. They are retained as a separate historical workload and are not measurements from the later full-system Mode C run. The complete older requirement matrix is archived outside the repository as P3_TRACEABILITY_ARCHIVE_31d359b.md in the external P3 handoff package.

| Measurement | Samples | Minimum ns | Mean ns | P95 ns | P99 ns | Maximum observed ns | Budget ns | Violations |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Server thread CPU execution | 600 | 24,006 | 38,946.583 | 53,911 | 110,040 | 263,324 | 3,000,000 | 0 |
| Server elapsed processing | 600 | 26,995 | 44,406.435 | 59,170 | 119,779 | 786,790 | 30,000,000 | 0 |
| Client-observed response | 600 | 40,713 | 65,303.068 | 91,214 | 157,123 | 839,480 | 30,000,000 | 0 |
| State-mutex timing scope | 600 | 490 | 2,122.500 | 2,979 | 4,049 | 20,556 | Not specified | N/A |

All rows are observed values, not mathematically proven WCET. Server CPU begins after MsgReceive and ends after the single MsgReply/MsgError call. Server elapsed uses CLOCK_MONOTONIC around the same request-processing boundary. Client response surrounds MsgSend and includes scheduling and transport. Mutex scope is measured from immediately before lock acquisition to immediately after unlock; it includes acquisition wait, bounded protected work and boundary-clock overhead. Clock queries occur outside the state lock.

The separate clock test performed 256,000 CLOCK_MONOTONIC reads in 500 batches of 512. Raw per-read minimum 10.291 ns, mean 18.348 ns, P95 30.736 ns, P99 33.861 ns, maximum 176.176 ns; same-loop control mean 1.766 ns; estimated incremental mean 16.583 ns. These guest-specific values are noisy observations, not guaranteed bounds.

## Historical full-system Mode C timing evidence

The historical production Mode C run used main source revision 02b457d75e51c9261df205dfbc915c977c62bcb3, QNX 8.0 x86_64, one vCPU and 1024 MiB. The analyzer applied the telemetry RUN_START plus 10-second warm-up and a 60-second measured end. It counted 600 sensor samples inside that interval. The P1 process remained alive beyond the measurement endpoint so its startup delay and measured interval were covered. Actual run_info, raw CSVs, broker summaries, host Dashboard capture and the QNX system trace are stored in P3_Final_Handoff_Package/evidence-final-integration/qnx-full-system.

The trace was captured with QNX tracelogger during the full-system run. The retained .kev is a real QNX kernel trace. System Profiler was unavailable during that historical integration task. Later System Profiler captures are retained under evidence/screenshots and evidence/profiler-traces; this does not imply that every trace has been independently decoded. Dashboard console output is retained as actual output evidence.

## Shared P2/P4 experiment interpretation

- In controlled CP-A, P2 cpa_test owns the priority-22 hog. OUTPUT.seq is the trial number; read latency from OUTPUT.value2 in nanoseconds, including -1 as no new cause. Do not join CP-A OUTPUT.seq to ordinary SAMPLE.seq.
- For ordinary sensor scenarios, OUTPUT.seq is the sample sequence and may be joined to SAMPLE.seq.
- Watchdog reaction time is HB_MISS to the first related actuator OUTPUT. DEGRADED_OUT records data age separately; do not use the old triggering sample's age as actuator latency.
- The existing stall_sampler startup scenario suspends sample publication and WD_SAMPLER kicks for logical elapsed time [2 s,3 s), then resumes. P2 uses 250-ms watchdog ticks and two consecutive missed periods for HB_MISS/DEGRADED. A runtime stdin/IPC stall command has not been approved.
- Those experiments were outside the historical integration task described above. The subsequent formal campaign was completed by P2 on 11 December 2026: 15 concurrency comparisons and seven fault runs. See [formal results](../demo/results/FORMAL_RESULTS.md).

## Reproduction and limits

To reproduce P3 broker acceptance, initialize the QNX SDP environment and run make acceptance as described in docs/SETUP.md. This exercises the P3 suites, long-run client and clock calibration. It is separate from the full-system run.

No actuator guarantee follows from broker timing. A short integrated P1/P2 flash check produced an actuator OUTPUT and zero observed actuator deadline misses in that run; this single sample is not a timing guarantee. The current integration status is in docs/SETUP.md. Earlier traceability and integration contracts are preserved in the external P3 handoff archive.

## Historical evidence availability
The final 600-request dataset is retained in evidence/recovered-historical/p3-final-acceptance/: timing-summary.json, longrun-acceptance.txt (600 CLIENT_TIMING rows), longrun-broker.csv and the final reserved-message security regression. Client response maximum 839,480 ns and mean 65,303.068 ns match the summary. PROVENANCE.json records source hashes and matching retained trace paths. docs/evidence/P3-initial-timing-summary.json is an earlier workload, not the final table's dataset.
