"""Build inventory rows from local evidence. Asset candidates never imply mounted winners."""

import hashlib
import json
import re
import tomllib
import zipfile
from pathlib import Path

import fh2_evidence as evidence
from fh2_evidence import key, require


SCHEMA = """
CREATE TABLE functions(addr TEXT PRIMARY KEY, name TEXT, ns TEXT, size INTEGER, named INTEGER,
                       graph TEXT, plate TEXT);
CREATE TABLE decomp(addr TEXT PRIMARY KEY, file TEXT, line INTEGER, bad_instructions INTEGER, sha256 TEXT);
CREATE TABLE bodies(addr TEXT, start TEXT, end TEXT);
CREATE TABLE slots(addr TEXT, vtable TEXT, slot INTEGER, class TEXT, source TEXT);
CREATE TABLE labels(addr TEXT, name TEXT, origin TEXT, detail TEXT);
CREATE TABLE strings(addr TEXT, location TEXT, text TEXT, encoding TEXT);
CREATE TABLE assets(layer TEXT, package TEXT, path TEXT, size INTEGER, sha256 TEXT, crc32 TEXT);
CREATE TABLE fields(layer TEXT, package TEXT, path TEXT, name TEXT, line INTEGER);
"""
INDEXES = """
CREATE INDEX body_start ON bodies(start);
CREATE INDEX slots_fn ON slots(addr);
CREATE INDEX slots_vtable ON slots(vtable);
CREATE INDEX slots_class ON slots(class COLLATE NOCASE);
CREATE INDEX label_addr ON labels(addr);
CREATE INDEX labels_name ON labels(name COLLATE NOCASE);
CREATE INDEX strings_fn ON strings(addr);
CREATE INDEX strings_text ON strings(text COLLATE NOCASE);
CREATE INDEX calls_src ON calls(src);
CREATE INDEX calls_dst ON calls(dst);
CREATE INDEX asset_path ON assets(path);
CREATE INDEX field_name ON fields(name COLLATE NOCASE);
"""


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def addresses(value):
    return value if isinstance(value, list) else [value]


def add_labels(db, oracle):
    config = oracle / "config"
    reviewed = tomllib.loads((config / "fh2-symbols.toml").read_text(encoding="utf-8"))["symbols"]
    for name, sites in reviewed.items():
        for site in addresses(sites):
            db.execute("INSERT INTO labels VALUES(?,?,?,?)", (f"{site:08X}", name, "reviewed", "fh2-symbols.toml"))
    mapped = tomllib.loads((config / "fh2-symbols-mapped.toml").read_text(encoding="utf-8"))["mapped"]
    for name, (site, _, method) in mapped.items():
        db.execute("INSERT INTO labels VALUES(?,?,?,?)", (f"{site:08X}", name, "candidate", method))
    for source in sorted((oracle / "docs/findings").glob("*.toml")):
        for row in tomllib.loads(source.read_text(encoding="utf-8")).get("finding", []):
            for match in re.finditer(r"(?:sub_|0x)([0-9A-Fa-f]{8})\b", str(row.get("v2", ""))):
                detail = f"{source.name} ({row.get('confidence', 'unknown')})"
                db.execute("INSERT INTO labels VALUES(?,?,?,?)",
                           (match[1].upper(), row["name"], "finding", detail))


def add_assets(db, assets):
    for layer in ("disc", "update"):
        catalog = evidence.load(assets / f"{layer}-catalog.json")
        require(len(catalog["files"]) == catalog["file_count"], f"Truncated {layer} catalog")
        for item in catalog["files"]:
            name = key(item["path"])
            path = assets / layer / item["path"]
            expected = item["sha256"].lower()
            require(path.is_file() and path.stat().st_size == item["size"] and digest(path) == expected,
                    f"Stale catalog asset: {path}")
            db.execute("INSERT INTO assets VALUES(?,?,?,?,?,?)",
                       (layer, "", name, item["size"], expected, None))
            if not name.endswith(".zip"):
                continue
            with zipfile.ZipFile(path) as archive:
                db.executemany("INSERT INTO assets VALUES(?,?,?,?,?,?)", (
                    (layer, name, key(entry.filename), entry.file_size, None, f"{entry.CRC:08x}")
                    for entry in archive.infolist() if not entry.is_dir()
                ))
    settings = "media/gametunablesettings.zip"
    for layer, package, extracted, prefix in (
        ("disc", settings, "unpacked_disc/gametunablesettings", "gametunablesettings/"),
        ("update", "media.zip", "unpacked_tu", ""),
    ):
        files = evidence.checked_members(assets / layer / package, assets / extracted, prefix)
        for logical, path in files.items():
            if not logical.startswith("gametunablesettings/") or not logical.endswith(".xml"):
                continue
            raw = path.read_bytes()
            encoding = "utf-16" if raw[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8-sig"
            for line_number, text in enumerate(raw.decode(encoding).splitlines(), 1):
                # Literal XML tokens are search hints. Comments and inactive profiles remain visible.
                tokens = sorted(set(re.findall(r"[A-Za-z_][\w.-]+", text)))
                db.executemany("INSERT INTO fields VALUES(?,?,?,?,?)",
                               ((layer, package, logical.removeprefix(prefix), t, line_number) for t in tokens))


def add_decomp(db, folder, snapshot):
    summary = evidence.load(folder / "export_summary.json")
    require(summary["program"] == "default_tu2_ghidra.pe", "Incorrect decompilation program")
    if folder != snapshot:
        require(digest(folder / "symbols.json") == digest(snapshot / "symbols.json"),
                "Would mix decompilation from a different symbol inventory")
    files = sorted((folder / "decomp").glob("*.c"))
    require(len(files) == summary["decomp_files"], "Decompilation file count differs from summary")
    for path in files:
        raw = path.read_bytes()
        sha256 = hashlib.sha256(raw).hexdigest()
        for line, text in enumerate(raw.splitlines(), 1):
            if not text.startswith(b"// @addr "):
                continue
            addr = re.match(rb"// @addr 0x([0-9A-Fa-f]{8})\s", text)
            require(addr, f"Invalid decompilation banner in {path}")
            marker = re.search(rb"@halt_baddata (\d+)", text)
            db.execute("INSERT INTO decomp VALUES(?,?,?,?,?)", (
                addr[1].decode().upper(), path.name, line, int(marker[1]) if marker else 0, sha256))
    ok, bad = db.execute("SELECT count(*),count(CASE WHEN bad_instructions>0 THEN 1 END) FROM decomp").fetchone()
    require(ok == summary["decompiled_ok"] and bad == summary["halt_baddata_funcs"],
            "Inconsistent decompilation coverage")


def add_graph(db, snapshot, funcs, graph, strings):
    for addr, fn in funcs.items():
        node = graph.get(addr.lower())
        if node and node.get("body_ranges"):
            db.executemany("INSERT INTO bodies VALUES(?,?,?)", (
                (addr, low.upper(), high.upper()) for low, high in node["body_ranges"]))
        db.execute("INSERT INTO functions VALUES(?,?,?,?,?,?,?)", (
            addr, fn["name"], fn["ns"], fn["size"], fn["named"],
            json.dumps(node) if node is not None else None, fn["plate"]))
    db.executemany("INSERT INTO strings VALUES(?,?,?,?)", (
        (target.split(":")[0].upper(), item["addr"].upper(), item["text"], item["encoding"])
        for item in strings for target in item["funcs"]
    ))
    tables = evidence.load(snapshot / "vtables.json")
    db.executemany("INSERT INTO slots VALUES(?,?,?,?,?)", (
        (slot["addr"].removeprefix("0x").upper(), table.removeprefix("0x").upper(), slot["idx"],
         info["class_name"], info["source"])
        for table, info in tables.items() for slot in info["slots"]
    ))
