"""Synthetic collision and observation tests. Mounted checks opt in via environment variables."""

import csv
import os
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import Mock

if __package__:
    from . import collision as col
    from . import collision_series as series
else:
    import collision as col
    import collision_series as series


def make_index():
    data = bytearray(108)
    struct.pack_into(">IIff", data, 0, 2, 1, -10, -5)
    struct.pack_into(">f", data, 52, 10)
    struct.pack_into(">II", data, 76, 1, 84)
    struct.pack_into(">6I", data, 84, 0, 12, 1, 0, 216, 0)
    return data


def make_tile():
    header = struct.pack(">4sIII16x", b"fiz ", 1, 216, 0)
    data = bytearray(216)
    struct.pack_into(">6I8fIH", data, 0, 3, 1, 128, 176, 1, 1, 0, -5, 10, 5, 10, 10, .1, .1, 208, 73)
    struct.pack_into(">H", data, 122, 1)
    for i, xyz in enumerate([(0, 2, -5), (0, 2, 5), (10, 12, -5)]):
        struct.pack_into(">fffI", data, 128 + 16 * i, *xyz, 0)
    struct.pack_into(">BBH3I3fI", data, 176, 8, 7, 1, 128, 144, 160, -0.707, 0.707, 0, 0)
    struct.pack_into(">IHH", data, 208, 212, 1, 0)
    return bytearray(header + data)


def fake_world():
    mount = Mock()
    mount.read.side_effect = [
        (make_index(), dict(width=2, height=1, records=1)),
        (make_tile(), dict(vertices=3, triangles=1, grid=[1, 1], routes=[73])),
    ]
    return col.World(mount, "Example", "02")


class CollisionTests(unittest.TestCase):
    def test_coordinate_and_route(self):
        world = fake_world()
        self.assertEqual(world.ground(-10.1, 0, 73)["status"], "outside_lattice")
        self.assertEqual(world.ground(-0.1, 0, 73)["status"], "no_core_record")
        data = world.ground(2, -1, 73)
        self.assertEqual(data["center"], (5, 0))
        self.assertEqual(data["tile"], 12)
        hit, = data["hits"]
        self.assertAlmostEqual(hit["height"], 4)
        self.assertEqual(hit["surface"], 7)
        self.assertEqual(hit["centroid_tile"], 12)
        self.assertTrue(hit["matches_car_filter"])
        self.assertFalse(world.ground(2, -1, 74)["hits"][0]["matches_car_filter"])
        self.assertEqual(world.ground(9, 4, None)["hits"], [])
        self.assertEqual(world.mount.read.call_count, 2)

    def test_corruption_and_parser_disagreement(self):
        data = make_index()
        struct.pack_into(">I", data, 92, 2)
        with self.assertRaises(ValueError):
            col.Index(data)
        for offset, fmt, value in [(4, ">I", 2), (154, ">H", 16), (212, ">I", 127), (246, ">H", 1)]:
            data = make_tile()
            struct.pack_into(fmt, data, offset, value)
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                col.Tile(data, 216)
        mount = Mock()
        mount.read.return_value = make_index(), dict(width=3, height=1, records=1)
        with self.assertRaisesRegex(ValueError, "shared COL"):
            col.World(mount)

    def test_shared_parser_on_synthetic_assets(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "example.col").write_bytes(make_index())
            (root / "12.fiz").write_bytes(make_tile())
            mount = col.Mount(root, tool=os.getenv("SHIFT_RE_TOOL", col.TOOL))
            self.assertEqual(mount.read("example.col")[1], col.Index(make_index()).summary())
            self.assertEqual(mount.read("12.fiz")[1], col.Tile(make_tile(), 216).summary())
            (root / "12.fiz").write_bytes(b"bad")
            with self.assertRaises(ValueError):
                mount.read("12.fiz")


class SeriesTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.world = fake_world()
        self.world.mount.reset_threshold.return_value = -10
        (self.root / "stdout.log").write_text(
            "championship-route: source=test route=73 pts=3 len=2.0m closed=1 laps=1 cars=2\n")
        self.samples = [
            [1, t, slot, "state", 2, y if slot else 4, -1, 2, wheels if slot else 4, 0, int(slot == 0 and t == .3)]
            for t, y, wheels in ((.1, 4, 2), (.2, 3, 0), (.3, -11, 0))
            for slot in (0, 1)
        ]

    def run_report(self):
        with (self.root / "ai.csv").open("w", newline="") as out:
            writer = csv.writer(out)
            writer.writerow("race,t,slot,kind,x,y,z,length_m,wheels,gate,finished".split(","))
            writer.writerows(self.samples)
        return series.analyze_series(self.root, self.world, "test")

    def test_bracket_and_missing_stream(self):
        report = self.run_report()
        self.assertIsNone(report["stream_summary"])
        self.assertIsNone(report["live_residency"])
        race, = report["races"]
        self.assertEqual(race["route"], 73)
        self.assertEqual(race["ai_fell"], 1)
        self.assertEqual(race["first_loss_before_fall"]["t"], .2)
        fall = race["opponents"][0]["fall"]
        self.assertEqual(fall["bracket"]["last_contact"]["t"], .1)
        self.assertEqual(fall["first_below"]["t"], .3)

    def test_no_preceding_ground(self):
        self.samples[1][8] = 0
        race, = self.run_report()["races"]
        self.assertEqual(race["ai_fell"], 1)
        self.assertEqual(race["losses_bracketed"], 0)
        self.assertIsNone(race["first_loss_before_fall"])

    def test_truncated_unsampled_or_wrong_stage(self):
        original = self.samples
        for rows in (original[:-1], original[:2] + original[4:], original[-2:] + original):
            self.samples = rows
            with self.assertRaises(ValueError):
                self.run_report()
        self.samples = original
        self.samples[3][7] += 1
        with self.assertRaisesRegex(ValueError, "route mismatch"):
            self.run_report()


@unittest.skipUnless(os.getenv("SHIFT_FH2_ISO") and os.getenv("SHIFT_FH2_TU"), "mounted TU2 inputs not supplied")
class MountedTests(unittest.TestCase):
    def setUp(self):
        self.world = col.World(col.Mount(os.environ["SHIFT_FH2_ISO"], os.environ["SHIFT_FH2_TU"],
                                         os.getenv("SHIFT_RE_TOOL", col.TOOL)))

    def test_anthem(self):
        self.assertEqual(self.world.index.summary(), dict(width=154, height=111, records=7804))
        report = self.world.inventory()
        self.assertEqual(report["fiz_members"], 7804)
        self.assertEqual(report["missing_from_archive"], [])
        self.assertEqual(report["unindexed"], [])
        sample = self.world.ground(9600, -6306, 243)
        self.assertEqual(sample["tile"], 1215)
        self.assertTrue(any(hit["matches_car_filter"] for hit in sample["hits"]))

    @unittest.skipUnless(os.getenv("SHIFT_A1B_SERIES"), "set SHIFT_A1B_SERIES to the historical four-event capture")
    def test_historical_four_event_capture(self):
        directory = Path(os.environ["SHIFT_A1B_SERIES"])
        result = series.analyze_series(directory, self.world, "default")
        self.assertEqual(result["stream_summary"]["driving_swaps"], 161)
        self.assertEqual([race["route"] for race in result["races"]], [243, 2264, 4151, 4251])
        incidents = series.load_reporter("race/incidents.py")
        settings = incidents.read_settings(col.ROOT / ".local/truth/fh2/assets")
        self.assertEqual(settings["fell_y"], result["reset_if_fell_this_low"])
        for race, run in zip(result["races"], incidents.report(directory / "ai.csv", settings), strict=True):
            self.assertEqual(race["losses_bracketed"], 7)
            self.assertEqual(race["ai_fell"], run["ai_fell"])
            self.assertEqual(race["ai_finished"], run["ai_finished"])
            for driver in race["opponents"]:
                fall = driver["fall"]
                context = run["drivers"][driver["slot"]]["fall_context"]
                self.assertEqual(fall["first_below"]["t"], context["first_below_limit_s"])
                self.assertEqual(fall["bracket"]["last_contact"]["t"], context["last_wheel_contact"]["t"])
                hits = fall["bracket"]["first_air"]["ground"]["hits"]
                self.assertTrue(any(h["matches_car_filter"] and h["normal"][1] > 0 for h in hits))


if __name__ == "__main__":
    unittest.main()
