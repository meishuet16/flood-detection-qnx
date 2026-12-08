# Available-Member Integration Results

## Final pre-merge audit — 2026-12-08

P3 branch is pushed; see PR #5 for its current head. Full functional QNX tests used 3980fa97c5ae364c16b54bb9ce8a6ab01046d210. The only later source diff removes an extra blank line from the P3 reply-failure test runner; that targeted QNX test passed on source head 4d498aa. P3 PR #5 is open against main and is not merged. origin/main is 61bdc8148def24e998d05b8c43247bee226daf2d, an ancestor of p3-broker. P2 PR #3 and P4 PR #4 are already merged.

QNX SDP 8.0 x86_64: make test, test-security, test-telemetry, test-events, test-recovery, acceptance, test-integration and test-reply-failure passed. The long run handled 600 requests over 60.000332694 seconds (540 sensor, 60 telemetry), with zero failures, timeouts or response deadline violations. Actual timing is measured evidence, not a mathematical WCET proof.

The current make all gate fails under -Werror in P4-owned telemetry/telemetry.c: AF_INET is undeclared and risk_from_level is unused. A private-copy QNX compile probe passed after adding sys/socket.h and removing the unused helper; P4 source was not modified. P4 also needs to carry sample timestamp or QNX-computed age/freshness through UDP to the dashboard. Full production L3/L4 remain unpassed; P3-05 remains partial because ALERT/HEARTBEAT are temporary ENOTSUP pending payload semantics.

Requester approval of P4's interface baseline is recorded; P4 owner adoption remains pending. The manual-ack integration run logged 50 sampler records, but seq 50 had no FUSE/uplink event before shutdown; seq 1–49 received MSG_OK and the broker had zero rejects/timeouts. P1 shutdown drain is the remaining follow-up if 50/50 delivery is required.

Audit date: 8 December 2026. This document distinguishes P3 verification from full production L3/L4 acceptance.

## Exact source revisions

| Component | Tested revision | Use |
|---|---|---|
| P1 | origin/main 61bdc8148def24e998d05b8c43247bee226daf2d (includes the unchanged P1 source and P2 merged by PR #3); origin/p1-sensor ebdff3a27b964de8e26f81e94eed3a36f7ee566b has documentation-only updates relative to the tested P1 files | Actual sensor_node and uplink |
| P2 | origin/main PR #3 merge; source commit b56aa9ecc723b70fa64680cda55c6dfbb4481f14 | Production safety files tested unchanged in an isolated QNX integration workspace |
| P3 | 3980fa97c5ae364c16b54bb9ce8a6ab01046d210 | Broker and P3 test/diagnostic clients; P3 source code unchanged since 4845700 |
| P4 | origin/p4-telemetry 7ff2e633fa2d911acc19739f87bdbade93fdfd31, merged to main by PR #4 | Build inventory and contract review; full production run did not pass |

P2 source commit b56aa9e is now merged into main through PR #3 and was tested unchanged. P3 changed no P1/P2/P4 production source.

## Actual QNX P1/P2/P3 runs

| Scenario | Result | Interpretation |
|---|---|---|
| Normal resolution | 30 sensor records sent, 30 uplink acknowledgements, 30 broker acceptances, zero rejects/timeouts | Native P1-to-P3 message path passed |
| Standalone P3 monitor | Broker registered; P3 monitor connected and displayed NO DATA; seven telemetry snapshots were accepted; zero transport/rejection errors; broker and monitor exited 0 and service registration disappeared | Mode A verified without P1/P2/P4 |
| Flash resolution | 50 P1 records accepted. P3 monitor displayed live values and received asynchronous PULSE_ANOMALY with water level 2603 mm; risk CRITICAL. After sensor stopped, monitor displayed STALE DATA after the 500 ms threshold. | Actual P1/P2/P3 telemetry/event demonstration |
| Manual-ack flash | 49 of 50 uplink acknowledgements observed by shutdown; final in-flight acknowledgement was absent; no broker rejection | Retained as a shutdown-boundary discrepancy, not a full pass for all 50 acknowledgements |
| Controlled CP-A smoke | Six trials, zero skips, priority-22 CPU hog; maximum observed output latency 20.716 microseconds and no deadline misses in this short smoke | Not the required full repeated L4 experiment |
| CP-B baseline | 30 P1 attempts included 15 out-of-order attempts; broker recorded 15 actual E_REPLAY audit rejections | P1 attempts are distinct from broker rejects |
| Flood-rise, 53 seconds | 530 sensor records, 530 uplink acknowledgements and 530 broker acceptances; required sequence prefix 1..520 had no gaps. Advisory at seq 169, warning at 337, critical at 499. | Scenario passed for the tested run; not a repeated L4 result |
| Stall-sampler | Sample sequence 20-to-21 gap 1099.602750 ms; watchdog HB_MISS to first actuator output 0.286660 ms; DEGRADED_OUT sample age 504.428735 ms against 500 ms freshness. Heartbeat recovery observed. | Data age and actuator reaction are separate measurements; neither is a general WCET guarantee |
| Broker restart/reconnect | Two broker generations accepted 29 and 61 records; P1 logged two reconnects and one disconnect. | Ordinary reconnect preserved the sender sequence |
| P1 restart with live broker | 30 sequence-reset messages produced 30 E_REPLAY rejects. After coordinated broker restart, the next 30 sequence-1 records were accepted. | Confirms the documented prototype restart rule |
| 11000 mm range fault | P1 emitted 30 samples at 11000 mm with quality flag 0x0002; broker accepted zero and recorded 30 E_RANGE. P1 local state became DEGRADED; actuator output remained local. | Actual P1 fault injection and P3 range rejection |
| Local safety with broker absent | Earlier unchanged P1/P2 flash evidence showed local CRITICAL response and actuator behavior while broker was absent. | Historical available-member evidence; not rerun in this final cycle |

Evidence is under the ignored build/p3-verification/phase8/ directory, with the standalone run under phase9/. source-revisions.json identifies the exact source snapshots. These QNX records are prototypes and simulated sensor/actuator behavior, not field deployments.

## P4 build and full production boundary

The P4 source and host dashboard are available on main through PR #4, but the combined QNX x86_64 production make all failed in P4-owned telemetry/telemetry.c:

- AF_INET was undeclared in parse_options (line 112 of the tested source).
- risk_from_level was defined but unused, and -Werror made this a build failure (line 298).

P3 did not edit those files. No full production three-process/dashboard run is claimed. The P4 dashboard also needs to carry latest_sensor.sample_ts_ns and distinguish NO DATA, STALE DATA and current readings using has_sensor and the 500 ms threshold. P4 owner confirmation/adoption of the snapshot and subscription interfaces remains pending.

## L3 and L4 status

- Mode A, P3 broker and P3-owned test/diagnostic clients: verified on actual QNX.
- Mode B, available P1/P2/P3 production code: tested on actual QNX for the scenarios above. This does not prove all official group scenarios or all latency guarantees.
- Mode C, production P1/P2/P3/P4 plus dashboard: blocked by the P4 build failure and pending runtime compatibility verification.
- Full L3: not passed.
- Full L4: not passed. The short CP-A smoke and CP-B baseline checks are compatibility observations, not the complete repeated experiment and analysis package.

## Publication and review dependencies

PR #3 merged P2 source commit b56aa9e into main; the final P3 branch synchronized that upstream merge and passed the recorded QNX partial-integration scenarios. PR #4 delivered P4 source to main. The next integration steps are to review the already-merged P2 implementation, correct the P4 compile errors, build the actual telemetry client, and then run broker -> sensor_node -> telemetry client with the host dashboard on the same test network. Assign the complete L3/L4 experiment and submission owner at group level if one has not been agreed.
