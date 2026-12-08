#!/bin/sh
# P4 experiment defaults. Override these in the shell before running scripts.

P4_SCRIPT_DIR=$(CDPATH= cd "$(dirname "$0")" && pwd)
P4_PROJECT_ROOT=$(CDPATH= cd "$P4_SCRIPT_DIR/.." && pwd)
P4_APP_DIR=${APP_DIR:-"$P4_PROJECT_ROOT/build/common-v1"}
P4_RUN_ROOT=${RUN_ROOT:-"$P4_PROJECT_ROOT/logs"}

# This is the single experiment-script definition of the Windows host address.
HOST_IP=${HOST_IP:-192.168.56.1}
HOST_PORT=${HOST_PORT:-5005}
SEED=${SEED:-42}
DURATION=${DURATION:-60}
WARMUP=${WARMUP:-10}
REPLICATES=${REPLICATES:-3}
VM_CPUS=${VM_CPUS:-unknown}
VM_RAM_MB=${VM_RAM_MB:-unknown}
VM_NETWORK=${VM_NETWORK:-unknown}
QNX_VERSION=${QNX_VERSION:-unknown}
TOKEN_SOURCE=${TOKEN_SOURCE:-unspecified}
GIT_COMMIT=${GIT_COMMIT:-$(git -C "$P4_PROJECT_ROOT" rev-parse HEAD 2>/dev/null || echo unknown)}
if [ -z "${SOURCE_STATE+x}" ]; then
    if command -v git >/dev/null 2>&1 &&
       git -C "$P4_PROJECT_ROOT" rev-parse --git-dir >/dev/null 2>&1; then
        if [ -n "$(git -C "$P4_PROJECT_ROOT" status --porcelain 2>/dev/null)" ]; then
            SOURCE_STATE=dirty
        else
            SOURCE_STATE=clean
        fi
    else
        SOURCE_STATE=unknown
    fi
fi

export HOST_IP HOST_PORT SEED DURATION WARMUP REPLICATES TOKEN_SOURCE
