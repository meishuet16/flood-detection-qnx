"""Local group's QNX SIL only: sensor-path security, no P4 wire ABI."""
from evidence import preserve
import csv
import os
from pathlib import Path
import re
import subprocess
ROOT=Path(__file__).resolve().parents[2]
EVIDENCE=ROOT/"build/p3-verification/phase3"
TARGET=os.environ.get("QNX_TEST_TARGET","root@192.168.56.101")
SSH_CONFIG=os.environ.get("QNX_TEST_SSH_CONFIG")
SSH=["ssh"] + (["-F",SSH_CONFIG] if SSH_CONFIG else []) + ["-o","BatchMode=yes","-o","ConnectTimeout=10",TARGET]
SCP=["scp","-q"] + (["-F",SSH_CONFIG] if SSH_CONFIG else []) + ["-o","BatchMode=yes","-o","ConnectTimeout=10"]
def run(args,name):
 preserve(EVIDENCE)
 r=subprocess.run(args,cwd=ROOT,capture_output=True,text=True,timeout=40)
 out=r.stdout+r.stderr
 (EVIDENCE/name).write_text(out+f"\nEXIT={r.returncode}\n",encoding="utf-8")
 print(out,end="",flush=True)
 if r.returncode: raise RuntimeError(f"{name}: exit {r.returncode}")
 return out

def main():
 EVIDENCE.mkdir(parents=True,exist_ok=True)
 run(SSH+["mkdir -p /tmp/p3-security"],"prepare-security.txt")
 for name in ("test_client","ipc_security_broker","security_client","test_validate","test_state","test_content","test_policy"):
  run(SCP+[str(ROOT/"build/common-v1"/name),f"{TARGET}:/tmp/p3-security/{name}"],name+"-transfer.txt")
 script="""
set -e
chmod 700 /tmp/p3-security/*
/tmp/p3-security/test_validate
/tmp/p3-security/test_state
/tmp/p3-security/test_content
/tmp/p3-security/test_policy
# Explicit local test-only fixture values; never production defaults.
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_ACTUATOR=0x735432 FLOOD_TOKEN_TELEMETRY=0x735433 FLOOD_TOKEN_HARNESS=0x735439
/tmp/p3-security/ipc_security_broker --duration=4 --log=/tmp/p3-security-log >/tmp/p3-security.out 2>&1 & p=$!
trap 'kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
/tmp/p3-security/test_client security
wait $p
trap - EXIT
cat /tmp/p3-security.out
test ! -e /dev/name/local/flood_broker
"""
 out=run(SSH+[script],"security-acceptance.txt")
 expected=re.search(r"EXPECTED_STATE accepted=(\d+) rejected=(\d+) duplicate=2 old=2 latest_seq=102 latest_level=2102",out)
 actual=re.search(r"SECURITY_STATE accepted=(\d+) rejected=(\d+) duplicate=2 old=2 latest_seq=102 latest_level=2102",out)
 assert expected and actual and expected.groups()==actual.groups()
 assert "terminal_failures=0" in out and "log_drops=0" in out and "BROKER_STOP result=0" in out
 run(SCP+[f"{TARGET}:/tmp/p3-security-log/broker.csv",str(EVIDENCE/"security-audit.csv")],"security-audit-transfer.txt")
 with (EVIDENCE/"security-audit.csv").open(newline="") as f: rows=list(csv.DictReader(f))
 rejected=[r for r in rows if r["event"]=="MSG_REJ"]
 accepted=[r for r in rows if r["event"]=="MSG_OK"]
 assert len(rejected)==int(expected.group(2)) and len(accepted)==int(expected.group(1))
 assert {int(r["value2"]) for r in rejected}==set(range(-8,0))
 assert all(re.search(r"src=\d+ code=-[1-8] reason=\w+ pid=[1-9]\d* uid=\d+ peer_error=0",r["note"]) for r in rejected)
 assert [int(r["seq"]) for r in accepted]==[100,101,102]
 alert_enotsup=re.search(r"CASE reserved_MSG_ALERT expected_transport=ENOTSUP actual_errno=(\d+) PASS",out)
 heartbeat_enotsup=re.search(r"CASE reserved_MSG_HEARTBEAT expected_transport=ENOTSUP actual_errno=(\d+) PASS",out)
 assert alert_enotsup and heartbeat_enotsup and alert_enotsup.group(1)==heartbeat_enotsup.group(1)
 enotsup_code=int(alert_enotsup.group(1))
 unsupported=[r for r in rows if r["event"]=="MSG_UNSUPPORTED" and int(r["value1"])==1 and int(r["value2"])==enotsup_code]
 assert [int(r["seq"]) for r in unsupported]==[103,104]
 assert all(re.search(r"src=1 code=\d+ reason=unsupported_or_transport pid=[1-9]\d* uid=\d+ peer_error=0",r["note"]) for r in unsupported)
 counts=dict(re.findall(r"code([1-8])=(\d+)",out))
 assert len(counts)==8
 for i in range(1,9): assert int(counts[str(i)])==sum(int(row["value2"])==-i for row in rejected)
 concurrent_script="""
set -e
export FLOOD_TOKEN_SENSOR=0x735431
/tmp/p3-security/ipc_security_broker --duration=4 --log=/tmp/p3-concurrent-log >/tmp/p3-concurrent.out 2>&1 & p=$!
trap 'kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
/tmp/p3-security/test_client concurrent
wait $p
trap - EXIT
cat /tmp/p3-concurrent.out
test ! -e /dev/name/local/flood_broker
"""
 concurrent=run(SSH+[concurrent_script],"security-concurrent.txt")
 client=re.search(r"CONCURRENT_STATE accepted=(\d+) rejected=(\d+) total=200",concurrent)
 server=re.search(r"SECURITY_STATE accepted=(\d+) rejected=(\d+).*latest_seq=200 latest_level=1200",concurrent)
 assert client and server and client.groups()==server.groups()
 assert "terminal_failures=0" in concurrent and "log_drops=0" in concurrent and "BROKER_STOP result=0" in concurrent
 print("PASS QNX eight reject codes, precedence, P1 adapter acceptance, reserved-message ENOTSUP/state isolation, atomic nonreplacement, reconnect replay retention and peer PID/UID audit")

if __name__=="__main__": main()
