# Phase 2 - Basic QNX IPC broker handoff

## Scope and reproduction

Build with the existing SDP environment: make broker-basic broker-client. On Windows, make test-broker cross-compiles, deploys to the existing QNX target and runs bounded diagnostic acceptance tests. It uses the same existing SSH configuration/algorithms as Phase 1; QNX_TEST_TARGET can override the target address. Evidence is saved in ignored build/p3-verification/phase2. Run make test for common/P1 regression checks as well. Full make all remains blocked by missing validate/policy, P2 and P4 sources.

No shared frozen structures changed. Files added/updated are broker/broker.c, broker/test_protocol.h, broker/tests/ipc_smoke_client.c, broker/tests/run_broker_tests.py, Makefile and P3 integration/handoff documentation. No member production code was changed.

## Implemented lifecycle

name_attach(NULL, BROKER_NAME, 0) owns the channel and service registration. CLI accepts --mode=baseline|pi_only|resolution, --duration=1..3600, --seed=<uint32>, --scenario=<bounded name>, --log=<existing parent/new single directory>. Default resolution, duration 60, seed 42, normal scenario. Scenario/mode are recorded; no concurrency fault behavior is added here. SIGINT/SIGTERM request graceful exit. Main uses monotonic duration and joins workers before name_detach and final logger shutdown. Receives time out every 100 ms so idle workers observe shutdown without an externally triggerable stop pulse. Each accepted test delay is bounded to 100 ms. Duplicate registration fails without detaching another process's service.

## Request ownership and current restrictions

Each server has a private receive buffer on its stack. MsgReceive returns positive request IDs or zero for pulses. Native _IO_CONNECT receives EOK; too-short, truncated/oversized or malformed diagnostic messages get an appropriate MsgError; unknown types get ENOSYS. There is one terminal call per received request, owned by the worker that received it. A failed terminal call is counted, never retried with a second reply/error; unexpected terminal failures cause a failing broker exit.

The private diagnostic type (_IO_MAX+0x101) is not a new production message kind. It is disabled unless --test-handshake is supplied. It returns nonce, worker ID and measured receive policy/priority, with an optional capped diagnostic delay for overlap tests. It stores no sensor state and bypasses no future security checks. Frozen flood message types always receive E_POLICY (or a transport error if reply capacity is too small). No data is marked accepted or validated. Do not use this Phase 2 binary as a completed security gateway.

Kernel disconnect pulses detach the scoid and are audited. Unblock pulses are recorded but never issue a competing terminal operation: there are no deferred requests in Phase 2, and the original owner finishes immediate work or its bounded diagnostic delay. Later deferred/subscription work requires explicit synchronized request ownership and pending-unblock checks before changing this design. Application pulses are audited only, with no shutdown, state update or event forwarding authority. Registered event subscriptions and full disconnect state cleanup belong to later phases.

## Thread and priority verification

Two explicit FIFO server threads start at nominal priority 25 on the same name_attach channel; no FIXED_PRIORITY flag and no post-receive priority reset is applied. Actual scheduling policy/priority is read after MsgReceive and stored in MSG_RX notes before any reply; values are not inferred from client arguments. QNX may boost server threads when higher-priority traffic arrives, so mixed concurrent workloads need not show every lower client priority unchanged.

Official references: [QNX message priority inheritance](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html) and [QNX unblock handling](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.resmgr/topic/signals_HANDLING_UNBLOCKING.html). Native priority inheritance persists after reply until changed by later traffic or explicit scheduling calls.

## Actual QNX acceptance

- Service visible at /dev/name/local/flood_broker and absent after bounded duration and SIGTERM exit.
- Duplicate registration fails with File exists; invalid duration/mode fail.
- Both workers report FIFO policy 1, priority 25 on startup. pidin shows two receiver threads blocked on channel 1.
- Sequential client priority 15 -> actual server priority 15; client priority 10 -> actual server priority 10, both policy 1.
- Four concurrent clients each perform 50 delayed handshakes with nonce verification. max_active=2 demonstrates overlapping requests. No hangs, corrupt nonce replies or duplicate terminal completions observed.
- Transport tests cover explicit _IO_CONNECT, zero/one-byte and truncated messages, oversized messages, unknown types, bad diagnostic version/delay, insufficient reply capacity and unsupported sensor request rejection.
- Default diagnostic-disabled mode rejects the handshake with ENOSYS.
- Broker CSV independently parsed to verify request-count and measured worker/policy fields, plus disconnect audit. Queue drop counts and terminal failures must be zero for this acceptance workload.

These tests establish P3-01, P3-02, P3-03 and basic P3-06 request lifecycle only. Security pipeline, tokens/CRC acceptance, replay state, policy, telemetry statistics, subscription delivery, 60-second production load and full-system safety acceptance are NOT TESTED here. Open ABI/token decisions remain in INTEGRATION_CONTRACTS.md. Later implementation can proceed with the supplied next-phase instruction; freeze unspecified production protocol extensions only after group confirmation.

## Assistance

Codex assisted implementation, QNX execution, regression tests and documentation. Actual terminal/CSV files are local ignored evidence, not invented report results.
