"""Validate an earned Shift series against mounted event data and persisted outcomes."""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shlex
import sqlite3
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import collision
import collision_series
import fh2_inspect
from xpad_inputs import parse_json

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "race"))
import drive_series
import incidents


def require(test, message):
    if not test:
        raise ValueError(message)


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def checkpoint(line):
    """Check the quoted standings written by libs/race/src/series_progress.cpp."""
    fields = shlex.split(line)[1:]
    require(len(fields) >= 4, "Missing active series data")
    series, event, index, count = map(int, fields[:4])
    require(min(series, event, index) > 0 and 1 <= count <= 64 and len(fields) == 4 + count * 5,
            "Incomplete active series standings")
    slots, places = set(), set()
    player_place = None
    for off in range(4, len(fields), 5):
        slot, points, place, wins = map(int, fields[off + 1:off + 5])
        require(0 <= slot < count and slot not in slots and 1 <= place <= count and place not in places
                and points >= 0 and 0 <= wins <= index, "Invalid active series standing")
        slots.add(slot)
        places.add(place)
        if slot == 0:
            player_place = place
    return [series, event, index], count, player_place


def save_state(path):
    raw = path.read_bytes()
    header, sep, garage = raw.partition(b"\ngarage ")
    size, newline, body = garage.partition(b"\n")
    require(sep and newline and size.isdigit() and int(size) == len(body) and body.endswith(b"\n"),
            "Missing or truncated Shift garage payload")
    lines = header.decode("utf-8").splitlines()
    require(lines and lines[0] == "shift-fh2-save 2", "Expected Shift save v2")
    result = {"championships_done": [], "active_series": None, "garage": {}}
    unique = set()
    for line in lines[1:]:
        if not line.strip():
            continue
        key, *values = line.split()
        if key in ("credits", "driver_xp", "wristband", "championships_done", "active_series", "car", "road_trip"):
            require(key not in unique and values, f"Ambiguous save field {key}")
            unique.add(key)
            if key == "active_series":
                result[key], result["standings_count"], result["player_place"] = checkpoint(line)
            elif key == "road_trip":
                require(len(values) == 8, "Missing earned road trip destination")
                result[key] = list(map(int, values))
            elif key == "championships_done":
                result[key] = list(map(int, values))
                require(min(result[key]) > 0 and len(set(result[key])) == len(values), "Invalid championship list")
            else:
                require(len(values) == 1, f"Invalid {key}")
                result[key] = values[0] if key == "car" else int(values[0])
    require({"credits", "driver_xp", "car", "wristband", "road_trip"} <= unique, "Incomplete Shift save")
    garage_lines = body.decode("utf-8").splitlines()
    require(garage_lines and garage_lines[0] == "shift-garage 2", "Expected garage v2")
    for line in garage_lines[1:]:
        key, *values = line.split() or [""]
        if key == "selected":
            require(key not in result and len(values) == 1, "Invalid garage selection")
            result[key] = int(values[0])
        elif key == "car":
            require(len(values) >= 6, "Short garage car record")
            slot, car = map(int, values[:2])
            require(slot > 0 and car > 0 and slot not in result["garage"], "Invalid garage car")
            result["garage"][slot] = car
    require(result.get("selected") in result["garage"], "Missing selected garage car")
    result["car_id"] = result["garage"][result["selected"]]
    return result


def changes(before, after):
    result = {field: after[field] - before[field] for field in ("credits", "driver_xp", "wristband")}
    result["new_garage_cars"] = sorted(car for slot, car in after["garage"].items() if slot not in before["garage"])
    result["removed_garage_cars"] = sorted(car for slot, car in before["garage"].items() if slot not in after["garage"])
    result["replaced_garage_cars"] = [
        {"slot": slot, "before": car, "after": after["garage"][slot]}
        for slot, car in before["garage"].items() if slot in after["garage"] and after["garage"][slot] != car
    ]
    result["championships_added"] = sorted(set(after["championships_done"]) - set(before["championships_done"]))
    return result


def check_progress(stages, states):
    require(len(stages) == 4 and len(states) == 5 and not states[0]["active_series"], "Need an entire earned series")
    require(len({s["event"] for s in stages}) == len({s["route"] for s in stages}) == 4,
            "Expected distinct events and routes")
    baseline = set(states[0]["championships_done"])
    championship = None
    for i, save in enumerate(states[1:], 1):
        active = save["active_series"]
        if i < len(stages):
            require(active and active[1:] == [stages[i]["event"], i], f"Wrong next event after stage {i}")
            if championship is None:
                championship = active[0]
            require(active[0] == championship and championship not in baseline
                    and set(save["championships_done"]) == baseline, "Premature completion or changed series")
            require(save["road_trip"][-1] == states[0]["road_trip"][-1], "Destination changed between stages")
        else:
            require(not active and set(save["championships_done"]) == baseline | {championship},
                    "Championship was not recorded after final event")
    return championship


def verify_inputs(inputs, profile, mount, carview):
    save = profile / drive_series.SAVE
    require(inputs["save_sha256"] == sha256(save) and inputs["carview_sha256"] == sha256(carview),
            "Wrong earned profile or executable")
    start = save_state(save)
    require(not start["active_series"], "This report requires a full run from an earned destination")
    stages = drive_series.stages(mount, drive_series.read_save(save))
    expected = [{k: s[k] for k in ("event", "route", "laps", "closed")} for s in stages]
    current = mount.report("series", profile.name, expected)
    for key, value in current.items():
        require(json.dumps(inputs[key], sort_keys=True) == json.dumps(value, sort_keys=True),
                f"Changed or mismatched {key}")
    require(current["inputs"]["media/db/gamedb.slt"]["winner"]["layer"] == "title_update",
            "Series database must come from the mounted title update")
    return stages


def event_evidence(db, stages, states, championship):
    set_id = states[0]["road_trip"][-1]
    # Shift allocates its own series ID from the event set and division. This is
    # separate from CampaignEvents.CampaignId and its specific car bucket.
    division = championship - (10000 + 100 * set_id)
    require(0 < division < 100, "Shift championship does not belong to earned destination set")
    for state in states:
        cars = db.execute("SELECT Id FROM Data_Car WHERE MediaName=? COLLATE NOCASE", (state["car"],)).fetchall()
        require(len(cars) == 1 and cars[0][0] == state["car_id"], "Unresolved or mismatched selected car")
    events = []
    for stage, before, after in zip(stages, states, states[1:]):
        data = fh2_inspect._event(db, stage["event"], before["car_id"])
        require(any(row["DestinationEventSetId"] == set_id and row["RoadTripEventType"] == 0
                    for row in data["destinations"]), "Race is not in earned event set")
        require(len(data["races"]) == 1 and data["races"][0]["RouteId"] == stage["route"]
                and data["races"][0]["NumLaps"] == stage["laps"], "Mounted route or lap count changed")
        events.append(dict(event=stage["event"], route=stage["route"], predicates=data,
                           shift_division=division, shift_division_match=division in data["car_divisions"],
                           persisted_delta=changes(before, after)))
    return events


def probe_records(path):
    raw = path.read_bytes()
    require(raw.endswith(b"\n"), "Missing or truncated probe log")
    probes = [parse_json(line) for line in raw.splitlines()]
    require(probes and all(isinstance(p, dict) and isinstance(p.get("event"), str) for p in probes),
            "Expected probe event objects")
    require(probes[-1]["event"] == "game-closed" and type(probes[-1]["returncode"]) is int
            and probes[-1]["returncode"] == 0, "Unclean run")
    return probes


def check_probe(probes, stages, states, championship):
    relevant = [p for p in probes if p["event"] not in ("capture", "driving")]
    expected = ["title-ready", "career-series-picker"]
    for i in range(4):
        expected.extend(["next-grid" if i else "grid-loaded", "driving-stage", "race-results",
                         "stage-saved" if i < 3 else "series-complete"])
    expected.append("game-closed")
    require([p["event"] for p in relevant] == expected, "Incomplete or unordered series probe")
    samples = {}
    for i, stage in enumerate(stages):
        grid, observed, results, progress = relevant[2 + 4*i:6 + 4*i]
        require(observed["route"] == str(stage["route"]) and observed["event_id"] == stage["event"]
                and type(observed["laps"]) is int and observed["laps"] == stage["laps"], "Event or lap mismatch")
        before, after = states[i:i+2]
        for marker, shell in ((grid, False), (results, True)):
            row = marker["sample"]
            require(row["shell_open"] is shell and row["car"].casefold() == before["car"].casefold(),
                    "Wrong car or unexpected race shell")
            require(type(row["sample_seq"]) is int and row["sample_seq"] > max(samples, default=-1),
                    "Non-monotonic probe sample")
            samples[row["sample_seq"]] = row
        point = grid["sample"]["pos"]
        require(len(point) == 3 and all(type(x) in (float, int) and math.isfinite(x) for x in point),
                "Invalid grid position")
        require(drive_series.choose_stage(stages, point[::2], {})["event"] == stage["event"],
                "Grid does not match mounted event")
        require(progress["series"] == str(championship) and progress["credits"] == [str(after["credits"])]
                and progress["xp"] == [str(after["driver_xp"])], "Probe and persisted balances disagree")
        if i < 3:
            require(progress["next_event_id"] == stages[i+1]["event"] and progress["progress"] == i+1,
                    "Recorded next stage differs from save")
        else:
            require(progress["events"] == sorted(s["event"] for s in stages), "Missing completed events")
    return samples


def check_telemetry(path, samples):
    matched = 0
    previous = 0
    with path.open("rb") as stream:
        for seq, line in enumerate(stream):
            require(line.endswith(b"\n"), "Truncated player telemetry")
            row = parse_json(line)
            require(type(row["sample_seq"]) is int and row["sample_seq"] == seq
                    and type(row["qpc_ns"]) is int and row["qpc_ns"] > previous, "Player telemetry sequence gap")
            previous = row["qpc_ns"]
            if seq in samples:
                require(row == samples[seq], "Probe differs from player telemetry")
                matched += 1
    require(matched == len(samples) == 8, "Missing grid or results telemetry")


def check_stage_log(path, stages, states):
    lines = path.read_text(encoding="utf8", errors="replace").splitlines()
    routes = [line.split("championship-route:", 1)[1] for line in lines if "championship-route:" in line]
    require(len(routes) == len(stages), "Stage log count mismatch")
    for i, (line, stage) in enumerate(zip(routes, stages)):
        attrs = dict(re.findall(r"(\w+)=([^ ]+)", line))
        require(attrs.get("source") == "championship_owt" and int(attrs["route"]) == stage["route"]
                and int(attrs["closed"]) == int(stage["closed"]) and int(attrs["laps"]) == stage["laps"],
                "Launched race differs from mounted OWT or lap count")
        require(int(attrs["cars"]) == states[min(i+1, 3)]["standings_count"], "Field size differs from saved standings")


def check_finishes(path, samples, states):
    """Tie the controller's player stream to the race and collision writer on the same clock."""
    times = [row["qpc_ns"] for row in samples.values()]
    require(len(times) == 8, "Missing race windows")
    finishes = []
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream)
        require("qpc_ns" in (reader.fieldnames or []), "Race data lacks QPC anchors")
        for row in reader:
            if row["kind"] != "state" or row["slot"] != "0":
                continue
            i, stamp = int(row["race"]) - 1, int(row["qpc_ns"])
            require(i == len(finishes) and i < 4 and times[2*i] <= stamp <= times[2*i+1],
                    "Player race samples outside corresponding grid-to-results window")
            if row["finished"] == "1":
                rank = int(row["rank"])
                require(1 <= rank <= states[min(i+1, 3)]["standings_count"], "Invalid player finish rank")
                if i < 3:
                    require(rank == states[i+1]["player_place"], "Saved player place differs from race finish")
                finishes.append({"qpc_ns": stamp, "place": rank})
    require(len(finishes) == 4, "Missing recorded player finish")
    return finishes


def incident_summary(path, mount, races):
    """Resolve the writer's severity bands from the same mounted media as the championship."""
    archive = "media/gametunablesettings.zip"
    feats = mount.xml(archive, "horizonfeats.xml")
    reset = mount.xml(archive, "airacing.xml").findall("./Settings[@name='default']/Batch/MetaAIDriver/ResetParameters")
    require(len(reset) == 1, "Ambiguous AI reset parameters")
    limits = dict(body_mps=collision.finite(feats.attrib["WorldCollisionThreshold"]),
                  pair_mps=collision.finite(feats.attrib["CarCollisionThreshold"]),
                  slow_mps=collision.finite(reset[0].attrib["ResetIfGoingThisSlow_Speed_mpers"]),
                  slow_s=collision.finite(reset[0].attrib["ResetIfGoingThisSlow_MinTime"]),
                  fell_y=collision.finite(reset[0].attrib["ResetIfFellThisLow"]))
    summaries = []
    for race, observed in zip(races, incidents.report(path, limits), strict=True):
        require(all(observed[k] == race[k] for k in ("race", "ai_fell", "ai_finished", "length_m")),
                "Incident and collision trace summaries disagree")
        summaries.append({k: v for k, v in observed.items() if k not in ("file", "drivers", "impacts")})
    return dict(bands=limits, races=summaries, inputs={k: v for k, v in mount.inputs.items() if k.startswith(archive)},
                limits="RaceFeats thresholds classify measured contact speeds. No retail crash classification inferred.")


def recovery_windows(path, live):
    """Bracket each recorded placement with verified same-vehicle observations."""
    if not live["recoveries"]:
        return []
    previous, pending, windows = {}, {}, []
    with path.open("rb") as stream:
        for raw in stream:
            event = parse_json(raw)
            if event["event"] not in ("vehicle", "recovery"):
                continue
            key = event["race"], event["slot"]
            if event["event"] == "recovery":
                require(key in previous and key not in pending, "Unbracketed or repeated recovery")
                pending[key] = event
                continue
            if key in pending:
                reset = pending.pop(key)
                before = previous[key]
                require(before["t"] <= reset["t"] <= event["t"]
                        and before["qpc_ns"] <= reset["qpc_ns"] <= event["qpc_ns"], "Recovery outside sample interval")
                windows.append(dict(seq=reset["seq"], before_seq=before["seq"], after_seq=event["seq"],
                                    time_to_next_s=event["t"] - reset["t"],
                                    next_offset_m=math.dist(event["position"], reset["to"]),
                                    gate_before=before["gate"], gate_after=event["gate"],
                                    next_support=[w["tile"] for w in event["wheels"] if w["contact"]]))
            previous[key] = event
    require(not pending and sorted(v["seq"] for v in windows) == [e["seq"] for e in live["recoveries"]],
            "Missing recovery bracket")
    return sorted(windows, key=lambda v: v["seq"])


def inspect(directory, profile, source, update, tool, carview):
    log = directory / "probe.jsonl"
    probes = probe_records(log)
    inputs_path = directory / "inputs.json"
    inputs = parse_json(inputs_path.read_bytes())
    mount = fh2_inspect.Mount(source, update, tool)
    stages = verify_inputs(inputs, profile, mount, carview)
    paths = [profile / drive_series.SAVE] + [directory / f"after-{s['route']}.txt" for s in stages]
    telemetry = directory / "telemetry.jsonl"
    closed_save = directory / "profile" / drive_series.SAVE
    closed_hash = sha256(closed_save)
    assets = paths + [log, inputs_path, telemetry, directory / "ai.csv", directory / "stdout.log",
                      directory / "collision.jsonl", directory / "stream.csv"]
    digests = {p.name: sha256(p) for p in assets}
    states = list(map(save_state, paths))
    # Motion can continue between the results capture and shutdown. Compare
    # career and garage fields independently from position, heading and odometer.
    require(save_state(closed_save) == states[-1], "Persisted career changed on shutdown")
    championship = check_progress(stages, states)
    samples = check_probe(probes, stages, states, championship)
    check_telemetry(telemetry, samples)
    check_stage_log(directory / "stdout.log", stages, states)
    finishes = check_finishes(directory / "ai.csv", samples, states)
    with mount.database() as db:
        events = event_evidence(db, stages, states, championship)
    report = collision_series.analyze_series(directory, collision.World(collision.Mount(source, update, tool)),
                                              "default", trace_path=directory / "collision.jsonl")
    require(report["live_residency"] and report["stream_summary"] is not None
            and [r["route"] for r in report["races"]] == [r["route"] for r in stages],
            "Missing matching live race or streaming evidence")
    report["incidents"] = incident_summary(directory / "ai.csv", mount, report["races"])
    report["recovery_windows"] = recovery_windows(directory / "collision.jsonl", report["live_residency"])
    require(digests == {p.name: sha256(p) for p in assets}, "Series evidence changed while reading")
    require(sha256(closed_save) == closed_hash, "Closed save changed during verification")
    digests["closed/" + closed_save.name] = closed_hash
    for entry, finish in zip(events, finishes):
        entry["observed_shift_entry"] = True
        entry["player_finish"] = finish
    return dict(schema="shift.fh2.series.v1", championship=championship, events=events, trace=report,
                persisted_total=changes(states[0], states[-1]), evidence_sha256={**digests, **report["source_sha256"]},
                carview_sha256=inputs["carview_sha256"], database_sha256=inputs["inputs"]["media/db/gamedb.slt"]["sha256"],
                limits="Shift save deltas can include driving bonuses. A campaign bucket or a Shift division match "
                       "alone does not prove TU2 eligibility or a retail payout.")


def compare_first_loss(baseline, current, directory):
    """Use exact logged race times, never a nearest frame or a cross-process QPC comparison."""
    require([r["route"] for r in baseline["races"]] == [r["route"] for r in current["races"]],
            "Different race routes")
    lost = next((race for race in baseline["races"] if race["first_loss_before_fall"]), None)
    require(lost, "Baseline has no bracketed contact loss preceding a fall")
    # The engine logs route length to one decimal. Compare that identity for
    # the affected race and expose every measured difference, including later stages.
    lengths = [dict(route=a["route"], baseline_m=a["length_m"], current_m=b["length_m"],
                    same_display_length=f'{a["length_m"]:.1f}' == f'{b["length_m"]:.1f}')
               for a, b in zip(baseline["races"], current["races"], strict=True)]
    require(lengths[lost["race"] - 1]["same_display_length"], "Changed route length at the first loss")
    first = lost["first_loss_before_fall"]
    incident = next(o["fall"] for o in lost["opponents"] if o["slot"] == first["slot"])
    samples = dict(last_contact=incident["bracket"]["last_contact"], first_air=first,
                   below_limit=incident["first_below"])
    path = directory / "collision.jsonl"
    require(sha256(path) == current["source_sha256"][path.name], "Changed collision trace")
    observed = {}
    targets = {r["t"]: label for label, r in samples.items()}
    with path.open("rb") as stream:
        for raw in stream:
            event = parse_json(raw)
            if event["event"] != "vehicle" or (event["race"], event["slot"]) != (lost["race"], first["slot"]):
                continue
            name = targets.get(round(event["t"], 5))
            if not name:
                continue
            ref = samples[name]
            require(name not in observed and event["route"] == lost["route"], "Ambiguous comparison sample")
            pos = event["position"]
            observed[name] = dict(t=event["t"], gate=event["gate"], position=pos, qpc_ns=event["sample_qpc_ns"],
                                  xz_offset_m=math.dist(pos[::2], (ref["x"], ref["z"])),
                                  support=[dict(layer=w["layer"], mesh=w["mesh"], tile=w["tile"],
                                                triangle=w["triangle"]) for w in event["wheels"] if w["contact"]])
    require(sha256(path) == current["source_sha256"][path.name], "Changed collision trace")
    return dict(route=lost["route"], slot=first["slot"], lengths=lengths, baseline=samples, current=observed,
                missing=sorted(samples.keys() - observed.keys()), baseline_sha256=baseline["source_sha256"],
                limits="Same race time and field slot only. Positions, builds and drivers may differ. "
                       "Historical static ground cannot establish historical live residency.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--profile", type=Path, default=drive_series.PROFILE)
    parser.add_argument("--source", type=Path, default=os.getenv("SHIFT_FH2_ISO"))
    parser.add_argument("--update", type=Path, default=os.getenv("SHIFT_FH2_TU"))
    parser.add_argument("--tool", type=Path, default=os.getenv("SHIFT_RE_TOOL", collision.TOOL))
    parser.add_argument("--carview", type=Path, required=True)
    parser.add_argument("--compare-loss", type=Path, help="Historical series directory with an observed fall")
    args = parser.parse_args()
    if not args.source or not args.update:
        parser.error("Supply both --source and --update")
    try:
        result = inspect(args.directory, args.profile, args.source, args.update, args.tool, args.carview)
        if args.compare_loss:
            world = collision.World(collision.Mount(args.source, args.update, args.tool))
            baseline = collision_series.analyze_series(args.compare_loss, world, result["trace"]["profile"])
            result["first_loss_comparison"] = compare_first_loss(baseline, result["trace"], args.directory)
    except (OSError, ValueError, TypeError, KeyError, IndexError, sqlite3.Error) as exc:
        parser.error(str(exc))
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
