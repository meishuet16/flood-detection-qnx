# P1 handoff: build, run and integrate

## Current branch and scope

The P1 implementation is on `p1-sensor`. The branch was fast-forwarded from the fetched `origin/p1-sensor` tip to `origin/main` commit `17a2fc1`, without rewriting history. The fail-fast fix and documentation are P1-owned. P2 production files are not part of this contribution; P3 common code, the security broker and registered-event implementation are inherited from main. The local-header P1/P2 runs and the real P1/P2/P3-linked runs are reported separately below.

Earlier full-process and CP-B experiments use ignored P2/P3 test stubs. The actual P1/P2 run uses P2 files from `origin/p2-actuator` commit `c37cbfc` with local P3 test headers. The separate latest-main P1/P2/P3 run uses common sources, validation/policy/state and the security broker from main. Temporary test tokens, binaries, logs and CSVs remain ignored and uncommitted.

## P1 source map

- `main.c`, `app.h`: CLI, QNX channel, worker startup/shutdown and P2 thread entry points.
- `sampler.c`: 100 ms monotonic timer pulse, immutable sequence/timestamp, scenarios, faults, ring-buffer publish and sampler heartbeat.
- `p1_sensor_logic.c/.h`: deterministic five-channel generator, validation, median/jump confirmation, risk transitions and scenario logic.
- `ringbuf.c/.h`: immutable 32-record ring, mutex/condition wakeup, overwrite count and readers.
- `fusion.c`: record snapshot and risk calculation outside the ring lock, state-change publish, heartbeat and queued anomaly requests.
- `uplink.c`: record consumption, freshness check, `h.seq = rec.seq`, bounded broker IPC/reconnect, reply handling, CP-B order attempt and CP-A workload.
- `p1_uplink_adapter.c/.h`: private message construction, token injection and CRC implementation; its CRC result was checked against real P3 common code. The adapter remains until the approved token configuration is available and the group agrees on any direct common-library migration.
- `p1_anomaly.c/.h`: bounded in-memory anomaly queue; fusion enqueues without broker IPC, and uplink sends pulses on its broker connection.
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

Latest main (`17a2fc1`; P3 Phase 7 adds tests/docs only, with production broker code unchanged from `c04aade`) includes the frozen common contracts, CRC/`rt_util`/`tlog`, broker validation/policy/state, security processing, telemetry snapshots and registered QNX event subscriptions. P3 reports `make acceptance` passing on QNX for security, snapshot, event, disconnect/recovery and timing. Its Phase 7 `make test-integration` and P3-owned subscriber probe passed against the pre-fix P1 tip `8aa7999`; the subscriber received 2603 mm from real P1 flash. That probe is not P4 production, and its byte-equality assertion must be refreshed because this P1 change updates `main.c` and `p1_runtime.c/.h` relative to the P2 archive. The latest combined P1/P2/P3 build also compiled the real P3 broker with actual P2 sources and exercised accepted P1 traffic, replay rejection, watchdog behavior and registered-event hint logging. Our combined integration used disposable local test-token values; approved production tokens remain external and were not used.

P1's private `p1_runtime` and `p1_log` remain compatible with the integration contract. No direct migration to common `rt_util`/`tlog` is required for this P1 contribution; any change should preserve current semantics and receive group agreement.

Exact remaining dependencies:

1. **Approved credentials:** supply the four approved `FLOOD_TOKEN_*` values via agreed external build configuration and repeat production-token acceptance.
2. **P1 sequence/restart:** broker anti-replay high-water survives client reconnect but resets with broker restart. P1 process restart resets sensor seq to 1. A latest-main QNX run showed 30 duplicate/old rejects when a second P1 process started while the broker retained the prior run's high-water mark. P3 Phase 7 separately verifies the still-running P1 reconnects across broker process generations; this does not resolve P1 process restart while the broker retains its high-water mark. Agree and verify a broker restart/coordination or persistent/epoch sequence policy.
3. **P4 adoption:** P3's snapshot and registered-event ABI are now available, including `MSG_SUBSCRIBE`, a registered QNX `sigevent`, `PULSE_ANOMALY`, and bounded subscription cleanup. A P3-owned probe delivered the P1 flash notification, but P4 has not adopted the production client. P4 producer/bridge/harness/host analysis-display sources are still absent from main. P4 must adopt and test the native subscription lifecycle and snapshot/event consumption.
4. **Branch assembly and probe refresh:** P2 production files remain on `origin/p2-actuator` and need the group's integration merge. The top-level production `all` target still needs P2 sources, P4 telemetry sources and approved tokens. P3 validator/policy and event modules are present. Phase 7 `make test-integration` asserts byte identity between P1 sources and the P2 archive; after this fix, its expected differences are `main.c`, `p1_runtime.c` and `p1_runtime.h`. Refresh or adjust that check before relying on it for the new branch tip. The real production P1/P2 integration was separately built and tested without modifying P2.
5. **P2 cleanup follow-up:** `watchdog.c:start_timer` may leave a timer allocated if `timer_create` succeeds but `timer_settime` fails. This P2-owned setup-error path was not injected in this work.

The existing `stall_sampler` scenario is sufficient for P4's heartbeat-fault trigger. No duplicate mechanism or external runtime hook was added; the exact trigger and expected events are in the P4 handoff below.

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

P1's lifecycle, sampler, fusion, queue, sensor logic and uplink adapter remain P1-owned. Actual P2 shared state, watchdog, actuator and controlled CP-A were tested from `origin/p2-actuator` commit `c37cbfc`; those P2 files were not changed or committed here. Real P3 common, validation/policy/state, security broker and event code were tested from `origin/main` commit `c04aade` production sources; latest main `17a2fc1` adds P3 tests/docs but no broker production-source changes. Historical local-header and Phase 2 broker results remain separate in `P1_TRACEABILITY.md`.

Full group acceptance still needs approved production tokens, a P1 sequence/restart policy, P2 merged onto main, and P4 telemetry/event ABI adoption. The full production Makefile target is not yet buildable. The six-run CP-B comparison and P1's private CP-A uplink hook remain separate preliminary measurements.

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

## Actual P1/P2/P3 QNX integration (7 Dec 2026)

The isolated latest-main workspace `sensor_node/tests/.build/p1p2p3_phase6/` combined P1 sources, actual P2 production sources from `origin/p2-actuator` commit `c37cbfc`, and P3 security/registered-event production code from `c04aade`. Latest main `17a2fc1` adds P3 test/docs only; the production sources used in this build are unchanged. All binaries and QNX CSV/broker evidence are ignored under `sensor_node/tests/.build/evidence/p1p2p3_phase6/`. The P1 and broker binaries used the same disposable local test tokens; approved production values were not available.

- Normal resolution, 3 s, fresh broker: exit 0; 30 samples accepted 30/30, expected FIFO/runmask checks, 13 watchdog ticks and `SHUTDOWN_OK`; broker shut down with 30 replies and no rejects/errors.
- Fail-fast actuator mismatch, configured duration 60 s: exit 1 in **0.04 s**. Test-only requested priority 31 while expecting 30. Logs show `THREAD_START_CHECK_FAIL role=actuator error=71`, `RUNTIME_FAIL errno=71`, no watchdog creation/no samples, and `SHUTDOWN_OK`.
  Reproduce only in a test build with `-DP1_TEST_STARTUP_PRIORITY_MISMATCH` and `-DP1_TEST_PRIORITY_MISMATCH_ROLE="actuator"` (or role `"cpa_test"`), then run `./sensor_node_failfast --mode=resolution --duration=60 --seed=42 --scenario=normal --log=/tmp/p1_phase6_failfast`. Production builds omit both defines.
- Exact `stall_sampler`, duration 10 s: exit 0 in 10.29 s, 90 samples and 1,100.617 ms gap from seq 20 to 21. P2 detected `WD_SAMPLER` loss, entered DEGRADED/yellow fail-safe and recovered to NORMAL/off after sampling resumed. Other threads continued; watchdog, actuator and broker shut down cleanly. Fresh broker accepted 90/90. The 1-vCPU VM recorded one actuator deadline miss and 505.557 ms degraded output latency.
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

After sampling and heartbeat calls resumed, P2 logged heartbeat recovery; actuator returned to NORMAL/off and the application printed `SHUTDOWN_OK`. The real P3 broker accepted all 90 messages, rejected none and stopped with result 0. On the 1-vCPU VM, degraded output latency was 505.557 ms and one actuator deadline miss was recorded. Normal sample spacing outside the stall was about 100 ms.

For P4, inspect `/tmp/stall_test/sensor.csv`: verify the missing SAMPLE interval between seq 20 and 21, sampler `HB_MISS`, DEGRADED/recovery STATE rows, yellow then NORMAL OUTPUT, and resumed ~100 ms samples. The code path confirms `WD_SAMPLER` kicks are skipped and resume; heartbeat kicks are not individually logged. This CLI scenario is the trigger and there is no external hook to add.

## Malaysian Chinese walkthrough

### 整體流程

Sampler 每 100 ms 由 QNX timer pulse 喚醒。Pulse 使用明確的 `PRIO_SAMPLER`，避免 QNX 把接收 thread 降到 process 初始 priority。Sampler 一次設定 `seq` 和 monotonic `sample_ts_ns`，之後將 immutable record 放入 32 格 ring buffer。Fusion 在 lock 內只複製 record，離開 lock 後才做 median、驗證和 risk 計算。

### Uplink、alarm 和 CP-B

Fusion 將 anomaly 放入固定容量的 atomic queue；uplink thread 才呼叫 broker 的 `MsgSendPulse`，所以 broker 故障不會卡住 fusion 的本地 alarm。一般 sensor message 保留原本 `rec.seq`/`rec.sample_ts_ns`，header 使用 `h.seq = rec.seq` 和傳送時間 `h.ts_ns`。Baseline CP-B 故意先送新 seq，再送 hold 住的舊 seq；resolution 用 ring buffer。六次 QNX flood-rise 測試中，baseline 有 1800 個 `RACE_DETECTED`，resolution 是 0；兩者的 state-transition reference mismatch 都是 0。

### P2/P3 整合界線

目前 mock-backed full-process 結果仍獨立保留。Actual P1/P2/P3 的 QNX 驗證已涵蓋 latest-main security/event broker、watchdog、actuator 和 CP-A handshake（使用 disposable local test tokens）；approved production tokens、P1 restart/replay policy、P2 branch merge 和 P4 telemetry/event ABI adoption 仍待完成。因此目前不是完整 group/security acceptance。
