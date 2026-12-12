"""No game process. Check isolated saves, mounted grid selection and telemetry controller inputs."""
from pathlib import Path
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import drive_series as series


class SeriesTests(unittest.TestCase):
    def test_owt_v2(self):
        points = b"".join(struct.pack(">3f4x3f20x", i, 1, i * 2, 6, 0, -2) for i in range(6))
        raw = struct.pack(">4s7I", b"OWTM", 2, 0, 0, 1, 1, 0, 0) + bytes(32) + points + b"OWTM" + bytes(12)
        self.assertEqual(series.parse_owt(raw), ([(0, 0), (2, 4), (4, 8)], True))
        self.assertEqual(series.parse_owt(raw, -0.5), ([(-3, 1), (-1, 5), (1, 9)], True))
        with self.assertRaises(ValueError):
            series.parse_owt(raw, 1.01)
        for bad in (raw[:-1], raw[:64] + raw[65:], bytes(len(raw)), raw[:64] + struct.pack(">f", float("nan")) + raw[68:]):
            with self.assertRaises(ValueError):
                series.parse_owt(bad)

    def test_rival_pace_uses_only_complete_state_records(self):
        with tempfile.TemporaryDirectory() as root:
            trace = Path(root) / "ai.csv"
            pace = series.RivalPace(trace)
            trace.write_bytes(b"slot,kind,distance_m,speed_mps\n0,state,100,30\n1,state,109,25")
            self.assertEqual(pace.limit(), float("inf"))
            with trace.open("ab") as stream:
                stream.write(b"\n2,state,95,30\n1,pair,110,10\n")
            self.assertAlmostEqual(pace.limit(), 90)
            with trace.open("ab") as stream:
                stream.write(b"2,state,145,40\n")
            self.assertEqual(pace.limit(), float("inf"))

    def test_run_root_isolation(self):
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "earned"
            src_file = src / series.SAVE
            src_file.parent.mkdir(parents=True)
            src_file.write_bytes(b"earned")
            run = Path(td) / "run"
            output = series.prepare(run, src)
            output.write_bytes(b"progress")
            self.assertEqual(src_file.read_bytes(), b"earned")
            with self.assertRaises(FileExistsError):
                series.prepare(run, src)
            with self.assertRaises(ValueError):
                series.prepare(src / "run", src)
            self.assertEqual(output.read_bytes(), b"progress")

    def test_grid_checkpoint_must_agree(self):
        races = [{"event": 1, "grid": [(0, 0)]}, {"event": 2, "grid": [(100, 50)]}]
        active = {"active_series": ["10102", "2", "1"]}
        self.assertEqual(series.choose_stage(races, [100, 51], active)["event"], 2)
        self.assertEqual(series.choose_stage(races, [0, 1], {})["event"], 1)
        for routes, position, state in ((races, [0, 0], active), (races, [50, 0], {}), (races * 2, [0, 0], {})):
            with self.assertRaises(ValueError):
                series.choose_stage(routes, position, state)

    def test_race_speed_plan_brakes_before_turn(self):
        points = [(0, i) for i in range(101)] + [(i, 100) for i in range(1, 101)]
        limits = series.race_speed_limits(points, [1] * 200, 144, lateral=10, braking=8)
        self.assertAlmostEqual(limits[0], 144)
        self.assertLess(limits[80], limits[0])
        self.assertLess(limits[100], limits[80])
        self.assertAlmostEqual(limits[-1], 144)
        for a, b in zip(limits, limits[1:]):
            self.assertLessEqual((a / 3.6) ** 2 - (b / 3.6) ** 2, 16.00001)
        self.assertEqual(series.race_speed_limits([(0, 0)] * 10, [0] * 9, 144), [144] * 10)

    def test_pad_anticipates_bend_before_leaving_centerline(self):
        row = {"pos": [0, 0, 0], "speed_kmh": 100, "yaw_rad": 0}
        for direction in (-1, 1):
            points = [(0, i) for i in range(18)] + [(direction * i, 18 + i) for i in range(50)]
            driver = series.RoadFollower(points, 180)
            driver.limits = series.race_speed_limits(points, driver.segment_lengths, 180)
            pad, error, _ = driver.controls(row)
            self.assertEqual(error, 0)
            self.assertGreater(direction * pad["lx"], 0)

    def test_controller_responds_to_speed_and_heading(self):
        follower = series.RoadFollower([(0, j) for j in range(50)], 72)
        row = {"pos": [0, 0, 0], "speed_kmh": 0, "yaw_rad": 0}
        start = follower.controls(row)[0]
        self.assertEqual(start["lx"], 0)
        self.assertGreater(start["rt"], 0)
        braking = follower.controls(dict(row, speed_kmh=90, yaw_rad=0.25))[0]
        self.assertGreater(braking["lt"], 0)
        self.assertLess(braking["lx"], 0)
        self.assertEqual(braking["rt"], 0)

    @unittest.skipUnless(os.getenv("SHIFT_FH2_ISO") and os.getenv("SHIFT_FH2_TU"), "requires stock FH2 disc and TU2")
    def test_mounted_series(self):
        mount = series.Mount(os.environ["SHIFT_FH2_ISO"], os.environ["SHIFT_FH2_TU"],
                             os.getenv("SHIFT_RE_TOOL", "build/apps/re-tool/shift-re-tool.exe"))
        races = series.stages(mount, {"road_trip": "0 3 1 1 0 0 15 1".split()})
        self.assertEqual([(r["event"], r["route"], r["laps"]) for r in races],
                         [(217, 243, 3), (240, 2264, 1), (223, 4151, 1), (5, 4251, 1)])
        for i, race in enumerate(races):
            state = {"active_series": ["10101", str(race["event"]), str(i)]} if i else {}
            self.assertIs(series.choose_stage(races, race["grid"][-1], state), race)
            self.assertTrue(all(layer["sha256"] for layer in mount.inputs.values()))


if __name__ == "__main__":
    unittest.main()
