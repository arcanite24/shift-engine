"""Join earned race runs to static collision assets without aligning unrelated clocks."""

from __future__ import annotations

from collections import defaultdict
import csv
import hashlib
import importlib.util
import math
from pathlib import Path
import re

if __package__:
    from .collision_trace import validate
else:
    from collision_trace import validate


def load_reporter(path):
    spec = importlib.util.spec_from_file_location("stream_summary", Path(__file__).resolve().parents[1] / path)
    reporter = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(reporter)
    return reporter


def sha256(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def read_runs(path):
    """RaceTrace emits a state at least every 0.1 s, plus gate and finish transitions."""
    runs = defaultdict(lambda: defaultdict(list))
    with path.open(encoding="utf-8-sig", newline="") as data:
        for line, raw in enumerate(csv.DictReader(data), 2):
            if None in raw or None in raw.values():
                raise ValueError(f"{path}:{line}: incomplete row")
            if raw["kind"] != "state":
                continue
            row = {k: float(raw[k]) for k in ("t", "x", "y", "z", "length_m")}
            row.update({k: int(raw[k]) for k in ("race", "slot", "wheels", "gate", "finished")})
            samples = runs[row["race"]][row["slot"]]
            if "qpc_ns" in raw:
                row["qpc_ns"] = int(raw["qpc_ns"])
                row["lap"] = int(raw["lap"])
                if row["qpc_ns"] <= (samples[-1]["qpc_ns"] if samples else 0):
                    raise ValueError(f"{path}:{line}: nonmonotonic QPC")
            if (not all(map(math.isfinite, row.values())) or not 0 <= row["wheels"] <= 4
                    or row["finished"] not in (0, 1) or row["slot"] < 0 or row["race"] < 1 or row["t"] <= 0):
                raise ValueError(f"{path}:{line}: invalid observation")
            dt = row["t"] - (samples[-1]["t"] if samples else 0)
            # The fixed step is 1/120 s, CSV times are rounded to 5 decimals.
            if dt <= 0 or dt > 0.1 + 1/120 + 0.000011 or (samples and samples[-1]["finished"]):
                raise ValueError(f"{path}:{line}: unsampled interval or nonmonotonic clock")
            samples.append(row)
    if not runs or list(runs) != list(range(1, len(runs) + 1)):
        raise ValueError("missing or unordered race runs")
    return runs


def read_routes(path):
    """Use the game's stage log, checking length and field count against each trace segment."""
    pattern = re.compile(r"championship-route: .*?route=(\d+)\s+.*?len=([\d.]+)m\s+.*?cars=(\d+)")
    return [(int(route), float(size), int(cars)) for route, size, cars in
            pattern.findall(path.read_text(encoding="utf-8", errors="replace"))]


def snapshot(row):
    return {key: row[key] for key in ("t", "x", "y", "z", "wheels", "gate", "qpc_ns") if key in row}


def point(world, row, route):
    ground = world.ground(row["x"], row["z"], route)
    return dict(**snapshot(row), ground=ground)


def investigate(samples, player, threshold, world, route):
    """Return the observed bracket, never an interpolated loss or an inferred wheel position."""
    result = dict(slot=samples[0]["slot"], finished=bool(samples[-1]["finished"]),
                  first_no_contact_s=next((r["t"] for r in samples if not r["wheels"]), None),
                  min_y=min(r["y"] for r in samples), fall=None)
    below = next((i for i, r in enumerate(samples) if r["y"] < threshold), None)
    if below is None:
        return result
    fall = result["fall"] = dict(first_below=snapshot(samples[below]), bracket=None)
    last = next((i for i in range(below, -1, -1) if samples[i]["wheels"]), None)
    if last is None or last == below:
        fall["unresolved"] = "no preceding sampled wheel-to-air transition"
        return result
    before, after = samples[last:last + 2]
    evidence = fall["bracket"] = dict(last_contact=point(world, before, route), first_air=point(world, after, route))
    # The player may have extra state rows when a gate changed. Only join on the exact sampled race clock.
    same_time = player.get(after["t"])
    if same_time:
        evidence["player_separation_m"] = math.hypot(after["x"] - same_time["x"], after["z"] - same_time["z"])
    next_contact = next((r for r in samples[below:] if r["wheels"]), None)
    fall["observed_recontact_s"] = next_contact["t"] if next_contact else None
    return result


def race_summary(number, cars, log, threshold, world):
    route, length, count = log
    if count < 2 or set(cars) != set(range(count)):
        raise ValueError(f"race {number} has missing or unexpected slots")
    player = {r["t"]: r for r in cars[0]}
    end = cars[0][-1]
    if not end["finished"]:
        raise ValueError(f"race {number} lacks a recorded player finish")
    for slot, rows in cars.items():
        if (any(abs(sample["length_m"] - length) > 0.05001 for sample in rows)
                or (not rows[-1]["finished"] and rows[-1]["t"] != end["t"])):
            raise ValueError(f"race {number} slot {slot} route mismatch or missing final sample")
    opponents = [investigate(cars[i], player, threshold, world, route) for i in range(1, count)]
    falls = [o for o in opponents if o["fall"]]
    brackets = [o for o in falls if o["fall"]["bracket"]]
    first = min(brackets, key=lambda o: o["fall"]["bracket"]["first_air"]["t"], default=None)
    first_loss = None
    if first:
        first_loss = dict(slot=first["slot"], **first["fall"]["bracket"]["first_air"])
    return dict(race=number, route=route, length_m=end["length_m"], player_finished_s=end["t"],
                opponents=opponents, ai_finished=sum(o["finished"] for o in opponents),
                ai_fell=len(falls), losses_bracketed=len(brackets), first_loss_before_fall=first_loss)


def analyze_series(directory, world, profile, trace_path=None):
    files = [directory / name for name in ("ai.csv", "stdout.log", "stream.csv")]
    ai, log, streams = files
    detail = trace_path or directory / "collision.jsonl"
    if trace_path and not detail.is_file():
        raise ValueError(f"missing requested collision trace {detail}")
    files.append(detail)
    available = [p for p in files if p.is_file()]
    digests = {path.name: sha256(path) for path in available}
    threshold = world.mount.reset_threshold(profile)
    runs, routes = read_runs(ai), read_routes(log)
    if len(runs) != len(routes):
        raise ValueError("race count mismatch against championship-route log")
    races = [race_summary(number, slots, routes[number - 1], threshold, world) for number, slots in runs.items()]
    stream_summary = None
    if streams in available:
        reporter = load_reporter("parity/summarize-streaming.py")
        stream_summary = reporter.summarize(streams, 0)
    live = validate(detail, runs, routes, streams) if detail.is_file() else None
    if digests != {path.name: sha256(path) for path in available}:
        raise ValueError("race evidence changed while reading")
    return dict(source_sha256=digests, profile=profile, reset_if_fell_this_low=threshold, races=races,
                stream_summary=stream_summary, live_residency=live,
                recovery_events=live["recoveries"] if live else None,
                limits=[
                    "Profile is caller-selected. Crossing its XML threshold does not prove a reset occurred.",
                    "Ground is the static core tile under the recorded vehicle origin, not a wheel ray.",
                    "Only exact QPC joins with committed meshes establish residency. Legacy times are independent.",
                    "The log-to-race join uses stage order, length and field size. Runtime build identity is unproven.",
                ])
