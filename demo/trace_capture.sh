#!/bin/sh
# Wide-mode System Profiler trace for CP-A (records thread priorities, so the
# priority-inheritance boost is visible). usage: sh trace_capture.sh <mode>
MODE=${1:?usage: trace_capture.sh baseline|pi_only|resolution}
set -a; . /tmp/p3-demo-tokens.local.env; set +a
A=/tmp/flood-demo/build/common-v1
D=/tmp/flood-demo/wide_traces/$MODE
rm -rf "$D"; mkdir -p "$D"
"$A/ipc_security_broker" --mode=$MODE --duration=14 --log="$D" > "$D/broker.stdout.log" 2>&1 &
BP=$!
sleep 1
tracelogger -w -n 0 -s 6 -f "$D/cpa_${MODE}_wide.kev" > "$D/tracelogger.log" 2>&1 &
TP=$!
"$A/sensor_node" --mode=$MODE --duration=8 --seed=42 --scenario=cpa_controlled --log="$D" \
    > "$D/sensor_node.stdout.log" 2>&1
wait $TP
wait $BP
grep ACTUATOR_SUMMARY "$D/sensor_node.stdout.log"
ls -l "$D"/*.kev
