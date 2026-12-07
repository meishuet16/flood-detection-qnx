"""Assemble candidate P1/P3 with the latest P2 production snapshot and run QNX SIL regressions."""
from run_security_tests import ROOT, SSH, SCP
from evidence import preserve
import csv
import json
import os
from pathlib import Path
import re
import subprocess
import time

E = ROOT / "build/p3-verification/phase8"
P2_FILES = [
    "sensor_node/actuator.c",
    "sensor_node/cpa_test.c",
    "sensor_node/shared_state.c",
    "sensor_node/shared_state.h",
    "sensor_node/watchdog.c",
    "sensor_node/watchdog.h",
]
P1_FILES = [
    "sensor_node/main.c", "sensor_node/app.h",
    "sensor_node/p1_options.c", "sensor_node/p1_options.h",
    "sensor_node/p1_runtime.c", "sensor_node/p1_runtime.h",
    "sensor_node/sampler.c", "sensor_node/ringbuf.c", "sensor_node/ringbuf.h",
    "sensor_node/fusion.c", "sensor_node/p1_sensor_logic.c",
    "sensor_node/p1_sensor_logic.h", "sensor_node/p1_cpb.c",
    "sensor_node/p1_cpb.h", "sensor_node/p1_anomaly.c",
    "sensor_node/p1_anomaly.h", "sensor_node/p1_cpa_sync.c",
    "sensor_node/p1_cpa_sync.h", "sensor_node/p1_uplink_adapter.c",
    "sensor_node/p1_uplink_adapter.h", "sensor_node/p1_log.c",
    "sensor_node/p1_log.h", "sensor_node/uplink.c",
]
COMMON = ["common/crc32.c", "common/rt_util.c", "common/tlog.c"]
BROKER = [
    "broker/events.c", "broker/broker.c", "broker/validate.c",
    "broker/policy.c", "broker/state.c",
]
TOKEN_ENV = {
    "FLOOD_TOKEN_SENSOR": "0x735431",
    "FLOOD_TOKEN_ACTUATOR": "0x735432",
    "FLOOD_TOKEN_TELEMETRY": "0x735433",
    "FLOOD_TOKEN_HARNESS": "0x735439",
}


def run(args, name, cwd=ROOT, timeout=45, expected=0):
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True,
                            timeout=timeout)
    output = result.stdout + result.stderr
    (E / name).write_text(output + f"\nEXIT={result.returncode}\n",
                          encoding="utf-8")
    print(output if len(output) < 5000 else output[-2500:], end="", flush=True)
    if result.returncode != expected:
        raise RuntimeError(f"{name}: expected exit {expected}, got {result.returncode}")
    return output


def git(*args, cwd=ROOT):
    result = subprocess.run(["git", *args], cwd=cwd, capture_output=True,
                            text=True, check=True)
    return result.stdout.strip()


def blob(ref, path, cwd=ROOT):
    return git("rev-parse", f"{ref}:{path}", cwd=cwd)


def hash_file(path, cwd):
    return git("hash-object", f"--path={path}", path, cwd=cwd)


def verify_ownership(candidate, p2, stage):
    inventory = {}
    candidate_paths = P1_FILES + [
        path for path in git("ls-files", "common", "broker", cwd=stage).splitlines()
        if not path.startswith("broker/tests/") and not path.endswith(".md")
    ]
    for path in candidate_paths:
        if path in P2_FILES:
            continue
        expected = blob(candidate, path)
        actual = hash_file(path, stage)
        if actual != expected:
            raise AssertionError(f"candidate-owned source drift: {path}")
        inventory[path] = {"owner": "candidate-P1/P3", "commit": candidate,
                           "blob": expected}
    for path in P2_FILES:
        expected = blob(p2, path)
        actual = hash_file(path, stage)
        if actual != expected:
            raise AssertionError(f"latest P2 production source mismatch: {path}")
        inventory[path] = {"owner": "latest-P2", "commit": p2,
                           "blob": expected}
    return inventory


def compile_assembled(stage):
    out = stage / "build/common-v1"
    out.mkdir(parents=True, exist_ok=True)
    qcc = ["qcc", "-Vgcc_ntox86_64", "-std=c11", "-D_QNX_SOURCE",
           "-Wall", "-Wextra", "-Werror", "-Icommon", "-Isensor_node"]
    token_defs = [f"-D{key}={value}" for key, value in TOKEN_ENV.items()]
    token_defs.append("-DP1_SENSOR_TOKEN_VALUE=0x735431")
    sensor = [
        "sensor_node/main.c", "sensor_node/p1_options.c",
        "sensor_node/p1_runtime.c", "sensor_node/sampler.c",
        "sensor_node/ringbuf.c", "sensor_node/fusion.c",
        "sensor_node/p1_sensor_logic.c", "sensor_node/p1_cpb.c",
        "sensor_node/p1_anomaly.c", "sensor_node/p1_cpa_sync.c",
        "sensor_node/p1_uplink_adapter.c", "sensor_node/p1_log.c",
        "sensor_node/uplink.c", "sensor_node/shared_state.c",
        "sensor_node/actuator.c", "sensor_node/watchdog.c",
        "sensor_node/cpa_test.c",
    ]
    run(qcc + token_defs + sensor + COMMON + ["-o", str(out / "sensor_node")],
        "latest-member-build.txt", cwd=stage)
    run(qcc + ["-DTLOG_CAPACITY=2048"] + token_defs + BROKER + COMMON +
        ["-o", str(out / "ipc_security_broker")],
        "latest-broker-build.txt", cwd=stage)
    run(qcc + ["broker/tests/member_probe_client.c", "common/crc32.c",
               "common/rt_util.c", "-o", str(out / "member_probe_client")],
        "member-probe-build.txt", cwd=stage)
    run(qcc + ["sensor_node/tests/test_anomaly_pulse_qnx.c",
               "sensor_node/p1_anomaly.c", "common/rt_util.c", "-o",
               str(out / "test_anomaly_pulse_qnx")],
        "p1-anomaly-test-build.txt", cwd=stage)
    for role in ("actuator", "cpa_test"):
        mismatch_define = f'-DP1_TEST_PRIORITY_MISMATCH_ROLE="{role}"'
        run(qcc + token_defs + ["-DP1_TEST_STARTUP_PRIORITY_MISMATCH",
                                mismatch_define] + sensor + COMMON +
            ["-o", str(out / f"sensor_node_failfast_{role}")],
            f"p1-failfast-{role}-build.txt", cwd=stage)

    env = os.environ.copy()
    env.update(TOKEN_ENV)
    built = subprocess.run(["make", "all"], cwd=stage, env=env,
                           capture_output=True, text=True)
    output = built.stdout + built.stderr
    (E / "full-make-all.txt").write_text(
        output + f"\nEXIT={built.returncode}\n", encoding="utf-8")
    p4_missing = ["telemetry/telemetry.c", "telemetry/bridge.c",
                  "telemetry/harness.c"]
    if built.returncode == 0 or not all(path in output for path in p4_missing):
        raise AssertionError("full production availability check did not isolate missing P4 sources")
    if any(f"sensor_node/{name}" in output for name in
           ("shared_state.c", "watchdog.c", "actuator.c", "cpa_test.c")):
        raise AssertionError("latest P2 production sources are still missing from staged build")
    return {"status": "BLOCKED_P4_ONLY", "missing_p4": p4_missing,
            "host_dashboard_present": (stage / "host/dashboard.py").exists(),
            "make_output": output}


def qnx_case(stage, case, mode, scenario, duration, broker_duration,
             subscriber=False):
    remote = "/tmp/p3-integration-phase8"
    tag = f"{case}-{mode}-{scenario}"
    script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_ACTUATOR=0x735432 FLOOD_TOKEN_TELEMETRY=0x735433 FLOOD_TOKEN_HARNESS=0x735439
{remote}/ipc_security_broker --duration={broker_duration} --log={remote}/{tag}-broker >/tmp/{tag}-broker.out 2>&1 & p=$!
s=0
trap 'test $s -eq 0 || kill -TERM $s 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
sleep 1
"""
    if subscriber:
        script += f"{remote}/member_probe_client event >/tmp/{tag}-subscriber.out 2>&1 & s=$!\nsleep 0.2\n"
    script += (f"{remote}/sensor_node --mode={mode} --duration={duration} "
               f"--seed=42 --scenario={scenario} --log={remote}/{tag}-sensor "
               f">/tmp/{tag}-sensor.out 2>&1\n")
    if subscriber:
        script += "wait $s\ns=0\ncat /tmp/" + tag + "-subscriber.out\n"
    script += ("wait $p\ntrap - EXIT\ncat /tmp/" + tag + "-sensor.out\n"
               "cat /tmp/" + tag + "-broker.out\n")
    output = run(SSH + [script], f"{tag}-qnx.txt", timeout=broker_duration + 35)
    if "BROKER_STOP result=0" not in output or "SHUTDOWN_OK" not in output:
        raise AssertionError(f"QNX integration shutdown failed: {tag}")
    if "terminal_failures=0 log_drops=0" not in output:
        raise AssertionError(f"broker terminal/log errors: {tag}")
    accepted = re.search(r"SECURITY_STATE accepted=(\d+) rejected=(\d+)", output)
    if not accepted or int(accepted.group(1)) == 0:
        raise AssertionError(f"no accepted P1 records: {tag}")
    for remote_file, local_file in [
        (f"{remote}/{tag}-broker/broker.csv", E / f"{tag}-broker.csv"),
        (f"{remote}/{tag}-sensor/sensor.csv", E / f"{tag}-sensor.csv"),
    ]:
        run(SCP + [f"{SSH[-1]}:{remote_file}", str(local_file)],
            f"{tag}-{Path(remote_file).name}-transfer.txt")
    if subscriber and "CASE real_P1_registered_notification" not in output:
        raise AssertionError("real P1 flash did not reach the registered subscriber")
    return output


def parse_stall_metrics(path):
    with Path(path).open(newline="", encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    samples = {int(row["seq"]): int(row["ts_ns"]) for row in rows
               if row["event"] == "SAMPLE"}
    gap_ns = samples[21] - samples[20]
    hb = next(row for row in rows if row["event"] == "HB_MISS" and
              row["note"] == "sampler")
    hb_ts = int(hb["ts_ns"])
    fail_safe = next(row for row in rows if row["event"] == "OUTPUT" and
                     row["module"] == "sensor" and int(row["ts_ns"]) >= hb_ts)
    reaction_ns = int(fail_safe["ts_ns"]) - hb_ts
    degraded_out = next(row for row in rows if row["event"] == "DEGRADED_OUT")
    recovered = any(row["event"] == "STATE" and row["module"] == "sensor" and
                    row["note"] == "heartbeats recovered" for row in rows)
    if gap_ns < 1000000000 or reaction_ns < 0 or not recovered:
        raise AssertionError("stall sampling gap, watchdog output, or recovery missing")
    data_age_ns = int(degraded_out["value1"])
    if data_age_ns < int(degraded_out["value2"]):
        raise AssertionError("DEGRADED_OUT data age is below the declared stale bound")
    return {"sample_seq_20_to_21_gap_ms": gap_ns / 1e6,
            "watchdog_hb_miss_to_first_actuator_output_ms": reaction_ns / 1e6,
            "degraded_out_data_age_ms": data_age_ns / 1e6,
            "degraded_out_stale_bound_ms": int(degraded_out["value2"]) / 1e6,
            "degraded_out_is_data_age_not_deadline_latency": True,
            "heartbeat_recovered": recovered}


def main():
    E.mkdir(parents=True, exist_ok=True)
    preserve(E)
    run(["git", "fetch", "--all", "--prune"], "latest-fetch.txt")
    candidate = git("rev-parse", "HEAD")
    p2 = git("rev-parse", "origin/p2-actuator")
    latest_main = git("rev-parse", "origin/main")
    p2_log = git("log", "-3", "--format=%H %s", p2)
    tag = f"candidate-{candidate[:12]}-p2-{p2[:12]}-{time.time_ns()}"
    stage = E / tag
    stage.parent.mkdir(parents=True, exist_ok=True)
    run(["git", "worktree", "add", "--detach", str(stage), candidate],
        "integration-worktree.txt")
    run(["git", "-C", str(stage), "checkout", p2, "--", *P2_FILES],
        "p2-production-overlay.txt")
    ownership = verify_ownership(candidate, p2, stage)
    (E / "source-revisions.json").write_text(json.dumps({
        "candidate_p1_p3_commit": candidate,
        "latest_origin_main_commit": latest_main,
        "latest_p2_commit": p2,
        "latest_p2_recent_commits": p2_log,
        "p2_owned_files": P2_FILES,
        "ownership_and_blob_checks": ownership,
        "test_tokens": "disposable local fixtures only",
    }, indent=2), encoding="utf-8")
    availability = compile_assembled(stage)
    (E / "integration-inventory.json").write_text(json.dumps({
        "source_revisions": json.loads((E / "source-revisions.json").read_text()),
        "full_build": availability,
        "member_sources_modified": False,
    }, indent=2), encoding="utf-8")

    remote = "/tmp/p3-integration-phase8"
    run(SSH + [f"mkdir -p {remote}"], "integration-prepare.txt")
    for name in ("sensor_node", "ipc_security_broker", "member_probe_client",
                 "test_anomaly_pulse_qnx", "sensor_node_failfast_actuator",
                 "sensor_node_failfast_cpa_test"):
        run(SCP + [str(stage / "build/common-v1" / name),
                   f"{SSH[-1]}:{remote}/{name}"], f"{name}-integration-transfer.txt")
    run(SSH + [f"chmod 700 {remote}/*"], "integration-chmod.txt")

    anomaly_test = run(SSH + [f"{remote}/test_anomaly_pulse_qnx"],
                       "p1-anomaly-test-qnx.txt")
    if "PASS anomaly pulse delivered to fake QNX broker" not in anomaly_test:
        raise AssertionError("P1 companion pulse/queue regression failed")
    rollback_script = f"""set -e
for role in actuator cpa_test; do
  set +e
  {remote}/sensor_node_failfast_$role --mode=resolution --duration=60 --seed=42 --scenario=cpa_controlled --log={remote}/failfast-$role >/tmp/p1-failfast-$role.out 2>&1
  result=$?
  set -e
  test $result -eq 1
  grep 'RUNTIME_FAIL errno=71' /tmp/p1-failfast-$role.out
  grep 'SHUTDOWN_OK' /tmp/p1-failfast-$role.out
  cat /tmp/p1-failfast-$role.out
done
"""
    rollback = run(SSH + [rollback_script], "p1-startup-rollback-qnx.txt")
    if rollback.count("RUNTIME_FAIL errno=71") != 2 or rollback.count("SHUTDOWN_OK") != 2:
        raise AssertionError("partial-startup rollback regression failed")

    scenarios = [
        ("normal", "resolution", "normal", 3, 8, False),
        ("flash", "resolution", "flash", 5, 10, True),
        ("baseline", "baseline", "normal", 3, 8, False),
        ("flood-rise", "resolution", "flood_rise", 52, 60, False),
        ("stall-sampler", "resolution", "stall_sampler", 10, 18, False),
    ]
    for case, mode, scenario, duration, broker_duration, subscriber in scenarios:
        qnx_case(stage, case, mode, scenario, duration, broker_duration,
                 subscriber)

    stall_csv = E / "stall-sampler-resolution-stall_sampler-sensor.csv"
    stall_metrics = parse_stall_metrics(stall_csv)
    (E / "stall-watchdog-metrics.json").write_text(
        json.dumps(stall_metrics, indent=2), encoding="utf-8")

    (E / "member-integration-summary.json").write_text(json.dumps({
        "candidate_p1_p3_commit": candidate,
        "latest_origin_main_commit": latest_main,
        "latest_p2_commit": p2,
        "scenarios": [item[0] for item in scenarios],
        "stall_metrics": stall_metrics,
        "full_build_status": availability["status"],
        "full_build_missing_p4": availability["missing_p4"],
        "production_tokens": "not present; fixture-only QNX checks",
        "p4_production_adoption": "pending; no production P4 module found",
    }, indent=2), encoding="utf-8")
    print("PASS P1/P2/P3 QNX compatibility regressions; full L3 remains P4/token gated")


if __name__ == "__main__":
    main()
