#!/usr/bin/env python3
"""Multi-game Zword MCP launcher backed by parity/games.toml (alongside ghidra-mcp.py).

Usage:
  python tools/parity/zword-mcp.py --game fh1                 # stdio MCP
  python tools/parity/zword-mcp.py --game fh2                 # stdio MCP
  python tools/parity/zword-mcp.py --game fh1 --transport http --listen 127.0.0.1:8765
  python tools/parity/zword-mcp.py --game fh1 --print-target
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tomllib
from pathlib import Path

import re_build

ROOT = Path(__file__).resolve().parents[2]
GAMES_TOML = ROOT / "parity" / "games.toml"


def expand_path(raw: str) -> Path:
    p = Path(os.path.expandvars(raw)).expanduser()
    return p if p.is_absolute() else (ROOT / p)


def main() -> None:
    parser = argparse.ArgumentParser(description="Serve local Zword store over MCP (stdio or loopback HTTP).")
    parser.add_argument("--game", default="fh1")
    parser.add_argument("--program", choices=re_build.PROGRAMS, default="auto")
    parser.add_argument("--transport", choices=["stdio", "http"], default="stdio")
    parser.add_argument("--listen", default="127.0.0.1:8765", help="Loopback bind address when --transport http")
    parser.add_argument("--tools", default="core", help="Zword MCP tool catalog (default: core; or all)")
    parser.add_argument("--jobs", type=int, default=0, help="Worker pool size (0 = zword default)")
    parser.add_argument(
        "--print-target",
        action="store_true",
        help="Print resolved store, import root, and imported binary_ids then exit",
    )
    args = parser.parse_args()

    reg = tomllib.loads(GAMES_TOML.read_text(encoding="utf-8"))
    if args.game not in reg["games"]:
        sys.exit(f"Unknown game '{args.game}' in {GAMES_TOML}")
    cfg = reg["games"][args.game]

    tools_dir = expand_path(cfg["zword_tools_dir"])
    mcp_exe = tools_dir / ("zword-mcp.exe" if os.name == "nt" else "zword-mcp")
    store_dir = expand_path(cfg["zword_store_dir"])
    code = ROOT / ".local/truth" / args.game / "code"
    import_root = code / "zword"
    selected, = re_build.targets(args.game, cfg, args.program)
    record = re_build.checked_zword(code, cfg, selected)
    if args.print_target:
        print(f"game={args.game} selected={selected} exe={mcp_exe} store={store_dir} "
              f"import_root={import_root} binary_id={record['binary_id']} source={record['source_pe']} "
              f"store_label={record['program']}")
        return

    if not mcp_exe.is_file():
        sys.exit(
            f"zword-mcp binary not found: {mcp_exe}\n"
            f"Build zword and copy zword.exe + zword-mcp.exe into {mcp_exe.parent}."
        )

    import_root.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(mcp_exe),
        "--store",
        str(store_dir),
        "--import-root",
        str(import_root),
        "--tools",
        args.tools,
    ]
    if args.transport == "http":
        cmd.extend(["--listen", args.listen])
    if args.jobs > 0:
        cmd.extend(["--jobs", str(args.jobs)])

    sys.exit(subprocess.call(cmd))


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(str(exc))
