# P3 Final Git Review

## Final pre-merge audit — 2026-12-08

P3 branch is pushed; see PR #5 for its current head. Full functional QNX tests used 3980fa97c5ae364c16b54bb9ce8a6ab01046d210. The only later source diff removes an extra blank line from the P3 reply-failure test runner; that targeted QNX test passed on source head 4d498aa. P3 PR #5 is open against main and is not merged. origin/main is 61bdc8148def24e998d05b8c43247bee226daf2d, an ancestor of p3-broker. P2 PR #3 and P4 PR #4 are already merged.

QNX SDP 8.0 x86_64: make test, test-security, test-telemetry, test-events, test-recovery, acceptance, test-integration and test-reply-failure passed. The long run handled 600 requests over 60.000332694 seconds (540 sensor, 60 telemetry), with zero failures, timeouts or response deadline violations. Actual timing is measured evidence, not a mathematical WCET proof.

The current make all gate fails under -Werror in P4-owned telemetry/telemetry.c: AF_INET is undeclared and risk_from_level is unused. A private-copy QNX compile probe passed after adding sys/socket.h and removing the unused helper; P4 source was not modified. P4 also needs to carry sample timestamp or QNX-computed age/freshness through UDP to the dashboard. Full production L3/L4 remain unpassed; P3-05 remains partial because ALERT/HEARTBEAT are temporary ENOTSUP pending payload semantics.

Requester approval of P4's interface baseline is recorded; P4 owner adoption remains pending. The manual-ack integration run logged 50 sampler records, but seq 50 had no FUSE/uplink event before shutdown; seq 1–49 received MSG_OK and the broker had zero rejects/timeouts. P1 shutdown drain is the remaining follow-up if 50/50 delivery is required.

Review date: 8 December 2026. Project branch for this work: p3-broker. The later final pre-merge instruction authorizes PR #5 and a PR-only main merge only after the full QNX acceptance gate passes.

## Identity and commit history

Repository-local and effective Git identity are both Loh Su Ting <lohsuting@graduate.utm.my>. The P3 commits reviewed for this final candidate have the same author and committer identity. No AI Co-authored-by trailers or AI collaborator commits were added. Other members' commit identities were not changed.

The final tested P3 implementation candidate is 3980fa97c5ae364c16b54bb9ce8a6ab01046d210, which synchronizes origin/main 61bdc81 after PR #3. The P3 implementation source remains 484570013ac9f330c810b725771d80d7d13dd15b. The four final functional commits in this pass were:

- 5d82310 — [P3] fix: complete broker requests when timing clocks fail
- aacb19a — [P3] tools: add standalone telemetry and event monitor
- 2287e29 — [P3] fix: assert every telemetry response field offset
- 4845700 — [P3] test: verify P1 range faults are rejected by broker

The final documentation update is a separate [P3] commit. Its resulting full SHA and remote p3-broker ref are recorded in the standalone P3_TEAM_HANDOFF.md.

## Change scope

The P3 branch changes the shared Makefile, broker/, P3-owned broker tests, common/flood_msg.h, and technical documentation. No P1, P2 or P4 production source files were modified. P2 production source was merged into main by PR #3 and synchronized unchanged to p3-broker; the integration runner tested the exact P2 source blobs in an isolated workspace. No generated QNX binaries, raw traces, private keys, SSH configuration or production token values are tracked.

The repository diff was checked for whitespace errors. P3-owned changes are committed on p3-broker only. No commit is made directly to main, no merge into main is performed, and no force push or history rewrite is used.

## Remote and branch handling

The final publication target is origin/p3-broker. The final remote SHA and push verification are documented in the standalone handoff package. origin/main was inspected before publication and remains outside the authorized change scope. PR #3 (P2) and PR #4 (P4) are both merged into main. P3 synchronized the main merge but did not merge either PR itself.

## Final publication update

The final PR workflow is authorized for this publication cycle. P3 PR #5 is open against main, not merged. All 55 reachable [P3]-prefixed commits were checked for author and committer identity; all match Loh Su Ting <lohsuting@graduate.utm.my>. GitHub attributed the pushed P3 commits to account Sheng554. No AI co-author trailer or collaborator was added. origin/main was not modified.
