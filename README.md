# Smart Flood Detection on QNX

**SCSE3143-02 Ubiquitous Computing · Universiti Teknologi Malaysia (UTM)**

[![Live slides](https://img.shields.io/badge/▶%20Live%20slides-meishuet16.github.io-orange?style=for-the-badge)](https://meishuet16.github.io/flood-detection-qnx/)

![QNX](https://img.shields.io/badge/RTOS-QNX%20Neutrino%208.0-blue)
![Language](https://img.shields.io/badge/Language-C%20%7C%20Python-lightgrey)
![Platform](https://img.shields.io/badge/Platform-VirtualBox%20SIL-blue)
![Status](https://img.shields.io/badge/L4%20formal%20runs-complete-brightgreen)
[![Deploy slides](https://github.com/meishuet16/flood-detection-qnx/actions/workflows/pages.yml/badge.svg)](https://github.com/meishuet16/flood-detection-qnx/actions/workflows/pages.yml)

This project is a flood early-warning station built as a real-time system on QNX Neutrino. Simulated sensors feed a local alarm that must react within **20 ms**. A security broker checks every message before it leaves the device, and a host dashboard shows the live state. Everything runs as Software-in-the-Loop (SIL) in a QNX virtual machine, so no physical hardware is needed.

> **▶ Presentation deck with recorded demos:** **https://meishuet16.github.io/flood-detection-qnx/**
> 23 slides, with real screen recordings of the QNX runs on slides 6, 9, 11 and 13. Use → / ← to move between slides.

| I want to… | Go to |
| --- | --- |
| Watch the presentation | [Live slides](https://meishuet16.github.io/flood-detection-qnx/) |
| See the measured results | [§5 Results](#5-results-formal-l4-campaign) · [`FORMAL_RESULTS.md`](demo/results/FORMAL_RESULTS.md) |
| Record the video | [`SPEAKER_SCRIPT.md`](presentation/SPEAKER_SCRIPT.md) · [`DEMO_SCRIPT.md`](presentation/DEMO_SCRIPT.md) |
| Run the demo on the VM | [§7 Quick start](#7-quick-start) · [`demo/README.md`](demo/README.md) |
| Build from source | [`docs/SETUP.md`](docs/SETUP.md) |

---

## 1. Overview

- **Base application:** adapted from [Flood Tracker (Al Amin et al., 2026)](https://doi.org/10.1109/PECCII70991.2026.11661865), a published multi-sensor IoT flood-monitoring system.
- **Sustainable Development Goals:** **SDG 11** (Sustainable Cities and Communities) and **SDG 13** (Climate Action). Timely local warnings support disaster preparedness.
- **Why real-time:** water rises fast, networks fail during floods, and many sensors update at once. The alarm path must stay predictable even when monitoring is slow or offline.

Every 100 ms the sensor node samples water level, rainfall, flow, temperature and humidity. It filters unreliable readings and computes a risk level. The actuator then drives the simulated outputs:

| Risk level | Meaning | Simulated outputs |
| --- | --- | --- |
| NORMAL | Safe for routine monitoring | Pump off · siren off · gate open |
| ADVISORY | Water elevated or rising quickly | Pump off · siren off · gate open (reported to the dashboard) |
| WARNING | Flood risk is high | Siren **YELLOW** |
| CRITICAL | Validated water level at the critical threshold | Pump **ON** · siren **RED** · gate **CLOSED** |
| DEGRADED | Sensor data or a safety-critical thread is unreliable | Fail-safe: treated as WARNING (siren **YELLOW**) |

## 2. Architecture

```mermaid
flowchart LR
    subgraph SN["sensor_node (one QNX process)"]
        S["Sampler · P20<br/>5 simulated sensors, 100 ms"] --> R[("Ring buffer")]
        R --> F["Fusion · P28<br/>risk level"]
        F --> A["Actuator · P30<br/>pump / siren / gate"]
        W["Watchdog · P24"] -.heartbeats.-> S
        F --> U["Uplink · P15"]
    end
    U -- "native QNX message passing" --> B["ipc_security_broker<br/>CRC · token · sequence · policy"]
    B --> T["telemetry_genai_client<br/>1 snapshot / s"]
    T -- "UDP JSON" --> D["Host dashboard<br/>(Windows)"]
```

- **Three QNX processes:** `sensor_node`, `ipc_security_broker` and `telemetry_genai_client`.
- **The local alarm path stays inside `sensor_node`:** sampler → fusion → actuator. It keeps working if the broker, telemetry or dashboard fails.
- **The broker checks every message** for version, length, CRC, token, replay, staleness, range and policy. Telemetry has no authority over the actuator.

## 3. Team

| Member | Module | Responsibility |
| --- | --- | --- |
| P1 · Lee Mei Shuet | Sensor node | Simulated sensors, timer, filtering, ring buffer, uplink, CP-B race-condition experiment |
| P2 · Wong Jia Hui | Actuator and watchdog | Safety responses, shared alarm state, CP-A priority-inversion experiment, presentation deck |
| P3 · Loh Su Ting | IPC security broker | Shared contracts, native QNX messaging, CRC, token and access checks |
| P4 · Christ Ting Shin Ling | Telemetry and fault injection | Host dashboard, stress tests, timing analysis, experiment coordination |

## 4. Concurrency problems investigated

Each problem is run in a **baseline** mode (the problem present) and a **resolution** mode (fixed). CP-A also has a **PI-only** mode that applies just one of the two fixes.

| Problem | What goes wrong | Fix |
| --- | --- | --- |
| **CP-A: priority inversion** | The priority-15 uplink holds the alarm lock. A priority-22 hog preempts it, so the priority-30 actuator waits about 100 ms. | Priority inheritance (`PTHREAD_PRIO_INHERIT`) **plus** a short, copy-only critical section |
| **CP-B: race condition** | Fusion reads a sensor record while the sampler is half-way through writing it, producing torn snapshots. Old records are also re-sent. | Copy the whole record under a mutex, check freshness on the copy, and reject old sequence numbers at the broker |

## 5. Results (formal L4 campaign)

The formal runs were done on 11 Dec 2026 on QNX SDP 8.0, in an x86_64 VirtualBox VM with 1 vCPU and 1 GiB.
- Each timed run is 10 s of warm-up plus 60 s measured, with seed 42 and one `.kev` kernel trace per run.
- Full tables, trace paths and interpretation: [`demo/results/FORMAL_RESULTS.md`](demo/results/FORMAL_RESULTS.md).

### CP-A: priority inversion (3 × 60 s per mode, 360 trials each, 20 ms deadline)

| Mode | Mean latency | Max latency | Deadline misses |
| --- | ---: | ---: | ---: |
| Baseline (no PI, 40 ms lock) | 92.6 ms | 99.0 ms | 360 / 360 |
| PI only (PI, 40 ms lock) | 40.1 ms | 42.3 ms | 360 / 360 |
| **Resolution** (PI + copy-only lock) | **0.012 ms** | **0.049 ms** | **0 / 360** |

**Both fixes are needed.**
- Priority inheritance removes the hog's roughly 60 ms of preemption.
- The short critical section removes the remaining 40 ms of lock-hold time.
- System Profiler traces show the uplink boosted from priority 15 to 29 while it holds the mutex.

### CP-B: race condition (3 × 60 s per mode, 1,800 samples each)

| Metric | Baseline | Resolution |
| --- | ---: | ---: |
| Inconsistent snapshots | 1,800 | **0** |
| Broker replay rejects (`E_REPLAY`) | 900 | **0** |
| Sample-to-output latency, mean / max (9 state-change outputs) | 2.16 / 2.88 ms ¹ | 0.034 / 0.037 ms |
| Wrong risk transitions | 0 | 0 |

¹ Includes the 2 ms split-update window injected to expose the race.

<p align="center">
  <img src="demo/results/analysis/cp-a_latency_boxplot.png" width="49%" alt="CP-A latency box plot, log scale">
  <img src="demo/results/analysis/cp-b_latency_boxplot.png" width="49%" alt="CP-B latency box plot, log scale">
</p>

### Fault injection (resolution mode)

| Scenario | Result |
| --- | --- |
| `bad_msg` | **8/8 rejected** with the correct code: E_VERSION, E_LEN, E_CRC, E_TOKEN, E_REPLAY, E_STALE, E_RANGE, and E_POLICY for an ACTUATE command |
| `burst` | 200 requests completed in 2.60 ms, with 0 failures and 0 drops |
| `cpu_hog` | 0 deadline misses, 0 timer overruns, 0 heartbeat misses |
| `stall_sampler` | Watchdog HB_MISS → fail-safe output in 0.501 ms → DEGRADED → recovers to NORMAL |
| `kill_broker` | The local alarm keeps running. The broker restarts (gen2) and the uplink reconnects. |
| `kill_telemetry` | The broker cleans up the disconnect and keeps serving the sensor |

One honest finding: in `stall_sampler` the watchdog's execution time reached **1.161 ms**, slightly over its 1 ms budget.

> All timing values are **observed statistics** (mean, percentiles, maximum) under the declared load on a virtual target. None of them is a proven worst-case execution time.

## 6. Real-time task design

| Task | Period / release | Ci (budget) | Di | Pi |
| --- | --- | ---: | ---: | ---: |
| Sampler | 100 ms | 5 ms | 50 ms | 20 |
| Fusion | new sample (100 ms) | 4 ms | 20 ms | 28 |
| Actuator | event-driven | 2 ms | 20 ms | 30 |
| Watchdog | 250 ms | 1 ms | 100 ms | 24 |
| Uplink | 100 ms | 3 ms | 100 ms | 15 |
| Broker | event-driven | 3 ms | 30 ms | 25 |
| Telemetry | 1 s | 50 ms | 500 ms | 10 |

- Total utilisation is about 17.4 %. This is a utilisation reference only, not a schedulability proof: with blocking, schedulability comes from response-time analysis and the measurements in §5.
- The budgets are design values. The measured maxima are compared against them in [`FORMAL_RESULTS.md`](demo/results/FORMAL_RESULTS.md), Table 4.3.

## 7. Quick start

**Requirements:**
- QNX SDP 8.0 (`qcc`)
- a QNX 8.0 x86_64 VirtualBox VM
- Python 3 on Windows, for the dashboard and analysis
- VS Code with the QNX Toolkit, or Momentics, for `.kev` traces

```bash
git clone https://github.com/meishuet16/flood-detection-qnx.git
cd flood-detection-qnx
make all        # builds sensor_node, ipc_security_broker, telemetry_genai_client
make test       # unit tests
```

**Demo on the VM, prepared in one step.** Rerun this after every reboot. It starts the VM, builds the binaries, copies them to the VM and opens the 3-pane terminal (Dashboard | Internal Logs | Experiment Runner):

```powershell
powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1
```

Then, in the Experiment Runner pane (QNX shell):

```sh
sh /tmp/flood-demo/demo.sh baseline   cpa_controlled 10   # CP-A problem
sh /tmp/flood-demo/demo.sh resolution cpa_controlled 10   # CP-A fixed
sh /tmp/flood-demo/demo.sh baseline   flood_rise 10       # CP-B problem
sh /tmp/flood-demo/demo.sh resolution flood_rise 20       # CP-B fixed
sh /tmp/flood-demo/demo.sh resolution bad_msg 8           # security faults
```

More details:
- [`demo/README.md`](demo/README.md): the full walkthrough, including fault scenarios and trace capture.
- [`docs/SETUP.md`](docs/SETUP.md): the verified machine setup.
- The token values live outside Git (`%LOCALAPPDATA%\P3FloodDemo`). For the format, see [`docs/p3-demo-tokens.example.env`](docs/p3-demo-tokens.example.env).

## 8. Presentation and demo video

| | |
| --- | --- |
| **Live deck** | **https://meishuet16.github.io/flood-detection-qnx/** |
| Offline | Double-click [`presentation/flood-slides.html`](presentation/flood-slides.html) in Chrome or Edge |
| Speaker script | [`presentation/SPEAKER_SCRIPT.md`](presentation/SPEAKER_SCRIPT.md): who says what on each slide, 4 speakers, about 7:45 |
| Demo script | [`presentation/DEMO_SCRIPT.md`](presentation/DEMO_SCRIPT.md): recording setup, timeline, what to point at in each clip |
| Deck controls | [`presentation/README.md`](presentation/README.md): keys, `?slide=N`, and how to re-record the clips |

**Deployment:**
- [`.github/workflows/pages.yml`](.github/workflows/pages.yml) publishes `presentation/` to GitHub Pages on every push to `main` that touches it, with the deck served as `index.html`.
- To redeploy by hand: **Actions → Deploy slides to GitHub Pages → Run workflow**.

## 9. Repository layout

| Path | Contents |
| --- | --- |
| `sensor_node/` | Sampler, fusion, actuator, watchdog and uplink threads; tests and P1 guides in `tests/` |
| `broker/` | `ipc_security_broker`: validation, policy, replay state, event log |
| `common/` | Shared message contract (`flood_msg.h`), configuration (`flood_cfg.h`), CRC32, timing and logging |
| `telemetry/` | `telemetry_genai_client`, UDP bridge, fault-injection harness |
| `host/` | `dashboard.py` (Windows dashboard) and `analyze.py` (results and box plots) |
| `demo/` | VM preparation, live 3-pane layout, screen recorder, formal results and analysis |
| `presentation/` | Slide deck, demo recordings (WebM) and scripts |
| `scripts/` | Experiment runner scripts for the QNX target |
| `docs/` | Setup, P3 interface and timing documents, P4 handoff |

**Team workflow:**
- Each member works on their own branch, and changes are merged through pull requests that keep individual commit history.
- Keep SDKs, tokens, VM images, logs and binaries out of Git.

## 10. Assignment mapping

| Phase | Requirement | Where |
| --- | --- | --- |
| 1. Application and concurrency | Published UbiComp application, SDG, IoT edge, security, Ti/Ci/Di/Pi, two interacting concurrency problems | §1–§4, §6 |
| 2. RTOS comparison | Three or more RTOSs compared on scheduling, memory protection, IPC, fault tolerance and timing | Technical report (QNX Neutrino, FreeRTOS, µC/OS-II); deck slide 21 |
| 3. QNX SIL implementation | Multi-process, multi-threaded prototype; baseline vs resolution; timing evidence | §5, `demo/results/`, `.kev` traces |

| Deliverable | Weight | Where |
| --- | ---: | --- |
| Technical report (PDF, 15–20 pages) | 10 % | Results source: `FORMAL_RESULTS.md` |
| Presentation and SIL demo video (6–8 min, all four on camera) | 3 % | [Live deck](https://meishuet16.github.io/flood-detection-qnx/) and scripts |
| QNX SIL code, Makefile, traces | 3 % | This repository |
| Group reflection (Gibbs, 500–1,000 words) | 2 % | Submitted separately |
| Forum Q&A | 2 % | UTM e-learning forum |

## 11. References

- [Flood Tracker: base research paper (Al Amin et al., 2026)](https://doi.org/10.1109/PECCII70991.2026.11661865)
- [Sun et al.: concurrency bugs in interrupt-driven IoT programs](https://doi.org/10.1109/JIOT.2019.2925291)
- [QNX SDP 8.0 documentation](https://www.qnx.com/developers/docs/8.0/)
- [SDG 11](https://sdgs.un.org/goals/goal11) · [SDG 13](https://sdgs.un.org/goals/goal13)
- Internal: [Formal results](demo/results/FORMAL_RESULTS.md) · [P1 handoff](sensor_node/tests/P1_HANDOFF.md) · [P1 traceability](sensor_node/tests/P1_TRACEABILITY.md) · [P4 handoff](docs/P4_HANDOFF.md) · [P3 timing verification](docs/P3_TIMING_VERIFICATION.md)

---

*Academic coursework prototype. It is not a certified flood-warning system.*
