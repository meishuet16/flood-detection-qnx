#!/bin/sh
# "Internal Logs" pane for the 3-terminal demo layout.
# Follows sensor_node.stdout.log of the newest demo.sh run and switches
# automatically when the next run starts. Ctrl+C to stop.
#   sh /tmp/flood-demo/follow_logs.sh
ROOT=/tmp/flood-demo/logs
CUR=$(ls -dt "$ROOT"/*_r1 2>/dev/null | head -1)
TP=
echo "waiting for the next demo.sh run ..."
trap '[ -n "$TP" ] && kill $TP 2>/dev/null; exit 0' INT TERM
while :; do
    N=$(ls -dt "$ROOT"/*_r1 2>/dev/null | head -1)
    if [ -n "$N" ] && [ "$N" != "$CUR" ] && [ -f "$N/sensor_node.stdout.log" ]; then
        [ -n "$TP" ] && kill $TP 2>/dev/null
        CUR=$N
        echo; echo "===== $(basename "$N") ====="
        tail -f "$N/sensor_node.stdout.log" | grep -v -e 'role=logger' -e 'ACTUATOR_EXEC_HIST' &
        TP=$!
    fi
    sleep 1
done
