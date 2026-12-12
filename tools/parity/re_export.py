"""Create append-only local decompilation snapshots with atomic publication."""

from __future__ import annotations

import shutil
import tempfile
import uuid
from contextlib import contextmanager
from pathlib import Path

from re_build import XENON, atomic_json, project, read_json, require, sha256


@contextmanager
def isolated_project(cfg: dict, program: str):
    """Process a disposable snapshot of the configured project, never acquire its write lock."""
    folder, name, _ = project(cfg, program)
    gpr = folder / f"{name}.gpr"
    data = folder / f"{name}.rep"

    def unlocked():
        require(gpr.is_file() and data.is_dir(), f"Missing Ghidra project: {gpr}")
        require(not any(folder.glob(f"{name}.lock*")), f"Ghidra project already in use: {gpr}")

    with tempfile.TemporaryDirectory(prefix="shift-ghidra-") as temp:
        unlocked()
        shutil.copy2(gpr, Path(temp) / gpr.name)
        shutil.copytree(data, Path(temp) / data.name)
        unlocked()
        key = "ghidra_project_dir" if program == "base" else "ghidra_tu_project_dir"
        yield {**cfg, key: temp}


def stage(code: Path, program: str, backend: str) -> Path:
    output = code / "exports" / program / backend / uuid.uuid4().hex
    output.mkdir(parents=True, exist_ok=False)
    return output


def validate_ghidra(directory: Path, summary: dict, build: dict) -> None:
    symbols = read_json(directory / "symbols.json")
    require(summary["program"] == symbols["program"] == build["ghidra_program"], "Wrong Ghidra program")
    require(summary["loader"] and summary["language_id"] == symbols["language_id"], "Mismatched Ghidra language")
    if build["program"] == "tu2":
        require(summary["language_id"] == XENON and summary["vmx128_supported"], "Expected Ghidra Xenon")
        require(summary["executable_sha256"].lower() == build["pe_sha256"], "Project SHA-256 differs from TU2 PE")
    functions = symbols["functions"]
    require(len(functions) == summary["total_funcs"] == symbols["count"] > 0, "Incomplete Ghidra symbols")
    graph = read_json(directory / "callgraph.json")
    require(len(graph) == len(functions) and set(graph) == {f["addr"] for f in functions}, "Incomplete call graph")
    require(len(read_json(directory / "strings_xrefs.json")) == summary["strings_xrefs_count"],
            "Incomplete string index")
    require(len(read_json(directory / "vtables.json")) == summary["vtables_count"], "Incomplete vtable index")
    if summary["mode"] == "index":
        return
    files = list((directory / "decomp").glob("*.c"))
    require(len(files) == summary["decomp_files"] > 0 and summary["decompiled_ok"] > 0
            and all(p.stat().st_size > 0 for p in files), "No valid decompiled output")


def validate_zword(directory: Path, summary: dict, binary_id: str) -> None:
    require(binary_id and summary["binary_id"] == binary_id, "Wrong Zword binary")
    mode = summary["mode"]
    if mode == "index":
        symbols = read_json(directory / "symbols_index.json")
        require(len(symbols["functions"]) == summary["selected_funcs"] == symbols["count"] > 0,
                "Empty Zword symbol index")
    elif mode == "all":
        require(summary["returncode"] == 0 and (directory / "sweep_export.tsv").stat().st_size > 0,
                "Missing Zword sweep output")
    else:
        require(summary["decompiled_fail"] == 0 and summary["selected_funcs"] > 0
                and summary["decompiled_complete"] + summary["decompiled_partial"] == summary["selected_funcs"]
                and (directory / "decomp" / f"zword_{mode}.c").stat().st_size > 0, "Empty Zword export")


def seal(directory: Path, build: dict, backend: str, mode: str, settings: dict) -> Path:
    """Call only after subprocess success. A filtered or capped query never becomes the default."""
    require(directory.parent.name == backend and directory.parent.parent.name == build["program"],
            "Unexpected export directory")
    summary = read_json(directory / "export_summary.json")
    require(summary["mode"] == mode, "Export mode differs from request")
    if backend == "ghidra":
        validate_ghidra(directory, summary, build)
        settings = dict(settings, loader=summary["loader"], language=summary["language_id"],
                        compiler_spec=summary.get("compiler_spec"), executable_sha256=summary.get("executable_sha256"))
    elif backend == "zword":
        validate_zword(directory, summary, settings["binary_id"])
    else:
        raise ValueError("Unknown export backend")
    files = {p.relative_to(directory).as_posix(): sha256(p) for p in directory.rglob("*") if p.is_file()}
    partial = mode == "filter" or bool(settings.get("max_funcs")) or bool(summary.get("limited_source"))
    manifest = directory / "manifest.json"
    require(not manifest.exists(), "Export already sealed")
    atomic_json(manifest, dict(schema=1, backend=backend, mode=mode, run=directory.name, build=build,
                               partial=partial, settings=settings, files=files))
    return manifest


def publish(manifest: Path) -> None:
    """Update one backend's pointer atomically after all requested exports have validated."""
    record = read_json(manifest)
    partial = record["partial"]
    if not partial:
        pointer = "index.json" if record["mode"] == "index" else "current.json"
        atomic_json(manifest.parent.parent / pointer, dict(run=manifest.parent.name, sha256=sha256(manifest)))
    print(f"[export-decomp] {'isolated result' if partial else 'published'}: {manifest}")
