import copy
import json
from pathlib import Path
import tempfile
import unittest
from types import SimpleNamespace

import vehicle_evidence as v
import compare_vehicle_evidence as pair


def car(uid, x):
    return dict(id=uid, slot=uid - 1, is_player=uid == 1, path_word=0, light_byte=0, step_branch="full",
                wheel_contact=[1] * 4, pos_local=[x, 0, 0], vel=[0, 0, 0])


class VehicleEvidence(unittest.TestCase):
    def setUp(self):
        self.grid = {"a": [0, 0, 0], "b": [10, 0, 0]}
        self.gates = {"cp": [20, 0, 0]}
        row = dict(mode=1, car_count=2, vehicles=[car(1, 0), car(2, 10)])
        self.rows = [dict(copy.deepcopy(row), step=i, qpc_ns=i * 100, event="sim_tick", sample_seq=i - 1)
                     for i in range(1, 4)]
        self.rows[1]["vehicles"][1].update(step_branch="skip", path_word=1, wheel_contact=[0] * 4,
                                           pos_local=[30, 0, 0])

    def test_reordered_slots_and_contact_without_a_fall(self):
        self.rows[1]["vehicles"].reverse()
        for i, c in enumerate(self.rows[1]["vehicles"]):
            c["slot"] = i
        d = v.analyze(self.rows, self.grid, self.gates)["vehicles"][2]
        self.assertEqual([t["to_branch"] for t in d["transitions"]], ["skip", "full"])
        self.assertEqual(d["first_loss"]["step"], 2)
        self.assertEqual(d["first_loss"]["recontact_step"], 3)
        self.assertEqual(d["min_y"], 0)
        self.assertEqual(d["travel_xz_m"], 40)

    def test_invalid_fields(self):
        for change in ({"wheel_contact": [56, 0, 128, 0]}, {"pos_local": [0, float("nan"), 0]}, {"id": 1},
                       {"is_player": True}, {"step_branch": "full"}, {"id": 9}):
            rows = copy.deepcopy(self.rows)
            rows[1]["vehicles"][1].update(change)
            with self.assertRaises(ValueError):
                v.analyze(rows, self.grid, self.gates)

    def test_ambiguous_grid(self):
        with self.assertRaises(ValueError):
            v.find_grid(self.rows, {"one": [0, 0, 0], "two": [0, 0, 0]})

    def test_settled_grid_join(self):
        field = {0: [dict(x=10, y=0, z=0.5)], 1: [dict(x=0, y=1, z=0)]}
        self.assertEqual(pair.bind(field, self.grid), {"a": 1, "b": 0})
        for x in (0, 5, 8):
            field[0][0]["x"] = x
            with self.assertRaises(ValueError):
                pair.bind(field, self.grid)

    def test_no_nearest_player_extrapolation(self):
        hit = dict(tile=2, contact=True)
        before = dict(t=1, wheels=[hit] * 4)
        after = dict(t=1.1, gate=1, lap=1, sample_qpc_ns=200, position=[0, 1, 2],
                     wheels=[dict(attempted=True, hit=False)] * 4)
        event = pair.shift_loss(dict(before=before, after=after, active_meshes={}), [], {1: [0, 0, 0]})
        self.assertIsNone(event["gap_m"])
        self.assertIsNone(event["next_contact_s"])
        self.assertEqual(event["prior_support"], [2] * 4)

    def test_wheel_windows_are_distinct_from_call_count(self):
        sample = dict(wheel_tests=[2, 1, 0, 0], wheel_accepted=[2, 1, 0, 0], last_slot=[3, -1, -1, -1],
                      placements=0, ai=None, checkpoints=None)
        state = {}
        v.accumulate_probes(state, sample, 1)
        self.assertEqual(state["probes"]["accepted"], 3)
        self.assertEqual(state["probes"]["accepted_windows"], 2)
        self.assertEqual(state["probes"]["unresolved_windows"], 1)
        with self.assertRaises(ValueError):
            v.accumulate_probes(state, dict(sample, last_slot=[3, -1, -1, 3]), 2)

    def test_selection_is_not_residency(self):
        with tempfile.TemporaryDirectory() as temp:
            p = Path(temp) / "fiz"
            record = dict(event="fiz", grid_key=5, index=2, tile_key=7, payload_size=128)
            records = {5: SimpleNamespace(tile=7, block=128)}
            def write(actions):
                p.write_text("".join(json.dumps(dict(record, qpc_ns=i + 1, action=op, state=state)) + "\n"
                                     for i, (op, state) in enumerate(actions)))
            write([("acquire", 0), ("submit", 0)])
            self.assertEqual(v.residency(p, records)["verified_slots"], 0)
            write([("commit", 3), ("evict", 0)])
            self.assertEqual(v.residency(p, records)["slot_tiles"], {2: 7})
            self.assertEqual(v.residency(p, records)["remaining_observed_slots"], 0)
            for invalid in ([("commit", 1)], [("evict", 3)], [("evict", 0)], [("commit", 3)] * 2):
                write(invalid)
                with self.assertRaises(ValueError):
                    v.residency(p, records)
            for active in (True, False):
                write([("commit", 3)] if active else [("commit", 3), ("evict", 0)])
                with p.open("a") as f:
                    print(json.dumps(dict(event="sim_tick", qpc_ns=3,
                                          vehicles=[dict(probes=dict(last_slot=[2, -1, -1, -1]))])), file=f)
                if active:
                    self.assertEqual(v.residency(p, records)["supported_windows"], 1)
                else:
                    with self.assertRaisesRegex(ValueError, "lifetime"):
                        v.residency(p, records)

    def test_actual_accept_time_survives_intervening_eviction(self):
        records = {5: SimpleNamespace(tile=7, block=128)}
        event = dict(event="fiz", grid_key=5, index=2, tile_key=7, payload_size=128)
        commit = dict(event, action="commit", qpc_ns=10, state=3)
        evict = dict(event, action="evict", qpc_ns=30, state=0)
        with tempfile.TemporaryDirectory() as temp:
            p = Path(temp) / "trace"
            for when in (9, 20, 33, 45):
                probes = dict(last_slot=[2, -1, -1, -1], wheel_accepted=[1, 0, 0, 0],
                              last_accept_qpc_ns=[when, 0, 0, 0])
                tick = dict(event="sim_tick", qpc_ns=28, probes_until_qpc_ns=40, vehicles=[dict(probes=probes)])
                p.write_text("".join(json.dumps(r) + "\n" for r in (commit, evict, tick)))
                if when == 20:
                    result = v.residency(p, records, watch_cell=5)
                    self.assertEqual(result["timed_windows"], 1)
                    self.assertEqual([e["action"] for e in result["watched"]], ["commit", "evict"])
                    self.assertFalse(v.residency(p, records, watch_cell=6)["watched"])
                else:
                    with self.assertRaises(ValueError):
                        v.residency(p, records)

    def test_read_and_reject_truncation_or_holes(self):
        with tempfile.TemporaryDirectory() as temp:
            p = Path(temp) / "trace"
            payload = "".join(json.dumps(r) + "\n" for r in self.rows)
            p.write_text(payload)
            self.assertEqual(v.read_samples(p)[0], self.rows)
            for invalid in (payload[:-1], payload.replace('"sample_seq": 1', '"sample_seq": 2')):
                p.write_text(invalid)
                with self.assertRaises(ValueError):
                    v.read_samples(p)
