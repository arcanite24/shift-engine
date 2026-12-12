"""Read solo Anthem career activation spheres through the mounted disc and title update.

These are interaction points. A TrackRoute grid, a cutscene placement and a
destination area's discovery volume are separate objects. Presence here does
not imply that this player's profile has unlocked the event.
"""
from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parent))
from fh2_inspect import Mount

OBJECTS = "media/tracks/anthem/ribbon_00/gameobjs.xml"
ARCHIVE = "media/gamemodes.zip"
ACTIVITIES = "anthem/career_event_activations.xml"


def activations(mount: Mount) -> dict[int, dict]:
    """Resolve each ActivityCareerEventActivation's exact TriggerZone.object by GameplayID."""
    objects = {}
    for obj in mount.xml(OBJECTS):
        key = obj.get("GameplayID", "").casefold()
        if key:
            objects.setdefault(key, []).append(obj)

    result = {}
    for activity in mount.xml(ARCHIVE, ACTIVITIES):
        if activity.get("type", "").casefold() != "activitycareereventactivation":
            continue
        name = activity.get("name", "").casefold()
        if not re.fullmatch(r"e[1-9][0-9]*", name):
            raise ValueError(f"Invalid career activation name {name!r}")
        event_id = int(name[1:])
        zones = activity.findall("TriggerZone")
        if event_id in result or len(zones) != 1:
            raise ValueError(f"Missing or ambiguous trigger for {name}")
        for loader in activity.iter("Behaviour"):
            if loader.get("id") == "CLoadIntoCareerRace" and loader.get("event_id", "").casefold() != name:
                raise ValueError(f"Race loader disagrees with {name}")
        zone = zones[0]
        ref = zone.get("object", "").casefold()
        matches = objects.get(ref, [])
        if len(matches) != 1 or len(matches[0].findall("Pos")) != 1:
            raise ValueError(f"Missing or ambiguous GameObjs placement for {name} ({ref})")
        pos = matches[0].find("Pos")
        try:
            point = [float(pos.attrib[axis]) for axis in ("x", "y", "z")]
            radius = float(zone.attrib["radius"])
            speed = float(zone.attrib["maxMPH"])
        except (KeyError, ValueError) as exc:
            raise ValueError(f"Incomplete activation data for {name}") from exc
        if not all(map(math.isfinite, [*point, radius, speed])) or radius <= 0 or speed < 0:
            raise ValueError(f"Invalid activation data for {name}")
        result[event_id] = {"position": point, "radius": radius, "max_mph": speed}
    if not result:
        raise ValueError("No solo career activation zones found")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=os.getenv("SHIFT_FH2_ISO"))
    parser.add_argument("--update", type=Path, default=os.getenv("SHIFT_FH2_TU"))
    parser.add_argument("--tool", type=Path, default=os.getenv("SHIFT_RE_TOOL") or Path(__file__).resolve().parents[2]
                        / "build/apps/re-tool" / ("shift-re-tool.exe" if os.name == "nt" else "shift-re-tool"))
    parser.add_argument("--event", type=int, action="append", help="Limit to this event ID (repeatable)")
    args = parser.parse_args()
    if not args.source or not args.update:
        parser.error("Supply --source and --update or SHIFT_FH2_ISO and SHIFT_FH2_TU")
    try:
        mount = Mount(args.source, args.update, args.tool)
        zones = activations(mount)
        if args.event:
            absent = sorted(set(args.event) - zones.keys())
            if absent:
                raise ValueError(f"No solo activation defined for {absent}")
            zones = {event: zones[event] for event in args.event}
        print(json.dumps(mount.report("activation", ACTIVITIES, zones), indent=2, allow_nan=False))
    except (ValueError, OSError, ET.ParseError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
