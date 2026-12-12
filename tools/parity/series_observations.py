"""Find observed Lavender grids for the mounted destination. A matching grid establishes a start only."""
import argparse
import json
import os
from pathlib import Path
import sys

import live_evidence as live
import oracle_progress
import vehicle_evidence as vehicle
from vehicle_evidence import require

sys.path.insert(0, str(live.ROOT / "tools/re"))
import fh2_series_report as series
from compare_vehicle_evidence import bind


def loss_reference(args, world, grids):
    current = series.inspect(args.series, args.profile, args.source, args.update, args.tool, args.carview)["trace"]
    history = series.collision_series.analyze_series(args.compare_loss, world, current["profile"])
    loss = series.compare_first_loss(history, current, args.series)
    require(not loss["missing"], "No matching Shift sample")
    race, = [r["race"] for r in current["races"] if r["route"] == loss["route"]]
    names = []
    for folder, report in ((args.series, current), (args.compare_loss, history)):
        path = folder / "ai.csv"
        native = series.collision_series.read_runs(path)
        require(live.file_digest(path) == report["source_sha256"]["ai.csv"], "Changed starting field")
        mapping = bind(native[race], grids[loss["route"]])
        name, = [key for key, slot in mapping.items() if slot == loss["slot"]]
        names.append(name)
    require(names[0] == names[1], "First-loss slot has different grid positions")
    return dict(grid=names[0], shift=loss)


def contact_gap(window, uid, step):
    """Bracket the zero-contact interval without mistaking recontact for a placement."""
    def car(i):
        return next(c for c in window[i]["vehicles"] if c["id"] == uid)

    start = end = step - window[0]["step"]
    while start and not any(car(start - 1)["wheel_contact"]):
        start -= 1
    while end < len(window) and not any(car(end)["wheel_contact"]):
        end += 1
    samples = [car(i) for i in range(start, end)]
    return dict(first_step=window[start]["step"], length=len(samples),
                previous=car(start - 1)["probes"] if start else None,
                recontact_step=window[end]["step"] if end < len(window) else None,
                returned=car(end)["probes"] if end < len(window) else None,
                branches=sorted({s["step_branch"] for s in samples}),
                min_y=min(s["pos_local"][1] for s in samples),
                accepted=sum(sum(s["probes"]["wheel_accepted"]) for s in samples),
                requests=sum((s["probes"]["ai"] or {}).get("requests", 0) for s in samples),
                placements=sum(s["probes"]["placements"] for s in samples))


def nearest_support(window, field, reference, lattice, mutations):
    """Spatial comparison only. Preserve QPC and raw lap cursor for each closest approach."""
    uid, = [i for i, c in field.items() if c["grid"] == reference["grid"] and not c["player"]]
    point = reference["shift"]["baseline"]["first_air"]
    target = [point[k] for k in "xyz"]
    closest, visits = {}, []
    cell = lattice.cell(*target[::2])
    require(cell is not None and cell == point["ground"]["cell"], "Unmatched loss cell")
    inside = False
    for row in window:
        car = next(c for c in row["vehicles"] if c["id"] == uid)
        probes = car["probes"]
        tracker = probes["checkpoints"]
        delta = vehicle.xz(car["pos_local"], target)
        sample = dict(step=row["step"], qpc_ns=row["qpc_ns"], xz_offset_m=delta, vel=car["vel"],
                      pos=car["pos_local"], branch=car["step_branch"], wheels=sum(car["wheel_contact"]), probes=probes)
        if tracker and (tracker["wraps"] not in closest or closest[tracker["wraps"]]["xz_offset_m"] > delta):
            closest[tracker["wraps"]] = sample
        entered = lattice.cell(*car["pos_local"][::2]) == cell
        if entered:
            if not inside:
                visits.append(dict(first_step=row["step"], nearest=sample, no_contact_samples=0))
            visit = visits[-1]
            visit["last_step"] = row["step"]
            visit["no_contact_samples"] += int(not sample["wheels"])
            if delta < visit["nearest"]["xz_offset_m"]:
                visit["nearest"] = sample
        inside = entered
    require(closest, "Missing tracker for affected grid position")
    for visit in visits:
        point = visit["nearest"]
        point["last_cell_mutation"] = next((m for m in reversed(mutations) if m["qpc_ns"] <= point["qpc_ns"]), None)
        if not point["wheels"]:
            visit["contact_gap"] = contact_gap(window, uid, point["step"])
    return dict(lifetime=uid, nearest_by_wrap=list(closest.values()), cell=cell, visits=visits,
                limits="Each contiguous cell visit is independent of checkpoint wraps and laps. "
                       "No time, driver or trajectory equivalence implied.")


def grid_windows(rows, grid):
    """Find each distinct lifetime that visited the grid, including in a multi-race recording."""
    seen = set()
    for index, row in enumerate(rows):
        if row["car_count"] != len(grid):
            continue
        cars = row["vehicles"]
        if not cars or any(not c or not c.get("pos_local") for c in cars):
            continue
        if not any(vehicle.xz(cars[0]["pos_local"], pos) <= 0.1 for pos in grid.values()):
            continue
        try:
            _, mapping = vehicle.find_grid([row], grid)
        except ValueError:
            continue
        key = frozenset(mapping)
        if key in seen:
            continue
        seen.add(key)
        end = index + 1
        while end < len(rows):
            later = rows[end]
            field = later.get("vehicles") or []
            if (later["mode"] != row["mode"] or len(field) != len(grid)
                    or {c["id"] for c in field if c} != key):
                break
            end += 1
        yield rows[index:end]


def candidates(rows, opened, route, grid, gates, expected=None, reference=None, lattice=None, mutations=()):
    if route not in opened:
        return []
    results = []
    for window in grid_windows(rows, grid):
        require(len(window) > 1, "Only one grid sample")
        field = vehicle.analyze(window, grid, gates)["vehicles"]
        require(all(c.get("probes", {}).get("samples") == len(window) for c in field.values()),
                "Missing wheel probes")
        opponents = [c for c in field.values() if not c["player"]]
        require(all(c["probes"]["checks"] and c["travel_xz_m"] > 0 for c in opponents),
                "Unknown AI activity")
        totals = {k: sum(c["probes"][k] for c in opponents) for k in ("checks", "falls", "requests", "placements")}
        owner = None
        if expected is not None and "career" in window[0]:
            owner = oracle_progress.progress(window, rows, *expected)
        results.append(dict(start_step=window[0]["step"], last_step=window[-1]["step"], career=owner,
                            near_native_loss=nearest_support(window, field, reference, lattice, mutations) if reference else None,
                            opponents=len(opponents), recovery=totals,
                            ai={c["grid"]: dict(branches=c["branches"], transitions=c["transitions"],
                                lifetime=uid, observed_ai_ticks=c["probes"]["ai_samples"],
                                recovery_flags=c["probes"].get("recovery_flags"),
                                support_by_branch=c["support_by_branch"],
                                checkpoints=c["probes"]["checkpoint_changes"],
                                min_y=c["min_y"], max_gap_m=c["max_gap_m"], travel_xz_m=c["travel_xz_m"],
                                recovery_events=c["probes"]["recovery_events"])
                                for uid, c in field.items() if not c["player"]},
                            first_losses={c["grid"]: c["first_loss"] for c in opponents}))
    return results


def inspect(args):
    record = live.parse_json((args.series / "inputs.json").read_bytes())
    mount = series.fh2_inspect.Mount(args.source, args.update, args.tool)
    stages = series.verify_inputs(record, args.profile, mount, args.carview)
    with mount.database() as db:
        ids = {}
        for stage in stages:
            (race,), = db.execute("SELECT Id FROM Races WHERE EventId=?", (stage["event"],)).fetchall()
            ids[stage["route"]] = stage["event"], race
    routes = {}
    summary = {}
    for stage in stages:
        key = f"media/tracks/anthem/ribbon_00/trackroute{stage['route']}.xml"
        asset, grid, gates = vehicle.mounted_grid(key, args.source, args.update, args.tool)
        require(record["inputs"][key]["sha256"] == asset["sha256"], "Route changed during verification")
        routes[key] = grid, gates
        summary[key] = dict(event=stage["event"], route=stage["route"], grid_observations=[])
    world = series.collision.World(series.collision.Mount(args.source, args.update, args.tool))
    reference = loss_reference(args, world, {summary[k]["route"]: v[0] for k, v in routes.items()}) if args.compare_loss else None
    captures = []
    for folder in args.captures:
        path = (folder / "oracle/oracle_trace.jsonl").resolve(strict=True)
        meta_path = folder / "diagnostic.json"
        if not meta_path.exists():
            meta_path = folder / "session_parity.json"
        run = live.parse_json(meta_path.read_bytes())
        meta = run.get("oracle_run") or run["runs"]["oracle"]
        require(run["manifest"]["build"] == args.build and meta["exit_code"] == 0 and meta["crashed"] is False
                and f"--lavender_oracle_trace={path}" in meta["cmd"], "Mixed builds, wrong trace or invalid exit")
        digest = live.file_digest(path)
        require(not any(c["sha256"] == digest for c in captures), "Repeated recording")
        rows, opened = vehicle.read_samples(path)
        controller = oracle_progress.validate_journal(folder, run, path, rows) if run.get("interactive") else None
        require(all("observed_entries" in row for row in rows), "Missing instrumented simulation trace")
        # A buffered wheel observation can span a commit or eviction. Reject the
        # whole recording for support evidence and retain the reason in the inventory.
        try:
            cell = reference["shift"]["baseline"]["first_air"]["ground"]["cell"] if reference else None
            residency = vehicle.residency(path, world.index.records, watch_cell=cell)
        except ValueError as exc:
            captures.append(dict(path=str(path), sha256=digest, opened_routes=sorted(opened), ticks=len(rows),
                                 rejected=str(exc)))
            continue
        for key, (grid, gates) in routes.items():
            number = summary[key]["route"]
            target = reference if reference and number == reference["shift"]["route"] else None
            for observation in candidates(rows, opened, key, grid, gates, ids[number], target, world.index,
                                          residency["watched"]):
                summary[key]["grid_observations"].append(dict(trace_sha256=digest, **observation))
        require(digest == live.file_digest(path), "Trace changed during inspection")
        captures.append(dict(path=str(path), sha256=digest, opened_routes=sorted(opened), ticks=len(rows),
                             controller=controller, supported_windows=residency["supported_windows"],
                             timed_windows=residency["timed_windows"]))
        del rows
    missing = [s["route"] for s in summary.values() if not s["grid_observations"]]
    missing_results = [s["event"] for s in summary.values()
                       if not any((o["career"] or {}).get("corroborated_place") for o in s["grid_observations"])]
    if args.require_chain:
        oracle_progress.verify_chain(captures, list(summary.values()), record["inputs"], args.original_profile)
    return dict(captures=captures, stages=list(summary.values()), missing_routes=missing,
                first_loss_reference=reference,
                profile_chain_verified=args.require_chain,
                original_seed_verified=args.original_profile is not None,
                missing_corroborated_results=missing_results,
                rejected_captures=sum("rejected" in c for c in captures),
                limits="Grid observations do not establish race finishes, award amounts or parity.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    live.add_paths(parser)
    parser.add_argument("series", type=Path)
    parser.add_argument("captures", type=Path, nargs="+", help="Paired run or diagnostic directories")
    parser.add_argument("--profile", type=Path, default=series.drive_series.PROFILE)
    parser.add_argument("--compare-loss", type=Path, help="Earlier Shift series with a bracketed fall")
    parser.add_argument("--require-results", action="store_true", help="Require agreement of both place observers")
    parser.add_argument("--require-chain", action="store_true", help="Require one result per linked profile in order")
    parser.add_argument("--original-profile", type=Path, help="Also verify the initial closed Lavender seed")
    parser.add_argument("--source", default=os.getenv("SHIFT_FH2_ISO"))
    parser.add_argument("--update", default=os.getenv("SHIFT_FH2_TU"))
    parser.add_argument("--tool", default=os.getenv("SHIFT_RE_TOOL", series.collision.TOOL))
    args = parser.parse_args()
    if args.original_profile and not args.require_chain:
        parser.error("--original-profile requires --require-chain")
    if not args.source or not args.update:
        parser.error("Supply both --source and --update")
    args.build = live.build_identity(args)
    result = inspect(args)
    print(json.dumps(result, indent=2, allow_nan=False))
    return 1 if (result["missing_routes"] or result["rejected_captures"]
                 or args.require_results and result["missing_corroborated_results"]) else 0


if __name__ == "__main__":
    sys.exit(main())
