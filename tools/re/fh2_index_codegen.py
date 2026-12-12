"""Index Lavender partitions and attribute profile samples without modifying captures."""

from __future__ import annotations

import csv
import hashlib
import json
import re
from collections import Counter
from pathlib import Path

from fh2_evidence import require

INIT = re.compile(rb"\{ 0x([0-9A-Fa-f]{8}), (\w+) \}")
DEFINITION = re.compile(rb"^DEFINE_REX_FUNC\((\w+)\)\s*\{")
CALL = re.compile(rb"\b(?:REX_TAIL_CALL\((\w+)\)|(\w+)\(ctx,\s*base\))")
LABEL = re.compile(rb"^loc_([0-9A-Fa-f]{8}):")
INDIRECT = b"REX_CALL_INDIRECT_FUNC("
SCHEMA = """
CREATE TABLE generated(addr TEXT, variant TEXT, file TEXT, start INTEGER, end INTEGER, instructions INTEGER,
                       PRIMARY KEY(addr,variant));
CREATE INDEX generated_file ON generated(file,start);
CREATE TABLE calls(src TEXT, dst TEXT, kind TEXT, line INTEGER, variant TEXT, unresolved TEXT);
CREATE TABLE generated_files(file TEXT PRIMARY KEY, sha256 TEXT);
"""


def init_names(text: bytes) -> dict[bytes, str]:
    pairs = INIT.findall(text)
    by_name = {name: raw.decode().upper() for raw, name in pairs}
    require(len(by_name) == len(pairs) > 0 and len(set(by_name.values())) == len(pairs),
            "Missing or ambiguous ShiftGlue init table")
    return by_name


def code_symbols(names, symbol):
    if symbol in names:
        return names[symbol]
    return names.get(symbol.removeprefix(b"__imp__").removeprefix(b"ieee_"))


def definitions(text, names):
    """Report inclusive definition lines and each emitted direct or indirect call site."""
    current = None
    for line_no, line in enumerate(text.splitlines(), 1):
        if line.startswith(b"DEFINE_REX_FUNC("):
            m = DEFINITION.match(line)
            require(m and current is None, f"Invalid function declaration on line {line_no}")
            symbol = m[1]
            current = code_symbols(names, symbol)
            require(current, f"Function absent from init table: {symbol!r}")
            variant = "ieee" if symbol.startswith(b"ieee_") else "primary"
            first = line_no
            instructions = 0
            calls = []
        elif current is not None:
            if line == b"}":
                yield current, variant, first, line_no, instructions, calls
                current = None
            elif line.startswith(b"\t// "):
                instructions += 1
            elif INDIRECT in line:
                calls.append((current, None, "indirect", line_no, variant, None))
            elif b"(ctx," in line or b"REX_TAIL_CALL(" in line:
                for m in CALL.finditer(line):
                    name = m[1] or m[2]
                    dst = code_symbols(names, name)
                    kind = "tail" if m[1] else "direct"
                    calls.append((current, dst, kind, line_no, variant, None if dst else name.decode()))
    require(current is None, f"Truncated generated definition {current}")


def index_generated(db, directory, assignments):
    names = init_names((directory / "lavender_shift_init.cpp").read_bytes())
    files = {f"lavender_shift_recomp.{part}.cpp" for part in assignments.values()}
    outputs = set(json.loads((directory / "codegen.stamp").read_bytes())["outputs"])
    require(files <= outputs, "Missing generated partition in codegen stamp")
    seen = set()
    for file in sorted(files):
        raw = (directory / file).read_bytes()
        db.execute("INSERT INTO generated_files VALUES(?,?)", (file, hashlib.sha256(raw).hexdigest()))
        for addr, variant, first, last, count, calls in definitions(raw, names):
            if variant == "primary":
                require(addr in assignments and assignments[addr] == int(file.split(".")[1]),
                        f"Wrong partition for {addr}: {file}")
                seen.add(addr)
            db.execute("INSERT INTO generated VALUES(?,?,?,?,?,?)", (addr, variant, file, first, last, count))
            db.executemany("INSERT INTO calls VALUES(?,?,?,?,?,?)", calls)
    require(seen == assignments.keys(), "Unmatched generated definitions")


def verified_file(db, directory, file):
    expected = db.execute("SELECT sha256 FROM generated_files WHERE file=?", (file,)).fetchone()
    require(expected and re.fullmatch(r"lavender_shift_recomp\.\d+\.cpp", file), f"Unknown partition {file}")
    text = (directory / file).read_bytes()
    require(hashlib.sha256(text).hexdigest() == expected[0], f"Stale generated file {file}")
    return text


def sample_locations(raw, spans, requested):
    """Compute instruction addresses within a known span only, resetting on branch labels."""
    result = {}
    lines = raw.splitlines()
    for address, first, last in spans:
        pending = [n for n in requested if first <= n <= last]
        if not pending:
            continue
        current, pc = None, int(address, 16)
        for pos in range(first, max(pending) + 1):
            line = lines[pos - 1]
            label = LABEL.match(line)
            if label:
                pc, current = int(label[1], 16), None
            elif line.startswith(b"\t// "):
                current = f"{pc:08X}"
                pc += 4
            if pos in requested:
                result[pos] = (address, current if pos < last else None)
    return result


def capture(db, meta, folder, limit):
    """Map sampled source lines and/or observed entry counts, never inferring execution from graph edges."""
    record = json.loads((folder / "capture.json").read_text(encoding="utf-8-sig"))
    build = meta["build"]
    require(record.get("codegen_fingerprint") == build["codegen_fingerprint"], "Capture fingerprint mismatch")
    if "oracle_exe_sha256" in record:
        require(record["oracle_exe_sha256"] == build["oracle_exe_sha256"], "Capture executable mismatch")
    rows = Counter()
    samples = folder / "samples.csv"
    if samples.is_file():
        with samples.open(encoding="utf-8-sig", newline="") as stream:
            for row in csv.DictReader(stream):
                name = row["source_file"].replace("\\", "/").rsplit("/", 1)[-1]
                if name.startswith("lavender_shift_recomp.") and row["source_line"]:
                    rows[name, int(row["source_line"])] += 1
    result = {}
    for file in sorted({file for file, _ in rows}):
        raw = verified_file(db, Path(meta["generated"]), file)
        spans = db.execute("SELECT addr,start,end FROM generated WHERE file=?", (file,))
        matches = sample_locations(raw, spans, {n for name, n in rows if name == file})
        for line, (address, instruction) in matches.items():
            result[file, line] = dict(file=file, line=line, addr=address, inferred_instruction=instruction,
                                      samples=rows[file, line])
    probe = folder / "probe.json"
    counts = Counter()
    if probe.is_file():
        calls = json.loads(probe.read_bytes())["calls"]
        for address, count in (calls.items() if isinstance(calls, dict) else calls):
            raw = str(address).upper().removeprefix("0X")
            require(re.fullmatch("[0-9A-F]{8}", raw) and type(count) is int and count >= 0, "Invalid probe entry")
            if count:
                counts[raw] += count
    require(result or counts, "No attributable samples or probe entries")
    known = {r[0]: r[1] for r in db.execute("SELECT addr,instructions FROM generated WHERE variant='primary'")}
    entered = known.keys() & counts.keys()
    return dict(codegen_fingerprint=build["codegen_fingerprint"], executable_recorded="oracle_exe_sha256" in record,
                generated_samples=sum(rows.values()), mapped_samples=sum(r["samples"] for r in result.values()),
                locations=sorted(result.values(), key=lambda r: -r["samples"])[:limit],
                observed_functions=len(entered), unknown_functions=len(counts.keys() - entered),
                static_instructions_in_entered_functions=sum(known[a] for a in entered),
                most_entered=[dict(addr=a, calls=counts[a]) for a in sorted(entered, key=lambda a: (-counts[a], a))[:limit]])
