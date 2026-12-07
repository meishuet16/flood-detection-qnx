#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd "$(dirname "$0")" && pwd)
PROJECT_ROOT=$(CDPATH= cd "$SCRIPT_DIR/../.." && pwd)
QCC=${QCC:-qcc}
DURATION=${1:-60}
HOST_IP=${HOST_IP:-192.168.56.1}
HOST_PORT=${HOST_PORT:-5005}
TEST_DIR=${P4_TEST_DIR:-"/tmp/p4_l1_$$"}

for token_name in FLOOD_TOKEN_SENSOR FLOOD_TOKEN_ACTUATOR \
                  FLOOD_TOKEN_TELEMETRY FLOOD_TOKEN_HARNESS; do
    eval "token_value=\${$token_name:-}"
    if [ -z "$token_value" ] || [ "$token_value" = 0 ]; then
        echo "$token_name must be set to the group's approved nonzero test token" >&2
        exit 2
    fi
done
case "$DURATION" in *[!0-9]*|'') echo "duration must be an integer" >&2; exit 2 ;; esac
[ "$DURATION" -gt 0 ] || { echo "duration must be positive" >&2; exit 2; }

mkdir -p "$TEST_DIR"
cd "$PROJECT_ROOT"
CFLAGS="-Vgcc_ntox86_64 -std=c11 -D_QNX_SOURCE -Wall -Wextra -Werror -Icommon -Itelemetry"
TOKEN_DEFS="-DFLOOD_TOKEN_SENSOR=$FLOOD_TOKEN_SENSOR -DFLOOD_TOKEN_ACTUATOR=$FLOOD_TOKEN_ACTUATOR -DFLOOD_TOKEN_TELEMETRY=$FLOOD_TOKEN_TELEMETRY -DFLOOD_TOKEN_HARNESS=$FLOOD_TOKEN_HARNESS"

# Intentional word splitting: CFLAGS and TOKEN_DEFS each contain compiler flags.
# shellcheck disable=SC2086
$QCC $CFLAGS $TOKEN_DEFS telemetry/telemetry.c telemetry/bridge.c \
    telemetry/harness.c common/crc32.c common/rt_util.c common/tlog.c \
    -lsocket -o "$TEST_DIR/telemetry_genai_client"
# shellcheck disable=SC2086
$QCC $CFLAGS $TOKEN_DEFS telemetry/tests/fake_snapshot_broker.c \
    common/crc32.c common/rt_util.c -o "$TEST_DIR/fake_snapshot_broker"

client_pid=
broker_pid=
cleanup() {
    [ -z "$client_pid" ] || kill -TERM "$client_pid" 2>/dev/null || true
    [ -z "$broker_pid" ] || kill -TERM "$broker_pid" 2>/dev/null || true
}
trap cleanup EXIT HUP INT TERM

# Start P4 first to exercise P4-01's one-second retry, then supply fake snapshots.
"$TEST_DIR/telemetry_genai_client" --mode=resolution \
    "--duration=$DURATION" --seed=42 --scenario=normal \
    "--host=$HOST_IP" "--port=$HOST_PORT" --log="$TEST_DIR/client_logs" \
    > "$TEST_DIR/telemetry.stdout.log" 2>&1 &
client_pid=$!
sleep 2
"$TEST_DIR/fake_snapshot_broker" > "$TEST_DIR/fake_broker.stdout.log" 2>&1 &
broker_pid=$!

client_status=0
wait "$client_pid" || client_status=$?
client_pid=
cleanup
broker_pid=
grep -q 'ANOMALY_SNAPSHOT' "$TEST_DIR/client_logs/telemetry.csv" || {
    echo "P4 did not retrieve a telemetry snapshot after the fake anomaly" >&2
    exit 1
}
printf 'P4_L1_COMPLETE client_status=%s logs=%s\n' "$client_status" "$TEST_DIR"
[ "$client_status" -eq 0 ]
