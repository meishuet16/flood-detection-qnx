# Smart Flood Detection QNX

A real-time, context-aware flood early-warning prototype developed for **SCSE3143 — Ubiquitous Computing**, Faculty of Computing, Universiti Teknologi Malaysia (UTM).

![QNX](https://img.shields.io/badge/RTOS-QNX%20Neutrino%208.0-blue)
![Language](https://img.shields.io/badge/Language-C%20%7C%20Python-informational)
![Platform](https://img.shields.io/badge/Platform-x86__64%20VirtualBox-lightgrey)
![Status](https://img.shields.io/badge/Status-Integration%20in%20progress-orange)
![SDGs](https://img.shields.io/badge/SDGs-11%20%26%2013-green)

## Overview

The project adapts a published multi-sensor IoT flood-monitoring architecture into a QNX software-in-the-loop (SIL) system. Simulated environmental readings are processed at the edge to detect changing flood risk, publish local alarm states and support remote monitoring.

It focuses on two interacting concurrency problems: priority inversion and inconsistent sensor snapshots. The prototype is designed to preserve local safety decisions independently of the telemetry service.

- **SDG 11:** Sustainable Cities and Communities — disaster preparedness and early warning.
- **SDG 13:** Climate Action — resilience to flood-related hazards.

This is an academic simulation, not a certified flood forecasting or physical actuator-control system.

## System architecture

The following diagram describes the intended integrated architecture. P1 is implemented and independently tested; the remaining production modules require integration.

```mermaid
flowchart LR
    subgraph SN["QNX: sensor_node"]
        S["Sampler · 100 ms"] --> R["32-record ring buffer"]
        R --> F["Fusion and risk assessment"]
        F --> A["Shared alarm state"]
        A --> C["Actuator controller"]
        W["Watchdog"] --> A
        F --> U["Uplink / anomaly queue"]
        S -. "Heartbeat" .-> W
        F -. "Heartbeat" .-> W
        U -. "Heartbeat" .-> W
    end
    C --> O["Simulated siren / pump / gate"]
    U -->|"Native IPC and pulses"| B["QNX: ipc_security_broker"]
    B -->|"Snapshot / event"| T["QNX: telemetry_genai_client"]
    T -->|"JSON over UDP"| D["Host dashboard"]
```

| Component | Responsibility |
| --- | --- |
| Sensor node | Periodic sampling, validation, filtering, risk classification, local safety control |
| IPC security broker | Message validation, sequence/freshness checks, replies and anomaly events |
| Telemetry client | Aggregation, host communication, fault injection and monitoring |
| Host dashboard | Visualization and analysis; no actuator authority |

## Features

### Implemented in P1

- Five deterministic simulated channels: water level, rainfall, flow, temperature and humidity.
- QNX monotonic 100 ms timer using pulses with explicit sampler priority.
- Normal, rising-flood, flash-flood and sampler-stall scenarios.
- Spike, missing, stuck and out-of-range fault injection.
- Five-sample median filter, validity checks, hysteresis and confirmed-raw critical detection.
- Immutable sequence numbers and timestamps; synchronized circular buffer.
- Uplink with bounded `MsgSend`, approximately one-second reconnect attempts, queued anomaly pulses and watchdog heartbeat calls.
- Controlled CP-B experiments, CP-A uplink hooks, CSV logging and QNX application tracing.

### Intended integrated features

- P2 safety actuator and watchdog, with a 20 ms sample-to-output deadline target.
- P3 production broker, shared message/CRC/token/logger contracts and eight rejection-code tests.
- P4 telemetry, dashboard, fault harness and integrated timing experiments.

## Flood-risk states

| State | Main condition / behavior |
| --- | --- |
| NORMAL | Routine monitoring |
| ADVISORY | Filtered water level ≥150 cm or rapid rise ≥5 cm in one second |
| WARNING | Filtered level ≥200 cm, or ≥170 cm with rainfall ≥30 mm/h |
| CRITICAL | Validated raw level ≥250 cm; manual acknowledgement and recovery threshold required to clear |
| DEGRADED | Invalid/stale sensing or safety watchdog fault; conservative warning behavior |

The thresholds are simulation design parameters. Recovery uses hysteresis and validity rules; actual safety output and acknowledgement behavior require P2 integration.

## Concurrency experiments

| Problem | Baseline | Resolution |
| --- | --- | --- |
| CP-A — Priority inversion | Long workload inside the alarm-state lock, with competing medium-priority execution | Priority inheritance and copy-only critical sections; a separate PI-only mode isolates the effects |
| CP-B — Inconsistent snapshots | Deliberate split updates and out-of-order message attempts | Synchronized immutable records, preserved sequence numbers and broker ordering checks |

## Independent QNX results

P1 experiments were executed on QNX SDP 8.0 x86-64 in Oracle VirtualBox (1 vCPU, 1 GiB RAM). The six corrected CP-B runs used the same binary at implementation revision [`5b3e883`](../../commit/5b3e883), seed 42 and the `flood_rise` scenario.

| Metric | Baseline | Resolution |
| --- | ---: | ---: |
| Runs × duration | 3 × 60 s | 3 × 60 s |
| Samples processed | 1,800 | 1,800 |
| Inconsistent snapshot detections | 1,800 | 0 |
| Deliberate out-of-order attempts | 900 | 0 |
| Wrong state transitions | 0 | 0 |
| Sample / fusion sequence gaps | 0 | 0 |
| Timer overruns / logger drops | 0 / 0 | 0 / 0 |

Additional observations:

- Mean sampling intervals were within 0.003 ms of the 100 ms target across the six runs; maximum observed jitter (interval spread) was 69.589 ms.
- The 600-second ring-buffer soak consumed 6,000 records with no skipped samples and 5,968 expected rolling overwrites.
- The separate QNX fake-broker test verified `E_REPLAY` for an older sequence and exercised timeout/reconnect behavior.
- A genuine P1 application `.kev` trace and live `pidin` output were captured. A System Profiler screenshot was not saved.

**Verification boundary:** The six runs used temporary P2/P3 stubs and no production broker. Out-of-order attempts are not broker rejection counts. The CP-A check covered only P1 uplink hooks. Neither the integrated 20 ms deadline nor the full-system security/fault acceptance has been established. VM observations are not a WCET guarantee.

## Repository structure

```text
flood-detection-qnx/
├── README.md
└── sensor_node/
    ├── main.c / app.h
    ├── sampler.c
    ├── fusion.c
    ├── ringbuf.c / ringbuf.h
    ├── uplink.c
    ├── p1_*.c / p1_*.h
    └── tests/
        ├── P1_HANDOFF.md
        ├── P1_TRACEABILITY.md
        ├── analyze_cpb.py
        └── QNX and focused C test sources
```

The planned integrated repository also includes `common/`, `broker/`, `telemetry/`, `host/` and the top-level Makefile. These are not part of the verified P1 snapshot.

## Getting started

### Prerequisites

- QNX SDP 8.0 with the appropriate development license and `qcc` compiler.
- An x86-64 QNX virtual target; the tested configuration uses VirtualBox.
- QNX Momentics for System Profiler inspection.
- Python 3 for CP-B analysis and planned host-side tooling.

```bash
git clone https://github.com/meishuet16/flood-detection-qnx.git
cd flood-detection-qnx
```

For independent P1 build, deployment and testing, follow the [P1 handoff guide](sensor_node/tests/P1_HANDOFF.md). It documents the required local test stubs, compiler flags, commands and integration interfaces. The ignored local stubs and generated evidence are not distributed in Git, so a fresh clone alone cannot reproduce the mock-backed executable without preparing those dependencies.

After building and deploying the P1 test executable to the QNX target, representative commands are:

```sh
./sensor_node --mode=resolution --duration=5 --seed=42 --scenario=normal --log=/tmp/p1-normal
./sensor_node --mode=baseline --duration=60 --seed=42 --scenario=flood_rise --log=/tmp/p1-baseline
./sensor_node --mode=resolution --duration=60 --seed=42 --scenario=flood_rise --log=/tmp/p1-resolution
```

For the complete group system, the intended build command is `make all` after the production shared contracts, Makefile and member modules are available. Start the broker, sensor node and telemetry client in that order. Do not link local test stubs into the production build.

## Team responsibilities and integration

| Role | Assigned scope |
| --- | --- |
| P1 | Edge sensing, context awareness, ring buffer, uplink and CP-B |
| P2 | Safety actuator, watchdog, shared state and controlled CP-A |
| P3 | IPC security gateway, common contracts and top-level build |
| P4 | Telemetry, dashboard, fault injection, analysis and integrated experiments |

Development takes place on member branches. Review changes through pull requests, preserve meaningful commit history and verify the integrated QNX build before merging production changes. Keep credentials, license files, private keys, VM images, temporary stubs and generated build artifacts out of Git.

### P1 documentation

- [Acceptance traceability and measured results](sensor_node/tests/P1_TRACEABILITY.md)
- [Build, execution and integration handoff](sensor_node/tests/P1_HANDOFF.md)
- [CP-B reference analysis](sensor_node/tests/analyze_cpb.py)
- [P1 development history through the tested handoff](https://github.com/meishuet16/flood-detection-qnx/compare/d8655b6...205ccf6)

Raw experimental evidence is retained locally under `sensor_node/tests/.build/evidence/`; the traceability document indexes the available files and their verification scope.

## References

- Al Amin et al. (2026). *A Multi-Sensor IoT Architecture for Resilient Flood Forecasting: Integrating Real-Time Data Fusion and Cloud-Based Alerting.* [DOI](https://doi.org/10.1109/PECCII70991.2026.11661865)
- Sun et al. (2019). *Disclosing and Locating Concurrency Bugs of Interrupt-Driven IoT Programs.* [DOI](https://doi.org/10.1109/JIOT.2019.2925291)
- [QNX SDP 8.0 documentation](https://www.qnx.com/developers/docs/8.0/)
- [United Nations SDG 11](https://sdgs.un.org/goals/goal11) and [SDG 13](https://sdgs.un.org/goals/goal13)
