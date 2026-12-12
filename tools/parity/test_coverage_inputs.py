"""Exercise the inventory and its provenance without using a private game installation."""
from contextlib import closing
from pathlib import Path
import runpy
import sqlite3
import tempfile
import unittest
from unittest.mock import patch

from coverage_inputs import atomic_json, manifest_errors, proof, source_digest, validate_report


setup = runpy.run_path(str(Path(__file__).with_name("setup-truth.py")))
audit = runpy.run_path(str(Path(__file__).with_name("audit-coverage.py")))


class Coverage(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.truth = self.root / ".local/truth/fh2"
        self.truth.mkdir(parents=True)
        self.sources = {"primary_db": "update"}
        for name in ("disc_media", "tu_media", "update_dir", "unpacked_disc"):
            (self.root / name).mkdir()
            self.sources[name] = str(self.root / name)
        for name in ("gamemodes", "tracks/anthem", "gametunablesettings", "ui", "audio", "speech",
                     "physics", "carchallenges", "effects", "camera", "renderscenarios"):
            self.put("disc_media/" + name + "/item.xml", b"<Example/>")
        for name in ("ui/screen.bsg", "audio/project.fev", "audio/test.fsb"):
            self.put("disc_media/" + name)
        paths, origins = setup["fh2_overlay"](self.sources)
        scenes = setup["fh2_scene_files"](paths, origins)
        scenes["screen"]["reachability"] = "unresolved"
        schemas = setup["fh2_xml_groups"](paths)
        self.manifest = dict(game="fh2", inventory_version=2, string_locales=["en"],
                             db_schema={"group": {"columns": ["id"]}}, ui4_scenes=scenes,
                             ui4_summary=dict(total=1, reachable_retail=0, dead_on_disc=0, unresolved=1),
                             xml_schemas=schemas, asset_origins=origins,
                             audio_banks=setup["fh2_audio_inventory"](paths, origins, schemas), string_tables={"a": {}},
                             source_digest="digest", sources=self.sources)

    def put(self, name, contents=b"sample"):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(contents)
        return path

    def test_ui_independent_component_overrides(self):
        self.put("unpacked_disc/ui4/scenes/UI4/map.bsg")
        self.put("unpacked_disc/ui4/scenes/UI4/map.bgf", b"old")
        self.put("tu_media/ui/scenes/ui4/MAP.BGF", b"new")
        self.put("tu_media/ui/scenes/ui4/map.fbf")
        paths, origins = setup["fh2_overlay"](self.sources)
        scene = setup["fh2_scene_files"](paths, origins)["map"]
        self.assertEqual(scene["bsg_source"], "unpacked_disc")
        self.assertEqual(scene["bgf_source"], "tu_media")
        self.assertEqual(scene["fbf_source"], "tu_media")
        info = origins[scene["bgf_key"]]
        self.assertNotEqual(info["sha256"], info["shadows"]["sha256"])
        self.put("disc_media/ui/other/map.bsg")
        with self.assertRaisesRegex(ValueError, "ambiguous UI4"):
            setup["fh2_scene_files"](*setup["fh2_overlay"](self.sources))

    def test_xml_overlay_and_malformed_record(self):
        self.put("unpacked_disc/ui4/credits.xml", b"<Shadowed/>")
        self.put("unpacked_disc/ui4/other/Credits.xml", b"<Retained/>")
        self.put("tu_media/ui/credits.xml", b"<Broken>")
        paths, _ = setup["fh2_overlay"](self.sources)
        group = setup["fh2_xml_groups"](paths)["ui_xml"]
        self.assertEqual(group["tags"], ["Example", "Retained"])
        self.assertEqual(group["files"], 2)
        self.assertEqual(list(group["parse_errors"]), ["media/ui/credits.xml"])
        self.assertEqual(list(group["scan_errors"]), ["media/ui/credits.xml"])
        self.assertFalse(group["structure_only"])
        self.assertNotIn("parse_errors", setup["collect_xml_tags"]([paths["media/ui/credits.xml"]], "fh1"))

    def test_audio_aliases_only_when_bytes_match(self):
        self.put("update_dir/Audio/VO/TEST.fsb")
        self.put("update_dir/test.fsb")
        self.put("update_dir/project.fev", b"different")
        paths, origins = setup["fh2_overlay"](self.sources)
        banks = setup["fh2_audio_inventory"](paths, origins, setup["fh2_xml_groups"](paths))
        self.assertEqual(len(banks["fsb"]), 1)
        self.assertEqual(len(banks["fev"]), 2)
        self.assertEqual(sum(map(len, banks["aliases"].values())), 2)
        self.assertEqual(set(banks["fev"]), {"media/audio/project.fev", "project.fev"})
        self.manifest.update(asset_origins=origins, audio_banks=banks)
        self.assertFalse(manifest_errors(self.manifest))
        origins["test.fsb"]["sha256"] = "mismatch"
        self.assertTrue(manifest_errors(self.manifest))

    def test_winner_can_remove_rows_and_tables(self):
        db = self.root / "test.slt"
        with closing(sqlite3.connect(db)) as con:
            con.execute("CREATE TABLE t (id INTEGER)")
            con.execute("INSERT INTO t VALUES(3)")
            con.commit()
        result = {"t": {"rows": 2}, "gone": {}}
        setup["merge_sqlite_into"](result, db, "update", replace=True)
        self.assertEqual(list(result), ["t"])
        self.assertEqual(result["t"]["rows"], 1)
        self.assertEqual(result["t"]["column_sources"], {"id": "update"})

    def test_missing_categories_and_tables(self):
        self.assertTrue(manifest_errors({"game": "fh2"}))
        self.assertFalse(manifest_errors(self.manifest))
        self.assertTrue(manifest_errors({**self.manifest, "inventory_version": 1}))
        for key in ("audio_banks", "string_tables", "xml_schemas", "ui4_scenes", "db_schema"):
            self.assertTrue(manifest_errors({**self.manifest, key: {}}))
        with self.assertRaisesRegex(ValueError, "key tables"):
            audit["audit_from_inputs"]("fh2", self.manifest, {}, {}, [], self.root)

    def test_changed_input_invalidates_inventory(self):
        for name in ("tools/parity/setup-truth.py", "tools/parity/coverage_inputs.py", "tools/parity/fh2_xml.py",
                     "tools/parity/audit-coverage.py", "parity/fh2/known_unused.toml",
                     "parity/fh2/parser_bindings.toml", "parity/games.toml"):
            p = self.root / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(b"")
        p.write_text('[games.fh2]\nengine_code_roots = ["src"]', encoding="utf-8")
        xref = self.truth / "strings_xrefs.json"
        atomic_json(xref, {})
        self.manifest["source_digest"] = source_digest(self.root, self.sources, xref)
        atomic_json(self.truth / "manifest.json", self.manifest)
        with patch("re_build.export_dir", return_value=self.truth):
            original = proof(self.root, "fh2")
            (self.root / "src").mkdir()
            (self.root / "src/parser.cpp").write_bytes(b"changed")
            self.assertNotEqual(proof(self.root, "fh2"), original)
            for suffix in ("xml", "fbf", "fsb", "bgf"):
                modified = self.put("tu_media/data." + suffix, b"changed")
                with self.subTest(suffix=suffix), self.assertRaisesRegex(ValueError, "inventory changed"):
                    proof(self.root, "fh2")
                modified.unlink()
            (self.root / "tools/parity/fh2_xml.py").write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "inventory changed"):
                proof(self.root, "fh2")

    def test_cached_score_is_recomputed(self):
        report = dict(game="fh2", status="measured", coverage_inputs={"id": "a"}, method="test",
                      pillar="p1_coverage", score_pct=30, subscores={"test": 30})
        with patch("coverage_inputs.runpy.run_path", return_value={"measure_game": lambda *_: report}):
            self.assertTrue(validate_report(self.root, "fh2", report))
            for bad in (100, float("nan"), None):
                self.assertFalse(validate_report(self.root, "fh2", dict(report, score_pct=bad)))
