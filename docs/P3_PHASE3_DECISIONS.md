# Phase 3 decisions after specification and code review

The latest instruction requires resolving questions already answered by the baseline rather than pausing all work. These rules use existing frozen fields; no additional wire ABI is introduced.

## Supported by the shared requirements / existing P1 code

- Requirements P3-04 fixes validation order and per-source seq > highest accepted. P1 starts sequences at 1 and preserves header seq equal to sample seq. Reject zero/old/equal sequences; no wraparound reset is introduced.
- Immutable sample_ts_ns is acquisition time; h.ts_ns is send time. P1 rejects zero/future samples and uses STALE_NS=500000000. Age exactly 500 ms passes; safe comparisons reject future/zero times before subtraction. A sample cannot occur after its send timestamp.
- Water level 0..10000 mm, risk 0..4 and the four defined quality bits are checked. No extra rain/flow/temp/humidity limits are invented. Known fault flags remain visible; a flag does not excuse a numeric out-of-range record. Explicit pad is initialized by senders but no new semantic range restriction on pad is imposed here.
- Source IDs and the exact access table are already defined. Source-token configuration is external; absent/zero configuration fails closed. Automated fixture values are not production defaults.

## Conservative implementation, without a new protocol extension

The private in-memory ledger retains seq across connection closes and updates only after the complete validation decision. A new broker process initializes a new ledger; persistent anti-replay across broker restart is not claimed. This is process-lifetime state, not a frozen epoch or storage ABI.

TODO(P1): confirm sender-restart recovery when sensor seq restarts at 1 while the broker remains alive. Until an epoch protocol is agreed, such data remains rejected rather than silently clearing replay protection. Continuing sensor seq across reconnect needs no new field.

## Genuinely pending member decisions

TODO(P4): approve telemetry snapshot/statistics reply and registered subscription payload ABI before adding production wire structures. Until implemented, policy-allowed operations may return transport ENOTSUP without advancing accepted state. ACTUATE still reaches E_POLICY after preceding validation succeeds.

P1/P4 must agree notification correlation for pulses sent before their corresponding sensor message and the final reconnect/subscription lifecycle. Independent sensor-path validation, access policy, audit and state tests can proceed now. CRC32 detects corruption; static tokens demonstrate source checking and are not cryptographic authentication.
