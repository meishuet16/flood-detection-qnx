# P3 telemetry interface v1

Status: this is the requester-approved P3 interface baseline. Current P4 source reads the shared snapshot and uses the subscription path, but its production build and end-to-end dashboard behavior remain unverified.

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

snapshot_ts_ns is sampled immediately after the coherent state copy; it is not the exact acquisition time of every field. latest_sensor.sample_ts_ns remains the sensor acquisition time. has_sensor means at least one valid sample has been accepted; it does not promise that the latest sample is fresh. A consumer should display NO DATA when has_sensor is zero, STALE DATA when sample age exceeds 500 ms, and otherwise current data. Exactly 500 ms remains fresh; zero and future timestamps are stale.

If MsgReply fails after acceptance, broker state remains committed and is not rolled back. Acceptance and client delivery are different facts. A same-sequence retry is E_REPLAY. A controlled QNX fault-injection test observed ESRCH after acceptance and confirmed this behavior.

## Example and measured verification

P3 diagnostic monitor example on the configured QNX target:

~~~sh
p3_monitor --duration=30 --interval-ms=1000
~~~

The monitor uses the native broker service, increments a shared source-wide telemetry sequence, registers and receives the anomaly event on its live connection, and prints actual data/freshness/counters. It is a P3 diagnostic utility, not P4's production client or dashboard.

In the recorded QNX run, 200 telemetry queries completed in 5,946,177 ns; a later acceptance run also passed its concurrent 200-query snapshot check. These are measured runs, not WCET guarantees. The P3 monitor received the P1 flash anomaly at 2603 mm. P4 source currently timestamps rows with snapshot_ts_ns and does not forward latest_sensor.sample_ts_ns or an explicit freshness state through UDP; full bridge/dashboard verification remains outstanding.
