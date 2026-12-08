#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd "$(dirname "$0")" && pwd)
. "$SCRIPT_DIR/env.sh"

MODE=${1:?usage: run_experiment.sh mode scenario replicate}
SCENARIO=${2:?usage: run_experiment.sh mode scenario replicate}
REPLICATE=${3:-1}
RUN_WARMUP=$WARMUP
if [ "$SCENARIO" = stall_sampler ]; then
    # P1 injects its one-second stall at logical elapsed time 2..3 seconds.
    # Keep the watchdog miss/output inside the measured interval.
    RUN_WARMUP=0
fi
RUN_SECONDS=$((DURATION + RUN_WARMUP))
BROKER_SECONDS=$((RUN_SECONDS + 15))
# RUN_START is emitted by telemetry after sensor_node has already started.
# Keep the sensor alive through the telemetry measurement endpoint, including
# the bounded ten-second telemetry-start wait below. The analyzer still limits
# all reported measurements to RUN_START + warm-up + measured duration.
TELEMETRY_LAUNCH_DELAY=1
TELEMETRY_START_TIMEOUT=10
SENSOR_SHUTDOWN_SLACK=$((TELEMETRY_LAUNCH_DELAY + TELEMETRY_START_TIMEOUT + 1))
SENSOR_SECONDS=$((RUN_SECONDS + SENSOR_SHUTDOWN_SLACK))
RUN_ID="$(date '+%Y%m%d_%H%M%S')_${MODE}_${SCENARIO}_r${REPLICATE}"
RUN_DIR="$P4_RUN_ROOT/$RUN_ID"
TRACE_DIR="$RUN_DIR/traces"

case "$MODE" in baseline|pi_only|resolution) ;; *) echo "invalid mode: $MODE" >&2; exit 2 ;; esac
case "$DURATION:$WARMUP" in *[!0-9:]*|:*) echo "DURATION and WARMUP must be integers" >&2; exit 2 ;; esac
[ "$DURATION" -gt 0 ] || { echo "DURATION must be positive" >&2; exit 2; }
[ -x "$P4_APP_DIR/ipc_security_broker" ] || { echo "missing QNX binary: $P4_APP_DIR/ipc_security_broker" >&2; exit 2; }
[ -x "$P4_APP_DIR/sensor_node" ] || { echo "missing QNX binary: $P4_APP_DIR/sensor_node" >&2; exit 2; }
[ -x "$P4_APP_DIR/telemetry_genai_client" ] || { echo "missing QNX binary: $P4_APP_DIR/telemetry_genai_client" >&2; exit 2; }
command -v on >/dev/null 2>&1 || { echo "missing QNX on utility" >&2; exit 2; }

mkdir -p "$RUN_DIR" "$TRACE_DIR" "$RUN_DIR/broker_gen1"
STARTED_AT=$(date '+%Y-%m-%dT%H:%M:%S%z')
cat > "$RUN_DIR/run_info.txt" <<EOF
run_id=$RUN_ID
started_at=$STARTED_AT
git_commit=$GIT_COMMIT
source_state=$SOURCE_STATE
mode=$MODE
scenario=$SCENARIO
replicate=$REPLICATE
seed=$SEED
warmup_s=$RUN_WARMUP
measured_duration_s=$DURATION
process_duration_s=$RUN_SECONDS
sensor_process_duration_s=$SENSOR_SECONDS
telemetry_process_duration_s=$RUN_SECONDS
broker_process_duration_s=$BROKER_SECONDS
telemetry_launch_delay_s=$TELEMETRY_LAUNCH_DELAY
sensor_shutdown_slack_s=$SENSOR_SHUTDOWN_SLACK
measurement_start=telemetry_RUN_START_plus_warmup
vm_cpus=$VM_CPUS
vm_ram_mb=$VM_RAM_MB
vm_network=$VM_NETWORK
qnx_version=$QNX_VERSION
token_source=$TOKEN_SOURCE
host_ip=$HOST_IP
host_port=$HOST_PORT
trace=traces/system.kev
EOF

broker_pid=
sensor_pid=
telemetry_pid=
telemetry_launcher_pid=
trace_pid=
stop_owned() {
    for owned_pid in "$telemetry_pid" "$telemetry_launcher_pid" \
                     "$sensor_pid" "$broker_pid" "$trace_pid"; do
        if [ -n "$owned_pid" ]; then kill -TERM "$owned_pid" 2>/dev/null || true; fi
    done
}
trap stop_owned EXIT INT TERM

start_broker() {
    generation=$1
    broker_dir="$RUN_DIR/broker_gen$generation"
    mkdir -p "$broker_dir"
    "$P4_APP_DIR/ipc_security_broker" \
        "--mode=$MODE" "--duration=$BROKER_SECONDS" "--seed=$SEED" \
        "--scenario=$SCENARIO" "--log=$broker_dir" \
        > "$broker_dir/stdout.log" 2>&1 &
    broker_pid=$!
}

start_broker 1
ready=0
for attempt in 1 2 3 4 5 6 7 8 9 10; do
    if [ -e /dev/name/local/flood_broker ]; then ready=1; break; fi
    sleep 1
done
if [ "$ready" -ne 1 ]; then
    echo "broker did not register at /dev/name/local/flood_broker" >&2
    exit 1
fi

# Tracing begins after the broker is ready and before the application processes.
if command -v tracelogger >/dev/null 2>&1; then
    tracelogger -n 0 -s 10 -f "$TRACE_DIR/system.kev" \
        > "$TRACE_DIR/tracelogger.log" 2>&1 &
    trace_pid=$!
else
    echo "tracelogger is unavailable; this run will not have a .kev trace" \
        | tee "$TRACE_DIR/tracelogger.log"
fi

SENSOR_SCENARIO=$SCENARIO
if [ "$SCENARIO" = kill_broker ] || [ "$SCENARIO" = kill_telemetry ] ||
   [ "$SCENARIO" = host_down ] || [ "$SCENARIO" = cpu_hog ] ||
   [ "$SCENARIO" = bad_msg ] || [ "$SCENARIO" = burst ]; then
    SENSOR_SCENARIO=normal
fi
"$P4_APP_DIR/sensor_node" \
    "--mode=$MODE" "--duration=$SENSOR_SECONDS" "--seed=$SEED" \
    "--scenario=$SENSOR_SCENARIO" "--log=$RUN_DIR" \
    > "$RUN_DIR/sensor_node.stdout.log" 2>&1 &
sensor_pid=$!
sleep "$TELEMETRY_LAUNCH_DELAY"
on -p 10r "$P4_APP_DIR/telemetry_genai_client" \
    "--mode=$MODE" "--duration=$RUN_SECONDS" "--seed=$SEED" \
    "--scenario=$SCENARIO" "--host=$HOST_IP" "--port=$HOST_PORT" \
    "--log=$RUN_DIR" \
    > "$RUN_DIR/telemetry.stdout.log" 2>&1 &
telemetry_launcher_pid=$!
telemetry_pid=
attempt=0
while [ "$attempt" -lt "$TELEMETRY_START_TIMEOUT" ]; do
    attempt=$((attempt + 1))
    telemetry_pid=$(sed -n 's/^TELEMETRY_START pid=\([0-9][0-9]*\).*/\1/p' \
                    "$RUN_DIR/telemetry.stdout.log" | sed -n '1p')
    [ -n "$telemetry_pid" ] && break
    sleep 1
done
if [ -z "$telemetry_pid" ]; then
    echo "telemetry client did not report its process id" >&2
    exit 1
fi

case "$SCENARIO" in
    kill_broker)
        sleep 10
        kill -TERM "$broker_pid"
        wait "$broker_pid" || true
        broker_pid=
        sleep 10
        BROKER_SECONDS=$((RUN_SECONDS + 15))
        start_broker 2
        ;;
    kill_telemetry)
        sleep 10
        kill -TERM "$telemetry_pid"
        wait "$telemetry_launcher_pid" || true
        telemetry_pid=
        telemetry_launcher_pid=
        ;;
    host_down)
        echo "Close the Windows dashboard now, then press Enter to continue this run."
        read answer
        ;;
esac

sensor_status=0
telemetry_status=0
broker_status=0
wait "$sensor_pid" || sensor_status=$?
sensor_pid=
if [ -n "$telemetry_launcher_pid" ]; then
    wait "$telemetry_launcher_pid" || telemetry_status=$?
    telemetry_pid=
    telemetry_launcher_pid=
fi
if [ -n "$broker_pid" ]; then
    wait "$broker_pid" || broker_status=$?
    broker_pid=
fi
if [ -n "$trace_pid" ]; then
    wait "$trace_pid" || true
    trace_pid=
fi

printf 'RUN_COMPLETE run_id=%s sensor_status=%s telemetry_status=%s broker_status=%s logs=%s\n' \
    "$RUN_ID" "$sensor_status" "$telemetry_status" "$broker_status" "$RUN_DIR"
[ "$sensor_status" -eq 0 ] && [ "$telemetry_status" -eq 0 ] && [ "$broker_status" -eq 0 ]
