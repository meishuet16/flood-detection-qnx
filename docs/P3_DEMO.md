# P3 Final Demonstration — 90 Seconds

Use the p3-broker branch, QNX 8.0 VM, P3 test binaries and actual saved QNX evidence. P3 clients are diagnostic/test tools; do not call them P4 production or full-group integration.

| Time | Show | Explain |
|---|---|---|
| 0–12 s | broker startup and /dev/name/local/flood_broker | Two server threads share a native QNX channel; service lifecycle is bounded. |
| 12–22 s | phase9/p3-standalone-monitor-qnx.txt | The P3 monitor connects and reports NO DATA when no sensor producer has sent a record. Each telemetry query is actual native IPC and counted as an accepted request. |
| 22–40 s | security-acceptance.txt | Normal P1-adapter message and all eight expected/actual rejection cases. CRC detects accidental corruption; the static token is demonstration-only. |
| 40–52 s | range-11000-acceptance.json and CP-B baseline output | Thirty 11000 mm P1 fault records received E_RANGE; the baseline run made 15 P1 out-of-order attempts and the broker logged 15 E_REPLAY rejections. |
| 52–68 s | flash-resolution-flash-qnx.txt | Real partial P1/P2/P3 run: monitor displayed live water/rain/flow/temperature/humidity/risk and received asynchronous PULSE_ANOMALY at 2603 mm. |
| 68–78 s | end of the flash monitor log | After the sensor stopped, the display changed to STALE DATA after the 500 ms threshold; latest accepted data is not automatically current data. |
| 78–90 s | phase6/timing-summary.json and P3_INTEGRATION_RESULTS.md | Broker timing is observed, not proven WCET. Full Mode C and L3/L4 remain pending P4 production build and group experiments. |

For a live P3-only run, follow docs/SETUP.md. For a real P1/P2/P3 run, use make test-integration; this executes controlled scenarios and saves raw logs. A video and spoken narration remain group submission work.
