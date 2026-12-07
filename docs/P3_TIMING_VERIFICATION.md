# P3 Independent Timing Verification

Latest recorded full P3 QNX 8.0 x86_64 long run: 600 requests (540 sensor plus 60 telemetry) at a declared normal arrival bound of 10 requests/second, over 60.0011 seconds, on the existing VirtualBox target (one vCPU, 1024 MiB). The broker used two SCHED_FIFO workers with nominal priority 25. QNX scheduling information recorded actual received sensor priority 15 and telemetry priority 10.

| Observed metric | N | Minimum (ns) | Mean (ns) | P95 (ns) | P99 (ns) | Maximum observed (ns) | Budget (ns) | Violations |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Server CPU | 600 | 31,924 | 57,490.228 | 106,201 | 139,746 | 1,169,188 | 3,000,000 | 0 |
| Server elapsed | 600 | 34,384 | 62,313.682 | 109,461 | 147,095 | 1,177,636 | 30,000,000 | 0 |
| Client-observed response | 600 | 50,541 | 92,482.752 | 156,995 | 199,325 | 1,212,580 | 30,000,000 | 0 |
| State mutex scope | 600 | 549 | 3,729.1 | 4,160 | 5,069 | 268,713 | Not specified | N/A |

All values are observed instrumented measurements, not proven WCET. Virtual machine and host scheduling add variability. The mutex value is the wall span from immediately before pthread_mutex_lock to immediately after pthread_mutex_unlock, so it includes acquisition wait, the bounded critical section and boundary-clock overhead. It is not pure lock wait. No CLOCK_MONOTONIC query, IPC, CRC, logging, formatting or disk operation occurs while the broker state lock is held.

Server CPU is measured with CLOCK_THREAD_CPUTIME_ID from after MsgReceive through the single terminal MsgReply/MsgError call. Server elapsed uses CLOCK_MONOTONIC at those boundaries. Client response is measured around MsgSend and includes scheduling and transport. The measurement itself is logged after the timing interval. Quantiles use nearest-rank P95/P99.

The separate clock calibration made 256,000 CLOCK_MONOTONIC reads in 500 batches of 512. Raw mean was 16.906 ns/read, raw P95 17.615 ns, raw P99 18.553 ns, raw maximum 131.871 ns; same-loop control mean was 1.289 ns and estimated incremental mean 15.617 ns/read. This is a noisy guest-specific estimate, not a guaranteed bound.

QNX tracelogger captured the first five seconds of the 60-second workload; traceprinter parsed MSG_RX, MSG_OK and TIMING records. The retained .kev is a real QNX trace, but no Momentics System Profiler screenshot exists because Momentics/qde was unavailable on this laptop. The trace is not a full-workload kernel trace.

Raw evidence is under build/p3-verification/phase6/ (longrun-acceptance.txt, longrun-broker.csv, application.kev, application-trace.txt, timing-summary.json and raw-evidence-manifest.json). Older runs are preserved in phase6/history/ or phase6/initial-verified-run/.

Reproduce from an initialized QNX SDP 8.0 shell with the group's local QNX SSH configuration: make acceptance. On 2026-12-08, a follow-up make test attempt stopped before its first suite because SSH reported Corrupted MAC using a direct fallback address without the pinned SSH config. No timing test ran during that failed attempt; the passing recorded acceptance evidence above remains the latest completed long-run result.

No actuator latency guarantee follows from broker timing. Full P1/P2/P4 application timing is tracked separately in P3_INTEGRATION_RESULTS.md.
