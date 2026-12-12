"""Bind an FH2 inventory and coverage result to the files used to compute it."""
from __future__ import annotations

import hashlib
import json
import runpy
import os
import tempfile
import tomllib
from pathlib import Path


def atomic_json(path, obj):
    data = json.dumps(obj, indent=2, allow_nan=False) + "\n"
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False, mode="w", encoding="utf-8") as f:
        tmp = Path(f.name)
        f.write(data)
    try:
        os.replace(tmp, path)
    finally:
        tmp.unlink(missing_ok=True)


def digest(paths):
    result = hashlib.sha256()
    for name, path in sorted(paths.items()):
        result.update(name.encode("utf-8") + b"\0")
        with path.open("rb") as f:
            result.update(hashlib.file_digest(f, "sha256").digest())
    return result.hexdigest()


def manifest_errors(m):
    errors = []
    if m.get("game") != "fh2" or m.get("inventory_version") != 2:
        errors.append("missing FH2 inventory version 2")
    for name in ("ui4_scenes", "db_schema", "xml_schemas", "string_tables", "asset_origins"):
        if not isinstance(m.get(name), dict) or not m[name]:
            errors.append(f"empty {name}")
    if errors:
        return errors
    if any(not info.get("columns") for info in m["db_schema"].values()):
        errors.append("missing database columns")
    origins = m["asset_origins"]
    audio = m.get("audio_banks", {})
    if not audio.get("fev") or not audio.get("fsb"):
        errors.append("empty audio bank inventory")
    files = audio.get("files", {})
    aliases = audio.get("aliases", {})
    audio_keys = set(files.values())
    for name, keys in aliases.items():
        canonical = origins.get(files.get(name), {})
        for key in keys:
            origin = origins.get(key, {})
            if key in audio_keys or not canonical.get("sha256") or canonical["sha256"] != origin.get("sha256"):
                errors.append(f"invalid audio alias {key}")
            audio_keys.add(key)
    if (audio_keys != {k for k in origins if k.endswith((".fev", ".fsb"))}
            or set(files) != set(audio.get("fev", []) + audio.get("fsb", []))):
        errors.append("audio bank keys disagree with source inventory")
    summary = m.get("ui4_summary", {})
    scenes = m["ui4_scenes"]
    states = ("reachable_retail", "dead_on_disc", "unresolved")
    if summary.get("total") != len(scenes) or any(
            summary.get(status) != sum(scene.get("reachability") == status for scene in scenes.values())
            for status in states) or sum(summary[k] for k in states) != len(scenes):
        errors.append("invalid scene reachability totals")
    for name, scene in scenes.items():
        base = scene.get("bsg_key", "")
        if base not in origins or Path(base).stem != name or not base.endswith(".bsg"):
            errors.append(f"missing BSG for {name}")
            continue
        for part in ("bsg", "bgf", "fbf"):
            key = base[:-3] + part
            source = origins.get(key)
            if (scene.get("has_" + part) != bool(source) or (source and (
                    scene.get(part + "_source") != source.get("source") or scene.get(part + "_key") != key
                    or scene.get(part + "_bytes") != source.get("bytes")))):
                errors.append(f"scene component mismatch {key}")
    if {v.get("bsg_key") for v in scenes.values()} != {k for k in origins if k.endswith(".bsg")}:
        errors.append("missing or extra BSG inventory")
    if not m.get("string_locales"):
        errors.append("empty string locales")
    for name in ("gamemodes", "track_xml", "gametunablesettings", "ui_xml", "physics_xml", "effects_xml",
                 "carchallenges", "camera_xml", "renderscenarios_xml", "speech_xml", "audio_xml"):
        group = m["xml_schemas"].get(name, {})
        if not group.get("tags") or not group.get("files"):
            errors.append(f"missing {name} XML")
    inventory = []
    for name, group in m["xml_schemas"].items():
        keys = group.get("keys", [])
        problems = group.get("parse_errors")
        structural = group.get("structure_only")
        unresolved = group.get("scan_errors")
        if (not isinstance(problems, dict) or not set(problems).issubset(keys)
                or not isinstance(structural, dict) or not isinstance(unresolved, dict)
                or set(structural) & set(unresolved) or set(structural) | set(unresolved) != set(problems)
                or group.get("files") != len(keys) - len(problems)):
            errors.append(f"invalid {name} XML file accounting")
        inventory.extend(keys)
    if sorted(inventory) != sorted(k for k in origins if k.endswith(".xml")):
        errors.append("missing or duplicate XML inventory")
    if not m.get("source_digest") or not m.get("sources", {}).get("primary_db"):
        errors.append("missing inventory provenance")
    return errors


def source_digest(root: Path, sources: dict, xrefs: Path) -> str:
    files = {"xref": xrefs}
    for key in ("disc_media", "unpacked_disc", "tu_media", "update_dir"):
        directory = Path(sources[key])
        if not directory.is_dir():
            raise ValueError(f"Missing asset root: {directory}")
        for path in directory.rglob("*"):
            if path.suffix.lower() in (".str", ".xml", ".bgf", ".bsg", ".fbf", ".slt", ".fev", ".fsb") and path.is_file():
                label = key + "/" + path.relative_to(directory).as_posix()
                files[label] = path
    for name in ("tools/parity/setup-truth.py", "tools/parity/coverage_inputs.py", "tools/parity/fh2_xml.py",
                 "parity/games.toml", "parity/fh2/known_unused.toml"):
        files[name] = root / name
    return digest(files)


def proof(root: Path, game: str) -> dict:
    from re_build import export_dir

    cfg = tomllib.loads((root / "parity/games.toml").read_text(encoding="utf-8"))["games"][game]
    truth = root / ".local/truth" / game
    manifest = truth / "manifest.json"
    data = manifest.read_bytes()
    m = json.loads(data)
    errors = manifest_errors(m)
    if errors:
        raise ValueError(", ".join(errors))
    xrefs = export_dir(truth / "code", "tu2", prefer_index=True) / "strings_xrefs.json"
    if source_digest(root, m["sources"], xrefs) != m["source_digest"]:
        raise ValueError("Asset inventory changed. Regenerate the manifest before scoring.")
    files = {name: root / name for name in ("tools/parity/audit-coverage.py", f"parity/{game}/parser_bindings.toml")}
    for folder in cfg["engine_code_roots"]:
        for path in (root / folder).rglob("*"):
            if path.suffix.lower() in {".h", ".hpp", ".cpp", ".cc", ".c", ".glsl", ".frag", ".vert", ".comp"}:
                files[path.relative_to(root).as_posix()] = path
    return {"manifest_sha256": hashlib.sha256(data).hexdigest(), "engine_and_rules_sha256": digest(files)}


def validate_report(root: Path, game: str, report: dict) -> bool:
    try:
        if game != "fh2" or report.get("status") != "measured" or not report.get("coverage_inputs"):
            return False
        # Re-run the read-only audit. Input hashes alone cannot authenticate the cached score.
        measure = runpy.run_path(str(Path(__file__).with_name("audit-coverage.py")))["measure_game"]
        current = measure(game, root)
        return all(report.get(k) == current[k] for k in
                   ("game", "pillar", "method", "coverage_inputs", "subscores", "score_pct"))
    except (OSError, ValueError, KeyError, TypeError, AttributeError, RuntimeError):
        return False
