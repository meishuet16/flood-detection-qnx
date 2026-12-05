# P1 acceptance traceability

## Verification scope

- Branch: `p1-sensor`; implementation commit `fc8bd28` plus sampler-priority correction `5b3e883` (`5b3e88362fd9e4891a0707136cbf6835a8f6a9f7`). Both implementation milestones were pushed to `origin/p1-sensor`.
- Target: existing QNX SDP 8.0 x86_64 VirtualBox VM, 1 vCPU and 1 GiB RAM. No environment reinstall was performed.
- Full-process runs use the real P1 sampler, fusion, uplink and logger, plus temporary P2/P3 contract/worker stubs from ignored `tests/.build`. The production P2 actuator/watchdog/shared-state, P3 common library and broker are not in this checkout.
- Standalone fake-broker tests verify P1 IPC behavior, but they do not establish P3 production acceptance. P1-owned status and group integration status are deliberately separate below.

| Requirement | P1 status | Implementation | QNX evidence and boundary |
|---|---|---|---|
| P1-01 — CLI, channel, worker lifecycle, scheduling and shutdown | PARTIAL: P1 lifecycle implemented; P2 integration pending | `main.c`, `app.h`, `p1_options.c/.h`, `p1_runtime.c/.h`, `p1_log.c/.h` | Corrected-revision `pidin` shows sampler 20, fusion 28, uplink 15, actuator 30, watchdog 24, logger 1; all FIFO, CPU 0. `cpa_test_thread` is only started for `cpa_controlled`. P2 workers in these runs are local stubs. See `tests/.build/evidence/p1-trace-run-final/pidin.txt` and `run.out`. |
| P1-02 — 100 ms timer-pulse sampler | PASS for P1 implementation | `sampler.c`, `p1_runtime.c` | Six final 60 s runs each captured 600 samples, mean interval within 0.003 ms of 100 ms, zero reported timer overruns. VM interval spread varied substantially (2.552–69.589 ms); see CP-B table. A separate 2.5 s sampler test recorded 25 samples and zero overruns in `tests/.build/evidence/p1-qnx-tests-20261205.txt`. |
| P1-03 — five deterministic channels and immutable sequence/timestamp | PASS for P1 implementation | `p1_sensor_logic.c/.h`, `sampler.c`, `app.h` | Sensor-logic tests cover units/ranges and same-seed repeatability. All six final flood-rise runs had 600 samples and zero sequence gaps. |
| P1-04 — normal, flood-rise, flash and stall scenarios | PASS for P1 scenarios; lifecycle uses P2 stubs | `p1_sensor_logic.c/.h`, `sampler.c`, `p1_options.c/.h`, `fusion.c` | All six flood-rise runs produced NORMAL → ADVISORY → WARNING → CRITICAL at seq 169/337/499. Corrected-revision flash run reached confirmed CRITICAL at seq 12, level 2603 mm; `stall_sampler` degraded and recovered at seq 20/25 in the earlier QNX evidence file. |
| P1-05 — flagged, configurable fault injection | PASS for P1 implementation | `p1_sensor_logic.c/.h`, `sampler.c`, `p1_options.c/.h` | Existing QNX tests at 100% rate found spike (`0x0004`), missing (`0x0008`), stuck and out-of-range (`0x0002`, 11000 mm), with zero sampler overruns. See `tests/.build/evidence/p1-qnx-tests-20261205.txt`. |
| P1-06 — validity, freshness, stuck detection, median, jump confirmation and hysteresis | PASS for P1 implementation; P2 state interface still stubbed | `p1_sensor_logic.c/.h`, `fusion.c` | Focused QNX tests cover filter and invalid/stale/missing/stuck inputs. Flash entered CRITICAL on the confirming sample. The fusion path ignores the injected-noise quality bit. |
| P1-07 — immutable 32-record ring buffer and soak | PASS for P1 implementation | `ringbuf.c/.h`, `tests/ringbuf_soak.c` | Ten-minute QNX soak: 6000 published/consumed, 0 skipped, 5968 expected rolling overwrites, no sequence disorder. During final resolution runs, 568 rolling overwrites were counted after the ring filled; fusion still processed 600 records with no sequence gaps. |
| P1-08 — compute outside ring lock; publish changes to P2 | IMPLEMENTED; production P2 integration pending | `fusion.c`, `ringbuf.c/.h` | All six flood-rise logs matched the expected state sequence. Shared-state calls were compiled and run against the local test stub; the real P2 alarm-state mutex, actuator and acknowledgement path are absent. |
| P1-09 — queued uplink, message header/CRC/token, bounded `MsgSend`, reject and reconnect | IMPLEMENTED behind a P1 adapter; P3 contract acceptance pending | `uplink.c`, `p1_uplink_adapter.c/.h`, `p1_log.c/.h` | QNX fake-broker tests accepted a FINAL message and UPLINK heartbeat; tested E_REPLAY rejection, bad/withheld reply handling, 100 ms IPC timeout, disconnect and approximately 1 s reconnect. CP-B fake-broker test sent seq 2 before held seq 1 and observed E_REPLAY for the older record. Production `common/`, token and broker are absent; CRC span/variant and logger API must be confirmed by P3. |
| P1-10 — anomaly pulse without coupling alarm safety to broker | IMPLEMENTED behind a P1 queue; P3 pulse contract acceptance pending | `p1_anomaly.c/.h`, `fusion.c`, `uplink.c` | A QNX fake broker received `PULSE_ANOMALY` for confirmed level 2600 mm. With no broker, the corrected-revision flash lifecycle retained local CRITICAL and queued the notification; this is not evidence of production broker receipt. |
| P1-11 — sampler, fusion and uplink watchdog heartbeats | IMPLEMENTED in P1; production P2 watchdog acceptance pending | `sampler.c`, `fusion.c`, `uplink.c` | Each P1 worker calls `wd_kick` using the required ID. The fake uplink test observed its heartbeat. The actual P2 watchdog and stall-response policy are not present. |

## CP-A uplink-side hooks

`uplink.c` implements the baseline/`pi_only` 40 ms workload under the alarm-state lock and the resolution copy-only path, with the private `p1_cpa_sync` start/locked semaphore adapter. The isolated QNX hook run measured 40,057,702 ns inside the baseline lock and 0 ns inside the resolution lock. CSV evidence is in `tests/.build/evidence/p1_cpa_baseline/sensor.csv` and `p1_cpa_resolution/sensor.csv`. The LOCK_GOT CSV timestamp is measured at acquisition; the trace event is inserted after unlock and carries the logical acquisition `ts_ns` in its text so logging does not occur inside the lock.

This is only the P1 uplink-side hook check. It did not include P2's controlled test thread, hog, actuator latency, or the real PTHREAD_PRIO_NONE/PTHREAD_PRIO_INHERIT shared mutex. Do not report it as a completed CP-A experiment or as a deadline guarantee.

## CP-B long experiment on corrected revision

All final runs used commit `5b3e88362fd9e4891a0707136cbf6835a8f6a9f7`, QNX 8.0 x86_64, seed 42, `flood_rise`, and the same binary (`cksum 3572179755 62832`). P2/P3 worker stubs were used and no broker was present. Each run has `run_info.txt`, `run.out`, `sensor.csv` and independent `analysis.json` under `tests/.build/evidence/cpb/`.

| Mode/run | Samples / fusion | Races | Wrong transitions | Sample/fusion gaps | Out-of-order attempts | Mean ms | Min–max ms | Jitter ms |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline 1 | 600 / 600 | 600 | 0 | 0 / 0 | 300 | 100.001179 | 98.744517–101.296647 | 2.552130 |
| baseline 2 | 600 / 600 | 600 | 0 | 0 / 0 | 300 | 100.002112 | 74.795484–122.711143 | 47.915659 |
| baseline 3 | 600 / 600 | 600 | 0 | 0 / 0 | 300 | 100.000529 | 83.594123–109.872656 | 26.278533 |
| resolution 1 | 600 / 600 | 0 | 0 | 0 / 0 | 0 | 100.000113 | 82.000166–121.614675 | 39.614509 |
| resolution 2 | 600 / 600 | 0 | 0 | 0 / 0 | 0 | 100.000834 | 65.166096–134.755456 | 69.589360 |
| resolution 3 | 600 / 600 | 0 | 0 | 0 / 0 | 0 | 100.000594 | 66.963663–132.495151 | 65.531488 |

Every run matched the independent flood-rise reference at seq 169 ADVISORY, seq 337 WARNING and seq 499 CRITICAL. The reference computes transitions from valid SAMPLE values, documented thresholds, median history and timestamps; it does not use fusion STATE rows as its expected result. Therefore the 1800 baseline race detections are not counted as wrong transitions: the measured wrong-transition count is zero in all six runs. All runs reported zero sampler overruns and zero logger drops. Resolution's 568 ring overwrites are the expected rolling count after 32 entries, not fusion sequence loss. The VM produced timing spreads as high as 69.589 ms; treat these as VM observations, not WCET or physical-board guarantees.

`out_of_order_attempts` counts the P1 `CPB_ORDER` records in the full-process baseline and is not a broker acceptance/rejection count. The production broker was absent during these six runs. The separate fake-broker test demonstrated rejection of the old seq after accepting the newer seq.

## Evidence index and limits

- Corrected-revision flood trace, CSV, console output and live thread snapshot: `tests/.build/evidence/p1-trace-run-final/` (`flood-trace.kev` is the actual P1 application trace, not the earlier environment smoke trace).
- Corrected-revision broker-absent flash: `tests/.build/evidence/p1-flash-priority-fix.out` and `p1-flash-priority-fix/sensor.csv`.
- CP-B final six-run raw evidence and independent JSON analyses: `tests/.build/evidence/cpb/p1_cpb_final_*`.
- QNX fake-broker logs: `tests/.build/evidence/p1_uplink_test_logs/`, `p1_uplink_reconnect/`, and `p1_uplink_cpb_order/`.
- CP-A uplink hook CSVs: `tests/.build/evidence/p1_cpa_baseline/` and `p1_cpa_resolution/`.
- The first six CP-B runs under `fc8bd28` are preserved in `tests/.build/evidence/cpb/p1_cpb_baseline_*` and `p1_cpb_resolution_*`; they are superseded by the corrected-revision runs because the `SIGEV_PULSE_PRIO_INHERIT` sampler-priority issue was found afterward.
- The Momentics launcher timed out during UI capture, so no System Profiler screenshot was saved. The real `.kev`, `pidin`, CSV and console files are available for later inspection.
- Production L1 acceptance, P2 shared-state/watchdog behavior, P3 CRC/token/logging/broker integration, and P4's integrated experiments remain unverified.
