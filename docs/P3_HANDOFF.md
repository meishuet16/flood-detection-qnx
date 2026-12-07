# P3 independent implementation and handoff

P3 Phases3â€“6 are implemented and independently verified on actual QNX 8.0. Phase7 has exercised available real P1/P2/P3 code in an isolated archive. Full production L3 remains blocked by the member dependencies below. This handoff does not attribute interface approval to P1/P4, replace their modules or claim an integrated actuator deadline guarantee.

## Implementation

Two FIFO server threads share one name_attach channel; both start nominal 25 and preserve QNX native receive-side inheritance. Production SENSOR messages use the frozen64-byte ABI and unchanged8-byte ACK. Validation order is minimum header â†’ type/version â†’ exact actual/declaration lengths â†’ CRC32 â†’ source/token â†’ atomic sequence â†’ timestamp freshness â†’ sensor ranges â†’ access policy. info.msglen/srcmsglen distinguish copied bytes from truncated source messages. Only a completely accepted record updates high-water/latest sensor state. No IPC, logging, formatting or disk work occurs under the application state mutex.

|Status|Code|Meaning|
|---|---:|---|
|E_VERSION|-1|Wrong flood type/version|
|E_LEN|-2|Short header, inconsistent/truncated length, wrong fixed payload size|
|E_CRC|-3|Received bytes fail CRC32|
|E_TOKEN|-4|Unknown source or absent/mismatched demonstration token|
|E_REPLAY|-5|Sequence equal to or below highest accepted for source|
|E_STALE|-6|Zero/future/older-than500ms header or sensor timestamp; sample after send|
|E_RANGE|-7|Water/risk/quality/immutable sequence mismatch|
|E_POLICY|-8|Source lacks privilege; ACTUATE forbidden|

The exact policy is SENSORâ†’SENSOR/ALERT/HEARTBEAT; TELEMETRYâ†’TELEMETRY_REQ/SUBSCRIBE. No other source gains privileges. A valid ACTUATE reaches E_POLICY after earlier checks. CRC32 is corruption detection; the static token is demonstration-only authentication. Data encryption, a cryptographic MAC and persistent replay epochs are not claimed.

Ordinary validation failures use MsgReply with the negative status,seq_ack=0. Transport-only errors use MsgError (for example ENOSYS/EMSGSIZE/ENOSPC). A receiving worker uniquely owns terminal completion. UNBLOCK pulse receivers do not reply; the owner checks MsgInfo flags. Expected departed-client errors are recorded without double replies or process crashes. A disconnect removes only its subscription/hints and ConnectDetach's its scoid; accepted source state survives.

## P4 interface package

Include common/flood_msg.h. MSG_TELEMETRY_REQ is a header-only 32-byte request and success returns flood_telemetry_reply_t 176 bytes. MSG_SUBSCRIBE is flood_subscribe_msg_t 64 bytes with a registered opaque sigevent 32-byte payload. Full offsets/ownership/error semantics are in P3_TELEMETRY_INTERFACE.md and P3_EVENT_INTERFACE.md. These extensions are the requester-approved P3 baseline, pending actual P4 client adoption. Ordinary ACK ABI remains8 bytes.

Snapshot includes has_sensor, original sensor sample timestamp/sequence/water/risk, per-source high-water, accepted/rejected/per-code counts and duplicate/old counts. It includes the current successful query in accepted. has_sensor=0 means UNKNOWN. Event slots are bounded at 8; clients must register an updateable PULSE_ANOMALY event with this server connection, retain their subscribing thread/channel/connection and unregister on teardown. Pulse value is water level in millimetres. Pending notifications coalesce; consumers query the coherent snapshot when needed. P3 does not implement P4's production client, bridge, dashboard or experiment harness.

## Reproduce and inspect

Follow SETUP.md. make test runs all common/P3 functional suites on QNX. make acceptance additionally measures 600 requests over at least 60 seconds and captures/parses a real kernel trace. make test-integration fetches/archive-checks the current member sources and verifies actual P1/P2/P3 paths without merging them. Test clients and malformed messages are confined to this local SIL prototype. Each suite starts a fresh bounded broker; sequence/state preconditions are deliberate.

P3_TRACEABILITY.md maps P3-01..11 to implementation functions, actual tests, statuses, raw paths and functional commits. P3_TIMING_VERIFICATION.md distinguishes CPU/elapsed/client/lock observations and gives all quantiles. P3_INTEGRATION_RESULTS.md separates actual production P1/P2/P3 results from P3-owned probes and missing P4. P3_DEMO.md gives the 90-second procedure. Report-ready text and verified source links are in P3_REPORT_NOTES.md; the group report itself was not edited.

## Remaining owner dependencies and limits

- P2 safety sources are available on origin/p2-actuator c37cbfc but absent from main. Their unchanged archive builds/runs; review/approve their integration separately rather than silently merging another member's work.
- P4 branch, telemetry/bridge/harness/dashboard are absent in the latest fetched inventory. Full make all fails explicitly. No three-process/dashboard L3 PASS is claimed.
- P1 must coordinate sender process restart when sequence restarts at 1 while broker stays alive, and its previously documented runtime-error fail-fast behavior. Reconnect itself retains replay history; broker restart resets in-memory state. Group production token values and P4 ABI adoption remain handoffs.
- Initial standalone timing:600 successful replies, no timeout or observed CPU/response deadline violation. Observed maxima are not WCET proofs. Earlier P1/P2 stall_sampler functional recovery included a 505130803 ns actuator deadline miss; it remains recorded.
- Momentics was not found on this laptop. Actual .kev and traceprinter application events are retained; System Profiler screenshot is blocked by missing IDE. GUI screenshots have not been fabricated.

All development uses p3-broker with small [P3] commits; completed compatible phases were regression-tested, merged and pushed to main under requester authorization. No PR, force push, AI co-author or unrelated member source change is part of this work.
