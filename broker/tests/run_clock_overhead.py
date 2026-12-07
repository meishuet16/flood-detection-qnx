"""Measure the monotonic clock-read cost on the QNX SIL target."""
import re
import time

from run_telemetry_tests import ROOT, SCP, SSH, run

E = ROOT / "build/p3-verification/phase8"


def main():
    remote = f"/tmp/p3-clock-overhead-{time.time_ns()}"
    run(SSH + [f"mkdir -p {remote}"], "clock-overhead-prepare.txt")
    run(SCP + [str(ROOT / "build/common-v1/clock_overhead_client"),
               f"{SSH[-1]}:{remote}/clock_overhead_client"],
        "clock-overhead-transfer.txt")
    script = f"""set -e
root={remote}
trap 'rm -rf "$root"' EXIT
chmod 700 "$root/clock_overhead_client"
"$root/clock_overhead_client"
"""
    output = run(SSH + [script],
                 "clock-gettime-overhead-qnx.txt")
    summary = re.search(
        r"CLOCK_SUMMARY calls=(\d+) batches=(\d+) reads_per_batch=(\d+) "
        r"monotonic_cpu_ns_per_call raw_min=([-0-9.]+) raw_mean=([-0-9.]+) "
        r"raw_p95=([-0-9.]+) raw_p99=([-0-9.]+) raw_max=([-0-9.]+) "
        r"control_mean=([-0-9.]+) estimated_incremental_mean=([-0-9.]+)", output)
    if not summary:
        raise AssertionError("QNX clock overhead summary was not produced")
    values = summary.groups()
    if int(values[0]) != 256000 or int(values[1]) != 500:
        raise AssertionError(f"unexpected measurement sample count: {values[:2]}")
    if float(values[4]) <= 0.0 or float(values[9]) <= 0.0:
        raise AssertionError(f"clock read estimate was not positive: {values[3:]}")
    E.mkdir(parents=True, exist_ok=True)
    (E / "clock-overhead-summary.txt").write_text(
        "Actual QNX 8.0 x86_64 raw clock-loop cost and aggregate same-loop "
        "control difference for one CLOCK_MONOTONIC read. The aggregate "
        "difference is a noisy estimate, not a hard bound.\n" +
        summary.group(0) + "\n", encoding="utf-8")
    print("PASS QNX CLOCK_MONOTONIC overhead measurement", summary.group(0))


if __name__ == "__main__":
    main()
