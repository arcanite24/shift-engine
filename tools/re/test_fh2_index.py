"""Private-corpus-free fixtures for graph, symbol, inventory and sampled line attribution."""

import hashlib
import json
import sqlite3
import tempfile
import unittest
from contextlib import closing
from pathlib import Path
from unittest.mock import patch

import fh2_index as index
import fh2_index_codegen as codegen


class IndexTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.index = self.root / "fixture.db"
        self.partition = self.root / "lavender_shift_recomp.0.cpp"
        self.partition.write_bytes(
            b"DEFINE_REX_FUNC(sub_00000010) {\n\t// first\n\t__imp__sub_00000020(ctx, base);\n"
            b"loc_00000034:\n\t// second\n\tREX_CALL_INDIRECT_FUNC(p);\n}\n\n"
            b"DEFINE_REX_FUNC(sub_00000020) {\n\t// test\n\tREX_TAIL_CALL(unmapped);\n}\n")
        (self.root / "lavender_shift_init.cpp").write_bytes(
            b"{ 0x00000010, sub_00000010 }\n{ 0x00000020, sub_00000020 }\n")
        self.stamp = self.root / "codegen.stamp"
        self.stamp.write_text(json.dumps(dict(outputs=[self.partition.name])))
        self.meta = dict(schema=1, inputs={str(self.stamp): hashlib.sha256(self.stamp.read_bytes()).hexdigest()},
                         build=dict(codegen_fingerprint="current", oracle_exe_sha256="fixture"),
                         generated=str(self.root), snapshot="legacy-unsealed", decomp_status="legacy-unsealed",
                         decomp_dir=str(self.root), inventory={})
        with closing(sqlite3.connect(self.index)) as db:
            db.executescript(f"PRAGMA application_id={index.APP_ID};" + index.SCHEMA)
            db.execute("INSERT INTO metadata VALUES(?)", (json.dumps(self.meta),))
            graph = json.dumps(dict(callers=[], callees=[]))
            db.executemany("INSERT INTO functions VALUES(?,?,?,?,?,?,?)", [
                ("00000010", "start", "demo", 8, 1, None, ""),
                ("00000020", "end", "demo", 4, 1, graph, ""),
            ])
            db.execute("INSERT INTO bodies VALUES('00000010','00000030','00000037')")
            db.execute("INSERT INTO slots VALUES('00000010','0000ABCD',0,'Fixture','rtti')")
            db.execute("INSERT INTO strings VALUES('00000010','00000099','Fixture field','ascii')")
            db.execute("INSERT INTO labels VALUES('00000020','Example','candidate','mapped')")
            db.execute("INSERT INTO assets VALUES('disc','m.zip','example.xml',1,NULL,'test')")
            db.execute("INSERT INTO assets VALUES('update','media.zip','demo/example.xml',2,NULL,'test')")
            codegen.index_generated(db, self.root, {"00000010": 0, "00000020": 0})
            db.commit()

    def matches(self, term):
        return index.query(self.index, term)["matches"]

    def test_graph_gaps_reverse_and_source_spans(self):
        start = self.matches("Fixture field")["functions"][0]
        self.assertIsNone(start["graph"])
        self.assertEqual(start["generated"][0]["end"], 7)
        self.assertEqual(self.matches("0x00000034")["functions"][0]["addr"], "00000010")
        self.assertFalse(self.matches("0x00000038")["site_owners"])
        self.assertEqual(start["emitted_calls"][0]["dst"], "00000020")
        self.assertEqual(start["emitted_calls"][1]["kind"], "indirect")
        self.assertEqual(self.matches("0x0000ABCD")["functions"][0]["addr"], "00000010")
        end = self.matches("Example")["functions"][0]
        self.assertEqual(end["graph"]["callers"], [])
        self.assertIsNone(end["graph"]["computed_calls"])
        self.assertEqual(end["emitted_callers"][0]["src"], "00000010")
        self.assertEqual(end["emitted_calls"][0]["unresolved"], "unmapped")
        self.assertEqual(end["labels"][0]["origin"], "candidate")

    def test_asset_candidates_and_sql_literals(self):
        self.assertEqual(len(self.matches("example.xml")["assets"]), 2)
        self.assertEqual(self.matches("media.zip!demo/example.xml")["assets"][0]["layer"], "update")
        self.assertFalse(any(self.matches("' OR 1=1 --").values()))
        with self.assertRaises(ValueError):
            index.query(self.index, "field", limit=0)

    def test_refuse_unrelated_database_and_failed_replacement(self):
        before = self.index.read_bytes()
        with patch.object(index, "populate", side_effect=ValueError("failed build")):
            with self.assertRaisesRegex(ValueError, "failed build"):
                index.build_index(self.index)
        self.assertEqual(self.index.read_bytes(), before)
        with closing(sqlite3.connect(self.index)) as db:
            db.execute("CREATE TABLE extra(note TEXT)")
        with self.assertRaisesRegex(ValueError, "Unexpected"):
            index.build_index(self.index)

    def test_stale_stamp_and_generated_source(self):
        self.partition.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "Stale generated"):
            self.matches("start")
        self.stamp.write_text("wrong")
        with self.assertRaisesRegex(ValueError, "Stale index"):
            self.matches("example.xml")

    def test_attribution_and_unknown_probe(self):
        samples = self.root / "samples.csv"
        original = "source_file,source_line\n" + "".join(f"{self.partition.name},{i}\n" for i in [3, 6, 8])
        samples.write_text(original)
        manifest = self.root / "capture.json"
        manifest.write_text('{"codegen_fingerprint":"old"}')
        (self.root / "probe.json").write_text('{"calls":[["00000010",4],["00000099",1]]}')
        with closing(index.open_db(self.index)) as db:
            with self.assertRaisesRegex(ValueError, "fingerprint"):
                codegen.capture(db, self.meta, self.root, 10)
            manifest.write_text('{"codegen_fingerprint":"current"}')
            result = codegen.capture(db, self.meta, self.root, 10)
        self.assertEqual(result["generated_samples"], 3)
        self.assertEqual(result["mapped_samples"], 2)
        self.assertEqual([x["inferred_instruction"] for x in result["locations"]], ["00000010", "00000034"])
        self.assertEqual(result["observed_functions"], 1)
        self.assertEqual(result["unknown_functions"], 1)
        self.assertEqual(samples.read_text(), original)


if __name__ == "__main__":
    unittest.main()
