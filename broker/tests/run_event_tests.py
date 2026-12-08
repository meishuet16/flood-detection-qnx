"""Registered-event tests on the group's local QNX prototype."""
from run_telemetry_tests import run,SSH,SCP,ROOT
import run_telemetry_tests as runner
runner.E=ROOT/'build/p3-verification/phase5'
if __name__=='__main__':
 run(SSH+['mkdir -p /tmp/p3-events'],'events-prepare.txt')
 for n in ('test_client','ipc_security_broker','event_test_client'):run(SCP+[str(ROOT/'build/common-v1'/n),SSH[-1]+':/tmp/p3-events/'+n],n+'-transfer.txt')
 out=run(SSH+["""set -e
chmod 700 /tmp/p3-events/*
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_ACTUATOR=0x735432 FLOOD_TOKEN_TELEMETRY=0x735433
 /tmp/p3-events/ipc_security_broker --duration=12 --log=/tmp/p3-events-log >/tmp/p3-events.out 2>&1 & p=$!
trap 'kill -TERM $p 2>/dev/null || true' EXIT
ready=0
i=0
while [ $i -lt 300 ]; do
  if grep -q '^BROKER_READY ' /tmp/p3-events.out; then ready=1; break; fi
  kill -0 $p 2>/dev/null || { cat /tmp/p3-events.out; exit 1; }
  i=$((i+1)); sleep 0.01
done
test $ready -eq 1
/tmp/p3-events/test_client subscription
wait $p
trap - EXIT
cat /tmp/p3-events.out
test ! -e /dev/name/local/flood_broker
"""],'events-acceptance.txt')
 assert 'BROKER_STOP result=0' in out and 'terminal_failures=0 log_drops=0' in out
 run(SCP+[SSH[-1]+':/tmp/p3-events-log/broker.csv',str(runner.E/'event-audit.csv')],'events-audit-transfer.txt')
 import csv
 with (runner.E/'event-audit.csv').open(newline='') as f:rows=list(csv.DictReader(f))
 assert len([r for r in rows if r['event']=='EVENT_SENT'])==10
 assert len([r for r in rows if r['event']=='DISCONNECT'])>=9
 print('PASS actual QNX registered events, bounded subscriptions and connection cleanup')
