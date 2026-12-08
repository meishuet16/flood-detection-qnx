# P3 QNX Setup and Run Guide

## Final P3 closure — 2026-12-08

The latest main snapshot is `2ebfef125bd6b9bf0c81c6cb64f7d47ce3baf966`; PRs #3, #4 and #5 are merged. Final P3 source fix is commit `4a383ead9f27b1b868f45c42f4fe3d2596fc517a` on `p3-broker`.

QNX 8.0 x86_64 `make acceptance` passed on that source: the new lock-timing clock-failure tests passed, all existing QNX test suites passed, and the 60-second run returned 600/600 replies with zero failures, timeouts, budget violations or log drops. Timing results are observations, not mathematical WCET guarantees. `make test-integration` also passed on this commit across the available P1/P2/P3 scenarios.

A fresh full `make all` attempt exits 2 in merged P4-owned `telemetry/telemetry.c`: `AF_INET` is undeclared and `risk_from_level` is unused under `-Werror`. The same source review found that P4 reads P3 snapshots and has an event path, but the dashboard packet carries the snapshot time rather than the sensor sample time, has no freshness state, and does not report UDP silence. `RUN_START` now exists and the analyzer applies warmup from it; the analyzer still does not cap events at `measured_duration_s`. Full production P4 interoperability and Mode C/L3/L4 remain unverified.

The manual-ack integration case still records 50 samples but sends 49; the broker accepts all 49 without error. The current test only requires the actuator wake, not delivery of all 50 samples. If all-sample delivery is an acceptance requirement, a P1 shutdown-drain change is still needed. P3-05 also remains partial: ALERT/HEARTBEAT return `ENOTSUP` until their payload meanings are agreed.

Last verified: 8 December 2026 on the current Windows laptop and its QNX 8.0 x86_64 VirtualBox target.

## Verified environment

- Repository: C:\Users\SCSM11\Documents\UTM used\Y3S1\Y3S1 Ubiquitous Computing\Assignment\flood-detection-qnx
- QNX SDP 8.0: C:\Users\SCSM11\qnx800
- VirtualBox VM: floodqnx, running with 1 vCPU and 1024 MiB, Host-Only networking.
- Host-Only host address: 192.168.56.1/24.
- QNX guest: root@192.168.56.101.
- SSH uses the existing pinned host key. QNX's SSH server needs the hmac-sha2-256 MAC setting; StrictHostKeyChecking remains enabled.

## Prepare PowerShell and QNX SDK

In a new PowerShell window, set the repository and QNX target:

~~~
$repo = 'C:\Users\SCSM11\Documents\UTM used\Y3S1\Y3S1 Ubiquitous Computing\Assignment\flood-detection-qnx'
Set-Location -LiteralPath $repo
$env:QNX_TEST_TARGET = 'root@192.168.56.101'
$env:QNX_TEST_SSH_CONFIG = Join-Path $env:TEMP 'p3-qnx-ssh-config'
@('Host *','    MACs hmac-sha2-256','    StrictHostKeyChecking yes') |
    Set-Content -LiteralPath $env:QNX_TEST_SSH_CONFIG -Encoding ascii
~~~

This temporary client configuration does not contain a token or private key. The host key is checked from the normal Windows OpenSSH known-hosts store.

Initialize the installed SDK and verify the compiler:

~~~
cmd.exe /d /c "call C:\Users\SCSM11\qnx800\qnxsdp-env.bat && qcc -V"
~~~

The build runs on Windows using QNX qcc and produces x86_64 QNX binaries. The test runner transfers those binaries over SSH/SCP and executes them on the QNX guest. Do not run a QNX ELF binary directly on Windows.

## Run independent P3 acceptance

Run these commands separately in the PowerShell window after preparing the environment above:

~~~
cmd.exe /d /c "call C:\Users\SCSM11\qnx800\qnxsdp-env.bat && make test"
cmd.exe /d /c "call C:\Users\SCSM11\qnx800\qnxsdp-env.bat && make acceptance"
cmd.exe /d /c "call C:\Users\SCSM11\qnx800\qnxsdp-env.bat && make test-integration"
~~~

- make test runs the QNX ABI/CRC and P3 security, telemetry, event, recovery, reply-failure and broker IPC suites.
- make acceptance runs make test, then the 600-request/60-second timing and trace run and clock-read calibration.
- make test-integration runs the latest P1/P3 candidate with the P2 production source from b56aa9e (now also merged into main) and P4 source inventory in an isolated temporary workspace. It runs actual QNX sensor_node and broker scenarios including flash, flood-rise, watchdog, replay/restart and 11000 mm range rejection. It does not edit member production files.
- Do not run two targets that start the named broker at the same time.

Raw logs, CSVs, source revisions and QNX traces are stored under the ignored build/p3-verification directory and are not included in commits. `phase8` is a historical runner directory name. The latest member integration manifest records main `2ebfef1`, P3 candidate `4a383ea`, P2 `b56aa9e` and P4 `7ff2e63`.

## Build and copy the standalone P3 broker and monitor

The following command was compiled successfully with QNX qcc and warning-as-error flags:

~~~
cmd.exe /d /c "call C:\Users\SCSM11\qnx800\qnxsdp-env.bat && make -B broker-basic p3-monitor FLOOD_TOKEN_TELEMETRY=0x735433"
~~~

The token in this command is a published local test fixture, not a production credential. To copy the binaries to the VM:

~~~
$cfg = $env:QNX_TEST_SSH_CONFIG
$target = $env:QNX_TEST_TARGET
ssh -F $cfg $target 'mkdir -p /tmp/p3-manual'
scp -F $cfg build/common-v1/ipc_security_broker build/common-v1/p3_monitor 'root@192.168.56.101:/tmp/p3-manual/'
~~~

For the P3-only demonstration, run this bounded remote script. It starts the actual broker, checks its service registration, runs the monitor with no sensor producer, then sends SIGTERM and checks service removal:

~~~
$remote = 'chmod 700 /tmp/p3-manual/ipc_security_broker /tmp/p3-manual/p3_monitor; export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_ACTUATOR=0x735432 FLOOD_TOKEN_TELEMETRY=0x735433 FLOOD_TOKEN_HARNESS=0x735439; /tmp/p3-manual/ipc_security_broker --mode=resolution --duration=15 --seed=42 --scenario=normal --log=/tmp/p3-manual/log > /tmp/p3-manual/broker.out 2>&1 & bp=$!; sleep 1; test -e /dev/name/local/flood_broker || exit 21; ls -l /dev/name/local/flood_broker; /tmp/p3-manual/p3_monitor --duration=3 --interval-ms=500; mr=$?; kill -TERM $bp; wait $bp; br=$?; test ! -e /dev/name/local/flood_broker || exit 22; echo STANDALONE_MONITOR_EXIT=$mr BROKER_EXIT=$br SERVICE_REMOVED=YES; tail -n 14 /tmp/p3-manual/broker.out; test $mr -eq 0 -a $br -eq 0'
ssh -F $cfg $target $remote
~~~

Verified output included BROKER_STATUS=CONNECTED, six displayed status=NO DATA snapshots, an accepted-message counter reaching seven (including the subscription and telemetry requests), zero transport/rejection errors, both exit codes zero and SERVICE_REMOVED=YES. This is the P3 diagnostic monitor, not a P4 dashboard.

To observe actual P1/P2 sensor values and the asynchronous 2603 mm anomaly, run make test-integration and review build/p3-verification/phase8/flash-resolution-flash-qnx.txt. That run also shows STALE DATA after the sensor stops. The runner owns its project test processes and performs bounded cleanup.

## Tokens

Production make all requires four nonzero values supplied by the group: FLOOD_TOKEN_SENSOR, FLOOD_TOKEN_ACTUATOR, FLOOD_TOKEN_TELEMETRY and FLOOD_TOKEN_HARNESS. The Makefile maps FLOOD_TOKEN_SENSOR to P1_SENSOR_TOKEN_VALUE for P1. Choose and transfer the production values through the group's private configuration process; do not commit real credentials. The values shown above are public disposable test fixtures. Static tokens are demonstration authentication only, not encryption or a cryptographic MAC.

## Full production build status

Do not use make all as a P3-only build. It includes merged P4 production telemetry sources. The latest QNX x86_64 `make all` attempt fails under `-Werror` in P4-owned `telemetry/telemetry.c` because `AF_INET` is undeclared and `risk_from_level` is unused. P3 broker and P1/P2/P3 scenarios are tested separately. P4 also needs to preserve the original sample timestamp and expose NO DATA, STALE DATA and current-data states to the dashboard. `host/analyze.py` now sees P4 `RUN_START` events and applies warmup, but does not filter to the configured measured end time. Full production Mode C, L3 and L4 remain unverified.

## Troubleshooting and safe shutdown

- SSH reports Corrupted MAC: use the SSH config above. Keep host-key checking enabled; do not disable it.
- Broker service path already exists: check whether the project's broker is already running before starting another test. Let the active bounded test finish; do not kill unrelated processes.
- Monitor reports token rejection: verify that the monitor's FLOOD_TOKEN_TELEMETRY value matches the broker runtime value.
- Monitor says NO DATA: this is expected for standalone P3 when no sensor_node is running. Use make test-integration for real sensor records.
- To stop the manual demo, the script sends SIGTERM, waits for the broker, and confirms /dev/name/local/flood_broker was removed. The QNX test runners also stop only the processes they launched.
- make clean removes build/common-v1 only; it does not delete saved QNX evidence under build/p3-verification.

## Private demonstration token setup

A proposed local configuration is prepared outside this repository but is not yet group-approved. Use it only for private SIL runs; do not copy the actual values into this guide or Git. The Makefile maps FLOOD_TOKEN_SENSOR to P1_SENSOR_TOKEN_VALUE. Source the matching QNX runtime environment before starting the broker. Documentation examples must use placeholders only. Static tokens are demonstration authentication, not production cryptography.
