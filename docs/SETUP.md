# QNX P3 setup and verification

## Verified laptop and target

Windows host has QNX SDP 8.0 at `C:\Users\User\qnx800`, Python 3 and Git. The existing Oracle VirtualBox VM is `noname`, running QNX 8.0 x86_64 with **1 vCPU and 1024 MiB RAM**, adapter1 Host-Only, adapter2 disabled. Rechecked using VBoxManage showvminfo; do not recreate or resize the working target. The host address is 192.168.56.1 and this guest is 192.168.56.101. qconn uses 8000; SSH uses the existing configured login. Other teammates should clone the same code but verify their own local guest address. Independent laptops display their own simulation when P4's dashboard becomes available.

The guest uses procnto-smp-instr, so kernel tracing is available. Host and guest dates need not match; do not relabel raw logs. No new GUI screenshots are claimed. Actual terminal evidence and traces are in build/p3-verification; Momentics was not found, so a System Profiler screenshot remains unavailable on this laptop.

## Build on Windows

Open **cmd** in this repository, then run:

```bat
call C:\Users\User\qnx800\qnxsdp-env.bat
qcc -V
make broker-basic broker-client p3-test-client
make test
make acceptance
make test-integration
```

Before any QNX-running target, set the existing VM's SSH alias and config in the host shell:

```powershell
$env:QNX_TEST_TARGET = 'ubic-qnx'
$env:QNX_TEST_SSH_CONFIG = 'D:\Development\Projects\ubic-qnx\.local\ssh_config'
```

That config retains the pinned host key and existing VM identity. Run the make commands separately; test includes the common/P3 functional suites, acceptance additionally executes the 60-second/600-request workload and trace parsing, and test-integration assembles candidate P1/P3 sources with exact production files from the latest fetched P2 branch in an isolated worktree. Integration runs normal, flash, manual-ack, CP-A controlled, baseline, flood-rise and stall-sampler regressions on QNX, then checks live P1 reconnect after broker restart, replay rejection, and the coordinated broker restart rule for a P1 sequence reset. It records why full production make all still needs P4 sources. Typical acceptance takes a few minutes; test-integration takes a few minutes because flood-rise runs for 52 seconds and restart scenarios exercise two broker generations. Common-tests only compiles its 11 independent tests. Tests fail nonzero for compilation, transfer, unexpected status, timeout or evidence mismatch. The current workflow cross-compiles on Windows and runs binaries on QNX; Python on the guest is not required. Do not run target ELF binaries as Windows programs.

The compiler flags are `qcc -Vgcc_ntox86_64 -std=c11 -D_QNX_SOURCE -Wall -Wextra -Werror`. Production telemetry links `-lsocket`. Build output is build/common-v1. Broker alone does not require P2/P4 sources. Set `QNX_TEST_TARGET` in the host shell to override root@192.168.56.101. These runners assume the group's own local SIL VM; they do not test external systems.

`make all` deliberately lists the real required source paths. The main worktree still does not contain P2 or P4 production modules; test-integration overlays the latest unmodified P2 safety sources only in its ignored worktree and confirms that the remaining production-source blocker is P4 telemetry/bridge/harness. Production builds also require all four explicitly chosen FLOOD_TOKEN_* values. The Makefile maps FLOOD_TOKEN_SENSOR to P1_SENSOR_TOKEN_VALUE. Actual production token selection remains a group handoff. The published test constants are local demonstration fixtures, not secrets or defaults.

## SSH and deployment

Use the existing SSH config to retain the VM's pinned host key and identity:

```bat
ssh -F D:\Development\Projects\ubic-qnx\.local\ssh_config ubic-qnx "uname -a"
ssh -F D:\Development\Projects\ubic-qnx\.local\ssh_config ubic-qnx "mkdir -p /tmp/p3-manual"
scp -F D:\Development\Projects\ubic-qnx\.local\ssh_config build/common-v1/ipc_security_broker build/common-v1/test_client build/common-v1/security_client ubic-qnx:/tmp/p3-manual/
```

Deploy the suite-specific telemetry_test_client, event_test_client or recovery_test_client when using its test_client mode. All automatic runners deploy their own required binaries and collect raw logs. Never commit SSH keys, SDK files, target binaries, VM images or local configuration. A default-cipher SSH failure is not evidence that QNX IPC failed.

## Manual broker lifecycle on QNX

In the guest shell, the following **local test-only fixture** matches the acceptance client:

```sh
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_ACTUATOR=0x735432
export FLOOD_TOKEN_TELEMETRY=0x735433 FLOOD_TOKEN_HARNESS=0x735439
chmod 700 /tmp/p3-manual/*
/tmp/p3-manual/ipc_security_broker --mode=resolution --duration=60 --seed=42 --scenario=normal --log=/tmp/p3-manual-log &
broker_pid=$!
ls -l /dev/name/local/flood_broker
/tmp/p3-manual/test_client security
kill -TERM "$broker_pid"
wait "$broker_pid"
```

The broker defaults to resolution and a bounded 60-second run. It supports the shared mode/duration/seed/scenario/log CLI. Diagnostic delayed handshakes additionally require the explicitly opt-in `--test-handshake`; this is not the sensor data path. Do not terminate unrelated processes. Normal shutdown joins workers/delivery, calls name_detach, flushes logs and removes registration.

Each suite expects its documented initial sequence/state. Run automatic make targets for fresh bounded broker instances; do not chain all suites into one already-used broker and misinterpret intentional replay/empty-state expectations. `test_client` modes: security, concurrent, telemetry, subscription, subscriber-hold, timeout, reconnect, pending. Recovery requires a handshake-enabled broker; reconnect/pending need the host orchestration from make test-recovery. The host runner deliberately kills only its owned subscriber in disconnect tests.

## Contracts, evidence and next integration

Use P3_TELEMETRY_INTERFACE.md and P3_EVENT_INTERFACE.md for the 176-byte snapshot and 64-byte registered subscription. Existing header 32/sensor 32/sensor message 64/ACK 8 are unchanged. All 8 rejection codes and their order are in P3_HANDOFF.md. CRC/token/replay/timestamp decisions and actual owner dependencies are in INTEGRATION_CONTRACTS.md.

Raw evidence is under build/p3-verification/phase1..phase8, with history/ archives for repeated runs. Phase6/initial-verified-run preserves the first 600-sample run, including .kev and traceprinter text; phase8 records current P1/P2/P3 source revisions, ownership blobs, QNX scenarios and corrected watchdog metrics. docs/evidence holds compact summaries and hashes. P3_TIMING_VERIFICATION.md gives min/mean/P95/P99/max and measurement boundaries. `make clean` removes only build/common-v1, not verification evidence.

When approved production dependencies are available, run make all, deploy the real binaries, and start **ipc_security_broker → sensor_node → telemetry_genai_client**. Start P4's existing host dashboard when provided. Full L3 has not been verified while those dependencies are missing.
