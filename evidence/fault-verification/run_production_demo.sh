#!/bin/sh
set -eu
cd /tmp/flood-report-production
mkdir -p evidence
echo 'PRODUCTION DEMO: report_flash_20261212; seed=42; resolution; 25s; source 66806b4 (C source identical to f99d2d0)' > /dev/con1
./ipc_security_broker --mode=resolution --duration=31 --seed=42 --scenario=normal --log=/tmp/flood-report-production/evidence > evidence/broker.stdout.log 2>&1 & b=$!
sleep 1
ls -l /dev/name/local/flood_broker | tee /dev/con1 > evidence/registration.txt
./sensor_node --mode=resolution --duration=25 --seed=42 --scenario=flash --log=/tmp/flood-report-production/evidence < /dev/null 2>&1 | tee /dev/con1 > evidence/sensor.stdout.log & s=$!
on -p 10r ./telemetry_genai_client --mode=resolution --duration=25 --seed=42 --scenario=normal --host=192.168.56.1 --port=5005 --log=/tmp/flood-report-production/evidence > evidence/telemetry.stdout.log 2>&1 & t=$!
sleep 3
pidin ar > evidence/processes.txt
wait "$s"; se=$?
wait "$t"; te=$?
wait "$b"; be=$?
echo "broker_exit=$be sensor_pipeline_exit=$se telemetry_exit=$te" | tee /dev/con1 > evidence/exit_status.txt
