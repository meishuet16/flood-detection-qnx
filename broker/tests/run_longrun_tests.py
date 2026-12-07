"""Bounded 60-second P3 workload and actual QNX application trace."""
from run_security_tests import SSH,SCP,ROOT
from evidence import preserve
import subprocess,json,hashlib
E=ROOT/'build/p3-verification/phase6'
def run(args,name,timeout=40):
 preserve(E)
 r=subprocess.run(args,cwd=ROOT,capture_output=True,text=True,timeout=timeout)
 out=r.stdout+r.stderr;E.mkdir(parents=True,exist_ok=True);(E/name).write_text(out+f'\nEXIT={r.returncode}\n',encoding='utf-8')
 print(out if len(out)<5000 else out[-2500:],end='',flush=True)
 if r.returncode:raise RuntimeError(name)
 return out
if __name__=='__main__':
 run(SSH+['mkdir -p /tmp/p3-longrun'],'longrun-prepare.txt')
 for n in ('ipc_security_broker','longrun_test_client'):run(SCP+[str(ROOT/'build/common-v1'/n),SSH[-1]+':/tmp/p3-longrun/'+n],n+'-longrun-transfer.txt')
 out=run(SSH+["""set -e
chmod 700 /tmp/p3-longrun/*
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_TELEMETRY=0x735433
/tmp/p3-longrun/ipc_security_broker --duration=63 --log=/tmp/p3-longrun-log >/tmp/p3-longrun.out 2>&1 & p=$!
t=0
trap 'test $t -eq 0 || kill -INT $t 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
# Only one trace logger is started. The existing VM uses procnto-smp-instr.
tracelogger -c -s 5 -S 16M -w -F2 -f /tmp/p3-application.kev >/tmp/p3-tracelogger.out 2>&1 & t=$!
/tmp/p3-longrun/longrun_test_client
wait $t
t=0
wait $p
trap - EXIT
cat /tmp/p3-longrun.out
cat /tmp/p3-tracelogger.out
test ! -e /dev/name/local/flood_broker
"""],'longrun-acceptance.txt',85)
 assert 'LONGRUN expected=600 actual=600 failures=0 timeouts=0 response_deadline_violations=0' in out
 assert 'SECURITY_STATE accepted=600 rejected=0' in out and 'BROKER_STOP result=0' in out and 'terminal_failures=0 log_drops=0' in out
 for remote,name in [('/tmp/p3-longrun-log/broker.csv','longrun-broker.csv'),('/tmp/p3-application.kev','application.kev')]:run(SCP+[SSH[-1]+':'+remote,str(E/name)],name+'-transfer.txt')
 manifest={p.name:{'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in E.iterdir() if p.is_file() and p.suffix in ('.kev','.csv')}
 manifest['executed_binaries']={n:hashlib.sha256((ROOT/'build/common-v1'/n).read_bytes()).hexdigest() for n in ('ipc_security_broker','longrun_test_client')}
 (E/'raw-evidence-manifest.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
 import summarize_timing
 summarize_timing.main()
 with (E/'application-trace.txt').open('w',encoding='utf-8') as trace:
  parsed=subprocess.run(['traceprinter','-f',str(E/'application.kev')],stdout=trace,stderr=subprocess.PIPE,text=True,timeout=30)
 assert parsed.returncode==0,parsed.stderr
 trace_text=(E/'application-trace.txt').read_text(encoding='utf-8')
 assert all('STR:"'+event+'"' in trace_text for event in ('MSG_RX','MSG_OK','TIMING'))
 print('PASS actual QNX 60-second run, 600 requests at total declared 10/s, complete raw CSV and kernel trace')
