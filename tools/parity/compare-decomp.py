#!/usr/bin/env python3
"""Compare Ghidra (PowerPC:BE:64:Xenon) vs Zword (ppc64) side-by-side on
the exact same Xbox 360 game functions.

Reads Ghidra's exported C pseudocode from `.local/truth/<game>/code/<prog>/decomp/`
and invokes Zword (`zword decompile-at`) on the matching addresses in the local
Zword store, measuring latency, completeness, line count, goto count, and
bad/unrecognized instruction counts. Writes a side-by-side Markdown report to
`.local/truth/<game>/code/comparisons/<run>.md` (gitignored).

Usage:
  python tools/parity/compare-decomp.py --game fh1 --program tu4 --sample 15
  python tools/parity/compare-decomp.py --game fh2 --program tu2 --filter CCarDynamics --sample 10
  python tools/parity/compare-decomp.py --game fh1 --program tu4 --addrs 0x82410000 0x82410100
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import time
import uuid
import tomllib
from dataclasses import dataclass
from pathlib import Path
from typing import Any

import re_build

ROOT = Path(__file__).resolve().parents[2]
GAMES_TOML = ROOT / "parity" / "games.toml"

_RE_GHIDRA_HDR = re.compile(
    r"^// @addr (0x[0-9a-fA-F]+)\s+@name (\S+)(?:\s+@size (\d+))?(?:\s+@class .*?)?(?:\s+@halt_baddata (\d+))?\s*$"
)


def expand_path(raw: str) -> Path:
    p = Path(os.path.expandvars(raw)).expanduser()
    return p if p.is_absolute() else (ROOT / p)


def norm_addr(raw: str) -> str:
    s = raw.strip().lower()
    if s.startswith("sub_"):
        s = s[4:]
    if s.startswith("0x"):
        s = s[2:]
    return f"0x{int(s, 16):08x}"


@dataclass
class GhidraFunc:
    addr: str
    name: str
    size: int
    halt_baddata: int
    source_file: str
    code: str


def load_ghidra_decomp_index(
    decomp_dir: Path,
    *,
    wanted_addrs: set[str] | None = None,
    filter_sub: str = "",
    max_scan: int = 0,
) -> dict[str, GhidraFunc]:
    """Parse Ghidra's exported `.c` files into an address -> GhidraFunc map."""
    found: dict[str, GhidraFunc] = {}
    if not decomp_dir.is_dir():
        return found
    fl = filter_sub.lower()
    for c_path in sorted(decomp_dir.glob("*.c")):
        text = c_path.read_text(encoding="utf-8", errors="replace")
        # Split on the header banner delimiter
        blocks = text.split("// =========================================================================\n")
        i = 1
        while i + 1 < len(blocks):
            hdr = blocks[i]
            body = blocks[i + 1]
            i += 2
            m = _RE_GHIDRA_HDR.search(hdr.partition("\n")[0])
            if not m:
                continue
            addr = norm_addr(m.group(1))
            name = m.group(2)
            size = int(m.group(3) or 0)
            hb = int(m.group(4) or 0)
            if wanted_addrs is not None and addr not in wanted_addrs:
                continue
            if fl and fl not in name.lower() and fl not in addr.lower() and fl not in c_path.name.lower():
                continue
            found[addr] = GhidraFunc(
                addr=addr,
                name=name,
                size=size,
                halt_baddata=hb,
                source_file=c_path.name,
                code=body.strip(),
            )
            if wanted_addrs is not None and len(found) >= len(wanted_addrs):
                return found
            if max_scan > 0 and len(found) >= max_scan:
                return found
    return found


def extract_zword_code(payload: dict[str, Any]) -> tuple[str, str, dict[str, Any]]:
    """Extract pseudocode string, status, and coverage from zword decompile-at JSON."""
    decomp = payload.get("decompilation") if isinstance(payload.get("decompilation"), dict) else payload
    status = str(decomp.get("status") or payload.get("status") or "unknown")
    coverage = decomp.get("coverage") if isinstance(decomp.get("coverage"), dict) else {}
    lines_raw = decomp.get("lines")
    if isinstance(lines_raw, list) and lines_raw:
        lines = [
            str(item.get("text", item)) if isinstance(item, dict) else str(item)
            for item in lines_raw
        ]
        return "\n".join(lines).strip(), status, coverage
    for key in ("pseudocode", "code", "text"):
        val = decomp.get(key)
        if isinstance(val, str) and val.strip():
            return val.strip(), status, coverage
    return "", status, coverage


def decompile_zword(
    zword_exe: Path,
    store_dir: Path,
    binary_id: str,
    addr: str,
) -> dict[str, Any]:
    t0 = time.perf_counter()
    proc = subprocess.run(
        [str(zword_exe), "decompile-at", binary_id, addr, "--store", str(store_dir)],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    ms = (time.perf_counter() - t0) * 1000.0
    if proc.returncode != 0:
        return {
            "ok": False,
            "status": "error",
            "ms": ms,
            "code": "",
            "error": (proc.stderr or proc.stdout).strip()[:400],
            "coverage": {},
        }
    try:
        payload = json.loads(proc.stdout)
    except Exception as exc:
        return {
            "ok": False,
            "status": "json_error",
            "ms": ms,
            "code": proc.stdout[:400],
            "error": str(exc),
            "coverage": {},
        }
    code, status, coverage = extract_zword_code(payload)
    decomp = payload.get("decompilation") if isinstance(payload.get("decompilation"), dict) else payload
    artifact_id = decomp.get("artifact_id")
    next_offset = decomp.get("next_offset")
    all_lines = code.splitlines() if code else []
    pages = 0
    while artifact_id and next_offset is not None and pages < 8:
        rproc = subprocess.run(
            [
                str(zword_exe),
                "read-decompilation",
                binary_id,
                addr,
                str(artifact_id),
                "--offset",
                str(next_offset),
                "--store",
                str(store_dir),
            ],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
        if rproc.returncode != 0:
            break
        try:
            rjson = json.loads(rproc.stdout)
        except Exception:
            break
        page_code, _, _ = extract_zword_code(rjson)
        if page_code:
            all_lines.extend(page_code.splitlines())
        rdecomp = rjson.get("decompilation") if isinstance(rjson.get("decompilation"), dict) else rjson
        next_offset = rdecomp.get("next_offset")
        pages += 1

    full_code = "\n".join(all_lines).strip()
    return {
        "ok": bool(full_code),
        "status": status,
        "ms": (time.perf_counter() - t0) * 1000.0,
        "code": full_code,
        "error": "",
        "coverage": coverage,
    }


def code_metrics(code: str) -> dict[str, int]:
    lines = [ln for ln in code.splitlines() if ln.strip()]
    return {
        "lines": len(lines),
        "gotos": len(re.findall(r"\bgoto\b", code)),
        "bad_insns": len(
            re.findall(r"halt_baddata|__opaque\(|unrecognized|unknown_op|UNIMPLEMENTED", code, re.IGNORECASE)
        ),
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--game", default="fh1")
    parser.add_argument("--program", choices=re_build.PROGRAMS, default="auto")
    parser.add_argument("--print-target", action="store_true")
    parser.add_argument("--addrs", nargs="*", default=[], help="Explicit hex addresses (e.g. 0x82410000)")
    parser.add_argument("--filter", default="", help="Substring filter on function name or class file")
    parser.add_argument("--sample", type=int, default=12, help="Number of functions to compare when --addrs omitted")
    parser.add_argument("--min-size", type=int, default=48, help="Minimum Ghidra function byte size when sampling")
    parser.add_argument("--max-size", type=int, default=1200, help="Maximum Ghidra function byte size when sampling")
    parser.add_argument("--snippet-lines", type=int, default=45, help="Max lines per side in Markdown report")
    parser.add_argument("--out", default="", help="Optional custom Markdown output path")
    args = parser.parse_args()

    reg = tomllib.loads(GAMES_TOML.read_text(encoding="utf-8"))
    if args.game not in reg["games"]:
        sys.exit(f"Unknown game '{args.game}' in {GAMES_TOML}")
    cfg = reg["games"][args.game]

    code_root = ROOT / ".local" / "truth" / args.game / "code"
    args.program, = re_build.targets(args.game, cfg, args.program, prefer_update=True)
    prog_info = re_build.checked_zword(code_root, cfg, args.program)
    zword_tools = expand_path(
        cfg.get("zword_tools_dir", "C:/Users/neri/code/horizon1-recomp/.local/re/tools/zword")
    )
    zword_exe = zword_tools / ("zword.exe" if os.name == "nt" else "zword")
    store_dir = expand_path(cfg.get("zword_store_dir", f"%USERPROFILE%/PinyonZword/{args.game}"))
    binary_id = prog_info["binary_id"]

    ghidra_decomp_dir = re_build.export_dir(code_root, args.program, verify_all=True) / "decomp"
    if args.print_target:
        print(f"game={args.game} selected={args.program} ghidra={ghidra_decomp_dir} zword={binary_id}")
        return
    wanted = {norm_addr(a) for a in args.addrs} if args.addrs else None
    g_map = load_ghidra_decomp_index(
        ghidra_decomp_dir,
        wanted_addrs=wanted,
        filter_sub=args.filter,
        max_scan=0 if wanted else max(args.sample * 10, 200),
    )

    selected: list[tuple[str, str, GhidraFunc | None]] = []
    if wanted:
        for a in [norm_addr(x) for x in args.addrs]:
            gf = g_map.get(a)
            selected.append((a, gf.name if gf else a, gf))
    else:
        # Prefer genuinely named, non-trivial functions within [min_size, max_size]
        candidates = list(g_map.values())
        good = [
            f
            for f in candidates
            if args.min_size <= f.size <= args.max_size
            and not re.match(r"^(?:FUN_|sub_|thunk_FUN_)[0-9A-Fa-f]+$", f.name)
        ]
        if len(good) < args.sample:
            good.extend(
                f for f in candidates if f not in good and f.size >= args.min_size
            )
        if len(good) < args.sample:
            good.extend(f for f in candidates if f not in good)
        for gf in good[: args.sample]:
            selected.append((gf.addr, gf.name, gf))

    if not selected:
        sys.exit(
            f"No functions selected (checked {ghidra_decomp_dir}). Pass --addrs 0x... explicitly or export Ghidra decomp first."
        )

    rows = []
    md_sections = []
    z_complete = z_partial = z_fail = 0
    g_clean = g_baddata = 0
    z_times: list[float] = []

    for addr, name, gf in selected:
        g_code = gf.code if gf else "// (not in Ghidra decomp export)"
        gm = code_metrics(g_code)
        if gf:
            if gf.halt_baddata > 0 or gm["bad_insns"] > 0:
                g_baddata += 1
            else:
                g_clean += 1

        zr = decompile_zword(zword_exe, store_dir, binary_id, addr)
        z_times.append(zr["ms"])
        zm = code_metrics(zr["code"])
        st = zr["status"]
        if st == "complete":
            z_complete += 1
        elif st == "partial":
            z_partial += 1
        else:
            z_fail += 1

        rows.append((addr, name, gf.size if gf else 0, gm, zr["status"], zm, zr["ms"]))

        g_snip = "\n".join(g_code.splitlines()[: args.snippet_lines])
        z_snip = "\n".join((zr["code"] or f"// {zr['error'] or 'empty output'}").splitlines()[: args.snippet_lines])
        md_sections.append(
            f"## `{addr}` â€” `{name}`\n\n"
            f"- **Ghidra (`PowerPC:BE:64:Xenon`)**: {gm['lines']} lines, {gm['gotos']} gotos, "
            f"{gm['bad_insns']} bad-insn markers"
            + (f" (`{gf.source_file}`, size={gf.size}B)" if gf else "")
            + "\n"
            f"- **Zword (`ppc64`)**: status=`{zr['status']}`, {zm['lines']} lines, {zm['gotos']} gotos, "
            f"{zm['bad_insns']} bad-insn markers, {zr['ms']:.1f} ms\n\n"
            f"### Ghidra\n```c\n{g_snip}\n```\n\n"
            f"### Zword\n```c\n{z_snip}\n```\n"
        )

    avg_ms = sum(z_times) / max(1, len(z_times))
    out_path = (
        Path(args.out)
        if args.out
        else (code_root / "comparisons" / f"{args.program}_{uuid.uuid4().hex}.md")
    )
    report = [
        f"# Ghidra vs Zword Comparison â€” `{args.game}` (`{args.program}`)\n",
        f"- Ghidra snapshot: `{ghidra_decomp_dir.parent.name}`, Zword SHA-256: `{binary_id}`\n",
        f"- Functions compared: **{len(selected)}**\n",
        f"- Ghidra (`PowerPC:BE:64:Xenon`): **{g_clean}** clean, **{g_baddata}** with `halt_baddata`\n",
        f"- Zword (`ppc64`): **{z_complete}** complete, **{z_partial}** partial, **{z_fail}** failed "
        f"(mean {avg_ms:.1f} ms / function)\n",
        "\n| Address | Function | Size | Ghidra lines / gotos / bad | Zword status | Zword lines / gotos / bad | Zword ms |\n",
        "| --- | --- | ---: | :---: | :---: | :---: | ---: |\n",
    ]
    for addr, name, sz, gm, zst, zm, zms in rows:
        report.append(
            f"| `{addr}` | `{name}` | {sz} | {gm['lines']} / {gm['gotos']} / {gm['bad_insns']} | "
            f"`{zst}` | {zm['lines']} / {zm['gotos']} / {zm['bad_insns']} | {zms:.1f} |\n"
        )
    report.append("\n---\n\n")
    report.extend(md_sections)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("x", encoding="utf-8") as output:
        output.write("".join(report))

    # Compact terminal summary
    print(f"[compare-decomp] {args.game}/{args.program}: compared {len(selected)} functions -> {out_path}")
    print(f"  Ghidra: clean={g_clean}, halt_baddata={g_baddata}")
    print(f"  Zword : complete={z_complete}, partial={z_partial}, failed={z_fail}, avg={avg_ms:.1f} ms/fn")
    for addr, name, sz, gm, zst, zm, zms in rows:
        print(
            f"  {addr} {name[:38]:38s} | G:{gm['lines']:3d}L/{gm['gotos']}g/{gm['bad_insns']}b "
            f"| Z:{zst:8s} {zm['lines']:3d}L/{zm['gotos']}g/{zm['bad_insns']}b ({zms:5.1f}ms)"
        )


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(str(exc))
