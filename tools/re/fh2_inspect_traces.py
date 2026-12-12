"""Read-only Lavender observations. Preserve unknown slots and separate render order from caller identity."""
from __future__ import annotations

from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "parity"))
from xpad_inputs import parse_json


def _records(path, digest):
    if not path.is_file() or not 0 < path.stat().st_size <= 512 << 20:
        raise ValueError("expected a nonempty trace up to 512 MiB")
    with path.open("rb") as stream:
        for i, line in enumerate(stream, 1):
            if not line.endswith(b"\n") or len(line) > 4 << 20:
                raise ValueError(f"truncated or oversized record {i}")
            digest.update(line)
            row = parse_json(line)
            if not isinstance(row, dict):
                raise ValueError(f"invalid trace record {i}")
            yield row


def _texture(t):
    return (t["slot"], t["base"], t["width"], t["height"], t["format"])


def _surface(s):
    return (s["slot"], s["key"], s["depth"], s["width"], s["height"], s["format"], s["samples"])


def inspect_draws(path: Path, shader: str = "") -> dict:
    """Group adjacent draw submissions to identical targets. No replay or invocation of guest code."""
    if not isinstance(shader, str) or shader and not re.fullmatch("[0-9a-fA-F]{16}", shader):
        raise ValueError("expected a 16-hex-digit pixel shader hash")
    shader = shader.upper()
    digest = hashlib.sha256()
    frame, index, chain, previous = -1, -1, None, None
    frames = draws = chains = suppressed = probes = 0
    matched, vertices, targets, transitions, bindings = (Counter() for _ in range(5))
    examples = []
    for row in _records(path, digest):
        if type(row["frame"]) is not int or row["frame"] < frame or row["frame"] < 0:
            raise ValueError("invalid frame order")
        if row["frame"] != frame:
            frame, index, chain, previous = row["frame"], -1, None, None
            frames += 1
        index += 1
        if type(row["index"]) is not int or row["index"] != index:
            raise ValueError(f"non-contiguous draw index in frame {frame}")
        ps = row["draw_pixel"]
        if not isinstance(ps, str) or not re.fullmatch("[A-F0-9]{16}", ps):
            raise ValueError("invalid draw shader hash")
        if row["pixel"] and not row["pixel"].startswith("shader_" + ps + "_"):
            raise ValueError("inconsistent pixel shader identity")
        if any(type(row[k]) is not bool for k in ("hud", "probe_on", "suppressed")):
            raise ValueError("invalid draw state")
        draws += 1
        probes += row["probe_on"]
        suppressed += row["suppressed"]
        surface = tuple(_surface(s) for s in row["surfaces"])
        if surface != chain:
            chains += 1
            chain = surface
        if not shader or ps == shader:
            matched[ps] += 1
            vertices[row["vertex"]] += 1
            targets[surface] += 1
            if previous:
                transitions[(previous, ps)] += 1
            for t in row["textures"]:
                if t["valid"] is True:
                    bindings[_texture(t)] += 1
            if len(examples) < 8:
                examples.append({k: row[k] for k in ("frame", "index", "vertex", "pixel", "hud", "suppressed")})
        previous = ps
    if not matched:
        raise ValueError("no matching draw")
    return {"schema": "shift.fh2.draws.v1", "sha256": digest.hexdigest(), "frames": frames,
            "draws": draws, "target_runs": chains, "suppressed": suppressed, "probe_draws": probes,
            "matched": sum(matched.values()), "pixel_shaders": matched.most_common(50),
            "vertices": vertices.most_common(20), "adjacent_shaders": transitions.most_common(20),
            "surface_fields": ["slot", "key", "depth", "width", "height", "format", "samples"],
            "target_sets": targets.most_common(20),
            "texture_fields": ["slot", "base", "width", "height", "format"],
            "texture_bindings": bindings.most_common(20), "examples": examples,
            "scope": "Observed submission order. No inferred caller, resource dependency or visible pixel coverage."}


def inspect_callers(path: Path, entries: list[str], depth: int = 6) -> dict:
    """Rank nearest guest callers from folded stacks, using only explicit TU2 entry addresses."""
    if (not isinstance(entries, list) or not 1 <= len(entries) <= 256 or type(depth) is not int
            or not 1 <= depth <= 32 or any(not re.fullmatch("[0-9a-fA-F]{8}", a) for a in entries)):
        raise ValueError("provide TU2 function addresses and a positive depth up to 32")
    if not 0 < path.stat().st_size <= 512 << 20:
        raise ValueError("invalid folded profile size")
    entries = {a.upper() for a in entries}
    digest = hashlib.sha256()
    counts = Counter()
    with path.open("rb") as f:
        for line in f:
            digest.update(line)
            stack, count = line.decode("utf8").strip().rsplit(" ", 1)
            if not line.endswith(b"\n") or not count.isdigit() or int(count) <= 0:
                raise ValueError("invalid folded stack")
            callers = []
            for frame in stack.split(";"):
                match = re.fullmatch(r"(?:__imp__)?sub_([0-9a-fA-F]{8})", frame)
                if match:
                    address = match[1].upper()
                    if address in entries:
                        counts[(address, *reversed(callers[-depth:]))] += int(count)
                        break
                    callers.append(address)
    if not counts:
        raise ValueError("no supplied TU2 entry in profile")
    return {"schema": "shift.fh2.draw_callers.v1", "sha256": digest.hexdigest(),
            "entry_then_callers": counts.most_common(100), "samples": sum(counts.values())}


def snapshot_transitions(trace: Path, snapshots: list[dict], *, initial_word=None) -> dict:
    """CurrentSnapshots supplies nine raw indexes. Never use Shift's enum as a guest slot index."""
    # TU2 82D2CFD0 initializes current-by-group words to 45. 82D34400
    # rejects indexes >=44. Scope this interpretation to the verified table
    # including its ordering and category data.
    table = json.dumps(snapshots, sort_keys=True, separators=(",", ":"), allow_nan=False).encode()
    table_sha = hashlib.sha256(table).hexdigest()
    if table_sha == "22af37b1f350bcc2305568fc477ba4b5087a02c74d82a7982b72e48fbbde5055":
        initial_word = 45
    digest = hashlib.sha256()
    samples = observed = transitions = 0
    last_qpc = 0
    prior = None
    changes, initial, unknown, unset = [], [], Counter(), Counter()
    slot_groups = defaultdict(set)

    def resolve(slot, index):
        if index == initial_word:
            return {"index": index, "name": None, "group": None, "state": "tu2_initial_value"}
        if not 0 <= index < len(snapshots):
            return {"index": index, "name": None, "group": None}
        row = snapshots[index]
        slot_groups[slot].add(row["group"])
        return {"index": index, "name": row["name"], "group": row["group"]}

    for row in _records(trace, digest):
        if row["event"] != "sim_tick":
            continue
        qpc = row["qpc_ns"]
        if (type(qpc) is not int or qpc <= last_qpc or type(row["sample_seq"]) is not int
                or row["sample_seq"] != samples):
            raise ValueError("missing or out-of-order simulation sample")
        samples += 1
        last_qpc = qpc
        values = row["audio_snaps"]
        if values is None:
            prior = None
            continue
        if not isinstance(values, list) or len(values) != 9 or not all(type(x) is int for x in values):
            raise ValueError("invalid mixer slot vector")
        if observed == 0:
            initial = [resolve(i, v) for i, v in enumerate(values)]
        observed += 1
        for slot, new in enumerate(values):
            if new == initial_word:
                unset[slot] += 1
            elif not 0 <= new < len(snapshots):
                unknown[(slot, new)] += 1
            if prior is None or new == prior[slot]:
                continue
            before, after = resolve(slot, prior[slot]), resolve(slot, new)
            transitions += 1
            if len(changes) < 200:
                changes.append({"qpc_ns": qpc, "sample_seq": samples - 1, "slot": slot, "from": before, "to": after})
        prior = values
    if not observed:
        raise ValueError("trace has no readable mixer snapshots")
    return {"trace_sha256": digest.hexdigest(), "sim_ticks": samples, "samples_with_mixer": observed,
            "snapshot_count": len(snapshots), "initial": initial, "changes": changes,
            "change_count": transitions, "truncated": transitions > len(changes),
            "slot_groups": {str(i): sorted(v) for i, v in slot_groups.items()},
            "table_sha256": table_sha, "tu2_initial_word": initial_word, "initial_word_samples_by_slot": dict(unset),
            "unresolved_slot_values": unknown.most_common(30),
            "scope": "Mixer table indexes in XML order. Transitions do not establish audible playback or gain."}
