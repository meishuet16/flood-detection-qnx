# Integration contracts and owner dependencies

## Final pre-merge audit — 2026-12-08

P3 branch is pushed; see PR #5 for its current head. Full functional QNX tests used 3980fa97c5ae364c16b54bb9ce8a6ab01046d210. The only later source diff removes an extra blank line from the P3 reply-failure test runner; that targeted QNX test passed on source head 4d498aa. P3 PR #5 is open against main and is not merged. origin/main is 61bdc8148def24e998d05b8c43247bee226daf2d, an ancestor of p3-broker. P2 PR #3 and P4 PR #4 are already merged.

QNX SDP 8.0 x86_64: make test, test-security, test-telemetry, test-events, test-recovery, acceptance, test-integration and test-reply-failure passed. The long run handled 600 requests over 60.000332694 seconds (540 sensor, 60 telemetry), with zero failures, timeouts or response deadline violations. Actual timing is measured evidence, not a mathematical WCET proof.

The current make all gate fails under -Werror in P4-owned telemetry/telemetry.c: AF_INET is undeclared and risk_from_level is unused. A private-copy QNX compile probe passed after adding sys/socket.h and removing the unused helper; P4 source was not modified. P4 also needs to carry sample timestamp or QNX-computed age/freshness through UDP to the dashboard. Full production L3/L4 remain unpassed; P3-05 remains partial because ALERT/HEARTBEAT are temporary ENOTSUP pending payload semantics.

Requester approval of P4's interface baseline is recorded; P4 owner adoption remains pending. The manual-ack integration run logged 50 sampler records, but seq 50 had no FUSE/uplink event before shutdown; seq 1–49 received MSG_OK and the broker had zero rejects/timeouts. P1 shutdown drain is the remaining follow-up if 50/50 delivery is required.

Current P3 baseline was independently audited and tested through Phase 9 on 8 December 2026. Tested integrated P3 candidate is 3980fa97c5ae364c16b54bb9ce8a6ab01046d210; its P3 implementation files are unchanged from 484570013ac9f330c810b725771d80d7d13dd15b. The requester-approved replay, timestamp, telemetry and subscription choices are implemented in P3; P4 owner adoption remains pending. P3's final verdict is implementation complete with specific verification limitations: ALERT/HEARTBEAT remain temporary ENOTSUP until their payload semantics are agreed, and full P4 production integration has not passed.

## Shared messages and accepted state

Existing native QNX x86_64 layouts remain header 32, sensor 32, sensor message64 and ordinary ACK 8. CRC-32/ISO-HDLC covers header bytes [0,28), then the exact received payload; initial/final XOR are 0xffffffff. Outgoing objects are zero-initialized. P1's real adapter matches this coverage. CRC detects accidental corruption; it is not a cryptographic MAC.

Tokens are externally supplied as FLOOD_TOKEN_SENSOR/ACTUATOR/TELEMETRY/HARNESS; the production Makefile maps the sensor value to P1_SENSOR_TOKEN_VALUE. No production defaults are shipped. Fixture values in tests are explicitly local demonstration inputs. Static tokens are demonstration authentication and neither encryption nor protection against an attacker who knows them.

Source-wide accepted sequence is strictly greater than the source high-water, shared across all its connections and message kinds. Rejects do not advance it. Equal means duplicate; lower means out-of-order; initial sequence 0 is replay but not an accepted-record duplicate. UINT32_MAX cannot wrap to1 within a live broker. Disconnect retains high-water/latest sensor/counters; broker process restart resets nonpersistent state. Latest-source QNX evidence confirms the operational coordination rule: stop/restart the broker before restarting P1 when its sequence resets to 1. Restarting P1 while the broker remains live was also tested and all 30 replayed records were rejected. This does not provide a persistent ledger or sequence epoch.

CLOCK_MONOTONIC is used throughout. Header send time and immutable sample acquisition time are separate; zero/future times are stale, exact age 500 ms passes, sample later than send is stale. Validate before subtraction. h.seq must equal rec.seq. Water0..10000 mm, risk0..4, quality low four bits are checked. No undocumented rain/flow/temp/humidity physical range is imposed. Fault flags do not waive numeric checks.

## Telemetry and subscription extensions

The additive 176-byte flood_telemetry_reply_t and 64-byte flood_subscribe_msg_t are defined in common/flood_msg.h. See P3_TELEMETRY_INTERFACE.md and P3_EVENT_INTERFACE.md for offsets, ownership, capacities and failure semantics. These are approved for P3 implementation, pending P4 production-client adoption, not a claim of a frozen agreement from P4.

Telemetry requests are header-only; the response includes the request's ACK, coherent sensor data/original sample timestamp, has_sensor, per-source sequences and uint64 counters. Before first data, has_sensor=0 means UNKNOWN. Successful queries count as accepted. Short reply capacity returns EMSGSIZE without committing sequence; ordinary rejected ACKs retain 8-byte ABI.

Only source SENSOR is ACL-authorized for SENSOR/ALERT/HEARTBEAT; only TELEMETRY can query/subscribe. ACTUATE always reaches E_POLICY after preceding validation stages succeed. No actuator/harness privileges are granted. SENSOR is the only implemented kind that publishes sensor_rec_t. The current P1 runtime sends watchdog heartbeats only to P2's local shared-state/watchdog interface and does not send MSG_ALERT or MSG_HEARTBEAT to the broker. Because the shared wire contract defines no payload or broker-side application semantics for ALERT/HEARTBEAT, P3 currently returns transport ENOTSUP after structural, token, replay, freshness and ACL checks. Such messages are not accepted, do not advance the high-water sequence, and do not increment application acceptance/rejection counters. The exact payload and semantics remain pending P1/P4 confirmation before implementation.

Subscriptions use an opaque registered/updateable event and live subscribing thread/connection. Eight slots, one per connection; pending notifications coalesce to the latest water-mm value. When the same connection has an in-flight MsgDeliverEvent, a replacement request receives transport EBUSY before sequence/counter/state commit; the client must keep its event handle stable, receive the in-flight event, then retry the same request sequence with a fresh timestamp and CRC. To move to a new endpoint while delivery is in flight, create a genuinely distinct server-side connection and retain the old endpoint until delivery completes; a repeated name_open in one process may reuse the same QNX connection. P3 tested this with distinct scoids. P3 risk notifications follow only validated accepted-state transitions: first elevated state, severity increase, DEGRADED entry, and recovery from DEGRADED into elevated severity. A sequence-bearing P1 companion pulse can also notify only when its exact same-connection (seq,level_mm) matches an accepted record within 500 ms. The legacy level-only PULSE_ANOMALY remains diagnostic and cannot notify. P1 sends the companion only after its exact successful ACK; fusion performs no broker IPC. Rejected candidates and disconnects clear bounded connection-scoped state. The frozen header/sensor/message/ACK layouts and sample sequence/timestamp are unchanged. See P3_EVENT_INTERFACE.md for the packed pulse and replay-arrival semantics. P4 production adoption remains pending.

## Owner action table

|Owner|Required action|Current evidence / limit|
|---|---|---|
|P1|Enforce the tested coordinated sender sequence restart|Latest-source QNX run accepted 30 records after a fresh broker restart; the same 30 records were rejected when P1 restarted against a live broker. No persistent ledger or sequence epoch is implemented|
|P2 / integration owner|Review the merged safety source in the final combined build|PR #3 merged P2 commit b56aa9e into origin/main 61bdc81. The P3 branch synchronized that upstream merge unchanged, then reran QNX acceptance and member integration. P3 did not edit P2 source.|
|P4|Confirm and adopt telemetry/bridge/harness/dashboard contracts|P4 source is merged into origin/main by PR #4 and exists in the working tree. QNX make all fails in P4 telemetry.c (AF_INET undeclared; unused risk_from_level under -Werror); the dashboard omits original sample_ts_ns and freshness states. P4 owner confirmation remains pending; P3 clients are not production substitutes|
|P1/P2/P4|Review stall_sampler timing semantics before deadline claims|Older P2 output treated last-good-sample age as actuator latency. Latest P2 logs DEGRADED_OUT as data age; the fresh run measures watchdog HB_MISS to first actuator OUTPUT separately|
|Member with Momentics|Open retained .kev and capture actual System Profiler screenshot if needed|Valid trace and traceprinter output available; IDE not found on this laptop|

## Publication and evidence

Earlier P3 phases have historical publications to main. This final publication instruction explicitly authorizes a PR-only integration cycle, with merge permitted only after the full QNX make all gate and applicable review requirements pass. PR #5 is open; no main changes were made because the P4 build gate failed. Final integrated candidate 3980fa97c5ae364c16b54bb9ce8a6ab01046d210 was tested against origin/main 61bdc8148def24e998d05b8c43247bee226daf2d, which contains P1 and the P2 merge from PR #3, plus P4 source from PR #4. P2 source tip b56aa9ecc723b70fa64680cda55c6dfbb4481f14 was included unchanged. P4 production integration has not passed and owner adoption remains pending. Independent P3 PASS is not L3 PASS.

A 200-request test previously exposed 144 dropped broker audit rows with a 256-entry logger. The broker now uses a bounded 2048-entry logger; the final 600-request run recorded zero audit, logger or event-log drops.

## Phase 9 final source snapshot

Latest fetched refs are origin/main 61bdc8148def24e998d05b8c43247bee226daf2d, origin/p1-sensor ebdff3a27b964de8e26f81e94eed3a36f7ee566b, origin/p2-actuator b56aa9ecc723b70fa64680cda55c6dfbb4481f14 and origin/p4-telemetry 7ff2e633fa2d911acc19739f87bdbade93fdfd31. Main includes P1 and P2 via PR #3; P4 remains from PR #4. P1's sequence-correlated anomaly marker passed the QNX flash integration. Integrated P3 candidate tested was 3980fa97c5ae364c16b54bb9ce8a6ab01046d210.

The final make acceptance passed after the P2 main merge: 600 requests over 60.000564539 seconds, 600 successful replies and zero timeouts, application rejects, unexpected failures or observed CPU/response-budget violations. The P3-only standalone broker/monitor run and real P1/P2/P3 scenario run also passed their stated checks. Raw evidence is under ignored build/p3-verification/phase6, phase8 and phase9 directories.

A full production make all attempt included available P4 sources and failed in P4 telemetry.c because AF_INET was undeclared and risk_from_level was unused under -Werror. The P4 fake-broker smoke test is not production interoperability. P4's current row builder uses snapshot_ts_ns and omits latest_sensor.sample_ts_ns, so the dashboard does not yet distinguish NO DATA, STALE DATA and current readings. P4 needs to preserve the original sample timestamp and apply has_sensor plus the 500 ms freshness rule.

The controlled MsgReply failure test accepted a sensor transaction, injected a test-only invalid rcvid, observed ESRCH, and confirmed accepted state remained committed while a same-sequence retry returned E_REPLAY. This verifies the injected error path; it does not claim ordinary client cancellation naturally makes MsgReply fail.

PR #3 was merged into main as of this audit. P2 source commit b56aa9e is now part of origin/main and passed the final isolated QNX integration run. The P2 merge is upstream work; P3 made no P2 source edits. The final acceptance used the pinned SSH client configuration; host-key checking remained enabled.

## P2 supplement: verified dependencies and analysis contract

Review source: origin/p2-actuator b56aa9e and sensor_node/tests/P2_HANDOFF.md. PR #3 merged those member-owned files into origin/main; the P3 branch synchronized the merge unchanged. The final integration runner used the exact P2 source blobs in an isolated QNX test workspace. P3 did not modify the P2 branch or P2 production files.

| Dependency | Owner | Current status | Evidence / next action |
|---|---|---|---|
| sensor_node/shared_state.c, watchdog.c, actuator.c, cpa_test.c | P2 sources; P3 Makefile | VERIFIED from b56aa9e in isolated integration build | Combined candidate P1/P3 and latest P2 production sources compile with C11/_QNX_SOURCE/Wall/Wextra/Werror and run on the existing QNX VM. The P2 source is merged into origin/main by PR #3 and was exercised in the final QNX integration run. |
| C11, _QNX_SOURCE, gcc_ntox86_64, warning flags | P3 | VERIFIED | Makefile uses -std=c11 -D_QNX_SOURCE -Vgcc_ntox86_64 -Wall -Wextra -Werror. No duplicate/unresolved symbols in the isolated branch build. |
| All section-3.3 constants and run_mode_t | P3 | VERIFIED | All 28 constants and enum values checked on QNX; see P3_CONFIGURATION_CHECKLIST.md. No definition or timing change was needed. |
| Pulse visibility through either shared header | P3 | VERIFIED | Single enum in flood_msg.h; flood_cfg.h includes it. Four QNX compile/run cases cover independent includes and both orders. |
| SSH/SCP to the existing QNX VM | P3 | VERIFIED | Test runners accept QNX_TEST_SSH_CONFIG and QNX_TEST_TARGET. The repository's pinned host key and existing QNX VM identity are used; no host-key checking is disabled. |
| CP-A event interpretation below | P2 producer, P4 analyzer | IMPLEMENTED in member code; P4 analysis PENDING | Exact source/handoff semantics recorded below. No P4 code was implemented. |
| Priority verification fail-fast | P1 | VERIFIED | Test-only actuator and cpa_test priority mismatches exit promptly, join started workers and log SHUTDOWN_OK; production builds omit injection macros. |
| TODO(P1/P4) stall_sampler startup scenario | P1 producer, P4 launcher | VERIFIED with current P2 watchdog; P4 scripts PENDING | Existing --scenario=stall_sampler is described below. No additional dynamic trigger is agreed. |

### Full-duration P2 CP-A commands (not run in this integration)

The latest-source integration ran a 3-second controlled handshake smoke test: six trials, zero skips and a priority-22 hog. It did not run these full 60-second member experiments. On QNX, replace each log directory with a unique run path:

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

LOCK_REQ/LOCK_GOT/LOCK_REL come from P1 uplink. Stderr summaries are ACTUATOR_SUMMARY, ACTUATOR_EXEC_HIST_0.1 ms, WATCHDOG_SUMMARY and CPA_TEST_SUMMARY. Names containing WCET are existing event names; their observed measurements are not mathematically proven WCET. ClockCycles-based wake-to-output elapsed time can include preemption; do not relabel it as isolated CPU execution time.

### Existing stall hook and actual compatibility result

P1 sampler.c is_stall_window checks --scenario=stall_sampler and logical elapsed time [2 s,3 s). It skips both record publication and WD_SAMPLER kicks for that one-second window, then resumes automatically. P2 watchdog uses 250-ms ticks and two consecutive missed periods for HB_MISS/DEGRADED. P4 can use the existing startup CLI; a runtime stdin/IPC stall command remains REQUIRES MEMBER CONFIRMATION if later desired.

The unmodified P1/P2 branch binary was transferred using AES-256 and run on QNX for 6 seconds in resolution mode, seed 42, broker absent. Actual output showed HB_MISS sampler, YELLOW fail-safe, then heartbeats recovered and NORMAL. Fifty samples were recorded and shutdown succeeded. This verifies functional hook/watchdog compatibility only.

Historical measurement: the earlier c37cbfc-era run reported latency_max_ns=505130803 and one DEADLINE_MISS on a DEGRADED transition because it used the old triggering sample's age as actuator latency. Preserve that result as history. The latest P2 branch separates DEGRADED_OUT data age from latency/deadline statistics; the current measurement records the actual interval from watchdog HB_MISS to the first actuator OUTPUT plus the separate DEGRADED_OUT data age in build/p3-verification/phase8/stall-watchdog-metrics.json. Neither measurement establishes a hardware deadline guarantee. No full L3 or all-deadlines-pass claim is made.

The exact P1/P2 source set was additionally linked with common/crc32.c, common/rt_util.c and common/tlog.c using C11/_QNX_SOURCE/Wall/Wextra/Werror. The build had no duplicate symbols or unresolved references, and a 2-second normal QNX smoke run exited successfully. Evidence: build/p3-verification/p2-supplement/build-with-common.txt and common-smoke.txt. This still uses an explicit test-only token, not an approved production token.
