"""Regression tests for the incident report, independent of disc access."""

import unittest

from incidents import analyze


class RaceIncidentTests(unittest.TestCase):
    settings = dict(body_mps=10, pair_mps=11, slow_mps=3, slow_s=25, fell_y=-50)

    @staticmethod
    def state(slot, t, **overrides):
        return dict(slot=slot, race=1, kind="state", t=t, peer=-1, gate=0, lap=1, missed=0, finished=0,
                    rank=1, distance_m=0, speed_mps=0, yaw_rate=0, x=0, y=0, z=0, wheels=4, gates=11, length_m=5300) | overrides

    def test_pair_overlap_and_impulse(self):
        overlap = dict(slot=1, kind="pair", peer=2, closing_mps=0, impulse_ns=0, t=1.)
        impact = dict(overlap, closing_mps=6, impulse_ns=200)
        rows = [overlap, dict(impact, t=1.00833), dict(impact, t=1.01667, closing_mps=11),
                dict(impact, t=1.03333), dict(overlap, t=1.5), dict(impact, t=1.75, slot=0)]
        result = analyze(rows + [self.state(i, 2) for i in range(3)], self.settings)
        self.assertEqual(result["ai_pairs"], dict(impacts_n=2, above_band_n=1, max_closing_mps=11))
        self.assertEqual(result["player_pairs"]["impacts_n"], 1)
        self.assertEqual([d["impacts_n"] for d in result["drivers"]], [1, 2, 3])
        self.assertEqual(len(result["impacts"]), 3)

    def test_contact_miss_and_fall_are_distinct(self):
        body = dict(slot=1, kind="body", peer=-1, closing_mps=10, t=1.)
        rows = [self.state(1, 0), body, dict(body, closing_mps=0, t=2.),
                self.state(1, 4, missed=1, x=3, z=4), self.state(1, 25, missed=1, y=-60, wheels=0),
                self.state(0, 25, finished=1), self.state(1, 26, finished=1), dict(body, t=26.)]
        result = analyze(rows, self.settings)
        self.assertEqual(result["ai_body"]["above_band_n"], 1)
        self.assertEqual(result["ai_body"]["impacts_n"], 1)
        self.assertEqual(result["ai_fell"], 1)
        self.assertEqual(result["drivers"][1]["fall_context"]["player_separation_m"], 5)
        self.assertEqual(result["drivers"][1]["fall_context"]["last_wheel_contact"]["t"], 4)
        self.assertEqual(result["ai_slow"], 1)
        self.assertEqual(result["ai_miss_onsets"], 1)
        self.assertEqual(result["ai_finished"], 0)
        self.assertTrue(result["player_finished"])

    def test_finish_boundary_keeps_all_pair_totals(self):
        event = dict(slot=1, kind="pair", peer=2, closing_mps=12, impulse_ns=200)
        rows = [self.state(1, 1, finished=1), self.state(2, 2, finished=1), self.state(0, 4, finished=1)]
        result = analyze(rows + [dict(event, t=t) for t in (1, 1.5, 3)], self.settings)
        self.assertEqual(result["ai_pairs"]["impacts_n"], 3)
        for group in ("ai_pairs_racing", "ai_pairs_mixed", "ai_pairs_after_finish"):
            self.assertEqual(result[group]["above_band_n"], 1)


if __name__ == "__main__":
    unittest.main()
