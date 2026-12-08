# P3 telemetry interface v1

Status: the requester-approved ABI is implemented and verified against the current P4 production client on QNX 8.0 x86_64. Production Mode C and Windows Dashboard checks used production broker, sensor_node and telemetry_genai_client binaries built from main revision 02b457d75e51c9261df205dfbc915c977c62bcb3. See the external P3 handoff package for raw QNX logs and the exact analyzer output.

## Request

Send exactly one 32-byte flood_hdr_t, kind MSG_TELEMETRY_REQ, source SRC_TELEMETRY, payload length zero, configured telemetry token, fresh CLOCK_MONOTONIC send timestamp and source-wide increasing sequence. CRC32 covers header bytes 0..27. Keep the sequence shared across all telemetry queries and subscription requests from this source. A reconnect does not reset it; the prototype's in-memory ledger resets when the broker process restarts.

## Reply ABI

common/flood_msg.h declares the 176-byte flood_telemetry_reply_t and compile-time size and offsetof assertions for every documented field. QNX 8.0 x86_64 qcc compiled the header and complete P3 acceptance suite after these assertions were added.

| Offset | Field | Type | Meaning |
|---:|---|---|---|
| 0 | reply | flood_reply_t (8 bytes) | Application status and request sequence ACK |
| 8 | snapshot_version | uint16_t | Interface version 1 |
| 10 | reserved0 | uint16_t | Zero |
| 12 | snapshot_bytes | uint32_t | 176 |
| 16 | snapshot_ts_ns | uint64_t | CLOCK_MONOTONIC time sampled immediately after coherent state copy |
| 24 | has_sensor | uint32_t | 1 after at least one valid sensor record has been accepted |
| 28 | reserved1 | uint32_t | Zero |
| 32 | latest_sensor | sensor_rec_t (32 bytes) | Latest accepted sample, including original sample timestamp |
| 64 | high_seq[4] | uint32_t[4] | Source high-water in SENSOR, ACTUATOR, TELEMETRY, HARNESS order |
| 80 | accepted | uint64_t | All successfully accepted implemented application requests, including telemetry |
| 88 | rejected | uint64_t | Application validation/policy rejections |
| 96 | rejected_by_code[8] | uint64_t[8] | E_VERSION through E_POLICY, in declaration order |
| 160 | duplicates | uint64_t | Valid equal sequence replay attempts after an accepted high-water exists |
| 168 | out_of_order | uint64_t | Valid lower sequence attempts |

The complete reply is zero-initialized, including reserved fields and padding. Ordinary application rejection retains the frozen 8-byte flood_reply_t. MsgSend returns transport success/failure (zero on success); the client reads reply status and response structure, not a byte count from MsgSend.

## Snapshot consistency and error handling

Validation, sequence check/update, application acceptance/rejection accounting and coherent snapshot copy are atomic under the state mutex. No IPC, clock query, CRC calculation, logging, formatting or disk I/O occurs while that state mutex is held. Insufficient successful-reply buffer capacity returns transport EMSGSIZE before state commit and does not advance the request sequence. An application security rejection returns an 8-byte negative-status ACK.

snapshot_ts_ns is sampled immediately after the coherent state copy; it is not the exact acquisition time of every field. latest_sensor.sample_ts_ns remains the sensor acquisition time. has_sensor means at least one valid sample has been accepted; it does not promise that the latest sample is fresh. A consumer should display NO DATA when has_sensor is zero, STALE DATA when sample age exceeds 500 ms, and CURRENT DATA otherwise. Exactly 500 ms remains fresh; zero and future timestamps are stale.

If MsgReply fails after acceptance, broker state remains committed and is not rolled back. Acceptance and client delivery are different facts. A same-sequence retry is E_REPLAY. A controlled QNX fault-injection test observed ESRCH after acceptance and confirmed this behavior.

## Shared validation and access policy

The frozen x86_64 layouts are a 32-byte header, 32-byte sensor record, 64-byte sensor message and 8-byte ordinary ACK. CRC-32/ISO-HDLC covers header bytes [0,28), followed by the exact payload bytes; the initial and final XOR values are 0xffffffff. CRC detects accidental corruption; it is not a cryptographic MAC. Outgoing message and reply structures are zero-initialized.

Each source has one strictly increasing high-water sequence shared across connections and message kinds. Rejected requests do not advance it. Equal sequence is a duplicate only after a valid sequence has already been accepted; an initial sequence of zero is rejected as E_REPLAY but is not counted as a duplicate. A lower sequence is out of order. UINT32_MAX cannot wrap to 1 while a broker remains live. Disconnect preserves sequence and sensor state. If a sender resets its sequence, coordinate a broker restart first; persistence across broker process restart is outside this prototype.

Validation uses CLOCK_MONOTONIC. Header send time and sample acquisition time are distinct. Zero and future timestamps are stale, exactly 500 ms is fresh, and sample time later than send time is stale. Check timestamp ordering before subtraction. For MSG_SENSOR, h.seq must equal rec.seq. Water level is 0 through 10000 mm, risk is 0 through 4, and the P1 quality bits are bit 0 stale, bit 1 out-of-range, bit 2 injected-noise and bit 3 missing. These four flags are accepted and preserved; bits above bit 3 are rejected. No undocumented rain, flow, temperature or humidity ranges are imposed.

## Access policy and reserved message types

The ACL allows SRC_SENSOR to send SENSOR, ALERT and HEARTBEAT; SRC_TELEMETRY may send TELEMETRY_REQ and SUBSCRIBE. ACTUATE is always prohibited and returns E_POLICY after higher-precedence validation succeeds. No extra source privileges are granted. SENSOR is the only operation that updates the accepted sensor record.

On 9 December 2026, P1 and P2 confirmed that MSG_ALERT and MSG_HEARTBEAT remain reserved for future use and require no broker application handlers. P1 anomaly delivery uses PULSE_ANOMALY and its sequence-bearing PULSE_ANOMALY_SEQ companion. P2 confirmed that heartbeat monitoring checks threads inside sensor_node through wd_kick() and atomic counters; it does not send broker heartbeats. P1's alarm and actuator path stays inside sensor_node and remains available if the broker or telemetry stops. The broker observes anomalies through the pulses and risk-bearing sensor records, and detects sensor-node disconnects through _PULSE_CODE_DISCONNECT. Neither member requires extra broker behavior for these message kinds.

The existing source permissions and message kinds remain unchanged. An otherwise valid, authorized MSG_ALERT or MSG_HEARTBEAT request returns transport ENOTSUP after ordered validation. It is logged as MSG_UNSUPPORTED, not accepted as an application request, and does not advance the source high-water sequence, accepted/rejected application counters, or latest sensor state. A request that already fails replay validation is still handled at that earlier validation stage. The P3-05 access-policy acceptance criteria are PASS: the specified ACL is enforced, ACTUATE returns E_POLICY, peer PID/UID audit data is recorded, and reserved requests retain ENOTSUP without committing accepted state.

## Production verification

The formal-duration production normal run used a 10-second warm-up and 60-second measurement on QNX. The analyzer found 600 measured sensor samples, 892 accepted requests at broker shutdown, zero rejected requests, zero queue drops and zero log drops. P4 sent 70 UDP packets with zero send failures. A complementary production lifecycle run showed NO DATA before P1 started, CURRENT DATA while P1 samples were fresh, and STALE DATA after the sensor stopped. The QNX P4 client registered its event and queried the full snapshot after an actual P1 flash anomaly.

P3 diagnostic monitor example:

~~~
p3_monitor --duration=30 --interval-ms=1000
~~~

This monitor is for P3-only diagnosis. Do not run it concurrently with P4 production telemetry because both use the SRC_TELEMETRY source-wide sequence. Production Dashboard and P4 acceptance results are summarized in docs/SETUP.md and the external integration evidence.

## Counter interpretation

accepted counts all successfully accepted implemented application requests, including telemetry requests and subscriptions; it is not the sensor sample count. BROKER_STATS and the telemetry snapshot are cumulative since broker start. host/analyze.py reports a measured-window delta only when pre-window and in-window counter snapshots are available; otherwise it reports the cumulative snapshot and labels the scope. QUEUE_FINAL describes the whole telemetry process and may occur after the measurement window; the analyzer labels it whole-run.
