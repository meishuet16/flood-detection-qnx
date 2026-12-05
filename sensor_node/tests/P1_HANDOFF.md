# P1 handoff: build, run and integrate

## Current branch and scope

The P1 implementation is on branch `p1-sensor` through commit `5b3e88362fd9e4891a0707136cbf6835a8f6a9f7`, pushed to `origin/p1-sensor`. It is ready for an early integration review PR; no PR was created. The branch contains P1 production-intended code and focused tests, but not P2/P3 production modules. Do not call mock-backed process runs a production L1 pass.

The full QNX application used for independent experiments combines the real P1 sampler, fusion, uplink and logger with ignored local copies of `common/` contracts and P2 worker stubs under `sensor_node/tests/.build/mock_*`. Those files, the test token, binaries, logs, CSVs and `.kev` are not tracked or committed.

## P1 source map

- `main.c`, `app.h`: CLI, QNX channel, worker startup/shutdown and P2 thread entry points.
- `sampler.c`: 100 ms monotonic timer pulse, immutable sequence/timestamp, scenarios, faults, ring-buffer publish and sampler heartbeat.
- `p1_sensor_logic.c/.h`: deterministic five-channel generator, validation, median/jump confirmation, risk transitions and scenario logic.
- `ringbuf.c/.h`: immutable 32-record ring, mutex/condition wakeup, overwrite count and readers.
- `fusion.c`: record snapshot and risk calculation outside the ring lock, state-change publish, heartbeat and queued anomaly requests.
- `uplink.c`: record consumption, freshness check, `h.seq = rec.seq`, bounded broker IPC/reconnect, reply handling, CP-B order attempt and CP-A workload.
- `p1_uplink_adapter.c/.h`: private message construction, token injection and CRC implementation; replace or map after P3 confirms the exact production API.
- `p1_anomaly.c/.h`: bounded in-memory anomaly queue; fusion enqueues without broker IPC, and uplink sends pulses on its broker connection.
- `p1_cpa_sync.c/.h`: private `cpa_start`/`cpa_locked` semaphore adapter.
- `p1_log.c/.h`: bounded MPMC event queue, low-priority CSV writer and QNX user trace events; replace/map to P3 `tlog` after its API lands.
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

`fusion` calls `shared_state_publish` only on risk changes; `sampler`, `fusion` and `uplink` call `wd_kick` once per cycle. P2 must supply the actual shared alarm-state lock/condition, `PTHREAD_PRIO_NONE` baseline and `PTHREAD_PRIO_INHERIT` pi_only/resolution configuration, actuator and watchdog. For `--scenario=cpa_controlled`, P2's `cpa_test_thread` must drive the 500 ms trial, 60 ms hog and 2 ms delayed publish from FINAL Section 8.1. The private semaphore API is `p1_cpa_post_start()`, `p1_cpa_wait_locked()`, `p1_cpa_post_locked()`, `p1_cpa_sync_stop()`; P2 should call it or replace it with the agreed shared semaphore interface.

## P3 interfaces and adapters to confirm

`common/flood_msg.h` must match FINAL Section 3.2 exactly: `flood_hdr_t` fields `type, version, kind, src_id, seq, token, ts_ns, len, crc`; the specified `sensor_rec_t` field order; `flood_sensor_msg_t { flood_hdr_t h; sensor_rec_t rec; }`; and `flood_reply_t { int32_t status; uint32_t seq_ack; }`. Required constants include `FLOOD_MSG_TYPE`, `FLOOD_VERSION`, `BROKER_NAME`, `MSG_SENSOR`, `SRC_SENSOR`, reject codes and `PULSE_ANOMALY`. The sender sets `h.seq = rec.seq` and a monotonic send-time `h.ts_ns`; `rec.sample_ts_ns` and `rec.seq` remain unchanged.

Before integration, P3 needs to confirm:

1. Approved per-sensor token source and build configuration. `P1_SENSOR_TOKEN_VALUE=0x513143` was test-only and must not be used in a production build.
2. `common/crc32.h/.c` function signature, CRC variant/initial/final XOR and exact byte span. The local `p1_uplink_adapter` currently uses reflected CRC-32/ISO-HDLC across the header bytes preceding `crc` plus the payload.
3. `common/tlog.h/.c` function signatures and whether the P1 queue/writer should be replaced or mapped. Its current CSV has `ts_ns,module,thread,event,seq,value1,value2,note`, escaped notes, and a low-priority writer.
4. `common/rt_util.h/.c` signature for `rt_print_self()`. `p1_thread_startup()` currently prints `THREAD_START` using `pthread_getschedparam`, checks FIFO priority and pins the thread to CPU 0; map this to the approved helper without losing the verified behavior.
5. Broker reply/sequence semantics and anomaly pulse payload. The QNX fake broker accepted the FINAL test message and rejected an old sequence; it is not production broker validation.

The uplink uses a 100 ms `TimerTimeout` around `MsgSend`, closes a failed connection and retries `name_open` after about one second. A server created with `name_attach(NULL, ...)` receives `_NTO_CHF_UNBLOCK`; its loop must handle `_PULSE_CODE_UNBLOCK` and resolve the pending `rcvid` with `MsgError` or a reply. The fake broker does this. P3 should preserve this handling or use an equivalent bounded-reply design.

Anomaly calls from fusion only enqueue into a fixed-size atomic queue. `MsgSendPulse` runs later on the uplink thread, outside fusion and alarm-state locks. This keeps broker outages from blocking the local alarm path.

## Production Makefile dependency list

There is no top-level Makefile in this checkout; FINAL assigns it to P3. The P1 source list for `sensor_node` is:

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
sensor_node/p1_uplink_adapter.c   # until mapped to approved common APIs
sensor_node/p1_log.c              # until mapped to common/tlog
sensor_node/uplink.c
```

Link with P2's `shared_state.c`, `actuator.c`, `watchdog.c` and controlled `cpa_test_thread`, plus P3's `common/crc32.c`, `tlog.c`, `rt_util.c` as required by the final adapters. Do not include `tests/.build/mock_*` in the production Makefile. Include the QNX pthread library and define the approved sensor token from the build configuration.

## Rebuild the local mock-backed QNX executable

These commands reuse the already installed SDK and existing target. They do not reinstall or recreate the VM. The ignored `mock_common` and `mock_p2` files must exist locally; they are intentionally not committed.

```powershell
$project = 'D:\dunno\0.UTM\Y3S1\Ubiquitous Computing\Group Assignment Materials-20261118\flood-detection-qnx'
$qnxWorkspace = 'D:\Development\Projects\ubic-qnx'
Set-Location $project
. "$qnxWorkspace\scripts\setup_environment.ps1" -SdpPath 'D:\QNX\qnx800'

$qnxArgs = @('-Vgcc_ntox86_64','-std=c11','-D_QNX_SOURCE',
  '-DP1_SENSOR_TOKEN_VALUE=0x513143','-Wall','-Wextra','-Werror',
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

The test token is only for local fake-broker/lifecycle testing. Build production only after adding P3's real common headers and configuration and P2's real sources.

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

P1-01 through P1-07 and P1-09 through P1-11 have P1-owned code and independent QNX tests as listed in `P1_TRACEABILITY.md`; P1-08 is implemented against the documented P2 calls. Production acceptance still requires real P2 shared-state/actuator/watchdog and real P3 common/logger/token/broker integration. P1's CP-A check is only an uplink hook check. The six-run CP-B comparison is independent preliminary evidence, not P4's final integrated group experiment.

## Malaysian Chinese walkthrough

### 整體流程

Sampler 每 100 ms 由 QNX timer pulse 喚醒。Pulse 使用明確的 `PRIO_SAMPLER`，避免 QNX 把接收 thread 降到 process 初始 priority。Sampler 一次設定 `seq` 和 monotonic `sample_ts_ns`，之後將 immutable record 放入 32 格 ring buffer。Fusion 在 lock 內只複製 record，離開 lock 後才做 median、驗證和 risk 計算。

### Uplink、alarm 和 CP-B

Fusion 將 anomaly 放入固定容量的 atomic queue；uplink thread 才呼叫 broker 的 `MsgSendPulse`，所以 broker 故障不會卡住 fusion 的本地 alarm。一般 sensor message 保留原本 `rec.seq`/`rec.sample_ts_ns`，header 使用 `h.seq = rec.seq` 和傳送時間 `h.ts_ns`。Baseline CP-B 故意先送新 seq，再送 hold 住的舊 seq；resolution 用 ring buffer。六次 QNX flood-rise 測試中，baseline 有 1800 個 `RACE_DETECTED`，resolution 是 0；兩者的 state-transition reference mismatch 都是 0。

### P2/P3 整合界線

目前 full-process 測試的 actuator、watchdog、shared state 和 message contract 都是 local test stub。真正整合時，P2 要接上 `shared_state_*`、`wd_*` 和 controlled CP-A test thread；P3 要確認 message/token/CRC、`tlog`、`rt_print_self` 與 broker 的 unblock-pulse handling。不能把這些 mock-backed 結果寫成完整 group integration PASS。
