#!/usr/bin/env python3
"""Analyze one P1 flood_rise CSV run against the frozen risk rules."""

import argparse
import csv
import json
import re
import statistics
from pathlib import Path

RISK_NAMES = {0: "NORMAL", 1: "ADVISORY", 2: "WARNING", 3: "CRITICAL", 4: "DEGRADED"}


def parse_csv(path: Path):
    with path.open(newline="", encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


def quality_bits(note: str) -> int:
    match = re.search(r"quality=0x([0-9a-fA-F]+)", note)
    return int(match.group(1), 16) if match else 0


def median(values):
    return int(statistics.median(values))


def reference_transitions(samples):
    """Small independent model for flood_rise: all samples must be valid."""
    levels = []
    rise_history = []
    risk = 0
    hysteresis = 0
    stuck_count = 0
    last_confirmed = None
    pending = None
    last_seq = None
    previous_ts = None
    transitions = []

    for row in samples:
        seq = int(row["seq"])
        ts = int(row["ts_ns"])
        level = int(row["value1"])
        rain = int(row["value2"])
        quality = quality_bits(row["note"])
        if last_seq is not None and seq != last_seq + 1:
            pending = None
        last_seq = seq

        # The selected experiment has no injected faults; fail closed if one
        # appears so the reference is not applied outside its stated scope.
        if quality & (0x0001 | 0x0002 | 0x0008) or not 0 <= level <= 10000:
            raise ValueError(f"non-valid flood_rise record seq={seq} quality=0x{quality:04x}")
        if previous_ts is not None and ts < previous_ts:
            raise ValueError(f"non-monotonic sample timestamp at seq={seq}")
        previous_ts = ts

        jump_confirmed = False
        if pending is not None:
            old_seq, old_level = pending
            jump_confirmed = seq == old_seq + 1 and abs(level - old_level) <= 100
            pending = None
        if not jump_confirmed and last_confirmed is not None and abs(level - last_confirmed) > 500:
            pending = (seq, level)
            continue

        if last_confirmed is not None and level == last_confirmed:
            stuck_count += 1
        else:
            stuck_count = 1
        if stuck_count >= 10:
            raise ValueError(f"stuck sample sequence in flood_rise at seq={seq}")
        last_confirmed = level
        levels.append(level)
        levels = levels[-5:]
        filtered = median(levels)
        rise = any(ts >= old_ts and ts - old_ts <= 1_000_000_000 and
                   filtered - old_level >= 50 for old_ts, old_level in rise_history)
        rise_history.append((ts, filtered))
        rise_history = rise_history[-16:]
        warning_entry = filtered >= 2000 or (filtered >= 1700 and rain >= 30000)

        if risk == 3:
            if level >= 2500:
                hysteresis = 0
        elif level >= 2500:
            risk = 3
            hysteresis = 0
        elif risk == 4:
            risk = 0
        elif warning_entry:
            risk = 2
            hysteresis = 0
        elif risk == 0:
            if filtered >= 1500 or rise:
                risk = 1
                hysteresis = 0
        elif risk == 1:
            if filtered < 1400:
                hysteresis += 1
                if hysteresis >= 10:
                    risk = 0
                    hysteresis = 0
            else:
                hysteresis = 0
        elif risk == 2:
            if filtered < 1900:
                hysteresis += 1
                if hysteresis >= 10:
                    risk = 1 if filtered >= 1400 or rise else 0
                    hysteresis = 0
            else:
                hysteresis = 0

        if transitions and transitions[-1][1] == risk:
            continue
        if not transitions and risk == 0:
            continue
        transitions.append((seq, risk))

    return transitions


def sequence_gaps(rows):
    seqs = [int(row["seq"]) for row in sorted(rows, key=lambda row: int(row["ts_ns"]))]
    return sum(1 for previous, current in zip(seqs, seqs[1:]) if current != previous + 1)


def run_analysis(csv_path: Path):
    rows = parse_csv(csv_path)
    samples = sorted((r for r in rows if r["event"] == "SAMPLE"),
                     key=lambda row: int(row["ts_ns"]))
    actual = sorted((r for r in rows if r["event"] == "STATE" and
                     r["note"] == "risk transition"), key=lambda row: int(row["ts_ns"]))
    if not samples:
        raise ValueError("CSV contains no SAMPLE rows")
    expected = reference_transitions(samples)
    actual_pairs = [(int(row["seq"]), int(row["value1"])) for row in actual]
    mismatches = sum(1 for index in range(max(len(expected), len(actual_pairs)))
                     if index >= len(expected) or index >= len(actual_pairs) or
                     expected[index] != actual_pairs[index])
    sample_times = [int(row["ts_ns"]) for row in samples]
    intervals = [right - left for left, right in zip(sample_times, sample_times[1:])]
    fuses = [r for r in rows if r["event"] == "FUSE"]
    race_events = [r for r in rows if r["event"] == "RACE_DETECTED"]
    out_of_order = [r for r in rows if r["event"] == "CPB_ORDER"]
    return {
        "csv": str(csv_path),
        "sample_count": len(samples),
        "sample_seq_gaps": sequence_gaps(samples),
        "fusion_records": len(fuses),
        "fusion_seq_gaps": sequence_gaps(fuses),
        "race_detected_events": len(race_events),
        "wrong_state_transition_count": mismatches,
        "expected_transitions": [[seq, RISK_NAMES[risk]] for seq, risk in expected],
        "actual_transitions": [[seq, RISK_NAMES.get(risk, str(risk))]
                               for seq, risk in actual_pairs],
        "out_of_order_attempts": len(out_of_order),
        "sample_interval_ns": {
            "mean": int(statistics.mean(intervals)) if intervals else 0,
            "min": min(intervals) if intervals else 0,
            "max": max(intervals) if intervals else 0,
            "jitter_max_minus_min": (max(intervals) - min(intervals)) if intervals else 0,
        },
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run_dir", type=Path, help="directory containing sensor.csv")
    args = parser.parse_args()
    result = run_analysis(args.run_dir / "sensor.csv")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
