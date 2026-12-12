"""Reconcile opponent reset probes with verified race windows and mounted AI settings."""
import argparse
from collections import Counter
import hashlib
import json
import math
import os
from pathlib import Path
import sys

import live_evidence as live
from vehicle_evidence import field, require

sys.path.insert(0, str(live.ROOT / "tools/re"))
from fh2_inspect import Mount


def settings(mount):
    root = mount.xml("media/gametunablesettings.zip", "airacing.xml")
    configs = {}
    for group in root.findall("./Settings"):
        name = group.get("name")
        require(name and name not in configs, "Missing or duplicate AI profile")
        reset, = group.findall("./Batch/MetaAIDriver/ResetParameters")
        limits = {k: float(reset.attrib[k]) for k in ("ResetIfGoingThisSlow_Speed_mpers",
                  "ResetIfGoingThisSlow_MinTime", "ResetIfFellThisLow")}
        require(all(math.isfinite(v) for v in limits.values()), "Invalid reset settings")
        configs[name] = limits
    require(configs and all(v == next(iter(configs.values())) for v in configs.values()),
            "Profiles disagree or missing. Identify the active profile before comparing thresholds.")
    return configs


class Driver:
    def __init__(self, limits):
        self.limits = limits
        self.stats = Counter(checks=0, falls=0, requests=0, placements=0)
        self.slow = self.longest = 0
        self.events = []
        self.flags = (0, 0)
        self.armed = self.request = None
        self.matches = []

    def observe(self, step, dt, car):
        probes = car["probes"]
        ai = probes["ai"]
        if ai is None:
            self.armed = self.request = None
            self.slow = 0
            self.stats["unreadable_ai"] += 1
            self.stats["placements"] += probes["placements"]
            return
        flags = (ai["latch"], ai["pending"])
        require(all(type(n) is int and n in (0, 1) for n in flags), "Invalid AI flags")
        branches = {k: ai[k] for k in ("waypoint_branch", "distance_branch", "slow_branch",
                                        "inverted_branch", "fall_branch")}
        counts = dict(checks=ai["checks"], falls=ai["fall_branch"], requests=ai["requests"],
                      placements=probes["placements"])
        require(all(type(n) is int and n >= 0 for n in (*counts.values(), *branches.values())), "Invalid counts")
        self.stats.update(counts)
        speed = math.hypot(*car["vel"])
        if counts["checks"]:
            self.stats["checked_ticks"] += 1
            self.stats["below_height"] += int(car["pos_local"][1] < self.limits["ResetIfFellThisLow"])
        if counts["checks"] and speed < self.limits["ResetIfGoingThisSlow_Speed_mpers"]:
            self.slow += dt
            self.longest = max(self.slow, self.longest)
        else:
            self.slow = 0
        writers = [k for k, value in branches.items() if value]
        if writers or counts["placements"] or counts["requests"] or flags != self.flags:
            self.events.append(dict(step=step, pos=car["pos_local"], speed=speed, flags=flags,
                                    branches=branches, **counts))
        # Never bridge a cleared latch, a missing observation or a different vehicle.
        if writers:
            self.armed = (step, writers)
        if counts["requests"]:
            self.request = (step, self.armed) if self.armed else None
        if counts["placements"] and self.request:
            issued, (written, reasons) = self.request
            self.matches.append(dict(branch_step=written, reasons=reasons, request_step=issued,
                                     placement_return_step=step))
        if not flags[0]:
            self.armed = None
        if not flags[1]:
            self.request = None
        self.flags = flags

    def report(self):
        return dict(stats=self.stats, longest_checked_slow_interval_s=self.longest,
                    events=self.events, linked_windows=self.matches)


def inspect(folder, observations, limits):
    raw = folder / "oracle/oracle_trace.jsonl"
    run = live.parse_json((folder / "diagnostic.json").read_bytes())
    digest = run["trace_sha256"]
    require(digest in observations, "Unexpected or duplicate race recording")
    obs = observations.pop(digest)
    drivers = {a["lifetime"]: Driver(limits) for a in obs["ai"].values()}
    require(len(drivers) == obs["opponents"] > 0, "Ambiguous lifetime")
    start, end = obs["start_step"], obs["last_step"]
    expected = start
    identity = hashlib.sha256()
    with raw.open("rb") as stream:
        for line in stream:
            identity.update(line)
            if not line.startswith(b'{"event":"sim_tick"'):
                continue
            row = live.parse_json(line)
            if not start <= row["step"] <= end:
                continue
            require(expected == row["step"] and live.number(row["dt"]) and row["dt"] >= 0, "Invalid step")
            expected += 1
            cars = {c["id"]: c for c in field(row) if not c["is_player"]}
            require(cars.keys() == drivers.keys(), "Changed AI roster")
            for uid, driver in drivers.items():
                driver.observe(row["step"], row["dt"], cars[uid])
    require(expected == end + 1 and identity.hexdigest() == digest, "Changed or incomplete race trace")
    require(all(sum(d.stats[k] for d in drivers.values()) == obs["recovery"][k]
                for k in ("checks", "falls", "requests", "placements")), "Contradictory recovery totals")
    return dict(event=obs["career"]["event_id"], trace_sha256=digest,
                drivers={uid: d.report() for uid, d in drivers.items()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("verified_chain", type=Path)
    parser.add_argument("captures", type=Path, nargs="+")
    parser.add_argument("--require-placement", action="store_true")
    args = parser.parse_args()
    raw = args.verified_chain.read_bytes()
    record = live.parse_json(raw)
    require(record["profile_chain_verified"] is True and record["original_seed_verified"] is True
            and not record["missing_routes"] and not record["missing_corroborated_results"]
            and not record["rejected_captures"], "Require a verified original profile chain")
    observations = {o["trace_sha256"]: o for s in record["stages"] for o in s["grid_observations"]}
    require(len(observations) == len(record["stages"]) == len(args.captures), "Wrong number of observations")
    mount = Mount(*(os.environ[k] for k in ("SHIFT_FH2_ISO", "SHIFT_FH2_TU", "SHIFT_RE_TOOL")))
    profiles = settings(mount)
    results = [inspect(folder, observations, next(iter(profiles.values()))) for folder in args.captures]
    count = sum(len(d["linked_windows"]) for r in results for d in r["drivers"].values())
    print(json.dumps(dict(chain_sha256=hashlib.sha256(raw).hexdigest(), profiles=profiles, inputs=mount.inputs,
                          results=results, linked_windows=count,
                          limits="Supplement to verified chain. Speed and height are sampled car values. "
                                 "An observed placement return does not establish a successful reset."),
                     indent=2, allow_nan=False))
    return 1 if args.require_placement and not count else 0


if __name__ == "__main__":
    sys.exit(main())
