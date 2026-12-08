# P3 registered events and P1 anomaly correlation

Status: requester-approved P1/P3 compatibility behavior is implemented and tested on the p3-broker candidate; P4 production-client adoption remains pending. This is native QNX 8.0 x86_64 IPC.

## Subscription ABI and delivery

flood_subscribe_msg_t remains 64 bytes: flood_hdr_t at offset 0 and struct sigevent at offset 32. The request is MSG_SUBSCRIBE, source SRC_TELEMETRY, payload length 32, configured token, fresh monotonic timestamp, source-wide increasing sequence, and CRC over header bytes 0..27 plus all 32 opaque event bytes. The ordinary ACK remains 8 bytes. The broker supports eight independent server-side connections; a valid later subscription replaces that connection's slot when no delivery is in flight. A ninth independent connection gets transport ENOSPC without committing its sequence.

A subscriber creates a receive channel and pulse connection, registers an updateable SIGEV_PULSE_INIT event using PULSE_ANOMALY with MsgRegisterEvent/SIGEV_MAKE_UPDATEABLE, and sends the opaque handle on its live broker connection. It receives with MsgReceivePulse without polling and calls MsgUnregisterEvent before orderly teardown. Keep the subscribing thread, broker connection and receive channel alive. Never use SIGEV_NONE, SIGEV_ANY or disable registered-event enforcement. QNX validates the registered handle identity; copying a raw sigevent does not grant delivery rights.

The broker replies once to MSG_SUBSCRIBE and saves the live subscription context; the later MsgDeliverEvent is not a second reply. Accepted-state validation and transition selection are serialized before pending notification work is queued. A delivery thread copies that context under its bounded priority-inheritance mutex, releases the mutex, then calls MsgDeliverEvent. It performs no IPC or logging while holding the event mutex or broker state lock. Generation tracking prevents an old failed event from deleting a replacement. Delivery errors caused by a departed/revoked client remove only the matching generation.

QNX testing exposed a same-connection replacement hazard when MsgDeliverEvent was already in flight: a late event tied to the old registration could arrive at the replacement event endpoint. The broker now returns transport EBUSY before changing subscription or source sequence state while that connection has an in-flight delivery. Keep the registered event handle stable, receive the pending pulse, then retry the same sequence with a refreshed timestamp/CRC. The test verified that EBUSY did not increment accepted/rejected counts or advance high-water. For changing the event destination while an old notification is in flight, use a genuinely distinct broker connection/scoid and keep the old event endpoint alive until its delivery finishes; do not assume a second name_open in the same process creates a new server-side connection. A QNX test using separate client processes observed distinct scoids and no cross-delivery. These are tested lifecycle rules for the P3 client; P4 production adoption remains pending.

The subscriber pulse value remains the water level in millimetres. Pending notifications coalesce to the latest millimetre value; delivery is not an unbounded or exactly-once event history.

## Accepted-state notifications

Only a fully validated and accepted MSG_SENSOR record can update risk-transition state. Notifications occur on the first accepted elevated state or DEGRADED state, an increase in severity (NORMAL < ADVISORY < WARNING < CRITICAL), later entry into DEGRADED, or recovery from DEGRADED into an elevated severity. Repeated or decreased severity, repeated DEGRADED, and recovery to NORMAL do not notify. DEGRADED is a separate health state, not a fifth severity level.

P1's rapid-rise or transition-to-CRITICAL anomaly can also notify, but only when a sequence-bearing marker matches the exact accepted record on the same QNX broker connection. A valid risk transition remains sufficient without an anomaly marker.

## Sequence-bearing P1 marker

The frozen header, sensor record, sensor message, ordinary ACK, sequence values and timestamps do not change. The IPC event contract adds PULSE_ANOMALY_SEQ; existing PULSE_ANOMALY remains the level-only diagnostic pulse. A level-only pulse never causes notification.

P1 fusion enqueues (seq, level_mm, sample_ts_ns) into a bounded 32-entry single-producer/single-consumer queue and makes no broker IPC. After uplink receives a successful ACK for that exact record, it sends the legacy level pulse and a companion pulse on the same broker connection. The companion sival_long packs ((uint64_t)seq << 32) | (uint32_t)level_mm; a compile-time assertion requires 64-bit long. P1 drops stale queued events, does not emit markers for rejected or replayed records, and clears accepted-sequence tracking when the broker connection closes. A pulse delivery failure closes that connection through the existing bounded retry path.

The broker keeps bounded 8-entry correlation, accepted-record and rejection windows. It accepts either arrival order within STALE_NS (500 ms), but triggers only for an exact (scoid, seq, level_mm) match. The pulse and accepted record each remain untrusted until that match. A level mismatch, sequence mismatch, different connection, stale candidate, invalid token, rejected record or a marker from a rejected sequence cannot create an event. Correlation and acceptance are bounded and expire; disconnect clears only that connection's entries.

If a replay rejection arrives before any accepted record for that connection and sequence, it removes a pending candidate and installs a short-lived rejection tombstone. If that sequence already has a fresh accepted record on the same connection, a later replay rejection cannot revoke it; a delayed marker may still match that previously accepted record. This preserves both arrival orders without allowing a rejected, never-accepted record to notify. Risk-transition and exact anomaly matches share per-record and per-subscriber deduplication, so a risk escalation plus marker produces at most one pending notification.

## QNX verification

make test-events runs on the existing QNX VM. The event client covers level-only pulse isolation, first elevated state, rapid rise of 200 mm with unchanged risk, risk escalation without markers, escalation-plus-marker deduplication, both marker/record arrival orders, reversed pulse-code order, mismatched sequence/connection, token and stale rejection, replay rejection, delayed marker for a prior accepted record, disconnect cleanup, the two-client duplicate-sequence race, recovery from and entry into DEGRADED, recovery to normal, repeated-risk suppression, replacement, eight-slot capacity and reuse after disconnect. Additional Phase 8 QNX tests gate delivery in flight, verify EBUSY/retry, replace through distinct live connections, kill the subscriber during MsgDeliverEvent, serve an unrelated smoke client, shut the broker down with a delivery in flight and recycle 128 subscriptions. The test reproduced QNX server-side scoid reuse across sequential connections; generation and cleanup tests passed with reuse. Client exit produced MsgDeliverEvent errno ESRCH and did not prevent another client from receiving a reply. The P1 fake-broker QNX test checks the two pulse payloads, stale drop and bounded queue overflow. The P1/P2/P3 integration probe checks that a real P1 flash event reaches a registered subscriber. These are P3-owned tests, not P4 production subscriber acceptance.

Evidence for the current run is under build/p3-verification/phase5/; the combined current-source/actual-P2 run is under build/p3-verification/phase8/.

## Connection and timeout recovery

Disconnect marks only its event slot closing, waits for an in-flight delivery without holding the broker state lock, then calls ConnectDetach outside the event mutex. It releases the disconnected connection's correlation, accepted-record and rejection cache entries. Global replay high-water, accepted sensor state and counters survive disconnect. No client connection can reset another source ledger.

P1 uplink.c retains its 100 ms SEND|REPLY timeout and approximately one-second reconnect delay. A QNX UNBLOCK pulse is only a cancellation hint: its receiver never replies to the request. The unique worker checks MsgInfo and _NTO_MI_UNBLOCK_REQ before its single terminal reply. A timeout racing after an accepted transaction does not roll back that transaction; a later same-sequence resend is E_REPLAY.

The registered-event lifecycle follows the installed QNX SDP 8.0 MsgRegisterEvent, MsgDeliverEvent, MsgUnregisterEvent and ConnectDetach documentation. The QNX event client verifies post-reply delivery, replacement, independent-connection capacity and disconnect cleanup on the existing VM. Delivery is asynchronous and bounded/coalescing; exactly-once delivery is not claimed.
