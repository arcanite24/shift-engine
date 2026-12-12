"""No retail fixtures. Exercise replacement, multiset and keyed SQL comparisons."""
from contextlib import closing
from pathlib import Path
import runpy
import sqlite3
import tempfile
import unittest


diff = runpy.run_path(str(Path(__file__).with_name("db-schema-diff.py")))


def db(rows):
    with closing(sqlite3.connect(":memory:")) as conn:
        conn.execute('CREATE TABLE "group" (id INTEGER, v BLOB)')
        conn.executemany('INSERT INTO "group" VALUES (?, ?)', rows)
        return conn.serialize()


def compare(left, right, keys=()):
    a, b = db(left), db(right)
    return diff["row_diffs"](a, b, diff["inspect_schema"](a), diff["inspect_schema"](b), "group", keys)


class Rows(unittest.TestCase):
    def test_equal_counts_different_multiplicities(self):
        x, y = (1, "one"), (2, "two")
        self.assertEqual(compare([x, y, y], [y, x, x]), {"group": {"added": 1, "removed": 1}})
        self.assertFalse(compare([x, y], [y, x]))

    def test_keyed(self):
        result = compare([(1, b"a"), (2, 7), (3, "a")], [(1, b"b"), (2, 8)], ["id"])["group"]
        self.assertEqual((result["changed"], result["removed"]), (2, 1))
        self.assertIn("blob_sha256", result["examples"][0]["before_after"]["v"][0])
        self.assertEqual(result["examples"][1]["before_after"]["v"], [7, 8])

    def test_bad_keys(self):
        for rows in [[(None, 1)], [(1, 2), (1, 3)]]:
            with self.assertRaisesRegex(ValueError, "unique"):
                compare([], rows, ["id"])

    def test_ambiguous_root(self):
        with tempfile.TemporaryDirectory() as td:
            for name in ("media/db/gamedb.slt", "update/GameDB.SLT"):
                path = Path(td, name)
                path.parent.mkdir(parents=True)
                path.write_bytes(db([]))
            with self.assertRaisesRegex(ValueError, "Ambiguous"):
                diff["extract_db_bytes"](Path(td))
