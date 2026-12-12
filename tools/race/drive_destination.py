"""Drive one mounted destination race on a private copy of an earned Shift profile.

Supply a new RUN directory, then use RUN/profile as the next --profile.
This is a windowed controller diagnostic. It does not record a parity timeline.
"""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import time

import drive_series as drive
from fh2_activation import activations
from nav_path import read_roads, route_between


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def profile(path):
    data = drive.read_save(path)
    places = {}
    for line in path.read_text(encoding="utf8").splitlines():
        if line.split()[:1] != ["destination_result"]:
            continue
        group, event, rank = map(int, line.split()[1:])
        if min(group, event, rank) < 1 or rank > 8 or (group, event) in places:
            raise ValueError("Invalid or repeated destination result")
        places[group, event] = rank
    if "active_series" in data:
        raise ValueError("Unexpected linear-series checkpoint")
    return dict(trip=list(map(int, data["road_trip"])), places=places,
                done=set(map(int, data.get("championships_done", []))),
                balance={k: int(data[k][0]) for k in ("credits", "driver_xp", "wristband")})


def plan(mount, path, lane=0.0):
    old = profile(path)
    group = old["trip"][-1]
    races = drive.stages(mount, drive.read_save(path), lane)
    with mount.database() as db:
        itinerary = list(db.execute("""SELECT s.Id,s.TrophiesRequired FROM RoadTrips r
            JOIN DestinationEventSets s ON s.RoadTripId=r.Id JOIN RoadTripLocations l ON l.Id=s.DestinationId
            ORDER BY r.[Order],s.[Order]"""))
    index, = [i for i, row in enumerate(itinerary) if row[0] == group]
    required = itinerary[index][1]
    following = itinerary[index+1][0] if index + 1 < len(itinerary) else 0
    events = [race["event"] for race in races]
    saved = {k: v for (g, k), v in old["places"].items() if g == group}
    if (not saved.keys() <= set(events) or not 1 <= required <= len(events)
            or sum(p <= 3 for p in saved.values()) >= required):
        raise ValueError("Invalid or already qualified set")
    unplayed = [e for e in events if e not in saved]
    retries = [e for e in events if saved.get(e, 0) > 3]
    return old, races, dict(group=group, events=events, required=required, following=following,
                            preferred=(unplayed + retries)[0])


def verify(old, new, spec, event, rank, expect):
    group = spec["group"]
    if event not in spec["events"] or not 1 <= rank <= 8:
        raise ValueError("Unknown destination event or finish")
    key = group, event
    prior = old["places"].get(key)
    places = dict(old["places"])
    places[key] = min(prior or rank, rank)
    if new["places"] != places:
        raise ValueError("Persisted best places disagree with finish")
    count = sum(places.get((group, e), 9) <= 3 for e in spec["events"])
    qualified = count >= spec["required"]
    added = new["done"] - old["done"]
    if not old["done"] <= new["done"] or len(added) != int(qualified):
        raise ValueError("Unexpected championship completion delta")
    if qualified:
        if (new["trip"][-1] != spec["following"] or
                spec["following"] and new["trip"][:3:2] != [1, 0]):
            raise ValueError("Qualification did not advance to the next mounted trip")
    elif new["trip"] != old["trip"]:
        raise ValueError("Destination changed before qualification")
    accepted = dict(any=True, podium=rank <= 3, nonpodium=rank > 3, qualified=qualified,
                    improved=prior is not None and rank < prior <= 3,
                    repeat=prior is not None and prior <= rank <= 3)
    if not accepted[expect]:
        raise ValueError(f"Expected {expect}, observed P{rank} after best {prior}")
    return dict(event=event, rank=rank, previous=prior, best=places[key], podiums=count,
                qualified=qualified, added=sorted(added), trip=new["trip"], balance=new["balance"])


def verify_reload(log, old):
    loaded = re.search(r"\[FH2\] career: .*?\bcr=(\d+) xp=(\d+)\b", log)
    expected = tuple(old["balance"][k] for k in ("credits", "driver_xp"))
    if not loaded or tuple(map(int, loaded.groups())) != expected:
        raise ValueError("Loaded career balance differs from closed source or is missing")


def finish(path):
    ranks = set()
    races = set()
    with path.open(newline="", encoding="utf8") as stream:
        for row in csv.DictReader(stream):
            races.add(row["race"])
            if row["kind"] == "state" and row["slot"] == "0" and row["finished"] == "1":
                ranks.add(int(row["rank"]))
    if len(races) != 1 or len(ranks) != 1:
        raise ValueError("Expected one race and an unambiguous player finish")
    return ranks.pop()


def inside(row, zone):
    return (math.dist(row["pos"], zone["position"]) <= zone["radius"]
            and abs(row["speed_kmh"]) <= zone["max_mph"] * 1.609344)


def approach(session, roads, zone):
    row = session.latest()
    if inside(row, zone):
        return
    target = zone["position"][::2]
    start = row["pos"][::2]
    try:
        points, length = route_between(roads, start, target, False)
    except ValueError as exc:
        if not str(exc).startswith("Already at nearest"):
            raise
        points, length = [start], 0
    points.append(target)
    session.event("approach", distance=length, zone=zone)
    follower = drive.RoadFollower(points, session.args.approach_speed)
    last = time.monotonic()
    cursor = last_log = reversals = 0
    try:
        while session.proc.poll() is None:
            row = session.latest()
            if not row or row["shell_open"] or row["screen"] != "hud":
                raise RuntimeError(f"Lost free roam during event approach: {row}")
            if inside(row, zone) and abs(row["speed_kmh"]) < 5:
                return
            controls, off, remaining = follower.controls(row)
            now = time.monotonic()
            if follower.cursor > cursor:
                cursor, last = follower.cursor, now
            if now - last > 22 or off > 55:
                raise RuntimeError(f"Lost approach at {cursor}, offset {off:.2f} m")
            if now - last > 6 and abs(row["speed_kmh"]) < 2 and reversals < 3:
                # Facing away from the first road segment can require a three-point turn.
                session.capture(f"blocked-{reversals}")
                session.pad.write(lt=170, lx=-controls["lx"])
                time.sleep(1.6)
                session.pad.reset()
                reversals += 1
                last = time.monotonic()
                continue
            if math.dist(row["pos"], zone["position"]) < 0.8 * zone["radius"]:
                controls = dict(lt=200)
            if now - last_log >= 5:
                session.event("driving", sample=row, controls=controls, waypoint=cursor, remaining=remaining)
                last_log = now
            session.pad.write(**controls)
            time.sleep(0.033)
        raise RuntimeError("Game closed during approach")
    finally:
        session.pad.reset()


def hud(row):
    return row["screen"] == "hud" and not row["shell_open"]


def change_difficulty(session, steps):
    """Use the visible pre-race list, preserving images of the actual tier labels."""
    for key in ("RIGHT", "RIGHT", "A", "UP"):
        session.tap(key)
    session.capture("difficulty-before")
    for _ in range(abs(steps)):
        session.tap("LEFT" if steps < 0 else "RIGHT")
    session.capture("difficulty-after")
    for key in ("B", "LEFT", "LEFT"):
        session.tap(key)


def run(session, path, races, spec, event, roads, zone):
    session.wait_for(lambda row: row["screen"] == "title", 155, "title-ready")
    session.tap("START")
    session.wait_for(lambda row: row["screen"] == "hud", 45, "resumed")
    time.sleep(1)
    picker = session.latest()["shell_open"]
    entry = session.args.entry
    if entry == "picker" and (not picker or event != spec["preferred"]):
        raise RuntimeError("Picker not open or request differs from preferred event")
    if picker:
        session.capture("arrival")
    if picker and entry != "roam" and event == spec["preferred"]:
        session.tap("A")
    else:
        if picker:
            session.tap("B")
            if session.latest()["shell_open"]:
                session.tap("B")
        session.wait_for(hud, 15, "free-roam")
        approach(session, roads, zone)
        session.wait_for(lambda row: hud(row) and inside(row, zone), 4, "inside-trigger")
        if session.args.check_map:
            session.tap("BACK")
            session.wait_for(lambda row: row["screen"] == "map_or_season", 7, "map")
            time.sleep(1)
            session.capture("event-map")
            session.tap("B")
            session.wait_for(lambda row: hud(row) and inside(row, zone), 7, "map-return")
        session.capture("prompt")
        session.tap("X")
        session.capture("entry-menu")
        session.tap("A")
    race, = [r for r in races if r["event"] == event]
    row = session.wait_for(lambda r: hud(r) and any(math.dist(r["pos"][::2], p) < 3 for p in race["grid"]),
                           55, "grid-loaded")
    if drive.choose_stage(races, row["pos"][::2], {}) != race:
        raise RuntimeError("Mounted grid mismatch")
    session.capture("grid")
    if session.args.difficulty_steps:
        time.sleep(5)
        change_difficulty(session, session.args.difficulty_steps)
    # The free-roam modal has a loading transition and an optional skippable grid intro.
    for _ in range(5):
        session.tap("A")
        session.pad.write(rt=125)
        time.sleep(1.1)
        session.pad.reset()
        if abs(session.latest()["speed_kmh"]) > 3:
            break
    drive.drive_stage(session, race, session.args.speed)
    shutil.copyfile(path, session.run / "before-continue.txt")
    pending = profile(session.run / "before-continue.txt")
    before = session.latest()
    session.tap("A")
    # Standings precede payout. The award page has its own Continue action.
    def paid(row):
        if row["sample_seq"] <= before["sample_seq"] or row["screen"] != "hud" or not row["shell_open"]:
            return False
        try:
            return profile(path)["balance"] != pending["balance"]
        except (OSError, KeyError):
            return False

    award = session.wait_for(paid, 30, "award")
    session.capture("award")
    shutil.copyfile(path, session.run / "result.txt")
    session.tap("A")
    session.wait_for(lambda r: hud(r) and r["sample_seq"] > award["sample_seq"], 30, "continue")
    time.sleep(2)
    session.wait_for(lambda r: hud(r) and r["sample_seq"] > before["sample_seq"] + 2, 10, "returned")
    session.capture("free-roam")
    if profile(session.run / "result.txt")["trip"][0]:
        # Observe the destination after the temporary award notification has cleared.
        returned = session.latest()["t_s"]
        session.wait_for(lambda r: hud(r) and r["t_s"] >= returned + 5, 20, "road-trip-hud")
        session.capture("road-trip")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--profile", type=Path, default=drive.PROFILE)
    parser.add_argument("--event", type=int)
    parser.add_argument("--entry", choices=["auto", "picker", "roam"], default="auto")
    parser.add_argument("--check-map", action="store_true", help="Capture the full map at a free-roam trigger")
    parser.add_argument("--expect", choices=["any", "podium", "nonpodium", "qualified", "improved", "repeat"],
                        default="any")
    parser.add_argument("--iso", type=Path, default=os.getenv("SHIFT_FH2_ISO"))
    parser.add_argument("--tu", type=Path, default=os.getenv("SHIFT_FH2_TU"))
    parser.add_argument("--tool", type=Path, default=os.getenv("SHIFT_RE_TOOL", "build/apps/re-tool/shift-re-tool.exe"))
    parser.add_argument("--carview", type=Path, default=os.getenv("SHIFT_CARVIEW", "build/apps/carview/carview.exe"))
    parser.add_argument("--speed", type=float, default=72)
    parser.add_argument("--lane", type=float, default=0.0, help="Signed fraction of OWT half-width for overtaking")
    parser.add_argument("--follow-leader", action="store_true", help="Ease off the throttle near the leading rival")
    parser.add_argument("--approach-speed", type=float, default=65)
    parser.add_argument("--difficulty-steps", type=int, default=0, choices=range(-7, 8),
                        help="Signed pad steps in the difficulty menu. Inspect the before/after labels.")
    parser.add_argument("--preflight", action="store_true")
    args = parser.parse_args()
    if not args.iso or not args.tu or not 0 < args.speed <= 300 or not 0 < args.approach_speed <= 150:
        parser.error("Set ISO and TU paths and valid driving speeds")
    args.iso, args.tu = args.iso.resolve(strict=True), args.tu.resolve(strict=True)
    args.carview = args.carview.resolve(strict=True)
    mount = drive.Mount(args.iso, args.tu, args.tool)
    source = args.profile / drive.SAVE
    old, races, spec = plan(mount, source, args.lane)
    event = spec["preferred"] if args.event is None else args.event
    if event not in spec["events"]:
        parser.error("Event is outside the earned destination")
    zone = activations(mount)[event]
    roads = read_roads(mount.read("media/tracks/anthem/anthem.nav"))
    route, = [r["route"] for r in races if r["event"] == event]
    report = mount.report("destination", event, dict(**spec, route=route, zone=zone))
    report.update(carview_sha256=digest(args.carview), save_sha256=digest(source),
                  speed=args.speed, entry=args.entry, approach_speed=args.approach_speed,
                  difficulty_steps=args.difficulty_steps, check_map=args.check_map, lane=args.lane,
                  follow_leader=args.follow_leader)
    print(report["detail"], flush=True)
    if args.preflight:
        return
    path = drive.prepare(args.run, args.profile)
    if digest(path) != report["save_sha256"]:
        raise ValueError("Profile changed while preparing run")
    (args.run / "inputs.json").write_text(json.dumps(report, indent=2), encoding="utf8")
    session = drive.Session(args, drive.load_live_helpers())
    try:
        run(session, path, races, spec, event, roads, zone)
    finally:
        session.close()
    if session.proc.returncode or digest(source) != report["save_sha256"] or digest(args.carview) != report["carview_sha256"]:
        raise RuntimeError("Unclean exit or changed source inputs")
    log = (args.run / "stdout.log").read_text(encoding="utf8", errors="replace")
    verify_reload(log, old)
    if re.findall(r"championship-route: source=championship_owt route=(\d+)", log) != [str(route)]:
        raise RuntimeError("Missing or unexpected race launch after Continue")
    rank = finish(args.run / "ai.csv")
    result = verify(old, profile(args.run / "result.txt"), spec, event, rank, args.expect)
    closed = verify(old, profile(path), spec, event, rank, args.expect)
    if result != closed:
        raise ValueError(f"Result changed across Continue and exit: {result} -> {closed}")
    closed["loaded_balance"] = old["balance"]
    closed.update(save_sha256=digest(path), ai_sha256=digest(args.run / "ai.csv"))
    (args.run / "verified.json").write_text(json.dumps(closed, indent=2), encoding="utf8")
    print(closed)


if __name__ == "__main__":
    main()
