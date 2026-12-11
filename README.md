# Smart Flood Detection QNX

**SCSE3143-02 Ubiquitous Computing · Universiti Teknologi Malaysia (UTM)**

![QNX](https://img.shields.io/badge/RTOS-QNX%208.0-blue)
![C](https://img.shields.io/badge/Language-C%20%7C%20Python-lightgrey)
![SIL](https://img.shields.io/badge/Platform-VirtualBox%20SIL-blue)
![Status](https://img.shields.io/badge/Status-L3%20verified%20%7C%20L4%20pending-blue)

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
| P1 | Sensor node | Simulated sensors, timer, filtering, ring buffer, uplink and race-condition experiment |
| P2 | Actuator and watchdog | Safety responses, shared alarm state and priority-inversion experiment |
| P3 | IPC security broker | Shared contracts, native QNX messaging, CRC, token and access checks |
| P4 | Telemetry and fault injection | Host dashboard, stress tests, timing analysis and experiment coordination |

The planned system uses three separate QNX processes: `sensor_node`, `ipc_security_broker` and `telemetry_genai_client`. The actuator and watchdog run as threads inside the sensor node.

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

## 6. Current test results

The P1 implementation was tested on an actual QNX 8.0 x86-64 virtual target with one vCPU and 1 GiB RAM.

CP-B was tested using six 60-second runs, with the same seed, scenario and corrected implementation revision (`5b3e883`).

| Result | Baseline | Resolution |
| --- | ---: | ---: |
| Samples processed | 1,800 | 1,800 |
| Inconsistent snapshots | 1,800 | 0 |
| Out-of-order attempts | 900 | 0 |
| Wrong risk transitions | 0 | 0 |
| Sequence gaps | 0 | 0 |
| Timer overruns | 0 | 0 |

The separate ten-minute ring-buffer test processed 6,000 records without skipped samples. Mean sampling intervals in the six CP-B runs were within 0.003 ms of 100 ms, although the maximum observed interval spread was 69.589 ms.

**Current status:** the complete production QNX `make all` and full-system Mode C L3 path passed on QNX SDP 8.0 x86_64 with the production broker, sensor node, telemetry client and Windows Dashboard. The formal-duration run used a 10-second warm-up and 60-second measurement, counted 600 sensor samples and had zero application rejections, terminal failures, queue drops or log drops. Analyzer regression tests passed, and a controlled CP-A baseline/resolution comparison is preserved in the external P3 handoff package. P3-05 is PASS for its specified access-policy criteria; P1 and P2 confirmed ALERT and HEARTBEAT remain reserved and return ENOTSUP without changing accepted or replay state. Private demo tokens are configured outside Git under `%LOCALAPPDATA%\P3FloodDemo`; group-wide token approval remains pending. The formal fifteen-run L4 campaign remains P4's responsibility and has not been run. QNX SIL observations do not prove hardware timing guarantees or mathematical WCET.

See [P1 test results and acceptance status](sensor_node/tests/P1_TRACEABILITY.md) for the complete evidence index.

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

**Demo and formal experiments:** [`demo/README.md`](demo/README.md) has the one-click preparation script (`demo/prep_demo.ps1`, rerun after every restart), the video recording script and the dashboard walkthrough. The formal L4 results (CP-A 3 × 3, CP-B 2 × 3, fault injection) are in [`demo/results/FORMAL_RESULTS.md`](demo/results/FORMAL_RESULTS.md).

The complete production QNX build has passed with `make all`. The [setup guide](docs/SETUP.md) records the verified machine and run procedure; the external handoff package contains raw QNX logs, Dashboard evidence and analysis results.

## 8. Repository and team workflow

| Location | Contents |
| --- | --- |
| `sensor_node/` | Sensor node source code |
| `sensor_node/tests/` | Tests, analysis script and integration guides |
| `common/`, `broker/` | Shared contracts, security checks and native QNX IPC server |
| `telemetry/`, `host/` | Production telemetry client, UDP bridge and host dashboard |

Each member develops on their own branch and contributes meaningful commits. Review integration changes through pull requests and preserve individual commit history. The group target is at least 10 meaningful commits per member. Keep SDKs, credentials, temporary stubs, VM images and generated binaries out of Git.

## 9. Documentation and references

- [P1 build and integration handoff](sensor_node/tests/P1_HANDOFF.md)
- [P1 requirements and QNX test evidence](sensor_node/tests/P1_TRACEABILITY.md)
- [CP-B analysis script](sensor_node/tests/analyze_cpb.py)
- [Flood Tracker — base research paper](https://doi.org/10.1109/PECCII70991.2026.11661865)
- [Sun et al. — concurrency bugs in interrupt-driven IoT programs](https://doi.org/10.1109/JIOT.2019.2925291)
- [QNX SDP 8.0 documentation](https://www.qnx.com/developers/docs/8.0/)
- [SDG 11](https://sdgs.un.org/goals/goal11) and [SDG 13](https://sdgs.un.org/goals/goal13)

Academic prototype for coursework; not a certified flood-warning system.
