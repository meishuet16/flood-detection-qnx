# Smart Flood Detection QNX — Demo 指南

> **▶ 最终版 slides（demo 已经真实录屏嵌进去）：https://meishuet16.github.io/flood-detection-qnx/**
>
> | 要做什么 | 看哪里 |
> |---|---|
> | 录 6–8 分钟 video：谁讲哪页、讲什么 | [`presentation/SPEAKER_SCRIPT.md`](../presentation/SPEAKER_SCRIPT.md) |
> | 录制设置、时间线、每个 demo clip 要指哪一行 | [`presentation/DEMO_SCRIPT.md`](../presentation/DEMO_SCRIPT.md) |
> | 老师要看 **live** demo / 自己在 VM 上重跑 | 本文 §1、§4 |
> | 重新录 slides 里的 9 个 demo 视频 | 本文 §4.2 |
> | 正式实验数字（report Table 4.1–4.4） | 本文 §6 和 [`results/FORMAL_RESULTS.md`](results/FORMAL_RESULTS.md) |
>
> 全部命令 2026-12-11 实测过：VM `vbox-qnx800-x86_64`，**1 vCPU / 1 GB**，IP 通常是 `192.168.56.101`。
> 下面所有路径都是相对 **repo 根目录**。

---

## 0. 画面布局：一个 Windows Terminal，三格

```
┌──────────────────────────────┬──────────────────────────────┐
│                              │  右上：Internal Logs (QNX)    │
│  左：Dashboard               │  follow_logs.sh 自动跟最新 run │
│  host/dashboard.py           │  THREAD_START / ACTUATOR /    │
│  每秒一包 UDP 数据             │  RACE_DETECTED / HB_MISS      │
│                              ├──────────────────────────────┤
│                              │  右下：Experiment Runner (QNX)│
│                              │  ssh 进 VM，打 demo.sh 命令    │
└──────────────────────────────┴──────────────────────────────┘
```

| 格子 | 跑的是什么 | 来源 |
|---|---|---|
| 左 Dashboard | `python host/dashboard.py --bind=0.0.0.0 --port=5005 --silence-timeout=3` | Windows |
| 右上 Internal Logs | `ssh … "sh /tmp/flood-demo/follow_logs.sh"`：自动 `tail -f` **最新一次** run 的 `sensor_node.stdout.log`，新 run 开始会自动切过去 | VM |
| 右下 Experiment Runner | `demo/runner_pane.ps1`：ssh 进 VM 的 shell，在这里打 `demo.sh` | VM |

- `demo\prep_demo.ps1` 最后会自动开这个窗口；只想重开窗口就跑 `demo\open_layout.ps1`（IP 不同就加 `-Ip 192.168.56.xxx`）。
- slides 第 6、9、11、13 页的视频就是这个画面的真实录屏。

---

## 1. 每次电脑或 VM 重启后（不用录）

> **只要电脑或 VM 重启过，就重新跑一次 1.1。** VM 关机后不会自己开，IP 也可能变。脚本会开 VM、重新找 IP、`make all`、拷贝到 VM、清掉旧 log（VM 的 `/tmp` 只有约 63 MB），重复跑没关系。

### 1.0 一次性前提（已经做好就跳过）
- Oracle VirtualBox 7.x；QNX SDP 8.0 装在 `%USERPROFILE%\qnx800`；Python 3 + `pip install -r host/requirements.txt`；**Windows Terminal**（三格布局要用）
- VM：1 vCPU、1 GB、Host-Only 网卡（本机 VM 名 `vbox-qnx800-x86_64`；demo laptop 是 `floodqnx`）
- 私人 demo token 文件 `p3-demo-tokens.local.ps1` 和 `p3-demo-tokens.local.env`（**不在 Git 里**），放在 `%LOCALAPPDATA%\P3FloodDemo\` 或 `%USERPROFILE%\Downloads\`。格式见 [`docs/p3-demo-tokens.example.env`](../docs/p3-demo-tokens.example.env)
- ssh key 已经能免密码登录 VM

### 1.1 一键准备（开 VM → 找 IP → make all → 拷贝 → 开三格窗口）
```powershell
powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1
```
VM 名不一样（例如 demo laptop）：
```powershell
powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1 -VmName floodqnx
```
其他参数：`-VmIp <IP>`（不自动找）、`-TokenDir <文件夹>`、`-QnxSdp <路径>`、`-NoWindows`（不开窗口）。

最后看到：
- `VM IP = 192.168.56.xxx`
- `pidin info` 显示 `FreeMem:...MB/1023MB` 和只有一行 `Processor1`
- `READY.` 和 `Windows Terminal opened: Dashboard (left) | Internal Logs (top right) | Experiment Runner (bottom right).`

### 1.2 先试跑一次（不录），确认三格都正常
在 **右下 Experiment Runner** 打：
```sh
sh /tmp/flood-demo/demo.sh resolution flash 5
```
- 右上：出现 `THREAD_START …`，然后红色 `ACTUATOR risk=CRITICAL pump=ON siren=RED gate=CLOSED seq=12 latency_ms=0.0xx`
- 左边：几块 `sensor=CURRENT DATA … risk=CRITICAL … ** ANOMALY **`，结束 3 秒后 `STALE DATA LINK`

### 1.3 没有 Windows Terminal / 想手动开
```powershell
python host/dashboard.py --bind=0.0.0.0 --port=5005 --silence-timeout=3
```
```powershell
ssh -t -o MACs=hmac-sha2-256 root@192.168.56.101 "sh /tmp/flood-demo/follow_logs.sh"
```
```powershell
ssh -o MACs=hmac-sha2-256 root@192.168.56.101
```
（三个 PowerShell 窗口各跑一条。不加 `-o MACs=hmac-sha2-256` 会报 `Corrupted MAC on input`。Dashboard 一直 NO DATA → 防火墙弹窗点 **Allow**。）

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

在 VM 上：`sh /tmp/flood-demo/demo.sh <mode> <scenario> [秒数]`
1. 按顺序启动 `ipc_security_broker` → `sensor_node` → `telemetry_genai_client`，同时开 `tracelogger` 录 `.kev`；
2. 跑 warm-up 2 秒 + 你给的秒数；
3. 结束后在 Runner 印三段总结：**sensor_node (P1+P2)**、**telemetry (P4)**、**broker (P3)**。

跑的时候 Runner 会停住大约 **秒数 + 15 秒**，这段时间看右上的 Internal Logs 和左边的 Dashboard。
log 在 VM 的 `/tmp/flood-demo/logs/<时间>_<mode>_<scenario>_r1/`。

| mode | 意思 |
|---|---|
| `baseline` | 问题存在：`PTHREAD_PRIO_NONE`、40 ms 锁、不加锁写 sensor record |
| `pi_only` | 只加 priority inheritance（CP-A 用） |
| `resolution` | 全部修好：PI + copy-only 锁 + mutex ring buffer + sequence 检查 |

---

## 4. Demo 命令（和 slides 一一对应）

### 4.1 Live demo：老师要现场看时，在 Runner 打这些

| Slide | 命令 | 右上 / Runner 要指出来的 | 左边 Dashboard |
|---|---|---|---|
| 6 正常 | `sh /tmp/flood-demo/demo.sh resolution flash 5` | `THREAD_START … priority=20/28/15/30/24`；`ACTUATOR risk=CRITICAL … seq=12 latency_ms≈0.04` | `risk=CRITICAL`、`** ANOMALY **` |
| 9 CP-A 问题 | `sh /tmp/flood-demo/demo.sh baseline cpa_controlled 10` | `mutex_protocol=PTHREAD_PRIO_NONE`；`ACTUATOR … latency_ms=87–99`；`deadline_misses=48` | |
| 9 CP-B 问题 | `sh /tmp/flood-demo/demo.sh baseline flood_rise 10` | `RACE_DETECTED count=240`（整个 process 的 240 个 sample，含 warm-up 和收尾，约 24 秒，不只 10 秒）；`replayed=120 out_of_order=120`；broker `code5=120` | `rejected=` 一直涨、`reject codes: E_REPLAY:…` |
| 11 PI only | `sh /tmp/flood-demo/demo.sh pi_only cpa_controlled 10` | `PTHREAD_PRIO_INHERIT`；`latency_ms≈40`；还是 miss | |
| 11 修好 CP-A | `sh /tmp/flood-demo/demo.sh resolution cpa_controlled 10` | `latency_ms≈0.01–0.03`；`deadline_misses=0` | |
| 11 修好 CP-B | `sh /tmp/flood-demo/demo.sh resolution flood_rise 20` | `RACE_DETECTED count=0`；`replayed=0`；`STATE seq=169 risk=1`、`seq=337 risk=2` | NORMAL → ADVISORY → WARNING、`reject codes: none` |
| 13 安全 | `sh /tmp/flood-demo/demo.sh resolution bad_msg 8` | 8 行 `FAULT_CASE … PASS`；`SECURITY_REJECT_COUNTS code1=1 … code8=1` | `rejected=8` |
| 13 watchdog | `sh /tmp/flood-demo/demo.sh resolution stall_sampler 8` | `WATCHDOG HB_MISS thread=sampler` → `NORMAL+WD_DEGRADED siren=YELLOW` → `STATE seq=20 risk=4` → `heartbeats recovered` → `STATE seq=25 risk=0` | `risk=DEGRADED` 再回 NORMAL |
| 13 broker 挂掉 | `sh /tmp/flood-demo/demo.sh resolution kill_broker 30` | `(restarted broker gen2)`；`disconnects=10`；`accepted` 继续涨；`SHUTDOWN_OK` | 中间短暂 STALE，之后恢复 |

其他场景（slides 没录，问答时可以现场跑）：

| 命令 | 看什么 |
|---|---|
| `sh /tmp/flood-demo/demo.sh resolution kill_telemetry 15` | broker 记到 `DISCONNECT … kernel disconnect`，`BROKER_STOP result=0`；Dashboard 10 秒后 STALE |
| `sh /tmp/flood-demo/demo.sh resolution burst 8` | `BROKER_COUNTS replies=… errors=0` |
| `sh /tmp/flood-demo/demo.sh resolution cpu_hog 10` | `role=fault_harness policy=1 priority=22`；`max_interval_ns≈357000000 overruns=0`、`deadline_misses=0` |
| `sh /tmp/flood-demo/demo.sh resolution host_down 8` | 看到 `Close the Windows dashboard now` → 在 Dashboard 格按 **Ctrl+C**，回 Runner 按 **Enter**；`TELEMETRY_STOP result=0`、`SHUTDOWN_OK`。之后重开 Dashboard（§1.3 第一条） |
| `sh /tmp/flood-demo/demo.sh resolution flood_rise 40` | Dashboard 讲解用：30 秒时出现 `Display-only status summary (template)` |

台词不在这里重复，全部在 [`presentation/SPEAKER_SCRIPT.md`](../presentation/SPEAKER_SCRIPT.md)。

### 4.2 重新录 slides 里的 9 个 demo 视频

slides 的视频来自 `demo/screen_record.py`：它开三格窗口、自动在 Runner 打字跑命令、把 Windows Terminal 窗口录成 `presentation/demo-videos/<clip>.webm`（10 fps、1920 宽、VP8）。

```powershell
powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1 -NoWindows
```
```powershell
python demo/screen_record.py
```
- 全部 9 个约 7 分钟，**录的时候不要动电脑**（窗口要在最前面）。
- 只重录几个：`python demo/screen_record.py fault_stall baseline_cpa`
- clip 名：`normal_flash`、`baseline_cpa`、`baseline_cpb`、`pi_only_cpa`、`resolution_cpa`、`resolution_cpb`、`fault_bad_msg`、`fault_stall`、`fault_kill_broker`
- 需要 Python 的 `opencv-python` 和 `Pillow`。
- 录好后 commit + push 到 `main`，GitHub Pages 会自动重新部署 slides。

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
7. 截图放 report **Appendix C**。slides 第 19 页已经用了这些截图；video 里也可以直接在 VS Code 现场展示。

已截好的图：`demo\results\profiler\pi_only_boost_1.015s.png`、`pi_only_boost_1.520s.png`、`baseline_no_boost.png`。

**文字证据（`traceprinter` 解码）：** `demo\results\PRIORITY_INHERITANCE_EVIDENCE.txt`
- pi_only：uplink (tid 5) 平时 15，持锁时以 **29** 运行（54 个 priority-29 事件）
- baseline：uplink **从未以高于 15 的优先级运行**（7,279 个 priority-15 事件；另有 2 个 kernel 内部的 `READY priority 254`，是 procnto clock thread 等 kernel mutex 造成的，下一事件即 `RUNNING priority 15`，与应用 mutex 无关）
- 关键片段：`THMUTEX tid:8 priority:29` → `THRUNNING tid:5 priority:29`


---

## 6. 正式实验结果（L4，已跑完）

完整表格（report Table 4.1–4.4 直接用）：`demo\results\FORMAL_RESULTS.md`
图：`demo\results\analysis\cp-a_latency_boxplot.png`、`cp-b_latency_boxplot.png`（log 刻度，每个点都画出来；用 `host/analyze.py` 生成）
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
| 想重录某段 | live：直接再跑同一条 `demo.sh`；slides 视频：`python demo/screen_record.py <clip名>` |
| 三格窗口没出现 | 没装 Windows Terminal → 照 §1.3 手动开三个窗口 |
| 右上 Internal Logs 没东西 | 要先在 Runner 跑一次 `demo.sh`；它只跟最新的 run |
| VM `/tmp` 满了（`No space left`） | Runner 里 `rm -rf /tmp/flood-demo/logs/*`（每次 run 约 2 MB） |
| `p3-demo-tokens.local.ps1 ... not found` | token 文件不在 `%LOCALAPPDATA%\P3FloodDemo` 或 Downloads → 加 `-TokenDir <文件夹>` |
| `make all failed` | QNX SDP 不在 `%USERPROFILE%\qnx800` → 加 `-QnxSdp <路径>` |
| 录完要看自己这次 demo 的图 | `powershell -ExecutionPolicy Bypass -File demo\analyze_demo.ps1 -VmIp <IP>`（输出在 `logs\demo_session\`） |
| `Address already in use`（dashboard） | 另一个 dashboard 还开着，关掉它 |
