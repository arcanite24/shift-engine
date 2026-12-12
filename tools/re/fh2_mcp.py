"""Read-only local MCP adapter. No network, mutation, arbitrary commands or caller-selected roots."""
from pathlib import Path
import os
from typing import Any

import fh2_claims
import fh2_index
from fh2_activation import ACTIVITIES, activations
from fh2_inspect import Mount


def configured(name: str) -> Path:
    value = os.getenv(name)
    if not value:
        raise ValueError(f"Missing server configuration {name}")
    return Path(value).resolve(strict=True)


def _mount() -> Mount:
    return Mount(configured("SHIFT_FH2_ISO"), configured("SHIFT_FH2_TU"), configured("SHIFT_RE_TOOL"))


def inspect_activation(event_id: int) -> dict[str, Any]:
    """Find one mounted solo career interaction zone by event ID. Unlock and eligibility are profile-dependent."""
    if type(event_id) is not int or not 0 < event_id < 10**9:
        raise ValueError("Expected a positive event ID up to nine digits")
    mount = _mount()
    zone = activations(mount).get(event_id)
    if zone is None:
        raise ValueError(f"No solo activation defined for event {event_id}")
    return mount.report("activation", ACTIVITIES, {"event_id": event_id, **zone})


def lookup(term: str, limit: int = 10) -> dict[str, Any]:
    """Query verified static evidence by exact field, function, asset, symbol or vtable and related claims."""
    if not 1 <= len(term.strip()) <= 256 or type(limit) is not int or not 1 <= limit <= 20:
        raise ValueError("Use a nonempty search term of up to 256 characters and a limit from 1 to 20")
    db = Path(os.getenv("SHIFT_FH2_INDEX", fh2_index.DEFAULT_INDEX))
    oracle = Path(os.getenv("SHIFT_ORACLE_BIN", fh2_index.VAULT / "oracle-bin")).resolve()
    return {"index": fh2_index.query(db, term, limit=limit),
            "evidence": fh2_claims.search(term, oracle, db, limit=limit)}


def inspect_asset(kind: str, key: str, car_id: int | None = None) -> dict[str, Any]:
    """Read a mounted UI4 scene, event, engine, FEV bank or snapshot through the shared parser."""
    if kind not in ("ui4", "event", "engine", "fev", "snapshot", "cue") or not 1 <= len(key) <= 220:
        raise ValueError("Unknown kind or invalid key")
    if key.startswith(("-", "/")) or "\\" in key or ".." in key or ":" in key or "\x00" in key:
        raise ValueError("Only virtual keys are accepted")
    from fh2_inspect import inspect_asset as inspect
    return inspect(kind, key, source=configured("SHIFT_FH2_ISO"), update=configured("SHIFT_FH2_TU"),
                   tool=configured("SHIFT_RE_TOOL"), car_id=car_id)


def inspect_capture(kind: str, shader: str = "") -> dict[str, Any]:
    """Inspect configured draws, a UI request prefix or mixer transitions. No user-supplied paths."""
    from fh2_inspect import inspect_draws, inspect_snapshots
    if kind == "draws" and len(shader) <= 128:
        return inspect_draws(configured("SHIFT_DRAW_LOG"), shader)
    if kind == "ui_activity" and not shader:
        from fh2_ui_trace import inspect_ui_activity
        return inspect_ui_activity(configured("SHIFT_ORACLE_TRACE"))
    if kind == "snapshots" and not shader:
        return inspect_snapshots(configured("SHIFT_FH2_ISO"), configured("SHIFT_FH2_TU"),
                                 configured("SHIFT_RE_TOOL"), configured("SHIFT_ORACLE_TRACE"))
    raise ValueError("Select draws with an optional shader, ui_activity or snapshots")


def inspect_series() -> dict[str, Any]:
    """Revalidate the configured four-stage Shift capture and return compact progress and incident evidence."""
    from fh2_series_report import inspect
    series = inspect(configured("SHIFT_SERIES_RUN"), configured("SHIFT_EARNED_PROFILE"),
                     configured("SHIFT_FH2_ISO"), configured("SHIFT_FH2_TU"),
                     configured("SHIFT_RE_TOOL"), configured("SHIFT_CARVIEW"))
    trace = series.pop("trace")
    live = trace["live_residency"]
    races = [{k: r[k] for k in ("route", "ai_fell", "ai_finished", "player_finished_s")}
             for r in trace["races"]]
    return dict(**series, races=races, incidents=trace["incidents"], stream_joins=live["stream_joins"],
                supported_wheels=live["supported_wheels"],
                recoveries=len(live["recoveries"]), threshold_profile=trace["profile"])


def inspect_progress(set_id: int) -> dict[str, Any]:
    """Join a mounted destination set to the configured read-only player database snapshot."""
    from fh2_progress import inspect
    body = configured("SHIFT_FORZA_PROFILE_BODY") if os.getenv("SHIFT_FORZA_PROFILE_BODY") else None
    return inspect(_mount(), configured("SHIFT_PLAYER_DATABASE"), set_id, body)


def main():
    # Only the adapter needs the MCP SDK. The index and claims CLI remain standard-library tools.
    from mcp.server.fastmcp import FastMCP
    server = FastMCP("FH2 local evidence")
    server.tool()(lookup)
    server.tool()(inspect_asset)
    server.tool()(inspect_activation)
    server.tool()(inspect_capture)
    server.tool()(inspect_series)
    server.tool()(inspect_progress)
    server.run(transport="stdio")


if __name__ == "__main__":
    main()
