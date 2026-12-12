import copy
import unittest

from series_observations import candidates, contact_gap


def tick(step, offset, base):
    cars = []
    for slot in range(2):
        probes = dict(wheel_tests=[1] * 4, wheel_accepted=[1] * 4, last_slot=[1] * 4,
                      checkpoints=None, placements=0, ai=None)
        if slot:
            probes["ai"] = dict(checks=1, fall_branch=0, requests=0, waypoint_branch=0,
                                distance_branch=0, slow_branch=0, inverted_branch=0)
        cars.append(dict(slot=slot, id=base + slot, is_player=slot == 0, probes=probes, path_word=0,
                         light_byte=0, step_branch="full", pos_local=[10 * slot + offset, 1, 0],
                         vel=[0, 0, 0], wheel_contact=[1] * 4))
    return dict(mode=2, vehicles=cars, car_count=2, qpc_ns=step, step=step)


class SeriesObservations(unittest.TestCase):
    def setUp(self):
        self.rows = [tick(1, 0, 3), tick(2, 0, 3), tick(3, 10, 3), tick(4, 0, 5), tick(5, 2, 5)]
        self.grid = {"a": [0, 0, 0], "b": [10, 0, 0]}
        self.gates = {"gate": [20, 0, 0]}

    def test_open_and_grid_are_both_necessary(self):
        self.assertFalse(candidates(self.rows, {"other"}, "race", self.grid, self.gates))
        self.assertFalse(candidates(self.rows[2:3], {"race"}, "race", self.grid, self.gates))
        actual = candidates(self.rows, {"race"}, "race", self.grid, self.gates)
        self.assertEqual([(r["start_step"], r["last_step"]) for r in actual], [(1, 3), (4, 5)])
        self.assertEqual(actual[0]["recovery"]["checks"], 3)

    def test_missing_observation(self):
        rows = copy.deepcopy(self.rows)
        del rows[1]["vehicles"][1]["probes"]
        with self.assertRaisesRegex(ValueError, "Missing wheel probes"):
            candidates(rows, {"race"}, "race", self.grid, self.gates)

    def test_zero_window_can_close_without_reset(self):
        car = self.rows[1]["vehicles"][1]
        car.update(wheel_contact=[0] * 4, step_branch="skip", path_word=1)
        car["probes"].update(wheel_accepted=[0] * 4, last_slot=[-1] * 4)
        result = contact_gap(self.rows[:3], car["id"], 2)
        self.assertEqual((result["first_step"], result["length"], result["recontact_step"]), (2, 1, 3))
        self.assertEqual((result["accepted"], result["requests"], result["placements"]), (0, 0, 0))
        self.assertEqual(result["branches"], ["skip"])
        self.assertIsNone(contact_gap(self.rows[:2], car["id"], 2)["recontact_step"])
        car["probes"]["placements"] = 1
        self.assertEqual(contact_gap(self.rows[:3], car["id"], 2)["placements"], 1)

    def test_spatial_reference_uses_same_start_and_separates_wraps(self):
        rows = self.rows[:3]
        for wrap, row in zip([0, 0, 1], rows):
            car = row["vehicles"][1]
            car["probes"]["checkpoints"] = dict(wraps=wrap, count=11, cursor=2)
            car.update(path_word=1, step_branch="skip")
        class Grid:
            def cell(self, x, z):
                return int(x > 15)
        ref = dict(grid="b", shift=dict(baseline=dict(first_air=dict(x=19, y=0, z=0, ground=dict(cell=1)))))
        result, = candidates(rows, {"race"}, "race", self.grid, self.gates, reference=ref, lattice=Grid())
        samples = result["near_native_loss"]["nearest_by_wrap"]
        self.assertEqual([r["xz_offset_m"] for r in samples], [9, 1])
        self.assertEqual(result["ai"]["b"]["support_by_branch"]["skip"]["accepts"], 12)
        visit, = result["near_native_loss"]["visits"]
        self.assertEqual((visit["first_step"], visit["last_step"], visit["no_contact_samples"]), (3, 3, 0))
        ref["grid"] = "a"
        with self.assertRaises(ValueError):
            candidates(rows, {"race"}, "race", self.grid, self.gates, reference=ref)
