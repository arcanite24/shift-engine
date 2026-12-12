"""Synthetic checks plus optional mounted checks using SHIFT_FH2_ISO, SHIFT_FH2_TU, SHIFT_RE_TOOL."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fh2_inspect as inspect


class SyntheticTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "trace"

    def rows(self, *records):
        self.path.write_bytes(b"".join(json.dumps(r).encode() + b"\n" for r in records))
        return self.path

    def test_paths_and_type_checks_before_invoking_tools(self):
        args = {"source": self.path.parent, "update": self.path.parent, "tool": Path(__file__)}
        for kind, key in (("ui4", "../h_map"), ("fev", "/tmp/x.fev"), ("event", "-2"), ("engine", "1'"),
                          ("cue", "\x00"), ("snapshot", "a/b"), ("other", "test"), ("fev", "media/audio/../x.fev")):
            with self.subTest(kind=kind), self.assertRaises(ValueError):
                inspect.inspect_asset(kind, key, **args)
        with self.assertRaises(ValueError):
            inspect.inspect_asset("event", "2", car_id=True, **args)

    def test_invalid_scene_cross_reference(self):
        mount = Mock()
        mount.inspect.side_effect = [
            {"objects": [{"id": 1}]}, {"nodes": [{"object": 1}], "pool": []},
            {"items": [{"kind": 3, "value": 3}]},
        ]
        with self.assertRaisesRegex(ValueError, "inconsistent UI4"):
            inspect._ui4(mount, "test")

    def test_snapshot_indexes_missing_data_and_drops(self):
        snapshots = [{"name": "Loading", "group": "Gameplay"}, {"name": "Race", "group": "Gameplay"}]

        def tick(i, value):
            return {"event": "sim_tick", "qpc_ns": 100 + i, "sample_seq": i,
                    "audio_snaps": None if value is None else [99, 99, value] + [99] * 6}

        self.rows(tick(0, 0), tick(1, 1), tick(2, None), tick(3, 0))
        result = inspect.snapshot_transitions(self.path, snapshots)
        self.assertEqual(result["change_count"], 1)
        self.assertEqual(result["changes"][0]["to"]["name"], "Race")
        self.assertEqual(result["changes"][0]["slot"], 2)
        self.assertIsNone(result["initial"][0]["name"])
        initial = inspect.snapshot_transitions(self.rows(tick(0, 45), tick(1, 44), tick(2, 0)),
                                               snapshots, initial_word=45)
        self.assertEqual(initial["initial"][2]["state"], "tu2_initial_value")
        self.assertEqual(initial["initial_word_samples_by_slot"], {2: 1})
        self.assertIn(((2, 44), 1), initial["unresolved_slot_values"])
        self.assertNotIn(((2, 45), 1), initial["unresolved_slot_values"])
        unscoped = inspect.snapshot_transitions(self.path, snapshots)
        self.assertIn(((2, 45), 1), unscoped["unresolved_slot_values"])
        for bad in ((tick(0, 0), tick(2, 1)), (tick(0, None),), (tick(0, "bad"),)):
            with self.assertRaises(ValueError):
                inspect.snapshot_transitions(self.rows(*bad), snapshots)

    def test_draw_order_and_filter(self):
        shader = "A" * 16
        row = {"frame": 5000, "index": 0, "pixel": f"shader_{shader}_x", "draw_pixel": shader,
               "vertex": "shader_x", "textures": [], "surfaces": [], "hud": False, "probe_on": False,
               "suppressed": False}
        result = inspect.inspect_draws(self.rows(row, dict(row, index=1)), shader)
        self.assertEqual(result["matched"], 2)
        self.assertEqual(result["target_runs"], 1)
        with self.assertRaises(ValueError):
            inspect.inspect_draws(self.path, "B" * 16)
        with self.assertRaises(ValueError):
            inspect.inspect_draws(self.rows(row, dict(row, index=2)))
        self.rows(row)
        self.path.write_bytes(self.path.read_bytes()[:-1])
        with self.assertRaises(ValueError):
            inspect.inspect_draws(self.path)

    def test_explicit_folded_entries_only(self):
        self.path.write_text("host;sub_82000001;__imp__sub_82000002;sub_82000003 5\n", encoding="utf8")
        result = inspect.inspect_callers(self.path, ["82000003"])
        self.assertEqual(result["entry_then_callers"], [(("82000003", "82000002", "82000001"), 5)])
        with self.assertRaises(ValueError):
            inspect.inspect_callers(self.path, ["82000004"])


@unittest.skipUnless(os.getenv("SHIFT_FH2_ISO") and os.getenv("SHIFT_FH2_TU"), "requires supplied FH2 disc and TU2")
class MountedTests(unittest.TestCase):
    def query(self, kind, key, **kw):
        tool = os.getenv("SHIFT_RE_TOOL", "build/apps/re-tool/shift-re-tool.exe")
        result = inspect.inspect_asset(kind, key, source=os.environ["SHIFT_FH2_ISO"],
                                       update=os.environ["SHIFT_FH2_TU"], tool=tool, **kw)
        self.assertTrue(result["inputs"])
        for origin in result["inputs"].values():
            self.assertEqual(origin["winner"], origin["candidates"][0])
            self.assertEqual(len(origin["sha256"]), 64)
        if kind in ("event", "engine"):
            self.assertEqual(result["inputs"]["media/db/gamedb.slt"]["winner"]["layer"], "title_update")
        return result["detail"]

    def test_map_scene_bindings(self):
        scene = self.query("ui4", "h_map")
        self.assertEqual((scene["version"], scene["nodes"], scene["contract_count"]), (1008, 533, 100))
        self.assertTrue(scene["timeline_decoded"])
        self.assertTrue(any(c["type"] == "MAP_OVERLAY" and c["bindings"] for c in scene["contracts"]))

    def test_event_predicates_and_reward(self):
        self.assertFalse(self.query("event", "217", car_id=2161)["campaign_bucket_match"])
        event = self.query("event", "314", car_id=2161)
        self.assertTrue(event["campaign_bucket_match"])
        self.assertEqual(event["car_buckets"], [21])
        self.assertIsNone(event["runtime_eligible"])
        reward = self.query("event", "561")["reward_cars"][0]
        self.assertEqual((reward["CarId"], reward["MinFinishPlace"]), (513, 1))
        with self.assertRaises(ValueError):
            self.query("event", "99999999")

    def test_engine_audio(self):
        engine = self.query("engine", "2161")
        self.assertEqual(engine["media"], "alf_giuliatz2_65")
        self.assertTrue(any(g["loops"] and g["sample_count"] > 0 for g in engine["groups"]))

    def test_audio_mapping_and_negative(self):
        self.assertEqual(self.query("snapshot", "Paused")["index"], 6)
        self.assertEqual(self.query("fev", "media/audio/ui/uiingame/uiingame.fev")["event_count"], 149)
        cue = self.query("cue", "Accept")
        self.assertTrue(cue["resolved"])
        self.assertEqual(cue["sounds"][0]["index"], 67)
        self.assertFalse(self.query("cue", "DenyAccess")["resolved"])


if __name__ == "__main__":
    unittest.main()
