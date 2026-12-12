"""Check strict XML accounting and independent name extraction on mounted bytes."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
import unittest
from xml.etree import ElementTree as ET

from fh2_xml import BANKS, RADIO, ROOTS, UI_AUDIO, scan_schema


SETUP = runpy.run_path(str(Path(__file__).with_name("setup-truth.py")))
CREDITS = "media/ui/credits.xml"
ISO = os.getenv("SHIFT_FH2_ISO")
TU = os.getenv("SHIFT_FH2_TU")
TOOL = Path(__file__).resolve().parents[2] / "build/apps/re-tool" / ("shift-re-tool.exe" if os.name == "nt" else "shift-re-tool")


class XmlInventory(unittest.TestCase):
    def test_strict_then_structural(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            xml = {
                "media/ui/valid.xml": b"<valid>text &amp; more</valid>",
                CREDITS: b"<credits><line><header>Tools & Assets</header></line></credits>",
                "media/ui/unknown.xml": b"<other>Tools & Assets</other>",
                "media/ui/credits2.xml": b"<credits><header>A & B</bad></credits>",
            }
            paths = {}
            for key, content in xml.items():
                path = root / Path(key).name
                path.write_bytes(content)
                paths[key] = path
            result = SETUP["fh2_xml_groups"](paths)["ui_xml"]
            self.assertEqual(result["files"], 1)
            self.assertEqual(set(result["parse_errors"]), set(xml) - {"media/ui/valid.xml"})
            self.assertEqual(set(result["structure_only"]), {CREDITS})
            self.assertEqual(set(result["scan_errors"]), {"media/ui/unknown.xml", "media/ui/credits2.xml"})
            self.assertEqual(result["tags"], ["credits", "header", "line", "valid"])
            self.assertEqual(xml, {k: p.read_bytes() for k, p in paths.items()})

    def test_ui_comment_terminator_and_duplicate_attribute(self):
        xml = b'<ui4audio><!-- <!-- <hidden/> --><event play="go" cue="one" cue="two"/></ui4audio>'
        scan = scan_schema(UI_AUDIO, xml)
        self.assertEqual(scan["tag_counts"], {"ui4audio": 1, "event": 1})
        self.assertEqual(scan["attributes_by_tag"]["event"], ["cue", "play"])
        self.assertEqual(scan["embedded_comment_starts"], 1)
        self.assertEqual(scan["duplicate_event_cue"], 1)

    def test_radio_attributes(self):
        xml = b'<RadioSystem><RadioStation 3dPanLevel="1"><MusicTrack name="R & B"/></RadioStation></RadioSystem>'
        scan = scan_schema(RADIO, xml)
        self.assertEqual(scan["numeric_3dPanLevel"], 1)
        self.assertEqual(scan["literal_ampersands"], 1)
        self.assertEqual(scan["attributes_by_tag"]["RadioStation"], ["3dPanLevel"])
        self.assertEqual(scan_schema(BANKS, b'<SoundBanks><Bank Name="a&b"/></SoundBanks>')["literal_ampersands"], 1)

    def test_rejects_unsupported_or_incomplete_files(self):
        for key, xml in [
            (CREDITS, b"<credits><header>a & b</header>"),
            (CREDITS, b"<credits><header>a & b</header></credits><extra/>"),
            (CREDITS, b"<credits><body>\xff & x</body></credits>"),
            (CREDITS, b"<credits><body>&unknown; & text</body></credits>"),
            (CREDITS, b"<credits><body>a & text</body><broken a=b/></credits>"),
            (CREDITS, b"<credits><body>a & text</body><broken a='a' a='b'/></credits>"),
            (UI_AUDIO, b"<ui4audio><!-- <!-- <hidden/> </ui4audio>"),
            (UI_AUDIO, b"<ui4audio><!-- <!-- --> <event danger='a&b'/></ui4audio>"),
            (RADIO, b'<RadioSystem><MusicTrack name="a&b" 3bad="1"/></RadioSystem>'),
            (RADIO, b'<Other><MusicTrack name="a&b"/></Other>'),
            ("elsewhere/credits.xml", b"<credits><body>a & b</body></credits>"),
        ]:
            with self.subTest(key=key, xml=xml), self.assertRaises(ValueError):
                scan_schema(key, xml)

    @unittest.skipUnless(ISO and TU, "set SHIFT_FH2_ISO and SHIFT_FH2_TU to inspect stock retail bytes")
    def test_mounted_schema_only(self):
        with tempfile.TemporaryDirectory() as temp:
            paths, digests = {}, {}
            for key in ROOTS:
                args = ["media/ui.zip", "--member", "./" + Path(key).name] if key.startswith("media/ui/") else [key]
                if key == UI_AUDIO:
                    args.append("--inspect-ui-audio")
                path = Path(temp) / Path(key).name
                layer = "title_update" if key == CREDITS else "base_disc"
                result = subprocess.run(
                    [os.getenv("SHIFT_RE_TOOL", TOOL), "extract", ISO, *args, "--tu", TU, "--expect-layer", layer,
                     "--out", path, "--json"], check=True, capture_output=True, text=True, timeout=60)
                report = json.loads(result.stdout)
                if key == UI_AUDIO:
                    native = report["ui-audio"]
                    events = len(native["defaults"]) + sum(len(group["entries"]) for group in native["overrides"])
                    self.assertEqual(scan_schema(key, path.read_bytes())["tag_counts"]["event"], events)
                self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), report["sha256"])
                with self.assertRaises(ET.ParseError):
                    ET.parse(path)
                paths[key], digests[key] = path, report["sha256"]
            groups = SETUP["fh2_xml_groups"](paths)
            scans = {key: scan for group in groups.values() for key, scan in group["structure_only"].items()}
            self.assertEqual(set(scans), set(ROOTS))
            self.assertFalse(any(g["files"] or g["scan_errors"] for g in groups.values()))
            self.assertEqual(sum(scan["literal_ampersands"] for scan in scans.values()), 84)
            self.assertEqual(scans[UI_AUDIO]["embedded_comment_starts"], 2)
            self.assertEqual(scans[UI_AUDIO]["duplicate_event_cue"], 10)
            self.assertEqual(scans[RADIO]["numeric_3dPanLevel"], 5)
            self.assertEqual(scans[RADIO]["tag_counts"]["MusicTrack"], 100)
            self.assertEqual(scans[UI_AUDIO]["tag_counts"]["event"], 800)
            self.assertEqual(scans[BANKS]["tag_counts"]["Bank"], 85)
            self.assertEqual(scans[CREDITS]["tag_counts"]["line"], 479)
            self.assertEqual(scans["media/ui/credits2.xml"]["tag_counts"]["line"], 533)
            self.assertEqual(digests, {k: hashlib.sha256(p.read_bytes()).hexdigest() for k, p in paths.items()})


if __name__ == "__main__":
    unittest.main()
