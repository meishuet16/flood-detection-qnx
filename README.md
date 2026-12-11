# Smart Flood Detection QNX

**SCSE3143-02 Ubiquitous Computing · Universiti Teknologi Malaysia (UTM)**

**▶ Presentation deck (with recorded demos):** https://meishuet16.github.io/flood-detection-qnx/

![QNX](https://img.shields.io/badge/RTOS-QNX%208.0-blue)
![C](https://img.shields.io/badge/Language-C%20%7C%20Python-lightgrey)
![SIL](https://img.shields.io/badge/Platform-VirtualBox%20SIL-blue)
![Status](https://img.shields.io/badge/Status-L4%20formal%20runs%20complete-brightgreen)
[![Slides](https://img.shields.io/badge/Slides-live%20deck-orange)](https://meishuet16.github.io/flood-detection-qnx/)

## 1. What is this project?

Our system simulates a flood early-warning station. It collects environmental readings, checks whether a flood is developing, and determines when a simulated siren, pump or floodgate should respond.

The project is adapted from [Flood Tracker (Al Amin et al., 2026)](https://doi.org/10.1109/PECCII70991.2026.11661865), a published multi-sensor IoT flood-monitoring application.

It supports **SDG 11 (Sustainable Cities and Communities)** and **SDG 13 (Climate Action)** by demonstrating how timely local warnings can support disaster preparedness.

Everything runs in a QNX virtual machine using Software-in-the-Loop (SIL). No physical sensors or actuators are required.

## 2. How does it work?

```mermaid
flowchart TD
    S["Five simulated sensors"] --> F["Check readings and calculate flood risk"]
    F --> A["Local alarm and simulated actuators"]
    F --> B["IPC security broker"]
    B --> T["Telemetry client"]
    T --> D["Host dashboard"]
```

Every 100 ms, the sensor node generates water level, rainfall, water flow, temperature and humidity readings. It filters unreliable readings and determines the current risk level.

| Risk level | Meaning |
| --- | --- |
| NORMAL | Conditions are safe for routine monitoring |
| ADVISORY | Water level is elevated or rising quickly |
| WARNING | Flood risk is high |
| CRITICAL | Validated water level reaches the critical threshold |
| DEGRADED | Sensor data or a safety-critical component is unreliable |

The local alarm path is designed to continue operating even if the broker or dashboard becomes unavailable.

## 3. System modules

| Member | Module | Main responsibility |
| --- | --- | --- |
| P1 · Lee Mei Shuet | Sensor node | Simulated sensors, timer, filtering, ring buffer, uplink and race-condition experiment |
| P2 · Wong Jia Hui | Actuator and watchdog | Safety responses, shared alarm state and priority-inversion experiment |
| P3 · Loh Su Ting | IPC security broker | Shared contracts, native QNX messaging, CRC, token and access checks |
| P4 · Christ Ting Shin Ling | Telemetry and fault injection | Host dashboard, stress tests, timing analysis and experiment coordination |

The system uses three separate QNX processes: `sensor_node`, `ipc_security_broker` and `telemetry_genai_client`. The actuator and watchdog run as threads inside the sensor node.

## 4. What we are investigating

Two concurrency problems are demonstrated under baseline and resolution modes.

| Problem | What goes wrong? | How we address it |
| --- | --- | --- |
| CP-A: Priority inversion | A low-priority thread holds a lock needed by an urgent task while another thread delays it. | Priority inheritance and shorter critical sections. Compare baseline, PI-only and resolution. |
| CP-B: Race condition | The reader sees sensor fields from different samples while a record is being updated. | Mutex-protected complete records, a ring buffer and sequence validation. Compare baseline and resolution. |

The actuator's design target is a **20 ms response from the triggering sample to simulated output**. This must be verified with the integrated system, not assumed from thread priority alone.

## 5. Assignment requirements

The following sections map the project to the lecturer's three assignment phases.

| Phase | Required work | Project approach |
| --- | --- | --- |
| 1. Application and concurrency | Published UbiComp application, SDG, IoT edge layer, security, functional/non-functional requirements, Ti/Ci/Di/Pi, one concurrency paper per member and two interacting problems | Flood Tracker adaptation, five sensors, simulated actuators, IPC integrity/access checks, CP-A and CP-B |
| 2. RTOS comparison | At least three RTOSs supported by at least three articles; compare scheduling, memory protection, IPC, fault tolerance, timing and solutions to both problems | QNX Neutrino, FreeRTOS and µC/OS-II; comparative matrix in the technical report |
| 3. QNX SIL implementation | Multi-process and multi-threaded C/C++ prototype, baseline and resolution runs, timing verification | QNX timers, POSIX threads, mutexes, condition variables, native IPC, pulses, fault injection and .kev traces or high-resolution timestamps |

### Real-time task design

| Task | Period / release | CPU budget (Ci) | Deadline (Di) | Priority (Pi) |
| --- | --- | ---: | ---: | ---: |
| Sampler | 100 ms | 5 ms | 50 ms | 20 |
| Fusion | 100 ms nominal, new sample | 4 ms | 20 ms | 28 |
| Actuator | Event-driven | 2 ms | 20 ms | 30 |
| Watchdog | 250 ms | 1 ms | 100 ms | 24 |
| Uplink | 100 ms | 3 ms | 100 ms | 15 |
| Broker | Event-driven | 3 ms | 30 ms | 25 nominal |
| Telemetry | 1 s | 50 ms | 500 ms | 10 |

These are group design budgets, not measured or proven worst-case execution times. Final timing analysis must include blocking, arrival bounds and actual execution evidence.

### Assessment deliverables (20%)

| Deliverable | Marks | Required submission |
| --- | ---: | --- |
| Technical report | 10% | PDF, approximately 15–20 pages excluding appendices; application, literature, RTOS comparison, implementation and results |
| Presentation and SIL demo | 3% | 6–8 minute video; all four members narrate with faces visible; live baseline/resolution and timing demonstration |
| QNX SIL code | 3% | Integrated source code, Makefile, profiler traces and balanced Git contributions |
| Group reflection | 2% | 500–1,000 words using Gibbs' model, including individual reflections and group synthesis |
| Forum Q&A | 2% | Each member posts at least one meaningful question and one thoughtful response |

The report also includes references, AI usage declaration and author contribution matrix. Submit the required materials through UTM e-learning.

## 6. Results (formal L4 campaign)

The formal runs were done on 11 Dec 2026 on QNX SDP 8.0 (x86_64 VM, 1 vCPU, 1 GiB):
- 15 timed runs (10 s warm-up + 60 s measured each), plus 7 fault-injection runs.
- Full tables, trace paths and interpretation are in [`demo/results/FORMAL_RESULTS.md`](demo/results/FORMAL_RESULTS.md).

**CP-A: priority inversion** (3 × 60 s per mode, 360 trials each, 20 ms deadline)

| Mode | Mean latency | Max latency | Deadline misses |
| --- | ---: | ---: | ---: |
| Baseline (no PI, 40 ms lock) | 92.6 ms | 99.0 ms | 360 / 360 |
| PI only (PI, 40 ms lock) | 40.1 ms | 42.3 ms | 360 / 360 |
| Resolution (PI + copy-only lock) | 0.012 ms | 0.049 ms | **0 / 360** |

**CP-B: race condition** (3 × 60 s per mode)

| Metric | Baseline | Resolution |
| --- | ---: | ---: |
| Inconsistent snapshots (1,800 samples) | 1,800 | **0** |
| Broker replay rejects (E_REPLAY) | 900 | **0** |
| Sample-to-output latency, mean / max (9 state-change outputs) | 2.16 / 2.88 ms | 0.034 / 0.037 ms |
| Wrong risk transitions | 0 | 0 |

**Fault injection:** all tests behaved as designed.
- `bad_msg`: 8/8 invalid messages rejected with the correct code.
- `burst`: 200 requests answered.
- `cpu_hog`: 0 deadline misses.
- `stall_sampler`: watchdog → DEGRADED → recovery.
- `kill_broker` and `kill_telemetry`: the local alarm keeps running and the link reconnects.

System Profiler traces confirm the priority-inheritance boost (uplink 15 → 29).

All values are the maximum observed under the declared load on a virtual target. They are not proven worst-case execution times.

## 7. How to build and run

Requirements: QNX SDP 8.0 with `qcc`, a QNX x86-64 virtual target, Momentics for trace inspection, and Python 3 for analysis.

```bash
git clone https://github.com/meishuet16/flood-detection-qnx.git
cd flood-detection-qnx
```

The [P1 build and run guide](sensor_node/tests/P1_HANDOFF.md) contains the actual compiler, deployment and test commands. The independent executable requires locally prepared test stubs, which are not included in Git.

Once the executable has been built and deployed to the QNX target, run:

```sh
./sensor_node --mode=resolution --duration=5 --seed=42 --scenario=normal --log=/tmp/p1-normal
./sensor_node --mode=baseline --duration=60 --seed=42 --scenario=flood_rise --log=/tmp/p1-baseline
./sensor_node --mode=resolution --duration=60 --seed=42 --scenario=flood_rise --log=/tmp/p1-resolution
```

**Demo and formal experiments:** [`demo/README.md`](demo/README.md) has:
- the one-click preparation script, `demo/prep_demo.ps1` (rerun after every restart);
- the 3-pane live demo layout: Dashboard, Internal Logs and Experiment Runner;
- the dashboard walkthrough.

The complete production QNX build has passed with `make all`. The [setup guide](docs/SETUP.md) records the verified machine and run procedure; the external handoff package contains raw QNX logs, Dashboard evidence and analysis results.

## 8. Presentation and demo video

The deck is a single HTML file: [`presentation/flood-slides.html`](presentation/flood-slides.html), 23 slides.
- Demo slides 6, 9, 11 and 13 play real screen recordings of the QNX runs.
- **Live:** https://meishuet16.github.io/flood-detection-qnx/
- **Offline:** double-click `presentation/flood-slides.html`.

| File | Use |
| --- | --- |
| [`presentation/SPEAKER_SCRIPT.md`](presentation/SPEAKER_SCRIPT.md) | Who says what on each slide (4 speakers, about 7:45) |
| [`presentation/DEMO_SCRIPT.md`](presentation/DEMO_SCRIPT.md) | Recording setup, timeline, what to point at in each demo clip, commands |
| [`presentation/README.md`](presentation/README.md) | Keyboard controls, and how to re-record the demo clips |

**Deployment:** [`.github/workflows/pages.yml`](.github/workflows/pages.yml) publishes `presentation/` to GitHub Pages whenever it changes on `main`, with the deck as `index.html`.
- One-time setup by the repo owner: **Settings → Pages → Source: GitHub Actions**.
- To redeploy manually: **Actions → Deploy slides to GitHub Pages → Run workflow**.

## 9. Repository and team workflow

| Location | Contents |
| --- | --- |
| `sensor_node/` | Sensor node: sampler, fusion, actuator, watchdog and uplink threads |
| `sensor_node/tests/` | Tests, CP-B analysis script and integration guides |
| `common/`, `broker/` | Shared contracts, security checks and native QNX IPC server |
| `telemetry/`, `host/` | Telemetry client, UDP bridge, host dashboard and `analyze.py` |
| `demo/` | Demo preparation, live 3-pane layout, screen recorder and formal results |
| `presentation/` | Slide deck, demo recordings and scripts |

Each member develops on their own branch, and changes are integrated through pull requests that keep individual commit history.
- Target: at least 10 meaningful commits per member.
- Keep SDKs, credentials and tokens, temporary stubs, VM images and generated binaries out of Git.

## 10. Documentation and references

- [Formal L4 results](demo/results/FORMAL_RESULTS.md)
- [Demo and recording guide](demo/README.md)
- [P1 build and integration handoff](sensor_node/tests/P1_HANDOFF.md)
- [P1 requirements and QNX test evidence](sensor_node/tests/P1_TRACEABILITY.md)
- [CP-B analysis script](sensor_node/tests/analyze_cpb.py)
- [Flood Tracker — base research paper](https://doi.org/10.1109/PECCII70991.2026.11661865)
- [Sun et al. — concurrency bugs in interrupt-driven IoT programs](https://doi.org/10.1109/JIOT.2019.2925291)
- [QNX SDP 8.0 documentation](https://www.qnx.com/developers/docs/8.0/)
- [SDG 11](https://sdgs.un.org/goals/goal11) and [SDG 13](https://sdgs.un.org/goals/goal13)

Academic prototype for coursework; not a certified flood-warning system.
