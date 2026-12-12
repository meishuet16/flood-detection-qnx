# Experimental evidence index

## Final inventory
- Formal run directories: 22 (15 concurrency and seven fault).
- Formal system.kev files: 22/22.
- Supplementary timing run directories: 4/4.
- Retained tracked .kev files: 38 (22 formal, three wide CP-A, 13 supplementary/historical).

## Canonical evidence
- demo/results/formal_raw/: original formal run CSVs, logs, run_info.txt and traces/system.kev.
- demo/results/analysis/: formal statistical summaries and plots.
- evidence/formal-L4-recovered-archive/: unique archive summaries and three wide CP-A traces. Duplicate runs removed after LF-normalized SHA-256 comparison.
- evidence/supplementary-timing/: four runs, raw timing CSVs, instrumentation.patch, host-down/recovery records.
- evidence/analysis/: pooled measured samples, supplementary summary CSV/JSON and analysis tool.
- evidence/recovered-historical/: final acceptance, 600-request P3 broker timing, unique event/recovery/integration tests; only hash-identical duplicates removed.
- evidence/screenshots/, evidence/profiler-traces/: genuine System Profiler captures and traces.
- evidence/submission-smoke/: separately recorded short build-era verification; not a formal experiment.

## Retained trace paths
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
- evidence/formal-L4-recovered-archive/wide_traces/baseline/cpa_baseline_wide.kev
- evidence/formal-L4-recovered-archive/wide_traces/pi_only/cpa_pi_only_wide.kev
- evidence/formal-L4-recovered-archive/wide_traces/resolution/cpa_resolution_wide.kev
- demo/results/formal_raw/20261211_040141_resolution_stall_sampler_r1/traces/system.kev
- demo/results/formal_raw/20261211_040051_resolution_kill_telemetry_r1/traces/system.kev
- demo/results/formal_raw/20261211_035938_resolution_kill_broker_r1/traces/system.kev
- demo/results/formal_raw/20261211_035848_resolution_burst_r1/traces/system.kev
- demo/results/formal_raw/20261211_035758_resolution_bad_msg_r1/traces/system.kev
- demo/results/formal_raw/20261211_035708_resolution_cpu_hog_r1/traces/system.kev
- demo/results/formal_raw/20261211_035618_baseline_cpu_hog_r1/traces/system.kev
- demo/results/formal_raw/20261211_035452_resolution_flood_rise_r3/traces/system.kev
- demo/results/formal_raw/20261211_035327_baseline_flood_rise_r3/traces/system.kev
- demo/results/formal_raw/20261211_035202_resolution_cpa_controlled_r3/traces/system.kev
- demo/results/formal_raw/20261211_035037_pi_only_cpa_controlled_r3/traces/system.kev
- demo/results/formal_raw/20261211_034912_baseline_cpa_controlled_r3/traces/system.kev
- demo/results/formal_raw/20261211_034747_resolution_flood_rise_r2/traces/system.kev
- demo/results/formal_raw/20261211_034622_baseline_flood_rise_r2/traces/system.kev
- demo/results/formal_raw/20261211_034456_resolution_cpa_controlled_r2/traces/system.kev
- demo/results/formal_raw/20261211_034331_pi_only_cpa_controlled_r2/traces/system.kev
- demo/results/formal_raw/20261211_034206_baseline_cpa_controlled_r2/traces/system.kev
- demo/results/formal_raw/20261211_034041_resolution_flood_rise_r1/traces/system.kev
- demo/results/formal_raw/20261211_033916_baseline_flood_rise_r1/traces/system.kev
- demo/results/formal_raw/20261211_033751_resolution_cpa_controlled_r1/traces/system.kev
- demo/results/formal_raw/20261211_033626_pi_only_cpa_controlled_r1/traces/system.kev
- demo/results/formal_raw/20261211_033500_baseline_cpa_controlled_r1/traces/system.kev

## Provenance and limits
Original experiment records and values remain unchanged. Formal trace recovery is complete. CLEANUP_MANIFEST.json records hashes and canonical paths for removed duplicates. The initial P3 summary is distinct from the final acceptance dataset. Final client-response raw measurements, timing-summary.json and reserved-message security regression are retained in recovered-historical/p3-final-acceptance/. All 600 client records match the final summary mean and maximum.
