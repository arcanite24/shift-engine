"""Series report tests. Optional mounted checks read only the manifest and archived A1c saves."""
from __future__ import annotations

import copy
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fh2_series_report as report


def synthetic_save(index):
    garage = b"shift-garage 2\nlast 1\nselected 1\ncar 1 20 0.84 3 0 0\n"
    body = (f"shift-fh2-save 2\ncar Test_Car\ncredits {100 + index}\ndriver_xp {20 + index}\n"
            "wristband 1\nroad_trip 0 3 1 1 0 0 15 1\n")
    if 1 <= index <= 3:
        body += f'active_series 10102 {10 + index} {index} 2 "First Driver" 1 20 1 1 "Player" 0 16 2 0\n'
    if index == 4:
        body += "championships_done 10102\n"
    return body.encode() + f"garage {len(garage)}\n".encode() + garage


def fixture_probe(stages):
    rows = [{"event": "title-ready"}, {"event": "career-series-picker"}]
    for i, stage in enumerate(stages):
        point = [100 * i, 0, 50]
        grid = dict(shell_open=False, car="Test_Car", pos=point, sample_seq=i*2, qpc_ns=100*i+1)
        end = dict(grid, shell_open=True, sample_seq=i*2+1, qpc_ns=100*i+90)
        saved = dict(series="10102", credits=[str(101+i)], xp=[str(21+i)])
        if i < 3:
            saved.update(event="stage-saved", next_event_id=11+i, progress=i+1)
        else:
            saved.update(event="series-complete", events=[10, 11, 12, 13])
        rows.extend([dict(event="next-grid" if i else "grid-loaded", sample=grid),
                     dict(event="driving-stage", event_id=stage["event"], route=str(stage["route"]), laps=1),
                     dict(event="race-results", sample=end), saved])
    rows.append(dict(event="game-closed", returncode=0))
    return rows


class SeriesReportTests(unittest.TestCase):
    def test_recovery_needs_same_vehicle_on_both_sides(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "trace"
            car = dict(event="vehicle", race=1, slot=3, gate=2, t=1, qpc_ns=100, seq=1)
            reset = dict(event="recovery", race=1, slot=3, to=[1, 2, 3], t=1.02, qpc_ns=120, seq=2)
            after = dict(car, seq=3, t=1.1, qpc_ns=200, position=[1, 2, 3.5], wheels=[dict(tile=8, contact=1)])
            live = dict(recoveries=[reset])
            for end in (dict(after, slot=2), dict(after, t=1.01), dict(after, qpc_ns=119), after):
                path.write_bytes(b"".join((json.dumps(v) + "\n").encode() for v in (car, reset, end)))
                if end is after:
                    result, = report.recovery_windows(path, live)
                    self.assertEqual(result["next_offset_m"], 0.5)
                    self.assertEqual(result["next_support"], [8])
                else:
                    with self.assertRaises(ValueError):
                        report.recovery_windows(path, live)

    def test_exact_race_time_join_and_missing_samples(self):
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            path = directory / "collision.jsonl"
            pos = dict(x=0, y=0, z=0)
            first = dict(t=2, slot=3, **pos)
            fall = dict(bracket=dict(last_contact=dict(t=1, **pos)), first_below=dict(t=3, **pos))
            race = dict(race=1, route=4, length_m=50, first_loss_before_fall=first, opponents=[dict(slot=3, fall=fall)])
            baseline = dict(races=[race], source_sha256={})
            row = dict(event="vehicle", sample_qpc_ns=1, race=1, route=4, slot=3, gate=1, position=[3, 2, 4],
                       wheels=[dict(contact=True, layer="route", mesh=1, tile=2, triangle=4)])
            path.write_text("".join(json.dumps(dict(row, t=t)) + "\n" for t in [1.005, 2.000001, 3.01]))
            current = dict(races=[dict(race, length_m=50.002)], source_sha256={path.name: report.sha256(path)})
            with self.assertRaisesRegex(ValueError, "Changed route length"):
                report.compare_first_loss(baseline, dict(current, races=[dict(race, length_m=51)]), directory)
            result = report.compare_first_loss(baseline, current, directory)
            self.assertEqual(result["missing"], ["below_limit", "last_contact"])
            self.assertEqual(result["current"]["first_air"]["xz_offset_m"], 5)
            self.assertEqual(result["current"]["first_air"]["support"][0]["tile"], 2)
            path.write_bytes(b"")
            with self.assertRaisesRegex(ValueError, "Changed collision trace"):
                report.compare_first_loss(baseline, current, directory)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "test"
        self.stages = [dict(event=10+i, route=110+i, laps=1, closed=False, grid=[(100*i, 50)]) for i in range(4)]
        self.states = []
        for i in range(5):
            self.path.write_bytes(synthetic_save(i))
            self.states.append(report.save_state(self.path))
        self.probes = fixture_probe(self.stages)

    def test_truncated_duplicate_or_partial_save(self):
        good = synthetic_save(1)
        for raw in (good[:-1], good.replace(b"car Test_Car", b"car Twice\ncar Test_Car"),
                    good.replace(b"selected 1", b"selected 2"), good.replace(b"0 16 2 0", b"1 16 2 0"),
                    good.replace(b"0 16 2 0", b"0 16 1 0"), good.replace(b"0 16 2 0", b"0 16"),
                    good.replace(b"shift-fh2-save 2", b"shift-fh2-save 1")):
            self.path.write_bytes(raw)
            with self.assertRaises(ValueError):
                report.save_state(self.path)

    def test_progress_rejects_wrong_next_event_repeated_stage_or_early_completion(self):
        self.assertEqual(report.check_progress(self.stages, self.states), 10102)
        for mutate in (lambda states: states[1].update(active_series=[10102, 12, 1]),
                       lambda states: states[2].update(active_series=[10103, 12, 2]),
                       lambda states: states[2].update(championships_done=[10102]),
                       lambda states: states[4].update(championships_done=[]),
                       lambda states: states[0].update(championships_done=[10102]),
                       lambda states: states.pop()):
            bad = copy.deepcopy(self.states)
            mutate(bad)
            with self.assertRaises(ValueError):
                report.check_progress(self.stages, bad)
        with self.assertRaises(ValueError):
            report.check_progress([self.stages[0]] * 4, self.states)

    def test_delta_distinguishes_replacements_from_added_cars(self):
        after = dict(self.states[-1], garage={1: 22, 2: 90})
        delta = report.changes(self.states[0], after)
        self.assertEqual(delta["new_garage_cars"], [90])
        self.assertEqual(delta["replaced_garage_cars"], [{"slot": 1, "before": 20, "after": 22}])
        self.assertEqual(delta["championships_added"], [10102])
        self.assertEqual((delta["credits"], delta["driver_xp"]), (4, 4))

    def test_probe_results_grid_and_credits(self):
        raw = b"".join(json.dumps(r).encode() + b"\n" for r in self.probes)
        self.path.write_bytes(raw)
        rows = report.probe_records(self.path)
        self.assertEqual(len(report.check_probe(rows, self.stages, self.states, 10102)), 8)
        for data in (b"", raw[:-1], raw.replace(b'"returncode": 0', b'"returncode": 1')):
            self.path.write_bytes(data)
            with self.assertRaises(ValueError):
                report.probe_records(self.path)
        for mutate in (lambda rows: rows[2]["sample"].update(pos=[100, 0, 50]),
                       lambda rows: rows[3].update(laps=2),
                       lambda rows: rows[4]["sample"].update(car="Different_Car"),
                       lambda rows: rows[5].update(credits=["800"]),
                       lambda rows: rows.pop(4),
                       lambda rows: rows[-2].update(events=[10, 11, 12])):
            bad = copy.deepcopy(rows)
            mutate(bad)
            with self.assertRaises(ValueError):
                report.check_probe(bad, self.stages, self.states, 10102)

    def test_player_trace_join(self):
        samples = report.check_probe(self.probes, self.stages, self.states, 10102)
        lines = [json.dumps(row).encode() + b"\n" for row in samples.values()]
        self.path.write_bytes(b"".join(lines))
        report.check_telemetry(self.path, samples)
        self.path.write_bytes(b"".join(lines[1:]))
        with self.assertRaises(ValueError):
            report.check_telemetry(self.path, samples)
        data = b"race,kind,slot,qpc_ns,finished,rank\n" + b"".join(
            f"{i+1},state,0,{i*100+50},1,2\n".encode() for i in range(4))
        self.path.write_bytes(data)
        self.assertEqual(len(report.check_finishes(self.path, samples, self.states)), 4)
        for bad in (data.replace(b",50,", b",150,"), data.replace(b",1,2\n", b",1,1\n"), data[:-20]):
            self.path.write_bytes(bad)
            with self.assertRaises((ValueError, TypeError)):
                report.check_finishes(self.path, samples, self.states)

    def test_runtime_lap_count_is_not_just_the_probe_claim(self):
        lines = [f"[FH2] championship-route: source=championship_owt route={s['route']} pts=14 "
                 "len=250.1m closed=0 laps=1 cars=2\n" for s in self.stages]
        self.path.write_text("".join(lines))
        report.check_stage_log(self.path, self.stages, self.states)
        self.path.write_text("".join(lines).replace("laps=1", "laps=2"))
        with self.assertRaises(ValueError):
            report.check_stage_log(self.path, self.stages, self.states)


@unittest.skipUnless(os.getenv("SHIFT_FH2_SERIES_AUDIT") == "1", "requires private A1c and series manifest")
class MountedAudit(unittest.TestCase):
    def test_earned_inputs_and_historical_deltas(self):
        root = report.drive_series.ROOT
        profile = report.drive_series.PROFILE
        archive = root / ".local/a1c/series"
        # The only file used from the current series is the preflight manifest.
        manifest = Path(os.getenv("SHIFT_SERIES_PREFLIGHT", root / ".local/tooling/series/inputs.json"))
        inputs = report.parse_json(manifest.read_bytes())
        carview = root / ".local/tooling/race-bin/carview.exe"
        mount = report.fh2_inspect.Mount(os.environ["SHIFT_FH2_ISO"], os.environ["SHIFT_FH2_TU"],
                                        os.getenv("SHIFT_RE_TOOL", report.collision.TOOL))
        stages = report.verify_inputs(inputs, profile, mount, carview)
        self.assertEqual([s["route"] for s in stages], [243, 2264, 4151, 4251])
        with self.assertRaisesRegex(ValueError, "profile or executable"):
            report.verify_inputs(dict(inputs, carview_sha256="0"*64), profile, mount, carview)
        mismatched = copy.deepcopy(inputs)
        mismatched["inputs"]["media/db/gamedb.slt"]["winner"]["layer"] = "base_disc"
        with self.assertRaisesRegex(ValueError, "mismatched inputs"):
            report.verify_inputs(mismatched, profile, mount, carview)
        states = [report.save_state(profile / report.drive_series.SAVE)] + [
            report.save_state(archive / f"after-{s['route']}.txt") for s in stages]
        report.check_stage_log(archive / "stdout.log", stages, states)
        championship = report.check_progress(stages, states)
        self.assertEqual(championship, 10109)
        with mount.database() as db:
            rows = report.event_evidence(db, stages, states, championship)
            bad = copy.deepcopy(states)
            bad[1]["car_id"] = 1
            with self.assertRaisesRegex(ValueError, "selected car"):
                report.event_evidence(db, stages, bad, championship)
        self.assertTrue(all(row["shift_division_match"] for row in rows))
        self.assertTrue(all(row["predicates"]["campaign_bucket_match"] is False for row in rows))
        self.assertEqual([r["persisted_delta"]["credits"] for r in rows], [5250, 5350, 6750, 16850])
        self.assertEqual([r["persisted_delta"]["driver_xp"] for r in rows], [950, 1087, 1000, 3087])
        total = report.changes(states[0], states[-1])
        self.assertEqual((total["credits"], total["driver_xp"], total["wristband"]), (34200, 6124, 1))
        self.assertEqual(total["new_garage_cars"], [])
        with self.assertRaisesRegex(ValueError, "race windows|QPC anchors"):
            report.check_finishes(archive / "ai.csv", {i: {"qpc_ns": i} for i in range(8)}, states)


if __name__ == "__main__":
    unittest.main()
