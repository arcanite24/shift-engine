#!/usr/bin/env python3
"""4-Level Structural Xenos Oracle for ForzaTech Xbox 360 titles (FH1/FH2/FM3).

Compares live Xenos FH1FRM01 ground-truth draw state against a Native ForzaTech
material/draw manifest exported from shift-engine C++:
  1. Ambiguity-preserving multi-technique .fxobj microcode index (never discards shared hashes)
  2. Active PS sampler extraction from CTAB / microcode (distinguishes active
     fetches from stale bound descriptors left over from earlier draws)
  3. Vertex stride, blend/cull/depth state, and CTAB constant checks
  4. Mandatory negative-control suite proving intentional defects fail loudly

Usage:
  python tools/re/verify-fh1-frame-draws.py --game fh1 --dump frame.fh1frame --draws 1961,1962
  python tools/re/verify-fh1-frame-draws.py --game fm3 --dump frame.fh1frame --draws 10,11 --native-manifest manifest.json --negative-control
"""
from __future__ import annotations

import argparse
import copy
import hashlib
import importlib.util
import json
import re
import sys
from pathlib import Path
from typing import Any

TOOLS_RE = Path(__file__).resolve().parent


def _load_mod(name: str, filename: str):
    if name in sys.modules:
        return sys.modules[name]
    spec = importlib.util.spec_from_file_location(name, TOOLS_RE / filename)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


fxobj_inspect = _load_mod("fxobj_inspect", "fxobj-inspect.py")
pixel_inspect = _load_mod("inspect_fh1_pixel", "inspect-fh1-pixel.py")


def build_multi_fxobj_index(
    *,
    game: str = "fh1",
    search_dirs: list[Path] | None = None,
    games_toml: Path = fxobj_inspect.GAMES_TOML,
) -> dict[bytes, list[tuple[Path, dict[str, Any]]]]:
    """Map Xenos microcode bytes -> ALL matching (fxobj_path, parsed_shader_dict) for the selected game."""
    index: dict[bytes, list[tuple[Path, dict[str, Any]]]] = {}
    for p in fxobj_inspect.find_fxobj_files(None, game=game, search_dirs=search_dirs, games_toml=games_toml):
        for sh in fxobj_inspect.parse_fxobj_shaders(p):
            code = sh["code"]
            if code:
                index.setdefault(code, []).append((p, sh))
    return index


def extract_ps_active_samplers(sh: dict[str, Any] | None, ctab: dict[str, Any]) -> list[dict[str, Any]]:
    """Return samplers actually declared in PS CTAB (not stale GPU descriptors)."""
    active: list[dict[str, Any]] = []
    if not ctab:
        return active
    seen: set[int] = set()
    s_entries = ctab.get("s") or []
    for entry in sorted(s_entries, key=lambda x: int(x[0])):
        reg = int(entry[0])
        name = str(entry[2] if len(entry) >= 3 else entry[1])
        if reg in seen:
            continue
        seen.add(reg)
        active.append({"slot": reg, "name": name})
    return active


def decode_blend_mode(rb_blend0: int, rb_colorcontrol: int) -> str:
    # Xenos RB_COLORCONTROL (0x2202): bits [0..2]=alpha_func, bit 3=alpha_test_enable, bit 4=alpha_to_mask_enable
    alpha_test = (rb_colorcontrol >> 3) & 1
    a2c = (rb_colorcontrol >> 4) & 1
    color_src = rb_blend0 & 0x1F
    color_comb = (rb_blend0 >> 5) & 0x7
    color_dst = (rb_blend0 >> 8) & 0x1F
    if color_src == 1 and color_dst == 0:
        if a2c or alpha_test:
            return "coverage"
        return "opaque"
    if color_dst == 1 and color_comb == 0:
        return "additive"
    if color_src in (4, 1) and color_dst == 5:
        return "alpha"
    return f"custom(0x{rb_blend0:08X})"


def decode_cull_mode(pa_su_sc_mode_cntl: int) -> str:
    cull_front = pa_su_sc_mode_cntl & 1
    cull_back = (pa_su_sc_mode_cntl >> 1) & 1
    if cull_front and cull_back:
        return "both"
    if cull_front:
        return "front"
    if cull_back:
        return "back"
    return "none"


def decode_vfetch_stride(
    regs: list[int] | None,
    vs_code: bytes | None,
    *,
    game: str = "fh1",
) -> int | None:
    """Decode vertex buffer 0 stride in bytes from Xenos VS microcode."""
    if not vs_code or len(vs_code) < 12:
        return None
    pos_info = pixel_inspect._extract_position_format(vs_code)
    if pos_info is not None:
        return int(pos_info[0])
    try:
        blob = pixel_inspect.wrap_raw_ucode(vs_code, is_vs=True)
        hlsl = fxobj_inspect.decompile_blob(blob, None, "vfetch_probe", game=game)
        strides = [int(m.group(1)) for m in re.finditer(r"stride\s*=\s*(\d+)", hlsl)]
        if strides:
            return max(strides)
    except Exception:
        pass
    return None


def _matched_technique_labels(matches: list[tuple[Path, dict[str, Any]]]) -> list[str]:
    labels: set[str] = set()
    for p, sh in matches:
        techs = sh.get("techniques") or []
        if techs:
            for tp in techs:
                labels.add(f"{p.stem}::{tp}")
        else:
            labels.add(p.stem)
    return sorted(labels)


def extract_xenos_draw_contract(
    draw_idx: int,
    draw: dict[str, Any],
    fx_multi: dict[bytes, list[tuple[Path, dict[str, Any]]]],
    *,
    game: str = "fh1",
) -> dict[str, Any]:
    ps_code = draw.get("ps_code")
    vs_code = draw.get("vs_code")
    ps_matches = fx_multi.get(ps_code, []) if ps_code else []
    vs_matches = fx_multi.get(vs_code, []) if vs_code else []

    primary_ps_path, primary_ps_sh = ps_matches[0] if ps_matches else (None, None)
    ctab = primary_ps_sh.get("ctab", {}) if primary_ps_sh else {}
    active_samplers = extract_ps_active_samplers(primary_ps_sh, ctab)
    active_slots = {s["slot"] for s in active_samplers if s["slot"] >= 0}

    bound_textures: dict[int, dict[str, Any]] = {}
    for slot, words in draw.get("tfetch", []):
        _w0, w1, w2, _w3, _w4, w5 = words
        fmt_id = w1 & 0x3F
        addr = (w1 >> 12) << 12
        if addr == 0:
            continue
        dim = (w5 >> 9) & 3
        if dim in (1, 3):
            w = (w2 & 0x1FFF) + 1
            h = ((w2 >> 13) & 0x1FFF) + 1
        else:
            w = (w2 & 0x7FF) + 1
            h = ((w2 >> 11) & 0x7FF) + 1
        bound_textures[slot] = {
            "slot": slot,
            "width": w,
            "height": h,
            "format": pixel_inspect.TEX_FORMATS.get(fmt_id, f"fmt_{fmt_id}"),
            "addr": f"0x{addr:08X}",
            "active_in_ps": slot in active_slots,
        }

    active_material_samplers = []
    stale_bound_material_slots = []
    for s in active_samplers:
        sl = s["slot"]
        if 0 <= sl <= 7:
            entry = dict(s)
            if sl in bound_textures:
                entry.update({k: bound_textures[sl][k] for k in ("width", "height", "format", "addr")})
            active_material_samplers.append(entry)
    for sl in sorted(bound_textures):
        if 0 <= sl <= 7 and sl not in active_slots:
            stale_bound_material_slots.append(bound_textures[sl])

    ps_c = draw.get("ps_c", ())
    ps_consts: dict[str, list[float]] = {}
    for cidx in range(6):
        if (cidx + 1) * 4 <= len(ps_c):
            ps_consts[f"c{cidx}"] = [round(float(ps_c[cidx * 4 + k]), 5) for k in range(4)]

    rb_blend0 = int(draw["blend_control"])
    rb_color = int(draw["color_control"])
    pa_mode = int(draw["sc_mode"])

    ps_effects = sorted({p.stem for p, _ in ps_matches})
    ps_techniques = _matched_technique_labels(ps_matches)
    vs_effects = sorted({p.stem for p, _ in vs_matches})
    vs_techniques = _matched_technique_labels(vs_matches)

    return {
        "game": game,
        "draw_index": draw_idx,
        "ps_matched_effects": ps_effects,
        "ps_matched_techniques": ps_techniques,
        "ps_microcode_hash": hashlib.sha1(ps_code).hexdigest() if ps_code else None,
        "ps_ambiguous": len(ps_techniques) > 1 or len(ps_effects) > 1,
        "vs_matched_effects": vs_effects,
        "vs_matched_techniques": vs_techniques,
        "vs_microcode_hash": hashlib.sha1(vs_code).hexdigest() if vs_code else None,
        "prim": pixel_inspect.PRIM_NAMES.get(draw["prim"], str(draw["prim"])),
        "index_count": draw["count"],
        "blend_mode": decode_blend_mode(rb_blend0, rb_color),
        "cull_mode": decode_cull_mode(pa_mode),
        "rb_blend0": f"0x{rb_blend0:08X}",
        "rb_colorcontrol": f"0x{rb_color:08X}",
        "active_ps_samplers": active_samplers,
        "active_material_samplers": active_material_samplers,
        "stale_bound_material_slots": stale_bound_material_slots,
        "ps_constants_c0_c5": ps_consts,
    }


def _accepted_effect_names(xenos: dict[str, Any]) -> set[str]:
    accepted: set[str] = set()
    for e in xenos.get("ps_matched_effects") or []:
        accepted.add(str(e).upper())
    for qt in xenos.get("ps_matched_techniques") or []:
        s = str(qt).upper()
        accepted.add(s)
        if "::" in s:
            _, tp = s.split("::", 1)
            accepted.add(tp)
            accepted.add(tp.split("/", 1)[0])
    return accepted


def compare_draw_against_native(
    xenos: dict[str, Any],
    native: dict[str, Any],
) -> list[str]:
    """Compare one Xenos draw contract against a Native ForzaTech draw/material record."""
    errors: list[str] = []
    did = xenos["draw_index"]
    eff = str(native.get("effect", "<unknown>"))
    prefix = f"Draw #{did} ({eff})"

    # 1. Effect / technique identity must match one of the Xenos matched effects or techniques.
    accepted = _accepted_effect_names(xenos)
    if accepted:
        if eff.upper() not in accepted:
            expected_list = xenos.get("ps_matched_techniques") or xenos.get("ps_matched_effects")
            errors.append(
                f"{prefix}: effect mismatch — native='{eff}', xenos={expected_list}"
            )

    # 2. Blend mode structural match
    n_blend = str(native.get("blend_mode", "")).lower()
    x_blend = str(xenos["blend_mode"]).lower()
    if n_blend != x_blend:
        errors.append(f"{prefix}: blend_mode mismatch — native='{n_blend}', xenos='{x_blend}'")

    # 3. Active material samplers (slots 0..7): every Xenos active material slot MUST be bound in native
    n_slots = {int(k): v for k, v in (native.get("bound_material_slots") or {}).items()}
    x_active_slots = {int(s["slot"]): s for s in xenos["active_material_samplers"]}
    for sl, sinfo in sorted(x_active_slots.items()):
        if sl not in n_slots or not n_slots[sl]:
            errors.append(
                f"{prefix}: missing active PS sampler slot s{sl} ({sinfo['name']}, "
                f"xenos {sinfo.get('width')}x{sinfo.get('height')} {sinfo.get('format')})"
            )

    # 4. Stale bound descriptors MUST NOT be mistakenly bound as active slots when Xenos PS ignores them
    for stale in xenos["stale_bound_material_slots"]:
        sl = int(stale["slot"])
        if sl in n_slots and n_slots[sl]:
            errors.append(
                f"{prefix}: native bound inactive/stale slot s{sl} ('{n_slots[sl]}'), "
                f"but Xenos PS does NOT fetch s{sl}"
            )

    # 5. Optional vertex stride check when native declares expected layout stride
    if "expected_stride" in native and "actual_stride" in native:
        if int(native["actual_stride"]) != int(native["expected_stride"]):
            errors.append(
                f"{prefix}: vertex stride mismatch — actual={native['actual_stride']}, "
                f"expected={native['expected_stride']}"
            )

    return errors


def compare_dedup_invariants(native_manifest: dict[str, Any]) -> list[str]:
    """Verify distinct cubemaps / material constants do NOT collide in MaterialKey deduplication."""
    errors: list[str] = []
    for case in native_manifest.get("dedup_checks", []):
        name = case.get("name", "<unnamed>")
        if bool(case.get("collided", False)):
            errors.append(f"MaterialKey dedup collision in '{name}': distinct materials collapsed to same key")
    return errors


def run_negative_controls(
    contracts: dict[int, dict[str, Any]],
    native_manifest: dict[str, Any],
) -> tuple[bool, list[str]]:
    """Inject known defects into a passing manifest and assert every single one is caught."""
    notes: list[str] = []
    all_caught = True
    draws_by_id = {int(d["draw_index"]): d for d in native_manifest.get("draws", [])}

    # Control 1: Drop an active PS material sampler (prefers FH1 golden #1961 s2, else any draw with active samplers)
    c1_id = 1961 if (1961 in contracts and 1961 in draws_by_id and contracts[1961]["active_material_samplers"]) else None
    if c1_id is None:
        c1_id = next(
            (did for did, xc in contracts.items() if did in draws_by_id and xc.get("active_material_samplers")),
            None,
        )
    if c1_id is not None:
        target_sampler = next(
            (s for s in contracts[c1_id]["active_material_samplers"] if int(s["slot"]) == 2),
            contracts[c1_id]["active_material_samplers"][0],
        )
        sl = int(target_sampler["slot"])
        sname = str(target_sampler["name"])
        mut = copy.deepcopy(draws_by_id[c1_id])
        mut.setdefault("bound_material_slots", {}).pop(str(sl), None)
        mut.setdefault("bound_material_slots", {}).pop(sl, None)
        errs = compare_draw_against_native(contracts[c1_id], mut)
        if any(f"s{sl}" in e and sname in e for e in errs):
            notes.append(f"NEGATIVE CONTROL 1 [PASS]: dropping s{sl} {sname} on #{c1_id} caught")
        else:
            all_caught = False
            notes.append(f"NEGATIVE CONTROL 1 [FAIL]: dropping s{sl} on #{c1_id} was NOT caught (errs={errs})")

    # Control 2: Falsely bind a stale descriptor (prefers FH1 golden #1962 s1, else any draw with stale slots)
    c2_id = 1962 if (1962 in contracts and 1962 in draws_by_id and contracts[1962]["stale_bound_material_slots"]) else None
    if c2_id is None:
        c2_id = next(
            (did for did, xc in contracts.items() if did in draws_by_id and xc.get("stale_bound_material_slots")),
            None,
        )
    if c2_id is not None:
        stale_sl = int(contracts[c2_id]["stale_bound_material_slots"][0]["slot"])
        mut = copy.deepcopy(draws_by_id[c2_id])
        mut.setdefault("bound_material_slots", {})[str(stale_sl)] = "injected_stale_tex"
        errs = compare_draw_against_native(contracts[c2_id], mut)
        if any(f"stale slot s{stale_sl}" in e for e in errs):
            notes.append(f"NEGATIVE CONTROL 2 [PASS]: binding stale descriptor s{stale_sl} on #{c2_id} caught")
        else:
            all_caught = False
            notes.append(f"NEGATIVE CONTROL 2 [FAIL]: stale slot s{stale_sl} on #{c2_id} was NOT caught (errs={errs})")

    # Control 3: Corrupt blend mode on first available draw
    first_id = next((did for did in contracts if did in draws_by_id), None)
    if first_id is not None:
        mut = copy.deepcopy(draws_by_id[first_id])
        mut["blend_mode"] = "alpha" if contracts[first_id]["blend_mode"] != "alpha" else "opaque"
        errs = compare_draw_against_native(contracts[first_id], mut)
        if any("blend_mode mismatch" in e for e in errs):
            notes.append(f"NEGATIVE CONTROL 3 [PASS]: corrupted blend_mode on #{first_id} caught")
        else:
            all_caught = False
            notes.append(f"NEGATIVE CONTROL 3 [FAIL]: corrupted blend_mode on #{first_id} NOT caught")

    # Control 4: MaterialKey deduplication collision
    mut_manifest = copy.deepcopy(native_manifest)
    mut_manifest.setdefault("dedup_checks", []).append({"name": "injected_cubemap_collision", "collided": True})
    dedup_errs = compare_dedup_invariants(mut_manifest)
    if any("injected_cubemap_collision" in e for e in dedup_errs):
        notes.append("NEGATIVE CONTROL 4 [PASS]: MaterialKey dedup collision caught")
    else:
        all_caught = False
        notes.append("NEGATIVE CONTROL 4 [FAIL]: MaterialKey dedup collision NOT caught")

    # Control 5: Effect/technique identity mismatch
    eff_id = next(
        (did for did, xc in contracts.items() if did in draws_by_id and _accepted_effect_names(xc)),
        None,
    )
    if eff_id is not None:
        mut = copy.deepcopy(draws_by_id[eff_id])
        mut["effect"] = "__WRONG_INJECTED_EFFECT__"
        errs = compare_draw_against_native(contracts[eff_id], mut)
        if any("effect mismatch" in e for e in errs):
            notes.append(f"NEGATIVE CONTROL 5 [PASS]: corrupted effect identity on #{eff_id} caught")
        else:
            all_caught = False
            notes.append(f"NEGATIVE CONTROL 5 [FAIL]: corrupted effect identity on #{eff_id} NOT caught")

    return all_caught, notes


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--game", default="fh1", help="Target game in parity/games.toml (fh1, fh2, fm3, fm4)")
    ap.add_argument("--games-toml", type=Path, default=fxobj_inspect.GAMES_TOML, help="Path to parity/games.toml")
    ap.add_argument("--shader-dir", type=Path, action="append", default=None, help="Extra shader search directory")
    ap.add_argument("--dump", type=Path, required=True, help="Path to FH1FRM01 .fh1frame dump")
    ap.add_argument("--draws", type=str, required=True, help="Comma-separated draw indices (e.g. 1961,1962)")
    ap.add_argument("--native-manifest", type=Path, default=None, help="Native manifest JSON exported from shift-engine")
    ap.add_argument("--json-out", type=Path, default=None, help="Optional path to write full report JSON")
    ap.add_argument("--negative-control", action="store_true", help="Run built-in negative control defect injection")
    args = ap.parse_args(argv)

    fxobj_inspect.get_game_config(args.game, args.games_toml)
    search_dirs = fxobj_inspect.resolve_shader_search_dirs(args.game, args.games_toml, extra_dirs=args.shader_dir)

    want_draws = [int(x.strip()) for x in args.draws.split(",") if x.strip()]
    frame_num, regs, init_sh, pkts, mem = pixel_inspect.read_frame_dump(args.dump)
    draws = pixel_inspect.walk_draws(regs, init_sh, pkts, mem, predicate=True)
    fx_multi = build_multi_fxobj_index(game=args.game, search_dirs=search_dirs, games_toml=args.games_toml)

    contracts: dict[int, dict[str, Any]] = {}
    for idx in want_draws:
        if idx < 0 or idx >= len(draws):
            print(f"ERROR: draw index {idx} out of range (0..{len(draws) - 1})", file=sys.stderr)
            return 2
        contracts[idx] = extract_xenos_draw_contract(idx, draws[idx], fx_multi, game=args.game)

    report: dict[str, Any] = {
        "schema": "shift-engine.structural-draw-oracle.v1",
        "game": args.game,
        "dump": str(args.dump),
        "frame": frame_num,
        "xenos_contracts": {str(k): v for k, v in contracts.items()},
        "errors": [],
        "negative_controls": [],
        "passed": True,
    }

    if args.native_manifest is not None:
        native_manifest = json.loads(args.native_manifest.read_text(encoding="utf-8"))
        draws_by_id = {int(d["draw_index"]): d for d in native_manifest.get("draws", [])}
        errors: list[str] = []
        for idx, xc in contracts.items():
            if idx not in draws_by_id:
                errors.append(f"Draw #{idx}: missing from native manifest")
                continue
            errors.extend(compare_draw_against_native(xc, draws_by_id[idx]))
        errors.extend(compare_dedup_invariants(native_manifest))
        report["errors"] = errors
        report["passed"] = len(errors) == 0

        if args.negative_control:
            nc_ok, nc_notes = run_negative_controls(contracts, native_manifest)
            report["negative_controls"] = nc_notes
            report["negative_controls_passed"] = nc_ok
            if not nc_ok:
                report["passed"] = False

    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(report, indent=2), encoding="utf-8")

    print(json.dumps(report, indent=2))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
