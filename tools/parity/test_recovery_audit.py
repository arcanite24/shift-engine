import unittest
import xml.etree.ElementTree as ET
from unittest.mock import Mock

from recovery_audit import Driver, settings


LIMITS = dict(ResetIfGoingThisSlow_Speed_mpers=3, ResetIfGoingThisSlow_MinTime=5, ResetIfFellThisLow=-10)


def car(placements=0, **updates):
    ai = dict(checks=1, requests=0, latch=0, pending=0, waypoint_branch=0, slow_branch=0, distance_branch=0,
              inverted_branch=0, fall_branch=0)
    return dict(vel=[0, 0, 0], pos_local=[0, -12, 1], probes=dict(placements=placements, ai={**ai, **updates}))


class RecoveryAudit(unittest.TestCase):
    def test_coherent_lifetime(self):
        driver = Driver(LIMITS)
        driver.observe(5, .1, car(latch=1, fall_branch=1))
        driver.observe(6, .1, car(pending=1, requests=1))
        driver.observe(7, .1, car(1))
        self.assertEqual(driver.matches, [dict(branch_step=5, reasons=["fall_branch"], request_step=6,
                                               placement_return_step=7)])
        driver.observe(8, .1, car(1))
        self.assertEqual(len(driver.matches), 1)

    def test_below_height_and_cancelled_requests_do_not_prove_recovery(self):
        for interruption in [car(checks=0), dict(probes=dict(ai=None, placements=0))]:
            driver = Driver(LIMITS)
            driver.observe(1, .1, car(latch=1, slow_branch=1))
            driver.observe(2, .1, car(requests=1, pending=1))
            driver.observe(3, .1, interruption)
            driver.observe(4, .1, car(1))
            self.assertFalse(driver.matches)
            self.assertEqual(driver.stats["below_height"], 3)
            self.assertAlmostEqual(driver.longest, .2)
        with self.assertRaises(ValueError):
            Driver(LIMITS).observe(1, .1, car(latch=2))

    def test_do_not_choose_a_profile_by_guessing(self):
        mount = Mock()
        root = ET.Element("Root")
        mount.xml.return_value = root
        for name in ("first", "second"):
            parent = ET.SubElement(root, "Settings", name=name)
            params = ET.SubElement(ET.SubElement(parent, "Batch"), "MetaAIDriver")
            ET.SubElement(params, "ResetParameters", {k: str(v) for k, v in LIMITS.items()})
        self.assertEqual(len(settings(mount)), 2)
        params[0].set("ResetIfFellThisLow", "-1000")
        with self.assertRaisesRegex(ValueError, "disagree"):
            settings(mount)
