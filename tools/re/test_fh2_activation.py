"""Run mounted checks when SHIFT_FH2_ISO and SHIFT_FH2_TU are configured."""
from pathlib import Path
import os
import sys
import unittest
from unittest.mock import Mock, call
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fh2_activation as activation

OBJECT = '<Obj GameplayID="Entry"><Pos x="-10" y="5" z="4.5"/></Obj>'
ACTIVITY = """<Activity type="ActivityCareerEventActivation" name="e51">
<StateGroup><Behaviour id="CLoadIntoCareerRace" event_id="e51"/>
<Behaviour id="CPlaceCarAtObject" object_name="e51_NODE"/></StateGroup>
<TriggerZone object="entry" radius="21.5" maxMPH="40"/></Activity>"""


class SyntheticTests(unittest.TestCase):
    def run_fixture(self, objects=OBJECT, activities=ACTIVITY):
        mount = Mock()
        mount.xml.side_effect = [ET.fromstring(f"<GameObjs>{objects}</GameObjs>"),
                                 ET.fromstring(f"<ActivityManager>{activities}</ActivityManager>")]
        result = activation.activations(mount)
        self.assertEqual(mount.xml.call_args_list, [
            call("media/tracks/anthem/ribbon_00/gameobjs.xml"),
            call("media/gamemodes.zip", "anthem/career_event_activations.xml"),
        ])
        return result

    def test_exact_trigger_reference_and_authored_limits(self):
        other = '<Obj GameplayID="e51_NODE"><Pos x="300" y="0" z="500"/></Obj>'
        result = self.run_fixture(other + OBJECT, ACTIVITY + '<Activity type="Other" name="e52"/>')
        self.assertEqual(result, {51: {"position": [-10, 5, 4.5], "radius": 21.5, "max_mph": 40}})

    def test_missing_duplicate_or_nonfinite_position(self):
        for invalid in ("", OBJECT * 2, OBJECT.replace('x="-10"', ''), OBJECT.replace("-10", "NaN")):
            with self.assertRaises(ValueError):
                self.run_fixture(objects=invalid)

    def test_inconsistent_activities_fail(self):
        for invalid in ("", ACTIVITY * 2, ACTIVITY.replace("TriggerZone", "Other"),
                        ACTIVITY.replace("e51", "x51"), ACTIVITY.replace('event_id="e51"', 'event_id="e52"'),
                        ACTIVITY.replace("21.5", "0"), ACTIVITY.replace("40", "inf")):
            with self.assertRaises(ValueError):
                self.run_fixture(activities=invalid)


@unittest.skipUnless(os.getenv("SHIFT_FH2_ISO") and os.getenv("SHIFT_FH2_TU"), "requires the supplied disc and TU2")
class MountedTests(unittest.TestCase):
    def test_solo_zones_and_first_four_starts(self):
        mount = activation.Mount(os.environ["SHIFT_FH2_ISO"], os.environ["SHIFT_FH2_TU"],
                                 os.getenv("SHIFT_RE_TOOL", "build/apps/re-tool/shift-re-tool.exe"))
        zones = activation.activations(mount)
        self.assertEqual(len(zones), 53)
        expected = {217: [9495.605469, 154.071701, -6045],
                    240: [10498.589844, 175.227493, -5757.214844],
                    223: [9065.166992, 151.742294, -4967.861816],
                    5: [8826.886719, 105.981903, -6567.996094]}
        for event, position in expected.items():
            self.assertEqual(zones[event], dict(position=position, radius=30, max_mph=150))
        with mount.database() as db:
            rows = db.execute("""SELECT d.EventId FROM DestinationEvents d
                                JOIN RoadTripEventTypes t ON t.Id=d.RoadTripEventType
                                WHERE t.Name != 'Heats'""").fetchall()
            self.assertEqual(set(zones), {row[0] for row in rows})
        self.assertNotIn(208, zones)


if __name__ == "__main__":
    unittest.main()
