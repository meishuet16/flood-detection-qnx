# P1 handoff: build, run and explain

## Scope and build status

The P1 C sources and focused tests are in `sensor_node/`. There is no production `uplink.c`, P3 `common/` contract or P2 actuator/watchdog implementation in this checkout, so a clean production `sensor_node` build and full group integration are blocked. The full-process executable below is deliberately mock-backed: its P2/P3 stubs live under the ignored `sensor_node/tests/.build/mock_*` directories and are not committed. It demonstrates P1 lifecycle behavior on QNX; it is not the production group binary.

## Reuse the existing QNX environment

Run these commands in PowerShell. They reuse the existing SDK, workspace and target; do not run `Create`.

```powershell
$project = 'D:\dunno\0.UTM\Y3S1\Ubiquitous Computing\Group Assignment Materials-20261118\flood-detection-qnx'
$qnxWorkspace = 'D:\Development\Projects\ubic-qnx'
Set-Location $project
. "$qnxWorkspace\scripts\setup_environment.ps1" -SdpPath 'D:\QNX\qnx800'
```

If the existing VM is stopped, start it and read its current address:

```powershell
& "$qnxWorkspace\scripts\manage_target.ps1" -Action Start
& "$qnxWorkspace\scripts\manage_target.ps1" -Action GetIP
```

The verified SSH alias is `ubic-qnx`, configured in `D:\Development\Projects\ubic-qnx\.local\ssh_config`. Confirm the target is QNX with `ssh -F "$qnxWorkspace\.local\ssh_config" ubic-qnx "uname -s"`. Use the IP printed by `GetIP` if the alias or target address changes.

## Build commands

From an initialized PowerShell in the project root, these standalone test builds use only P1 sources:

```powershell
New-Item -ItemType Directory -Force sensor_node\tests\.build | Out-Null
qcc -Vgcc_ntox86_64 -std=c11 -D_QNX_SOURCE -Wall -Wextra -Werror `
  sensor_node\p1_sensor_logic.c sensor_node\tests\test_sensor_logic.c `
  -o sensor_node\tests\.build\test_sensor_logic
qcc -Vgcc_ntox86_64 -std=c11 -D_QNX_SOURCE -Wall -Wextra -Werror `
  sensor_node\ringbuf.c sensor_node\tests\test_ringbuf.c `
  -o sensor_node\tests\.build\test_ringbuf
```

The full lifecycle check was cross-compiled with the following exact source set and local test-only include directories. `sensor_node/tests/.build/mock_common` and `mock_p2` are ignored local files and will not exist in a fresh clone.

```powershell
$qnxArgs = @('-Vgcc_ntox86_64','-std=c11','-D_QNX_SOURCE','-Wall','-Wextra','-Werror',
  '-I','sensor_node','-I','sensor_node/tests/.build/mock_common',
  '-I','sensor_node/tests/.build/mock_p2')
$qnxSources = @(
  'sensor_node/main.c','sensor_node/p1_options.c','sensor_node/p1_runtime.c',
  'sensor_node/sampler.c','sensor_node/ringbuf.c','sensor_node/fusion.c',
  'sensor_node/p1_sensor_logic.c','sensor_node/p1_cpb.c','sensor_node/p1_anomaly.c',
  'sensor_node/tests/.build/mock_p2/shared_state_stub.c',
  'sensor_node/tests/.build/mock_p2/watchdog_stub.c',
  'sensor_node/tests/.build/mock_p2/thread_stubs.c')
qcc @qnxArgs @qnxSources -o sensor_node/tests/.build/sensor_node_mocked
```

The command was verified with the existing licensed QNX 8.0 `qcc` and `-Werror`. A full production build needs P2/P3's real files and approved shared interfaces.

## Deploy, run and retrieve a log

The example deploys the mock-backed executable to the existing QNX target. It records a separate log for each run and copies it back into the ignored D: evidence directory.

```powershell
$sshConfig = "$qnxWorkspace\.local\ssh_config"
$binary = Join-Path $project 'sensor_node\tests\.build\sensor_node_mocked'
scp -F $sshConfig -o MACs=hmac-sha2-512-etm@openssh.com `
  $binary ubic-qnx:/tmp/p1_sensor_node
```

Run one scenario at a time; replace the remote command and log name as shown:

```powershell
# Normal, 5 seconds
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/p1_sensor_node && /tmp/p1_sensor_node --mode=resolution --duration=5 --seed=42 --scenario=normal > /tmp/p1-normal.log 2>&1'

# Rising flood, 60 seconds
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/p1_sensor_node && /tmp/p1_sensor_node --mode=resolution --duration=60 --seed=42 --scenario=flood_rise > /tmp/p1-flood-rise.log 2>&1'

# Flash flood, 2 seconds
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/p1_sensor_node && /tmp/p1_sensor_node --mode=resolution --duration=2 --seed=42 --scenario=flash > /tmp/p1-flash.log 2>&1'

# Sampler stall/degraded recovery, 4 seconds
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/p1_sensor_node && /tmp/p1_sensor_node --mode=resolution --duration=4 --seed=42 --scenario=stall_sampler > /tmp/p1-stall.log 2>&1'

# CP-B comparison: run once in each mode
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/p1_sensor_node && /tmp/p1_sensor_node --mode=baseline --duration=1 --seed=42 --scenario=normal > /tmp/p1-cpb-baseline.log 2>&1'
ssh -F $sshConfig ubic-qnx 'chmod 700 /tmp/p1_sensor_node && /tmp/p1_sensor_node --mode=resolution --duration=1 --seed=42 --scenario=normal > /tmp/p1-cpb-resolution.log 2>&1'
```

Retrieve a run log (repeat for the desired filename):

```powershell
$evidence = Join-Path $project 'sensor_node\tests\.build\evidence'
New-Item -ItemType Directory -Force $evidence | Out-Null
scp -F $sshConfig ubic-qnx:/tmp/p1-flood-rise.log (Join-Path $evidence 'p1-flood-rise.log')
Get-Content (Join-Path $evidence 'p1-flood-rise.log')
```

The mock-backed lifecycle runs are useful for demonstrating the P1 sampler/fusion path and CP-B comparison. The mocked P2/P3 threads do not verify the real watchdog, actuator, broker or telemetry process. Do not describe those runs as full group integration.

## Saved QNX evidence

The detailed run summaries are kept on D: at:

- `sensor_node/tests/.build/evidence/p1-qnx-tests-20261205.txt`
- `sensor_node/tests/.build/evidence/ringbuf-soak-20261205.txt`

The ring-buffer run lasted 600 seconds: 6000 published, 6000 consumed, 0 skipped, 5968 overwrites. Flood-rise changed state at seq 169/337/499. CP-B observed 10 races in 10 baseline samples and 0 in the resolution run. A QNX fake broker received an anomaly pulse carrying level 2600 mm. Mock use and other acceptance gaps are itemized in `P1_TRACEABILITY.md`.

No P1 application `.kev` trace was captured. The existing Momentics trace in the separate `ubic-qnx` workspace is environment-smoke evidence, not evidence from this flood application; do not present it as a P1 trace. To open that existing environment trace, start the existing workspace with:

```powershell
& 'D:\QNX\qnxmomenticside\qdec.exe' -data 'D:\Development\Projects\ubic-qnx\.local\momentics-workspace'
```

In Momentics, refresh the existing `qnx-evidence` project and open its `.kev` file. A P1-specific trace still needs to be captured and reviewed separately.

## Source map

- `main.c`, `app.h`: CLI, app configuration, QNX channel setup, worker lifecycle, scheduling and shutdown.
- `sampler.c`: 100 ms monotonic timer pulse, sensor record creation, sequence/timestamp assignment, ring-buffer publish and sampler heartbeat.
- `p1_sensor_logic.c/.h`: five simulated channels, deterministic scenarios, faults, validity checks, median filter, risk transitions and flash confirmation.
- `ringbuf.c/.h`: fixed 32-record circular buffer, mutex-protected immutable snapshots, condition-variable wakeup, overwrite count and reader wait.
- `fusion.c`: snapshot consumption, filtering/risk computation outside the ring-buffer lock, changed-state publish to P2, heartbeat and supplementary anomaly pulse.
- `p1_runtime.c/.h`, `p1_options.c/.h`: QNX channel/pulse shutdown helpers, thread startup/affinity reporting and fault-option setup.
- `p1_anomaly.c/.h`: cached QNX broker connection, pulse send, failure recovery/reconnect and connection cleanup.
- `p1_cpb.c/.h`, `p1_fusion_metrics.h`: CP-B split-update baseline, consistent ring-buffer mode and race counter.
- `tests/`: focused sensor, sampler, ring-buffer, fusion, CP-B and anomaly tests; `ringbuf_soak.c` is the ten-minute soak harness.

## Malaysian Chinese walkthrough

### 整體流程

每 100 ms，QNX timer 透過 `SIGEV_PULSE` 喚醒 `sampler`。Timer pulse 讓 thread 等待核心事件，不需要用 `sleep` 自己估算週期。Sampler 生成五個模擬感測值：水位 `level_mm`、雨量 `rain_um_h`、流速 `flow_mlps`、溫度 `temp_dc`、濕度 `hum_dpct`。`seed` 相同就會產生可重現的數據。每筆資料只在 sampler 設定一次 `seq` 和 `CLOCK_MONOTONIC` 時間戳，之後保持不變。

Sampler 把完整 record 放入 32 格 ring buffer。Mutex 保護多欄位 record，避免 fusion 在 sampler 更新到一半時讀到新舊欄位混在一起。Condition variable 會在有新 record 時喚醒 fusion。Fusion 只在 lock 內複製 record，離開 lock 後才做 median、檢查和 risk 計算，縮短 critical section。

### Filter 和 flood risk

五筆水位的 median filter 會先排序最近五筆有效水位，再取中間值；單一 spike 通常不會改變 median。超出範圍、過期（超過 500 ms）、missing 或連續 10 筆不變的資料會被拒絕或標記 degraded。單筆大於 500 mm 的水位跳升不會馬上當真；下一個連續 sample 要在 100 mm 內確認。確認時用 validated raw water level 進入 CRITICAL，避免等 median 慢慢升高。

目前 entry 門檻是：有效原始水位達 2500 mm 進入 CRITICAL；median 達 2000 mm 進入 WARNING；median 達 1700 mm 且雨量至少 30000 um/h 也會進入 WARNING；median 達 1500 mm 或偵測到上升趨勢進入 ADVISORY。雨量本身不能觸發 CRITICAL。CRITICAL 需要 acknowledgement 才能按 hysteresis 條件退出。長時間沒有有效資料會進 DEGRADED，之後需要五筆有效 sample 才恢復。

### P1 和其他成員的介面

Risk 改變時，fusion 呼叫 P2 的 `shared_state_publish(risk, seq, sample_ts_ns, level_mm)`，供 actuator 使用。Sampler 和 fusion 會送 watchdog heartbeat。這些呼叫已用本機測試 stub 編譯和執行；真正的 P2 production headers/source 還沒進 repo，因此不能說實際 actuator/watchdog 整合已通過。

水位一秒內上升至少 200 mm，或 risk 新進入 CRITICAL 時，fusion 在本地 alarm publish 後嘗試送 QNX anomaly pulse。QNX fake broker 實際收到了 level 2600 mm。P3 的正式 pulse constants、payload contract 和 broker 尚未提供；真 broker 的 receipt 還沒驗證。Broker 不在時，pulse failure 不會取消本地 CRITICAL alarm。

### CP-B 和 CP-A

CP-B baseline 故意先更新水位和 sequence，再等 2 ms 才完成其他欄位。Fusion 有機會看到同一筆 record 的欄位不同步。欄位使用 atomic，避免 C 語言未定義行為；這個實驗展示的是不一致 snapshot。Resolution 改用 mutex 保護完整 ring-buffer record，實測 baseline 10 筆中偵測 10 次，resolution 偵測 0 次。

CP-A 是 P2 主導的 priority-inversion 實驗。P1 的 main 提供 `cpa_controlled` scenario 和 `cpa_test_thread` 啟動位置，但目前真正的 uplink workload、`cpa_start`/`cpa_locked` semaphore handshake 和一致的 PTHREAD_PRIO_NONE/INHERIT 實驗還未完成。那些由 P2/P3 負責的介面不在 checkout，故不能宣稱 CP-A 結果或 priority-inheritance deadline 保證。

## Demo 建議和常見問題

1. 先展示 `P1_TRACEABILITY.md`，說明哪些是 QNX 實測、哪些使用 P2/P3 stub、哪些被依賴阻擋。
2. 展示 flood-rise 的 `STATE` 記錄與 seq 169/337/499，然後展示 flash 的 confirming sample 和 fake-broker `PULSE` 收件結果。
3. 對比 CP-B baseline 的 10 races 和 resolution 的 0 races，再展示 10-minute ring-buffer 統計。
4. 以 sampler 的 FIFO priority 20、fusion 28 和 measured timer interval/jitter 作為 VM observation；說明這些量測不是 mathematically proven WCET，也不是實體硬體保證。
5. 結尾清楚指出 uplink、真 broker、P2 watchdog/actuator、CP-A semaphore experiment 和 P1 `.kev` trace 還未完成。

**為什麼要用 median？** 去掉單一 spike 對趨勢判斷的影響；critical entry 仍使用已確認的 raw level，避免 median 造成不必要延遲。

**為什麼 ring buffer 要 lock？** 水位、序號和其他 sensor 欄位必須來自同一筆 sample，不能讀到一半被另一個 thread 改掉。

**Broker 故障時 flood alarm 會消失嗎？** 不會。Risk 先發布到本地 shared state，再嘗試送補充 pulse；pulse 失敗不會撤銷本地 alarm。

**量到 100 ms sampling 是否代表 hard real-time 保證？** 不是。這是單核 QNX VM 的實際觀測值；它不能證明所有情況下的最壞執行時間。

**為什麼 uplink 沒完成？** P3 擁有的訊息 header、token、CRC、logger 和 broker production contract 尚未在 repository 提供，不能自行猜一套協定代替它。
