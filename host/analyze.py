#!/usr/bin/env python3
"""Summarize QNX CSV runs and create CP-A/CP-B latency box plots."""

from __future__ import annotations

import argparse
import csv
import html
import json
import math
import random
import statistics
import sys
from collections import Counter
from pathlib import Path
from typing import Any

try:
    import pandas as pd
except ImportError:
    pd = None

CSV_READ_ERRORS = (OSError, csv.Error)
if pd is not None:
    CSV_READ_ERRORS += (pd.errors.ParserError, pd.errors.EmptyDataError)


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
            if pd is None:
                with path.open(encoding="utf-8-sig", newline="") as stream:
                    rows = list(csv.DictReader(stream))
            else:
                frame = pd.read_csv(path, encoding="utf-8-sig", dtype=str,
                                    keep_default_na=False, on_bad_lines="warn")
                rows = frame.to_dict(orient="records")
            for row in rows:
                try:
                    row["ts_ns"] = int(row.get("ts_ns", "0"))
                    row["seq"] = int(row.get("seq", "0"))
                    row["value1"] = int(row.get("value1", "0"))
                    row["value2"] = int(row.get("value2", "0"))
                except (TypeError, ValueError):
                    continue
                row["_file"] = path.name
                events.append(row)
        except CSV_READ_ERRORS as exc:
            print(f"warning: cannot read {path}: {exc}", file=sys.stderr)
    return events


def run_start_ns(events: list[dict[str, Any]]) -> int | None:
    starts = [event["ts_ns"] for event in events if event.get("event") == "RUN_START"]
    return min(starts) if starts else None


def _parse_broker_stats(event: dict[str, Any]) -> tuple[int, int, tuple[int, ...]] | None:
    """Return a validated cumulative broker snapshot, or None if malformed."""
    if event.get("event") != "BROKER_STATS":
        return None
    try:
        accepted = int(event["value1"])
        rejected = int(event["value2"])
        note = str(event.get("note", ""))
        if accepted < 0 or rejected < 0 or not note.startswith("codes="):
            return None
        codes = tuple(int(value, 16) for value in note[6:].split(","))
    except (KeyError, TypeError, ValueError):
        return None
    if len(codes) != len(REJECT_CODES) or any(value < 0 for value in codes):
        return None
    if sum(codes) != rejected:
        return None
    return accepted, rejected, codes


def _counter_delta(
    baseline: tuple[int, ...], snapshots: list[tuple[dict[str, Any], tuple[int, ...]]]
) -> Counter[str]:
    """Compute cumulative-code deltas, tolerating a broker restart/reset."""
    previous = baseline
    deltas = [0] * len(REJECT_CODES)
    for _, current in snapshots:
        for index, value in enumerate(current):
            deltas[index] += value - previous[index] if value >= previous[index] else value
        previous = current
    return Counter({
        REJECT_CODES[-index - 1]: count
        for index, count in enumerate(deltas) if count
    })


def _fallback_rejections(measured: list[dict[str, Any]]) -> tuple[Counter[str], str]:
    """Count broker rejections, using harness results only when broker rows are absent."""
    broker_rows = [
        event for event in measured
        if event.get("event") == "MSG_REJ"
        and event.get("module", "").strip().lower() == "broker"
        and event.get("value2", 0) < 0
    ]
    if broker_rows:
        # MSG_REJ is the authoritative per-request record. FAULT_CASE is only
        # a client-side report of the same request and would double count it.
        source = "broker_msg_rej_window"
        rows = broker_rows
    else:
        rows = [
            event for event in measured
            if event.get("event") == "FAULT_CASE" and event.get("value2", 0) < 0
        ]
        source = "harness_fault_case_window" if rows else "none"
    counts: Counter[str] = Counter()
    for event in rows:
        code = event["value2"]
        counts[REJECT_CODES.get(code, f"status_{code}")] += 1
    return counts, source


def summarize_run(run_dir: Path, warmup_override: float | None) -> dict[str, Any]:
    info = read_run_info(run_dir)
    events = read_events(run_dir)
    start = run_start_ns(events)
    warmup = warmup_override if warmup_override is not None else float(info.get("warmup_s", "0") or 0)
    duration_text = info.get("measured_duration_s", "").strip()
    measured_duration = None
    if duration_text:
        try:
            parsed_duration = float(duration_text)
            if math.isfinite(parsed_duration) and parsed_duration >= 0:
                measured_duration = parsed_duration
            else:
                print(f"warning: invalid measured_duration_s in {run_dir / 'run_info.txt'}; no end cutoff applied",
                      file=sys.stderr)
        except ValueError:
            print(f"warning: invalid measured_duration_s in {run_dir / 'run_info.txt'}; no end cutoff applied",
                  file=sys.stderr)
    cutoff = start + int(warmup * 1_000_000_000) if start is not None else None
    end_cutoff = (
        start + int((warmup + measured_duration) * 1_000_000_000)
        if start is not None and measured_duration is not None else None
    )
    measured = [
        event for event in events
        if (cutoff is None or event["ts_ns"] >= cutoff) and
        (end_cutoff is None or event["ts_ns"] < end_cutoff)
    ]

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
    valid_broker_stats = [
        (event, parsed[2])
        for event in events
        if (parsed := _parse_broker_stats(event)) is not None
    ]
    valid_broker_stats.sort(key=lambda item: item[0]["ts_ns"])
    latest_broker_stats = valid_broker_stats[-1] if valid_broker_stats else None
    broker_accepted = None
    broker_rejected = None
    if latest_broker_stats is not None:
        latest_event, _ = latest_broker_stats
        parsed_latest = _parse_broker_stats(latest_event)
        assert parsed_latest is not None
        broker_accepted, broker_rejected, _ = parsed_latest

    in_window_stats = [
        (event, codes) for event, codes in valid_broker_stats
        if (cutoff is None or event["ts_ns"] >= cutoff)
        and (end_cutoff is None or event["ts_ns"] < end_cutoff)
    ]
    baseline_stats = [
        (event, codes) for event, codes in valid_broker_stats
        if cutoff is not None and event["ts_ns"] < cutoff
    ]
    reject_counts: Counter[str]
    if in_window_stats and baseline_stats:
        baseline_event, baseline_codes = baseline_stats[-1]
        reject_counts = _counter_delta(baseline_codes, in_window_stats)
        reject_count_source = "broker_cumulative_delta"
        reject_count_scope = (
            "counter delta between the last pre-window and last in-window "
            "snapshots; endpoints bound the measured window"
        )
        reject_count_start_ns = baseline_event["ts_ns"]
        reject_count_end_ns = in_window_stats[-1][0]["ts_ns"]
    elif in_window_stats:
        # A zero-valued snapshot is still authoritative. Without a pre-window
        # baseline its counters include warm-up and are labelled accordingly.
        reject_counts = Counter({
            REJECT_CODES[-index - 1]: count
            for index, count in enumerate(in_window_stats[-1][1]) if count
        })
        reject_count_source = "broker_cumulative_snapshot"
        reject_count_scope = (
            "cumulative since broker start through the last in-window snapshot; "
            "warm-up may be included because no pre-window baseline was logged"
        )
        reject_count_start_ns = None
        reject_count_end_ns = in_window_stats[-1][0]["ts_ns"]
    else:
        reject_counts, reject_count_source = _fallback_rejections(measured)
        reject_count_scope = "measured event window" if reject_count_source != "none" else "no rejection evidence"
        reject_count_start_ns = cutoff
        reject_count_end_ns = end_cutoff

    # QUEUE_FINAL is emitted at telemetry shutdown and describes the entire
    # telemetry process lifetime. It is intentionally not filtered to the
    # warm-up/measurement interval.
    queue_final_rows = [event for event in events if event.get("event") == "QUEUE_FINAL"]
    queue_final = max(queue_final_rows, key=lambda event: event["ts_ns"]) if queue_final_rows else None
    queue_high_water = queue_final["value1"] if queue_final else None
    queue_drops = queue_final["value2"] if queue_final else None

    return {
        "run_id": run_dir.name,
        "path": str(run_dir),
        "mode": info.get("mode", "unknown"),
        "scenario": info.get("scenario", "unknown"),
        "warmup_s": warmup,
        "measured_duration_s": measured_duration,
        "run_start_ns": start,
        "measurement_start_ns": cutoff,
        "measurement_end_ns": end_cutoff,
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
        "broker_counter_scope": "cumulative since broker start through latest valid snapshot"
        if latest_broker_stats else "not available",
        "reject_codes": dict(sorted(reject_counts.items())),
        "reject_count_source": reject_count_source,
        "reject_count_scope": reject_count_scope,
        "reject_count_start_ns": reject_count_start_ns,
        "reject_count_end_ns": reject_count_end_ns,
        "queue_high_water": queue_high_water,
        "queue_drops": queue_drops,
        "queue_summary_scope": "whole_run" if queue_final else "not available",
        "queue_final_ts_ns": queue_final["ts_ns"] if queue_final else None,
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
        "run_id", "mode", "scenario", "warmup_s", "measured_duration_s",
        "run_start_ns", "measurement_start_ns", "measurement_end_ns",
        "sample_count", "cpa_skipped_trials",
        "matched_outputs",
        "unmatched_outputs", "latency_min_ms", "latency_mean_ms",
        "latency_p95_ms", "latency_p99_ms", "latency_max_ms",
        "deadline_miss_events", "latency_over_20ms", "degraded_out_events",
        "degraded_data_age_mean_ms", "degraded_data_age_max_ms",
        "degraded_stale_bound_ms",
        "sampler_hb_miss_events", "matched_fail_safe_reactions",
        "unmatched_fail_safe_reactions", "watchdog_to_output_min_ms",
        "watchdog_to_output_mean_ms", "watchdog_to_output_max_ms", "race_detected",
        "broker_accepted", "broker_rejected", "broker_counter_scope",
        "reject_count_source", "reject_count_scope", "reject_count_start_ns",
        "reject_count_end_ns", "queue_high_water", "queue_drops",
        "queue_summary_scope", "queue_final_ts_ns"
    ]
    with (output_dir / "analysis_summary.csv").open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=columns)
        writer.writeheader()
        writer.writerows({key: item.get(key) for key in columns} for item in summaries)


def write_svg_boxplot(output_path: Path, title: str, labels: list[str],
                      by_mode: dict[str, list[float]]) -> None:
    width, height = 900, 560
    left, right, top, bottom = 90, 30, 72, 82
    plot_width = width - left - right
    plot_height = height - top - bottom
    all_values = [value for label in labels for value in by_mode[label]]
    y_max = max(20.0, max(all_values)) * 1.12

    def y_for(value: float) -> float:
        return top + plot_height * (1.0 - value / y_max)

    colors = {"baseline": "#4c78a8", "pi_only": "#f58518",
              "resolution": "#54a24b"}
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
        '<rect width="100%" height="100%" fill="white"/>',
        f'<text x="{width / 2}" y="34" text-anchor="middle" font-family="Arial,sans-serif" font-size="22" font-weight="bold">{html.escape(title)}</text>',
        f'<text x="22" y="{top + plot_height / 2}" transform="rotate(-90 22 {top + plot_height / 2})" text-anchor="middle" font-family="Arial,sans-serif" font-size="14">Latency (ms)</text>',
    ]
    for tick in range(6):
        value = y_max * tick / 5
        y = y_for(value)
        parts.append(f'<line x1="{left}" y1="{y:.2f}" x2="{left + plot_width}" y2="{y:.2f}" stroke="#d8dee8"/>')
        parts.append(f'<text x="{left - 12}" y="{y + 5:.2f}" text-anchor="end" font-family="Arial,sans-serif" font-size="12">{value:.1f}</text>')
    parts.append(f'<line x1="{left}" y1="{top}" x2="{left}" y2="{top + plot_height}" stroke="#333"/>')
    parts.append(f'<line x1="{left}" y1="{top + plot_height}" x2="{left + plot_width}" y2="{top + plot_height}" stroke="#333"/>')
    deadline_y = y_for(20.0)
    parts.append(f'<line x1="{left}" y1="{deadline_y:.2f}" x2="{left + plot_width}" y2="{deadline_y:.2f}" stroke="#c33" stroke-dasharray="7 5"/>')
    parts.append(f'<text x="{left + plot_width - 4}" y="{deadline_y - 6:.2f}" text-anchor="end" font-family="Arial,sans-serif" font-size="12" fill="#a22">20 ms deadline</text>')

    step = plot_width / len(labels)
    for index, label in enumerate(labels):
        sample = sorted(by_mode[label])
        q1 = percentile(sample, 25) or 0.0
        median = percentile(sample, 50) or 0.0
        q3 = percentile(sample, 75) or 0.0
        mean = statistics.fmean(sample)
        iqr = q3 - q1
        lower_fence, upper_fence = q1 - 1.5 * iqr, q3 + 1.5 * iqr
        non_outliers = [value for value in sample
                        if lower_fence <= value <= upper_fence]
        low_whisker = min(non_outliers) if non_outliers else sample[0]
        high_whisker = max(non_outliers) if non_outliers else sample[-1]
        center = left + step * (index + 0.5)
        box_width = min(74.0, step * 0.42)
        y_q1, y_q3 = y_for(q1), y_for(q3)
        color = colors.get(label, "#777")
        parts.append(f'<line x1="{center:.2f}" y1="{y_for(high_whisker):.2f}" x2="{center:.2f}" y2="{y_for(low_whisker):.2f}" stroke="#333"/>')
        for cap_value in (low_whisker, high_whisker):
            cap_y = y_for(cap_value)
            parts.append(f'<line x1="{center - box_width / 3:.2f}" y1="{cap_y:.2f}" x2="{center + box_width / 3:.2f}" y2="{cap_y:.2f}" stroke="#333"/>')
        parts.append(f'<rect x="{center - box_width / 2:.2f}" y="{y_q3:.2f}" width="{box_width:.2f}" height="{max(1.0, y_q1 - y_q3):.2f}" fill="{color}" fill-opacity="0.45" stroke="{color}" stroke-width="2"/>')
        parts.append(f'<line x1="{center - box_width / 2:.2f}" y1="{y_for(median):.2f}" x2="{center + box_width / 2:.2f}" y2="{y_for(median):.2f}" stroke="#111" stroke-width="2"/>')
        mean_y = y_for(mean)
        parts.append(f'<path d="M {center:.2f} {mean_y - 6:.2f} L {center + 6:.2f} {mean_y:.2f} L {center:.2f} {mean_y + 6:.2f} L {center - 6:.2f} {mean_y:.2f} Z" fill="#111"/>')
        for value in sample:
            if value < lower_fence or value > upper_fence:
                parts.append(f'<circle cx="{center:.2f}" cy="{y_for(value):.2f}" r="3" fill="white" stroke="{color}" stroke-width="1.5"/>')
        parts.append(f'<text x="{center:.2f}" y="{top + plot_height + 24}" text-anchor="middle" font-family="Arial,sans-serif" font-size="13">{html.escape(label)}</text>')
    parts.append(f'<text x="{left}" y="{height - 14}" font-family="Arial,sans-serif" font-size="11" fill="#555">Box: IQR; center line: median; diamond: mean; whiskers: 1.5×IQR</text>')
    parts.append('</svg>')
    output_path.write_text("\n".join(parts), encoding="utf-8")


def create_plots(output_dir: Path, summaries: list[dict[str, Any]]) -> bool:
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        import matplotlib.ticker
    except ImportError:
        matplotlib = None
        plt = None

    if plt is None:
        groups = (
            ("CP-A", {"baseline", "pi_only", "resolution"}, "cpa_controlled", "trigger-to-output"),
            ("CP-B", {"baseline", "resolution"}, "flood_rise", "sample-to-output"),
        )
        wrote_plot = False
        for name, modes, scenario, latency_name in groups:
            selected = [item for item in summaries if item["mode"] in modes and
                        item["scenario"] == scenario and item["latencies_ms"]]
            if not selected:
                continue
            by_mode: dict[str, list[float]] = {mode: [] for mode in modes}
            for item in selected:
                by_mode[item["mode"]].extend(item["latencies_ms"])
            labels = [mode for mode in ("baseline", "pi_only", "resolution")
                      if mode in by_mode and by_mode[mode]]
            write_svg_boxplot(output_dir / f"{name.lower()}_latency_boxplot.svg",
                              f"{name} observed {latency_name} latency",
                              labels, by_mode)
            wrote_plot = True
        return wrote_plot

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
        # Log scale: the modes differ by up to four orders of magnitude, and a
        # linear 0-20 ms axis flattens the sub-millisecond resolution results.
        axis.set_yscale("log")
        # Matplotlib 3.9 renamed boxplot(labels=) to tick_labels=; 3.10+ removed it.
        axis.boxplot([by_mode[mode] for mode in labels],
                     showmeans=True, showfliers=False, widths=0.45)
        rng = random.Random(0)
        for pos, mode in enumerate(labels, start=1):
            values = by_mode[mode]
            axis.scatter([pos + rng.uniform(-0.12, 0.12) for _ in values], values,
                         s=12, alpha=0.45, color="#1a66d9", zorder=3, linewidths=0)
            mean = statistics.fmean(values)
            axis.annotate(f"mean {mean:.3g} ms\nmax {max(values):.3g} ms",
                          (pos + 0.28, mean), fontsize=8, va="center")
        axis.set_xticks(range(1, len(labels) + 1),
                        [f"{mode}\n(n={len(by_mode[mode])})" for mode in labels])
        axis.set_xlim(0.5, len(labels) + 0.9)
        axis.axhline(20.0, color="red", linestyle="--", linewidth=1,
                     label="20 ms deadline")
        axis.yaxis.set_major_formatter(
            matplotlib.ticker.FuncFormatter(lambda v, _: f"{v:g}"))
        latency_name = "trigger-to-output" if name == "CP-A" else "sample-to-output"
        axis.set_title(f"{name} observed {latency_name} latency (log scale)")
        axis.set_ylabel("Latency (ms, log scale)")
        axis.grid(axis="y", which="both", alpha=0.2)
        axis.legend(loc="upper right")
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
    if args.warmup is not None and (
            not math.isfinite(args.warmup) or args.warmup < 0):
        print("--warmup must be a non-negative finite number", file=sys.stderr)
        return 2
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
              f"races={item['race_detected']} "
              f"queue[{item['queue_summary_scope']}]={item['queue_high_water']}/"
              f"{item['queue_drops']} "
              f"rejects[{item['reject_count_source']};{item['reject_count_scope']}]="
              f"{item['reject_codes']}")
    print(f"Wrote summary files to {args.output.resolve()}")
    if not has_plots:
        print("matplotlib is not installed; install host/requirements.txt to create box plots.",
              file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
