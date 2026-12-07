#!/bin/sh
set -eu
SCRIPT_DIR=$(CDPATH= cd "$(dirname "$0")" && pwd)
. "$SCRIPT_DIR/env.sh"
SCENARIO=${1:-cpa_controlled}
COUNT=${2:-$REPLICATES}
replicate=1
while [ "$replicate" -le "$COUNT" ]; do
    "$SCRIPT_DIR/run_experiment.sh" resolution "$SCENARIO" "$replicate"
    replicate=$((replicate + 1))
done
