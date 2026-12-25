#!/usr/bin/env python3
"""Multi-game Ghidra MCP 2.0 stdio launcher backed by parity/games.toml (base, TU2, TU4).

Usage:
  python tools/parity/ghidra-mcp.py --game fh1                 # auto: tu4 if built, else base
  python tools/parity/ghidra-mcp.py --game fh1 --program base
  python tools/parity/ghidra-mcp.py --game fh1 --program tu4
  python tools/parity/ghidra-mcp.py --game fh2
  python tools/parity/ghidra-mcp.py --game fm3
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
DEFAULT_READY_TIMEOUT = 300.0


def expand_path(raw: str) -> Path:
    return re_build.path_for(raw)


def find_one(base: Path, pattern: str) -> Path | None:
    if not base.exists():
        return None
    found = sorted(base.glob(pattern))
    return found[-1] if found else None


def load_game_config(game: str, games_toml: Path = GAMES_TOML) -> dict:
    reg = tomllib.loads(games_toml.read_text(encoding="utf-8"))
    games = reg.get("games", {})
    if game not in games:
        raise KeyError(f"Unknown game '{game}' in {games_toml}")
    return games[game]


def resolve_binary(
    cfg: dict,
    selected: str,
    prog_name: str,
    override: str | None = None,
) -> Path | None:
    """Resolve a local binary matching prog_name for ghidra_mcp 2.0 --headless --binary."""
    if override:
        return expand_path(override)

    candidates: list[Path] = []
    if selected == "base":
        for key in ("ghidra_binary", "zword_base_binary"):
            if cfg.get(key):
                candidates.append(expand_path(cfg[key]))
    else:
        for key in ("ghidra_tu_binary", "zword_tu_binary"):
            if cfg.get(key):
                candidates.append(expand_path(cfg[key]))

    oracle_repo = cfg.get("oracle_repo")
    if oracle_repo:
        repo = expand_path(oracle_repo)
        if selected == "base":
            candidates.extend([
                repo / ".local" / "game" / "codegen" / prog_name,
                repo / ".local" / "game" / "base" / prog_name,
                repo / ".local" / "game" / "disc" / prog_name,
            ])
        else:
            candidates.extend([
                repo / ".local" / "re" / "patched" / prog_name,
                repo / ".local" / "game" / f"{selected}-inspect" / prog_name,
                repo / ".local" / "game" / "codegen" / prog_name,
            ])

    # Prefer an existing file whose basename matches the Ghidra project program name.
    for cand in candidates:
        if cand.name.casefold() == prog_name.casefold() and cand.is_file():
            return cand

    # Fallback: first configured path whose basename matches prog_name (even if not yet on disk),
    # or first existing configured binary.
    for cand in candidates:
        if cand.name.casefold() == prog_name.casefold():
            return cand
    for cand in candidates:
        if cand.is_file():
            return cand
    return candidates[0] if candidates else None


def find_extension_jar(tools_dir: Path, override: str | None = None) -> Path | None:
    """Locate optional GhidraMCP.jar for ghidra_mcp 2.0 --extension-jar."""
    explicit = override or os.environ.get("GHIDRA_MCP_EXTENSION_JAR")
    if explicit:
        return expand_path(explicit)
    search_roots = [tools_dir.parent / "downloads", tools_dir]
    for root in search_roots:
        if not root.exists():
            continue
        matches = sorted(root.rglob("GhidraMCP.jar"))
        if matches:
            return matches[-1]
    return None


def build_launch_command(
    venv_py: Path,
    *,
    binary: Path,
    proj_dir: Path,
    proj_name: str,
    ghidra_dir: Path,
    transport: str = "stdio",
    save: bool = False,
    ready_timeout: float = DEFAULT_READY_TIMEOUT,
    extension_jar: Path | None = None,
    no_analyze: bool = True,
) -> list[str]:
    """Construct ghidra_mcp 2.0.x headless CLI arguments."""
    cmd = [
        str(venv_py),
        "-m",
        "ghidra_mcp",
        "--headless",
        "--binary",
        str(binary),
        "--project",
        str(proj_dir),
        "--project-name",
        proj_name,
    ]
    if no_analyze:
        cmd.append("--no-analyze")
    cmd.append("--save" if save else "--discard")
    cmd.extend([
        "--ghidra-install-dir",
        str(ghidra_dir),
        "--ready-timeout",
        str(ready_timeout),
        "--transport",
        transport,
    ])
    if extension_jar is not None:
        cmd.extend(["--extension-jar", str(extension_jar)])
    return cmd


def main(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(description="Serve local Ghidra project over MCP stdio (ghidra_mcp 2.0).")
    parser.add_argument("--game", default="fh1")
    parser.add_argument(
        "--program",
        choices=re_build.PROGRAMS,
        default="auto",
        help="Target build: base or configured update (auto selects FH2 TU2 and prefers installed FH1/FM4 TU4)",
    )
    parser.add_argument("--binary", default=None, help="Explicit binary path matching the Ghidra project program")
    parser.add_argument("--extension-jar", default=None, help="Optional explicit GhidraMCP.jar path")
    parser.add_argument("--ready-timeout", type=float, default=DEFAULT_READY_TIMEOUT)
    parser.add_argument("--save", action="store_true", help="Save changes on exit (default: --discard)")
    parser.add_argument("--transport", default="stdio", choices=("stdio", "streamable-http", "sse"))
    parser.add_argument(
        "--print-target",
        action="store_true",
        help="Print resolved project/program and exit without starting MCP server",
    )
    args = parser.parse_args(argv)

    cfg = load_game_config(args.game)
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

    binary = resolve_binary(cfg, selected, prog_name, override=args.binary)
    if binary is None or not binary.is_file():
        sys.exit(
            f"Ghidra MCP 2.0 --headless requires an existing --binary file matching '{prog_name}'; "
            f"resolved={binary}"
        )

    tools_dir = expand_path(cfg["ghidra_tools_dir"])
    ghidra_dir = find_one(tools_dir, "ghidra_*")
    jdk_dir = find_one(tools_dir, "jdk-*")
    venv_py = tools_dir / "ghidra-mcp-venv" / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    if not ghidra_dir or not jdk_dir or not venv_py.is_file():
        sys.exit(f"Ghidra MCP environment incomplete under {tools_dir}")

    extension_jar = find_extension_jar(tools_dir, override=args.extension_jar)

    env = os.environ.copy()
    env["GHIDRA_INSTALL_DIR"] = str(ghidra_dir)
    env["JAVA_HOME"] = str(jdk_dir)
    env["PATH"] = str(jdk_dir / "bin") + os.pathsep + env.get("PATH", "")

    cmd = build_launch_command(
        venv_py,
        binary=binary,
        proj_dir=proj_dir,
        proj_name=proj_name,
        ghidra_dir=ghidra_dir,
        transport=args.transport,
        save=args.save,
        ready_timeout=args.ready_timeout,
        extension_jar=extension_jar,
    )
    sys.exit(subprocess.call(cmd, env=env))


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(str(exc))
