# P1 acceptance traceability

Verification ran on the existing QNX 8.0 x86_64 VM with `qcc -Vgcc_ntox86_64 -std=c11 -D_QNX_SOURCE -Wall -Wextra -Werror`. The full-process checks used temporary P2/P3 stubs under the ignored `.build` directory because those production components are not in this checkout. Standalone P1 tests ran against QNX. No stub is included as production source.

| Requirement | Status | Implementation and evidence |
|---|---|---|
| P1-01 — CLI, channel, five threads, scheduling, graceful duration exit | Partial | CLI, QNX channel, shutdown, explicit FIFO scheduling and CPU affinity are implemented. QNX lifecycle output reported the five configured priorities (sampler 20, fusion 28, uplink 15, actuator 30, watchdog 24) and clean shutdown, using temporary P2/P3 workers. Production P2/P3 integration and the requested `pidin` screenshot remain outstanding. |
| P1-02 — timer-pulse 100 ms sampler | Pass | QNX timer test: 25 samples; mean 99,951,236 ns, min 98,859,265 ns, max 100,669,492 ns, jitter 1,810,227 ns, zero overruns. Uses `timer_create`, `timer_settime`, and pulse receive. |
| P1-03 — five deterministic sensor channels and immutable sequence/timestamp | Pass | Sensor-logic tests cover channel ranges, units, same-seed repeatability and scenarios. Sampler assigns sequence and monotonic timestamp once per record. QNX sensor-logic and ring-buffer tests pass. |
| P1-04 — normal, flood-rise and flash scenarios | Partial | Scenario generation is implemented and covered by logic tests. QNX flash reached confirmed CRITICAL at seq 12; 60-second flood-rise reached ADVISORY/WARNING/CRITICAL at seq 169/337/499; `stall_sampler` entered DEGRADED at seq 20 and recovered at seq 25. A complete normal-scenario state sequence was not captured. Full-process runs used P2/P3 stubs. |
| P1-05 — flagged configurable fault injection | Pass | Actual QNX tests at 100% injection passed for spike (`quality=0x0004`), missing (`0x0008`), stuck (identical values) and out-of-range (`0x0002`, 11000 mm); zero sampler overruns. |
| P1-06 — validation, freshness, stuck detection, median, jump confirmation and risk hysteresis | Pass | Focused logic tests cover filtering and invalid/stale/missing/stuck inputs. QNX flash confirmed CRITICAL at seq 4 on the confirming sample. Fusion ignores the injected-noise quality bit. |
| P1-07 — immutable 32-record multi-reader ring buffer and 10-minute run | Pass | QNX ring-buffer tests pass. Ten-minute soak: 6000 published, 6000 consumed, 0 skipped, 5968 expected overwrites, no sequence disorder. |
| P1-08 — compute outside lock and publish only risk changes | Partial | Fusion snapshots under the ring-buffer lock and computes after releasing it; state-change publication and risk order were exercised on QNX with a temporary P2 shared-state stub. Real P2 shared-state integration is not available in this checkout. |
| P1-09 — queued uplink, CRC/token header, MsgSend, reject handling and reconnect | Blocked | `uplink.c`, production common message definitions, approved token/CRC interfaces, broker and logger are P3-owned and absent. Implementing against guessed contracts would risk an incompatible production interface. |
| P1-10 — anomaly MsgSendPulse and broker-independent local alarm | Partial | QNX fake-broker tests received the anomaly pulse with level 2600 from fusion on a confirmed flash. A broker-absent lifecycle check retained CRITICAL and exited successfully. Production P3 pulse constants/payload contract and real-broker receipt evidence remain outstanding. |
| P1-11 — sampler, fusion and uplink watchdog heartbeats | Partial | Sampler and fusion call the approved watchdog kick identifiers. Uplink heartbeat and actual watchdog/stall response verification depend on the absent P2 watchdog and P3 uplink production components. |

## CP-B race experiment

The QNX CP-B baseline test detected 10 split-update races in 10 samples. The ring-buffer resolution run detected 0 races; both runs reported no ring-buffer overwrites during the one-second comparison. The full-process comparison used temporary P2/P3 worker stubs. The shared P3 CSV logger and requested QNX user trace/`.kev` evidence remain unavailable.

## Evidence limits

Exact test outputs are recorded in the local ignored files `tests/.build/evidence/p1-qnx-tests-20261205.txt` and `tests/.build/evidence/ringbuf-soak-20261205.txt`. The results above distinguish real QNX P1 tests from mock-backed lifecycle checks. They do not establish a full production integration or production broker/watchdog acceptance.
