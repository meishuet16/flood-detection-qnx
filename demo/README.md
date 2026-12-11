# Smart Flood Detection QNX — Demo 录制完整指南（6–8 分钟）

> 全部命令都在 P2 的电脑上实测过（2026-12-11，main `f189a79`，VM `vbox-qnx800-x86_64`，**1 vCPU / 1 GB**，IP `192.168.56.101`）。
> 正式实验结果（15 次 60 秒 + 故障场景）在本文最后的 **第 6 节**，report Table 4.1–4.4 直接用。

---

## 0. 画面布局：三格终端（Windows Terminal 一个窗口）

> **最终录制脚本（逐页台词 + 什么时候切 demo）：[`presentation/DEMO_SCRIPT.md`](../presentation/DEMO_SCRIPT.md)**。
> Demo 已经真实录屏好，放在 slides 第 6、9、11、13 页。下面的现场操作是备用（老师要看 live 时用）。

```
┌──────────────────────────────┬──────────────────────────────┐
│                              │  右上：Internal Logs (QNX)    │
│  左：Dashboard               │  follow_logs.sh 自动跟最新 run │
│  python host/dashboard.py    │  THREAD_START / ACTUATOR /    │
│  每秒一包 UDP 数据             │  RACE_DETECTED / HB_MISS      │
│                              ├──────────────────────────────┤
│                              │  右下：Experiment Runner (QNX)│
│                              │  打 demo.sh 命令               │
└──────────────────────────────┴──────────────────────────────┘
```
- `demo\prep_demo.ps1` 最后会自动开这个三格窗口（或单独跑 `demo\open_layout.ps1`）。
- 用 Zoom / Meet 录：分享整个屏幕 + 四个人开摄像头。

---

## 1. 录前准备 / 每次电脑或 VM 重启后（不用录）

> **只要电脑或 VM 重启过，就从 1.1 重新做一次。** VM 关机后不会自己开，IP 也可能变；1.1 的脚本会开 VM、重新找 IP、重新编译和拷贝（重复跑没关系），并清掉 VM 上旧的 demo log（VM 的 `/tmp` 只有约 63 MB）。下面所有路径都是相对 **repo 根目录**（例如 `C:\Users\User\OneDrive\Documents\ubiquitous\flood-detection-qnx`）。

### 1.0 一次性前提（已经做好的话跳过）
- Oracle VirtualBox 7.x、QNX SDP 8.0 装在 `%USERPROFILE%\qnx800`，Python 3 + `pip install -r host/requirements.txt`
- VM：1 vCPU、1 GB、Host-Only 网卡（本机 VM 名 `vbox-qnx800-x86_64`；demo laptop 是 `floodqnx`）
- 私人 demo token 文件 `p3-demo-tokens.local.ps1` 和 `p3-demo-tokens.local.env`（**不在 Git 里**），放在 `%LOCALAPPDATA%\P3FloodDemo\` 或 `%USERPROFILE%\Downloads\`
- ssh key 已经能免密码登录 VM

### 1.1 一键准备（开 VM → 找 IP → make all → 拷贝 → 开两个窗口）
在 repo 根目录开 PowerShell：
```powershell
powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1
```
VM 名不一样（例如 demo laptop）就加参数：
```powershell
powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1 -VmName floodqnx
```
最后看到：
- `VM IP = 192.168.56.xxx`（IP 会自动找，重启后变了也没关系）
- `pidin info` 显示 `FreeMem:...MB/1023MB` 和只有一行 `Processor1`
- `READY.`

脚本会**自动开两个新窗口**：标题 `Dashboard`（已经在跑 dashboard）和 `QNX`（已经 ssh 进 VM）。把 QNX 放左、Dashboard 放右，就可以直接跳到 1.4。
（不想自动开窗口：加 `-NoWindows`，然后照 1.2、1.3 手动开。）

### 1.2 手动开右边 Dashboard 窗口（脚本已开就跳过）
在 repo 根目录：
```powershell
python host/dashboard.py --bind=0.0.0.0 --port=5005 --silence-timeout=3
```
出现 `Dashboard listening on 0.0.0.0:5005 (UDP). Ctrl+C to stop.` 就好，然后**先别动它**，等 QNX 那边跑起来它就会自动刷新。
- 一开始会印 `UDP status: NO DATA (waiting for the first valid packet)` —— 正常。
- 如果 QNX 跑了它还是 NO DATA → Windows 防火墙弹窗点 **Allow**（或在防火墙里允许 Python 的 UDP 5005）。

### 1.3 手动开左边 QNX 终端（脚本已开就跳过；IP 用 1.1 印出来的）
```powershell
ssh -o MACs=hmac-sha2-256 root@192.168.56.101
```
（不加 `-o MACs=hmac-sha2-256` 会报 `Corrupted MAC on input`。）

### 1.4 先试跑一次（不录），确认两边都正常
```sh
sh /tmp/flood-demo/demo.sh resolution flash 5
```
右边 Dashboard 要出现几行 `sensor=CURRENT DATA ... risk=CRITICAL` 和 `** ANOMALY **`。

### 1.5 录屏
电脑没装 OBS → 最简单：**Zoom / Google Meet / Teams 开会，四个人开摄像头，你分享整个屏幕，按 Record**。一次过就同时有屏幕 + 四张脸（作业要求 "all members with faces visible"）。

---

## 2. Dashboard 每一行是什么意思（P4 讲的时候要指着说）

Dashboard 每秒收到一个 UDP JSON 包（来自 QNX 的 `telemetry_genai_client` → bridge thread），印 4 行：

```
[11:20:12] sensor=CURRENT DATA risk=WARNING   level=2150 mm   accepted=87 rejected=0 queue=1/64 drops=0  ** ANOMALY **
  1-minute water level: 1047..2150 mm  .:-=+*#%@
  mean=1143 mm  max=2150 mm  rise=29 mm/s
  reject codes: none  packet=7
```

| 字段 | 意思 | 要讲的重点 |
|---|---|---|
| `[时间]` | Windows 收到包的时间 | 每秒一包 = aggregator 1 s 周期（τ7, prio 10 RR） |
| `sensor=CURRENT DATA` | 最新样本 ≤ 500 ms 内 | 数据新鲜 |
| `sensor=STALE DATA` | 样本超过 500 ms | 不把旧数据当安全 |
| `sensor=NO DATA` | broker 还没收到第一笔 | 启动时 |
| `sensor=AGE UNKNOWN` | 只有 anomaly pulse、没有时间戳 | pulse 不带 timestamp |
| `risk=` | NORMAL / ADVISORY / WARNING / CRITICAL / DEGRADED | 来自 broker 最新接受的记录 |
| `level=` | 水位（mm） | 2500 mm 以上 = CRITICAL |
| `accepted / rejected` | broker 累计接受 / 拒绝数 | 正常模式 rejected=0 |
| `queue=1/64 drops=0` | aggregator→bridge 有界队列的 high-water / 丢弃数 | P4-05：容量 64，满了丢最旧 |
| `** ANOMALY **` | broker 用 `MsgDeliverEvent` 推过来的异常事件 | 比周期包更早到（P4-03） |
| `1-minute water level` | 最近 60 个水位的字符曲线（`.` 低 → `@` 高） | 水位曲线 |
| `mean / max / rise` | 1 分钟平均、最大、上涨速度 mm/s | P4-02 aggregator 统计 |
| `reject codes:` | 每种拒绝码数量，例如 `E_REPLAY:50` | CP-B baseline 会看到 E_REPLAY |
| `packet=` | UDP 包序号 | |
| `UDP status: STALE DATA LINK (no valid packet for 3.0 s)` | 3 秒没收到包 | QNX 跑完 / telemetry 被杀时出现 |
| `Display-only status summary (template): ...` | 每 30 秒一次的文字摘要 | **P4-07 GenAI offloader（template 版）**，明确说 *display-only, does not affect alarms* |

> 重点一句话：**Dashboard 只是显示，警报决定全部在 QNX 的 sensor_node 里面完成；Dashboard 关掉警报照样响。**

---

## 3. `demo.sh` 是什么

QNX 里的 `sh /tmp/flood-demo/demo.sh <mode> <scenario> [秒数]`：
1. 按顺序启动 `ipc_security_broker` → `sensor_node` → `telemetry_genai_client`，同时开 `tracelogger` 录 `.kev`；
2. 跑 warm-up 2 秒 + 你给的秒数；
3. 结束后印三段输出：**sensor_node (P1+P2)**、**telemetry (P4)**、**broker (P3)**。

跑的时候左边会停住一段时间（大约 秒数 + 15 秒）——**这段时间镜头切到右边 Dashboard 讲解**，剪辑时可以 2× 加速。

---

## 4. 逐段录制脚本

### 🎬 0:00–1:30 · P1 —— Sensor、Context awareness、CP-B

| 步骤 | 做什么 | 画面上要指出来的 | 建议台词（英文） |
|---|---|---|---|
| 1 | Slides：SDG 11/13、Flood Tracker 论文、5 个模拟传感器、风险状态机表 | — | "We adapted Flood Tracker (Al Amin et al., 2026) into a QNX software-in-the-loop prototype for SDG 11 and 13." |
| 2 | 左边打 `uname -a; pidin info \| head -4` | `QNX ... 8.0.0`、`1023MB`、只有一个 `Processor1` | "This is a real QNX 8.0 virtual target with one CPU and 1 GB RAM." |
| 3 | `sh /tmp/flood-demo/demo.sh resolution flash 5` | **右边**：水位跳高，`risk=CRITICAL`、`** ANOMALY **`。**左边**：`THREAD_START ... priority=20/28/15/30/24 expected=...`；`ACTUATOR risk=CRITICAL pump=ON siren=RED gate=CLOSED seq=12 latency_ms=0.0xx`；`PULSE seq=12 level_mm=2603`；`SAMPLER_SUMMARY mean_interval_ns≈100000000 overruns=0` | "Every 100 ms the sampler is released by a POSIX timer pulse. A flash flood reaches CRITICAL at sample 12; the actuator turns on the pump, red siren and closes the gate in about 0.04 ms — well under the 20 ms deadline — and an anomaly pulse goes to the broker." |
| 4 | `sh /tmp/flood-demo/demo.sh baseline flood_rise 10` | **左边**：`mutex_protocol=PTHREAD_PRIO_NONE`、`RACE_DETECTED count=...`（很大）、`UPLINK_SUMMARY ... replayed=... out_of_order=...`；broker `code5=`（E_REPLAY）> 0。**右边**：`reject codes: E_REPLAY:..` | "In baseline the sampler updates level and rainfall without a lock, with a 2 ms window, so fusion reads torn snapshots — every record is a race. Old records are also re-sent and the broker rejects them as E_REPLAY." |
| 5 | `sh /tmp/flood-demo/demo.sh resolution flood_rise 10` | `RACE_DETECTED count=0`、`replayed=0 out_of_order=0`；broker `SECURITY_STATE ... rejected=0`；右边 `reject codes: none` | "With a mutex-protected ring buffer of immutable records and sequence checking, races and replays drop to zero." |
| 6 | Slides：CP-B 正式结果表（第 6 节） | — | 念数字 |

### 🎬 1:30–3:00 · P2 —— Actuator、Watchdog、CP-A（你的部分）

| 步骤 | 做什么 | 画面上要指出来的 | 建议台词 |
|---|---|---|---|
| 1 | Slides：架构图 + Ti/Ci/Di/Pi 表 + CP-A 受控试验 4 步（uplink 15 拿锁 → hog 22 → trigger 29 → actuator 30） | — | "CP-A is priority inversion. Each 500 ms trial: the priority-15 uplink takes the alarm-state lock, a priority-22 hog spins for 60 ms, then a priority-29 publisher needs the lock so the priority-30 actuator can respond." |
| 2 | `sh /tmp/flood-demo/demo.sh baseline cpa_controlled 10` | `mutex_protocol=PTHREAD_PRIO_NONE`；`THREAD_START role=cpa_test priority=29`、`role=cpa_hog priority=22`；一排黄/绿 `ACTUATOR ... latency_ms=87–96`；`ACTUATOR_SUMMARY ... deadline_misses=`（几乎全部） | "Without priority inheritance the hog preempts the lock holder: about 90 ms latency, every trial misses the 20 ms deadline." |
| 3 | `sh /tmp/flood-demo/demo.sh pi_only cpa_controlled 10` | `mutex_protocol=PTHREAD_PRIO_INHERIT`；`latency_ms≈40.0`；还是 miss | "With PTHREAD_PRIO_INHERIT the uplink is boosted above the hog, so the hog's 60 ms disappears — but the 40 ms critical section remains. Priority inheritance alone is not enough." |
| 4 | `sh /tmp/flood-demo/demo.sh resolution cpa_controlled 10` | `latency_ms≈0.01–0.03`；`deadline_misses=0` | "With inheritance plus a copy-only critical section, latency is about 20 microseconds and there are zero misses." |
| 5 | `sh /tmp/flood-demo/demo.sh resolution stall_sampler 8` | 依次出现：`WATCHDOG HB_MISS thread=sampler` → `ACTUATOR risk=NORMAL+WD_DEGRADED pump=OFF siren=YELLOW` → `STATE seq=20 risk=4`（4 = DEGRADED）→ `WATCHDOG heartbeats recovered` → `ACTUATOR risk=NORMAL ... siren=OFF` → `STATE seq=25 risk=0` | "The sampler is stalled for one second. The 250 ms watchdog reports a missed heartbeat, the actuator fails safe with a yellow warning within half a millisecond, the state goes DEGRADED, and it recovers to NORMAL after five valid samples." |
| 6 | 切到 **VS Code System Profiler**（见第 5 节），先开 baseline、再开 pi_only 的 wide trace | baseline：`cpa_test`(tid 8, 29) 状态 **MUTEX**，`cpa_hog`(tid 9, 22) RUNNING，`uplink`(tid 5) 一直 **15**；pi_only：`uplink`(tid 5) 变成 **priority 29**，hog 只能 READY | "The kernel trace confirms it: in baseline the uplink stays at priority 15 and the hog runs; with PTHREAD_PRIO_INHERIT the uplink inherits priority 29 from the blocked publisher." |
| 7 | 打开 `demo\results\analysis\cp-a_latency_boxplot.png` | 三个箱子对 20 ms 红线 | "Across three 60-second runs per mode — 360 trials each — baseline averaged 92.6 ms with 360 misses, PI-only 40.1 ms still with 360 misses, and resolution 12 microseconds with zero misses." |

### 🎬 3:00–4:30 · P3 —— IPC & Security

| 步骤 | 做什么 | 画面上要指出来的 | 建议台词 |
|---|---|---|---|
| 1 | Slides：IPC 序列图（`name_attach("flood_broker")`、MsgSend/MsgReceive/MsgReply、pulse、`MsgDeliverEvent`）+ 安全机制表 | — | "The broker is a separate process; sensor_node talks to it only through native synchronous message passing." |
| 2 | `sh /tmp/flood-demo/demo.sh resolution bad_msg 8` | 8 行 `FAULT_CASE ... wrong_version expected=-1 actual=-1 PASS` … `actuate_policy expected=-8 actual=-8 PASS`；broker `SECURITY_REJECT_COUNTS code1=1 ... code8=1`；右边 `rejected=` 增加、`reject codes: E_VERSION:1, ...` | "The fault harness sends eight malformed messages — wrong version, length, CRC, token, replayed sequence, stale timestamp, out-of-range value and an ACTUATE command — and each is rejected with the correct code. Telemetry has no actuator authority." |
| 3 | `sh /tmp/flood-demo/demo.sh resolution kill_telemetry 15` 然后 `grep DISCONNECT /tmp/flood-demo/logs/*kill_telemetry_r1/broker_gen1/*.csv` | `"DISCONNECT" ... "kernel disconnect"`；broker `BROKER_STOP result=0`；右边 10 秒后 `STALE DATA LINK` | "When telemetry is killed the kernel sends _PULSE_CODE_DISCONNECT; the broker cleans up the client and keeps running." |
| 4 | `sh /tmp/flood-demo/demo.sh resolution kill_broker 30` | `(restarted broker gen2)`；`UPLINK_SUMMARY ... disconnects=N`，但 `accepted` 继续增加；sensor_node `SHUTDOWN_OK` | "If the broker dies, the local alarm path inside sensor_node keeps working, and the uplink reconnects automatically after the broker restarts." |
| 5 | Slides：QNX vs FreeRTOS vs µC/OS-II 矩阵 | — | 结论 |

### 🎬 4:30–6:30 · P4 —— Dashboard、Fault injection、Results

| 步骤 | 做什么 | 画面上要指出来的 | 建议台词 |
|---|---|---|---|
| 1 | `sh /tmp/flood-demo/demo.sh resolution flood_rise 40`（镜头主要拍**右边**） | 照第 2 节逐行讲：水位曲线越来越高、`risk` 从 NORMAL → ADVISORY（约第 17 秒）→ WARNING（约第 34 秒）、`accepted` 增加、`queue=1/64 drops=0`；30 秒时出现 `Display-only status summary (template)`；结束 3 秒后 `STALE DATA LINK` | "The telemetry client pulls a snapshot from the broker every second, aggregates 1-minute statistics and sends JSON over UDP. Anomalies arrive asynchronously. The 30-second summary is display-only and never affects alarms." |
| 2 | `sh /tmp/flood-demo/demo.sh resolution host_down 8` → 看到 `Close the Windows dashboard now` 时，到**右边按 Ctrl+C**，回左边按 **Enter** | `TELEMETRY_COUNTS udp_sent=... udp_failures=...`、`TELEMETRY_STOP result=0`，sensor_node 照常 `SHUTDOWN_OK` | "Closing the dashboard does not block telemetry or the local alarm." |
| 3 | **重新开 Dashboard**（1.2 的命令） | | |
| 4 | `sh /tmp/flood-demo/demo.sh resolution burst 8` | broker `BROKER_COUNTS replies=... errors=0`、`max_active=` | "200 telemetry requests in one second — the broker stays responsive." |
| 5 | `sh /tmp/flood-demo/demo.sh resolution cpu_hog 10` | `THREAD_START role=fault_harness policy=1 priority=22`（FIFO 22）；sensor `SAMPLER_SUMMARY ... max_interval_ns≈357000000 overruns=0`、`deadline_misses=0`、没有 HB_MISS | "A free-running priority-22 hog busy-waits 300 ms every second. Because it outranks the priority-20 sampler, sampling intervals stretch up to about 357 ms, but no samples are lost, the watchdog never fires and there are no deadline misses. This is why the CP-A numbers come from the controlled trials instead." |
| 6 | 打开正式结果图 + 表（第 6 节）：`demo\results\analysis\cp-a_latency_boxplot.png` | 念表 | "All numbers are maximum observed latency under the declared load — not a proven WCET." |

### 🎬 6:30–7:00 · 四个人一起结尾

---

## 5. System Profiler（VS Code）怎么开、要截什么

trace 已经准备好（2026-12-11 录的 **wide-mode** `tracelogger -w`，有每个线程的 priority）：
```
traces\wide_20261211\baseline\cpa_baseline_wide.kev
traces\wide_20261211\pi_only\cpa_pi_only_wide.kev
traces\wide_20261211\resolution\cpa_resolution_wide.kev
```
（15 次正式 run 各自也有 `logs\formal_20261211\<run>\traces\system.kev`，那些是 fast mode，看得到阻塞但看不到 priority。）

**sensor_node 线程对照表**（在 trace 里用 tid 认）：

| tid | 线程 | 原本 priority |
|---|---|---|
| 3 | sampler | 20 |
| 4 | fusion | 28 |
| **5** | **uplink（拿锁的低优先级线程）** | **15** |
| 6 | actuator | 30 |
| 7 | watchdog | 24 |
| **8** | **cpa_test trigger（要锁的高优先级线程）** | **29** |
| **9** | **cpa_hog（中优先级干扰）** | **22** |

**步骤（2026-12-11 在 VS Code QNX Toolkit 1.2.0 实测可用）：**
1. VS Code 打开 repo 根目录，在 Explorer 里直接点 `.kev` 文件，会用 **QNX Kernel Event Trace** 编辑器打开（上面 Timeline、下面事件表）。打不开就右键 tab → *Reopen Editor With…* → *QNX Kernel Event Trace*。弹出 "Select artifact type of project to build" 按 **Esc**。
2. 打开 **`cpa_pi_only_wide.kev`**，左边 **Owner Filters** 的 Filter 输入 `sensor_node`，全部取消勾选，只勾 **`sensor_node (7553051) - Thread 5 (5)`** 和 **`Thread 8 (8)`**。
3. 下面事件表的 Filter 输入 **`29`**（注意：Filter 是按单词分开匹配的，输入 `tid 5 priority 29` 会把所有 priority 29 的行都显示出来，所以要配合 Owner Filters）。
4. 拖滚动条到 Time ≈ **1,014,85x,xxx ns**（Event 21526 附近），会看到：
   - `21526  Thread 5  READY    … tid 5 priority 29`
   - `21527  Thread 8  MUTEX    … tid 8 priority 29`
   - `21528  Thread 5  RUNNING  … tid 5 priority 29`
   
   点 21528 让左下 Details 显示，**截图①**。同样的模式在 ≈1.5198 s 再出现一次（Event 27344–27346）。
5. 切到 **`cpa_baseline_wide.kev`**（上面和下面两个 tab 都切），Owner Filters 只勾 **`sensor_node (7479323)`** 的 Thread 5 和 Thread 8，Filter 输入 `29`：**只有 Thread 8，没有 Thread 5**。**截图②**。
6. （可选）`cpa_resolution_wide.kev`：tid 8 几乎不进 MUTEX。
7. 截图放 report **Appendix C**；video 里 P2 段直接在 VS Code 展示同样画面。

已截好的图：`demo\results\profiler\pi_only_boost_1.015s.png`、`pi_only_boost_1.520s.png`、`baseline_no_boost.png`。

**文字证据（`traceprinter` 解码）：** `demo\results\PRIORITY_INHERITANCE_EVIDENCE.txt`
- pi_only：uplink (tid 5) 平时 15，持锁时以 **29** 运行（54 个 priority-29 事件）
- baseline：uplink **从未以高于 15 的优先级运行**（7,279 个 priority-15 事件；另有 2 个 kernel 内部的 `READY priority 254`，是 procnto clock thread 等 kernel mutex 造成的，下一事件即 `RUNNING priority 15`，与应用 mutex 无关）
- 关键片段：`THMUTEX tid:8 priority:29` → `THRUNNING tid:5 priority:29`


---

## 6. 正式实验结果（L4，已跑完）

完整表格（report Table 4.1–4.4 直接用）：`demo\results\FORMAL_RESULTS.md`
图：`demo\results\analysis\cp-a_latency_boxplot.png`、`cp-b_latency_boxplot.png`
原始 log + .kev：`logs\formal_20261211\`（22 个 run，每个有 `run_info.txt`；**git-ignored，只在录制那台电脑上**，交 code zip 时一起打包）

条件：1 vCPU / 1 GB / host-only，seed 42，每次 10 s warm-up + 60 s，main `f189a79`。

**CP-A（每种 mode 3 × 60 s = 360 trials）**

| | Baseline | PI-only | Resolution |
|---|---|---|---|
| latency mean / max | 92.63 / 98.99 ms | 40.06 / 42.30 ms | 0.012 / 0.049 ms |
| deadline miss (>20 ms) | 360/360 | 360/360 | **0/360** |
| publisher 被锁阻塞 mean / max | 93.35 / 99.90 ms | 40.81 / 44.00 ms | 0.69 / 2.42 ms |

**CP-B（每种 mode 3 × 60 s = 1,800 samples）**

| | Baseline | Resolution |
|---|---|---|
| RACE_DETECTED | 1,800 | **0** |
| E_REPLAY | 900 | **0** |
| wrong state transitions | 0 | 0（每次都在 seq 169/337/499 → ADVISORY/WARNING/CRITICAL） |
| latency mean / max | 2.16 / 2.88 ms | 0.034 / 0.037 ms |

**故障场景**：bad_msg 8/8 PASS、burst 200 请求 0 失败、kill_broker 重启后重连、kill_telemetry 有 DISCONNECT、stall_sampler 0.501 ms 进 fail-safe。全部 0 timer overrun、0 log drop。host_down 需要手动关 dashboard，录 video 时现场做。

**要老实写进报告的发现：**
- stall_sampler 那次 watchdog 执行时间最大 1.161 ms，**超过 1 ms 的 Ci budget**。
- cpu_hog（22）比 sampler（20）高，sampling 间隔最长被拉到 357 ms（平均仍是 100 ms，没丢样本）。

---

### 6.1 怎么重跑正式实验（约 30 分钟，不用录）
1. 先做 1.1（`demo\prep_demo.ps1`），Dashboard 开着。
2. QNX 窗口：
   ```sh
   sh /tmp/flood-demo/campaign.sh 2>&1 | tee /tmp/flood-demo/campaign.log
   ```
   会跑 CP-A 3 mode × 3、CP-B 2 mode × 3（每次 10 s warm-up + 60 s），再跑 cpu_hog / bad_msg / burst / kill_broker / kill_telemetry / stall_sampler。log 在 VM 的 `/tmp/flood-demo/formal/`。
3. ⚠️ VM 的 `/tmp` 只有约 63 MB，整个 campaign 会写约 60 MB。**跑到一半（大约 CP 的 15 次跑完）就把已完成的 run 拉回 Windows 并在 VM 删掉**，否则后面的 run 会写不下：
   ```powershell
   scp -o MACs=hmac-sha2-256 -r "root@192.168.56.101:/tmp/flood-demo/formal/*" logs\formal_new\
   ```
   ```powershell
   ssh -o MACs=hmac-sha2-256 root@192.168.56.101 "rm -rf /tmp/flood-demo/formal/*cpa_controlled* /tmp/flood-demo/formal/*flood_rise*"
   ```
4. 分析：
   ```powershell
   python host/analyze.py (Get-ChildItem logs\formal_new -Directory | ? Name -match 'cpa_controlled|flood_rise').FullName --output logs\formal_new\analysis
   ```
5. Wide-mode System Profiler trace（看 priority 继承）：QNX 里 `sh /tmp/flood-demo/trace_capture.sh pi_only`（也可 `baseline` / `resolution`），文件在 `/tmp/flood-demo/wide_traces/<mode>/`。

---

## 7. 常见问题

| 现象 | 解决 |
|---|---|
| `Corrupted MAC on input` | ssh / scp 都要加 `-o MACs=hmac-sha2-256` |
| ssh 连不上 | VM 没开 / IP 变了 → 重跑 `demo\prep_demo.ps1`（会自动开 VM、找 IP） |
| Dashboard 一直 NO DATA | 防火墙放行 Python UDP 5005；确认 dashboard 是先开的 |
| `missing QNX binary` / `No such file` | 还没 stage（或换了 VM）→ 重跑 `demo\prep_demo.ps1` |
| 想重录某段 | 直接再跑同一条 `demo.sh` |
| `p3-demo-tokens.local.ps1 ... not found` | token 文件不在 `%LOCALAPPDATA%\P3FloodDemo` 或 Downloads → 加 `-TokenDir <文件夹>` |
| `make all failed` | QNX SDP 不在 `%USERPROFILE%\qnx800` → 加 `-QnxSdp <路径>` |
| 录完要看自己这次 demo 的图 | `powershell -ExecutionPolicy Bypass -File demo\analyze_demo.ps1 -VmIp <IP>`（输出在 `logs\demo_session\`） |
| `Address already in use`（dashboard） | 另一个 dashboard 还开着，关掉它 |
