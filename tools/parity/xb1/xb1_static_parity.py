#!/usr/bin/env python3
"""Clean-room FH2 Xbox One Static Parity Gate Runner (ST-1, ST-2, ST-3).

Implements Section 3 of the FH2 XB1 Parity & Porting Master Plan:
  - ST-1: Reachability & anti-theater auditor for Next-Gen C++ math/pass units
          and packed-but-unread Next-Gen UBO slots (`ShowroomFrame::nextgen_*`).
  - ST-2: GLSL UBO semantic binding auditor matching `frame.nextgen_*` reads
          at `xb1_*` callsites against `showroom_frame_ubo.h` component tags.
  - ST-3: `.fxb` curve bank numerical parity checker (`WeatherManager.fxb` 45
          params + `TimeOfDay.fxb` 227 params) with `rel_err <= 1e-3` /
          `abs_err <= 1e-4` thresholds.

Reads retail files strictly read-only from `--xb1-mount` and writes clean-room
JSON reports strictly to scratch `--out-dir` (e.g. `.local/parity-work/xb1-static/`).
"""
from __future__ import annotations

import argparse
import json
import re
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path
from typing import Any

THIS_DIR = Path(__file__).resolve().parent
REPO_ROOT = THIS_DIR.parents[2]
if str(THIS_DIR) not in sys.path:
    sys.path.insert(0, str(THIS_DIR))

import dxbc_inspect  # noqa: E402
import fxb_parser  # noqa: E402
import swatchbin_lut  # noqa: E402

SHADER_SUFFIXES = {".glsl", ".frag", ".vert", ".comp"}
CPP_SUFFIXES = {".cpp", ".cc", ".cxx", ".h", ".hpp", ".inl"}

# Default UBO semantic tags (also parsed dynamically from showroom_frame_ubo.h comments)
DEFAULT_UBO_SEMANTICS: dict[str, dict[str, str]] = {
    "nextgen_flags": {"x": "feature_mask", "y": "pbr_ibl_tier", "z": "foliage_tier", "w": "water_tier"},
    "nextgen_weather": {"x": "dampness", "y": "wetness", "z": "puddles", "w": "rain_intensity"},
    "nextgen_weather2": {"x": "raindrop_thresh", "y": "car_beading", "z": "cloud_sh_int", "w": "wind_int"},
    "nextgen_ibl_params": {"x": "max_cube_in_shadow", "y": "veg_sss", "z": "rt_refl", "w": "dry_wet_blend"},
}

# Allowed UBO semantic tags per GLSL formal parameter name role
PARAM_ALLOWED_SEMANTICS: dict[str, set[str]] = {
    "max_in_shadow": {"max_cube_in_shadow", "max_cubemap_in_shadow"},
    "s_trans": {"veg_sss", "vegetation_translucency", "foliage_sss"},
    "k_grad": {"spec_aa_k_grad", "k_grad", "specular_aa"},
    "cloud_intensity": {"cloud_sh_int", "cloud_shadow_intensity"},
    "raindrop_thresh": {"raindrop_thresh", "raindrop_threshold"},
    "rt_refl": {"rt_refl", "rt_reflection", "realtime_reflection"},
    "dry_wet_blend": {"dry_wet_blend"},
    "car_beading": {"car_beading", "beading"},
    "wind_intensity": {"wind_int", "wind_intensity"},
    "dampness": {"dampness"},
    "wetness": {"wetness"},
    "puddles": {"puddles"},
    "rain_intensity": {"rain_intensity"},
}

INDEX_TO_COMP = {0: "x", 1: "y", 2: "z", 3: "w"}


def resolve_xb1_mount(mount_arg: Path) -> Path:
    """Resolve extracted Spire 1.0.0.6 Mount directory from Mount or parent path."""
    if (mount_arg / "forza_durango_release_final.exe").is_file() or (mount_arg / "media").is_dir():
        return mount_arg
    direct = mount_arg / "Mount"
    if (direct / "forza_durango_release_final.exe").is_file() or (direct / "media").is_dir():
        return direct
    for child in sorted(mount_arg.glob("Spire_*")):
        cand = child / "Mount"
        if (cand / "forza_durango_release_final.exe").is_file() or (cand / "media").is_dir():
            return cand
    return mount_arg


_C_COMMENT_RE = re.compile(
    r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*[\s\S]*?\*/',
    re.MULTILINE,
)


def strip_c_comments(text: str) -> str:
    """Strip C/C++/GLSL `/* ... */` and `// ...` comments while preserving line count."""
    def _repl(m: re.Match[str]) -> str:
        s = m.group(0)
        if s.startswith('"'):
            return s
        return "\n" * s.count("\n")

    return _C_COMMENT_RE.sub(_repl, text)


def _iter_source_files(root: Path, suffixes: set[str]) -> list[Path]:
    if not root.exists():
        return []
    files: list[Path] = []
    for p in root.rglob("*"):
        if not p.is_file():
            continue
        if "prebuilt" in p.parts or ".local" in p.parts or "build" in p.parts:
            continue
        if p.suffix.lower() in suffixes:
            files.append(p)
    files.sort()
    return files


# ---------------------------------------------------------------------------
# ST-1: Reachability & Anti-Theater + Dead Next-Gen UBO Slot Auditor
# ---------------------------------------------------------------------------
_FUNC_DEF_RE = re.compile(
    r"^[ \t]*(?:(?:inline|constexpr|static|virtual|explicit|const)\s+)*"
    r"[A-Za-z_][\w:<>]*(?:[ \t]*[*&]+)?[ \t]+"
    r"([A-Za-z_][A-Za-z0-9_:]*)[ \t]*\([^;{}]*\)[ \t]*(?:const[ \t]*)?(?:noexcept[ \t]*)?\{",
    re.MULTILINE,
)

_CPP_KEYWORDS = {
    "if", "for", "while", "switch", "catch", "else", "return", "sizeof", "alignof",
    "decltype", "namespace", "struct", "class", "enum", "union", "case", "do",
}


_ST1_TEST_HOOK_RE = re.compile(r"//\s*ST1-TEST-HOOK\s*:")


def _is_disallowed_st1_mirror(fn: dict[str, Any]) -> bool:
    """Return True for shader/math mirror functions that may NEVER be exempted by `ST1-TEST-HOOK`."""
    short = str(fn.get("name", ""))
    rel = str(fn.get("rel_file", ""))
    if short.startswith(("eval_", "compute_")):
        return True
    if "_math." in rel:
        return True
    return False


def extract_public_cpp_functions(cpp_path: Path) -> list[dict[str, Any]]:
    """Extract non-anonymous-namespace function definitions & their bodies from a C++ file."""
    raw = cpp_path.read_text(encoding="utf-8", errors="replace")
    raw_lines = raw.splitlines()
    clean = strip_c_comments(raw)

    # Track anonymous namespace spans so internal helpers are ignored
    anon_ranges: list[tuple[int, int]] = []
    for m in re.finditer(r"\bnamespace\s*\{", clean):
        depth = 1
        idx = m.end()
        while idx < len(clean) and depth > 0:
            if clean[idx] == "{":
                depth += 1
            elif clean[idx] == "}":
                depth -= 1
            idx += 1
        anon_ranges.append((m.start(), idx))

    def _in_anon(pos: int) -> bool:
        return any(a <= pos < b for a, b in anon_ranges)

    def _has_st1_test_hook_tag(line_no: int) -> bool:
        # Check same line and immediately preceding comment lines (up to 3 lines above)
        for ln in (line_no - 1, line_no - 2, line_no - 3):
            if ln < 0 or ln >= len(raw_lines):
                continue
            txt = raw_lines[ln].strip()
            if _ST1_TEST_HOOK_RE.search(txt):
                return True
            if ln < line_no - 1 and txt and not txt.startswith("//"):
                break
        return False

    funcs: list[dict[str, Any]] = []
    for m in _FUNC_DEF_RE.finditer(clean):
        if _in_anon(m.start()):
            continue
        full_name = m.group(1)
        short_name = full_name.split("::")[-1]
        if short_name in _CPP_KEYWORDS or short_name.startswith("~"):
            continue
        # Only top-level or namespace-level functions (brace depth outside function bodies <= 2)
        prefix = clean[: m.start()]
        # Skip method definitions inside class/struct bodies or nested lambdas by checking balanced brace depth
        depth = prefix.count("{") - prefix.count("}")
        # Allow namespace carview::modern { (depth 1 or 2)
        if depth > 2:
            continue
        # Extract body
        body_start = m.end()
        bdepth = 1
        idx = body_start
        while idx < len(clean) and bdepth > 0:
            if clean[idx] == "{":
                bdepth += 1
            elif clean[idx] == "}":
                bdepth -= 1
            idx += 1
        body = clean[body_start : idx - 1]
        line_no = clean[: m.start()].count("\n") + 1
        funcs.append({
            "name": short_name,
            "qualified_name": full_name,
            "file": cpp_path.as_posix(),
            "line": line_no,
            "body": body,
            "has_test_hook_tag": _has_st1_test_hook_tag(line_no),
        })
    return funcs


def parse_ubo_nextgen_semantics(ubo_header: Path) -> dict[str, dict[str, str]]:
    """Parse `float nextgen_*[4]` fields and `// x ..., y ..., z ..., w ...` semantic comments."""
    if not ubo_header.is_file():
        return {k: dict(v) for k, v in DEFAULT_UBO_SEMANTICS.items()}
    text = ubo_header.read_text(encoding="utf-8", errors="replace")
    result: dict[str, dict[str, str]] = {}
    # Match `float nextgen_<name>[4] = ...; // x ..., y ..., z ..., w ...` (spanning up to 2 lines)
    pat = re.compile(
        r"float\s+(nextgen_[A-Za-z0-9_]+)\s*\[\s*4\s*\][^;]*;\s*(?://([^\n]*))?",
        re.MULTILINE,
    )
    for m in pat.finditer(text):
        vec_name = m.group(1)
        comment = (m.group(2) or "").strip()
        comp_map = dict(DEFAULT_UBO_SEMANTICS.get(vec_name, {"x": "x", "y": "y", "z": "z", "w": "w"}))
        if comment:
            for part in comment.split(","):
                toks = part.strip().split()
                if len(toks) >= 2 and toks[0] in ("x", "y", "z", "w"):
                    comp_map[toks[0]] = toks[1].strip(".,;:")
        result[vec_name] = comp_map
    return result or {k: dict(v) for k, v in DEFAULT_UBO_SEMANTICS.items()}


def audit_st1_reachability_and_ubo(
    repo_root: Path = REPO_ROOT,
    *,
    audited_rel_files: list[str] | None = None,
) -> dict[str, Any]:
    """ST-1: Detect dead Next-Gen C++ mirror functions and packed-but-unread Next-Gen UBO slots."""
    render_dir = repo_root / "apps" / "carview" / "render"
    if audited_rel_files is None:
        patterns = ("nextgen_*.cpp", "weather_*.cpp", "headlight_shadow_*.cpp", "tonemap_msaa_*.cpp", "xb1_*.cpp")
        target_files: list[Path] = []
        seen: set[Path] = set()
        for pat in patterns:
            for p in sorted(render_dir.glob(pat)):
                if p not in seen:
                    seen.add(p)
                    target_files.append(p)
    else:
        target_files = [repo_root / rel for rel in audited_rel_files if (repo_root / rel).is_file()]

    # 1. Extract all public functions defined in audited Next-Gen C++ files
    audited_funcs: list[dict[str, Any]] = []
    audited_paths = {p.resolve() for p in target_files}
    for fpath in target_files:
        for fn in extract_public_cpp_functions(fpath):
            fn["rel_file"] = fpath.relative_to(repo_root).as_posix()
            audited_funcs.append(fn)

    # 2. Collect all live runtime C++ texts (apps/ + libs/, excluding tests/ and excluding audited files)
    runtime_texts: list[tuple[str, str]] = []
    for sub in ("apps", "libs"):
        for p in _iter_source_files(repo_root / sub, CPP_SUFFIXES):
            if p.resolve() in audited_paths:
                continue
            # Exclude headers of the audited files themselves (declarations are not callers!)
            if p.suffix.lower() in (".h", ".hpp") and (p.with_suffix(".cpp").resolve() in audited_paths):
                continue
            clean = strip_c_comments(p.read_text(encoding="utf-8", errors="replace"))
            runtime_texts.append((p.relative_to(repo_root).as_posix(), clean))

    test_texts: list[tuple[str, str]] = []
    for p in _iter_source_files(repo_root / "tests", CPP_SUFFIXES):
        clean = strip_c_comments(p.read_text(encoding="utf-8", errors="replace"))
        test_texts.append((p.relative_to(repo_root).as_posix(), clean))

    # 3. Direct runtime callers (from non-audited runtime files)
    func_by_name: dict[str, dict[str, Any]] = {}
    for fn in audited_funcs:
        # Use unique key if overloaded
        key = f"{fn['rel_file']}::{fn['qualified_name']}"
        fn["key"] = key
        func_by_name[key] = fn

    directly_live: set[str] = set()
    for fn in audited_funcs:
        fname = fn["name"]
        call_re = re.compile(rf"\b{re.escape(fname)}\s*\(")
        callers = [rel for rel, txt in runtime_texts if fname in txt and call_re.search(txt)]
        fn["runtime_callers"] = callers
        fn["test_callers"] = [rel for rel, txt in test_texts if fname in txt and call_re.search(txt)]
        if callers:
            directly_live.add(fn["key"])

    # 4. Transitive reachability within audited files (starting from directly_live roots)
    reachable: set[str] = set(directly_live)
    changed = True
    while changed:
        changed = False
        for key in list(reachable):
            body = func_by_name[key]["body"]
            for other in audited_funcs:
                if other["key"] in reachable:
                    continue
                if re.search(rf"\b{re.escape(other['name'])}\s*\(", body):
                    reachable.add(other["key"])
                    changed = True

    dead_functions: list[dict[str, Any]] = []
    annotated_test_hooks: list[dict[str, Any]] = []
    live_functions: list[str] = []
    for fn in audited_funcs:
        if fn["key"] in reachable:
            live_functions.append(f"{fn['rel_file']}:{fn['line']}:{fn['name']}")
        elif fn.get("has_test_hook_tag") and not _is_disallowed_st1_mirror(fn):
            annotated_test_hooks.append({
                "file": fn["rel_file"],
                "line": fn["line"],
                "symbol": fn["qualified_name"],
                "short_name": fn["name"],
                "test_callers": fn["test_callers"],
            })
        else:
            rejected_tag = bool(fn.get("has_test_hook_tag") and _is_disallowed_st1_mirror(fn))
            entry: dict[str, Any] = {
                "file": fn["rel_file"],
                "line": fn["line"],
                "symbol": fn["qualified_name"],
                "short_name": fn["name"],
                "tested_only_theater": len(fn["test_callers"]) > 0,
                "test_callers": fn["test_callers"],
            }
            if rejected_tag:
                entry["rejected_test_hook_tag"] = True
                entry["reason"] = "eval_*/math mirror functions cannot be exempted via ST1-TEST-HOOK"
            dead_functions.append(entry)

    # 5. Next-Gen UBO slot usage audit (packed in C++ vs read in GLSL)
    ubo_header = repo_root / "apps" / "carview" / "render" / "showroom_frame_ubo.h"
    ubo_semantics = parse_ubo_nextgen_semantics(ubo_header)

    # Scan C++ writes to `nextgen_*[0..3]`
    cpp_packed: dict[str, set[str]] = {v: set() for v in ubo_semantics}
    write_re = re.compile(r"\b(nextgen_[A-Za-z0-9_]+)\s*\[\s*([0-3])\s*\]\s*=")
    for p in _iter_source_files(repo_root / "apps", {".cpp", ".h", ".hpp"}):
        clean = strip_c_comments(p.read_text(encoding="utf-8", errors="replace"))
        for m in write_re.finditer(clean):
            vec, idx_s = m.group(1), m.group(2)
            if vec in cpp_packed:
                cpp_packed[vec].add(INDEX_TO_COMP[int(idx_s)])

    # Scan GLSL reads of `frame.nextgen_*.[xyzw]` (also handle swizzles like `.xy`, `.rgb`, etc.)
    glsl_read: dict[str, set[str]] = {v: set() for v in ubo_semantics}
    read_re = re.compile(r"\bframe\s*\.\s*(nextgen_[A-Za-z0-9_]+)\s*\.\s*([xyzwrgba]{1,4})\b")
    rgba_to_xyzw = {"r": "x", "g": "y", "b": "z", "a": "w", "x": "x", "y": "y", "z": "z", "w": "w"}
    for p in _iter_source_files(repo_root / "apps" / "carview" / "shaders", SHADER_SUFFIXES):
        clean = strip_c_comments(p.read_text(encoding="utf-8", errors="replace"))
        for m in read_re.finditer(clean):
            vec, swiz = m.group(1), m.group(2)
            if vec in glsl_read:
                for ch in swiz:
                    glsl_read[vec].add(rgba_to_xyzw[ch])

    unread_ubo_slots: list[dict[str, Any]] = []
    for vec, comps in sorted(ubo_semantics.items()):
        for comp in ("x", "y", "z", "w"):
            if comp in cpp_packed.get(vec, set()) and comp not in glsl_read.get(vec, set()):
                unread_ubo_slots.append({
                    "slot": f"{vec}.{comp}",
                    "vector": vec,
                    "component": comp,
                    "semantic": comps.get(comp, ""),
                    "reason": f"Packed in C++ but never read in any GLSL shader under apps/carview/shaders/",
                })

    passed = (len(dead_functions) == 0) and (len(unread_ubo_slots) == 0)
    return {
        "check": "ST-1",
        "passed": passed,
        "audited_cpp_files": [p.relative_to(repo_root).as_posix() for p in target_files],
        "live_function_count": len(live_functions),
        "annotated_test_hook_count": len(annotated_test_hooks),
        "annotated_test_hooks": annotated_test_hooks,
        "dead_function_count": len(dead_functions),
        "dead_functions": dead_functions,
        "unread_ubo_slot_count": len(unread_ubo_slots),
        "unread_ubo_slots": unread_ubo_slots,
    }


# ---------------------------------------------------------------------------
# ST-2: GLSL UBO Semantic Binding Auditor
# ---------------------------------------------------------------------------
_GLSL_XB1_DEF_RE = re.compile(
    r"^[ \t]*(?:(?:highp|mediump|lowp)\s+)*[\w]+\s+(xb1_[A-Za-z0-9_]+)\s*\(([^)]*)\)\s*\{",
    re.MULTILINE,
)


def _split_balanced_args(arg_str: str) -> list[str]:
    args: list[str] = []
    cur: list[str] = []
    depth = 0
    for ch in arg_str:
        if ch == "," and depth == 0:
            args.append("".join(cur).strip())
            cur = []
            continue
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        cur.append(ch)
    tail = "".join(cur).strip()
    if tail:
        args.append(tail)
    return args


def _parse_glsl_xb1_signatures(shaders_dir: Path) -> dict[str, list[str]]:
    sigs: dict[str, list[str]] = {}
    for p in _iter_source_files(shaders_dir, SHADER_SUFFIXES):
        clean = strip_c_comments(p.read_text(encoding="utf-8", errors="replace"))
        for m in _GLSL_XB1_DEF_RE.finditer(clean):
            fname = m.group(1)
            params_raw = m.group(2).strip()
            params: list[str] = []
            if params_raw and params_raw != "void":
                for pdecl in params_raw.split(","):
                    toks = pdecl.strip().split()
                    if toks:
                        params.append(toks[-1].strip("[]"))
            sigs[fname] = params
    return sigs


def _find_call_arguments(clean_text: str, call_paren_idx: int) -> tuple[str, int] | None:
    if call_paren_idx >= len(clean_text) or clean_text[call_paren_idx] != "(":
        return None
    depth = 1
    idx = call_paren_idx + 1
    while idx < len(clean_text) and depth > 0:
        ch = clean_text[idx]
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        idx += 1
    if depth != 0:
        return None
    return clean_text[call_paren_idx + 1 : idx - 1], idx


def audit_st2_ubo_semantic_bindings(
    repo_root: Path = REPO_ROOT,
    *,
    shaders_dir: Path | None = None,
    ubo_header: Path | None = None,
) -> dict[str, Any]:
    """ST-2: Verify every GLSL `xb1_*` callsite passing `frame.nextgen_*.*` matches semantic roles."""
    sdir = shaders_dir or (repo_root / "apps" / "carview" / "shaders")
    uhdr = ubo_header or (repo_root / "apps" / "carview" / "render" / "showroom_frame_ubo.h")
    ubo_semantics = parse_ubo_nextgen_semantics(uhdr)
    sigs = _parse_glsl_xb1_signatures(sdir)

    call_re = re.compile(r"\b(xb1_[A-Za-z0-9_]+)\s*\(")
    ubo_ref_re = re.compile(r"\bframe\s*\.\s*(nextgen_[A-Za-z0-9_]+)\s*\.\s*([xyzw])\b")

    checked_bindings = 0
    mismatches: list[dict[str, Any]] = []

    for p in _iter_source_files(sdir, SHADER_SUFFIXES):
        raw = p.read_text(encoding="utf-8", errors="replace")
        clean = strip_c_comments(raw)
        rel = p.relative_to(repo_root).as_posix() if p.is_relative_to(repo_root) else p.as_posix()

        for m in call_re.finditer(clean):
            fname = m.group(1)
            if fname not in sigs:
                continue
            # Skip function definitions (preceded by a type token and followed by `{`)
            paren_idx = m.end() - 1
            parsed = _find_call_arguments(clean, paren_idx)
            if parsed is None:
                continue
            arg_str, after_paren = parsed
            rest = clean[after_paren:].lstrip()
            if rest.startswith("{"):
                continue

            formal_params = sigs[fname]
            actual_args = _split_balanced_args(arg_str)
            line_no = clean[: m.start()].count("\n") + 1

            for idx, arg_expr in enumerate(actual_args):
                if idx >= len(formal_params):
                    break
                param_name = formal_params[idx]
                allowed = PARAM_ALLOWED_SEMANTICS.get(param_name)
                if not allowed:
                    continue
                for um in ubo_ref_re.finditer(arg_expr):
                    vec, comp = um.group(1), um.group(2)
                    sem = ubo_semantics.get(vec, {}).get(comp, "unknown")
                    checked_bindings += 1
                    if sem not in allowed:
                        mismatches.append({
                            "file": rel,
                            "line": line_no,
                            "callee": fname,
                            "param_index": idx,
                            "param_name": param_name,
                            "ubo_slot": f"{vec}.{comp}",
                            "ubo_semantic": sem,
                            "expected_semantics": sorted(allowed),
                            "expression": arg_expr,
                            "message": (
                                f"{rel}:{line_no}: {fname}(..., {param_name}={arg_expr}) binds "
                                f"{vec}.{comp} (semantic '{sem}'), expected one of {sorted(allowed)}"
                            ),
                        })

    return {
        "check": "ST-2",
        "passed": len(mismatches) == 0,
        "indexed_xb1_functions": len(sigs),
        "checked_bindings": checked_bindings,
        "mismatch_count": len(mismatches),
        "mismatches": mismatches,
    }


# ---------------------------------------------------------------------------
# ST-3: `.fxb` Curve Bank Numerical Parity Checker
# ---------------------------------------------------------------------------
# Canonical tracked TimeOfDay.fxb atmosphere & SkyFog curves (Slice 2: xb1_sky_pass.cpp)
TRACKED_TOD_ATMO_KEYS = (
    "Atmosphere.SunIntensity",
    "Atmosphere.RayleighScatter",
    "Atmosphere.RayleighRedScale",
    "Atmosphere.RayleighGreenScale",
    "Atmosphere.RayleighBlueScale",
    "Atmosphere.RayleighExtinction",
    "Atmosphere.MieScatter",
    "Atmosphere.MiePhase",
    "Atmosphere.MieExtinction",
    "Atmosphere.CubemapTweak.GlobalScale",
    "SkyFog.Density",
    "SkyFog.NearDistance",
)

TRACKED_TOD_SCALAR_KEYS = TRACKED_TOD_ATMO_KEYS + (
    "Misc.VegetationTranslucency",
)

SKY_PRESET_FIELD_TO_FXB: dict[str, str] = {
    "sun_int": "Atmosphere.SunIntensity",
    "r_scat": "Atmosphere.RayleighScatter",
    "r_red": "Atmosphere.RayleighRedScale",
    "r_grn": "Atmosphere.RayleighGreenScale",
    "r_blu": "Atmosphere.RayleighBlueScale",
    "r_ext": "Atmosphere.RayleighExtinction",
    "m_scat": "Atmosphere.MieScatter",
    "m_phase": "Atmosphere.MiePhase",
    "m_ext": "Atmosphere.MieExtinction",
    "cube_scale": "Atmosphere.CubemapTweak.GlobalScale",
    "fog_dens": "SkyFog.Density",
    "fog_near": "SkyFog.NearDistance",
    "veg_trans": "Misc.VegetationTranslucency",
}

SKY_PRESET_VAR_TO_NAME: dict[str, str] = {
    "kClearCurves": "Clear",
    "kThreatCurves": "Threatening",
    "kStorm1Curves": "Storm1",
    "kStorm3Curves": "Storm3",
}

# Canonical tracked WeatherManager.fxb curves (Slice 3: weather_state.cpp)
TRACKED_WEATHER_CURVE_KEYS = (
    "RoadWetten.Dampness",
    "RoadWetten.Wetness",
    "RoadWetten.Puddles",
    "RoadWetten.RealTimeReflection",
    "RoadDrying.Dampness",
    "RoadDrying.Wetness",
    "RoadDrying.Puddles",
    "RoadDrying.RealTimeReflection",
    "Road.Raindrops",
    "Windscreen.SweepDuration",
    "Windscreen.SweepDelay",
    "Windscreen.DryingBandSize",
    "Windscreen.DryingSpeed",
    "Windscreen.Intensity",
    "Windscreen.ReflectionIntensity",
    "Car.BeadingIntensity",
    "Rain.MistOpacity",
    "Rain.ParticleEmissionRate",
    "Rain.ParticleLength",
    "Rain.ParticleOpacity",
    "Rain.ParticleWidth",
    "Rain.WetKickupIntensity",
    "PostProcess.DryWetBlend",
    "Wind.Intensity",
)

WEATHER_IDENT_TO_FXB: dict[str, str] = {
    "roadwettendampness": "RoadWetten.Dampness",
    "wettendampness": "RoadWetten.Dampness",
    "roadwettenwetness": "RoadWetten.Wetness",
    "wettenwetness": "RoadWetten.Wetness",
    "roadwettenpuddles": "RoadWetten.Puddles",
    "wettenpuddles": "RoadWetten.Puddles",
    "roadwettenrealtimereflection": "RoadWetten.RealTimeReflection",
    "roadwettenrtreflection": "RoadWetten.RealTimeReflection",
    "roadwettenrtrefl": "RoadWetten.RealTimeReflection",
    "wettenrealtimereflection": "RoadWetten.RealTimeReflection",
    "wettenrtrefl": "RoadWetten.RealTimeReflection",
    "roaddryingdampness": "RoadDrying.Dampness",
    "dryingdampness": "RoadDrying.Dampness",
    "roaddryingwetness": "RoadDrying.Wetness",
    "dryingwetness": "RoadDrying.Wetness",
    "roaddryingpuddles": "RoadDrying.Puddles",
    "dryingpuddles": "RoadDrying.Puddles",
    "roaddryingrealtimereflection": "RoadDrying.RealTimeReflection",
    "roaddryingrtreflection": "RoadDrying.RealTimeReflection",
    "roaddryingrtrefl": "RoadDrying.RealTimeReflection",
    "dryingrealtimereflection": "RoadDrying.RealTimeReflection",
    "dryingrtrefl": "RoadDrying.RealTimeReflection",
    "roadraindrops": "Road.Raindrops",
    "raindrops": "Road.Raindrops",
    "raindropthresh": "Road.Raindrops",
    "raindropthreshold": "Road.Raindrops",
    "windscreensweepduration": "Windscreen.SweepDuration",
    "wipersweepduration": "Windscreen.SweepDuration",
    "sweepduration": "Windscreen.SweepDuration",
    "windscreensweepdelay": "Windscreen.SweepDelay",
    "wipersweepdelay": "Windscreen.SweepDelay",
    "sweepdelay": "Windscreen.SweepDelay",
    "windscreendryingbandsize": "Windscreen.DryingBandSize",
    "wiperdryingbandsize": "Windscreen.DryingBandSize",
    "dryingbandsize": "Windscreen.DryingBandSize",
    "windscreendryingspeed": "Windscreen.DryingSpeed",
    "wiperdryingspeed": "Windscreen.DryingSpeed",
    "dryingspeed": "Windscreen.DryingSpeed",
    "windscreenintensity": "Windscreen.Intensity",
    "windscreenreflectionintensity": "Windscreen.ReflectionIntensity",
    "windscreenreflintensity": "Windscreen.ReflectionIntensity",
    "carbeadingintensity": "Car.BeadingIntensity",
    "beadingintensity": "Car.BeadingIntensity",
    "rainmistopacity": "Rain.MistOpacity",
    "mistopacity": "Rain.MistOpacity",
    "rainparticleemissionrate": "Rain.ParticleEmissionRate",
    "rainemissionrate": "Rain.ParticleEmissionRate",
    "particleemissionrate": "Rain.ParticleEmissionRate",
    "rainparticlelength": "Rain.ParticleLength",
    "particlelength": "Rain.ParticleLength",
    "rainparticleopacity": "Rain.ParticleOpacity",
    "particleopacity": "Rain.ParticleOpacity",
    "rainparticlewidth": "Rain.ParticleWidth",
    "particlewidth": "Rain.ParticleWidth",
    "rainwetkickupintensity": "Rain.WetKickupIntensity",
    "wetkickupintensity": "Rain.WetKickupIntensity",
    "tyresprayintensity": "Rain.WetKickupIntensity",
    "postprocessdrywetblend": "PostProcess.DryWetBlend",
    "drywetblend": "PostProcess.DryWetBlend",
    "windintensity": "Wind.Intensity",
    "trackdiffusescale": "Track.DiffuseScale",
    "trackdiffusescalehighgloss": "Track.DiffuseScaleHighGloss",
    "trackglossscale": "Track.GlossScale",
}

_FLOAT_LIT_RE = re.compile(r"[-+]?(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?f?")


def _extract_braced_block(text: str, open_idx: int) -> tuple[str, int] | None:
    if open_idx < 0 or open_idx >= len(text) or text[open_idx] != "{":
        return None
    depth = 1
    idx = open_idx + 1
    while idx < len(text) and depth > 0:
        ch = text[idx]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
        idx += 1
    if depth != 0:
        return None
    return text[open_idx + 1 : idx - 1], idx


def _parse_float_list(body: str) -> list[float]:
    out: list[float] = []
    for tok in body.split(","):
        s = tok.strip()
        if not s:
            continue
        if s.endswith(("f", "F")):
            s = s[:-1]
        out.append(float(s))
    return out


def _extract_top_level_braced_items(block: str) -> list[str]:
    items: list[str] = []
    idx = 0
    while idx < len(block):
        if block[idx] == "{":
            res = _extract_braced_block(block, idx)
            if res is None:
                break
            inner, idx = res
            items.append(inner)
        else:
            idx += 1
    return items


def _normalize_weather_ident(ident: str) -> str:
    s = ident.strip()
    if len(s) >= 2 and s[0] == "k" and s[1].isupper():
        s = s[1:]
    if s.startswith("k_"):
        s = s[2:]
    return re.sub(r"[^a-z0-9]", "", s.lower())


def extract_current_shift_static_constants(repo_root: Path = REPO_ROOT) -> dict[str, float]:
    """Read legacy/static XB1 defaults from `shift-engine` C++ sources (e.g. `nextgen_frame_sync.cpp`)."""
    out: dict[str, float] = {}
    atmo_h = repo_root / "apps" / "carview" / "render" / "nextgen_atmo_math.h"
    if atmo_h.is_file():
        txt = atmo_h.read_text(encoding="utf-8", errors="replace")
        patterns = {
            "Atmosphere.SunIntensity": r"sun_intensity\s*=\s*([0-9.]+)f",
            "Atmosphere.RayleighScatter": r"rayleigh_scatter\s*=\s*([0-9.]+)f",
            "Atmosphere.RayleighExtinction": r"rayleigh_extinction\s*=\s*([0-9.]+)f",
            "Atmosphere.MieScatter": r"mie_scatter\s*=\s*([0-9.]+)f",
            "Atmosphere.MiePhase": r"mie_phase_g\s*=\s*([0-9.]+)f",
            "Atmosphere.MieExtinction": r"mie_extinction\s*=\s*([0-9.]+)f",
        }
        for key, pat in patterns.items():
            m = re.search(pat, txt)
            if m:
                out[key] = float(m.group(1))
        m_rgb = re.search(r"rayleigh_rgb\[3\]\s*=\s*\{\s*([0-9.]+)f\s*,\s*([0-9.]+)f\s*,\s*([0-9.]+)f\s*\}", txt)
        if m_rgb:
            out["Atmosphere.RayleighRedScale"] = float(m_rgb.group(1))
            out["Atmosphere.RayleighGreenScale"] = float(m_rgb.group(2))
            out["Atmosphere.RayleighBlueScale"] = float(m_rgb.group(3))

    sync_cpp = repo_root / "apps" / "carview" / "render" / "nextgen_frame_sync.cpp"
    if sync_cpp.is_file():
        txt = sync_cpp.read_text(encoding="utf-8", errors="replace")
        m_veg = re.search(r"nextgen_ibl_params\[1\][^?]*\?\s*([0-9.]+)f", txt)
        if m_veg:
            out["Misc.VegetationTranslucency"] = float(m_veg.group(1))
    return out


def extract_xb1_sky_pass_curves(repo_root: Path = REPO_ROOT) -> dict[str, Any] | None:
    """Extract live piecewise-linear `TimeOfDay.fxb` atmosphere curves from `xb1_tod_curves.cpp` (or `xb1_sky_pass.cpp`)."""
    candidates = (
        repo_root / "apps" / "carview" / "render" / "xb1_tod_curves.cpp",
        repo_root / "apps" / "carview" / "render" / "xb1_sky_pass.cpp",
    )
    sky_cpp: Path | None = None
    clean = ""
    knot_hours: list[float] = []
    array_fields: list[str] = []
    for cand in candidates:
        if not cand.is_file():
            continue
        txt = strip_c_comments(cand.read_text(encoding="utf-8", errors="replace"))
        m_hours = re.search(r"constexpr\s+float\s+kHours\s*\[[^\]]*\]\s*=\s*\{([^}]+)\}\s*;", txt)
        m_struct = re.search(r"\bstruct\s+PresetCurves\s*\{", txt)
        if not m_hours or not m_struct:
            continue
        kh = _parse_float_list(m_hours.group(1))
        struct_blk = _extract_braced_block(txt, m_struct.end() - 1)
        if len(kh) < 2 or struct_blk is None:
            continue
        af = re.findall(r"\bfloat\s+([A-Za-z_][A-Za-z0-9_]*)\s*\[[^\]]+\]\s*;", struct_blk[0])
        if not af:
            continue
        sky_cpp = cand
        clean = txt
        knot_hours = kh
        array_fields = af
        break

    if sky_cpp is None:
        return None

    indexed_fields = [
        (idx, SKY_PRESET_FIELD_TO_FXB[f])
        for idx, f in enumerate(array_fields)
        if f in SKY_PRESET_FIELD_TO_FXB
    ]

    preset_curves: dict[str, dict[str, list[float]]] = {}
    for var_name, preset_name in SKY_PRESET_VAR_TO_NAME.items():
        m_var = re.search(rf"\bPresetCurves\s+{re.escape(var_name)}\s*=\s*\{{", clean)
        if not m_var:
            continue
        blk = _extract_braced_block(clean, m_var.end() - 1)
        if blk is None:
            continue
        arr_strs = _extract_top_level_braced_items(blk[0])
        if len(arr_strs) < len(array_fields):
            continue
        cmap: dict[str, list[float]] = {}
        for idx, fxb_key in indexed_fields:
            vals = _parse_float_list(arr_strs[idx])
            if len(vals) == len(knot_hours):
                cmap[fxb_key] = vals
        if cmap:
            preset_curves[preset_name] = cmap

    if not preset_curves:
        return None

    static_extras = extract_current_shift_static_constants(repo_root)

    def _sample_curve(vals: list[float], hour: float) -> float:
        hr = hour % 24.0
        if hr < 0.0:
            hr += 24.0
        for i in range(len(knot_hours) - 1):
            if knot_hours[i] <= hr <= knot_hours[i + 1]:
                span = max(knot_hours[i + 1] - knot_hours[i], 1e-4)
                t = (hr - knot_hours[i]) / span
                return vals[i] + (vals[i + 1] - vals[i]) * t
        return vals[0]

    def _eval(tod_hours: float, preset: str) -> dict[str, float]:
        out: dict[str, float] = {}
        if "Misc.VegetationTranslucency" in static_extras:
            out["Misc.VegetationTranslucency"] = static_extras["Misc.VegetationTranslucency"]
        p_lookup = {k.casefold(): v for k, v in preset_curves.items()}
        cmap = p_lookup.get(preset.casefold()) or preset_curves.get("Clear") or next(iter(preset_curves.values()))
        for fxb_key, vals in cmap.items():
            out[fxb_key] = _sample_curve(vals, tod_hours)
        return out

    keys_parsed = sorted({k for cmap in preset_curves.values() for k in cmap})
    return {
        "source_file": sky_cpp.relative_to(repo_root).as_posix() if sky_cpp.is_relative_to(repo_root) else sky_cpp.as_posix(),
        "knot_hours": knot_hours,
        "presets": sorted(preset_curves.keys()),
        "keys": keys_parsed,
        "eval_fn": _eval,
    }


def _parse_cpp_weather_curve_initializer(init_text: str) -> fxb_parser.FloatCurve | None:
    """Parse a C++ `{ {t, v}, ... }` or `{ {t_end, a, b, c, d}, ... }` initializer into a FloatCurve."""
    # Unwrap outer `{{ ... }}` used by std::array
    stripped = init_text.strip()
    items = _extract_top_level_braced_items(stripped)
    if len(items) == 1 and "{" in items[0]:
        items = _extract_top_level_braced_items(items[0])
    if not items:
        return None
    tuples: list[tuple[float, ...]] = []
    for item in items:
        if "{" in item:
            return None
        try:
            nums = _parse_float_list(item)
        except ValueError:
            return None
        if nums:
            tuples.append(tuple(nums))
    if not tuples:
        return None
    widths = {len(t) for t in tuples}
    if widths == {2}:
        return fxb_parser.FloatCurve(0, tuple(tuples))
    if widths == {5}:
        return fxb_parser.FloatCurve(1, tuple(tuples))
    return None


def extract_weather_state_curves(repo_root: Path = REPO_ROOT) -> dict[str, Any]:
    """Extract `WeatherManager.fxb` curves & constants from `apps/carview/render/weather_state.{h,cpp}`."""
    weather_cpp = repo_root / "apps" / "carview" / "render" / "weather_state.cpp"
    weather_h = repo_root / "apps" / "carview" / "render" / "weather_state.h"
    src_paths = [p for p in (weather_h, weather_cpp) if p.is_file()]

    curves: dict[str, fxb_parser.FloatCurve] = {}
    explicit_keys: set[str] = set()
    inferred_keys: set[str] = set()

    # 1. Explicit `// FXB: <ParamName>` tagged declarations OR canonical constexpr arrays/scalars
    fxb_tag_re = re.compile(r"//\s*FXB\s*:\s*([A-Za-z0-9_.]+)")
    arr_decl_re = re.compile(
        r"\b(?:constexpr|static\s+const)\s+[^;=]+?\b([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[[^\]]*\])*\s*=\s*\{",
        re.MULTILINE,
    )
    scalar_decl_re = re.compile(
        r"\b(?:constexpr|static\s+const)\s+(?:float|double)\s+([A-Za-z_][A-Za-z0-9_]*)\s*=\s*"
        r"([-+]?(?:\d+\.\d*|\.\d+|\d+)(?:[eE][-+]?\d+)?)f?\s*;",
        re.MULTILINE,
    )

    for path in src_paths:
        raw = path.read_text(encoding="utf-8", errors="replace")
        raw_lines = raw.splitlines()
        clean = strip_c_comments(raw)

        def _tag_for_line(line_no: int) -> str | None:
            for ln in (line_no - 1, line_no - 2):
                if 0 <= ln < len(raw_lines):
                    mt = fxb_tag_re.search(raw_lines[ln])
                    if mt:
                        return mt.group(1)
            return None

        for m in arr_decl_re.finditer(clean):
            ident = m.group(1)
            line_no = clean[: m.start()].count("\n") + 1
            fxb_key = _tag_for_line(line_no) or WEATHER_IDENT_TO_FXB.get(_normalize_weather_ident(ident))
            if not fxb_key:
                continue
            blk = _extract_braced_block(clean, m.end() - 1)
            if blk is None:
                continue
            parsed = _parse_cpp_weather_curve_initializer(blk[0])
            if parsed is not None:
                curves[fxb_key] = parsed
                explicit_keys.add(fxb_key)

        for m in scalar_decl_re.finditer(clean):
            ident = m.group(1)
            line_no = clean[: m.start()].count("\n") + 1
            fxb_key = _tag_for_line(line_no) or WEATHER_IDENT_TO_FXB.get(_normalize_weather_ident(ident))
            if not fxb_key or fxb_key in explicit_keys:
                continue
            val = float(m.group(2))
            curves[fxb_key] = fxb_parser.FloatCurve(0, ((0.0, val), (1.0, val)))
            explicit_keys.add(fxb_key)

    # 2. Fallback inline extraction for pre-Slice-3 / inline formulas in weather_state.cpp
    if weather_cpp.is_file():
        clean_cpp = strip_c_comments(weather_cpp.read_text(encoding="utf-8", errors="replace"))

        # eval_xb1_wiper_clear_mask inline constants
        m_wiper = re.search(r"\beval_xb1_wiper_clear_mask\s*\([^)]*\)\s*\{", clean_cpp)
        if m_wiper:
            wblk = _extract_braced_block(clean_cpp, m_wiper.end() - 1)
            if wblk is not None:
                wbody = wblk[0]
                m_cyc = re.search(r"\bcycle\s*=\s*([0-9.]+)f?\s*;", wbody)
                m_dur = re.search(r"\bif\s*\(\s*t\s*>\s*([0-9.]+)f?\s*\)", wbody)
                if m_dur and "Windscreen.SweepDuration" not in curves:
                    dur = float(m_dur.group(1))
                    curves["Windscreen.SweepDuration"] = fxb_parser.FloatCurve(0, ((0.0, dur), (1.0, dur)))
                    inferred_keys.add("Windscreen.SweepDuration")
                if m_cyc and m_dur and "Windscreen.SweepDelay" not in curves:
                    delay = round(float(m_cyc.group(1)) - float(m_dur.group(1)), 6)
                    curves["Windscreen.SweepDelay"] = fxb_parser.FloatCurve(0, ((0.0, delay), (1.0, delay)))
                    inferred_keys.add("Windscreen.SweepDelay")
                m_band = re.search(r"\bdist\s*/\s*([0-9.]+)f?", wbody)
                if m_band and "Windscreen.DryingBandSize" not in curves:
                    band = float(m_band.group(1))
                    curves["Windscreen.DryingBandSize"] = fxb_parser.FloatCurve(0, ((0.0, band), (1.0, band)))
                    inferred_keys.add("Windscreen.DryingBandSize")

        # Inline pre-Slice-3 linear runtime formulas (honestly detects drift until replaced with .fxb curves)
        if "Road.Raindrops" not in curves and re.search(r"\braindrop_thresh\s*=\s*1\.0f?\s*-\s*r\.rain_intensity\s*;", clean_cpp):
            curves["Road.Raindrops"] = fxb_parser.FloatCurve(0, ((0.0, 1.0), (1.0, 0.0)))
            inferred_keys.add("Road.Raindrops")

        if "RoadWetten.RealTimeReflection" not in curves and re.search(
            r"\brt_reflection\s*=\s*std::clamp\s*\(\s*std::max\s*\(\s*r\.wetness", clean_cpp
        ):
            curves["RoadWetten.RealTimeReflection"] = fxb_parser.FloatCurve(0, ((0.0, 0.0), (1.0, 1.0)))
            inferred_keys.add("RoadWetten.RealTimeReflection")

        if "PostProcess.DryWetBlend" not in curves and re.search(
            r"\bdry_wet_blend\s*=\s*std::clamp\s*\(\s*r\.wetness\s*\*\s*0\.85f?\s*\+\s*r\.rain_intensity\s*\*\s*0\.15f?",
            clean_cpp,
        ):
            curves["PostProcess.DryWetBlend"] = fxb_parser.FloatCurve(0, ((0.0, 0.0), (1.0, 1.0)))
            inferred_keys.add("PostProcess.DryWetBlend")

        m_wind = re.search(r"\btgt\.wind\s*=\s*([0-9.]+)f?\s*\+\s*([0-9.]+)f?\s*\*\s*tgt\.rain\s*;", clean_cpp)
        if m_wind and "Wind.Intensity" not in curves:
            w0, ws = float(m_wind.group(1)), float(m_wind.group(2))
            curves["Wind.Intensity"] = fxb_parser.FloatCurve(0, ((0.0, w0), (1.0, w0 + ws)))
            inferred_keys.add("Wind.Intensity")

        if "Car.BeadingIntensity" not in curves and re.search(
            r"\bcar_beading\s*=\s*approach\s*\(\s*car_beading\s*,\s*tgt\.wet\b", clean_cpp
        ):
            curves["Car.BeadingIntensity"] = fxb_parser.FloatCurve(0, ((0.0, 0.0), (1.0, 1.0)))
            inferred_keys.add("Car.BeadingIntensity")

    def _eval(u_norm: float, _preset: str = "") -> dict[str, float]:
        return {k: c.evaluate(u_norm) for k, c in curves.items()}

    return {
        "source_files": [
            p.relative_to(repo_root).as_posix() if p.is_relative_to(repo_root) else p.as_posix() for p in src_paths
        ],
        "curves": curves,
        "explicit_keys": sorted(explicit_keys),
        "inferred_keys": sorted(inferred_keys),
        "eval_fn": _eval,
    }


def compare_curve_values(
    reference_bank: fxb_parser.FxbBank,
    candidate_eval_fn,
    *,
    keys: list[str] | tuple[str, ...] | None = None,
    presets: list[str] | tuple[str, ...] = ("Clear", "Storm1", "Threatening", "Storm3"),
    tod_samples: list[float] | None = None,
    t_norm_samples: list[float] | None = None,
    rel_tol: float = 1e-3,
    abs_tol: float = 1e-4,
    require_all_keys: bool = False,
) -> dict[str, Any]:
    """Compare candidate `(sample, preset) -> {key: val}` outputs against an `FxbBank`."""
    use_t_norm = t_norm_samples is not None
    sample_grid = list(t_norm_samples) if use_t_norm else (
        list(tod_samples) if tod_samples is not None else [i * 0.5 for i in range(48)]
    )
    avail_presets = {p.casefold(): p for p in reference_bank.preset_names}
    active_presets = [avail_presets[p.casefold()] for p in presets if p.casefold() in avail_presets]
    if not active_presets:
        active_presets = [reference_bank.primary_schema_name]

    drifts: list[dict[str, Any]] = []
    missing_keys: set[str] = set()
    checked = 0
    max_rel_err = 0.0
    max_abs_err = 0.0

    for preset in active_presets:
        for sample_val in sample_grid:
            if use_t_norm:
                ref_vals = reference_bank.evaluate(0.0, preset, t_norm=sample_val)
            else:
                ref_vals = reference_bank.evaluate(sample_val, preset)
            cand_vals = candidate_eval_fn(sample_val, preset)
            eval_keys = list(keys) if keys is not None else sorted(set(ref_vals) & set(cand_vals))
            for k in eval_keys:
                if k not in ref_vals:
                    continue
                if k not in cand_vals:
                    if require_all_keys:
                        missing_keys.add(k)
                    continue
                rv, cv = ref_vals[k], cand_vals[k]
                if isinstance(rv, (int, float)) and isinstance(cv, (int, float)):
                    checked += 1
                    ae = abs(float(cv) - float(rv))
                    re_val = ae / max(abs(float(rv)), 1e-6)
                    max_abs_err = max(max_abs_err, ae)
                    max_rel_err = max(max_rel_err, re_val)
                    # Normalized [0,1] checks use abs_tol; general scalars use both rel_tol and abs_tol
                    is_norm = 0.0 <= float(rv) <= 1.0
                    failed = (ae > abs_tol) if is_norm else (re_val > rel_tol and ae > abs_tol)
                    if failed:
                        entry: dict[str, Any] = {
                            "key": k,
                            "preset": preset,
                            "expected": round(float(rv), 6),
                            "actual": round(float(cv), 6),
                            "abs_err": round(ae, 6),
                            "rel_err": round(re_val, 6),
                        }
                        if use_t_norm:
                            entry["t_norm"] = round(float(sample_val), 6)
                        else:
                            entry["tod_hours"] = sample_val
                        drifts.append(entry)

    # Summarize worst drift per key so reports stay concise and actionable
    worst_by_key: dict[str, dict[str, Any]] = {}
    for d in drifts:
        k = d["key"]
        if k not in worst_by_key or d["abs_err"] > worst_by_key[k]["abs_err"]:
            worst_by_key[k] = d

    return {
        "check": "ST-3",
        "passed": len(drifts) == 0 and len(missing_keys) == 0 and checked > 0,
        "bank_name": reference_bank.root_name,
        "bank_param_count": reference_bank.param_count,
        "presets_checked": active_presets,
        "samples_checked": checked,
        "missing_keys": sorted(missing_keys),
        "drift_count": len(drifts),
        "max_abs_err": round(max_abs_err, 6),
        "max_rel_err": round(max_rel_err, 6),
        "worst_drifts_by_key": sorted(worst_by_key.values(), key=lambda x: x["abs_err"], reverse=True),
    }


def _extract_xb1_exposure_profiles_cpp(repo_root: Path) -> dict[str, dict[str, float]]:
    """Extract Main & Cockpit exposure/filmic parameters from `xb1_lut8_grading_pass.cpp`."""
    cpp = repo_root / "apps" / "carview" / "render" / "xb1_lut8_grading_pass.cpp"
    if not cpp.is_file():
        return {}
    clean = strip_c_comments(cpp.read_text(encoding="utf-8", errors="replace"))
    m_fn = re.search(r"\bxb1_exposure_profile\s*\([^)]*\)\s*\{", clean)
    if not m_fn:
        return {}
    blk = _extract_braced_block(clean, m_fn.end() - 1)
    if blk is None:
        return {}
    body = blk[0]

    def _parse_branch(txt: str) -> dict[str, float]:
        vals: dict[str, float] = {}
        for idx, attr in enumerate(("Key_ExtraDark", "Key_Dark", "Key_Light", "Key_ExtraLight")):
            m = re.search(rf"\bp\.exp_keys\s*\[\s*{idx}\s*\]\s*=\s*([-+]?[0-9.]+)f?\s*;", txt)
            if m:
                vals[f"Exposure.{attr}"] = float(m.group(1))
        for idx, attr in enumerate(("Exp_ExtraDark", "Exp_Dark", "Exp_Light", "Exp_ExtraLight")):
            m = re.search(rf"\bp\.exp_ev\s*\[\s*{idx}\s*\]\s*=\s*([-+]?[0-9.]+)f?\s*;", txt)
            if m:
                vals[f"Exposure.{attr}"] = float(m.group(1))
        for idx, attr in enumerate(
            ("shoulderStrength", "linearStrength", "linearAngle", "toeStrength", "toeNumerator", "toeDenominator")
        ):
            m_tern = re.search(
                rf"\bp\.hable\s*\[\s*{idx}\s*\]\s*=\s*is_night\s*\?\s*([-+]?[0-9.]+)f?\s*:\s*([-+]?[0-9.]+)f?\s*;",
                txt,
            )
            if m_tern:
                vals[f"Filmic.{attr}.night"] = float(m_tern.group(1))
                vals[f"Filmic.{attr}"] = float(m_tern.group(2))
            else:
                m = re.search(rf"\bp\.hable\s*\[\s*{idx}\s*\]\s*=\s*([-+]?[0-9.]+)f?\s*;", txt)
                if m:
                    vals[f"Filmic.{attr}"] = float(m.group(1))
        m_w = re.search(r"\bp\.white\s*=\s*([-+]?[0-9.]+)f?\s*;", txt)
        if m_w:
            vals["Filmic.white"] = float(m_w.group(1))
        m_e = re.search(r"\bp\.exposure\s*=\s*([-+]?[0-9.]+)f?\s*;", txt)
        if m_e:
            vals["Filmic.exposure"] = float(m_e.group(1))
        return vals

    out: dict[str, dict[str, float]] = {}
    m_if = re.search(r"\bif\s*\(\s*is_cockpit\s*\)\s*\{", body)
    if m_if:
        cb = _extract_braced_block(body, m_if.end() - 1)
        if cb is not None:
            out["Cockpit"] = _parse_branch(cb[0])
            rest = body[cb[1] :]
            m_else = re.search(r"\belse\s*\{", rest)
            if m_else:
                mb = _extract_braced_block(rest, m_else.end() - 1)
                if mb is not None:
                    out["Main"] = _parse_branch(mb[0])
    return out


def _extract_xb1_bloom_params_cpp(repo_root: Path) -> dict[str, float]:
    """Extract dual-band bloom defaults from `apps/carview/render/xb1_bloom_pass.h`."""
    hdr = repo_root / "apps" / "carview" / "render" / "xb1_bloom_pass.h"
    if not hdr.is_file():
        return {}
    clean = strip_c_comments(hdr.read_text(encoding="utf-8", errors="replace"))
    m_st = re.search(r"\bstruct\s+Xb1BloomParams\s*\{", clean)
    if not m_st:
        return {}
    blk = _extract_braced_block(clean, m_st.end() - 1)
    if blk is None:
        return {}
    body = blk[0]
    field_map = {
        "small_cutoff": "Bloom.SmallCutoff",
        "small_cap": "Bloom.SmallCap",
        "small_scale": "Bloom.SmallBlurScale",
        "large_cutoff": "Bloom.LargeBlurCutoff",
        "large_cap": "Bloom.LargeCap",
        "large_spread": "Bloom.LargeBlurSpread",
        "large_scale": "Bloom.LargeBlurScale",
    }
    out: dict[str, float] = {}
    for cpp_field, key in field_map.items():
        m = re.search(rf"\bfloat\s+{re.escape(cpp_field)}\s*=\s*([-+]?[0-9.]+)f?\s*;", body)
        if m:
            out[key] = float(m.group(1))
    return out


def audit_st3_dynamicpost_and_bloom_xml(
    mount: Path,
    *,
    repo_root: Path = REPO_ROOT,
    abs_tol: float = 1e-3,
    rel_tol: float = 1e-3,
) -> dict[str, Any]:
    """ST-3 XML check: `dynamicpost/Presets.xml` (Main/Cockpit exposure & filmic) + `AnthemTrackSettings.xml` dual-band bloom."""
    presets_xml = mount / "media" / "dynamicpost" / "Presets.xml"
    track_xml = mount / "media" / "tracks" / "AnthemTrackSettings.xml"

    expected: dict[str, float] = {}
    actual: dict[str, float] = {}
    issues: list[str] = []

    if not presets_xml.is_file():
        issues.append(f"Missing dynamicpost/Presets.xml at {presets_xml}")
    else:
        root = ET.parse(presets_xml).getroot()
        day_tm = next((el for el in root.findall("Tonemap") if el.attrib.get("Name") == "defaultDryDayTonemap"), None)
        night_tm = next((el for el in root.findall("Tonemap") if el.attrib.get("Name") == "defaultDryNightTonemap"), None)
        if day_tm is None:
            issues.append("Missing Tonemap Name='defaultDryDayTonemap' in dynamicpost/Presets.xml")
        else:
            for mode in ("Main", "Cockpit"):
                sub = day_tm.find(mode)
                if sub is None:
                    issues.append(f"Missing <{mode}> in defaultDryDayTonemap")
                    continue
                ex = sub.find("Exposure")
                fi = sub.find("Filmic")
                if ex is not None:
                    for attr in (
                        "Key_ExtraDark", "Key_Dark", "Key_Light", "Key_ExtraLight",
                        "Exp_ExtraDark", "Exp_Dark", "Exp_Light", "Exp_ExtraLight",
                    ):
                        if attr in ex.attrib:
                            expected[f"{mode}.Exposure.{attr}"] = float(ex.attrib[attr])
                if fi is not None:
                    for attr in (
                        "white", "shoulderStrength", "linearStrength", "linearAngle",
                        "toeStrength", "toeNumerator", "toeDenominator", "exposure",
                    ):
                        if attr in fi.attrib:
                            expected[f"{mode}.Filmic.{attr}"] = float(fi.attrib[attr])
        if night_tm is not None:
            c_sub = night_tm.find("Cockpit")
            c_fi = c_sub.find("Filmic") if c_sub is not None else None
            if c_fi is not None and "toeDenominator" in c_fi.attrib:
                expected["Cockpit.Filmic.toeDenominator.night"] = float(c_fi.attrib["toeDenominator"])

        cpp_profiles = _extract_xb1_exposure_profiles_cpp(repo_root)
        for mode in ("Main", "Cockpit"):
            for k, v in cpp_profiles.get(mode, {}).items():
                actual[f"{mode}.{k}"] = v

    if not track_xml.is_file():
        issues.append(f"Missing tracks/AnthemTrackSettings.xml at {track_xml}")
    else:
        troot = ET.parse(track_xml).getroot()
        el_cut = troot.find("bloomCutoff")
        el_sc = troot.find("bloomScale")
        el_wt = troot.find("bloomWeights")
        persists = [float(el.attrib["value"]) for el in troot.findall("bloomPersist") if "value" in el.attrib]
        nz_persists = [v for v in persists if v > 0.0]
        if el_cut is not None and "value" in el_cut.attrib:
            expected["Bloom.SmallCutoff"] = float(el_cut.attrib["value"])
        if el_sc is not None and "value" in el_sc.attrib:
            expected["Bloom.SmallBlurScale"] = float(el_sc.attrib["value"])
        if nz_persists:
            expected["Bloom.LargeBlurCutoff"] = nz_persists[-1]
        if el_wt is not None:
            if "x" in el_wt.attrib:
                expected["Bloom.LargeBlurScale"] = float(el_wt.attrib["x"])
            if "y" in el_wt.attrib:
                expected["Bloom.LargeBlurSpread"] = float(el_wt.attrib["y"])
            if "z" in el_wt.attrib:
                expected["Bloom.LargeCap"] = float(el_wt.attrib["z"])
            if "w" in el_wt.attrib:
                expected["Bloom.SmallCap"] = float(el_wt.attrib["w"])
        actual.update(_extract_xb1_bloom_params_cpp(repo_root))

    drifts: list[dict[str, Any]] = []
    missing_keys: list[str] = []
    max_abs_err = 0.0
    max_rel_err = 0.0
    for k, rv in sorted(expected.items()):
        if k not in actual:
            missing_keys.append(k)
            continue
        cv = actual[k]
        ae = abs(cv - rv)
        re_val = ae / max(abs(rv), 1e-6)
        max_abs_err = max(max_abs_err, ae)
        max_rel_err = max(max_rel_err, re_val)
        is_norm = 0.0 <= rv <= 1.0
        failed = (ae > abs_tol) if is_norm else (re_val > rel_tol and ae > abs_tol)
        if failed:
            drifts.append({
                "key": k,
                "expected": round(rv, 6),
                "actual": round(cv, 6),
                "abs_err": round(ae, 6),
                "rel_err": round(re_val, 6),
            })

    passed = len(issues) == 0 and len(missing_keys) == 0 and len(drifts) == 0 and len(expected) > 0
    return {
        "check": "ST-3-XML-DynamicPost",
        "passed": passed,
        "presets_xml_present": presets_xml.is_file(),
        "bloom_xml_present": track_xml.is_file(),
        "checked_count": len(expected) - len(missing_keys),
        "missing_keys": missing_keys,
        "drift_count": len(drifts),
        "max_abs_err": round(max_abs_err, 6),
        "max_rel_err": round(max_rel_err, 6),
        "drifts": drifts,
        "issues": issues,
    }


def _extract_xb1_cloud_speeds_cpp(repo_root: Path) -> dict[int, float]:
    """Extract 4-layer cloud speed multipliers from `apps/carview/render/xb1_sky_pass.cpp`."""
    cpp = repo_root / "apps" / "carview" / "render" / "xb1_sky_pass.cpp"
    if not cpp.is_file():
        return {}
    clean = strip_c_comments(cpp.read_text(encoding="utf-8", errors="replace"))
    out: dict[int, float] = {}
    pat_assign = re.compile(
        r"\bu\.cloud_speeds\s*\[\s*([0-3])\s*\]\s*=\s*std::fmod\s*\([^,]*?\*\s*([0-9.]+)f?(?:\s*\*|\s*,)",
        re.MULTILINE,
    )
    for m in pat_assign.finditer(clean):
        out[int(m.group(1))] = float(m.group(2))
    if len(out) == 4:
        return out
    # Aggregate-initializer form inside pack_xb1_sky_ubo:
    # {std::fmod(rt * 0.2f, 1.0f), std::fmod(rt * 0.3f, 1.0f), std::fmod(rt * 1.0f, 1.0f), std::fmod(rt * 0.7f, 1.0f)}
    pat_agg = re.compile(
        r"\{\s*"
        r"std::fmod\s*\([^,]*?\*\s*([0-9.]+)f?(?:\s*\*[^,]*)?,\s*1\.0f?\s*\)\s*,\s*"
        r"std::fmod\s*\([^,]*?\*\s*([0-9.]+)f?(?:\s*\*[^,]*)?,\s*1\.0f?\s*\)\s*,\s*"
        r"std::fmod\s*\([^,]*?\*\s*([0-9.]+)f?(?:\s*\*[^,]*)?,\s*1\.0f?\s*\)\s*,\s*"
        r"std::fmod\s*\([^,]*?\*\s*([0-9.]+)f?(?:\s*\*[^,]*)?,\s*1\.0f?\s*\)\s*"
        r"\}",
        re.MULTILINE,
    )
    m_agg = pat_agg.search(clean)
    if m_agg:
        for i in range(4):
            out[i] = float(m_agg.group(i + 1))
    return out


def audit_st3_cloud_definitions_xml(
    mount: Path,
    *,
    repo_root: Path = REPO_ROOT,
    abs_tol: float = 1e-4,
) -> dict[str, Any]:
    """ST-3 XML check: `Sky.zip/CloudDefinitions.xml` 4 cloud layers & speeds vs `xb1_sky_pass.cpp`."""
    sky_zip = mount / "media" / "Sky.zip"
    loose_xml = mount / "media" / "Sky" / "CloudDefinitions.xml"
    issues: list[str] = []
    xml_bytes: bytes | None = None
    source_desc = ""

    if sky_zip.is_file():
        with zipfile.ZipFile(sky_zip) as zf:
            cand = next((n for n in zf.namelist() if n.lower().endswith("clouddefinitions.xml")), None)
            if cand is not None:
                xml_bytes = zf.read(cand)
                source_desc = f"{sky_zip}:{cand}"
    if xml_bytes is None and loose_xml.is_file():
        xml_bytes = loose_xml.read_bytes()
        source_desc = str(loose_xml)

    layers: list[dict[str, Any]] = []
    drifts: list[dict[str, Any]] = []
    missing_keys: list[str] = []
    max_abs_err = 0.0

    if xml_bytes is None:
        issues.append(f"Missing CloudDefinitions.xml in {sky_zip} or {loose_xml}")
    else:
        root = ET.fromstring(xml_bytes.decode("utf-8", errors="replace"))
        for el in root.findall("CloudLayer"):
            layers.append({
                "name": el.attrib.get("name", ""),
                "tod_params": el.attrib.get("todParams", ""),
                "speed": float(el.attrib.get("speed", "0")),
                "render_order": int(el.attrib.get("renderOrder", len(layers))),
            })
        layers.sort(key=lambda x: x["render_order"])
        if len(layers) != 4:
            issues.append(f"Expected 4 CloudLayer definitions in CloudDefinitions.xml, got {len(layers)}")

        cpp_speeds = _extract_xb1_cloud_speeds_cpp(repo_root)
        for lay in layers:
            idx = lay["render_order"]
            key = f"CloudLayer[{idx}].{lay['name']}.speed"
            if idx not in cpp_speeds:
                missing_keys.append(key)
                continue
            rv = lay["speed"]
            cv = cpp_speeds[idx]
            ae = abs(cv - rv)
            max_abs_err = max(max_abs_err, ae)
            if ae > abs_tol:
                drifts.append({
                    "key": key,
                    "expected": round(rv, 6),
                    "actual": round(cv, 6),
                    "abs_err": round(ae, 6),
                })

    passed = len(issues) == 0 and len(missing_keys) == 0 and len(drifts) == 0 and len(layers) == 4
    return {
        "check": "ST-3-XML-CloudDefinitions",
        "passed": passed,
        "source": source_desc,
        "layer_count": len(layers),
        "layers": layers,
        "missing_keys": missing_keys,
        "drift_count": len(drifts),
        "max_abs_err": round(max_abs_err, 6),
        "drifts": drifts,
        "issues": issues,
    }


def audit_st3_fxb_curves(
    xb1_mount: Path,
    *,
    repo_root: Path = REPO_ROOT,
) -> dict[str, Any]:
    """ST-3: Verify TimeOfDay.fxb, WeatherManager.fxb, dynamicpost/Presets.xml + bloom, and Sky.zip/CloudDefinitions.xml."""
    mount = resolve_xb1_mount(xb1_mount)
    tod_path = mount / "media" / "timeofday" / "xboxone" / "TimeOfDay.fxb"
    weather_path = mount / "media" / "weather" / "xboxone" / "WeatherManager.fxb"

    report: dict[str, Any] = {
        "check": "ST-3",
        "mount": str(mount),
        "tod_present": tod_path.is_file(),
        "weather_present": weather_path.is_file(),
        "passed": False,
        "issues": [],
    }

    if not tod_path.is_file():
        report["issues"].append(f"Missing TimeOfDay.fxb at {tod_path}")
    else:
        tod_bank = fxb_parser.parse_fxb_file(tod_path)
        report["tod_summary"] = tod_bank.summary()
        if tod_bank.param_count != 227:
            report["issues"].append(f"Expected 227 TimeOfDay.fxb params, got {tod_bank.param_count}")

        sky_curves = extract_xb1_sky_pass_curves(repo_root)
        if sky_curves is not None:
            report["tod_source"] = {
                "file": sky_curves["source_file"],
                "knot_hours": sky_curves["knot_hours"],
                "presets": sky_curves["presets"],
                "keys": sky_curves["keys"],
            }
            # 1. Exact knot-hour verification at declared kHours (< 24h)
            knot_hours_eval = [h for h in sky_curves["knot_hours"] if h < 24.0]
            knot_keys = (
                TRACKED_TOD_SCALAR_KEYS
                if "Misc.VegetationTranslucency" in sky_curves["keys"]
                else TRACKED_TOD_ATMO_KEYS
            )
            knot_cmp = compare_curve_values(
                tod_bank,
                sky_curves["eval_fn"],
                keys=knot_keys,
                tod_samples=knot_hours_eval,
                require_all_keys=True,
            )
            report["tod_knot_parity"] = knot_cmp
            src_name = Path(sky_curves["source_file"]).name
            if not knot_cmp["passed"]:
                report["issues"].append(
                    f"{src_name} TimeOfDay.fxb knot drift across {len(knot_cmp['worst_drifts_by_key'])} key(s), "
                    f"missing={len(knot_cmp['missing_keys'])} "
                    f"(max_abs_err={knot_cmp['max_abs_err']}, max_rel_err={knot_cmp['max_rel_err']})"
                )

            # 2. Full 48-sample (0.0h..23.5h @ 0.5h) ST-3 curve parity check
            tod_cmp = compare_curve_values(
                tod_bank,
                sky_curves["eval_fn"],
                keys=TRACKED_TOD_SCALAR_KEYS,
                require_all_keys=True,
            )
            report["tod_curve_parity"] = tod_cmp
            if not tod_cmp["passed"]:
                report["issues"].append(
                    f"{src_name} 48-sample TimeOfDay.fxb curve drift across "
                    f"{len(tod_cmp['worst_drifts_by_key'])} key(s), missing={len(tod_cmp['missing_keys'])} "
                    f"(max_abs_err={tod_cmp['max_abs_err']}, max_rel_err={tod_cmp['max_rel_err']})"
                )
        else:
            static_consts = extract_current_shift_static_constants(repo_root)
            tod_cmp = compare_curve_values(
                tod_bank,
                lambda _tod, _preset: static_consts,
                keys=TRACKED_TOD_SCALAR_KEYS,
                require_all_keys=True,
            )
            report["tod_curve_parity"] = tod_cmp
            if not tod_cmp["passed"]:
                report["issues"].append(
                    f"TimeOfDay.fxb static constant drift across {len(tod_cmp['worst_drifts_by_key'])} key(s), "
                    f"missing={len(tod_cmp['missing_keys'])} "
                    f"(max_abs_err={tod_cmp['max_abs_err']}, max_rel_err={tod_cmp['max_rel_err']})"
                )

    if not weather_path.is_file():
        report["issues"].append(f"Missing WeatherManager.fxb at {weather_path}")
    else:
        w_bank = fxb_parser.parse_fxb_file(weather_path)
        report["weather_summary"] = w_bank.summary()
        if w_bank.param_count != 45:
            report["issues"].append(f"Expected 45 WeatherManager.fxb params, got {w_bank.param_count}")

        w_extracted = extract_weather_state_curves(repo_root)
        report["weather_source"] = {
            "files": w_extracted["source_files"],
            "explicit_keys": w_extracted["explicit_keys"],
            "inferred_keys": w_extracted["inferred_keys"],
        }
        # Include Track.* keys when defined in C++, plus all 24 mandatory Slice 3 weather keys
        extra_track = [
            k for k in ("Track.DiffuseScale", "Track.DiffuseScaleHighGloss", "Track.GlossScale")
            if k in w_extracted["curves"]
        ]
        w_keys = list(TRACKED_WEATHER_CURVE_KEYS) + extra_track
        w_samples = [i / 40.0 for i in range(41)]
        w_cmp = compare_curve_values(
            w_bank,
            w_extracted["eval_fn"],
            keys=w_keys,
            presets=(w_bank.primary_schema_name,),
            t_norm_samples=w_samples,
            require_all_keys=True,
        )
        report["weather_curve_parity"] = w_cmp
        if not w_cmp["passed"]:
            report["issues"].append(
                f"weather_state.cpp WeatherManager.fxb parity RED: "
                f"{len(w_cmp['worst_drifts_by_key'])} drifted key(s), "
                f"{len(w_cmp['missing_keys'])} missing key(s) "
                f"(max_abs_err={w_cmp['max_abs_err']}, max_rel_err={w_cmp['max_rel_err']})"
            )

    dp_rep = audit_st3_dynamicpost_and_bloom_xml(mount, repo_root=repo_root)
    report["dynamicpost_xml_parity"] = dp_rep
    if not dp_rep["passed"]:
        report["issues"].append(
            f"dynamicpost/Presets.xml + bloom XML parity RED: "
            f"drifts={dp_rep['drift_count']}, missing={len(dp_rep['missing_keys'])}, issues={dp_rep['issues']}"
        )

    cd_rep = audit_st3_cloud_definitions_xml(mount, repo_root=repo_root)
    report["cloud_definitions_xml_parity"] = cd_rep
    if not cd_rep["passed"]:
        report["issues"].append(
            f"Sky.zip/CloudDefinitions.xml parity RED: "
            f"layers={cd_rep['layer_count']}, drifts={cd_rep['drift_count']}, missing={len(cd_rep['missing_keys'])}"
        )

    report["passed"] = len(report["issues"]) == 0
    return report


def run_all_static_parity(
    *,
    repo_root: Path = REPO_ROOT,
    xb1_mount: Path | None = None,
    out_dir: Path | None = None,
    scan_shaders_zip: bool = False,
) -> dict[str, Any]:
    """Run ST-1, ST-2, and (when --xb1-mount is supplied) ST-3 + DXBC/LUT inventories."""
    st1 = audit_st1_reachability_and_ubo(repo_root)
    st2 = audit_st2_ubo_semantic_bindings(repo_root)
    result: dict[str, Any] = {
        "schema_version": 1,
        "repo_root": str(repo_root),
        "st1": st1,
        "st2": st2,
    }

    if xb1_mount is not None:
        mount = resolve_xb1_mount(xb1_mount)
        st3 = audit_st3_fxb_curves(mount, repo_root=repo_root)
        result["st3"] = st3

        assets: dict[str, Any] = {}
        exe_path = mount / "forza_durango_release_final.exe"
        if exe_path.is_file():
            exe_rep = dxbc_inspect.scan_exe_dxbc_blobs(exe_path)
            assets["exe_dxbc"] = {
                "blob_count": exe_rep["blob_count"],
                "stage_counts": exe_rep["stage_counts"],
                "unique_cbuffer_count": exe_rep["unique_cbuffer_count"],
                "unique_resource_binding_count": exe_rep["unique_resource_binding_count"],
            }
            if out_dir is not None:
                out_dir.mkdir(parents=True, exist_ok=True)
                (out_dir / "dxbc_exe_manifest.json").write_text(json.dumps(exe_rep, indent=2), encoding="utf-8")

        szip_path = mount / "media" / "_library" / "Shaders.zip"
        if scan_shaders_zip and szip_path.is_file():
            zip_rep = dxbc_inspect.scan_shaders_zip(szip_path)
            assets["shaders_zip"] = {
                "shader_count": zip_rep["shader_count"],
                "error_count": zip_rep["error_count"],
                "ext_counts": zip_rep["ext_counts"],
                "stage_counts": zip_rep["stage_counts"],
            }
            if out_dir is not None:
                out_dir.mkdir(parents=True, exist_ok=True)
                (out_dir / "dxbc_shaders_zip_manifest.json").write_text(json.dumps(zip_rep, indent=2), encoding="utf-8")

        pzip_path = mount / "media" / "PostEffects.zip"
        if pzip_path.is_file():
            lut_rep = swatchbin_lut.scan_posteffects_luts(pzip_path)
            assets["swatchbin_luts"] = {
                "lut_count": lut_rep["lut_count"],
                "names": [e["source"] for e in lut_rep["luts"]],
            }
            if out_dir is not None:
                out_dir.mkdir(parents=True, exist_ok=True)
                (out_dir / "swatchbin_luts_manifest.json").write_text(json.dumps(lut_rep, indent=2), encoding="utf-8")

        result["xb1_assets"] = assets

    gates_ok = st1["passed"] and st2["passed"] and (result.get("st3", {}).get("passed", True))
    result["overall_passed"] = bool(gates_ok)

    if out_dir is not None:
        out_dir.mkdir(parents=True, exist_ok=True)
        (out_dir / "xb1_static_parity_report.json").write_text(json.dumps(result, indent=2), encoding="utf-8")

    return result


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--repo-root", type=Path, default=REPO_ROOT, help="Path to shift-engine repository root")
    ap.add_argument("--xb1-mount", type=Path, default=None, help="Path to extracted Spire 1.0.0.6 Mount directory")
    ap.add_argument("--out-dir", type=Path, default=None, help="Scratch directory for JSON reports")
    ap.add_argument("--scan-shaders-zip", action="store_true", help="Also scan all Shaders.zip material shaders")
    ap.add_argument("--no-fail-exit", action="store_true", help="Exit 0 even when baseline gates are RED")
    args = ap.parse_args(argv)

    rep = run_all_static_parity(
        repo_root=args.repo_root,
        xb1_mount=args.xb1_mount,
        out_dir=args.out_dir,
        scan_shaders_zip=args.scan_shaders_zip,
    )
    print(json.dumps(rep, indent=2))
    if args.no_fail_exit:
        return 0
    return 0 if rep["overall_passed"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
