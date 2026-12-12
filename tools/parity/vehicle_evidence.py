"""Validate Lavender lifetimes and summarize dispatch and contact transitions on an authored grid."""
from __future__ import annotations

import argparse
from collections import Counter
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

import live_evidence as evidence
from xpad_inputs import number, parse_json


def require(test, reason):
    if not test:
        raise ValueError(reason)


def mounted_grid(key, source, update, tool):
    with tempfile.TemporaryDirectory() as directory:
        dest = Path(directory) / "route.xml"
        result = subprocess.run([tool, "extract", source, key, "--tu", update, "--out", dest, "--json"],
                                capture_output=True, check=True, timeout=90)
        report = parse_json(result.stdout)
        require(report["sha256"] == evidence.file_digest(dest), "Route extraction mismatch")
        grid = {}
        gates = {}
        for transform in ET.parse(dest).iter("NamedTransform"):
            name = transform.get("name", "")
            if not (name.startswith("start_location_") or transform.get("isCheckpoint") == "1"):
                continue
            group = grid if name.startswith("start_location_") else gates
            require(name not in group, "Duplicate transform")
            pos = [float(transform.find("Transform").attrib["pos." + a]) for a in "xyz"]
            require(all(map(math.isfinite, pos)), "Nonfinite transform")
            group[name] = pos
        require(grid and gates, "Missing grid or checkpoint data")
        return report, grid, gates


def read_samples(path):
    last_time, last_step = 0, None
    rows, opened = [], set()
    with path.open("rb") as source:
        for raw in source:
            require(raw.endswith(b"\n"), "Truncated JSONL")
            row = parse_json(raw)
            if row["event"] == "file_open":
                name = row["path"].replace("\\", "/").lower().removeprefix("game:/")
                if re.fullmatch(r"media/tracks/[^/]+/ribbon_\d+/trackroute\d+\.xml", name):
                    opened.add(name)
            if row["event"] != "sim_tick":
                continue
            require(type(row["sample_seq"]) is int and row["sample_seq"] == len(rows)
                    and type(row["qpc_ns"]) is int and row["qpc_ns"] > last_time
                    and type(row["step"]) is int and (last_step is None or row["step"] == last_step + 1),
                    "Dropped or unordered simulation sample")
            last_time, last_step = row["qpc_ns"], row["step"]
            rows.append(row)
    require(rows, "Empty simulation trace")
    return rows, opened


def field(row):
    cars = row["vehicles"]
    require(isinstance(cars, list) and row["car_count"] == len(cars), "Partial car vector")
    ids = set()
    for slot, car in enumerate(cars):
        require(isinstance(car, dict) and car["slot"] == slot and type(car["id"]) is int
                and car["id"] > 0 and car["id"] not in ids, "Ambiguous vehicle lifetime")
        ids.add(car["id"])
        require(type(car["is_player"]) is bool and type(car["path_word"]) is int
                and type(car["light_byte"]) is int and car["light_byte"] in (0, 1), "Unresolved driver or mode")
        branch = "full" if not car["path_word"] else ("light" if car["light_byte"] else "skip")
        require(branch == car["step_branch"], "Inconsistent simulation branch")
        flags = car["wheel_contact"]
        require(isinstance(flags, list) and len(flags) == 4 and all(type(x) is int and x in (0, 1) for x in flags),
                "Invalid wheel encoding")
        for k in ("pos_local", "vel"):
            require(isinstance(car[k], list) and len(car[k]) == 3 and all(map(number, car[k])), "Invalid vector")
    require(sum(c["is_player"] for c in cars) == 1, "Missing or duplicate player")
    return cars


def xz(a, b):
    return math.dist(a[::2], b[::2])


def find_grid(rows, grid):
    # Vehicle origins differ vertically from ground transforms. Require a bijection in the road plane.
    for i, row in enumerate(rows):
        if row["car_count"] != len(grid):
            continue
        names = {}
        for car in row["vehicles"] or []:
            if not car or not car.get("pos_local"):
                break
            options = [k for k, p in grid.items() if xz(car["pos_local"], p) <= 0.1]
            if len(options) != 1:
                break
            names[car["id"]] = options[0]
        if set(names.values()) == set(grid):
            return i, names
    raise ValueError("No matching authored grid")


def analyze(rows, grid, gates):
    start, identities = find_grid(rows, grid)
    mode = rows[start]["mode"]
    drivers, previous, players = {}, {}, set()
    for row in rows[start:]:
        if row["mode"] != mode:
            break
        cars = field(row)
        require({v["id"] for v in cars} == identities.keys(), "Roster changed during race observation")
        player = next(c for c in cars if c["is_player"])
        players.add(player["id"])
        require(len(players) == 1, "Player lifetime changed")
        for car in cars:
            uid = car["id"]
            pos = car["pos_local"]
            old = previous.get(uid)
            state = drivers.setdefault(uid, dict(grid=identities[uid], player=car["is_player"], branches=Counter(),
                                                 zero_contact=Counter(), transitions=[], min_y=pos[1], max_gap_m=0,
                                                 first_loss=None, travel_xz_m=0.0))
            if "probes" in car:
                accumulate_probes(state, car["probes"], row["step"])
            gap = xz(pos, player["pos_local"])
            branch = car["step_branch"]
            wheels = sum(car["wheel_contact"])
            state["branches"][branch] += 1
            if "probes" in car:
                probes = car["probes"]
                stats = state.setdefault("support_by_branch", {}).setdefault(branch, Counter())
                tests = sum(probes["wheel_tests"])
                accepted = sum(probes["wheel_accepted"])
                stats.update(samples=1, tests=tests, accepts=accepted, tested_samples=int(tests > 0),
                             hit_samples=int(accepted > 0), contact_samples=int(wheels > 0))
                if accepted:
                    stats["max_hit_gap_m"] = max(stats["max_hit_gap_m"], gap)
            if not wheels:
                state["zero_contact"][branch] += 1
            state["min_y"] = min(state["min_y"], pos[1])
            state["max_gap_m"] = max(state["max_gap_m"], gap)
            if old:
                state["travel_xz_m"] += xz(pos, old["pos_local"])
                if state["first_loss"] and wheels and "recontact_step" not in state["first_loss"]:
                    state["first_loss"].update(recontact_step=row["step"], recontact_pos=pos,
                                               recontact_branch=branch, on_return=car.get("probes"))
                transition = old["step_branch"] != branch
                loss = not wheels and sum(old["wheel_contact"]) and state["first_loss"] is None
                if loss or transition:
                    nearest = min(gates, key=lambda k: xz(gates[k], pos))
                    event = dict(qpc_ns=row["qpc_ns"], step=row["step"], pos=pos, from_branch=old["step_branch"],
                                 to_branch=branch, gap_m=gap, wheels=wheels, nearest_geometric_checkpoint=nearest,
                                 distance_to_checkpoint_m=xz(pos, gates[nearest]))
                    if transition:
                        state["transitions"].append(event)
                    if loss:
                        state["first_loss"] = dict(event, before=old.get("probes"), at_loss=car.get("probes"))
            previous[uid] = car
    require(len(drivers) > 1 and any(d["travel_xz_m"] > 0 for d in drivers.values()), "No moving field observed")
    return dict(grid_step=rows[start]["step"], session_mode=mode, vehicles=drivers,
                limits="Nearest authored checkpoint is geometric only. Dispatch flags do not establish ray or tile residency.")


def accumulate_probes(state, probes, step):
    result = state.setdefault("probes", dict(samples=0, tests=0, accepted=0, ai_samples=0, checks=0,
                                              accepted_windows=0, unresolved_windows=0, slots=Counter(),
                                              falls=0, requests=0, placements=0, tracker_samples=0,
                                              checkpoint_changes=[], recovery_events=[]))
    result["samples"] += 1
    for key, field in (("wheel_tests", "tests"), ("wheel_accepted", "accepted")):
        values = probes[key]
        require(len(values) == 4 and all(type(x) is int and x >= 0 for x in values), "Invalid wheel counts")
        result[field] += sum(values)
    slots = probes["last_slot"]
    require(len(slots) == 4 and all(type(i) is int and i >= -1 for i in slots), "Invalid supporting slot")
    for count, slot in zip(probes["wheel_accepted"], slots):
        if count:
            result["accepted_windows"] += 1
            if slot == -1:
                result["unresolved_windows"] += 1
            else:
                result["slots"][slot] += 1
        else:
            require(slot == -1, "Slot without accepted contact")
    tracker = probes["checkpoints"]
    if tracker is not None:
        require(0 <= tracker["cursor"] <= tracker["count"] and tracker["count"] > 0, "Invalid checkpoint cursor")
        result["tracker_samples"] += 1
        if not result["checkpoint_changes"] or result["checkpoint_changes"][-1]["tracker"] != tracker:
            result["checkpoint_changes"].append(dict(step=step, tracker=tracker))
    ai = probes["ai"]
    if ai is not None:
        result["ai_samples"] += 1
    seen = {"placements": probes["placements"]}
    if ai is not None:
        seen.update(checks=ai["checks"], falls=ai["fall_branch"], requests=ai["requests"])
        if "latch" in ai or "pending" in ai:
            flags = {key: ai[key] for key in ("latch", "pending")}
            require(all(type(n) is int and n in (0, 1) for n in flags.values()), "Unknown recovery bit")
            history = result.setdefault("recovery_flags", [])
            if not history or history[-1]["flags"] != flags:
                history.append(dict(step=step, flags=flags))
        for key in ("waypoint_branch", "distance_branch", "slow_branch", "inverted_branch"):
            result.setdefault(key, 0)
            seen[key] = ai[key]
    for key, value in seen.items():
        require(type(value) is int and value >= 0, "Invalid recovery probe count")
        result[key] += value
    if any(value for k, value in seen.items() if k != "checks"):
        result["recovery_events"].append(dict(step=step, **seen))


def residency(path, records, *, watch_cell=None):
    """Check original manager transitions independently of asset opens and steady-state wheel flags."""
    events, active, seen = Counter(), {}, {}
    started, released = {}, {}
    watched = []
    previous = windows = timed = previous_boundary = 0
    observed_timing = None
    with path.open("rb") as stream:
        for line in stream:
            if b'"fiz"' not in line and b'"sim_tick"' not in line:
                continue
            row = parse_json(line)
            if row.get("event") not in ("fiz", "sim_tick"):
                continue
            # The first tick timestamp precedes vector assembly. The end marker
            # holds the same lock as support observations and FIZ mutations.
            stamp = row.get("probes_until_qpc_ns", row["qpc_ns"]) if row["event"] == "sim_tick" else row["qpc_ns"]
            require(type(stamp) is int and stamp >= previous and stamp >= row["qpc_ns"], "Reordered FIZ events")
            previous = stamp
            if row["event"] == "sim_tick":
                has_time = "probes_until_qpc_ns" in row
                require(observed_timing is None or observed_timing == has_time, "Probe schema changed mid-run")
                observed_timing = has_time
                for car in row["vehicles"] or []:
                    if not car or not car.get("probes"):
                        continue
                    probes = car["probes"]
                    slots = probes["last_slot"]
                    require(len(slots) == 4, "Incomplete wheel slot vector")
                    if has_time:
                        times = probes["last_accept_qpc_ns"]
                        accepted = probes["wheel_accepted"]
                        require(len(times) == len(accepted) == 4, "Incomplete wheel clock vector")
                    for i, slot in enumerate(slots):
                        if has_time:
                            t = times[i]
                            require(type(t) is int and ((accepted[i] > 0 and previous_boundary < t <= stamp)
                                    or (accepted[i] == 0 and t == 0 and slot == -1)), "Invalid accept timestamp")
                        if slot != -1:
                            if has_time:
                                live = slot in active and started[slot] <= t
                                earlier = any(a <= t <= b for a, b in released.get(slot, ()))
                                require(live or earlier, "Wheel acceptance outside committed FIZ lifetime")
                                timed += 1
                            else:
                                require(slot in active, "Wheel support outside committed FIZ lifetime")
                            windows += 1
                previous_boundary = stamp
                released.clear()
                continue
            op = row["action"]
            require(op in {"acquire", "release", "submit", "commit", "evict"}, "Unknown FIZ action")
            events[op] += 1
            if op in {"acquire", "release"}:
                continue
            key = row["grid_key"]
            expected = records.get(key)
            require(expected and (expected.tile, expected.block) == (row["tile_key"], row["payload_size"]),
                    f"FIZ slot does not match mounted COL cell {key}")
            idx = row["index"]
            if key == watch_cell and op in ("commit", "evict"):
                watched.append(dict(action=op, qpc_ns=stamp, slot=idx, tile=expected.tile))
            if op == "commit":
                require(row["state"] == 3 and idx not in active, "Missing or duplicate FIZ commit")
                active[idx] = expected.tile
                started[idx] = stamp
                require(seen.get(idx, expected.tile) == expected.tile, "Inconsistent COL slot")
                seen[idx] = expected.tile
            if op == "evict":
                require(row["state"] == 0 and active.get(idx) == expected.tile, "FIZ eviction without live tile")
                released.setdefault(idx, []).append((started.pop(idx), stamp))
                del active[idx]
    return dict(actions=events, verified_slots=len(seen), slot_tiles=seen, remaining_observed_slots=len(active),
                supported_windows=windows, timed_windows=timed, watched=watched)


def export_counts(rows, folder, trace, run_path, binary, generated):
    # Entry counters accumulate independently of the per-vehicle lifetime tables.
    # Do not add them together or infer calls from sampled branch flags.
    run = parse_json(run_path.read_bytes())
    meta = run.get("oracle_run") or run["runs"]["oracle"]
    cmd = meta["cmd"]
    require(f"--lavender_oracle_trace={trace.resolve()}" in cmd and meta["exit_code"] == 0 and not meta["crashed"],
            "Trace is not the output of this clean oracle run")
    sha = evidence.file_digest(binary)
    require(run["manifest"]["build"]["oracle_sha256"] == sha, "Oracle binary mismatch")
    fingerprint = parse_json((generated / "codegen.stamp").read_bytes())["fingerprint"]
    require(fingerprint and fingerprint == (generated / "codegen.build.stamp").read_text().splitlines()[0],
            "Generation fingerprint mismatch")
    require(run.get("codegen_fingerprint") == fingerprint, "Run has no matching codegen identity")
    counts = {}
    for row in rows:
        entries = row.get("observed_entries")
        require(isinstance(entries, dict) and entries and (not counts or entries.keys() == counts.keys()),
                "Missing or changed entry probe set")
        for addr, n in entries.items():
            require(re.fullmatch("[0-9A-F]{8}", addr) and type(n) is int and n >= counts.get(addr, 0),
                    "Invalid or reset entry count")
        counts = entries
    require(any(counts.values()), "No observed calls")
    folder.mkdir(parents=True, exist_ok=False)
    capture = dict(oracle_exe_sha256=sha, codegen_fingerprint=fingerprint, trace_sha256=evidence.file_digest(trace))
    (folder / "capture.json").write_text(json.dumps(capture), encoding="utf-8")
    (folder / "probe.json").write_text(json.dumps({"calls": counts}), encoding="utf-8")


def inspect_trace(trace, source, update, tool):
    rows, opened = read_samples(trace)
    matches = []
    for key in sorted(opened):
        if int(re.search(r"(\d+)\.xml$", key)[1]) == 0:
            continue
        report, grid, gates = mounted_grid(key, source, update, tool)
        try:
            find_grid(rows, grid)
        except ValueError:
            continue
        matches.append((key, report, grid, gates))
    require(len(matches) == 1, "Expected one route matching both file opens and vehicle grid")
    key, report, grid, gates = matches[0]
    result = dict(route=key, asset=report, trace_sha256=evidence.file_digest(trace), **analyze(rows, grid, gates))
    if any("observed_entries" in row for row in rows):
        sys.path.insert(0, str(evidence.ROOT / "tools/re"))
        import collision
        mount = collision.Mount(source, update, tool)
        world = collision.World(mount)
        result["residency"] = residency(trace, world.index.records)
        result["collision_assets"] = mount.assets
        for vehicle in result["vehicles"].values():
            probes = vehicle["probes"]
            require(probes["samples"] == sum(vehicle["branches"].values()), "Missing vehicle observations")
            require(probes["slots"].keys() <= result["residency"]["slot_tiles"].keys(), "Unknown supporting tile")
    return result, rows, grid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--source", default=os.getenv("SHIFT_FH2_ISO"))
    parser.add_argument("--update", default=os.getenv("SHIFT_FH2_TU"))
    parser.add_argument("--census", type=Path, help="Export verified cumulative calls into a new directory")
    parser.add_argument("--run", type=Path)
    parser.add_argument("--binary", type=Path)
    parser.add_argument("--generated", type=Path)
    parser.add_argument("--tool", default=os.getenv("SHIFT_RE_TOOL", str(evidence.ROOT / "build/apps/re-tool" /
                        ("shift-re-tool.exe" if os.name == "nt" else "shift-re-tool"))))
    args = parser.parse_args()
    if not args.source or not args.update:
        parser.error("Supply --source and --update")
    result, rows, _ = inspect_trace(args.trace, args.source, args.update, args.tool)
    if args.census:
        if not all((args.run, args.binary, args.generated)):
            parser.error("--census needs --run, --binary and --generated")
        export_counts(rows, args.census, args.trace, args.run, args.binary, args.generated)
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
