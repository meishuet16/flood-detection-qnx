# Phase 3 protocol decisions - awaiting group confirmation

Existing frozen structures remain unchanged. Stage 1-4 structural validation is independently implemented and tested. The following are proposals, not an approved production contract. Later dependent implementation is paused for group confirmation.

1. Sequence starts at 1. Track the highest fully accepted seq per src_id across reconnect; rejected requests never advance state. Broker process restart resets volatile state. uint32 sequences do not wrap; sender restarts require coordinated broker restart. Atomically recheck and commit seq/latest record after all validation stages to prevent two receiver threads from accepting an old snapshot over a new one.
2. Timestamp zero/future is E_STALE; age exactly 500 ms is accepted. Sensor sample_ts_ns must not exceed header send timestamp. Sensor h.seq must equal rec.seq; mismatch is E_RANGE at stage 8. Do not update sender-created timestamps.
3. Sensor level is 0..10000 mm inclusive; risk 0..4; quality may contain only the four documented bits; outgoing explicit pad is zero. Do not invent physical limits for rain/flow/temp/humidity. Preserve documented fault flags as data; do not filter ground-truth injected-noise bits to evade a real numeric range check.
4. Keep FLOOD_TOKEN_* externally configured with no production defaults; automated tests use labelled independent fixture values. Actual group token selection remains outside Git.
5. No new ALERT/HEARTBEAT/TELEMETRY_REQ/SUBSCRIBE payload layout is frozen in Phase 3. After generic validation and policy, unsupported allowed operations return transport ENOTSUP without advancing accepted/replay state. Otherwise-valid ACTUATE returns E_POLICY. Sensor acceptance is the only new application state transition in this phase.

The request explicitly requires agreement for unspecified behavior. These proposals were presented to the user for group confirmation. Do not infer agreement from elapsed time or from general authorization to develop.

CRC32 detects accidental corruption; a static demonstration token is not cryptographic authentication. Malformed tests stay within the local QNX SIL.
