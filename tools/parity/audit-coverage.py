#!/usr/bin/env python3
"""SPVA Pillar 1 — Automated Asset, Schema, XML, UI4 & Audio Coverage Auditor.

Compares `.local/truth/<game>/manifest.json` against comment-stripped C++ string
literals, SQL query AST tokens, scoped parser files, `parity/<game>/parser_bindings.toml`,
and `parity/<game>/known_unused.toml`.

Enforces:
  - Zero raw substring matching: comments (`//`, `/* ... */`) are stripped before
    scanning and only verified string literals, table-scoped SQL references, and
    machine-checked dynamic bindings count as coverage.
  - Runtime reachability gate: computes `#include` + exported-symbol reachability
    starting from `apps/` and `games/` entry roots. Any `libs/` translation unit
    with zero non-test callers is flagged as `staged_unwired` and gets 0% credit.
  - Zero cross-table SQL column leakage: a column `col` on `tbl` must be queried
    on `tbl` directly (or via `SELECT *` on `tbl` with identifier/literal usage
    in that same file), never leaked from another table.

Usage:
  python tools/parity/audit-coverage.py --game fh1
  python tools/parity/audit-coverage.py --self-test
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
import tempfile
import tomllib
import zipfile
from collections import Counter, defaultdict
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[2]
GAMES_TOML = ROOT / "parity" / "games.toml"

# 31 core retail gameplay/UI/world/DLC DB tables present in FH1 TU4 + DLC SQLite schemas.
FH1_KEY_DB_TABLES = {
    "Data_Car",
    "Data_CarBody",
    "Data_Engine",
    "List_CarMake",
    "CarClasses",
    "List_Country",
    "List_Wheels",
    "List_ColorClass",
    "List_ColorFinish",
    "Combo_Colors",
    "Events",
    "EventParticipants",
    "EventUIColors",
    "Races",
    "Tracks",
    "Environments",
    "AIPlayers",
    "CarChallenges",
    "CarChallengeTitles",
    "ContentOffers",
    "ContentOffersMapping",
    "MultiStageSeriesEvents",
    "MultiStageSeriesRaces",
    "RallyScoring",
    "RallyWristbandLevels",
    "Rewards_DriverLevelv3",
    "Rewards_EventPrizes",
    "Rewards_EventUnlock",
    "List_UpgradeSpringDamper",
    "List_UpgradeTireCompound",
    "List_UpgradeDrivetrainTransmission",
}

# 35 core retail gameplay/UI/world/road-trip/upgrade DB tables present in FH2 disc+TU2 SQLite schemas.
FH2_KEY_DB_TABLES = {
    "Data_Car",
    "Data_CarBody",
    "Data_Engine",
    "Data_Car_Buckets",
    "CarBuckets",
    "List_CarMake",
    "CarClasses",
    "List_Country",
    "List_Wheels",
    "List_ColorClass",
    "List_ColorFinish",
    "Combo_Colors",
    "Events",
    "CampaignEvents",
    "EventParticipants",
    "EventRestrictions",
    "EventUIColors",
    "EventHubs",
    "EventBonuses",
    "EventShowroomChallenges",
    "Tracks",
    "Environments",
    "AIPlayers",
    "BarnfindCars",
    "Perks",
    "RoadTrips",
    "RoadTripLocations",
    "RoadTripEventTypes",
    "DestinationEventSets",
    "DestinationEvents",
    "MultiStageSeriesEvents",
    "CareerWristbandLevels",
    "List_UpgradeSpringDamper",
    "List_UpgradeTireCompound",
    "List_UpgradeDrivetrainTransmission",
}

_SQL_KEYWORDS = {
    "select", "distinct", "from", "where", "join", "inner", "left", "right", "outer", "cross",
    "on", "and", "or", "not", "in", "is", "null", "as", "order", "by", "group", "having", "limit",
    "offset", "asc", "desc", "union", "all", "insert", "into", "values", "update", "set", "delete",
    "create", "table", "if", "exists", "case", "when", "then", "else", "end", "count", "sum",
    "min", "max", "avg", "coalesce", "ifnull", "cast", "like", "between", "pragma", "table_info",
    "true", "false", "rowid",
}

_CPP_KEYWORDS = {
    "if", "for", "while", "switch", "catch", "return", "sizeof", "alignof", "decltype",
    "static_assert", "else", "do", "try", "namespace", "class", "struct", "enum", "union",
    "template", "typename", "using", "static_cast", "dynamic_cast", "reinterpret_cast",
    "const_cast", "new", "delete", "throw", "operator", "true", "false", "nullptr",
    "const", "constexpr", "inline", "virtual", "override", "final", "noexcept",
    "extern", "static", "void", "int", "float", "double", "bool", "char", "short",
    "long", "unsigned", "signed", "auto", "public", "private", "protected",
}

_IDENT_RE = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
_INCLUDE_RE = re.compile(r'^\s*#\s*include\s*["<]([^">]+)[">]', re.MULTILINE)
_NAME_BEFORE_PAREN_RE = re.compile(r"(?:([A-Za-z_]\w*)::)?([A-Za-z_~]\w*)\s*\($")
_CAMEL_TO_SNAKE_1 = re.compile(r"(.)([A-Z][a-z]+)")
_CAMEL_TO_SNAKE_2 = re.compile(r"([a-z0-9])([A-Z])")


def _to_snake_lower(name: str) -> str:
    s1 = _CAMEL_TO_SNAKE_1.sub(r"\1_\2", name)
    return _CAMEL_TO_SNAKE_2.sub(r"\1_\2", s1).lower()


def strip_cpp_comments(src: str) -> str:
    """Strip all C/C++ `//` and `/* ... */` comments while preserving string/char/raw literals."""
    out: list[str] = []
    i = 0
    n = len(src)
    while i < n:
        ch = src[i]
        # Raw string literal R"delim(...)delim"
        if ch == "R" and i + 1 < n and src[i + 1] == '"':
            j = i + 2
            while j < n and src[j] not in '(" \t\r\n':
                j += 1
            if j < n and src[j] == "(":
                delim = src[i + 2 : j]
                end_seq = f"){delim}\""
                end_pos = src.find(end_seq, j + 1)
                if end_pos != -1:
                    out.append(src[i : end_pos + len(end_seq)])
                    i = end_pos + len(end_seq)
                    continue
        # Double-quoted string literal
        if ch == '"':
            j = i + 1
            while j < n:
                if src[j] == "\\" and j + 1 < n:
                    j += 2
                elif src[j] == '"':
                    j += 1
                    break
                else:
                    j += 1
            out.append(src[i:j])
            i = j
            continue
        # Single-quoted char literal
        if ch == "'":
            j = i + 1
            while j < n:
                if src[j] == "\\" and j + 1 < n:
                    j += 2
                elif src[j] == "'":
                    j += 1
                    break
                else:
                    j += 1
            out.append(src[i:j])
            i = j
            continue
        # Line comment //
        if ch == "/" and i + 1 < n and src[i + 1] == "/":
            i += 2
            while i < n and src[i] != "\n":
                i += 1
            out.append(" ")
            continue
        # Block comment /* ... */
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


def extract_string_literals(code_no_comments: str) -> list[str]:
    """Extract all C++ string literals, merging adjacent concatenated string literals (`"a" "b"` -> `"ab"`)."""
    literals: list[str] = []
    i = 0
    n = len(code_no_comments)
    while i < n:
        # Check raw string literal R"delim(...)delim"
        if code_no_comments[i] == "R" and i + 1 < n and code_no_comments[i + 1] == '"':
            j = i + 2
            while j < n and code_no_comments[j] not in '(" \t\r\n':
                j += 1
            if j < n and code_no_comments[j] == "(":
                delim = code_no_comments[i + 2 : j]
                end_seq = f"){delim}\""
                end_pos = code_no_comments.find(end_seq, j + 1)
                if end_pos != -1:
                    literals.append(code_no_comments[j + 1 : end_pos])
                    i = end_pos + len(end_seq)
                    continue
        if code_no_comments[i] == '"':
            parts: list[str] = []
            while i < n and code_no_comments[i] == '"':
                j = i + 1
                buf: list[str] = []
                while j < n:
                    c = code_no_comments[j]
                    if c == "\\" and j + 1 < n:
                        nxt = code_no_comments[j + 1]
                        if nxt == "n":
                            buf.append("\n")
                        elif nxt == "t":
                            buf.append("\t")
                        elif nxt == '"':
                            buf.append('"')
                        elif nxt == "\\":
                            buf.append("\\")
                        else:
                            buf.append(nxt)
                        j += 2
                    elif c == '"':
                        j += 1
                        break
                    else:
                        buf.append(c)
                        j += 1
                parts.append("".join(buf))
                # Skip whitespace to concatenate adjacent C++ string literals.
                k = j
                while k < n and code_no_comments[k] in " \t\r\n":
                    k += 1
                if k < n and code_no_comments[k] == '"':
                    i = k
                else:
                    i = j
                    break
            literals.append("".join(parts))
            continue
        i += 1
    return literals


def index_literal_tokens(literals: list[str]) -> set[str]:
    """Build exact lowercased literal set + basename/stem tokens for file paths (never raw arbitrary substrings)."""
    tokens: set[str] = set()
    for lit in literals:
        s = lit.strip()
        if not s:
            continue
        lo = s.lower()
        tokens.add(lo)
        # If literal looks like a path or filename, also register its filename and stem.
        if "/" in lo or "\\" in lo or "." in lo:
            norm = lo.replace("\\", "/")
            base = norm.rsplit("/", 1)[-1]
            if base:
                tokens.add(base)
                if "." in base:
                    stem = base.rsplit(".", 1)[0]
                    if stem:
                        tokens.add(stem)
    return tokens


def extract_sql_references(
    literals: list[str],
) -> tuple[set[str], dict[str, set[str]], set[str]]:
    """Extract table-scoped SQL table names, column references, and SELECT * tables from SQL string literals."""
    tables: set[str] = set()
    cols_by_table: dict[str, set[str]] = defaultdict(set)
    select_star_tables: set[str] = set()

    sql_trigger = re.compile(r"\b(?:select|insert\s+into|update|delete\s+from|pragma\s+table_info)\b", re.IGNORECASE)
    table_clause_re = re.compile(
        r"\b(?:from|join|into|update)\s+[\"`\[]?([A-Za-z_][A-Za-z0-9_]*)[\"`\]]?(?:\s+(?:as\s+)?([A-Za-z_][A-Za-z0-9_]*))?",
        re.IGNORECASE,
    )
    pragma_re = re.compile(r"table_info\s*\(\s*[\"'`\[]?([A-Za-z_][A-Za-z0-9_]*)[\"'`\]]?\s*\)", re.IGNORECASE)
    dotted_re = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\.([A-Za-z_][A-Za-z0-9_]*)\b")
    select_star_re = re.compile(r"\bselect\b[^;]*?\*", re.IGNORECASE)
    select_alias_star_re = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\.\*", re.IGNORECASE)

    for lit in literals:
        if not sql_trigger.search(lit):
            continue
        # 1. Discover tables & aliases inside this SQL statement.
        stmt_tables: list[str] = []
        alias_map: dict[str, str] = {}
        for m in table_clause_re.finditer(lit):
            tbl = m.group(1).lower()
            if tbl in _SQL_KEYWORDS:
                continue
            tables.add(tbl)
            stmt_tables.append(tbl)
            alias_map[tbl] = tbl
            al = m.group(2)
            if al and al.lower() not in _SQL_KEYWORDS:
                alias_map[al.lower()] = tbl
        for m in pragma_re.finditer(lit):
            tbl = m.group(1).lower()
            tables.add(tbl)
            stmt_tables.append(tbl)

        if not stmt_tables:
            continue

        # Detect SELECT * / SELECT alias.* on tables in this statement.
        alias_stars = [m.group(1).lower() for m in select_alias_star_re.finditer(lit)]
        if alias_stars:
            for al in alias_stars:
                if al in alias_map:
                    select_star_tables.add(alias_map[al])
        elif select_star_re.search(lit):
            # Ignore COUNT(*) which is not a column wildcard.
            no_count_star = re.sub(r"\bcount\s*\(\s*\*\s*\)", "", lit, flags=re.IGNORECASE)
            if select_star_re.search(no_count_star):
                for t in stmt_tables:
                    select_star_tables.add(t)

        # 2. Extract qualified `table_or_alias.column` references (assigned strictly to that table!).
        for m in dotted_re.finditer(lit):
            lhs = m.group(1).lower()
            col = m.group(2).lower()
            if col in _SQL_KEYWORDS:
                continue
            if lhs in alias_map:
                cols_by_table[alias_map[lhs]].add(col)

        # 3. Extract unqualified column identifiers AFTER stripping dotted `alias.col` spans
        # so qualified references on table A never leak onto table B in a JOIN.
        lit_no_dotted = dotted_re.sub(" ", lit)
        for tok in _IDENT_RE.findall(lit_no_dotted):
            lo = tok.lower()
            if lo in _SQL_KEYWORDS or lo in alias_map or lo in stmt_tables:
                continue
            for t in stmt_tables:
                cols_by_table[t].add(lo)

    return tables, cols_by_table, select_star_tables


def scan_source_files(file_paths: list[Path]) -> dict[Path, tuple[str, list[str]]]:
    """Read, strip comments, and extract string literals for a list of C++ source files."""
    cache: dict[Path, tuple[str, list[str]]] = {}
    for p in file_paths:
        if p in cache or not p.is_file():
            continue
        try:
            raw = p.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            continue
        stripped = strip_cpp_comments(raw)
        lits = extract_string_literals(stripped)
        cache[p] = (stripped, lits)
    return cache


def collect_repo_cpp_files(roots: list[str], base_root: Path = ROOT) -> list[Path]:
    exts = {".h", ".hpp", ".cpp", ".cc", ".c", ".glsl", ".frag", ".vert", ".comp"}
    out: list[Path] = []
    for rel in roots:
        base = base_root / rel
        if not base.is_dir():
            continue
        for p in sorted(base.rglob("*")):
            if not p.is_file() or p.suffix.lower() not in exts:
                continue
            rel_parts = p.relative_to(base_root).parts
            # Never count unit-test files (e.g. libs/cars/tests/*) as live runtime coverage!
            if "tests" in rel_parts:
                continue
            out.append(p)
    return out


def _extract_exported_symbols(code_no_comments: str) -> set[str]:
    """O(N) extractor of non-static C++ symbols defined outside anonymous namespaces."""
    syms: set[str] = set()
    n = len(code_no_comments)
    i = 0
    stmt_start = 0
    ns_depth = 0
    while i < n:
        ch = code_no_comments[i]
        if ch == '"' or ch == "'":
            q = ch
            i += 1
            while i < n:
                if code_no_comments[i] == "\\":
                    i += 2
                elif code_no_comments[i] == q:
                    i += 1
                    break
                else:
                    i += 1
            continue
        if ch == ";":
            stmt_start = i + 1
            i += 1
            continue
        if ch == "{":
            head = code_no_comments[stmt_start:i].strip()
            head_lines = [ln for ln in head.splitlines() if not ln.lstrip().startswith("#")]
            head = " ".join(head_lines).strip()
            if re.match(r"^namespace\s*$", head):
                # Skip anonymous namespace completely (internal linkage only).
                depth = 1
                i += 1
                while i < n and depth > 0:
                    c2 = code_no_comments[i]
                    if c2 == '"' or c2 == "'":
                        q = c2
                        i += 1
                        while i < n:
                            if code_no_comments[i] == "\\":
                                i += 2
                            elif code_no_comments[i] == q:
                                i += 1
                                break
                            else:
                                i += 1
                        continue
                    if c2 == "{":
                        depth += 1
                    elif c2 == "}":
                        depth -= 1
                    i += 1
                stmt_start = i
                continue
            if re.match(r"^namespace\s+[A-Za-z_]", head):
                ns_depth += 1
                i += 1
                stmt_start = i
                continue
            # Function / method / class definition outside anonymous namespace.
            if not re.match(r"^static\b", head):
                pidx = head.find("(")
                if pidx != -1:
                    m = _NAME_BEFORE_PAREN_RE.search(head[: pidx + 1])
                    if m:
                        cls, fn = m.group(1), m.group(2)
                        if cls and cls not in _CPP_KEYWORDS:
                            syms.add(cls)
                        if fn and fn not in _CPP_KEYWORDS and not fn.startswith("~"):
                            syms.add(fn)
            # Skip function/type body.
            depth = 1
            i += 1
            while i < n and depth > 0:
                c2 = code_no_comments[i]
                if c2 == '"' or c2 == "'":
                    q = c2
                    i += 1
                    while i < n:
                        if code_no_comments[i] == "\\":
                            i += 2
                        elif code_no_comments[i] == q:
                            i += 1
                            break
                        else:
                            i += 1
                    continue
                if c2 == "{":
                    depth += 1
                elif c2 == "}":
                    depth -= 1
                i += 1
            stmt_start = i
            continue
        if ch == "}":
            if ns_depth > 0:
                ns_depth -= 1
            stmt_start = i + 1
            i += 1
            continue
        i += 1
    return syms


def compute_runtime_reachability(
    all_cpp_files: list[Path],
    file_cache: dict[Path, tuple[str, list[str]]],
    base_root: Path,
    engine_roots: list[str],
) -> tuple[set[Path], list[str]]:
    """Compute fixed-point `#include` + exported-symbol reachability from `apps/` & `games/` entry roots.

    Returns `(reachable_files, staged_unwired_rel_paths)`.
    Any `.cpp` TU under `libs/` with ZERO callers from `apps/`, `games/`, or reachable `libs/`
    is flagged as `staged_unwired` and excluded from `reachable_files` (0% runtime credit).
    """
    entry_files: set[Path] = set()
    lib_cpps: list[Path] = []
    lib_headers: set[Path] = set()
    other_files: set[Path] = set()

    # Exclude headless-only parity harness from live reachability roots so dead
    # registry files wired only into runtime/parity_headless.cpp get 0% credit.
    _HEADLESS_ONLY_FILES = {"apps/carview/runtime/parity_headless.cpp"}
    has_apps_root = any(
        r.replace("\\", "/").startswith("apps/") or r == "apps" for r in engine_roots
    )
    for p in all_cpp_files:
        rel = p.relative_to(base_root).as_posix()
        if rel in _HEADLESS_ONLY_FILES:
            continue
        is_checked_lib = rel.startswith("libs/") or (has_apps_root and rel.startswith("games/"))
        if is_checked_lib:
            if p.suffix.lower() in (".cpp", ".cc", ".c"):
                lib_cpps.append(p)
            elif p.suffix.lower() in (".h", ".hpp"):
                lib_headers.add(p)
            else:
                other_files.add(p)
        else:
            entry_files.add(p)

    # Check if caller explicitly supplied entry roots (`apps/...` or `games/...`).
    has_entry_root = any(
        r.replace("\\", "/").startswith(("apps/", "games/")) or r in ("apps", "games")
        for r in engine_roots
    )
    if not entry_files and not has_entry_root:
        # Fallback for isolated unit-test fixtures that only pass a single non-entry folder.
        return set(all_cpp_files), []

    # Build header lookup index (`include/` stripped + full relative path).
    header_index: dict[str, Path] = {}
    for p in all_cpp_files:
        if p.suffix.lower() in (".h", ".hpp"):
            rel = p.relative_to(base_root).as_posix()
            parts = rel.split("/")
            if "include" in parts:
                idx = parts.index("include")
                header_index["/".join(parts[idx + 1 :])] = p
            header_index[rel] = p

    def resolve_includes(fp: Path) -> list[Path]:
        entry = file_cache.get(fp)
        if not entry:
            return []
        stripped = entry[0]
        res: list[Path] = []
        for m in _INCLUDE_RE.finditer(stripped):
            inc = m.group(1).replace("\\", "/")
            if inc in header_index:
                res.append(header_index[inc])
            else:
                cand = (fp.parent / inc)
                if cand.is_file():
                    try:
                        cand_r = cand.resolve()
                        # Map back to exact Path key in file_cache if present.
                        rel_c = cand_r.relative_to(base_root.resolve()).as_posix()
                        if rel_c in header_index:
                            res.append(header_index[rel_c])
                    except ValueError:
                        pass
        return res

    idents_by_file: dict[Path, set[str]] = {
        p: set(_IDENT_RE.findall(file_cache[p][0])) for p in all_cpp_files if p in file_cache
    }

    cpp_own_headers: dict[Path, set[Path]] = {}
    cpp_lib_headers: dict[Path, set[Path]] = {}
    cpp_lib_prefix: dict[Path, str] = {}
    cpp_exports: dict[Path, set[str]] = {}
    for cpp in lib_cpps:
        rel = cpp.relative_to(base_root).as_posix()
        parts = rel.split("/")
        lib_prefix = "/".join(parts[:2]) + "/" if len(parts) >= 2 else "libs/"
        cpp_lib_prefix[cpp] = lib_prefix
        own = {
            h for h in lib_headers
            if h.relative_to(base_root).as_posix().startswith(lib_prefix) and h.stem == cpp.stem
        }
        cpp_own_headers[cpp] = own
        cpp_lib_headers[cpp] = {
            h for h in resolve_includes(cpp) if h.relative_to(base_root).as_posix().startswith(lib_prefix)
        }
        cpp_exports[cpp] = _extract_exported_symbols(file_cache[cpp][0]) if cpp in file_cache else set()

    reach_files: set[Path] = set(entry_files) | set(other_files)
    reach_headers: set[Path] = set()
    # Track identifier reference counts so we can check caller references in O(|exports|) time.
    ident_counts: dict[str, int] = defaultdict(int)
    lib_reach_idents: dict[str, set[str]] = defaultdict(set)

    def add_idents(fp: Path) -> None:
        ids = idents_by_file.get(fp, set())
        for tok in ids:
            ident_counts[tok] += 1
        rel = fp.relative_to(base_root).as_posix()
        if rel.startswith("libs/") or rel.startswith("games/"):
            parts = rel.split("/")
            lp = "/".join(parts[:2]) + "/" if len(parts) >= 2 else "libs/"
            lib_reach_idents[lp].update(ids)

    for ef in reach_files:
        add_idents(ef)

    def expand_headers(seed_files: list[Path]) -> None:
        q = list(seed_files)
        while q:
            cur = q.pop()
            for h in resolve_includes(cur):
                if h not in reach_headers:
                    reach_headers.add(h)
                    add_idents(h)
                    q.append(h)

    expand_headers(list(reach_files))

    changed = True
    while changed:
        changed = False
        for cpp in lib_cpps:
            if cpp in reach_files:
                continue
            own = cpp_own_headers[cpp]
            lib_hs = cpp_lib_headers[cpp]
            exports = cpp_exports[cpp]
            lp = cpp_lib_prefix[cpp]

            if own:
                header_reached = bool(own & reach_headers)
                if not header_reached:
                    continue
                if not exports:
                    sym_used = True
                else:
                    # Must be referenced by at least one reachable file OUTSIDE `own` headers.
                    own_in_reach = own & reach_headers
                    sym_used = False
                    for sym in exports:
                        own_hits = sum(1 for oh in own_in_reach if sym in idents_by_file.get(oh, set()))
                        if ident_counts.get(sym, 0) > own_hits:
                            sym_used = True
                            break
            else:
                # TU sharing a library header (e.g. auto_upgrade.cpp -> garage.h, rhi_vk_device.cpp -> extern from rhi_factory.cpp).
                header_reached = bool(lib_hs & reach_headers)
                same_lib_sym = bool(exports & lib_reach_idents.get(lp, set()))
                if not header_reached and not same_lib_sym:
                    continue
                if not exports:
                    sym_used = header_reached
                else:
                    sym_used = same_lib_sym or any(ident_counts.get(sym, 0) > 0 for sym in exports)

            if sym_used:
                reach_files.add(cpp)
                add_idents(cpp)
                expand_headers([cpp])
                changed = True

    staged_unwired = sorted(
        cpp.relative_to(base_root).as_posix() for cpp in lib_cpps if cpp not in reach_files
    )
    reachable_all = reach_files | reach_headers
    return reachable_all, staged_unwired


def verify_parser_bindings(
    bindings_cfg: dict[str, Any],
    base_root: Path = ROOT,
    reachable_files: set[Path] | None = None,
) -> tuple[dict[tuple[str, str], set[str]], list[dict[str, str]]]:
    """Load & machine-verify every [[binding]] pattern against reachable comment-stripped source files."""
    verified: dict[tuple[str, str], set[str]] = defaultdict(set)
    invalid: list[dict[str, str]] = []
    for entry in bindings_cfg.get("binding", []):
        kind = str(entry.get("kind", "")).lower()
        cat = str(entry.get("category", "")).lower()
        rel_file = str(entry.get("file", ""))
        pattern = str(entry.get("pattern", ""))
        tokens = [str(t).lower() for t in entry.get("tokens", [])]
        fpath = base_root / rel_file
        if not rel_file or not fpath.is_file():
            invalid.append({"file": rel_file, "pattern": pattern, "reason": "file_not_found"})
            continue
        if reachable_files is not None and fpath not in reachable_files:
            invalid.append({"file": rel_file, "pattern": pattern, "reason": "staged_unwired_file"})
            continue
        stripped = strip_cpp_comments(fpath.read_text(encoding="utf-8", errors="ignore"))
        if not pattern or pattern not in stripped:
            invalid.append({"file": rel_file, "pattern": pattern, "reason": "pattern_not_in_comment_stripped_code"})
            continue
        verified[(kind, cat)].update(tokens)
    return verified, invalid


def _verify_fev_locale_families(
    known_unused: dict[str, Any],
    base_root: Path,
    reachable_files: set[Path],
    file_cache: dict[Path, tuple[str, list[str]]],
) -> tuple[list[dict[str, str]], list[dict[str, str]]]:
    """Verify `[audio_fev_locale_families]` dynamic loader patterns in reachable runtime code."""
    verified_families: list[dict[str, str]] = []
    invalid_families: list[dict[str, str]] = []
    raw_fams = known_unused.get("audio_fev_locale_families", {})
    if not isinstance(raw_fams, dict):
        return verified_families, invalid_families

    for fam_name, cfg in raw_fams.items():
        if not isinstance(cfg, dict):
            continue
        prefix = str(cfg.get("prefix", "")).strip()
        canonical = str(cfg.get("canonical_locale", "EN")).strip().lower()
        rel_file = str(cfg.get("file", "")).strip()
        pattern = str(cfg.get("pattern", ""))
        reason = str(cfg.get("reason", f"Dynamic locale loader for {prefix}<LOC>.fev"))
        fpath = base_root / rel_file
        if not prefix or not rel_file or not fpath.is_file():
            invalid_families.append({"family": fam_name, "file": rel_file, "pattern": pattern, "reason": "file_not_found"})
            continue
        if fpath not in reachable_files:
            invalid_families.append({"family": fam_name, "file": rel_file, "pattern": pattern, "reason": "staged_unwired_file"})
            continue
        stripped = file_cache[fpath][0] if fpath in file_cache else strip_cpp_comments(fpath.read_text(encoding="utf-8", errors="ignore"))
        if not pattern or pattern not in stripped:
            invalid_families.append({"family": fam_name, "file": rel_file, "pattern": pattern, "reason": "pattern_not_in_comment_stripped_code"})
            continue
        verified_families.append(
            {
                "family": fam_name,
                "prefix": prefix.lower(),
                "canonical_locale": canonical,
                "file": rel_file,
                "reason": reason,
            }
        )
    return verified_families, invalid_families


def classify_fh2_track_fxobj(name: str) -> tuple[str, str]:
    """Classify a retail FH2 track/homespace .fxobj by shader family (inventory ONLY)."""
    lo = Path(name).name.lower()
    if any(k in lo for k in ("lake", "water", "ocean", "river", "sea")):
        return ("water", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("tree", "foliage", "grass", "leaf", "bush", "vine")):
        return ("vegetation", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("anim_flag", "bunting", "flag")):
        return ("animated_cloth", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("countdown", "flipbook")):
        return ("led_emissive", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("light_pollution", "diff_glow", "glow")):
        return ("glow_pollution", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("depthbias", "decal")):
        return ("road_decal_depthbias", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("h_road", "road_", "tarmac", "asphalt")):
        return ("road_surface", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("h_diff_fade", "mask_fade")):
        return ("fade_prop", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("opac", "add_diff", "alpha")):
        return ("transparent_blend", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("blnd", "terrain")):
        return ("terrain_multiblend", "INVENTORIED_UNVERIFIED")
    if "emissive" in lo:
        return ("emissive", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("underground", "tunnel")):
        return ("tunnel_underground", "INVENTORIED_UNVERIFIED")
    if any(
        k in lo
        for k in (
            "diff_spec",
            "diff_mask",
            "diff_1",
            "h_diff",
            "ubershader",
            "uberlod",
            "reference",
        )
    ):
        return ("opaque_prop", "INVENTORIED_UNVERIFIED")
    return ("other", "INVENTORIED_UNVERIFIED")


def classify_fh2_car_fxobj(name: str) -> tuple[str, str]:
    """Classify a retail FH2 car .fxobj by shader family (inventory ONLY)."""
    lo = Path(name).name.lower()
    if "dropshadow" in lo:
        return ("car_dropshadow", "INVENTORIED_UNVERIFIED")
    if any(
        k in lo
        for k in (
            "bentley_paint",
            "delorean_paint",
            "reventon_paint",
            "sagaris_paint",
            "ferrari_paint",
            "lamborghini_paint",
        )
    ):
        return ("oem_special_paint", "INVENTORIED_UNVERIFIED")
    if any(
        k in lo
        for k in (
            "brake",
            "rotor",
            "caliper",
            "rim",
            "wheel",
            "tire",
            "tyre",
            "tread",
        )
    ):
        return ("wheel_brake", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("glass", "window", "lens")):
        return ("car_glass", "INVENTORIED_UNVERIFIED")
    if any(
        k in lo
        for k in (
            "cockpit",
            "gauge",
            "interior",
            "leather",
            "fabric",
            "dash",
            "engine_",
            "grille",
            "metal",
            "plastic",
            "cloth",
            "stitch",
            "suede",
        )
    ):
        return ("cockpit_interior", "INVENTORIED_UNVERIFIED")
    if any(
        k in lo
        for k in (
            "paint",
            "carbon",
            "chrome",
            "metallic",
            "matte",
            "carbody",
            "carshader",
            "car_",
            "badge",
        )
    ):
        return ("car_paint", "INVENTORIED_UNVERIFIED")
    if any(k in lo for k in ("light", "lamp", "reflector", "glow", "emissive")):
        return ("car_lights", "INVENTORIED_UNVERIFIED")
    return ("car_master_container", "INVENTORIED_UNVERIFIED")


def inventory_fh2_fxobj_shaders(media_roots: list[Path]) -> dict[str, Any]:
    """Static AOT asset inventory of FH2 track/car/homespace .fxobj shader families.

    IMPORTANT: Inventory ONLY — never proves shader, parser, or behavioral coverage
    and MUST NOT contribute to SPVA Pillar 1 `score_pct`.
    """
    track_fxobjs: set[str] = set()
    homespace_fxobjs: set[str] = set()
    car_fxobjs: set[str] = set()
    driver_hands_fxobjs: set[str] = set()
    vfx_v2_fxobjs: set[str] = set()
    test_track_fxobjs: set[str] = set()
    scanned_roots: list[str] = []

    def _record_relative_fxobj(rel_posix: str) -> None:
        lo = rel_posix.lower().lstrip("/")
        if lo.startswith("media/"):
            lo = lo[len("media/") :]
        base = os.path.basename(rel_posix)
        if not base or not lo.endswith(".fxobj"):
            return
        if lo.startswith("shaders/cars/"):
            car_fxobjs.add(base)
        elif lo.startswith("shaders/track/"):
            track_fxobjs.add(base)
        elif lo.startswith("shaders/driverhands/"):
            driver_hands_fxobjs.add(base)
        elif lo.startswith("shaders/v2/"):
            vfx_v2_fxobjs.add(base)
        elif lo.startswith("tracks/"):
            parts = lo.split("/")
            track_name = parts[1] if len(parts) >= 3 else ""
            if track_name.startswith("ui"):
                homespace_fxobjs.add(f"{track_name}/{base}")
            elif track_name == "test":
                test_track_fxobjs.add(f"{track_name}/{base}")
            else:
                track_fxobjs.add(base)

    def _scan_zip_for_fxobj(zp: Path, track_name: str | None = None) -> None:
        try:
            with zipfile.ZipFile(zp, "r") as zf:
                for name in zf.namelist():
                    if not name.lower().endswith(".fxobj"):
                        continue
                    base = os.path.basename(name)
                    if not base:
                        continue
                    if track_name is not None:
                        tl = track_name.lower()
                        if tl.startswith("ui"):
                            homespace_fxobjs.add(f"{tl}/{base}")
                        elif tl == "test":
                            test_track_fxobjs.add(f"{tl}/{base}")
                        else:
                            track_fxobjs.add(base)
                    else:
                        _record_relative_fxobj(name.replace("\\", "/"))
        except (OSError, zipfile.BadZipFile):
            return

    for raw_root in media_roots:
        root_dir = Path(raw_root)
        if not root_dir.is_dir():
            continue
        # Accept either `<game>/media` directly or `<game>` containing `media/`.
        media_dir = root_dir / "media" if (root_dir / "media").is_dir() and not (root_dir / "shaders").is_dir() else root_dir
        scanned_roots.append(str(media_dir))

        tracks_dir = media_dir / "tracks"
        if tracks_dir.is_dir():
            for zp in sorted(tracks_dir.rglob("*.zip")):
                rel_parts = zp.relative_to(tracks_dir).parts
                track_name = rel_parts[0] if len(rel_parts) >= 2 else zp.parent.name
                _scan_zip_for_fxobj(zp, track_name=track_name)
            for fx in sorted(tracks_dir.rglob("*.fxobj")):
                rel_posix = "tracks/" + fx.relative_to(tracks_dir).as_posix()
                _record_relative_fxobj(rel_posix)

        shaders_dir = media_dir / "shaders"
        if shaders_dir.is_dir():
            for fx in sorted(shaders_dir.rglob("*.fxobj")):
                rel_posix = "shaders/" + fx.relative_to(shaders_dir).as_posix()
                _record_relative_fxobj(rel_posix)

        checked_zips: set[Path] = set()
        for base_dir in (root_dir, media_dir):
            for zip_name in ("media.zip", "Media.zip"):
                media_zip = base_dir / zip_name
                if media_zip.is_file() and media_zip.resolve() not in checked_zips:
                    checked_zips.add(media_zip.resolve())
                    _scan_zip_for_fxobj(media_zip, track_name=None)

    track_entries = [
        {"shader": s, "family": fam, "status": st}
        for s in sorted(track_fxobjs)
        for fam, st in [classify_fh2_track_fxobj(s)]
    ]
    car_entries = [
        {"shader": s, "family": fam, "status": st}
        for s in sorted(car_fxobjs)
        for fam, st in [classify_fh2_car_fxobj(s)]
    ]
    homespace_entries = [
        {"shader": s, "family": fam, "status": st}
        for s in sorted(homespace_fxobjs)
        for fam, st in [classify_fh2_track_fxobj(s)]
    ]

    return {
        "schema": "shift-engine.fh2-fxobj-shader-inventory.v1",
        "inventory_only": True,
        "behavioral_coverage_verified": False,
        "note": "Static retail .fxobj asset inventory only; never establishes behavioral or visual parity.",
        "media_roots": scanned_roots,
        "summary": {
            "track_total": len(track_entries),
            "track_status": dict(Counter(x["status"] for x in track_entries)),
            "track_families": dict(Counter(x["family"] for x in track_entries)),
            "car_total": len(car_entries),
            "car_status": dict(Counter(x["status"] for x in car_entries)),
            "car_families": dict(Counter(x["family"] for x in car_entries)),
            "homespace_total": len(homespace_entries),
            "homespace_status": dict(Counter(x["status"] for x in homespace_entries)),
            "homespace_families": dict(Counter(x["family"] for x in homespace_entries)),
            "driver_hands_total": len(driver_hands_fxobjs),
            "vfx_v2_total": len(vfx_v2_fxobjs),
            "test_track_total": len(test_track_fxobjs),
        },
        "track_shaders": track_entries,
        "car_shaders": car_entries,
        "homespace_shaders": homespace_entries,
        "driver_hands_shaders": sorted(driver_hands_fxobjs),
        "vfx_v2_shaders": sorted(vfx_v2_fxobjs),
        "test_track_shaders": sorted(test_track_fxobjs),
    }


def audit_from_inputs(
    game: str,
    manifest: dict[str, Any],
    known_unused: dict[str, Any],
    bindings_cfg: dict[str, Any],
    engine_roots: list[str],
    base_root: Path = ROOT,
    key_tables_override: set[str] | None = None,
    fxobj_media_roots: list[Path] | None = None,
) -> dict[str, Any]:
    if game == "fh2":
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from coverage_inputs import manifest_errors

        errors = manifest_errors(manifest)
        if errors:
            raise ValueError("Unusable FH2 inventory: " + ", ".join(errors))
        missing = FH2_KEY_DB_TABLES.difference(manifest["db_schema"])
        if missing:
            raise ValueError(f"Missing FH2 key tables: {sorted(missing)}")
    unused_scenes = {k.lower(): str(v) for k, v in known_unused.get("ui4_scenes", {}).items()}
    unused_xml_attrs = {k.lower(): str(v) for k, v in known_unused.get("xml_attributes", {}).items()}
    unused_db_tables = {k.lower(): str(v) for k, v in known_unused.get("db_tables", {}).items()}
    unused_str_tables = {k.lower(): str(v) for k, v in known_unused.get("string_tables", {}).items()}
    unused_fevs = {k.lower(): str(v) for k, v in known_unused.get("audio_fev", {}).items()}

    all_cpp_files = collect_repo_cpp_files(engine_roots, base_root=base_root)
    if game == "fh2":
        # Exclude FH1-only TUs (`apps/carview/drive_*.cpp`, `fh1*`, `rally_*`, `libs/fh1data/*`)
        # so FH1/Rally/1000-Club code cannot inflate FH2 runtime reachability or coverage.
        fh1_only_prefixes = ("libs/fh1data/", "apps/carview/drive_", "apps/carview/fh1", "apps/carview/rally_")
        all_cpp_files = [
            p for p in all_cpp_files
            if not p.relative_to(base_root).as_posix().startswith(fh1_only_prefixes)
        ]
    file_cache = scan_source_files(all_cpp_files)

    # Call-graph / #include reachability gate: staged_unwired TUs get 0% runtime coverage credit!
    reachable_files, staged_unwired = compute_runtime_reachability(
        all_cpp_files, file_cache, base_root=base_root, engine_roots=engine_roots
    )

    all_literals: list[str] = []
    for fp in sorted(reachable_files):
        if fp in file_cache:
            all_literals.extend(file_cache[fp][1])
    global_lit_tokens = index_literal_tokens(all_literals)

    verified_bindings, invalid_bindings = verify_parser_bindings(
        bindings_cfg, base_root=base_root, reachable_files=reachable_files
    )
    fev_locale_families, invalid_fev_fams = _verify_fev_locale_families(
        known_unused, base_root=base_root, reachable_files=reachable_files, file_cache=file_cache
    )
    invalid_bindings.extend(invalid_fev_fams)

    # Scoped XML parser token sets (using parser_bindings.toml [xml_scopes], ONLY reachable files!).
    xml_scopes_cfg = bindings_cfg.get("xml_scopes", {})
    xml_tokens_by_cat: dict[str, set[str]] = {}
    for cat, rel_files in xml_scopes_cfg.items():
        cat_lits: list[str] = []
        for rf in rel_files:
            fp = base_root / rf
            if fp not in reachable_files:
                continue
            if fp in file_cache:
                cat_lits.extend(file_cache[fp][1])
        if cat_lits:
            xml_tokens_by_cat[cat] = index_literal_tokens(cat_lits)

    # Table-scoped SQL references extracted ONLY from reachable C++ files!
    sql_tables: set[str] = set()
    sql_cols_by_table: dict[str, set[str]] = defaultdict(set)
    select_star_files_by_table: dict[str, set[Path]] = defaultdict(set)
    file_idents_lower: dict[Path, set[str]] = {}
    file_lit_tokens: dict[Path, set[str]] = {}

    for fp in sorted(reachable_files):
        if fp not in file_cache:
            continue
        stripped, lits = file_cache[fp]
        t_set, c_map, star_set = extract_sql_references(lits)
        sql_tables.update(t_set)
        for tbl_k, cset in c_map.items():
            sql_cols_by_table[tbl_k].update(cset)
        if star_set:
            for tbl_k in star_set:
                select_star_files_by_table[tbl_k].add(fp)
            if fp not in file_idents_lower:
                file_idents_lower[fp] = {tok.lower() for tok in _IDENT_RE.findall(stripped)}
                file_lit_tokens[fp] = index_literal_tokens(lits)

    sql_scope_files = bindings_cfg.get("sql_scopes", {}).get("files", [])
    sql_scope_lits: list[str] = []
    for rf in sql_scope_files:
        fp = base_root / rf
        if fp in reachable_files and fp in file_cache:
            sql_scope_lits.extend(file_cache[fp][1])
    sql_scope_lit_tokens = index_literal_tokens(sql_scope_lits) if sql_scope_lits else global_lit_tokens

    # 1. UI4 Scenes coverage (reachable_retail only in denominator; dead_on_disc tracked separately!).
    ui_wired: list[str] = []
    ui_unused: list[dict[str, str]] = []
    ui_dead_on_disc: list[dict[str, str]] = []
    ui_missing: list[dict[str, Any]] = []
    ui_bound = verified_bindings.get(("ui4_scene", ""), set())

    for key, info in sorted(manifest.get("ui4_scenes", {}).items()):
        lo = key.lower()
        if lo in unused_scenes:
            ui_unused.append({"scene": info["name"], "reason": unused_scenes[lo]})
        elif info.get("reachability") == "dead_on_disc":
            ui_dead_on_disc.append({"scene": info["name"], "reason": info.get("dead_reason", "dead_on_disc")})
        elif lo in global_lit_tokens or f"{lo}.bsg" in global_lit_tokens or f"{lo}.bgf" in global_lit_tokens or lo in ui_bound:
            ui_wired.append(info["name"])
        else:
            ui_missing.append({"scene": info["name"], "source": info.get("source", ""), "has_bgf": info.get("has_bgf", False)})

    # 2. XML Tags & Attributes coverage (scoped parser literals + verified parser_bindings.toml).
    xml_audit: dict[str, Any] = {}
    xml_total = 0
    xml_covered = 0
    for cat, schema in sorted(manifest.get("xml_schemas", {}).items()):
        scoped_tokens = xml_tokens_by_cat.get(cat, global_lit_tokens)
        bound_tags = verified_bindings.get(("xml_tag", cat.lower()), set()) | verified_bindings.get(("xml_tag", ""), set())
        bound_attrs = verified_bindings.get(("xml_attr", cat.lower()), set()) | verified_bindings.get(("xml_attr", ""), set())

        cat_missing_tags: list[str] = []
        cat_missing_attrs: list[str] = []
        cat_checked = 0
        cat_hit = 0
        for tag in schema.get("tags", []):
            tl = tag.lower()
            cat_checked += 1
            xml_total += 1
            if tl in scoped_tokens or tl in bound_tags:
                cat_hit += 1
                xml_covered += 1
            else:
                cat_missing_tags.append(tag)
        for tag, attrs in schema.get("attributes_by_tag", {}).items():
            for attr in attrs:
                al = attr.lower()
                if al in unused_xml_attrs:
                    continue
                cat_checked += 1
                xml_total += 1
                if al in scoped_tokens or al in bound_attrs or f"{tag.lower()}.{al}" in bound_attrs:
                    cat_hit += 1
                    xml_covered += 1
                else:
                    cat_missing_attrs.append(f"{tag}.{attr}")
        xml_audit[cat] = {
            "files": schema.get("files", 0),
            "scoped_parser_files": len([rf for rf in xml_scopes_cfg.get(cat, []) if (base_root / rf) in reachable_files]),
            "checked": cat_checked,
            "covered": cat_hit,
            "pct": round(100.0 * cat_hit / cat_checked, 2) if cat_checked else 100.0,
            "missing_tags": cat_missing_tags[:40],
            "missing_attrs": cat_missing_attrs[:60],
        }

    # 3. SQLite DB Tables AND Table-Scoped Columns coverage (NO cross-table column leakage!).
    db_schema = manifest.get("db_schema", {})
    bound_tables = verified_bindings.get(("db_table", ""), set())
    bound_cols = verified_bindings.get(("db_column", ""), set())

    def table_is_referenced(tbl: str) -> bool:
        lo = tbl.lower()
        return lo in sql_tables or lo in sql_scope_lit_tokens or lo in bound_tables

    def column_is_referenced(tbl: str, col: str) -> bool:
        tl, cl = tbl.lower(), col.lower()
        if cl in sql_cols_by_table.get(tl, set()):
            return True
        if f"{tl}.{cl}" in bound_cols:
            return True
        # SELECT * on `tbl`: allow column credit ONLY if the file running SELECT * on `tbl`
        # actually references the column identifier/snake_case field or string literal.
        star_files = select_star_files_by_table.get(tl)
        if star_files:
            snake = _to_snake_lower(col)
            for fp in star_files:
                ids = file_idents_lower.get(fp, set())
                lits = file_lit_tokens.get(fp, set())
                if cl in ids or snake in ids or cl in lits:
                    return True
        return False

    db_used_all: list[str] = []
    db_unreferenced: list[dict[str, Any]] = []
    for tbl, info in sorted(db_schema.items()):
        if tbl.lower() in unused_db_tables:
            continue
        if table_is_referenced(tbl):
            db_used_all.append(tbl)
        else:
            db_unreferenced.append({"table": tbl, "rows": info.get("rows", 0), "source": info.get("source", "")})

    key_set = (
        key_tables_override
        if key_tables_override is not None
        else (FH1_KEY_DB_TABLES if game == "fh1" else (FH2_KEY_DB_TABLES if game == "fh2" else set(db_schema.keys())))
    )
    key_tables = [t for t in sorted(key_set) if t in db_schema]
    key_tables_not_in_manifest = [t for t in sorted(key_set) if t not in db_schema]
    key_used = [t for t in key_tables if table_is_referenced(t)]
    key_missing = [t for t in key_tables if not table_is_referenced(t)]

    # Column-level audit across key DB tables!
    key_cols_total = 0
    key_cols_used = 0
    key_cols_missing: list[str] = []
    for tbl in key_tables:
        for col in db_schema[tbl].get("columns", []):
            key_cols_total += 1
            if table_is_referenced(tbl) and column_is_referenced(tbl, col):
                key_cols_used += 1
            else:
                key_cols_missing.append(f"{tbl}.{col}")

    # 4. String Tables coverage (exact literal / stem match + `[string_tables]` exemptions).
    str_used: list[str] = []
    str_unused: list[dict[str, str]] = []
    str_missing: list[dict[str, Any]] = []
    bound_strs = verified_bindings.get(("string_table", ""), set())
    for tbl, info in sorted(manifest.get("string_tables", {}).items()):
        lo = tbl.lower()
        if lo in unused_str_tables:
            str_unused.append({"table": tbl, "reason": unused_str_tables[lo]})
        elif lo in global_lit_tokens or f"{lo}.str" in global_lit_tokens or lo in bound_strs:
            str_used.append(tbl)
        else:
            str_missing.append({"table": tbl, "count": info.get("count", 0), "source": info.get("source", "")})

    # 5. Audio Banks (.fev) coverage (+ `[audio_fev]` exemptions & `[audio_fev_locale_families]` collapsing).
    fev_list = manifest.get("audio_banks", {}).get("fev", [])
    fev_used: list[str] = []
    fev_unused: list[dict[str, str]] = []
    fev_locale_collapsed: list[dict[str, str]] = []
    fev_missing: list[str] = []
    bound_fevs = verified_bindings.get(("audio_fev", ""), set())

    def match_collapsed_locale_family(fev_name: str) -> dict[str, str] | None:
        stem = Path(fev_name).stem.lower()
        for fam in fev_locale_families:
            pref = fam["prefix"]
            if stem.startswith(pref):
                loc = stem[len(pref) :]
                if loc and loc != fam["canonical_locale"]:
                    return fam
        return None

    for fev in fev_list:
        fl = fev.lower()
        stem = Path(fev).stem.lower()
        if fl in unused_fevs or stem in unused_fevs:
            reason = unused_fevs.get(fl, unused_fevs.get(stem, "unused"))
            fev_unused.append({"fev": fev, "reason": reason})
            continue
        fam = match_collapsed_locale_family(fev)
        if fam is not None:
            fev_locale_collapsed.append({"fev": fev, "family": fam["family"], "file": fam["file"], "reason": fam["reason"]})
            continue
        if fl in global_lit_tokens or stem in global_lit_tokens or fl in bound_fevs or stem in bound_fevs:
            fev_used.append(fev)
        else:
            fev_missing.append(fev)

    def pct(hit: int, total: int) -> float:
        return round(100.0 * hit / total, 2) if total > 0 else 0.0

    ui_eff_total = len(ui_wired) + len(ui_missing)
    str_eff_total = len(str_used) + len(str_missing)
    fev_eff_total = len(fev_used) + len(fev_missing)
    subscores = {
        "ui4_scenes": {
            "covered": len(ui_wired),
            "total": ui_eff_total,
            "unused_verified": len(ui_unused),
            "dead_on_disc": len(ui_dead_on_disc),
            "pct": pct(len(ui_wired), ui_eff_total) if ui_eff_total else 100.0,
        },
        "xml_club_challenges": xml_audit.get(
            "club_challenges",
            xml_audit.get("carchallenges", {"covered": 0, "checked": 0, "pct": 0.0}),
        ),
        "xml_all_schemas": {"covered": xml_covered, "total": xml_total, "pct": pct(xml_covered, xml_total) if xml_total else 100.0},
        "db_key_tables": {
            "covered": len(key_used),
            "total": len(key_tables),
            "not_in_manifest": len(key_tables_not_in_manifest),
            "pct": pct(len(key_used), len(key_tables)) if key_tables else 0.0,
        },
        "db_key_columns": {
            "covered": key_cols_used,
            "total": key_cols_total,
            "pct": pct(key_cols_used, key_cols_total) if key_cols_total else 0.0,
        },
        "db_all_tables": {
            "covered": len(db_used_all),
            "total": len(db_used_all) + len(db_unreferenced),
            "pct": pct(len(db_used_all), len(db_used_all) + len(db_unreferenced)) if db_schema else 0.0,
        },
        "string_tables": {
            "covered": len(str_used),
            "total": str_eff_total,
            "unused_verified": len(str_unused),
            "locales": len(manifest.get("string_locales", [])),
            "pct": pct(len(str_used), str_eff_total) if str_eff_total else 100.0,
        },
        "audio_fev_banks": {
            "covered": len(fev_used),
            "total": fev_eff_total,
            "unused_verified": len(fev_unused),
            "locale_collapsed": len(fev_locale_collapsed),
            "fev_events_total": manifest.get("audio_banks", {}).get("fev_events_total", 0),
            "pct": pct(len(fev_used), fev_eff_total) if fev_eff_total else 100.0,
        },
    }

    if game == "fh2":
        for category, summary in subscores.items():
            if "total" in summary and summary["total"] <= 0:
                raise ValueError(f"Missing FH2 coverage denominator: {category}")

    # Pillar 1 aggregate across retail content dimensions (includes 10% weight on db_all_tables!).
    db_key_combined = 0.60 * subscores["db_key_tables"]["pct"] + 0.40 * subscores["db_key_columns"]["pct"]
    pillar_pct = round(
        0.25 * subscores["ui4_scenes"]["pct"]
        + 0.25 * db_key_combined
        + 0.10 * subscores["db_all_tables"]["pct"]
        + 0.15 * subscores["xml_all_schemas"]["pct"]
        + 0.15 * subscores["string_tables"]["pct"]
        + 0.10 * subscores["audio_fev_banks"]["pct"],
        2,
    )

    report = {
        "game": game,
        "pillar": "p1_coverage",
        "status": "measured",
        "method": "reachable_runtime_literals_and_table_scoped_sql_ast",
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "score_pct": pillar_pct,
        "staged_unwired_count": len(staged_unwired),
        "staged_unwired_files": staged_unwired,
        "subscores": subscores,
        "invalid_parser_bindings": invalid_bindings,
        "gaps": {
            "ui4_scenes_missing": ui_missing,
            "ui4_scenes_verified_unused": ui_unused,
            "ui4_scenes_dead_on_disc": ui_dead_on_disc,
            "db_key_tables_missing": key_missing,
            "db_key_tables_not_in_manifest": key_tables_not_in_manifest,
            "db_key_columns_missing_sample": key_cols_missing[:80],
            "db_all_tables_unreferenced_top": sorted(db_unreferenced, key=lambda x: -x["rows"])[:40],
            "string_tables_missing": str_missing,
            "string_tables_verified_unused": str_unused,
            "audio_fev_missing": fev_missing,
            "audio_fev_verified_unused": fev_unused,
            "audio_fev_locale_collapsed": fev_locale_collapsed,
            "xml_by_category": xml_audit,
        },
    }
    if game == "fh2":
        candidate_roots: list[Path] = []
        if fxobj_media_roots is not None:
            candidate_roots = [Path(p) for p in fxobj_media_roots]
        else:
            sources = manifest.get("sources", {})
            for key in ("disc_media", "tu_media", "update_dir", "unpacked_disc"):
                val = sources.get(key)
                if val:
                    p = Path(val)
                    if p.is_dir():
                        candidate_roots.append(p)
        if candidate_roots:
            fx_inv = inventory_fh2_fxobj_shaders(candidate_roots)
            fx_sum = fx_inv["summary"]
            if fxobj_media_roots is not None or (
                fx_sum["track_total"] + fx_sum["car_total"] + fx_sum["homespace_total"] > 0
            ):
                report["fxobj_shader_inventory"] = fx_inv
    return report


def measure_game(game: str, root: Path = ROOT) -> dict[str, Any]:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from coverage_inputs import proof

    reg = tomllib.loads((root / "parity/games.toml").read_text(encoding="utf-8"))
    cfg = reg["games"][game]
    truth_dir = root / ".local" / "truth" / game
    manifest_path = truth_dir / "manifest.json"
    if not manifest_path.is_file():
        raise ValueError(f"Missing {manifest_path}; run `python tools/parity/setup-truth.py --game {game}` first.")
    prior = proof(root, game) if game == "fh2" else None
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    unused_path = root / "parity" / game / "known_unused.toml"
    known_unused = tomllib.loads(unused_path.read_text(encoding="utf-8")) if unused_path.is_file() else {}

    bindings_path = root / "parity" / game / "parser_bindings.toml"
    bindings_cfg = tomllib.loads(bindings_path.read_text(encoding="utf-8")) if bindings_path.is_file() else {}

    report = audit_from_inputs(
        game=game,
        manifest=manifest,
        known_unused=known_unused,
        bindings_cfg=bindings_cfg,
        engine_roots=cfg.get("engine_code_roots", ["apps/carview", f"games/{game}", "libs"]),
        base_root=root,
    )

    if prior:
        if prior != proof(root, game):
            raise ValueError("Inputs changed during coverage audit")
        report["coverage_inputs"] = prior
    return report


def audit_game(game: str, output: Path | None = None) -> dict[str, Any]:
    report = measure_game(game)
    from coverage_inputs import atomic_json

    output = output or ROOT / "parity" / game / "coverage.json"
    output.parent.mkdir(parents=True, exist_ok=True)
    atomic_json(output, report)
    return report


def run_self_test() -> int:
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        app_dir = tmp / "apps" / "carview"
        inc_dir = tmp / "libs" / "fake" / "include" / "fake"
        src_dir = tmp / "libs" / "fake" / "src"
        app_dir.mkdir(parents=True)
        inc_dir.mkdir(parents=True)
        src_dir.mkdir(parents=True)

        # Live runtime entry point calls `parse_real()` in `libs/fake/src/parser.cpp`
        # and does NOT include or call `libs/fake/src/dead_island.cpp`.
        (app_dir / "main.cpp").write_text(
            '#include "fake/parser.h"\nint main() { parse_real(); return 0; }\n',
            encoding="utf-8",
        )
        (inc_dir / "parser.h").write_text("void parse_real();\n", encoding="utf-8")
        (inc_dir / "dead_island.h").write_text("void load_dead_island();\n", encoding="utf-8")

        # Reachable TU: has real literals, concatenated SQL, dynamic locale loader, and comment-only decoys.
        (src_dir / "parser.cpp").write_text(
            """
            #include "fake/parser.h"
            // <FakeXmlTag> FakeTable "CommentedScene" "FakeXmlAttr"
            /* Multi-line comment:
               SELECT FakeCol FROM FakeTable;
               "BlockCommentTag" "BlockCommentAttr"
            */
            int FakeXmlTag = 42;
            void parse_real() {
                const char* q = "SELECT Id, ModelName "
                                "FROM RealTable WHERE Year > 2000";
                const char* q_other = "SELECT Id, Name FROM OtherTable";
                const char* q_target = "SELECT Code FROM TargetTable";
                const char* t = "RealXmlTag";
                const char* a = "RealXmlAttr";
                const char* ui = "UI4/RealScene.bsg";
                const char* st = "realstrings.str";
                const char* fv = "CoDriver_EN.fev";
                std::string lang = "EN";
                auto dyn_fev = "CoDriver_" + lang + ".fev";
                const char* dyn = "dyn_param" + std::to_string(0);
            }
            """,
            encoding="utf-8",
        )

        # Negative control (a): uncalled dead-island TU (zero callers in apps/games/reachable libs) -> MUST get 0%!
        (src_dir / "dead_island.cpp").write_text(
            """
            #include "fake/dead_island.h"
            void load_dead_island() {
                const char* q = "SELECT SecretCol FROM DeadTable";
                const char* ui = "UI4/DeadScene.bsg";
                const char* st = "deadstrings.str";
                const char* fv = "DeadAudio.fev";
                const char* x = "DeadXmlTag";
            }
            """,
            encoding="utf-8",
        )

        # 1. Negative control: comment-only + forged binding -> 0% covered!
        neg_manifest = {
            "ui4_scenes": {
                "commentedscene": {"name": "CommentedScene", "source": "disc", "has_bgf": True, "reachability": "reachable_retail"},
                "deadkinect": {"name": "704_Kinect_Main", "source": "disc_zip", "has_bgf": True, "reachability": "dead_on_disc", "dead_reason": "Kinect leftover"},
            },
            "xml_schemas": {
                "neg_xml": {
                    "files": 1,
                    "tags": ["FakeXmlTag", "BlockCommentTag"],
                    "attributes_by_tag": {"FakeXmlTag": ["FakeXmlAttr", "BlockCommentAttr"]},
                }
            },
            "db_schema": {
                "FakeTable": {"rows": 10, "columns": ["FakeCol"], "source": "disc"},
            },
            "string_tables": {},
            "audio_banks": {"fev": [], "fsb": []},
        }
        forged_bindings = {
            "xml_scopes": {"neg_xml": ["libs/fake/src/parser.cpp"]},
            "binding": [
                {
                    "kind": "xml_tag",
                    "category": "neg_xml",
                    "tokens": ["FakeXmlTag"],
                    "file": "libs/fake/src/parser.cpp",
                    "pattern": "<FakeXmlTag>",  # only appears in `//` comment!
                }
            ],
        }
        neg_rep = audit_from_inputs(
            game="test",
            manifest=neg_manifest,
            known_unused={},
            bindings_cfg=forged_bindings,
            engine_roots=["apps/carview", "libs"],
            base_root=tmp,
            key_tables_override={"FakeTable"},
        )
        assert neg_rep["subscores"]["xml_all_schemas"]["pct"] == 0.0, neg_rep["subscores"]
        assert neg_rep["subscores"]["db_key_tables"]["pct"] == 0.0, neg_rep["subscores"]
        assert neg_rep["subscores"]["db_key_columns"]["pct"] == 0.0, neg_rep["subscores"]
        assert neg_rep["subscores"]["ui4_scenes"]["pct"] == 0.0, neg_rep["subscores"]
        assert neg_rep["subscores"]["ui4_scenes"]["dead_on_disc"] == 1, neg_rep["subscores"]
        assert len(neg_rep["invalid_parser_bindings"]) == 1, neg_rep["invalid_parser_bindings"]

        # 2. Negative control (a): dead-island TU with ZERO non-test callers MUST be `staged_unwired` and score 0%!
        dead_manifest = {
            "ui4_scenes": {
                "deadscene": {"name": "DeadScene", "source": "tu", "has_bgf": True, "reachability": "reachable_retail"},
            },
            "xml_schemas": {"dead_xml": {"files": 1, "tags": ["DeadXmlTag"], "attributes_by_tag": {}}},
            "db_schema": {"DeadTable": {"rows": 5, "columns": ["SecretCol"], "source": "tu"}},
            "string_tables": {"deadstrings": {"count": 1, "source": "tu"}},
            "audio_banks": {"fev": ["DeadAudio.fev"], "fsb": []},
        }
        dead_rep = audit_from_inputs(
            game="test",
            manifest=dead_manifest,
            known_unused={},
            bindings_cfg={},
            engine_roots=["apps/carview", "libs"],
            base_root=tmp,
            key_tables_override={"DeadTable"},
        )
        assert "libs/fake/src/dead_island.cpp" in dead_rep["staged_unwired_files"], dead_rep["staged_unwired_files"]
        assert dead_rep["score_pct"] == 0.0, dead_rep
        assert dead_rep["subscores"]["ui4_scenes"]["pct"] == 0.0, dead_rep["subscores"]
        assert dead_rep["subscores"]["db_key_tables"]["pct"] == 0.0, dead_rep["subscores"]
        assert dead_rep["subscores"]["db_key_columns"]["pct"] == 0.0, dead_rep["subscores"]
        assert dead_rep["subscores"]["string_tables"]["pct"] == 0.0, dead_rep["subscores"]
        assert dead_rep["subscores"]["audio_fev_banks"]["pct"] == 0.0, dead_rep["subscores"]

        # 3. Negative control (b): generic column names (`Id`, `Name`) queried on `OtherTable` MUST NOT leak onto `TargetTable`!
        leak_manifest = {
            "ui4_scenes": {},
            "xml_schemas": {},
            "db_schema": {
                "OtherTable": {"rows": 5, "columns": ["Id", "Name"], "source": "tu"},
                "TargetTable": {"rows": 5, "columns": ["Id", "Name", "Code"], "source": "tu"},
            },
            "string_tables": {},
            "audio_banks": {"fev": [], "fsb": []},
        }
        leak_rep = audit_from_inputs(
            game="test",
            manifest=leak_manifest,
            known_unused={},
            bindings_cfg={},
            engine_roots=["apps/carview", "libs"],
            base_root=tmp,
            key_tables_override={"TargetTable"},
        )
        assert leak_rep["subscores"]["db_key_tables"]["pct"] == 100.0, leak_rep["subscores"]
        assert leak_rep["subscores"]["db_key_columns"]["covered"] == 1, leak_rep["subscores"]
        assert leak_rep["subscores"]["db_key_columns"]["total"] == 3, leak_rep["subscores"]
        assert "TargetTable.Id" in leak_rep["gaps"]["db_key_columns_missing_sample"], leak_rep["gaps"]
        assert "TargetTable.Name" in leak_rep["gaps"]["db_key_columns_missing_sample"], leak_rep["gaps"]

        # 4. Positive control: real literals + string_tables exemption + audio_fev_locale_families collapsing -> 100%!
        pos_manifest = {
            "ui4_scenes": {
                "realscene": {"name": "RealScene", "source": "tu", "has_bgf": True, "reachability": "reachable_retail"},
                "deadkinect": {"name": "704_Kinect_Main", "source": "disc_zip", "has_bgf": True, "reachability": "dead_on_disc"},
            },
            "xml_schemas": {
                "pos_xml": {
                    "files": 1,
                    "tags": ["RealXmlTag"],
                    "attributes_by_tag": {"RealXmlTag": ["RealXmlAttr", "dyn_param0"]},
                }
            },
            "db_schema": {
                "RealTable": {"rows": 5, "columns": ["Id", "ModelName", "Year"], "source": "tu"},
            },
            "string_tables": {
                "realstrings": {"count": 10, "source": "tu"},
                "storefront": {"count": 50, "source": "tu"},
            },
            "audio_banks": {"fev": ["CoDriver_EN.fev", "CoDriver_FR.fev", "CoDriver_DE.fev"], "fsb": []},
        }
        good_bindings = {
            "xml_scopes": {"pos_xml": ["libs/fake/src/parser.cpp"]},
            "binding": [
                {
                    "kind": "xml_attr",
                    "category": "pos_xml",
                    "tokens": ["dyn_param0"],
                    "file": "libs/fake/src/parser.cpp",
                    "pattern": '"dyn_param" + std::to_string(0)',
                }
            ],
        }
        pos_unused = {
            "string_tables": {"storefront": "Xbox Live Storefront (offline unreachable)"},
            "audio_fev_locale_families": {
                "codriver": {
                    "prefix": "CoDriver_",
                    "canonical_locale": "EN",
                    "file": "libs/fake/src/parser.cpp",
                    "pattern": '"CoDriver_" + lang + ".fev"',
                    "reason": "Dynamic locale loader",
                }
            },
        }
        pos_rep = audit_from_inputs(
            game="test",
            manifest=pos_manifest,
            known_unused=pos_unused,
            bindings_cfg=good_bindings,
            engine_roots=["apps/carview", "libs"],
            base_root=tmp,
            key_tables_override={"RealTable"},
        )
        assert pos_rep["score_pct"] == 100.0, pos_rep
        assert pos_rep["subscores"]["db_key_columns"]["pct"] == 100.0, pos_rep["subscores"]
        assert pos_rep["subscores"]["string_tables"]["unused_verified"] == 1, pos_rep["subscores"]
        assert pos_rep["subscores"]["audio_fev_banks"]["locale_collapsed"] == 2, pos_rep["subscores"]
        assert pos_rep["subscores"]["ui4_scenes"]["total"] == 1 and pos_rep["subscores"]["ui4_scenes"]["dead_on_disc"] == 1
        assert len(pos_rep["invalid_parser_bindings"]) == 0, pos_rep["invalid_parser_bindings"]

    print(
        f"audit-coverage self-test PASSED: comment-only xml={neg_rep['subscores']['xml_all_schemas']['pct']}%, "
        f"dead_island_score={dead_rep['score_pct']}% (staged_unwired={dead_rep['staged_unwired_count']}), "
        f"sql_no_leak={leak_rep['subscores']['db_key_columns']['covered']}/{leak_rep['subscores']['db_key_columns']['total']}, "
        f"real_literals_score={pos_rep['score_pct']}%"
    )
    return 0


def main() -> None:
    parser = argparse.ArgumentParser(description="SPVA Pillar 1 coverage & ignored-data auditor.")
    parser.add_argument("--self-test", action="store_true", help="Run comment-stripping, reachability & SQL/XML self-tests")
    parser.add_argument("--game", default="fh1")
    parser.add_argument("--out", type=Path, help="Write an isolated report instead of updating tracked coverage")
    parser.add_argument(
        "--fxobj-inventory",
        action="store_true",
        help="Run standalone FH2 .fxobj track/car/homespace shader family asset inventory (inventory ONLY)",
    )
    parser.add_argument(
        "--fxobj-media-root",
        type=Path,
        action="append",
        default=[],
        help="Retail FH2 media directory to scan for .fxobj shaders (repeatable)",
    )
    args = parser.parse_args()

    if args.self_test:
        sys.exit(run_self_test())

    if args.fxobj_inventory:
        roots = list(args.fxobj_media_root)
        if not roots:
            reg = tomllib.loads((ROOT / "parity/games.toml").read_text(encoding="utf-8"))
            cfg = reg["games"].get(args.game, {})
            for key in ("disc_media_dir", "tu_media_dir", "update_dir", "unpacked_disc_dir"):
                val = cfg.get(key)
                if val:
                    cand = Path(val) if Path(val).is_absolute() else (ROOT / val)
                    if cand.is_dir():
                        roots.append(cand)
        inv = inventory_fh2_fxobj_shaders(roots)
        if args.out:
            args.out.parent.mkdir(parents=True, exist_ok=True)
            args.out.write_text(json.dumps(inv, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(inv["summary"], indent=2))
        return

    try:
        r = audit_game(args.game, args.out)
    except (ValueError, OSError, KeyError, RuntimeError) as exc:
        sys.exit(f"Coverage unavailable: {exc}")
    s = r["subscores"]
    print(f"=== SPVA Pillar 1 Coverage Audit ({args.game}) : {r['score_pct']:.2f}% ===")
    if r.get("staged_unwired_files"):
        print(f"  Staged/unwired TUs (0% credit): {r['staged_unwired_count']} ({', '.join(r['staged_unwired_files'][:8])})")
    print(
        f"  UI4 scenes:      {s['ui4_scenes']['covered']}/{s['ui4_scenes']['total']} ({s['ui4_scenes']['pct']}%)  "
        f"[+{s['ui4_scenes']['unused_verified']} unused, +{s['ui4_scenes']['dead_on_disc']} dead_on_disc]"
    )
    print(
        f"  DB key tables:   {s['db_key_tables']['covered']}/{s['db_key_tables']['total']} ({s['db_key_tables']['pct']}%)  "
        f"| key cols: {s['db_key_columns']['covered']}/{s['db_key_columns']['total']} ({s['db_key_columns']['pct']}%) "
        f"| all DB: {s['db_all_tables']['covered']}/{s['db_all_tables']['total']} ({s['db_all_tables']['pct']}%)"
    )
    print(f"  XML tags/attrs:  {s['xml_all_schemas']['covered']}/{s['xml_all_schemas']['total']} ({s['xml_all_schemas']['pct']}%)")
    if "club_challenges" in r["gaps"]["xml_by_category"]:
        cc = r["gaps"]["xml_by_category"]["club_challenges"]
        print(f"    1000 Club XML: {cc['covered']}/{cc['checked']} ({cc['pct']}%)")
    print(
        f"  String tables:   {s['string_tables']['covered']}/{s['string_tables']['total']} ({s['string_tables']['pct']}%) "
        f"[+{s['string_tables']['unused_verified']} unused, {s['string_tables']['locales']} locales]"
    )
    print(
        f"  Audio .fev:      {s['audio_fev_banks']['covered']}/{s['audio_fev_banks']['total']} ({s['audio_fev_banks']['pct']}%) "
        f"[+{s['audio_fev_banks']['locale_collapsed']} locale_collapsed, {s['audio_fev_banks']['fev_events_total']} events]"
    )
    if "fxobj_shader_inventory" in r:
        fx = r["fxobj_shader_inventory"]["summary"]
        print(
            f"  FH2 .fxobj inv:  track={fx['track_total']} car={fx['car_total']} "
            f"homespace={fx['homespace_total']} driver_hands={fx['driver_hands_total']} "
            f"v2={fx['vfx_v2_total']} [inventory only; behavioral_coverage_verified=False]"
        )
    if r["invalid_parser_bindings"]:
        print(f"  WARNING invalid parser_bindings: {r['invalid_parser_bindings']}")
    if r["gaps"]["db_key_tables_missing"]:
        print("  Missing key DB tables:", r["gaps"]["db_key_tables_missing"])


if __name__ == "__main__":
    main()
