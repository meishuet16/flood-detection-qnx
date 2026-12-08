# P4 telemetry and experiment handoff

This handoff covers only P4-owned files. It uses the existing P3 message/event contracts and does not change shared headers, P1/P2/P3 code, or the top-level Makefile.

P3 has confirmed that P4 may use the approved 176-byte telemetry reply and 64-byte subscription request. P4 uses the agreed CRC, token, increasing-sequence, and registered-event contracts. The four shared demo tokens are supplied privately and must remain outside the repository.

## P4 files

- `telemetry/telemetry.c`: QNX telemetry client, one-second snapshot aggregation, broker reconnect, and registered anomaly subscription.
- `telemetry/bridge.c`: capacity-64 drop-oldest queue and nonblocking UDP JSON sender.
- `telemetry/harness.c`: CPU hog, malformed-message, burst, and script-coordinated fault scenarios.
- `host/dashboard.py`: dependency-free live UDP display. It shows water-level history, risk, accepted/rejected counts, reject-code counts, and queue metrics. Its 30-second summary is a local display template and does not take part in alarm decisions.
- `host/analyze.py`: reads CP-A latency directly from actuator `OUTPUT.value2` (nanoseconds; `OUTPUT.seq` is the trial id), joins ordinary samples to outputs by sequence, excludes degraded outputs/data-age events from normal latency, and reports sampler `HB_MISS` to the next actuator `OUTPUT` reaction separately. With pandas/Matplotlib installed it writes PNG box plots; otherwise it uses Python's CSV module and writes SVG box plots.
- `scripts/`: experiment defaults and QNX run/fault orchestration.
- `telemetry/tests/fake_snapshot_broker.c` and `run_fake_snapshot_smoke.sh`: standalone QNX fake-snapshot L1 check; starts P4 before the broker, serves snapshots and one registered anomaly pulse, and checks that P4 queries a snapshot after that pulse.

## P2 event rows consumed by P4 analysis

The analyzer reads the CSV event rows using the agreed P2 event contract. `ts_ns` is monotonic nanoseconds; `seq`, `value1`, and `value2` retain their event-specific meanings below.

| P2 thread / event | `seq` | `value1` | `value2` | P4 treatment |
|---|---|---|---|---|
| `actuator / ACT_WAKE` | Cause sequence or CP-A trial | Risk | State version | Context only; not latency. |
| `actuator / OUTPUT` | Cause sequence or CP-A trial | Risk | Latency in ns; `-1` means no new cause | CP-A takes `value2` directly for rows whose seq has a `CPA_TRIGGER`; ordinary runs join valid non-DEGRADED outputs to `SAMPLE` by seq. |
| `actuator / EXEC` | Cause sequence or CP-A trial | Wake-to-output execution ns | Siren state | Context; not substituted for end-to-end latency. |
| `actuator / DEADLINE_MISS` | Cause sequence or CP-A trial | Latency ns | Deadline ns (20,000,000) | Counted separately; does not supply a latency sample. |
| `actuator / DEGRADED_OUT` | Last good sensor seq | Data age ns | Stale bound ns (500,000,000) | Summarized as data age; never treated as actuator latency or a deadline miss. |
| `actuator / WCET` at exit | 0 | Max observed execution ns | Mean execution ns | Summary only; not a proven WCET. |
| `watchdog / HB_MISS` | 0 | Thread id (sampler 0, fusion 1, uplink 2) | Missed periods | For the sampler row (`note=sampler`), start the fail-safe reaction timer. |
| `watchdog / STATE` | 0 | State (4 is DEGRADED) | DEGRADED on/off | State context only. |
| `watchdog / WCET` at exit | 0 | Max observed watchdog tick ns | Tick count | Summary only; not a proven WCET. |
| `cpa_test / TRIAL` | Trial number | Mode | 0 | CP-A trial context. |
| `cpa_test / TRIAL_SKIP` | Trial number | Error code | 0 | Counted separately as a skipped CP-A trial. |
| `cpa_test / CPA_TRIGGER` | Trial number | Test risk | Publish time ns | Identifies CP-A trial ids; latency still comes directly from `OUTPUT.value2`. |
| `cpa_hog / HOG_START`, `HOG_END` | Trial number | Priority (22) | Busy time ns | CP-A stress context only. |
| `uplink / LOCK_REQ`, `LOCK_GOT`, `LOCK_REL` | Cause sequence | Lock metadata | Lock metadata | Concurrency context; not latency input. |

All these rows are written to the P1/P2 `sensor.csv` (`module=sensor`); the thread column identifies `actuator`, `watchdog`, `cpa_test`, `cpa_hog`, or `uplink`. P2's stderr summaries (`ACTUATOR_SUMMARY`, `ACTUATOR_EXEC_HIST_0.1ms`, `WATCHDOG_SUMMARY`, `CPA_TEST_SUMMARY`) are text summaries, not CSV event rows consumed by `analyze.py`.

For watchdog reaction, P4 pairs each sampler `HB_MISS` with the first following actuator `OUTPUT` row and reports the timestamp difference separately from normal latency statistics. `DEGRADED_OUT` is counted as a data-age event only.

## Build and launch

For an isolated P4 L1 smoke check, first start the Windows dashboard, then run this on the QNX VM after setting the group's approved nonzero demo tokens in the environment:

```sh
sh telemetry/tests/run_fake_snapshot_smoke.sh 60
```

The smoke logs and compiled binaries are kept in `/tmp/p4_l1_<pid>/`; it does not need the P2 sensor/actuator source files. This verifies P4 against synthetic snapshots, not full P1/P2/P3 operation.

Run the dashboard on Windows:

```powershell
python host/dashboard.py --bind=0.0.0.0 --port=5005
```

Build the complete QNX application from a QNX SDP 8.0 command shell after selecting the current `main` branch and setting the four privately supplied demo token values in the build environment. P2 was merged in PR #3 and P4 in PR #4; the current `main` contains both production source sets. Do not copy sample or placeholder token values into the source:

```powershell
call C:\Users\User\qnx800\qnxsdp-env.bat
make all
```

The repository's `all` target includes the P1/P2/P3/P4 sources and links `-lsocket`. The P4 client requires nonzero telemetry and harness build tokens; no values are stored in this repository.

The complete QNX x86_64 `make all` build has passed on the Windows host with QNX SDP 8.0 and warnings treated as errors. The local `floodqnx` VM is running QNX 8.0 x86_64 with one CPU and 1 GB RAM, and SSH access is verified. P4's fake-broker subscription/anomaly smoke, a short full-system run, and one short precheck of each required fault scenario completed with local test-only tokens. The `bad_msg` precheck observed all eight specified reject codes, broker restart recovered, and `stall_sampler` measured a 0.814 ms watchdog-to-output reaction. These are pre-integration checks, not the required full-length group measurements. The 60-second × 3 CP-A/CP-B runs and final L4 results remain pending the group's privately supplied tokens.

After deploying the three QNX executables to the target, run the experiment scripts from the QNX project directory. Start the Windows dashboard first. CP-A runs default to 3 repetitions of `cpa_controlled`; CP-B can be selected with `flood_rise`:

```sh
sh scripts/run_baseline.sh cpa_controlled 3
sh scripts/run_pi_only.sh cpa_controlled 3
sh scripts/run_resolution.sh cpa_controlled 3
sh scripts/run_baseline.sh flood_rise 3
sh scripts/run_resolution.sh flood_rise 3
```

Each fresh run starts a new broker before starting sensor_node, so the broker's in-memory replay history and the sender's sequence both start cleanly. Normal experiments get a 10-second warm-up and record 60 measured seconds by default. The `stall_sampler` fault run sets warm-up to 0 so its fault at logical second 2–3 is included in watchdog metrics. CSVs, `run_info.txt`, and a 10-second `.kev` are saved under `logs/<run_id>/`. The script's defaults are in `scripts/env.sh`. Set `VM_CPUS=1`, `VM_RAM_MB=1024`, `VM_NETWORK=host-only`, and `QNX_VERSION` in the shell to record the actual measurement environment. Set `GIT_COMMIT` when the target does not have the Git checkout.

Run the fault suite or one named scenario:

```sh
sh scripts/run_faults.sh all
sh scripts/run_faults.sh bad_msg
MODE=baseline sh scripts/run_faults.sh cpu_hog
```

`kill_broker` stops only the broker process started by that run, waits ten seconds, then restarts it. `kill_telemetry` sends SIGTERM to that run's telemetry process. `stall_sampler` is selected on the P1 process through its existing scenario option. `host_down` asks the operator to close the Windows dashboard. The optional `deadlock` scenario remains a P2-owned experiment and is not included in the required fault-suite list.

Analyze saved runs on Windows:

```powershell
python -m pip install -r host/requirements.txt
python host/analyze.py logs --output analysis
```

The analyzer reports measured sample counts, matched outputs, min/mean/P95/P99/max normal latency, deadline misses, races, rejection codes, queue high-water/drop values, and trace paths. It reports watchdog reaction separately from sampler `HB_MISS` to the next actuator `OUTPUT`; `DEGRADED_OUT` remains data-age information and is not folded into latency. It does not infer missing measurements or claim that observed maxima prove WCET. If Matplotlib is unavailable, it still writes the summaries and SVG box plots using only Python's standard library.

## Interface and behavior notes

- Broker requests use P3's 176-byte `flood_telemetry_reply_t`; the normal request remains a 32-byte `MSG_TELEMETRY_REQ` with `len=0`.
- The client retries `name_open` on the next one-second timer tick. Query and subscribe messages share one monotonically increasing telemetry sequence, serialized across their threads.
- The anomaly event is registered with `MsgRegisterEvent` before `MSG_SUBSCRIBE`. The receiver thread queues anomaly JSON ahead of periodic rows. It unregisters the event before closing the broker connection.
- After receiving `PULSE_ANOMALY`, the receiver immediately queues the pulse level as a high-priority anomaly JSON, then sends `MSG_TELEMETRY_REQ` on the same serialized telemetry sequence. The full returned risk/sensor identity and broker counters refresh the next periodic row. If that bounded query fails, the pulse is still forwarded and the failure is logged.
- The UDP bridge is nonblocking. Send failures increment a counter and are not retried. UDP alone cannot reliably detect that a dashboard process has closed; `host_down` therefore checks nonblocking behavior and local-alarm independence rather than requiring a `sendto` error.
- Dashboard JSON keeps `ts_ns` as the broker snapshot time for compatibility and adds `sample_ts_ns` for the sensor acquisition time plus `sensor_state` (`NO_DATA`, `CURRENT`, `STALE`, or `UNKNOWN`). The dashboard reports missing UDP data and a stale link after its configurable silence timeout.
- The bounded queue drops its oldest row at capacity and reports both drop count and high-water mark.
- The P4 fault harness uses the telemetry identity for malformed telemetry requests so the broker can return the expected validation codes. Its ACTUATE probe uses the configured harness identity and is expected to fail with `E_POLICY`.
- Experimental files are evidence, not source. Do not replace missing logs or traces with expected values.
