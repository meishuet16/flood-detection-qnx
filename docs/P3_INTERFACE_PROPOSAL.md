# Proposed additional IPC interfaces — NOT FROZEN

The shared pack section 3.2 defines the sensor/header/reply ABI exactly. common/flood_msg.h implements only those frozen contracts.

For group review before broker/telemetry implementation:
- Telemetry request: header only, len=0. Propose reply prefix flood_reply_t followed by a versioned snapshot with latest record, validity/source metadata, accepted total, eight rejection counters, duplicate/out-of-order counts, and monotonic snapshot timestamp. Agree exact types, offsets, maximum source slots and semantics before adding C definitions.
- Subscription: propose header plus registered opaque struct sigevent handle. Confirm MsgRegisterEvent/MsgDeliverEvent lifecycle and connection ownership on SDP 8.0; do not transmit an unregistered event. Agree reply and cancellation semantics first.
- Counters: propose uint64_t counters, increment accepted only after all validation succeeds; rejected requests never advance highest accepted sequence or replace state. Define duplicate versus older sequence counts separately.
- Reconnect: decide whether sequence state persists across connection teardown per source; preventing replay across reconnect conflicts with blindly resetting source state. Decide source identity binding before implementation.

These proposals are not approved wire structures. No telemetry/subscription ABI is exported yet.
