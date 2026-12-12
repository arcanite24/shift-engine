"""Build and query the local FH2 static index, or analyze fingerprinted Lavender samples."""

from __future__ import annotations

import argparse
import json
import re
import sqlite3
import sys
import tomllib
import uuid
import zipfile
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/parity"))
sys.path.insert(0, str(ROOT / "tools/re"))

import fh2_evidence as evidence
import fh2_index_codegen as codegen
import fh2_index_sources as sources
import re_build
from re_build import require, sha256

VAULT = ROOT / ".local/truth/fh2"
DEFAULT_INDEX = VAULT / "index.sqlite3"
APP_ID = 0x46483249
SCHEMA = sources.SCHEMA + codegen.SCHEMA + "CREATE TABLE metadata(data TEXT);"
TABLES = set(re.findall(r"CREATE TABLE (\w+)", SCHEMA))


def open_db(index):
    db = sqlite3.connect(Path(index).resolve().as_uri() + "?mode=ro", uri=True)
    db.row_factory = sqlite3.Row
    db.execute("PRAGMA trusted_schema=OFF")
    return db


def checked_schema(db, *, upgrading=False):
    require(db.execute("PRAGMA application_id").fetchone()[0] == APP_ID, "Foreign index database")
    tables = {r[0] for r in db.execute("SELECT name FROM sqlite_master WHERE type='table'")}
    require(tables == TABLES or (upgrading and tables == TABLES - {"bodies"}), "Unexpected index tables. Use a separate output path")


def validate_snapshot(snapshot, build):
    manifest = snapshot / "manifest.json"
    if not manifest.is_file():
        require(snapshot.name in ("base", "tu2"), "Unsealed snapshot")
        return "legacy-unsealed"
    report = evidence.load(manifest)
    require(report["schema"] == 1 and report["backend"] == "ghidra" and not report["partial"]
            and report["mode"] in ("named", "index", "all") and report["run"] == snapshot.name,
            "Unsupported Ghidra snapshot")
    for field in ("game", "program", "title_id", "media_id", "xex_sha256", "xexp_sha256", "mapped_sha256",
                  "pe_sha256", "partitions_sha256", "analysis_settings_sha256", "codegen_fingerprint"):
        require(report["build"][field] == build[field], f"Snapshot build mismatch for {field}")
    expected = {"export_summary.json", "symbols.json", "strings_xrefs.json", "vtables.json", "callgraph.json"}
    require(expected <= report["files"].keys(), "Incomplete snapshot manifest")
    for name in expected:
        require(sha256(snapshot / name) == report["files"][name], f"Stale snapshot {name}")
    return "sealed"


def anchors(vault, oracle, snapshot, decomp, executable):
    generated = oracle / ".local/generated/default"
    files = [Path(executable), vault / "assets/disc-catalog.json", vault / "assets/update-catalog.json",
             vault / "code/default_tu2_ghidra.pe", vault / "code/default_tu2.bin",
             oracle / "config/fh2-symbols.toml", oracle / "config/fh2-symbols-mapped.toml",
             generated / "codegen.stamp", generated / "codegen.build.stamp",
             generated / "codegen.partition.json", generated / "lavender_shift_init.cpp",
             oracle / ".local/game/codegen/default.xex", oracle / ".local/game/codegen/default.xexp"]
    files += sorted((oracle / "docs/findings").glob("*.toml"))
    files += sorted((oracle / "config/analysis").glob("*.toml"))
    files += [snapshot / f"{n}.json" for n in ("export_summary", "symbols", "callgraph", "vtables", "strings_xrefs")]
    for folder in {decomp, snapshot}:
        if (folder / "manifest.json").exists():
            files.append(folder / "manifest.json")
    if (decomp / "export_summary.json").exists():
        files.append(decomp / "export_summary.json")
    return {str(path): sha256(path) for path in files}


def inventory(db):
    counts = {name: db.execute(f"SELECT count(*) FROM {name}").fetchone()[0] for name in sorted(TABLES - {"metadata"})}
    counts["functions_with_ranges"] = db.execute("SELECT count(DISTINCT addr) FROM bodies").fetchone()[0]
    counts["graph_missing"] = db.execute("SELECT count(*) FROM functions WHERE graph IS NULL").fetchone()[0]
    counts["bad_instruction_functions"] = db.execute("SELECT count(*) FROM decomp WHERE bad_instructions>0").fetchone()[0]
    counts["unresolved_direct"] = db.execute("SELECT count(*) FROM calls WHERE unresolved IS NOT NULL").fetchone()[0]
    counts["call_kinds"] = dict(db.execute("SELECT kind,count(*) FROM calls GROUP BY kind"))
    counts["label_origins"] = dict(db.execute("SELECT origin,count(*) FROM labels GROUP BY origin"))
    return counts


def populate(db, vault, snapshot, oracle_bin_dir):
    cfg = tomllib.loads((ROOT / "parity/games.toml").read_text(encoding="utf-8"))["games"]["fh2"]
    code = vault / "code"
    oracle = re_build.path_for(cfg["oracle_repo"])
    generated = oracle / ".local/generated/default"
    image = str(code / "default_tu2_ghidra.pe")
    cfg.update(ghidra_tu_binary=image, zword_tu_binary=image, oracle_build_dir=str(oracle_bin_dir or vault / "oracle-bin"))
    build = re_build.identity("fh2", cfg, "tu2", code)
    snapshot = snapshot or re_build.export_dir(code, "tu2", prefer_index=True)
    snapshot = snapshot.resolve()
    decomp = re_build.export_dir(code, "tu2", verify_all=True)
    if not (decomp / "export_summary.json").exists():
        decomp = snapshot
    seal = validate_snapshot(snapshot, build)
    if seal == "sealed":
        # A Ghidra PE snapshot can be reused by distinct instrumented Lavender builds.
        # Report both executable hashes instead of silently attaching the current one.
        original_build = evidence.load(snapshot / "manifest.json")["build"]
        build["snapshot_oracle_exe_sha256"] = original_build["oracle_exe_sha256"]
    decomp_seal = validate_snapshot(decomp, build)
    inputs = anchors(vault, oracle, snapshot, decomp, build["oracle_exe"])
    info, strings, funcs, graph, assignments = evidence.verify_code(code, snapshot, generated)
    db.executescript(f"PRAGMA application_id={APP_ID};" + SCHEMA)
    sources.add_graph(db, snapshot, funcs, graph, strings)
    sources.add_decomp(db, decomp, snapshot)
    sources.add_labels(db, oracle)
    codegen.index_generated(db, generated, assignments)
    sources.add_assets(db, vault / "assets")
    db.executescript(sources.INDEXES)
    counts = inventory(db)
    require(inputs == anchors(vault, oracle, snapshot, decomp, build["oracle_exe"]), "Sources changed while building the index")
    result = dict(schema=1, build=build, inventory=counts, code=info, generated=str(generated),
                  snapshot=seal, decomp_status=decomp_seal, decomp_dir=str(decomp / "decomp"), inputs=inputs)
    db.execute("INSERT INTO metadata VALUES(?)", (json.dumps(result),))
    db.commit()
    require(db.execute("PRAGMA quick_check").fetchone()[0] == "ok", "SQLite validation failed")
    return result


def build_index(index=DEFAULT_INDEX, *, snapshot=None, vault=VAULT, oracle_bin_dir=None):
    index = Path(index).resolve()
    index.parent.mkdir(parents=True, exist_ok=True)
    if index.exists():
        with closing(open_db(index)) as old:
            checked_schema(old, upgrading=True)
    temp = index.with_name(f".{index.name}.{uuid.uuid4().hex}.tmp")
    try:
        with closing(sqlite3.connect(temp)) as db:
            result = populate(db, Path(vault).resolve(), snapshot, oracle_bin_dir)
        temp.replace(index)
        return {k: v for k, v in result.items() if k != "inputs"}
    finally:
        temp.unlink(missing_ok=True)


def metadata(db):
    checked_schema(db)
    meta = json.loads(db.execute("SELECT data FROM metadata").fetchone()[0])
    require(meta["schema"] == 1 and meta["inputs"], "Unknown or empty FH2 index")
    for path, expected in meta["inputs"].items():
        require(sha256(Path(path)) == expected, f"Stale index, rebuild after change to {path}")
    return meta


def rows(db, sql, *args):
    return [dict(row) for row in db.execute(sql, args)]


def function(db, addr, meta, limit, checked):
    record = dict(db.execute("SELECT * FROM functions WHERE addr=?", (addr,)).fetchone())
    graph = record.pop("graph")
    record["graph_indexed"] = graph is not None
    record["graph"] = None
    if graph is not None:
        node = json.loads(graph)
        record["graph"] = {k: node[k][:limit] if k in node else None for k in ("callers", "callees", "computed_calls", "body_ranges")}
        record["edge_counts"] = {k: len(node[k]) for k in record["graph"] if k in node}
    record["generated"] = rows(db, "SELECT * FROM generated WHERE addr=?", addr)
    for span in record["generated"]:
        file = span["file"]
        if file not in checked:
            codegen.verified_file(db, Path(meta["generated"]), file)
            checked.add(file)
    decomp = rows(db, "SELECT * FROM decomp WHERE addr=?", addr)
    if decomp:
        path = Path(meta["decomp_dir"]) / decomp[0]["file"]
        require(sha256(path) == decomp[0]["sha256"], "Stale decompilation file")
    record["decomp"] = decomp[0] if decomp else None
    for key, col in (("emitted_calls", "src"), ("emitted_callers", "dst")):
        record[key] = rows(db, f"SELECT * FROM calls WHERE {col}=? LIMIT ?", addr, limit)
        record[key + "_count"] = db.execute(f"SELECT count(*) FROM calls WHERE {col}=?", (addr,)).fetchone()[0]
    for table in ("slots", "labels", "strings"):
        record[table] = rows(db, f"SELECT * FROM {table} WHERE addr=? LIMIT ?", addr, limit)
    return record


def search(db, term, limit, meta):
    require(isinstance(term, str) and 0 < len(term.strip()) <= 512, "Expected a search term of 1 to 512 characters")
    term = term.strip()
    address = term.upper().removeprefix("SUB_").removeprefix("0X")
    is_addr = bool(re.fullmatch("[0-9A-F]{8}", address))
    results = {}
    categories = {"labels": "name", "strings": "text", "slots": "class", "fields": "name", "assets": "path"}
    for table, column in categories.items():
        if table == "assets":
            # Retain all inventory candidates, including a same-named nested member or a loose
            # logical key under media/. Namespace resolution belongs to the live VFS.
            fragment = term.replace("\\", "/").casefold()
            package, bang, member = fragment.partition("!")
            if bang:
                matches = rows(db, "SELECT * FROM assets WHERE package=? AND path=? LIMIT ?",
                               package, member.lstrip("/"), limit)
            else:
                matches = rows(db, """SELECT * FROM assets WHERE instr(path,?)
                                   ORDER BY path=? DESC, layer, package, path LIMIT ?""", fragment, fragment, limit)
        elif is_addr and table in ("slots", "strings", "labels"):
            extra = {"slots": " OR vtable=?", "strings": " OR location=?", "labels": ""}[table]
            params = (address, address) if extra else (address,)
            matches = rows(db, f"SELECT * FROM {table} WHERE addr=?{extra} LIMIT ?", *params, limit)
        else:
            matches = rows(db, f"SELECT * FROM {table} WHERE {column}=? COLLATE NOCASE LIMIT ?", term, limit)
            if not matches:
                matches = rows(db, f"SELECT * FROM {table} WHERE instr(lower({column}),lower(?)) LIMIT ?", term, limit)
        results[table] = matches
    hits = [address] if is_addr else [r[0] for r in db.execute(
        "SELECT addr FROM functions WHERE name=? COLLATE NOCASE OR ns=? COLLATE NOCASE LIMIT ?", (term, term, limit))]
    # A named site can be an instruction in a non-contiguous body. Ghidra ranges are
    # inclusive. Function size or the preceding symbol cannot establish ownership.
    sites = {label["addr"] for label in results["labels"]}
    if is_addr:
        sites.add(address)
    inside = []
    for site in sorted(sites):
        inside.extend(rows(db, "SELECT ? AS site,* FROM bodies WHERE start<=? AND end>=?", site, site, site))
    results["site_owners"] = inside[:limit]
    for key in ("site_owners", "labels", "strings", "slots"):
        hits.extend(row["addr"] for row in results[key])
    if not hits and not results["assets"]:
        hits = [r[0] for r in db.execute("SELECT addr FROM functions WHERE instr(lower(name),lower(?)) LIMIT ?",
                                         (term, limit))]
    functions, checked = [], set()
    for addr in dict.fromkeys(hits):
        if db.execute("SELECT 1 FROM functions WHERE addr=?", (addr,)).fetchone():
            functions.append(function(db, addr, meta, limit, checked))
        if len(functions) == limit:
            break
    results["functions"] = functions
    return dict(term=term, oracle_exe_sha256=meta["build"]["oracle_exe_sha256"], limit_per_list=limit, codegen_fingerprint=meta["build"]["codegen_fingerprint"],
                snapshot=meta["snapshot"], decomp_status=meta["decomp_status"], generated_dir=meta["generated"],
                decomp_dir=meta["decomp_dir"], inventory=meta["inventory"], matches=results,
                scope="Static references only. Asset rows are catalog candidates. Field matches are literal tokens.")


def query(index: Path, term: str, *, limit: int = 20) -> dict:
    require(type(limit) is int and 1 <= limit <= 100, "Limit must be 1 to 100")
    with closing(open_db(index)) as db:
        return search(db, term, limit, metadata(db))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--index", type=Path, default=DEFAULT_INDEX)
    commands = parser.add_subparsers(dest="action", required=True)
    build = commands.add_parser("build")
    build.add_argument("--snapshot", type=Path, help="Specific immutable Ghidra export directory")
    build.add_argument("--vault", type=Path, default=VAULT)
    build.add_argument("--oracle-bin-dir", type=Path, help="Directory containing the observed lavender_shift.exe")
    lookup = commands.add_parser("query")
    lookup.add_argument("term")
    samples = commands.add_parser("samples")
    samples.add_argument("capture", type=Path)
    for cmd in (samples, lookup):
        cmd.add_argument("--limit", type=int, default=20)
    args = parser.parse_args()
    try:
        if args.action == "build":
            result = build_index(args.index, snapshot=args.snapshot, vault=args.vault, oracle_bin_dir=args.oracle_bin_dir)
        elif args.action == "query":
            result = query(args.index, args.term, limit=args.limit)
        else:
            require(1 <= args.limit <= 100, "Limit must be 1 to 100")
            with closing(open_db(args.index)) as db:
                result = codegen.capture(db, metadata(db), args.capture, args.limit)
        print(json.dumps(result, indent=2))
        return 1 if args.action == "query" and not any(result["matches"].values()) else 0
    except (OSError, sqlite3.Error, ValueError, TypeError, IndexError, KeyError, zipfile.BadZipFile) as exc:
        print(json.dumps({"error": str(exc)}))
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
