#!/usr/bin/env python3
"""White-box Oracle vs Shift runtime trace & trajectory diff analyzer.

Reads:
  - Oracle JSONL emitted by lavender_shift.exe (`--lavender_oracle_trace=...`):
      {"event":"file_open","t_ms":...,"path":"..."}
      {"event":"loading_screen","t_ms":...,"min_s":...}
      {"event":"sim_tick","t_ms":...,"mode":...,"tod_s":...,"cam":...,"player":{"pos":[x,y,z],...}}
  - Shift telemetry JSONL emitted by carview.exe (`--physics-jsonl ...`):
      {"t_s":...,"screen":"...","car":"...","pos":[x,y,z],"speed_kmh":...,"rpm":...,"gear":...}

Produces a structured trajectory divergence report (spawn error, mean/max XZ & 3D position error,
speed/gear/RPM delta, TimeOfDay & camera ground truth) and categorized asset-open inventory
(world/PVS/props/crowds, UI4 scenes & loading cards, FMOD banks, FMVs, XMLs).
"""
from __future__ import annotations

import argparse
import bisect
import json
import math
import sys
import tempfile
from pathlib import Path
from typing import Any


sys.path.insert(0, str(Path(__file__).resolve().parent))
from live_evidence import FRAME_NS
from xpad_inputs import number, parse_json, load_and_validate_timeline


def _load_jsonl(path: Path | None, side: str, errors: list) -> list[dict]:
    if not path or not path.is_file():
        errors.append(f"{side}: missing trace")
        return []
    rows = []
    bad = 0
    with path.open("rb") as f:
        for line, raw in enumerate(f, 1):
            try:
                obj = parse_json(raw)
                if not raw.endswith(b"\n") or not isinstance(obj, dict) or (side == "oracle" and not obj.get("event")):
                    raise ValueError("incomplete trace record")
                rows.append(obj)
            except ValueError:
                if not bad:
                    errors.append(f"{side}: first invalid or truncated JSONL record at line {line}")
                bad += 1
    if bad:
        errors.append(f"{side}: {bad} malformed rows")
    return rows


def _check_samples(rows, side, zero, errors, dropped):
    if not rows:
        errors.append(f"{side}: no samples")
    anchored = type(zero) is int and zero > 0
    if not anchored:
        errors.append(f"{side}: missing timeline zero QPC")
    prev_ns = 0
    next_seq = 0
    times = []
    for row in rows:
        qpc = row.get("qpc_ns")
        seq = row.get("sample_seq")
        if type(qpc) is not int or qpc <= prev_ns or qpc >= 2**63 or type(seq) is not int or seq < next_seq:
            errors.append(f"{side}: missing or nonmonotonic clock/sequence at sample {len(times)}")
            return []
        if side == "oracle":
            valid_state = type(row.get("mode")) is int
        else:
            valid_state = isinstance(row.get("screen"), str) and bool(row["screen"])
        if not valid_state:
            errors.append(f"{side}: missing runtime state at sample {len(times)}")
            return []
        dropped[side] += seq - next_seq
        next_seq = seq + 1
        prev_ns = qpc
        times.append(qpc)
    if dropped[side]:
        errors.append(f"{side}: {dropped[side]} dropped samples")
    return times if anchored else []


def _bracket(samples: list[int], zero: int, t: float) -> list[int] | None:
    if not samples:
        return None
    target = zero + round(t * 1e9)
    left = bisect.bisect_left(samples, target) - 1
    right = bisect.bisect_right(samples, target)
    if left < 0 or right >= len(samples):
        return None
    return [samples[left], samples[right]]


def _is_valid_vec3(v: Any) -> bool:
    return (
        isinstance(v, list)
        and len(v) == 3
        and all(number(x) for x in v)
    )


def _norm_pos(player: dict[str, Any]) -> list[float] | None:
    """Only local space is comparable. The other oracle vector can remain static."""
    local = player.get("pos_local")
    return local if _is_valid_vec3(local) else None


def _categorize_file_opens(opens: list[dict[str, Any]]) -> dict[str, list[str]]:
    cats: dict[str, list[str]] = {
        "world_pvs_props": [],
        "ui4_scenes": [],
        "loading_and_ui_textures": [],
        "audio_banks": [],
        "movies": [],
        "xml_and_db": [],
    }
    seen: dict[str, set[str]] = {k: set() for k in cats}

    def add(cat: str, p: str) -> None:
        key = p.lower()
        if key not in seen[cat]:
            seen[cat].add(key)
            cats[cat].append(p)

    for ev in opens:
        raw = str(ev.get("path", "")).strip()
        if not raw:
            continue
        lo = raw.replace("\\", "/").lower()
        if any(lo.endswith(ext) for ext in (".pvs", ".pvsz", ".pvsz.bin", ".rmb", ".rmb.bin", ".pgeo", ".pgeo.bin", ".crowd", ".owt", ".owr", ".oww", ".hex")):
            add("world_pvs_props", raw)
        elif any(lo.endswith(ext) for ext in (".bgf", ".bsg", ".fbf", ".scn")):
            add("ui4_scenes", raw)
        elif lo.endswith(".xds") or lo.endswith(".dds") or "loading" in lo:
            if "/ui/" in lo or "loading" in lo or "thumb" in lo:
                add("loading_and_ui_textures", raw)
        elif any(lo.endswith(ext) for ext in (".fev", ".fsb", ".lst")):
            add("audio_banks", raw)
        elif lo.endswith(".wmv") or lo.endswith(".bik"):
            add("movies", raw)
        elif any(lo.endswith(ext) for ext in (".xml", ".ini", ".slt", ".str")):
            add("xml_and_db", raw)
    return cats


def _nearest_sample(times: list[float], samples: list[dict[str, Any]], target_t: float, max_gap_s: float = FRAME_NS / 1e9) -> dict[str, Any] | None:
    if not times:
        return None
    idx = bisect.bisect_left(times, target_t)
    best_i = None
    best_dt = max_gap_s + 1.0
    for cand in (idx - 1, idx):
        if 0 <= cand < len(times):
            dt = abs(times[cand] - target_t)
            if dt < best_dt:
                best_dt = dt
                best_i = cand
    if best_i is None or best_dt > max_gap_s:
        return None
    return samples[best_i]


def analyze_traces(
    oracle_trace_path: Path | None,
    shift_telemetry_path: Path | None,
    checkpoints: list[dict[str, Any]] | None = None,
    *,
    oracle_timeline_zero_qpc_ns: int | None = None,
    shift_timeline_zero_qpc_ns: int | None = None,
    local_to_world: list[list[float]] | None = None,
) -> dict[str, Any]:
    if local_to_world is not None and (len(local_to_world) != 3 or any(
        len(row) != 4 or not all(number(x) for x in row) for row in local_to_world
    )):
        raise ValueError("expected an explicit 3x4 local-to-world affine transform")
    errors = []
    if not checkpoints:
        errors.append("no checkpoints supplied")
    zeros = {"oracle": oracle_timeline_zero_qpc_ns, "shift": shift_timeline_zero_qpc_ns}
    dropped = {"oracle": 0, "shift": 0}
    oracle_rows = _load_jsonl(oracle_trace_path, "oracle", errors)
    shift_rows = _load_jsonl(shift_telemetry_path, "shift", errors)

    file_opens = [r for r in oracle_rows if r.get("event") == "file_open"]
    loading_events = [r for r in oracle_rows if r.get("event") == "loading_screen"]
    oracle_ticks = [r for r in oracle_rows if r.get("event") == "sim_tick"]

    # QPC is machine-wide. File-open time, process launch and in-game time are unrelated clocks.
    samples = {side: _check_samples(rows, side, zeros[side], errors, dropped)
               for side, rows in (("oracle", oracle_ticks), ("shift", shift_rows))}
    o_times: list[float] = []
    o_norm: list[dict[str, Any]] = []
    for stamp, r in zip(samples["oracle"], oracle_ticks):
        t_s = (stamp - zeros["oracle"]) / 1e9
        player = r.get("player") if isinstance(r.get("player"), dict) else None
        local = _norm_pos(player) if player else None
        pos = None
        if local and local_to_world is not None:
            pos = [sum(a * b for a, b in zip(row, [*local, 1])) for row in local_to_world]
        speed_kmh = player["speed_mps"] * 3.6 if player and number(player.get("speed_mps")) else None
        o_times.append(t_s)
        o_norm.append(
            {
                "t_s": t_s, "qpc_ns": stamp,
                "mode": r.get("mode"),
                "pos_local": local,
                "pos_raw": player.get("pos_raw") if player else None,
                "tod_s": r.get("tod_s"),
                "tod_hour": round(float(r["tod_s"]) / 3600.0, 3) if isinstance(r.get("tod_s"), (int, float)) and float(r["tod_s"]) >= 0 else None,
                "credits": r.get("credits"),
                "car_count": r.get("car_count"),
                "cam": r.get("cam"),
                "audio_snaps": r.get("audio_snaps"),
                "pos": [round(x, 3) for x in pos] if pos else None,
                "speed_kmh": round(speed_kmh, 2) if speed_kmh is not None else None,
                "rpm": player.get("rpm") if player else None,
                "gear": player.get("gear") if player else None,
                "gas": player.get("gas") if player else None,
                "brake": player.get("brake") if player else None,
                "steer": player.get("steer") if player else None,
            }
        )

    s_times: list[float] = []
    s_norm: list[dict[str, Any]] = []
    for stamp, r in zip(samples["shift"], shift_rows):
        t_s = (stamp - zeros["shift"]) / 1e9
        pos = r.get("pos") if _is_valid_vec3(r.get("pos")) else None
        s_times.append(t_s)
        s_norm.append(
            {
                "t_s": t_s, "qpc_ns": stamp,
                "screen": r.get("screen"),
                "car": r.get("car"),
                "pos": [round(float(x), 3) for x in pos] if pos else None,
                "speed_kmh": round(r["speed_kmh"], 2) if number(r.get("speed_kmh")) else None,
                "rpm": r.get("rpm"),
                "gear": r.get("gear"),
            }
        )

    # Compute trajectory divergence over all paired samples where both Oracle & Shift have valid positions.
    pos_errs_xz: list[float] = []
    pos_errs_3d: list[float] = []
    speed_errs: list[float] = []
    first_paired: dict[str, Any] | None = None

    # Sample at 5 Hz across overlapping duration to keep stats uniform regardless of frame rate.
    if o_times and s_times:
        t_start = max(0.0, o_times[0], s_times[0])
        t_end = min(o_times[-1], s_times[-1])
        t_cur = t_start
        if t_end - t_start > 86400:
            errors.append("implausible trace span")
            t_end = t_start
        while t_cur <= t_end:
            osamp = _nearest_sample(o_times, o_norm, t_cur)
            ssamp = _nearest_sample(s_times, s_norm, t_cur)
            if osamp and ssamp and osamp["pos"] and ssamp["pos"]:
                ox, oy, oz = osamp["pos"]
                sx, sy, sz = ssamp["pos"]
                # Skip pre-placement world-origin placeholder ([0, 1, 0]) while the track is still loading.
                if math.hypot(ox, oz) < 1.0 or math.hypot(sx, sz) < 1.0:
                    t_cur += 0.2
                    continue
                dx, dy, dz = sx - ox, sy - oy, sz - oz
                err_xz = math.hypot(dx, dz)
                err_3d = math.sqrt(dx * dx + dy * dy + dz * dz)
                pos_errs_xz.append(err_xz)
                pos_errs_3d.append(err_3d)
                if osamp["speed_kmh"] is not None and ssamp["speed_kmh"] is not None:
                    speed_errs.append(abs(ssamp["speed_kmh"] - osamp["speed_kmh"]))
                if first_paired is None:
                    first_paired = {
                        "t_s": round(t_cur, 2),
                        "oracle_pos": osamp["pos"],
                        "shift_pos": ssamp["pos"],
                        "spawn_err_xz_m": round(err_xz, 3),
                        "spawn_err_3d_m": round(err_3d, 3),
                        "oracle_tod_hour": osamp["tod_hour"],
                        "oracle_mode": osamp["mode"],
                    }
            t_cur += 0.2

    def _stats(vals: list[float]) -> dict[str, float | None]:
        if not vals:
            return {"mean": None, "p95": None, "max": None}
        sv = sorted(vals)
        p95_idx = min(len(sv) - 1, int(0.95 * (len(sv) - 1)))
        return {
            "mean": round(sum(sv) / len(sv), 3),
            "p95": round(sv[p95_idx], 3),
            "max": round(sv[-1], 3),
        }

    cp_diffs: list[dict[str, Any]] = []
    seen = set()
    for cp in checkpoints or []:
        if not cp.get("id") or cp["id"] in seen or not number(cp.get("t_s")) or cp["t_s"] < 0:
            errors.append("missing, duplicate or malformed checkpoint")
            continue
        seen.add(cp["id"])
        t_cp = float(cp["t_s"])
        brackets, skew = {}, {}
        for side in zeros:
            bracket = _bracket(samples[side], zeros[side], t_cp)
            brackets[side] = bracket
            if not bracket:
                errors.append(f"{cp['id']}: {side} no bracketing samples")
                continue
            target = zeros[side] + round(t_cp * 1e9)
            skew[side] = [q - target for q in bracket]
            if max(map(abs, skew[side])) > FRAME_NS:
                errors.append(f"{cp['id']}: {side} skew exceeds {FRAME_NS} ns")
        osamp = _nearest_sample(o_times, o_norm, t_cp)
        ssamp = _nearest_sample(s_times, s_norm, t_cp)
        err_xz = None
        err_3d = None
        if osamp and ssamp and osamp["pos"] and ssamp["pos"]:
            ox, oy, oz = osamp["pos"]
            sx, sy, sz = ssamp["pos"]
            err_xz = round(math.hypot(sx - ox, sz - oz), 3)
            err_3d = round(math.sqrt((sx - ox) ** 2 + (sy - oy) ** 2 + (sz - oz) ** 2), 3)
        cp_diffs.append(
            {
                "id": cp.get("id"),
                "t_s": t_cp,
                "bracket_ns": brackets,
                "skew_ns": skew,
                "delta_pos_xz_m": err_xz,
                "delta_pos_3d_m": err_3d,
                "oracle": osamp,
                "shift": ssamp,
            }
        )

    cats = _categorize_file_opens(file_opens)
    return {
        "schema_version": 2,
        "valid": not errors,
        "errors": errors,
        "zeros": zeros,
        "local_to_world": local_to_world,
        "positions_comparable": local_to_world is not None,
        "dropped": dropped,
        "max_skew_ns": FRAME_NS,
        "oracle_trace_present": bool(oracle_rows),
        "shift_telemetry_present": bool(shift_rows),
        "counts": {
            "oracle_sim_ticks": len(oracle_ticks),
            "oracle_file_opens": len(file_opens),
            "oracle_loading_screens": len(loading_events),
            "shift_samples": len(shift_rows),
            "paired_5hz_samples": len(pos_errs_xz),
        },
        "first_paired_spawn": first_paired,
        "trajectory": {
            "pos_err_xz_m": _stats(pos_errs_xz),
            "pos_err_3d_m": _stats(pos_errs_3d),
            "speed_err_kmh": _stats(speed_errs),
        },
        "checkpoints": cp_diffs,
        "oracle_assets_opened": {k: {"count": len(v), "files": v} for k, v in cats.items()},
    }


def run_self_test() -> int:
    with tempfile.TemporaryDirectory(prefix="shift_diff_trace_test_") as td:
        tmp = Path(td)
        o_path = tmp / "oracle_trace.jsonl"
        s_path = tmp / "shift_telemetry.jsonl"
        o_lines = [
            json.dumps({"event": "file_open", "t_ms": 100.0, "path": "game:\\media\\tracks\\anthem\\__R00Z123.pvsz"}),
            json.dumps({"event": "file_open", "t_ms": 150.0, "path": "game:\\media\\ui\\scenes\\ui4\\Anth_Garage.bgf"}),
            json.dumps({"event": "file_open", "t_ms": 200.0, "path": "game:\\media\\audio\\ui.fev"}),
            json.dumps({"event": "sim_tick", "t_ms": 1000.0, "mode": 17, "tod_s": 43200.0, "player": {"pos": [100.0, 10.0, 200.0], "speed_mps": 20.0, "rpm": 4000.0, "gear": 3}}),
            json.dumps({"event": "sim_tick", "t_ms": 2000.0, "mode": 17, "tod_s": 43248.0, "player": {"pos": [100.0, 10.0, 220.0], "speed_mps": 25.0, "rpm": 4500.0, "gear": 4}}),
        ]
        s_lines = [
            json.dumps({"t_s": 1.0, "screen": "hud", "car": "AUD_R8Plus_13", "pos": [103.0, 10.0, 204.0], "speed_kmh": 70.0, "rpm": 3900, "gear": 3}),
            json.dumps({"t_s": 2.0, "screen": "hud", "car": "AUD_R8Plus_13", "pos": [103.0, 10.0, 224.0], "speed_kmh": 88.0, "rpm": 4400, "gear": 4}),
        ]
        def clocked(lines, zero):
            for i, line in enumerate(lines):
                for offset in (-10_000_000, 0, 10_000_000):
                    row = json.loads(line)
                    if row.get("player"):
                        row["player"]["pos_local"] = row["player"].pop("pos")
                    row.update(qpc_ns=zero + (i + 1) * 10**9 + offset, sample_seq=3 * i + 1 + offset // 10_000_000)
                    yield json.dumps(row)
        o_lines = o_lines[:3] + list(clocked(o_lines[3:], 10**9))
        s_lines = list(clocked(s_lines, 9 * 10**9))
        o_path.write_text("\n".join(o_lines) + "\n", encoding="utf-8")
        s_path.write_text("\n".join(s_lines) + "\n", encoding="utf-8")
        res = analyze_traces(o_path, s_path, [{"id": "cp01", "t_s": 1.0}, {"id": "cp02", "t_s": 2.0}],
                             oracle_timeline_zero_qpc_ns=10**9, shift_timeline_zero_qpc_ns=9 * 10**9,
                             local_to_world=[[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0]])
        assert res["valid"], res["errors"]
        assert res["oracle_trace_present"] and res["shift_telemetry_present"]
        assert abs(res["first_paired_spawn"]["spawn_err_xz_m"] - 5.0) < 0.01, res["first_paired_spawn"]
        assert abs(res["trajectory"]["pos_err_xz_m"]["mean"] - 5.0) < 0.01, res["trajectory"]
        assert res["oracle_assets_opened"]["world_pvs_props"]["count"] == 1
        assert res["oracle_assets_opened"]["ui4_scenes"]["count"] == 1
        assert res["oracle_assets_opened"]["audio_banks"]["count"] == 1
    print("diff-trace self-test: all checks passed.")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Analyze white-box Oracle vs Shift runtime traces.")
    ap.add_argument("--oracle", type=Path, help="Path to oracle_trace.jsonl")
    ap.add_argument("--shift", type=Path, help="Path to shift_telemetry.jsonl")
    ap.add_argument("--out", type=Path, help="Optional JSON output path")
    ap.add_argument("--timeline", type=Path)
    ap.add_argument("--local-to-world", type=Path, help="Verified oracle local to Shift world 3x4 affine matrix JSON")
    ap.add_argument("--oracle-zero-qpc-ns", type=int)
    ap.add_argument("--shift-zero-qpc-ns", type=int)
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(argv)
    if args.self_test:
        return run_self_test()
    cps = load_and_validate_timeline(args.timeline)["checkpoints"] if args.timeline else None
    res = analyze_traces(args.oracle, args.shift, cps, oracle_timeline_zero_qpc_ns=args.oracle_zero_qpc_ns,
                         shift_timeline_zero_qpc_ns=args.shift_zero_qpc_ns,
                         local_to_world=parse_json(args.local_to_world.read_bytes()) if args.local_to_world else None)
    text = json.dumps(res, indent=2)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(text + "\n", encoding="utf-8")
    else:
        print(text)
    return 0 if res["valid"] else 1


if __name__ == "__main__":
    sys.exit(main())
