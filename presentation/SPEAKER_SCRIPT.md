# Speaker script: who says what on each slide (4 people)

> This goes with `presentation/flood-slides.html` (23 slides) and runs about **7:45**, within the 6–8 min limit.
> Lines in `[square brackets]` are actions, not spoken.
> **P2 shares the screen and presses the keys.** On a demo slide the clip plays automatically: press `2` / `3` to switch clips, and use the on-screen 1× / 2× / 4× buttons for speed.
> Recording setup and what to point at in each demo clip: [`DEMO_SCRIPT.md`](DEMO_SCRIPT.md).

| Speaker | Name | Slides | Speaking time |
|---|---|---|---|
| **P1** | Lee Mei Shuet | 1, 2, 3, 4, 5, 6 (first half), 9 (CP-B), 11 (CP-B) | ~2:00 |
| **P2** | Wong Jia Hui | 1, 7, 8, 9 (CP-A), 10, 11 (CP-A), 13 (stall), 16, 17, 19 | ~2:15 |
| **P3** | Loh Su Ting | 1, 12, 13 (bad_msg, kill_broker), 20, 21 | ~1:30 |
| **P4** | Christ Ting Shin Ling | 1, 6 (dashboard), 14, 15, 18, 22 | ~1:40 |

---

## Slide 1 · Cover (0:00–0:25) · all 4
[All four cameras on. Each person speaks in turn.]

**P1:** "Hi, I'm Lee Mei Shuet. I built the sensor node and the CP-B race-condition experiment."

**P2:** "I'm Wong Jia Hui. I handled the actuator, the watchdog and the CP-A priority-inversion experiment."

**P3:** "I'm Loh Su Ting, responsible for the IPC security broker."

**P4:** "And I'm Christ Ting Shin Ling, responsible for telemetry, fault injection and the test evidence. This is our Smart Flood Detection System on QNX Neutrino, supporting SDG 11 and SDG 13."

## Slide 2 · Why we built this (0:25–0:50) · P1
**P1:** "Floods are Malaysia's most frequent natural disaster — this photo is Pendang, Kedah, in September 2024. Our application is adapted from Flood Tracker by Al Amin and colleagues, 2026 — a published multi-sensor IoT flood-monitoring system — which we rebuilt as a real-time QNX software-in-the-loop system. Three things make flood warning hard: water rises fast, networks often fail during a flood, and many sensors update at the same time. So our goal is a QNX detector whose local safety path stays predictable, even when monitoring is slow or offline."

## Slide 3 · Why real-time control (0:50–1:05) · P1
**P1:** "That gives four real-time needs. Sense: readings arrive concurrently. Decide: the risk level must come from one coherent snapshot. Act: the local alarm cannot wait for the network. Report: monitoring must stay secure without delaying safety."

## Slide 4 · System architecture (1:05–1:35) · P1
**P1:** "We run three QNX processes. **sensor_node** holds the sampler, fusion, actuator and watchdog threads, so the whole alarm path stays inside one process. **flood_broker** checks every message — CRC, token, sequence number and policy — before accepting it. **telemetry** collects one snapshot per second and sends JSON over UDP to the Windows dashboard. The orange lock is where our first problem, priority inversion, happens. The ring buffer is where the second problem, torn sensor snapshots, happens."

## Slide 5 · Section 01: Normal system demo (1:35–1:40) · P1
**P1:** "Let's see the system in a normal run."
[P2 presses → to go to slide 6. The clip plays. Press **2×**.]

## Slide 6 · DEMO: normal run (1:40–2:00) · P1 → P4
[On screen, a real Windows Terminal: left Dashboard, top right Internal Logs, bottom right Experiment Runner.]

**P1:** "Bottom right, we run a flash-flood scenario on the QNX VM. Top right are the internal logs: each thread starts with its designed priority — actuator 30, fusion 28, sampler 20. At sample 12 the water reaches CRITICAL, and the actuator turns on the pump, the red siren and closes the gate — in this run, in about 0.04 milliseconds, far below the 20 millisecond deadline. The formal numbers come later, on slide 17."

**P4:** "On the left is the dashboard. It receives one UDP packet per second: risk level, water level, and the broker's accepted and rejected counts. When the run ends it reports a stale link. The dashboard only displays — the alarm never depends on it."

## Slide 7 · Section 02: Problem run (2:00–2:05) · P2
**P2:** "Now the problem run — baseline mode, with no fixes."

## Slide 8 · CP-A: one trial (2:05–2:30) · P2
**P2:** "Our first problem, CP-A, is priority inversion. Every 500 milliseconds the low-priority uplink, priority 15, takes the alarm lock. A priority-22 hog then spins for 60 milliseconds, and 2 milliseconds later a priority-29 thread needs the same lock so the priority-30 actuator can respond within 20 milliseconds. In baseline the hog keeps preempting the lock holder, so the actuator waits almost 100 milliseconds."
[P2 presses → to go to slide 9.]

## Slide 9 · DEMO: problem run (2:30–3:05) · P2 → P1
[Clip 1, CP-A baseline, at 2×.]

**P2:** "Top right says PTHREAD_PRIO_NONE — no priority inheritance. Each actuator line shows a latency between 87 and 99 milliseconds. At the end, the summary reports 48 deadline misses out of 48 trials."

[P2 presses `2` for clip 2, CP-B baseline, at 2×.]

**P1:** "Our second problem, CP-B. In baseline the sampler writes the water level and the rainfall without a lock, so fusion reads a half-updated record. Over the whole demo process — 240 samples, including warm-up and shutdown — every single sample is a race: 240 out of 240. Old records are also re-sent, and the broker rejects them as E_REPLAY — you can see the rejected count rising on the dashboard."

## Slide 10 · Section 03: Resolution run (3:05–3:10) · P2
**P2:** "Now the same experiments with our fixes turned on."

## Slide 11 · DEMO: resolution run (3:10–3:50) · P2 → P1
[Clip 1, PI only, at 4×.]

**P2:** "First, priority inheritance only. The uplink now inherits priority 29, so the hog's 60 milliseconds disappear — but the 40 millisecond critical section is still there. Latency is about 40 milliseconds, still a miss."

[P2 presses `2` for clip 2, resolution, at 2×.]

**P2:** "With priority inheritance plus a short, copy-only critical section, latency drops to about 20 microseconds, and the summary shows zero deadline misses."

[P2 presses `3` for clip 3, CP-B resolution, at 4×.]

**P1:** "For CP-B, we copy the whole record under a mutex and check sequence numbers. Races and replays both drop to zero, and the risk level goes to ADVISORY and WARNING at exactly the right samples."

## Slide 12 · Section 04: SIL & fault injection (3:50–3:55) · P3
**P3:** "Next, we inject faults to test security and recovery."

## Slide 13 · DEMO: fault injection (3:55–4:45) · P3 → P2 → P3
[Clip 1, bad_msg, at 2×.]

**P3:** "We send eight bad messages: wrong version, wrong length, bad CRC, wrong token, a replayed sequence, a stale timestamp, an out-of-range value, and a command to control the actuator. All eight are rejected with the correct error code — telemetry has no authority over the actuator."

[P2 presses `2` for clip 2, stall_sampler, at 2×.]

**P2:** "Here we freeze the sampler for one second. The watchdog detects the missed heartbeat, the actuator fails safe with a yellow warning, the state becomes DEGRADED, and then it recovers to NORMAL by itself."

[P2 presses `3` for clip 3, kill_broker, at 4×.]

**P3:** "Finally, we kill the broker and restart it 10 seconds later. The local alarm keeps running the whole time, and the uplink reconnects to the new broker automatically."

## Slide 14 · Fault injection results (4:45–5:05) · P4
**P4:** "This table summarises all six fault tests from the formal campaign. All of them pass, including a burst of 200 requests answered in 2.6 milliseconds and a CPU hog with zero deadline misses. We also report one honest finding: once, during the stall test, the watchdog took 1.16 milliseconds, slightly over its 1 millisecond budget."

## Slide 15 · Section 05: Timing analysis (5:05–5:10) · P4
**P4:** "Now the timing analysis, using the formal runs."

## Slide 16 · Ti, Ci, Di, Pi (5:10–5:30) · P2
**P2:** "This table lists our seven tasks with their period, CPU budget, deadline and priority. Total utilisation is 17.4 percent. That is only a utilisation reference, not a schedulability proof — with blocking, schedulability has to come from response-time analysis and measurement. Response time is the task's own budget, plus blocking, plus interference from higher-priority tasks — and blocking is exactly what CP-A attacks."

## Slide 17 · CP-A results (5:30–5:55) · P2
**P2:** "Over three 60-second runs per mode — 360 trials each — baseline averaged 92.6 milliseconds and missed all 360 deadlines. PI-only averaged 40.1 milliseconds and still missed all 360. Resolution averaged 12 microseconds with zero misses. So we need both fixes together."

## Slide 18 · CP-B results (5:55–6:15) · P4
**P4:** "For CP-B, over 1,800 samples per mode, inconsistent snapshots drop from 1,800 to zero, and replay rejections from 900 to zero. Latency is measured on the nine state-change outputs: from 2.16 milliseconds — which includes the 2 millisecond window we injected to expose the race — down to 0.034 milliseconds. The risk level changes at the same samples in every run."

## Slide 19 · System Profiler evidence (6:15–6:40) · P2
**P2:** "The QNX kernel trace confirms the priority inheritance. In the pi_only trace, event 21527 shows the priority-29 thread blocking on the mutex. In the very next event, 21528, the uplink is running at priority 29 instead of 15. In the baseline trace, the uplink never runs above 15."

## Slide 20 · Broker response time (6:40–7:00) · P3
**P3:** "We measure broker timing end to end in four steps: stamp the send time at the producer, transport the message through the secure path, match the reply by its sequence number, and compute the elapsed time from that same log pair."

## Slide 21 · RTOS comparison (7:00–7:25) · P3
**P3:** "We compared QNX with FreeRTOS and µC/OS-II. QNX was the best fit for this system because of three things: separate memory-protected processes, so a broker crash cannot corrupt the sensor node; message passing with priority inheritance; and System Profiler traces we can use as evidence."

## Slide 22 · Closing (7:25–7:45) · P4 + all
**P4:** "To conclude: determinism is a system property. Our system is concurrent, coherent, local and verifiable. Our timing results are observed statistics — mean, percentiles and maximum — under our declared load. None of them is a proven worst-case execution time."

**All four:** "Thank you!"

[Stop the recording. Slide 23 (appendix: the full architecture diagram) is for Q&A only.]

---

## Cue cards: each person's turns

- **P1 · Lee Mei Shuet**
  - Slide 1: introduce yourself.
  - Slides 2–5: problem, real-time needs, architecture.
  - Slide 6: actuator CRITICAL line (top right).
  - Slide 9, clip 2: CP-B baseline (240/240 samples raced over the whole run, E_REPLAY).
  - Slide 11, clip 3: CP-B resolution (0 races).
- **P2 · Wong Jia Hui** (also presses the keys)
  - Slide 1: introduce yourself.
  - Slides 7–8: CP-A setup.
  - Slide 9, clip 1: CP-A baseline (48/48 misses).
  - Slide 10: section intro.
  - Slide 11, clips 1–2: PI only (about 40 ms), resolution (0 misses).
  - Slide 13, clip 2: stall_sampler.
  - Slides 16, 17, 19: Ti/Ci/Di/Pi table, CP-A results, profiler evidence.
- **P3 · Loh Su Ting**
  - Slide 1: introduce yourself.
  - Slide 12: section intro.
  - Slide 13, clips 1 and 3: bad_msg 8/8, kill_broker.
  - Slides 20–21: broker timing, RTOS comparison.
- **P4 · Christ Ting Shin Ling**
  - Slide 1: introduce yourself, the system and the SDGs.
  - Slide 6: second half, the dashboard.
  - Slides 14, 15, 18: fault table, section intro, CP-B results.
  - Slide 22: closing.
