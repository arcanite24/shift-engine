#!/usr/bin/env python3
"""Build and maintain the local archival source-of-truth vault (`.local/truth/<game>/`).

Strictly gitignored. Populates:
  - `.local/truth/<game>/assets/` (junctions/links to local unpacked disc, TU, DLCs)
  - `.local/truth/<game>/assets/strings/` (decoded JSON dumps of ALL available `.str` locales)
  - `.local/truth/<game>/assets/ui4/` (structural `.bsg`/`.bgf` scene census & reachability tags)
  - `.local/truth/<game>/code/ghidra` (junction to local Ghidra project when present)
  - `.local/truth/<game>/manifest.json` (inventory of merged disc+TU+DLC DB tables/columns,
    XML tags/attributes, reachable vs dead-on-disc UI4 scenes, multi-locale string tables,
    and parsed FMOD `.fev` events/categories/snapshots)

Usage:
  python tools/parity/setup-truth.py --game fh1
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import re
import sqlite3
import struct
import subprocess
import sys
import tempfile
import tomllib
import xml.etree.ElementTree as ET
import zipfile
from collections import defaultdict
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[2]
GAMES_TOML = ROOT / "parity" / "games.toml"

_PLACEHOLDER_RE = re.compile(r"(?:%(?:\d+\$)?[+\-#0 ]*\d*(?:\.\d+)?[hlL]*[diuoxXfFeEgGcsp%]|\{\d+(?::[^}]+)?\})")

# Verified FM4 / Kinect / Natal / Autovista / Demo / Debug / Test leftover patterns on FH1 disc.
_DEAD_ON_DISC_PATTERNS = (
    "kinect",
    "natal",
    "world_tour",
    "worldtour",
    "mer_slsamg",
    "debug_",
    "dev_",
    "_dev_",
    "crashtest",
    "fonttest",
    "test_opacity",
    "1000_horizontest",
    "7_e3_loading",
    "_demo",
    "demo_",
    "placeholder",
    "min_memory",
    "205_d_cal_",
    "206_season_welcome",
    "243_c_cal_",
    "244_c_cal_",
)


def expand_path(raw: str) -> Path:
    if not raw:
        return Path("")
    p = Path(os.path.expandvars(raw)).expanduser()
    return p if p.is_absolute() else (ROOT / p)


def ensure_junction(link: Path, target: Path) -> bool:
    """Create a directory junction (Windows) or symlink (POSIX) without copying GBs."""
    if not target.exists():
        return False
    link.parent.mkdir(parents=True, exist_ok=True)
    if link.exists() or link.is_symlink():
        return True
    if os.name == "nt":
        res = subprocess.run(
            ["cmd", "/c", "mklink", "/J", str(link), str(target)],
            capture_output=True,
            text=True,
        )
        return res.returncode == 0
    link.symlink_to(target, target_is_directory=target.is_dir())
    return True


def string_hash(name: str) -> int:
    h = 0xFFFF
    for ch in name.lower().encode("ascii", errors="ignore"):
        h ^= ch
        h = ((h << 7) | (h >> 9)) & 0xFFFF
    return h


def parse_lsb2(data: bytes) -> dict[str, Any] | None:
    if len(data) < 20 or data[:4] != b"LSB2":
        return None
    s = struct.unpack(">I", data[12:16])[0]
    if s + 8 > len(data):
        return None
    chunk_size = struct.unpack(">I", data[s : s + 4])[0]
    chunk_end = s + chunk_size if chunk_size > 0 else len(data)
    if chunk_end > len(data):
        return None
    count = struct.unpack(">I", data[s + 4 : s + 8])[0]
    entries = s + 8
    pool = entries + 6 * (count + 1)
    if count > 0x10000 or pool > chunk_end:
        return None

    texts: dict[int, str] = {}
    for i in range(count):
        key = struct.unpack(">H", data[entries + 6 * i : entries + 6 * i + 2])[0]
        woff = struct.unpack(">I", data[entries + 6 * i + 2 : entries + 6 * i + 6])[0]
        at = pool + 2 * woff
        end = at
        while end + 2 <= chunk_end and data[end : end + 2] != b"\x00\x00":
            end += 2
        texts[key] = data[at:end].decode("utf-16-be", errors="replace")

    ids: dict[int, str] = {}
    if len(data) >= 0x1C:
        off1 = struct.unpack(">I", data[0x18:0x1C])[0]
        if off1 and off1 + 8 < len(data):
            sec1_size = struct.unpack(">I", data[off1 : off1 + 4])[0]
            sec1 = data[off1 : min(len(data), off1 + sec1_size)]
            for tok in sec1.split(b"\x00"):
                if len(tok) >= 3 and all(32 <= c < 127 for c in tok):
                    sid = tok.decode("ascii")
                    h = string_hash(sid)
                    if h in texts and (sid.startswith("IDS_") or h not in ids):
                        ids[h] = sid

    out_entries = []
    placeholder_keys = 0
    for k in sorted(texts.keys()):
        txt = texts[k]
        phs = [m.group(0) for m in _PLACEHOLDER_RE.finditer(txt) if m.group(0) != "%%"]
        if phs:
            placeholder_keys += 1
        entry: dict[str, Any] = {"hash": f"0x{k:04x}", "id": ids.get(k, ""), "text": txt}
        if phs:
            entry["placeholders"] = phs
        out_entries.append(entry)
    return {"count": len(out_entries), "placeholder_entries": placeholder_keys, "entries": out_entries}


def inspect_sqlite_schema(db_path: Path) -> dict[str, dict[str, Any]]:
    schema: dict[str, dict[str, Any]] = {}
    conn = sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)
    try:
        cur = conn.cursor()
        tables = [
            r[0]
            for r in cur.execute(
                "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name"
            ).fetchall()
        ]
        for t in tables:
            cols = [r[1] for r in cur.execute(f'PRAGMA table_info("{t}")').fetchall()]
            cnt = cur.execute(f'SELECT COUNT(*) FROM "{t}"').fetchone()[0]
            schema[t] = {"rows": cnt, "columns": cols}
    finally:
        conn.close()
    return schema


def merge_sqlite_into(
    target: dict[str, dict[str, Any]],
    db_path: Path,
    source_tag: str,
    is_delta: bool = False,
    replace: bool = False,
) -> int:
    """Merge a SQLite DB's tables & columns into `target`, preserving per-table & per-column source tags."""
    try:
        part = inspect_sqlite_schema(db_path)
    except Exception:
        if replace:
            raise
        return 0
    if replace:
        if is_delta or not part:
            raise ValueError(f"Invalid database replacement: {db_path}")
        target.clear()
    merged_tables = 0
    for tbl, info in part.items():
        merged_tables += 1
        if tbl not in target:
            target[tbl] = {
                "rows": info["rows"],
                "columns": list(info["columns"]),
                "source": source_tag,
                "column_sources": {c: source_tag for c in info["columns"]},
                "merged_from": [source_tag],
            }
        else:
            existing = target[tbl]
            if is_delta:
                existing["rows"] = int(existing["rows"]) + int(info["rows"])
            else:
                existing["rows"] = max(int(existing["rows"]), int(info["rows"]))
            col_sources = existing.setdefault("column_sources", {c: existing.get("source", "disc") for c in existing["columns"]})
            for c in info["columns"]:
                if c not in existing["columns"]:
                    existing["columns"].append(c)
                    col_sources[c] = source_tag
            mf = existing.setdefault("merged_from", [existing.get("source", source_tag)])
            if source_tag not in mf:
                mf.append(source_tag)
    return merged_tables


def collect_xml_tags(xml_paths: list[Path], category: str, collapse_indexed: bool = False,
                     asset_keys: dict[Path, str] | None = None) -> dict[str, Any]:
    tags: set[str] = set()
    attrs_by_tag: dict[str, set[str]] = defaultdict(set)
    file_count = 0
    failures = {}
    structural = {}
    scan_errors = {}
    idx_re = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*?)(\d+)$")
    for p in xml_paths:
        try:
            root = ET.parse(p).getroot()
            file_count += 1
            collapse_prefixes: set[str] = set()
            if collapse_indexed:
                prefix_nums: dict[str, set[str]] = defaultdict(set)
                for el in root.iter():
                    t = el.tag.split("}")[-1]
                    m = idx_re.match(t)
                    if m:
                        prefix_nums[m.group(1)].add(m.group(2))
                collapse_prefixes = {pfx for pfx, nums in prefix_nums.items() if len(nums) >= 3}
            for el in root.iter():
                t = el.tag.split("}")[-1]
                if collapse_prefixes:
                    m = idx_re.match(t)
                    if m and m.group(1) in collapse_prefixes:
                        t = m.group(1)
                tags.add(t)
                for a in el.attrib.keys():
                    attrs_by_tag[t].add(a.split("}")[-1])
        except Exception as exc:
            if asset_keys is not None:
                if not isinstance(exc, (ET.ParseError, LookupError, UnicodeError)):
                    raise
                from fh2_xml import scan_schema

                key = asset_keys[p]
                failures[key] = str(exc)
                try:
                    scan = scan_schema(key, p.read_bytes())
                except ValueError as scan_exc:
                    scan_errors[key] = str(scan_exc)
                    continue
                structural[key] = scan
                tags.update(scan["tag_counts"])
                for tag, names in scan["attributes_by_tag"].items():
                    attrs_by_tag[tag].update(names)
            continue
    return {
        "category": category,
        "files": file_count,
        **({"keys": [asset_keys[p] for p in xml_paths], "parse_errors": failures,
            "structure_only": structural, "scan_errors": scan_errors} if asset_keys is not None else {}),
        "tags": sorted(tags),
        "attributes_by_tag": {k: sorted(v) for k, v in sorted(attrs_by_tag.items())},
    }


def extract_ascii_identifiers(data: bytes) -> list[str]:
    out: list[str] = []
    seen: set[str] = set()
    for tok in data.split(b"\x00"):
        if 3 <= len(tok) <= 96 and all(32 <= b < 127 for b in tok):
            s = tok.decode("ascii")
            if s not in seen and any(c.isalpha() for c in s):
                seen.add(s)
                out.append(s)
    return out


# --- Pure-Python FMOD FEV1 Parser (mirrors libs/audio/src/fev.cpp) ---


class _FevReader:
    def __init__(self, data: bytes) -> None:
        self.data = data
        self.at = 0

    def need(self, n: int) -> bool:
        return self.at + n <= len(self.data)

    def skip(self, n: int) -> bool:
        if not self.need(n):
            return False
        self.at += n
        return True

    def u16(self) -> int | None:
        if not self.need(2):
            return None
        v = struct.unpack_from("<H", self.data, self.at)[0]
        self.at += 2
        return v

    def u32(self) -> int | None:
        if not self.need(4):
            return None
        v = struct.unpack_from("<I", self.data, self.at)[0]
        self.at += 4
        return v

    def str(self) -> str | None:
        ln = self.u32()
        if ln is None or ln > 1024 * 1024 or not self.need(ln):
            return None
        raw = self.data[self.at : self.at + ln]
        self.at += ln
        return raw.rstrip(b"\x00").decode("latin-1", errors="replace")


def _fev_skip_user_props(r: _FevReader) -> bool:
    cnt = r.u32()
    if cnt is None or cnt > 4096:
        return False
    for _ in range(cnt):
        if r.str() is None:
            return False
        tp = r.u32()
        if tp in (0, 1):
            if not r.skip(4):
                return False
        elif tp == 2:
            if r.str() is None:
                return False
        else:
            return False
    return True


def _fev_read_categories(r: _FevReader, out: list[str], prefix: str = "", depth: int = 0) -> bool:
    if depth > 32:
        return False
    name = r.str()
    if name is None or not r.skip(16):
        return False
    sub = r.u32()
    if sub is None or sub > 1024:
        return False
    full = f"{prefix}/{name}" if prefix else name
    out.append(full)
    for _ in range(sub):
        if not _fev_read_categories(r, out, full, depth + 1):
            return False
    return True


def _fev_skip_sound_instance(r: _FevReader) -> bool:
    # u16 + 14 x 4-byte fields = 58 bytes
    return r.skip(58)


def _fev_skip_envelope(r: _FevReader, version: int) -> bool:
    if not r.skip(4) or r.str() is None or not r.skip(8):
        return False
    if version >= 0x00400000 and not r.skip(4):
        return False
    pts = r.u32()
    if pts is None or pts > 65536:
        return False
    if not r.skip(pts * 12) or not r.skip(8):
        return False
    return True


def _fev_read_event(r: _FevReader, version: int, prefix: str, events: list[str]) -> bool:
    ev_type = r.u32()
    name = r.str()
    if ev_type is None or name is None:
        return False
    events.append(f"{prefix}/{name}")
    if version >= 0x00400000 and not r.skip(16):
        return False
    if not r.skip(24):
        return False
    if version >= 0x00400000 and not r.skip(4):
        return False
    if not r.skip(4):  # mode
        return False
    # 21 x 4B fixed 3D/mix fields (min/max dist + 6 speaker_level + 13 fields) + 16B tail = 100 bytes total.
    if not r.skip(100):
        return False
    if ev_type == 0x10:
        ic = r.u32()
        if ic is None or ic > 4096:
            return False
        for _ in range(ic):
            if not _fev_skip_sound_instance(r):
                return False
        cc = r.u32()
        if cc is None or cc > 256:
            return False
        for _ in range(cc):
            if r.str() is None:
                return False
        return True
    if ev_type == 0x08:
        lc = r.u32()
        if lc is None or lc > 256:
            return False
        for _ in range(lc):
            if not r.skip(6):
                return False
            ic = r.u16()
            ec = r.u16()
            if ic is None or ec is None:
                return False
            for _ in range(ic):
                if not _fev_skip_sound_instance(r):
                    return False
            for _ in range(ec):
                if not _fev_skip_envelope(r, version):
                    return False
        pc = r.u32()
        if pc is None or pc > 256:
            return False
        for _ in range(pc):
            if r.str() is None or not r.skip(24):
                return False
            sc = r.u32()
            if sc is None or sc > 4096 or not r.skip(sc * 4):
                return False
        if not _fev_skip_user_props(r):
            return False
        cc = r.u32()
        if cc is None or cc > 256:
            return False
        for _ in range(cc):
            if r.str() is None:
                return False
        return True
    return False


def _fev_read_group(r: _FevReader, version: int, prefix: str, events: list[str], depth: int = 0) -> bool:
    if depth > 32:
        return False
    name = r.str()
    if name is None or not _fev_skip_user_props(r):
        return False
    sub = r.u32()
    evc = r.u32()
    if sub is None or evc is None or sub > 4096 or evc > 4096:
        return False
    gpath = f"{prefix}/{name}"
    for _ in range(sub):
        if not _fev_read_group(r, version, gpath, events, depth + 1):
            return False
    for _ in range(evc):
        if not _fev_read_event(r, version, gpath, events):
            return False
    return True


def parse_fev_inventory(fev_path: Path) -> dict[str, Any]:
    """Parse FMOD FEV1 wavebanks, category tree, and event paths (with clean fallback)."""
    data = fev_path.read_bytes()
    if len(data) < 16 or data[:4] != b"FEV1":
        return {"project": fev_path.stem, "parsed": False, "wavebanks": [], "categories": [], "events": []}
    r = _FevReader(data)
    r.at = 4
    version = r.u32()
    _ma, _mb = r.u32(), r.u32()
    if version not in (0x00350000, 0x00370000, 0x00400000):
        return {"project": fev_path.stem, "parsed": False, "version": version, "wavebanks": [], "categories": [], "events": []}
    if version >= 0x00400000:
        meta = r.u32()
        if meta is None or not r.skip(meta * 8):
            return {"project": fev_path.stem, "parsed": False, "wavebanks": [], "categories": [], "events": []}
    project = r.str() or fev_path.stem

    wb_cnt = r.u32() or 0
    wavebanks: list[str] = []
    for _ in range(min(wb_cnt, 256)):
        if not r.skip(8):
            break
        if version >= 0x00400000 and not r.skip(8):
            break
        wb = r.str()
        if wb is None:
            break
        wavebanks.append(wb)

    categories: list[str] = []
    cats_ok = _fev_read_categories(r, categories)
    events: list[str] = []
    ev_ok = False
    if cats_ok:
        top = r.u32()
        if top is not None and top <= 1024:
            ev_ok = True
            for _ in range(top):
                if not _fev_read_group(r, version, project, events):
                    ev_ok = False
                    break

    return {
        "project": project,
        "version": f"0x{version:08x}",
        "parsed": ev_ok,
        "wavebanks": wavebanks,
        "categories": categories,
        "event_count": len(events),
        "events": events,
    }


def _load_xex_string_xrefs(code_dir: Path, tu2_path: Path | None = None) -> tuple[set[str], bool]:
    """Load string cross-references from base, tu4, and root code/strings_xrefs.json when present."""
    xex_texts: set[str] = set()
    has_tu4 = False
    for cand in (tu2_path,) if tu2_path else (
        code_dir / "strings_xrefs.json",
        code_dir / "base" / "strings_xrefs.json",
        code_dir / "tu4" / "strings_xrefs.json",
        code_dir / "tu2" / "strings_xrefs.json",
    ):
        if not cand.is_file():
            continue
        if tu2_path or cand.parent.name in ("tu4", "tu2"):
            has_tu4 = True
        try:
            entries = json.loads(cand.read_text(encoding="utf-8"))
            if isinstance(entries, list):
                for e in entries:
                    if isinstance(e, dict) and e.get("funcs") and e.get("text"):
                        xex_texts.add(str(e["text"]).lower())
        except Exception:
            continue
    return xex_texts, has_tu4


def _try_parse_loose_bgf_slides(bgf_path: Path, oracle_repo: Path) -> list[str]:
    """Extract BGF slide names from a loose `.bgf` file (using fh1-ui-scene-insert.py or ASCII fallback)."""
    slides: list[str] = []
    try:
        mod_path = oracle_repo / "tools" / "fh1-ui-scene-insert.py"
        if mod_path.is_file():
            spec = importlib.util.spec_from_file_location("fh1_bgf_mod", mod_path)
            if spec and spec.loader:
                mod = importlib.util.module_from_spec(spec)
                spec.loader.exec_module(mod)  # type: ignore[union-attr]
                if hasattr(mod, "parse_bgf"):
                    parsed = mod.parse_bgf(bgf_path.read_bytes())
                    for s in parsed.get("slides", []):
                        nm = s.get("name") if isinstance(s, dict) else str(s)
                        if nm:
                            slides.append(nm)
                    if slides:
                        return slides
    except Exception:
        pass
    # Clean fallback: uppercase/identifier slide tokens from binary payload.
    for tok in extract_ascii_identifiers(bgf_path.read_bytes()):
        if any(tok.upper().startswith(p) for p in ("INTRO", "OUTRO", "IDLE", "ACTIVE", "ACTIVATING", "COMPLETING", "FAIL", "SLIDE", "FOCUS", "SELECT", "HIGHLIGHT", "SHOW", "HIDE", "ON_", "OFF_")):
            slides.append(tok)
    return slides[:80]


def build_fh1_truth(cfg: dict[str, Any], truth_dir: Path) -> dict[str, Any]:
    assets_dir = truth_dir / "assets"
    code_dir = truth_dir / "code"
    oracles_dir = truth_dir / "oracles"
    for d in (
        assets_dir / "strings",
        assets_dir / "ui4",
        code_dir / "decomp",
        oracles_dir / "seeds",
        oracles_dir / "replays",
        oracles_dir / "ui",
        oracles_dir / "render",
        oracles_dir / "physics",
        oracles_dir / "gameplay",
        oracles_dir / "audio",
        truth_dir / "reports",
    ):
        d.mkdir(parents=True, exist_ok=True)

    disc_media = expand_path(cfg.get("disc_media_dir", ""))
    tu_media = expand_path(cfg.get("tu_media_dir", ""))
    state_root = expand_path(cfg.get("state_root", ""))
    ghidra_src = expand_path(cfg.get("ghidra_project_dir", ""))
    oracle_repo = expand_path(cfg.get("oracle_repo", ""))

    if not disc_media.is_dir():
        alt = ROOT / "out" / "play" / "media"
        if alt.is_dir():
            disc_media = alt

    linked = {
        "disc": ensure_junction(assets_dir / "disc", disc_media) if disc_media.is_dir() else False,
        "tu": ensure_junction(assets_dir / "tu", tu_media) if tu_media.is_dir() else False,
        "state": ensure_junction(assets_dir / "state", state_root) if state_root.is_dir() else False,
        "ghidra": ensure_junction(code_dir / "ghidra", ghidra_src) if ghidra_src.is_dir() else False,
    }

    manifest: dict[str, Any] = {
        "game": "fh1",
        "name": cfg["name"],
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "sources": {
            "disc_media": str(disc_media),
            "tu_media": str(tu_media),
            "state_root": str(state_root),
            "ghidra_project": str(ghidra_src),
            "oracle_repo": cfg.get("oracle_repo", ""),
            "linked": linked,
            "db_sources": [],
        },
        "db_schema": {},
        "string_locales": [],
        "string_tables": {},
        "ui4_scenes": {},
        "xml_schemas": {},
        "audio_banks": {"fev": [], "fsb": [], "fev_details": {}, "snapshots": []},
        "dlc_packages": [],
    }

    # 1. SQLite DB Schema: Base disc -> TU4 gamedb -> TU4 patches -> DLC *_merge.slt & rally.slt!
    db_schema: dict[str, dict[str, Any]] = {}
    db_sources_used: list[dict[str, Any]] = []

    disc_db = disc_media / "db" / "gamedb.slt"
    if disc_db.is_file():
        n = merge_sqlite_into(db_schema, disc_db, "disc", is_delta=False)
        db_sources_used.append({"source": "disc", "path": str(disc_db), "tables": n})

    tu_db = tu_media / "db" / "gamedb.slt"
    if tu_db.is_file():
        n = merge_sqlite_into(db_schema, tu_db, "tu", is_delta=False)
        db_sources_used.append({"source": "tu", "path": str(tu_db), "tables": n})
        manifest["sources"]["primary_db"] = str(tu_db)
    elif disc_db.is_file():
        manifest["sources"]["primary_db"] = str(disc_db)

    if (tu_media / "db" / "patch").is_dir():
        for p in sorted((tu_media / "db" / "patch").glob("*_merge.slt")):
            src_tag = f"tu_patch:{p.stem}"
            n = merge_sqlite_into(db_schema, p, src_tag, is_delta=True)
            db_sources_used.append({"source": src_tag, "path": str(p), "tables": n})

    # Discover DLC *_merge.slt & rally.slt across state_root, tu_media.parent/dlc, and rally_adapter cache.
    seen_slt_names: set[str] = set()
    dlc_slt_candidates: list[tuple[str, Path]] = []
    if state_root.is_dir():
        for p in sorted(state_root.rglob("*_merge.slt")):
            pkg = next((part for part in p.parts if len(part) >= 16 and part.startswith("4D5309C9")), p.stem)
            dlc_slt_candidates.append((f"dlc:{pkg}", p))
        for p in sorted(state_root.rglob("rally.slt")):
            dlc_slt_candidates.append(("dlc:rally", p))
    if tu_media.is_dir():
        cars_parent = tu_media.parent
        dlc_unpacked = cars_parent / "dlc"
        if dlc_unpacked.is_dir():
            for p in sorted(dlc_unpacked.rglob("*_merge.slt")):
                rel = p.relative_to(dlc_unpacked)
                pkg = rel.parts[0] if rel.parts else p.stem
                dlc_slt_candidates.append((f"dlc:{pkg}", p))
        rally_cache = cars_parent / "replay"
        if rally_cache.is_dir():
            for p in sorted(rally_cache.rglob("rally.slt")):
                dlc_slt_candidates.append(("dlc:rally", p))

    for src_tag, slt_path in dlc_slt_candidates:
        dedup_key = f"{src_tag}:{slt_path.name.lower()}"
        if dedup_key in seen_slt_names:
            continue
        seen_slt_names.add(dedup_key)
        n = merge_sqlite_into(db_schema, slt_path, src_tag, is_delta=True)
        if n > 0:
            db_sources_used.append({"source": src_tag, "path": str(slt_path), "tables": n})

    # Also attempt standard-compression ZIPs under state_root (skipping Xbox LZX method 21 gracefully).
    if state_root.is_dir():
        for zp in sorted(state_root.rglob("*.zip")):
            try:
                with zipfile.ZipFile(zp) as zf:
                    for info in zf.infolist():
                        if info.filename.lower().endswith("_merge.slt") and info.compress_type in (0, 8):
                            dedup_key = f"zip:{Path(info.filename).name.lower()}"
                            if dedup_key in seen_slt_names:
                                continue
                            seen_slt_names.add(dedup_key)
                            data = zf.read(info)
                            with tempfile.NamedTemporaryFile(suffix=".slt", delete=False) as tf:
                                tf.write(data)
                                tmp_p = Path(tf.name)
                            try:
                                src_tag = f"dlc:{zp.stem}"
                                n = merge_sqlite_into(db_schema, tmp_p, src_tag, is_delta=True)
                                if n > 0:
                                    db_sources_used.append({"source": src_tag, "path": f"{zp}!{info.filename}", "tables": n})
                            finally:
                                tmp_p.unlink(missing_ok=True)
            except Exception:
                continue

    manifest["db_schema"] = db_schema
    manifest["sources"]["db_sources"] = db_sources_used

    # 2. Decode ALL available `.str` locales (disc overlaid with TU4).
    locale_str_sources: dict[str, dict[str, tuple[Path, str]]] = defaultdict(dict)
    for label, base_d in (("disc", disc_media), ("tu", tu_media)):
        st_root = base_d / "stringtables"
        if not st_root.is_dir():
            continue
        for loc_dir in sorted(st_root.iterdir()):
            if not loc_dir.is_dir():
                continue
            loc = loc_dir.name.lower()
            for sp in sorted(loc_dir.glob("*.str")):
                locale_str_sources[loc][sp.stem.lower()] = (sp, label)

    manifest["string_locales"] = sorted(locale_str_sources.keys())
    str_tables_meta: dict[str, dict[str, Any]] = {}
    for loc, tbl_map in sorted(locale_str_sources.items()):
        loc_out_dir = assets_dir / "strings" / loc
        loc_out_dir.mkdir(parents=True, exist_ok=True)
        for tbl_name, (sp, src_label) in sorted(tbl_map.items()):
            parsed = parse_lsb2(sp.read_bytes())
            if not parsed:
                continue
            encoded_json = json.dumps(parsed, indent=2, ensure_ascii=False)
            (loc_out_dir / f"{tbl_name}.json").write_text(encoded_json, encoding="utf-8")
            if loc == "en":
                # Keep top-level assets/strings/<tbl>.json for backwards compatibility.
                (assets_dir / "strings" / f"{tbl_name}.json").write_text(encoded_json, encoding="utf-8")
            entry = str_tables_meta.setdefault(
                tbl_name,
                {"count": 0, "source": src_label, "locales": {}, "placeholder_entries": 0},
            )
            entry["locales"][loc] = parsed["count"]
            if loc == "en" or entry["count"] == 0:
                entry["count"] = parsed["count"]
                entry["source"] = src_label
                entry["placeholder_entries"] = parsed.get("placeholder_entries", 0)
    manifest["string_tables"] = dict(sorted(str_tables_meta.items()))

    # 3. Gather XML files & XEX string xrefs first so UI4 reachability tagging has full evidence.
    xml_groups: dict[str, list[Path]] = defaultdict(list)
    all_ref_xml_paths: list[Path] = []
    if tu_media.is_dir():
        if (tu_media / "gamemodes").is_dir():
            gms = sorted((tu_media / "gamemodes").rglob("*.xml"))
            xml_groups["gamemodes"].extend(gms)
            all_ref_xml_paths.extend(gms)
        ui_xmls = sorted(tu_media.glob("ui/*.xml"))
        xml_groups["ui_xml"].extend(ui_xmls)
        all_ref_xml_paths.extend(ui_xmls)
        xml_groups["physics_xml"].extend(sorted(tu_media.glob("physics/*.xml")))
        xml_groups["effects_xml"].extend(sorted(tu_media.glob("effects/*.xml")))
    if disc_media.is_dir():
        for sub in ("gamemodes", "ui"):
            if (disc_media / sub).is_dir():
                all_ref_xml_paths.extend(sorted((disc_media / sub).rglob("*.xml")))
    if state_root.is_dir():
        dlc_root = state_root / "user" / "0000000000000000" / cfg["title_id"] / "00000002"
        if dlc_root.is_dir():
            for pkg in sorted(dlc_root.iterdir()):
                if pkg.is_dir():
                    offers = [x.stem for x in (pkg / "Media").glob("*.puboffer")] if (pkg / "Media").is_dir() else []
                    manifest["dlc_packages"].append({"package_id": pkg.name, "offers": offers})
            cc_xmls = sorted(dlc_root.rglob("carchallenges_*.xml"))
            xml_groups["club_challenges"].extend(cc_xmls)
            rally_xmls = sorted(
                p
                for p in dlc_root.rglob("*.xml")
                if any(k in p.name.lower() for k in ("rally", "gamemode", "flow", "tod", "tracksettings", "surface"))
            )
            xml_groups["rally_xml"].extend(rally_xmls)
            all_ref_xml_paths.extend(rally_xmls)

    for cat, paths in sorted(xml_groups.items()):
        if paths:
            manifest["xml_schemas"][cat] = collect_xml_tags(paths, cat)

    # Index XML text & XEX strings_xrefs for UI4 scene reachability classification.
    xml_corpus_by_file: list[tuple[str, str]] = []
    for xp in all_ref_xml_paths:
        try:
            xml_corpus_by_file.append((xp.name, xp.read_text(encoding="utf-8", errors="ignore").lower()))
        except Exception:
            continue
    xex_strings, has_tu4_xrefs = _load_xex_string_xrefs(code_dir)

    unused_path = ROOT / "parity" / "fh1" / "known_unused.toml"
    known_unused = tomllib.loads(unused_path.read_text(encoding="utf-8")) if unused_path.is_file() else {}
    known_unused_scenes = {k.lower(): str(v) for k, v in known_unused.get("ui4_scenes", {}).items()}

    # 4. UI4 scenes (.bsg + .bgf inventory, structural JSON dump under assets/ui4/, & reachability tag).
    ui_scenes: dict[str, dict[str, Any]] = {}
    loose_bsg_paths: dict[str, Path] = {}
    disc_ui_zip = disc_media / "UI.zip"
    if disc_ui_zip.is_file():
        with zipfile.ZipFile(disc_ui_zip) as zf:
            bgf_sizes = {Path(n).stem.lower(): zf.getinfo(n).file_size for n in zf.namelist() if n.lower().endswith(".bgf")}
            for n in sorted(zf.namelist()):
                if n.lower().endswith(".bsg"):
                    stem = Path(n).stem
                    key = stem.lower()
                    ui_scenes[key] = {
                        "name": stem,
                        "source": "disc_zip",
                        "bsg_bytes": zf.getinfo(n).file_size,
                        "has_bgf": key in bgf_sizes,
                        "bgf_bytes": bgf_sizes.get(key, 0),
                    }
    for label, base_d in (("disc", disc_media), ("tu", tu_media)):
        if not base_d.is_dir():
            continue
        for bsg in sorted(base_d.rglob("*.bsg")):
            key = bsg.stem.lower()
            bgf = bsg.with_suffix(".bgf")
            loose_bsg_paths[key] = bsg
            ui_scenes[key] = {
                "name": bsg.stem,
                "source": label,
                "bsg_bytes": bsg.stat().st_size,
                "has_bgf": bgf.is_file(),
                "bgf_bytes": bgf.stat().st_size if bgf.is_file() else 0,
            }

    reachable_count = 0
    dead_count = 0
    for key, info in sorted(ui_scenes.items()):
        xml_refs = [fname for fname, txt in xml_corpus_by_file if key in txt]
        xex_ref = any(key in s for s in xex_strings) if xex_strings else False

        reachability = "reachable_retail"
        dead_reason = ""
        if key in known_unused_scenes:
            reachability = "dead_on_disc"
            dead_reason = known_unused_scenes[key]
        elif not xml_refs and not xex_ref:
            if any(pat in key for pat in _DEAD_ON_DISC_PATTERNS):
                reachability = "dead_on_disc"
                dead_reason = "FM4/Kinect/Demo/Debug/Test leftover with 0 XML and 0 XEX references"
            elif has_tu4_xrefs and info["source"] == "disc_zip":
                reachability = "dead_on_disc"
                dead_reason = "0 references in gamemodes/ui XMLs and 0 references in base+TU4 XEX strings_xrefs"

        if reachability == "dead_on_disc":
            dead_count += 1
        else:
            reachable_count += 1

        info["reachability"] = reachability
        info["refs_xml"] = xml_refs[:12]
        info["refs_xex"] = xex_ref
        if dead_reason:
            info["dead_reason"] = dead_reason

        # Extract structural BSG/BGF info into .local/truth/fh1/assets/ui4/<scene>.json.
        nodes: list[str] = []
        bgf_slides: list[str] = []
        if key in loose_bsg_paths:
            bsg_p = loose_bsg_paths[key]
            nodes = extract_ascii_identifiers(bsg_p.read_bytes())[:120]
            bgf_p = bsg_p.with_suffix(".bgf")
            if bgf_p.is_file():
                bgf_slides = _try_parse_loose_bgf_slides(bgf_p, oracle_repo)
        info["node_sample_count"] = len(nodes)
        info["bgf_slide_count"] = len(bgf_slides)

        scene_doc = {
            **info,
            "nodes": nodes,
            "bgf_slides": bgf_slides,
        }
        (assets_dir / "ui4" / f"{key}.json").write_text(json.dumps(scene_doc, indent=2) + "\n", encoding="utf-8")

    manifest["ui4_scenes"] = ui_scenes
    manifest["ui4_summary"] = {
        "total": len(ui_scenes),
        "reachable_retail": reachable_count,
        "dead_on_disc": dead_count,
    }

    # 5. Audio banks (.fev parsed for events/categories + .fsb + mixer snapshots).
    fev_paths: dict[str, Path] = {}
    fsb_set: set[str] = set()
    for base_d in (disc_media, tu_media, state_root):
        if not base_d.is_dir():
            continue
        for p in sorted(base_d.rglob("*.fev")):
            fev_paths[p.name] = p
        for p in sorted(base_d.rglob("*.fsb")):
            fsb_set.add(p.name)

    fev_details: dict[str, Any] = {}
    total_fev_events = 0
    for fname, fp in sorted(fev_paths.items()):
        inv = parse_fev_inventory(fp)
        fev_details[fname] = inv
        total_fev_events += int(inv.get("event_count", 0))

    snapshots: set[str] = set()
    for base_d in (disc_media, tu_media):
        if not base_d.is_dir():
            continue
        for snap_xml in base_d.rglob("*mixersnapshots*.xml"):
            try:
                root = ET.parse(snap_xml).getroot()
                for child in root:
                    tag = child.tag.split("}")[-1]
                    if child.attrib.get("group") or child.attrib.get("Group"):
                        snapshots.add(tag)
                    else:
                        nm = child.attrib.get("name") or child.attrib.get("Name")
                        if nm and tag.lower().endswith("snapshot"):
                            snapshots.add(nm)
            except Exception:
                continue

    manifest["audio_banks"] = {
        "fev": sorted(fev_paths.keys()),
        "fsb": sorted(fsb_set),
        "fev_events_total": total_fev_events,
        "fev_details": fev_details,
        "snapshots": sorted(snapshots),
    }

    manifest_path = truth_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return manifest


def fh2_overlay(sources):
    """Map mounted file names to extracted copies. TU media.zip and STFS root are distinct namespaces."""
    paths, origins = {}, {}
    for source, prefix in (("unpacked_disc", "media/"), ("disc_media", "media/"),
                           ("update_dir", ""), ("tu_media", "media/")):
        root = Path(sources[source])
        seen = set()
        for path in sorted(root.rglob("*")):
            if path.suffix.lower() not in {".xml", ".bsg", ".bgf", ".fbf", ".fev", ".fsb"} or not path.is_file():
                continue
            rel = path.relative_to(root).as_posix()
            key = rel.lower()
            if source == "unpacked_disc" and key.startswith("ui4/"):
                key = "ui/" + key[4:]  # the extraction label for the UI.zip archive
            key = prefix + key
            if key in seen:
                raise ValueError(f"ambiguous normalized inventory key {source}/{key}")
            seen.add(key)
            with path.open("rb") as f:
                sha = hashlib.file_digest(f, "sha256").hexdigest()
            info = dict(source=source, path=rel, bytes=path.stat().st_size, sha256=sha)
            if key in origins:
                info["shadows"] = origins[key]
            paths[key], origins[key] = path, info
    return paths, origins


def fh2_xml_groups(paths):
    groups = defaultdict(list)
    named = {"gamemodes": "gamemodes", "gametunablesettings": "gametunablesettings", "carchallenges": "carchallenges",
             "physics": "physics_xml", "effects": "effects_xml", "ui": "ui_xml", "camera": "camera_xml",
             "renderscenarios": "renderscenarios_xml", "audio": "audio_xml", "speech": "speech_xml"}
    for key, path in sorted(paths.items()):
        if not key.endswith(".xml"):
            continue
        if key.startswith("media/tracks/anthem/"):
            category = "track_xml"
        elif key.startswith("media/tracks/"):
            category = "other_tracks_xml"
        else:
            category = named.get(key.removeprefix("media/").split("/")[0], "other_xml")
        groups[category].append(path)
    keys = {p: k for k, p in paths.items()}
    return {cat: collect_xml_tags(files, cat, collapse_indexed=True, asset_keys=keys)
            for cat, files in sorted(groups.items())}


def fh2_scene_files(paths, origins):
    scenes = {}
    for key, path in sorted(paths.items()):
        if not key.endswith(".bsg"):
            continue
        name = path.stem.lower()
        if name in scenes:
            raise ValueError(f"ambiguous UI4 scene stem {name}: {scenes[name]['bsg_key']}, {key}")
        # BGF and FBF can be updated independently of the BSG, even at identical byte sizes.
        scene = dict(name=path.stem, source=origins[key]["source"])
        for suffix in ("bsg", "bgf", "fbf"):
            sibling = key[:-3] + suffix
            scene["has_" + suffix] = sibling in paths
            if sibling in paths:
                scene[suffix + "_key"] = sibling
                scene[suffix + "_bytes"] = origins[sibling]["bytes"]
                scene[suffix + "_source"] = origins[sibling]["source"]
        scenes[name] = scene
    return scenes


def fh2_audio_inventory(paths, origins, schemas):
    # Keep every physical key. Collapse only exact same-name, same-payload aliases for scoring.
    by_name = defaultdict(lambda: defaultdict(list))
    snapshots = set()
    errors = {name for group in schemas.values() for name in group["parse_errors"]}
    for key, p in sorted(paths.items()):
        if key.endswith((".fev", ".fsb")):
            by_name[p.name.lower()][origins[key]["sha256"]].append(key)
        elif key.endswith(".xml") and "mixersnapshots" in p.name.lower() and key not in errors:
            for child in ET.parse(p).getroot():
                tag = child.tag.split("}")[-1]
                if child.attrib.get("group") or child.attrib.get("Group"):
                    snapshots.add(tag)
                else:
                    name = child.attrib.get("name") or child.attrib.get("Name")
                    if name and tag.lower().endswith("snapshot"):
                        snapshots.add(name)
    fev, fsb, aliases, files = {}, [], {}, {}
    for name, variants in sorted(by_name.items()):
        for keys in variants.values():
            label = paths[keys[0]].name if len(variants) == 1 else keys[0]
            files[label] = keys[0]
            if len(keys) > 1:
                aliases[label] = keys[1:]
            if name.endswith(".fev"):
                fev[label] = parse_fev_inventory(paths[keys[0]])
            else:
                fsb.append(label)
    return dict(fev=sorted(fev), fsb=sorted(fsb), fev_details=fev, snapshots=sorted(snapshots),
                fev_events_total=sum(item.get("event_count", 0) for item in fev.values()),
                files=files, aliases=aliases)


def build_fh2_truth(cfg: dict[str, Any], truth_dir: Path, *, inventory_only=False) -> dict[str, Any]:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from coverage_inputs import atomic_json, manifest_errors, source_digest
    from re_build import export_dir

    assets_dir = truth_dir / "assets"
    code_dir = truth_dir / "code"
    oracles_dir = truth_dir / "oracles"
    for d in (
        assets_dir / "strings",
        assets_dir / "ui4",
        code_dir / "decomp",
        oracles_dir / "seeds",
        oracles_dir / "replays",
        oracles_dir / "ui",
        oracles_dir / "render",
        oracles_dir / "physics",
        oracles_dir / "gameplay",
        oracles_dir / "audio",
        truth_dir / "reports",
    ):
        d.mkdir(parents=True, exist_ok=True)

    disc_media = expand_path(cfg.get("disc_media_dir", ""))
    unpacked_disc = expand_path(cfg.get("unpacked_disc_dir", ""))
    tu_media = expand_path(cfg.get("tu_media_dir", ""))
    update_dir = expand_path(cfg.get("update_dir", ""))
    ghidra_src = expand_path(cfg.get("ghidra_project_dir", ""))
    oracle_repo = expand_path(cfg.get("oracle_repo", ""))

    linked = {
        "disc": disc_media.is_dir(),
        "unpacked_disc": unpacked_disc.is_dir(),
        "tu": tu_media.is_dir(),
        "update": update_dir.is_dir(),
        "ghidra": (code_dir / "ghidra").is_dir() if inventory_only else ensure_junction(code_dir / "ghidra", ghidra_src),
    }

    manifest: dict[str, Any] = {
        "game": "fh2",
        "name": cfg["name"],
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "sources": {
            "disc_media": str(disc_media),
            "unpacked_disc": str(unpacked_disc),
            "tu_media": str(tu_media),
            "update_dir": str(update_dir),
            "ghidra_project": str(ghidra_src),
            "oracle_repo": cfg.get("oracle_repo", ""),
            "linked": linked,
            "db_sources": [],
        },
        "db_schema": {},
        "string_locales": [],
        "string_tables": {},
        "ui4_scenes": {},
        "xml_schemas": {},
        "audio_banks": {"fev": [], "fsb": [], "fev_details": {}, "snapshots": []},
        "dlc_packages": [],
    }

    # 1. SQLite DB Schema: Base disc gamedb.slt -> TU2 unpacked gamedb.slt.
    xrefs = export_dir(code_dir, "tu2", prefer_index=True) / "strings_xrefs.json"
    manifest["inventory_version"] = 2
    manifest["source_digest"] = source_digest(ROOT, manifest["sources"], xrefs)
    db_schema: dict[str, dict[str, Any]] = {}
    db_sources_used: list[dict[str, Any]] = []
    disc_db = disc_media / "db" / "gamedb.slt"
    if not disc_db.is_file():
        raise FileNotFoundError(disc_db)
    n = merge_sqlite_into(db_schema, disc_db, "disc", replace=True)
    db_sources_used.append({"source": "disc", "path": str(disc_db), "tables": n})
    tu_db = tu_media / "db" / "gamedb.slt"
    if not tu_db.is_file():
        raise FileNotFoundError(tu_db)
    n = merge_sqlite_into(db_schema, tu_db, "tu", replace=True)
    db_sources_used.append({"source": "tu", "path": str(tu_db), "tables": n})
    manifest["sources"]["primary_db"] = str(tu_db)
    manifest["db_schema"] = db_schema
    manifest["sources"]["db_sources"] = db_sources_used

    # 2. Decode ALL shipping `.str` locales (unpacked disc overlaid with TU2; exclude DEV/LOC debug packs).
    locale_str_sources: dict[str, dict[str, tuple[Path, str]]] = defaultdict(dict)
    for label, base_d in (("disc", unpacked_disc), ("tu", tu_media)):
        st_root = base_d / "stringtables"
        if not st_root.is_dir():
            continue
        for loc_dir in sorted(st_root.iterdir()):
            if not loc_dir.is_dir():
                continue
            loc = loc_dir.name.lower()
            if loc in ("dev", "loc"):
                continue
            for sp in sorted(loc_dir.glob("*.str")):
                locale_str_sources[loc][sp.stem.lower()] = (sp, label)

    manifest["string_locales"] = sorted(locale_str_sources.keys())
    str_tables_meta: dict[str, dict[str, Any]] = {}
    for loc, tbl_map in sorted(locale_str_sources.items()):
        loc_out_dir = assets_dir / "strings" / loc
        loc_out_dir.mkdir(parents=True, exist_ok=True)
        for tbl_name, (sp, src_label) in sorted(tbl_map.items()):
            parsed = parse_lsb2(sp.read_bytes())
            if not parsed:
                continue
            if not inventory_only:
                encoded_json = json.dumps(parsed, indent=2, ensure_ascii=False)
                (loc_out_dir / f"{tbl_name}.json").write_text(encoded_json, encoding="utf-8")
                if loc == "en":
                    (assets_dir / "strings" / f"{tbl_name}.json").write_text(encoded_json, encoding="utf-8")
            entry = str_tables_meta.setdefault(
                tbl_name,
                {"count": 0, "source": src_label, "locales": {}, "placeholder_entries": 0},
            )
            entry["locales"][loc] = parsed["count"]
            if loc == "en" or entry["count"] == 0:
                entry["count"] = parsed["count"]
                entry["source"] = src_label
                entry["placeholder_entries"] = parsed.get("placeholder_entries", 0)
    manifest["string_tables"] = dict(sorted(str_tables_meta.items()))

    # 3. Resolve by normalized virtual path before reading XML, scene components or banks.
    paths, origins = fh2_overlay(manifest["sources"])
    manifest["asset_origins"] = origins
    manifest["xml_schemas"] = fh2_xml_groups(paths)
    xml_corpus_by_file = []
    for group in manifest["xml_schemas"].values():
        for key in group["keys"]:
            if key not in group["parse_errors"]:
                xml_corpus_by_file.append((key, ET.tostring(ET.parse(paths[key]).getroot(), encoding="unicode").lower()))
    xex_strings, _ = _load_xex_string_xrefs(code_dir, xrefs)
    if not xex_strings:
        raise ValueError("TU2 string index missing or empty")

    unused_path = ROOT / "parity" / "fh2" / "known_unused.toml"
    known_unused = tomllib.loads(unused_path.read_text(encoding="utf-8")) if unused_path.is_file() else {}
    known_unused_scenes = {k.lower(): str(v) for k, v in known_unused.get("ui4_scenes", {}).items()}

    # 4. Scene membership comes from BSG files. Other assets remain visible in asset_origins.
    ui_scenes = fh2_scene_files(paths, origins)
    reachability_counts = {"reachable_retail": 0, "dead_on_disc": 0, "unresolved": 0}
    for key, info in sorted(ui_scenes.items()):
        xml_refs = [fname for fname, txt in xml_corpus_by_file if key in txt]
        xex_ref = any(key in s for s in xex_strings) if xex_strings else False
        reachability = "reachable_retail"
        dead_reason = ""
        if key in known_unused_scenes:
            reachability = "dead_on_disc"
            dead_reason = known_unused_scenes[key]
        elif not xml_refs and not xex_ref:
            if any(pat in key for pat in _DEAD_ON_DISC_PATTERNS):
                reachability = "dead_on_disc"
                dead_reason = "FM4/Kinect/Demo/Debug/Test leftover with 0 XML and 0 XEX references"
            else:
                # Runtime-generated scene names may have no direct static xref.
                reachability = "unresolved"
        reachability_counts[reachability] += 1
        info["reachability"] = reachability
        info["refs_xml"] = xml_refs[:12]
        info["refs_xex"] = xex_ref
        if dead_reason:
            info["dead_reason"] = dead_reason

        # ASCII tokens are hints. Structural scene inspection is handled by shift-re-tool.
        samples = {part: extract_ascii_identifiers(paths[info[part + "_key"]].read_bytes())[:120]
                   for part in ("bsg", "bgf", "fbf") if info["has_" + part]}
        info["identifier_samples"] = {part: len(tokens) for part, tokens in samples.items()}
        scene_doc = {**info, "identifiers": samples}
        if not inventory_only:
            (assets_dir / "ui4" / f"{key}.json").write_text(json.dumps(scene_doc, indent=2) + "\n", encoding="utf-8")

    manifest["ui4_scenes"] = ui_scenes
    manifest["ui4_summary"] = {"total": len(ui_scenes), **reachability_counts}

    # 5. Audio snapshots and banks, including STFS-root aliases.
    manifest["audio_banks"] = fh2_audio_inventory(paths, origins, manifest["xml_schemas"])

    errors = manifest_errors(manifest)
    if errors:
        raise ValueError(", ".join(errors))
    if manifest["source_digest"] != source_digest(ROOT, manifest["sources"], xrefs):
        raise ValueError("Inventory changed during inspection")
    atomic_json(truth_dir / "manifest.json", manifest)
    return manifest


def main() -> None:
    parser = argparse.ArgumentParser(description="Initialize .local/truth/<game>/ archival source-of-truth vault.")
    parser.add_argument("--game", default="fh1", help="Game id in parity/games.toml (fh1, fh2, fm3, fm4)")
    parser.add_argument("--inventory-only", action="store_true", help="Refresh FH2 manifest without replacing sidecars")
    args = parser.parse_args()
    if args.inventory_only and args.game != "fh2":
        parser.error("--inventory-only is currently supported for FH2")

    reg = tomllib.loads(GAMES_TOML.read_text(encoding="utf-8"))
    if args.game not in reg.get("games", {}):
        sys.exit(f"Unknown game '{args.game}'; expected one of: {', '.join(reg['games'].keys())}")
    cfg = reg["games"][args.game]
    truth_dir = ROOT / ".local" / "truth" / args.game

    if args.game == "fh1":
        m = build_fh1_truth(cfg, truth_dir)
        ui_s = m.get("ui4_summary", {})
        print(
            f"[setup-truth] fh1 ready at {truth_dir}\n"
            f"  DB tables:     {len(m['db_schema'])} (merged from {len(m['sources']['db_sources'])} SQLite sources)\n"
            f"  String tables: {len(m['string_tables'])} across {len(m['string_locales'])} locales ({', '.join(m['string_locales'][:8])}...)\n"
            f"  UI4 scenes:    {ui_s.get('total', 0)} ({ui_s.get('reachable_retail', 0)} reachable_retail, {ui_s.get('dead_on_disc', 0)} dead_on_disc)\n"
            f"  XML groups:    {len(m['xml_schemas'])} ({sum(v['files'] for v in m['xml_schemas'].values())} files)\n"
            f"  Audio banks:   {len(m['audio_banks']['fev'])} .fev ({m['audio_banks']['fev_events_total']} events), "
            f"{len(m['audio_banks']['fsb'])} .fsb, {len(m['audio_banks']['snapshots'])} snapshots\n"
            f"  DLC packages:  {len(m['dlc_packages'])}\n"
            f"  Linked trees:  {m['sources']['linked']}"
        )
    elif args.game == "fh2":
        m = build_fh2_truth(cfg, truth_dir, inventory_only=args.inventory_only)
        ui_s = m.get("ui4_summary", {})
        print(
            f"[setup-truth] fh2 ready at {truth_dir}\n"
            f"  DB tables:     {len(m['db_schema'])} (merged from {len(m['sources']['db_sources'])} SQLite sources)\n"
            f"  String tables: {len(m['string_tables'])} across {len(m['string_locales'])} locales ({', '.join(m['string_locales'][:8])}...)\n"
            f"  UI4 scenes:    {ui_s.get('total', 0)} ({ui_s['reachable_retail']} reachable_retail, {ui_s['unresolved']} unresolved, {ui_s['dead_on_disc']} dead_on_disc)\n"
            f"  XML groups:    {len(m['xml_schemas'])} ({sum(v['files'] for v in m['xml_schemas'].values())} strict, "
            f"{sum(len(v['structure_only']) for v in m['xml_schemas'].values())} structure only, "
            f"{sum(len(v['scan_errors']) for v in m['xml_schemas'].values())} unresolved)\n"
            f"  Audio banks:   {len(m['audio_banks']['fev'])} .fev ({m['audio_banks']['fev_events_total']} events), "
            f"{len(m['audio_banks']['fsb'])} .fsb, {len(m['audio_banks']['snapshots'])} snapshots, "
            f"{sum(len(v) for v in m['audio_banks']['aliases'].values())} aliases\n"
            f"  Linked trees:  {m['sources']['linked']}"
        )
    else:
        for sub in ("assets", "code/decomp", "oracles/ui", "oracles/render", "oracles/physics", "oracles/gameplay", "oracles/audio", "reports"):
            (truth_dir / sub).mkdir(parents=True, exist_ok=True)
        ghidra_src = expand_path(cfg.get("ghidra_project_dir", ""))
        if ghidra_src.is_dir():
            ensure_junction(truth_dir / "code" / "ghidra", ghidra_src)
        manifest = {
            "game": args.game,
            "name": cfg["name"],
            "generated_at": datetime.now(timezone.utc).isoformat(),
            "oracle_kind": cfg.get("oracle_kind"),
            "oracle_repo": cfg.get("oracle_repo"),
            "rom_dir": cfg.get("rom_dir"),
        }
        (truth_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        print(f"[setup-truth] initialized vault skeleton for {args.game} at {truth_dir}")


if __name__ == "__main__":
    main()
