# Final video script: slides + demo flow (7:45, within the 6–8 min limit)

> Deck: `presentation/flood-slides.html` (23 slides). The demo clips are **real screen recordings** of the 3-terminal layout:
> Dashboard on the left | Internal Logs top right | Experiment Runner bottom right.
> They were recorded on 2026-12-11 on the QNX 8.0 VM (1 vCPU, 1 GB) and are already embedded in the 4 demo slides (6, 9, 11, 13).
> **Demo slides:** the clip plays automatically when you reach the slide. Switch clips with `1` / `2` / `3` or the tabs at top right. Speed buttons: 1×, 2×, 4×. `P` pauses, `R` restarts.

---

## 0. Recording setup (5 minutes)

1. **Meeting.** Start a Zoom, Google Meet or Teams call. All four members turn on their cameras.
2. **Screen share and record.** The presenter (P2) shares the whole screen and presses **Record**. This captures the screen and all four faces at once, as the assignment requires ("all members with faces visible").
3. **Open the deck.** Open `presentation/flood-slides.html` in Chrome or Edge and press **F** for full screen.
4. **Optional live demo (in case the lecturer asks for live).** Run:
   ```powershell
   powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1
   ```
   It starts the VM, compiles, and opens the same 3-pane Windows Terminal. Type the commands from the table below into the Runner pane (bottom right).
5. **Speaker order.**

   | Member | Role | Speaks on |
   |---|---|---|
   | P1 | Lee Mei Shuet | sensing and CP-B |
   | P2 | Wong Jia Hui | actuator, watchdog and CP-A |
   | P3 | Loh Su Ting | IPC and security |
   | P4 | Christ Ting Shin Ling | dashboard, faults and results |

   Whoever is speaking unmutes; everyone else stays muted.

---

## 1. Timeline at a glance

| Time | Slide | Speaker | What's on screen | When to switch |
|---|---|---|---|---|
| 0:00 | 1 Cover | all 4 | slide | each person introduces themselves in one sentence |
| 0:25 | 2 Why we built this | P1 | slide | |
| 0:50 | 3 Why real-time | P1 | slide | |
| 1:05 | 4 Architecture | P1 | slide (animated) | |
| 1:35 | 5 Section 01 | P1 | slide | → next slide is the demo |
| **1:40** | **6 DEMO normal** | P1 + P4 | 🎬 `normal_flash` at **2×** | press → when the clip finishes |
| 2:00 | 7 Section 02 | P2 | slide | |
| 2:05 | 8 CP-A trial | P2 | animated Gantt chart | |
| **2:30** | **9 DEMO problem** | P2 → P1 | 🎬 `baseline_cpa` at **2×**, then `2` for `baseline_cpb` at **2×** | press → after the second clip |
| 3:05 | 10 Section 03 | P2 | slide | |
| **3:10** | **11 DEMO resolution** | P2 → P1 | 🎬 `pi_only` at **4×**, `2` for `resolution_cpa` at **2×**, `3` for `resolution_cpb` at **4×** | |
| 3:50 | 12 Section 04 | P3 | slide | |
| **3:55** | **13 DEMO faults** | P3 → P2 → P3 | 🎬 `bad_msg` at **2×**, `2` for `stall` at **2×**, `3` for `kill_broker` at **4×** | |
| 4:45 | 14 Fault table | P4 | slide | |
| 5:05 | 15 Section 05 | P4 | slide | |
| 5:10 | 16 Ti/Ci/Di/Pi | P2 | slide | |
| 5:30 | 17 CP-A results | P2 | slide (numbers count up) | |
| 5:55 | 18 CP-B results | P1 | slide | |
| 6:15 | 19 System Profiler | P2 | slide (or switch to VS Code live) | |
| 6:40 | 20 Broker response time | P3 | slide | |
| 7:00 | 21 RTOS comparison | P3 | slide | |
| 7:25 | 22 Closing | P4 + all | slide | "Thank you" together |

> If you're running over time: play clips at 4×, or skip `pi_only` (slide 17 covers it).

---

## 2. Slide-by-slide lines (English, for reading on camera)

### Slide 1 · Cover (all 4, 0:00–0:25)
- **P1:** "Hi, I'm Lee Mei Shuet — QNX concurrency and sensing."
- **P2:** "I'm Wong Jia Hui — actuator control, watchdog and timing."
- **P3:** "I'm Loh Su Ting — IPC and security."
- **P4:** "And I'm Christ Ting — software-in-the-loop testing and evidence. This is our Smart Flood Detection System on QNX Neutrino, supporting SDG 11 and 13."

### Slide 2 · Why we built this (P1, 0:25–0:50)
"Floods are Malaysia's most frequent natural disaster — this is Pendang, Kedah, in 2024. Water rises fast, networks fail during floods, and sensors update at the same time. So our goal is a QNX detector whose local safety path stays predictable even when monitoring is slow or offline."

### Slide 3 · Why real-time (P1, 0:50–1:05)
"Sense, decide, act, report: data arrives concurrently, the risk decision needs one coherent snapshot, the alarm cannot wait for the network, and monitoring must never delay safety."

### Slide 4 · Architecture (P1, 1:05–1:35)
"We run three QNX processes. **sensor_node** has the sampler, fusion and actuator threads — the whole alarm path stays inside this one process. **flood_broker** validates every message with CRC, token, sequence and policy checks. **telemetry** aggregates data and sends JSON over UDP to the Windows dashboard. The orange lock is where priority inversion, CP-A, happens; the ring buffer is where torn snapshots, CP-B, happen."

### Slide 5 · Section 01 (P1, 1:35–1:40)
"Let's see the normal run." → press → to go to slide 6

### 🎬 Slide 6 · DEMO normal: `resolution flash 5` (1:40–2:00, press **2×**)
Layout: left Dashboard, top right Internal Logs, bottom right Runner.

**What to point at (in order):**
1. **Bottom right:** the command `sh /tmp/flood-demo/demo.sh resolution flash 5` is typed.
2. **Top right:** the `THREAD_START` lines show the priorities: sampler 20, fusion 28, uplink 15, actuator 30, watchdog 24.
3. **Top right:** the red line `ACTUATOR risk=CRITICAL pump=ON siren=RED gate=CLOSED seq=12 latency_ms=0.04`.
4. **Left:** each second shows `risk=CRITICAL level=26xx mm accepted=… rejected=0`.
5. **Left, at the end:** `STALE DATA LINK`.

**Lines:**
- **P1:** "The sampler is released every 100 ms by a timer pulse. A flash flood reaches CRITICAL at sample 12 and the actuator turns on the pump, the red siren and closes the gate in about 0.04 milliseconds — far below the 20 ms deadline."
- **P4:** "On the left, the dashboard receives one UDP packet per second: risk level, water level, and broker counters — accepted, rejected and queue drops. When the run ends, it reports a stale link. The dashboard is display-only; alarms never depend on it."

### Slide 7 · Section 02 (P2, 2:00–2:05)
"Now the problem run — baseline, with no fixes."

### Slide 8 · CP-A trial (P2, 2:05–2:30)
"CP-A is priority inversion. Every 500 ms the priority-15 uplink takes the alarm lock, a priority-22 hog spins for 60 ms, and 2 ms later a priority-29 publisher needs the same lock so the priority-30 actuator can answer within 20 ms. In baseline the hog preempts the lock holder, so the actuator waits about 97 ms."

### 🎬 Slide 9 · DEMO problem (2:30–3:05)
**Clip 1, `baseline cpa_controlled 10` (2×), P2:**
- Point at the **top right**: `mutex_protocol=PTHREAD_PRIO_NONE`. Each `ACTUATOR … latency_ms=87–99` line is highlighted in yellow and red.
- Point at the **bottom right**: `ACTUATOR_SUMMARY … deadline_misses=48` (48 trials, all missed).
- "Without priority inheritance, every trial takes 87 to 99 ms — all 48 trials miss the 20 ms deadline."

**Press `2`, clip 2, `baseline flood_rise 10` (2×), P1:**
- Point at the **bottom right**: `RACE_DETECTED count=240` and `UPLINK_SUMMARY … replayed=120 out_of_order=120`, then the broker's `code5=120` (E_REPLAY).
- Point at the **left**: `rejected=` keeps rising and `reject codes: E_REPLAY:…`.
- "CP-B: in baseline the sampler updates level and rainfall without a lock with a 2 ms window, so fusion reads torn snapshots — 240 races in 10 seconds. Old records are re-sent and the broker rejects them as E_REPLAY."

### Slide 10 · Section 03 (P2, 3:05–3:10)
"Now the same runs with the fixes on."

### 🎬 Slide 11 · DEMO resolution (3:10–3:50)
**Clip 1, `pi_only cpa_controlled 10` (4×), P2:**
- Point at `mutex_protocol=PTHREAD_PRIO_INHERIT`, `latency_ms≈40`, and `deadline_misses=47`.
- "Priority inheritance alone removes the hog's 60 ms, but the 40 ms critical section remains — still a miss."

**Press `2`, clip 2, `resolution cpa_controlled 10` (2×), P2:**
- Point at `latency_ms=0.01–0.03` and `deadline_misses=0` (shown green).
- "Inheritance plus a copy-only critical section: about 20 microseconds, zero misses."

**Press `3`, clip 3, `resolution flood_rise 20` (4×), P1:**
- Point at `RACE_DETECTED count=0` and `replayed=0`, `STATE seq=169 risk=1` (ADVISORY), and `seq=337 risk=2` (WARNING).
- Point at the **left**: `reject codes: none`.
- "Whole-record copies under a mutex and sequence checks: zero races, zero replays, and the risk escalates exactly at the right samples."

### Slide 12 · Section 04 (P3, 3:50–3:55)
"Next, software-in-the-loop fault injection."

### 🎬 Slide 13 · DEMO faults (3:55–4:45)
**Clip 1, `bad_msg 8` (2×), P3:**
- Point at the **bottom right**: eight `FAULT_CASE … expected=-N actual=-N PASS` lines, then `SECURITY_REJECT_COUNTS code1=1 … code8=1`.
- "The harness sends eight malformed messages — wrong version, length, CRC, token, a replayed sequence, a stale timestamp, an out-of-range value and an ACTUATE command. Each is rejected with the correct code. Telemetry has no actuator authority."

**Press `2`, clip 2, `stall_sampler 8` (2×), P2:**
- Point at the **top right**, in order:
  1. `WATCHDOG HB_MISS thread=sampler`
  2. `ACTUATOR risk=NORMAL+WD_DEGRADED … siren=YELLOW`
  3. `STATE seq=20 risk=4` (DEGRADED)
  4. `WATCHDOG heartbeats recovered`
  5. `STATE seq=25 risk=0`
- "We freeze the sampler for one second. The 250 ms watchdog detects the missed heartbeat, the actuator fails safe with a yellow warning, the state goes DEGRADED, then recovers to NORMAL."

**Press `3`, clip 3, `kill_broker 30` (4×), P3:**
- Point at the **top right**: sensor_node keeps logging while the broker is down.
- Point at the **bottom right**: `(restarted broker gen2)`, `UPLINK_SUMMARY … disconnects=10 accepted=339`, and `SHUTDOWN_OK`.
- "We kill the broker at 10 seconds and restart it 10 seconds later. The local alarm path keeps running, and the uplink reconnects to the new broker automatically."

### Slide 14 · Fault table (P4, 4:45–5:05)
"All six fault scenarios pass, including a 200-request burst answered in 2.6 ms and a CPU hog with zero misses. One honest finding: the watchdog took 1.16 ms once during the stall test, slightly over its 1 ms budget."

### Slide 15 · Section 05 (P4, 5:05–5:10)
"Finally, timing analysis from the formal runs."

### Slide 16 · Ti/Ci/Di/Pi (P2, 5:10–5:30)
"These are our seven tasks with period, budget, deadline and priority. Utilisation is 17.4 percent, well below the rate-monotonic bound of 69 percent. Response time is C plus blocking plus interference — and blocking is exactly what CP-A attacks."

### Slide 17 · CP-A results (P2, 5:30–5:55)
"Across three 60-second runs per mode, 360 trials each: baseline averaged 92.6 ms with 360 misses, PI-only 40.1 ms, still 360 misses, and resolution 12 microseconds with zero misses. Both fixes are needed."

### Slide 18 · CP-B results (P1, 5:55–6:15)
"For CP-B, 1,800 samples per mode: races go from 1,800 to zero, replay rejects from 900 to zero, and latency from 2.16 ms to 0.034 ms. Risk transitions happen at the same samples in every run."

### Slide 19 · System Profiler (P2, 6:15–6:40)
"The kernel trace proves the inheritance. In pi_only, event 21527 shows the priority-29 thread blocking on the mutex, and in 21528 the uplink runs at priority 29 instead of 15. In baseline, the uplink never runs above 15."
> Optional live: switch to VS Code, open `traces\wide_20261211\pi_only\cpa_pi_only_wide.kev`, and use the filters `sensor_node` Thread 5 + 8 and `29` (see `demo/README.md` section 5).

### Slide 20 · Broker response time (P3, 6:40–7:00)
"Broker timing is measured end to end: stamp at the producer, transport, match the acknowledgement by sequence number, and verify from the same log pair."

### Slide 21 · RTOS comparison (P3, 7:00–7:25)
"Compared with FreeRTOS and µC/OS-II, QNX gives us memory-protected processes — a broker crash cannot corrupt the sensor node — typed message passing with priority inheritance, and System Profiler traces as evidence."

### Slide 22 · Closing (P4 + all, 7:25–7:45)
- **P4:** "Determinism is a system property: concurrent, coherent, local and verifiable. All numbers are maximum observed under the declared load, not a proven WCET."
- **All:** "Thank you!"

---

## 3. Commands in the recordings (to run live)

| Clip | Command (Runner pane) | Run time |
|---|---|---|
| normal_flash | `sh /tmp/flood-demo/demo.sh resolution flash 5` | ~22 s |
| baseline_cpa | `sh /tmp/flood-demo/demo.sh baseline cpa_controlled 10` | ~27 s |
| baseline_cpb | `sh /tmp/flood-demo/demo.sh baseline flood_rise 10` | ~28 s |
| pi_only_cpa | `sh /tmp/flood-demo/demo.sh pi_only cpa_controlled 10` | ~27 s |
| resolution_cpa | `sh /tmp/flood-demo/demo.sh resolution cpa_controlled 10` | ~28 s |
| resolution_cpb | `sh /tmp/flood-demo/demo.sh resolution flood_rise 20` | ~37 s |
| fault_bad_msg | `sh /tmp/flood-demo/demo.sh resolution bad_msg 8` | ~26 s |
| fault_stall | `sh /tmp/flood-demo/demo.sh resolution stall_sampler 8` | ~25 s |
| fault_kill_broker | `sh /tmp/flood-demo/demo.sh resolution kill_broker 30` | ~70 s |

Notes:
- The Internal Logs pane (`follow_logs.sh`) switches to each new run automatically.
- The Runner pane prints its summary at the end of each run.
- To re-record the clips:
  ```powershell
  powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1 -NoWindows
  ```
  ```powershell
  python demo/screen_record.py
  ```
  Don't touch the computer while it records (about 7 min).
