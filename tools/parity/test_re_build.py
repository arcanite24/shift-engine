"""Offline regression checks. No Ghidra installation, game or existing vault required."""
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import re_build
import re_export


class ExportTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.code = Path(directory.name) / "fh2" / "code"
        self.code.mkdir(parents=True)
        self.pe = self.code / "default_tu2_ghidra.pe"
        self.pe.write_bytes(b"fixture")
        self.build = dict(game="fh2", program="tu2", ghidra_program=self.pe.name,
                          pe_sha256=re_build.sha256(self.pe))

    def fixture(self, mode="named"):
        out = re_export.stage(self.code, "tu2", "ghidra")
        common = dict(program=self.pe.name, language_id=re_build.XENON)
        summary = dict(**common, mode=mode, loader="Portable Executable", vmx128_supported=True,
                       executable_sha256=self.build["pe_sha256"], total_funcs=1,
                       strings_xrefs_count=0, vtables_count=0, decomp_files=1, decompiled_ok=1)
        symbols = dict(**common, count=1, functions=[dict(addr="1")])
        graph = {"1": dict(callers=[], callees=[], computed_calls=[])}
        for key, value in (("export_summary", summary), ("symbols", symbols), ("callgraph", graph),
                           ("strings_xrefs", []), ("vtables", [])):
            (out / f"{key}.json").write_text(json.dumps(value), encoding="utf-8")
        if mode != "index":
            (out / "decomp").mkdir()
            (out / "decomp/fixture.c").write_text("fixture", encoding="utf-8")
        return out

    def publish(self, mode="named", **settings):
        out = self.fixture(mode)
        re_export.publish(re_export.seal(out, self.build, "ghidra", mode, settings))
        return out

    def test_resolver(self):
        self.assertEqual(re_build.targets("fh2", {}, "auto"), ("tu2",))
        self.assertEqual(re_build.targets("fh1", {}, "both"), ("base", "tu4"))
        self.assertEqual(re_build.targets("fm3", {}, "auto"), ("base",))
        self.assertEqual(re_build.targets("fm4", {}, "auto"), ("base",))
        self.assertEqual(re_build.targets("fm4", {}, "tu4"), ("tu4",))
        self.assertEqual(re_build.targets("fm4", {}, "both"), ("base", "tu4"))
        for game, target in (("fh2", "base"), ("fh2", "tu4"), ("fh2", "both"),
                             ("fh1", "tu2"), ("fm3", "tu4"), ("fm4", "tu2")):
            with self.assertRaises(ValueError):
                re_build.targets(game, {}, target)
        cfg = dict(ghidra_tu_project_dir="folder", ghidra_tu_project_name="project",
                   ghidra_tu_program=self.pe.name, ghidra_tu_binary=str(self.pe))
        self.assertEqual(re_build.pe_path(cfg, "tu2"), self.pe)
        cfg["ghidra_tu_program"] = "base.bin"
        with self.assertRaisesRegex(ValueError, "TU2"):
            re_build.pe_path(cfg, "tu2")

    def test_fm4_tu4_prefer_update_and_crimson_generated_layout(self):
        repo = self.code.parent / "crimson-shift"
        gen_dir = repo / ".local" / "generated" / "default"
        gen_dir.mkdir(parents=True)
        init_file = gen_dir / "crimson_shift_init.cpp"
        init_file.write_text("// crimson init\n", encoding="utf-8")
        tu4_bin = repo / ".local" / "re" / "patched" / "default_tu4.bin"
        tu4_bin.parent.mkdir(parents=True)
        tu4_bin.write_bytes(b"tu4")
        proj_dir = self.code.parent / "ghidra-fm4"
        proj_dir.mkdir()
        cfg = dict(
            oracle_repo=str(repo),
            ghidra_project_dir=str(proj_dir),
            ghidra_project_name="fm4",
            ghidra_program="default.xex",
            ghidra_tu_project_dir=str(proj_dir),
            ghidra_tu_project_name="fm4",
            ghidra_tu_program="default_tu4.bin",
            ghidra_tu_binary=str(tu4_bin),
            zword_tu_binary=str(tu4_bin),
        )
        # Before fm4.gpr exists, prefer_update falls back to base.
        self.assertEqual(re_build.targets("fm4", cfg, "auto", prefer_update=True), ("base",))
        # Once fm4.gpr exists, prefer_update selects tu4 for fm4 alongside fh1.
        (proj_dir / "fm4.gpr").touch()
        self.assertEqual(re_build.targets("fm4", cfg, "auto", prefer_update=True), ("tu4",))
        self.assertEqual(re_build.pe_path(cfg, "tu4"), tu4_bin)
        self.assertIn(gen_dir, list(re_build.generated_dirs(cfg, "tu4")))
        self.assertEqual(re_build.init_cpp(cfg, "tu4"), init_file)

    def test_failed_filtered_capped_and_index_exports_do_not_change_active_snapshot(self):
        old = self.publish()
        pointer = old.parent / "current.json"
        original = {p: p.read_bytes() for p in [pointer, *old.rglob("*")] if p.is_file()}
        self.publish(mode="filter")
        self.publish(mode="named", max_funcs=3)
        index = self.publish(mode="index")
        broken = self.fixture()
        (broken / "callgraph.json").write_text("{}", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "graph"):
            re_export.seal(broken, self.build, "ghidra", "named", {})
        with patch.object(Path, "replace", side_effect=OSError("interrupted")):
            with self.assertRaisesRegex(OSError, "interrupted"):
                re_build.atomic_json(pointer, {"run": "not published"})
        self.assertEqual(re_build.export_dir(self.code, "tu2"), old)
        self.assertEqual(re_build.export_dir(self.code, "tu2", prefer_index=True), index)
        self.assertEqual({p: p.read_bytes() for p in original}, original)

    def test_corruption_and_wrong_image(self):
        old = self.publish()
        broken = self.fixture()
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            re_export.seal(broken, dict(self.build, pe_sha256="other"), "ghidra", "named", {})
        (old / "decomp/fixture.c").write_bytes(b"modified")
        with self.assertRaisesRegex(ValueError, "Stale export artifact"):
            re_build.export_dir(self.code, "tu2", verify_all=True)
        self.pe.write_bytes(b"different")
        with self.assertRaisesRegex(ValueError, "Stale export PE"):
            re_build.export_dir(self.code, "tu2")

    def test_legacy_alias_must_identify_tu2(self):
        legacy = self.code / "base"
        legacy.mkdir()
        for file in ("symbols.json", "export_summary.json"):
            re_build.atomic_json(legacy / file, dict(program=self.pe.name))
        self.assertEqual(re_build.export_dir(self.code, "tu2"), legacy)
        re_build.atomic_json(legacy / "symbols.json", dict(program="other"))
        with self.assertRaisesRegex(ValueError, "mislabeled"):
            re_build.export_dir(self.code, "tu2")

    def test_disposable_project_and_existing_lock(self):
        cfg = dict(ghidra_tu_project_dir=str(self.code), ghidra_tu_project_name="demo",
                   ghidra_tu_program=self.pe.name)
        (self.code / "demo.gpr").touch()
        (self.code / "demo.rep").mkdir()
        with re_export.isolated_project(cfg, "tu2") as isolated:
            temp = re_build.project(isolated, "tu2")[0]
            (temp / "demo.rep/data").touch()
            self.assertFalse((self.code / "demo.rep/data").exists())
        self.assertFalse(temp.exists())
        (self.code / "demo.lock").touch()
        with self.assertRaisesRegex(ValueError, "in use"):
            with re_export.isolated_project(cfg, "tu2"):
                self.fail("opened a locked project")

    def test_incomplete_zword_never_published(self):
        out = re_export.stage(self.code, "tu2", "zword")
        re_build.atomic_json(out / "export_summary.json", dict(
            mode="named", binary_id="test", selected_funcs=2, decompiled_fail=1, decompiled_complete=1))
        with self.assertRaises(ValueError):
            re_export.seal(out, self.build, "zword", "named", dict(binary_id="test"))
        self.assertFalse((out.parent / "current.json").exists())


if __name__ == "__main__":
    unittest.main()
