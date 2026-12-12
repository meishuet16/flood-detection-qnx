# Evidence index

Source: eae873759a20a81e16e6b428674c14fb59cd70ba
Formal raw directories: 22
Genuine trace files: 13

## Formal trace coverage
- 20261211_033500_baseline_cpa_controlled_r1: 0 traces
- 20261211_033626_pi_only_cpa_controlled_r1: 0 traces
- 20261211_033751_resolution_cpa_controlled_r1: 0 traces
- 20261211_033916_baseline_flood_rise_r1: 0 traces
- 20261211_034041_resolution_flood_rise_r1: 0 traces
- 20261211_034206_baseline_cpa_controlled_r2: 0 traces
- 20261211_034331_pi_only_cpa_controlled_r2: 0 traces
- 20261211_034456_resolution_cpa_controlled_r2: 0 traces
- 20261211_034622_baseline_flood_rise_r2: 0 traces
- 20261211_034747_resolution_flood_rise_r2: 0 traces
- 20261211_034912_baseline_cpa_controlled_r3: 0 traces
- 20261211_035037_pi_only_cpa_controlled_r3: 0 traces
- 20261211_035202_resolution_cpa_controlled_r3: 0 traces
- 20261211_035327_baseline_flood_rise_r3: 0 traces
- 20261211_035452_resolution_flood_rise_r3: 0 traces
- 20261211_035618_baseline_cpu_hog_r1: 0 traces
- 20261211_035708_resolution_cpu_hog_r1: 0 traces
- 20261211_035758_resolution_bad_msg_r1: 0 traces
- 20261211_035848_resolution_burst_r1: 0 traces
- 20261211_035938_resolution_kill_broker_r1: 0 traces
- 20261211_040051_resolution_kill_telemetry_r1: 0 traces
- 20261211_040141_resolution_stall_sampler_r1: 0 traces

## Other evidence
supplementary-timing/: four 12 December timing runs, raw CSVs, genuine traces, host-down/recovery logs and measurement instrumentation.patch (revision 6ad4358). analysis/: pooled statistics. recovered-historical/: historical P3 600-request evidence and recovered genuine traces. Screenshots and profiler material are retained separately.

## Trace inventory
- evidence/recovered-historical/p3-application.kev
- evidence/supplementary-timing/supp_normal_r1/traces/system.kev
- evidence/supplementary-timing/supp_flood_rise_r3/traces/system.kev
- evidence/supplementary-timing/supp_flood_rise_r2/traces/system.kev
- evidence/supplementary-timing/supp_flood_rise_r1/traces/system.kev
- evidence/recovered-historical/p3-final-l3-20261208-02b457d/logs/20261206_003420_resolution_flash_r1/traces/system.kev
- evidence/recovered-historical/p3-final-l3-20261208-02b457d/logs/20261206_003327_resolution_bad_msg_r1/traces/system.kev
- evidence/recovered-historical/p3-final-l3-20261208-02b457d/logs/20261206_002619_resolution_normal_r1/traces/system.kev
- evidence/recovered-historical/p3-final-l3-20261208-02b457d/cpa-controlled-comparison/20261206_014043_resolution_cpa_controlled_r1/traces/system.kev
- evidence/recovered-historical/p3-final-l3-20261208-02b457d/cpa-controlled-comparison/20261206_013842_baseline_cpa_controlled_r1/traces/system.kev
- evidence/recovered-historical/flood-video/logs/20261211_062906_baseline_cpa_controlled_r2/traces/system.kev
- evidence/recovered-historical/flood-video/logs/20261211_062342_baseline_cpa_controlled_r1/traces/system.kev
- evidence/recovered-historical/flood-video/logs/20261211_055659_resolution_normal_r1/traces/system.kev

## Formal trace recovery (current)
The supplied formal_L4_traces_20261211.zip restores all 22 original formal traces at demo/results/formal_raw/<run_id>/traces/system.kev. All 22 run IDs match existing evidence. Three additional CP-A wide traces and original archive summaries are retained under formal-L4-recovered-archive/. Existing logs and metadata were not overwritten. Archive CRC and SHA-256 extraction checks passed; trace contents were not re-executed or independently re-analysed. See FORMAL_TRACE_RECOVERY.json. Earlier zero-trace counts above describe the pre-recovery inventory.
