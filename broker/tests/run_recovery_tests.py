from run_telemetry_tests import run,SSH,SCP,ROOT
import run_telemetry_tests as runner
runner.E=ROOT/'build/p3-verification/phase5'
if __name__=='__main__':
 run(SSH+['mkdir -p /tmp/p3-recovery'],'recovery-prepare.txt')
 for n in ('ipc_security_broker','recovery_test_client'):run(SCP+[str(ROOT/'build/common-v1'/n),SSH[-1]+':/tmp/p3-recovery/'+n],n+'-recovery-transfer.txt')
 out=run(SSH+["""set -e
chmod 700 /tmp/p3-recovery/*
/tmp/p3-recovery/ipc_security_broker --test-handshake --duration=3 --log=/tmp/p3-recovery-log >/tmp/p3-recovery.out 2>&1 & p=$!
trap 'kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
/tmp/p3-recovery/recovery_test_client
wait $p
trap - EXIT
cat /tmp/p3-recovery.out
"""],'unblock-acceptance.txt')
 assert 'cancelled=1' in out and 'terminal_failures=0' in out and 'BROKER_STOP result=0' in out
 run(SCP+[SSH[-1]+':/tmp/p3-recovery-log/broker.csv',str(runner.E/'unblock-audit.csv')],'unblock-audit-transfer.txt')
 assert 'UNBLOCK' in (runner.E/'unblock-audit.csv').read_text() and 'REQUEST_CANCEL' in (runner.E/'unblock-audit.csv').read_text()
 out=run(SSH+["""set -e
/tmp/p3-recovery/ipc_security_broker --test-handshake --duration=1 --log=/tmp/p3-restart1 >/tmp/p3-restart1.out 2>&1 & p=$!
c=0
trap 'test $c -eq 0 || kill -TERM $c 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
/tmp/p3-recovery/recovery_test_client reconnect >/tmp/p3-reconnect.out 2>&1 & c=$!
wait $p
/tmp/p3-recovery/ipc_security_broker --test-handshake --duration=5 --log=/tmp/p3-restart2 >/tmp/p3-restart2.out 2>&1 & p=$!
wait $c
c=0
wait $p
trap - EXIT
cat /tmp/p3-reconnect.out
cat /tmp/p3-restart1.out
cat /tmp/p3-restart2.out
"""],'restart-reconnect.txt')
 assert 'CASE broker_restart' in out and out.count('BROKER_STOP result=0')==2
 out=run(SSH+["""set -e
/tmp/p3-recovery/ipc_security_broker --test-handshake --duration=10 --log=/tmp/p3-pending >/tmp/p3-pending.out 2>&1 & p=$!
c=0
trap 'test $c -eq 0 || kill -TERM $c 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
/tmp/p3-recovery/recovery_test_client pending >/tmp/p3-pending-client.out 2>&1 & c=$!
sleep 1
kill -TERM $p
wait $p
wait $c
trap - EXIT
cat /tmp/p3-pending.out
cat /tmp/p3-pending-client.out
test ! -e /dev/name/local/flood_broker
"""],'shutdown-active-pending.txt')
 assert 'BROKER_STOP result=0' in out and 'PENDING_END' in out
 print('PASS QNX unblock, owner-only terminal calls, no duplicate replies, restart/reconnect and bounded shutdown with active pending client')
