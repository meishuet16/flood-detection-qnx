"""Force a client exit after broker acceptance and before its native reply."""
from run_telemetry_tests import run, SSH, SCP, ROOT
import run_telemetry_tests as runner
import csv

runner.E = ROOT / "build/p3-verification/phase8"
EVIDENCE = runner.E
REMOTE = "/tmp/p3-reply-failure"

def main():
    EVIDENCE.mkdir(parents=True, exist_ok=True)
    run(SSH + [f"mkdir -p {REMOTE}"], "reply-failure-prepare.txt")
    for name in ("ipc_security_broker_reply_gate", "reply_failure_client"):
        run(SCP + [str(ROOT / "build/common-v1" / name), f"{SSH[-1]}:{REMOTE}/{name}"],
            name + "-transfer.txt")
    script = f"""set -eu
chmod 700 {REMOTE}/*
rm -rf {REMOTE}/gate {REMOTE}/broker.out /tmp/p3-reply-failure-log
mkdir -m 700 {REMOTE}/gate
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_TELEMETRY=0x735433 P3_TEST_FORCE_REPLY_ESRCH=1
P3_TEST_REPLY_GATE_DIR={REMOTE}/gate {REMOTE}/ipc_security_broker_reply_gate --duration=20 --log=/tmp/p3-reply-failure-log >{REMOTE}/broker.out 2>&1 & broker=$!
client=
cleanup() {{
  test -z "$client" || kill -KILL "$client" 2>/dev/null || true
  kill -TERM "$broker" 2>/dev/null || true
}}
trap cleanup EXIT HUP INT TERM
for n in $(seq 1 100); do
  grep -q BROKER_READY {REMOTE}/broker.out && break
  sleep 0.05
done
grep -q BROKER_READY {REMOTE}/broker.out
{REMOTE}/reply_failure_client send >{REMOTE}/sender.out 2>&1 & client=$!
for n in $(seq 1 100); do
  test -e {REMOTE}/gate/before_reply && break
  kill -0 "$client" 2>/dev/null || {{ cat {REMOTE}/sender.out; exit 21; }}
  sleep 0.01
done
test -e {REMOTE}/gate/before_reply
kill -KILL "$client"
client=
cat {REMOTE}/sender.out
touch {REMOTE}/gate/release
for n in $(seq 1 100); do
  grep -q 'test injected invalid rcvid after accepted state update' /tmp/p3-reply-failure-log/broker.csv 2>/dev/null && break
  sleep 0.02
done
grep -q 'test injected invalid rcvid after accepted state update' /tmp/p3-reply-failure-log/broker.csv
{REMOTE}/reply_failure_client verify >{REMOTE}/verify.out
cat {REMOTE}/verify.out
kill -TERM "$broker"
wait "$broker"
broker=0
trap - EXIT HUP INT TERM
cat {REMOTE}/broker.out
test ! -e /dev/name/local/flood_broker
"""
    out = run(SSH + [script], "reply-failure-acceptance.txt")
    assert "accepted_update_survives_missing_reply" in out
    assert "resend_after_missing_ack" in out
    assert "REPLY_FAILURE_STATE accepted=3 rejected=1 duplicate=1 latest_seq=1 latest_level=1234 high_sensor=1" in out
    assert "abandoned=1" in out and "terminal_failures=0" in out and "BROKER_STOP result=0" in out
    run(SCP + [f"{SSH[-1]}:/tmp/p3-reply-failure-log/broker.csv",
               str(EVIDENCE / "reply-failure-audit.csv")], "reply-failure-audit-transfer.txt")
    with (EVIDENCE / "reply-failure-audit.csv").open(encoding="utf-8", errors="replace", newline="") as stream:
        rows = list(csv.DictReader(stream))
    failures = [row for row in rows if row["event"] == "REPLY_FAIL"]
    assert len(failures) == 1 and int(failures[0]["value1"]) == 3
    assert "test injected invalid rcvid after accepted state update; sender canceled" in failures[0]["note"]
    assert any(row["event"] == "MSG_OK" and row["seq"] == "1" for row in rows)
    print("PASS QNX MsgReply ESRCH path under test-only invalid-rcvid injection, accepted-state persistence, E_REPLAY retry, coherent counters, no rollback or terminal retry")

if __name__ == "__main__":
    main()

