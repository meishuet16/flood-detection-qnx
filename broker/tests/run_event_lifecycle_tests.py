"""Deterministic QNX event delivery/replacement and rapid connection reuse tests."""
from collections import Counter
import csv
from pathlib import Path
import re
import time

from run_telemetry_tests import run, SSH, SCP, ROOT
import run_telemetry_tests as runner

E = ROOT / "build/p3-verification/phase8"
runner.E = E


def main():
    E.mkdir(parents=True, exist_ok=True)
    remote = f"/tmp/p3-event-lifecycle-{time.time_ns()}"
    run(SSH + [f"mkdir -p {remote}"], "event-lifecycle-prepare.txt")
    for name in ("ipc_security_broker_event_test", "event_lifecycle_client",
                 "ipc_smoke_client"):
        run(SCP + [str(ROOT / "build/common-v1" / name),
                   f"{SSH[-1]}:{remote}/{name}"],
            f"event-lifecycle-{name}-transfer.txt")
    run(SSH + [f"chmod 700 {remote}/*"], "event-lifecycle-chmod.txt")

    busy_script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_TELEMETRY=0x735433
export P3_EVENT_TEST_GATE_DIR={remote}/busy-gate
export P3_EVENT_TEST_GATE_STAGE=call
mkdir -p "$P3_EVENT_TEST_GATE_DIR"
{remote}/ipc_security_broker_event_test --duration=5 --log={remote}/busy-log >{remote}/busy-broker.out 2>&1 & p=$!
trap 'kill -TERM $p 2>/dev/null || true' EXIT
i=0
while ! grep -q '^BROKER_READY ' {remote}/busy-broker.out; do
  test $i -lt 300 || {{ cat {remote}/busy-broker.out; exit 1; }}
  i=$((i+1)); sleep 0.01
done
{remote}/event_lifecycle_client busy "$P3_EVENT_TEST_GATE_DIR" >{remote}/busy-client.out 2>&1 & c=$!
i=0
while ! grep -q '^BUSY_RETRY_READY$' {remote}/busy-client.out; do
  kill -0 $c 2>/dev/null || {{ cat {remote}/busy-client.out; exit 1; }}
  test $i -lt 500 || {{ echo 'same-connection subscription did not return EBUSY'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
touch "$P3_EVENT_TEST_GATE_DIR/release"
i=0
while ! grep -q 'EVENT_SENT' {remote}/busy-log/broker.csv; do
  kill -0 $p 2>/dev/null || {{ cat {remote}/busy-broker.out; exit 1; }}
  test $i -lt 500 || {{ echo 'initial event delivery did not complete'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
touch "$P3_EVENT_TEST_GATE_DIR/retry"
wait $c
wait $p
trap - EXIT
cat {remote}/busy-client.out
cat {remote}/busy-broker.out
cat {remote}/busy-log/broker.csv
grep -q 'EVENT_SENT' {remote}/busy-log/broker.csv
"""
    busy = run(SSH + [busy_script], "event-replacement-inflight-qnx.txt")
    if ("PASS EBUSY did not accept or advance the subscription sequence" not in busy or
            "SECURITY_STATE accepted=4 rejected=0" not in busy or
            "BROKER_COUNTS replies=4 errors=1 terminal_failures=0 log_drops=0" not in busy):
        raise AssertionError("EBUSY retry changed security sequence/counter state")

    replace_script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_TELEMETRY=0x735433
export P3_EVENT_TEST_GATE_DIR={remote}/replace-gate
export P3_EVENT_TEST_GATE_STAGE=call
mkdir -p "$P3_EVENT_TEST_GATE_DIR"
{remote}/ipc_security_broker_event_test --duration=5 --log={remote}/replace-log >{remote}/replace-broker.out 2>&1 & p=$!
trap 'test -z "$n" || kill -TERM $n 2>/dev/null || true; test -z "$c" || kill -TERM $c 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
i=0
while ! grep -q '^BROKER_READY ' {remote}/replace-broker.out; do
  test $i -lt 300 || {{ cat {remote}/replace-broker.out; exit 1; }}
  i=$((i+1)); sleep 0.01
done
{remote}/event_lifecycle_client hold "$P3_EVENT_TEST_GATE_DIR" >{remote}/replace-old.out 2>&1 & c=$!
i=0
while [ ! -f "$P3_EVENT_TEST_GATE_DIR/calling" ]; do
  kill -0 $c 2>/dev/null || {{ cat {remote}/replace-old.out; exit 1; }}
  test $i -lt 500 || {{ echo 'old subscriber delivery gate did not open'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
{remote}/event_lifecycle_client replacement unused >{remote}/replace-new.out 2>&1 & n=$!
i=0
while ! grep -q '^REPLACEMENT_READY$' {remote}/replace-new.out; do
  kill -0 $n 2>/dev/null || {{ cat {remote}/replace-new.out; exit 1; }}
  test $i -lt 500 || {{ echo 'new subscriber did not reach its notification wait'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
touch "$P3_EVENT_TEST_GATE_DIR/release"
wait $n
n=
kill -TERM $c 2>/dev/null || true
wait $c 2>/dev/null || true
c=
wait $p
trap - EXIT
cat {remote}/replace-new.out
cat {remote}/replace-broker.out
cat {remote}/replace-log/broker.csv
grep -q 'EVENT_SENT' {remote}/replace-log/broker.csv
"""
    replacement = run(SSH + [replace_script], "event-distinct-connection-replacement-qnx.txt")
    scoids = re.findall(r"scoid=(\d+) kind=5 src=3", replacement)
    if ("PASS replacement on a distinct broker connection received only current data" not in replacement or
            "EVENT_RECEIVED expected=1400" not in replacement or len(scoids) < 2 or
            scoids[0] == scoids[1] or replacement.count("EVENT_SENT") < 3):
        raise AssertionError("in-flight old notification was not isolated from the new connection")
    exit_script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_TELEMETRY=0x735433
export P3_EVENT_TEST_GATE_DIR={remote}/exit-gate
export P3_EVENT_TEST_GATE_STAGE=call
mkdir -p "$P3_EVENT_TEST_GATE_DIR"
{remote}/ipc_security_broker_event_test --test-handshake --duration=5 --log={remote}/exit-log >{remote}/exit-broker.out 2>&1 & p=$!
trap 'test -z "$c" || kill -KILL $c 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
i=0
while ! grep -q '^BROKER_READY ' {remote}/exit-broker.out; do
  test $i -lt 300 || {{ cat {remote}/exit-broker.out; exit 1; }}
  i=$((i+1)); sleep 0.01
done
{remote}/event_lifecycle_client hold "$P3_EVENT_TEST_GATE_DIR" >{remote}/exit-client.out 2>&1 & c=$!
i=0
while [ ! -f "$P3_EVENT_TEST_GATE_DIR/calling" ]; do
  kill -0 $c 2>/dev/null || {{ cat {remote}/exit-client.out; exit 1; }}
  test $i -lt 500 || {{ echo 'event delivery gate did not open'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
kill -KILL $c
wait $c 2>/dev/null || true
c=
{remote}/ipc_smoke_client 15
touch "$P3_EVENT_TEST_GATE_DIR/release"
wait $p
trap - EXIT
cat {remote}/exit-client.out
cat {remote}/exit-broker.out
cat {remote}/exit-log/broker.csv
grep -q 'DISCONNECT' {remote}/exit-log/broker.csv
grep -q 'EVENT_FAIL' {remote}/exit-log/broker.csv
"""
    exited = run(SSH + [exit_script], "event-exit-inflight-qnx.txt")
    if "PASS native IPC handshake" not in exited or "terminal_failures=0" not in exited:
        raise AssertionError("unrelated client was not served after subscriber exit")
    run(SCP + [f"{SSH[-1]}:{remote}/exit-log/broker.csv",
               str(E / "event-exit-inflight-events.csv")],
        "event-exit-inflight-log-transfer.txt")
    exit_log = (E / "event-exit-inflight-events.csv").read_text(encoding="utf-8")
    if "EVENT_FAIL" in exit_log:
        (E / "event-exit-inflight-delivery-status.txt").write_text(
            "REPRODUCED: MsgDeliverEvent failed after subscriber process exit.\n",
            encoding="utf-8")
    else:
        (E / "event-exit-inflight-delivery-status.txt").write_text(
            "NOT REPRODUCED: subscriber exited while a delivery was in flight, "
            "but QNX did not report MsgDeliverEvent failure in this run.\n",
            encoding="utf-8")

    shutdown_script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_TELEMETRY=0x735433
export P3_EVENT_TEST_GATE_DIR={remote}/shutdown-gate
export P3_EVENT_TEST_GATE_STAGE=call
mkdir -p "$P3_EVENT_TEST_GATE_DIR"
{remote}/ipc_security_broker_event_test --duration=10 --log={remote}/shutdown-log >{remote}/shutdown-broker.out 2>&1 & p=$!
trap 'test -z "$c" || kill -TERM $c 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
i=0
while ! grep -q '^BROKER_READY ' {remote}/shutdown-broker.out; do
  test $i -lt 300 || {{ cat {remote}/shutdown-broker.out; exit 1; }}
  i=$((i+1)); sleep 0.01
done
{remote}/event_lifecycle_client hold "$P3_EVENT_TEST_GATE_DIR" >{remote}/shutdown-client.out 2>&1 & c=$!
i=0
while [ ! -f "$P3_EVENT_TEST_GATE_DIR/calling" ]; do
  kill -0 $c 2>/dev/null || {{ cat {remote}/shutdown-client.out; exit 1; }}
  test $i -lt 500 || {{ echo 'shutdown delivery gate did not open'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
kill -TERM $p
i=0
while kill -0 $p 2>/dev/null; do
  test $i -lt 700 || {{ echo 'broker shutdown timed out with event in flight'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
wait $p
kill -TERM $c 2>/dev/null || true
wait $c 2>/dev/null || true
c=
trap - EXIT
cat {remote}/shutdown-client.out
cat {remote}/shutdown-broker.out
cat {remote}/shutdown-log/broker.csv
grep -q 'EVENT_SENT' {remote}/shutdown-log/broker.csv
grep -q 'BROKER_STOP result=0' {remote}/shutdown-broker.out
grep -q 'terminal_failures=0' {remote}/shutdown-broker.out
"""
    shutdown_start = time.perf_counter()
    shutdown = run(SSH + [shutdown_script], "event-shutdown-inflight-qnx.txt")
    shutdown_seconds = time.perf_counter() - shutdown_start
    if "BROKER_STOP result=0" not in shutdown or "EVENT_SENT" not in shutdown:
        raise AssertionError("broker did not complete shutdown with an in-flight event")
    (E / "event-shutdown-inflight-status.txt").write_text(
        f"PASS: in-flight registered event completed while broker shut down "
        f"cleanly; local measured elapsed={shutdown_seconds:.3f}s.\n",
        encoding="utf-8")

    reuse_script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_TELEMETRY=0x735433
{remote}/ipc_security_broker_event_test --duration=5 --log={remote}/reuse-log >{remote}/reuse-broker.out 2>&1 & p=$!
trap 'kill -TERM $p 2>/dev/null || true' EXIT
i=0
while ! grep -q '^BROKER_READY ' {remote}/reuse-broker.out; do
  test $i -lt 300 || {{ cat {remote}/reuse-broker.out; exit 1; }}
  i=$((i+1)); sleep 0.01
done
{remote}/event_lifecycle_client reuse unused
wait $p
trap - EXIT
cat {remote}/reuse-broker.out
"""
    reuse = run(SSH + [reuse_script], "event-rapid-connection-reuse-qnx.txt")
    if "PASS 128 rapidly recycled subscriptions" not in reuse:
        raise AssertionError("rapid connection/subscription lifecycle test failed")
    run(SCP + [f"{SSH[-1]}:{remote}/reuse-log/broker.csv",
               str(E / "event-rapid-connection-reuse-broker.csv")],
        "event-rapid-connection-reuse-log-transfer.txt")
    with (E / "event-rapid-connection-reuse-broker.csv").open(
            newline="", encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    scoids = []
    for row in rows:
        if row.get("event") != "MSG_RX" or "kind=5" not in row.get("note", ""):
            continue
        match = re.search(r"\bscoid=(\d+)\b", row["note"])
        if match:
            scoids.append(int(match.group(1)))
    counts = Counter(scoids)
    reused = sorted(scoid for scoid, count in counts.items() if count > 1)
    if reused:
        status = f"REPRODUCED: 128 sequential subscriptions; reused server scoid values {reused}.\n"
    else:
        status = (f"NOT REPRODUCED: 128 sequential subscriptions; observed "
                  f"{len(scoids)} server scoids and no repeated scoid.\n")
    (E / "event-connection-id-reuse-status.txt").write_text(status,
                                                             encoding="utf-8")
    print(status, end="")
    print("PASS deterministic in-flight replacement, delivery failure, "
          "shutdown, and 128 rapid subscription reuse checks")


if __name__ == "__main__":
    main()
