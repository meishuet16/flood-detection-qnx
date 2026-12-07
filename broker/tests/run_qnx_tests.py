"""Deploy common/P1 independent tests and preserve actual QNX evidence.
Uses existing SSH keys/known_hosts. No private keys, tokens or SDKs are copied.
"""
from evidence import preserve
import csv
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
EVIDENCE = ROOT / "build/p3-verification/phase1"
TARGET = os.environ.get("QNX_TEST_TARGET", "root@192.168.56.101")
SSH_CONFIG = os.environ.get("QNX_TEST_SSH_CONFIG")
NAMES = ("test_abi", "test_cfg", "test_crc", "test_rt", "test_log", "test_sensor_logic", "test_ringbuf", "test_headers_1", "test_headers_2", "test_headers_3", "test_headers_4")
REMOTE = "/tmp/p3-common-v1"
SSH = ["ssh"] + (["-F", SSH_CONFIG] if SSH_CONFIG else []) + ["-o", "BatchMode=yes", "-o", "ConnectTimeout=10", TARGET]
SCP = ["scp", "-q"] + (["-F", SSH_CONFIG] if SSH_CONFIG else []) + ["-o", "BatchMode=yes", "-o", "ConnectTimeout=10"]

def run(args, log):
    result = subprocess.run(args, cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
    log.write(result.stdout + f"\nEXIT={result.returncode}\n")
    log.flush()
    print(result.stdout, end="", flush=True)
    if result.returncode:
        raise RuntimeError(f"Command failed with exit {result.returncode}")

def main():
    preserve(EVIDENCE)
    EVIDENCE.mkdir(parents=True, exist_ok=True)
    with (EVIDENCE / "make-test.txt").open("w", encoding="utf-8") as log:
        run(SSH + [f"mkdir -p {REMOTE}; uname -a; pidin info"], log)
        for name in NAMES:
            run(SCP + [str(ROOT / "build/common-v1" / name), f"{TARGET}:{REMOTE}/{name}"], log)
            log.write(f"TEST {name}\n")
            run(SSH + [f"chmod 700 {REMOTE}/{name} && {REMOTE}/{name}"], log)
        for src, dst in (("common-test.csv", "logger.csv"), ("restart.csv", "restart.csv")):
            run(SCP + [f"{TARGET}:/tmp/p3-common-log/{src}", str(EVIDENCE / dst)], log)
        with (EVIDENCE / "logger.csv").open(newline="") as stream:
            rows = list(csv.DictReader(stream))
        assert rows and len({row["seq"] for row in rows}) == len(rows)
        assert all(len(row) == 8 and row["note"] == 'comma, quote" newline\nend' for row in rows)
        with (EVIDENCE / "restart.csv").open(newline="") as stream:
            final = list(csv.DictReader(stream))
        assert len(final) == 1 and final[0]["seq"] == "123"
        log.write("PASS independent CSV parse and final flush\n")
        print("PASS independent CSV parse and final flush")
    return 0

if __name__ == "__main__":
    try:
        sys.exit(main())
    except (RuntimeError, subprocess.TimeoutExpired, AssertionError) as exc:
        print(f"FAIL QNX verification: {exc}", file=sys.stderr)
        sys.exit(1)
