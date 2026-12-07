#!/usr/bin/env python3
"""Summarize QNX CSV runs and create CP-A/CP-B latency box plots."""

from __future__ import annotations

import argparse
import json
import math
import statistics
import sys
from collections import Counter
from pathlib import Path
from typing import Any

import pandas as pd


REJECT_CODES = {
    -1: "E_VERSION", -2: "E_LEN", -3: "E_CRC", -4: "E_TOKEN",
    -5: "E_REPLAY", -6: "E_STALE", -7: "E_RANGE", -8: "E_POLICY"
}


def percentile(values: list[float], percent: float) -> float | None:
    if not values:
        return None
    ordered = sorted(values)
    position = (len(ordered) - 1) * percent / 100.0
    lower = math.floor(position)
    upper = math.ceil(position)
    if lower == upper:
        return ordered[lower]
    fraction = position - lower
    return ordered[lower] * (1.0 - fraction) + ordered[upper] * fraction


def read_run_info(run_dir: Path) -> dict[str, str]:
    result: dict[str, str] = {}
    path = run_dir / "run_info.txt"
    if not path.exists():
        return result
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if "=" in line:
            key, value = line.split("=", 1)
            result[key.strip().lower()] = value.strip()
    return result


def read_events(run_dir: Path) -> list[dict[str, Any]]:
    events: list[dict[str, Any]] = []
    for path in sorted(run_dir.rglob("*.csv")):
        try:
            frame = pd.read_csv(path, encoding="utf-8-sig", dtype=str,
                                keep_default_na=False, on_bad_lines="warn")
            for row in frame.to_dict(orient="records"):
                try:
                    row["ts_ns"] = int(row.get("ts_ns", "0"))
                    row["seq"] = int(row.get("seq", "0"))
                    row["value1"] = int(row.get("value1", "0"))
                    row["value2"] = int(row.get("value2", "0"))
                except (TypeError, ValueError):
                    continue
                row["_file"] = path.name
                events.append(row)
        except (OSError, pd.errors.ParserError, pd.errors.EmptyDataError) as exc:
            print(f"warning: cannot read {path}: {exc}", file=sys.stderr)
    return events


def run_start_ns(events: list[dict[str, Any]]) -> int | None:
    starts = [event["ts_ns"] for event in events if event.get("event") == "RUN_START"]
    return min(starts) if starts else None


def summarize_run(run_dir: Path, warmup_override: float | None) -> dict[str, Any]:
    info = read_run_info(run_dir)
    events = read_events(run_dir)
    start = run_start_ns(events)
    warmup = warmup_override if warmup_override is not None else float(info.get("warmup_s", "0") or 0)
    cutoff = start + int(warmup * 1_000_000_000) if start is not None else None
    measured = [event for event in events if cutoff is None or event["ts_ns"] >= cutoff]

    samples: dict[int, int] = {}
    cpa_triggers: dict[int, int] = {}
    actuator_outputs: list[dict[str, Any]] = []
    for event in measured:
        if event.get("event") == "SAMPLE":
            samples[event["seq"]] = event["ts_ns"]
        elif event.get("event") == "CPA_TRIGGER":
            cpa_triggers[event["seq"]] = event["ts_ns"]
        elif (event.get("event") == "OUTPUT" and
              event.get("thread", "").lower() == "actuator"):
            actuator_outputs.append(event)
    is_cpa = info.get("scenario") == "cpa_controlled"
    cpa_skipped_trials = sum(event.get("event") == "TRIAL_SKIP"
                             for event in measured)
    # P2's agreed CP-A contract stores latency_ns directly in OUTPUT.value2;
    # OUTPUT.seq is a trial id and must never be joined to SAMPLE.seq.
    if is_cpa:
        cp_a_outputs = [event for event in actuator_outputs
                        if event["seq"] in cpa_triggers and event["value2"] >= 0]
        latency_ms = [event["value2"] / 1_000_000.0
                      for event in cp_a_outputs]
        unmatched_outputs = max(0, len(cpa_triggers) - len(cp_a_outputs))
    else:
        # DEGRADED_OUT is watchdog data-age telemetry, not actuator latency.
        # Also keep DEGRADED fail-safe outputs in their own reaction metric.
        normal_outputs = [event for event in actuator_outputs
                          if event["value1"] != 4 and event["value2"] >= 0]
        outputs_by_seq = {event["seq"]: event for event in normal_outputs}
        latency_ms = [
            (outputs_by_seq[sequence]["ts_ns"] - sample_ts) / 1_000_000.0
            for sequence, sample_ts in samples.items()
            if sequence in outputs_by_seq and
            outputs_by_seq[sequence]["ts_ns"] >= sample_ts
        ]
        unmatched_outputs = max(0, len(normal_outputs) - len(latency_ms))

    sampler_misses = [
        event for event in measured
        if event.get("event") == "HB_MISS" and
        event.get("note", "").strip().lower() == "sampler"
    ]
    degraded_out_rows = [event for event in measured
                         if event.get("event") == "DEGRADED_OUT"]
    degraded_data_age_ms = [event["value1"] / 1_000_000.0
                            for event in degraded_out_rows if event["value1"] >= 0]
    degraded_stale_bounds_ms = [event["value2"] / 1_000_000.0
                                for event in degraded_out_rows if event["value2"] >= 0]
    output_timestamps = sorted(
        event["ts_ns"] for event in actuator_outputs
        if event.get("module", "").lower() == "sensor"
    )
    fail_safe_reactions_ms: list[float] = []
    for miss in sampler_misses:
        next_output = next((ts for ts in output_timestamps if ts >= miss["ts_ns"]), None)
        if next_output is not None:
            fail_safe_reactions_ms.append(
                (next_output - miss["ts_ns"]) / 1_000_000.0)
    deadline_events = sum(event.get("event") == "DEADLINE_MISS" for event in measured)
    race_count = sum(event.get("event") == "RACE_DETECTED" for event in measured)
    reject_counts: Counter[str] = Counter()
    broker_accepted = None
    broker_rejected = None
    for event in measured:
        if event.get("event") == "BROKER_STATS":
            broker_accepted = event["value1"]
            broker_rejected = event["value2"]
            note = event.get("note", "")
            if note.startswith("codes="):
                try:
                    code_values = [int(value, 16) for value in note[6:].split(",")]
                except ValueError:
                    code_values = []
                if len(code_values) == 8:
                    reject_counts = Counter({
                        REJECT_CODES[-index - 1]: count
                        for index, count in enumerate(code_values) if count
                    })
    for event in measured:
        if reject_counts:
            break
        if event.get("event") == "MSG_REJ":
            code = event["value2"]
            reject_counts[REJECT_CODES.get(code, f"status_{code}")] += 1
        elif event.get("event") == "FAULT_CASE" and event["value2"] < 0:
            reject_counts[REJECT_CODES.get(event["value2"], f"status_{event['value2']}")] += 1

    queue_high_water = None
    queue_drops = None
    for event in measured:
        if event.get("event") == "QUEUE_FINAL":
            queue_high_water = event["value1"]
            queue_drops = event["value2"]

    return {
        "run_id": run_dir.name,
        "path": str(run_dir),
        "mode": info.get("mode", "unknown"),
        "scenario": info.get("scenario", "unknown"),
        "warmup_s": warmup,
        "sample_count": len(cpa_triggers) if is_cpa else len(samples),
        "cpa_trigger_count": len(cpa_triggers),
        "cpa_skipped_trials": cpa_skipped_trials,
        "matched_outputs": len(latency_ms),
        "unmatched_outputs": unmatched_outputs,
        "latency_min_ms": min(latency_ms) if latency_ms else None,
        "latency_mean_ms": statistics.fmean(latency_ms) if latency_ms else None,
        "latency_p95_ms": percentile(latency_ms, 95),
        "latency_p99_ms": percentile(latency_ms, 99),
        "latency_max_ms": max(latency_ms) if latency_ms else None,
        "deadline_miss_events": deadline_events,
        "latency_over_20ms": sum(value > 20.0 for value in latency_ms),
        "degraded_out_events": len(degraded_out_rows),
        "degraded_data_age_mean_ms": statistics.fmean(degraded_data_age_ms)
        if degraded_data_age_ms else None,
        "degraded_data_age_max_ms": max(degraded_data_age_ms)
        if degraded_data_age_ms else None,
        "degraded_stale_bound_ms": max(degraded_stale_bounds_ms)
        if degraded_stale_bounds_ms else None,
        "sampler_hb_miss_events": len(sampler_misses),
        "matched_fail_safe_reactions": len(fail_safe_reactions_ms),
        "unmatched_fail_safe_reactions": max(
            0, len(sampler_misses) - len(fail_safe_reactions_ms)),
        "watchdog_to_output_min_ms": min(fail_safe_reactions_ms)
        if fail_safe_reactions_ms else None,
        "watchdog_to_output_mean_ms": statistics.fmean(fail_safe_reactions_ms)
        if fail_safe_reactions_ms else None,
        "watchdog_to_output_max_ms": max(fail_safe_reactions_ms)
        if fail_safe_reactions_ms else None,
        "race_detected": race_count,
        "broker_accepted": broker_accepted,
        "broker_rejected": broker_rejected,
        "reject_codes": dict(sorted(reject_counts.items())),
        "queue_high_water": queue_high_water,
        "queue_drops": queue_drops,
        "latencies_ms": latency_ms,
        "fail_safe_reactions_ms": fail_safe_reactions_ms,
        "trace_files": [str(path.relative_to(run_dir)) for path in run_dir.rglob("*.kev")],
    }


def write_summary(output_dir: Path, summaries: list[dict[str, Any]]) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_rows = [{key: value for key, value in item.items() if key != "latencies_ms"}
                 for item in summaries]
    (output_dir / "analysis_summary.json").write_text(
        json.dumps(json_rows, indent=2), encoding="utf-8")
    columns = [
        "run_id", "mode", "scenario", "sample_count", "cpa_skipped_trials",
        "matched_outputs",
        "unmatched_outputs", "latency_min_ms", "latency_mean_ms",
        "latency_p95_ms", "latency_p99_ms", "latency_max_ms",
        "deadline_miss_events", "latency_over_20ms", "degraded_out_events",
        "degraded_data_age_mean_ms", "degraded_data_age_max_ms",
        "degraded_stale_bound_ms",
        "sampler_hb_miss_events", "matched_fail_safe_reactions",
        "unmatched_fail_safe_reactions", "watchdog_to_output_min_ms",
        "watchdog_to_output_mean_ms", "watchdog_to_output_max_ms", "race_detected",
        "broker_accepted", "broker_rejected", "queue_high_water", "queue_drops"
    ]
    with (output_dir / "analysis_summary.csv").open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=columns)
        writer.writeheader()
        writer.writerows({key: item.get(key) for key in columns} for item in summaries)


def create_plots(output_dir: Path, summaries: list[dict[str, Any]]) -> bool:
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        return False

    groups = (
        ("CP-A", {"baseline", "pi_only", "resolution"}, "cpa_controlled"),
        ("CP-B", {"baseline", "resolution"}, "flood_rise"),
    )
    for name, modes, scenario in groups:
        selected = [item for item in summaries if item["mode"] in modes and
                    item["scenario"] == scenario and item["latencies_ms"]]
        if not selected:
            continue
        by_mode: dict[str, list[float]] = {mode: [] for mode in modes}
        for item in selected:
            by_mode[item["mode"]].extend(item["latencies_ms"])
        labels = [mode for mode in ("baseline", "pi_only", "resolution")
                  if mode in by_mode and by_mode[mode]]
        fig, axis = plt.subplots(figsize=(8, 5))
        axis.boxplot([by_mode[mode] for mode in labels], labels=labels,
                     showmeans=True, showfliers=True)
        axis.axhline(20.0, color="red", linestyle="--", linewidth=1,
                     label="20 ms deadline")
        latency_name = "trigger-to-output" if name == "CP-A" else "sample-to-output"
        axis.set_title(f"{name} observed {latency_name} latency")
        axis.set_ylabel("Latency (ms)")
        axis.grid(axis="y", alpha=0.25)
        axis.legend()
        fig.tight_layout()
        fig.savefig(output_dir / f"{name.lower()}_latency_boxplot.png", dpi=160)
        plt.close(fig)
    return True


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runs", nargs="+", type=Path,
                        help="one or more run directories, or a parent logs directory")
    parser.add_argument("--output", type=Path, default=Path("analysis"),
                        help="output directory (default: ./analysis)")
    parser.add_argument("--warmup", type=float, default=None,
                        help="override per-run warm-up seconds")
    return parser.parse_args()


def discover_runs(paths: list[Path]) -> list[Path]:
    result: set[Path] = set()
    for path in paths:
        if not path.exists():
            raise FileNotFoundError(path)
        if path.is_dir() and (path / "run_info.txt").exists():
            result.add(path)
        elif path.is_dir():
            result.update(candidate.parent for candidate in path.rglob("run_info.txt"))
    return sorted(result)


def main() -> int:
    args = parse_args()
    try:
        run_dirs = discover_runs(args.runs)
    except OSError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    if not run_dirs:
        print("No run directories found. Each run needs run_info.txt and CSV logs.",
              file=sys.stderr)
        return 2
    summaries = [summarize_run(path, args.warmup) for path in run_dirs]
    write_summary(args.output, summaries)
    has_plots = create_plots(args.output, summaries)
    for item in summaries:
        print(f"{item['run_id']} mode={item['mode']} scenario={item['scenario']} "
              f"samples={item['sample_count']} matched={item['matched_outputs']} "
              f"cpa_skipped={item['cpa_skipped_trials']} "
              f"latency[min/mean/p95/p99/max]={item['latency_min_ms']}/"
              f"{item['latency_mean_ms']}/{item['latency_p95_ms']}/"
              f"{item['latency_p99_ms']}/{item['latency_max_ms']} ms "
              f"deadline_misses={item['deadline_miss_events']} "
              f"watchdog_to_output[min/mean/max]={item['watchdog_to_output_min_ms']}/"
              f"{item['watchdog_to_output_mean_ms']}/{item['watchdog_to_output_max_ms']} ms "
              f"(matched={item['matched_fail_safe_reactions']}/"
              f"{item['sampler_hb_miss_events']}) "
              f"degraded_data_age[mean/max]={item['degraded_data_age_mean_ms']}/"
              f"{item['degraded_data_age_max_ms']} ms "
              f"races={item['race_detected']} queue={item['queue_high_water']}/"
              f"{item['queue_drops']} rejects={item['reject_codes']}")
    print(f"Wrote summary files to {args.output.resolve()}")
    if not has_plots:
        print("matplotlib is not installed; install host/requirements.txt to create box plots.",
              file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
