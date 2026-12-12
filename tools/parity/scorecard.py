#!/usr/bin/env python3
"""SPVA Master Parity Scorecard & Interactive HTML Visual Diff Dashboard.

Aggregates Pillars 1–6 into `parity/<game>/scorecard.json` and renders
`.local/truth/<game>/reports/latest/index.html`.

Enforces:
  - Pillar 2 Executable Subsystem Behavioral Contracts (`[[contract]]` entries in
    `parity/<game>/code_map.toml`), machine-verifying `engine_file`, comment-stripped
    `engine_symbol`, `ctest_target` in `tests/CMakeLists.txt`, and latest CTest log.
    Retains legacy `[[function]]` entries as metadata/fallback for backward compat.
  - Independent Pillar 3 Physics (`>= 92%`) and Gameplay (`>= 99%`) gating so high
    Gameplay scores never mask Physics divergence.
  - Recalibrated Pillar 4 (MS-SSIM, CIELAB ΔE00, p05 tile MS-SSIM), Pillar 5 (mean/min
    SSIM + mandatory measured anchor boxes), and Pillar 6 (LUFS, envelope_corr, 10-octave
    band delta, spectral centroid error, min score) release gates from `parity/games.toml`.

Usage:
  python tools/parity/scorecard.py --game fh1
  python tools/parity/scorecard.py --game fh1 --refresh-p1
  python tools/parity/scorecard.py --game fh1 --check-gates
  python tools/parity/scorecard.py --self-test
"""
from __future__ import annotations

import argparse
import html
import json
import os
import re
import subprocess
import sys
import tempfile
import tomllib
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[2]
GAMES_TOML = ROOT / "parity" / "games.toml"
sys.path.insert(0, str(Path(__file__).resolve().parent))
import live_evidence as evidence
from xpad_inputs import number, parse_json
from re_build import export_dir

_HEX_ADDR_RE = re.compile(r"^0x[0-9a-fA-F]{8}$")
_FINDING_ADDR_RE = re.compile(r"(?:sub_|0x)(82[0-9a-fA-F]{6})\b")
_AUTO_SYMBOL_PREFIXES = (
    "Function_",
    "thunk_Function_",
    "FUN_",
    "sub_",
    "__save",
    "__rest",
    "LAB_",
    "DAT_",
)


def expand_path(raw: str) -> Path:
    return Path(os.path.expandvars(raw)).expanduser()


def load_json_if(path: Path) -> dict[str, Any] | None:
    if not path.is_file():
        return None
    try:
        doc = parse_json(path.read_bytes())
        return doc if isinstance(doc, dict) else None
    except Exception:
        return None


def _strip_cpp_comments(src: str) -> str:
    """Strip C/C++/GLSL `//` and `/* ... */` comments while preserving string literals."""
    out: list[str] = []
    i = 0
    n = len(src)
    while i < n:
        ch = src[i]
        if ch in ('"', "'"):
            q = ch
            j = i + 1
            while j < n:
                if src[j] == "\\" and j + 1 < n:
                    j += 2
                elif src[j] == q:
                    j += 1
                    break
                else:
                    j += 1
            out.append(src[i:j])
            i = j
            continue
        if ch == "/" and i + 1 < n and src[i + 1] == "/":
            i += 2
            while i < n and src[i] != "\n":
                i += 1
            out.append(" ")
            continue
        if ch == "/" and i + 1 < n and src[i + 1] == "*":
            i += 2
            while i + 1 < n and not (src[i] == "*" and src[i + 1] == "/"):
                if src[i] == "\n":
                    out.append("\n")
                i += 1
            i = min(n, i + 2)
            out.append(" ")
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def _symbol_exists_in_code(symbol: str, code_no_comments: str) -> bool:
    """Verify `symbol` appears as a real identifier/qualified name in comment-stripped source."""
    sym = symbol.strip()
    if not sym:
        return False
    # Exact regex match with identifier boundaries.
    if re.search(rf"(?<![A-Za-z0-9_]){re.escape(sym)}(?![A-Za-z0-9_])", code_no_comments):
        return True
    # Allow `ns::Class::method` to match `Class::method` inside `namespace ns { ... }`.
    if "::" in sym:
        parts = sym.split("::")
        if len(parts) >= 3:
            tail2 = "::".join(parts[-2:])
            if re.search(rf"(?<![A-Za-z0-9_]){re.escape(tail2)}(?![A-Za-z0-9_])", code_no_comments):
                return True
    return False


def _load_ctest_targets(base_root: Path = ROOT) -> set[str]:
    """Parse all registered CTest target names from `tests/CMakeLists.txt` (including foreach blocks)."""
    cmake_path = base_root / "tests" / "CMakeLists.txt"
    if not cmake_path.is_file():
        return set()
    txt = cmake_path.read_text(encoding="utf-8", errors="ignore")
    # Strip `#` comments line-by-line.
    clean_lines = [ln.split("#", 1)[0] for ln in txt.splitlines()]
    clean = "\n".join(clean_lines)

    targets: set[str] = set()
    for m in re.finditer(r"\badd_test\s*\(\s*NAME\s+([A-Za-z0-9_.-]+)", clean):
        targets.add(m.group(1))

    # Expand simple `foreach(var item1 item2 ...)` blocks containing `add_test(NAME ${var} ...)`.
    for fm in re.finditer(r"\bforeach\s*\(\s*([A-Za-z_]\w*)\s+([^)]+)\)(.*?)\bendforeach\s*\(", clean, re.S | re.I):
        var = fm.group(1)
        items = fm.group(2).split()
        body = fm.group(3)
        if re.search(rf"\badd_test\s*\(\s*NAME\s+\$\{{{re.escape(var)}\}}", body):
            for it in items:
                if not it.startswith("$") and it not in ("IN", "LISTS", "ITEMS"):
                    targets.add(it)
    return targets


def _load_latest_ctest_results(base_root: Path = ROOT) -> tuple[dict[str, str], str | None]:
    """Read the newest `LastTest.log` from `build/` or `out/windows-x64/` if present.

    Returns `(results_map, log_rel_path)` where each entry maps `test_name -> 'passed' | 'failed' | 'skipped'`.
    """
    candidates = [
        base_root / "build" / "Testing" / "Temporary" / "LastTest.log",
        base_root / "out" / "windows-x64" / "Testing" / "Temporary" / "LastTest.log",
    ]
    existing = [p for p in candidates if p.is_file()]
    if not existing:
        return {}, None
    newest = max(existing, key=lambda p: p.stat().st_mtime)
    text = newest.read_text(encoding="utf-8", errors="ignore")

    results: dict[str, str] = {}
    # Split blocks at `N/M Testing: <name>`
    parts = re.split(r"(?m)^\s*\d+/\d+\s+Testing:\s+", text)
    for chunk in parts[1:]:
        first_nl = chunk.find("\n")
        if first_nl == -1:
            continue
        tname = chunk[:first_nl].strip()
        if not tname:
            continue
        if "Test Passed." in chunk:
            results[tname] = "passed"
        elif "Test Skipped." in chunk or "Skipped" in chunk:
            results[tname] = "skipped"
        elif "Test Failed." in chunk or "***Failed" in chunk or "***Timeout" in chunk:
            results[tname] = "failed"
    try:
        rel = newest.relative_to(base_root).as_posix()
    except ValueError:
        rel = str(newest)
    return results, rel


def _is_genuine_symbol_name(name: str) -> bool:
    if not name:
        return False
    return not name.startswith(_AUTO_SYMBOL_PREFIXES)


def _collect_symbol_inventory(game: str, cfg: dict[str, Any], base_root: Path = ROOT) -> dict[str, Any]:
    """Gather retail function inventory metadata from Ghidra + oracle repo findings."""
    code_dir = base_root / ".local" / "truth" / game / "code"
    decomp_files: list[Path] = []
    programs = ("tu2",) if game == "fh2" else ("base", "tu4") if game == "fh1" else ()
    roots = {program: export_dir(code_dir, program) for program in programs} or {"legacy": code_dir}
    for cand_dir in {base / "decomp" for base in roots.values()}:
        if cand_dir.is_dir():
            decomp_files.extend(cand_dir.rglob("*.c"))

    ghidra_total_funcs = 0
    ghidra_named_funcs = 0
    symbol_addrs_base: set[str] = set()
    symbol_addrs_tu4: set[str] = set()

    sym_sources = [(program, base / "symbols.json") for program, base in roots.items()]
    seen_sym_files = 0
    for tag, sp in sym_sources:
        if not sp.is_file():
            continue
        try:
            sj = json.loads(sp.read_text(encoding="utf-8"))
        except Exception:
            continue
        seen_sym_files += 1
        funcs = sj.get("functions", [])
        ghidra_total_funcs = max(ghidra_total_funcs, int(sj.get("count", len(funcs))))
        genuine = 0
        for f in funcs:
            addr_raw = str(f.get("addr", "")).lower().removeprefix("0x")
            if len(addr_raw) == 8:
                norm = f"0x{addr_raw}"
                if tag == "tu4":
                    symbol_addrs_tu4.add(norm)
                else:
                    symbol_addrs_base.add(norm)
            nm = str(f.get("name", ""))
            if _is_genuine_symbol_name(nm):
                genuine += 1
        ghidra_named_funcs = max(ghidra_named_funcs, genuine)

    findings_addrs: set[str] = set()
    mod_symbol_addrs: set[str] = set()
    oracle_repo_raw = cfg.get("oracle_repo", "")
    if oracle_repo_raw:
        oracle_repo = expand_path(oracle_repo_raw)
        fdir = oracle_repo / "site" / "findings"
        if fdir.is_dir():
            for fp in sorted(fdir.glob("*.toml")):
                try:
                    fd = tomllib.loads(fp.read_text(encoding="utf-8"))
                except Exception:
                    continue
                for rec in fd.get("finding", []):
                    for field in ("base", "v4"):
                        val = str(rec.get(field, ""))
                        for m in _FINDING_ADDR_RE.finditer(val):
                            addr_int = int(m.group(1), 16)
                            if 0x823D0000 <= addr_int <= 0x83260000:
                                findings_addrs.add(f"0x{m.group(1).lower()}")

        sym_toml = oracle_repo / "config" / "mod" / f"{game}-symbols.toml"
        if sym_toml.is_file():
            try:
                st = tomllib.loads(sym_toml.read_text(encoding="utf-8"))
                for _k, v in st.get("symbols", {}).items():
                    if isinstance(v, int):
                        mod_symbol_addrs.add(f"0x{v:08x}")
                    elif isinstance(v, str) and _HEX_ADDR_RE.match(v.strip()):
                        mod_symbol_addrs.add(v.strip().lower())
            except Exception:
                pass

    recorded_union = findings_addrs | mod_symbol_addrs
    return {
        "decomp_files": len(decomp_files),
        "ghidra_total_funcs": ghidra_total_funcs,
        "ghidra_named_funcs": ghidra_named_funcs,
        "findings_func_addrs": len(findings_addrs),
        "mod_symbols_count": len(mod_symbol_addrs),
        "recorded_union_count": len(recorded_union),
        "symbol_addrs_base": symbol_addrs_base,
        "symbol_addrs_tu4": symbol_addrs_tu4,
    }


def compute_code_trace(game: str, cfg: dict[str, Any], base_root: Path = ROOT) -> dict[str, Any]:
    """Pillar 2: verify Executable Subsystem Behavioral Contracts (`[[contract]]`) in `code_map.toml`.

    Falls back to legacy `[[function]]` scoring only if a game's `code_map.toml` has no `[[contract]]` entries.
    """
    inv = _collect_symbol_inventory(game, cfg, base_root=base_root)
    code_map_path = base_root / "parity" / game / "code_map.toml"
    inventory_denominator = max(inv["recorded_union_count"], inv["ghidra_named_funcs"])

    if not code_map_path.is_file():
        return {
            "status": "not_seeded",
            "mode": "contracts",
            "score_pct": 0.0,
            "contracts_total": 0,
            "verified": 0,
            "partial": 0,
            "missing": 0,
            "invalid_entries": [],
            "downgraded_entries": [],
            "inventory_denominator": inventory_denominator,
            "findings_func_addrs": inv["findings_func_addrs"],
            "mod_symbols_count": inv["mod_symbols_count"],
            "decomp_files": inv["decomp_files"],
            "ghidra_total_funcs": inv["ghidra_total_funcs"],
            "ghidra_named_funcs": inv["ghidra_named_funcs"],
        }

    data = tomllib.loads(code_map_path.read_text(encoding="utf-8"))
    contracts = data.get("contract", [])
    legacy_funcs = data.get("function", [])

    if contracts:
        ctest_targets = _load_ctest_targets(base_root=base_root)
        ctest_results, ctest_log = _load_latest_ctest_results(base_root=base_root)
        stripped_cache: dict[Path, str] = {}

        verified = 0
        partial = 0
        missing = 0
        invalid_entries: list[dict[str, Any]] = []
        downgraded_entries: list[dict[str, Any]] = []
        seen_ids: set[str] = set()
        subsystems: dict[str, dict[str, int]] = {}

        for idx, c in enumerate(contracts):
            cid = str(c.get("id", f"contract_{idx}")).strip()
            sub = str(c.get("subsystem", "general")).strip()
            eng_file = str(c.get("engine_file", "")).strip()
            eng_sym = str(c.get("engine_symbol", "")).strip()
            ctest = str(c.get("ctest_target", "")).strip()
            status = str(c.get("status", "missing")).strip().lower()
            base_addr = str(c.get("base_addr", "")).strip()
            tu_addr = str(c.get("tu_addr", "")).strip()

            sub_bucket = subsystems.setdefault(sub, {"total": 0, "verified": 0, "partial": 0, "missing": 0, "invalid": 0})
            sub_bucket["total"] += 1

            reasons: list[str] = []
            if cid in seen_ids:
                reasons.append(f"duplicate_contract_id:{cid}")
            seen_ids.add(cid)
            if status not in ("verified", "partial", "missing"):
                reasons.append(f"bad_status:{status}")
            if base_addr and not _HEX_ADDR_RE.match(base_addr):
                reasons.append(f"bad_base_addr:{base_addr}")
            if tu_addr and not _HEX_ADDR_RE.match(tu_addr):
                reasons.append(f"bad_tu_addr:{tu_addr}")

            if status == "missing" and not reasons:
                missing += 1
                sub_bucket["missing"] += 1
                continue

            fpath = base_root / eng_file if eng_file else None
            if not eng_file or fpath is None or not fpath.is_file():
                reasons.append(f"missing_engine_file:{eng_file or '<empty>'}")
            else:
                if fpath not in stripped_cache:
                    stripped_cache[fpath] = _strip_cpp_comments(fpath.read_text(encoding="utf-8", errors="ignore"))
                if not eng_sym or not _symbol_exists_in_code(eng_sym, stripped_cache[fpath]):
                    reasons.append(f"missing_engine_symbol:{eng_sym or '<empty>'}")

            if reasons:
                invalid_entries.append({"id": cid, "subsystem": sub, "reasons": reasons})
                sub_bucket["invalid"] += 1
                continue

            # Machine-verify `ctest_target` in tests/CMakeLists.txt and latest LastTest.log (if present).
            ctest_registered = bool(ctest and ctest in ctest_targets)
            ctest_state = ctest_results.get(ctest) if ctest else None
            ctest_failed = ctest_state == "failed"

            if status == "verified":
                if ctest_registered and not ctest_failed:
                    verified += 1
                    sub_bucket["verified"] += 1
                else:
                    partial += 1
                    sub_bucket["partial"] += 1
                    dg_reason = (
                        f"ctest_failed:{ctest}"
                        if ctest_failed
                        else f"missing_ctest_target:{ctest or '<empty>'}"
                    )
                    downgraded_entries.append({"id": cid, "subsystem": sub, "declared": "verified", "effective": "partial", "reason": dg_reason})
            else:
                partial += 1
                sub_bucket["partial"] += 1

        denom = len(contracts)
        score_pct = round(100.0 * (verified + 0.5 * partial) / denom, 2) if denom > 0 else 0.0
        return {
            "status": "measured",
            "mode": "executable_subsystem_contracts",
            "score_pct": score_pct,
            "contracts_total": denom,
            "valid_mapped": verified + partial + missing,
            "mapped": denom,
            "verified": verified,
            "partial": partial,
            "missing": missing,
            "invalid_entries": invalid_entries,
            "downgraded_entries": downgraded_entries,
            "ctest_targets_registered": len(ctest_targets),
            "ctest_log": ctest_log,
            "subsystems": subsystems,
            "legacy_functions_mapped": len(legacy_funcs),
            "inventory_denominator": denom,
            "findings_func_addrs": inv["findings_func_addrs"],
            "mod_symbols_count": inv["mod_symbols_count"],
            "decomp_files": inv["decomp_files"],
            "ghidra_total_funcs": inv["ghidra_total_funcs"],
            "ghidra_named_funcs": inv["ghidra_named_funcs"],
        }

    # Legacy fallback: `[[function]]` entries only.
    valid_entries: list[dict[str, Any]] = []
    invalid_entries = []
    verified_in_ghidra = 0
    for idx, e in enumerate(legacy_funcs):
        sym = str(e.get("retail_symbol", f"entry_{idx}"))
        base_addr = str(e.get("base_addr", "")).strip()
        tu_addr = str(e.get("tu_addr", "")).strip()
        eng_file = str(e.get("engine_file", "")).strip()

        reasons = []
        has_valid_base = bool(base_addr and _HEX_ADDR_RE.match(base_addr))
        has_valid_tu = bool(tu_addr and _HEX_ADDR_RE.match(tu_addr))
        if not (has_valid_base or has_valid_tu):
            reasons.append("missing_or_invalid_hex_addr")
        if base_addr and not has_valid_base:
            reasons.append(f"bad_base_addr:{base_addr}")
        if tu_addr and not has_valid_tu:
            reasons.append(f"bad_tu_addr:{tu_addr}")
        if not eng_file or not (base_root / eng_file).is_file():
            reasons.append(f"missing_engine_file:{eng_file or '<empty>'}")
        if reasons:
            invalid_entries.append({"retail_symbol": sym, "reasons": reasons})
            continue
        if (has_valid_base and base_addr.lower() in inv["symbol_addrs_base"]) or (
            has_valid_tu and tu_addr.lower() in inv["symbol_addrs_tu4"]
        ):
            verified_in_ghidra += 1
        valid_entries.append(e)

    verified = sum(1 for e in valid_entries if e.get("status") in ("verified_1to1", "enhanced"))
    partial = sum(1 for e in valid_entries if e.get("status") == "partial")
    missing = sum(1 for e in valid_entries if e.get("status") == "missing")
    denom = max(inventory_denominator, len(valid_entries))
    score_pct = round(100.0 * (verified + 0.5 * partial) / denom, 2) if denom > 0 else 0.0
    return {
        "status": "measured" if denom > 0 else "not_seeded",
        "mode": "legacy_functions",
        "score_pct": score_pct,
        "mapped": len(legacy_funcs),
        "valid_mapped": len(valid_entries),
        "verified": verified,
        "partial": partial,
        "missing": missing,
        "addr_verified_in_ghidra": verified_in_ghidra,
        "invalid_entries": invalid_entries,
        "downgraded_entries": [],
        "inventory_denominator": denom,
        "findings_func_addrs": inv["findings_func_addrs"],
        "mod_symbols_count": inv["mod_symbols_count"],
        "decomp_files": inv["decomp_files"],
        "ghidra_total_funcs": inv["ghidra_total_funcs"],
        "ghidra_named_funcs": inv["ghidra_named_funcs"],
    }


def evaluate_pillar_gate(pillar_key: str, pillar: dict[str, Any], gates: dict[str, Any], *, strict=False) -> tuple[bool | None, str]:
    """Evaluate `[gates]` from parity/games.toml for one pillar. Returns `(gate_passed, detail)`."""
    if pillar.get("status") != "measured" or pillar.get("score_pct") is None:
        return None, "pending_oracle"

    if strict:
        required = {
            "p3_physics_gameplay": ("physics_score_pct", "gameplay_score_pct"),
            "p4_visual_render": ("mean_ms_ssim", "mean_delta_e00", "mean_p05_tile_ms_ssim"),
            "p5_ui_ux": ("mean_ssim", "min_ssim", "median_anchor_px"),
            "p6_audio_mix": ("max_lufs_delta_db", "min_envelope_corr", "max_oct_band_delta_db",
                             "max_centroid_rel_err_pct"),
        }
        fields = ("score_pct",) + required.get(pillar_key, ())
        for key in fields:
            maximum = 1 if "ssim" in key or "corr" in key else 100 if "score_pct" in key else 1e100
            if not number(pillar.get(key)) or not 0 <= pillar[key] <= maximum:
                return False, f"missing or invalid {key}"
        if pillar_key in ("p4_visual_render", "p5_ui_ux", "p6_audio_mix") and pillar.get("passed") is not True:
            return False, "missing or failed measurement"
        if pillar_key == "p5_ui_ux" and pillar.get("anchor_measured") is not True:
            return False, "UI anchors not measured"
    score = float(pillar["score_pct"])
    if pillar_key == "p1_coverage":
        req = float(gates.get("p1_coverage", 100.0))
        ok = score >= req
        return ok, f"{score:.2f}% >= {req:.1f}%"

    if pillar_key == "p2_code_trace":
        req = float(gates.get("p2_code_trace", 95.0))
        invalids = len(pillar.get("invalid_entries", []))
        downgraded = len(pillar.get("downgraded_entries", []))
        ok = score >= req and invalids == 0
        return ok, f"{score:.2f}% >= {req:.1f}% (invalid={invalids}, downgraded={downgraded})"

    if pillar_key == "p3_physics_gameplay":
        # Gate P3 Physics and P3 Gameplay INDEPENDENTLY — never allow high Gameplay to hide failing Physics!
        req_phys = float(gates.get("p3_physics", 92.0))
        req_game = float(gates.get("p3_gameplay", 99.0))
        phys_val = pillar.get("physics_score_pct")
        game_val = pillar.get("gameplay_score_pct")
        phys_ok = phys_val is not None and float(phys_val) >= req_phys
        game_ok = game_val is not None and float(game_val) >= req_game
        p_txt = f"{float(phys_val):.2f}%>={req_phys:.1f}%" if phys_val is not None else f"pending>={req_phys:.1f}%"
        g_txt = f"{float(game_val):.2f}%>={req_game:.1f}%" if game_val is not None else f"pending>={req_game:.1f}%"
        return (phys_ok and game_ok), f"physics({p_txt}), gameplay({g_txt})"

    if pillar_key == "p4_visual_render":
        req_ms = float(gates.get("p4_visual_ms_ssim", gates.get("p4_visual_ssim", 0.88)))
        req_de = float(gates.get("p4_visual_delta_e00", 4.0))
        req_p05 = float(gates.get("p4_visual_p05_tile", 0.65))
        ms_ssim = float(pillar.get("mean_ms_ssim", pillar.get("mean_ssim", score / 100.0)))
        de00 = pillar.get("mean_delta_e00")
        p05 = pillar.get("mean_p05_tile_ms_ssim", pillar.get("mean_p05_window_ssim"))
        de_ok = de00 is None or float(de00) <= req_de
        p05_ok = p05 is None or float(p05) >= req_p05
        ok = ms_ssim >= req_ms and de_ok and p05_ok and bool(pillar.get("passed", True))
        de_s = f"{float(de00):.2f}<={req_de:.1f}" if de00 is not None else "n/a"
        p05_s = f"{float(p05):.3f}>={req_p05:.2f}" if p05 is not None else "n/a"
        return ok, f"ms_ssim={ms_ssim:.4f}>={req_ms:.2f}, dE00={de_s}, p05_tile={p05_s}"

    if pillar_key == "p5_ui_ux":
        req_mean = float(gates.get("p5_ui_mean_ssim", 0.98))
        req_min = float(gates.get("p5_ui_min_ssim", 0.95))
        req_anch = float(gates.get("p5_ui_median_anchor_px", 2.0))
        mean_ssim = float(pillar.get("mean_ssim", score / 100.0))
        min_ssim = float(pillar.get("min_ssim", mean_ssim))
        med_anch = pillar.get("median_anchor_px")
        anch_measured = pillar.get("anchor_measured")
        if anch_measured is False or med_anch is None:
            anch_ok = False
            anch_s = f"unmeasured<={req_anch:.1f}px"
        else:
            anch_ok = float(med_anch) <= req_anch
            anch_s = f"{float(med_anch):.2f}px<={req_anch:.1f}px"
        ok = mean_ssim >= req_mean and min_ssim >= req_min and anch_ok and bool(pillar.get("passed", True))
        return ok, f"mean={mean_ssim:.4f}>={req_mean:.2f}, min={min_ssim:.4f}>={req_min:.2f}, anchor={anch_s}"

    if pillar_key == "p6_audio_mix":
        req_lufs = float(gates.get("p6_audio_lufs_delta_db", 1.5))
        req_env = float(gates.get("p6_audio_envelope_corr", 0.85))
        req_oct = float(gates.get("p6_audio_max_oct_band_db", 3.0))
        req_cent = float(gates.get("p6_audio_centroid_err_pct", 15.0))
        req_score = float(gates.get("p6_audio_min_score", 90.0))
        max_lufs = float(pillar.get("max_lufs_delta_db", 0.0))
        min_env = pillar.get("min_envelope_corr")
        max_oct = pillar.get("max_oct_band_delta_db")
        max_cent = pillar.get("max_centroid_rel_err_pct")
        env_ok = min_env is None or float(min_env) >= req_env
        oct_ok = max_oct is None or float(max_oct) <= req_oct
        cent_ok = max_cent is None or float(max_cent) <= req_cent
        ok = (
            max_lufs <= req_lufs
            and env_ok
            and oct_ok
            and cent_ok
            and score >= req_score
            and bool(pillar.get("passed", True))
        )
        parts = [f"lufs={max_lufs:.2f}dB<={req_lufs:.1f}dB", f"score={score:.1f}%>={req_score:.0f}%"]
        if min_env is not None:
            parts.append(f"env={float(min_env):.3f}>={req_env:.2f}")
        if max_oct is not None:
            parts.append(f"oct={float(max_oct):.2f}dB<={req_oct:.1f}dB")
        if max_cent is not None:
            parts.append(f"cent={float(max_cent):.1f}%<={req_cent:.0f}%")
        return ok, ", ".join(parts)

    return None, "unknown_pillar"


def _load_strict_parity_floors() -> dict[str, float]:
    return evidence.strict_floors(ROOT / "config/parity-guardrails.json")


def _slice_strict_passed(s: dict[str, Any], floors: dict[str, float]) -> bool:
    """A recorded success alone cannot substitute for all five raw gate measurements."""
    return evidence.metrics_pass(s, floors)


def evaluate_tiers(
    game: str,
    pillars: dict[str, Any],
    raw_archival_pct: float,
    tiers_cfg: dict[str, Any],
    ftue_smoke: dict[str, Any] | None,
    flicker: dict[str, Any] | None,
    asset_audit: dict[str, Any] | None,
    audio_raw: dict[str, Any] | None,
    ui_raw: dict[str, Any] | None,
    live_slices: dict[str, Any] | None = None,
    live_args: argparse.Namespace | None = None,
) -> dict[str, Any]:
    """Lexicographic Tier-0 / Tier-1 / Tier-2 gating preventing vanity scores on unplayable builds."""
    tier0_reasons: list[str] = []
    tier1_reasons: list[str] = []

    # Tier 0 — Boot & Playability
    if not ftue_smoke or ftue_smoke.get("boot_flow_passed") is not True:
        tier0_reasons.append("boot_flow_unverified_or_failed (no Splash->Title->Loading->Playable smoke)")
    if ftue_smoke and (type(ftue_smoke.get("crashes")) is not int or ftue_smoke["crashes"] != 0):
        tier0_reasons.append(f"live_smoke_crashes={ftue_smoke.get('crashes')}")
    p1 = pillars.get("p1_coverage", {})
    unwired_files = p1.get("staged_unwired_files") or []
    target_prefix = f"games/{game}/"
    target_unwired = [f for f in unwired_files if str(f).replace("\\", "/").startswith(target_prefix)]
    if target_unwired:
        tier0_reasons.append(f"target_staged_unwired_tus={len(target_unwired)}")
    tier0_passed = len(tier0_reasons) == 0

    # Tier 1 — Stability & Integrity (Flicker, Asset Integrity, Live Audio Tap, Real UI4 Tree)
    max_car_flip = float(tiers_cfg.get("tier1_max_car_flip_pct", 0.15))
    max_world_flip = float(tiers_cfg.get("tier1_max_world_flip_pct", 0.30))
    if not flicker:
        tier1_reasons.append("flicker_parity_missing (no 60f temporal burst check)")
    elif flicker.get("passed") is not True or (game == "fh2" and (
        flicker.get("schema") != "shift-engine.flicker-parity.v1"
        or not number(flicker.get("car_roi_flip_rate_pct"))
        or not 0 <= flicker["car_roi_flip_rate_pct"] <= max_car_flip
        or not number(flicker.get("world_roi_flip_rate_pct"))
        or not 0 <= flicker["world_roi_flip_rate_pct"] <= max_world_flip
        or flicker.get("lod_pop_spikes") != 0
        or not number(flicker.get("frame_count")) or flicker["frame_count"] < 60
    )):
        tier1_reasons.append(
            f"flicker_failed (car_flip={flicker.get('car_roi_flip_rate_pct')}%<={max_car_flip}%, "
            f"world_flip={flicker.get('world_roi_flip_rate_pct')}%<={max_world_flip}%, "
            f"spikes={flicker.get('lod_pop_spikes')})"
        )

    min_cars = int(tiers_cfg.get("tier1_min_cars_swept", 24))
    if not asset_audit:
        tier1_reasons.append("asset_audit_missing (no multi-car integrity sweep)")
    else:
        swept = asset_audit.get("cars_swept", asset_audit.get("cars_audited", 0))
        if type(swept) is not int:
            swept = 0
        if swept < min_cars:
            tier1_reasons.append(f"cars_swept={swept}<{min_cars}")
        if asset_audit.get("passed") is not True or (
            game == "fh2" and asset_audit.get("schema") != "shift-engine.asset-audit-sweep.v1"
        ):
            tier1_reasons.append(
                f"asset_audit_failed (overlaps={asset_audit.get('car_upgrade_part_overlap_count')}, "
                f"fallback_tex={asset_audit.get('car_fallback_texture_count')}, "
                f"dropped_world={asset_audit.get('world_textures_dropped_by_cap')}, "
                f"unswizzled={asset_audit.get('world_unswizzled_xds_uploads')})"
            )

    if bool(tiers_cfg.get("tier1_require_live_audio_tap", True)):
        if not audio_raw or audio_raw.get("capture_source") != "live_sdl_tap":
            tier1_reasons.append("audio_not_live_sdl_tap (offline-only audio bypass)")

    if bool(tiers_cfg.get("tier1_require_real_ui4_tree", True)):
        if (game == "fh2" and not ui_raw) or (ui_raw and bool(ui_raw.get("synthetic_ui_anchors", False))):
            tier1_reasons.append("ui_uses_synthetic_anchors")

    tier1_passed = len(tier1_reasons) == 0

    tier0_cap = float(tiers_cfg.get("tier0_cap_pct", 15.0))
    tier1_cap = float(tiers_cfg.get("tier1_cap_pct", 40.0))
    live_slice_pass_rate: float | None = None
    live_slice_smoke_pass_rate: float | None = None
    live_check = None
    if game == "fh2":
        if live_args is None:
            parser = argparse.ArgumentParser(add_help=False)
            evidence.add_paths(parser)
            live_args = parser.parse_args([])
        live_check = evidence.validate_live(live_slices, live_args)
        live_slice_pass_rate = live_check["pass_rate_pct"]
        live_slice_smoke_pass_rate = live_check["smoke_pass_rate_pct"]
        effective_behavioral = 0.5 * raw_archival_pct + 0.5 * live_slice_pass_rate
    elif isinstance(live_slices, dict) and isinstance(live_slices.get("slices"), dict) and len(live_slices["slices"]) > 0:
        floors = _load_strict_parity_floors()
        s_map = live_slices["slices"]
        n_total = len(s_map)
        n_strict = sum(1 for s in s_map.values() if isinstance(s, dict) and _slice_strict_passed(s, floors))
        n_smoke = sum(
            1 for s in s_map.values() if isinstance(s, dict) and bool(s.get("smoke_passed", s.get("passed", False)))
        )
        live_slice_pass_rate = round(100.0 * n_strict / n_total, 2)
        live_slice_smoke_pass_rate = round(100.0 * n_smoke / n_total, 2)
        effective_behavioral = 0.5 * raw_archival_pct + 0.5 * live_slice_pass_rate
    elif isinstance(live_slices, dict) and int(live_slices.get("slices_total", 0)) > 0:
        live_slice_pass_rate = float(live_slices.get("pass_rate_pct", 0.0))
        effective_behavioral = 0.5 * raw_archival_pct + 0.5 * live_slice_pass_rate
    else:
        effective_behavioral = raw_archival_pct

    if not tier0_passed:
        verdict = "UNPLAYABLE"
        headline_pct = min(effective_behavioral, tier0_cap)
    elif not tier1_passed:
        verdict = "BROKEN_STABILITY"
        headline_pct = min(effective_behavioral, tier1_cap)
    elif live_check is not None and not live_check["valid"]:
        verdict = "SMOKE_ONLY (PARITY FAIL — GAPS OPEN)"
        headline_pct = effective_behavioral
    else:
        verdict = "TIER2_ELIGIBLE"
        headline_pct = effective_behavioral

    return {
        "verdict": verdict,
        "live_check": live_check,
        "headline_pct": round(headline_pct, 2),
        "raw_archival_pct": round(raw_archival_pct, 2),
        "live_slice_pass_rate_pct": round(live_slice_pass_rate, 2) if live_slice_pass_rate is not None else None,
        "live_slice_smoke_pass_rate_pct": (
            round(live_slice_smoke_pass_rate, 2) if live_slice_smoke_pass_rate is not None else None
        ),
        "tier0_passed": tier0_passed,
        "tier0_reasons": tier0_reasons,
        "tier1_passed": tier1_passed,
        "tier1_reasons": tier1_reasons,
    }


def render_html(scorecard: dict[str, Any], out_html: Path) -> None:
    out_html.parent.mkdir(parents=True, exist_ok=True)
    pillars = scorecard["pillars"]
    overall = scorecard["overall_measured_pct"]
    archival = scorecard["overall_archival_pct"]
    gates_ok = scorecard["overall_gates_passed"]

    rows = []
    for key, label in [
        ("p1_coverage", "P1 — Asset, Format & Schema Coverage"),
        ("p2_code_trace", "P2 — Executable Subsystem Contracts"),
        ("p3_physics_gameplay", "P3 — Lockstep Physics, Gameplay & Save"),
        ("p4_visual_render", "P4 — Visual & Shader Render Parity"),
        ("p5_ui_ux", "P5 — UI4, UX & BGF Motion Parity"),
        ("p6_audio_mix", "P6 — Audio, Mix & VO Parity"),
    ]:
        p = pillars[key]
        pct = p.get("score_pct")
        st = p.get("status", "pending")
        gp = p.get("gate_passed")
        gdetail = p.get("gate_detail", "")
        bar_w = f"{min(100.0, max(0.0, float(pct))):.1f}%" if pct is not None else "0%"
        color = "#22c55e" if gp is True else "#f59e0b" if (pct or 0) >= 75 else "#ef4444"
        if st != "measured":
            color = "#64748b"
        gate_badge = (
            "<span class='badge pass'>GATE PASS</span>"
            if gp is True
            else "<span class='badge fail'>GATE FAIL</span>"
            if gp is False
            else "<span class='badge'>PENDING</span>"
        )
        val_txt = f"{pct:.2f}%" if pct is not None else "PENDING ORACLE"
        rows.append(
            f"<tr><td><strong>{html.escape(label)}</strong><div class='sub'>{html.escape(gdetail)}</div></td>"
            f"<td><span class='badge {st}'>{html.escape(st)}</span> {gate_badge}</td>"
            f"<td style='width:32%'><div class='bar'><div style='width:{bar_w};background:{color}'></div></div></td>"
            f"<td class='num'>{val_txt}</td></tr>"
        )

    p1_gaps_html = ""
    cov = load_json_if(ROOT / "parity" / scorecard["game"] / "coverage.json")
    if cov:
        missing_ui = [x["scene"] for x in cov["gaps"].get("ui4_scenes_missing", [])]
        missing_fev = cov["gaps"].get("audio_fev_missing", [])
        missing_str = [x["table"] for x in cov["gaps"].get("string_tables_missing", [])]
        missing_db = cov["gaps"].get("db_key_tables_missing", [])
        unwired = cov.get("staged_unwired_files", [])
        p1_gaps_html = (
            "<h2>Pillar 1 — Top Actionable Coverage Gaps</h2>"
            f"<p><strong>Staged/Unwired Library TUs (0% credit, {len(unwired)}):</strong> <code>{html.escape(', '.join(unwired[:20]) or 'none')}</code></p>"
            f"<p><strong>Missing Key DB Tables ({len(missing_db)}):</strong> <code>{html.escape(', '.join(missing_db[:30]) or 'none')}</code></p>"
            f"<p><strong>Unreferenced Reachable UI4 Scenes ({len(missing_ui)}):</strong> <code>{html.escape(', '.join(missing_ui[:30]) or 'none')}</code></p>"
            f"<p><strong>Unreferenced String Tables ({len(missing_str)}):</strong> <code>{html.escape(', '.join(missing_str[:30]) or 'none')}</code></p>"
            f"<p><strong>Unreferenced Core/EN Audio .fev Banks ({len(missing_fev)}):</strong> <code>{html.escape(', '.join(missing_fev[:30]) or 'none')}</code></p>"
        )

    p2 = pillars["p2_code_trace"]
    tier_info = scorecard.get("tiers", {})
    verdict = tier_info.get("verdict", "UNPLAYABLE")
    headline = float(tier_info.get("headline_pct", archival))
    gate_summary_color = "#22c55e" if (gates_ok and verdict == "TIER2_ELIGIBLE") else "#ef4444"
    gate_summary_text = f"{verdict} ({headline:.1f}%)"
    p2_card_val = f"{p2.get('verified', 0)}v + {p2.get('partial', 0)}p / {p2.get('contracts_total', p2.get('inventory_denominator', 0))}"

    tier_block = ""
    if tier_info:
        t0 = "PASS" if tier_info.get("tier0_passed") else "FAIL: " + "; ".join(tier_info.get("tier0_reasons", []))
        t1 = "PASS" if tier_info.get("tier1_passed") else "FAIL: " + "; ".join(tier_info.get("tier1_reasons", []))
        tier_block = (
            "<h2>Lexicographic Playability &amp; Stability Tiers</h2>"
            f"<p><strong>Tier 0 (Boot &amp; Playability):</strong> <code>{html.escape(t0)}</code></p>"
            f"<p><strong>Tier 1 (Stability &amp; Integrity):</strong> <code>{html.escape(t1)}</code></p>"
        )

    doc = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><title>SPVA Parity Dashboard — {html.escape(scorecard['game'].upper())}</title>
<style>
body {{ font-family: system-ui, -apple-system, sans-serif; background:#0b0f17; color:#e2e8f0; margin:32px auto; max-width:1120px; padding:0 20px; }}
h1, h2 {{ color:#f8fafc; }}
.kpi {{ display:grid; grid-template-columns:repeat(4,1fr); gap:16px; margin:20px 0 28px; }}
.card {{ background:#131b29; border:1px solid #243047; border-radius:10px; padding:18px; }}
.card .big {{ font-size:28px; font-weight:700; margin-top:6px; }}
.sub {{ font-size:12px; color:#94a3b8; margin-top:3px; }}
table {{ width:100%; border-collapse:collapse; background:#131b29; border:1px solid #243047; border-radius:10px; overflow:hidden; }}
td, th {{ padding:12px 14px; border-bottom:1px solid #1e293b; text-align:left; }}
.num {{ text-align:right; font-variant-numeric:tabular-nums; font-weight:600; }}
.bar {{ height:12px; background:#1e293b; border-radius:6px; overflow:hidden; }}
.bar > div {{ height:100%; border-radius:6px; }}
.badge {{ padding:3px 8px; border-radius:99px; font-size:11px; text-transform:uppercase; background:#1e293b; color:#94a3b8; }}
.badge.measured {{ background:#1e3a8a; color:#93c5fd; }}
.badge.pass {{ background:#14532d; color:#86efac; }}
.badge.fail {{ background:#7f1d1d; color:#fca5a5; }}
code {{ background:#1e293b; padding:2px 6px; border-radius:4px; font-size:12px; color:#cbd5e1; }}
</style></head><body>
<h1>Shift Parity Verification Architecture — {html.escape(scorecard['name'])}</h1>
<p>Generated {html.escape(scorecard['generated_at'])} · Oracle: <code>{html.escape(scorecard['oracle_kind'])}</code></p>
<div class="kpi">
  <div class="card"><div>Playability-Gated Headline</div><div class="big" style="color:{gate_summary_color}">{headline:.2f}%</div><div class="sub">Raw 6-pillar: {archival:.2f}%</div></div>
  <div class="card"><div>Measured Pillars Average</div><div class="big">{overall:.2f}%</div></div>
  <div class="card"><div>P2 Subsystem Contracts</div><div class="big">{p2_card_val}</div><div class="sub">{p2.get('missing', 0)} missing · inv {p2.get('inventory_coverage_pct', 0.0):.2f}%</div></div>
  <div class="card"><div>Build Verdict</div><div class="big" style="color:{gate_summary_color};font-size:20px">{gate_summary_text}</div></div>
</div>
{tier_block}
<table>
  <thead><tr><th>Pillar</th><th>Status &amp; Gate</th><th>Progress</th><th class="num">Score</th></tr></thead>
  <tbody>{''.join(rows)}</tbody>
</table>
{p1_gaps_html}
</body></html>"""
    out_html.write_text(doc, encoding="utf-8")


def run_self_test() -> int:
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        (tmp / "libs" / "demo").mkdir(parents=True)
        (tmp / "tests").mkdir(parents=True)
        (tmp / "parity" / "demo").mkdir(parents=True)
        (tmp / "build" / "Testing" / "Temporary").mkdir(parents=True)

        (tmp / "libs" / "demo" / "engine.cpp").write_text(
            """
            // void CommentOnlySymbol() {}
            namespace demo {
            void RealVerifiedFn() {}
            void FailingTestFn() {}
            void UntestedFn() {}
            }
            """,
            encoding="utf-8",
        )
        (tmp / "tests" / "CMakeLists.txt").write_text(
            """
            add_test(NAME ok_test COMMAND ok_test)
            add_test(NAME fail_test COMMAND fail_test)
            foreach(t loop_test_a loop_test_b)
              add_test(NAME ${t} COMMAND ${t})
            endforeach()
            """,
            encoding="utf-8",
        )
        (tmp / "build" / "Testing" / "Temporary" / "LastTest.log").write_text(
            """
            1/2 Testing: ok_test
            Test Passed.
            2/2 Testing: fail_test
            Test Failed.
            """,
            encoding="utf-8",
        )
        (tmp / "parity" / "demo" / "code_map.toml").write_text(
            """
            [[contract]]
            id = "c.ok"
            subsystem = "core"
            engine_file = "libs/demo/engine.cpp"
            engine_symbol = "RealVerifiedFn"
            ctest_target = "ok_test"
            status = "verified"

            [[contract]]
            id = "c.loop"
            subsystem = "core"
            engine_file = "libs/demo/engine.cpp"
            engine_symbol = "RealVerifiedFn"
            ctest_target = "loop_test_a"
            status = "verified"

            [[contract]]
            id = "c.failed_ctest"
            subsystem = "core"
            engine_file = "libs/demo/engine.cpp"
            engine_symbol = "FailingTestFn"
            ctest_target = "fail_test"
            status = "verified"

            [[contract]]
            id = "c.missing_ctest"
            subsystem = "core"
            engine_file = "libs/demo/engine.cpp"
            engine_symbol = "UntestedFn"
            ctest_target = "nonexistent_test"
            status = "verified"

            [[contract]]
            id = "c.comment_forged"
            subsystem = "core"
            engine_file = "libs/demo/engine.cpp"
            engine_symbol = "CommentOnlySymbol"
            ctest_target = "ok_test"
            status = "verified"

            [[contract]]
            id = "c.missing_feature"
            subsystem = "core"
            engine_file = ""
            engine_symbol = ""
            ctest_target = ""
            status = "missing"
            """,
            encoding="utf-8",
        )

        p2_res = compute_code_trace("demo", {"oracle_repo": ""}, base_root=tmp)
        assert p2_res["contracts_total"] == 6, p2_res
        assert p2_res["verified"] == 2, p2_res
        assert p2_res["partial"] == 2, p2_res  # c.failed_ctest + c.missing_ctest downgraded!
        assert p2_res["missing"] == 1, p2_res
        assert len(p2_res["invalid_entries"]) == 1 and p2_res["invalid_entries"][0]["id"] == "c.comment_forged", p2_res
        assert len(p2_res["downgraded_entries"]) == 2, p2_res
        assert p2_res["score_pct"] == 50.0, p2_res  # (2 + 0.5*2) / 6 = 50.0%

    # Gate checks using real parity/games.toml gates!
    reg = tomllib.loads(GAMES_TOML.read_text(encoding="utf-8"))
    gates = reg["gates"]

    # 1. P3 independent gating: 99.5% Gameplay MUST NOT hide 29.3% Physics!
    p3_fail, _ = evaluate_pillar_gate(
        "p3_physics_gameplay",
        {"status": "measured", "score_pct": 95.0, "physics_score_pct": 29.29, "gameplay_score_pct": 99.5},
        gates,
    )
    p3_pass, _ = evaluate_pillar_gate(
        "p3_physics_gameplay",
        {"status": "measured", "score_pct": 95.5, "physics_score_pct": 93.0, "gameplay_score_pct": 99.2},
        gates,
    )
    assert p3_fail is False and p3_pass is True, (p3_fail, p3_pass)

    # 2. P4 MS-SSIM + DeltaE00 + p05_tile gating
    p4_pass, _ = evaluate_pillar_gate(
        "p4_visual_render",
        {"status": "measured", "score_pct": 91.0, "mean_ms_ssim": 0.91, "mean_delta_e00": 3.2, "mean_p05_tile_ms_ssim": 0.72, "passed": True},
        gates,
    )
    p4_fail_de, _ = evaluate_pillar_gate(
        "p4_visual_render",
        {"status": "measured", "score_pct": 91.0, "mean_ms_ssim": 0.91, "mean_delta_e00": 6.5, "mean_p05_tile_ms_ssim": 0.72, "passed": True},
        gates,
    )
    assert p4_pass is True and p4_fail_de is False, (p4_pass, p4_fail_de)

    # 3. P5 UI missing anchor boxes MUST FAIL even with perfect SSIM!
    p5_fail_nobox, _ = evaluate_pillar_gate(
        "p5_ui_ux",
        {"status": "measured", "score_pct": 99.9, "mean_ssim": 0.999, "min_ssim": 0.999, "anchor_measured": False, "median_anchor_px": None, "passed": True},
        gates,
    )
    p5_pass, _ = evaluate_pillar_gate(
        "p5_ui_ux",
        {"status": "measured", "score_pct": 99.0, "mean_ssim": 0.99, "min_ssim": 0.96, "anchor_measured": True, "median_anchor_px": 1.2, "passed": True},
        gates,
    )
    assert p5_fail_nobox is False and p5_pass is True, (p5_fail_nobox, p5_pass)

    # 4. P6 Audio: low envelope_corr (0.21) & low score (83.86%) MUST FAIL even with 0.2 dB LUFS delta!
    p6_fail_env, _ = evaluate_pillar_gate(
        "p6_audio_mix",
        {"status": "measured", "score_pct": 83.86, "max_lufs_delta_db": 0.20, "min_envelope_corr": 0.216, "max_oct_band_delta_db": 2.6, "max_centroid_rel_err_pct": 8.0, "passed": True},
        gates,
    )
    p6_pass, _ = evaluate_pillar_gate(
        "p6_audio_mix",
        {"status": "measured", "score_pct": 95.0, "max_lufs_delta_db": 0.4, "min_envelope_corr": 0.92, "max_oct_band_delta_db": 2.1, "max_centroid_rel_err_pct": 7.5, "passed": True},
        gates,
    )
    assert p6_fail_env is False and p6_pass is True, (p6_fail_env, p6_pass)

    # 5. Live repo FH1 code_map.toml contract sanity check: 0 invalid & 0 downgraded entries!
    fh1_p2 = compute_code_trace("fh1", reg["games"]["fh1"], base_root=ROOT)
    assert fh1_p2["contracts_total"] >= 50, fh1_p2
    assert len(fh1_p2["invalid_entries"]) == 0, f"invalid FH1 contracts: {fh1_p2['invalid_entries']}"
    assert len(fh1_p2["downgraded_entries"]) == 0, f"downgraded FH1 contracts: {fh1_p2['downgraded_entries']}"

    tiers_cfg = reg.get("tiers", {})
    t_live_fail = evaluate_tiers(
        "fh2",
        {"p1_coverage": {"staged_unwired_files": []}},
        80.0,
        tiers_cfg,
        ftue_smoke={"boot_flow_passed": True, "crashes": 0},
        flicker={"passed": True, "schema": "shift-engine.flicker-parity.v1", "car_roi_flip_rate_pct": 0.04,
                 "world_roi_flip_rate_pct": 0.1, "frame_count": 60, "lod_pop_spikes": 0},
        asset_audit={"passed": True, "schema": "shift-engine.asset-audit-sweep.v1", "cars_swept": 32},
        audio_raw={"capture_source": "live_sdl_tap"},
        ui_raw={"synthetic_ui_anchors": False},
        live_slices={"slices_total": 1, "slices_passed": 0, "pass_rate_pct": 0.0},
    )
    assert t_live_fail["headline_pct"] == 40.0, t_live_fail

    print(
        f"scorecard self-test PASSED: synthetic_p2={p2_res['score_pct']}% (invalid=1, downgraded=2), "
        f"p3_indep_gate_fail={p3_fail}, p5_nobox_fail={p5_fail_nobox}, p6_low_env_fail={p6_fail_env}, "
        f"live_slice_0pct_cap={t_live_fail['headline_pct']}%, "
        f"fh1_contracts={fh1_p2['verified']}v+{fh1_p2['partial']}p/{fh1_p2['contracts_total']} ({fh1_p2['score_pct']}%)"
    )
    # 5. Lexicographic Tier Gating: 81.77% raw MUST be capped at <=15% when Tier 0 fails and <=40% when Tier 1 fails!
    t_unplayable = evaluate_tiers(
        "fh2",
        {"p1_coverage": {"staged_unwired_files": []}},
        81.77,
        tiers_cfg,
        ftue_smoke=None,
        flicker=None,
        asset_audit=None,
        audio_raw=None,
        ui_raw=None,
    )
    assert t_unplayable["verdict"] == "UNPLAYABLE" and t_unplayable["headline_pct"] <= 15.0, t_unplayable

    t_flicker = evaluate_tiers(
        "fh2",
        {"p1_coverage": {"staged_unwired_files": []}},
        81.77,
        tiers_cfg,
        ftue_smoke={"boot_flow_passed": True, "crashes": 0},
        flicker={"passed": False, "car_roi_flip_rate_pct": 12.5},
        asset_audit={"passed": True, "schema": "shift-engine.asset-audit-sweep.v1", "cars_swept": 24},
        audio_raw={"capture_source": "live_sdl_tap"},
        ui_raw={"synthetic_ui_anchors": False},
    )
    assert t_flicker["verdict"] == "BROKEN_STABILITY" and t_flicker["headline_pct"] <= 40.0, t_flicker

    t_ok = evaluate_tiers(
        "fh2",
        {"p1_coverage": {"staged_unwired_files": []}},
        92.5,
        tiers_cfg,
        ftue_smoke={"boot_flow_passed": True, "crashes": 0},
        flicker={"passed": True, "schema": "shift-engine.flicker-parity.v1", "car_roi_flip_rate_pct": 0.04,
                 "world_roi_flip_rate_pct": 0.1, "frame_count": 60, "lod_pop_spikes": 0},
        asset_audit={"passed": True, "schema": "shift-engine.asset-audit-sweep.v1", "cars_swept": 24},
        audio_raw={"capture_source": "live_sdl_tap"},
        ui_raw={"synthetic_ui_anchors": False},
    )
    assert t_ok["verdict"].startswith("SMOKE_ONLY") and t_ok["headline_pct"] == 46.25, t_ok

    print("scorecard self-test: PASSED")
    return 0


def main() -> None:
    parser = argparse.ArgumentParser(description="Compute SPVA Parity Scorecard and HTML Dashboard.")
    parser.add_argument("--self-test", action="store_true", help="Run contract verification & gate self-tests")
    parser.add_argument("--game", default="fh1")
    parser.add_argument("--refresh-p1", action="store_true", help="Re-run audit-coverage.py first")
    parser.add_argument("--check-gates", action="store_true", help="Exit non-zero if any measured pillar fails its [gates] threshold")
    parser.add_argument("--out-dir", type=Path, help="Write scorecard.json and index.html here without changing tracked reports")
    evidence.add_paths(parser)
    args = parser.parse_args()

    if args.self_test:
        sys.exit(run_self_test())

    reg = tomllib.loads(GAMES_TOML.read_text(encoding="utf-8"))
    cfg = reg["games"][args.game]
    weights = reg["weights"]
    gates = reg.get("gates", {})

    if args.refresh_p1:
        subprocess.check_call([sys.executable, str(ROOT / "tools/parity/audit-coverage.py"), "--game", args.game])

    pdir = ROOT / "parity" / args.game
    p1 = load_json_if(pdir / "coverage.json")
    if args.game == "fh2":
        from coverage_inputs import validate_report
        if not validate_report(ROOT, args.game, p1 or {}):
            p1 = None
    p2 = compute_code_trace(args.game, cfg)
    inv_den = max(1, int(p2.get("ghidra_named_funcs") or p2.get("inventory_denominator") or 1))
    p2["inventory_coverage_pct"] = round(100.0 * float(p2.get("verified", 0)) / float(inv_den), 2)
    p3 = load_json_if(pdir / "physics_gameplay.json")
    p4 = load_json_if(pdir / "render_parity.json")
    p5 = load_json_if(pdir / "ui_parity.json")
    p6 = load_json_if(pdir / "audio_parity.json")
    ftue_smoke = load_json_if(pdir / "ftue_smoke.json")
    flicker = load_json_if(pdir / "flicker_parity.json")
    asset_audit = load_json_if(pdir / "asset_audit.json")

    keep_fields = (
        "subscores",
        "staged_unwired_count",
        "staged_unwired_files",
        "mode",
        "contracts_total",
        "mapped",
        "valid_mapped",
        "verified",
        "partial",
        "missing",
        "invalid_entries",
        "downgraded_entries",
        "inventory_denominator",
        "findings_func_addrs",
        "mod_symbols_count",
        "decomp_files",
        "ghidra_total_funcs",
        "ghidra_named_funcs",
        "mean_ms_ssim",
        "min_ms_ssim",
        "mean_p05_tile_ms_ssim",
        "mean_ssim",
        "min_ssim",
        "mean_delta_e00",
        "hud_excluded_pct",
        "anchor_measured",
        "anchor_ok",
        "median_anchor_px",
        "max_lufs_delta_db",
        "min_envelope_corr",
        "max_oct_band_delta_db",
        "max_centroid_rel_err_pct",
        "passed",
        "physics_status",
        "physics_score_pct",
        "gameplay_status",
        "gameplay_score_pct",
    )

    def wrap(d: dict[str, Any] | None) -> dict[str, Any]:
        if not d:
            return {"status": "pending_oracle", "score_pct": None}
        if args.game == "fh2" and (d.get("game") != args.game or d.get("status") != "measured"
                                    or not number(d.get("score_pct")) or not 0 <= d["score_pct"] <= 100):
            return {"status": "invalid_evidence", "score_pct": None}
        return {
            "status": d.get("status", "measured"),
            "score_pct": d.get("score_pct", 0.0),
            **{k: v for k, v in d.items() if k in keep_fields},
        }

    pillars = {
        "p1_coverage": wrap(p1),
        "p2_code_trace": p2,
        "p3_physics_gameplay": wrap(p3),
        "p4_visual_render": wrap(p4),
        "p5_ui_ux": wrap(p5),
        "p6_audio_mix": wrap(p6),
    }

    archival_sum = 0.0
    meas_num = 0.0
    meas_den = 0.0
    behav_num = 0.0
    behav_den = 0.0
    behavioral_keys = {"p3_physics_gameplay", "p4_visual_render", "p5_ui_ux", "p6_audio_mix"}
    measured_gate_results: list[bool] = []
    failed_gates: list[str] = []

    for k, w in weights.items():
        p = pillars[k]
        gp, gdetail = evaluate_pillar_gate(k, p, gates, strict=args.game == "fh2")
        if args.game == "fh2" and gp is None:
            failed_gates.append(f"{k} (missing or invalid evidence)")
        p["gate_passed"] = gp
        p["gate_detail"] = gdetail
        sc = p.get("score_pct")
        st = p.get("status")
        if k in behavioral_keys:
            behav_den += w
        if st == "measured" and sc is not None:
            archival_sum += w * float(sc)
            meas_num += w * float(sc)
            meas_den += w
            if k in behavioral_keys:
                behav_num += w * float(sc)
            if gp is not None:
                measured_gate_results.append(gp)
                if not gp:
                    failed_gates.append(f"{k} ({gdetail})")

    behavioral_pct = (behav_num / behav_den) if behav_den > 0 else 0.0
    live_slices = load_json_if(pdir / "live_slices.json")
    tiers_cfg = reg.get("tiers", {})
    tier_info = evaluate_tiers(
        args.game, pillars, behavioral_pct, tiers_cfg, ftue_smoke, flicker, asset_audit, p6, p5, live_slices=live_slices,
        live_args=args
    )
    live_ok = True
    if args.game == "fh2":
        live_slices = tier_info.pop("live_check")
        live_ok = live_slices["valid"] and len(measured_gate_results) == len(pillars)
        failed_gates.extend(live_slices["errors"])
    elif live_slices:
        live_ok = tier_info["live_slice_pass_rate_pct"] == 100.0
    overall_gates_passed = (
        bool(measured_gate_results)
        and all(measured_gate_results)
        and tier_info["tier0_passed"]
        and tier_info["tier1_passed"]
        and live_ok
    )
    if not tier_info["tier0_passed"]:
        failed_gates.append("tier0 (" + "; ".join(tier_info["tier0_reasons"]) + ")")
    if not tier_info["tier1_passed"]:
        failed_gates.append("tier1 (" + "; ".join(tier_info["tier1_reasons"]) + ")")
    if live_slices and float(live_slices.get("pass_rate_pct", 0.0)) < 100.0:
        failed_gates.append(
            f"live_slices ({live_slices.get('slices_passed', 0)}/{live_slices.get('slices_total', 0)} passed)"
        )

    scorecard = {
        "game": args.game,
        "name": cfg["name"],
        "oracle_kind": cfg.get("oracle_kind", ""),
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "verdict": tier_info["verdict"],
        "headline_pct": tier_info["headline_pct"],
        "behavioral_pct": round(behavioral_pct, 2),
        "live_slices": live_slices,
        "overall_archival_pct": round(archival_sum, 2),
        "overall_measured_pct": round(behavioral_pct, 2),
        "overall_gates_passed": overall_gates_passed,
        "failed_gates": failed_gates,
        "tiers": tier_info,
        "weights": weights,
        "gates": gates,
        "pillars": pillars,
    }

    (args.out_dir or pdir).mkdir(parents=True, exist_ok=True)
    out_json = (args.out_dir or pdir) / "scorecard.json"
    out_json.write_text(json.dumps(scorecard, indent=2) + "\n", encoding="utf-8")
    out_html = (args.out_dir or ROOT / ".local" / "truth" / args.game / "reports" / "latest") / "index.html"
    render_html(scorecard, out_html)

    print(f"=== SPVA Scorecard v2 ({args.game}) ===")
    print(f"  Build Verdict:               {tier_info['verdict']} (Headline: {tier_info['headline_pct']:.2f}%)")
    print(f"  Raw 6-Pillar Average:        {scorecard['overall_archival_pct']:.2f}% (Tier 0={'PASS' if tier_info['tier0_passed'] else 'FAIL'}, Tier 1={'PASS' if tier_info['tier1_passed'] else 'FAIL'})")
    print(f"  Gates Passed (all tiers):    {overall_gates_passed}")
    for k, p in pillars.items():
        g_str = "PASS" if p["gate_passed"] is True else ("FAIL" if p["gate_passed"] is False else "-")
        sc_str = f"{p['score_pct']:.2f}%" if p["score_pct"] is not None else "-"
        print(f"    {k:<22s}: {p['status']:<15s} {sc_str:<8s} gate={g_str:<4s} ({p['gate_detail']})")
    if p2.get("invalid_entries"):
        print(f"  WARNING invalid code_map.toml entries: {p2['invalid_entries']}")
    if p2.get("downgraded_entries"):
        print(f"  WARNING downgraded code_map.toml entries: {p2['downgraded_entries']}")
    print(f"  JSON: {out_json}")
    print(f"  HTML: {out_html}")

    if args.check_gates and not overall_gates_passed:
        print(f"[scorecard] GATE CHECK FAILED: {', '.join(failed_gates)}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
