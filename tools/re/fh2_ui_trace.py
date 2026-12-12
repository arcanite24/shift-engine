"""Inspect a bounded Lavender trace prefix for UI file requests and loading hooks.

    python -B tools/re/fh2_ui_trace.py path/to/oracle_trace.jsonl

Lavender's NoteFileOpen observes guest paths, including ZIP containers.
NoteLoadingScreen is emitted by the loading-screen minimum bypass. Neither
hook identifies the active scene, slide, object, or bound value.
"""

import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import sys


DEFAULT_BYTES = 512 * 1024


def _object(pairs):
    obj = dict(pairs)
    if len(obj) != len(pairs):
        raise ValueError("duplicate JSON key")
    return obj


def _number(value):
    return type(value) in (int, float) and math.isfinite(value) and value >= 0


def _invalid_constant(token):
    raise ValueError(f"invalid JSON number {token}")


def _request(path):
    if not isinstance(path, str) or not path or any(ord(c) < 32 for c in path):
        raise ValueError("invalid file_open path")
    name = path.replace("\\", "/").lower()
    drive, sep, key = name.partition(":/")
    if not sep or drive not in {"game", "d"}:
        return None
    if (key in {"media/ui.zip", "media/audio/ui/ui4audio.xml"} or key.startswith("media/ui/")):
        if ":" in key or any(part in {"", ".", ".."} for part in key.split("/")):
            raise ValueError("ambiguous UI path")
        return key
    return None


def inspect_ui_activity(trace: Path, max_bytes: int = DEFAULT_BYTES) -> dict:
    """Hash exactly the complete records read. No inferred transition or state duration."""
    if type(max_bytes) is not int or max_bytes <= 0:
        raise ValueError("max_bytes must be positive")
    initial = trace.stat()
    digest = hashlib.sha256()
    counts = Counter()
    events = []
    used = lines = ticks = last_tick = last_hook = 0
    last_ms = 0
    with trace.open("rb") as source:
        while used < min(initial.st_size, max_bytes):
            line = source.readline(min(max_bytes - used, DEFAULT_BYTES))
            if not line.endswith(b"\n"):
                if used + len(line) == max_bytes < initial.st_size:
                    break  # Deliberately bounded prefix, not an incomplete final record.
                raise ValueError(f"truncated or oversized trace record {lines + 1}")
            used += len(line)
            lines += 1
            digest.update(line)
            row = json.loads(line.decode("utf-8"), object_pairs_hook=_object, parse_constant=_invalid_constant)
            if not isinstance(row, dict) or row.get("event") not in ("sim_tick", "fiz", "file_open", "loading_screen"):
                raise ValueError(f"unrecognized Lavender record {lines}")
            kind, qpc = row["event"], row.get("qpc_ns")
            if type(qpc) is not int or qpc <= 0:
                raise ValueError(f"missing QPC at record {lines}")
            if kind == "fiz":
                continue
            # Sim ticks are timestamped before acquiring the trace lock. Compare
            # their order separately from file and loading hooks stamped inside it.
            if kind == "sim_tick":
                if type(row.get("sample_seq")) is not int or row["sample_seq"] != ticks or qpc <= last_tick:
                    raise ValueError(f"missing or unordered simulation sample at record {lines}")
                ticks += 1
                last_tick = qpc
                continue
            ms = row.get("t_ms")
            if not _number(ms) or ms < last_ms or qpc <= last_hook:
                raise ValueError(f"invalid UI hook clock at record {lines}")
            last_ms, last_hook = ms, qpc
            entry = dict(line=lines, event=kind, qpc_ns=qpc, t_ms=ms)
            if kind == "file_open":
                key = _request(row.get("path"))
                if key is None:
                    continue
                entry.update(path=row["path"], key=key)
            else:
                if not _number(row.get("min_s")):
                    raise ValueError(f"invalid loading minimum at record {lines}")
                entry["minimum_skipped_s"] = row["min_s"]
            counts[kind] += 1
            events.append(entry)
    final = trace.stat()
    if (initial.st_size, initial.st_mtime_ns, initial.st_ino) != (final.st_size, final.st_mtime_ns, final.st_ino):
        raise ValueError("trace changed while reading")
    if not events:
        raise ValueError("no observed guest UI requests or loading hooks in the inspected range")
    return {"schema": "shift.fh2.ui_activity.v1", "trace_bytes": initial.st_size, "prefix_bytes": used,
            "prefix_sha256": digest.hexdigest(), "prefix_only": used < initial.st_size, "lines": lines,
            "sim_ticks": ticks, "counts": dict(counts), "observations": events,
            "scene_transitions": None, "runtime_binding_observed": False,
            "scope": "Guest paths and skipped loading minima only. File opens do not prove a successful read, "
                     "an active ZIP member, scene presentation, binding changes or loading duration."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--max-bytes", type=int, default=DEFAULT_BYTES)
    args = parser.parse_args()
    try:
        print(json.dumps(inspect_ui_activity(args.trace, args.max_bytes), indent=2, allow_nan=False))
    except (OSError, ValueError, OverflowError) as exc:
        sys.exit(f"UI activity inspection failed: {exc}")


if __name__ == "__main__":
    main()
