# Integration contracts and owner dependencies

Current P3 baseline is implemented and independently tested through Phases 3â€“6. The project requester approved the revised replay/timestamp/snapshot/subscription decisions. P1/P4 adoption remains distinct from that authorization; no member approval is invented. Older proposals are historical and do not block independent implementation.

## Shared messages and accepted state

Existing native QNX x86_64 layouts remain header 32, sensor 32, sensor message64 and ordinary ACK 8. CRC-32/ISO-HDLC covers header bytes [0,28), then the exact received payload; initial/final XOR are 0xffffffff. Outgoing objects are zero-initialized. P1's real adapter matches this coverage. CRC detects accidental corruption; it is not a cryptographic MAC.

Tokens are externally supplied as FLOOD_TOKEN_SENSOR/ACTUATOR/TELEMETRY/HARNESS; the production Makefile maps the sensor value to P1_SENSOR_TOKEN_VALUE. No production defaults are shipped. Fixture values in tests are explicitly local demonstration inputs. Static tokens are demonstration authentication and neither encryption nor protection against an attacker who knows them.

Source-wide accepted sequence is strictly greater than the source high-water, shared across all its connections and message kinds. Rejects do not advance it. Equal means duplicate; lower means out-of-order; initial sequence 0 is replay but not an accepted-record duplicate. UINT32_MAX cannot wrap to1 within a live broker. Disconnect retains high-water/latest sensor/counters; broker process restart resets nonpersistent state. TODO(P1): coordinate a sender process restart that restarts sequence at 1 while the broker stays alive; no implicit epoch, persistent ledger or disconnect reset is invented.

CLOCK_MONOTONIC is used throughout. Header send time and immutable sample acquisition time are separate; zero/future times are stale, exact age 500 ms passes, sample later than send is stale. Validate before subtraction. h.seq must equal rec.seq. Water0..10000 mm, risk0..4, quality low four bits are checked. No undocumented rain/flow/temp/humidity physical range is imposed. Fault flags do not waive numeric checks.

## Telemetry and subscription extensions

The additive 176-byte flood_telemetry_reply_t and 64-byte flood_subscribe_msg_t are defined in common/flood_msg.h. See P3_TELEMETRY_INTERFACE.md and P3_EVENT_INTERFACE.md for offsets, ownership, capacities and failure semantics. These are approved for P3 implementation, pending P4 production-client adoption, not a claim of a frozen agreement from P4.

Telemetry requests are header-only; the response includes the request's ACK, coherent sensor data/original sample timestamp, has_sensor, per-source sequences and uint64 counters. Before first data, has_sensor=0 means UNKNOWN. Successful queries count as accepted. Short reply capacity returns EMSGSIZE without committing sequence; ordinary rejected ACKs retain 8-byte ABI.

Only source SENSOR can send SENSOR/ALERT/HEARTBEAT; only TELEMETRY can query/subscribe. ACTUATE always reaches E_POLICY after preceding validation stages succeed. No actuator/harness privileges are granted. SENSOR is the only kind that can publish sensor_rec_t. ALERT/HEARTBEAT are policy-authorized bounded messages and advance source sequence after validation, but do not replace sensor state or confer actuator authority.

Subscriptions use an opaque registered/updateable event and live subscribing thread/connection. Eight slots, one per connection; pending notifications may coalesce to the latest water-mm value. The validated accepted sensor record is authoritative: P1's preceding `PULSE_ANOMALY` has no sample sequence, so a matching water level cannot safely correlate a hint to a particular record. P3 treats such pulses as bounded diagnostics only (500 ms expiry, cleared on disconnect); hints cannot authenticate, advance replay state, alter accepted state, trigger a notification, or suppress an escalation. The broker notifies on first accepted elevated state, severity increase (NORMAL<ADVISORY<WARNING<CRITICAL), DEGRADED entry, and recovery from DEGRADED into elevated severity. DEGRADED is separate health state, not severity 5. It does not notify on repeated/decreased severity, repeated DEGRADED, or recovery to NORMAL. Transition decisions follow accepted state commit order; delivery may lag/coalesce and is not exactly-once. Accepted broker state is not rolled back if `MsgDeliverEvent` fails. A sequence-bearing, reliable P1 pulse correlation remains a proposed cross-member interface change requiring P1 confirmation. P4 production adoption remains pending.

## Owner action table

|Owner|Required action|Current evidence / limit|
|---|---|---|
|P1|Agree coordinated sender sequence restart; address documented runtime-error fail-fast hook|Immutable adapter/CRC/token fixture, normal acceptance and actual broker-restart reconnect tested; sender-restart reset deliberately refused|
|P2 / integration owner|Review and approve integration of production safety files into main|origin/p2-actuator c37cbfc available; unmodified archive builds/runs with current P1/common/P3. P3 does not merge that member's unfinished/unapproved branch|
|P4|Provide telemetry/bridge/harness/dashboard and adopt exact snapshot/registered-event interfaces|No P4 branch/modules in latest fetched inventory. P3 test clients are not production substitutes|
|P1/P2/P4|Review stall_sampler latency semantics before deadline claims|Earlier broker-absent watchdog recovery recorded a real 505130803 ns latency/deadline miss; preserved below|
|Member with Momentics|Open retained .kev and capture actual System Profiler screenshot if needed|Valid trace and traceprinter output available; IDE not found on this laptop|

## Publication and evidence

Phases3â€“6 were independently tested and published to p3-broker/main only after relevant QNX regression. No force push, history rewrite, PR or AI co-author is used. Development continues on p3-broker. P3-owned Makefile/common/tests/docs changes do not replace member production code. Codex assistance must be disclosed in the group's academic AI declaration. Full three-process/dashboard L3 remains BLOCKED until the actual member dependencies are integrated. P3 independent PASS is not L3 PASS.

A 200-request test exposed 144 dropped broker audit rows with the default 256-entry logger. The broker uses 2048 bounded rows; other modules keep 256. The original failure is preserved at phase3/initial-concurrent-queue-overflow.txt; passing workloads require zero broker audit drops. No disk work was moved into state locks.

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

LOCK_REQ/LOCK_GOT/LOCK_REL come from P1 uplink. Stderr summaries are ACTUATOR_SUMMARY, ACTUATOR_EXEC_HIST_0.1 ms, WATCHDOG_SUMMARY and CPA_TEST_SUMMARY. Names containing WCET are existing event names; their observed measurements are not mathematically proven WCET. ClockCycles-based wake-to-output elapsed time can include preemption; do not relabel it as isolated CPU execution time.

### Existing stall hook and actual compatibility result

P1 sampler.c is_stall_window checks --scenario=stall_sampler and logical elapsed time [2 s,3 s). It skips both record publication and WD_SAMPLER kicks for that one-second window, then resumes automatically. P2 watchdog uses 250-ms ticks and two consecutive missed periods for HB_MISS/DEGRADED. P4 can use the existing startup CLI; a runtime stdin/IPC stall command remains REQUIRES MEMBER CONFIRMATION if later desired.

The unmodified P1/P2 branch binary was transferred using AES-256 and run on QNX for 6 seconds in resolution mode, seed 42, broker absent. Actual output showed HB_MISS sampler, YELLOW fail-safe, then heartbeats recovered and NORMAL. Fifty samples were recorded and shutdown succeeded. This verifies functional hook/watchdog compatibility only.

The same run reported one DEADLINE_MISS: latency_max_ns=505130803 on the DEGRADED transition using the old triggering sample. This limitation must be preserved and reviewed by P1/P2/P4; no deadline, logging field or P2 implementation was changed to hide it. Evidence: build/p3-verification/p2-supplement/stall.txt and stall.csv. No full L3 or all-deadlines-pass claim is made.

The exact P1/P2 source set was additionally linked with common/crc32.c, common/rt_util.c and common/tlog.c using C11/_QNX_SOURCE/Wall/Wextra/Werror. The build had no duplicate symbols or unresolved references, and a 2-second normal QNX smoke run exited successfully. Evidence: build/p3-verification/p2-supplement/build-with-common.txt and common-smoke.txt. This still uses an explicit test-only token, not an approved production token.
