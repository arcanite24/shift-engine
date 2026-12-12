"""Canonical XInput schedule and strict JSON reader shared by capture and verification."""
from __future__ import annotations

import json
import math
import re
from pathlib import Path
from typing import Any


def number(v: Any) -> bool:
    return type(v) in (int, float) and -1e100 < v < 1e100 and math.isfinite(v)


def parse_json(data: str | bytes) -> Any:
    def obj(pairs):
        value = dict(pairs)
        if len(value) != len(pairs):
            raise ValueError("duplicate JSON key")
        return value

    def finite(raw):
        value = float(raw)
        if not math.isfinite(value):
            raise ValueError("non-finite JSON number")
        return value

    return json.loads(data, object_pairs_hook=obj, parse_constant=finite, parse_float=finite)


# Standard Xbox 360 XInput wButtons bitmask (matches xinput_shim.cpp and oracle_pad_source.cpp).
XINPUT_BUTTONS: dict[str, int] = {
    "DPAD_UP": 0x0001,
    "UP": 0x0001,
    "DPAD_DOWN": 0x0002,
    "DOWN": 0x0002,
    "DPAD_LEFT": 0x0004,
    "LEFT": 0x0004,
    "DPAD_RIGHT": 0x0008,
    "RIGHT": 0x0008,
    "START": 0x0010,
    "BACK": 0x0020,
    "VIEW": 0x0020,
    "LS": 0x0040,
    "RS": 0x0080,
    "LB": 0x0100,
    "RB": 0x0200,
    "A": 0x1000,
    "B": 0x2000,
    "X": 0x4000,
    "Y": 0x8000,
}

ALLOWED_ACTIONS = {"tap", "hold", "release", "set"}
FORBIDDEN_VERBS = {"jump_stage", "trigger_event", "teleport", "fake_finish", "cheat"}

def encode_button_mask(buttons: list[str] | int | None) -> int:
    if buttons is None:
        return 0
    if isinstance(buttons, int):
        return int(buttons) & 0xFFFF
    mask = 0
    for b in buttons:
        key = str(b).strip().upper()
        if key not in XINPUT_BUTTONS:
            raise ValueError(f"Unknown XInput button '{b}'")
        mask |= XINPUT_BUTTONS[key]
    return mask


def load_and_validate_timeline(path: Path) -> dict[str, Any]:
    raw = parse_json(path.read_bytes())
    if not isinstance(raw, dict):
        raise ValueError("Timeline JSON root must be an object")
    for key in ("slice_id", "game", "duration_s", "events", "checkpoints"):
        if key not in raw:
            raise ValueError(f"Timeline missing required key '{key}'")

    if raw.get("schema_version") != 1 or type(raw.get("schema_version")) is not int:
        raise ValueError("Unsupported timeline schema")
    for key in ("slice_id", "game"):
        if not isinstance(raw[key], str) or not re.fullmatch(r"[A-Za-z0-9_-]+", raw[key]):
            raise ValueError(f"Invalid {key}")
    if not number(raw["duration_s"]) or raw["duration_s"] <= 0:
        raise ValueError("Invalid timeline duration")
    events = raw["events"]
    if not isinstance(events, list):
        raise ValueError("Timeline 'events' must be a list")
    for idx, ev in enumerate(events):
        if not isinstance(ev, dict):
            raise ValueError(f"Event[{idx}] must be an object")
        act = str(ev.get("action", "")).strip().lower()
        if act in FORBIDDEN_VERBS or any(k in FORBIDDEN_VERBS for k in ev.keys()):
            raise ValueError(f"Event[{idx}] uses forbidden self-faking verb '{act}'; only real XInput actions allowed")
        if act not in ALLOWED_ACTIONS:
            raise ValueError(f"Event[{idx}] invalid action '{act}' (allowed: {sorted(ALLOWED_ACTIONS)})")
        if not number(ev.get("t_s")) or not 0 <= ev["t_s"] <= raw["duration_s"]:
            raise ValueError(f"Event[{idx}] must have non-negative t_s")
        encode_button_mask(ev.get("buttons", []))

    checkpoints = raw["checkpoints"]
    if not isinstance(checkpoints, list) or not checkpoints:
        raise ValueError("Timeline 'checkpoints' must be a non-empty list")
    seen_ids: set[str] = set()
    for idx, cp in enumerate(checkpoints):
        cid = str(cp.get("id", "")).strip()
        if not re.fullmatch(r"[A-Za-z0-9_-]+", cid) or cp.get("id") != cid or cid in seen_ids:
            raise ValueError(f"Checkpoint[{idx}] missing or duplicate id '{cid}'")
        seen_ids.add(cid)
        if not number(cp.get("t_s")) or not 0 <= cp["t_s"] <= raw["duration_s"]:
            raise ValueError(f"Checkpoint[{idx}] must have non-negative t_s")

    return raw


def expand_xpad_schedule(events: list[dict[str, Any]]) -> list[tuple[float, dict[str, int]]]:
    """Expand high-level tap/hold/release/set events into ordered (t_s, pad_state) transitions."""
    transitions: list[tuple[float, str, dict[str, int]]] = []
    for ev in events:
        t = float(ev["t_s"])
        act = str(ev["action"]).strip().lower()
        mask = encode_button_mask(ev.get("buttons", []))
        state = {
            "buttons": mask,
            "lt": max(0, min(255, int(ev.get("lt", 0)))),
            "rt": max(0, min(255, int(ev.get("rt", 0)))),
            "lx": max(-32768, min(32767, int(ev.get("lx", 0)))),
            "ly": max(-32768, min(32767, int(ev.get("ly", 0)))),
            "rx": max(-32768, min(32767, int(ev.get("rx", 0)))),
            "ry": max(-32768, min(32767, int(ev.get("ry", 0)))),
        }
        if act == "tap":
            hold_s = max(0.05, float(ev.get("hold_s", 0.12)))
            transitions.append((t, "press", state))
            transitions.append((t + hold_s, "release_mask", {"buttons": mask}))
        elif act == "hold":
            transitions.append((t, "press", state))
        elif act == "release":
            if mask:
                transitions.append((t, "release_mask", {"buttons": mask}))
            else:
                transitions.append((t, "clear", {}))
        elif act == "set":
            transitions.append((t, "set", state))

    transitions.sort(key=lambda item: item[0])
    cur = {"buttons": 0, "lt": 0, "rt": 0, "lx": 0, "ly": 0, "rx": 0, "ry": 0}
    out: list[tuple[float, dict[str, int]]] = []
    for t, kind, payload in transitions:
        if kind == "press":
            cur = dict(cur)
            cur["buttons"] |= payload["buttons"]
            for k in ("lt", "rt", "lx", "ly", "rx", "ry"):
                if payload[k] != 0:
                    cur[k] = payload[k]
        elif kind == "release_mask":
            cur = dict(cur)
            cur["buttons"] &= ~payload["buttons"]
        elif kind == "clear":
            cur = {"buttons": 0, "lt": 0, "rt": 0, "lx": 0, "ly": 0, "rx": 0, "ry": 0}
        elif kind == "set":
            cur = dict(payload)
        out.append((t, dict(cur)))
    return out
