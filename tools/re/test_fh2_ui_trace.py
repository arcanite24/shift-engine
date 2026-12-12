"""Synthetic tests for observed UI requests and the Lavender loading hook."""

import hashlib
import json
from pathlib import Path
import tempfile
import unittest

if __package__:
    from .fh2_ui_trace import inspect_ui_activity
else:
    from fh2_ui_trace import inspect_ui_activity


def encode(*events):
    return b"".join((json.dumps(event) + "\n").encode() for event in events)


OPEN = dict(event="file_open", qpc_ns=100, t_ms=0.1, path=r"game:\Media\UI.zip")
TICK = dict(event="sim_tick", qpc_ns=90, sample_seq=0, audio_snaps=[1] * 9)
LOAD = dict(event="loading_screen", qpc_ns=150, t_ms=0.2, min_s=1.0)


class UIActivity(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / "oracle_trace.jsonl"

    def test_hook_sources_and_scope(self):
        tick = dict(TICK, sample_seq=1, qpc_ns=160, audio_snaps=[2] * 9)
        clip = encode(OPEN, TICK, LOAD, tick, dict(OPEN, qpc_ns=200, t_ms=0.4, path="D:/Media/UI/Fonts/a.abc"))
        self.path.write_bytes(clip)
        report = inspect_ui_activity(self.path)
        self.assertEqual(report["counts"], {"file_open": 2, "loading_screen": 1})
        self.assertEqual(report["sim_ticks"], 2)
        self.assertFalse(report["prefix_only"])
        self.assertIsNone(report["scene_transitions"])
        self.assertFalse(report["runtime_binding_observed"])
        first, loading, last = report["observations"]
        self.assertEqual(first["path"], OPEN["path"])
        self.assertEqual(first["key"], "media/ui.zip")
        self.assertEqual(loading["minimum_skipped_s"], 1)
        self.assertEqual(loading["line"], 3)
        self.assertEqual(last["key"], "media/ui/fonts/a.abc")
        self.assertEqual(self.path.read_bytes(), clip)

    def test_hash_covers_only_read_records(self):
        first = encode(OPEN)
        self.path.write_bytes(first + encode(LOAD))
        result = inspect_ui_activity(self.path, len(first) + 4)
        self.assertTrue(result["prefix_only"])
        self.assertEqual(result["prefix_bytes"], len(first))
        self.assertEqual(result["prefix_sha256"], hashlib.sha256(first).hexdigest())
        self.assertEqual(result["counts"], {"file_open": 1})
        with self.assertRaises(ValueError):
            inspect_ui_activity(self.path, len(first) - 1)

    def test_no_inference_from_audio_or_paths(self):
        for path in ("game:/media/audio/AudioMixerSnapshots.xml", "game:/media/ui.zip.tmp",
                     "game:/media/ui4/scene.bsg", "other:/media/ui.zip", "game:/media/ui/../other.xml"):
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.path.write_bytes(encode(dict(OPEN, path=path), TICK))
                inspect_ui_activity(self.path)

    def test_rejects_malformed_or_unordered_events(self):
        bad = [encode(OPEN, LOAD)[:-1], encode(OPEN) + b'{"event":"fiz","qpc_ns":1,"qpc_ns":2}\n',
               encode(OPEN, dict(TICK, sample_seq=1)), encode(OPEN, dict(LOAD, qpc_ns=99)),
               encode(OPEN, dict(LOAD, min_s=-1)), encode(OPEN, dict(LOAD, min_s=float("nan"))),
               encode(OPEN, dict(LOAD, min_s=True)), encode(OPEN, dict(LOAD, t_ms=0)),
               encode(OPEN, dict(event="unknown", qpc_ns=180)), encode(OPEN, dict(OPEN, qpc_ns=200, path=None))]
        for index, clip in enumerate(bad):
            with self.subTest(index=index), self.assertRaises(ValueError):
                self.path.write_bytes(clip)
                inspect_ui_activity(self.path)


if __name__ == "__main__":
    unittest.main()
