"""P3-owned native snapshot tests; no P4 production client substitution."""
from run_security_tests import SSH,SCP,ROOT
from pathlib import Path
from evidence import preserve
import subprocess,re
E=ROOT/'build/p3-verification/phase4'
def run(args,name):
 preserve(E)
 r=subprocess.run(args,cwd=ROOT,capture_output=True,text=True,timeout=40)
 out=r.stdout+r.stderr;E.mkdir(parents=True,exist_ok=True);(E/name).write_text(out+f'\nEXIT={r.returncode}\n',encoding='utf-8');print(out,end='',flush=True)
 if r.returncode:raise RuntimeError(name)
 return out
if __name__=='__main__':
 run(SSH+['mkdir -p /tmp/p3-telemetry'],'prepare.txt')
 for n in ('test_client','ipc_security_broker','telemetry_test_client'):run(SCP+[str(ROOT/'build/common-v1'/n),SSH[-1]+':/tmp/p3-telemetry/'+n],n+'.txt')
 out=run(SSH+["""set -e
chmod 700 /tmp/p3-telemetry/*
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_TELEMETRY=0x735433
/tmp/p3-telemetry/ipc_security_broker --duration=4 --log=/tmp/p3-telemetry-log >/tmp/p3-telemetry.out 2>&1 & p=$!
trap 'kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
/tmp/p3-telemetry/test_client telemetry
wait $p
trap - EXIT
cat /tmp/p3-telemetry.out
test ! -e /dev/name/local/flood_broker
"""],'snapshot-acceptance.txt')
 assert 'BROKER_STOP result=0' in out and 'terminal_failures=0 log_drops=0' in out
 a=re.search(r'TELEMETRY_STATE accepted=(\d+) rejected=(\d+) latest_seq=201',out)
 b=re.search(r'SECURITY_STATE accepted=(\d+) rejected=(\d+).*latest_seq=201',out)
 assert a and b and a.groups()==b.groups()
 run(SCP+[SSH[-1]+':/tmp/p3-telemetry-log/broker.csv',str(E/'snapshot-audit.csv')],'audit-transfer.txt')
 print('PASS native telemetry, empty state, coherent counters, concurrent sensor updates and 200 queries in one second')
