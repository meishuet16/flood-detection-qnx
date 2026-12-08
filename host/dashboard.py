#!/usr/bin/env python3
"""Display-only UDP dashboard for the Smart Flood Detection QNX project."""

from __future__ import annotations

import argparse
import json
import math
import socket
import sys
import time
from collections import deque
from datetime import datetime
from typing import Any


RISK_ORDER = {"UNKNOWN": 0, "NORMAL": 1, "ADVISORY": 2, "WARNING": 3,
              "CRITICAL": 4, "DEGRADED": 5}
REJECT_NAMES = ("version", "length", "crc", "token", "replay", "stale",
                "range", "policy")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="0.0.0.0",
                        help="IPv4 address to listen on (default: 0.0.0.0)")
    parser.add_argument("--port", type=int, default=5005,
                        help="UDP port (default: 5005)")
    parser.add_argument("--history", type=int, default=60,
                        help="water-level samples shown in the text chart")
    parser.add_argument("--silence-timeout", type=float, default=3.0,
                        help="seconds without a valid UDP packet before showing stale-link status")
    return parser.parse_args()


def number(value: Any, name: str, *, nullable: bool = False) -> int | None:
    if value is None and nullable:
        return None
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError(f"{name} must be an integer")
    return value


def validate_packet(packet: Any) -> dict[str, Any]:
    if not isinstance(packet, dict):
        raise ValueError("packet must be a JSON object")
    required = ("seq", "risk", "accepted", "rejected")
    missing = [key for key in required if key not in packet]
    if missing:
        raise ValueError("missing fields: " + ", ".join(missing))
    clean = dict(packet)
    for key in ("seq", "accepted", "rejected"):
        clean[key] = number(clean[key], key)
    snapshot_ts = clean.get("snapshot_ts_ns", clean.get("ts_ns"))
    clean["snapshot_ts_ns"] = number(snapshot_ts, "snapshot_ts_ns")
    clean["sample_ts_ns"] = number(clean.get("sample_ts_ns"), "sample_ts_ns",
                                   nullable=True)
    clean["level_mm"] = number(clean.get("level_mm"), "level_mm", nullable=True)
    sensor_state = clean.get(
        "sensor_state", "NO_DATA" if clean["level_mm"] is None else "UNKNOWN")
    if sensor_state not in {"NO_DATA", "CURRENT", "STALE", "UNKNOWN"}:
        raise ValueError("sensor_state must be NO_DATA, CURRENT, STALE, or UNKNOWN")
    if sensor_state == "NO_DATA" and clean["level_mm"] is not None:
        raise ValueError("NO_DATA packets must not include a sensor level")
    if sensor_state in {"CURRENT", "STALE"} and (
            clean["level_mm"] is None or clean["sample_ts_ns"] is None):
        raise ValueError("CURRENT/STALE packets require a sensor level and sample timestamp")
    clean["sensor_state"] = sensor_state
    clean["mean_level_mm"] = number(clean.get("mean_level_mm"), "mean_level_mm", nullable=True)
    clean["max_level_mm_1m"] = number(clean.get("max_level_mm_1m"), "max_level_mm_1m", nullable=True)
    clean["rise_rate_mm_s"] = number(clean.get("rise_rate_mm_s"), "rise_rate_mm_s", nullable=True)
    risk = clean["risk"]
    if not isinstance(risk, str) or risk not in RISK_ORDER:
        raise ValueError("risk must be a known flood risk label")
    rejects = clean.get("rejected_by_code", [0] * 8)
    if not isinstance(rejects, list) or len(rejects) != 8 or any(
            isinstance(item, bool) or not isinstance(item, int) or item < 0
            for item in rejects):
        raise ValueError("rejected_by_code must contain eight non-negative integers")
    clean["rejected_by_code"] = rejects
    anomaly = clean.get("anomaly", False)
    if not isinstance(anomaly, bool):
        raise ValueError("anomaly must be a boolean")
    clean["anomaly"] = anomaly
    clean["queue_drops"] = number(clean.get("queue_drops", 0), "queue_drops")
    clean["queue_high_water"] = number(clean.get("queue_high_water", 0), "queue_high_water")
    if any(clean[key] < 0 for key in ("seq", "snapshot_ts_ns", "accepted", "rejected",
                                      "queue_drops", "queue_high_water")):
        raise ValueError("sequence, timestamps and counters must be non-negative")
    if clean["sample_ts_ns"] is not None and clean["sample_ts_ns"] < 0:
        raise ValueError("sample_ts_ns must be non-negative")
    if clean["level_mm"] is not None and not 0 <= clean["level_mm"] <= 10000:
        raise ValueError("level_mm is outside the configured sensor range")
    return clean


def chart(history: deque[int], width: int = 48) -> str:
    values = list(history)[-width:]
    if not values:
        return "(waiting for sensor data)"
    low, high = min(values), max(values)
    if low == high:
        return f"{low} mm " + "*" * len(values)
    bars = " .:-=+*#%@"
    span = high - low
    points = "".join(bars[min(len(bars) - 1,
                                  (value - low) * (len(bars) - 1) // span)]
                     for value in values)
    return f"{low}..{high} mm {points}"


def render(packet: dict[str, Any], history: deque[int]) -> None:
    level = packet["level_mm"]
    level_text = "UNKNOWN" if level is None else f"{level} mm"
    state_text = {
        "NO_DATA": "NO DATA",
        "CURRENT": "CURRENT DATA",
        "STALE": "STALE DATA",
        "UNKNOWN": "AGE UNKNOWN",
    }[packet["sensor_state"]]
    summary = (
        f"[{datetime.now().astimezone().strftime('%H:%M:%S')}] "
        f"sensor={state_text:<12} risk={packet['risk']:<9} level={level_text:<12} "
        f"accepted={packet['accepted']} rejected={packet['rejected']} "
        f"queue={packet['queue_high_water']}/64 drops={packet['queue_drops']}"
    )
    if packet["anomaly"]:
        summary += "  ** ANOMALY **"
    print(summary, flush=True)
    if level is not None:
        history.append(level)
    print("  1-minute water level: " + chart(history), flush=True)
    if packet["mean_level_mm"] is not None:
        print(f"  mean={packet['mean_level_mm']} mm  "
              f"max={packet['max_level_mm_1m']} mm  "
              f"rise={packet['rise_rate_mm_s']} mm/s", flush=True)
    code_counts = ", ".join(
        f"{name}:{count}" for name, count in
        zip(REJECT_NAMES, packet["rejected_by_code"]) if count
    ) or "none"
    print(f"  reject codes: {code_counts}  packet={packet['seq']}", flush=True)


def display_only_summary(packet: dict[str, Any]) -> str:
    level = packet["level_mm"]
    level_text = "not available" if level is None else f"{level} mm"
    return ("Display-only status summary (template): "
            f"risk is {packet['risk']}; latest level is {level_text}; "
            f"broker counts are {packet['accepted']} accepted and "
            f"{packet['rejected']} rejected. This text does not affect alarms.")


def run() -> int:
    args = parse_args()
    if not 1 <= args.port <= 65535:
        print("port must be between 1 and 65535", file=sys.stderr)
        return 2
    if args.history < 2:
        print("history must be at least 2", file=sys.stderr)
        return 2
    if not math.isfinite(args.silence_timeout) or args.silence_timeout <= 0:
        print("silence-timeout must be a positive finite number of seconds",
              file=sys.stderr)
        return 2
    history: deque[int] = deque(maxlen=args.history)
    last_summary = time.monotonic()
    last_valid_packet_at: float | None = None
    silence_reported = False
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.bind((args.bind, args.port))
        sock.settimeout(0.5)
        print(f"Dashboard listening on {args.bind}:{args.port} (UDP). Ctrl+C to stop.",
              flush=True)
        while True:
            try:
                data, peer = sock.recvfrom(65507)
            except socket.timeout:
                now = time.monotonic()
                if not silence_reported:
                    if last_valid_packet_at is None:
                        print("UDP status: NO DATA (waiting for the first valid packet)",
                              flush=True)
                        silence_reported = True
                    elif now - last_valid_packet_at >= args.silence_timeout:
                        silence_s = now - last_valid_packet_at
                        print(f"UDP status: STALE DATA LINK (no valid packet for {silence_s:.1f} s)",
                              flush=True)
                        silence_reported = True
                continue
            try:
                packet = validate_packet(json.loads(data.decode("utf-8")))
            except (UnicodeDecodeError, json.JSONDecodeError, ValueError) as exc:
                print(f"Rejected malformed UDP datagram from {peer[0]}:{peer[1]}: {exc}",
                      file=sys.stderr, flush=True)
                continue
            received_at = time.monotonic()
            last_valid_packet_at = received_at
            silence_reported = False
            render(packet, history)
            if received_at - last_summary >= 30.0:
                print(display_only_summary(packet), flush=True)
                last_summary = received_at
    except KeyboardInterrupt:
        print("Dashboard stopped.", flush=True)
        return 0
    except OSError as exc:
        print(f"Dashboard socket error: {exc}", file=sys.stderr)
        return 1
    finally:
        sock.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(run())
