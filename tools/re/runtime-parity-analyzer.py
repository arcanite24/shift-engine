#!/usr/bin/env python3
"""Multi-Game Deterministic 5-Layer Runtime Parity Analyzer (FH1/FH2/FM3/FM4).

Analyzes synchronized Paired Parity Bundles (xenos.fh1frame + guest_state.json +
native_manifest.json + native_depth.f32 + optional compare PNGs) and Layer 5
temporal_trace.jsonl logs across 5 deterministic verification layers:

  Layer 1: Scene & Entity Graph Diff (camera, cars, crowds, anims, particles, OIDs, strict retail)
  Layer 2: Whole-Frame Xenos .fxobj Technique Census (incl. multi-technique .fxobj), Active CTAB Samplers & Zero-Fallback Gate
  Layer 3: Live Shader Constant Bank Diff (c0..c255, including Xenos c196..c251 <-> Guest PPC <-> Native UBO)
  Layer 4: Reverse-Z Depth Buffer Diff (F32D meters) & Perceptual LDR-FLIP Error Map + Hotspots
  Layer 5: Temporal Lifecycle Leak, Zero-Untextured Residency & ToD/Exposure Cliff Detector

Includes mandatory built-in --negative-control defect injection (NC1-NC7) across all 5 layers.
"""
from __future__ import annotations

import argparse
import copy
import importlib.util
import json
import math
import struct
import sys
import tempfile
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

import numpy as np
from PIL import Image

TOOLS_RE = Path(__file__).resolve().parent

# Retail FrameFlags bitmask (shift/forzatech_render_hud_types.h)
FLAG_AUTH_ANIM_PGEO = 1 << 0
FLAG_AUTH_CROWDS = 1 << 1
FLAG_AUTH_SKIDMARKS = 1 << 2
FLAG_AUTH_PARTICLES = 1 << 3
FLAG_AUTH_WORLD_OIDS = 1 << 4
FLAG_AUTH_LIGHTING = 1 << 5
FLAG_AUTH_HUD = 1 << 6

# Retail ForzaTech lighting/fog constant bank registers (VS/PS c196..c251)
RETAIL_LIGHTING_REGS: dict[str, int] = {
    "sky_color": 196,
    "ground_color": 197,
    "emissive_switch": 213,
    "fog_consts2": 214,
    "fog_scatter": 215,
    "amb_color": 221,
    "road_spec_params2": 224,
    "fog_params": 241,
    "fog_color": 242,
    "v2_lightmap_col2": 248,
    "sun_dir": 250,
    "sun_color": 251,
}

# Verified circuit ForzaTech lighting/fog/lightmap registers (FM3/FM4, ShiftAuthLightingState ABI v25+)
CIRCUIT_LIGHTING_REGS: dict[str, int] = {
    **RETAIL_LIGHTING_REGS,
    "sky_scale": 222,
    "road_spec_params1": 223,
    "v2_lightmap_col1": 247,
    "time_gain": 249,
}


def lighting_regs_for_game(game: str) -> dict[str, int]:
    """Return the verified Xenos constant register map for the target ForzaTech title."""
    return CIRCUIT_LIGHTING_REGS if game in ("fm3", "fm4") else RETAIL_LIGHTING_REGS


def _load_re_module(name: str, filename: str):
    if name in sys.modules:
        return sys.modules[name]
    path = TOOLS_RE / filename
    spec = importlib.util.spec_from_file_location(name, path)
    assert spec and spec.loader, f"Failed to load {path}"
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


fxobj_inspect = _load_re_module("fxobj_inspect", "fxobj-inspect.py")


def _vec_l2(a: list[float], b: list[float], n: int | None = None) -> float:
    k = min(len(a), len(b)) if n is None else min(n, len(a), len(b))
    if k <= 0:
        return 0.0
    return math.sqrt(sum((float(a[i]) - float(b[i])) ** 2 for i in range(k)))


def _vec_max_abs(a: list[float], b: list[float], n: int | None = None) -> float:
    k = min(len(a), len(b)) if n is None else min(n, len(a), len(b))
    if k <= 0:
        return 0.0
    return max(abs(float(a[i]) - float(b[i])) for i in range(k))


def _angle_deg(a: list[float], b: list[float]) -> float:
    la = math.sqrt(sum(float(a[i]) ** 2 for i in range(3)))
    lb = math.sqrt(sum(float(b[i]) ** 2 for i in range(3)))
    if la < 1e-6 or lb < 1e-6:
        return 0.0
    dot = sum((float(a[i]) / la) * (float(b[i]) / lb) for i in range(3))
    dot = max(-1.0, min(1.0, dot))
    return math.degrees(math.acos(dot))


# ---------------------------------------------------------------------------
# Layer 1: Scene & Entity Graph Diff
# ---------------------------------------------------------------------------
def analyze_layer1_scene(
    guest: dict[str, Any],
    native: dict[str, Any],
    enforce_strict_retail: bool = True,
) -> dict[str, Any]:
    issues: list[dict[str, Any]] = []

    # 1. Strict retail lock audit
    strict = native.get("strict_retail_audit") or native.get("strict_retail") or {}
    strict_clean = bool(strict.get("strict_clean", strict.get("clean", True)))
    strict_violations = list(strict.get("violations") or [])
    if enforce_strict_retail and (not strict_clean or strict_violations):
        issues.append({
            "layer": 1,
            "severity": "error",
            "category": "strict_retail",
            "message": f"Strict-retail violations active: {', '.join(strict_violations) or 'non-clean'}",
            "violations": strict_violations,
        })

    # 2. Camera parity
    g_cam = guest.get("camera") or {}
    n_cam = native.get("camera") or {}
    g_eye = g_cam.get("eye_d") or g_cam.get("eye_world") or [0, 0, 0]
    n_eye = n_cam.get("eye_world") or n_cam.get("eye_d") or [0, 0, 0]
    g_vp = g_cam.get("view_proj_d") or g_cam.get("view_proj") or []
    n_vp = n_cam.get("view_proj") or n_cam.get("view_proj_d") or []
    eye_delta_m = _vec_l2(g_eye, n_eye, 3)
    vp_max_delta = _vec_max_abs(g_vp, n_vp, 16)
    if eye_delta_m > 0.05:
        issues.append({
            "layer": 1,
            "severity": "error",
            "category": "camera",
            "message": f"Camera eye_d mismatch: delta={eye_delta_m:.4f} m (> 0.05 m)",
        })
    if vp_max_delta > 1e-3:
        issues.append({
            "layer": 1,
            "severity": "error",
            "category": "camera",
            "message": f"Camera view_proj_d max element delta={vp_max_delta:.6f} (> 1e-3)",
        })

    # 3. Cars roster diff by stable_id
    g_ent = guest.get("entities") or {}
    n_ent = native.get("entities") or {}
    g_cars = {int(c["stable_id"]): c for c in (g_ent.get("cars") or []) if "stable_id" in c}
    n_cars = {int(c["stable_id"]): c for c in (n_ent.get("cars") or []) if "stable_id" in c}
    missing_cars = sorted(set(g_cars) - set(n_cars))
    extra_cars = sorted(set(n_cars) - set(g_cars))
    unloaded_cars: list[int] = []
    car_pos_mismatches: list[dict[str, Any]] = []

    for sid in missing_cars:
        gc = g_cars[sid]
        issues.append({
            "layer": 1,
            "severity": "error",
            "category": "cars",
            "message": f"Missing car stable_id={sid} (car_id={gc.get('car_id')}, media='{gc.get('media_name', '')}') in native",
            "stable_id": sid,
        })
    for sid in extra_cars:
        issues.append({
            "layer": 1,
            "severity": "warn",
            "category": "cars",
            "message": f"Extra car stable_id={sid} present in native but absent in guest",
            "stable_id": sid,
        })
    for sid in sorted(set(g_cars) & set(n_cars)):
        gc, nc = g_cars[sid], n_cars[sid]
        if not bool(nc.get("asset_loaded", True)):
            unloaded_cars.append(sid)
            issues.append({
                "layer": 1,
                "severity": "error",
                "category": "cars",
                "message": f"Car stable_id={sid} (media='{gc.get('media_name', '')}') has asset_loaded=false",
                "stable_id": sid,
            })
        dpos = _vec_l2(gc.get("pos", [0, 0, 0]), nc.get("pos", [0, 0, 0]), 3)
        if dpos > 0.15:
            car_pos_mismatches.append({"stable_id": sid, "delta_m": round(dpos, 4)})
            issues.append({
                "layer": 1,
                "severity": "error",
                "category": "cars",
                "message": f"Car stable_id={sid} position mismatch: delta={dpos:.4f} m (> 0.15 m)",
                "stable_id": sid,
            })

    # 4. Authority-flagged subsystem entity diffs
    flags = int(guest.get("frame_flags", 0))
    n_fb = native.get("fallbacks") or {}
    g_crowds = int(g_ent.get("crowd_spectator_count", 0))
    n_crowds_reconciled = int(n_ent.get("reconciled_crowd_spectators", n_ent.get("crowd_spectators", 0)))
    n_crowds_visible = int(n_ent.get("visible_crowd_spectators", n_crowds_reconciled))
    if (flags & FLAG_AUTH_CROWDS) and g_crowds > 0 and n_crowds_reconciled == 0:
        issues.append({
            "layer": 1,
            "severity": "error",
            "category": "crowds",
            "message": f"AUTH_CROWDS active with {g_crowds} guest spectators but native reconciled 0",
        })

    g_parts = int(g_ent.get("particle_count", 0))
    n_parts = int(n_ent.get("live_particles", 0))
    p_unresolved = int(n_fb.get("particle_unresolved_effects", 0))
    p_rejected = int(n_fb.get("particle_rejected_count", 0))
    if (flags & FLAG_AUTH_PARTICLES) and g_parts > 0 and n_parts == 0:
        issues.append({
            "layer": 1,
            "severity": "error",
            "category": "particles",
            "message": f"AUTH_PARTICLES active with {g_parts} guest particles but native reports 0 live_particles",
        })
    if (flags & FLAG_AUTH_PARTICLES) and p_unresolved > 0:
        issues.append({
            "layer": 1,
            "severity": "error",
            "category": "particles",
            "message": f"AUTH_PARTICLES has {p_unresolved} unresolved guest particle effects (rejected={p_rejected})",
        })

    g_oids = int(g_ent.get("hidden_world_oid_count", 0))
    n_oids = int(n_ent.get("hidden_world_oid_count", 0))
    g_oid_hash = int(g_ent.get("hidden_world_oids_hash", 0))
    n_oid_hash = int(n_ent.get("hidden_world_oids_hash", 0))
    if (flags & FLAG_AUTH_WORLD_OIDS) and (g_oids != n_oids or (g_oids > 0 and g_oid_hash != n_oid_hash)):
        issues.append({
            "layer": 1,
            "severity": "error",
            "category": "world_oids",
            "message": f"Hidden world OID mismatch: guest=({g_oids}, hash={g_oid_hash}) vs native=({n_oids}, hash={n_oid_hash})",
        })

    g_anim = int(g_ent.get("animated_object_count", 0))
    n_anim = int(n_ent.get("anim_object_count", 0))
    if (flags & FLAG_AUTH_ANIM_PGEO) and g_anim != n_anim:
        issues.append({
            "layer": 1,
            "severity": "error",
            "category": "anim_pgeo",
            "message": f"Animated object count mismatch: guest={g_anim} vs native={n_anim}",
        })

    # Level 1 v2: Particle emitter world positions (<= 0.25 m)
    g_emitters = g_ent.get("particle_emitters") or []
    n_emitters = n_ent.get("particle_emitters") or []
    particle_emitter_mismatches: list[dict[str, Any]] = []
    if g_emitters:
        if len(n_emitters) < len(g_emitters):
            issues.append({
                "layer": 1,
                "severity": "error",
                "category": "particles",
                "message": f"Particle emitter count mismatch: guest={len(g_emitters)} vs native={len(n_emitters)}",
            })
        n_by_id = {e.get("id", idx): e for idx, e in enumerate(n_emitters)}
        for idx, ge in enumerate(g_emitters):
            eid = ge.get("id", idx)
            ne = n_by_id.get(eid)
            if ne is None and n_emitters:
                # Match nearest native emitter if explicit id absent
                gpos = ge.get("pos", [0.0, 0.0, 0.0])
                ne = min(n_emitters, key=lambda x: _vec_l2(gpos, x.get("pos", [0.0, 0.0, 0.0]), 3))
            if ne is not None:
                d_m = _vec_l2(ge.get("pos", [0.0, 0.0, 0.0]), ne.get("pos", [0.0, 0.0, 0.0]), 3)
                if d_m > 0.25:
                    particle_emitter_mismatches.append({"id": eid, "delta_m": round(d_m, 4)})
                    issues.append({
                        "layer": 1,
                        "severity": "error",
                        "category": "particles",
                        "message": f"Particle emitter {eid} position mismatch: {d_m:.3f} m (> 0.25 m)",
                    })

    # Level 1 v2: 3D world markers / pins / cones / smashables
    for ent_key, cat_name in (("world_markers", "world_markers"), ("smashables", "smashables")):
        g_items = g_ent.get(ent_key) or []
        n_items = n_ent.get(ent_key) or []
        if g_items and len(n_items) < len(g_items):
            issues.append({
                "layer": 1,
                "severity": "error",
                "category": cat_name,
                "message": f"{ent_key} count mismatch: guest={len(g_items)} vs native={len(n_items)}",
            })

    # Level 1 v2: HUD exact minimap AI blip count & screen coordinates
    g_hud = guest.get("hud") or {}
    n_hud = native.get("hud") or {}
    g_blips = g_hud.get("minimap_ai_blips")
    n_blips = n_hud.get("minimap_ai_blips")
    if isinstance(g_blips, list):
        if not isinstance(n_blips, list) or len(n_blips) != len(g_blips):
            issues.append({
                "layer": 1,
                "severity": "error",
                "category": "hud_minimap",
                "message": (
                    f"Minimap AI blip count mismatch: guest={len(g_blips)} "
                    f"vs native={len(n_blips) if isinstance(n_blips, list) else 'missing'}"
                ),
            })
        else:
            for bi, gb in enumerate(g_blips):
                nb = n_blips[bi]
                gxy = gb.get("xy") or (
                    [gb["world_x"], gb["world_z"]] if "world_x" in gb else [gb.get("x", 0.0), gb.get("y", 0.0)]
                )
                nxy = nb.get("xy") or (
                    [nb["world_x"], nb["world_z"]] if "world_x" in nb else [nb.get("x", 0.0), nb.get("y", 0.0)]
                )
                dist = _vec_l2(gxy, nxy, 2)
                # Normalized [0..1] uses <= 0.01; pixel space uses <= 4.0 px.
                is_norm = max(abs(float(gxy[0])), abs(float(gxy[1]))) <= 1.5
                tol = 0.01 if is_norm else 4.0
                if dist > tol:
                    issues.append({
                        "layer": 1,
                        "severity": "error",
                        "category": "hud_minimap",
                        "message": f"Minimap AI blip[{bi}] coord mismatch: delta={dist:.4f} (> {tol})",
                    })

    passed = not any(i["severity"] == "error" for i in issues)
    return {
        "passed": passed,
        "strict_retail_clean": strict_clean,
        "strict_retail_violations": strict_violations,
        "camera_eye_delta_m": round(eye_delta_m, 6),
        "camera_vp_max_delta": round(vp_max_delta, 6),
        "guest_cars": len(g_cars),
        "native_cars": len(n_cars),
        "missing_cars": missing_cars,
        "extra_cars": extra_cars,
        "unloaded_cars": unloaded_cars,
        "car_pos_mismatches": car_pos_mismatches,
        "particle_emitter_mismatches": particle_emitter_mismatches,
        "crowd_counts": {
            "guest": g_crowds,
            "native": n_crowds_reconciled,
            "visible": n_crowds_visible,
            "auth": bool(flags & FLAG_AUTH_CROWDS),
        },
        "particle_counts": {
            "guest": g_parts,
            "native": n_parts,
            "unresolved_effects": p_unresolved,
            "rejected": p_rejected,
            "auth": bool(flags & FLAG_AUTH_PARTICLES),
        },
        "hidden_world_oids": {"guest": g_oids, "native": n_oids, "hash_match": g_oid_hash == n_oid_hash},
        "anim_objects": {"guest": g_anim, "native": n_anim, "auth": bool(flags & FLAG_AUTH_ANIM_PGEO)},
        "issues": issues,
    }


# ---------------------------------------------------------------------------
# Layer 2: Whole-Frame .fxobj Technique Census & Zero-Fallback Gate
# ---------------------------------------------------------------------------
def _census_family_label(matches: list[tuple[Path, dict[str, Any]]]) -> str:
    qualified: list[str] = []
    seen: set[str] = set()
    for p, sh in matches:
        techs = sh.get("techniques") or []
        if techs:
            for tp in techs:
                lbl = f"{p.stem}::{tp}"
                if lbl not in seen:
                    seen.add(lbl)
                    qualified.append(lbl)
        else:
            if p.stem not in seen:
                seen.add(p.stem)
                qualified.append(p.stem)
    qualified.sort()
    if len(qualified) == 1:
        return qualified[0]
    return f"{qualified[0]}(+{len(qualified) - 1})"


def _classify_fxobj_draw_class(family_name: str) -> str:
    up = family_name.upper()
    if "CROSSWALK" in up or "ZEBRA" in up:
        return "crosswalk"
    if "ROAD_DECAL" in up or "DECAL" in up or "GRID" in up:
        return "road_decal"
    if "SHADOW" in up:
        return "shadow"
    if "MARKER" in up or "PIN" in up or "GATE" in up:
        return "world_marker"
    if "GLASS" in up or "WINDOW" in up or "WINDSHIELD" in up:
        return "car_glass"
    if "CAR" in up or "BODY" in up or "PAINT" in up or "SHADERS_V11" in up:
        return "car_paint"
    if "TREE" in up or "LEAF" in up or "GRASS" in up or "BUSH" in up:
        return "foliage"
    if "SKY" in up or "CLOUD" in up:
        return "sky"
    if "ROAD" in up or "TERR" in up or "SHLDR" in up:
        return "terrain_road"
    return "world_other"


def analyze_layer2_draws(
    native: dict[str, Any],
    xenos_dump_path: Path | None,
    fx_multi: dict[bytes, list[tuple[Path, dict[str, Any]]]] | None = None,
    *,
    game: str = "fh1",
    require_xenos_dump: bool = False,
) -> tuple[dict[str, Any], dict[str, list[float]]]:
    """Returns (layer2_report, xenos_world_lighting_regs)."""
    issues: list[dict[str, Any]] = []
    draws_sum = native.get("draws_summary") or {}
    fallbacks = native.get("fallbacks") or {}
    n_ent = native.get("entities") or {}

    white_draws = int(fallbacks.get("placeholder_white_draws", draws_sum.get("placeholder_white_draws", 0)))
    layer_fb = int(fallbacks.get("layer_fallback_draws", draws_sum.get("layer_fallback_draws", 0)))
    upload_pending = int(fallbacks.get("upload_queue_pending", draws_sum.get("upload_queue_pending", 0)))
    untextured_quads = int(
        fallbacks.get("untextured_solid_quad_anomalies", draws_sum.get("untextured_solid_quad_anomalies", 0))
    )
    car_missing_cubemap = int(
        fallbacks.get("car_missing_env_cubemap", draws_sum.get("car_missing_env_cubemap", 0))
    )
    draws_drawn = int(draws_sum.get("draws_drawn", 0))
    resident_draws = int(draws_sum.get("resident_draws", 0))

    if white_draws > 0:
        issues.append({
            "layer": 2,
            "severity": "error",
            "category": "zero_fallback",
            "message": f"placeholder_white_draws={white_draws} (> 0): untextured fallback geometry rendered",
        })
    if layer_fb > 0:
        issues.append({
            "layer": 2,
            "severity": "error",
            "category": "zero_fallback",
            "message": f"layer_fallback_draws={layer_fb} (> 0): material texture layer fallback triggered",
        })
    if untextured_quads > 0:
        issues.append({
            "layer": 2,
            "severity": "error",
            "category": "untextured_quad",
            "message": f"untextured_solid_quad_anomalies={untextured_quads} (> 0): solid untextured quad anomaly",
        })
    for c in (n_ent.get("cars") or []):
        if c.get("model_loaded", True) and c.get("has_env_cubemap") is False:
            car_missing_cubemap += 1
            issues.append({
                "layer": 2,
                "severity": "error",
                "category": "missing_env_cubemap",
                "message": f"Car stable_id={c.get('stable_id')} rendered without env cubemap (has_env_cubemap=False)",
            })
    if car_missing_cubemap > 0 and not any(i["category"] == "missing_env_cubemap" for i in issues):
        issues.append({
            "layer": 2,
            "severity": "error",
            "category": "missing_env_cubemap",
            "message": f"car_missing_env_cubemap={car_missing_cubemap} (> 0): car paint missing env cubemap",
        })
    if upload_pending > 0:
        issues.append({
            "layer": 2,
            "severity": "warn",
            "category": "streaming_drain",
            "message": f"upload_queue_pending={upload_pending} (> 0): async texture streaming still draining",
        })
    if draws_drawn == 0 and not bool(n_ent.get("showroom_mode", native.get("showroom_mode", False))):
        issues.append({
            "layer": 2,
            "severity": "error",
            "category": "empty_frame",
            "message": "draws_drawn=0 on non-showroom frame",
        })

    xenos_census: dict[str, Any] = {"available": False}
    xenos_world_regs: dict[str, list[float]] = {}

    if not (xenos_dump_path and xenos_dump_path.exists()):
        if require_xenos_dump:
            issues.append({
                "layer": 2,
                "severity": "error",
                "category": "missing_artifact",
                "message": "Missing xenos.fh1frame dump: PASS (N/A) is banned under Zero-False-Pass v2",
            })
    else:
        pixel_inspect = _load_re_module("inspect_fh1_pixel", "inspect-fh1-pixel.py")
        verify_draws = _load_re_module("verify_fh1_frame_draws", "verify-fh1-frame-draws.py")
        _, regs, init_sh, pkts, mem = pixel_inspect.read_frame_dump(xenos_dump_path)
        draws = pixel_inspect.walk_draws(regs, init_sh, pkts, mem, predicate=True)

        family_counts: Counter[str] = Counter()
        family_indices: Counter[str] = Counter()
        family_samplers: dict[str, set[str]] = defaultdict(set)
        blend_counts: Counter[str] = Counter()
        matched_draws = 0
        unmatched_draws = 0

        reg_samples_world: dict[str, list[list[float]]] = defaultdict(list)
        reg_samples_main_vp: dict[str, list[list[float]]] = defaultdict(list)
        reg_samples_all: dict[str, list[list[float]]] = defaultdict(list)

        car_or_nonworld_prefixes = (
            "shaders_",
            "cockpit_",
            "brake_",
            "detail_glass",
            "rim_",
            "head_light",
            "emblem",
            "plastic",
            "grille",
            "matte_",
            "brushed_",
            "chrome",
            "lights_",
            "engine_",
            "dropshadow",
            "apendages",
            "sleeves",
            "stitching",
            "whitefelt",
            "lrg_logo",
        )

        def _is_main_world_family(label: str) -> bool:
            lo = label.lower()
            if "::realtimecubemap" in lo or "::tracklightmap" in lo or "::shadow" in lo:
                return False
            stem = lo.split("::", 1)[0].rsplit("/", 1)[-1].rsplit("\\", 1)[-1]
            return not stem.startswith(car_or_nonworld_prefixes)

        lighting_regs = lighting_regs_for_game(game)
        for d in draws:
            blend = verify_draws.decode_blend_mode(int(d["blend_control"]), int(d["color_control"]))
            blend_counts[blend] += 1
            ps_code = d.get("ps_code")
            matches = fx_multi.get(ps_code, []) if (fx_multi is not None and ps_code) else []
            fam = ""
            if matches:
                matched_draws += 1
                fam = _census_family_label(matches)
                family_counts[fam] += 1
                family_indices[fam] += int(d.get("count", 0))
                ctab = matches[0][1].get("ctab", {})
                for s in verify_draws.extract_ps_active_samplers(matches[0][1], ctab):
                    if 0 <= s["slot"] <= 7:
                        family_samplers[fam].add(f"s{s['slot']}:{s['name']}")
            else:
                unmatched_draws += 1
                family_counts["<unmatched_ps>"] += 1
                family_indices["<unmatched_ps>"] += int(d.get("count", 0))

            ps_c = d.get("ps_c", ())
            vs_c = d.get("vs_c", ())
            if len(ps_c) >= 252 * 4:
                sdir = [float(ps_c[250 * 4 + k]) for k in range(3)]
                slen = math.sqrt(sum(v * v for v in sdir))
                if 0.90 <= slen <= 1.10 and int(d.get("count", 0)) >= 30:
                    vp = d.get("viewport") or ()
                    is_main_vp = True
                    if len(vp) >= 4:
                        is_main_vp = (abs(float(vp[0])) * 2.0 >= 640.0) and (abs(float(vp[2])) * 2.0 >= 360.0)
                    is_world_draw = is_main_vp and (
                        fx_multi is None or (bool(matches) and _is_main_world_family(fam))
                    )
                    for name, reg_idx in lighting_regs.items():
                        src = vs_c if (name in ("fog_params", "fog_consts2") and len(vs_c) >= (reg_idx + 1) * 4) else ps_c
                        if len(src) >= (reg_idx + 1) * 4:
                            val = [float(src[reg_idx * 4 + k]) for k in range(4)]
                            if all(math.isfinite(x) for x in val):
                                reg_samples_all[name].append(val)
                                if is_main_vp:
                                    reg_samples_main_vp[name].append(val)
                                if is_world_draw:
                                    reg_samples_world[name].append(val)

        if fx_multi is not None and unmatched_draws > 0:
            issues.append({
                "layer": 2,
                "severity": "error",
                "category": "unmatched_fxobj",
                "message": (
                    f"unmatched_fxobj_draws={unmatched_draws}/{len(draws)} (> 0): "
                    "Xenos pixel shader microcode not matched in indexed retail .fxobj shaders"
                ),
            })

        reg_samples = reg_samples_world if reg_samples_world.get("sun_dir") else (
            reg_samples_main_vp if reg_samples_main_vp.get("sun_dir") else reg_samples_all
        )
        for name in lighting_regs:
            samples = (
                reg_samples_world.get(name)
                or reg_samples_main_vp.get(name)
                or reg_samples_all.get(name)
            )
            if not samples:
                continue
            if name == "fog_color":
                nz = [v for v in samples if max(abs(v[0]), abs(v[1]), abs(v[2])) > 1e-6]
                if nz:
                    samples = nz
            arr = np.array(samples, dtype=np.float64)
            xenos_world_regs[name] = [round(float(x), 5) for x in np.median(arr, axis=0)]

        top_families = []
        for fam, cnt in family_counts.most_common(25):
            top_families.append({
                "effect": fam,
                "draws": cnt,
                "triangles_est": family_indices[fam] // 3,
                "active_material_samplers": sorted(family_samplers.get(fam, set())),
            })

        xenos_class_counts: Counter[str] = Counter()
        for fam, cnt in family_counts.items():
            if fam != "<unmatched_ps>":
                xenos_class_counts[_classify_fxobj_draw_class(fam)] += cnt

        # Level 2 v2: diff Xenos draw classes vs Native draws_by_class when present
        native_by_class = native.get("draws_by_class") or draws_sum.get("draws_by_class") or {}
        if isinstance(native_by_class, dict) and native_by_class:
            checked_classes = (
                "road_decal",
                "crosswalk",
                "grid_box",
                "cone_smashable",
                "world_marker",
                "shadow",
                "car_paint",
                "car_glass",
            )
            for cls_name in checked_classes:
                xcnt = int(xenos_class_counts.get(cls_name, 0))
                ncnt = int(native_by_class.get(cls_name, 0))
                if xcnt > 0 and ncnt == 0:
                    issues.append({
                        "layer": 2,
                        "severity": "error",
                        "category": "missing_draw_class",
                        "message": f"Xenos drew {xcnt} '{cls_name}' draw(s) but native drew 0",
                    })

        xenos_census = {
            "available": True,
            "total_xenos_draws": len(draws),
            "matched_fxobj_draws": matched_draws,
            "unmatched_fxobj_draws": unmatched_draws,
            "unique_fxobj_families": len([k for k in family_counts if k != "<unmatched_ps>"]),
            "blend_modes": dict(blend_counts),
            "draws_by_class": dict(xenos_class_counts),
            "top_families": top_families,
            "lighting_sample_draws": len(reg_samples.get("sun_dir", [])),
        }

    unmatched_clean = True
    if xenos_census.get("available") and fx_multi is not None:
        unmatched_clean = int(xenos_census.get("unmatched_fxobj_draws", 0)) == 0
    passed = not any(i["severity"] == "error" for i in issues)
    return (
        {
            "passed": passed,
            "zero_fallback_clean": (white_draws == 0 and layer_fb == 0),
            "unmatched_fxobj_clean": unmatched_clean,
            "placeholder_white_draws": white_draws,
            "layer_fallback_draws": layer_fb,
            "upload_queue_pending": upload_pending,
            "native_draws_drawn": draws_drawn,
            "native_resident_draws": resident_draws,
            "xenos_census": xenos_census,
            "issues": issues,
        },
        xenos_world_regs,
    )


# ---------------------------------------------------------------------------
# Layer 3: Live Shader Constant Bank Diff (c0..c255 + c196..c251)
# ---------------------------------------------------------------------------
def analyze_layer3_constants(
    guest: dict[str, Any],
    native: dict[str, Any],
    xenos_regs: dict[str, list[float]] | None = None,
    *,
    game: str = "fh1",
) -> dict[str, Any]:
    issues: list[dict[str, Any]] = []
    comparisons: dict[str, Any] = {}

    g_auth = guest.get("auth_lighting") or {}
    n_lp = native.get("lighting_and_post") or {}
    auth_valid = bool(g_auth.get("valid", False))
    n_emissive = n_lp.get("emissive_switch", [0, 0, 0, 0])
    native_auth_active = len(n_emissive) >= 2 and float(n_emissive[1]) > 0.5

    if auth_valid and not native_auth_active:
        issues.append({
            "layer": 3,
            "severity": "error",
            "category": "auth_lighting",
            "message": "Guest auth_lighting is valid but native did not activate AUTH_LIGHTING path",
        })

    if auth_valid:
        g_sdir = g_auth.get("sun_dir_c250", [0, 1, 0, 0])
        n_sdir = n_lp.get("sun_dir", [0, 1, 0])
        ang = _angle_deg(g_sdir, n_sdir)
        comparisons["sun_dir_deg"] = round(ang, 4)
        if ang > 1.5:
            issues.append({
                "layer": 3,
                "severity": "error",
                "category": "lighting_constant",
                "message": f"sun_dir angular error={ang:.2f} deg (> 1.5 deg)",
            })

        rgb_pairs = [
            ("sun_color", "sun_color_c251", "sun_color", 0.15),
            ("amb_color", "amb_color_c221", "amb_color", 0.08),
            ("sky_color", "sky_color_c196", "sky_color", 0.08),
            ("ground_color", "ground_color_c197", "ground_color", 0.08),
            ("fog_color", "fog_color_c242", "fog_color", 0.08),
            ("fog_scatter", "fog_color2_c215", "fog_scatter", 0.12),
        ]
        for label, g_key, n_key, tol in rgb_pairs:
            gv = g_auth.get(g_key)
            nv = n_lp.get(n_key)
            if gv and nv:
                diff = _vec_l2(gv, nv, 3)
                scale = max(1.0, _vec_l2(gv, [0.0, 0.0, 0.0], 3))
                rel = diff / scale
                comparisons[label] = {
                    "guest": [round(float(x), 4) for x in gv[:3]],
                    "native": [round(float(x), 4) for x in nv[:3]],
                    "l2": round(diff, 5),
                    "rel": round(rel, 5),
                }
                if rel > tol and diff > tol:
                    issues.append({
                        "layer": 3,
                        "severity": "error",
                        "category": "lighting_constant",
                        "message": f"{label} mismatch: L2={diff:.4f} (rel={rel:.3f} > {tol}) guest={comparisons[label]['guest']} native={comparisons[label]['native']}",
                    })

        g_em = g_auth.get("emissive_switch_c213", [0, 0, 0, 0])
        if len(g_em) >= 1 and len(n_emissive) >= 1:
            ediff = abs(float(g_em[0]) - float(n_emissive[0]))
            comparisons["emissive_threshold_diff"] = round(ediff, 5)
            if ediff > 0.05:
                issues.append({
                    "layer": 3,
                    "severity": "error",
                    "category": "lighting_constant",
                    "message": f"emissive_switch.x mismatch: guest={g_em[0]:.4f} vs native={n_emissive[0]:.4f}",
                })

        # Circuit ForzaTech (FM3/FM4) lighting, lightmap, road specular, and L1 SH probe constants
        circuit_vec_pairs = [
            ("fog_params", "fog_consts_c241", "fog_params", 4, 0.08),
            ("v2_lightmap_col1", "v2_lightmap_col1_c247", "v2_lightmap_col1", 3, 0.08),
            ("v2_lightmap_col2", "v2_lightmap_col2_c248", "v2_lightmap_col2", 3, 0.08),
            ("sky_scale", "sky_scale_c222", "sky_scale", 1, 0.08),
            ("road_spec_params1", "road_spec_params1_c223", "road_spec_params1", 4, 0.12),
            ("road_spec_params2", "road_spec_params2_c224", "road_spec_params2", 4, 0.12),
            ("track_lightmap_params", "track_lightmap_params", "track_lightmap_params", 3, 0.08),
            ("sh_l1_r", "sh_l1_r", "sh_l1_r", 4, 0.08),
            ("sh_l1_g", "sh_l1_g", "sh_l1_g", 4, 0.08),
            ("sh_l1_b", "sh_l1_b", "sh_l1_b", 4, 0.08),
        ]
        for label, g_key, n_key, n_comp, tol in circuit_vec_pairs:
            gv = g_auth.get(g_key)
            nv = n_lp.get(n_key)
            if isinstance(gv, list) and isinstance(nv, list) and len(gv) >= n_comp and len(nv) >= n_comp:
                diff = _vec_l2(gv, nv, n_comp)
                scale = max(1.0, _vec_l2(gv, [0.0] * n_comp, n_comp))
                rel = diff / scale
                comparisons[label] = {
                    "guest": [round(float(x), 4) for x in gv[:n_comp]],
                    "native": [round(float(x), 4) for x in nv[:n_comp]],
                    "l2": round(diff, 5),
                    "rel": round(rel, 5),
                }
                if rel > tol and diff > tol:
                    issues.append({
                        "layer": 3,
                        "severity": "error",
                        "category": "circuit_lighting_constant" if game in ("fm3", "fm4") else "lighting_constant",
                        "message": (
                            f"{label} mismatch: L2={diff:.4f} (rel={rel:.3f} > {tol}) "
                            f"guest={comparisons[label]['guest']} native={comparisons[label]['native']}"
                        ),
                    })

        # Level 3 v2: exposure/tonemap/luma gain, fog start/end/density, car-paint Fresnel/cubemap env scale, shadow bounds
        v2_scalar_or_vec_pairs = [
            ("exposure_tonemap", "exposure_tonemap", "exposure_tonemap", 0.05),
            ("luma_gain", "luma_gain", "luma_gain", 0.05),
            ("fog_range", "fog_range", "fog_range", 0.05),
            ("car_paint_fresnel", "car_paint_fresnel", "car_paint_fresnel", 0.05),
            ("cubemap_env_scale", "cubemap_env_scale", "cubemap_env_scale", 0.05),
            ("shadow_map_bounds", "shadow_map_bounds", "shadow_map_bounds", 0.05),
        ]
        for label, g_key, n_key, tol in v2_scalar_or_vec_pairs:
            gv_raw = g_auth.get(g_key)
            nv_raw = n_lp.get(n_key)
            if gv_raw is None or nv_raw is None:
                continue
            gv = [float(gv_raw)] if isinstance(gv_raw, (int, float)) else [float(x) for x in gv_raw]
            nv = [float(nv_raw)] if isinstance(nv_raw, (int, float)) else [float(x) for x in nv_raw]
            n_comp = min(len(gv), len(nv))
            if n_comp == 0:
                continue
            diff = _vec_l2(gv, nv, n_comp)
            scale = max(1e-4, _vec_l2(gv, [0.0] * n_comp, n_comp))
            rel = diff / scale
            comparisons[label] = {"guest": gv[:n_comp], "native": nv[:n_comp], "l2": round(diff, 5), "rel": round(rel, 5)}
            if rel > tol and diff > 0.02:
                issues.append({
                    "layer": 3,
                    "severity": "error",
                    "category": "lighting_constant",
                    "message": f"{label} mismatch: L2={diff:.4f} (rel={rel:.3f} > {tol})",
                })

    # Optional general c0..c255 constant bank diff (for FM3/FH2/FH1 extended shader constant bundles)
    g_bank = guest.get("constant_bank") or {}
    n_bank = native.get("constant_bank") or {}
    for reg_key in sorted(set(g_bank) & set(n_bank)):
        gv = g_bank[reg_key]
        nv = n_bank[reg_key]
        if isinstance(gv, list) and isinstance(nv, list) and gv and nv:
            diff = _vec_l2(gv, nv)
            scale = max(1.0, _vec_l2(gv, [0.0] * len(gv)))
            rel = diff / scale
            comparisons[f"bank_{reg_key}"] = {"l2": round(diff, 5), "rel": round(rel, 5)}
            if rel > 0.10 and diff > 0.10:
                issues.append({
                    "layer": 3,
                    "severity": "error",
                    "category": "constant_bank",
                    "message": f"Constant register {reg_key} mismatch: L2={diff:.4f} (rel={rel:.3f})",
                })

    # 3-way HARD triangulation against live Xenos GPU registers from xenos.fh1frame (Master Plan L3 v2)
    xenos_triangulation: dict[str, Any] = {}
    if xenos_regs:
        tri_regs = ("sun_dir", "sun_color", "amb_color", "sky_color", "ground_color", "fog_color")
        if game in ("fm3", "fm4"):
            tri_regs = tri_regs + ("v2_lightmap_col1", "v2_lightmap_col2", "sky_scale")
        for reg_name in tri_regs:
            xv = xenos_regs.get(reg_name)
            nv = n_lp.get(reg_name)
            if xv and nv:
                if reg_name == "sun_dir":
                    ang = _angle_deg(xv, nv)
                    xenos_triangulation["sun_dir_xenos_vs_native_deg"] = round(ang, 4)
                    if ang > 2.0:
                        issues.append({
                            "layer": 3,
                            "severity": "error",
                            "category": "xenos_reg_drift",
                            "message": f"Xenos GPU c250 sun_dir vs native differs by {ang:.2f} deg (> 2.0 deg)",
                        })
                else:
                    n_comp = 1 if reg_name == "sky_scale" else 3
                    diff = _vec_l2(xv, nv, n_comp)
                    scale = max(1e-4, _vec_l2(xv, [0.0] * n_comp, n_comp))
                    rel = diff / scale
                    xenos_triangulation[f"{reg_name}_xenos_vs_native_l2"] = round(diff, 5)
                    xenos_triangulation[f"{reg_name}_xenos_vs_native_rel"] = round(rel, 5)
                    if rel > 0.05 and diff > 0.03:
                        issues.append({
                            "layer": 3,
                            "severity": "error",
                            "category": "xenos_reg_drift",
                            "message": (
                                f"Xenos GPU {reg_name} vs native drift: rel={rel:.3f} (> 0.05), L2={diff:.4f} "
                                f"xenos={[round(float(v), 4) for v in xv[:n_comp]]} "
                                f"native={[round(float(v), 4) for v in nv[:n_comp]]}"
                            ),
                        })

    passed = not any(i["severity"] == "error" for i in issues)
    return {
        "passed": passed,
        "guest_auth_valid": auth_valid,
        "native_auth_active": native_auth_active,
        "comparisons": comparisons,
        "xenos_gpu_triangulation": xenos_triangulation,
        "issues": issues,
    }


# ---------------------------------------------------------------------------
# Layer 4: Reverse-Z Depth Buffer Diff (F32D) & Perceptual LDR-FLIP
# ---------------------------------------------------------------------------
def read_f32d(path: Path) -> np.ndarray:
    raw = path.read_bytes()
    if len(raw) < 16:
        raise ValueError(f"F32D file too small: {path}")
    magic, w, h, _flags = struct.unpack("<4I", raw[:16])
    if magic != 0x44323346:
        raise ValueError(f"Invalid F32D magic 0x{magic:08X} in {path}")
    arr = np.frombuffer(raw, dtype="<f4", offset=16)
    if arr.size != w * h:
        raise ValueError(f"F32D size mismatch: expected {w * h}, got {arr.size}")
    return arr.reshape((h, w))


def _srgb_to_linear(c: np.ndarray) -> np.ndarray:
    return np.where(c <= 0.04045, c / 12.92, np.power(np.clip((c + 0.055) / 1.055, 0.0, None), 2.4))


def _linear_rgb_to_lab(rgb: np.ndarray) -> np.ndarray:
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047
    y = (0.2126729 * r + 0.7151522 * g + 0.0721750 * b) / 1.00000
    z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883
    eps = 216.0 / 24389.0
    kap = 24389.0 / 27.0

    def f(t: np.ndarray) -> np.ndarray:
        return np.where(t > eps, np.cbrt(np.clip(t, 0.0, None)), (kap * t + 16.0) / 116.0)

    fx, fy, fz = f(x), f(y), f(z)
    L = 116.0 * fy - 16.0
    a = 500.0 * (fx - fy)
    bb = 200.0 * (fy - fz)
    return np.stack([L, a, bb], axis=-1)


def _box_blur3(img: np.ndarray) -> np.ndarray:
    p = np.pad(img, ((1, 1), (1, 1), (0, 0)), mode="edge")
    return (
        p[:-2, :-2] + p[:-2, 1:-1] + p[:-2, 2:]
        + p[1:-1, :-2] + p[1:-1, 1:-1] + p[1:-1, 2:]
        + p[2:, :-2] + p[2:, 1:-1] + p[2:, 2:]
    ) / 9.0


def compute_ldr_flip_map(ref_rgb_u8: np.ndarray, test_rgb_u8: np.ndarray) -> tuple[np.ndarray, str]:
    """Compute per-pixel LDR-FLIP error map in [0, 1]. Uses flip_evaluator if available, else numpy."""
    try:
        import flip_evaluator  # type: ignore

        ref_f = ref_rgb_u8.astype(np.float32) / 255.0
        tst_f = test_rgb_u8.astype(np.float32) / 255.0
        err_map, _, _ = flip_evaluator.evaluate(ref_f, tst_f, "LDR")
        return np.clip(err_map.astype(np.float32), 0.0, 1.0), "flip_evaluator"
    except Exception:
        pass

    ref_lin = _srgb_to_linear(ref_rgb_u8.astype(np.float32) / 255.0)
    tst_lin = _srgb_to_linear(test_rgb_u8.astype(np.float32) / 255.0)

    ref_csf = _box_blur3(ref_lin)
    tst_csf = _box_blur3(tst_lin)

    ref_lab = _linear_rgb_to_lab(ref_csf)
    tst_lab = _linear_rgb_to_lab(tst_csf)
    dlab = ref_lab - tst_lab
    de = np.abs(dlab[..., 0]) + np.sqrt(dlab[..., 1] ** 2 + dlab[..., 2] ** 2 + 1e-8)
    ec = np.clip(de / 100.0, 0.0, 1.0) ** 0.7

    ref_y = 0.2126 * ref_lin[..., 0] + 0.7152 * ref_lin[..., 1] + 0.0722 * ref_lin[..., 2]
    tst_y = 0.2126 * tst_lin[..., 0] + 0.7152 * tst_lin[..., 1] + 0.0722 * tst_lin[..., 2]
    ry_gx = np.diff(ref_y, axis=1, prepend=ref_y[:, :1])
    ry_gy = np.diff(ref_y, axis=0, prepend=ref_y[:1, :])
    ty_gx = np.diff(tst_y, axis=1, prepend=tst_y[:, :1])
    ty_gy = np.diff(tst_y, axis=0, prepend=tst_y[:1, :])
    ef = np.clip(np.sqrt((ry_gx - ty_gx) ** 2 + (ry_gy - ty_gy) ** 2) * 1.5, 0.0, 1.0) ** 0.5

    flip_map = np.power(np.clip(ec, 1e-6, 1.0), 1.0 - ef) * (ec > 1e-5)
    return np.clip(flip_map.astype(np.float32), 0.0, 1.0), "numpy_ldr_flip"


def save_heatmap_png(err_map: np.ndarray, out_path: Path) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    v = np.clip(err_map, 0.0, 1.0)
    r = np.clip(v * 2.2, 0.0, 1.0)
    g = np.clip((v - 0.35) * 1.8, 0.0, 1.0)
    b = np.clip(np.sin(v * math.pi) * 0.85, 0.0, 1.0)
    rgb = (np.stack([r, g, b], axis=-1) * 255.0).astype(np.uint8)
    Image.fromarray(rgb, mode="RGB").save(out_path)


def analyze_layer4_depth_and_visual(
    bundle_dir: Path,
    compare_png: Path | None = None,
    heatmap_out: Path | None = None,
    *,
    require_depth: bool = True,
    require_visual: bool = True,
    max_flip_mean: float = 0.12,
) -> dict[str, Any]:
    issues: list[dict[str, Any]] = []
    depth_report: dict[str, Any] = {"available": False}

    native_depth_path = bundle_dir / "native_depth.f32"
    xenos_depth_path = bundle_dir / "xenos_depth.f32"
    if not native_depth_path.exists():
        if require_depth:
            issues.append({
                "layer": 4,
                "severity": "error",
                "category": "missing_artifact",
                "message": "Missing native_depth.f32: PASS (N/A) is banned under Zero-False-Pass v2",
            })
    else:
        nd = read_f32d(native_depth_path)
        finite = np.isfinite(nd)
        finite_ratio = float(np.mean(finite))
        valid = nd[finite]
        sky_ratio = float(np.mean(valid >= 19000.0)) if valid.size else 1.0
        near_ratio = float(np.mean((valid > 0.0) & (valid < 25.0))) if valid.size else 0.0
        mid_ratio = float(np.mean((valid >= 25.0) & (valid < 250.0))) if valid.size else 0.0
        far_ratio = float(np.mean((valid >= 250.0) & (valid < 19000.0))) if valid.size else 0.0
        depth_report = {
            "available": True,
            "width": int(nd.shape[1]),
            "height": int(nd.shape[0]),
            "finite_ratio": round(finite_ratio, 6),
            "min_m": round(float(np.min(valid)), 4) if valid.size else 0.0,
            "median_m": round(float(np.median(valid)), 4) if valid.size else 0.0,
            "sky_ratio": round(sky_ratio, 4),
            "bands": {
                "near_0_25m": round(near_ratio, 4),
                "mid_25_250m": round(mid_ratio, 4),
                "far_250_19000m": round(far_ratio, 4),
                "sky_ge_19000m": round(sky_ratio, 4),
            },
        }
        if finite_ratio < 0.999:
            issues.append({
                "layer": 4,
                "severity": "error",
                "category": "depth_nan",
                "message": f"Native depth contains non-finite values (finite_ratio={finite_ratio:.5f})",
            })
        if sky_ratio > 0.98:
            issues.append({
                "layer": 4,
                "severity": "error",
                "category": "depth_empty",
                "message": f"Native depth buffer is nearly all sky/far ({sky_ratio * 100:.1f}%)",
            })
        if xenos_depth_path.exists():
            xd = read_f32d(xenos_depth_path)
            if xd.shape == nd.shape:
                mask = np.isfinite(xd) & np.isfinite(nd) & ((xd < 19000.0) | (nd < 19000.0))
                if np.any(mask):
                    rel = np.abs(xd[mask] - nd[mask]) / np.maximum(1.0, np.minimum(xd[mask], nd[mask]))
                    outlier_pct = float(np.mean(rel > 0.15) * 100.0)
                    depth_report["xenos_vs_native"] = {
                        "mae_m": round(float(np.mean(np.abs(xd[mask] - nd[mask]))), 4),
                        "rel_outlier_gt15pct": round(outlier_pct, 3),
                    }
                    if outlier_pct > 10.0:
                        issues.append({
                            "layer": 4,
                            "severity": "error",
                            "category": "depth_mismatch",
                            "message": f"Xenos vs Native depth mismatch: {outlier_pct:.2f}% geometry pixels differ > 15%",
                        })

    visual_report: dict[str, Any] = {"available": False}
    xenos_img: np.ndarray | None = None
    native_img: np.ndarray | None = None
    src_desc = ""

    xp = bundle_dir / "xenos_final.png"
    np_path = bundle_dir / "native_final.png"
    if xp.exists() and np_path.exists():
        xenos_img = np.asarray(Image.open(xp).convert("RGB"))
        native_img = np.asarray(Image.open(np_path).convert("RGB"))
        src_desc = "paired_pngs"
    else:
        cand = compare_png if (compare_png and compare_png.exists()) else (bundle_dir / "compare.png")
        if cand.exists():
            full = np.asarray(Image.open(cand).convert("RGB"))
            h, w, _ = full.shape
            if w >= 2 * h:
                half = w // 2
                xenos_img = full[:, :half, :]
                native_img = full[:, half : half * 2, :]
                src_desc = f"split_2xW:{cand.name}"

    if xenos_img is not None and native_img is not None and xenos_img.shape == native_img.shape:
        fmap, backend = compute_ldr_flip_map(xenos_img, native_img)
        mean_flip = float(np.mean(fmap))
        p95_flip = float(np.percentile(fmap, 95))
        p99_flip = float(np.percentile(fmap, 99))
        h, w = fmap.shape
        hotspots = []
        for gy in range(4):
            for gx in range(4):
                y0, y1 = (gy * h) // 4, ((gy + 1) * h) // 4
                x0, x1 = (gx * w) // 4, ((gx + 1) * w) // 4
                cell_mean = float(np.mean(fmap[y0:y1, x0:x1]))
                hotspots.append({
                    "grid": f"r{gy}c{gx}",
                    "bbox": [x0, y0, x1, y1],
                    "mean_flip": round(cell_mean, 4),
                })
        hotspots.sort(key=lambda item: item["mean_flip"], reverse=True)
        visual_report = {
            "available": True,
            "source": src_desc,
            "backend": backend,
            "width": int(w),
            "height": int(h),
            "ldr_flip_mean": round(mean_flip, 5),
            "ldr_flip_p95": round(p95_flip, 5),
            "ldr_flip_p99": round(p99_flip, 5),
            "top_hotspots": hotspots[:5],
        }
        if heatmap_out is not None:
            save_heatmap_png(fmap, heatmap_out)
            visual_report["heatmap_path"] = str(heatmap_out)
        if mean_flip > max_flip_mean:
            issues.append({
                "layer": 4,
                "severity": "error",
                "category": "visual_flip",
                "message": (
                    f"Perceptual LDR-FLIP error exceeds hard gate: mean={mean_flip:.4f} > {max_flip_mean:.2f}, "
                    f"p95={p95_flip:.4f} (worst tile {hotspots[0]['grid']}={hotspots[0]['mean_flip']:.4f})"
                ),
            })
    elif require_visual:
        issues.append({
            "layer": 4,
            "severity": "error",
            "category": "missing_artifact",
            "message": "Missing paired/split compare PNGs (xenos_final.png+native_final.png or compare.png): PASS (N/A) is banned",
        })

    passed = not any(i["severity"] == "error" for i in issues)
    return {
        "passed": passed,
        "depth": depth_report,
        "visual": visual_report,
        "issues": issues,
    }


# ---------------------------------------------------------------------------
# Layer 5: Temporal Lifecycle, Streaming & ToD Cliff Invariants
# ---------------------------------------------------------------------------
def analyze_layer5_temporal(rows: list[dict[str, Any]]) -> dict[str, Any]:
    issues: list[dict[str, Any]] = []
    if not rows:
        return {"available": False, "passed": True, "frame_count": 0, "issues": []}

    white_frames = 0
    layer_fb_frames = 0
    max_upload_queue = 0
    lum_cliffs: list[dict[str, Any]] = []
    amb_cliffs: list[dict[str, Any]] = []
    sun_cliffs: list[dict[str, Any]] = []
    jitter_spikes: list[dict[str, Any]] = []
    mode_transitions: list[dict[str, Any]] = []
    lifecycle_leaks: list[dict[str, Any]] = []

    pre_race_freeroam_baseline: dict[str, Any] | None = None
    in_race = False

    for idx, r in enumerate(rows):
        wf = int(r.get("placeholder_white_draws", 0))
        lf = int(r.get("layer_fallback_draws", 0))
        uq = int(r.get("upload_queue_pending", 0))
        if wf > 0:
            white_frames += 1
        if lf > 0:
            layer_fb_frames += 1
        max_upload_queue = max(max_upload_queue, uq)

        gm = int(r.get("game_mode", 0))
        is_race_mode = gm in (3, 18)
        if idx > 0:
            prev = rows[idx - 1]
            prev_gm = int(prev.get("game_mode", 0))
            eye_jump = _vec_l2(r.get("eye", [0, 0, 0]), prev.get("eye", [0, 0, 0]), 3)
            tod_jump = abs(float(r.get("tod_sec", 0.0)) - float(prev.get("tod_sec", 0.0))) > 300.0
            if not tod_jump and idx >= 2:
                tod_jump = abs(float(prev.get("tod_sec", 0.0)) - float(rows[idx - 2].get("tod_sec", 0.0))) > 300.0
            is_cut = (
                (eye_jump > 15.0)
                or tod_jump
                or (gm != prev_gm)
                or (r.get("camera_mode") != prev.get("camera_mode"))
                or bool(r.get("showroom")) != bool(prev.get("showroom"))
            )

            if gm != prev_gm:
                mode_transitions.append({
                    "frame_seq": r.get("frame_seq"),
                    "from_mode": prev_gm,
                    "to_mode": gm,
                })
                if is_race_mode and not in_race:
                    in_race = True
                    pre_race_freeroam_baseline = prev
                elif not is_race_mode and in_race and pre_race_freeroam_baseline is not None:
                    in_race = False
                    base_crowds = int(pre_race_freeroam_baseline.get("crowd_native", 0))
                    now_crowds = int(r.get("crowd_native", 0))
                    now_guest_crowds = int(r.get("crowd_guest", 0))
                    if now_guest_crowds == 0 and now_crowds > max(50, base_crowds + 100):
                        leak = {
                            "frame_seq": r.get("frame_seq"),
                            "kind": "race_crowd_leak",
                            "pre_race_crowds": base_crowds,
                            "post_race_native_crowds": now_crowds,
                            "post_race_guest_crowds": now_guest_crowds,
                        }
                        lifecycle_leaks.append(leak)
                        issues.append({
                            "layer": 5,
                            "severity": "error",
                            "category": "lifecycle_leak",
                            "message": f"Post-race crowd leak at frame {r.get('frame_seq')}: guest=0, native={now_crowds} (pre-race={base_crowds})",
                        })

            if not is_cut and not r.get("paused", False):
                p_lum = float(prev.get("adapted_luminance", 0.5))
                c_lum = float(r.get("adapted_luminance", 0.5))
                if p_lum > 1e-4 and abs(c_lum - p_lum) / p_lum > 0.25:
                    lum_cliffs.append({"frame_seq": r.get("frame_seq"), "prev": round(p_lum, 4), "curr": round(c_lum, 4)})
                d_amb = _vec_l2(r.get("amb_color", [0, 0, 0]), prev.get("amb_color", [0, 0, 0]), 3)
                if d_amb > 0.15:
                    amb_cliffs.append({"frame_seq": r.get("frame_seq"), "delta_l2": round(d_amb, 4)})
                d_sun = _vec_l2(r.get("sun_color", [0, 0, 0]), prev.get("sun_color", [0, 0, 0]), 3)
                if d_sun > 0.25:
                    sun_cliffs.append({"frame_seq": r.get("frame_seq"), "delta_l2": round(d_sun, 4)})

            if idx >= 2 and not is_cut:
                p2 = rows[idx - 2]
                v0 = np.array(prev.get("player_pos", [0, 0, 0])) - np.array(p2.get("player_pos", [0, 0, 0]))
                v1 = np.array(r.get("player_pos", [0, 0, 0])) - np.array(prev.get("player_pos", [0, 0, 0]))
                if float(np.dot(v0, v1)) < -0.0025 and float(np.linalg.norm(v1 - v0)) > 0.10:
                    jitter_spikes.append({"frame_seq": r.get("frame_seq"), "reversal_m": round(float(np.linalg.norm(v1 - v0)), 4)})

    if white_frames > 0:
        issues.append({
            "layer": 5,
            "severity": "error",
            "category": "untextured_residency",
            "message": f"Untextured placeholder_white_draws observed on {white_frames}/{len(rows)} trace frames",
        })
    if layer_fb_frames > 0:
        issues.append({
            "layer": 5,
            "severity": "error",
            "category": "layer_fallback_residency",
            "message": f"Material layer_fallback_draws observed on {layer_fb_frames}/{len(rows)} trace frames",
        })
    if amb_cliffs:
        issues.append({
            "layer": 5,
            "severity": "error",
            "category": "ambient_cliff",
            "message": f"{len(amb_cliffs)} single-frame ambient lighting cliff(s) detected (max L2={max(c['delta_l2'] for c in amb_cliffs):.4f})",
        })
    if lum_cliffs:
        issues.append({
            "layer": 5,
            "severity": "warn",
            "category": "exposure_cliff",
            "message": f"{len(lum_cliffs)} single-frame adapted_luminance jump(s) > 25% detected",
        })
    if jitter_spikes:
        issues.append({
            "layer": 5,
            "severity": "warn",
            "category": "car_jitter",
            "message": f"{len(jitter_spikes)} 1-frame car position reversal spike(s) detected",
        })

    passed = not any(i["severity"] == "error" for i in issues)
    return {
        "available": True,
        "passed": passed,
        "frame_count": len(rows),
        "white_draw_frames": white_frames,
        "layer_fallback_frames": layer_fb_frames,
        "max_upload_queue_pending": max_upload_queue,
        "mode_transitions": mode_transitions,
        "lifecycle_leaks": lifecycle_leaks,
        "lum_cliffs": lum_cliffs[:10],
        "amb_cliffs": amb_cliffs[:10],
        "sun_cliffs": sun_cliffs[:10],
        "jitter_spikes": jitter_spikes[:10],
        "issues": issues,
    }


# ---------------------------------------------------------------------------
# Coverage Matrix Builder & Markdown Renderer
# ---------------------------------------------------------------------------
def build_coverage_matrix(bundle_reports: list[dict[str, Any]], layer5: dict[str, Any]) -> list[dict[str, Any]]:
    def _max_level(checks: list[bool]) -> int:
        lvl = 0
        for ok in checks:
            if ok:
                lvl += 1
            else:
                break
        return lvl

    def _cat_ok(layer_key: str, cats: set[str]) -> bool:
        if not bundle_reports:
            return False
        for b in bundle_reports:
            for iss in b[layer_key]["issues"]:
                if iss["severity"] == "error" and iss["category"] in cats:
                    return False
        return True

    any_xenos = any(b["layer2"]["xenos_census"].get("available") for b in bundle_reports)
    any_depth = any(b["layer4"]["depth"].get("available") for b in bundle_reports)
    any_visual = any(b["layer4"]["visual"].get("available") for b in bundle_reports)
    cam_l1_ok = _cat_ok("layer1", {"camera", "cars", "strict_retail"})
    world_l1_ok = _cat_ok("layer1", {"world_oids", "strict_retail"})
    actors_l1_ok = _cat_ok("layer1", {"crowds", "particles", "anim_pgeo", "world_oids"})
    l2_ok = all(b["layer2"]["passed"] for b in bundle_reports) if bundle_reports else False
    l3_ok = all(b["layer3"]["passed"] for b in bundle_reports) if bundle_reports else False
    l4_ok = all(b["layer4"]["passed"] for b in bundle_reports) if bundle_reports else False
    l5_ok = bool(layer5.get("available") and layer5.get("passed"))

    return [
        {
            "subsystem": "Camera & Vehicle Roster",
            "level": _max_level([bool(bundle_reports), cam_l1_ok, any_depth and l4_ok, any_visual and l4_ok, l5_ok]),
            "layer1": "PASS" if cam_l1_ok else "FAIL",
            "layer2": "N/A",
            "layer3": "N/A",
            "layer4": "PASS" if (any_depth and l4_ok) else ("PENDING" if not any_depth else "FAIL"),
            "layer5": "PASS" if l5_ok else ("N/A" if not layer5.get("available") else "FAIL"),
        },
        {
            "subsystem": "World Materials & .fxobj Draws",
            "level": _max_level([bool(bundle_reports), world_l1_ok and l2_ok, any_xenos and l2_ok, any_visual and l4_ok, l5_ok]),
            "layer1": "PASS" if world_l1_ok else "FAIL",
            "layer2": "PASS" if (any_xenos and l2_ok) else ("PARTIAL" if l2_ok else "FAIL"),
            "layer3": "PASS" if l3_ok else "FAIL",
            "layer4": "PASS" if (any_visual and l4_ok) else "PENDING",
            "layer5": "PASS" if l5_ok else ("N/A" if not layer5.get("available") else "FAIL"),
        },
        {
            "subsystem": "Lighting, Fog & Post-FX (c0..c255)",
            "level": _max_level([bool(bundle_reports), cam_l1_ok, l3_ok, any_visual and l4_ok, l5_ok]),
            "layer1": "PASS" if cam_l1_ok else "FAIL",
            "layer2": "PASS" if any_xenos else "N/A",
            "layer3": "PASS" if l3_ok else "FAIL",
            "layer4": "PASS" if (any_visual and l4_ok) else "PENDING",
            "layer5": "PASS" if l5_ok else ("N/A" if not layer5.get("available") else "FAIL"),
        },
        {
            "subsystem": "Crowds, Anim PGEO, Particles & OIDs",
            "level": _max_level([bool(bundle_reports), actors_l1_ok, any_xenos, l4_ok, l5_ok]),
            "layer1": "PASS" if actors_l1_ok else "FAIL",
            "layer2": "PASS" if any_xenos else "N/A",
            "layer3": "N/A",
            "layer4": "PASS" if (any_depth and l4_ok) else "PENDING",
            "layer5": "PASS" if l5_ok else ("N/A" if not layer5.get("available") else "FAIL"),
        },
    ]


def render_markdown_ledger(ledger: dict[str, Any]) -> str:
    game_label = ledger.get("game_name") or str(ledger.get("game", "fh1")).upper()
    lines = [
        f"# {game_label} Deterministic Runtime Parity Ledger",
        "",
        f"- **Game:** `{ledger.get('game', 'fh1')}` ({game_label})",
        f"- **Bundles analyzed:** {len(ledger['bundles'])}",
        f"- **Overall deterministic status:** `{'PASS' if ledger['overall_passed'] else 'FAIL'}`",
        f"- **Total errors:** {ledger['error_count']} | **Warnings:** {ledger['warning_count']}",
        "",
        "## Parity Coverage Matrix (Levels 0–5)",
        "",
        "| Subsystem | Coverage Level | L1 Scene | L2 Draws/.fxobj | L3 Constants | L4 Depth/FLIP | L5 Temporal |",
        "| --- | :---: | :---: | :---: | :---: | :---: | :---: |",
    ]
    for row in ledger["coverage_matrix"]:
        lines.append(
            f"| {row['subsystem']} | L{row['level']} | {row['layer1']} | {row['layer2']} | "
            f"{row['layer3']} | {row['layer4']} | {row['layer5']} |"
        )

    lines.extend(["", "## Per-Bundle Summary", ""])
    lines.append(
        "| Bundle | Strict Retail | Xenos Draws (.fxobj) | White/Fallback Draws | L1 | L2 | L3 | L4 (FLIP mean) |"
    )
    lines.append("| --- | :---: | :---: | :---: | :---: | :---: | :---: | :---: |")
    for b in ledger["bundles"]:
        xc = b["layer2"]["xenos_census"]
        xstr = f"{xc['total_xenos_draws']} ({xc['unique_fxobj_families']} fams)" if xc.get("available") else "MISSING"
        wf = f"{b['layer2']['placeholder_white_draws']}/{b['layer2']['layer_fallback_draws']}"
        vis = b["layer4"]["visual"]
        fl = f"{vis['ldr_flip_mean']:.4f}" if vis.get("available") else "MISSING"
        lines.append(
            f"| `{b['label']}` | {'CLEAN' if b['layer1']['strict_retail_clean'] else 'DIRTY'} | "
            f"{xstr} | {wf} | {'PASS' if b['layer1']['passed'] else 'FAIL'} | "
            f"{'PASS' if b['layer2']['passed'] else 'FAIL'} | {'PASS' if b['layer3']['passed'] else 'FAIL'} | "
            f"{'PASS' if b['layer4']['passed'] else 'FAIL'} ({fl}) |"
        )

    if ledger["layer5"].get("available"):
        l5 = ledger["layer5"]
        lines.extend([
            "",
            "## Layer 5: Temporal & Lifecycle Audit",
            "",
            f"- **Frames traced:** {l5['frame_count']}",
            f"- **Untextured (white) frames:** {l5['white_draw_frames']} | **Layer fallback frames:** {l5['layer_fallback_frames']} | **Max upload queue:** {l5['max_upload_queue_pending']}",
            f"- **Mode transitions:** {len(l5['mode_transitions'])} | **Lifecycle leaks:** {len(l5['lifecycle_leaks'])}",
            f"- **Ambient cliffs:** {len(l5['amb_cliffs'])} | **Exposure cliffs:** {len(l5['lum_cliffs'])} | **Car jitter spikes:** {len(l5['jitter_spikes'])}",
        ])

    if ledger["defects"]:
        lines.extend(["", "## Ranked Deterministic Defects", ""])
        for i, d in enumerate(ledger["defects"], 1):
            lines.append(
                f"{i}. **[L{d['layer']} {d['severity'].upper()} — {d['category']}]** (`{d.get('bundle', 'temporal')}`): {d['message']}"
            )
    else:
        lines.extend(["", "## Ranked Deterministic Defects", "", "None — all active deterministic gates passed."])

    if ledger.get("negative_controls"):
        lines.extend(["", "## Mandatory Negative Control Suite (NC1-NC7)", ""])
        for note in ledger["negative_controls"]["notes"]:
            lines.append(f"- {note}")

    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------------------
# Mandatory Built-In Negative Control Suite (All 5 Layers: NC1-NC7)
# ---------------------------------------------------------------------------
def _make_clean_synthetic_pair(game: str = "fh1") -> tuple[dict[str, Any], dict[str, Any]]:
    car_a = "FER_458Italia_10" if game == "fm4" else "for_mustang_13"
    car_b = "POR_911GT2RS_12" if game == "fm4" else "nis_gtr_12"
    guest: dict[str, Any] = {
        "schema_version": 1,
        "game": game,
        "frame_seq": 500,
        "frame_flags": FLAG_AUTH_ANIM_PGEO | FLAG_AUTH_CROWDS | FLAG_AUTH_WORLD_OIDS | FLAG_AUTH_LIGHTING,
        "camera": {
            "eye_d": [100.0, 20.0, -50.0],
            "view_proj_d": [1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0],
        },
        "auth_lighting": {
            "valid": True,
            "sun_dir_c250": [0.0, 0.8, 0.6, 0.0],
            "sun_color_c251": [2.0, 1.8, 1.5, 20.0],
            "amb_color_c221": [0.30, 0.35, 0.42, 1.0],
            "sky_color_c196": [0.35, 0.45, 0.60, 1.0],
            "ground_color_c197": [0.18, 0.16, 0.14, 1.0],
            "fog_color_c242": [0.50, 0.55, 0.62, 50.0],
            "fog_color2_c215": [0.80, 0.70, 0.55, 200.0],
            "emissive_switch_c213": [-0.8, 1.0, 1.0, 0.0],
        },
        "entities": {
            "car_count": 2,
            "animated_object_count": 42,
            "crowd_spectator_count": 120,
            "particle_count": 30,
            "hidden_world_oid_count": 5,
            "hidden_world_oids_hash": 998877,
            "cars": [
                {"stable_id": 1001, "car_id": 238, "media_name": car_a, "pos": [100.0, 18.0, -45.0]},
                {"stable_id": 1002, "car_id": 412, "media_name": car_b, "pos": [108.0, 18.0, -30.0]},
            ],
        },
    }
    native: dict[str, Any] = {
        "schema_version": 1,
        "game": game,
        "strict_retail": {"clean": True, "violations": []},
        "camera": copy.deepcopy(guest["camera"]),
        "lighting_and_post": {
            "sun_dir": [0.0, 0.8, 0.6],
            "sun_color": [2.0, 1.8, 1.5, 20.0],
            "amb_color": [0.30, 0.35, 0.42, 1.0],
            "sky_color": [0.35, 0.45, 0.60, 1.0],
            "ground_color": [0.18, 0.16, 0.14, 1.0],
            "fog_color": [0.50, 0.55, 0.62, 50.0],
            "fog_scatter": [0.80, 0.70, 0.55, 200.0],
            "emissive_switch": [-0.8, 1.0, 1.0, 0.0],
        },
        "draws_summary": {
            "draws_drawn": 950,
            "resident_draws": 2200,
            "placeholder_white_draws": 0,
            "layer_fallback_draws": 0,
            "upload_queue_pending": 0,
        },
        "entities": {
            "crowd_spectators": 120,
            "live_particles": 30,
            "anim_object_count": 42,
            "hidden_world_oid_count": 5,
            "hidden_world_oids_hash": 998877,
            "cars": [
                {"stable_id": 1001, "car_id": 238, "pos": [100.0, 18.0, -45.0], "asset_loaded": True},
                {"stable_id": 1002, "car_id": 412, "pos": [108.0, 18.0, -30.0], "asset_loaded": True},
            ],
        },
    }
    if game in ("fm3", "fm4"):
        guest["auth_lighting"].update({
            "fog_consts_c241": [120.0, 0.0012, 0.0, 0.85],
            "v2_lightmap_col1_c247": [0.22, 0.24, 0.28, 1.0],
            "v2_lightmap_col2_c248": [0.92, 0.90, 0.86, 1.0],
            "sky_scale_c222": [1.15, 0.0, 0.0, 1.0],
            "road_spec_params1_c223": [0.85, 0.45, 0.20, 0.10],
            "road_spec_params2_c224": [24.0, 12.0, 0.15, 0.90],
            "track_lightmap_params": [1.0, 0.0, 0.25, 1.0],
            "has_sh_l1": True,
            "sh_l1_r": [0.42, 0.12, -0.05, 0.08],
            "sh_l1_g": [0.45, 0.15, -0.04, 0.06],
            "sh_l1_b": [0.52, 0.22, -0.02, 0.04],
        })
        native["lighting_and_post"].update({
            "fog_params": [120.0, 0.0012, 0.0, 0.85],
            "v2_lightmap_col1": [0.22, 0.24, 0.28, 1.0],
            "v2_lightmap_col2": [0.92, 0.90, 0.86, 1.0],
            "sky_scale": [1.15, 0.0, 0.0, 1.0],
            "road_spec_params1": [0.85, 0.45, 0.20, 0.10],
            "road_spec_params2": [24.0, 12.0, 0.15, 0.90],
            "track_lightmap_params": [1.0, 0.0, 0.25, 1.0],
            "sh_l1_r": [0.42, 0.12, -0.05, 0.08],
            "sh_l1_g": [0.45, 0.15, -0.04, 0.06],
            "sh_l1_b": [0.52, 0.22, -0.02, 0.04],
        })
    return guest, native


def _write_minimal_fh1frame(path: Path, vs_code: bytes, ps_code: bytes) -> None:
    """Write a minimal single-draw FH1FRM01 dump for Layer 2 .fxobj matching negative controls."""
    pixel_inspect = _load_re_module("inspect_fh1_pixel", "inspect-fh1-pixel.py")
    regs = [0] * 0x5000
    vp_words = struct.unpack("<4I", struct.pack("<4f", 640.0, 640.0, -360.0, 360.0))
    for k, w in enumerate(vp_words):
        regs[pixel_inspect.REG_PA_CL_VPORT_XSCALE + k] = w
    regs[pixel_inspect.REG_RB_BLENDCONTROL0] = 0x00000001
    regs[pixel_inspect.REG_RB_COLORCONTROL] = 0x00000000
    regs[pixel_inspect.REG_PA_SU_SC_MODE_CNTL] = 0x00000002

    vs_words = struct.unpack(f">{len(vs_code) // 4}I", vs_code)
    ps_words = struct.unpack(f">{len(ps_code) // 4}I", ps_code)
    pkt_hdr = (3 << 30) | (0 << 16) | (0x36 << 8)
    draw_init = 4 | (2 << 6) | (30 << 16)
    packets = (pkt_hdr, draw_init)

    out = bytearray()
    out.extend(b"FH1FRM01")
    out.extend(struct.pack("<Q", 1))
    out.extend(struct.pack("<I", len(regs)))
    out.extend(struct.pack(f"<{len(regs)}I", *regs))
    out.extend(struct.pack("<I", 2))
    out.extend(struct.pack("<II", 0, len(vs_words)))
    out.extend(struct.pack(f"<{len(vs_words)}I", *vs_words))
    out.extend(struct.pack("<II", 1, len(ps_words)))
    out.extend(struct.pack(f"<{len(ps_words)}I", *ps_words))
    out.extend(struct.pack("<I", len(packets)))
    out.extend(struct.pack(f">{len(packets)}I", *packets))
    out.extend(struct.pack("<I", 0))
    path.write_bytes(bytes(out))


def run_negative_controls(game: str = "fh1") -> tuple[bool, list[str]]:
    notes: list[str] = []
    all_ok = True
    base_g, base_n = _make_clean_synthetic_pair(game=game)

    assert analyze_layer1_scene(base_g, base_n)["passed"]
    assert analyze_layer2_draws(base_n, None, game=game)[0]["passed"]
    assert analyze_layer3_constants(base_g, base_n, game=game)["passed"]

    # NC1 (Layer 1): Drop car stable_id=1002
    n1 = copy.deepcopy(base_n)
    n1["entities"]["cars"] = [c for c in n1["entities"]["cars"] if c["stable_id"] != 1002]
    r1 = analyze_layer1_scene(base_g, n1)
    if (not r1["passed"]) and any("1002" in i["message"] for i in r1["issues"]):
        notes.append("NC1 [PASS] Layer 1: dropped car stable_id=1002 caught and named")
    else:
        all_ok = False
        notes.append(f"NC1 [FAIL] Layer 1: dropped car not caught ({r1})")

    # NC2 (Layer 2): Inject placeholder_white_draws=3
    n2 = copy.deepcopy(base_n)
    n2["draws_summary"]["placeholder_white_draws"] = 3
    r2, _ = analyze_layer2_draws(n2, None, game=game)
    if (not r2["passed"]) and any("placeholder_white_draws" in i["message"] for i in r2["issues"]):
        notes.append("NC2 [PASS] Layer 2: placeholder_white_draws=3 caught by zero-fallback gate")
    else:
        all_ok = False
        notes.append(f"NC2 [FAIL] Layer 2: placeholder_white_draws not caught ({r2})")

    # NC3 (Layer 1): Inject strict-retail violation (vrs_active)
    n3 = copy.deepcopy(base_n)
    n3["strict_retail"] = {"clean": False, "violations": ["vrs_active"]}
    r3 = analyze_layer1_scene(base_g, n3, enforce_strict_retail=True)
    if (not r3["passed"]) and any("vrs_active" in i["message"] for i in r3["issues"]):
        notes.append("NC3 [PASS] Layer 1: strict-retail violation (vrs_active) caught")
    else:
        all_ok = False
        notes.append(f"NC3 [FAIL] Layer 1: vrs_active violation not caught ({r3})")

    # NC4 (Layer 3): Perturb amb_color (+ circuit SH/lightmap drift on FM3/FM4)
    n4 = copy.deepcopy(base_n)
    n4["lighting_and_post"]["amb_color"] = [0.65, 0.70, 0.77, 1.0]
    if game in ("fm3", "fm4"):
        n4["lighting_and_post"]["sh_l1_r"] = [0.95, 0.12, -0.05, 0.08]
        n4["lighting_and_post"]["v2_lightmap_col1"] = [0.75, 0.24, 0.28, 1.0]
    r4 = analyze_layer3_constants(base_g, n4, game=game)
    amb_hit = any("amb_color" in i["message"] for i in r4["issues"])
    circuit_hit = (
        True
        if game not in ("fm3", "fm4")
        else (
            any("sh_l1_r" in i["message"] for i in r4["issues"])
            and any("v2_lightmap_col1" in i["message"] for i in r4["issues"])
        )
    )
    if (not r4["passed"]) and amb_hit and circuit_hit:
        suffix = " + circuit sh_l1_r/v2_lightmap_col1" if game in ("fm3", "fm4") else ""
        notes.append(f"NC4 [PASS] Layer 3: ambient lighting constant drift{suffix} caught and named")
    else:
        all_ok = False
        notes.append(f"NC4 [FAIL] Layer 3: lighting drift not caught ({r4})")

    # NC5 (Layer 4): Inject high-contrast visual patch into synthetic pair -> LDR-FLIP must spike
    ref = np.full((64, 64, 3), 80, dtype=np.uint8)
    tst = ref.copy()
    tst[16:48, 16:48, :] = 240
    fmap, _ = compute_ldr_flip_map(ref, tst)
    if float(np.mean(fmap)) > 0.10 and float(np.max(fmap[16:48, 16:48])) > 0.50:
        notes.append(f"NC5 [PASS] Layer 4: synthetic visual defect caught (LDR-FLIP mean={float(np.mean(fmap)):.3f})")
    else:
        all_ok = False
        notes.append(f"NC5 [FAIL] Layer 4: synthetic visual defect not caught (mean={float(np.mean(fmap)):.3f})")

    # NC6 (Layer 5): Inject post-race crowd leak + ambient cliff
    trace = [
        {"frame_seq": 100, "game_mode": 1, "camera_mode": 0, "eye": [0, 5, 0], "player_pos": [0, 0, 0],
         "crowd_guest": 0, "crowd_native": 10, "adapted_luminance": 0.4, "amb_color": [0.2, 0.2, 0.2],
         "sun_color": [1.0, 1.0, 1.0], "placeholder_white_draws": 0, "layer_fallback_draws": 0, "upload_queue_pending": 0},
        {"frame_seq": 101, "game_mode": 3, "camera_mode": 0, "eye": [0, 5, 0], "player_pos": [0, 0, 0],
         "crowd_guest": 400, "crowd_native": 400, "adapted_luminance": 0.4, "amb_color": [0.2, 0.2, 0.2],
         "sun_color": [1.0, 1.0, 1.0], "placeholder_white_draws": 0, "layer_fallback_draws": 0, "upload_queue_pending": 0},
        {"frame_seq": 102, "game_mode": 1, "camera_mode": 0, "eye": [0, 5, 0], "player_pos": [0, 0, 0],
         "crowd_guest": 0, "crowd_native": 380, "adapted_luminance": 0.4, "amb_color": [0.2, 0.2, 0.2],
         "sun_color": [1.0, 1.0, 1.0], "placeholder_white_draws": 0, "layer_fallback_draws": 0, "upload_queue_pending": 0},
        {"frame_seq": 103, "game_mode": 1, "camera_mode": 0, "eye": [0, 5, 1], "player_pos": [0, 0, 1],
         "crowd_guest": 0, "crowd_native": 380, "adapted_luminance": 0.4, "amb_color": [0.7, 0.7, 0.7],
         "sun_color": [1.0, 1.0, 1.0], "placeholder_white_draws": 0, "layer_fallback_draws": 0, "upload_queue_pending": 0},
    ]
    r6 = analyze_layer5_temporal(trace)
    cats = {i["category"] for i in r6["issues"]}
    if (not r6["passed"]) and "lifecycle_leak" in cats and "ambient_cliff" in cats:
        notes.append("NC6 [PASS] Layer 5: post-race crowd lifecycle_leak and ambient_cliff caught")
    else:
        all_ok = False
        notes.append(f"NC6 [FAIL] Layer 5: expected lifecycle_leak + ambient_cliff, got {cats}")

    # NC7 (Layer 2 real FH1FRM01 .fxobj census): matched PS passes, unmatched PS fails loudly
    with tempfile.TemporaryDirectory(prefix="parity_nc7_") as tmp:
        dump_p = Path(tmp) / "nc7.fh1frame"
        vs_code = b"\xAA\xBB\xCC\xDD" * 6
        ps_code = b"\x55\x66\x77\x88" * 6
        _write_minimal_fh1frame(dump_p, vs_code=vs_code, ps_code=ps_code)
        fx_stem = "fm4_track_circuit.fxobj" if game == "fm4" else f"{game}_world.fxobj"
        fx_matched = {
            ps_code: [(Path(fx_stem), {"techniques": ["Main/p0"], "ctab": {"s": [(0, 1, "DiffuseSamp")]}})]
        }
        r7_ok, _ = analyze_layer2_draws(base_n, dump_p, fx_multi=fx_matched, game=game)
        r7_bad, _ = analyze_layer2_draws(base_n, dump_p, fx_multi={}, game=game)
        if (
            r7_ok["passed"]
            and r7_ok["xenos_census"]["unmatched_fxobj_draws"] == 0
            and (not r7_bad["passed"])
            and r7_bad["xenos_census"]["unmatched_fxobj_draws"] == 1
            and any(i["category"] == "unmatched_fxobj" for i in r7_bad["issues"])
        ):
            notes.append(f"NC7 [PASS] Layer 2 ({game}): matched .fxobj passes and unmatched_fxobj_draws=1 fails loudly")
        else:
            all_ok = False
            notes.append(f"NC7 [FAIL] Layer 2 ({game}): expected matched pass + unmatched fail (ok={r7_ok}, bad={r7_bad})")

    # NC8 (Zero-False-Pass v2): Missing xenos.fh1frame / native_depth.f32 / compare PNGs MUST HARD FAIL (no PASS N/A)
    with tempfile.TemporaryDirectory(prefix="parity_nc8_") as tmp:
        bdir = Path(tmp) / "partial_bundle"
        bdir.mkdir()
        (bdir / "guest_state.json").write_text(json.dumps(base_g), encoding="utf-8")
        (bdir / "native_manifest.json").write_text(json.dumps(base_n), encoding="utf-8")
        rep8 = analyze_bundle_dir(
            bdir, compare_dir=None, out_dir=None, fx_multi=None, enforce_strict_retail=True, game=game,
            require_artifacts=True,
        )
        l2_miss = any(i["category"] == "missing_artifact" for i in rep8["layer2"]["issues"])
        l4_miss = sum(1 for i in rep8["layer4"]["issues"] if i["category"] == "missing_artifact")
        if (not rep8["passed"]) and l2_miss and l4_miss >= 2:
            notes.append("NC8 [PASS] Zero-False-Pass v2: missing xenos.fh1frame/depth/PNGs hard-fail (0 PASS N/A)")
        else:
            all_ok = False
            notes.append(f"NC8 [FAIL] Zero-False-Pass v2: expected missing-artifact hard fail (rep8={rep8})")

    # NC9 (Layer 4 v2): FLIP mean > 0.12 (even < 0.35) MUST HARD FAIL with severity=error
    with tempfile.TemporaryDirectory(prefix="parity_nc9_") as tmp:
        bdir = Path(tmp) / "flip_bundle"
        bdir.mkdir()
        # Write valid native_depth.f32 (64x64 at 15.0m)
        depth_arr = np.full((64, 64), 15.0, dtype="<f4")
        (bdir / "native_depth.f32").write_bytes(struct.pack("<4I", 0x44323346, 64, 64, 0) + depth_arr.tobytes())
        ref_i = np.full((64, 64, 3), 90, dtype=np.uint8)
        tst_i = ref_i.copy()
        tst_i[8:56, 8:56, :] = 185  # ~0.18..0.30 FLIP mean: caught by <= 0.12 hard gate, missed by old 0.35 warn
        Image.fromarray(ref_i, mode="RGB").save(bdir / "xenos_final.png")
        Image.fromarray(tst_i, mode="RGB").save(bdir / "native_final.png")
        r9 = analyze_layer4_depth_and_visual(bdir, require_depth=True, require_visual=True, max_flip_mean=0.12)
        if (not r9["passed"]) and any(i["severity"] == "error" and i["category"] == "visual_flip" for i in r9["issues"]):
            notes.append(
                f"NC9 [PASS] Layer 4 v2: FLIP mean={r9['visual']['ldr_flip_mean']:.3f} > 0.12 hard-failed as error"
            )
        else:
            all_ok = False
            notes.append(f"NC9 [FAIL] Layer 4 v2: FLIP > 0.12 did not hard-fail ({r9})")

    # NC10 (Layer 3 v2): Xenos GPU constant triangulation > 5% RGB / > 2.0 deg sun_dir MUST HARD FAIL
    xregs_bad = {
        "sun_dir": [0.75, 0.55, 0.36, 0.0],  # > 10 deg off base_n sun_dir
        "amb_color": [0.45, 0.45, 0.45, 1.0],  # > 100% off base_n amb_color
    }
    r10 = analyze_layer3_constants(base_g, base_n, xenos_regs=xregs_bad, game=game)
    x_errs = [i for i in r10["issues"] if i["severity"] == "error" and i["category"] == "xenos_reg_drift"]
    if (not r10["passed"]) and len(x_errs) >= 2:
        notes.append("NC10 [PASS] Layer 3 v2: Xenos GPU sun_dir (>2 deg) & amb_color (>5%) triangulation hard-failed")
    else:
        all_ok = False
        notes.append(f"NC10 [FAIL] Layer 3 v2: Xenos GPU triangulation did not hard-fail ({r10})")

    # NC11 (Layer 1/2 v2): particle emitter >0.25m, minimap AI blip mismatch, missing car env cubemap, untextured quad
    g11 = copy.deepcopy(base_g)
    n11 = copy.deepcopy(base_n)
    g11["entities"]["particle_emitters"] = [{"id": "smoke_0", "pos": [10.0, 1.0, 20.0]}]
    n11["entities"]["particle_emitters"] = [{"id": "smoke_0", "pos": [10.6, 1.0, 20.0]}]
    g11["hud"] = {"minimap_ai_blips": [{"x": 100.0, "y": 200.0}, {"x": 120.0, "y": 210.0}]}
    n11["hud"] = {"minimap_ai_blips": [{"x": 100.0, "y": 200.0}]}
    r11_l1 = analyze_layer1_scene(g11, n11)
    n11["entities"]["cars"][0]["has_env_cubemap"] = False
    n11["draws_summary"]["untextured_solid_quad_anomalies"] = 1
    r11_l2, _ = analyze_layer2_draws(n11, None, game=game, require_xenos_dump=False)
    l1_cats = {i["category"] for i in r11_l1["issues"] if i["severity"] == "error"}
    l2_cats = {i["category"] for i in r11_l2["issues"] if i["severity"] == "error"}
    if ("particles" in l1_cats) and ("hud_minimap" in l1_cats) and ("missing_env_cubemap" in l2_cats) and ("untextured_quad" in l2_cats):
        notes.append("NC11 [PASS] Layer 1/2 v2: particle >0.25m, minimap blips, car env cubemap, untextured quad caught")
    else:
        all_ok = False
        notes.append(f"NC11 [FAIL] Layer 1/2 v2: l1_cats={l1_cats}, l2_cats={l2_cats}")

    return all_ok, notes


# ---------------------------------------------------------------------------
# Pluggable D3D12 / Azimuth XB1 Oracle Adapter (`--oracle-format d3d12_xb1`)
# ---------------------------------------------------------------------------
XB1_SEMANTIC_ROI_IDS: dict[str, int] = {
    "sky_clouds": 1,
    "wet_road_puddles_ssr": 2,
    "car_paint_clearcoat_beading": 3,
    "windscreen_rain": 4,
    "headlight_cones_shadows": 5,
    "foliage_sss": 6,
    "water_coastal": 7,
    "bloom_highlights": 8,
}

XB1_SEMANTIC_ROIS: tuple[str, ...] = tuple(XB1_SEMANTIC_ROI_IDS.keys())

XB1_REQUIRED_PASSES: tuple[str, ...] = (
    "cubemap_prefilter",
    "csm_pssm_shadows",
    "forward_plus_cull",
    "sky_atmo_clouds",
    "ssr_prepass",
    "forward_opaque_msaa",
    "depth_stencil_resolve",
    "tonemap_msaa_resolve",
    "lut8_composite_cs",
    "bloom_dual_band",
    "velocity_motion_blur",
    "post_composite",
)

XB1_HDR_RT_MAGIC = 0x46323348  # 'H32F' clean-room raw float32 RGB/RGBA HDR RT container


def write_hdr_f32(path: Path, rgb_f32: np.ndarray) -> None:
    """Write a clean-room float32 HDR render target (`.exr` / `.f32` container) for parity tests."""
    arr = np.asarray(rgb_f32, dtype="<f4")
    if arr.ndim == 2:
        arr = arr[:, :, None]
    h, w, c = arr.shape
    path.parent.mkdir(parents=True, exist_ok=True)
    header = struct.pack("<4I", XB1_HDR_RT_MAGIC, w, h, c)
    path.write_bytes(header + arr.tobytes())


def read_hdr_rt(path: Path) -> np.ndarray:
    """Read an intermediate HDR render target (`H32F` raw float32, `.npy`, or fallback image)."""
    if path.suffix.lower() == ".npy":
        arr = np.load(path).astype(np.float32)
        return arr[:, :, None] if arr.ndim == 2 else arr
    raw = path.read_bytes()
    if len(raw) >= 16:
        magic, w, h, c = struct.unpack_from("<4I", raw, 0)
        if magic == XB1_HDR_RT_MAGIC and 1 <= c <= 4 and w > 0 and h > 0:
            arr = np.frombuffer(raw, dtype="<f4", offset=16)
            if arr.size == w * h * c:
                return arr.reshape((h, w, c)).copy()
    # Fallback: try PIL (e.g., 16-bit/8-bit PNG or TIFF)
    img = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32) / 255.0
    return img


def compute_hdr_log_l1(ref_hdr: np.ndarray, test_hdr: np.ndarray, mask: np.ndarray | None = None) -> float:
    """Compute perceptual log1p-space L1 error between two linear HDR RGB buffers."""
    a = np.log1p(np.maximum(ref_hdr[..., :3].astype(np.float64), 0.0))
    b = np.log1p(np.maximum(test_hdr[..., :3].astype(np.float64), 0.0))
    diff = np.mean(np.abs(a - b), axis=-1)
    if mask is not None:
        if not np.any(mask):
            return 0.0
        return float(np.mean(diff[mask]))
    return float(np.mean(diff))


def _compute_simple_ssim(ref_rgb: np.ndarray, test_rgb: np.ndarray, mask: np.ndarray | None = None) -> float:
    """Compute luminance SSIM on full frame or within a boolean ROI mask."""
    a = (0.2126 * ref_rgb[..., 0] + 0.7152 * ref_rgb[..., 1] + 0.0722 * ref_rgb[..., 2]).astype(np.float64)
    b = (0.2126 * test_rgb[..., 0] + 0.7152 * test_rgb[..., 1] + 0.0722 * test_rgb[..., 2]).astype(np.float64)
    if mask is not None:
        if not np.any(mask):
            return 1.0
        a = a[mask]
        b = b[mask]
    mu_a, mu_b = float(np.mean(a)), float(np.mean(b))
    var_a, var_b = float(np.var(a)), float(np.var(b))
    cov_ab = float(np.mean((a - mu_a) * (b - mu_b)))
    c1 = (0.01 * 255.0) ** 2
    c2 = (0.03 * 255.0) ** 2
    num = (2.0 * mu_a * mu_b + c1) * (2.0 * cov_ab + c2)
    den = (mu_a * mu_a + mu_b * mu_b + c1) * (var_a + var_b + c2)
    return float(np.clip(num / max(den, 1e-9), 0.0, 1.0))


def _compute_lab_delta_e_map(ref_rgb_u8: np.ndarray, test_rgb_u8: np.ndarray) -> np.ndarray:
    """Compute fast CIE76/Lab perceptual delta-E map for semantic ROI scoring."""
    ref_lab = _linear_rgb_to_lab(_srgb_to_linear(ref_rgb_u8.astype(np.float32) / 255.0))
    tst_lab = _linear_rgb_to_lab(_srgb_to_linear(test_rgb_u8.astype(np.float32) / 255.0))
    d = ref_lab - tst_lab
    return np.sqrt(d[..., 0] ** 2 + d[..., 1] ** 2 + d[..., 2] ** 2)


def build_xb1_semantic_roi_masks(
    height: int,
    width: int,
    *,
    xb1_state: dict[str, Any] | None = None,
    mask_classes: np.ndarray | None = None,
    depth_m: np.ndarray | None = None,
    hdr_rgb: np.ndarray | None = None,
    explicit_masks: dict[str, np.ndarray] | None = None,
) -> dict[str, np.ndarray]:
    """Build boolean masks for all 8 FH2 XB1 Next-Gen semantic ROIs.

    Priority: explicit_masks > mask_classes.png class IDs (1..8) > deterministic
    camera/depth/HDR spatial ROIs.
    """
    masks: dict[str, np.ndarray] = {}
    if explicit_masks:
        for k, m in explicit_masks.items():
            if m.shape == (height, width):
                masks[k] = m.astype(bool)

    if mask_classes is not None and mask_classes.shape[:2] == (height, width):
        cls_id = mask_classes[..., 0] if mask_classes.ndim == 3 else mask_classes
        for name, cid in XB1_SEMANTIC_ROI_IDS.items():
            if name not in masks:
                m = cls_id == cid
                if np.any(m):
                    masks[name] = m

    state = xb1_state or {}
    cam_mode = int(state.get("camera_mode", 0))
    is_cockpit = bool(state.get("is_cockpit_cam", cam_mode == 2))

    if "sky_clouds" not in masks:
        if depth_m is not None and depth_m.shape == (height, width) and np.any(depth_m >= 19000.0):
            masks["sky_clouds"] = depth_m >= 19000.0
        else:
            m = np.zeros((height, width), dtype=bool)
            m[: int(height * 0.42), :] = True
            masks["sky_clouds"] = m

    if "car_paint_clearcoat_beading" not in masks:
        m = np.zeros((height, width), dtype=bool)
        if is_cockpit:
            m[int(height * 0.62) : int(height * 0.85), int(width * 0.15) : int(width * 0.85)] = True
        else:
            m[int(height * 0.48) : int(height * 0.86), int(width * 0.30) : int(width * 0.70)] = True
        masks["car_paint_clearcoat_beading"] = m

    if "wet_road_puddles_ssr" not in masks:
        m = np.zeros((height, width), dtype=bool)
        m[int(height * 0.60) : int(height * 0.98), int(width * 0.08) : int(width * 0.92)] = True
        m &= ~masks["car_paint_clearcoat_beading"]
        masks["wet_road_puddles_ssr"] = m

    if "windscreen_rain" not in masks:
        m = np.zeros((height, width), dtype=bool)
        m[int(height * 0.16) : int(height * 0.56), int(width * 0.16) : int(width * 0.84)] = True
        masks["windscreen_rain"] = m

    if "headlight_cones_shadows" not in masks:
        m = np.zeros((height, width), dtype=bool)
        m[int(height * 0.54) : int(height * 0.90), int(width * 0.20) : int(width * 0.80)] = True
        masks["headlight_cones_shadows"] = m

    if "foliage_sss" not in masks:
        m = np.zeros((height, width), dtype=bool)
        m[int(height * 0.25) : int(height * 0.62), : int(width * 0.26)] = True
        m[int(height * 0.25) : int(height * 0.62), int(width * 0.74) :] = True
        masks["foliage_sss"] = m

    if "water_coastal" not in masks:
        m = np.zeros((height, width), dtype=bool)
        m[int(height * 0.38) : int(height * 0.60), int(width * 0.05) : int(width * 0.95)] = True
        masks["water_coastal"] = m

    if "bloom_highlights" not in masks:
        if hdr_rgb is not None and hdr_rgb.shape[:2] == (height, width):
            peak = np.max(hdr_rgb[..., :3], axis=-1)
            m = peak >= 0.9
            if not np.any(m):
                m = np.zeros((height, width), dtype=bool)
                m[: int(height * 0.35), int(width * 0.30) : int(width * 0.70)] = True
            masks["bloom_highlights"] = m
        else:
            m = np.zeros((height, width), dtype=bool)
            m[: int(height * 0.35), int(width * 0.30) : int(width * 0.70)] = True
            masks["bloom_highlights"] = m

    return masks


def _compute_binary_iou(mask_a: np.ndarray, mask_b: np.ndarray) -> float:
    a = np.asarray(mask_a, dtype=bool)
    b = np.asarray(mask_b, dtype=bool)
    union = int(np.sum(a | b))
    if union == 0:
        return 1.0
    inter = int(np.sum(a & b))
    return float(inter) / float(union)


def _decode_azimuth_post_cb_bins(cb_dir: Path) -> dict[str, Any]:
    """Decode live Azimuth `cbuffers/pass_*.bin` snapshots for ImageProcPostProcessConstBuffer."""
    if not cb_dir.is_dir():
        return {}
    decoded: dict[str, Any] = {}
    for p in sorted(cb_dir.glob("*.bin")):
        raw = p.read_bytes()
        if len(raw) < 112:
            continue
        f1 = struct.unpack_from("<4f", raw, 32)
        f2 = struct.unpack_from("<4f", raw, 48)
        # Match verified Spire Main (W=11.0, A=0.301), Cockpit (W=5.5, A=0.20), or Garage (W=1.50, A=0.40) Hable curves
        is_main = abs(f1[0] - 11.0) < 0.05 and abs(f1[1] - 0.301) < 0.02
        is_cockpit = abs(f1[0] - 5.5) < 0.05 and abs(f1[1] - 0.20) < 0.02
        is_garage = abs(f1[0] - 1.5) < 0.05 and abs(f1[1] - 0.40) < 0.02
        if is_main or is_cockpit or is_garage:
            bv = struct.unpack_from("<4f", raw, 0)
            bw = struct.unpack_from("<4f", raw, 16)
            keys = struct.unpack_from("<4f", raw, 80)
            exps = struct.unpack_from("<4f", raw, 96)
            decoded["ImageProcPostProcessConstBuffer"] = {
                "source_bin": p.name,
                "preset_kind": "cockpit" if is_cockpit else ("garage" if is_garage else "main"),
                "BloomValues": [round(float(x), 5) for x in bv],
                "BloomWeights": [round(float(x), 5) for x in bw],
                "FilmicParams1": [round(float(x), 5) for x in f1],
                "FilmicParams2": [round(float(x), 5) for x in f2],
                "TonemapAdaptiveLuminanceKeys": [round(float(x), 5) for x in keys],
                "TonemapAdaptiveExposure": [round(float(x), 5) for x in exps],
            }
            break
    return decoded


def _infer_hardware_pass_names(pg: dict[str, Any], bundle_dir: Path) -> list[str]:
    """Infer logical Durango pass coverage from Azimuth v2 hardware `pass_graph.json` entries."""
    inferred: list[str] = []
    passes = pg.get("passes") or []
    has_msaa_hdr = any(
        int(p.get("sample_count", 1)) >= 4
        and any(fmt in ("R11G11B10_FLOAT", "R16G16B16A16_FLOAT") for fmt in (p.get("rt_formats") or []))
        for p in passes
        if isinstance(p, dict)
    )
    has_shadow_depth = any(
        int(p.get("rt_count", 0)) == 0
        and str(p.get("dsv_format", "")) == "R32_TYPELESS"
        and int(p.get("draws", 0)) > 0
        for p in passes
        if isinstance(p, dict)
    )
    has_compute = int(pg.get("total_dispatches", 0)) > 0 or any(
        isinstance(p, dict) and p.get("type") == "compute" and int(p.get("dispatches", 0)) > 0 for p in passes
    )
    has_backbuffer = any(
        "R10G10B10A2_UNORM" in (p.get("rt_formats") or []) or "R8G8B8A8_UNORM" in (p.get("rt_formats") or [])
        for p in passes
        if isinstance(p, dict)
    )
    if has_shadow_depth:
        inferred.append("csm_pssm_shadows")
    if has_msaa_hdr:
        inferred.extend(["sky_atmo_clouds", "forward_opaque_msaa", "depth_stencil_resolve"])
    if has_compute:
        inferred.append("forward_plus_cull")
    if (bundle_dir / "rt_post_msaa_hdr.exr").is_file():
        inferred.append("tonemap_msaa_resolve")
    if (bundle_dir / "rt_lut3d_16.bin").is_file():
        inferred.append("lut8_composite_cs")
    if (bundle_dir / "rt_bloom_hdr.exr").is_file():
        inferred.append("bloom_dual_band")
    if has_backbuffer:
        inferred.append("post_composite")
    return inferred


def analyze_xb1_bundle_dir(
    xb1_bundle_dir: Path,
    native_bundle_dir: Path | None = None,
    *,
    require_artifacts: bool = True,
    max_flip_mean: float = 0.12,
    required_passes: tuple[str, ...] = XB1_REQUIRED_PASSES,
) -> dict[str, Any]:
    """Analyze a D3D12/Azimuth `xb1_frame_bundle/` paired with a native Next-Gen bundle.

    If `native_bundle_dir` is omitted, looks for `native_frame_bundle/` beside or inside
    `xb1_bundle_dir`, or compares native fields embedded in the same directory.
    """
    n_dir = native_bundle_dir
    if n_dir is None:
        if (xb1_bundle_dir / "native_frame_bundle").is_dir():
            n_dir = xb1_bundle_dir / "native_frame_bundle"
        elif (xb1_bundle_dir.parent / "native_frame_bundle").is_dir():
            n_dir = xb1_bundle_dir.parent / "native_frame_bundle"
        else:
            n_dir = xb1_bundle_dir

    l1_issues: list[dict[str, Any]] = []
    l2_issues: list[dict[str, Any]] = []
    l3_issues: list[dict[str, Any]] = []
    l4_issues: list[dict[str, Any]] = []

    # ---- Layer 1: xb1_state.json alignment & camera/weather state ----
    xb1_state_p = xb1_bundle_dir / "xb1_state.json"
    native_state_p = n_dir / "xb1_state.json" if (n_dir / "xb1_state.json").is_file() else (n_dir / "native_manifest.json")
    xb1_state = json.loads(xb1_state_p.read_text(encoding="utf-8")) if xb1_state_p.is_file() else {}
    native_state = json.loads(native_state_p.read_text(encoding="utf-8")) if native_state_p.is_file() else {}

    if require_artifacts and not xb1_state_p.is_file():
        l1_issues.append({
            "layer": 1,
            "severity": "error",
            "category": "missing_artifact",
            "message": "Missing xb1_state.json in xb1_frame_bundle (PASS N/A banned)",
        })

    x_eye = (xb1_state.get("camera") or {}).get("eye_world") or xb1_state.get("g_EyePos") or [0.0, 0.0, 0.0]
    n_eye = (native_state.get("camera") or {}).get("eye_world") or native_state.get("g_EyePos") or x_eye
    eye_delta = _vec_l2(x_eye, n_eye, 3)
    if eye_delta > 0.05:
        l1_issues.append({
            "layer": 1,
            "severity": "error",
            "category": "camera_alignment",
            "message": f"XB1 vs Native eye_world delta={eye_delta:.4f} m (> 0.05 m)",
        })

    x_vp = (xb1_state.get("camera") or {}).get("view_proj") or xb1_state.get("g_ViewProjectionMatrix") or []
    n_vp = (native_state.get("camera") or {}).get("view_proj") or native_state.get("g_ViewProjectionMatrix") or x_vp
    vp_delta = _vec_max_abs(x_vp, n_vp, 16)
    if x_vp and n_vp and vp_delta > 1e-3:
        l1_issues.append({
            "layer": 1,
            "severity": "error",
            "category": "camera_alignment",
            "message": f"XB1 vs Native view_proj max delta={vp_delta:.6f} (> 1e-3)",
        })

    # ---- Layer 2: pass_graph.json required pass order & presence ----
    x_pg_p = xb1_bundle_dir / "pass_graph.json"
    n_pg_p = n_dir / "pass_graph.json"
    x_pg = json.loads(x_pg_p.read_text(encoding="utf-8")) if x_pg_p.is_file() else {}
    n_pg = json.loads(n_pg_p.read_text(encoding="utf-8")) if n_pg_p.is_file() else x_pg

    if require_artifacts and not x_pg_p.is_file():
        l2_issues.append({
            "layer": 2,
            "severity": "error",
            "category": "missing_artifact",
            "message": "Missing pass_graph.json in xb1_frame_bundle (PASS N/A banned)",
        })

    def _pass_names(pg: dict[str, Any]) -> list[str]:
        out: list[str] = []
        for entry in pg.get("passes") or []:
            if isinstance(entry, str):
                out.append(entry)
            elif isinstance(entry, dict) and entry.get("name"):
                out.append(str(entry["name"]))
        return out

    x_passes = _pass_names(x_pg)
    n_passes = _pass_names(n_pg)
    is_hw_pass_graph = (not n_passes) and isinstance(n_pg.get("passes"), list) and len(n_pg.get("passes") or []) > 0
    if is_hw_pass_graph:
        x_passes = _infer_hardware_pass_names(x_pg, xb1_bundle_dir)
        n_passes = _infer_hardware_pass_names(n_pg, n_dir)
        hw_required = ("forward_opaque_msaa", "tonemap_msaa_resolve", "lut8_composite_cs", "bloom_dual_band", "post_composite")
        missing_passes = [p for p in hw_required if p not in n_passes]
        if int(n_pg.get("total_draws", 0)) <= 0:
            l2_issues.append({
                "layer": 2,
                "severity": "error",
                "category": "empty_hardware_pass_graph",
                "message": "Azimuth hardware pass_graph.json recorded 0 total_draws",
            })
        if int(n_pg.get("total_dispatches", 0)) <= 0:
            l2_issues.append({
                "layer": 2,
                "severity": "error",
                "category": "empty_hardware_pass_graph",
                "message": "Azimuth hardware pass_graph.json recorded 0 compute dispatches",
            })
    else:
        missing_passes = [p for p in required_passes if p not in n_passes]
    for mp in missing_passes:
        l2_issues.append({
            "layer": 2,
            "severity": "error",
            "category": "missing_pass",
            "message": f"Required Durango Forward+ pass '{mp}' missing from pass_graph.json",
            "pass": mp,
        })

    # ---- Layer 3: cbuffers/*.json and Azimuth raw cbuffers/*.bin constant parity ----
    cb_comparisons: dict[str, Any] = {}
    x_cb_dir = xb1_bundle_dir / "cbuffers"
    n_cb_dir = n_dir / "cbuffers"
    x_bin_cbs = _decode_azimuth_post_cb_bins(x_cb_dir)
    n_bin_cbs = x_bin_cbs if n_dir == xb1_bundle_dir else _decode_azimuth_post_cb_bins(n_cb_dir)
    if x_bin_cbs and n_bin_cbs:
        for cb_name, x_cb in x_bin_cbs.items():
            n_cb = n_bin_cbs.get(cb_name)
            if not n_cb:
                continue
            for key in ("FilmicParams1", "FilmicParams2", "BloomValues", "BloomWeights"):
                xv = x_cb.get(key)
                nv = n_cb.get(key)
                if isinstance(xv, list) and isinstance(nv, list):
                    diff = _vec_l2(xv, nv)
                    scale = max(1e-4, _vec_l2(xv, [0.0] * len(xv)))
                    rel = diff / scale
                    cb_comparisons[f"{cb_name}.{key}"] = {"xb1": xv, "native": nv, "l2": round(diff, 5), "rel": round(rel, 5)}
                    if rel > 0.08 and diff > 0.02:
                        l3_issues.append({
                            "layer": 3,
                            "severity": "error",
                            "category": "cbuffer_drift",
                            "message": f"CBuffer {cb_name}.{key} drift: xb1={xv} vs native={nv} (rel={rel:.3f})",
                        })

    if x_cb_dir.is_dir():
        for x_cb_file in sorted(x_cb_dir.glob("*.json")):
            if x_cb_file.name == "cb_bindings.json":
                continue
            x_cb = json.loads(x_cb_file.read_text(encoding="utf-8"))
            n_cb_file = n_cb_dir / x_cb_file.name
            if not n_cb_file.is_file():
                if require_artifacts and n_dir != xb1_bundle_dir:
                    l3_issues.append({
                        "layer": 3,
                        "severity": "error",
                        "category": "missing_cbuffer",
                        "message": f"Missing native cbuffer snapshot '{x_cb_file.name}'",
                    })
                continue
            n_cb = json.loads(n_cb_file.read_text(encoding="utf-8"))
            for key, xv in x_cb.items():
                if key not in n_cb:
                    continue
                nv = n_cb[key]
                if isinstance(xv, (int, float)) and isinstance(nv, (int, float)):
                    diff = abs(float(nv) - float(xv))
                    rel = diff / max(abs(float(xv)), 1e-4)
                    cb_comparisons[f"{x_cb_file.stem}.{key}"] = {"xb1": float(xv), "native": float(nv), "rel": round(rel, 5)}
                    if rel > 0.08 and diff > 0.02:
                        l3_issues.append({
                            "layer": 3,
                            "severity": "error",
                            "category": "cbuffer_drift",
                            "message": f"CBuffer {x_cb_file.stem}.{key} drift: xb1={xv} vs native={nv} (rel={rel:.3f})",
                        })
                elif isinstance(xv, list) and isinstance(nv, list) and xv and nv and isinstance(xv[0], (int, float)):
                    diff = _vec_l2(xv, nv)
                    scale = max(1e-4, _vec_l2(xv, [0.0] * len(xv)))
                    rel = diff / scale
                    cb_comparisons[f"{x_cb_file.stem}.{key}"] = {"l2": round(diff, 5), "rel": round(rel, 5)}
                    if rel > 0.08 and diff > 0.02:
                        l3_issues.append({
                            "layer": 3,
                            "severity": "error",
                            "category": "cbuffer_drift",
                            "message": f"CBuffer {x_cb_file.stem}.{key} vector drift: L2={diff:.4f} (rel={rel:.3f})",
                        })

    # NC-R7: Cockpit exposure leak check in chase camera
    inferred_cockpit = (x_bin_cbs.get("ImageProcPostProcessConstBuffer") or {}).get("preset_kind") == "cockpit"
    is_cockpit = bool(xb1_state.get("is_cockpit_cam", (int(xb1_state.get("camera_mode", 0)) == 2) or inferred_cockpit))
    native_cockpit_w = float(
        native_state.get("cockpit_exposure_blend", (native_state.get("nextgen_xb1_audit") or {}).get("cockpit_exposure_blend", 0.0))
    )
    if (not is_cockpit) and native_cockpit_w > 0.01:
        l3_issues.append({
            "layer": 3,
            "severity": "error",
            "category": "exposure_cockpit_leak",
            "message": (
                f"exposure_cockpit leak in non-cockpit camera: cockpit_exposure_blend={native_cockpit_w:.3f} (> 0.01)"
            ),
        })

    # ---- Layer 4: Depth (F32D), Intermediate HDR RTs, 8-LUT 3D readback, 8 Semantic ROIs & Final LDR ----
    depth_report: dict[str, Any] = {"available": False}
    x_depth_p = xb1_bundle_dir / "depth.f32"
    n_depth_p = n_dir / "depth.f32" if (n_dir / "depth.f32").is_file() else (n_dir / "native_depth.f32")
    x_depth: np.ndarray | None = None
    if not x_depth_p.is_file() or not n_depth_p.is_file():
        if require_artifacts:
            l4_issues.append({
                "layer": 4,
                "severity": "error",
                "category": "missing_artifact",
                "message": "Missing depth.f32 in xb1_frame_bundle or native bundle (PASS N/A banned)",
            })
    else:
        x_depth = read_f32d(x_depth_p)
        n_depth = read_f32d(n_depth_p)
        if x_depth.shape == n_depth.shape:
            mask = np.isfinite(x_depth) & np.isfinite(n_depth) & ((x_depth < 19000.0) | (n_depth < 19000.0))
            med_rel = float(np.median(np.abs(x_depth[mask] - n_depth[mask]) / np.maximum(1.0, np.minimum(x_depth[mask], n_depth[mask])))) if np.any(mask) else 0.0
            depth_report = {"available": True, "shape": list(x_depth.shape), "median_rel_err": round(med_rel, 5)}
            if med_rel > 0.05:
                l4_issues.append({
                    "layer": 4,
                    "severity": "error",
                    "category": "depth_alignment",
                    "message": f"XB1 vs Native median relative depth error={med_rel:.4f} (> 0.05)",
                })

    # Intermediate HDR RT checks (including NC-R3 missing rt_post_msaa_hdr & NC-R4 pre-bloom HDR clip!)
    hdr_report: dict[str, Any] = {}
    post_msaa_x: np.ndarray | None = None
    for rt_name in ("rt_sky_hdr.exr", "rt_ssr_hdr.exr", "rt_pre_msaa_hdr.exr", "rt_post_msaa_hdr.exr", "rt_bloom_hdr.exr"):
        xp = xb1_bundle_dir / rt_name
        np_p = n_dir / rt_name
        is_mandatory_rt = rt_name == "rt_post_msaa_hdr.exr"
        if not xp.is_file() or not np_p.is_file():
            if require_artifacts and is_mandatory_rt:
                l4_issues.append({
                    "layer": 4,
                    "severity": "error",
                    "category": "missing_artifact",
                    "message": f"Missing {rt_name} intermediate HDR render target (PASS N/A banned)",
                })
            continue
        xr = read_hdr_rt(xp)
        nr = read_hdr_rt(np_p)
        if rt_name == "rt_post_msaa_hdr.exr":
            post_msaa_x = xr
        log_l1 = compute_hdr_log_l1(xr, nr)
        x_peak = float(np.max(xr[..., :3]))
        n_peak = float(np.max(nr[..., :3]))
        hdr_report[rt_name] = {
            "log_l1": round(log_l1, 5),
            "xb1_peak": round(x_peak, 4),
            "native_peak": round(n_peak, 4),
        }
        if rt_name == "rt_post_msaa_hdr.exr" and x_peak > 4.5 and n_peak <= 4.05:
            l4_issues.append({
                "layer": 4,
                "severity": "error",
                "category": "hdr_clip_tonemap_msaa",
                "message": (
                    f"tonemap_msaa_resolve pre-bloom HDR clip detected in {rt_name}: "
                    f"xb1_peak={x_peak:.2f} clipped to native_peak={n_peak:.2f} (<= 4.05 < LargeCutoff)"
                ),
            })
        elif log_l1 > 0.15:
            l4_issues.append({
                "layer": 4,
                "severity": "error",
                "category": "hdr_rt_drift",
                "message": f"Intermediate HDR RT '{rt_name}' log-L1={log_l1:.4f} (> 0.15)",
            })

    # Optional 3D LUT readback check (rt_lut3d_16.bin)
    x_lut_p = xb1_bundle_dir / "rt_lut3d_16.bin"
    n_lut_p = n_dir / "rt_lut3d_16.bin"
    lut_report: dict[str, Any] = {"available": False}
    if x_lut_p.is_file() and n_lut_p.is_file():
        xa = np.frombuffer(x_lut_p.read_bytes(), dtype=np.uint8)
        na = np.frombuffer(n_lut_p.read_bytes(), dtype=np.uint8)
        if xa.size == na.size and xa.size > 0:
            max_diff = float(np.max(np.abs(xa.astype(np.float32) - na.astype(np.float32))) / 255.0)
            lut_report = {"available": True, "max_err": round(max_diff, 5)}
            if max_diff > (1.0 / 255.0 + 1e-6):
                l4_issues.append({
                    "layer": 4,
                    "severity": "error",
                    "category": "lut8_composite_drift",
                    "message": f"lut8_composite_cs 3D LUT max_err={max_diff:.5f} (> 1/255)",
                })

    # Final LDR visual + 8 XB1 Semantic ROIs
    visual_report: dict[str, Any] = {"available": False}
    roi_report: dict[str, Any] = {}
    x_ldr_p = xb1_bundle_dir / "final_ldr.png"
    n_ldr_p = n_dir / "final_ldr.png"
    if not x_ldr_p.is_file() or not n_ldr_p.is_file():
        if require_artifacts:
            l4_issues.append({
                "layer": 4,
                "severity": "error",
                "category": "missing_artifact",
                "message": "Missing final_ldr.png in xb1_frame_bundle or native bundle (PASS N/A banned)",
            })
    else:
        x_img = np.asarray(Image.open(x_ldr_p).convert("RGB"))
        n_img = np.asarray(Image.open(n_ldr_p).convert("RGB"))
        fmap, backend = compute_ldr_flip_map(x_img, n_img)
        mean_flip = float(np.mean(fmap))
        de_map = _compute_lab_delta_e_map(x_img, n_img)
        mask_cls_p = xb1_bundle_dir / "mask_classes.png"
        mask_cls = np.asarray(Image.open(mask_cls_p)) if mask_cls_p.is_file() else None
        roi_masks = build_xb1_semantic_roi_masks(
            x_img.shape[0],
            x_img.shape[1],
            xb1_state=xb1_state,
            mask_classes=mask_cls,
            depth_m=x_depth,
            hdr_rgb=post_msaa_x,
        )
        for rname, rmask in roi_masks.items():
            px = int(np.sum(rmask))
            if px <= 0:
                continue
            r_de = float(np.mean(de_map[rmask]))
            r_ssim = _compute_simple_ssim(x_img, n_img, rmask)
            r_flip = float(np.mean(fmap[rmask]))
            roi_passed = (r_de <= 7.5) and (r_ssim >= 0.72) and (r_flip <= max_flip_mean)
            roi_report[rname] = {
                "pixels": px,
                "de_mean": round(r_de, 4),
                "ssim": round(r_ssim, 4),
                "flip_mean": round(r_flip, 4),
                "passed": roi_passed,
            }
            if not roi_passed:
                subsys = (
                    "world_water_family"
                    if rname == "water_coastal"
                    else (
                        "headlight_shadow_pass"
                        if rname == "headlight_cones_shadows"
                        else (
                            "world_wetness"
                            if rname == "wet_road_puddles_ssr"
                            else rname
                        )
                    )
                )
                l4_issues.append({
                    "layer": 4,
                    "severity": "error",
                    "category": f"roi_{rname}",
                    "message": (
                        f"XB1 semantic ROI '{rname}' ({subsys}) failed: "
                        f"dE={r_de:.2f}, SSIM={r_ssim:.3f}, FLIP={r_flip:.3f}"
                    ),
                })

        visual_report = {
            "available": True,
            "backend": backend,
            "ldr_flip_mean": round(mean_flip, 5),
            "de_mean": round(float(np.mean(de_map)), 4),
            "ssim": round(_compute_simple_ssim(x_img, n_img), 4),
            "semantic_rois": roi_report,
        }
        if mean_flip > max_flip_mean:
            l4_issues.append({
                "layer": 4,
                "severity": "error",
                "category": "visual_flip",
                "message": f"XB1 vs Native LDR-FLIP mean={mean_flip:.4f} (> {max_flip_mean:.2f})",
            })

    # ---- Subsystem behavioral assertions encoded in xb1_diagnostics.json / xb1_state.json ----
    # Covers NC-R1 (2-frame puddle/cloud-shadow reprojection IoU), NC-R5 (headlight occluder drop >= 80%),
    # NC-R6 (ocean water Retail vs Next-Gen delta), and NC-R8 (shadowed IBL luma ratio within +-12%).
    diag_p = n_dir / "xb1_diagnostics.json"
    diag = json.loads(diag_p.read_text(encoding="utf-8")) if diag_p.is_file() else native_state.get("xb1_diagnostics") or {}

    if "reprojection_puddle_iou" in diag:
        iou = float(diag["reprojection_puddle_iou"])
        if iou < 0.90:
            l4_issues.append({
                "layer": 4,
                "severity": "error",
                "category": "world_anchoring_slide",
                "message": f"world_wetness / cloud_shadow 2-frame reprojection IoU={iou:.3f} (< 0.90): car-space sliding detected",
            })

    if "headlight_occluder_drop_pct" in diag:
        drop = float(diag["headlight_occluder_drop_pct"])
        if drop < 80.0:
            l4_issues.append({
                "layer": 4,
                "severity": "error",
                "category": "headlight_occluder_blindness",
                "message": f"headlight_shadow_pass occluder luminance drop={drop:.1f}% (< 80.0%): missing world casters",
            })

    if "water_coastal_vs_retail_delta" in diag:
        wdelta = float(diag["water_coastal_vs_retail_delta"])
        if wdelta <= 1e-4:
            l4_issues.append({
                "layer": 4,
                "severity": "error",
                "category": "water_coastal_bypass",
                "message": f"world_water_family coastal water delta vs Retail={wdelta:.6f} (== 0): Next-Gen ocean bypassed",
            })

    if "shadowed_ibl_luma_ratio" in diag:
        ratio = float(diag["shadowed_ibl_luma_ratio"])
        if abs(ratio - 1.0) > 0.12:
            kind = "crush" if ratio < 1.0 else "glow"
            l4_issues.append({
                "layer": 4,
                "severity": "error",
                "category": "shadowed_ibl_ratio",
                "message": f"xb1_clamp_shadowed_ibl shadowed wet-road IBL luma ratio={ratio:.3f} ({kind}, outside 1.0 +/- 0.12)",
            })

    l1_ok = not any(i["severity"] == "error" for i in l1_issues)
    l2_ok = not any(i["severity"] == "error" for i in l2_issues)
    l3_ok = not any(i["severity"] == "error" for i in l3_issues)
    l4_ok = not any(i["severity"] == "error" for i in l4_issues)

    return {
        "label": xb1_bundle_dir.name,
        "oracle_format": "d3d12_xb1",
        "bundle_dir": str(xb1_bundle_dir),
        "native_bundle_dir": str(n_dir),
        "layer1": {
            "passed": l1_ok,
            "strict_retail_clean": True,
            "camera_eye_delta_m": round(eye_delta, 6),
            "camera_vp_max_delta": round(vp_delta, 6),
            "issues": l1_issues,
        },
        "layer2": {
            "passed": l2_ok,
            "placeholder_white_draws": 0,
            "layer_fallback_draws": 0,
            "xenos_census": {"available": False},
            "xb1_pass_graph": {
                "oracle_passes": x_passes,
                "native_passes": n_passes,
                "missing_passes": missing_passes,
            },
            "issues": l2_issues,
        },
        "layer3": {
            "passed": l3_ok,
            "comparisons": cb_comparisons,
            "issues": l3_issues,
        },
        "layer4": {
            "passed": l4_ok,
            "depth": depth_report,
            "hdr_targets": hdr_report,
            "lut3d": lut_report,
            "visual": visual_report,
            "issues": l4_issues,
        },
        "passed": bool(l1_ok and l2_ok and l3_ok and l4_ok),
    }


def _write_clean_synthetic_xb1_pair(root: Path) -> tuple[Path, Path]:
    """Create a matching synthetic `xb1_frame_bundle/` + `native_frame_bundle/` pair for NC-R1..NC-R8."""
    xdir = root / "xb1_frame_bundle"
    ndir = root / "native_frame_bundle"
    for d in (xdir, ndir):
        (d / "cbuffers").mkdir(parents=True, exist_ok=True)

    state = {
        "schema_version": 1,
        "camera_mode": 0,
        "is_cockpit_cam": False,
        "camera": {
            "eye_world": [120.0, 2.2, -40.0],
            "view_proj": [1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0],
        },
        "cockpit_exposure_blend": 0.0,
        "xb1_diagnostics": {
            "reprojection_puddle_iou": 0.96,
            "headlight_occluder_drop_pct": 92.0,
            "water_coastal_vs_retail_delta": 0.14,
            "shadowed_ibl_luma_ratio": 1.01,
        },
    }
    pg = {"passes": [{"name": p, "msaa": 4 if "msaa" in p else 1} for p in XB1_REQUIRED_PASSES]}
    cb_atmo = {"ResourceSunDirection": [0.0, 0.8, 0.6, 0.0], "MieScatter": 0.21}
    cb_post = {"FilmicWhite": 11.0, "LargeCutoff": 4.0}

    h, w = 64, 64
    depth = np.full((h, w), 25.0, dtype="<f4")
    depth[:20, :] = 20000.0
    depth_bytes = struct.pack("<4I", 0x44323346, w, h, 0) + depth.tobytes()

    hdr = np.full((h, w, 3), 0.6, dtype=np.float32)
    hdr[4:12, 24:36, :] = 25.0  # bright HDR sun/chrome highlight > LargeCutoff (4.0)

    ldr = np.full((h, w, 3), 110, dtype=np.uint8)
    ldr[:20, :, :] = [95, 145, 210]  # sky
    ldr[30:54, 18:46, :] = [180, 40, 45]  # car
    mask_cls = np.zeros((h, w), dtype=np.uint8)
    mask_cls[:16, :] = XB1_SEMANTIC_ROI_IDS["sky_clouds"]
    mask_cls[16:24, :] = XB1_SEMANTIC_ROI_IDS["water_coastal"]
    mask_cls[24:40, :16] = XB1_SEMANTIC_ROI_IDS["foliage_sss"]
    mask_cls[32:52, 20:44] = XB1_SEMANTIC_ROI_IDS["car_paint_clearcoat_beading"]
    mask_cls[52:, :] = XB1_SEMANTIC_ROI_IDS["wet_road_puddles_ssr"]
    mask_cls[4:12, 24:36] = XB1_SEMANTIC_ROI_IDS["bloom_highlights"]
    mask_cls[40:52, 4:20] = XB1_SEMANTIC_ROI_IDS["headlight_cones_shadows"]
    mask_cls[24:32, 20:44] = XB1_SEMANTIC_ROI_IDS["windscreen_rain"]

    lut_bytes = bytes((i % 256) for i in range(16 * 16 * 16 * 4))

    for d in (xdir, ndir):
        (d / "xb1_state.json").write_text(json.dumps(state, indent=2), encoding="utf-8")
        (d / "pass_graph.json").write_text(json.dumps(pg, indent=2), encoding="utf-8")
        (d / "cbuffers" / "AtmosphericResourceBuffer.json").write_text(json.dumps(cb_atmo), encoding="utf-8")
        (d / "cbuffers" / "ImageProcPostProcessConstBuffer.json").write_text(json.dumps(cb_post), encoding="utf-8")
        (d / "depth.f32").write_bytes(depth_bytes)
        write_hdr_f32(d / "rt_post_msaa_hdr.exr", hdr)
        (d / "rt_lut3d_16.bin").write_bytes(lut_bytes)
        Image.fromarray(ldr, mode="RGB").save(d / "final_ldr.png")
        Image.fromarray(mask_cls, mode="L").save(d / "mask_classes.png")
    return xdir, ndir


def run_xb1_negative_controls() -> tuple[bool, list[str]]:
    """Run synthetic runtime negative controls NC-R1..NC-R8 for `--oracle-format d3d12_xb1`."""
    notes: list[str] = []
    all_ok = True

    def _all_issues(rep: dict[str, Any]) -> list[dict[str, Any]]:
        out: list[dict[str, Any]] = []
        for lk in ("layer1", "layer2", "layer3", "layer4"):
            out.extend(rep[lk]["issues"])
        return out

    with tempfile.TemporaryDirectory(prefix="xb1_ncr_") as tmp_s:
        tmp = Path(tmp_s)
        # Clean baseline must pass
        x0, n0 = _write_clean_synthetic_xb1_pair(tmp / "clean")
        rep0 = analyze_xb1_bundle_dir(x0, n0, require_artifacts=True)
        if not rep0["passed"]:
            return False, [f"XB1 clean synthetic baseline failed unexpectedly: {_all_issues(rep0)}"]

        # NC-R1: Car-space wetness/cloud-shadow slide (2-frame reprojection IoU < 0.90)
        x1, n1 = _write_clean_synthetic_xb1_pair(tmp / "ncr1")
        st1 = json.loads((n1 / "xb1_state.json").read_text(encoding="utf-8"))
        st1["xb1_diagnostics"]["reprojection_puddle_iou"] = 0.12
        (n1 / "xb1_state.json").write_text(json.dumps(st1), encoding="utf-8")
        r1 = analyze_xb1_bundle_dir(x1, n1, require_artifacts=True)
        msgs1 = " | ".join(i["message"] for i in _all_issues(r1))
        if (not r1["passed"]) and ("world_wetness" in msgs1 or "cloud_shadow" in msgs1):
            notes.append("NC-R1 [PASS] Car-space wetness/cloud_shadow slide caught (reprojection IoU < 0.90)")
        else:
            all_ok = False
            notes.append(f"NC-R1 [FAIL] Car-space slide not caught: {msgs1}")

        # NC-R2: Missing intermediate pass (`lut8_composite_cs`, `ssr_prepass`)
        x2, n2 = _write_clean_synthetic_xb1_pair(tmp / "ncr2")
        pg2 = json.loads((n2 / "pass_graph.json").read_text(encoding="utf-8"))
        pg2["passes"] = [p for p in pg2["passes"] if p["name"] not in ("lut8_composite_cs", "ssr_prepass")]
        (n2 / "pass_graph.json").write_text(json.dumps(pg2), encoding="utf-8")
        r2 = analyze_xb1_bundle_dir(x2, n2, require_artifacts=True)
        msgs2 = " | ".join(i["message"] for i in _all_issues(r2))
        if (not r2["passed"]) and ("lut8_composite_cs" in msgs2) and ("ssr_prepass" in msgs2):
            notes.append("NC-R2 [PASS] Dropped passes lut8_composite_cs & ssr_prepass caught by L2 pass_graph gate")
        else:
            all_ok = False
            notes.append(f"NC-R2 [FAIL] Missing passes not caught: {msgs2}")

        # NC-R3: Missing mandatory artifacts (`rt_post_msaa_hdr.exr` & `depth.f32`) -> hard fail
        x3, n3 = _write_clean_synthetic_xb1_pair(tmp / "ncr3")
        (n3 / "rt_post_msaa_hdr.exr").unlink()
        (n3 / "depth.f32").unlink()
        r3 = analyze_xb1_bundle_dir(x3, n3, require_artifacts=True)
        miss3 = [i for i in _all_issues(r3) if i["category"] == "missing_artifact"]
        if (not r3["passed"]) and len(miss3) >= 2:
            notes.append("NC-R3 [PASS] Missing rt_post_msaa_hdr.exr & depth.f32 hard-failed (0 PASS N/A)")
        else:
            all_ok = False
            notes.append(f"NC-R3 [FAIL] Missing artifacts not caught: {miss3}")

        # NC-R4: Pre-bloom HDR clip at 4.0 in `rt_post_msaa_hdr.exr`
        x4, n4 = _write_clean_synthetic_xb1_pair(tmp / "ncr4")
        hdr4 = np.clip(read_hdr_rt(n4 / "rt_post_msaa_hdr.exr"), 0.0, 4.0)
        write_hdr_f32(n4 / "rt_post_msaa_hdr.exr", hdr4)
        r4 = analyze_xb1_bundle_dir(x4, n4, require_artifacts=True)
        msgs4 = " | ".join(i["message"] for i in _all_issues(r4))
        if (not r4["passed"]) and ("tonemap_msaa_resolve" in msgs4):
            notes.append("NC-R4 [PASS] Pre-bloom HDR clip at 4.0 caught naming tonemap_msaa_resolve")
        else:
            all_ok = False
            notes.append(f"NC-R4 [FAIL] Pre-bloom HDR clip not caught: {msgs4}")

        # NC-R5: Zeroed headlight casters (occluder shadow drop < 80%)
        x5, n5 = _write_clean_synthetic_xb1_pair(tmp / "ncr5")
        st5 = json.loads((n5 / "xb1_state.json").read_text(encoding="utf-8"))
        st5["xb1_diagnostics"]["headlight_occluder_drop_pct"] = 5.0
        (n5 / "xb1_state.json").write_text(json.dumps(st5), encoding="utf-8")
        r5 = analyze_xb1_bundle_dir(x5, n5, require_artifacts=True)
        msgs5 = " | ".join(i["message"] for i in _all_issues(r5))
        if (not r5["passed"]) and ("headlight_shadow_pass" in msgs5):
            notes.append("NC-R5 [PASS] Zeroed headlight casters caught naming headlight_shadow_pass")
        else:
            all_ok = False
            notes.append(f"NC-R5 [FAIL] Zeroed headlight casters not caught: {msgs5}")

        # NC-R6: Ocean water bypass (`water_coastal` delta == 0 vs Retail / ROI mismatch)
        x6, n6 = _write_clean_synthetic_xb1_pair(tmp / "ncr6")
        st6 = json.loads((n6 / "xb1_state.json").read_text(encoding="utf-8"))
        st6["xb1_diagnostics"]["water_coastal_vs_retail_delta"] = 0.0
        (n6 / "xb1_state.json").write_text(json.dumps(st6), encoding="utf-8")
        r6 = analyze_xb1_bundle_dir(x6, n6, require_artifacts=True)
        msgs6 = " | ".join(i["message"] for i in _all_issues(r6))
        if (not r6["passed"]) and ("world_water_family" in msgs6):
            notes.append("NC-R6 [PASS] Coastal ocean water bypass caught naming world_water_family")
        else:
            all_ok = False
            notes.append(f"NC-R6 [FAIL] Coastal ocean water bypass not caught: {msgs6}")

        # NC-R7: Cockpit exposure leak into chase camera (`cockpit_exposure_blend = 0.35`)
        x7, n7 = _write_clean_synthetic_xb1_pair(tmp / "ncr7")
        st7 = json.loads((n7 / "xb1_state.json").read_text(encoding="utf-8"))
        st7["cockpit_exposure_blend"] = 0.35
        (n7 / "xb1_state.json").write_text(json.dumps(st7), encoding="utf-8")
        r7 = analyze_xb1_bundle_dir(x7, n7, require_artifacts=True)
        msgs7 = " | ".join(i["message"] for i in _all_issues(r7))
        if (not r7["passed"]) and ("exposure_cockpit" in msgs7):
            notes.append("NC-R7 [PASS] Chase-cam cockpit exposure leak (0.35) caught naming exposure_cockpit")
        else:
            all_ok = False
            notes.append(f"NC-R7 [FAIL] Cockpit exposure leak not caught: {msgs7}")

        # NC-R8: Shadowed IBL crush (0.22x) and glow (3.0x)
        x8a, n8a = _write_clean_synthetic_xb1_pair(tmp / "ncr8_crush")
        st8a = json.loads((n8a / "xb1_state.json").read_text(encoding="utf-8"))
        st8a["xb1_diagnostics"]["shadowed_ibl_luma_ratio"] = 0.22
        (n8a / "xb1_state.json").write_text(json.dumps(st8a), encoding="utf-8")
        r8a = analyze_xb1_bundle_dir(x8a, n8a, require_artifacts=True)

        x8b, n8b = _write_clean_synthetic_xb1_pair(tmp / "ncr8_glow")
        st8b = json.loads((n8b / "xb1_state.json").read_text(encoding="utf-8"))
        st8b["xb1_diagnostics"]["shadowed_ibl_luma_ratio"] = 3.0
        (n8b / "xb1_state.json").write_text(json.dumps(st8b), encoding="utf-8")
        r8b = analyze_xb1_bundle_dir(x8b, n8b, require_artifacts=True)
        msgs8 = " | ".join(i["message"] for i in _all_issues(r8a) + _all_issues(r8b))
        if (not r8a["passed"]) and (not r8b["passed"]) and ("xb1_clamp_shadowed_ibl" in msgs8):
            notes.append("NC-R8 [PASS] Shadowed IBL crush (0.22x) & glow (3.0x) caught naming xb1_clamp_shadowed_ibl")
        else:
            all_ok = False
            notes.append(f"NC-R8 [FAIL] Shadowed IBL crush/glow not caught: {msgs8}")

    return all_ok, notes


# ---------------------------------------------------------------------------
# Bundle Discovery & CLI
# ---------------------------------------------------------------------------
def discover_bundles(root: Path, *, oracle_format: str = "xenos_fh1frame") -> list[Path]:
    if not root.exists():
        return []
    markers = (
        ("xb1_state.json", "pass_graph.json")
        if oracle_format == "d3d12_xb1"
        else ("bundle_meta.json", "native_manifest.json", "guest_state.json")
    )
    if any((root / m).is_file() for m in markers):
        return [root]
    if not root.is_dir():
        return []
    found: dict[str, Path] = {}
    for marker in markers:
        for candidate in root.rglob(marker):
            parent = candidate.parent
            if oracle_format == "d3d12_xb1" and parent.name == "native_frame_bundle":
                continue
            key = str(parent.resolve()).casefold()
            if key not in found:
                found[key] = parent
    return sorted(found.values(), key=lambda p: str(p).casefold())


def analyze_bundle_dir(
    bundle_dir: Path,
    compare_dir: Path | None,
    out_dir: Path | None,
    fx_multi: dict[bytes, list[tuple[Path, dict[str, Any]]]] | None,
    enforce_strict_retail: bool,
    *,
    game: str = "fh1",
    require_artifacts: bool = True,
    max_flip_mean: float = 0.12,
) -> dict[str, Any]:
    meta_path = bundle_dir / "bundle_meta.json"
    guest_path = bundle_dir / "guest_state.json"
    native_path = bundle_dir / "native_manifest.json"
    xenos_path = bundle_dir / "xenos.fh1frame"

    meta = json.loads(meta_path.read_text(encoding="utf-8")) if meta_path.exists() else {}
    guest_present = guest_path.exists()
    native_present = native_path.exists()
    guest = json.loads(guest_path.read_text(encoding="utf-8")) if guest_present else {}
    native = json.loads(native_path.read_text(encoding="utf-8")) if native_present else {}
    label = str(meta.get("bundle_label") or bundle_dir.name)

    cmp_png: Path | None = None
    if compare_dir:
        for ext in (".png", ".ppm"):
            cand = compare_dir / f"{label}{ext}"
            if cand.exists():
                cmp_png = cand
                break

    heatmap_out = (out_dir / f"{label}_flip_heatmap.png") if out_dir else None

    l1 = analyze_layer1_scene(guest, native, enforce_strict_retail=enforce_strict_retail)
    if require_artifacts and not guest_present:
        l1["issues"].append({
            "layer": 1,
            "severity": "error",
            "category": "missing_artifact",
            "message": "Missing guest_state.json: PASS (N/A) is banned under Zero-False-Pass v2",
        })
        l1["passed"] = False
    if require_artifacts and not native_present:
        l1["issues"].append({
            "layer": 1,
            "severity": "error",
            "category": "missing_artifact",
            "message": "Missing native_manifest.json: PASS (N/A) is banned under Zero-False-Pass v2",
        })
        l1["passed"] = False

    l2, xenos_regs = analyze_layer2_draws(
        native,
        xenos_path if xenos_path.exists() else None,
        fx_multi=fx_multi,
        game=game,
        require_xenos_dump=require_artifacts,
    )
    l3 = analyze_layer3_constants(guest, native, xenos_regs=xenos_regs, game=game)
    l4 = analyze_layer4_depth_and_visual(
        bundle_dir,
        compare_png=cmp_png,
        heatmap_out=heatmap_out,
        require_depth=require_artifacts,
        require_visual=require_artifacts,
        max_flip_mean=max_flip_mean,
    )

    return {
        "label": label,
        "bundle_dir": str(bundle_dir),
        "meta": meta,
        "layer1": l1,
        "layer2": l2,
        "layer3": l3,
        "layer4": l4,
        "passed": bool(l1["passed"] and l2["passed"] and l3["passed"] and l4["passed"]),
    }


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--game", default="fh1", help="Target game in parity/games.toml (fh1, fh2, fm3, fm4)")
    ap.add_argument(
        "--oracle-format",
        choices=("xenos_fh1frame", "d3d12_xb1"),
        default="xenos_fh1frame",
        help="Oracle capture bundle format (default: xenos_fh1frame; use d3d12_xb1 for Azimuth FH2 XB1 bundles)",
    )
    ap.add_argument("--native-bundle-dir", type=Path, default=None, help="Optional native Next-Gen bundle dir paired with --bundle-dir (d3d12_xb1)")
    ap.add_argument("--games-toml", type=Path, default=fxobj_inspect.GAMES_TOML, help="Path to parity/games.toml")
    ap.add_argument("--shader-dir", type=Path, action="append", default=None, help="Extra shader search directory")
    ap.add_argument("--bundle-dir", type=Path, default=None, help="Single bundle dir or parent of multiple bundles")
    ap.add_argument("--compare-dir", type=Path, default=None, help="Optional dir with 2xW compare=3 PNGs (<label>.png)")
    ap.add_argument("--trace", type=Path, default=None, help="Optional Layer 5 temporal_trace.jsonl")
    ap.add_argument("--out-dir", type=Path, default=None, help="Output directory for parity_ledger.json & .md")
    ap.add_argument("--negative-control", action="store_true", help="Run mandatory 5-layer negative control suite (NC1-NC11 or NC-R1..NC-R8 for d3d12_xb1)")
    ap.add_argument("--allow-non-strict", action="store_true", help="Do not fail Layer 1 on non-strict-retail flags")
    ap.add_argument("--allow-partial-artifacts", action="store_true", help="Allow missing xenos.fh1frame/depth/PNGs (debug only; disabled in v2 gates)")
    ap.add_argument("--max-flip-mean", type=float, default=0.12, help="Hard LDR-FLIP mean error ceiling (default: 0.12)")
    ap.add_argument("--no-fxobj", action="store_true", help="Skip indexing retail .fxobj directory")
    args = ap.parse_args(argv)

    cfg = fxobj_inspect.get_game_config(args.game, args.games_toml)
    search_dirs = fxobj_inspect.resolve_shader_search_dirs(args.game, args.games_toml, extra_dirs=args.shader_dir)

    nc_report: dict[str, Any] | None = None
    if args.negative_control:
        if args.oracle_format == "d3d12_xb1":
            nc_ok, nc_notes = run_xb1_negative_controls()
        else:
            nc_ok, nc_notes = run_negative_controls(game=args.game)
        nc_report = {"passed": nc_ok, "notes": nc_notes}
        for line in nc_notes:
            print(line)
        if not nc_ok:
            print("ERROR: Mandatory negative control suite FAILED", file=sys.stderr)
            return 2

    bundle_dirs = discover_bundles(args.bundle_dir, oracle_format=args.oracle_format) if args.bundle_dir else []
    if args.bundle_dir is not None and len(bundle_dirs) == 0:
        print(
            f"ERROR: --bundle-dir '{args.bundle_dir}' matched 0 parity bundles "
            f"(oracle_format={args.oracle_format}).",
            file=sys.stderr,
        )
        return 1

    fx_multi = None
    if args.oracle_format == "xenos_fh1frame" and bundle_dirs and not args.no_fxobj:
        if any((b / "xenos.fh1frame").exists() for b in bundle_dirs):
            verify_draws = _load_re_module("verify_fh1_frame_draws", "verify-fh1-frame-draws.py")
            fx_multi = verify_draws.build_multi_fxobj_index(
                game=args.game, search_dirs=search_dirs, games_toml=args.games_toml
            )

    if args.oracle_format == "d3d12_xb1":
        bundle_reports = [
            analyze_xb1_bundle_dir(
                b,
                native_bundle_dir=args.native_bundle_dir,
                require_artifacts=not args.allow_partial_artifacts,
                max_flip_mean=args.max_flip_mean,
            )
            for b in bundle_dirs
        ]
    else:
        bundle_reports = [
            analyze_bundle_dir(
                b,
                compare_dir=args.compare_dir,
                out_dir=args.out_dir,
                fx_multi=fx_multi,
                enforce_strict_retail=not args.allow_non_strict,
                game=args.game,
                require_artifacts=not args.allow_partial_artifacts,
                max_flip_mean=args.max_flip_mean,
            )
            for b in bundle_dirs
        ]

    trace_rows: list[dict[str, Any]] = []
    if args.trace and args.trace.exists():
        for line in args.trace.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if line:
                trace_rows.append(json.loads(line))
    l5 = analyze_layer5_temporal(trace_rows)

    defects: list[dict[str, Any]] = []
    for b in bundle_reports:
        for lk in ("layer1", "layer2", "layer3", "layer4"):
            for iss in b[lk]["issues"]:
                d = dict(iss)
                d["bundle"] = b["label"]
                defects.append(d)
    for iss in l5.get("issues", []):
        d = dict(iss)
        d["bundle"] = "temporal_trace"
        defects.append(d)

    sev_rank = {"error": 0, "warn": 1, "info": 2}
    defects.sort(key=lambda d: (sev_rank.get(d["severity"], 9), d["layer"], d.get("bundle", "")))

    err_count = sum(1 for d in defects if d["severity"] == "error")
    warn_count = sum(1 for d in defects if d["severity"] == "warn")
    overall_passed = (err_count == 0) and (nc_report is None or nc_report["passed"])

    ledger = {
        "schema_version": 1,
        "game": args.game,
        "game_name": cfg.get("name", args.game),
        "overall_passed": overall_passed,
        "error_count": err_count,
        "warning_count": warn_count,
        "coverage_matrix": build_coverage_matrix(bundle_reports, l5),
        "bundles": bundle_reports,
        "layer5": l5,
        "defects": defects,
        "negative_controls": nc_report,
    }

    md = render_markdown_ledger(ledger)
    if args.out_dir:
        args.out_dir.mkdir(parents=True, exist_ok=True)
        (args.out_dir / "parity_ledger.json").write_text(json.dumps(ledger, indent=2), encoding="utf-8")
        (args.out_dir / "parity_coverage_matrix.md").write_text(md, encoding="utf-8")
        print(f"Wrote {args.out_dir / 'parity_ledger.json'} and {args.out_dir / 'parity_coverage_matrix.md'}")
    else:
        print(md)

    return 0 if overall_passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
