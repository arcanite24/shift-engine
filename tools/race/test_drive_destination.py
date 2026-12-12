"""Synthetic checks for the one-race diagnostic. Never starts a game."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import drive_destination as probe


class DestinationTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.file = Path(directory.name) / "save.txt"
        self.spec = dict(group=10, events=[11, 22, 33], required=3, following=20)
        self.old = dict(trip=[0, 4, 1, 1, 0, 0, 15, 10], done={91}, balance={},
                        places={(10, 11): 2, (10, 22): 8, (9, 33): 1})

    def check(self, after, event, rank, expect="any"):
        return probe.verify(self.old, after, self.spec, event, rank, expect)

    def test_reload_checks_first_live_balance(self):
        old = {"balance": {"credits": 30, "driver_xp": 20}}
        log = "[FH2] career: hub=example cr=30 xp=20\n"
        probe.verify_reload(log, old)
        for bad in ("", log.replace("30", "31") + log, log.replace("20", "201")):
            with self.assertRaises(ValueError):
                probe.verify_reload(bad, old)

    def test_nonpodium_repeated_and_improved(self):
        result = self.check(self.old, 11, 8, "nonpodium")
        self.assertEqual((result["best"], result["podiums"]), (2, 1))
        self.assertEqual(self.check(self.old, 11, 2, "repeat")["podiums"], 1)
        improved = dict(self.old, places={**self.old["places"], (10, 11): 1})
        self.assertEqual(self.check(improved, 11, 1, "improved")["podiums"], 1)
        for event, rank in ((22, 1), (11, 1), (33, 8), (33, 0), (55, 3)):
            with self.assertRaises(ValueError):
                self.check(self.old, event, rank)

    def test_only_last_trophy_advances(self):
        self.old["places"][10, 22] = 3
        added = {**self.old["places"], (10, 33): 3}
        next_trip = [1, 5, 0, 1, 0, 0, 15, 20]
        ok = dict(self.old, done={91, 92}, places=added, trip=next_trip)
        self.assertTrue(self.check(ok, 33, 3, "qualified")["qualified"])
        for invalid in (dict(ok, done={92}), dict(ok, done={91, 92, 93}), dict(ok, trip=self.old["trip"]),
                        dict(ok, trip=next_trip[:-1] + [21]), dict(ok, trip=[0] + next_trip[1:])):
            with self.assertRaises(ValueError):
                self.check(invalid, 33, 3)
        with self.assertRaises(ValueError):
            self.check(dict(self.old, done={91, 92}), 11, 8)

    def test_save_with_multiple_results(self):
        text = ("road_trip 0 4 1 1 0 0 15 10\ncredits 10\ndriver_xp 20\nwristband 1\n"
                "destination_result 10 11 2\ndestination_result 10 22 8\n")
        self.file.write_text(text)
        self.assertEqual(probe.profile(self.file)["places"], {(10, 11): 2, (10, 22): 8})
        for bad in ("destination_result 10 11 3", "destination_result 10 33 0", "active_series 10 11"):
            self.file.write_text(text + bad)
            with self.assertRaises(ValueError):
                probe.profile(self.file)

    def test_single_observed_finish(self):
        data = "race,kind,slot,finished,rank\n1,state,1,1,2\n1,state,0,0,1\n"
        self.file.write_text(data)
        with self.assertRaises(ValueError):
            probe.finish(self.file)
        data += "1,state,0,1,3\n"
        self.file.write_text(data)
        self.assertEqual(probe.finish(self.file), 3)
        for extra in ("1,state,0,1,4\n", "2,state,0,0,3\n"):
            self.file.write_text(data + extra)
            with self.assertRaises(ValueError):
                probe.finish(self.file)

    def test_zone_height_and_speed(self):
        zone = dict(position=[1, 5, 4], radius=3, max_mph=10)
        self.assertTrue(probe.inside(dict(pos=[1, 8, 4], speed_kmh=16), zone))
        self.assertFalse(probe.inside(dict(pos=[1, 9, 4], speed_kmh=10), zone))
        self.assertFalse(probe.inside(dict(pos=[1, 5, 4], speed_kmh=-17), zone))
