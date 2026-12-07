# Available-member integration results

Latest fetched member inventory: origin/p1-sensor 8aa7999; origin/p2-actuator c37cbfc; no P4 branch. P2's archived sensor_node tree includes real P1 files byte-identical to the current repository and the missing real P2 production files. The entire tree was compiled with current common sources using QNX 8 x86_64 C11, _QNX_SOURCE, Wall/Wextra/Werror and the explicit local fixture sensor token. No member production source or branch was edited or merged.

|Check|Actual initial observation|Status/scope|
|---|---|---|
|Resolution normal,3s|30 sent/30 accepted,0 rejected,0 timeout|PASS P1/P2/P3 native path|
|Resolution flash,3s|30 sensor ACKs; P3-owned registered subscriber received 2603 mm; local CRITICAL seq12|PASS native hint/escalation compatibility; subscriber is not P4|
|Baseline normal,3s|30 sent;15 accepted;15 P1 out-of-order attempts;15 P1 replay replies;15 actual broker E_REPLAY rows|PASS short CP-B compatibility observation|
|Resolution normal comparison|0 out-of-order attempts,0 broker E_REPLAY|PASS short comparison, not final L4 statistical experiment|
|Actual P1 after broker restart|60 samples;51 sends;50 ACKs;0 application rejects/timeouts;1 disconnect; broker generations accepted11+39|PASS real P1 reconnect;28 existing ring overwrites also reported, not lossless service|
|Local safety without broker|Earlier unchanged P1/P2 flash showed CRITICAL and local actuation with no broker service|PASS local authority observation, not an actuator timing guarantee|
|Full make all / three-process dashboard|Explicit build failure: missing P2 files in main and telemetry/telemetry.c,bridge.c,harness.c; no host/dashboard.py|BLOCKED; owners P2/integration and P4|

The first integration attempt exposed a P3 evidence collector filename error (sensor_node.csv versus P1's actual sensor.csv). The collector was corrected; no P1 behavior changed. Its failed output is retained in phase7/history. The subsequent functional run passed. Initial complete output and CSVs are under build/p3-verification/phase7/: resolution-normal-integration.txt, resolution-flash-integration.txt, baseline-normal-integration.txt, corresponding *-broker.csv/*-sensor.csv, production-p1-reconnect.txt, latest-member-build.txt and full-make-all.txt. The compact initial summary is tracked under docs/evidence/P3-initial-member-integration.json. Later regressions retain history.

Use make test-integration from the initialized SDP host shell. It fetches member refs, archives rather than checking out/merging P2, checks P1 identity, compiles the real source set and runs bounded tests. It deliberately records full L3 BLOCKED when production dependencies are absent. An availability change fails the inventory assertion for review rather than silently declaring integration. It does not implement P4, edit P2 or start a fabricated dashboard.

Sender-restart sequence epochs, actual production token values and P4 ABI adoption remain member handoffs in INTEGRATION_CONTRACTS.md. Broker process restart intentionally resets its nonpersistent ledger; reconnect alone never resets it. P1's existing 100 ms timeout/approximately 1 s retry code was inspected and left unchanged. Earlier stall_sampler recovery also reported505130803ns actuator latency and one deadline miss; preserve that separate limitation.
