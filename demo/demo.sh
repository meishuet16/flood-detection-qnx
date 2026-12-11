#!/bin/sh
# Video-friendly wrapper around the production runner (not part of the repo).
# usage on QNX:  sh /tmp/flood-demo/demo.sh <mode> <scenario> [measured_seconds]
#   mode     = baseline | pi_only | resolution
#   scenario = flash | flood_rise | cpa_controlled | normal |
#              bad_msg | burst | cpu_hog | kill_broker | kill_telemetry | stall_sampler | host_down
MODE=${1:?usage: demo.sh mode scenario [seconds]}
SCEN=${2:?usage: demo.sh mode scenario [seconds]}

set -a; . /tmp/p3-demo-tokens.local.env; set +a
export APP_DIR=/tmp/flood-demo/build/common-v1 RUN_ROOT=/tmp/flood-demo/logs
export HOST_IP=${HOST_IP:-192.168.56.1} HOST_PORT=5005
export DURATION=${3:-10} WARMUP=${WARMUP:-2}
export VM_CPUS=1 VM_RAM_MB=${VM_RAM_MB:-1024} VM_NETWORK=host-only QNX_VERSION=8.0.0
export TOKEN_SOURCE=local-demo GIT_COMMIT=${GIT_COMMIT:-f189a79}

echo "=================================================================="
echo " RUN  mode=$MODE  scenario=$SCEN  measured=${DURATION}s (+${WARMUP}s warm-up)"
echo " order: ipc_security_broker -> sensor_node -> telemetry_genai_client"
echo "=================================================================="
sh /tmp/flood-demo/scripts/run_experiment.sh "$MODE" "$SCEN" 1 | tail -1
D=$(ls -dt "$RUN_ROOT"/*_"$MODE"_"$SCEN"_r1 | head -1)

echo; echo "---------------- sensor_node (P1 + P2) ----------------"
grep -v -e 'role=logger' -e 'ACTUATOR_EXEC_HIST' "$D/sensor_node.stdout.log"
echo; echo "---------------- telemetry_genai_client (P4) ----------"
grep -v -e 'role=tlog-writer' "$D/telemetry.stdout.log"
echo; echo "---------------- broker (P3) ---------------------------"
tail -6 "$D/broker_gen1/stdout.log"
[ -d "$D/broker_gen2" ] && { echo "(restarted broker gen2)"; tail -4 "$D/broker_gen2/stdout.log"; }
echo; echo "trace: $D/traces/system.kev"
echo "logs : $D"
