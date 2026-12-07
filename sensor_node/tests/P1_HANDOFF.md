# P1 handoff: build, run and integrate

## Current branch and scope

The P1 implementation remains on `p1-sensor`; candidate commit `a45ef0e` adds the approved sequence-correlated anomaly event path and QNX regression coverage. It preserves the existing fail-fast fix and member history. The candidate is merged with latest `origin/main` using a normal no-fast-forward merge and passed the final QNX regression on that merge candidate. P2 production files remain on the P2 branch and were compiled from an isolated snapshot.

Earlier full-process and CP-B experiments use ignored P2/P3 test stubs. The new actual integration uses P1/P3 candidate sources from `a45ef0e` and unmodified P2 production files from `origin/p2-actuator` `b56aa9e` (including `283b3dc` and `fe5e2c1`) in a disposable worktree. QNX checks use local fixture tokens. Temporary test tokens, binaries, logs and CSVs remain ignored and uncommitted.

## P1 source map

- `main.c`, `app.h`: CLI, QNX channel, worker startup/shutdown and P2 thread entry points.
- `sampler.c`: 100 ms monotonic timer pulse, immutable sequence/timestamp, scenarios, faults, ring-buffer publish and sampler heartbeat.
- `p1_sensor_logic.c/.h`: deterministic five-channel generator, validation, median/jump confirmation, risk transitions and scenario logic.
- `ringbuf.c/.h`: immutable 32-record ring, mutex/condition wakeup, overwrite count and readers.
- `fusion.c`: record snapshot and risk calculation outside the ring lock, state-change publish, heartbeat and queued anomaly requests.
- `uplink.c`: record consumption, freshness check, `h.seq = rec.seq`, bounded broker IPC/reconnect, reply handling, CP-B order attempt and CP-A workload.
- `p1_uplink_adapter.c/.h`: private message construction, token injection and CRC implementation; its CRC result was checked against real P3 common code. The adapter remains until the approved token configuration is available and the group agrees on any direct common-library migration.
- `p1_anomaly.c/.h`: bounded 32-entry anomaly queue; fusion enqueues `(seq, level_mm, sample_ts_ns)` without broker IPC. Uplink emits the unchanged millimetre pulse plus a packed sequence companion only after a successful ACK for that exact record.
- `p1_cpa_sync.c/.h`: private `cpa_start`/`cpa_locked` semaphore adapter.
- `p1_log.c/.h`: bounded MPMC event queue, low-priority CSV writer and QNX user trace events; retained alongside the now-available P3 `tlog` until the group approves a direct mapping.
- `p1_runtime.c/.h`, `p1_options.c/.h`, `p1_cpb.c/.h`, `p1_fusion_metrics.h`: runtime lifecycle, priority/runmask reporting, fault options and CP-B instrumentation.
- `tests/analyze_cpb.py`: independent flood-rise reference analysis for the saved CSVs.

## P2 interfaces required

The FINAL shared contract in `01_Shared_System_Requirements.md` specifies these calls/types for `sensor_node/shared_state.h` and `watchdog.h`:

```c
typedef enum { RISK_NORMAL = 0, RISK_ADVISORY, RISK_WARNING,
               RISK_CRITICAL, RISK_DEGRADED } risk_t;

typedef struct {
    uint8_t risk, acked, degraded, pad;
    uint32_t seq;
    uint64_t sample_ts_ns;
    int32_t level_mm;
    uint32_t version;
} alarm_state_t;

int  shared_state_init(run_mode_t mode);
void shared_state_publish(risk_t risk, uint32_t seq,
                          uint64_t sample_ts_ns, int32_t level_mm);
void shared_state_get(alarm_state_t *copy);
void shared_state_wait(alarm_state_t *copy, uint32_t last_ver);
void shared_state_ack(void);
void shared_state_set_degraded(int on);
void shared_state_lock(void);
void shared_state_unlock(void);

typedef enum { WD_SAMPLER = 0, WD_FUSION, WD_UPLINK, WD_COUNT } wd_id_t;
void wd_init(void);
void wd_kick(wd_id_t id);
void *actuator_thread(void *app);
void *watchdog_thread(void *app);
void *cpa_test_thread(void *app);
```

`fusion` calls `shared_state_publish` only on risk changes; `sampler`, `fusion` and `uplink` call `wd_kick` once per cycle. P2 supplies the shared alarm-state lock/condition, mode-specific mutex protocol, actuator and watchdog. Its `cpa_test_thread` drives the 500 ms trial, 60 ms hog and 2 ms delayed publish from FINAL Section 8.1. The P1 private semaphore API is `p1_cpa_post_start()`, `p1_cpa_wait_locked()`, `p1_cpa_post_locked()`, `p1_cpa_sync_stop()`; actual P2 CP-A calls it. Actual P1/P2 and P1/P2/P3 QNX results are recorded below.

## P3 components and remaining integration

Latest fetched main (`b11cb9d`) includes validated risk-transition events, telemetry snapshots and registered QNX event subscriptions. This P1 candidate extends those transitions with an exact same-connection `(seq, level_mm)` companion pulse match. The P1/P2/P3 QNX run is recorded below. The subscriber was the existing P3 integration probe, not a P4 production client. Test builds used disposable local tokens; approved production tokens remain external and were not used.

P1's private `p1_runtime` and `p1_log` remain compatible with the integration contract. No direct migration to common `rt_util`/`tlog` is required for this P1 contribution; any change should preserve current semantics and receive group agreement.

Exact remaining dependencies:

1. **Approved credentials:** supply the four approved `FLOOD_TOKEN_*` values via agreed external build configuration and repeat production-token acceptance.
2. **P1 sequence/restart:** broker anti-replay high-water survives client reconnect but resets with broker restart. P1 process restart resets sensor seq to 1. The latest-source QNX run confirmed 30 replay rejects when P1 restarted against a live broker; stopping/restarting the broker before the next P1 process accepted all 30 records. The verified SIL coordination rule is to restart the broker before restarting P1. This does not add a persistent ledger or sequence epoch, so production deployment must enforce that order or adopt another agreed sequence policy.
3. **P4 adoption:** P3's snapshot and registered-event ABI are now available, including `MSG_SUBSCRIBE`, a registered QNX `sigevent`, `PULSE_ANOMALY`, and bounded subscription cleanup. A P3-owned probe delivered the P1 flash notification, but P4 has not adopted the production client. P4 producer/bridge/harness/host analysis-display sources are still absent from main. P4 must adopt and test the native subscription lifecycle and snapshot/event consumption.
4. **P2 branch integration:** P2-owned files remain on `origin/p2-actuator`; the latest sources were overlaid unchanged in the test-only worktree and are not merged here. The worktree ownership manifest replaces the old archive byte-equality check and records each source commit/blob.
5. **P2 timer setup edge:** latest P2 commit `283b3dc` adds cleanup if `timer_settime` fails after `timer_create`. The failure edge was not injected in this integration run.

The existing `stall_sampler` scenario is sufficient for P4's heartbeat-fault trigger. No duplicate mechanism or external runtime hook was added; the exact trigger and expected events are in the P4 handoff below.

## Sequence-correlated event and latest P1/P2/P3 QNX integration (8 Dec 2026)

Source revisions: merged main candidate `ad596cab237df42c5d23fe7e27a6822fe7309cdf` (first parent main `b11cb9d1418b491e5e42a628d92c5e4713237867`, second parent pushed P1 tip `ebdff3a27b964de8e26f81e94eed3a36f7ee566b`; anomaly implementation commit `a45ef0e53982e4c7c91927ff78f9caa1cdba5cd5`); latest P2 `b56aa9ecc723b70fa64680cda55c6dfbb4481f14`. The staged P2 source set includes timer cleanup `283b3dc` and corrected DEGRADED data-age handling `fe5e2c1`. Each P1/P3 and P2-owned compiled file passed Git blob ownership checks. P2 sources were not modified or committed. QNX evidence and the source manifest are under `build/p3-verification/phase8/`.

P1 fusion queues the exact sample sequence, millimetre level and acquisition timestamp without IPC. After uplink validates the broker ACK for that sequence, it sends the legacy level pulse and an additive 64-bit companion on the same broker connection. The broker only notifies on a fully validated accepted risk transition or an exact fresh same-connection `(seq, level_mm)` match. The pulse subscriber still receives its existing millimetre value. Header, sensor record, message and ACK sizes, sample sequence and timestamps did not change.

| QNX regression | Result |
|---|---|
| Merged-candidate `make acceptance` | PASS: validation/precedence, security, telemetry, event, disconnect, timeout/recovery and 600-request/60-second timing tests. 600/600 requests succeeded; zero timeouts, response deadline violations, terminal errors or broker log drops. |
| Merged-candidate `make test-integration` | PASS: P1/P3 and latest P2 ownership blobs verified; full `make all` stopped only on the three absent P4 telemetry modules. |
| Anomaly fake-broker queue | PASS: legacy and sequence-bearing pulses delivered; stale entry discarded; 32-entry queue bound rejects the 33rd item. |
| Startup rollback | PASS: injected actuator and `cpa_test` priority mismatches each returned failure, logged `RUNTIME_FAIL errno=71` and `SHUTDOWN_OK`. |
| Normal resolution, 3 s | PASS: 30 samples and 30 broker accepts; no replay, timeout or out-of-order attempt. |
| Flash, 5 s | PASS: 50 samples accepted; registered P3 probe received 2603 mm at CRITICAL seq 12; one anomaly marker logged; zero deadline misses. |
| Manual acknowledgement, flash, 5 s | PASS: the latest P2 actuator emitted a second seq-12 OUTPUT with `value2=-1` after the 2 s `ack`; shutdown and broker accepted 49 records. |
| CP-A controlled, resolution, 3 s | PASS: six trials, zero skips, priority-22 hog and six `CPA_TRIGGER` rows; six uplink records accepted. This is a handshake smoke test, not the full 60 s experiment. |
| Baseline, 3 s | PASS for the documented weak workload: 30 samples, 15 accepted, 15 intentional old-sequence replay rejects, 15 out-of-order attempts; no sensor tuning was introduced. |
| Flood rise, 52 s | PASS: 520/520 accepted; ADVISORY seq 169/1511 mm, WARNING seq 337/2005 mm, CRITICAL seq 499/2515 mm; actuator outputs followed each transition, zero actuator deadline misses. |
| Live P1 across broker restart | PASS: the first broker generation accepted 20 records; P1 logged one disconnect and reconnected to the next generation, which accepted 70 more. The run reported 100 samples, 91 sends and 90 accepts; one in-flight record did not receive an ACK during the restart. |
| P1 replay and coordinated restart | PASS: first process accepted 30; restarting P1 with the same broker rejected/replayed all 30; restarting the broker before the next P1 process accepted 30/30. |
| `stall_sampler`, 10 s | PASS: 90/90 accepted, heartbeat miss and recovery, clean shutdown. Seq 20→21 gap **1,099.607 ms**. The first actuator OUTPUT was **0.542533 ms** after watchdog HB_MISS. DEGRADED_OUT recorded **504.232 ms data age** against a 500 ms stale bound; this field is data age, not output latency or a 20 ms deadline miss. |

The previous 1,100.617 ms sample gap and 505.557 ms DEGRADED output measurement remain historical evidence from an older P2 snapshot. The latter was the age of the last good sample, not the watchdog-to-output reaction time. Latest P2 logs that age separately and excludes it from actuator deadline statistics. `stall-watchdog-metrics.json` contains the latest measurement fields.

The staged full `make all` availability check resolved all P2 production sources and stopped only on the three absent P4 files (`telemetry/telemetry.c`, `telemetry/bridge.c`, `telemetry/harness.c`). The host dashboard is also absent. Approved production token values remain an external handoff, so these are fixture-token SIL results, not production credential acceptance or full L3/P4 completion.

## Production Makefile and source list

The top-level Makefile is present from the main merge. Its P1/P2 sensor target links the P1 files below, P2 `shared_state.c`, `actuator.c`, `watchdog.c` and `cpa_test.c`, and P3 `common/crc32.c`, `rt_util.c` and `tlog.c`:

```text
sensor_node/main.c
sensor_node/p1_options.c
sensor_node/p1_runtime.c
sensor_node/sampler.c
sensor_node/ringbuf.c
sensor_node/fusion.c
sensor_node/p1_sensor_logic.c
sensor_node/p1_cpb.c
sensor_node/p1_anomaly.c
sensor_node/p1_cpa_sync.c
sensor_node/p1_uplink_adapter.c
sensor_node/p1_log.c
sensor_node/uplink.c
```

The production `all` target still needs P2 production sources, P4 telemetry files and the four approved token variables. P3 validation/policy/state and event sources are present on latest main. Do not substitute ignored mocks or local test tokens in a production build. `common-tests`, `broker-basic`, `test-security`, `test-telemetry`, `test-events`, `test-recovery`, `test-longrun` and `acceptance` are separate targets; the combined sensor/broker runs below are not a claim that every target was rerun.
## Rebuild the local mock-backed QNX executable

These commands reuse the already installed SDK and existing target. They do not reinstall or recreate the VM. The ignored `mock_common` and `mock_p2` files must exist locally; they are intentionally not committed.

```powershell
$project = 'D:\dunno\0.UTM\Y3S1\Ubiquitous Computing\Group Assignment Materials-20261118\flood-detection-qnx'
$qnxWorkspace = 'D:\Development\Projects\ubic-qnx'
Set-Location $project
. "$qnxWorkspace\scripts\setup_environment.ps1" -SdpPath 'D:\QNX\qnx800'

$qnxArgs = @('-Vgcc_ntox86_64','-std=c11','-D_QNX_SOURCE',
  "-DP1_SENSOR_TOKEN_VALUE=$env:P1_TEST_TOKEN",'-Wall','-Wextra','-Werror',
  '-I','sensor_node','-I','sensor_node/tests/.build/mock_common',
  '-I','sensor_node/tests/.build/mock_p2')
$qnxSources = @(
  'sensor_node/main.c','sensor_node/p1_options.c','sensor_node/p1_runtime.c',
  'sensor_node/sampler.c','sensor_node/ringbuf.c','sensor_node/fusion.c',
  'sensor_node/p1_sensor_logic.c','sensor_node/p1_cpb.c',
  'sensor_node/p1_anomaly.c','sensor_node/p1_cpa_sync.c',
  'sensor_node/p1_uplink_adapter.c','sensor_node/p1_log.c','sensor_node/uplink.c',
  'sensor_node/tests/.build/mock_p2/shared_state_stub.c',
  'sensor_node/tests/.build/mock_p2/watchdog_stub.c',
  'sensor_node/tests/.build/mock_p2/thread_stubs_no_uplink.c')
qcc @qnxArgs @qnxSources -o sensor_node/tests/.build/sensor_node_test
```

Set `P1_TEST_TOKEN` locally to a disposable, nonzero test value before compiling; never use an approved production token for this mock-backed build. Production now has P3 common headers and security/event broker code, but still requires P2 sources, P4 sources and approved token configuration.

## Reproduce QNX checks and CP-B analysis

On the existing target, install the locally built executable and run individual scenarios with separate log directories:

```powershell
$sshConfig = "$qnxWorkspace\.local\ssh_config"
scp -F $sshConfig sensor_node\tests\.build\sensor_node_test ubic-qnx:/tmp/sensor_node
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/sensor_node && /tmp/sensor_node --mode=resolution --duration=5 --seed=42 --scenario=normal --log=/tmp/p1-normal'
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/sensor_node && /tmp/sensor_node --mode=resolution --duration=2 --seed=42 --scenario=flash --log=/tmp/p1-flash'
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/sensor_node && /tmp/sensor_node --mode=baseline --duration=60 --seed=42 --scenario=flood_rise --log=/tmp/p1-cpb-baseline-r1'
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/sensor_node && /tmp/sensor_node --mode=resolution --duration=60 --seed=42 --scenario=flood_rise --log=/tmp/p1-cpb-resolution-r1'
```

Repeat each CP-B mode with unique `r2` and `r3` directories, keeping the same binary and VM. Copy each remote run directory back under `sensor_node/tests/.build/evidence/cpb/`, then analyze it:

```powershell
python sensor_node\tests\analyze_cpb.py sensor_node\tests\.build\evidence\cpb\p1_cpb_final_baseline_r1
python sensor_node\tests\analyze_cpb.py sensor_node\tests\.build\evidence\cpb\p1_cpb_final_resolution_r1
```

The corrected-revision experiment and all six JSON results are already saved in `sensor_node/tests/.build/evidence/cpb/p1_cpb_final_*`. Run the QNX fake-broker executables `test_uplink_qnx`, `test_uplink_reconnect_qnx`, `test_uplink_cpb_order_qnx`, `test_cpa_uplink_qnx` and `test_anomaly_pulse_qnx` from `sensor_node/tests/.build/` to repeat the isolated IPC, reject/reconnect, CP-B ordering, CP-A hook and anomaly tests. These binaries and their temporary headers are local ignored build products.

For actual thread and trace evidence, use `pidin -p sensor_node` while the app is running. The saved corrected snapshot is `sensor_node/tests/.build/evidence/p1-trace-run-final/pidin.txt`. The captured P1 trace is `.../p1-trace-run-final/flood-trace.kev`; it was made with `tracelogger -c -s 15 -f ...` during the 12 s flood-rise app run. A System Profiler screenshot was not saved because the existing Momentics launcher timed out during UI capture.

## P1-owned versus group acceptance

P1's lifecycle, sampler, fusion, queue, sensor logic and uplink adapter remain P1-owned. Latest P2 shared state, watchdog, actuator and controlled CP-A files from `origin/p2-actuator` `b56aa9e` were compiled unchanged in an isolated worktree with the P1/P3 candidate. P3 common, validation/policy/state, security broker and event code were tested from fetched main `b11cb9d`; the sequence-correlated companion behavior is part of this approved integration. P2 files remain unmerged. Historical local-header and phase6 results remain separate in `P1_TRACEABILITY.md`.

Full group acceptance still needs approved production tokens, P2 production sources merged onto main, and P4 telemetry/event ABI adoption. P1 sequence reset is handled in the tested SIL workflow by restarting the broker before the next P1 process; production deployment must enforce that order or use an agreed persistent/epoch scheme. The full production Makefile target is not yet buildable. The six-run CP-B comparison and P1's private CP-A uplink hook remain separate preliminary measurements.

## Actual P1/P2 QNX integration with local P3 headers

The isolated P1/P2 binary used P1 from this branch and actual actuator, watchdog, shared-state and controlled CP-A files from P2 commit `c37cbfc`; only `flood_cfg.h` and `flood_msg.h` came from ignored local test headers. The SDK and VM were reused. Results are in `sensor_node/tests/.build/evidence/p1p2/` and do not establish production broker acceptance.

- Normal resolution startup/shutdown, 3 s: exit 0; all P1/P2 roles started at their expected FIFO priorities and runmask `0x1`; 30 samples/fusion records, 13 watchdog ticks, no overruns, `SHUTDOWN_OK`. Baseline and pi_only 2 s runs also exited 0.
- Flood rise, resolution, 52 s: exit 0; transitions at seq 169/337/499; P2 outputs matched advisory/warning/critical; critical drove pump ON/red/closed; 0 deadline misses.
- Stall sampler: exit 0; 90 samples and a 1,100.646 ms seq 20→21 gap; P2 detected sampler heartbeat loss, degraded and recovered; clean shutdown.
- Manual acknowledgement: flash, resolution, 5 s, `ack` at 2 s; critical output and same-seq post-ack output with `value2=-1`; critical stayed active while level remained high.
- P2 controlled CP-A: 3 s; six trials, no skips, six priority-22 hog start/end pairs. `OUTPUT.seq` is trial 1–6; `OUTPUT.value2` carries latency, not a SAMPLE sequence.
- Actuator priority mismatch: configured 60 s, exit 1 in 0.290 s before watchdog creation; runtime error 71, started threads joined and `SHUTDOWN_OK`. The red run before the fix waited 12.476 s for its configured 12 s duration.
- CP-A thread priority mismatch: configured 60 s, exit 1 in 0.528 s; no hog started, P1 semaphore waiters were released, created workers were joined, and `SHUTDOWN_OK`.

P2 review note, not changed here: `watchdog.c:start_timer` can leak a timer if `timer_create` succeeds and `timer_settime` fails, because the caller marks `timer_ok` only after the helper returns success. That setup failure path was not injected; P2 must fix it before claiming cleanup for every watchdog initialization failure.

## Historical P1/P2/P3 QNX integration (phase6 snapshot; 7 Dec 2026)

The isolated `sensor_node/tests/.build/p1p2p3_phase6/` workspace combined the P1 sources at that time, P2 production sources from `origin/p2-actuator` commit `c37cbfc`, and P3 security/registered-event code from `c04aade`. It predates the current P1/P3 candidate and P2 corrections `283b3dc`/`fe5e2c1`; these results are historical. Its binaries used disposable local test tokens. QNX CSV/broker evidence remains under `sensor_node/tests/.build/evidence/p1p2p3_phase6/`.

- Normal resolution, 3 s, fresh broker: exit 0; 30 samples accepted 30/30, expected FIFO/runmask checks, 13 watchdog ticks and `SHUTDOWN_OK`; broker shut down with 30 replies and no rejects/errors.
- Fail-fast actuator mismatch, configured duration 60 s: exit 1 in **0.04 s**. Test-only requested priority 31 while expecting 30. Logs show `THREAD_START_CHECK_FAIL role=actuator error=71`, `RUNTIME_FAIL errno=71`, no watchdog creation/no samples, and `SHUTDOWN_OK`.
  Reproduce only in a test build with `-DP1_TEST_STARTUP_PRIORITY_MISMATCH` and `-DP1_TEST_PRIORITY_MISMATCH_ROLE="actuator"` (or role `"cpa_test"`), then run `./sensor_node_failfast --mode=resolution --duration=60 --seed=42 --scenario=normal --log=/tmp/p1_phase6_failfast`. Production builds omit both defines.
- Exact `stall_sampler`, duration 10 s: exit 0 in 10.29 s, 90 samples and 1,100.617 ms gap from seq 20 to 21. P2 detected `WD_SAMPLER` loss, entered DEGRADED/yellow fail-safe and recovered to NORMAL/off after sampling resumed. Other threads continued; watchdog, actuator and broker shut down cleanly. Fresh broker accepted 90/90. The old P2 log called 505.557 ms “degraded output latency”; latest P2 corrected this to DEGRADED sample age and measures fail-safe reaction from HB_MISS to actuator OUTPUT separately. The prior deadline figure is historical under the old accounting.
- Flood rise, duration 52 s: exit 0; 520 samples and P2 outputs matched advisory/warning/critical at seq 169/337/499. Critical drove pump ON/red/closed; latency values 29.358/23.800/29.584 µs, zero deadline misses. Broker accepted 520/520 and stopped with no errors.
- Manual acknowledgement: flash/resolution/5 s with `ack` piped after 2 s; exit 0. Critical seq 12 drove pump ON/red/closed, and the post-ack OUTPUT had same seq with `value2=-1`; high level kept critical active. Fresh broker accepted 49 records and shut down cleanly.
- P2 controlled CP-A: resolution/3 s, six trials, zero skips, actual priority-22 hog, clean shutdown. `OUTPUT.seq` is trial 1–6 and `OUTPUT.value2` is latency (3.496–8.455 µs); do not join these OUTPUT rows to ordinary SAMPLE rows. Fresh broker accepted all six uplink messages.
- Restart/replay boundary: with one broker left running, a 3 s P1 run accepted seq 1–30; a second P1 process restarted seq at 1. The broker accepted 90 total, rejected 30 (one duplicate and 29 old/replay), and stopped without terminal errors. A fresh broker before the standalone stall run yielded 90/90 accepted.

The earlier local-P3-header P1/P2 checks remain separate from the current-main broker results. P3 independently reports `make acceptance` passing. Its `make test-integration` and P3-owned notification probe passed against P1 tip `8aa7999`; refresh the byte-equality check for this P1 update before rerunning. Neither full P3 suite was rerun as part of this combined P1/P2 exercise.

## P4 stall_sampler handoff

Use the existing scenario; no second stall mechanism or external runtime hook is needed. Reproduced on QNX latest-main P1/P2/P3 code with a fresh security broker and disposable test tokens:

```sh
./sensor_node --mode=resolution --duration=10 --seed=42 --scenario=stall_sampler --log=/tmp/stall_test
```

The command exited 0 in 10.29 s. For logical elapsed time `2.0 <= t < 3.0` seconds, `sampler.c` continues consuming timer pulses but skips both SAMPLE publication and `wd_kick(WD_SAMPLER)`. There were 90 SAMPLE rows overall, no samples published inside the stall, and seq 20→21 were **1,100.617 ms** apart. The P2 watchdog logged `HB_MISS sampler`, published DEGRADED and emitted yellow fail-safe output. Thirteen non-sample events show fusion, uplink, watchdog and actuator continued during the gap, with no fusion/uplink heartbeat miss.

After sampling and heartbeat calls resumed, P2 logged heartbeat recovery; actuator returned to NORMAL/off and the application printed `SHUTDOWN_OK`. The real P3 broker accepted all 90 messages, rejected none and stopped with result 0. The old P2 snapshot reported 505.557 ms as degraded output latency; latest P2 identified this as data age and records the watchdog-to-output reaction separately. Normal sample spacing outside the stall was about 100 ms.

For P4, inspect `/tmp/stall_test/sensor.csv`: verify the missing SAMPLE interval between seq 20 and 21, sampler `HB_MISS`, DEGRADED/recovery STATE rows, yellow then NORMAL OUTPUT, and resumed ~100 ms samples. The code path confirms `WD_SAMPLER` kicks are skipped and resume; heartbeat kicks are not individually logged. This CLI scenario is the trigger and there is no external hook to add.

## Malaysian Chinese walkthrough

### 整體流程

Sampler 每 100 ms 由 QNX timer pulse 喚醒。Pulse 使用明確的 `PRIO_SAMPLER`，避免 QNX 把接收 thread 降到 process 初始 priority。Sampler 一次設定 `seq` 和 monotonic `sample_ts_ns`，之後將 immutable record 放入 32 格 ring buffer。Fusion 在 lock 內只複製 record，離開 lock 後才做 median、驗證和 risk 計算。

### Uplink、alarm 和 CP-B

Fusion 將 anomaly 放入固定容量的 atomic queue；uplink thread 才呼叫 broker 的 `MsgSendPulse`，所以 broker 故障不會卡住 fusion 的本地 alarm。一般 sensor message 保留原本 `rec.seq`/`rec.sample_ts_ns`，header 使用 `h.seq = rec.seq` 和傳送時間 `h.ts_ns`。Baseline CP-B 故意先送新 seq，再送 hold 住的舊 seq；resolution 用 ring buffer。六次 QNX flood-rise 測試中，baseline 有 1800 個 `RACE_DETECTED`，resolution 是 0；兩者的 state-transition reference mismatch 都是 0。

### P2/P3 整合界線

目前 mock-backed full-process 結果仍獨立保留。Actual P1/P2/P3 的 QNX 驗證已涵蓋 latest-main security/event broker、watchdog、actuator 和 CP-A handshake（使用 disposable local test tokens）；approved production tokens、P1 restart/replay policy、P2 branch merge 和 P4 telemetry/event ABI adoption 仍待完成。因此目前不是完整 group/security acceptance。
