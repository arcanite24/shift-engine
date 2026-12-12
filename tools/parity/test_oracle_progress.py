from pathlib import Path
import tempfile
import unittest

import oracle_progress as audit
import oracle_session as session


def sample(seq, event=2, career=0, rewards=0):
    return dict(step=seq + 100, sample_seq=seq, qpc_ns=seq + 10, credits=500, car_count=8,
                career=dict(status="sampled", car_bucket=4, event_id=event, race_id=3, place=career),
                race_rewards=dict(status="sampled", event_id=event, race_id=3, place=rewards), vehicles=[])


class CareerSession(unittest.TestCase):
    def test_chain_verifies_owt_and_private_saves(self):
        stages, runs, inputs = [], [], {}
        for event in (1, 2):
            keys = ["media/db/gamedb.slt", f"media/aiopenworld.zip!anthem/ribbon_00/route{event}.owt"]
            inputs.update({k: dict(sha256=k, winner=dict(layer="disc")) for k in keys})
            obs = dict(trace_sha256=str(event), career=dict(corroborated_place=True))
            stages.append(dict(grid_observations=[obs], route=event, event=event))
            request = dict(request=f"drive race {event} 88 300",
                           inputs={k: dict(sha256=k, layer="disc") for k in keys})
            runs.append(dict(sha256=str(event), controller=dict(seed_sha256=str(event - 1),
                              saved_sha256=str(event), requests=[request])))
        audit.verify_chain(runs, stages, inputs)
        with self.assertRaisesRegex(ValueError, "Discontinuous"):
            audit.verify_chain(runs[::-1], stages, inputs)
        with self.assertRaisesRegex(ValueError, "unique result"):
            audit.verify_chain(runs[:1], stages, inputs)
        request["inputs"][keys[1]]["layer"] = "title_update"
        with self.assertRaisesRegex(ValueError, "differ"):
            audit.verify_chain(runs, stages, inputs)

    def test_components_must_agree(self):
        rows = [sample(0), sample(1, career=5), sample(2, career=5, rewards=5), sample(3, event=4)]
        report = audit.progress(rows[:2], rows, 2, 3)
        self.assertEqual(report["place_observed"], 5)
        self.assertTrue(report["corroborated_place"])
        self.assertEqual(len(report["transitions"]), 3)
        self.assertFalse(audit.progress(rows[:2], rows[:2], 2, 3)["corroborated_place"])
        rows[2]["race_rewards"]["place"] = 4
        with self.assertRaisesRegex(ValueError, "Conflicting"):
            audit.progress(rows[:2], rows, 2, 3)
        rows[1]["race_rewards"]["event_id"] = 9
        with self.assertRaisesRegex(ValueError, "identity changed"):
            audit.progress(rows[:2], rows, 2, 3)
        with self.assertRaisesRegex(ValueError, "disagree"):
            audit.progress(rows[:1], rows, 2, 4)

    def test_credit_timing_and_missing_balance(self):
        rows = [sample(0), sample(1), sample(2, career=3, rewards=3)]
        rows[1]["credits"] = 600
        rows[2]["credits"] = 990
        result = audit.progress(rows, rows, 2, 3)["credits"]
        self.assertEqual(result["before_place_delta"], 100)
        self.assertEqual(result["from_place_delta"], 390)
        self.assertEqual(result["first_place_step"], 102)
        self.assertEqual(result["changes"], [dict(step=101, delta=100), dict(step=102, delta=390)])
        rows[1]["credits"] = -1
        self.assertIsNone(audit.progress(rows, rows, 2, 3)["credits"])

    def test_private_copy_and_no_overwrite(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, dst = Path(tmp) / "seed", Path(tmp) / "copy"
            f = Path("5555555555555555/ForzaProfile/PlayerDatabase")
            (src / f).parent.mkdir(parents=True)
            (src / f).write_bytes(b"unaltered")
            with self.assertRaises(ValueError):
                session.clone_profile(src, src / "run", "x")
            before = session.clone_profile(src, dst, "x")
            (dst / f).write_bytes(b"played")
            self.assertEqual(session.profile_files(src), before)
            with self.assertRaises(FileExistsError):
                session.clone_profile(src, dst, "x")
            self.assertEqual((dst / f).read_bytes(), b"played")

    def test_inputs(self):
        self.assertEqual(session.sequence("rt=231+lx=-4000:1.2 A -:2")[0],
                         ({"rt": 231, "lx": -4000}, 1.2))
        for line in ("rt=256", "lt=-2", "ry=-40000", "LX=3+lx=2", "START:nan", "A:0", "inject=0"):
            with self.assertRaises(ValueError):
                session.sequence(line)
