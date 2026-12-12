"""Use public controller inputs and the observed vehicle pose to follow NAV roads or a mounted OWT line."""
import json
import math
import os
from pathlib import Path
import sys
import time

from oracle_session import latest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "race"))
import drive_series as control
from nav_path import read_roads, route_between
from fh2_activation import activations


def follow(session, points, speed, seconds, target=None, radius=0, race_event=None):
    driver = control.RoadFollower(points, speed)
    start = last_progress = last_log = time.monotonic()
    old_index = 0
    while session.proc.poll() is None and time.monotonic() - start < seconds:
        row = latest(session.trace)
        if not row or time.perf_counter_ns() - row["qpc_ns"] > 500000000 or not row.get("player"):
            print("No current vehicle sample")
            break
        if race_event is not None:
            activity = row["career"]
            if activity.get("event_id") != race_event or activity.get("place"):
                print("Career state changed", activity, flush=True)
                break
        p = row["player"]
        position = p["pos_local"]
        direction = p["fwd"]
        heading = math.atan2(direction[0], direction[2])
        state = dict(pos=position, speed_kmh=3.6 * abs(p["speed_mps"]), yaw_rad=heading)
        commands, off, remaining = driver.controls(state)
        now = time.monotonic()
        if target and math.dist(position, target) <= radius * 0.65:
            print("Inside activation", position, flush=True)
            if state["speed_kmh"] > 4:
                session.write(lt=235)
                time.sleep(min(1.8, state["speed_kmh"] / 34))
            break
        if not target and driver.cursor >= len(points) - 3:
            print("End of race line", flush=True)
            break
        if off > 32 or now - last_progress > 14:
            print("Lost line", off, driver.cursor, flush=True)
            break
        if driver.cursor > old_index:
            old_index = driver.cursor
            last_progress = now
        if now - last_log > 5:
            print(f"step {row['step']} point {driver.cursor}/{len(points)} offset {off:.1f} "
                  f"speed {state['speed_kmh']:.1f} steer {commands['lx']} rt {commands['rt']}", flush=True)
            last_log = now
        session.write(**commands)
        time.sleep(0.028)


def drive(session, args):
    if len(args) != 4 or args[0] not in ("event", "race"):
        raise ValueError("drive event|race EVENT_ID SPEED_KMH MAX_SECONDS")
    mode, event, speed, seconds = args[0], *map(int, args[1:])
    if not 0 < speed <= 180 or not 0 < seconds <= 1200:
        raise ValueError("Invalid speed or duration")
    mount = control.Mount(os.environ["SHIFT_FH2_ISO"], os.environ["SHIFT_FH2_TU"], os.environ["SHIFT_RE_TOOL"])
    target = None
    radius = 0
    if mode == "event":
        zone = activations(mount)[event]
        target, radius = zone["position"], zone["radius"]
        roads = read_roads(mount.read("media/tracks/anthem/anthem.nav"))
        start = latest(session.trace)["player"]["pos_local"][::2]
        points, length = route_between(roads, start, target[::2], False)
        print("Approach", target, radius, length, flush=True)
    else:
        with mount.database() as db:
            (route, laps), = db.execute("SELECT t.RouteId,r.NumLaps FROM Races r JOIN Tracks t "
                                        "ON t.Id=r.TrackId WHERE r.EventId=?", (event,)).fetchall()
        raw = mount.read("media/aiopenworld.zip", f"anthem/ribbon_00/route{route}.owt")
        points, closed = control.parse_owt(raw)
        start = latest(session.trace)["player"]["pos_local"][::2]
        nearest = min(range(len(points)), key=lambda i: math.dist(points[i], start))
        if math.dist(points[nearest], start) > 100:
            raise ValueError("Race line is too far from current car")
        points = points[nearest:] + (points * laps if closed else [])
    print(json.dumps(dict(mounted_inputs=mount.inputs)), file=session.stream, flush=True)
    follow(session, points, speed, seconds, target, radius, event if mode == "race" else None)
