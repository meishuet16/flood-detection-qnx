# Integration contracts and owner dependencies

## Current closure status — 2026-12-08

Latest main during this audit was `2ebfef125bd6b9bf0c81c6cb64f7d47ce3baf966`; PRs #3, #4 and #5 are merged. The current P3 timing-instrumentation fix is commit `4a383ead9f27b1b868f45c42f4fe3d2596fc517a` on `p3-broker`.

QNX 8.0 x86_64 `make acceptance` and `make test-integration` both passed on that P3 source. Acceptance completed 600/600 requests over 60.001508249 seconds with zero failures, timeouts, terminal failures, log drops or observed budget violations. Integration exercised P1/P2/P3 with merged P4 sources available for inventory: flash/event delivery, CP-A (six trials, zero skipped), watchdog recovery, replay/restart, 530/530 flood-rise records and 30/30 range rejections.

The manual-ack integration case logs 50 samples and 49 accepted uplink requests. Its current automated acceptance requires the actuator wake, not 50/50 sample delivery; treat shutdown drain as conditional on an all-samples requirement, not a broker ACK failure.

A fresh `make all` fails under `-Werror` in P4-owned `telemetry/telemetry.c`: `AF_INET` is undeclared and `risk_from_level` is unused. P4 source now emits `RUN_START` and `host/analyze.py` applies its warmup cutoff, but the analyzer does not apply `measured_duration_s` as an end cutoff. P4 reads the P3 snapshot and has an event path, but the bridge sends `snapshot_ts_ns` rather than the sensor's `sample_ts_ns`; the dashboard has no explicit NO DATA/STALE DATA/current distinction and does not report UDP silence. Full production P4 interoperability, Mode C, L3 and L4 remain unverified.

The P3-05 ALERT/HEARTBEAT limitation remains: validated requests return `ENOTSUP` because their application payload semantics are still undefined. P3 did not modify P1, P2 or P4 production source. Independent P3 acceptance does not establish full-group L3/L4 acceptance.

## Shared messages and accepted state

Existing native QNX x86_64 layouts remain header 32, sensor 32, sensor message64 and ordinary ACK 8. CRC-32/ISO-HDLC covers header bytes [0,28), then the exact received payload; initial/final XOR are 0xffffffff. Outgoing objects are zero-initialized. P1's real adapter matches this coverage. CRC detects accidental corruption; it is not a cryptographic MAC.

Tokens are externally supplied as FLOOD_TOKEN_SENSOR/ACTUATOR/TELEMETRY/HARNESS; the production Makefile maps the sensor value to P1_SENSOR_TOKEN_VALUE. No production defaults are shipped. Fixture values in tests are explicitly local demonstration inputs. Static tokens are demonstration authentication and neither encryption nor protection against an attacker who knows them.

Source-wide accepted sequence is strictly greater than the source high-water, shared across all its connections and message kinds. Rejects do not advance it. Equal means duplicate; lower means out-of-order; initial sequence 0 is replay but not an accepted-record duplicate. UINT32_MAX cannot wrap to1 within a live broker. Disconnect retains high-water/latest sensor/counters; broker process restart resets nonpersistent state. Latest-source QNX evidence confirms the operational coordination rule: stop/restart the broker before restarting P1 when its sequence resets to 1. Restarting P1 while the broker remains live was also tested and all 30 replayed records were rejected. This does not provide a persistent ledger or sequence epoch.

CLOCK_MONOTONIC is used throughout. Header send time and immutable sample acquisition time are separate; zero/future times are stale, exact age 500 ms passes, sample later than send is stale. Validate before subtraction. h.seq must equal rec.seq. Water0..10000 mm, risk0..4, quality low four bits are checked. No undocumented rain/flow/temp/humidity physical range is imposed. Fault flags do not waive numeric checks.

## Telemetry and subscription extensions

The additive 176-byte flood_telemetry_reply_t and 64-byte flood_subscribe_msg_t are defined in common/flood_msg.h. See P3_TELEMETRY_INTERFACE.md and P3_EVENT_INTERFACE.md for offsets, ownership, capacities and failure semantics. These are the requester-approved P3 baseline and are referenced by current P4 source; complete production interoperability remains unverified.

Telemetry requests are header-only; the response includes the request's ACK, coherent sensor data/original sample timestamp, has_sensor, per-source sequences and uint64 counters. Before first data, has_sensor=0 means UNKNOWN. Successful queries count as accepted. Short reply capacity returns EMSGSIZE without committing sequence; ordinary rejected ACKs retain 8-byte ABI.

Only source SENSOR is ACL-authorized for SENSOR/ALERT/HEARTBEAT; only TELEMETRY can query/subscribe. ACTUATE always reaches E_POLICY after preceding validation stages succeed. No actuator/harness privileges are granted. SENSOR is the only implemented kind that publishes sensor_rec_t. The current P1 runtime sends watchdog heartbeats only to P2's local shared-state/watchdog interface and does not send MSG_ALERT or MSG_HEARTBEAT to the broker. Because the shared wire contract defines no payload or broker-side application semantics for ALERT/HEARTBEAT, P3 currently returns transport ENOTSUP after structural, token, replay, freshness and ACL checks. Such messages are not accepted, do not advance the high-water sequence, and do not increment application acceptance/rejection counters. The exact payload and semantics remain pending P1/P4 confirmation before implementation.

Subscriptions use an opaque registered/updateable event and live subscribing thread/connection. Eight slots, one per connection; pending notifications coalesce to the latest water-mm value. When the same connection has an in-flight MsgDeliverEvent, a replacement request receives transport EBUSY before sequence/counter/state commit; the client must keep its event handle stable, receive the in-flight event, then retry the same request sequence with a fresh timestamp and CRC. To move to a new endpoint while delivery is in flight, create a genuinely distinct server-side connection and retain the old endpoint until delivery completes; a repeated name_open in one process may reuse the same QNX connection. P3 tested this with distinct scoids. P3 risk notifications follow only validated accepted-state transitions: first elevated state, severity increase, DEGRADED entry, and recovery from DEGRADED into elevated severity. A sequence-bearing P1 companion pulse can also notify only when its exact same-connection (seq,level_mm) matches an accepted record within 500 ms. The legacy level-only PULSE_ANOMALY remains diagnostic and cannot notify. P1 sends the companion only after its exact successful ACK; fusion performs no broker IPC. Rejected candidates and disconnects clear bounded connection-scoped state. The frozen header/sensor/message/ACK layouts and sample sequence/timestamp are unchanged. See P3_EVENT_INTERFACE.md for the packed pulse and replay-arrival semantics. P4 source includes event-path code, but full production QNX behavior remains unverified.

## Owner action table

|Owner|Required action|Current evidence / limit|
|---|---|---|
|P1|Enforce the tested coordinated sender sequence restart|Latest-source QNX run accepted 30 records after a fresh broker restart; the same 30 records were rejected when P1 restarted against a live broker. No persistent ledger or sequence epoch is implemented|
|P2 / integration owner|Review the merged safety source in the final combined build|PR #3 is merged into main `2ebfef1`; P2 commit `b56aa9e` was used unchanged in the latest QNX integration run. P3 did not edit P2 source.|
|P4|Complete production telemetry/dashboard integration|Merged P4 source references the snapshot/event interfaces, but `make all` fails on undeclared `AF_INET` and unused `risk_from_level`. Preserve original `sample_ts_ns`, expose NO DATA/STALE DATA/current freshness, handle UDP silence, and add the missing measured-end cutoff in `host/analyze.py`. Runtime interoperability remains unverified.|
|P1/P2/P4|Review stall_sampler timing semantics before deadline claims|The current QNX integration passed watchdog recovery and confirmed separate HB_MISS-to-output latency and DEGRADED_OUT data age. No hardware deadline guarantee is claimed.|
|Member with Momentics|Open retained .kev and capture actual System Profiler screenshot if needed|Valid trace and traceprinter output available; IDE not found on this laptop|

## Evidence and integration boundary

The current acceptance and integration runs used P3 commit `4a383ead9f27b1b868f45c42f4fe3d2596fc517a`, main snapshot `2ebfef125bd6b9bf0c81c6cb64f7d47ce3baf966`, P2 commit `b56aa9ecc723b70fa64680cda55c6dfbb4481f14` and P4 commit `7ff2e633fa2d911acc19739f87bdbade93fdfd31`. P2 source remained unchanged. The full integration summary is in the ignored `build/p3-verification/phase8/member-integration-summary.json`; earlier detailed P3-only and combined evidence is preserved under `build/p3-verification` and in the external handoff archive.

The combined production `make all` remains blocked in P4-owned telemetry compilation under `-Werror`. Do not interpret standalone P3 or available-member P1/P2/P3 passes as full Mode C, L3 or L4 acceptance. The detailed historical Phase 9 report is retained in the external handoff package archive.

## P2 supplement: verified dependencies and analysis contract

Review source: origin/p2-actuator b56aa9e and sensor_node/tests/P2_HANDOFF.md. PR #3 merged those member-owned files into origin/main; the P3 branch synchronized the merge unchanged. The final integration runner used the exact P2 source blobs in an isolated QNX test workspace. P3 did not modify the P2 branch or P2 production files.

| Dependency | Owner | Current status | Evidence / next action |
|---|---|---|---|
| sensor_node/shared_state.c, watchdog.c, actuator.c, cpa_test.c | P2 sources; P3 Makefile | VERIFIED from b56aa9e in isolated integration build | Combined candidate P1/P3 and latest P2 production sources compile with C11/_QNX_SOURCE/Wall/Wextra/Werror and run on the existing QNX VM. The P2 source is merged into origin/main by PR #3 and was exercised in the final QNX integration run. |
| C11, _QNX_SOURCE, gcc_ntox86_64, warning flags | P3 | VERIFIED | Makefile uses -std=c11 -D_QNX_SOURCE -Vgcc_ntox86_64 -Wall -Wextra -Werror. No duplicate/unresolved symbols in the isolated branch build. |
| All section-3.3 constants and run_mode_t | P3 | VERIFIED | All 28 constants and enum values checked on QNX; see P3_CONFIGURATION_CHECKLIST.md. No definition or timing change was needed. |
| Pulse visibility through either shared header | P3 | VERIFIED | Single enum in flood_msg.h; flood_cfg.h includes it. Four QNX compile/run cases cover independent includes and both orders. |
| SSH/SCP to the existing QNX VM | P3 | VERIFIED | Test runners accept QNX_TEST_SSH_CONFIG and QNX_TEST_TARGET. The repository's pinned host key and existing QNX VM identity are used; no host-key checking is disabled. |
| CP-A event interpretation below | P2 producer, P4 analyzer | Implemented and QNX smoke-tested | Current analyzer joins trial IDs to CPA_TRIGGER and reads latency from OUTPUT.value2; the 3-second integration run recorded six trials with zero skipped. Full 60-second member experiments were not run. |
| Priority verification fail-fast | P1 | VERIFIED | Test-only actuator and cpa_test priority mismatches exit promptly, join started workers and log SHUTDOWN_OK; production builds omit injection macros. |
| TODO(P1/P4) stall_sampler startup scenario | P1 producer, P4 launcher | Implemented and QNX smoke-tested | Existing startup CLI and the latest watchdog recovery scenario work. A runtime stdin/IPC stall command remains unapproved. |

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
