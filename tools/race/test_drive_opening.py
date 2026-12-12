"""Fresh career controller checks without a game process or real profile."""
from contextlib import nullcontext
from pathlib import Path
from types import SimpleNamespace
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch
from xml.etree.ElementTree import fromstring

sys.path.insert(0, str(Path(__file__).resolve().parent))
import drive_opening as opening


def state(arrived=True):
    return {"road_trip": ("0 4 1 1 0 0 10 19" if arrived else "1 4 0 0 0 0 10 19").split(),
            "arrived_at_festival": ["1"], "opening_completed": ["1"], "seen_first_map_discovery": ["1"]}


class OpeningTests(unittest.TestCase):
    def test_targets_use_automatic_zone_and_join_by_object(self):
        mount = Mock()
        mount.database.return_value = nullcontext(Mock(execute=Mock(return_value=[(19, 11)])))
        career = fromstring("""<FirstTimeSettings><StartPosition PositionX="3" PositionZ="6"/>
            <FestivalRevealTriggerPosition PositionX="17" PositionZ="2"/></FirstTimeSettings>""")
        areas = fromstring("""<ActivityManager><Activity type="ActivityDestinationArea">
            <RoadTrip LocationId="11"/><HubTriggerZone object="wrong" requires_input="true"/>
            <AreaTriggerZone object="correct" requires_input="false" radius="255"/>
            </Activity></ActivityManager>""")
        objs = fromstring("""<GameObjs><Obj GameplayID="wrong"><Pos x="10" z="4"/></Obj>
            <Obj GameplayID="correct"><Pos x="44" z="51"/></Obj></GameObjs>""")
        mount.xml.side_effect = [career, areas, objs]
        self.assertEqual(opening.destinations(mount),
                         dict(start=(3, 6), reveal=(17, 2), target=(44, 51), radius=255, event_set=19, location=11))
        objs.append(objs[1])
        mount.xml.side_effect = [career, areas, objs]
        with self.assertRaises(ValueError):
            opening.destinations(mount)

    def test_only_first_earned_destination_counts(self):
        self.assertTrue(opening.has_trip(state(), 19, True))
        self.assertTrue(opening.has_trip(state(False), 19, False))
        self.assertFalse(opening.has_trip(state(False), 19, True))
        self.assertFalse(opening.has_trip(state(), 18, True))
        self.assertFalse(opening.has_trip({}, 19, True))
        for i in (0, 2, 3):
            save = state()
            save["road_trip"][i] = "2"
            self.assertFalse(opening.has_trip(save, 19, True))

    def test_earned_arrival_preserves_trophies_and_unlocks_mounted_hub(self):
        old = dict(trip=[1, 2, 0, 1, 0, 0, 10, 19], places={(12, 7): 1}, done={33})
        new = dict(old, trip=[0, 2, 1, 2, 0, 0, 10, 19])
        save = state()
        save["road_trip"][3] = "2"
        self.assertTrue(opening.has_trip(save, 19, True, 2))
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "save"
            path.write_text("hub 9 test 1 1 0 0\n")
            opening.check_arrival(old, new, path, 9)
            for invalid in (old, dict(new, done={33, 34}), dict(new, places={})):
                with self.assertRaises(ValueError):
                    opening.check_arrival(old, invalid, path, 9)
            with self.assertRaises(ValueError):
                opening.check_arrival(old, new, path, 8)

    def test_fresh_launch_only(self):
        with tempfile.TemporaryDirectory() as directory:
            args = SimpleNamespace(run=Path(directory), carview="exe", iso="disc", tu="update")
            cmd = opening.launch(args, "telemetry")
            self.assertIn("--no-skip-intro-movies", cmd)
            self.assertNotIn("--skip-intro-movies", cmd)
            self.assertEqual(cmd[cmd.index("--state-root") + 1], str(args.run / "profile"))
            with patch.object(sys, "argv", ["drive_opening", directory, "--iso", "disc", "--tu", "update"]), \
                    patch("sys.stderr"), self.assertRaises(SystemExit):
                opening.main()
            self.assertEqual(list(args.run.iterdir()), [])

    def test_opening_with_no_stdout(self):
        session = Mock(run=Path("isolated"))
        save = {}
        rows = iter([("title", "cover"), ("title", "cover"), ("hud", "cover"), ("hud", "cover"),
                     ("hud", "starter"), ("map_or_season", "starter"), ("hud", "starter")])

        def wait(condition, timeout, label):
            screen, car = next(rows)
            row = dict(frame=session.wait_for.call_count, screen=screen, car=car, speed_kmh=5, brake=0, pos=[1, 0, 1])
            if screen == "map_or_season":
                save.update(state(False))
            self.assertTrue(condition(row), label)
            return row

        def drive(points, saved, label):
            self.assertFalse(saved())
            if label == "festival-saved":
                save["arrived_at_festival"] = ["1"]
            else:
                save.update(state())
            self.assertTrue(saved())

        session.wait_for.side_effect = wait
        session.drive.side_effect = drive
        with patch.object(opening, "current", return_value=save), \
                patch.object(opening, "route_between", return_value=([(1, 1), (2, 2)], 1.41)):
            opening.play(session, dict(event_set=19, start=(1, 1), target=(2, 2)), None, [])
        self.assertEqual([c.args[0] for c in session.tap.call_args_list], ["START", "A", "A", "A", "B"])
        self.assertEqual(session.drive.call_count, 2)
        session.stage.assert_not_called()
