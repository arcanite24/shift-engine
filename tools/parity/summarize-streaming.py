"""Summarize SHIFT_STREAM_TRACE CSV files from separate live drives."""

import argparse
import csv
import json
import math
from collections import Counter
from pathlib import Path
from statistics import median


PHASES = ("dispatch", "gather", "mesh", "build", "stage", "poll", "ready_wait", "commit", "swap")


def stats(values):
    ordered = sorted(values)
    return {
        "median": round(median(ordered), 3),
        "p95": ordered[math.ceil(0.95 * len(ordered)) - 1],
        "max": ordered[-1],
    }


def summarize(path, min_speed):
    with path.open(newline="", encoding="utf-8-sig") as source:
        rows = [r for r in csv.DictReader(source) if r["status"] != "status"]
    report = {"path": str(path), "statuses": dict(Counter(r["status"] for r in rows))}
    samples = [{k: float(v) for k, v in r.items() if k != "status"} for r in rows
               if r["status"] == "swapped" and float(r["speed_mps"]) >= min_speed]
    report["driving_swaps"] = len(samples)
    if not samples:
        return report
    for row in samples:
        # Mount read time is nested in the worker phases and includes cache hits and locks.
        row["outside_reads_ms"] = round(row["total_ms"] - row["read_ms"], 3)
        if row["outside_reads_ms"] < -0.01 or any(row[p + "_ms"] < 0 for p in PHASES):
            raise ValueError(f"Invalid timing in {path} at {row['request_ms']} ms")
        if abs(sum(row[p + "_ms"] for p in PHASES) - row["total_ms"]) > 0.01:
            raise ValueError(f"Inconsistent phase timings in {path} at {row['request_ms']} ms")
    report["metrics"] = {k: stats(r[k] for r in samples) for k in samples[0]
                         if k not in {"request_ms", "x", "z", "target_x", "target_z"}}
    report["totals"] = {k: round(sum(r[k] for r in samples), 3) for k in
                        ("read_bytes", "reads", "read_ms", "total_ms", "texture_blocked_frames", "gpu_blocked_frames")}
    report["slowest"] = max(samples, key=lambda r: r["total_ms"])
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("traces", nargs="+", type=Path)
    parser.add_argument("--min-speed-mps", type=float, default=0, help="Filter by speed when requested")
    args = parser.parse_args()
    print(json.dumps([summarize(p, args.min_speed_mps) for p in args.traces], indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
