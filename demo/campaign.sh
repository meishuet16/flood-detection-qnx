#!/bin/sh
# Formal L4 campaign: CP-A 3 modes x 3, CP-B 2 modes x 3 (60 s + 10 s warm-up),
# then every fault scenario once (30 s). host_down is run separately.
set -a; . /tmp/p3-demo-tokens.local.env; set +a
export APP_DIR=/tmp/flood-demo/build/common-v1 RUN_ROOT=/tmp/flood-demo/formal
export HOST_IP=192.168.56.1 HOST_PORT=5005 SEED=42
export VM_CPUS=1 VM_RAM_MB=1024 VM_NETWORK=host-only QNX_VERSION=8.0.0
export TOKEN_SOURCE=local-private-demo-not-group-approved GIT_COMMIT=f189a79 SOURCE_STATE=clean
R=/tmp/flood-demo/scripts/run_experiment.sh
mkdir -p "$RUN_ROOT"
echo "CAMPAIGN_START $(date)"
export DURATION=60 WARMUP=10
for rep in 1 2 3; do
    for m in baseline pi_only resolution; do sh $R $m cpa_controlled $rep | tail -1; done
    for m in baseline resolution; do sh $R $m flood_rise $rep | tail -1; done
done
export DURATION=30 WARMUP=5
for s in cpu_hog; do sh $R baseline $s 1 | tail -1; done
for s in cpu_hog bad_msg burst kill_broker kill_telemetry stall_sampler; do
    sh $R resolution $s 1 | tail -1
done
echo "CAMPAIGN_DONE $(date)"
