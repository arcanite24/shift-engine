#!/usr/bin/env python3
"""Import a configured FH1 TU4 or FH2 TU2 image into a fresh Ghidra project.
Apply the matching ShiftGlue boundaries, findings and RTTI.

Usage:
  python tools/parity/import-tu4-ghidra.py --game fh1
  python tools/parity/import-tu4-ghidra.py --game fh2 --table-only
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tomllib
import uuid
from pathlib import Path
from typing import Any

import re_build

ROOT = Path(__file__).resolve().parents[2]
GAMES_TOML = ROOT / "parity" / "games.toml"
SHIFT_GHIDRA_SCRIPTS = Path(__file__).resolve().parent / "ghidra"


def expand_path(raw: str) -> Path:
    p = Path(os.path.expandvars(raw)).expanduser()
    return p if p.is_absolute() else (ROOT / p)


def find_one(base: Path, pattern: str) -> Path | None:
    found = sorted(base.glob(pattern))
    return found[-1] if found else None


def short_path(path: Path) -> str:
    resolved = path.resolve()
    if not any(part.startswith(".") for part in resolved.parts) or os.name != "nt":
        return str(resolved)
    import ctypes

    buf = ctypes.create_unicode_buffer(32768)
    if ctypes.windll.kernel32.GetShortPathNameW(str(resolved), buf, len(buf)):
        return buf.value
    return str(resolved)


def _norm_hex8(addr: str) -> str | None:
    s = addr.strip().lower()
    if s.startswith("sub_"):
        s = s[4:]
    if s.startswith("0x"):
        s = s[2:]
    if not re.fullmatch(r"[0-9a-f]{8}", s):
        return None
    return s.upper()


def load_base_to_tu4_map(code_root: Path) -> dict[str, str]:
    map_path = code_root / "addr_map_base_to_tu4.json"
    if not map_path.is_file():
        return {}
    try:
        doc = json.loads(map_path.read_text(encoding="utf-8"))
    except Exception:
        return {}
    out: dict[str, str] = {}
    for b_addr, t_addr in doc.get("base_to_tu4", {}).items():
        b_norm = _norm_hex8(b_addr)
        t_norm = _norm_hex8(t_addr)
        if b_norm and t_norm:
            out[b_norm] = t_norm
    return out


def build_tsv(cfg: dict[str, Any], code_root: Path, out_tsv: Path, program: str) -> dict[str, int]:
    oracle_repo = expand_path(cfg.get("oracle_repo", ""))
    rows: list[str] = []
    counts = {"function": 0, "name": 0, "note": 0, "vtable": 0, "direct_v4_findings": 0}

    # 1. Function starts from matching ShiftGlue output (highest address first).
    init_cpp = re_build.init_cpp(cfg, program)
    if init_cpp is not None:
        text = init_cpp.read_text(encoding="utf-8", errors="replace")
        starts = sorted(set(re.findall(r"\{ 0x([0-9A-Fa-f]{8}), (\w+) \}", text)), reverse=True)
        for addr, name in starts:
            rows.append(f"function\t{addr.upper()}\t{name}")
            counts["function"] += 1
        print(f"[import-update] loaded {counts['function']} {program} function starts from {init_cpp}")
    else:
        print("[import-update] warning: no matching ShiftGlue init file found; relying on Ghidra auto-analysis")

    # 2. Translate Base symbols/notes -> TU4 via addr_map_base_to_tu4.json.
    b2t = load_base_to_tu4_map(code_root) if program == "tu4" else {}
    kb_py = oracle_repo / "tools" / "re" / "kb.py"
    if b2t and kb_py.is_file():
        try:
            raw = subprocess.check_output(
                [sys.executable, "-I", str(kb_py), "symbols"],
                text=True,
                encoding="utf-8",
            )
            symbols = json.loads(raw)
        except Exception as exc:
            print(f"[import-update] warning: kb.py symbols failed: {exc}", file=sys.stderr)
            symbols = {}

        confidence_of: dict[str, str] = {}
        for rec in symbols.get("addresses", []):
            name = " ".join(str(rec.get("name", "")).split())
            b_hex = _norm_hex8(str(rec.get("address", "")))
            if not b_hex or not name:
                continue
            conf = str(rec.get("confidence", "guess"))
            confidence_of[name] = conf
            t_hex = b2t.get(b_hex)
            if t_hex:
                rows.append(f"note\t{t_hex}\t{name}\t{conf}")
                counts["note"] += 1

        for sub, name in symbols.get("names", {}).items():
            b_hex = _norm_hex8(sub)
            if not b_hex:
                continue
            t_hex = b2t.get(b_hex)
            if not t_hex:
                continue
            clean = " ".join(str(name).split())
            conf = confidence_of.get(clean, "probable")
            rows.append(f"name\t{t_hex}\t{clean}\t{conf}")
            counts["name"] += 1

    # 3. Direct v4/v2 addresses recorded in oracle findings and symbols TOMLs.
    for findings_dir in (oracle_repo / "site" / "findings", oracle_repo / "docs" / "findings"):
        if not findings_dir.is_dir():
            continue
        for toml_path in sorted(findings_dir.glob("*.toml")):
            try:
                doc = tomllib.loads(toml_path.read_text(encoding="utf-8"))
            except Exception:
                continue
            for item in doc.get("finding", []):
                name = " ".join(str(item.get("name", "")).split())
                if not name:
                    continue
                conf = str(item.get("confidence", "probable"))
                v4_raw = str(item.get("v4_address") or item.get("tu4_address") or "")
                v4_hex = _norm_hex8(v4_raw)
                if program == "tu4" and v4_hex:
                    rows.append(f"name\t{v4_hex}\t{name}\t{conf}")
                    counts["direct_v4_findings"] += 1
                v2_raw = str(item.get("v2", ""))
                if program == "tu2" and v2_raw:
                    for m in re.finditer(r"(?:sub_|0x)(8[23][0-9A-Fa-f]{6})\b", v2_raw):
                        rows.append(f"note\t{m.group(1).upper()}\t{name}\t{conf}")
                        counts["note"] += 1

    # FH1 base names require explicit address translation. Only apply direct TU2 names here.
    sym_toml = oracle_repo / "config" / "fh2-symbols.toml"
    if program == "tu2" and sym_toml.is_file():
        try:
            st = tomllib.loads(sym_toml.read_text(encoding="utf-8"))
            for sym_k, sym_v in st.get("symbols", {}).items():
                vals = sym_v if isinstance(sym_v, list) else [sym_v]
                for val in vals:
                    if isinstance(val, int) and 0x82000000 <= val <= 0x84000000:
                        rows.append(f"name\t{val:08X}\t{sym_k}\tconfirmed")
                        counts["name"] += 1
        except Exception:
            pass

    classes_path = re_build.classes_json(cfg, program)
    if classes_path:
        try:
            for entry in json.loads(classes_path.read_text(encoding="utf-8")):
                vt = _norm_hex8(str(entry.get("vtable", "")))
                cls = str(entry.get("class", "")).strip()
                if vt and cls:
                    rows.append(f"vtable\t{vt}\t{cls}")
                    counts["vtable"] += 1
        except Exception:
            pass

    out_tsv.parent.mkdir(parents=True, exist_ok=True)
    out_tsv.write_text("\n".join(rows) + "\n", encoding="utf-8")
    print(f"[import-update] wrote {out_tsv}: {counts}")
    return counts


def main() -> None:
    parser = argparse.ArgumentParser(description="Import FH1 TU4 or FH2 TU2 into Ghidra with Xenon VMX128")
    parser.add_argument("--game", default="fh1")
    parser.add_argument("--table-only", action="store_true")
    parser.add_argument("--analysis-timeout", type=int, default=240, help="Per-file auto-analysis timeout in seconds")
    parser.add_argument("--processor", default="PowerPC:BE:64:Xenon")
    parser.add_argument("--cspec", default="default")
    parser.add_argument("--program", choices=re_build.PROGRAMS, default="auto")
    parser.add_argument("--print-target", action="store_true")
    args = parser.parse_args()

    reg = tomllib.loads(GAMES_TOML.read_text(encoding="utf-8"))
    if args.game not in reg["games"]:
        sys.exit(f"Unknown game '{args.game}' in {GAMES_TOML}")
    cfg = reg["games"][args.game]

    update = re_build.UPDATES.get(args.game)
    if not update or args.program not in ("auto", update):
        parser.error(f"No configured update import for {args.game}/{args.program}")
    program, = re_build.targets(args.game, cfg, update)
    proj_dir, proj_name, image = re_build.project(cfg, program)
    tu_bin = re_build.pe_path(cfg, program)
    re_build.require(tu_bin.name == image, "Configured program and PE filename differ")
    if args.print_target:
        print(f"game={args.game} selected={program} pe={tu_bin} project={proj_dir / (proj_name + '.gpr')}")
        return
    if not args.table_only and any((proj_dir / (proj_name + ext)).exists() for ext in (".gpr", ".rep")):
        sys.exit("Refusing to overwrite an existing Ghidra project. Configure a fresh project for import.")
    if program == "tu2" and args.processor != re_build.XENON:
        parser.error("TU2 requires the Xenon language")

    code_root = ROOT / ".local" / "truth" / args.game / "code"
    build = re_build.identity(args.game, cfg, program, code_root)
    run = code_root / "imports" / program / uuid.uuid4().hex
    run.mkdir(parents=True, exist_ok=False)
    out_tsv = run / "knowledge.tsv"
    counts = build_tsv(cfg, code_root, out_tsv, program)
    re_build.require(counts["function"], "No matching ShiftGlue starts for this update")
    settings = dict(language=args.processor, loader="PeLoader", compiler_spec=args.cspec,
                    analysis_timeout=args.analysis_timeout, table_only=args.table_only)
    re_build.atomic_json(run / "inputs.json", dict(build=build, settings=settings, counts=counts,
                                                 tsv_sha256=re_build.sha256(out_tsv)))
    if args.table_only:
        return

    tools_dir = expand_path(cfg["ghidra_tools_dir"])
    ghidra_dir = find_one(tools_dir, "ghidra_*")
    jdk_dir = find_one(tools_dir, "jdk-*")
    if not ghidra_dir or not jdk_dir:
        sys.exit(f"Missing Ghidra or JDK under {tools_dir}")

    proj_dir.mkdir(parents=True, exist_ok=True)

    headless = ghidra_dir / "support" / ("analyzeHeadless.bat" if os.name == "nt" else "analyzeHeadless")
    env = os.environ.copy()
    env["JAVA_HOME"] = str(jdk_dir)
    env["PATH"] = str(jdk_dir / "bin") + os.pathsep + env.get("PATH", "")

    log_path = run / "import.log"
    cmd = [
        str(headless),
        short_path(proj_dir),
        proj_name,
        "-import",
        short_path(tu_bin),
        "-loader",
        "PeLoader",
        "-processor",
        args.processor,
        "-cspec",
        args.cspec,
        "-analysisTimeoutPerFile",
        str(args.analysis_timeout),
        "-scriptPath",
        short_path(SHIFT_GHIDRA_SCRIPTS),
        "-preScript",
        "ApplyKnowledgeTable.java",
        short_path(out_tsv),
        "-postScript",
        "ApplyKnowledgeTable.java",
        short_path(out_tsv),
        "-postScript",
        "FixXenonProgram.java",
        "-log",
        short_path(log_path),
    ]
    print(f"[import-update] importing {tu_bin} into {proj_dir / (proj_name + '.gpr')} ({args.processor})...")
    res = subprocess.run(cmd, env=env, stdin=subprocess.DEVNULL)
    sys.exit(res.returncode)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(str(exc))
