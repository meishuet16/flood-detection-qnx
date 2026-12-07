# P3 handoff: verified baseline and remaining work

Status: PARTIAL. This is not completed Phase 7 acceptance. Published main contains Phase 1 and Phase 2 (331124f). Local p3-broker also contains structural validation milestone 3.1 (8b08886). Later security, telemetry and subscription implementation depends on pending group protocol decisions.

## Build and deployment

Use the existing QNX SDP 8.0 installation and floodqnx target described in SETUP.md: x86_64, one vCPU, 1024 MiB RAM, Host-only network. Initialize the SDK with `call C:\Users\SCSM11\qnx800\qnxsdp-env.bat` in cmd.

- `make test`: common/P1 independent tests, deployed and executed on QNX.
- `make test-broker`: Phase 2 diagnostic IPC, priority, concurrency and cleanup tests.
- `make security-structure`: build structural validation tests; actual QNX execution output is retained in phase3/structure.txt.
- `make all`: remains blocked by missing production integration dependencies.

Existing SSH authentication is reused. Tested options are `ssh -o BatchMode=yes -c aes256-ctr -m hmac-sha2-256` and `scp -o BatchMode=yes -c aes256-ctr -o MACs=hmac-sha2-256`. Target is root@192.168.56.101. Check command exit codes and use chmod 700 after transfer. Do not disable host-key checks.

Current diagnostic startup: `/tmp/p3-phase2/ipc_security_broker --duration=5 --test-handshake --log=/tmp/p3-phase2-demo`. Omit --test-handshake to disable diagnostic requests. Stop by bounded duration or SIGTERM to the exact owned PID. This binary is not yet a completed security gateway.

## Contracts

Frozen header, record, sensor message and ordinary reply sizes are 32/32/64/8 bytes. Preserve field order and original sample sequence/timestamp. CRC32/ISO-HDLC covers header bytes [0,28) and the exact payload, excluding crc. Initialize outgoing objects, including pad. The real P1 adapter matched this implementation on QNX. CRC detects accidental corruption; a static demonstration token is not cryptographic authentication.

Production builds require explicit FLOOD_TOKEN_* configuration; no approved default is shipped. See P3_TOKEN_CONFIGURATION.md. Snapshot and subscription structures are still proposals, not production interfaces. Their drafts are under build/p3-verification/phase4 and phase5. Group confirmation is also required for P3_PHASE3_DECISIONS.md.

The eight frozen error codes are E_VERSION=-1, E_LEN=-2, E_CRC=-3, E_TOKEN=-4, E_REPLAY=-5, E_STALE=-6, E_RANGE=-7, E_POLICY=-8. Only structural stages 1-4 have been newly implemented and tested independently; production broker security routing remains incomplete.

## Member compatibility

P1 ABI, CRC, immutable sample fields, 100-ms send timeout and approximately one-second reconnect were inspected. P1 currently sends the water-level anomaly pulse before the corresponding record. Future authorization must account for that order without treating a raw pulse as authenticated data. Logger/runtime compatibility mapping is documented in P3_COMMON_V1_HANDOFF.md. No P1 source was changed.

The exact origin/p2-actuator c37cbfc source tree was extracted using git archive into ignored build/p3-verification/phase7/p2-source-review. It was not merged or modified. Real P1/P2 production sources compiled against current common headers with an explicitly test-only configuration. A 3-second QNX flash run, resolution, seed 42 and broker absent, produced local CRITICAL at seq 12 / level 2603 mm and exited normally. One observed actuator latency was 25086 ns; this single short run does not establish a 20-ms deadline guarantee or complete fault acceptance.

P4 sources and branch were unavailable in the fetched inventory. Full L3 cannot run. Do not substitute diagnostic clients for production telemetry. P1 out-of-order attempts are distinct from production broker E_REPLAY counts; the latter remain unmeasured.

## Evidence and limitations

See P3_TRACEABILITY.md for requirement statuses and commits. Raw evidence is under build/p3-verification/phase1, phase2, phase3, phase5 and phase7. These ignored files must accompany any final evidence package. No 60-second production security-broker run, telemetry burst, broker CPU/response/lock timing percentiles, application .kev or Momentics screenshot has been produced.

## Interim 90-second demonstration

1. 0-15 s: explain three QNX processes and local safety ownership.
2. 15-40 s: show actual service registration, two server workers, priority 15/10 observations and concurrent diagnostic output.
3. 40-60 s: show E_LEN/E_VERSION/E_CRC structural tests and receive truncation precedence.
4. 60-75 s: show the isolated registered-event API probe, explicitly labelled as research rather than production subscription acceptance.
5. 75-90 s: explain documentation-supported RTOS trade-offs and remaining integration decisions.

The requested final demonstration of sensor acceptance, all eight rejects, replay rejection and production subscription cleanup is blocked until those features are implemented and tested. Do not present the interim procedure as final acceptance.

## AI disclosure

Codex assisted implementation, tests, QNX execution and documentation. Preserve accurate academic AI disclosure separately from Git authorship. P1/P2 source contributions remain attributed to their owners.
