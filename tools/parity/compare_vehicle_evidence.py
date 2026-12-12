"""Compare observed race fields on one mounted grid, without equating unrelated simulation steps."""
import argparse
import json
import os
from pathlib import Path
import re
import runpy
import sys

import live_evidence as live
from vehicle_evidence import inspect_trace, require, xz

sys.path.insert(0, str(live.ROOT / "tools/re"))
import collision
import collision_series as series


def bind(rows, grid):
    """The native car vector is player-first. Reordering opponents must not change the identity join."""
    require(len(grid) >= 2 and set(rows) == set(range(len(grid))), "Incomplete Shift field")
    mapping = {}
    for slot, samples in rows.items():
        first = samples[0]
        pos = [first[k] for k in "xyz"]
        # Shift grounds and settles the field before its first observation. Keep the
        # matching envelope well inside each cell and disclose the displacement.
        matches = [name for name, origin in grid.items() if xz(origin, pos) <=
                   min(1.0, min(xz(origin, p) for n, p in grid.items() if n != name) / 4)]
        require(len(matches) == 1 and matches[0] not in mapping, "Ambiguous Shift starting location")
        mapping[matches[0]] = slot
    return mapping


def verify_runs(args, oracle, shift):
    require(oracle["diagnostic_only"] is True and shift["diagnostic_only"] is True, "Expected diagnostic captures")
    require(oracle["manifest"] == shift["manifest"] and oracle["coast_s"] == shift["coast_s"]
            and live.number(shift["coast_s"]) and shift["coast_s"] > 0, "Dissimilar observations")
    require(oracle["codegen_fingerprint"] and oracle["codegen_fingerprint"] == shift["codegen_fingerprint"],
            "Different code generation")
    matches = [(p, tl) for p, tl in live.configured(live.ROOT).values()
               if live.file_digest(p) == oracle["manifest"]["input_sha256"]]
    require(len(matches) == 1, "Unconfigured timeline")
    path, timeline = matches[0]
    seed = live.seed_identity(args.seeds_dir, timeline["seed"])
    require(live.manifest(path, timeline, seed, live.build_identity(args)) == oracle["manifest"], "Stale inputs")
    clocks = {}
    for side, record in (("oracle", oracle), ("shift", shift)):
        run = record["runs"][side]
        clocks[side] = live.clock_record(run)
        require(not run["crashed"] and run["label"] == side and live.clock_valid(clocks[side], timeline),
                f"Bad run clock for {side}")
    return clocks, timeline


def shift_loss(bracket, samples, player):
    if not bracket:
        return None
    a, b = bracket["before"], bracket["after"]
    require(b["t"] > a["t"], "Invalid loss bracket")
    t = round(b["t"], 5)
    gap = xz(b["position"], player[t]) if t in player else None
    return dict(before_s=a["t"], first_air_s=b["t"], qpc_ns=b["sample_qpc_ns"], gate=b["gate"], lap=b["lap"],
                pos=b["position"], gap_m=gap, next_contact_s=next((r["t"] for r in samples
                if r["t"] > t and r["wheels"]), None), active_meshes=bracket["active_meshes"],
                prior_support=[p["tile"] for p in a["wheels"] if p["contact"]],
                rays_attempted=sum(p["attempted"] for p in b["wheels"]), hits=sum(p["hit"] for p in b["wheels"]))


def compare(args):
    od, sd = args.oracle_run.resolve(), args.shift_run.resolve()
    oracle, shift = (live.parse_json((d / "diagnostic.json").read_bytes()) for d in (od, sd))
    clocks, tl = verify_runs(args, oracle, shift)
    ot, st = od / "oracle/oracle_trace.jsonl", sd / "shift/shift_telemetry.jsonl"
    require(f"--lavender_oracle_trace={ot}" in oracle["runs"]["oracle"]["cmd"]
            and str(st) in shift["runs"]["shift"]["cmd"], "Trace paths do not match run")
    diff = runpy.run_path(str(Path(__file__).with_name("diff-trace.py")))["analyze_traces"]
    zeros = {side: clock["timeline_zero_qpc_ns"] for side, clock in clocks.items()}
    trace = live.trace_record(diff(ot, st, tl["checkpoints"], oracle_timeline_zero_qpc_ns=zeros["oracle"],
                                   shift_timeline_zero_qpc_ns=zeros["shift"]))
    require(live.trace_valid(trace, clocks, tl), f"Incomplete trace alignment {trace}")
    raw = [st.parent / name for name in ("race.csv", "shift_stdout.log", "collision.jsonl", "stream.csv")]
    files = [ot, st, *raw]
    digests = {p.name: live.file_digest(p) for p in files}
    original, ticks, grid = inspect_trace(ot, args.source, args.update, args.tool)
    require(original.get("residency", {}).get("supported_windows"), "Missing original wheel support observations")
    route = int(re.search(r"(\d+)\.xml$", original["route"])[1])
    runs, routes = series.read_runs(raw[0]), series.read_routes(raw[1])
    require(len(routes) == len(runs) == 1 and routes[0][0] == route and routes[0][2] == len(grid),
            "Different route or race count")
    field = runs[1]
    mapping = bind(field, grid)
    detail = series.validate(raw[2], runs, routes, raw[3])
    losses = {l["after"]["slot"]: l for l in detail.pop("first_losses")}
    player = {r["t"]: [r[k] for k in "xyz"] for r in field[0]}
    world = collision.World(collision.Mount(args.source, args.update, args.tool))
    threshold = world.mount.reset_threshold(args.profile)
    vehicles = {}
    for uid, car in original.pop("vehicles").items():
        name = car["grid"]
        slot = mapping[name]
        require(car["player"] == (slot == 0), "Player starting locations disagree")
        samples = field[slot]
        require(samples[-1]["finished"] or samples[-1]["t"] == field[0][-1]["t"], "Short vehicle observation")
        require(all(abs(r["length_m"] - routes[0][1]) <= 0.05001 for r in samples), "Route length mismatch")
        loss = shift_loss(losses.get(slot), samples, player)
        for observed in (loss, car["first_loss"]):
            if observed:
                x, _, z = observed["pos"]
                observed["static_origin"] = world.ground(x, z, route)
        offset = xz(grid[name], [samples[0][k] for k in "xyz"])
        vehicles[name] = dict(oracle=dict(id=uid, **car), shift=dict(slot=slot, grid_offset_m=offset, first_loss=loss,
                               min_y=min(r["y"] for r in samples), last_t=samples[-1]["t"]))
    end = tl["duration_s"] + oracle["coast_s"]
    for side, last in (("oracle", ticks[-1]["qpc_ns"]), ("shift", field[0][-1]["qpc_ns"])):
        require(last - zeros[side] >= (end - 0.2) * 1e9, f"Truncated {side} coast")
    require(digests == {p.name: live.file_digest(p) for p in files}, "Capture changed during verification")
    return dict(manifest=oracle["manifest"], source_sha256=digests, trace=trace, oracle=original, shift=detail,
                collision_inputs=world.mount.assets,
                vehicles=vehicles, threshold_profile=args.profile, threshold_y=threshold,
                limits=["Paired by start transform only. Vehicle ID, tick number and gate indices are local.",
                        "Shift samples can miss short losses. Static ground at the vehicle origin is not a wheel hit.",
                        "The profile threshold is a comparison reference. Only an observed reset proves recovery."])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    live.add_paths(parser)
    parser.add_argument("oracle_run", type=Path)
    parser.add_argument("shift_run", type=Path)
    parser.add_argument("--source", default=os.getenv("SHIFT_FH2_ISO"))
    parser.add_argument("--update", default=os.getenv("SHIFT_FH2_TU"))
    parser.add_argument("--tool", default=os.getenv("SHIFT_RE_TOOL", collision.TOOL))
    parser.add_argument("--profile", default="default")
    args = parser.parse_args()
    if not args.source or not args.update:
        parser.error("Supply both --source and --update")
    print(json.dumps(compare(args), indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
