#!/bin/sh
set -eu
cd /tmp/flood-report
scenario=${1:-normal}
rep=${2:-1}
run="supp_${scenario}_r${rep}"
mkdir -p "runs/$run/raw" "runs/$run/timing" "runs/$run/traces"
export SUPP_DIR="/tmp/flood-report/runs/$run/timing"
epoch=$(./supp_clock)
cat > "runs/$run/run_info.txt" <<EOF
run_id=$run
scenario=$scenario
mode=resolution
seed=42
epoch_ns=$epoch
warmup_seconds=10
measurement_seconds=60
source_revision=f99d2d0696ddbf4e90e086d4b3f9949e1e9f32ae
instrumentation=separate codex/report-timing worktree; preserved patch and sha256
vm=flood-report-recovery
vm_cpus=1
vm_ram_mb=1024
vm_network=host-only
vm_data_partition_mb=512
trace_scope=10 seconds beginning approximately epoch+10s
EOF
b=;s=;t=;tr=
cleanup() { for p in "$t" "$s" "$b" "$tr"; do if [ -n "$p" ]; then kill -TERM "$p" 2>/dev/null || true; fi; done; }
trap cleanup EXIT INT TERM
./ipc_security_broker --mode=resolution --duration=76 --seed=42 --scenario="$scenario" --log="/tmp/flood-report/runs/$run/raw" > "runs/$run/broker.stdout.log" 2>&1 & b=$!
i=0
while [ ! -e /dev/name/local/flood_broker ]; do sleep 1; i=$((i+1)); [ "$i" -lt 10 ] || exit 1; done
./sensor_node --mode=resolution --duration=72 --seed=42 --scenario="$scenario" --log="/tmp/flood-report/runs/$run/raw" < /dev/null > "runs/$run/sensor.stdout.log" 2>&1 & s=$!
on -p 10r ./telemetry_genai_client --mode=resolution --duration=71 --seed=42 --scenario=normal --host=192.168.56.1 --port=5005 --log="/tmp/flood-report/runs/$run/raw" > "runs/$run/telemetry.stdout.log" 2>&1 & t=$!
echo "RUN_READY $run epoch_ns=$epoch broker=$b sensor=$s telemetry_launcher=$t"
(sleep 10; tracelogger -n 0 -s 10 -f "runs/$run/traces/system.kev" > "runs/$run/traces/tracelogger.log" 2>&1) & tr=$!
sleep 12
pidin ar > "runs/$run/processes.txt"
pidin threads > "runs/$run/threads.txt"
set +e
wait "$t"; te=$?
wait "$s"; se=$?
wait "$b"; be=$?
wait "$tr"; tre=$?
set -e
echo "broker_exit=$be sensor_exit=$se telemetry_exit=$te trace_exit=$tre" | tee "runs/$run/exit_status.txt"
trap - EXIT INT TERM
[ "$be:$se:$te:$tre" = 0:0:0:0 ]
