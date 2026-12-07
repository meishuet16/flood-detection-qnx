# P3 QNX Timing and Trace Verification

## Final 60-second run

Final independent run on 8 December 2026: QNX 8.0 x86_64, VirtualBox guest configured with one vCPU and 1024 MiB. The load contained 540 sensor requests and 60 telemetry requests (600 total) over 60.000564539 seconds. Two SCHED_FIFO server workers had nominal priority 25. QNX scheduling information recorded actual received sensor priority 15 and telemetry priority 10. The first five seconds were captured with tracelogger.

| Measurement | Samples | Minimum ns | Mean ns | P95 ns | P99 ns | Maximum observed ns | Budget ns | Violations |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Server thread CPU execution | 600 | 19,916 | 36,302.277 | 47,982 | 79,606 | 142,505 | 3,000,000 | 0 |
| Server elapsed processing | 600 | 25,235 | 41,310.970 | 54,760 | 87,485 | 671,783 | 30,000,000 | 0 |
| Client-observed response | 600 | 35,363 | 59,475.510 | 82,986 | 111,560 | 707,026 | 30,000,000 | 0 |
| State-mutex timing scope | 600 | 480 | 2,003.320 | 2,589 | 3,079 | 42,158 | Not specified | N/A |

All rows report instrumented observations, not proven WCET. Server CPU begins after MsgReceive and ends after the single MsgReply/MsgError call. Server elapsed uses CLOCK_MONOTONIC around the same request-processing boundary. Client response surrounds MsgSend and includes scheduling and transport. Mutex scope is measured from immediately before lock acquisition to immediately after unlock; it includes acquisition wait, the bounded protected work and boundary-clock overhead, not just time owning the mutex. Clock queries happen outside the state lock.

Run totals: 600 successful replies; zero application rejects, timeouts, unexpected failures, terminal failures and logger drops; zero observed budget violations. Worker counts were 299 and 301. Source priority observations were SENSOR=15 and TELEMETRY=10.

## Clock measurement and trace

The separate clock test performed 256,000 CLOCK_MONOTONIC reads in 500 batches of 512. Raw per-read minimum 17.613 ns, mean 18.782 ns, P95 17.791 ns, P99 53.975 ns, maximum 142.592 ns; same-loop control mean 2.523 ns; estimated incremental mean 16.259 ns. These are guest-specific noisy measurements, not guaranteed bounds.

QNX tracelogger captured the first five seconds of the final 60-second run. Retained files are application.kev and application-trace.txt. The trace is a real QNX kernel trace, but it does not cover the full workload. Momentics System Profiler was unavailable on this laptop; no GUI screenshot is claimed.

## Raw evidence

Ignored local evidence path: build/p3-verification/phase6/.

- longrun-acceptance.txt — client and broker terminal output with per-request timing records.
- longrun-broker.csv — parsed broker audit/timing output.
- timing-summary.json — final min/mean/P95/P99/max statistics and budget counts.
- application.kev — real QNX trace capture.
- application-trace.txt — traceprinter output.
- raw-evidence-manifest.json — binary and CSV hashes.
- phase9/p3-standalone-monitor-qnx.txt — standalone broker and diagnostic monitor output.

Reproduce the current final acceptance from PowerShell after preparing the QNX test target and pinned SSH configuration in docs/SETUP.md: initialize the QNX SDP environment and run make acceptance. The full command runs the functional suites before the long run and clock calibration. make test-integration separately re-executes the available-member QNX scenarios.

No actuator guarantee follows from broker timing. Flood-rise, watchdog reaction and actuator output observations are documented separately in P3_INTEGRATION_RESULTS.md. An observed maximum is not a theoretical WCET proof.
