"""Exercise the compiled resolver. Set SHIFT_RE_TOOL for an out-of-tree build.

The stock TU2 checks additionally require SHIFT_FH2_ISO and SHIFT_FH2_TU.
Only temporary files are written.
"""

from __future__ import annotations

import hashlib
import io
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import tempfile
import unittest
from xml.etree import ElementTree
import zipfile


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_TOOL = ROOT / "build/apps/re-tool" / ("shift-re-tool.exe" if os.name == "nt" else "shift-re-tool")
TOOL = Path(os.environ.get("SHIFT_RE_TOOL", DEFAULT_TOOL))
ISO = os.environ.get("SHIFT_FH2_ISO")
TU = os.environ.get("SHIFT_FH2_TU")
DB = "media/db/gamedb.slt"
MODES = "media/gamemodes.zip"
ROUTE = "media/tracks/Anthem/Ribbon_00/TrackRoute2183.xml"


class QueryCase(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.tmp = Path(temp.name)

    def cli(self, *args, code=0):
        result = subprocess.run([TOOL, *args], capture_output=True, text=True, timeout=45)
        self.assertEqual(result.returncode, code, (args, result.stdout, result.stderr))
        if code:
            self.assertFalse(result.stdout)
            self.assertTrue(result.stderr)
        return result.stderr if code else result.stdout

    def query(self, *args):
        return json.loads(self.cli(*args, "--json"))

    def check_payload(self, report, data):
        self.assertEqual(report["winner"], report["candidates"][0])
        self.assertEqual(report["size"], len(data))
        self.assertEqual(report["sha256"], hashlib.sha256(data).hexdigest())


class MountTests(QueryCase):
    def setUp(self):
        super().setUp()
        self.base = self.tmp / "disc"
        (self.base / DB).parent.mkdir(parents=True)
        (self.base / DB).write_bytes(b"stock")
        with zipfile.ZipFile(self.base / MODES, "w") as archive:
            archive.writestr("barnfinds.xml", b"root")
            archive.writestr("Anthem/barnfinds.xml", b"nested", zipfile.ZIP_DEFLATED)
        self.update = self.tmp / "update.zip"
        with zipfile.ZipFile(self.update, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("db/gamedb.slt", b"replacement")
            archive.writestr("gamemodes/Anthem/barnfinds.xml", b"changed")
        self.overlay = ("--tu", self.update)

    def test_source_order_and_digest(self):
        data = self.query("explain", self.base, DB.upper(), "--expect-layer", "base_disc")
        self.check_payload(data, b"stock")
        self.assertEqual(len(data["candidates"]), 1)
        output = self.tmp / "copy/db"
        data = self.query("extract", self.base, DB, *self.overlay, "--out", output, "--hex", "3")
        self.check_payload(data, b"replacement")
        self.assertEqual(output.read_bytes(), b"replacement")
        self.cli("extract", self.base, DB, "--out", output, code=1)
        self.assertEqual(output.read_bytes(), b"replacement")
        self.assertEqual(data["hex"], b"rep".hex())
        self.assertEqual(data["winner"]["key"], DB)
        self.assertEqual(data["winner"]["source_key"], "db/gamedb.slt")
        self.assertEqual([c["layer"] for c in data["candidates"]], ["title_update", "base_disc"])
        self.cli("explain", self.base, DB, *self.overlay, "--expect-layer", "base_disc", code=1)

    def test_no_silent_fallback_on_mount_failure(self):
        empty = self.tmp / "empty"
        empty.mkdir()
        broken = self.tmp / "invalid.zip"
        broken.write_bytes(b"not an archive")
        for update in (self.tmp / "missing", empty, broken):
            with self.subTest(update=update):
                self.cli("explain", self.base, DB, "--tu", update, code=1)
        self.cli("explain", self.tmp / "missing.iso", DB, *self.overlay, code=1)

    def test_differentiate_basename_exact_and_raw(self):
        args = ("explain", self.base, MODES, *self.overlay, "--member")
        err = self.cli(*args, "barnfinds.xml", code=1)
        self.assertIn("anthem/barnfinds.xml", err)
        self.assertIn("./barnfinds.xml", err)
        self.check_payload(self.query(*args, "./barnfinds.xml"), b"root")
        nested = self.query(*args, "Anthem\\Barnfinds.xml")
        self.check_payload(nested, b"changed")
        self.assertEqual(nested["candidates"][1]["member"], "anthem/barnfinds.xml")
        self.check_payload(self.query(*args, "Anthem/barnfinds.xml", "--raw-member"), b"nested")
        self.cli(*args, "elsewhere/barnfinds.xml", code=1)

    def test_whole_archive_replacement(self):
        payload = io.BytesIO()
        with zipfile.ZipFile(payload, "w") as archive:
            archive.writestr("new.xml", b"new member")
        with zipfile.ZipFile(self.update, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr(MODES, payload.getvalue())
        args = ("explain", self.base, MODES, *self.overlay, "--member")
        report = self.query(*args, "new.xml")
        self.check_payload(report, b"new member")
        self.assertEqual(len(report["archive_candidates"]), 2)
        self.cli(*args, "Anthem/barnfinds.xml", code=1)
        listing = self.query("list-zip", self.base, MODES, *self.overlay)
        self.assertEqual([c["layer"] for c in listing["archive_candidates"]], ["title_update", "base_disc"])
        self.assertEqual(listing["total"], 1)

    def test_list_and_chunked_hash(self):
        payload = bytes(range(256)) * 8193
        (self.base / DB).write_bytes(payload)
        self.check_payload(self.query("explain", self.base, DB), payload)
        listing = self.query("list", self.base, "media/db", *self.overlay)
        self.assertEqual(listing["items"], [{"key": DB, "layer": "title_update"}])
        packed = self.query("list-zip", self.base, MODES, "--limit", "1")
        self.assertEqual(packed["total"], 2)
        self.assertEqual(len(packed["items"]), 1)
        self.assertIn("compressed_size", packed["items"][0])

    def test_crc_failure_and_output_protection(self):
        path = self.base / MODES
        path.write_bytes(path.read_bytes().replace(b"root", b"oops"))
        self.cli("explain", self.base, MODES, "--member", "./barnfinds.xml", code=1)
        self.cli("extract", self.base, DB, "--out", self.base / DB, code=1)
        self.assertEqual((self.base / DB).read_bytes(), b"stock")

    def test_invalid_cli(self):
        args = ("extract", self.base, DB, "--json")
        for invalid in (("--unknown",), ("--tu",), ("--json",), ("extra",), ("--hex", "-1"), ("--hex", "1x"),
                        ("--member", "x.xml"), ("--raw-member",), ("--hex", "1048577"), ("--expect-layer", "oops")):
            with self.subTest(invalid=invalid):
                self.cli(*args, *invalid, code=2)
        self.cli("explain", self.base, "../invalid", code=2)
        self.cli("census-ui4", self.base, *self.overlay, code=2)


@unittest.skipUnless(ISO and TU, "set SHIFT_FH2_ISO and SHIFT_FH2_TU for mounted TU2 checks")
class MountedTU2Tests(QueryCase):
    def test_databases_and_route(self):
        transforms = []
        cases = [
            ("base_disc", (), 4061184, 11, 100, 10399),
            ("title_update", ("--tu", TU), 4062208, 21, 99, 10401),
        ]
        for layer, flags, size, bucket, decals, route_size in cases:
            with self.subTest(layer=layer):
                output = self.tmp / layer
                opts = (*flags, "--expect-layer", layer)
                data = self.query("extract", ISO, DB, *opts, "--out", output)
                self.check_payload(data, output.read_bytes())
                self.assertEqual(len(data["candidates"]), 1 if not flags else 2)
                self.assertEqual(data["size"], size)
                db = sqlite3.connect(output.as_uri() + "?immutable=1", uri=True)
                try:
                    self.assertEqual(db.execute("SELECT CarBucket FROM Data_Car_Buckets WHERE CarId=2161").fetchone(),
                                     (bucket,))
                    self.assertEqual(db.execute("SELECT count(*) FROM Livery_Decals").fetchone(), (decals,))
                finally:
                    db.close()
                xml = output.with_suffix(".xml")
                route = self.query("extract", ISO, ROUTE, *opts, "--out", xml)
                self.check_payload(route, xml.read_bytes())
                self.assertEqual(route["size"], route_size)
                transforms.append([item.attrib for item in ElementTree.parse(xml).iter("Transform")])
        self.assertEqual(sum(a != b for a, b in zip(*transforms, strict=True)), 2)
        self.cli("explain", ISO, DB, "--tu", self.tmp / "absent", code=1)

    def test_modes(self):
        args = ("explain", ISO, MODES, "--tu", TU, "--member")
        self.assertIn("ambiguous", self.cli(*args, "barnfinds.xml", code=1))
        self.assertEqual(self.query(*args, "./barnfinds.xml", "--expect-layer", "base_disc")["size"], 8936)
        nested = (*args, "Anthem/barnfinds.xml")
        self.assertEqual(self.query(*nested, "--expect-layer", "title_update")["size"], 47382)
        self.assertEqual(self.query(*nested, "--raw-member", "--expect-layer", "base_disc")["size"], 47371)

    def test_method_21_and_large_archive(self):
        settings = "media/gametunablesettings.zip"
        self.assertEqual(self.query("list-zip", ISO, settings)["total"], 44)
        self.assertEqual(self.query("explain", ISO, settings, "--member", "AIRacing.xml")["size"], 10110)
        archive = "media/tracks/anthem/bin.zip"
        self.assertIn("size=3176120033", self.cli("extract", ISO, archive, "--hex", "16"))
        index = self.query("list-zip", ISO, archive, "--limit", "1")
        self.assertEqual(index["total"], 50956)
        item, = index["items"]
        self.assertEqual(item["method"], 21)
        self.assertEqual(self.query("explain", ISO, archive, "--member", item["key"])["size"], item["size"])


if __name__ == "__main__":
    unittest.main()
