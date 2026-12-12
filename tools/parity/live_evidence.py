"""FH2 live proof. Recompute identities from configured inputs, never the report's paths."""
from __future__ import annotations

import hashlib
import json
import re
from argparse import ArgumentParser, Namespace
from pathlib import Path

from xpad_inputs import expand_xpad_schedule, load_and_validate_timeline, number, parse_json

ROOT = Path(__file__).resolve().parents[2]
COUNT = 7
SCHEMA = 2
FRAME_NS = 33_333_334
FLOORS = {
    "min_mean_ms_ssim": 0.75,
    "max_mean_delta_e00": 10.0,
    "max_lufs_delta_db": 3.0,
    "min_audio_envelope_corr": 0.70,
    "max_audio_octave_delta_db": 6.0,
}


def add_paths(parser: ArgumentParser, root: Path = ROOT) -> None:
    truth = root / ".local/truth/fh2"
    parser.add_argument("--carview", type=Path, default=root / "build/apps/carview/carview.exe")
    parser.add_argument("--oracle-bin-dir", type=Path, default=truth / "oracle-bin")
    parser.add_argument("--disc-dir", type=Path, default=truth / "assets/disc")
    parser.add_argument("--update-dir", type=Path, default=truth / "assets/update")
    parser.add_argument("--seeds-dir", type=Path, default=truth / "oracles/seeds")


def digest(obj) -> str:
    return hashlib.sha256(json.dumps(obj, sort_keys=True, allow_nan=False, separators=(",", ":")).encode()).hexdigest()


def file_digest(path: Path) -> str:
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def tree_digest(base: Path, files=None) -> str:
    if files is None:
        files = base.rglob("*")
    by_name = {p.relative_to(base).as_posix(): file_digest(p) for p in files if p.is_file()}
    if not by_name:
        raise ValueError(f"empty input tree {base}")
    return digest(by_name)


def require_file(path: Path) -> None:
    if not path.is_file() or not path.stat().st_size:
        raise ValueError(f"missing or empty input {path}")


def seed_identity(root: Path, seed: str) -> dict:
    if seed == "fresh":
        return {"id": seed, "oracle_sha256": digest({}), "shift_sha256": digest({})}
    if not isinstance(seed, str) or not re.fullmatch(r"[A-Za-z0-9_-]+", seed):
        raise ValueError("invalid seed")
    base = root / seed
    profile = base / "B13EBABEBABEBABE/4D530AA4/00000001/ForzaProfile"
    require_file(profile / "ForzaProfile")
    require_file(profile / "PlayerDatabase")
    require_file(base / "shift_state/games/fh2/saves/default/fh2_save.txt")
    files = (p for sub in ("B13EBABEBABEBABE", "0000000000000000") for p in (base / sub).rglob("*"))
    return {"id": seed, "oracle_sha256": tree_digest(base, files),
            "shift_sha256": tree_digest(base / "shift_state")}


def media_digest(base: Path, catalog_path: Path, layer: str) -> str:
    catalog = parse_json(catalog_path.read_bytes())
    if layer == "update" and (catalog.get("title_id"), catalog.get("media_id"), catalog.get("version")) != (
            "4D530AA4", "54FD9324", "0.0.0.9"):
        raise ValueError("expected the FH2 TU2 title and media")
    files = {f["path"].replace("\\", "/").casefold(): f["sha256"].lower() for f in catalog["files"]}
    actual = {p.relative_to(base).as_posix().casefold(): p for p in base.rglob("*") if p.is_file()}
    if len(files) != len(catalog["files"]) or len(files) != catalog["file_count"] or files.keys() != actual.keys():
        raise ValueError(f"{layer}: file inventory disagrees with {catalog_path}")
    for key, path in actual.items():
        if file_digest(path) != files[key]:
            raise ValueError(f"{layer}: content disagrees with catalog for {key}")
    return digest(files)


def build_identity(args: Namespace) -> dict:
    oracle = args.oracle_bin_dir / "lavender_shift.exe"
    for p in (oracle, args.carview, args.disc_dir / "default.xex", args.disc_dir / "media/db/gamedb.slt",
              args.update_dir / "default.xexp", args.update_dir / "media.zip"):
        require_file(p)
    tools = Path(__file__).resolve().parent
    sources = ["live_evidence.py", "xpad_inputs.py", "compare-live-session.py", "diff-trace.py",
               "diff-audio.py", "diff-visual.py"]
    return {
        "oracle_sha256": file_digest(oracle),
        "oracle_support_sha256": digest({f.name: file_digest(f) for f in args.oracle_bin_dir.iterdir()
                                         if f.suffix.lower() == ".dll" or f.name == "wasapi_pid_capture.exe"}),
        "carview_sha256": file_digest(args.carview),
        "disc_sha256": media_digest(args.disc_dir, args.disc_dir.parent / "disc-catalog.json", "disc"),
        "update_sha256": media_digest(args.update_dir, args.update_dir.parent / "update-catalog.json", "update"),
        "harness_sha256": digest({name: file_digest(tools / name) for name in sources}),
    }


def manifest(path: Path, timeline: dict, seed: dict, build: dict) -> dict:
    if load_and_validate_timeline(path) != timeline:
        raise ValueError("timeline changed during validation")
    return {"input_sha256": file_digest(path), "seed": seed, "build": build,
            "schedule_sha256": digest(expand_xpad_schedule(timeline["events"]))}


def configured(root: Path) -> dict:
    expected = {}
    for path in sorted((root / "config/parity").glob("*.xpad.json")):
        tl = load_and_validate_timeline(path)
        if tl["game"] != "fh2":
            continue
        key = tl["slice_id"]
        if path.name != key + ".xpad.json" or not key.startswith(f"slice{len(expected)}_"):
            raise ValueError(f"duplicate or unexpected timeline {path.name}")
        if not tl.get("events") or not tl.get("seed"):
            raise ValueError(f"missing seed or inputs for {key}")
        expected[key] = (path, tl)
    if len(expected) != COUNT:
        raise ValueError(f"expected {COUNT} distinct configured timelines")
    return expected


def strict_floors(path: Path) -> dict:
    doc = parse_json(path.read_bytes())
    if doc.get("schema_version") != 1:
        raise ValueError("unsupported parity guardrails schema")
    return thresholds(doc["strict_parity_floors"], FLOORS, required=True)


def thresholds(gates: dict, floors: dict, required=False) -> dict:
    result = {}
    for key, floor in floors.items():
        value = gates[key] if required else gates.get(key, floor)
        if not number(value):
            raise ValueError(f"invalid threshold {key}")
        result[key] = (min if key.startswith("max_") else max)(floor, value)
    return result


def metrics_pass(row: dict, floors: dict) -> bool:
    if (not isinstance(row, dict) or row.get("strict_parity_passed") is not True
            or row.get("passed") is not True or row.get("hard_fails") != [] or row.get("gate_failures") != []):
        return False
    for key, lo, hi in (
        ("mean_ms_ssim", floors["min_mean_ms_ssim"], 1),
        ("mean_delta_e00", 0, floors["max_mean_delta_e00"]),
        ("audio_lufs_delta_db", 0, floors["max_lufs_delta_db"]),
        ("audio_envelope_corr", floors["min_audio_envelope_corr"], 1),
        ("audio_max_oct_band_delta_db", 0, floors["max_audio_octave_delta_db"]),
    ):
        if not number(row.get(key)) or not lo <= row[key] <= hi:
            return False
    return True


def clock_record(meta: dict) -> dict:
    return {k: meta.get(k) for k in ("timeline_zero_qpc_ns", "first_frame_qpc_ns", "pad_writes", "exit_code")}


def clock_valid(clock: dict, timeline: dict) -> bool:
    zero, frame = clock.get("timeline_zero_qpc_ns"), clock.get("first_frame_qpc_ns")
    if type(zero) is not int or type(frame) is not int or not 0 < frame <= zero:
        return False
    if type(clock.get("exit_code")) is not int or clock["exit_code"] != 0:
        return False
    schedule = expand_xpad_schedule(timeline["events"])
    writes = clock.get("pad_writes")
    if not isinstance(writes, list) or len(writes) != len(schedule):
        return False
    prev = zero
    for write, (target, state) in zip(writes, schedule):
        stamp = write.get("qpc_ns")
        if type(stamp) is not int or stamp < prev or abs(stamp - zero - round(target * 1e9)) > FRAME_NS:
            return False
        if digest(write.get("state")) != digest(state):
            return False
        prev = stamp
    return True


def trace_record(trace: dict) -> dict:
    return {"valid": trace.get("valid"), "dropped": trace.get("dropped"),
            "zeros": trace.get("zeros"), "errors": trace.get("errors"),
            "brackets": [cp.get("bracket_ns") for cp in trace.get("checkpoints", [])]}


def trace_valid(trace: dict, clocks: dict, timeline: dict) -> bool:
    if trace.get("valid") is not True or trace.get("errors") != [] or trace.get("dropped") != {"oracle": 0, "shift": 0}:
        return False
    if len(trace["brackets"]) != len(timeline["checkpoints"]):
        return False
    for side in ("oracle", "shift"):
        clock = clocks[side]
        if not clock_valid(clock, timeline) or trace["zeros"][side] != clock["timeline_zero_qpc_ns"]:
            return False
        for cp, bracket in zip(timeline["checkpoints"], trace["brackets"]):
            before, after = bracket[side]
            target = trace["zeros"][side] + round(cp["t_s"] * 1e9)
            if type(before) is not int or type(after) is not int or not before < target < after:
                return False
            if max(target - before, after - target) > FRAME_NS:
                return False
    return True


def visual_valid(row: dict, timeline: dict) -> bool:
    points = row["visual_samples"]
    if [p["id"] for p in points] != [cp["id"] for cp in timeline["checkpoints"]]:
        return False
    for name, aggregate, hi in (("ms_ssim", "mean_ms_ssim", 1), ("mean_delta_e00", "mean_delta_e00", 1000)):
        values = [p[name] for p in points]
        if not all(number(value) and 0 <= value <= hi for value in values):
            return False
        if sum(values) / len(values) != row[aggregate]:
            return False
    return True


def validate_live(doc: dict | None, args: Namespace, root: Path = ROOT, *, build=None) -> dict:
    """Never trust cached counters or a self-reported manifest, even on a seven-row document."""
    results = {"slices_total": COUNT, "slices_passed": 0, "slices_smoke_passed": 0,
               "pass_rate_pct": 0.0, "smoke_pass_rate_pct": 0.0, "errors": [], "valid": False}
    errors = results["errors"]
    try:
        if not isinstance(doc, dict) or doc.get("schema_version") != SCHEMA or doc.get("game") != "fh2":
            raise ValueError("live evidence missing or unsupported schema")
        rows = doc.get("slices")
        expected = configured(root)
        if not isinstance(rows, dict) or not rows or not rows.keys() <= expected.keys():
            raise ValueError("empty or unconfigured live evidence")
        floors = strict_floors(root / "config/parity-guardrails.json")
        if build is None:
            build = build_identity(args)
        seeds = {}
        for key, (path, tl) in expected.items():
            if key not in rows:
                errors.append(f"{key}: missing")
                continue
            row = rows[key]
            if tl["seed"] not in seeds:
                seeds[tl["seed"]] = seed_identity(args.seeds_dir, tl["seed"])
            current = manifest(path, tl, seeds[tl["seed"]], build)
            if row.get("manifest") != current:
                errors.append(f"{key}: stale or mismatched input, build, media or seed")
                continue
            if row.get("smoke_passed") is True and row.get("hard_fails") == [] and row.get("smoke_gate_failures") == []:
                results["slices_smoke_passed"] += 1
            if not metrics_pass(row, thresholds(tl["gates"], floors)) or not visual_valid(row, tl):
                errors.append(f"{key}: strict flag, metrics or checkpoints failed")
            elif not trace_valid(row["trace"], row["clocks"], tl):
                errors.append(f"{key}: invalid trace, input clock or shutdown")
            else:
                results["slices_passed"] += 1
    except (ValueError, TypeError, AttributeError, KeyError, OSError, OverflowError) as exc:
        errors.append(f"invalid live evidence: {exc}")
    results["pass_rate_pct"] = round(100 * results["slices_passed"] / COUNT, 2)
    results["smoke_pass_rate_pct"] = round(100 * results["slices_smoke_passed"] / COUNT, 2)
    results["valid"] = not errors and results["slices_passed"] == COUNT
    return results
