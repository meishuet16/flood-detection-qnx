#!/bin/sh
set -eu
SCRIPT_DIR=$(CDPATH= cd "$(dirname "$0")" && pwd)
. "$SCRIPT_DIR/env.sh"

MODE=${MODE:-resolution}
SCENARIO=${1:-all}
REPLICATES=${2:-1}
case "$MODE" in baseline|pi_only|resolution) ;; *) echo "invalid MODE=$MODE" >&2; exit 2 ;; esac

run_scenario() {
    scenario=$1
    replicate=1
    while [ "$replicate" -le "$REPLICATES" ]; do
        "$SCRIPT_DIR/run_experiment.sh" "$MODE" "$scenario" "$replicate"
        replicate=$((replicate + 1))
    done
}

if [ "$SCENARIO" = all ]; then
    for scenario in cpu_hog bad_msg burst kill_broker kill_telemetry stall_sampler host_down; do
        run_scenario "$scenario"
    done
else
    case "$SCENARIO" in
        cpu_hog|bad_msg|burst|kill_broker|kill_telemetry|stall_sampler|host_down) ;;
        *) echo "unknown fault scenario: $SCENARIO" >&2; exit 2 ;;
    esac
    run_scenario "$SCENARIO"
fi
