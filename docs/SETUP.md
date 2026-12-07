# Local QNX development setup

Use the existing QNX SDP 8.0 x86_64 installation and floodqnx VirtualBox target. Keep one vCPU and 1024 MiB RAM. Do not recreate a working image. The verified host-only addresses on this laptop are Windows 192.168.56.1 and QNX 192.168.56.101; teammates must verify their own addresses.

On this Windows laptop, open cmd in the repository:

```bat
call C:\Users\SCSM11\qnx800\qnxsdp-env.bat
make common-tests
make test
```

common-tests only cross-compiles. test also deploys and executes every independent test on QNX through the existing SSH key, then validates the copied CSV. Python 3 is required on Windows. QNX_TEST_TARGET may override root@192.168.56.101. Host-key verification remains enabled. Current runners use P2's aes256-ctr/hmac-sha2-256 options, verified on this laptop during the P2 supplement checks. Earlier evidence may record aes128-ctr; it was not rewritten. No keys or credentials are generated or copied.

Binaries go to build/common-v1; evidence goes to build/p3-verification/phase1. Both are ignored. clean removes only build/common-v1, retaining evidence. make test fails on any compile, transfer, runtime or CSV error. Runtime commands have a 60-second timeout. On a native QNX development environment with qcc/make, make test executes local test binaries directly.

make all is intentionally blocked until the named P2, broker and telemetry sources are present and all four FLOOD_TOKEN_* values are explicitly supplied. It never substitutes mock code. Production paths follow the requirements pack; the actual P1 adapter/logger/runtime sources are included. Telemetry links -lsocket. Mode targets baseline, pi_only and resolution build all modules, then run on QNX with the corresponding --mode. They are basic launch targets, not P4's controlled cpa_controlled experiment scripts. No production launch has been verified in Phase 1.

No new GUI screenshot was captured. Consult Phase 0 text evidence for VM settings and target version; no screenshot or integrated acceptance claim is implied.

## Current integration review

See P3_HANDOFF.md and P3_TRACEABILITY.md for incomplete production acceptance and pending protocol decisions. Diagnostic broker tests do not establish full security, telemetry or subscription acceptance. A read-only snapshot of origin/p2-actuator c37cbfc compiled with current common headers and completed a short broker-absent QNX flash run. Raw evidence is under build/p3-verification/phase7. Member branches and sources were not modified. Full make all and L3 remain blocked by missing production integration dependencies.

P2 supplement regression now runs 11 common/header tests, including all 28 section-3.3 constants and four header include combinations. Shared pulse definitions remain authoritative in flood_msg.h. Refer to P3_CONFIGURATION_CHECKLIST.md and INTEGRATION_CONTRACTS.md for CP-A trial/latency semantics and pending P1/P4 responsibilities.

## P2 supplement compatibility

The 28 section-3.3 constants and four shared-header include cases are covered by 11 independent common/header tests. See P3_CONFIGURATION_CHECKLIST.md and INTEGRATION_CONTRACTS.md for source dependencies, real QNX evidence, CP-A OUTPUT.value2 nanosecond latency, trial-number semantics and pending member responsibilities.

These compatibility changes are independent of unfinished Phase 3 security code. Production make all still fails explicitly while member modules or later broker modules are missing. The P1/P2 stall check recovered functionally but recorded one deadline miss; do not describe all timing acceptance as passed.
