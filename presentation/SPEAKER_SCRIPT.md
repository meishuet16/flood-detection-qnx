# Speaker script: simple version (4 people, about 7:30)

> **Rule for this script:** pretend the audience knows nothing about QNX or real-time systems. Use short sentences and one idea at a time. Every technical word is explained once, with an everyday example.
>
> - Slides: `presentation/flood-slides.html`, live at https://meishuet16.github.io/flood-detection-qnx/
> - `[Square brackets]` are actions; don't read them aloud.
> - **P2 shares the screen and presses the keys.** On a demo slide the video starts by itself. Press `2` or `3` for the next clip, use the **2×** button for speed, and press `P` to pause.
> - Recording setup: [`DEMO_SCRIPT.md`](DEMO_SCRIPT.md).

| Speaker | Name | Slides | About |
|---|---|---|---|
| **P1** | Lee Mei Shuet | 1, 2, 3, 4, 5, 6 (first part), 9 (clip 2), 11 (clip 3) | 2:00 |
| **P2** | Wong Jia Hui | 1, 7, 8, 9 (clip 1), 10, 11 (clips 1–2), 13 (clip 2), 16, 17, 19 | 2:15 |
| **P3** | Loh Su Ting | 1, 12, 13 (clips 1 and 3), 20, 21 | 1:30 |
| **P4** | Christ Ting Shin Ling | 1, 6 (second part), 14, 15, 18, 22 | 1:40 |

**Two ideas the whole talk is built on.** Say them the same way every time.
- **Problem A, priority inversion:** an ambulance stuck behind a slow lorry. The most urgent job is forced to wait for an unimportant one.
- **Problem B, race condition:** reading a page while someone is still writing it. You get half old and half new information.

---

## Slide 1 · Cover · all four (0:00–0:25)

[All four cameras on.]

**P1:** "Hi, I'm Mei Shuet. I built the sensor part of the system."

**P2:** "I'm Jia Hui. I built the alarm part, and the safety checks."

**P3:** "I'm Su Ting. I built the security part, which checks every message."

**P4:** "And I'm Christ. I built the dashboard and did the testing. Together, we built a **flood warning system** that runs on **QNX**, a real-time operating system used in cars and factories."

## Slide 2 · Why we built this (0:25–0:55) · P1

**P1:** "Floods are the most common natural disaster in Malaysia. This photo is from Kedah in 2024.

Our idea comes from a published research project called **Flood Tracker**, by Al Amin and colleagues, 2026. It uses many sensors to watch floods. We rebuilt it as a **real-time** system.

Why? Three reasons. Water rises fast, so the warning must be on time. The internet often fails during a flood, so the alarm must work on its own. And many sensors update at once, so mixing old and new readings gives the wrong answer."

## Slide 3 · Why real-time (0:55–1:10) · P1

**P1:** "So our system does four things. **Sense**: read the sensors. **Decide**: work out the flood risk. **Act**: sound the alarm, with no internet needed. **Report**: send the data to a dashboard, safely. The important rule is that reporting must never slow down the alarm."

## Slide 4 · How the system is built (1:10–1:40) · P1

**P1:** "The system has three separate programs.

The first, on the left, is the **sensor node**. It reads the sensors, decides the risk and controls the alarm. The whole alarm path is inside this one program, so it never waits for anything outside.

The second is a **security broker**. Think of it as a security guard: it checks every message before letting it through.

The third sends the data to a **dashboard** on a laptop, once per second.

The orange lock and the ring buffer mark where our two problems happen. We'll show you both."

## Slide 5 · Section: Normal demo (1:40–1:45) · P1

**P1:** "First, let's see the system working normally."

[P2 presses →. The video starts. Press **2×**.]

## Slide 6 · DEMO: normal run (1:45–2:10) · P1 → P4

[The screen has three parts: the dashboard on the left, the system's log at the top right, and where we type commands at the bottom right.]

**P1:** "At the bottom right, we start a flash-flood test. At the top right, the system starts its jobs. Each job has a priority number, and a higher number means more urgent. The alarm has the highest, **30**.

[When the red ACTUATOR line appears:] The water reaches **CRITICAL**. The alarm turns the pump on, turns the siren red and closes the gate. It took about **0.04 milliseconds** in this run. Our limit is 20 milliseconds."

**P4:** "On the left is the dashboard. It gets one update every second, showing the risk level and the water level. When the test ends, it says 'stale data link' because no more data is coming. The dashboard only **shows** information. Even if it is closed, the alarm still works."

## Slide 7 · Section: Problem run (2:10–2:15) · P2

**P2:** "Now let's turn off our fixes and see what goes wrong."

## Slide 8 · Problem A explained (2:15–2:40) · P2

**P2:** "Our first problem is called **priority inversion**. Think of an **ambulance stuck behind a slow lorry**.

Here, a low-priority job, the uplink, holds a lock on the alarm data. Then the urgent alarm job needs that same lock, so it has to wait. Worse, a medium job, the hog, keeps pushing the slow lorry aside, so the wait gets longer and longer.

The alarm should answer in 20 milliseconds. Instead it waits almost 100."

[P2 presses →.]

## Slide 9 · DEMO: problem run (2:40–3:15) · P2 → P1

[Clip 1, CP-A baseline, at **2×**. At 2× speed, the alarm lines appear at about 3 s and the summary at about 14 s on the player clock.]

**P2:** "At the bottom right, the mode says **baseline**: no fix. At the top right, every alarm line shows how long the alarm waited: around **90 milliseconds**, every time.

[Pause when the summary appears.] The summary says **48 deadline misses out of 48 tries**. Every single one was late."

[P2 presses `2` for clip 2, CP-B baseline, at **2×**.]

**P1:** "Our second problem is a **race condition**. Think of **reading a page while someone is still writing it**.

The sensor job writes the water level and the rainfall one after the other, with no lock. The decision job sometimes reads in between, so it gets half old and half new data.

At the end, the log counts **240 races in 240 samples**: every reading was mixed up. Old data was also sent again, and the security broker rejected it. You can see the 'rejected' number going up on the dashboard."

## Slide 10 · Section: Resolution run (3:15–3:20) · P2

**P2:** "Now the same tests, with our fixes turned on."

## Slide 11 · DEMO: resolution run (3:20–4:00) · P2 → P1

[Clip 1, PI only, at **4×**.]

**P2:** "Fix number one is called **priority inheritance**. While the slow job holds the lock, it borrows the urgent job's priority, so the medium job can't push it aside. It's like giving the lorry a siren too.

The wait drops from about 90 to about **40 milliseconds**. That's better, but still too slow."

[Press `2` for clip 2, resolution, at **2×**.]

**P2:** "Fix number two: hold the lock for a much **shorter** time, just long enough to copy the data. With both fixes together, the wait is about **0.02 milliseconds**, and **zero** deadline misses."

[Press `3` for clip 3, CP-B resolution, at **4×**.]

**P1:** "For the race condition, the writer now finishes the whole record behind a lock before anyone can read it. Each record also has a number, so old data is rejected. Result: **zero races**, nothing rejected, and the risk level goes up step by step at exactly the right time."

## Slide 12 · Section: Fault tests (4:00–4:05) · P3

**P3:** "Next, we break things on purpose, to check the system stays safe."

## Slide 13 · DEMO: fault injection (4:05–4:55) · P3 → P2 → P3

[Clip 1, bad_msg, at **2×**.]

**P3:** "We send **eight bad messages**: a wrong version, a broken checksum, a wrong password token, an old message sent again, and even a message trying to control the alarm. The security broker rejects **all eight**, each with the right reason. Outside programs cannot control the alarm."

[Press `2` for clip 2, stall_sampler, at **2×**.]

**P2:** "Now we freeze the sensor job for one second. A **watchdog**, like a guard checking that everyone is still awake, notices straight away. The alarm switches to a safe **yellow warning**, the system reports **DEGRADED**, and when the sensor comes back, everything returns to normal by itself."

[Press `3` for clip 3, kill_broker, at **4×**.]

**P3:** "Finally, we kill the security broker completely and restart it ten seconds later. The local alarm **keeps working** the whole time, and the system reconnects by itself."

## Slide 14 · Fault test results (4:55–5:15) · P4

**P4:** "Here are all six fault tests from our full experiment. All of them **passed**. For example, 200 requests at once were all answered in under 3 milliseconds.

We also found one small issue, and we report it honestly: once, the watchdog took 1.16 milliseconds, just over its 1 millisecond budget."

## Slide 15 · Section: Timing results (5:15–5:20) · P4

**P4:** "Now, the measured numbers."

## Slide 16 · Timing plan (5:20–5:40) · P2

**P2:** "Before building, we gave every job four numbers: how often it runs, how much CPU time it may use, its deadline, and its priority. The alarm has the shortest deadline, 20 milliseconds, and the highest priority, 30.

All the jobs together use only about **17 percent** of the CPU. That's a good sign, but it doesn't prove that every deadline is met, because waiting for locks isn't counted. That's why we **measured** it."

## Slide 17 · Problem A results (5:40–6:05) · P2

**P2:** "We ran each mode three times for one minute: **360 tries** each.

With no fix, the alarm waited about **93 milliseconds** on average and missed the deadline **every time**. With fix one only, about **40 milliseconds**, still missing every time. With both fixes, about **0.01 milliseconds**, and **zero misses**.

So we need **both** fixes together."

## Slide 18 · Problem B results (6:05–6:25) · P4

**P4:** "For the race condition, we checked **1,800 readings** in each mode. With no fix, **all 1,800** were mixed up, and **900** old messages were rejected. With the fix: **zero** and **zero**.

The response time also dropped, from about 2 milliseconds to 0.03. Part of the 2 milliseconds is a small delay we added on purpose, so the problem would show up clearly."

## Slide 19 · Proof from the system trace (6:25–6:45) · P2

**P2:** "QNX can record everything that happens inside the system, like a flight recorder. In this recording you can see the moment the urgent job waits for the lock. **Right after that**, the slow job runs at the urgent job's priority, **29** instead of 15. That's fix number one, working exactly as designed. With no fix, the slow job never goes above 15."

## Slide 20 · Message timing (6:45–7:00) · P3

**P3:** "We also timed the security broker. Every message gets a time stamp when it's sent. We match the reply using the message number, then subtract the two times. The broker's limit is 30 milliseconds, and it stayed far below that."

## Slide 21 · Why QNX (7:00–7:20) · P3

**P3:** "We compared QNX with two other real-time systems, FreeRTOS and µC/OS-II. QNX fits our project best for three reasons. One: each program is protected, so if the broker crashes, it can't damage the alarm. Two: priority inheritance is built in, for locks and for messages. Three: it has tools like the system trace you just saw, to prove what happened."

## Slide 22 · Closing (7:20–7:40) · P4 + all

**P4:** "To sum up: a flood alarm must be on time, every time. We showed two real problems, fixed both, and proved it with measurements. These numbers are what we measured on our test setup. They're not a mathematical guarantee for real hardware."

**All four:** "Thank you!"

[Stop recording. Slide 23 is a backup diagram for questions.]

---

## Words to avoid, and what to say instead

| Instead of… | Say… |
|---|---|
| PTHREAD_PRIO_NONE / PTHREAD_PRIO_INHERIT | "no fix" / "fix one: priority inheritance" |
| mutex | "lock" |
| critical section | "the time the lock is held" |
| actuator | "the alarm" (pump, siren, gate) |
| sampler / fusion / uplink | "the sensor job" / "the decision job" / "the sending job" |
| IPC broker | "the security broker", which checks every message |
| WCET, schedulability | "a guarantee" / "proof that every deadline is met" |
| E_REPLAY | "an old message sent again" |

## Cue cards

- **P1:**
  - Slide 1: intro.
  - Slides 2–5: why we built it, the four jobs, the three programs.
  - Slide 6, first part: the flash flood, CRITICAL in 0.04 ms.
  - Slide 9, clip 2: race condition, "reading while writing", 240 of 240.
  - Slide 11, clip 3: zero races.
- **P2** (also presses the keys):
  - Slide 1: intro.
  - Slides 7–8: ambulance behind a lorry.
  - Slide 9, clip 1: about 90 ms, 48 of 48 late.
  - Slides 10–11: fix one (40 ms), fix two (0.02 ms, zero misses).
  - Slide 13, clip 2: the watchdog freeze.
  - Slides 16, 17, 19: the timing plan, 360 tries, the flight-recorder proof.
- **P3:**
  - Slide 1: intro.
  - Slide 12: section intro.
  - Slide 13, clips 1 and 3: eight bad messages, the broker killed and restarted.
  - Slides 20–21: broker timing, why QNX.
- **P4:**
  - Slide 1: intro, flood warning on QNX.
  - Slide 6, second part: the dashboard only shows information.
  - Slides 14–15: six tests passed, one honest issue.
  - Slide 18: 1,800 readings, zero races.
  - Slide 22: closing.
