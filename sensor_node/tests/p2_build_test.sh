#!/bin/sh
# Build P2's QNX test programs (run from the repo root, QNX env sourced).
# COMMON points at P3's common/ (or a local copy until it lands on main).
set -e
COMMON=${COMMON:-common}
OUT=${OUT:-sensor_node/tests/.build}
CFLAGS="-Vgcc_ntox86_64 -std=c11 -D_QNX_SOURCE -Wall -Wextra -I sensor_node -I $COMMON"
mkdir -p "$OUT"

qcc $CFLAGS sensor_node/tests/test_watchdog_qnx.c sensor_node/watchdog.c \
    sensor_node/shared_state.c sensor_node/p1_log.c sensor_node/p1_runtime.c \
    -o "$OUT/test_watchdog_qnx"

echo "built: $OUT/test_watchdog_qnx"
