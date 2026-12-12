"""Drive a new Shift FH2 profile to the first saved destination using the virtual pad.

Set SHIFT_FH2_ISO, SHIFT_FH2_TU and SHIFT_RE_TOOL. Supply a new, private run
directory. --preflight resolves the same route without creating a run or launching
carview. Use RUN/profile with drive_destination.py only after a clean, verified exit.
"""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import time
import uuid

from drive_series import Mount, ROOT, RoadFollower, SAVE, Session, load_live_helpers, prepare, read_save
from drive_destination import profile, verify_reload
from nav_path import read_roads, route_between


def coordinates(node, x, z):
    result = float(node.attrib[x]), float(node.attrib[z])
    if not all(map(math.isfinite, result)):
        raise ValueError("Nonfinite opening target")
    return result


def destinations(mount):
    career = mount.xml("media/gametunablesettings.zip", "firsttimecareeranthem.xml")
    start, = career.findall("StartPosition")
    reveal, = career.findall("FestivalRevealTriggerPosition")
    with mount.database() as db:
        (event_set, location), = db.execute("""
            SELECT s.Id,l.Id FROM RoadTrips r JOIN DestinationEventSets s ON s.RoadTripId=r.Id
            JOIN RoadTripLocations l ON l.Id=s.DestinationId WHERE r.[Order]=1 AND s.[Order]=1
        """)
    return dict(start=coordinates(start, "PositionX", "PositionZ"),
                reveal=coordinates(reveal, "PositionX", "PositionZ"), **destination_zone(mount, event_set, location))


def destination_zone(mount, event_set, location):
    areas = mount.xml("media/gamemodes/anthem/anthem_destinationareas.xml")
    area, = [a for a in areas.findall("Activity[@type='ActivityDestinationArea']")
             if a.find(f"RoadTrip[@LocationId='{location}']") is not None]
    zone, = area.findall("AreaTriggerZone[@requires_input='false']")
    objects = mount.xml("media/tracks/anthem/ribbon_00/gameobjs.xml")
    target, = [p for obj in objects if obj.get("GameplayID") == zone.attrib["object"] for p in obj.findall("Pos")]
    radius = float(zone.attrib["radius"])
    if event_set <= 0 or not math.isfinite(radius) or radius <= 0:
        raise ValueError("Invalid destination")
    return dict(event_set=event_set, location=location, target=coordinates(target, "x", "z"), radius=radius)


def plan(mount):
    data = destinations(mount)
    roads = read_roads(mount.read("media/tracks/anthem/anthem.nav"))
    points, length = route_between(roads, data["start"], data["reveal"], opening=True)
    approach, tail = route_between(roads, points[-1], data["reveal"], opening=False)
    points.extend(approach[1:])
    data.update(opening_m=length + tail, nodes=len(points), nav_sha256=roads[2])
    return data, roads, points


def current(path):
    try:
        return read_save(path)
    except (OSError, UnicodeError):
        return {}


def has_trip(save, event_set, arrived, arrival_count=1):
    trip = save.get("road_trip", [])
    return (save.get("arrived_at_festival") == ["1"] and save.get("opening_completed") == ["1"]
            and len(trip) == 8 and trip[7] == str(event_set)
            and (trip[0], trip[2], trip[3]) == (("0", "1", str(arrival_count)) if arrived else ("1", "0", "0")))


def launch(args, telemetry):
    return [str(args.carview), "--game", "fh2", "--game-dir", str(args.iso), "--tu", str(args.tu),
            "--state-root", str(args.run / "profile"), "--size", "1280x720", "--no-fullscreen",
            "--no-skip-intro-movies", "--physics-jsonl", str(telemetry)]


class Opening(Session):
    def __init__(self, args, live):
        if getattr(args, "resume_trip", None):
            super().__init__(args, live)
            return
        # Session's race-only launcher skips the boot sequence. Share its telemetry, pad and shutdown code.
        self.args, self.live, self.run = args, live, args.run
        self.telemetry = self.run / "telemetry.jsonl"
        self.stdout = (self.run / "stdout.log").open("xb")
        self.probe = (self.run / "probe.jsonl").open("x", encoding="utf8", buffering=1)
        self.pad = live.OraclePadBridge("Local\\FH2Opening-" + uuid.uuid4().hex)
        env = {**os.environ, "SHIFT_ORACLE_PAD": self.pad.tagname, "SHIFT_STATE_ROOT": str(self.run / "profile")}
        try:
            self.proc = subprocess.Popen(launch(args, self.telemetry), cwd=ROOT, env=env,
                                         stdout=self.stdout, stderr=subprocess.STDOUT)
        except BaseException:
            self.pad.close()
            self.stdout.close()
            self.probe.close()
            raise

    def tap(self, button):
        self.event("pad", button=button)
        super().tap(button)

    def recover(self, attempt):
        self.event("controller-recovery", attempt=attempt + 1, sample=self.latest())
        turn = 1 if attempt % 2 else -1
        self.pad.write(lt=220, lx=turn * 15000)
        time.sleep(2 + 0.42 * attempt)
        self.pad.reset()
        time.sleep(0.25)
        self.pad.write(rt=170, lx=-turn * 23000)
        time.sleep(0.85 + 0.12 * attempt)
        self.pad.reset()

    def drive(self, points, saved, name):
        follower = RoadFollower(points, self.args.speed)
        progress = time.monotonic()
        deadline = progress + self.args.timeout
        last_frame, cursor, attempts = -1, 0, 0
        logged = -math.inf
        while self.proc.poll() is None and time.monotonic() < deadline:
            if saved():
                self.pad.reset()
                self.event(name, sample=self.latest())
                return
            row = self.latest()
            if not row or row["frame"] == last_frame or row["screen"] != "hud":
                if row and row["screen"] != "hud":
                    self.pad.reset()
                time.sleep(0.05)
                continue
            last_frame = row["frame"]
            controls, offset, distance = follower.controls(row)
            if row["t_s"] - logged >= 2:
                self.event("driving", sample=row, controls=controls, waypoint=follower.cursor,
                           off_road_m=offset, destination_distance_m=distance)
                logged = row["t_s"]
            if follower.cursor > cursor:
                progress, cursor, attempts = time.monotonic(), follower.cursor, 0
            idle = time.monotonic() - progress
            if idle > 30:
                raise RuntimeError(f"Stalled before {name} at NAV point {cursor}")
            if idle > 12 and row["speed_kmh"] < 10 and distance > 30 and attempts < 5:
                self.recover(attempts)
                attempts += 1
                progress = time.monotonic()
                continue
            self.pad.write(**controls)
            time.sleep(0.06)
        raise RuntimeError(f"No {name} save at NAV point {cursor}")


def play(session, data, roads, points):
    path = session.run / "profile" / SAVE
    title = session.wait_for(lambda r: r["screen"] == "title", 180, "title")
    session.tap("START")
    session.wait_for(lambda r: r["screen"] == "title" and r["frame"] > title["frame"], 15, "calibration")
    session.tap("A")
    # Wait through the natural movie transitions. The HUD is also present during movies.
    coast = session.wait_for(lambda r: r["screen"] == "hud" and math.dist(r["pos"][::2], data["start"]) < 25,
                             300, "coastal-spawn")
    session.wait_for(lambda r: r["brake"] < 0.1 and r["speed_kmh"] > 1, 180, "driving")
    session.drive(points, lambda: current(path).get("arrived_at_festival") == ["1"], "festival-saved")
    session.wait_for(lambda r: r.get("car") and r["car"] != coast["car"], 180, "starter-preview")
    session.capture("starter-picker")
    session.tap("A")
    session.tap("A")
    session.wait_for(lambda r: r["screen"] == "map_or_season"
                     and has_trip(current(path), data["event_set"], False), 50, "first-map")
    session.tap("B")
    row = session.wait_for(lambda r: r["screen"] == "hud" and r["car"] != coast["car"]
                           and current(path).get("seen_first_map_discovery") == ["1"], 35, "depart")
    trip, length = route_between(roads, row["pos"][::2], data["target"], opening=False)
    session.event("trip", nodes=len(trip), route_m=length)
    session.drive(trip, lambda: has_trip(current(path), data["event_set"], True), "destination-saved")
    session.capture("destination")


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def check_arrival(old, new, path, location):
    expected = old["trip"].copy()
    expected[0], expected[2] = 0, 1
    expected[3] += 1
    if old["trip"][:3:2] != [1, 0] or new["trip"] != expected:
        raise ValueError("Trip did not reach the same set exactly once")
    if old["places"] != new["places"] or old["done"] != new["done"]:
        raise ValueError("Race history or championship awards changed on the road")
    hubs = [line.split() for line in path.read_text(encoding="utf8").splitlines() if line.startswith("hub ")]
    if [h[3:5] for h in hubs if int(h[1]) == location] != [["1", "1"]]:
        raise ValueError("Destination was not unlocked and visited")


def resume_trip(args, mount):
    source = args.resume_trip / SAVE
    old = profile(source)
    event_set = old["trip"][-1]
    if old["trip"][:3:2] != [1, 0] or not old["done"]:
        raise ValueError("Expected an active road trip after an earned championship")
    with mount.database() as db:
        (location,), = db.execute("SELECT DestinationId FROM DestinationEventSets WHERE Id=?", (event_set,))
    zone = destination_zone(mount, event_set, location)
    roads = read_roads(mount.read("media/tracks/anthem/anthem.nav"))
    report = mount.report("destination", event_set, zone)
    report.update(save_sha256=digest(source), carview_sha256=digest(args.carview), speed_kmh=args.speed)
    print(zone, flush=True)
    if args.preflight:
        return
    path = prepare(args.run, args.resume_trip)
    if digest(path) != report["save_sha256"]:
        raise ValueError("Profile changed during copy")
    (args.run / "inputs.json").write_text(json.dumps(report, indent=2), encoding="utf8")
    session = Opening(args, load_live_helpers())
    try:
        session.wait_for(lambda r: r["screen"] == "title", 155, "title-ready")
        session.tap("START")
        row = session.wait_for(lambda r: r["screen"] == "hud" and not r["shell_open"], 45, "resumed")
        points, length = route_between(roads, row["pos"][::2], zone["target"], opening=False)
        session.event("trip", nodes=len(points), route_m=length)
        expected_count = old["trip"][3] + 1
        session.drive(points, lambda: has_trip(current(path), event_set, True, expected_count), "destination-saved")
        time.sleep(1)
        session.capture("next-destination")
    finally:
        session.close()
    if session.proc.returncode or digest(args.carview) != report["carview_sha256"] or digest(source) != report["save_sha256"]:
        raise RuntimeError("Unclean exit or changed source inputs")
    verify_reload((args.run / "stdout.log").read_text(encoding="utf8", errors="replace"), old)
    new = profile(path)
    check_arrival(old, new, path, location)
    result = dict(trip=new["trip"], balance=new["balance"], loaded_balance=old["balance"],
                  completed=sorted(new["done"]), save_sha256=digest(path))
    (args.run / "verified.json").write_text(json.dumps(result, indent=2), encoding="utf8")
    print(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--carview", type=Path, default=os.environ.get("SHIFT_CARVIEW", ROOT / "build/apps/carview/carview.exe"))
    parser.add_argument("--iso", type=Path, default=os.environ.get("SHIFT_FH2_ISO"))
    parser.add_argument("--tu", type=Path, default=os.environ.get("SHIFT_FH2_TU"))
    parser.add_argument("--tool", type=Path, default=os.environ.get("SHIFT_RE_TOOL", ROOT / "build/apps/re-tool/shift-re-tool.exe"))
    parser.add_argument("--speed", type=float, default=55)
    parser.add_argument("--timeout", type=float, default=1100, help="Maximum seconds per driving leg")
    parser.add_argument("--preflight", action="store_true")
    parser.add_argument("--resume-trip", type=Path, help="Copy an earned profile and drive its post-championship trip")
    args = parser.parse_args()
    if not args.iso or not args.tu or not 0 < args.speed <= 300 or not 0 < args.timeout < math.inf:
        parser.error("set --iso and --tu, positive --timeout and --speed up to 300 km/h")
    args.run = args.run.resolve()
    if args.run.exists():
        parser.error("run directory must be new")
    args.iso, args.tu, args.carview = (p.resolve(strict=True) for p in (args.iso, args.tu, args.carview))
    mount = Mount(args.iso, args.tu, args.tool)
    if args.resume_trip:
        return resume_trip(args, mount)
    data, roads, points = plan(mount)
    print(json.dumps(data), flush=True)
    if args.preflight:
        return
    live = load_live_helpers()
    report = mount.report("opening", "fresh", data)
    report.update(carview_sha256=digest(args.carview), speed_kmh=args.speed)
    args.run.mkdir(parents=True, exist_ok=False)
    (args.run / "inputs.json").write_text(json.dumps(report, indent=2), encoding="utf8")
    session = Opening(args, live)
    try:
        play(session, data, roads, points)
    finally:
        session.close()
    save = args.run / "profile" / SAVE
    if session.proc.returncode != 0 or not has_trip(current(save), data["event_set"], True):
        raise RuntimeError("No verified first arrival after closing")
    print("Earned profile", save, digest(save))


if __name__ == "__main__":
    main()
