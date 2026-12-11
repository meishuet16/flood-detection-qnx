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
| 5:55 | 18 CP-B results | P4 | slide | |
| 6:15 | 19 System Profiler | P2 | slide (or switch to VS Code live) | |
| 6:40 | 20 Broker response time | P3 | slide | |
| 7:00 | 21 RTOS comparison | P3 | slide | |
| 7:25 | 22 Closing | P4 + all | slide | "Thank you" together |

> If you're running over time: play clips at 4×, or skip `pi_only` (slide 17 covers it).

---

## 2. What to point at in the demo slides

> All spoken lines are in **[`SPEAKER_SCRIPT.md`](SPEAKER_SCRIPT.md)**. This section only says what to point at on screen.

**Slide 6 · `normal_flash` (2×)**
1. Bottom right: the command is typed in.
2. Top right: the `THREAD_START … priority=20/28/15/30/24` lines.
3. Top right: the red line `ACTUATOR risk=CRITICAL pump=ON siren=RED gate=CLOSED seq=12 latency_ms≈0.04` (this run only; the formal results are on slide 17).
4. Left: one block per second with `risk=CRITICAL … accepted=… rejected=0`.
5. Left, at the end: `STALE DATA LINK`.

**Slide 9 · `baseline_cpa` (2×) → `2` `baseline_cpb` (2×)**
- CP-A: bottom right `RUN mode=baseline` (0–4 s), meaning no fix. Top right: from about 6 s, each `ACTUATOR … latency_ms≈77–97`. At about **28 s** the top right shows the summary `ACTUATOR_SUMMARY … deadline_misses=48` and `CPA_TEST_SUMMARY trials=48`, so **pause there**. At 2×, halve these times. The `PTHREAD_PRIO_NONE` line is not visible in this recording, so don't point at it.
- CP-B, bottom right: `SAMPLER_SUMMARY samples=240` and `RACE_DETECTED count=240` (every sample over the whole ~24 s process, not just the 10 s window), `replayed=120 out_of_order=120`, and the broker's `code5=120` (E_REPLAY).
- CP-B, left: `rejected=` keeps rising.

**Slide 11 · `pi_only_cpa` (4×) → `2` `resolution_cpa` (2×) → `3` `resolution_cpb` (4×)**
- PI only: bottom right `RUN mode=pi_only`; top right `latency_ms≈40`; the summary at the end shows `deadline_misses=47`. The `PTHREAD_PRIO_INHERIT` line is not visible in this recording.
- Resolution: `latency_ms≈0.01–0.03`, `deadline_misses=0`.
- CP-B: `RACE_DETECTED count=0`, `replayed=0`, `STATE seq=169 risk=1`, `seq=337 risk=2`, and the dashboard's `reject codes: none`.

**Slide 13 · `fault_bad_msg` (2×) → `2` `fault_stall` (2×) → `3` `fault_kill_broker` (4×)**
- bad_msg, bottom right: eight `FAULT_CASE … PASS` lines and `SECURITY_REJECT_COUNTS code1=1 … code8=1`.
- stall_sampler, top right, in order:
  1. `WATCHDOG HB_MISS thread=sampler`
  2. `ACTUATOR risk=NORMAL+WD_DEGRADED … siren=YELLOW`
  3. `STATE seq=20 risk=4`
  4. `heartbeats recovered`
  5. `STATE seq=25 risk=0`
- kill_broker, bottom right: `(restarted broker gen2)`, `disconnects=10`, `accepted=339`, `SHUTDOWN_OK`.

**Slide 19 (optional live):** in VS Code, open `traces\wide_20261211\pi_only\cpa_pi_only_wide.kev`. Set the filters to `sensor_node` Thread 5 + 8 and `29`; see `demo/README.md` section 5.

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
