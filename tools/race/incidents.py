"""Analyze SHIFT_RACE_INCIDENTS CSV files using extracted XML, preferring TU overrides.

  python tools/race/incidents.py race.csv [more.csv ...] --out report.json

A run is one contiguous race clock (rewinds and retries split runs). Count each
uninterrupted pair overlap once, only if the solver applied an impulse. Each
body event is a new contact after at least one free physics step. Zero closing
speed does not count as an impact. World includes landings. The collision
severity bands are RaceFeats cutoffs, not retail AI crash classifications.
"""

import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path
import xml.etree.ElementTree as ET


def read_settings(assets):
    def effective(name):
        for layer in ("unpacked_tu", "unpacked_disc"):
            folder = assets / layer / "gametunablesettings"
            for file in folder.glob("*.xml"):
                if file.name.lower() == name:
                    return ET.parse(file).getroot(), str(file)
        raise FileNotFoundError(name)

    feats, feats_path = effective("horizonfeats.xml")
    ai, ai_path = effective("airacing.xml")
    reset = ai.find("./Settings[@name='default']/Batch/MetaAIDriver/ResetParameters")
    if reset is None:
        raise ValueError("No default MetaAIDriver reset settings")
    return dict(feats_path=feats_path, ai_path=ai_path,
                body_mps=float(feats.attrib["WorldCollisionThreshold"]),
                pair_mps=float(feats.attrib["CarCollisionThreshold"]),
                slow_mps=float(reset.attrib["ResetIfGoingThisSlow_Speed_mpers"]),
                slow_s=float(reset.attrib["ResetIfGoingThisSlow_MinTime"]),
                fell_y=float(reset.attrib["ResetIfFellThisLow"]))


def longest(rows, condition):
    start, duration = None, 0
    for r in rows:
        if not condition(r):
            start = None
        elif start is None:
            start = r["t"]
        else:
            duration = max(duration, r["t"] - start)
    return round(duration, 4)


def analyze(rows, settings):
    states = defaultdict(list)
    impacts = []
    pairs = {}
    for row in rows:
        slot = row["slot"]
        if row["kind"] == "state":
            states[slot].append(row)
        elif row["kind"] == "body":
            if row["closing_mps"] > 0:
                impacts.append(row)
        elif row["kind"] == "pair":
            key = tuple(sorted([slot, row["peer"]]))
            # drive::Vehicle::kStep, with five decimal places of timestamp precision.
            last, index = pairs.get(key, (-1, None))
            if row["t"] - last > 1 / 120 + 0.000011:
                index = None
            if row["impulse_ns"] > 0:
                if index is None:
                    index = len(impacts)
                    impacts.append(row)
                elif impacts[index]["closing_mps"] < row["closing_mps"]:
                    impacts[index] = row
            pairs[key] = row["t"], index
        else:
            raise ValueError(f"Unexpected contact kind {row['kind']}")
    if not states[0]:
        raise ValueError("No player sample")
    player = states[0][-1]
    end = player["t"]
    impacts = [r for r in impacts if r["t"] <= end]
    finishes = {slot: samples[-1]["t"] for slot, samples in states.items() if samples and samples[-1]["finished"]}
    for r in impacts:
        r["above_band"] = r["closing_mps"] >= settings[r["kind"] + "_mps"]
        # A finished car can keep producing solver contacts while the player is still racing.
        # Preserve them in the raw totals and separately report pairs of active racers.
        if r["kind"] == "pair":
            r["finished_participants"] = sum(
                slot in finishes and r["t"] > finishes[slot] for slot in (r["slot"], r["peer"]))
    drivers = []
    for slot, samples in sorted(states.items()):
        samples = [r for r in samples if r["t"] <= end]
        if not samples:
            continue
        last = samples[-1]
        involved = [r for r in impacts if slot in (r["slot"], r["peer"]) and r["t"] <= last["t"]]
        slow = longest(samples, lambda r: r["speed_mps"] < settings["slow_mps"])
        misses = sum(r["missed"] and (i == 0 or not samples[i - 1]["missed"])
                     for i, r in enumerate(samples))
        fell = next((r for r in samples if r["y"] < settings["fell_y"]), None)
        prior_ground = next((r for r in reversed(samples) if fell and r["t"] < fell["t"] and r["wheels"]), None)
        loss = None
        if prior_ground:
            player_at_loss = min(states[0], key=lambda p: abs(p["t"] - prior_ground["t"]))
            dx = player_at_loss["x"] - prior_ground["x"]
            dz = player_at_loss["z"] - prior_ground["z"]
            loss = dict(last_wheel_contact=prior_ground, player_separation_m=round((dx * dx + dz * dz)**0.5, 2),
                        first_below_limit_s=fell["t"])
        drivers.append(dict(
            slot=slot, finished=bool(last["finished"]), t=last["t"], lap=last["lap"], gate=last["gate"],
            rank=last["rank"], miss_onsets=misses, distance_m=last["distance_m"],
            peak_abs_yaw_rate=max(abs(r["yaw_rate"]) for r in samples),
            no_wheels_max_s=longest(samples, lambda r: not r["wheels"]),
            slow_max_s=slow, slow_timeout=slow >= settings["slow_s"],
            min_y=min(r["y"] for r in samples), below_fall_limit=fell is not None, fall_context=loss,
            **counts(involved)))
    ai = [d for d in drivers if d["slot"]]
    ai_pairs = [r for r in impacts if r["kind"] == "pair" and r["slot"] and r["peer"]]
    return dict(race=player["race"], t=end, player_finished=bool(player["finished"]),
                gates=player["gates"], length_m=player["length_m"], opponents=len(ai),
                ai_finished=sum(d["finished"] for d in ai), ai_miss_onsets=sum(d["miss_onsets"] for d in ai),
                ai_fell=sum(d["below_fall_limit"] for d in ai), ai_slow=sum(d["slow_timeout"] for d in ai),
                ai_body=counts([r for r in impacts if r["kind"] == "body" and r["slot"]]),
                ai_pairs=counts(ai_pairs),
                ai_pairs_racing=counts([r for r in ai_pairs if r["finished_participants"] == 0]),
                ai_pairs_mixed=counts([r for r in ai_pairs if r["finished_participants"] == 1]),
                ai_pairs_after_finish=counts([r for r in ai_pairs if r["finished_participants"] == 2]),
                player_pairs=counts([r for r in impacts if r["kind"] == "pair" and 0 in (r["slot"], r["peer"])]),
                drivers=drivers, impacts=sorted(impacts, key=lambda r: r["t"]))


def counts(rows):
    return dict(impacts_n=len(rows), above_band_n=sum(r["above_band"] for r in rows),
                max_closing_mps=max((r["closing_mps"] for r in rows), default=0))


def report(path, settings):
    runs = defaultdict(list)
    with path.open(encoding="utf-8", newline="") as file:
        # The game may still be writing its last row. Every committed row ends with a newline.
        records = (text for text in file if text.endswith("\n"))
        for line in csv.DictReader(records):
            row = {k: (v if k == "kind" else float(v) if "." in v else int(v)) for k, v in line.items()}
            runs[row["race"]].append(row)
    if not runs:
        raise ValueError(f"No racing observations in {path}")
    for rows in runs.values():
        yield dict(file=str(path), **analyze(rows, settings))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("traces", type=Path, nargs="+")
    parser.add_argument("--assets", type=Path, default=Path(".local/truth/fh2/assets"))
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    settings = read_settings(args.assets)
    runs = [run for path in args.traces for run in report(path, settings)]
    for run in runs:
        print(json.dumps({k: v for k, v in run.items() if k not in ("drivers", "impacts")}))
    args.out.write_text(json.dumps(dict(settings=settings, runs=runs), indent=2), encoding="utf-8")


if __name__ == "__main__":
    main()
