# Final submission verification

- Source implementation: unchanged from main; no production source, Makefile, executable test or experiment script altered by this cleanup.
- Formal campaign: 22 directories and 22 original system.kev files retained.
- Supplementary timing: four runs, measurement patch, pooled statistics and host-down/recovery logs retained.
- Total tracked kernel traces: 38; all three additional wide CP-A traces retained.
- Build and normal smoke: previously recorded exit 0 on QNX SDP 8.0. Broker accepted 57 requests with zero rejections or terminal failures; telemetry sent five UDP packets with zero send failures. Dashboard reception was not tested in that smoke. No new experiments rerun for cleanup.
- Historical raw metadata and experimental results remain unchanged.
- Main and development history remain unchanged; this cleanup is confined to submission.

## Cleanup
The 156 archive copies match canonical formal_raw files after CRLF/LF normalization; SHA-256 values and canonical paths are recorded in evidence/CLEANUP_MANIFEST.json. PDF audits, Google Docs readbacks, packaging helpers and profiler installation-error screenshots were removed. Historical records were deduplicated only on identical byte hashes; unique development tests remain when their necessity cannot safely be excluded.

## Recovered final P3 acceptance
The final historical timing-summary.json, 600 CLIENT_TIMING records, longrun-broker.csv and p3-05-reserved-ipc-security-regression.txt are included under evidence/recovered-historical/p3-final-acceptance/. The client mean and maximum match the summary. The differently scoped initial summary remains separately labelled. No requested named P3 evidence remains unavailable. Full independent trace decoding and experiment reruns are not claimed.

See evidence/INDEX.md for retained evidence and evidence/CLEANUP_MANIFEST.json for exact removals. Packaging checks are recorded in evidence/SUBMISSION_CHECKS.json.
