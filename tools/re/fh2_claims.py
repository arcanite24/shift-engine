"""Local, immutable evidence records. Never add game content to the working tree."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path, PurePosixPath
import re
import sqlite3
import subprocess
import sys
import tempfile
import tomllib
from contextlib import closing

import fh2_index as index
import re_build
from re_build import require, sha256
from live_evidence import digest, parse_json

ROOT = index.ROOT
STORE = index.VAULT / "claims"
VERSION = 1
TEXT = {"question", "finding", "parser", "consumer", "observation", "negative_case", "engine_test"}
ROLES = {"asset", "parser", "consumer", "runtime", "negative", "test"}


def identifier(value):
    require(isinstance(value, str) and re.fullmatch(r"[a-z][a-z0-9-]{0,79}", value), "Invalid claim ID")
    return value


def validate(data):
    identifier(data["id"])
    for field in TEXT:
        require(isinstance(data[field], str) and 0 < len(data[field].strip()) <= 2048, f"Invalid {field}")
    require(data["confidence"] in ("candidate", "inferred", "observed"), "Unrecognized confidence")
    for field in ("functions", "asset_keys"):
        values = data[field]
        require(isinstance(values, list) and 0 < len(values) <= 64 and len(set(values)) == len(values),
                f"Invalid {field}")
    for key in data["asset_keys"]:
        path = PurePosixPath(key)
        require(path.parts[:1] == ("media",) and key == path.as_posix() and ".." not in path.parts
                and "\\" not in key and ":" not in key and len(path.parts) > 1, "Expected a full VFS key")
    for func in data["functions"]:
        require(re.fullmatch("[0-9A-F]{8}", func), "Expected uppercase hexadecimal function start")
    deps = data["dependencies"]
    require(isinstance(deps, list) and len(deps) <= 128 and {d["role"] for d in deps} == ROLES,
            f"Expected evidence for {sorted(ROLES)}")
    for d in deps:
        require(isinstance(d["path"], str) and d["path"].strip(), "Missing dependency path")
    require({d.get("key") for d in deps if d["role"] == "asset"} == set(data["asset_keys"]),
            "Every asset key must have its own source dependency")


def context(oracle_dir, db_path, functions):
    cfg = tomllib.loads((ROOT / "parity/games.toml").read_text(encoding="utf-8"))["games"]["fh2"]
    cfg["oracle_build_dir"] = str(oracle_dir)
    build = re_build.identity("fh2", cfg, "tu2", index.VAULT / "code")
    with closing(index.open_db(db_path)) as db:
        meta = index.metadata(db)
        for field in ("codegen_fingerprint", "pe_sha256", "xex_sha256", "xexp_sha256", "partitions_sha256"):
            require(build[field] == meta["build"][field], f"Wrong index build for {field}")
        checked = set()
        for addr in functions:
            require(db.execute("SELECT 1 FROM functions WHERE addr=?", (addr,)).fetchone(),
                    f"Missing function start {addr}")
            fn = index.function(db, addr, meta, 1, checked)
            require(fn["generated"], f"No emitted definition for {addr}")
    return build


def dependency(d):
    target = (ROOT / d["path"]).resolve(strict=True)
    require(target.is_file() and target.stat().st_size > 0, f"Empty dependency: {target}")
    result = {"role": d["role"], "path": str(target), "sha256": sha256(target)}
    if d["role"] == "asset":
        result["key"] = d["key"]
    return result


def check_winners(record):
    # Never take a media root or executable from a claim. A digest of an exported
    # disc file alone cannot detect a replacement in the title update.
    from fh2_inspect import Mount
    source, update = (os.getenv(k) for k in ("SHIFT_FH2_ISO", "SHIFT_FH2_TU"))
    require(source and update, "Observed claims require SHIFT_FH2_ISO and SHIFT_FH2_TU")
    tool = os.getenv("SHIFT_RE_TOOL") or ROOT / "build/apps/re-tool" / (
        "shift-re-tool.exe" if os.name == "nt" else "shift-re-tool")
    mount = Mount(source, update, tool)
    for asset in record["dependencies"]:
        if asset["role"] != "asset":
            continue
        path, _, member = asset["key"].partition("!")
        mount._resolve(path, member)
        resolved = mount.inputs[asset["key"]]
        require(resolved["sha256"] == asset["sha256"], f"Stale mounted winner for {asset['key']}")


def check_capture(record):
    if record["confidence"] != "observed":
        return
    # Bind the observation to its raw trace and to the binary in the live run manifest.
    trace_paths = {Path(d["path"]): d["sha256"] for d in record["dependencies"] if d["role"] == "runtime"}
    confirmed = set()
    for path in trace_paths:
        if path.suffix != ".json":
            continue
        run = parse_json(path.read_bytes())
        if not isinstance(run, dict):
            continue
        meta = run.get("oracle_run") or run.get("runs", {}).get("oracle")
        if meta is None:
            continue
        require(run.get("manifest", {}).get("build", {}).get("oracle_sha256") == record["build"]["oracle_exe_sha256"],
                "Mixed oracle builds")
        trace = meta.get("trace_jsonl") or next((s.split("=", 1)[1] for s in meta.get("cmd", [])
                                                 if s.startswith("--lavender_oracle_trace=")), None)
        require(trace and Path(trace).resolve() in trace_paths and type(meta.get("exit_code")) is int
                and meta["exit_code"] == 0 and meta.get("crashed") is False,
                "Missing clean oracle manifest or raw runtime trace")
        target = Path(trace).resolve()
        if run.get("interactive") or "trace_sha256" in run:
            require(run.get("trace_sha256") == trace_paths[target], "Trace digest differs from oracle recording")
        confirmed.add(target)
    require(confirmed and all(p in confirmed for p in trace_paths if p.name == "oracle_trace.jsonl"),
            "Missing matching oracle manifest and raw runtime trace")
    check_winners(record)


def seal(draft, build):
    validate(draft)
    record = {k: draft[k] for k in sorted(TEXT | {"functions", "asset_keys", "id", "confidence"})}
    record.update(version=VERSION, build=build,
                  dependencies=[dependency(d) for d in draft["dependencies"]])
    check_capture(record)
    return {**record, "digest": digest(record)}


def verify(record, build):
    validate(record)
    require(record["version"] == VERSION and record["build"] == build, "Stale build or claim version")
    require(digest({k: v for k, v in record.items() if k != "digest"}) == record["digest"], "Modified claim")
    for d in record["dependencies"]:
        require(dependency(d) == d, f"Stale {d['role']} dependency: {d['path']}")
    check_capture(record)


def publish(record, store=STORE):
    store.mkdir(parents=True, exist_ok=True)
    path = store / (identifier(record["id"]) + ".json")
    # Exclusive hard-link publication protects concurrent agents from lost updates.
    with tempfile.NamedTemporaryFile(dir=store, delete=False) as output:
        temp = Path(output.name)
        output.write((json.dumps(record, indent=2, allow_nan=False) + "\n").encode())
    try:
        os.link(temp, path)
    finally:
        temp.unlink(missing_ok=True)
    return path


def search(term, oracle_dir, db_path=index.DEFAULT_INDEX, *, store=STORE, limit=20):
    require(isinstance(term, str) and len(term) <= 256 and type(limit) is int and 1 <= limit <= 100, "Invalid query")
    valid, invalid = [], []
    for path in sorted(store.glob("*.json")):
        try:
            require(not path.is_symlink() and path.stat().st_size <= 1024 * 1024, "Invalid claim file")
            record = parse_json(path.read_bytes())
            validate(record)
            require(record["id"] == path.stem, "Misfiled claim")
            fields = ("id", "question", "finding", "asset_keys", "functions", "parser", "consumer")
            if not any(term.casefold() in str(record[k]).casefold() for k in fields):
                continue
            verify(record, context(oracle_dir, db_path, record["functions"]))
            valid.append(record)
        except (OSError, KeyError, TypeError, ValueError, AttributeError, sqlite3.Error, subprocess.TimeoutExpired) as exc:
            invalid.append({"id": path.stem, "error": str(exc)})
        if len(valid) + len(invalid) >= limit:
            break
    return {"claims": valid, "invalid": invalid}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--oracle-bin-dir", type=Path, default=os.getenv("SHIFT_ORACLE_BIN") or index.VAULT / "oracle-bin")
    parser.add_argument("--index", type=Path, default=index.DEFAULT_INDEX)
    command = parser.add_subparsers(dest="command", required=True)
    command.add_parser("add").add_argument("draft", type=Path)
    command.add_parser("query").add_argument("term", nargs="?", default="")
    args = parser.parse_args()
    try:
        if args.command == "add":
            draft = parse_json(args.draft.read_bytes())
            validate(draft)
            record = seal(draft, context(args.oracle_bin_dir.resolve(), args.index, draft["functions"]))
            print(publish(record))
            return 0
        result = search(args.term, args.oracle_bin_dir.resolve(), args.index)
        print(json.dumps(result, indent=2, allow_nan=False))
        return 0 if result["claims"] and not result["invalid"] else 1
    except (KeyError, OSError, TypeError, ValueError, AttributeError, sqlite3.Error, subprocess.TimeoutExpired) as exc:
        print(str(exc), file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
