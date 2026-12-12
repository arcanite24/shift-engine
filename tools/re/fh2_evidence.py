"""Read-only FH2 TU2 evidence lookup. Emits JSON locations, never guest code.

Use Python 3.11+. Run without arguments for a local consistency check.
The catalogs and unpacked assets are snapshots, not a live VFS observation.
"""

import argparse
import hashlib
import json
import re
import struct
import sys
import tomllib
import zipfile
import zlib
from pathlib import Path, PurePosixPath


ROOT = Path(__file__).resolve().parents[2]


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def load(path):
    return json.loads(path.read_bytes())


def key(path):
    parts = path.replace("\\", "/").split("/")
    require(all(x and x not in (".", "..") and ":" not in x for x in parts), f"Invalid relative path: {path}")
    return "/".join(parts).casefold()


def checked_file(path, catalog, name):
    entries = [item for item in catalog["files"] if key(item["path"]) == key(name)]
    require(len(entries) == 1, f"Expected one catalog record for {name}")
    data = path.read_bytes()
    actual = digest(data)
    require(len(data) == entries[0]["size"] and actual == entries[0]["sha256"].lower(),
            f"Size or SHA-256 mismatch: {path}")
    return actual


def checked_members(archive, directory, prefix=""):
    """Method 21 is decoded by the existing extractor. Check its output against ZIP metadata."""
    members = {}
    with zipfile.ZipFile(archive) as source:
        for entry in source.infolist():
            if entry.is_dir():
                continue
            logical = key(prefix + entry.filename)
            require(logical not in members, f"Ambiguous member: {logical}")
            path = directory / PurePosixPath(entry.filename.replace("\\", "/"))
            require(path.resolve().is_relative_to(directory.resolve()), f"Member escapes extraction root: {path}")
            data = path.read_bytes()
            require(len(data) == entry.file_size and zlib.crc32(data) == entry.CRC, f"Stale extraction: {path}")
            members[logical] = path
    require(members, f"No members: {archive}")
    return members


def image_base(data):
    offset = struct.unpack_from("<I", data, 60)[0]
    require(data[:2] == b"MZ" and data[offset:offset + 4] == b"PE\0\0", "Expected a mapped PE image")
    require(struct.unpack_from("<H", data, offset + 24)[0] == 0x10B, "Expected PE32")
    return struct.unpack_from("<I", data, offset + 52)[0]


def matched_strings(data, strings):
    base = image_base(data)
    count = 0
    for item in strings:
        at = int(item["addr"], 16) - base
        value = item["text"].encode({"ascii": "ascii", "utf-16be": "utf-16-be"}[item["encoding"]])
        count += bool(value and at >= 0 and data.startswith(value, at))
    return count


def verify_code(code, export, generated):
    summary = load(export / "export_summary.json")
    symbols = load(export / "symbols.json")
    strings = load(export / "strings_xrefs.json")
    graph = load(export / "callgraph.json")
    require(summary["program"] == symbols["program"] == "default_tu2_ghidra.pe", "Wrong Ghidra program")
    require(summary["language_id"] == symbols["language_id"] == "PowerPC:BE:64:Xenon", "Unexpected processor")
    image = (code / "default_tu2.bin").read_bytes()
    normalized = (code / summary["program"]).read_bytes()
    require(len(image) > 4096 and image[4096:] == normalized[4096:] and image_base(image) == image_base(normalized),
            "Ghidra image body or base differs from TU2")
    hits = matched_strings(image, strings)
    require(hits and hits == len(strings) == summary["strings_xrefs_count"], "Incomplete or stale TU2 string index")
    funcs = {f["addr"].upper(): f for f in symbols["functions"]}
    require(len(funcs) == len(symbols["functions"]) == summary["total_funcs"], "Inconsistent symbol counts")
    assignments = load(generated / "codegen.partition.json")["assignments"]
    require(assignments and assignments.keys() <= funcs.keys(), "Recomp partitions disagree with Ghidra symbols")
    stamp = load(generated / "codegen.stamp")["fingerprint"]
    require(stamp and stamp == (generated / "codegen.build.stamp").read_text().splitlines()[0],
            "Recomp generation and build fingerprints disagree")
    info = dict(program=summary["program"], export_folder=str(export), image_sha256=digest(image),
                ghidra_sha256=digest(normalized), string_locations_matched=hits, functions=len(funcs),
                named=summary["named_funcs"], graph_nodes=len(graph), recomp_functions=len(assignments),
                decompiled_ok=summary["decompiled_ok"], bad_instruction_functions=summary["halt_baddata_funcs"],
                codegen_fingerprint=stamp)
    base_path = code / "default_base.bin"
    if base_path.is_file():
        other = matched_strings(base_path.read_bytes(), strings)
        require(other < hits, "Base and TU2 cannot be distinguished by the string index")
        info["same_locations_in_base"] = other
    return info, strings, funcs, graph, assignments


def definition(generated, address, part):
    path = generated / f"lavender_shift_recomp.{part}.cpp"
    pattern = re.compile(rb"^DEFINE_REX_FUNC\(sub_" + address.encode("ascii") + rb"\)", re.I)
    with path.open("rb") as stream:
        for number, line in enumerate(stream, 1):
            if pattern.match(line):
                return f"{path}:{number}"
    raise ValueError(f"Missing expected definition for {address} in {path}")


def lookup(address, funcs, graph, assignments, generated):
    address = address.upper().removeprefix("0X")
    require(re.fullmatch("[0-9A-F]{8}", address) and address in funcs, f"Unknown function start: {address}")
    symbol = funcs[address]
    node = graph.get(address.lower())
    location = definition(generated, address, assignments[address]) if address in assignments else None
    return dict(address=address, name=symbol["name"] if symbol["named"] else None, size=symbol["size"],
                recomp=location, graph_indexed=node is not None,
                callers=node["callers"] if node else None, callees=node["callees"] if node else None)


def xml_hits(field, disc, update):
    hits = []
    for logical, path in sorted((disc | update).items()):
        if not logical.startswith("gametunablesettings/") or not logical.endswith(".xml"):
            continue
        raw = path.read_bytes()
        encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
        lines = [i for i, line in enumerate(raw.decode(encoding).splitlines(), 1) if field in line]
        if lines:
            hits.append(dict(path=str(path), layer="update" if logical in update else "disc", lines=lines))
    return hits


def inspect(vault, oracle, field=None, function=None):
    assets, code = vault / "assets", vault / "code"
    generated = oracle / ".local/generated/default"
    inputs = oracle / ".local/game/codegen"
    disc, update = (load(assets / f"{layer}-catalog.json") for layer in ("disc", "update"))
    require(update["title_id"] == "4D530AA4" and update["media_id"] == "54FD9324", "Unexpected FH2 title/media")
    settings = assets / "disc/media/gametunablesettings.zip"
    media = assets / "update/media.zip"
    hashes = {
        "codegen_xex": checked_file(inputs / "default.xex", disc, "default.xex"),
        "codegen_xexp": checked_file(inputs / "default.xexp", update, "default.xexp"),
        "disc_settings": checked_file(settings, disc, "media/gametunablesettings.zip"),
        "update_media": checked_file(media, update, "media.zip"),
        "disc_db": checked_file(assets / "disc/media/db/gamedb.slt", disc, "media/db/gamedb.slt"),
    }
    settings_files = checked_members(settings, assets / "unpacked_disc/gametunablesettings", "gametunablesettings/")
    update_files = checked_members(media, assets / "unpacked_tu")
    hashes["update_db"] = digest(update_files["db/gamedb.slt"].read_bytes())
    sys.path.insert(0, str(ROOT / "tools/parity"))
    from re_build import export_dir

    info, strings, funcs, graph, assignments = verify_code(code, export_dir(code, "tu2", prefer_index=True), generated)
    manifest = vault / "manifest.json"
    warnings = ["Static snapshots only. Runtime asset selection and the running executable are unverified."]
    if not manifest.exists() or not load(manifest).get("db_schema"):
        warnings.append("Vault manifest missing or lacks db_schema. Do not use it for coverage scoring.")
    result = dict(title=update["title_id"], media=update["media_id"], hashes=hashes, code=info,
                  disc_settings_checked=len(settings_files), update_members_checked=len(update_files),
                  warnings=warnings)
    targets = set()
    if field:
        hits = [x for x in strings if x["text"] == field]
        result["field"] = field
        result["tunables_text_matches"] = xml_hits(field, settings_files, update_files)
        result["exact_string_addresses"] = [item["addr"] for item in hits]
        targets.update(f.split(":")[0] for hit in hits for f in hit["funcs"])
        if not targets:
            warnings.append("No indexed function for this exact string. This does not establish absence.")
    if function:
        targets.add(function)
    result["functions"] = [lookup(t, funcs, graph, assignments, generated) for t in sorted(targets)]
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vault", type=Path, default=ROOT / ".local/truth/fh2")
    parser.add_argument("--oracle", type=Path, help="Lavender checkout, defaults to parity/games.toml")
    query = parser.add_mutually_exclusive_group()
    query.add_argument("--field", help="Exact Ghidra string and literal tunable XML text")
    query.add_argument("--function", help="Hexadecimal function start, with or without 0x")
    args = parser.parse_args()
    try:
        cfg = tomllib.loads((ROOT / "parity/games.toml").read_text(encoding="utf-8"))
        report = inspect(args.vault, args.oracle or Path(cfg["games"]["fh2"]["oracle_repo"]), args.field, args.function)
    except (OSError, ValueError, KeyError, IndexError, TypeError, struct.error, zipfile.BadZipFile) as exc:
        print(json.dumps({"error": str(exc)}), file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2))
    return 1 if (args.field is not None or args.function is not None) and not report["functions"] else 0


if __name__ == "__main__":
    sys.exit(main())
