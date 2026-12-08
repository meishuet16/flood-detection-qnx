"""Verify event-log failures are included in broker drop statistics."""
from run_telemetry_tests import run, SSH, SCP, ROOT
import run_telemetry_tests as runner
from pathlib import Path
import time

E = ROOT / "build/p3-verification/phase8"
runner.E = E


def main():
    E.mkdir(parents=True, exist_ok=True)
    remote = f"/tmp/p3-event-log-drop-{time.time_ns()}"
    run(SSH + [f"mkdir -p {remote}"], "event-log-drop-prepare.txt")
    run(SCP + [str(ROOT / "build/common-v1/test_event_log_drops"),
               f"{SSH[-1]}:{remote}/test_event_log_drops"],
        "event-log-drop-transfer.txt")
    script = f"""set -e
root={remote}
trap 'rm -rf "$root"' EXIT
chmod 700 "$root/test_event_log_drops"
"$root/test_event_log_drops"
"""
    output = run(SSH + [script], "event-log-drop-accounting-qnx.txt")
    if "PASS event logger failures increment only the event drop counter" not in output:
        raise AssertionError("event log drop accounting test did not pass")


if __name__ == "__main__":
    main()
