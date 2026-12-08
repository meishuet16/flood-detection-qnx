# P3 QNX Timing and Trace Verification

## Latest closure acceptance run

Final independent run on 8 December 2026 using P3 commit 4a383ead9f27b1b868f45c42f4fe3d2596fc517a: QNX 8.0 x86_64, VirtualBox guest configured with one vCPU and 1024 MiB. The load contained 540 sensor requests and 60 telemetry requests (600 total) over 60.001508249 seconds. Two SCHED_FIFO server workers had nominal priority 25. QNX scheduling information recorded actual received sensor priority 15 and telemetry priority 10. The first five seconds were captured with tracelogger.

| Measurement | Samples | Minimum ns | Mean ns | P95 ns | P99 ns | Maximum observed ns | Budget ns | Violations |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Server thread CPU execution | 600 | 24,006 | 38,946.583 | 53,911 | 110,040 | 263,324 | 3,000,000 | 0 |
| Server elapsed processing | 600 | 26,995 | 44,406.435 | 59,170 | 119,779 | 786,790 | 30,000,000 | 0 |
| Client-observed response | 600 | 40,713 | 65,303.068 | 91,214 | 157,123 | 839,480 | 30,000,000 | 0 |
| State-mutex timing scope | 600 | 490 | 2,122.500 | 2,979 | 4,049 | 20,556 | Not specified | N/A |

All rows report instrumented observations, not proven WCET. Server CPU begins after MsgReceive and ends after the single MsgReply/MsgError call. Server elapsed uses CLOCK_MONOTONIC around the same request-processing boundary. Client response surrounds MsgSend and includes scheduling and transport. Mutex scope is measured from immediately before lock acquisition to immediately after unlock; it includes acquisition wait, the bounded protected work and boundary-clock overhead, not just time owning the mutex. Clock queries happen outside the state lock.

Run totals: 600 successful replies; zero application rejects, timeouts, unexpected failures, terminal failures and logger drops; zero observed budget violations. Worker counts were 297 and 303. Source priority observations were SENSOR=15 and TELEMETRY=10.

## Clock measurement and trace

Broker lock-scope timing is optional instrumentation. A failed clock read before acquisition or after unlock marks `lock_scope_available=0`; it no longer aborts or interrupts the protected state transaction. The current QNX state test injects both failure positions and verifies that accepted state still updates while the measurement is marked unavailable.

The separate clock test performed 256,000 CLOCK_MONOTONIC reads in 500 batches of 512. Raw per-read minimum 10.291 ns, mean 18.348 ns, P95 30.736 ns, P99 33.861 ns, maximum 176.176 ns; same-loop control mean 1.766 ns; estimated incremental mean 16.583 ns. These are guest-specific noisy measurements, not guaranteed bounds.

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

No actuator guarantee follows from broker timing. Flood-rise, watchdog reaction and actuator output observations are summarized in P3_TRACEABILITY.md; the detailed Phase 9 integration report is retained in the external handoff archive. An observed maximum is not a theoretical WCET proof.
