#!/usr/bin/env python3
"""Multi-title SQLite gamedb.slt schema differ (RE-08).

Compares SQLite schemas across Xbox 360 Forza titles (FH1, FH2, FM3, FM4)
directly from extracted folders, standalone .slt files, or Xbox 360 XISO ISOs.
Outputs added/removed tables, column deltas, and row-count summaries.
"""
from __future__ import annotations

import argparse
from collections import Counter
from contextlib import closing
import hashlib
import importlib.util
import json
import pathlib
import sqlite3
from typing import Dict, List, Tuple


def _load_xiso_reader():
    mod_path = pathlib.Path(__file__).with_name("disc-census-multi.py")
    spec = importlib.util.spec_from_file_location("disc_census_multi", mod_path)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.XisoReader


def extract_db_bytes(source: pathlib.Path) -> bytes:
    if source.is_file() and source.suffix.lower() in (".slt", ".sqlite", ".db"):
        return source.read_bytes()
    if source.is_dir():
        matches = [p for p in source.rglob("*") if p.name.casefold() == "gamedb.slt" and p.is_file()]
        if len(matches) > 1:
            raise ValueError("Ambiguous gamedb.slt. Specify an exact database path.")
        if matches:
            return matches[0].read_bytes()
        raise FileNotFoundError(f"gamedb.slt not found under {source}")
    XisoReader = _load_xiso_reader()
    with XisoReader(source) as iso:
        for rel, sector, sz in iso.walk():
            if rel.replace("\\", "/").strip("/").casefold() == "media/db/gamedb.slt":
                return iso.read_range(sector, sz)
    raise FileNotFoundError(f"gamedb.slt not found inside ISO {source}")


def quoted(identifier: str) -> str:
    return '"' + identifier.replace('"', '""') + '"'


def inspect_schema(db_bytes: bytes) -> dict:
    with closing(sqlite3.connect(":memory:")) as conn:
        conn.deserialize(db_bytes)
        conn.execute("PRAGMA query_only = ON")
        conn.execute("PRAGMA trusted_schema = OFF")
        cur = conn.cursor()
        tables = [
            row[0]
            for row in cur.execute(
                "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name"
            ).fetchall()
        ]
        schema: Dict[str, dict] = {}
        for t in tables:
            cols = [
                {"name": r[1], "type": r[2], "notnull": bool(r[3]), "pk": bool(r[5])}
                for r in cur.execute(f'PRAGMA table_info({quoted(t)})').fetchall()
            ]
            cnt = cur.execute(f'SELECT COUNT(*) FROM {quoted(t)}').fetchone()[0]
            schema[t] = {"rows": cnt, "columns": cols}
        return {"table_count": len(tables), "tables": schema}


def diff_schemas(base_label: str, base: dict, target_label: str, target: dict) -> dict:
    bt = base["tables"]
    tt = target["tables"]
    bnames = set(bt.keys())
    tnames = set(tt.keys())
    added = sorted(tnames - bnames)
    removed = sorted(bnames - tnames)
    shared = sorted(bnames & tnames)

    col_diffs: List[dict] = []
    for t in shared:
        bc = {c["name"]: c["type"] for c in bt[t]["columns"]}
        tc = {c["name"]: c["type"] for c in tt[t]["columns"]}
        add_c = sorted(set(tc) - set(bc))
        rem_c = sorted(set(bc) - set(tc))
        retype = [
            {"column": k, "base": bc[k], "target": tc[k]}
            for k in sorted(set(bc) & set(tc))
            if bc[k].upper() != tc[k].upper()
        ]
        if add_c or rem_c or retype:
            col_diffs.append(
                {"table": t, "added_columns": add_c, "removed_columns": rem_c, "retyped": retype}
            )

    return {
        "base": base_label,
        "target": target_label,
        "base_tables": base["table_count"],
        "target_tables": target["table_count"],
        "shared_tables": len(shared),
        "added_tables": added,
        "removed_tables": removed,
        "column_diffs": col_diffs,
    }


def values_for_json(row):
    return [{"blob_sha256": hashlib.sha256(v).hexdigest()} if isinstance(v, bytes) else v for v in row]


def row_diffs(left: bytes, right: bytes, base: dict, target: dict, table=None, keys=(), limit=10):
    """Compare row multisets, or pair rows by an explicitly selected unique key."""
    shared = base["tables"].keys() & target["tables"].keys()
    if table and table not in shared:
        raise ValueError(f"Missing shared table: {table}")
    if keys and not table:
        raise ValueError("--key requires --table")
    result = {}
    with closing(sqlite3.connect(":memory:")) as a, closing(sqlite3.connect(":memory:")) as b:
        for conn, raw in ((a, left), (b, right)):
            conn.deserialize(raw)
            conn.execute("PRAGMA query_only = ON")
            conn.execute("PRAGMA trusted_schema = OFF")
        for name in sorted([table] if table else shared):
            columns = [c["name"] for c in base["tables"][name]["columns"]]
            if set(columns) != {c["name"] for c in target["tables"][name]["columns"]}:
                result[name] = {"status": "incompatible_columns"}
                continue
            sql = f"SELECT {','.join(map(quoted, columns))} FROM {quoted(name)}"
            if not keys:
                old, new = (Counter(conn.execute(sql)) for conn in (a, b))
                if old != new:
                    result[name] = {"removed": sum((old - new).values()), "added": sum((new - old).values())}
                continue
            indices = [columns.index(k) for k in keys]

            def index(conn):
                rows = {}
                for row in conn.execute(sql):
                    identity = tuple(row[i] for i in indices)
                    if identity in rows or None in identity:
                        raise ValueError(f"Not a unique non-null key: {keys}")
                    rows[identity] = row
                return rows

            old, new = index(a), index(b)
            changed = [k for k in old if k in new and old[k] != new[k]]
            examples = []
            for k in sorted(changed, key=repr)[:limit]:
                changes = {col: values_for_json((x, y)) for col, x, y in zip(columns, old[k], new[k]) if x != y}
                examples.append({"key": values_for_json(k), "before_after": changes})
            result[name] = {"key_columns": list(keys), "removed": len(old.keys() - new.keys()),
                            "added": len(new.keys() - old.keys()), "changed": len(changed), "examples": examples}
    return result


def format_diff_md(diff: dict) -> str:
    lines = [
        f"## Schema Delta: {diff['base']} -> {diff['target']}",
        "",
        f"- **Tables:** {diff['base_tables']} -> {diff['target_tables']} "
        f"(shared: {diff['shared_tables']}, added: {len(diff['added_tables'])}, removed: {len(diff['removed_tables'])})",
        f"- **Shared tables with column diffs:** {len(diff['column_diffs'])}",
        "",
    ]
    if diff["added_tables"]:
        lines.append("### Added Tables")
        lines.append(", ".join(f"`{t}`" for t in diff["added_tables"]))
        lines.append("")
    if diff["removed_tables"]:
        lines.append("### Removed Tables")
        lines.append(", ".join(f"`{t}`" for t in diff["removed_tables"]))
        lines.append("")
    if diff["column_diffs"]:
        lines += [
            "### Column Deltas on Shared Tables",
            "",
            "| Table | Added Columns | Removed Columns | Retyped |",
            "| --- | --- | --- | --- |",
        ]
        for cd in diff["column_diffs"]:
            add_s = ", ".join(f"`{c}`" for c in cd["added_columns"]) or "—"
            rem_s = ", ".join(f"`{c}`" for c in cd["removed_columns"]) or "—"
            rt_s = ", ".join(f"`{r['column']}` ({r['base']}->{r['target']})" for r in cd["retyped"]) or "—"
            lines.append(f"| `{cd['table']}` | {add_s} | {rem_s} | {rt_s} |")
    if "row_diffs" in diff:
        lines += ["", "### Row changes", "", "```json",
                  json.dumps(diff["row_diffs"], indent=2), "```"]
    return "\n".join(lines) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description="Multi-title SQLite gamedb.slt schema differ (RE-08)")
    ap.add_argument("--base", type=pathlib.Path, required=True, help="Baseline gamedb.slt, folder, or XISO")
    ap.add_argument("--base-label", default="Base")
    ap.add_argument("--target", type=pathlib.Path, required=True, help="Target gamedb.slt, folder, or XISO")
    ap.add_argument("--target-label", default="Target")
    ap.add_argument("--json", dest="json_out", type=pathlib.Path)
    ap.add_argument("--md", dest="md_out", type=pathlib.Path)
    ap.add_argument("--rows", action="store_true", help="Compare contents of all shared tables as multisets")
    ap.add_argument("--table", help="Select one shared table for row comparison")
    ap.add_argument("--key", action="append", default=[], help="Unique key column, repeat for composite keys")
    ap.add_argument("--limit", type=int, default=10, help="Maximum keyed change examples")
    args = ap.parse_args()

    if args.limit < 0 or (args.key and not args.table):
        ap.error("--limit must be nonnegative and --key requires --table")
    try:
        left, right = extract_db_bytes(args.base), extract_db_bytes(args.target)
        base_s = inspect_schema(left)
        targ_s = inspect_schema(right)
    except (ValueError, OSError, sqlite3.Error) as exc:
        ap.error(str(exc))
    d = diff_schemas(args.base_label, base_s, args.target_label, targ_s)
    d["base_sha256"] = hashlib.sha256(left).hexdigest()
    d["target_sha256"] = hashlib.sha256(right).hexdigest()
    if args.rows or args.table:
        try:
            d["row_diffs"] = row_diffs(left, right, base_s, targ_s, args.table, args.key, args.limit)
        except (ValueError, sqlite3.Error) as exc:
            ap.error(str(exc))
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(d, indent=2), encoding="utf-8")
    md = format_diff_md(d)
    if args.md_out:
        args.md_out.parent.mkdir(parents=True, exist_ok=True)
        args.md_out.write_text(md, encoding="utf-8")
    else:
        print(md)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
