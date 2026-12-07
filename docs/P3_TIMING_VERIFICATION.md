# P3 independent timing verification

The initial verified native run completed 600 requests (540 sensors + 60 telemetry) over 60.001001563 seconds. Total declared normal arrival rate was 10/s, separate from the 200-query burst and concurrency tests. QNX 8.0 x86_64 ran in the existing VirtualBox floodqnx configuration: one vCPU, 1024 MiB RAM, host-only network. Both FIFO workers started at nominal 25. Actual received sensor priority was 15 and telemetry priority 10, read using scheduling APIs and recorded, never hardcoded as the result.

| Observed metric (ns) | N | Minimum | Mean | P95 | P99 | Maximum | Budget | Violations |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Server CPU |600|21906|33715.69|44402|65268|191437|3000000|0|
| Server elapsed |600|24446|53335.12|49171|68308|7364868|30000000|0|
| Client response |600|32454|70431.99|73587|99832|7385215|30000000|0|
| State mutex acquisition |600|40|179.46|390|440|520|not specified|not applicable|

These are observed instrumented results, not mathematically proven WCET. Virtualization and host scheduling can introduce delays outside the guest's control. No actuator deadline claim follows from this broker test. Burst/fault traffic is evaluated separately and is outside the normal arrival assumption.

Server CPU uses CLOCK_THREAD_CPUTIME_ID from immediately after MsgReceive until after its single terminal MsgReply/MsgError call. Server elapsed uses CLOCK_MONOTONIC at the same boundaries and includes time descheduled after replying; it is deliberately distinct from client response. Client response is measured immediately around MsgSend and includes transport/scheduling. CPU and elapsed stop before formatting/emitting the TIMING measurement itself. State-mutex acquisition includes clock-read overhead and contention between the before-lock and after-lock timestamps; it is not lock hold time and does not include the separate subscription/logger mutexes. Quantiles use nearest-rank P95/P99. Snapshot copying, counter updates and validation remain bounded; formatting/IPC/disk work is outside state locks.

Raw initial evidence is preserved at build/p3-verification/phase6/initial-verified-run/: longrun-acceptance.txt, longrun-broker.csv, application.kev, application-trace.txt, timing-summary.json and raw-evidence-manifest.json. Small tracked copies of its summary and hashes are in docs/evidence/P3-initial-*.json. Subsequent runs retain latest paths plus history/ archives before overwriting. Host wall date and the VM's existing clock are not silently relabelled.

The 1,951,324-byte initial trace was captured by actual tracelogger (-c -s 5 -S 16M -w -F2), covering the first five seconds of the workload. Host traceprinter successfully parsed application MSG_RX, MSG_OK and TIMING events. It is not a fabricated screenshot or a full 60-second kernel trace. Momentics/qde was not found in the SDK, installed application registry or searched application directories; System Profiler screenshot is BLOCKED by the missing IDE. The valid .kev is ready for a member with Momentics to open.

Reproduce from the initialized SDP shell: make acceptance. It executes make test (all independent P3/common cases), then test-longrun; summarizes all 600 raw samples and parses the actual trace. The broker runs for 63 seconds; the workload lasts at least 60. Test processes have bounded lifetimes and cleanup traps. All malformed traffic remains on the group's own local SIL VM. See P3_TRACEABILITY.md for scope and production-integration dependencies.
