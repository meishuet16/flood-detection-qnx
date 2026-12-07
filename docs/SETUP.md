# QNX P3 setup and verification

## Verified laptop and target

Windows host has QNX SDP 8.0 at `C:\Users\SCSM11\qnx800`, Python 3 and Git. The existing Oracle VirtualBox VM is `floodqnx`, running QNX 8.0 x86_64 with **1 vCPU and 1024 MiB RAM**, adapter1 Host-Only, adapter2 disabled. Rechecked using VBoxManage showvminfo; do not recreate or resize the working target. The host address is 192.168.56.1 and this guest is 192.168.56.101. qconn uses 8000; SSH uses the existing configured login. Other teammates should clone the same code but verify their own local guest address. Independent laptops display their own simulation when P4's dashboard becomes available.

The guest uses procnto-smp-instr, so kernel tracing is available. Host and guest dates need not match; do not relabel raw logs. No new GUI screenshots are claimed. Actual terminal evidence and traces are in build/p3-verification; Momentics was not found, so a System Profiler screenshot remains unavailable on this laptop.

## Build on Windows

Open **cmd** in this repository, then run:

```bat
call C:\Users\SCSM11\qnx800\qnxsdp-env.bat
qcc -V
make broker-basic broker-client p3-test-client
make test
make acceptance
make test-integration
```

Run the make commands separately; test includes all common/P3 functional suites, acceptance additionally executes the 60-second/600-request workload and real trace parsing, and test-integration checks the available actual member sources in an isolated archive. Typical acceptance takes a few minutes. Common-tests only compiles its 11 independent tests. Tests fail nonzero for compilation, transfer, unexpected status, timeout or evidence mismatch. The current verified workflow cross-compiles on Windows and runs binaries on QNX; Python on the guest is not required. Do not run target ELF binaries as Windows programs.

The compiler flags are `qcc -Vgcc_ntox86_64 -std=c11 -D_QNX_SOURCE -Wall -Wextra -Werror`. Production telemetry links `-lsocket`. Build output is build/common-v1. Broker alone does not require P2/P4 sources. Set `QNX_TEST_TARGET` in the host shell to override root@192.168.56.101. These runners assume the group's own local SIL VM; they do not test external systems.

`make all` deliberately lists the real required source paths and fails while member modules are missing. In the latest inventory, P2's safety files exist only on origin/p2-actuator, and P4 telemetry/bridge/harness/dashboard are absent. Do not add stubs to make it pass. Production builds also require all four explicitly chosen FLOOD_TOKEN_* values. The Makefile maps FLOOD_TOKEN_SENSOR to P1_SENSOR_TOKEN_VALUE. Actual production token selection remains a group handoff. The published test constants are local demonstration fixtures, not secrets or defaults.

## SSH and deployment

Existing key and host verification are retained. This laptop requires the verified AES-256/HMAC options:

```bat
ssh -o BatchMode=yes -c aes256-ctr -m hmac-sha2-256 root@192.168.56.101 "uname -a"
ssh -o BatchMode=yes -c aes256-ctr -m hmac-sha2-256 root@192.168.56.101 "mkdir -p /tmp/p3-manual"
scp -o BatchMode=yes -c aes256-ctr -o MACs=hmac-sha2-256 build/common-v1/ipc_security_broker build/common-v1/test_client build/common-v1/security_client root@192.168.56.101:/tmp/p3-manual/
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

Raw evidence is under build/p3-verification/phase1..phase7, with history/ archives for repeated runs. Phase6/initial-verified-run preserves the first 600-sample run, including .kev and traceprinter text; docs/evidence holds compact summaries and hashes. P3_TIMING_VERIFICATION.md gives min/mean/P95/P99/max and measurement boundaries. `make clean` removes only build/common-v1, not verification evidence.

When approved production dependencies are available, run make all, deploy the real binaries, and start **ipc_security_broker → sensor_node → telemetry_genai_client**. Start P4's existing host dashboard when provided. Full L3 has not been verified while those dependencies are missing.
