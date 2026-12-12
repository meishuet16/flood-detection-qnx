# Installation and execution

## Requirements
QNX SDP 8.0, qcc x86_64, GNU make, OpenSSH/SCP, Python 3, and QNX Toolkit or Momentics System Profiler. Use a QNX 8.0 VirtualBox VM with 1 vCPU and 1024 MiB RAM to match formal experiments. SDK and VM images are not bundled.

Configure host-only networking: Windows 192.168.56.1 and guest 192.168.56.101, adjusted to your network. Verify SSH and pin the guest host key. Allow inbound UDP 5005 on the host-only interface.

```powershell
python -m pip install -r host/requirements.txt
```

## Demonstration tokens
The shared configuration was confirmed and distributed during P3 integration. Actual values are private and excluded. For an independent installation choose four distinct nonzero uint32 test values. Create a private PowerShell file outside this package assigning the environment variables FLOOD_TOKEN_SENSOR, FLOOD_TOKEN_ACTUATOR, FLOOD_TOKEN_TELEMETRY and FLOOD_TOKEN_HARNESS. Create a matching QNX environment file exporting exactly the same names and numeric values. Replace the placeholders in docs/p3-demo-tokens.example.env privately. The Makefile maps the sensor token to P1_SENSOR_TOKEN_VALUE. Load the matching set before build and runtime. Never include private configuration in Git or evidence. Static tokens are SIL demonstration authentication, not production cryptography.

## Build and deployment
Open a QNX SDP command shell (initialize <QNX_SDP>/qnxsdp-env.bat on Windows), enter the extracted package directory and load the private environment. Run `make --silent all`. Compiler: `qcc -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Werror`. Output: build/common-v1. Silent compilation prevents echoing token macros.

Create /tmp/flood on the guest, then copy build/common-v1 and scripts to it using SCP. Preserve the scripts directory hierarchy and normalize shell scripts to LF before transfer. Copy the private runtime environment separately, chmod it 600, and source it on QNX:

```sh
set -a
. /path/to/private-tokens.env
set +a
chmod +x /tmp/flood/common-v1/*
export APP_DIR=/tmp/flood/common-v1 RUN_ROOT=/tmp/flood/logs
export HOST_IP=192.168.56.1 HOST_PORT=5005
export VM_CPUS=1 VM_RAM_MB=1024 VM_NETWORK=host-only QNX_VERSION=8.0
export GIT_COMMIT=eae873759a20a81e16e6b428674c14fb59cd70ba
export TOKEN_SOURCE=group-agreed-demo
```

Start the Windows dashboard: `python host/dashboard.py --bind=0.0.0.0 --port=5005 --silence-timeout=3`.

```sh
export DURATION=5 WARMUP=0
sh /tmp/flood/scripts/run_experiment.sh resolution normal 1
```

The runner starts broker, sensor_node and telemetry in that order and cleans up its own processes. The dashboard is monitoring only.

## Experiments
Formal concurrency runs: DURATION=60, WARMUP=10, seed 42. Run baseline, pi_only and resolution with cpa_controlled, and baseline/resolution with flood_rise; replicate indices 1, 2, 3. Fault runs: DURATION=30, normally WARMUP=5; stall_sampler uses zero warm-up. Existing scenarios include cpu_hog, bad_msg, burst, kill_broker, kill_telemetry and stall_sampler. Host-down requires recording host shutdown and recovery times. Preserve the existing script workloads.

## Trace capture and analysis
The runner invokes tracelogger; verify the QNX utility is available. Open genuine .kev files in System Profiler. Retrieve run directories by SCP. Analyse all 22 runs with `python host/analyze.py demo/results/formal_raw --output analysis-output`. Without --warmup, the analyzer reads warmup_s from each run_info.txt, preserving the concurrency and fault runs' different measurement windows, including zero for stall_sampler. Preserve run_info.txt, identifiers, source revisions and raw logs.

CPU execution, elapsed processing, response latency, sampling intervals and watchdog reaction are different metrics. Process-lifetime counters do not equal measurement-window counts. See [formal results](../demo/results/FORMAL_RESULTS.md), [IPC contracts](IPC_INTERFACE.md) and [evidence index](../evidence/INDEX.md). Completed experiments need not be rerun for packaging.
