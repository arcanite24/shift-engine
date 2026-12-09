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


def _load_jsonl(path: Path | None) -> list[dict[str, Any]]:
    if not path or not path.is_file():
        return []
    rows: list[dict[str, Any]] = []
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        raw = raw.strip()
        if not raw:
            continue
        try:
            obj = json.loads(raw)
        except json.JSONDecodeError:
            continue
        if isinstance(obj, dict):
            rows.append(obj)
    return rows


def _is_valid_vec3(v: Any) -> bool:
    return (
        isinstance(v, list)
        and len(v) == 3
        and all(isinstance(x, (int, float)) and math.isfinite(float(x)) for x in v)
    )


def _norm_pos(player: dict[str, Any]) -> list[float] | None:
    """Prefer `pos_local` (`body + 0xB0`, exact world coordinates in FH2) when present."""
    pl = player.get("pos_local")
    pw = player.get("pos")
    if _is_valid_vec3(pl):
        if any(abs(float(x)) > 1e-3 for x in pl):
            return [float(x) for x in pl]
    if _is_valid_vec3(pw):
        if any(abs(float(x)) > 1e-3 for x in pw):
            return [float(x) for x in pw]
    if _is_valid_vec3(pl):
        return [float(x) for x in pl]
    return None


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


def _nearest_sample(times: list[float], samples: list[dict[str, Any]], target_t: float, max_gap_s: float = 1.0) -> dict[str, Any] | None:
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
    oracle_t0_offset_s: float = 0.0,
) -> dict[str, Any]:
    oracle_rows = _load_jsonl(oracle_trace_path)
    shift_rows = _load_jsonl(shift_telemetry_path)

    file_opens = [r for r in oracle_rows if r.get("event") == "file_open"]
    loading_events = [r for r in oracle_rows if r.get("event") == "loading_screen"]
    oracle_ticks = [r for r in oracle_rows if r.get("event") == "sim_tick"]

    # Normalize Oracle ticks relative to t=0 (shifted by oracle_t0_offset_s if frame-0 alignment known).
    o_times: list[float] = []
    o_norm: list[dict[str, Any]] = []
    for r in oracle_ticks:
        t_s = float(r.get("t_ms", 0.0)) / 1000.0 - oracle_t0_offset_s
        player = r.get("player") if isinstance(r.get("player"), dict) else None
        pos = _norm_pos(player) if player else None
        speed_kmh = float(player.get("speed_mps", 0.0)) * 3.6 if player else None
        o_times.append(t_s)
        o_norm.append(
            {
                "t_s": round(t_s, 3),
                "mode": r.get("mode"),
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
    for r in shift_rows:
        t_s = float(r.get("t_s", 0.0))
        pos = r.get("pos") if _is_valid_vec3(r.get("pos")) else None
        s_times.append(t_s)
        s_norm.append(
            {
                "t_s": round(t_s, 3),
                "screen": r.get("screen"),
                "car": r.get("car"),
                "pos": [round(float(x), 3) for x in pos] if pos else None,
                "speed_kmh": round(float(r.get("speed_kmh", 0.0)), 2),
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
        t_start = max(0.0, min(o_times[0], s_times[0]))
        t_end = min(o_times[-1], s_times[-1])
        t_cur = t_start
        while t_cur <= t_end:
            osamp = _nearest_sample(o_times, o_norm, t_cur, max_gap_s=0.35)
            ssamp = _nearest_sample(s_times, s_norm, t_cur, max_gap_s=0.35)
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
                if osamp["speed_kmh"] is not None:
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
    for cp in checkpoints or []:
        t_cp = float(cp.get("t_s", 0.0))
        osamp = _nearest_sample(o_times, o_norm, t_cp, max_gap_s=1.0)
        ssamp = _nearest_sample(s_times, s_norm, t_cp, max_gap_s=1.0)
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
                "delta_pos_xz_m": err_xz,
                "delta_pos_3d_m": err_3d,
                "oracle": osamp,
                "shift": ssamp,
            }
        )

    cats = _categorize_file_opens(file_opens)
    return {
        "schema_version": 1,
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
        o_path.write_text("\n".join(o_lines) + "\n", encoding="utf-8")
        s_path.write_text("\n".join(s_lines) + "\n", encoding="utf-8")
        res = analyze_traces(o_path, s_path, [{"id": "cp01", "t_s": 1.0}, {"id": "cp02", "t_s": 2.0}])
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
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(argv)
    if args.self_test:
        return run_self_test()
    res = analyze_traces(args.oracle, args.shift)
    text = json.dumps(res, indent=2)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(text + "\n", encoding="utf-8")
    else:
        print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
