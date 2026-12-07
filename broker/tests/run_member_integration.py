"""Assemble candidate P1/P3 with the latest P2 production snapshot and run QNX SIL regressions."""
from run_security_tests import ROOT, SSH, SCP
from evidence import preserve
import atexit
import csv
import json
import os
from pathlib import Path
import re
import subprocess
import time

E = ROOT / "build/p3-verification/phase8"
REMOTE = f"/tmp/p3-integration-phase8-{time.time_ns()}"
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
P4_BUILD_FILES = ["telemetry/telemetry.c", "telemetry/bridge.c",
                  "telemetry/harness.c"]
P4_DASHBOARD = "host/dashboard.py"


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


def blob_or_none(ref, path, cwd=ROOT):
    result = subprocess.run(["git", "rev-parse", f"{ref}:{path}"], cwd=cwd,
                            capture_output=True, text=True)
    return result.stdout.strip() if result.returncode == 0 else None


def tree_paths(ref, cwd=ROOT):
    return git("ls-tree", "-r", "--name-only", ref, cwd=cwd).splitlines()


def latest_member_ref(prefix):
    refs = git("for-each-ref", "--format=%(refname:short)",
               "refs/remotes/origin").splitlines()
    matches = [ref for ref in refs if ref == f"origin/{prefix}" or
               ref.startswith(f"origin/{prefix}-") or
               ref.startswith(f"origin/{prefix}_")]
    if not matches:
        return None
    return max(matches, key=lambda ref: int(git("log", "-1", "--format=%ct",
                                                ref)))


def check_shared_conflicts(candidate, member, owned_paths):
    """Reject divergent edits to shared files; import only member-owned modules."""
    base = git("merge-base", candidate, member)
    candidate_paths = set(tree_paths(candidate))
    member_paths = set(tree_paths(member))
    owned = set(owned_paths)
    relevant = {p for p in candidate_paths & member_paths
                if p == "Makefile" or p.startswith(("common/", "broker/",
                                                      "sensor_node/"))}
    conflicts = []
    for path in sorted(relevant - owned):
        base_blob = blob_or_none(base, path)
        candidate_blob = blob_or_none(candidate, path)
        member_blob = blob_or_none(member, path)
        if (candidate_blob != base_blob and member_blob != base_blob and
                candidate_blob != member_blob):
            conflicts.append({"path": path, "base": base_blob,
                              "candidate": candidate_blob,
                              "member": member_blob})
    if conflicts:
        raise RuntimeError(f"divergent shared-file edits need review: {conflicts}")
    return {"merge_base": base, "checked_shared_file_count": len(relevant - owned),
            "divergent_conflicts": []}


def cleanup_worktree(stage):
    result = subprocess.run(["git", "worktree", "remove", "--force", str(stage)],
                            cwd=ROOT, capture_output=True, text=True)
    if result.returncode:
        print(f"WORKTREE_CLEANUP_WARNING path={stage} "
              f"detail={result.stderr.strip()}", flush=True)
    else:
        print(f"WORKTREE_CLEANED path={stage}", flush=True)


def hash_file(path, cwd):
    return git("hash-object", f"--path={path}", path, cwd=cwd)


def verify_ownership(candidate, p2, p4, p4_files, stage):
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
    if p4:
        for path in p4_files:
            expected = blob(p4, path)
            actual = hash_file(path, stage)
            if actual != expected:
                raise AssertionError(f"latest P4 production source mismatch: {path}")
            inventory[path] = {"owner": "latest-P4", "commit": p4,
                               "blob": expected}
    return inventory


def compile_assembled(stage):
    out_relative = Path("build/common-v1")
    out = stage / out_relative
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
    run(qcc + token_defs + sensor + COMMON +
        ["-o", str(out_relative / "sensor_node")],
        "latest-member-build.txt", cwd=stage)
    run(qcc + ["-DTLOG_CAPACITY=2048"] + token_defs + BROKER + COMMON +
        ["-o", str(out_relative / "ipc_security_broker")],
        "latest-broker-build.txt", cwd=stage)
    run(qcc + token_defs + ["broker/p3_monitor.c", "common/crc32.c",
                            "common/rt_util.c", "-o",
                            str(out_relative / "p3_monitor")],
        "p3-monitor-build.txt", cwd=stage)
    run(qcc + ["sensor_node/tests/test_anomaly_pulse_qnx.c",
               "sensor_node/p1_anomaly.c", "common/rt_util.c", "-o",
               str(out_relative / "test_anomaly_pulse_qnx")],
        "p1-anomaly-test-build.txt", cwd=stage)
    for role in ("actuator", "cpa_test"):
        mismatch_define = f'-DP1_TEST_PRIORITY_MISMATCH_ROLE="{role}"'
        run(qcc + token_defs + ["-DP1_TEST_STARTUP_PRIORITY_MISMATCH",
                                mismatch_define] + sensor + COMMON +
            ["-o", str(out_relative / f"sensor_node_failfast_{role}")],
            f"p1-failfast-{role}-build.txt", cwd=stage)

    env = os.environ.copy()
    env.update(TOKEN_ENV)
    try:
        built = subprocess.run(["make", "all"], cwd=stage, env=env,
                               capture_output=True, text=True, timeout=90)
        output = built.stdout + built.stderr
        make_all_exit = built.returncode
    except subprocess.TimeoutExpired as error:
        output = ((error.stdout or "") + (error.stderr or "") +
                  "\nmake all timed out after 90 seconds\n")
        make_all_exit = None
    (E / "full-make-all.txt").write_text(
        output + f"\nEXIT={make_all_exit}\n", encoding="utf-8")
    missing = [path for path in P4_BUILD_FILES if not (stage / path).is_file()]
    dashboard_present = (stage / P4_DASHBOARD).is_file()
    missing_member_files = [path for path in
                            [*P1_FILES, *P2_FILES, *BROKER, *COMMON]
                            if not (stage / path).is_file()]
    if missing_member_files:
        status = "BLOCKED"
        reason = "required P1/P2/P3 build input is unavailable"
    elif make_all_exit == 0 and dashboard_present:
        status = "PASS"
        reason = "production build and dashboard sources are present"
    elif make_all_exit == 0:
        status = "BLOCKED"
        reason = "production binaries build but the host dashboard is unavailable"
    elif (make_all_exit is not None and missing and
          not missing_member_files and
          "Production sources missing:" in output):
        status = "BLOCKED"
        reason = "P4 production sources referenced by Makefile are unavailable"
    else:
        status = "FAIL"
        reason = "required sources are present but make all did not pass"
    make_all_status = ("PASS" if make_all_exit == 0 else
                       "BLOCKED" if status == "BLOCKED" else "FAIL")
    return {"status": status, "make_all_status": make_all_status,
            "make_all_exit_code": make_all_exit,
            "missing_p4_build_files": missing,
            "missing_required_member_files": missing_member_files,
            "host_dashboard_present": dashboard_present,
            "reason": reason, "make_output": output}


def qnx_case(stage, case, mode, scenario, duration, broker_duration,
             subscriber=False, manual_ack=False, fault_range_pct=0):
    remote = REMOTE
    tag = f"{case}-{mode}-{scenario}"
    script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_ACTUATOR=0x735432 FLOOD_TOKEN_TELEMETRY=0x735433 FLOOD_TOKEN_HARNESS=0x735439
{remote}/ipc_security_broker --duration={broker_duration} --log={remote}/{tag}-broker >/tmp/{tag}-broker.out 2>&1 & p=$!
m=0
trap 'test $m -eq 0 || kill -TERM $m 2>/dev/null || true; kill -TERM $p 2>/dev/null || true' EXIT
ready=0
i=0
while [ $i -lt 300 ]; do
  if grep -q '^BROKER_READY ' /tmp/{tag}-broker.out; then ready=1; break; fi
  kill -0 $p 2>/dev/null || {{ cat /tmp/{tag}-broker.out; exit 1; }}
  i=$((i+1)); sleep 0.01
done
test $ready -eq 1
"""
    if subscriber:
        script += f"""{remote}/p3_monitor --duration={duration + 2} --interval-ms=250 >/tmp/{tag}-monitor.out 2>&1 & m=$!
i=0
while ! grep -q '^BROKER_STATUS=CONNECTED ' /tmp/{tag}-monitor.out; do
  kill -0 $m 2>/dev/null || {{ cat /tmp/{tag}-monitor.out; exit 1; }}
  test $i -lt 300 || {{ echo 'P3 monitor readiness timeout'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
"""
    fault_option = f" --fault-range-pct={fault_range_pct}" if fault_range_pct else ""
    sensor_command = (f"{remote}/sensor_node --mode={mode} --duration={duration} "
                      f"--seed=42 --scenario={scenario}{fault_option} "
                      f"--log={remote}/{tag}-sensor")
    if manual_ack:
        script += ("(sleep 2; echo ack) | " + sensor_command +
                   f" >/tmp/{tag}-sensor.out 2>&1\n")
    else:
        script += sensor_command + f" >/tmp/{tag}-sensor.out 2>&1\n"
    if subscriber:
        script += ("wait $m\nm=0\ncat /tmp/" + tag + "-monitor.out\n")
    script += ("wait $p\ntrap - EXIT\ncat /tmp/" + tag + "-sensor.out\n"
               "cat /tmp/" + tag + "-broker.out\n")
    output = run(SSH + [script], f"{tag}-qnx.txt", timeout=broker_duration + 35)
    if "BROKER_STOP result=0" not in output or "SHUTDOWN_OK" not in output:
        raise AssertionError(f"QNX integration shutdown failed: {tag}")
    if "terminal_failures=0 log_drops=0" not in output:
        raise AssertionError(f"broker terminal/log errors: {tag}")
    accepted = re.search(r"SECURITY_STATE accepted=(\d+) rejected=(\d+)", output)
    if not accepted:
        raise AssertionError(f"broker state summary missing: {tag}")
    if fault_range_pct:
        rejected_count = int(accepted.group(2))
        codes = dict(re.findall(r"code([1-8])=(\d+)", output))
        uplink = re.search(r"UPLINK_SUMMARY sent=(\d+) accepted=(\d+) rejected=(\d+)", output)
        if (int(accepted.group(1)) != 0 or rejected_count == 0 or
                int(codes.get("7", "0")) != rejected_count or not uplink or
                int(uplink.group(1)) != rejected_count or
                int(uplink.group(2)) != 0 or int(uplink.group(3)) != rejected_count):
            raise AssertionError(f"P1 injected range faults did not map exactly to broker E_RANGE: {tag}")
    elif int(accepted.group(1)) == 0:
        raise AssertionError(f"no accepted P1 records: {tag}")
    for remote_file, local_file in [
        (f"{remote}/{tag}-broker/broker.csv", E / f"{tag}-broker.csv"),
        (f"{remote}/{tag}-sensor/sensor.csv", E / f"{tag}-sensor.csv"),
    ]:
        run(SCP + [f"{SSH[-1]}:{remote_file}", str(local_file)],
            f"{tag}-{Path(remote_file).name}-transfer.txt")
    if subscriber and "MONITOR_EVENT code=PULSE_ANOMALY water_level_mm=" not in output:
        raise AssertionError("real P1 flash did not reach the P3 monitor subscription")
    if subscriber:
        required_monitor = [
            "MONITOR_SNAPSHOT status=FRESH", "water_level_mm=",
            "rainfall_um_h=", "flow_mlps=", "temperature_c=",
            "humidity_pct=", "risk=", "quality=",
            "MONITOR_EVENT code=PULSE_ANOMALY water_level_mm=",
            "rejections=[E_VERSION:", "transport_errors=0",
            "P3_MONITOR_STOP transport_errors=0",
        ]
        missing_monitor = [item for item in required_monitor if item not in output]
        if missing_monitor:
            raise AssertionError(
                "P3 diagnostic monitor did not demonstrate actual P1 data/event: "
                f"{missing_monitor}")
    sensor_csv = E / f"{tag}-sensor.csv"
    with sensor_csv.open(newline="", encoding="utf-8") as stream:
        sensor_rows = list(csv.DictReader(stream))
    range_metrics = None
    if fault_range_pct:
        samples = [row for row in sensor_rows if row["event"] == "SAMPLE"]
        if not samples or any(int(row["value1"]) != 11000 or
                              "quality=0x0002" not in row["note"]
                              for row in samples):
            raise AssertionError("P1 did not produce the expected flagged 11000 mm records")
        range_metrics = {
            "sample_count": len(samples),
            "all_samples_level_mm": 11000,
            "all_samples_quality": "out-of-range bit (0x0002)",
            "broker_E_RANGE_rejections": int(accepted.group(2)),
            "status": "PASS",
        }
        (E / "range-11000-acceptance.json").write_text(
            json.dumps(range_metrics, indent=2), encoding="utf-8")
    flood_rise_metrics = None
    if scenario == "flood_rise":
        broker_csv = E / f"{tag}-broker.csv"
        with broker_csv.open(newline="", encoding="utf-8") as stream:
            broker_rows = list(csv.DictReader(stream))
        sample_sequences = {
            int(row["seq"]) for row in sensor_rows if row["event"] == "SAMPLE"
        }
        uplink_ack_sequences = {
            int(row["seq"]) for row in sensor_rows
            if row["event"] == "MSG_OK" and row["thread"] == "uplink"
            and int(row["value1"]) == 0
        }
        broker_ack_sequences = {
            int(row["seq"]) for row in broker_rows
            if row["event"] == "MSG_OK" and int(row["value2"]) == 0
            and "src=1 " in row["note"]
        }
        required_prefix = set(range(1, 521))
        missing_prefix = sorted(required_prefix - broker_ack_sequences)
        flood_rise_metrics = {
            "scenario_duration_seconds": duration,
            "sample_count": len(sample_sequences),
            "uplink_ack_count": len(uplink_ack_sequences),
            "broker_sensor_ack_count": len(broker_ack_sequences),
            "required_sequence_prefix": "1..520",
            "missing_required_sequences": missing_prefix,
            "status": "PASS" if not missing_prefix else "FAIL",
        }
        (E / "flood-rise-prefix-acceptance.json").write_text(
            json.dumps(flood_rise_metrics, indent=2), encoding="utf-8")
        if missing_prefix:
            raise AssertionError(
                f"flood-rise did not deliver every required sequence 1..520: "
                f"{missing_prefix[:10]}")
    if manual_ack and not any(
            row["event"] == "OUTPUT" and row["thread"] == "actuator" and
            int(row["value2"]) == -1 for row in sensor_rows):
        raise AssertionError("manual acknowledgement did not produce the expected actuator wake")
    if scenario == "cpa_controlled" and not any(
            row["event"] == "CPA_TRIGGER" for row in sensor_rows):
        raise AssertionError("actual P2 CP-A controlled handshake did not trigger")
    return range_metrics if fault_range_pct else flood_rise_metrics


def run_p1_broker_restart_reconnect():
    remote = REMOTE
    script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_ACTUATOR=0x735432 FLOOD_TOKEN_TELEMETRY=0x735433 FLOOD_TOKEN_HARNESS=0x735439
{remote}/ipc_security_broker --duration=3 --log={remote}/p1-reconnect-broker1 >/tmp/p1-reconnect-broker1.out 2>&1 & b=$!
i=0
while ! grep -q '^BROKER_READY ' /tmp/p1-reconnect-broker1.out; do
  kill -0 $b 2>/dev/null || {{ cat /tmp/p1-reconnect-broker1.out; exit 1; }}
  test $i -lt 300 || {{ echo 'broker1 readiness timeout'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
{remote}/sensor_node --mode=resolution --duration=10 --seed=42 --scenario=normal --log={remote}/p1-reconnect-sensor >/tmp/p1-reconnect-sensor.out 2>&1 & s=$!
wait $b
{remote}/ipc_security_broker --duration=10 --log={remote}/p1-reconnect-broker2 >/tmp/p1-reconnect-broker2.out 2>&1 & b=$!
i=0
while ! grep -q '^BROKER_READY ' /tmp/p1-reconnect-broker2.out; do
  kill -0 $b 2>/dev/null || {{ cat /tmp/p1-reconnect-broker2.out; exit 1; }}
  test $i -lt 300 || {{ echo 'broker2 readiness timeout'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
wait $s
wait $b
cat /tmp/p1-reconnect-sensor.out
cat /tmp/p1-reconnect-broker1.out
cat /tmp/p1-reconnect-broker2.out
"""
    output = run(SSH + [script], "p1-broker-restart-reconnect-qnx.txt",
                 timeout=35)
    broker_states = [tuple(map(int, match)) for match in re.findall(
        r"SECURITY_STATE accepted=(\d+) rejected=(\d+)", output)]
    sensor_csv = E / "p1-reconnect-sensor.csv"
    run(SCP + [f"{SSH[-1]}:{remote}/p1-reconnect-sensor/sensor.csv",
               str(sensor_csv)], "p1-reconnect-sensor-transfer.txt")
    with sensor_csv.open(newline="", encoding="utf-8") as stream:
        rows = list(csv.DictReader(stream))
    reconnects = sum(row["event"] == "RECONNECT" for row in rows)
    disconnects = sum(row["event"] == "DISCONNECT" for row in rows)
    if (len(broker_states) != 2 or broker_states[0][0] == 0 or
            broker_states[1][0] == 0 or reconnects < 2 or disconnects == 0 or
            "SHUTDOWN_OK" not in output):
        raise AssertionError("P1 did not reconnect and deliver after broker restart")
    return {"broker_generations": broker_states, "p1_reconnect_events": reconnects,
            "p1_disconnect_events": disconnects}


def run_p1_replay_and_coordinated_restart():
    remote = REMOTE
    script = f"""set -e
export FLOOD_TOKEN_SENSOR=0x735431 FLOOD_TOKEN_ACTUATOR=0x735432 FLOOD_TOKEN_TELEMETRY=0x735433 FLOOD_TOKEN_HARNESS=0x735439
{remote}/ipc_security_broker --duration=12 --log={remote}/p1-replay-broker1 >/tmp/p1-replay-broker1.out 2>&1 & b=$!
i=0
while ! grep -q '^BROKER_READY ' /tmp/p1-replay-broker1.out; do
  kill -0 $b 2>/dev/null || {{ cat /tmp/p1-replay-broker1.out; exit 1; }}
  test $i -lt 300 || {{ echo 'replay broker readiness timeout'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
{remote}/sensor_node --mode=resolution --duration=3 --seed=42 --scenario=normal --log={remote}/p1-replay-first >/tmp/p1-replay-first.out 2>&1
{remote}/sensor_node --mode=resolution --duration=3 --seed=42 --scenario=normal --log={remote}/p1-replay-second >/tmp/p1-replay-second.out 2>&1
kill -TERM $b
wait $b
{remote}/ipc_security_broker --duration=6 --log={remote}/p1-replay-broker2 >/tmp/p1-replay-broker2.out 2>&1 & b=$!
i=0
while ! grep -q '^BROKER_READY ' /tmp/p1-replay-broker2.out; do
  kill -0 $b 2>/dev/null || {{ cat /tmp/p1-replay-broker2.out; exit 1; }}
  test $i -lt 300 || {{ echo 'coordinated broker readiness timeout'; exit 1; }}
  i=$((i+1)); sleep 0.01
done
{remote}/sensor_node --mode=resolution --duration=3 --seed=42 --scenario=normal --log={remote}/p1-replay-coordinated >/tmp/p1-replay-coordinated.out 2>&1
wait $b
cat /tmp/p1-replay-first.out
cat /tmp/p1-replay-second.out
cat /tmp/p1-replay-coordinated.out
cat /tmp/p1-replay-broker1.out
cat /tmp/p1-replay-broker2.out
"""
    output = run(SSH + [script], "p1-replay-coordinated-restart-qnx.txt",
                 timeout=40)
    summaries = [tuple(map(int, match)) for match in re.findall(
        r"UPLINK_SUMMARY sent=(\d+) accepted=(\d+) rejected=(\d+) replayed=(\d+)",
        output)]
    if (len(summaries) != 3 or summaries[0][1] == 0 or
            summaries[1][3] == 0 or summaries[2][1] == 0 or
            output.count("BROKER_STOP result=0") != 2):
        raise AssertionError("replay rejection or coordinated broker restart behavior failed")
    return {"p1_uplink_runs": summaries,
            "same_broker_restart_rejected_replays": summaries[1][3],
            "fresh_coordinated_broker_accepted": summaries[2][1]}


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
    p4_ref = latest_member_ref("p4")
    p2_log = git("log", "-3", "--format=%H %s", p2)
    p4_files = []
    p4_log = None
    if p4_ref:
        p4_files = [path for path in tree_paths(p4_ref)
                    if path.startswith("telemetry/") or path.startswith("host/")]
        p4_log = git("log", "-3", "--format=%H %s", p4_ref)
    # The candidate must contain the exact P1 source already merged to main.
    p1_hashes = {}
    for path in P1_FILES:
        main_blob = blob(latest_main, path)
        candidate_blob = blob(candidate, path)
        if candidate_blob != main_blob:
            raise RuntimeError(f"candidate P1 source differs from latest main: {path}")
        p1_hashes[path] = main_blob
    conflict_checks = {
        "p2": check_shared_conflicts(candidate, p2, P2_FILES),
        "p4": check_shared_conflicts(candidate, p4_ref, p4_files)
               if p4_ref else None,
    }
    p4_tag = p4_ref.replace('/', '_') if p4_ref else "unavailable"
    tag = (f"p1-{latest_main[:8]}-p3-{candidate[:8]}-p2-{p2[:8]}-"
           f"p4-{p4_tag}-"
           f"{time.time_ns()}")
    stage = E / tag
    stage.parent.mkdir(parents=True, exist_ok=True)
    run(["git", "worktree", "add", "--detach", str(stage), candidate],
        "integration-worktree.txt")
    atexit.register(cleanup_worktree, stage)
    run(["git", "-C", str(stage), "checkout", p2, "--", *P2_FILES],
        "p2-production-overlay.txt")
    if p4_ref and p4_files:
        run(["git", "-C", str(stage), "checkout", p4_ref, "--", *p4_files],
            "p4-production-overlay.txt")
    ownership = verify_ownership(candidate, p2, p4_ref, p4_files, stage)
    (E / "source-revisions.json").write_text(json.dumps({
        "latest_origin_main_commit": latest_main,
        "p1_file_blobs": p1_hashes,
        "p3_candidate_commit": candidate,
        "p2_commit": p2,
        "latest_p2_recent_commits": p2_log,
        "p4_ref": p4_ref,
        "p4_commit": git("rev-parse", p4_ref) if p4_ref else None,
        "latest_p4_recent_commits": p4_log,
        "p4_selected_owned_files": p4_files,
        "member_shared_file_conflict_checks": conflict_checks,
        "p2_owned_files": P2_FILES,
        "ownership_and_blob_checks": ownership,
        "isolated_remote_root": REMOTE,
        "test_tokens": "disposable local fixtures only",
    }, indent=2), encoding="utf-8")
    availability = compile_assembled(stage)
    (E / "integration-inventory.json").write_text(json.dumps({
        "source_revisions": json.loads((E / "source-revisions.json").read_text()),
        "full_build": availability,
        "member_sources_modified": False,
    }, indent=2), encoding="utf-8")

    remote = REMOTE
    run(SSH + [f"mkdir -p {remote}"], "integration-prepare.txt")
    for name in ("sensor_node", "ipc_security_broker", "p3_monitor",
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
    if rollback.count("RUNTIME_FAIL errno=71") < 2 or rollback.count("SHUTDOWN_OK") < 2:
        raise AssertionError("partial-startup rollback regression failed")

    scenarios = [
        ("normal", "resolution", "normal", 3, 8, False),
        ("flash", "resolution", "flash", 5, 10, True),
        ("manual-ack", "resolution", "flash", 5, 10, False, True),
        ("cpa-controlled", "resolution", "cpa_controlled", 3, 8, False),
        ("baseline", "baseline", "normal", 3, 8, False),
        # The 52nd sample lands on the 52 s shutdown boundary. Leave one
        # sampling period of drain time so required sequences reach the broker.
        ("flood-rise", "resolution", "flood_rise", 53, 60, False),
        ("stall-sampler", "resolution", "stall_sampler", 10, 18, False),
    ]
    flood_rise_metrics = None
    range_metrics = None
    scenarios.append(("range-11000", "resolution", "normal", 3, 8,
                      False, False, 100))
    for values in scenarios:
        case, mode, scenario, duration, broker_duration, subscriber = values[:6]
        manual_ack = values[6] if len(values) == 7 else False
        fault_range_pct = values[7] if len(values) == 8 else 0
        scenario_result = qnx_case(stage, case, mode, scenario, duration,
                                   broker_duration, subscriber, manual_ack,
                                   fault_range_pct)
        if case == "flood-rise":
            flood_rise_metrics = scenario_result
        elif case == "range-11000":
            range_metrics = scenario_result

    reconnect_metrics = run_p1_broker_restart_reconnect()
    replay_metrics = run_p1_replay_and_coordinated_restart()

    stall_csv = E / "stall-sampler-resolution-stall_sampler-sensor.csv"
    stall_metrics = parse_stall_metrics(stall_csv)
    (E / "stall-watchdog-metrics.json").write_text(
        json.dumps(stall_metrics, indent=2), encoding="utf-8")

    (E / "member-integration-summary.json").write_text(json.dumps({
        "tested_origin_main_commit": latest_main,
        "p3_candidate_commit": candidate,
        "p2_commit": p2,
        "p4_commit": git("rev-parse", p4_ref) if p4_ref else None,
        "scenarios": [item[0] for item in scenarios],
        "flood_rise_prefix": flood_rise_metrics,
        "range_11000": range_metrics,
        "broker_restart_reconnect": reconnect_metrics,
        "replay_and_coordinated_restart": replay_metrics,
        "stall_metrics": stall_metrics,
        "full_build_status": availability["status"],
        "make_all_status": availability["make_all_status"],
        "full_build_reason": availability["reason"],
        "full_build_missing_p4": availability["missing_p4_build_files"],
        "p4_production_sources_available": bool(p4_ref and p4_files),
        "production_tokens": "not present; fixture-only QNX checks",
        "p4_production_adoption": (
            "pending owner confirmation; production sources available, "
            "but full build/integration has not passed"
            if p4_ref and p4_files else
            "pending; no production P4 module found"
        ),
    }, indent=2), encoding="utf-8")
    if availability["status"] == "PASS":
        print("PASS P1/P2/P3 QNX compatibility regressions and complete production build")
    else:
        print("PASS available P1/P2/P3 QNX regressions; "
              f"production make all {availability['make_all_status']}; "
              "see integration-inventory.json for the blocker and P4 status")


if __name__ == "__main__":
    main()
