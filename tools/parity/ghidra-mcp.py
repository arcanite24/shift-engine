#!/usr/bin/env python3
"""Multi-game Ghidra MCP stdio launcher backed by parity/games.toml (base, TU2, TU4).

Usage:
  python tools/parity/ghidra-mcp.py --game fh1                 # auto: tu4 if built, else base
  python tools/parity/ghidra-mcp.py --game fh1 --program base
  python tools/parity/ghidra-mcp.py --game fh1 --program tu4
  python tools/parity/ghidra-mcp.py --game fh2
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
    return Path(os.path.expandvars(raw)).expanduser()


def find_one(base: Path, pattern: str) -> Path | None:
    found = sorted(base.glob(pattern))
    return found[-1] if found else None


def main() -> None:
    parser = argparse.ArgumentParser(description="Serve local Ghidra project over MCP stdio.")
    parser.add_argument("--game", default="fh1")
    parser.add_argument(
        "--program",
        choices=re_build.PROGRAMS,
        default="auto",
        help="Target build: base or configured update (auto selects FH2 TU2 and prefers installed FH1 TU4)",
    )
    parser.add_argument("--save", action="store_true")
    parser.add_argument("--transport", default="stdio")
    parser.add_argument(
        "--print-target",
        action="store_true",
        help="Print resolved project/program and exit without starting MCP server",
    )
    args = parser.parse_args()

    reg = tomllib.loads(GAMES_TOML.read_text(encoding="utf-8"))
    if args.game not in reg["games"]:
        sys.exit(f"Unknown game '{args.game}' in {GAMES_TOML}")
    cfg = reg["games"][args.game]

    selected, = re_build.targets(args.game, cfg, args.program, prefer_update=True)
    proj_dir, proj_name, prog_name = re_build.project(cfg, selected)
    if args.print_target:
        print(
            f"game={args.game} selected={selected} "
            f"project={proj_dir / (proj_name + '.gpr')} program={prog_name}"
        )
        return

    if not (proj_dir / f"{proj_name}.gpr").is_file():
        sys.exit(f"Ghidra project not found: {proj_dir / (proj_name + '.gpr')}")

    tools_dir = expand_path(cfg["ghidra_tools_dir"])
    ghidra_dir = find_one(tools_dir, "ghidra_*")
    jdk_dir = find_one(tools_dir, "jdk-*")
    venv_py = tools_dir / "ghidra-mcp-venv" / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    if not ghidra_dir or not jdk_dir or not venv_py.is_file():
        sys.exit(f"Ghidra MCP environment incomplete under {tools_dir}")

    env = os.environ.copy()
    env["GHIDRA_INSTALL_DIR"] = str(ghidra_dir)
    env["JAVA_HOME"] = str(jdk_dir)
    env["PATH"] = str(jdk_dir / "bin") + os.pathsep + env.get("PATH", "")

    cmd = [
        str(venv_py),
        "-m",
        "ghidra_mcp",
        "--project-path",
        str(proj_dir),
        "--project-name",
        proj_name,
        "--program-name",
        prog_name,
        "--transport",
        args.transport,
    ]
    if not args.save:
        cmd.append("--read-only")

    sys.exit(subprocess.call(cmd, env=env))


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(str(exc))
