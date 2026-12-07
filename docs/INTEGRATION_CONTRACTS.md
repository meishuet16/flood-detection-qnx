# Integration contracts and pending dependencies

Status: Phase 1 common v1 and Phase 2 basic IPC lifecycle are independently verified; full production integration is pending. Frozen requirements section 3.2/3.3 controls existing structures and constants. Additional proposals remain unapproved until group confirmation. No member production code is replaced with fixtures.

## TODO(P1): common runtime and logger adoption

- Locations: sensor_node/p1_runtime.c, p1_log.c/.h, p1_uplink_adapter.c/.h; main.c owns lifecycle.
- Current status: existing P1 implementations are unchanged. They compile against the new headers where dependencies permit. P1 sensor-logic and ring-buffer tests pass on QNX. The real adapter produces CRC values identical to common/crc32.
- Expected behavior: preserve sampler seq/sample_ts_ns unchanged, explicit priority-20 timer pulses, CPU 0 runmask, positive P1 runtime-error convention and bounded IPC timeout/reconnect. Common rt_* utilities use negative errno, so adapters must translate errors deliberately.
- Proposed logger mapping: p1_log_emit -> tlog_emit; p1_log_emit_at -> tlog_emit_at with the original logical timestamp. Keep one writer per output file; initialize before producers and join producers before final flush. No logging/IPC under application-state locks.
- Acceptance: existing P1 regression tests and lifecycle checks pass using real shared headers; sequence, timestamps, priorities and CSV semantics unchanged.
- No compatibility edit to P1 is required or applied in Phase 1. Future direct adoption must be justified and tested.

## TODO(P2): integrate production safety sources

- Locations: sensor_node/shared_state.h/.c, watchdog.h/.c, actuator.c and cpa_test.c; currently on origin/p2-actuator (c37cbfc), not main at the Phase 1 review.
- Required interfaces: shared_state_init/publish/get/wait/ack/set_degraded/lock/unlock, wd_init/wd_kick and actuator_thread/watchdog_thread/cpa_test_thread, as frozen in shared section 3.7. Alarm state carries original seq and sample_ts_ns; level unit is mm.
- Expected behavior: local safety remains independent of broker/telemetry; controlled CP-A uses the existing P1 semaphore hooks, one CPU, baseline NONE versus PI protocols, and copy-only resolution sections. Watchdog uses 250-ms ticks and lock-free heartbeat updates.
- Acceptance: actual combined sensor_node build and L2 execution, correct priority/state/heartbeat behavior, measured sample-to-output deadline and controlled CP-A evidence. Existing remote P2 measurements state 2048 MB; repeat final comparisons at the agreed 1024 MB rather than relabeling results.
- Makefile names actual production sources and fails explicitly while absent. No stubs are linked. This document does not authorize merging the unreviewed P2 branch automatically.

## TODO(P4): telemetry, subscriptions and host display

- Locations: telemetry/telemetry.c, bridge.c, harness.c, host/dashboard.py and P4 experiment scripts.
- Current status: absent from current main; P3 does not implement these modules.
- Inputs: latest validated sensor record, per-source metadata, accepted/reject counters and registered anomaly notifications. Outputs: configurable JSON UDP display (default host 192.168.56.1, port 5005), never actuator control.
- Timing: aggregator/bridge priority 10 RR, 1-s aggregation, bounded 64-record queue, drops/high-water accounting and independent local safety.
- Acceptance: periodic and registered async data reach the display; disconnect, burst and host-down tests preserve safety. Test-only snapshot clients must remain separate from production.

## Shared decisions pending group confirmation (P3 coordinates)

### Reassessment after selective-publication instructions

Do not block independent implementation on all earlier proposal items. The final shared requirements already mandate monotonically increasing sequence per source, immutable sensor seq/sample timestamps, the ordered validation pipeline, the exact access policy, four quality bits and water level 0..10000 mm. P1 already rejects zero/future sample times and uses a 500-ms freshness boundary. These existing definitions are implementation inputs, not new protocol approvals.

The private broker replay ledger now retains highest accepted sequence across connection closes; it is initialized only for a new broker process. This conservative in-memory behavior prevents reconnect from bypassing replay validation and does not introduce an epoch field or persistence ABI. Rejected messages never advance the ledger, and replay checking plus final acceptance are atomic. TODO(P1): confirm coordinated recovery when P1 itself restarts its sequence at 1 while the broker remains alive; no automatic sequence reset or new wire epoch is implemented. Broker restart does not promise persistent replay protection.

Remaining genuinely unspecified wire contracts are the telemetry snapshot/statistics reply and registered subscription payload/lifecycle. TODO(P4): confirm exact layouts and ownership in the phase4/phase5 proposals before declaring them frozen. This does not prevent independent source validation, policy, audit, state synchronization or sensor-path tests. Tokens remain externally configured with no production defaults; test fixture values are explicitly labelled.

1. Telemetry snapshot/statistics and subscription payload C ABIs are not fully frozen. See P3_INTERFACE_PROPOSAL.md for proposed content; no additional wire structs are exported yet. Agree exact field types/order/size, bounded source/subscription slots, reply schema and payload-length rules before treating them as production contracts.
2. Agree nonzero per-source demonstration values for FLOOD_TOKEN_SENSOR/ACTUATOR/TELEMETRY/HARNESS and distribute outside Git. Makefile maps P1_SENSOR_TOKEN_VALUE to the configured sensor value. Independent CRC test token 0x735431 is solely a local test fixture.
3. Existing compatible CRC-32/ISO-HDLC hashes header bytes [0,28), then exact payload bytes with initial/final XOR 0xffffffff. Preserve the frozen native ABI and zero-initialize explicit pad in outgoing objects. Group acknowledgement is needed before dependent members replace their private adapters; the real P1 adapter already matches.
4. Specify source identity binding and anti-replay lifetime across reconnect. Highest accepted sequence must not advance for rejected messages; resetting it on every disconnect can allow replays. Decide ownership/security semantics before broker state cleanup is frozen.
5. Verify QNX SDP 8.0 registered-event requirements before implementing subscription lifecycle. Agree MsgRegisterEvent/MsgDeliverEvent association, cancellation, disconnect and unblock reply ownership. This is future protocol work, not a Phase 1 runtime acceptance claim.

## Publication and ownership

The final workflow override authorizes safe normal phase merges/pushes without a PR after relevant QNX acceptance and regression checks. Keep p3-broker as the development branch. Do not force-push, bypass protection or overwrite member work. Full-system blockers from absent member modules must remain explicit; independent common-v1 acceptance does not mean full-system PASS.

Phase 1 implementation touched common/, P3 tests, Makefile and P3 documentation only. No P1/P2/P4 production files were modified. Codex assisted the work and QNX verification; preserve this disclosure for the academic AI declaration.

## P3 Phase 2 status

broker/broker.c now registers flood_broker and runs two FIFO-25 receivers on one name_attach channel. Only the explicit --test-handshake diagnostic is enabled for tests; it is disabled by default. Frozen flood application requests are rejected with E_POLICY and are never stored as accepted data. Native CONNECT, length/transport errors, pulses and bounded shutdown are supported. This is basic P3-01/02/03 and request-lifecycle evidence only, not completed P3-06 security validation. See P3_PHASE2_HANDOFF.md for actual tests and remaining work.

## P2 supplement: verified dependencies and analysis contract

Review source: origin/p2-actuator c37cbfc and its sensor_node/tests/P2_HANDOFF.md. These are member-owned sources; no P2 branch or production file was changed or merged during this review.

| Dependency | Owner | Current status | Evidence / next action |
|---|---|---|---|
| sensor_node/shared_state.c, watchdog.c, actuator.c, cpa_test.c | P2 sources; P3 Makefile | VERIFIED in isolated branch build; BLOCKED in current main | Already explicitly listed in SENSOR; combined real P1/P2 build passed with current common headers. P2 sources await authorized integration. |
| C11, _QNX_SOURCE, gcc_ntox86_64, warning flags | P3 | VERIFIED | Makefile uses -std=c11 -D_QNX_SOURCE -Vgcc_ntox86_64 -Wall -Wextra -Werror. No duplicate/unresolved symbols in the isolated branch build. |
| All section-3.3 constants and run_mode_t | P3 | VERIFIED | All 28 constants and enum values checked on QNX; see P3_CONFIGURATION_CHECKLIST.md. No definition or timing change was needed. |
| Pulse visibility through either shared header | P3 | VERIFIED | Single enum in flood_msg.h; flood_cfg.h includes it. Four QNX compile/run cases cover independent includes and both orders. |
| AES-256 SSH/SCP | P3 | VERIFIED | Current runners use aes256-ctr with hmac-sha2-256 and existing root@192.168.56.101 key/host checks. SSH, binary transfer, execution and CSV retrieval passed. |
| CP-A event interpretation below | P2 producer, P4 analyzer | IMPLEMENTED in member code; P4 analysis PENDING | Exact source/handoff semantics recorded below. No P4 code was implemented. |
| TODO(P1) priority verification fail-fast | P1 | PENDING | Current main.c loop checks time/poll errors but does not check p1_runtime_error during its wait loop. Required worker failure must stop promptly; leave this correction to P1. No failure was injected in this review. |
| TODO(P1/P4) stall_sampler startup scenario | P1 producer, P4 launcher | VERIFIED with current P2 watchdog; P4 scripts PENDING | Existing --scenario=stall_sampler is described below. No additional dynamic trigger is agreed. |

### Exact P2 CP-A commands (provided, not executed in this supplement)

Run these member-provided commands on QNX with the real sensor_node binary, replacing the log directory with a unique run path:

```sh
sensor_node --mode=baseline   --duration=60 --seed=42 --scenario=cpa_controlled --log=<dir>
sensor_node --mode=pi_only    --duration=60 --seed=42 --scenario=cpa_controlled --log=<dir>
sensor_node --mode=resolution --duration=60 --seed=42 --scenario=cpa_controlled --log=<dir>
```

P2's cpa_test_thread owns the controlled priority-22 hog; P4's external cpu_hog is additional stress only. Keep the agreed one-vCPU/1-GiB settings and CPA_* constants unchanged. In controlled CP-A, OUTPUT.seq is the trial number. Read latency from OUTPUT.value2 in **nanoseconds**, including -1 as no new cause. Never join CP-A OUTPUT.seq to ordinary SAMPLE.seq. For ordinary sensor scenarios, the sample-to-output join remains appropriate. P4 owns analyze.py.

### Complete event mapping supplied by P2

| Thread | Event | seq | value1 | value2 |
|---|---|---|---|---|
| actuator | ACT_WAKE | cause seq / CP-A trial | risk | state version |
| actuator | OUTPUT | cause seq / CP-A trial | risk | latency_ns; -1 means no new cause |
| actuator | EXEC | cause seq / CP-A trial | exec_ns (wake to output) | siren 0/1/2 |
| actuator | DEADLINE_MISS | cause seq / CP-A trial | latency_ns | 20000000 |
| actuator | WCET at exit | 0 | maximum observed exec_ns | mean exec_ns |
| watchdog | HB_MISS | 0 | thread id: sampler 0, fusion 1, uplink 2 | missed periods |
| watchdog | STATE | 0 | 4 (DEGRADED) | 1 on, 0 off |
| watchdog | WCET at exit | 0 | maximum observed tick ns | tick count |
| cpa_test | TRIAL | trial number | mode | 0 |
| cpa_test | CPA_TRIGGER | trial number | test risk | ns spent in publish |
| cpa_hog | HOG_START / HOG_END | trial number | 22 | busy ns |

LOCK_REQ/LOCK_GOT/LOCK_REL come from P1 uplink. Stderr summaries are ACTUATOR_SUMMARY, ACTUATOR_EXEC_HIST_0.1ms, WATCHDOG_SUMMARY and CPA_TEST_SUMMARY. Names containing WCET are existing event names; their observed measurements are not mathematically proven WCET. ClockCycles-based wake-to-output elapsed time can include preemption; do not relabel it as isolated CPU execution time.

### Existing stall hook and actual compatibility result

P1 sampler.c is_stall_window checks --scenario=stall_sampler and logical elapsed time [2 s,3 s). It skips both record publication and WD_SAMPLER kicks for that one-second window, then resumes automatically. P2 watchdog uses 250-ms ticks and two consecutive missed periods for HB_MISS/DEGRADED. P4 can use the existing startup CLI; a runtime stdin/IPC stall command remains REQUIRES MEMBER CONFIRMATION if later desired.

The unmodified P1/P2 branch binary was transferred using AES-256 and run on QNX for 6 seconds in resolution mode, seed 42, broker absent. Actual output showed HB_MISS sampler, YELLOW fail-safe, then heartbeats recovered and NORMAL. Fifty samples were recorded and shutdown succeeded. This verifies functional hook/watchdog compatibility only.

The same run reported one DEADLINE_MISS: latency_max_ns=505130803 on the DEGRADED transition using the old triggering sample. This limitation must be preserved and reviewed by P1/P2/P4; no deadline, logging field or P2 implementation was changed to hide it. Evidence: build/p3-verification/p2-supplement/stall.txt and stall.csv. No full L3 or all-deadlines-pass claim is made.

The exact P1/P2 source set was additionally linked with common/crc32.c, common/rt_util.c and common/tlog.c using C11/_QNX_SOURCE/Wall/Wextra/Werror. The build had no duplicate symbols or unresolved references, and a 2-second normal QNX smoke run exited successfully. Evidence: build/p3-verification/p2-supplement/build-with-common.txt and common-smoke.txt. This still uses an explicit test-only token, not an approved production token.

## Approved P3 implementation baseline (latest continuation instruction)

The user has approved the revised Phase 3-5 proposals as P3's implementation baseline. This is not approval attributed to P1 or P4. Earlier statements requiring a pause of all independent work are superseded. Implement the proposed 176-byte telemetry reply and 64-byte registered subscription request, and document them for member review. TODO(P4): confirm actual production-client adoption. TODO(P1): confirm sender sequence restart coordination and pulse/record correlation in the integrated run. None of these member handoffs prevents P3-owned implementation and QNX testing now.

Phase 3 sensor-path validation has all nine ordered stages, source policy and PID/UID audit, with short atomic state transactions and no logging or IPC under its lock. Known-source tokens may be supplied by build configuration or environment; absent tokens deny source requests. No production default values are shipped. Allowed but not yet implemented operations currently return ENOTSUP without acceptance or replay advancement.

A 200-request concurrent run exposed logger starvation (144 dropped audit rows) at the original default capacity 256. The broker now uses a fixed 2048-row buffer; other applications retain the shared default 256. This bounds memory while covering the declared burst without moving disk I/O onto receive threads. Original failure evidence is retained as phase3/initial-concurrent-queue-overflow.txt; acceptance requires zero audit drops in the tested workload.
