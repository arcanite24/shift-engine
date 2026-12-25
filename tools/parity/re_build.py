"""Shared program identity and read-only discovery for reverse engineering tools."""

from __future__ import annotations

import hashlib
import json
import os
import re
import struct
import uuid
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ("auto", "base", "tu2", "tu4")
UPDATES = {"fh1": "tu4", "fh2": "tu2", "fm4": "tu4"}
XENON = "PowerPC:BE:64:Xenon"


def path_for(raw: str) -> Path:
    path = Path(os.path.expandvars(raw)).expanduser()
    return path if path.is_absolute() else ROOT / path


def read_json(path: Path):
    return json.loads(path.read_bytes())


def sha256(path: Path) -> str:
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def atomic_json(path: Path, data: dict) -> None:
    """Only a complete file is made visible. An interrupted write leaves the old pointer intact."""
    temp = path.with_name(f".{path.name}.{uuid.uuid4().hex}.tmp")
    try:
        with temp.open("x", encoding="utf-8", newline="\n") as f:
            json.dump(data, f, indent=2, allow_nan=False)
            f.write("\n")
            f.flush()
            os.fsync(f.fileno())
        temp.replace(path)
    finally:
        temp.unlink(missing_ok=True)


def project(cfg: dict, program: str) -> tuple[Path, str, str]:
    prefix = "ghidra_" if program == "base" else "ghidra_tu_"
    folder, name, image = (cfg[prefix + key] for key in ("project_dir", "project_name", "program"))
    require(folder and name and image, f"Missing Ghidra configuration for {program}")
    if program == "tu2":
        require(image == "default_tu2_ghidra.pe", "Expected FH2 TU2 Ghidra PE")
    return path_for(folder), name, image


def targets(game: str, cfg: dict, requested: str, *, prefer_update=False) -> tuple[str, ...]:
    """FH1 and FM4 have independently configured base/TU4 builds. FH2's historical base alias is TU2."""
    expected = UPDATES.get(game)
    allowed = ("tu2",) if game == "fh2" else ("base", "tu4") if game in ("fh1", "fm4") else ("base",)
    if requested == "both" and len(allowed) == 2:
        return allowed
    if requested == "auto":
        if prefer_update and expected and game in ("fh1", "fm4") and cfg.get("ghidra_tu_project_dir"):
            folder, name, _ = project(cfg, expected)
            if (folder / f"{name}.gpr").is_file():
                return (expected,)
        return (allowed[0],)
    require(requested in allowed,
            f"Unsupported build {game}/{requested}. Configured builds: {', '.join(allowed)}")
    return (requested,)


def pe_path(cfg: dict, program: str) -> Path:
    name = "zword_base_binary" if program == "base" else "zword_tu_binary"
    raw = cfg.get(name) or (cfg.get("ghidra_tu_binary") if program != "base" else None)
    require(raw, f"No PE configured for {program}")
    path = path_for(raw)
    require(path.is_file(), f"Missing PE: {path}")
    if program == "tu2":
        require(path.resolve() == path_for(cfg["ghidra_tu_binary"]).resolve()
                and path.name == project(cfg, program)[2], "Ghidra and Zword TU2 binaries disagree")
    return path


def generated_dirs(cfg: dict, program: str):
    if not cfg.get("oracle_repo"):
        return
    folders = {"tu4": ("generated-v4", "generated-v4-probe", "generated-tu4", "generated"),
               "tu2": ("generated",), "base": ("generated", "generated-nl")}
    for sub in folders[program]:
        yield path_for(cfg["oracle_repo"]) / ".local" / sub / "default"


def init_cpp(cfg: dict, program: str) -> Path | None:
    names = ("lavender_shift_init.cpp",) if program == "tu2" else ("pinyon_shift_init.cpp", "crimson_shift_init.cpp")
    for d in generated_dirs(cfg, program):
        for name in names:
            if (d / name).is_file():
                return d / name
    return None


def classes_json(cfg: dict, program: str, override="") -> Path | None:
    if override:
        candidate = path_for(override)
        require(candidate.is_file(), f"Missing classes file: {candidate}")
        return candidate
    raw = cfg.get("ghidra_classes_json" if program == "base" else "ghidra_tu_classes_json")
    if raw and path_for(raw).is_file():
        return path_for(raw)
    return next((d / "classes.json" for d in generated_dirs(cfg, program) if (d / "classes.json").is_file()), None)


def _input_hash(path: Path, catalog: dict) -> str:
    rows = [f for f in catalog["files"] if f["path"].casefold() == path.name.casefold()]
    actual = sha256(path)
    require(len(rows) == 1 and rows[0]["sha256"].lower() == actual
            and rows[0]["size"] == path.stat().st_size, f"Catalog mismatch: {path}")
    return actual


def identity(game: str, cfg: dict, program: str, code: Path) -> dict:
    """Record observed inputs, without claiming a running executable was built from them."""
    targets(game, cfg, program)
    folder, name, image = project(cfg, program)
    result = dict(game=game, title_id=cfg["title_id"], program=program, ghidra_program=image,
                  project=str(folder / (name + ".gpr")), tu=program if program != "base" else None)
    if game != "fh2":
        raw = cfg.get("zword_base_binary" if program == "base" else "ghidra_tu_binary")
        if raw and path_for(raw).is_file():
            result["pe_sha256"] = sha256(path_for(raw))
        return result

    assets = code.parent / "assets"
    disc, update = (read_json(assets / f"{layer}-catalog.json") for layer in ("disc", "update"))
    require(update["title_id"] == cfg["title_id"] == "4D530AA4" and update["media_id"] == "54FD9324",
            "Unexpected title or media for this TU2 analysis")
    repo = path_for(cfg["oracle_repo"])
    generated = repo / ".local/generated/default"
    inputs = repo / ".local/game/codegen"
    pe = pe_path(cfg, program)
    raw = code / "default_tu2.bin"
    normalized, mapped = pe.read_bytes(), raw.read_bytes()
    require(len(mapped) > 4096 and mapped[:2] == normalized[:2] == b"MZ"
            and normalized[4096:] == mapped[4096:], "Mismatch between mapped TU2 and Ghidra image bodies")
    stamp = read_json(generated / "codegen.stamp")["fingerprint"]
    require(stamp and stamp == (generated / "codegen.build.stamp").read_text().splitlines()[0],
            "Recomp generation and build fingerprints disagree")
    exe = path_for(cfg["oracle_build_dir"]) / "lavender_shift.exe"
    result.update(
        media_id=update["media_id"], update_package_sha256=update["package_sha256"].lower(),
        xex_sha256=_input_hash(inputs / "default.xex", disc),
        xexp_sha256=_input_hash(inputs / "default.xexp", update),
        mapped_sha256=sha256(raw), pe_sha256=sha256(pe), codegen_fingerprint=stamp,
        partitions_sha256=sha256(generated / "codegen.partition.json"),
        analysis_settings_sha256={p.name: sha256(p) for p in sorted((repo / "config/analysis").glob("*.toml"))},
        oracle_exe_sha256=sha256(exe), oracle_exe=str(exe),
    )
    require("default.toml" in result["analysis_settings_sha256"], "Missing Lavender analysis configuration")
    return result


def export_dir(code_root: Path, program: str, backend="ghidra", *, prefer_index=False, verify_all=False) -> Path:
    """Follow a validated publication, or read an existing historical export without modifying it."""
    require(program in PROGRAMS[1:] and backend in ("ghidra", "zword"), "Invalid export target")
    if code_root.parent.name == "fh2":
        require(program == "tu2", "FH2 historical base is a TU2 export, request tu2 instead")
    root = code_root / "exports" / program / backend
    pointers = [root / "current.json"]
    if prefer_index:
        pointers.append(root / "index.json")
    active = [p for p in pointers if p.is_file()]
    if active:
        pointer = max(active, key=lambda p: p.stat().st_mtime_ns)
        ref = read_json(pointer)
        require(re.fullmatch("[0-9a-f]{32}", ref["run"]), "Invalid snapshot run ID")
        directory = root / ref["run"]
        manifest = directory / "manifest.json"
        require(sha256(manifest) == ref["sha256"], f"Stale export manifest: {manifest}")
        record = read_json(manifest)
        build = record["build"]
        require(build["program"] == program and build["game"] == code_root.parent.name
                and record["backend"] == backend and record["run"] == ref["run"], "Wrong export target")
        modes = ("index",) if pointer.name == "index.json" else ("named", "all")
        require(record["mode"] in modes and not record["partial"], "Invalid active export mode")
        if program == "tu2":
            require(build["pe_sha256"] == sha256(code_root / "default_tu2_ghidra.pe"), "Stale export PE")
        for rel, expected in record["files"].items():
            if verify_all or rel.endswith(".json"):
                path = directory / rel
                require(path.resolve().is_relative_to(directory.resolve()) and sha256(path) == expected,
                        f"Stale export artifact: {rel}")
        return directory

    old = code_root / (program + ("-zword" if backend == "zword" else ""))
    if program == "tu2" and backend == "ghidra":
        if not old.exists():
            old = code_root / "base"
        if old.is_dir():
            for filename in ("export_summary.json", "symbols.json"):
                require(read_json(old / filename)["program"] == "default_tu2_ghidra.pe",
                        f"Refusing mislabeled legacy FH2 export: {old}")
    return old


def checked_zword(code: Path, cfg: dict, program: str) -> dict:
    """Resolve a legacy TU2 alias only when the PPC64 ELF still contains the selected PE sections."""
    records = read_json(code / "zword/manifest.json")["programs"]
    selected = "base" if program == "tu2" and program not in records else program
    require(selected in records, f"Import {program} using zword-workspace.py before querying the store")
    rec = records[selected]
    pe = pe_path(cfg, program)
    elf = Path(rec["elf_path"])
    require(Path(rec["store_dir"]).resolve() == path_for(cfg["zword_store_dir"]).resolve(),
            "Zword manifest store and configured store disagree")
    require(rec["game"] == code.parent.name and rec["program"] == selected
            and Path(rec["source_pe"]).resolve() == pe.resolve(), "Zword program or input mismatch")
    require(rec.get("binary_id") and sha256(elf) == rec["binary_id"], "Zword ELF and binary ID disagree")
    if "pe_sha256" in rec:
        require(sha256(pe) == rec["pe_sha256"], "Zword PE has changed since import")
    elif program == "tu2":
        from xex_pe_to_elf import parse_pe
        image = parse_pe(pe)
        raw = elf.read_bytes()
        require(raw[:6] == b"\x7fELF\x02\x02", "Expected a big endian ELF64 image")
        start = struct.unpack_from(">Q", raw, 32)[0]
        stride, count = struct.unpack_from(">HH", raw, 54)
        segments = {}
        for i in range(count):
            kind, _, at, va, _, size = struct.unpack_from(">IIQQQQ", raw, start + stride * i)
            if kind == 1:
                segments[va] = raw[at:at + size]
        require(segments and segments == {s.vaddr: s.data for s in image.sections if s.vsize or s.raw_size},
                "Legacy Zword ELF sections differ from the TU2 PE")
    return rec
