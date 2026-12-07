# P3 Final Independent Handoff

## Final status

P3's independently actionable implementation is complete on the p3-broker branch and verified on actual QNX 8.0 x86_64. The precise verdict is **P3 IMPLEMENTATION COMPLETE — SPECIFIC VERIFICATION LIMITATIONS REMAIN**.

P3 implements the native IPC broker, ordered security validation, source tokens, atomic replay/state updates, telemetry snapshots, registered events, disconnect/unblock recovery, audit logging and P3-owned acceptance clients. A P3 diagnostic monitor displays actual broker data over native QNX IPC.

P3-05 remains partial: ALERT and HEARTBEAT are authorized by source policy but return temporary ENOTSUP because the shared application payload and semantics were never specified. Full production P4 integration is not verified. These limitations are explicit; neither is reported as a P3 pass.

## Verified implementation

- Two FIFO server threads at nominal priority 25 share one QNX channel and use native receive-side priority inheritance.
- The broker registers /dev/name/local/flood_broker and shuts down cleanly.
- Security checks preserve the required order; all eight application rejection codes were exercised on QNX.
- Accepted source sequences are atomic, source-wide and retained across ordinary disconnect/reconnect. Rejected messages do not advance the high-water state. Sequence zero is E_REPLAY but not counted as a duplicate. The current ledger is in memory and resets at broker restart.
- Header and sample timestamps use CLOCK_MONOTONIC. Zero/future timestamps are rejected; exactly 500 ms is accepted. Water range, risk and the four P1 quality bits are checked. No undocumented rain/flow/temperature/humidity ranges were added.
- Telemetry request is 32 bytes; response is 176 bytes. Compile-time x86_64 size and every documented field-offset assertion are in common/flood_msg.h. Ordinary ACK and application rejection remain 8 bytes.
- Subscription request is 64 bytes. P3 event slots are bounded, notification is asynchronous/coalescing, and disconnect/replacement/reuse/shutdown lifecycles were tested.
- A controlled MsgReply failure after an accepted transaction leaves the accepted state committed; retrying the same sequence returns E_REPLAY.
- The state lock protects sequence check, counters and record/snapshot copying. IPC, CRC, clock calls and logging happen outside the state lock.

CRC32 detects accidental corruption, not a cryptographic forgery. Static tokens are demonstration-only authentication. No real production token is stored in the repository.

## Final QNX evidence

Final acceptance on the QNX VM: 600 requests over 60.000564539 s (540 sensor, 60 telemetry); 600 successful replies; zero application rejects, timeouts, unexpected failures, terminal failures, logger drops or observed 3 ms CPU / 30 ms response budget violations. Received client priorities were sensor 15 and telemetry 10. See docs/P3_TIMING_VERIFICATION.md for exact quantiles and trace boundaries.

The actual standalone P3 demo started the broker, verified its service path, connected the P3 monitor and displayed NO DATA (no sensor producer was running). It accepted seven telemetry queries, had zero transport/rejection errors, shut both processes down with exit status 0 and removed service registration.

The final P1/P2/P3 QNX integration used main 61bdc81 with P2 PR #3 merged. It showed normal data, a flood-rise risk transition, the 2603 mm asynchronous anomaly event, STALE DATA after input stopped, 15 broker E_REPLAY rejections in CP-B, 30 E_RANGE rejections for 11000 mm, watchdog recovery and coordinated broker restart/reconnect. Mode A and tested Mode B work. Full Mode C, L3 and L4 do not pass yet.

## Known limitations and owners

- **P1:** actual current main sensor-node source was tested. Keep the sender sequence monotonic across ordinary reconnects; coordinate a broker restart if the sender is restarted and resets sequence to 1. Agree shared production demonstration-token values outside source control.
- **P2:** source revision b56aa9e is now merged into main through PR #3 and was exercised unchanged in the final QNX integration run. No P2 source edit is pending from P3.
- **P4:** source revision 7ff2e63 is available on main through PR #4, but QNX make all fails in telemetry.c (AF_INET undeclared; unused risk_from_level under -Werror). Fix the build, confirm telemetry/event interface adoption, preserve the original sensor sample timestamp, render NO DATA/STALE DATA/current data, and run the real production bridge/dashboard against the broker.
- **Group integration owner:** assign an owner for final Mode C L3 acceptance, full L4 experiments/analysis, combined evidence/video and submission. The short CP-A/CP-B checks here are not full experiments.

## Source and evidence

Tested integrated candidate SHA: c7c89a7989e05888c9d3fc278ee54780547ba083 (includes origin/main 61bdc81). The P3 implementation code was unchanged from 484570013ac9f330c810b725771d80d7d13dd15b. Source branch: p3-broker. Raw QNX traces, CSVs, test logs and source-revision manifests are in the ignored build/p3-verification directory and are not part of the repository. The final commits and remote publication status are recorded in the completion message and P3_TEAM_HANDOFF.md.
