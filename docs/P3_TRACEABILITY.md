# P3 traceability: current verified scope, incomplete acceptance

Date: 2026-12-07. Current local p3-broker HEAD: 8b08886. Published main: 331124f (Phase 2). Phase 3 milestones 3.2-3.4 and production Phase 4/5 are not implemented. Pending protocol proposals require group confirmation. This is an evidence inventory, not Phase 6 acceptance or a completed demo.

Evidence paths below are relative to the repository. Historical QNX output has been inspected, not rerun or represented as fresh Phase 6 measurements. No timing numbers or PASS results were invented.

| Requirement | Implementation / function | Test / expected behavior | Actual observed behavior | Status | Evidence path | Commit |
|---|---|---|---|---|---|---|
| P3-01 service registration | broker/broker.c main/options/stop_signal | Service path visible; bounded exit removes registration | Registration visible, duration/SIGTERM cleanup passed; duplicate registration failed correctly | PASS | build/p3-verification/phase2/acceptance.txt; disabled-and-signal.txt | 49a46ce / af7b697 |
| P3-02 native receive/reply | broker/broker.c server/finish | Positive rcvid requests, zero pulses, CONNECT EOK, bounded malformed transport handling | Native diagnostic requests and explicit CONNECT passed; malformed transport errors matched | PASS | build/p3-verification/phase2/acceptance.txt | 429462f / af7b697 |
| P3-03 two-server pool | broker/broker.c main/server | Two FIFO-25 workers, shared channel, actual inherited priorities | Startup 25/FIFO for both; sequential client 15/10 observed server 15/10; max_active=2 in 200 diagnostic handshakes | PASS | build/p3-verification/phase2/acceptance.txt; broker.csv | af7b697 |
| P3-04 nine-stage security pipeline | broker/validate.c broker_validate_structure | Required stage order, all rejects, actual received lengths | Stages 1-4 pass independently, including real 64/300-byte truncation; helper is not yet wired into production broker pipeline | PARTIAL | build/p3-verification/phase3/structure.txt | 8b08886 |
| P3-05 access policy and peer audit | Not implemented | Exact source/kind policy, ACTUATE E_POLICY, ConnectClientInfo PID/UID audit | Phase 2 rejects all flood requests; this is not a security policy implementation | BLOCKED | docs/P3_PHASE3_DECISIONS.md; broker/broker.c | No completed implementation commit |
| P3-06 exactly one security reply | broker/broker.c finish/server (basic ownership only) | Validated acceptance/rejection exactly once, stress and timeout-safe | 206 diagnostic/application-rejection replies, 16 transport errors, zero terminal failures in Phase 2 workload; full security/timeout acceptance missing | PARTIAL | build/p3-verification/phase2/acceptance.txt | 429462f / af7b697 |
| P3-07 accepted state/statistics | Not implemented | Atomic accepted state, reject counters, consistent telemetry snapshot | No production accepted sensor state or snapshot ABI is frozen | BLOCKED | build/p3-verification/phase4/TELEMETRY_CONTRACT_PROPOSAL.md | No implementation commit |
| P3-08 registered notifications | Production subscription not implemented | Authenticated connection/state-bound registered anomaly events | Isolated API probe delivered 2345 mm after reply; client exit caused ESRCH. Not production broker/P4 integration | BLOCKED | build/p3-verification/phase5/event-api-probe.txt; SUBSCRIPTION_CONTRACT_PROPOSAL.md | No production implementation commit |
| P3-09 disconnect/unblock cleanup | broker/broker.c server (basic disconnect only) | Subscription cleanup, no unrelated state erasure, replay retained, safe pending-request unblock | Kernel disconnect is audited/detached; Phase 2 unblock only logs and leaves bounded immediate request ownership to receiver. Full pending-request cleanup missing | PARTIAL | docs/P3_PHASE2_HANDOFF.md; build/p3-verification/phase2/broker.csv | 429462f / af7b697 |
| P3-10 rejection audit | broker/broker.c audit (transport diagnostics only) | MSG_RX/MSG_OK/MSG_REJ with source/seq/reason/code and peer identity | Actual receive worker/priority CSV exists; full security audit is not implemented | BLOCKED | build/p3-verification/phase2/broker.csv | No full audit implementation commit |
| P3-11 complete test client | broker/tests/ipc_smoke_client.c and test_validate.c (partial clients) | Every reject isolated, telemetry/subscription/recovery, nonzero failure exits | Diagnostic IPC and first structural codes tested; complete eight-code security client does not exist yet | PARTIAL | build/p3-verification/phase2/acceptance.txt; phase3/structure.txt | af7b697 / 8b08886 |

## Phase 6 tests queued, not executed

1. Full acceptance client after Phase 3-5 implementation and protocol confirmation: every case prints expected/actual/PASS/FAIL and fails process exit on mismatch.
2. Bounded two-client and mixed sensor/telemetry race tests; duplicate/older records; coherent snapshots; no accepted-state replacement from rejection.
3. 200 telemetry requests within one measured second (NOT equivalent to the already completed 200 delayed diagnostic handshakes).
4. Terminate only owned subscriber/test processes; verify cleanup, service availability, broker restart and reconnect.
5. At least one full 60-second production broker run with counts, timeouts and unexpected-failure accounting. This has NOT been run.
6. Timing: normal declared arrival bound 10/s; separately label burst/fault load. Distinguish per-thread CPU consumed, server elapsed processing, client response and lock wait. Retain individual samples, sample count, min/mean/P95/P99/max and violations of 3-ms CPU budget / 30-ms response deadline. Do not infer actuator 20-ms acceptance from broker timing.
7. Capture actual application .kev, preserve raw trace, and attempt Momentics screenshots if available. No Phase 6 application trace or screenshot has been captured.

## Demo readiness

Current independently reproducible demo is limited to make test-broker (Phase 2 diagnostics) and make security-structure plus manual QNX execution (Phase 3 stages 1-4). It cannot demonstrate complete P3 acceptance. Final demo must be prepared after the remaining implementation passes.

## Blocker and publication

Required decisions remain in docs/P3_PHASE3_DECISIONS.md and the Phase 4/5 proposals under build/p3-verification. No confirmation was supplied by queuing later phases. The workflow explicitly requires group agreement for unspecified protocol choices. No incomplete Phase 3/4/5/6 work was merged or pushed to main. Stop dependent implementation until confirmation; then continue sequentially without re-requesting ordinary commit/merge/push approval.

## Phase 7 branch compatibility observation

The unmodified origin/p2-actuator c37cbfc sensor_node tree was extracted with git archive into ignored build/p3-verification/phase7/p2-source-review. It compiled against current common headers with QNX x86_64 C11 and Wall/Wextra/Werror. The token definition was explicitly test-only, not a production agreement.

Actual QNX flash run: resolution, seed 42, 3 seconds, one vCPU, 1 GiB, no broker service. Thirty samples were generated; local CRITICAL at seq 12 / 2603 mm turned pump ON, siren RED and gate CLOSED. One actuator event reported 25086 ns latency and zero misses. Shutdown completed normally. This is a short compatibility/local-safety observation, not a deadline guarantee or L3 acceptance.

Evidence: build/p3-verification/phase7/p1-p2-build.txt, p1-p2-flash.txt and p1-p2-sensor.csv. P4 branch/modules were absent from the current fetched inventory. Member sources and branches were not modified. Phase 7 remains incomplete until the preceding production phases pass.

## P2 supplement verification

All 28 section-3.3 constants plus run_mode_t and all four independent/header-order pulse cases passed on QNX. Current test runners and deployment use verified AES-256/hmac-sha2-256 options. Eleven common/header tests and diagnostic broker regression passed.

The existing unmodified P1/P2 stall_sampler startup hook triggered sampler HB_MISS, YELLOW fail-safe and recovery in a 6-second QNX run. The same run reported one deadline miss, latency_max_ns=505130803; functional recovery must not be reported as complete timing acceptance. See INTEGRATION_CONTRACTS.md and build/p3-verification/p2-supplement for raw output/CSV and exact P2 event mapping. P1's missing prompt runtime-error exit remains a documented owner dependency.
