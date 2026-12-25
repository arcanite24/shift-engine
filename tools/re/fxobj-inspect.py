#!/usr/bin/env python3
"""Multi-game Xbox 360 ForzaTech .fxobj shader inspector and XenosRecomp wrapper.

Supports FH1, FH2, and FM3 via parity/games.toml (--game fh1|fh2|fm3) and indexes
both per-effect .fxobj files and monolithic multi-technique .fxobj files (such as
FM3's shaders_v11.fxobj) by (fxobj, technique/pass, microcode_hash).

Reads only the player's locally extracted .fxobj files configured in parity/games.toml.

Examples:
  python tools/re/fxobj-inspect.py --game fh1 --effect H_VBLND_DECAL_OPAC_NORM --stage ps --decompile
  python tools/re/fxobj-inspect.py --game fm3 --effect shaders_v11 --technique body
  python tools/re/fxobj-inspect.py --game fh2 --glob "*badge*" --list
  python tools/re/fxobj-inspect.py --file path/to/shaders_v11.fxobj --index-json
"""
from __future__ import annotations

import argparse
import fnmatch
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import tomllib
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parents[2]
GAMES_TOML = REPO / "parity" / "games.toml"
FXLITE_MAGIC = b"\xa3\xd7\x01\x41"

REG_SET_NAMES = {0: "b", 1: "i", 2: "c", 3: "s"}
USAGE_NAMES = {
    0: "POSITION", 1: "BLENDWEIGHT", 2: "BLENDINDICES", 3: "NORMAL", 4: "PSIZE",
    5: "TEXCOORD", 6: "TANGENT", 7: "BINORMAL", 8: "TESSFACTOR", 9: "POSITIONT",
    10: "COLOR", 11: "FOG", 12: "DEPTH", 13: "SAMPLE",
}


def resolve_repo_path(raw: str, repo_root: Path = REPO) -> Path:
    path = Path(os.path.expandvars(raw)).expanduser()
    return path if path.is_absolute() else repo_root / path


def load_game_registry(games_toml: Path = GAMES_TOML) -> dict[str, Any]:
    return tomllib.loads(games_toml.read_text(encoding="utf-8"))


def get_game_config(game: str, games_toml: Path = GAMES_TOML) -> dict[str, Any]:
    reg = load_game_registry(games_toml)
    games = reg.get("games", {})
    if game not in games:
        supported = ", ".join(sorted(games))
        raise KeyError(f"Unknown game '{game}' in {games_toml} (configured: {supported})")
    return games[game]


def resolve_shader_search_dirs(
    game: str = "fh1",
    games_toml: Path = GAMES_TOML,
    extra_dirs: list[Path] | None = None,
) -> list[Path]:
    """Resolve local shader search directories for --game fh1|fh2|fm3|fm4 from parity/games.toml."""
    cfg = get_game_config(game, games_toml)
    repo_root = games_toml.resolve().parents[1] if games_toml.parent.name == "parity" else REPO
    candidates: list[Path] = []
    if extra_dirs:
        candidates.extend(extra_dirs)

    oracle_repo = cfg.get("oracle_repo")
    if oracle_repo:
        repo = resolve_repo_path(oracle_repo, repo_root)
        candidates.extend([
            repo / ".local" / "re" / "world" / "all" / "shaders" / "track",
            repo / ".local" / "re" / "world" / "all" / "shaders",
            repo / ".local" / "game" / "base" / "media" / "shaders",
            repo / ".local" / "game" / "disc" / "Media" / "Shaders",
            repo / ".local" / "game" / "disc" / "media" / "shaders",
        ])

    for key in ("disc_media_dir", "tu_media_dir", "unpacked_disc_dir"):
        raw = cfg.get(key)
        if not raw:
            continue
        media_dir = resolve_repo_path(raw, repo_root)
        candidates.extend([
            media_dir / "shaders",
            media_dir / "Shaders",
        ])

    # Deduplicate case-insensitively while preserving priority order.
    deduped: list[Path] = []
    seen: set[str] = set()
    for p in candidates:
        key = str(p.resolve(strict=False)).casefold()
        if key in seen:
            continue
        seen.add(key)
        deduped.append(p)
    return deduped


def resolve_xenos_recomp(
    game: str = "fh1",
    games_toml: Path = GAMES_TOML,
) -> tuple[Path, Path]:
    """Locate XenosRecomp.exe and shader_common.h across shift-engine and configured oracle repos."""
    roots: list[Path] = [REPO]
    try:
        reg = load_game_registry(games_toml)
        games = reg.get("games", {})
        for g in (game, "fh1"):
            repo_raw = (games.get(g) or {}).get("oracle_repo")
            if repo_raw:
                roots.append(resolve_repo_path(repo_raw))
    except OSError:
        pass

    fallback = (
        REPO / ".local" / "tools" / "XenosRecomp" / "build" / "XenosRecomp" / "XenosRecomp.exe",
        REPO / ".local" / "tools" / "XenosRecomp" / "XenosRecomp" / "shader_common.h",
    )
    for root in roots:
        exe = root / ".local" / "tools" / "XenosRecomp" / "build" / "XenosRecomp" / "XenosRecomp.exe"
        hdr = root / ".local" / "tools" / "XenosRecomp" / "XenosRecomp" / "shader_common.h"
        if exe.is_file() and hdr.is_file():
            return exe, hdr
    return fallback


def find_fxobj_files(
    pattern: str | None = None,
    *,
    game: str = "fh1",
    search_dirs: list[Path] | None = None,
    games_toml: Path = GAMES_TOML,
) -> list[Path]:
    roots = search_dirs if search_dirs is not None else resolve_shader_search_dirs(game, games_toml)
    found: list[Path] = []
    seen: set[str] = set()
    for root in roots:
        if not root.exists():
            continue
        for p in root.rglob("*.fxobj"):
            key = str(p.resolve()).casefold()
            if key in seen:
                continue
            seen.add(key)
            if (
                pattern is None
                or fnmatch.fnmatch(p.stem.lower(), pattern.lower())
                or fnmatch.fnmatch(p.name.lower(), pattern.lower())
            ):
                found.append(p)
    found.sort(key=lambda x: (x.name.lower(), str(x).lower()))
    return found


def parse_ctab(data: bytes, ctab_base: int) -> dict[str, list[tuple[int, int, str]]]:
    """Parse Xenos D3DX constant table (big-endian) at ctab_base (after 'CTAB' fourcc)."""
    out: dict[str, list[tuple[int, int, str]]] = {"b": [], "i": [], "c": [], "s": []}
    try:
        _size, _creator, _ver, count, info_off = struct.unpack_from(">5I", data, ctab_base)
        if count > 512 or ctab_base + info_off + 20 * count > len(data):
            return out
        for i in range(count):
            name_off, reg_set, reg_idx, reg_cnt = struct.unpack_from(">IHHH", data, ctab_base + info_off + 20 * i)
            end = data.index(b"\0", ctab_base + name_off)
            name = data[ctab_base + name_off : end].decode("latin-1", errors="replace")
            bucket = REG_SET_NAMES.get(reg_set)
            if bucket is not None:
                out[bucket].append((reg_idx, reg_cnt, name))
        for k in out:
            out[k].sort(key=lambda t: t[0])
    except (struct.error, ValueError):
        pass
    return out


def parse_fxobj_techniques(data: bytes, shaders: list[dict[str, Any]]) -> list[dict[str, Any]]:
    """Parse Xbox 360 FXLite (0xA3D70141) technique and pass table, linking to shader containers."""
    magic_pos = data.find(FXLITE_MAGIC)
    if magic_pos < 0:
        return []
    base = magic_pos + 0x0C
    if base + 0x224 > len(data):
        return []

    tech_ptr_off = struct.unpack_from(">I", data, base + 0x200)[0]
    num_tech = struct.unpack_from(">I", data, base + 0x20C)[0]
    if num_tech == 0 or num_tech > 4096 or base + tech_ptr_off + 4 * num_tech > len(data):
        return []

    shader_by_offset: dict[int, dict[str, Any]] = {int(sh["offset"]): sh for sh in shaders}

    def read_cstr(rel: int) -> str:
        off = base + rel
        if off < 0 or off >= len(data):
            return ""
        end = data.find(b"\x00", off)
        if end < 0:
            return ""
        return data[off:end].decode("latin-1", errors="replace")

    def resolve_shader(rel: int) -> dict[str, Any] | None:
        if rel == 0 or rel == 0xFFFFFFFF:
            return None
        # FXLite shader wrapper precedes the 0x102A11xx container with an 8-byte header (u32 pad, u32 size).
        for delta in (8, 0):
            hit = shader_by_offset.get(base + rel + delta)
            if hit is not None:
                return hit
        return None

    bindings: list[dict[str, Any]] = []
    for t_idx in range(num_tech):
        toff = struct.unpack_from(">I", data, base + tech_ptr_off + 4 * t_idx)[0]
        if base + toff + 20 > len(data):
            break
        tname_off, t_npass, _t_nann, _t_ann_off, t_passes_off = struct.unpack_from(">5I", data, base + toff)
        tname = read_cstr(tname_off) or f"tech_{t_idx}"
        if t_npass > 256:
            break
        for p_idx in range(t_npass):
            poff = base + t_passes_off + 20 * p_idx
            if poff + 20 > len(data):
                break
            pname_off, _p_nann, p_state_off, _p_u3, _p_u4 = struct.unpack_from(">5I", data, poff)
            pname = read_cstr(pname_off) or f"p{p_idx}"
            st_off = base + p_state_off
            if st_off + 0x50 > len(data):
                continue
            vs_rel, ps_rel = struct.unpack_from(">2I", data, st_off + 0x48)
            vs_sh = resolve_shader(vs_rel)
            ps_sh = resolve_shader(ps_rel)
            tp_label = f"{tname}/{pname}" if pname else tname
            if vs_sh is not None and tp_label not in vs_sh["techniques"]:
                vs_sh["techniques"].append(tp_label)
            if ps_sh is not None and tp_label not in ps_sh["techniques"]:
                ps_sh["techniques"].append(tp_label)
            bindings.append({
                "technique_index": t_idx,
                "technique": tname,
                "pass_index": p_idx,
                "pass": pname,
                "technique_pass": tp_label,
                "vs_index": vs_sh["index"] if vs_sh is not None else None,
                "ps_index": ps_sh["index"] if ps_sh is not None else None,
                "vs_microcode_hash": vs_sh["microcode_hash"] if vs_sh is not None else None,
                "ps_microcode_hash": ps_sh["microcode_hash"] if ps_sh is not None else None,
            })
    return bindings


def parse_fxobj_shaders(path: Path) -> list[dict[str, Any]]:
    data = path.read_bytes()
    out: list[dict[str, Any]] = []
    at = 0
    end_len = len(data)
    while at + 36 <= end_len:
        flags = struct.unpack_from(">I", data, at)[0]
        if (flags & 0xFFFFFF00) != 0x102A1100:
            at += 4
            continue
        fl, vsz, psz, _unk0, cto, _unk1, so, f1c, f20 = struct.unpack_from(">9I", data, at)
        total = vsz + psz
        if not (36 <= total <= end_len - at and f1c == 0 and f20 == 0 and so + 24 <= vsz):
            at += 4
            continue
        stage = "vs" if (fl & 1) else "ps"
        po, ss = struct.unpack_from(">2I", data, at + so)
        if not (ss and ss % 12 == 0 and po <= psz and ss <= psz - po):
            at += 4
            continue
        code_start = at + vsz + po
        code = data[code_start : code_start + ss]
        raw_blob = data[at : at + total]
        elements = []
        if stage == "vs" and at + so + 36 <= at + total:
            v = struct.unpack_from(">9I", data, at + so)
            n_words = v[6] + v[7]
            if at + so + 36 + 4 * n_words <= at + total:
                words = struct.unpack_from(f">{n_words}I", data, at + so + 36)
                for x in words[v[6] :]:
                    elements.append((x & 0xFFF, USAGE_NAMES.get((x >> 12) & 0xF, str((x >> 12) & 0xF)), (x >> 16) & 0xF))
        ctab = (
            parse_ctab(data, at + cto + 4)
            if (cto > 0 and at + cto + 24 <= at + total)
            else {"b": [], "i": [], "c": [], "s": []}
        )
        out.append({
            "index": len(out),
            "offset": at,
            "stage": stage,
            "size": total,
            "code_bytes": len(code),
            "microcode_hash": hashlib.sha1(code).hexdigest(),
            "raw_blob": raw_blob,
            "code": code,
            "elements": elements,
            "ctab": ctab,
            "techniques": [],
        })
        at += total

    parse_fxobj_techniques(data, out)
    return out


def index_fxobj_file(path: Path) -> list[dict[str, Any]]:
    """Index all shader bindings in one .fxobj by (fxobj, technique/pass, microcode_hash)."""
    shaders = parse_fxobj_shaders(path)
    entries: list[dict[str, Any]] = []
    seen_keys: set[tuple[str, str, str, str]] = set()
    for sh in shaders:
        techs = sh["techniques"] or [f"container_{sh['index']}"]
        for tp in techs:
            if "/" in tp:
                tname, pname = tp.split("/", 1)
            else:
                tname, pname = tp, ""
            dedup_key = (path.name, tp, sh["stage"], sh["microcode_hash"])
            if dedup_key in seen_keys:
                continue
            seen_keys.add(dedup_key)
            entries.append({
                "key": (path.name, tp, sh["microcode_hash"]),
                "fxobj": path.name,
                "fxobj_stem": path.stem,
                "path": path,
                "technique": tname,
                "pass": pname,
                "technique_pass": tp,
                "qualified_name": f"{path.stem}::{tp}",
                "stage": sh["stage"],
                "container_index": sh["index"],
                "microcode_hash": sh["microcode_hash"],
                "shader": sh,
            })
    return entries


def build_multi_technique_index(
    *,
    game: str = "fh1",
    files: list[Path] | None = None,
    search_dirs: list[Path] | None = None,
    games_toml: Path = GAMES_TOML,
) -> dict[str, Any]:
    """Build a multi-game shader index keyed by (fxobj, technique/pass, microcode_hash) and raw microcode."""
    fx_files = files if files is not None else find_fxobj_files(
        None, game=game, search_dirs=search_dirs, games_toml=games_toml
    )
    entries: list[dict[str, Any]] = []
    by_key: dict[tuple[str, str, str], list[dict[str, Any]]] = {}
    by_code: dict[bytes, list[dict[str, Any]]] = {}
    by_hash: dict[str, list[dict[str, Any]]] = {}

    for f in fx_files:
        for entry in index_fxobj_file(f):
            entries.append(entry)
            by_key.setdefault(entry["key"], []).append(entry)
            by_code.setdefault(entry["shader"]["code"], []).append(entry)
            by_hash.setdefault(entry["microcode_hash"], []).append(entry)

    return {
        "game": game,
        "files": fx_files,
        "entries": entries,
        "by_key": by_key,
        "by_code": by_code,
        "by_hash": by_hash,
    }


def decompile_blob(
    raw_blob: bytes,
    out_dir: Path | None,
    stem: str,
    compact: bool = True,
    *,
    game: str = "fh1",
    games_toml: Path = GAMES_TOML,
) -> str:
    xenos_recomp, shader_common = resolve_xenos_recomp(game, games_toml)
    if not xenos_recomp.exists() or not shader_common.exists():
        return f"[XenosRecomp unavailable at {xenos_recomp}]"
    with tempfile.TemporaryDirectory(prefix="fxobj_recomp_") as tmp:
        tmp_p = Path(tmp)
        in_bin = tmp_p / f"{stem}.xenos"
        out_cpp = (out_dir / f"{stem}.hlsl") if out_dir else (tmp_p / f"{stem}.hlsl")
        in_bin.write_bytes(raw_blob)
        res = subprocess.run(
            [str(xenos_recomp), str(in_bin), str(out_cpp), str(shader_common)],
            capture_output=True,
            text=True,
            check=False,
        )
        if res.returncode != 0 or not out_cpp.exists():
            return f"[XenosRecomp exit={res.returncode}: {(res.stderr or res.stdout).strip()}]"
        text = out_cpp.read_text(encoding="utf-8", errors="replace")
        marker = "#endif // SHADER_COMMON_H_INCLUDED"
        idx = text.find(marker)
        if idx >= 0:
            text = text[idx + len(marker) :].lstrip("\r\n")
        else:
            for anchor in ("\ncbuffer ", "\nstruct ", "\nvoid main", "\nfloat4 main", "\n["):
                aidx = text.find(anchor)
                if aidx > 2000:
                    text = text[aidx + 1 :]
                    break
        if compact:
            skip_re = re.compile(
                r"(^\s*#define\s+.*(Texture(2D|3D|Cube)|Sampler)DescriptorIndex|"
                r"^\s*uint\s+.*(Texture(2D|3D|Cube)|Sampler)DescriptorIndex|"
                r"^\s*(in|out)\s+float4\s+[io]TexCoord\d+\s*:|"
                r"^\s*oTexCoord\d+\s*=\s*0\.0;|"
                r"^\s*float4\s+r\d+\s*=\s*0\.0;)"
            )
            text = "\n".join(ln for ln in text.splitlines() if not skip_re.search(ln))
        return text


def _matches_technique(sh: dict[str, Any], pattern: str) -> bool:
    pat = pattern.lower()
    for tp in sh.get("techniques") or []:
        tname = tp.split("/", 1)[0].lower()
        if fnmatch.fnmatch(tp.lower(), pat) or fnmatch.fnmatch(tname, pat) or pat in tp.lower():
            return True
    return False


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="Inspect Xbox 360 ForzaTech .fxobj shaders across FH1/FH2/FM3 and decompile with XenosRecomp."
    )
    ap.add_argument("--game", default="fh1", help="Target game in parity/games.toml (fh1, fh2, fm3, fm4)")
    ap.add_argument("--games-toml", type=Path, default=GAMES_TOML, help="Path to parity/games.toml")
    ap.add_argument("--shader-dir", type=Path, action="append", default=None, help="Extra shader search directory")
    ap.add_argument("--effect", help="Exact or stem effect name (e.g. H_VBLND_DECAL_OPAC_NORM, shaders_v11)")
    ap.add_argument("--technique", help="Filter by FXLite technique or technique/pass name/glob (e.g. body, Default/*)")
    ap.add_argument("--glob", help="Glob pattern over .fxobj stems (e.g. '*VBLND*')")
    ap.add_argument("--file", type=Path, help="Explicit .fxobj file path")
    ap.add_argument("--list", action="store_true", help="List matching .fxobj files only")
    ap.add_argument("--index-json", action="store_true", help="Emit JSON index keyed by (fxobj, technique/pass, microcode_hash)")
    ap.add_argument("--stage", choices=["all", "vs", "ps"], default="all", help="Filter shader stage")
    ap.add_argument("--index", type=int, default=None, help="Inspect only one container index")
    ap.add_argument("--decompile", action="store_true", help="Decompile matched containers via XenosRecomp.exe")
    ap.add_argument("--out-dir", type=Path, default=None, help="Optional directory to write decompiled outputs")
    ap.add_argument("--max-lines", type=int, default=160, help="Max lines of decompiled shader printed per container")
    args = ap.parse_args(argv)

    search_dirs = resolve_shader_search_dirs(args.game, args.games_toml, extra_dirs=args.shader_dir)

    if args.file:
        files = [args.file]
    elif args.effect:
        files = find_fxobj_files(args.effect, game=args.game, search_dirs=search_dirs, games_toml=args.games_toml)
        if not files:
            files = find_fxobj_files(f"*{args.effect}*", game=args.game, search_dirs=search_dirs, games_toml=args.games_toml)
    else:
        files = find_fxobj_files(args.glob, game=args.game, search_dirs=search_dirs, games_toml=args.games_toml)

    if not files:
        print(f"No matching .fxobj files found for game={args.game}.", file=sys.stderr)
        return 1

    if args.list:
        for f in files:
            print(f)
        return 0

    if args.index_json:
        idx_data = build_multi_technique_index(game=args.game, files=files, games_toml=args.games_toml)
        records = []
        for e in idx_data["entries"]:
            if args.stage != "all" and e["stage"] != args.stage:
                continue
            if args.index is not None and e["container_index"] != args.index:
                continue
            if args.technique and not _matches_technique({"techniques": [e["technique_pass"]]}, args.technique):
                continue
            records.append({
                "key": list(e["key"]),
                "fxobj": e["fxobj"],
                "technique": e["technique"],
                "pass": e["pass"],
                "technique_pass": e["technique_pass"],
                "qualified_name": e["qualified_name"],
                "stage": e["stage"],
                "container_index": e["container_index"],
                "microcode_hash": e["microcode_hash"],
                "code_bytes": e["shader"]["code_bytes"],
                "samplers": [f"s{ri}={nm}" for ri, _rc, nm in e["shader"]["ctab"]["s"]],
            })
        print(json.dumps({"game": args.game, "count": len(records), "entries": records}, indent=2))
        return 0

    if args.out_dir:
        args.out_dir.mkdir(parents=True, exist_ok=True)

    for f in files:
        shaders = parse_fxobj_shaders(f)
        tech_set = {tp for sh in shaders for tp in sh.get("techniques") or []}
        print(f"=== {f} (game={args.game}, {len(shaders)} shader containers, {len(tech_set)} technique/pass bindings) ===")
        for sh in shaders:
            if args.stage != "all" and sh["stage"] != args.stage:
                continue
            if args.index is not None and sh["index"] != args.index:
                continue
            if args.technique and not _matches_technique(sh, args.technique):
                continue
            ctab = sh["ctab"]
            tech_str = ""
            if sh["techniques"]:
                shown_t = sh["techniques"][:6]
                more = f" (+{len(sh['techniques']) - 6} more)" if len(sh["techniques"]) > 6 else ""
                tech_str = f" tech=[{', '.join(shown_t)}{more}]"
            print(
                f"  [{sh['index']}] {sh['stage'].upper()} off=0x{sh['offset']:X} "
                f"blob={sh['size']}B code={sh['code_bytes']}B hash={sh['microcode_hash'][:12]}{tech_str}"
            )
            if sh["elements"]:
                els = ", ".join(f"{u}{idx}@0x{a:X}" for a, u, idx in sh["elements"])
                print(f"      vdecl: {els}")
            if ctab["s"]:
                sams = ", ".join(f"s{ri}={nm}" for ri, _rc, nm in ctab["s"])
                print(f"      samplers: {sams}")
            if ctab["c"]:
                consts = ", ".join(
                    f"c{ri}" + (f"..c{ri+rc-1}" if rc > 1 else "") + f"={nm}" for ri, rc, nm in ctab["c"]
                )
                print(f"      float4: {consts}")
            if ctab["b"] or ctab["i"]:
                bi = ", ".join(
                    [f"b{ri}={nm}" for ri, _rc, nm in ctab["b"]] + [f"i{ri}={nm}" for ri, _rc, nm in ctab["i"]]
                )
                print(f"      bool/int: {bi}")
            if args.decompile:
                stem = f"{f.stem}_{sh['index']:02d}_{sh['stage']}"
                txt = decompile_blob(sh["raw_blob"], args.out_dir, stem, game=args.game, games_toml=args.games_toml)
                lines = txt.splitlines()
                for ln in lines[: args.max_lines]:
                    print("      | " + ln)
                if len(lines) > args.max_lines:
                    print(f"      | ... ({len(lines) - args.max_lines} more lines; pass --out-dir or --max-lines)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
