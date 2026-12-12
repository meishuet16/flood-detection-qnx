# Smart Flood Detection on QNX

SCSE3143-02, Universiti Teknologi Malaysia. A software-in-the-loop flood warning system adapted from Flood Tracker (https://doi.org/10.1109/PECCII70991.2026.11661865), supporting SDG 11 and SDG 13.

## Architecture and team
Three independent QNX processes exchange native messages. P1 (Lee Mei Shuet): sampling, filtering, ring buffer, fusion and uplink. P2 (Wong Jia Hui): local actuator, watchdog and CP-A experiments. P3 (Loh Su Ting): IPC broker, security checks, replay protection and events. P4 (Christ Ting Shin Ling): telemetry, UDP bridge, dashboard and analysis.

Local safety: sampling → sensor buffer → risk assessment → shared alarm state → actuator. Monitoring: uplink → broker → telemetry → Windows dashboard. Local safety operates independently of monitoring availability. Sampling: 100 ms/FIFO 20; fusion FIFO 28; actuator FIFO 30; watchdog FIFO 24/250 ms; uplink FIFO 15; broker nominal FIFO 25; telemetry RR 10.

## Concurrency and observed results
CP-A reproduces priority inversion on the shared alarm lock. Priority inheritance removes medium-priority interference; short critical sections are also necessary. Formal maximum response: baseline 98.99 ms, PI-only 42.30 ms, resolution 0.049 ms. Resolution: 0/360 observed deadline misses.

CP-B reproduces inconsistent concurrent sensor records. Synchronized whole-record copies and sequence validation resolve it. Formal baseline/resolution: 1,800/0 inconsistent snapshots and 900/0 broker replay rejections.

The 11 December formal campaign contains 15 comparisons and seven fault runs. Separate 12 December supplementary measurements show one Fusion CPU-budget exceedance (17.646765 ms versus 4 ms) and 24/2,399 Uplink responses above 100 ms. Nine supplementary actuator transitions were below 20 ms. The historical watchdog 1.161 ms measurement is elapsed execution, not established CPU time. Finite VM measurements do not prove WCET or general schedulability.

## Installation and files
Follow [SETUP](docs/SETUP.md) for SDK, VM, networking, Python, private tokens, build, deployment, dashboard, experiments and analysis.

- sensor_node/: P1/P2 production sources and executable test sources
- broker/, common/: broker, shared contracts and tests
- telemetry/, host/: monitoring and analysis
- scripts/, demo/: deployment and experiment scripts
- [IPC interface](docs/IPC_INTERFACE.md): formats, replies, policy and subscriptions
- [Formal results](demo/results/FORMAL_RESULTS.md), demo/results/formal_raw/: original formal evidence
- [Evidence index](evidence/INDEX.md): supplementary, historical and trace coverage
- [P3 timing verification](docs/P3_TIMING_VERIFICATION.md)

MSG_ALERT and MSG_HEARTBEAT remain reserved and return ENOTSUP without accepted-state or replay advancement, as confirmed by P1 and P2.

Repository: https://github.com/meishuet16/flood-detection-qnx . Presentation is a separate deliverable: https://meishuet16.github.io/flood-detection-qnx/ . See SUBMISSION_VERIFICATION.md for missing evidence and verification limits.

## Experimental evidence
The submission retains 15 formal concurrency runs, seven formal fault runs and four supplementary timing runs. All 22 formal system.kev traces accompany their original logs. The [evidence index](evidence/INDEX.md) separates supplementary measurements, historical module acceptance and System Profiler captures. Measurements are observations under declared VM workloads, not proven WCET.
