# Available-Member Integration Results

Audit: 2026-12-08. This records actual source availability, native QNX runs and remaining production integration blockers. P3 was not permitted to merge or push main. Future P3 publication is restricted to p3-broker by the user's current instruction.

## Source snapshot and ownership

| Component | Tested source | Scope |
|---|---|---|
| P1 | origin/main d06ecb52b0be7337402fdabb09d28fad1bd533e1; P1 source blobs match the tested candidate. The newer origin/p1-sensor ebdff3a differs from main only in P1 handoff/traceability documentation. | Real sensor-node source, including sequence-correlated anomaly marker |
| P2 | origin/p2-actuator b56aa9ecc723b70fa64680cda55c6dfbb4481f14 | Six P2-owned files overlaid unchanged in an isolated worktree |
| P3 | Candidate cf4f56eec6bbfc71cb31c1adf85c32e07b815f01 for the saved integration run; production P3 runtime files are unchanged in the later test-only MsgReply-failure test commit | Broker and P3-owned probes |
| P4 | origin/p4-telemetry 7ff2e633fa2d911acc19739f87bdbade93fdfd31; its source files are now also present on main through PR #4 | Inventory, compatibility review and production build only; no complete QNX production P4 run |

Shared-file checks found no divergent conflicts across the 39 files checked against P2 or 88 files checked against P4. No P1/P2/P4 production source file was modified. The isolated QNX integration used disposable fixture tokens, not group production credentials.

## QNX integration observations

| Scenario | Actual result | Scope |
|---|---|---|
| Normal resolution, 3 s | 30 samples, 30 uplink acknowledgements, 30 broker acceptances, 0 rejects/timeouts | PASS native P1-to-P3 path |
| Flash resolution | 50 samples accepted; P3 registered subscriber received the actual 2603 mm anomaly; local CRITICAL seq 12 | PASS P1 sequence-correlated event compatibility |
| Manual-ack flash | 50 samples; 49 uplink acceptances; the final in-flight acknowledgement was absent at shutdown; no broker rejection | Observed boundary discrepancy, retained rather than hidden |
| Controlled CP-A smoke | 6 trials, 0 skips, priority-22 hog; maximum observed output latency 20,716 ns (20.716 us), no deadline misses | Short integration smoke only; not the required 60 s x 3 experiment |
| CP-B baseline | 30 P1 attempts, 15 accepted, 15 out-of-order attempts; 15 actual broker E_REPLAY audit rows | PASS count distinction; P1 attempts and broker rejections are separately measured |
| Flood-rise, 53 s | 530 samples, 530 uplink ACKs and broker acceptances, 0 rejects; required seq 1..520 had no gaps; advisory at seq 169, warning 337, critical 499 | PASS tested run; no actuator deadline misses recorded |
| Stall-sampler | seq 20-to-21 gap 1100.172421 ms; watchdog HB_MISS to first actuator OUTPUT 0.537246 ms; DEGRADED_OUT data age 505.639543 ms against a 500 ms stale bound; heartbeats recovered | Functional recovery observed. Data age is not actuator latency; no broad deadline-safe claim |
| P1 broker restart/reconnect | Two broker generations served the reconnecting P1 client; one disconnect, two reconnects; source sequence advanced on ordinary reconnect | PASS for tested path |
| Replay/reset | 30 records accepted; restarting P1 against the same live broker caused 30 E_REPLAY rejections; coordinated broker restart then accepted 30 new sequence-1 records | PASS prototype volatile-ledger coordination rule |
| Local safety without broker | Earlier unchanged P1/P2 flash run produced local CRITICAL and local actuation with broker absent | Existing evidence, not rerun in this Phase 8 snapshot |

The short CP-A and CP-B runs are compatibility observations, not complete statistical experiments. CP-A output latency is not broker latency. A prior P2 stall run showed 505.130803 ms under old logging that conflated data age and actuator latency. The latest P2 source logs DEGRADED_OUT data age separately; the fresh integration measurement reports 0.537246 ms from watchdog HB_MISS to first actuator output and separately reports 505.639543 ms sample age. Do not relabel either as a proven deadline or WCET.

Evidence is under build/p3-verification/phase8/: normal-resolution-normal-qnx.txt and CSVs; flash/manual-ack scenario files; baseline; cpa-controlled; flood-rise; stall-sampler; p1-broker-restart-reconnect-qnx.txt; p1-replay-coordinated-restart-qnx.txt; and integration-inventory.json.

## Production build and dashboard status

The production P4 files are available and P4 telemetry/dashboard sources are merged into origin/main via PR #4. In an isolated combined QNX x86_64 make all build with fixture tokens, source files were present and the host dashboard existed, but make all failed in P4-owned telemetry/telemetry.c:

- AF_INET was undeclared at parse_options (line 112 in the tested P4 source).
- risk_from_level was defined but unused; -Werror made it a build error (line 298).

No P4 source was changed by P3. The P4 smoke script uses a fake snapshot broker and is not evidence of production P3-to-P4 runtime interoperability.

The dashboard currently does not provide the required freshness distinction. The P4 row builder uses snapshot_ts_ns as row.ts_ns and omits latest_sensor.sample_ts_ns; the dashboard displays risk/level/counters but does not calculate NO DATA, STALE DATA and current data. P4 needs to carry the original sample timestamp and classify has_sensor=0 as NO DATA, age greater than 500 ms as STALE DATA, otherwise current data. has_sensor only means that at least one valid sensor sample has ever been accepted in the running broker.

P4 owner confirmation of the telemetry and subscription interface remains pending. Full production make all, broker + sensor + telemetry runtime, dashboard data flow, and production L3 are therefore BLOCKED. The P3-owned tests are not substitutes for P4 production modules.

## Re-run note

The last completed isolated QNX integration run passed the listed P1/P2/P3 scenarios. A follow-up make test attempt on 2026-12-08 failed before the first test ran: this shell did not have QNX_TEST_SSH_CONFIG / the documented pinned host alias and SSH returned Corrupted MAC using the direct fallback. Ping to the guest succeeded. No host keys were changed or bypassed. Rerun after restoring the configured, pinned QNX SSH alias. The integration script was updated to correctly report P4 source availability and the make all failure; the new reporting path has not yet been rerun on QNX.

## External review status

PR #3 (P2 sources) remains open with no GitHub reviews. The tested P2 source was compatible in the isolated QNX integration snapshot, but that is not owner approval or a published formal review. No merge or main push is performed here. Review URL: https://github.com/meishuet16/flood-detection-qnx/pull/3.
