"""Windowed Shift championship drive via XInput only.

Set SHIFT_FH2_ISO and SHIFT_FH2_TU, then supply a new run directory.
--preflight checks the earned profile and mounted inputs without starting the game.
The input controller is adapted from the local career probe. It does not generate
oracle parity evidence. Every save and trace goes under the fresh run directory.
"""
from __future__ import annotations

import argparse
import csv
import ctypes
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import time
import uuid

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/re"))
from fh2_inspect import Mount

SAVE = Path("games/fh2/saves/default/fh2_save.txt")
PROFILE = ROOT / ".local/career-probe/map-behavior/arrival-reload-profile"
STAGE_LINE = re.compile(r"\[FH2\] flow-stage -> (\w+)")


def load_live_helpers():
    spec = importlib.util.spec_from_file_location("career_live", ROOT / "tools/parity/compare-live-session.py")
    live = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = live
    spec.loader.exec_module(live)
    return live


def clamp(x, lo, hi):
    return min(hi, max(lo, x))


def angle(a):
    return math.remainder(a, math.tau)


def segment_projection(pos, a, b):
    dx, dz = b[0] - a[0], b[1] - a[1]
    fraction = clamp(((pos[0] - a[0]) * dx + (pos[1] - a[1]) * dz) / max(dx * dx + dz * dz, 0.001), 0, 1)
    return (a[0] + dx * fraction, a[1] + dz * fraction), fraction


def race_speed_limits(points, lengths, speed_kmh, lateral=14, braking=9):
    """Plan diagnostic pad inputs from OWT geometry. Limits are in m/s² and km/h."""
    squared = [(speed_kmh / 3.6) ** 2] * len(points)
    # Filter sampling noise by taking the circumcircle over a wider arc.
    span = 4
    for i in range(span, len(points) - span):
        a, b, c = points[i - span], points[i], points[i + span]
        cross = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
        product = math.dist(a, b) * math.dist(b, c) * math.dist(a, c)
        if product > 1e-6 and abs(cross) > 1e-6:
            squared[i] = min(squared[i], lateral * product / (2 * abs(cross)))
    for i in reversed(range(len(lengths))):
        squared[i] = min(squared[i], squared[i + 1] + 2 * braking * lengths[i])
    return [3.6 * math.sqrt(v) for v in squared]


class RoadFollower:
    def __init__(self, points, speed_kmh):
        self.points = points
        self.segment_lengths = [math.dist(a, b) for a, b in zip(points, points[1:])]
        self.cursor = 0
        self.speed_kmh = speed_kmh
        self.limits = None

    def lookahead(self, segment, fraction, distance):
        while segment < len(self.segment_lengths):
            length = self.segment_lengths[segment]
            available = (1 - fraction) * length
            if distance <= available and length > 0:
                u = fraction + distance / length
                a, b = self.points[segment:segment + 2]
                return a[0] + u * (b[0] - a[0]), a[1] + u * (b[1] - a[1])
            distance -= available
            segment += 1
            fraction = 0
        return self.points[-1]

    def controls(self, row, pace_limit=math.inf):
        position = tuple(row["pos"][::2])
        speed = row["speed_kmh"]
        nearest = math.inf, self.cursor, 0
        for i in range(max(0, self.cursor - 2), min(len(self.segment_lengths), self.cursor + 15)):
            point, ratio = segment_projection(position, self.points[i], self.points[i + 1])
            nearest = min(nearest, (math.dist(position, point), i, ratio))
        cross_track, self.cursor, fraction = nearest
        lookahead = clamp(7 + (speed / 3.6) * 0.40, 8, 17)
        if self.limits:
            lookahead = clamp(7 + (speed / 3.6) * 0.58, 8, 37)
        at = self.lookahead(self.cursor, fraction, lookahead)
        far = self.lookahead(self.cursor, fraction, 2.2 * lookahead)
        heading = math.atan2(at[0] - position[0], at[1] - position[1])
        heading_error = angle(heading - row["yaw_rad"])
        curvature = 2 * math.sin(heading_error) / max(2, math.dist(at, position))
        steer = clamp(math.atan(curvature * 2.65) / 0.42, -1, 1)
        if self.limits:
            # Aim for speed * curvature in rad/s. Estimate stick response from
            # the diagnostic Supra's measured yaw rates while cornering.
            mps = max(0, speed / 3.6)
            response = clamp(0.026 * mps, 0.7, 1.15)
            steer = clamp(curvature * max(7, mps / response), -1, 1)
        if abs(heading_error) > math.pi / 2:
            steer = math.copysign(1, heading_error)
        upcoming = angle(math.atan2(far[0] - at[0], far[1] - at[1]) - heading)
        corner = max(abs(heading_error), 1.7 * abs(upcoming))
        target_speed = self.speed_kmh * clamp(1 - 0.70 * corner, 0.33, 1)
        if self.limits:
            # Account for pad and brake latency. Reduce pace if we leave the line.
            aim = min(len(self.limits) - 1, self.cursor + 3)
            target_speed = self.limits[aim] * clamp(1 - max(0, cross_track - 5) * 0.05, 0.4, 1)
            if abs(heading_error) > 0.7:
                target_speed = min(target_speed, 45)
        remaining = math.dist(position, self.points[-1])
        if self.cursor > len(self.points) - 8:
            target_speed = min(target_speed, clamp(remaining * 2, 10, self.speed_kmh))
        speed_error = min(target_speed, pace_limit) - speed
        throttle = round(255 * clamp((speed_error + 2) / 22, 0, 0.48))
        if self.limits:
            throttle = round(255 * clamp((speed_error + 4) / 12, 0, 1))
            if abs(steer) > 0.55 and speed < 55:
                throttle = min(throttle, 140)
        brake = round(255 * clamp((-speed_error - 1) / 19, 0, 0.85)) if speed > 2 else 0
        if brake:
            throttle = 0
        raw_steer = math.copysign(0.24 + 0.71 * abs(steer), steer) if abs(steer) > 0.003 else 0
        return {"lx": round(raw_steer * 32767), "rt": throttle, "lt": brake}, cross_track, remaining


class Session:
    def __init__(self, args, live):
        self.args, self.live = args, live
        self.run = args.run.resolve()
        self.pad = live.OraclePadBridge("Local\\FH2CareerProbePad-" + uuid.uuid4().hex)
        self.stdout = (self.run / "stdout.log").open("wb")
        self.probe = (self.run / "probe.jsonl").open("w", encoding="utf-8", buffering=1)
        self.telemetry = self.run / "telemetry.jsonl"
        self.proc = subprocess.Popen(
            [str(args.carview.resolve()), "--game", "fh2", "--game-dir", str(args.iso), "--tu", str(args.tu),
             "--state-root", str(self.run / "profile"), "--size", "1280x720", "--no-fullscreen",
             "--skip-intro-movies", "--physics-jsonl", str(self.telemetry)],
            cwd=ROOT, env={**os.environ, "SHIFT_ORACLE_PAD": self.pad.tagname, "SHIFT_STATE_ROOT": str(self.run / "profile"),
                           "SHIFT_COLLISION_TRACE": str(self.run / "collision.jsonl"),
                           "SHIFT_STREAM_TRACE": str(self.run / "stream.csv"),
                           "SHIFT_RACE_INCIDENTS": str(self.run / "ai.csv")},
            stdout=self.stdout, stderr=subprocess.STDOUT,
        )

    def event(self, stage, **fields):
        print(json.dumps(dict(event=stage, **fields)), file=self.probe)
        if stage != "driving":
            print(stage, fields, flush=True)

    def latest(self):
        try:
            with self.telemetry.open("rb") as f:
                f.seek(max(0, f.seek(0, 2) - 8192))
                if f.tell():
                    f.readline()
                for line in reversed(f.read().splitlines()):
                    try:
                        row = json.loads(line)
                    except ValueError:
                        continue
                    if "pos" in row:
                        return row
        except OSError:
            pass
        return None

    def stage(self):
        text = (self.run / "stdout.log").read_text(encoding="utf-8", errors="replace")
        return list(dict.fromkeys(STAGE_LINE.findall(text)))

    def wait_for(self, predicate, timeout, description):
        end = time.monotonic() + timeout
        while time.monotonic() < end and self.proc.poll() is None:
            row = self.latest()
            if row and predicate(row):
                self.event(description, sample=row)
                return row
            time.sleep(0.1)
        raise RuntimeError(f"Timeout at {description}; stages={self.stage()}, latest={self.latest()}")

    def tap(self, button):
        self.pad.write(buttons=self.live.encode_button_mask([button]))
        time.sleep(0.25)
        self.pad.reset()
        time.sleep(0.35)

    def capture(self, name):
        info = self.live.capture_window_png(self.proc.pid, self.run / f"{name}.png")
        self.event("capture", checkpoint=name, **{k: v for k, v in info.items() if k != "path"})

    def close(self):
        self.pad.reset()
        if self.proc.poll() is None:
            window = self.live.find_main_hwnd(self.proc.pid)
            if window:
                ctypes.windll.user32.PostMessageW(ctypes.c_void_p(window[0]), 0x0010, 0, 0)
            try:
                self.proc.wait(timeout=15)
            except subprocess.TimeoutExpired:
                self.proc.terminate()
                self.proc.wait(timeout=15)
        self.pad.close()
        self.stdout.close()
        self.event("game-closed", returncode=self.proc.returncode, stages=self.stage())
        for line in (self.run / "stdout.log").read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("[FH2] ") and re.search("flow-stage|road.?trip|festival.*(arrival|trigger)|event.*[Ii][Dd]", line, re.I):
                print(line, flush=True)
        self.probe.close()



def parse_owt(raw, lane=0.0):
    if not -1 <= lane <= 1:
        raise ValueError("lane must be a signed fraction of mounted road half-width")
    if len(raw) < 48 or raw[:4] != b"OWTM" or raw[-16:-12] != b"OWTM":
        raise ValueError("invalid OWTM header or trailer")
    version, _, _, segments, closed = struct.unpack_from(">5I", raw, 4)
    offset = 32 + segments * 32
    size = len(raw) - offset - 16
    if version != 2 or size < 96 or size % 48 or closed not in (0, 1):
        raise ValueError("invalid FH2 OWTM payload")
    # The original drive controller targets every other 48-byte AI point.
    points = []
    for i in range(offset, len(raw) - 16, 96):
        x, z, lx, lz = struct.unpack_from(">f4xf4xf4xf", raw, i)
        points.append((x + lane * lx, z + lane * lz))
    if not all(math.isfinite(x) and math.isfinite(z) for x, z in points):
        raise ValueError("nonfinite OWTM point")
    return points, bool(closed)


def read_save(path):
    text = path.read_text(encoding="utf8")
    return {line.split()[0]: line.split()[1:] for line in text.splitlines() if line.strip()}


def stages(mount, save, lane=0.0):
    trip = save["road_trip"]
    if len(trip) != 8 or trip[0] != "0" or trip[2] != "1":
        raise ValueError("expected a completed road trip with an earned destination set")
    with mount.database() as db:
        rows = db.execute("""
            SELECT d.EventId,t.RouteId,r.NumLaps FROM DestinationEvents d
            JOIN Races r ON r.EventId=d.EventId JOIN Tracks t ON t.Id=r.TrackId
            WHERE d.DestinationEventSetId=? AND d.RoadTripEventType=0 ORDER BY d.Id
            """, (int(trip[-1]),)).fetchall()
    if len(rows) != 4 or len({row[0] for row in rows}) != 4:
        raise ValueError("expected four distinct races in the earned event set")
    result = []
    for event, route, laps in rows:
        raw = mount.read("media/aiopenworld.zip", f"anthem/ribbon_00/route{route}.owt")
        points, closed = parse_owt(raw, lane)
        xml = mount.xml(f"media/tracks/anthem/ribbon_00/trackroute{route}.xml")
        grid = []
        for node in xml.iter("NamedTransform"):
            if node.get("name", "").startswith("start_location_"):
                pos = node.find("Transform")
                grid.append((float(pos.attrib["pos.x"]), float(pos.attrib["pos.z"])))
        if not grid or not 1 <= laps <= 10 or laps > 1 and not closed:
            raise ValueError(f"inconsistent grid or lap data for route {route}")
        result.append(dict(event=event, route=route, laps=laps, grid=grid, points=points, closed=closed))
    return result


def choose_stage(routes, grid_pos, save):
    active = save.get("active_series")
    # Allow the column corrections applied by build_grid_from_route_slots. Never
    # select the nearest distant start or use an earlier session as a reference.
    candidates = [r for r in routes if any(math.dist(grid_pos, p) < 3 for p in r["grid"])]
    if active:
        candidates = [r for r in candidates if r["event"] == int(active[1])]
    if len(candidates) != 1:
        raise ValueError(f"no unique mounted starting slot for {grid_pos}, checkpoint={active}")
    return candidates[0]


class RivalPace:
    """Optionally follow the front car with the pad to exercise improvement on a later replay."""

    def __init__(self, trace):
        self.trace = trace
        self.offset = 0
        self.fields = None
        self.cars = {}

    def limit(self):
        if not self.trace.exists():
            return math.inf
        with self.trace.open("rb") as stream:
            stream.seek(self.offset)
            for line in stream:
                if not line.endswith(b"\n"):
                    break
                self.offset += len(line)
                values = next(csv.reader([line.decode("ascii")]))
                if self.fields is None:
                    self.fields = values
                    continue
                record = dict(zip(self.fields, values, strict=True))
                if record["kind"] == "state":
                    self.cars[int(record["slot"])] = (float(record["distance_m"]), float(record["speed_mps"]))
        if 0 not in self.cars or len(self.cars) < 2:
            return math.inf
        distance, velocity = max(state for slot, state in self.cars.items() if slot)
        gap = distance - self.cars[0][0]
        # Allow passing the other cars. Ease off near the leader to leave a small gap.
        if gap > 35 or velocity < 5:
            return math.inf
        return 3.6 * max(8, velocity + (gap - 9) * 0.65)


def drive_stage(session, race, speed):
    route = str(race["route"])
    centerline, laps = race["points"], race["laps"]
    points = centerline * (laps + 1) if race["closed"] else centerline
    session.event("driving-stage", route=route, laps=laps, event_id=race["event"])
    follower = RoadFollower(points, speed)
    pace = RivalPace(session.run / "ai.csv") if getattr(session.args, "follow_leader", False) else None
    if speed > 120:
        follower.limits = race_speed_limits(points, follower.segment_lengths, speed)
    row = session.latest()
    nearest = min(range(len(centerline)), key=lambda j: math.dist(points[j], row["pos"][::2]))
    follower.cursor = 0 if nearest >= len(centerline) - 18 else nearest
    started_at = progress_at = time.monotonic()
    progress_cursor = recoveries = last_log = 0
    launch_checked = False
    while time.monotonic() - started_at < 1200 and session.proc.poll() is None:
        row = session.latest()
        if not row:
            raise RuntimeError("lost live telemetry")
        if row["shell_open"]:
            session.pad.reset()
            session.event("race-results", sample=row, waypoint=follower.cursor)
            time.sleep(3)
            session.capture("results-" + route)
            time.sleep(4)
            return
        if not launch_checked and row["speed_kmh"] > 45:
            session.capture("driving-" + route)
            launch_checked = True
        controls, off_course, _ = follower.controls(row, pace.limit() if pace else math.inf)
        now = time.monotonic()
        if follower.cursor > progress_cursor:
            progress_at, progress_cursor = now, follower.cursor
            recoveries = 0
        if now - last_log >= 5:
            session.event("driving", sample=row, controls=controls, waypoint=follower.cursor, off_course_m=off_course)
            last_log = now
        if now - progress_at > 3 and abs(row["speed_kmh"]) < 10 and recoveries < 5:
            session.pad.write(lt=220, lx=(-14000 if recoveries % 2 else 14000))
            time.sleep(2.5 + recoveries * 0.4)
            session.pad.reset()
            time.sleep(0.25)
            progress_at = time.monotonic()
            recoveries += 1
            continue
        if now - progress_at > 28:
            raise RuntimeError(f"Stalled near route point {follower.cursor} at {row}")
        session.pad.write(**controls)
        time.sleep(0.033)
    raise RuntimeError("No race results observed")


def run_series(session, races, save_path):
    session.wait_for(lambda row: row["screen"] == "title", 155, "title-ready")
    session.tap("START")
    save = read_save(save_path)
    if "active_series" in save:
        before = {"pos": list(map(float, save["position"]))}
        session.event("earned-series-checkpoint", progress=save["active_series"])
    else:
        before = session.wait_for(lambda row: row["shell_open"], 45, "career-series-picker")
        session.capture("career-series-picker")
        session.tap("A")
    index = int(save["active_series"][2]) if "active_series" in save else 0
    if not 0 <= index < len(races):
        raise RuntimeError("invalid earned checkpoint stage")
    initial_done = set(save.get("championships_done", []))
    driven = set()
    for stage in range(index, len(races)):
        row = session.wait_for(lambda row: not row["shell_open"] and
                               math.dist(row["pos"][::2], before["pos"][::2]) > 30, 45,
                               "grid-loaded" if stage == index else "next-grid")
        race = choose_stage(races, row["pos"][::2], save)
        if race["event"] in driven:
            raise RuntimeError("unexpected repeated event")
        driven.add(race["event"])
        previous = save.get("active_series")
        session.capture("grid-loaded-" + str(race["route"]))
        session.tap("A")
        time.sleep(0.4)
        drive_stage(session, race, session.args.speed)
        shutil.copyfile(save_path, session.run / f"after-{race['route']}.txt")
        save = read_save(save_path)
        active = save.get("active_series")
        if stage + 1 == len(races):
            added = set(save.get("championships_done", [])) - initial_done
            if active or not previous or previous[0] not in added:
                raise RuntimeError("final result did not persist championship completion")
            session.event("series-complete", series=previous[0], events=sorted(driven),
                          credits=save.get("credits"), xp=save.get("driver_xp"))
            return
        if (not active or int(active[2]) != stage + 1 or previous and previous[0] != active[0]
                or int(active[1]) not in {r["event"] for r in races} - driven):
            raise RuntimeError("race results did not persist expected next stage")
        session.event("stage-saved", series=active[0], next_event_id=int(active[1]), progress=int(active[2]),
                      credits=save.get("credits"), xp=save.get("driver_xp"))
        before = session.latest()
        session.tap("A")
        time.sleep(1)
        if session.latest()["shell_open"]:
            session.tap("A")
        time.sleep(1)
        if math.dist(session.latest()["pos"][::2], before["pos"][::2]) < 30:
            session.tap("X")


def prepare(run, source):
    source = source.resolve(strict=True)
    run = run.resolve()
    if run.is_relative_to(source) or not (source / SAVE).is_file():
        raise ValueError("choose a new run folder outside the earned profile")
    run.mkdir(parents=True, exist_ok=False)
    shutil.copytree(source, run / "profile")
    return run / "profile" / SAVE


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--profile", type=Path, default=PROFILE)
    parser.add_argument("--carview", type=Path, default=ROOT / "build/apps/carview/carview.exe")
    parser.add_argument("--iso", type=Path, default=os.environ.get("SHIFT_FH2_ISO"))
    parser.add_argument("--tu", type=Path, default=os.environ.get("SHIFT_FH2_TU"))
    parser.add_argument("--tool", type=Path, default=os.environ.get("SHIFT_RE_TOOL", ROOT / "build/apps/re-tool/shift-re-tool.exe"))
    parser.add_argument("--speed", type=float, default=72)
    parser.add_argument("--preflight", action="store_true")
    args = parser.parse_args()
    if not args.iso or not args.tu or not 0 < args.speed <= 300:
        parser.error("set --iso and --tu and use a positive driving speed up to 300")
    args.iso, args.tu = args.iso.resolve(strict=True), args.tu.resolve(strict=True)
    args.carview = args.carview.resolve(strict=True)
    mount = Mount(args.iso, args.tu, args.tool)
    path = prepare(args.run, args.profile)
    races = stages(mount, read_save(path))
    summary = [{k:v for k,v in r.items() if k not in ("points", "grid")} for r in races]
    report = mount.report("series", args.profile.name, summary)
    for key, file in (("carview", args.carview), ("save", path)):
        with file.open("rb") as f:
            report[key + "_sha256"] = hashlib.file_digest(f, "sha256").hexdigest()
    (args.run / "inputs.json").write_text(json.dumps(report, indent=2), encoding="utf8")
    print(summary, flush=True)
    if args.preflight:
        return
    session = Session(args, load_live_helpers())
    try:
        run_series(session, races, path)
    finally:
        session.close()


if __name__ == "__main__":
    main()
