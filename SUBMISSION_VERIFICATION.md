# Cleanup and verification

Original repository files and Git history are unchanged. Source exported from latest fetched origin/main. Production sources and executable tests retained. No historical experiment was rerun or fabricated.

Updated: README, SETUP, token guide, consolidated IPC guide, formal summaries, evidence index. Excluded presentation and development handoffs.

{
  "source_sha": "eae873759a20a81e16e6b428674c14fb59cd70ba",
  "excluded": [
    "presentation",
    ".github",
    "sensor_node/tests/P1_HANDOFF.md",
    "sensor_node/tests/P1_TRACEABILITY.md",
    "sensor_node/tests/P2_HANDOFF.md",
    "sensor_node/tests/P2_TIMING_ANALYSIS.md",
    "docs/P3_CONFIGURATION_CHECKLIST.md",
    "docs/P4_HANDOFF.md",
    "docs/P3_TELEMETRY_INTERFACE.md",
    "docs/P3_EVENT_INTERFACE.md"
  ],
  "formal_runs": 22,
  "trace_count": 13,
  "formal_missing_traces": [
    "20261211_033500_baseline_cpa_controlled_r1",
    "20261211_033626_pi_only_cpa_controlled_r1",
    "20261211_033751_resolution_cpa_controlled_r1",
    "20261211_033916_baseline_flood_rise_r1",
    "20261211_034041_resolution_flood_rise_r1",
    "20261211_034206_baseline_cpa_controlled_r2",
    "20261211_034331_pi_only_cpa_controlled_r2",
    "20261211_034456_resolution_cpa_controlled_r2",
    "20261211_034622_baseline_flood_rise_r2",
    "20261211_034747_resolution_flood_rise_r2",
    "20261211_034912_baseline_cpa_controlled_r3",
    "20261211_035037_pi_only_cpa_controlled_r3",
    "20261211_035202_resolution_cpa_controlled_r3",
    "20261211_035327_baseline_flood_rise_r3",
    "20261211_035452_resolution_flood_rise_r3",
    "20261211_035618_baseline_cpu_hog_r1",
    "20261211_035708_resolution_cpu_hog_r1",
    "20261211_035758_resolution_bad_msg_r1",
    "20261211_035848_resolution_burst_r1",
    "20261211_035938_resolution_kill_broker_r1",
    "20261211_040051_resolution_kill_telemetry_r1",
    "20261211_040141_resolution_stall_sampler_r1"
  ],
  "missing_makefile_sources": []
}

Any listed missing original formal trace remains a submission limitation. Supplementary traces are not substitutes. Build/smoke results are recorded separately when executed.

## Actual submission verification
QNX SDP 8.0 clean make all: exit 0. Independent normal smoke: sensor_node (5 s), telemetry (5 s), broker (10 s), all exit 0 on QNX 8.0 x86_64. Broker: 57 accepted requests, zero rejected, zero terminal failures; latest sensor sequence 50. Telemetry: five UDP sends, zero send failures, zero queue drops. Dashboard reception was not verified by this smoke. Raw logs: evidence/submission-smoke/. New smoke results are separate from historical experiments.

All Makefile C/header references exist. Current README/docs links checked: zero broken. Exact private demonstration-token values scanned across text files: zero matches. SDK, binaries, private configurations and presentation excluded. The original repository working tree remains clean at 66806b4; only remote fetch references were refreshed. Formal traces remain missing for all 22 original formal runs; existing supplementary/historical traces are retained without relabelling.

## Dedicated submission branch
This branch contains the submission staging contents. Main retains the full development repository and presentation. Production source is based on eae8737; subsequent main publication changed documentation/evidence only. Required missing formal traces remain explicitly listed.


## Formal trace recovery update
All 22 missing formal system.kev files have now been recovered from the user-supplied original archive and placed in matching run directories. The earlier missing-trace list is superseded by evidence/FORMAL_TRACE_RECOVERY.json. Three CP-A wide traces and archive-side summaries are also retained. No experiments were rerun and no production code changed.
