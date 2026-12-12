#!/usr/bin/env python3
"""Build a local Zword workspace alongside Ghidra for FH1/FH2/FM3/FM4.

Wraps each game's unpacked Xbox 360 PowerPC PE (`base.bin`, `default.bin`,
`default_tu2_ghidra.pe`) into a PowerPC64 big-endian ELF with ShiftGlue
function starts, knowledge-base symbols, and RTTI vtables, then imports it
into the game's private Zword store under `%USERPROFILE%/PinyonZword/<game>`.

Usage:
  python tools/parity/zword-workspace.py --game fh1 --program both
  python tools/parity/zword-workspace.py --game fh1 --program tu4
  python tools/parity/zword-workspace.py --game fh2 --program tu2
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import time
import tomllib
import uuid
from pathlib import Path
from typing import Any

import re_build

ROOT = Path(__file__).resolve().parents[2]
GAMES_TOML = ROOT / "parity" / "games.toml"
sys.path.insert(0, str(Path(__file__).resolve().parent))
from xex_pe_to_elf import convert_pe_to_ppc64_elf  # noqa: E402


def expand_path(raw: str) -> Path:
    p = Path(os.path.expandvars(raw)).expanduser()
    return p if p.is_absolute() else (ROOT / p)


def _norm_addr(raw: str) -> int | None:
    s = raw.strip().lower()
    if s.startswith("sub_"):
        s = s[4:]
    if s.startswith("0x"):
        s = s[2:]
    if not re.fullmatch(r"[0-9a-f]{8}", s):
        return None
    return int(s, 16)


def resolve_zword_bin(cfg: dict[str, Any], name: str = "zword") -> Path:
    tools_dir = expand_path(cfg.get("zword_tools_dir", "C:/Users/neri/code/horizon1-recomp/.local/re/tools/zword"))
    exe = tools_dir / (f"{name}.exe" if os.name == "nt" else name)
    if not exe.is_file():
        sys.exit(
            f"Zword binary not found: {exe}\n"
            f"Build zword (`cargo +1.98.1 build --release --locked --bin zword --bin zword-mcp`) "
            f"and copy both executables into {tools_dir}."
        )
    return exe


def collect_symbols(
    game: str,
    cfg: dict[str, Any],
    target_prog: str,
    code_root: Path,
) -> tuple[dict[int, str], dict[int, str], dict[str, int]]:
    """Gather ShiftGlue function starts, KB named symbols, and RTTI vtables."""
    funcs: dict[int, str] = {}
    datas: dict[int, str] = {}
    stats = {"shiftglue_starts": 0, "kb_named": 0, "ghidra_named": 0, "vtables": 0}
    oracle_repo = expand_path(cfg["oracle_repo"]) if cfg.get("oracle_repo") else None

    # 1. ShiftGlue generated function starts (exact boundaries matching recompilation)
    init_cpp = re_build.init_cpp(cfg, target_prog)
    if init_cpp:
        text = init_cpp.read_text(encoding="utf-8", errors="replace")
        for addr_hex, sym_name in re.findall(r"\{ 0x([0-9A-Fa-f]{8}), (\w+) \}", text):
            funcs.setdefault(int(addr_hex, 16), sym_name)
        stats["shiftglue_starts"] = len(funcs)

    # 2. Existing Ghidra symbols.json (if already exported for this game/program)
    #    Brings in any extra function boundaries and genuinely named functions so
    #    Ghidra vs Zword compare on the same symbol namespace.
    ghidra_syms_path = re_build.export_dir(code_root, target_prog, prefer_index=True) / "symbols.json"
    if ghidra_syms_path.is_file():
        try:
            sj = json.loads(ghidra_syms_path.read_text(encoding="utf-8"))
            for item in sj.get("functions", []):
                addr = _norm_addr(str(item.get("addr", "")))
                name = str(item.get("name", "")).strip()
                if addr is None or not name:
                    continue
                is_default = bool(re.match(r"^(?:FUN_|sub_|thunk_FUN_)[0-9A-Fa-f]+$", name))
                if not is_default:
                    funcs[addr] = name
                    stats["ghidra_named"] += 1
                else:
                    funcs.setdefault(addr, name)
        except Exception as exc:
            print(f"[zword-workspace] warning: failed reading {ghidra_syms_path}: {exc}", file=sys.stderr)

    # 3. Knowledge base (`kb.py symbols`, `fh1-symbols.toml`, `fh2-symbols.toml`, `findings/*.toml`)
    if oracle_repo and oracle_repo.is_dir():
        b2t: dict[int, int] = {}
        if target_prog == "tu4":
            map_path = code_root / "addr_map_base_to_tu4.json"
            if map_path.is_file():
                try:
                    doc = json.loads(map_path.read_text(encoding="utf-8"))
                    for k, v in doc.get("base_to_tu4", {}).items():
                        ka, va = _norm_addr(k), _norm_addr(v)
                        if ka is not None and va is not None:
                            b2t[ka] = va
                except Exception:
                    pass

        kb_py = oracle_repo / "tools" / "re" / "kb.py"
        if kb_py.is_file():
            try:
                raw = subprocess.check_output(
                    [sys.executable, "-I", str(kb_py), "symbols"],
                    text=True,
                    encoding="utf-8",
                )
                kb = json.loads(raw)
                for sub, name in kb.get("names", {}).items():
                    base_addr = _norm_addr(sub)
                    if base_addr is None:
                        continue
                    addr = b2t.get(base_addr) if target_prog == "tu4" else base_addr
                    if addr is not None:
                        clean = " ".join(str(name).split())
                        if clean:
                            funcs[addr] = clean
                            stats["kb_named"] += 1
            except Exception as exc:
                print(f"[zword-workspace] warning: kb.py symbols failed: {exc}", file=sys.stderr)

        for sym_toml in (
            oracle_repo / "config" / "fh2-symbols.toml",
            oracle_repo / "config" / "mod" / "fh1-symbols.toml",
        ):
            if sym_toml.is_file() and (
                (game == "fh2" and "fh2" in sym_toml.name)
                or (game == "fh1" and "fh1" in sym_toml.name and target_prog == "base")
            ):
                try:
                    st = tomllib.loads(sym_toml.read_text(encoding="utf-8"))
                    for sym_k, sym_v in st.get("symbols", {}).items():
                        vals = sym_v if isinstance(sym_v, list) else [sym_v]
                        for val in vals:
                            if isinstance(val, int) and 0x82000000 <= val <= 0x84000000:
                                funcs[val] = sym_k
                                stats["kb_named"] += 1
                except Exception:
                    pass

        # RTTI vtables from classes.json
        classes_path = re_build.classes_json(cfg, target_prog)
        if classes_path and classes_path.is_file():
            try:
                for entry in json.loads(classes_path.read_text(encoding="utf-8")):
                    vt = _norm_addr(str(entry.get("vtable", "")))
                    cls = str(entry.get("class", "")).strip()
                    if vt is not None and cls:
                        datas.setdefault(vt, f"vtable_{cls}")
                        stats["vtables"] += 1
            except Exception:
                pass

    return funcs, datas, stats


def run_zword_json(zword_exe: Path, args: list[str]) -> dict[str, Any]:
    proc = subprocess.run(
        [str(zword_exe), *args],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    if proc.returncode != 0:
        raise RuntimeError(
            f"zword {' '.join(args)} failed (rc={proc.returncode}):\n"
            f"stdout: {proc.stdout[:1000]}\nstderr: {proc.stderr[:1000]}"
        )
    return json.loads(proc.stdout)


def build_program(
    *,
    game: str,
    cfg: dict[str, Any],
    target_prog: str,
    zword_exe: Path | None,
    store_dir: Path,
    code_root: Path,
    elf_only: bool,
    build_strings: bool,
    run_sweep: bool,
    workers: int,
) -> dict[str, Any]:
    pe_path = re_build.pe_path(cfg, target_prog)
    identity = re_build.identity(game, cfg, target_prog, code_root)
    zword_dir = code_root / "zword" / uuid.uuid4().hex
    zword_dir.mkdir(parents=True, exist_ok=False)
    elf_path = zword_dir / f"{game}_{target_prog}.elf"

    t0 = time.perf_counter()
    funcs, datas, sym_stats = collect_symbols(game, cfg, target_prog, code_root)
    elf_stats = convert_pe_to_ppc64_elf(
        pe_path,
        elf_path,
        func_symbols=funcs,
        data_symbols=datas,
    )
    t_elf = time.perf_counter() - t0
    print(
        f"[zword-workspace] built {elf_path.name} from {pe_path.name} in {t_elf:.2f}s "
        f"(sections={elf_stats['sections']}, funcs={elf_stats['func_symbols']}, "
        f"vtables={elf_stats['data_symbols']}, sources={sym_stats})"
    )

    record: dict[str, Any] = {
        "game": game,
        "program": target_prog,
        "source_pe": str(pe_path),
        "pe_sha256": re_build.sha256(pe_path),
        "build": identity,
        "loader": "ELF64",
        "zword_sha256": re_build.sha256(zword_exe) if zword_exe else None,
        "elf_path": str(elf_path),
        "store_dir": str(store_dir),
        "arch": "ppc64",
        "elf_stats": elf_stats,
        "symbol_sources": sym_stats,
    }
    if elf_only or zword_exe is None:
        return record

    t1 = time.perf_counter()
    imp = run_zword_json(zword_exe, ["import", str(elf_path), "--store", str(store_dir)])
    t_imp = time.perf_counter() - t1
    binary_id = imp.get("binary_id") or imp.get("id")
    if not binary_id:
        raise RuntimeError(f"zword import did not return binary_id: {imp}")
    re_build.require(binary_id == re_build.sha256(elf_path), "Zword returned the wrong binary ID")
    record["binary_id"] = binary_id
    record["import_sec"] = round(t_imp, 3)
    record["format"] = imp.get("format", "")
    record["architecture"] = imp.get("architecture", "")
    print(
        f"[zword-workspace] imported into {store_dir} in {t_imp:.2f}s "
        f"(binary_id={binary_id}, arch={record['architecture']})"
    )

    if build_strings:
        t2 = time.perf_counter()
        sres = run_zword_json(zword_exe, ["strings-build", binary_id, "--store", str(store_dir)])
        t_str = time.perf_counter() - t2
        record["strings_index_id"] = sres.get("index_id")
        record["strings_count"] = sres.get("string_count")
        record["strings_build_sec"] = round(t_str, 3)
        print(
            f"[zword-workspace] built strings index in {t_str:.2f}s "
            f"(count={record['strings_count']})"
        )

    if run_sweep:
        t3 = time.perf_counter()
        prep = run_zword_json(zword_exe, ["sweep-prepare", binary_id, "--store", str(store_dir)])
        sweep_id = prep.get("sweep_id")
        if sweep_id:
            srun = run_zword_json(
                zword_exe,
                ["sweep-run", binary_id, sweep_id, "--store", str(store_dir), "--all", "--workers", str(workers)],
            )
            record["sweep_id"] = sweep_id
            record["sweep_sec"] = round(time.perf_counter() - t3, 3)
            record["sweep_summary"] = {
                k: srun.get(k)
                for k in ("status", "total_candidates", "completed", "complete", "partial", "failed")
                if k in srun
            }
            print(f"[zword-workspace] sweep finished in {record['sweep_sec']:.2f}s: {record['sweep_summary']}")

    return record


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--game", default="fh1")
    parser.add_argument(
        "--program",
        choices=[*re_build.PROGRAMS, "both"],
        default="auto",
        help="Executable build (FH2 TU2, otherwise base)",
    )
    parser.add_argument("--elf-only", action="store_true", help="Only build the PPC64 BE ELF; skip zword import")
    parser.add_argument("--no-strings", action="store_true", help="Skip zword strings-build after import")
    parser.add_argument("--sweep", action="store_true", help="Run a full whole-binary zword sweep after import")
    parser.add_argument("--workers", type=int, default=8, help="Worker count for --sweep (default: 8)")
    parser.add_argument("--print-target", action="store_true")
    args = parser.parse_args()

    reg = tomllib.loads(GAMES_TOML.read_text(encoding="utf-8"))
    if args.game not in reg["games"]:
        sys.exit(f"Unknown game '{args.game}' in {GAMES_TOML}")
    cfg = reg["games"][args.game]

    targets = re_build.targets(args.game, cfg, args.program)
    code_root = ROOT / ".local" / "truth" / args.game / "code"
    if args.print_target:
        for target in targets:
            print(f"game={args.game} selected={target} pe={re_build.pe_path(cfg, target)}")
        return
    zword_exe = None if args.elf_only else resolve_zword_bin(cfg, "zword")
    store_dir = expand_path(cfg["zword_store_dir"])
    manifest_path = code_root / "zword" / "manifest.json"
    manifest = re_build.read_json(manifest_path) if manifest_path.is_file() else {}
    re_build.require(manifest.get("game", args.game) == args.game, "Different Zword manifest title")
    programs = manifest.setdefault("programs", {})
    for target_prog in targets:
        rec = build_program(
            game=args.game,
            cfg=cfg,
            target_prog=target_prog,
            zword_exe=zword_exe,
            store_dir=store_dir,
            code_root=code_root,
            elf_only=args.elf_only,
            build_strings=not args.no_strings,
            run_sweep=args.sweep,
            workers=args.workers,
        )
        snapshot = Path(rec["elf_path"]).parent / "manifest.json"
        re_build.atomic_json(snapshot, rec)
        print(f"[zword-workspace] local snapshot: {snapshot}")
        programs[target_prog] = rec
    if args.elf_only:
        return

    manifest["game"] = args.game
    manifest["store_dir"] = str(store_dir)
    manifest["zword_exe"] = str(zword_exe) if zword_exe is not None else ""
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    re_build.atomic_json(manifest_path, manifest)
    print(f"[zword-workspace] wrote {manifest_path}")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(str(exc))
