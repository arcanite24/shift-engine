#!/usr/bin/env python3
"""Batch-export decompiled C++, symbol tables, RTTI vtables, call graph,
ASCII/UTF-16 string xrefs, and cross-build Base->TU4 address maps from local
Ghidra projects into `.local/truth/<game>/code/exports/<program>/<backend>/<run>/` (SPVA-07 / SPVA-12).

Usage:
  python tools/parity/export-decomp.py --game fh1 --program base --mode named
  python tools/parity/export-decomp.py --game fh1 --program tu4 --mode all
  python tools/parity/export-decomp.py --game fh1 --program both --mode named
  python tools/parity/export-decomp.py --game fh1 --program base --mode filter --filter CCarDynamics
  python tools/parity/export-decomp.py --game fh1 --program tu4 --backend zword --mode named
  python tools/parity/export-decomp.py --game fh2 --program tu2 --backend both --mode filter --filter CCarDynamics
"""
from __future__ import annotations

import argparse
from contextlib import nullcontext
import json
import os
import re
import subprocess
import sys
import time
import tomllib
from pathlib import Path
from typing import Any

import re_build
import re_export

ROOT = Path(__file__).resolve().parents[2]
GAMES_TOML = ROOT / "parity" / "games.toml"
SCRIPT_DIR = Path(__file__).resolve().parent / "ghidra"

# Matches inline base -> v4 hex address mappings in fh1-offsets-v4.toml comments:
#   "829423B0 -> 829F5278", "sub_82D1D880 -> sub_82DDF7E0",
#   "base 82803350 -> v4 828B7888", "base 824878D0 = v4 824B75E8"
_RE_OFFSET_ADDR_PAIR = re.compile(
    r"(?:base\s+)?(?:sub_|0x)?([0-9A-Fa-f]{8})\s*(?:->|=)\s*(?:v4\s+)?(?:sub_|0x)?([0-9A-Fa-f]{8})"
)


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


def _norm_hex32(val: str) -> str:
    s = val.strip().lower()
    if s.startswith("0x"):
        s = s[2:]
    return f"0x{int(s, 16):08x}"


def generate_base_to_tu4_map(cfg: dict[str, Any], code_root: Path) -> Path | None:
    """Build `.local/truth/<game>/code/addr_map_base_to_tu4.json` from
    `fh1-offsets-v4.toml`, `fh1-symbols.toml`, and (when present) `function-map.json`."""
    v4_offsets_raw = cfg.get("ghidra_base_to_tu_map", "")
    func_map_raw = cfg.get("ghidra_base_to_tu_func_map", "")
    v4_offsets_path = expand_path(v4_offsets_raw) if v4_offsets_raw else None
    func_map_path = expand_path(func_map_raw) if func_map_raw else None

    if (not v4_offsets_path or not v4_offsets_path.is_file()) and (
        not func_map_path or not func_map_path.is_file()
    ):
        return None

    sources: list[str] = []
    offsets_out: dict[str, dict[str, Any]] = {}
    changed_offsets: dict[str, dict[str, Any]] = {}
    comment_sites: list[dict[str, str]] = []
    base_to_tu4: dict[str, str] = {}

    # 1. Load optional sibling fh1-symbols.toml to compute base vs v4 offset deltas.
    base_offsets: dict[str, int] = {}
    if v4_offsets_path and v4_offsets_path.is_file():
        sib_symbols = v4_offsets_path.with_name("fh1-symbols.toml")
        if sib_symbols.is_file():
            try:
                sym_doc = tomllib.loads(sib_symbols.read_text(encoding="utf-8"))
                base_offsets = {
                    k: int(v) for k, v in sym_doc.get("offsets", {}).items()
                }
                sources.append(str(sib_symbols))
            except Exception as exc:
                print(f"[export-decomp] warning: failed parsing {sib_symbols}: {exc}", file=sys.stderr)

        # 2. Parse fh1-offsets-v4.toml values + inline comment base->v4 address pairs.
        raw_text = v4_offsets_path.read_text(encoding="utf-8")
        v4_doc = tomllib.loads(raw_text)
        sources.append(str(v4_offsets_path))

        line_comments: dict[str, str] = {}
        for line in raw_text.splitlines():
            stripped = line.strip()
            if not stripped or stripped.startswith("#") or "#" not in stripped:
                continue
            lhs, comment = stripped.split("#", 1)
            m_key = re.match(r'^"([^"]+)"\s*=', lhs.strip())
            if m_key:
                key = m_key.group(1)
                note = comment.strip()
                line_comments[key] = note
                for m_pair in _RE_OFFSET_ADDR_PAIR.finditer(note):
                    b_hex = _norm_hex32(m_pair.group(1))
                    v_hex = _norm_hex32(m_pair.group(2))
                    base_to_tu4[b_hex] = v_hex
                    comment_sites.append({
                        "offset_key": key,
                        "base": b_hex,
                        "tu4": v_hex,
                        "note": note,
                    })

        for key, v4_val in sorted(v4_doc.get("offsets", {}).items()):
            v4_int = int(v4_val)
            b_int = base_offsets.get(key)
            changed = (b_int is not None) and (b_int != v4_int)
            entry: dict[str, Any] = {
                "base": b_int,
                "tu4": v4_int,
                "changed": changed,
                "note": line_comments.get(key, ""),
            }
            offsets_out[key] = entry
            if changed:
                changed_offsets[key] = {
                    "base": b_int,
                    "tu4": v4_int,
                    "delta": v4_int - b_int,
                }

    # 3. Merge full function-map.json and optional sibling hook-map.json.
    func_map_count = 0
    if func_map_path and func_map_path.is_file():
        try:
            fmap = json.loads(func_map_path.read_text(encoding="utf-8"))
            if isinstance(fmap, dict):
                for b_addr, v_addr in fmap.items():
                    base_to_tu4[_norm_hex32(b_addr)] = _norm_hex32(v_addr)
                    func_map_count += 1
                sources.append(str(func_map_path))
        except Exception as exc:
            print(f"[export-decomp] warning: failed parsing {func_map_path}: {exc}", file=sys.stderr)

        hook_map_path = func_map_path.with_name("hook-map.json")
        if hook_map_path.is_file():
            try:
                hmap = json.loads(hook_map_path.read_text(encoding="utf-8"))
                if isinstance(hmap, dict):
                    for b_addr, v_addr in hmap.items():
                        base_to_tu4[_norm_hex32(b_addr)] = _norm_hex32(v_addr)
                    sources.append(str(hook_map_path))
            except Exception as exc:
                print(f"[export-decomp] warning: failed parsing {hook_map_path}: {exc}", file=sys.stderr)

    # Build reverse map (tu4 -> base).
    tu4_to_base = {v: k for k, v in base_to_tu4.items()}

    payload = {
        "sources": sources,
        "offset_count": len(offsets_out),
        "changed_offset_count": len(changed_offsets),
        "changed_offsets": changed_offsets,
        "offsets": offsets_out,
        "comment_verified_sites_count": len(comment_sites),
        "comment_verified_sites": comment_sites,
        "function_map_count": func_map_count,
        "total_addr_mappings": len(base_to_tu4),
        "base_to_tu4": dict(sorted(base_to_tu4.items())),
        "tu4_to_base": dict(sorted(tu4_to_base.items())),
    }

    out_path = code_root / "addr_map_base_to_tu4.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    re_build.atomic_json(out_path, payload)
    print(
        f"[export-decomp] wrote {out_path} "
        f"({len(base_to_tu4)} addr mappings, {len(offsets_out)} offsets, "
        f"{len(changed_offsets)} changed offsets)"
    )
    return out_path


def run_export_one(
    *,
    game: str,
    cfg: dict[str, Any],
    target_prog: str,
    mode: str,
    filter_str: str,
    classes_json: Path | None,
    run_fix_xenon: bool,
    save_fixes: bool,
    ghidra_dir: Path,
    jdk_dir: Path,
    out_dir: Path,
) -> int:
    proj_dir, proj_name, program = re_build.project(cfg, target_prog)
    gpr_path = proj_dir / f"{proj_name}.gpr"
    if not gpr_path.is_file():
        hint = ""
        if target_prog != "base":
            tu_bin = cfg.get("ghidra_tu_binary", "")
            if tu_bin and expand_path(tu_bin).is_file():
                hint = (
                    f"\n  Local decoded {target_prog} image found at: {tu_bin}\n"
                    f"  Import it into {gpr_path} (program '{program}') before running --program {target_prog}."
                )
        print(f"[export-decomp] Ghidra project not found: {gpr_path}{hint}", file=sys.stderr)
        return 2

    headless = ghidra_dir / "support" / ("analyzeHeadless.bat" if os.name == "nt" else "analyzeHeadless")
    env = os.environ.copy()
    env["JAVA_HOME"] = str(jdk_dir)
    env["PATH"] = str(jdk_dir / "bin") + os.pathsep + env.get("PATH", "")

    cmd = [
        str(headless),
        short_path(proj_dir),
        proj_name,
        "-process",
        program,
        "-noanalysis",
    ]
    if not save_fixes:
        cmd.append("-readOnly")
    cmd.extend(["-scriptPath", short_path(SCRIPT_DIR)])
    if run_fix_xenon:
        cmd.extend(["-preScript", "UpgradeToXenon.java"])
        cmd.extend(["-preScript", "FixXenonProgram.java"])

    # ExportDecomp.java args: <outDir> <mode> [filter|-] [classesJsonPath]
    filter_arg = filter_str if filter_str else "-"
    cmd.extend([
        "-postScript",
        "ExportDecomp.java",
        short_path(out_dir),
        mode,
        filter_arg,
    ])
    if classes_json is not None:
        cmd.append(short_path(classes_json))

    print(
        f"[export-decomp] running Ghidra headless "
        f"(game={game}, program={target_prog}:{program}, mode={mode}, "
        f"fix_xenon={run_fix_xenon}, read_only={not save_fixes}, "
        f"classes={'yes' if classes_json else 'no'})..."
    )
    res = subprocess.run(cmd, env=env, stdin=subprocess.DEVNULL)
    return res.returncode


def run_zword_export_one(
    *,
    game: str,
    cfg: dict[str, Any],
    target_prog: str,
    mode: str,
    filter_str: str,
    code_root: Path,
    out_dir: Path,
    prog_info: dict,
    zword_exe: Path,
    workers: int,
    max_funcs: int,
) -> int:
    store_dir = Path(prog_info["store_dir"])
    binary_id = prog_info["binary_id"]
    t0 = time.perf_counter()

    if mode == "all":
        tsv_out = out_dir / "sweep_export.tsv"
        cmd = [
            str(zword_exe),
            "sweep-export",
            binary_id,
            "--output",
            str(tsv_out),
            "--store",
            str(store_dir),
            "--workers",
            str(workers),
        ]
        print(f"[export-decomp:zword] running whole-binary sweep-export -> {tsv_out} (workers={workers})...")
        res = subprocess.run(cmd, stdin=subprocess.DEVNULL)
        elapsed = round(time.perf_counter() - t0, 3)
        summary = {
            "backend": "zword",
            "program": Path(prog_info.get("source_pe", "")).name,
            "binary_id": binary_id,
            "mode": mode,
            "output": str(tsv_out),
            "elapsed_sec": elapsed,
            "returncode": res.returncode,
        }
        (out_dir / "export_summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        return res.returncode

    # Build target list from symbols JSON (Ghidra symbols.json if available, else zword symbols)
    targets: list[tuple[str, str]] = []
    ghidra_syms = re_build.export_dir(code_root, target_prog, prefer_index=True) / "symbols.json"
    if ghidra_syms.is_file():
        sj = json.loads(ghidra_syms.read_text(encoding="utf-8"))
        for fn in sj.get("functions", []):
            addr = str(fn.get("addr", ""))
            name = str(fn.get("name", ""))
            if not addr or not name:
                continue
            is_default = bool(re.match(r"^(?:FUN_|sub_|thunk_FUN_)[0-9A-Fa-f]+$", name))
            if mode == "named" and is_default:
                continue
            if mode == "filter" and filter_str:
                fl = filter_str.lower()
                if fl not in name.lower() and fl not in addr.lower():
                    continue
            targets.append((addr, name))
    else:
        proc = subprocess.run(
            [str(zword_exe), "symbols", binary_id, "--view", "static", "--store", str(store_dir), "--limit", "5000"],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
        if proc.returncode == 0:
            doc = json.loads(proc.stdout)
            for item in doc.get("symbols", doc.get("items", [])):
                addr = str(item.get("address", ""))
                name = str(item.get("name", ""))
                if not addr or not name:
                    continue
                is_default = bool(re.match(r"^(?:FUN_|sub_|thunk_FUN_)[0-9A-Fa-f]+$", name))
                if mode == "named" and is_default:
                    continue
                if mode == "filter" and filter_str and filter_str.lower() not in name.lower() and filter_str.lower() not in addr.lower():
                    continue
                targets.append((addr, name))

    if mode == "index":
        (out_dir / "symbols_index.json").write_text(
            json.dumps({"count": len(targets), "functions": [{"addr": a, "name": n} for a, n in targets]}, indent=2) + "\n",
            encoding="utf-8",
        )
        summary = {
            "backend": "zword",
            "program": Path(prog_info.get("source_pe", "")).name,
            "binary_id": binary_id,
            "mode": mode,
            "selected_funcs": len(targets),
            "limited_source": not ghidra_syms.is_file(),
            "elapsed_sec": round(time.perf_counter() - t0, 3),
        }
        (out_dir / "export_summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
        print(f"[export-decomp:zword] wrote index ({len(targets)} functions) in {summary['elapsed_sec']}s")
        return 0

    if max_funcs > 0:
        targets = targets[:max_funcs]

    decomp_dir = out_dir / "decomp"
    decomp_dir.mkdir(parents=True, exist_ok=True)
    ok_complete = ok_partial = failed = 0
    out_lines: list[str] = [
        f"// Auto-exported from Zword (binary_id={binary_id}, arch=ppc64) for local Shift Parity comparison.\n"
    ]
    print(f"[export-decomp:zword] decompiling {len(targets)} functions (game={game}, program={target_prog}, mode={mode})...")
    for addr, name in targets:
        proc = subprocess.run(
            [str(zword_exe), "decompile-at", binary_id, addr, "--store", str(store_dir)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
        if proc.returncode != 0:
            failed += 1
            continue
        try:
            res_json = json.loads(proc.stdout)
        except Exception:
            failed += 1
            continue
        decomp = res_json.get("decompilation") if isinstance(res_json.get("decompilation"), dict) else res_json
        status = str(decomp.get("status", "unknown"))
        if status == "complete":
            ok_complete += 1
        elif status == "partial":
            ok_partial += 1
        else:
            failed += 1
        lines_raw = decomp.get("lines")
        if isinstance(lines_raw, list):
            pseudo_lines = [
                str(x.get("text", x)) if isinstance(x, dict) else str(x) for x in lines_raw
            ]
            artifact_id = decomp.get("artifact_id")
            next_off = decomp.get("next_offset")
            pages = 0
            while artifact_id and next_off is not None and pages < 16:
                rp = subprocess.run(
                    [
                        str(zword_exe),
                        "read-decompilation",
                        binary_id,
                        addr,
                        str(artifact_id),
                        "--offset",
                        str(next_off),
                        "--store",
                        str(store_dir),
                    ],
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                )
                if rp.returncode != 0:
                    break
                try:
                    rj = json.loads(rp.stdout)
                except Exception:
                    break
                rdec = rj.get("decompilation") if isinstance(rj.get("decompilation"), dict) else rj
                for x in rdec.get("lines", []):
                    pseudo_lines.append(str(x.get("text", x)) if isinstance(x, dict) else str(x))
                next_off = rdec.get("next_offset")
                pages += 1
            re_build.require(next_off is None, f"Truncated Zword result at {addr}")
            pseudo = "\n".join(pseudo_lines)
        else:
            pseudo = str(decomp.get("pseudocode") or decomp.get("code") or "")
        re_build.require(pseudo.strip(), f"Empty Zword output at {addr}")
        out_lines.append(
            f"// =========================================================================\n"
            f"// @addr {addr}  @name {name}  @status {status}\n"
            f"// =========================================================================\n"
            f"{pseudo}\n\n"
        )

    out_c = decomp_dir / f"zword_{mode}.c"
    out_c.write_text("".join(out_lines), encoding="utf-8")
    elapsed = round(time.perf_counter() - t0, 3)
    summary = {
        "backend": "zword",
        "program": Path(prog_info.get("source_pe", "")).name,
        "binary_id": binary_id,
        "mode": mode,
        "selected_funcs": len(targets),
        "limited_source": not ghidra_syms.is_file(),
        "decompiled_complete": ok_complete,
        "decompiled_partial": ok_partial,
        "decompiled_fail": failed,
        "elapsed_sec": elapsed,
        "output": str(out_c),
    }
    (out_dir / "export_summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(
        f"[export-decomp:zword] done in {elapsed}s: complete={ok_complete}, partial={ok_partial}, fail={failed} -> {out_c}"
    )
    return 0


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Batch-export Ghidra decompilation into .local/truth/<game>/code/exports/<program>/<backend>/<run>/"
    )
    parser.add_argument("--game", default="fh1")
    parser.add_argument(
        "--program",
        choices=[*re_build.PROGRAMS, "both"],
        default="auto",
        help="Executable build (FH2 TU2, otherwise base)",
    )
    parser.add_argument("--mode", choices=["index", "named", "filter", "all"], default="named")
    parser.add_argument("--filter", default="", help="Substring, hex address, or class name when --mode filter")
    parser.add_argument("--classes-json", default="", help="Optional override path to RTTI classes.json")
    parser.add_argument(
        "--no-fix-xenon",
        action="store_true",
        help="Skip FixXenonProgram.java pre-script (.rdata read-only + millicode fixups)",
    )
    parser.add_argument(
        "--save-fixes",
        action="store_true",
        help="Persist FixXenonProgram.java changes to the .gpr project (omits -readOnly)",
    )
    parser.add_argument(
        "--backend",
        choices=["ghidra", "zword", "both"],
        default="ghidra",
        help="Decompiler backend: ghidra (default), zword, or both",
    )
    parser.add_argument("--workers", type=int, default=8, help="Zword worker count for --mode all (default: 8)")
    parser.add_argument(
        "--max-funcs",
        type=int,
        default=0,
        help="Optional cap on number of functions exported by zword in named/filter mode (0 = unlimited)",
    )
    parser.add_argument("--print-target", action="store_true")
    parser.add_argument("--oracle-bin-dir", type=Path, help="Directory containing the observed lavender_shift.exe")
    args = parser.parse_args()

    reg = tomllib.loads(GAMES_TOML.read_text(encoding="utf-8"))
    if args.game not in reg["games"]:
        sys.exit(f"Unknown game '{args.game}' in {GAMES_TOML}")
    cfg = reg["games"][args.game]
    if args.oracle_bin_dir:
        cfg["oracle_build_dir"] = str(args.oracle_bin_dir.resolve())

    code_root = ROOT / ".local" / "truth" / args.game / "code"
    targets = re_build.targets(args.game, cfg, args.program)
    backends = ("ghidra", "zword") if args.backend == "both" else (args.backend,)
    if args.mode == "filter" and not args.filter.strip():
        parser.error("--mode filter requires --filter")
    if args.max_funcs < 0 or args.workers < 1:
        parser.error("Expected non-negative cap and positive worker count")
    if args.save_fixes and args.mode == "filter":
        parser.error("Filtered exports require a read-only project")
    manifests = []
    for target in targets:
        build = re_build.identity(args.game, cfg, target, code_root)
        for backend in backends:
            info = re_build.checked_zword(code_root, cfg, target) if backend == "zword" else None
            if args.print_target:
                print(f"game={args.game} selected={target} backend={backend} "
                      f"program={build['ghidra_program']} pe_sha256={build.get('pe_sha256')}"
                      + (f" binary_id={info['binary_id']}" if info else ""))
                continue
            out_dir = re_export.stage(code_root, target, backend)
            common = dict(game=args.game, cfg=cfg, target_prog=target, out_dir=out_dir,
                          mode=args.mode, filter_str=args.filter)
            settings = dict(filter=args.filter, exporter_sha256=re_build.sha256(Path(__file__)))
            if backend == "ghidra":
                tools = expand_path(cfg["ghidra_tools_dir"])
                ghidra, jdk = find_one(tools, "ghidra_*"), find_one(tools, "jdk-*")
                if not ghidra or not jdk:
                    sys.exit(f"Missing Ghidra or JDK under {tools}")
                classes = re_build.classes_json(cfg, target, args.classes_json)
                launcher = ghidra / "support" / ("analyzeHeadless.bat" if os.name == "nt" else "analyzeHeadless")
                settings.update(ghidra=str(ghidra), jdk=str(jdk), analysis=False,
                                launcher_sha256=re_build.sha256(launcher),
                                scripts={p.name: re_build.sha256(p) for p in SCRIPT_DIR.glob("*.java")},
                                fix_xenon=not args.no_fix_xenon, save_fixes=args.save_fixes,
                                classes_sha256=re_build.sha256(classes) if classes else None)
                # An explicitly requested persistent fix remains opt-in. Normal runs use an
                # independent project so two agents never contend for a writer on the vault.
                settings["isolated_project"] = not args.save_fixes
                with (nullcontext(cfg) if args.save_fixes else re_export.isolated_project(cfg, target)) as project:
                    common["cfg"] = project
                    rc = run_export_one(**common, classes_json=classes, run_fix_xenon=not args.no_fix_xenon,
                                        save_fixes=args.save_fixes, ghidra_dir=ghidra, jdk_dir=jdk)
            else:
                exe = expand_path(cfg["zword_tools_dir"]) / ("zword.exe" if os.name == "nt" else "zword")
                settings.update(workers=args.workers, max_funcs=args.max_funcs, loader="ELF64",
                                language=info["arch"], binary_id=info["binary_id"],
                                executable_sha256=re_build.sha256(exe))
                rc = run_zword_export_one(**common, code_root=code_root, prog_info=info, zword_exe=exe,
                                          workers=args.workers, max_funcs=args.max_funcs)
            if rc:
                sys.exit(rc)
            manifests.append(re_export.seal(out_dir, build, backend, args.mode, settings))

    for manifest in manifests:
        re_export.publish(manifest)
    if manifests and args.game == "fh1" and args.mode != "filter" and not args.max_funcs:
        generate_base_to_tu4_map(cfg, code_root)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(str(exc))
