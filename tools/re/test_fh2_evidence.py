"""Synthetic fixtures only. No game, Ghidra or mounted drive required."""

import struct
import tempfile
import unittest
import zipfile
from pathlib import Path

import fh2_evidence as evidence


class EvidenceTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)

    def test_reject_stale_extraction_and_ambiguity(self):
        archive = self.base / "test.zip"
        with zipfile.ZipFile(archive, "w") as f:
            f.writestr("settings.xml", b"one")
        xml = self.base / "settings.xml"
        xml.write_bytes(b"two")
        with self.assertRaisesRegex(ValueError, "Stale"):
            evidence.checked_members(archive, self.base)
        xml.write_bytes(b"one")
        with zipfile.ZipFile(archive, "a") as f:
            f.writestr("SETTINGS.xml", b"one")
        with self.assertRaisesRegex(ValueError, "Ambiguous"):
            evidence.checked_members(archive, self.base)
        for path in ("../../data", "dir\\..\\data", "C:/data", "/data"):
            with self.assertRaises(ValueError):
                evidence.key(path)

    def test_only_exact_layer_overrides(self):
        a = self.base / "base.xml"
        b = self.base / "update.xml"
        a.write_text("Alpha")
        b.write_text("Beta")
        path = "gametunablesettings/test.xml"
        disc = {path: a, "gametunablesettings/sub/test.xml": a}
        update = {path: b}
        self.assertEqual(len(evidence.xml_hits("Alpha", disc, update)), 1)
        self.assertEqual(evidence.xml_hits("Beta", disc, update)[0]["layer"], "update")

    def test_location_not_just_text_presence(self):
        data = bytearray(1024)
        data[:2] = b"MZ"
        struct.pack_into("<I", data, 60, 128)
        data[128:132] = b"PE\0\0"
        struct.pack_into("<H", data, 152, 0x10B)
        struct.pack_into("<I", data, 180, 4096)
        data[512:515] = b"abc"
        data[520:524] = "xy".encode("utf-16-be")
        strings = [dict(addr="1200", text="abc", encoding="ascii"),
                   dict(addr="1208", text="xy", encoding="utf-16be")]
        self.assertEqual(evidence.matched_strings(data, strings), 2)
        strings[0]["addr"] = "11ff"
        self.assertEqual(evidence.matched_strings(data, strings), 1)

    def test_partial_graph_and_wrong_partition(self):
        address = "10000000"
        funcs = {address: dict(named=False, size=16)}
        parts = {address: 2}
        path = self.base / "lavender_shift_recomp.2.cpp"
        path.write_text("unrelated\n")
        with self.assertRaisesRegex(ValueError, "Missing expected definition"):
            evidence.lookup(address, funcs, {}, parts, self.base)
        path.write_text("header\nDEFINE_REX_FUNC(sub_10000000) {\n")
        hit = evidence.lookup(address, funcs, {}, parts, self.base)
        self.assertTrue(hit["recomp"].endswith(".cpp:2"))
        self.assertFalse(hit["graph_indexed"])
        self.assertIsNone(hit["callers"])
        graph = {address: dict(callers=[], callees=[])}
        self.assertEqual(evidence.lookup(address, funcs, graph, parts, self.base)["callers"], [])


if __name__ == "__main__":
    unittest.main()
