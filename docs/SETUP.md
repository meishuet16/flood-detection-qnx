# P3 QNX Setup and Run Guide

## Final pre-merge audit — 2026-12-08

P3 branch is pushed; see PR #5 for its current head. Full functional QNX tests used 3980fa97c5ae364c16b54bb9ce8a6ab01046d210. The only later source diff removes an extra blank line from the P3 reply-failure test runner; that targeted QNX test passed on source head 4d498aa. P3 PR #5 is open against main and is not merged. origin/main is 61bdc8148def24e998d05b8c43247bee226daf2d, an ancestor of p3-broker. P2 PR #3 and P4 PR #4 are already merged.

QNX SDP 8.0 x86_64: make test, test-security, test-telemetry, test-events, test-recovery, acceptance, test-integration and test-reply-failure passed. The long run handled 600 requests over 60.000332694 seconds (540 sensor, 60 telemetry), with zero failures, timeouts or response deadline violations. Actual timing is measured evidence, not a mathematical WCET proof.

The current make all gate fails under -Werror in P4-owned telemetry/telemetry.c: AF_INET is undeclared and risk_from_level is unused. A private-copy QNX compile probe passed after adding sys/socket.h and removing the unused helper; P4 source was not modified. P4 also needs to carry sample timestamp or QNX-computed age/freshness through UDP to the dashboard. Full production L3/L4 remain unpassed; P3-05 remains partial because ALERT/HEARTBEAT are temporary ENOTSUP pending payload semantics.

Requester approval of P4's interface baseline is recorded; P4 owner adoption remains pending. The manual-ack integration run logged 50 sampler records, but seq 50 had no FUSE/uplink event before shutdown; seq 1–49 received MSG_OK and the broker had zero rejects/timeouts. P1 shutdown drain is the remaining follow-up if 50/50 delivery is required.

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

Raw logs, CSVs, source revisions and QNX trace are stored locally under build/p3-verification. This directory is ignored by Git and is not included in commits. The integration runner currently retains the historical directory name phase8; source-revisions.json gives the exact source snapshots, including main 61bdc81, P3 c7c89a7 and P2 b56aa9e.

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

Do not use make all as a P3-only build. It includes P4 production telemetry sources. The latest assembled QNX x86_64 make all failed in P4-owned telemetry/telemetry.c because AF_INET was undeclared and risk_from_level was unused under -Werror. P3 standalone and the available P1/P2/P3 partial system were tested separately. Full production Mode C, L3 and L4 remain pending.

## Troubleshooting and safe shutdown

- SSH reports Corrupted MAC: use the SSH config above. Keep host-key checking enabled; do not disable it.
- Broker service path already exists: check whether the project's broker is already running before starting another test. Let the active bounded test finish; do not kill unrelated processes.
- Monitor reports token rejection: verify that the monitor's FLOOD_TOKEN_TELEMETRY value matches the broker runtime value.
- Monitor says NO DATA: this is expected for standalone P3 when no sensor_node is running. Use make test-integration for real sensor records.
- To stop the manual demo, the script sends SIGTERM, waits for the broker, and confirms /dev/name/local/flood_broker was removed. The QNX test runners also stop only the processes they launched.
- make clean removes build/common-v1 only; it does not delete saved QNX evidence under build/p3-verification.

## Private demonstration token setup

A proposed local configuration is prepared outside this repository but is not yet group-approved. Use it only for private SIL runs; do not copy the actual values into this guide or Git. The Makefile maps FLOOD_TOKEN_SENSOR to P1_SENSOR_TOKEN_VALUE. Source the matching QNX runtime environment before starting the broker. Documentation examples must use placeholders only. Static tokens are demonstration authentication, not production cryptography.
