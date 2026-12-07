from run_telemetry_tests import run,SSH,SCP,ROOT
import run_telemetry_tests as runner
runner.E=ROOT/'build/p3-verification/phase5'
if __name__=='__main__':
 run(SSH+['mkdir -p /tmp/p3-disconnect'],'disconnect-prepare.txt')
 for n in ('test_client','ipc_security_broker','event_test_client','ipc_smoke_client'):run(SCP+[str(ROOT/'build/common-v1'/n),SSH[-1]+':/tmp/p3-disconnect/'+n],n+'-disconnect-transfer.txt')
 out=run(SSH+["""set -e
chmod 700 /tmp/p3-disconnect/*
export FLOOD_TOKEN_TELEMETRY=0x735433
/tmp/p3-disconnect/ipc_security_broker --test-handshake --duration=4 --log=/tmp/p3-disconnect-log >/tmp/p3-disconnect.out 2>&1 & p=$!
s=0
trap 'test $s -eq 0 || kill -TERM $s 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
/tmp/p3-disconnect/test_client subscriber-hold >/tmp/p3-held-subscriber.out 2>&1 & s=$!
sleep 1
cat /tmp/p3-held-subscriber.out
kill -KILL $s
wait $s || true
s=0
/tmp/p3-disconnect/ipc_smoke_client 15
wait $p
trap - EXIT
cat /tmp/p3-disconnect.out
"""],'subscriber-termination.txt')
 assert 'SUBSCRIBER_READY' in out and 'BROKER_STOP result=0' in out and 'terminal_failures=0' in out
 run(SCP+[SSH[-1]+':/tmp/p3-disconnect-log/broker.csv',str(runner.E/'disconnect-audit.csv')],'disconnect-audit-transfer.txt')
 assert 'DISCONNECT' in (runner.E/'disconnect-audit.csv').read_text()
 print('PASS termination of only P3 subscriber; unrelated client still served; replay ledger retained')
