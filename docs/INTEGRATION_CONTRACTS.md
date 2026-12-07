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
