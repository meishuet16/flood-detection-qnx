"""Phase 2 real-QNX broker acceptance; does not validate production security."""
from evidence import preserve
import csv
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
EVIDENCE = ROOT / "build/p3-verification/phase2"
TARGET = os.environ.get("QNX_TEST_TARGET", "root@192.168.56.101")
SSH_CONFIG = os.environ.get("QNX_TEST_SSH_CONFIG")
SSH = ["ssh"] + (["-F", SSH_CONFIG] if SSH_CONFIG else []) + ["-o", "BatchMode=yes", "-o", "ConnectTimeout=10", TARGET]
SCP = ["scp", "-q"] + (["-F", SSH_CONFIG] if SSH_CONFIG else []) + ["-o", "BatchMode=yes", "-o", "ConnectTimeout=10"]
BROKER = "/tmp/p3-phase2/"

def run(args, evidence):
    result = subprocess.run(args, cwd=ROOT, capture_output=True, text=True, timeout=40)
    text = result.stdout + result.stderr
    (EVIDENCE / evidence).write_text(text + f"\nEXIT={result.returncode}\n", encoding="utf-8")
    print(text, end="", flush=True)
    if result.returncode:
        raise RuntimeError(f"{evidence}: exit {result.returncode}")
    return text

def main():
    preserve(EVIDENCE)
    EVIDENCE.mkdir(parents=True, exist_ok=True)
    run(SSH + ["mkdir -p /tmp/p3-phase2"], "prepare.txt")
    for name in ("ipc_security_broker", "ipc_smoke_client"):
        run(SCP + [str(ROOT / "build/common-v1" / name), TARGET + ":" + BROKER + name], name + "-scp.txt")
    run(SSH + ["chmod 700 /tmp/p3-phase2/*"], "chmod.txt")
    script = """
set -e
b=/tmp/p3-phase2/ipc_security_broker
c=/tmp/p3-phase2/ipc_smoke_client
$b --duration=5 --test-handshake --log=/tmp/p3-phase2-accept >/tmp/p3-phase2-accept.out 2>&1 & p=$!
trap 'kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
ls -l /dev/name/local/flood_broker
$c 15
$c 10
pidin -p ipc_security_broker
$c 15 stress & a=$!
$c 10 stress & d=$!
$c 15 stress & e=$!
$c 10 stress & f=$!
wait $a; wait $d; wait $e; wait $f
wait $p
trap - EXIT
cat /tmp/p3-phase2-accept.out
test ! -e /dev/name/local/flood_broker
"""
    output = run(SSH + [script], "acceptance.txt")
    assert "actual_priority=15 client_priority=15" in output
    assert "actual_priority=10 client_priority=10" in output
    assert output.count("PASS 50 concurrent handshake replies") == 4
    assert "max_active=2" in output and "terminal_failures=0" in output
    assert "created=2" in output and "BROKER_STOP result=0" in output
    counts = re.search(r"replies=(\d+) errors=(\d+) terminal_failures", output)
    # 200 stress + 2*(handshake, CONNECT, rejected sensor, zero/short app rejection).
    assert counts and tuple(map(int, counts.groups())) == (210, 12)
    run(SCP + [TARGET + ":/tmp/p3-phase2-accept/broker.csv", str(EVIDENCE / "broker.csv")], "csv-scp.txt")
    with (EVIDENCE / "broker.csv").open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    received = [row for row in rows if row["event"] == "MSG_RX"]
    # No drops are expected for this bounded diagnostic workload.
    assert "log_drops=0" in output and len(received) == 222
    assert all(re.search(r"worker=[01] rcvid=\d+ policy=1 priority=\d+", row["note"]) for row in received)
    assert any(row["event"] == "DISCONNECT" for row in rows)
    disabled = """
set -e
/tmp/p3-phase2/ipc_security_broker --duration=10 --log=/tmp/p3-phase2-disabled >/tmp/p3-disabled.out 2>&1 & p=$!
trap 'kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
/tmp/p3-phase2/ipc_smoke_client 15 disabled
if /tmp/p3-phase2/ipc_security_broker --duration=1 --log=/tmp/p3-phase2-duplicate; then exit 1; fi
kill -TERM $p
wait $p
trap - EXIT
cat /tmp/p3-disabled.out
test ! -e /dev/name/local/flood_broker
if /tmp/p3-phase2/ipc_security_broker --duration=0; then exit 1; fi
if /tmp/p3-phase2/ipc_security_broker --mode=unknown; then exit 1; fi
"""
    run(SSH + [disabled], "disabled-and-signal.txt")
    print("PASS Phase 2 native IPC, two workers, measured priorities, 200 concurrent handshakes, CSV, default-disabled diagnostic, duplicate registration, invalid CLI and cleanup")

if __name__ == "__main__":
    main()
