"""No processes, game media or real profiles. Test actual capture records and scorecard validation."""
from __future__ import annotations

import argparse
import copy
import importlib.util
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import live_evidence as proof
import scorecard
from xpad_inputs import expand_xpad_schedule, parse_json


def load(name):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).with_name(name + ".py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


trace = load("diff-trace")
capture = load("compare-live-session")


def fixture(path: Path, content=b"test"):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(content)
    return path


def catalog(base, layer):
    files = [{"path": p.relative_to(base).as_posix(), "sha256": proof.file_digest(p)}
             for p in base.rglob("*") if p.is_file()]
    fixture(base.parent / f"{layer}-catalog.json", json.dumps({
        "title_id": "4D530AA4", "media_id": "54FD9324", "version": "0.0.0.9",
        "files": files, "file_count": len(files)}).encode())


def clock(zero, tl):
    return {"timeline_zero_qpc_ns": zero, "first_frame_qpc_ns": zero - 10, "exit_code": 0,
            "pad_writes": [{"qpc_ns": zero + round(t * 1e9), "state": state}
                           for t, state in expand_xpad_schedule(tl["events"])]}


def samples(tl, zero, state):
    return [dict(state, sample_seq=i, qpc_ns=zero + round(cp["t_s"] * 1e9) + offset)
            for i, (cp, offset) in enumerate((c, j) for c in tl["checkpoints"] for j in (-10**7, 10**7))]


def write_trace(path, rows):
    return fixture(path, b"".join(json.dumps(r).encode() + b"\n" for r in rows))


def analyze(root, tl, oracle=None, shift=None, **kw):
    if oracle is None:
        oracle = samples(tl, 10**10, {"event": "sim_tick", "mode": -1, "t_ms": 12345})
    if shift is None:
        shift = samples(tl, 9 * 10**10, {"screen": "menu", "t_s": 0.1})
    kw.setdefault("oracle_timeline_zero_qpc_ns", 10**10)
    kw.setdefault("shift_timeline_zero_qpc_ns", 9 * 10**10)
    return trace.analyze_traces(write_trace(root / "oracle.jsonl", oracle),
                                write_trace(root / "shift.jsonl", shift), tl["checkpoints"], **kw)


class LiveGateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.root = root = Path(tmp.name)
        shutil.copytree(proof.ROOT / "config/parity", root / "config/parity")
        shutil.copy(proof.ROOT / "config/parity-guardrails.json", root / "config")
        ap = argparse.ArgumentParser()
        proof.add_paths(ap, root)
        cls.args = args = ap.parse_args([])
        cls.inputs = [
            fixture(args.carview), fixture(args.oracle_bin_dir / "lavender_shift.exe"),
            fixture(args.oracle_bin_dir / "xinput1_4.dll"),
            fixture(args.disc_dir / "default.xex"), fixture(args.disc_dir / "media/db/gamedb.slt"),
            fixture(args.update_dir / "default.xexp"), fixture(args.update_dir / "media.zip"),
            fixture(args.seeds_dir / "freeroam/shift_state/games/fh2/saves/default/fh2_save.txt"),
            fixture(args.seeds_dir / "freeroam/B13EBABEBABEBABE/4D530AA4/00000001/ForzaProfile/ForzaProfile"),
            fixture(args.seeds_dir / "freeroam/B13EBABEBABEBABE/4D530AA4/00000001/ForzaProfile/PlayerDatabase"),
        ]
        catalog(args.disc_dir, "disc")
        catalog(args.update_dir, "update")
        build = proof.build_identity(args)
        with patch.object(capture, "ROOT", root):
            for key, (path, tl) in proof.configured(root).items():
                seed = proof.seed_identity(args.seeds_dir, tl["seed"])
                report = {
                    "manifest": proof.manifest(path, tl, seed, build),
                    "oracle_run": clock(10**10, tl), "shift_run": clock(9 * 10**10, tl),
                    "trace_diff": analyze(root, tl),
                    "slice_id": key, "title": key, "generated_utc": "test",
                    "strict_parity_passed": True, "smoke_passed": True, "hard_fails": [], "gate_failures": [],
                    "visual_summary": {"mean_ssim": 0.8, "mean_ms_ssim": 0.75, "mean_delta_e00": 10},
                    "audio": {"pair": {"lufs_delta_db": 3, "envelope_corr": 0.7, "max_oct_band_delta_db": 6}},
                    "checkpoints": [{"id": cp["id"], "metrics": {"ms_ssim": 0.75, "mean_delta_e00": 10}}
                                    for cp in tl["checkpoints"]],
                }
                out = capture.record_slice_result("fh2", report, args)
        cls.good = parse_json(out.read_bytes())
        cls.key = next(iter(cls.good["slices"]))

    def verify(self, doc):
        return proof.validate_live(doc, self.args, self.root)

    def test_full_positive_and_not_cached(self):
        doc = dict(self.good, slices_passed=0, pass_rate_pct=0)
        result = self.verify(doc)
        self.assertTrue(result["valid"], result)
        self.assertEqual(result["slices_passed"], 7)
        self.assertTrue(self.good["valid"], self.good["errors"])

    def test_empty_missing_legacy_spoofed_coverage(self):
        absent = copy.deepcopy(self.good)
        del absent["slices"][self.key]
        extra = copy.deepcopy(self.good)
        extra["slices"]["other"] = extra["slices"][self.key]
        for doc in (None, {}, dict(self.good, schema_version=1), dict(self.good, game="fh1"),
                    dict(self.good, slices={}), absent, extra, {"pass_rate_pct": 100, "slices_total": 7}):
            self.assertFalse(self.verify(doc)["valid"])
        self.assertEqual(self.verify(absent)["slices_passed"], 6)

    def test_raw_floors_flags_and_completeness(self):
        doc = copy.deepcopy(self.good)
        row = doc["slices"][self.key]
        changes = {
            "mean_ms_ssim": 0.749999, "mean_delta_e00": 10.000001, "audio_lufs_delta_db": 3.01,
            "audio_envelope_corr": 0.699999, "audio_max_oct_band_delta_db": 6.001,
            "strict_parity_passed": False, "passed": False, "hard_fails": ["failure"],
            "gate_failures": ["failure"],
        }
        for key, bad in changes.items():
            with self.subTest(metric=key):
                old = row.pop(key)
                self.assertFalse(scorecard._slice_strict_passed(row, proof.FLOORS))
                for value in (None, bad, float("inf"), float("nan"), str(old), 1 if old is True else True):
                    row[key] = value
                    self.assertFalse(scorecard._slice_strict_passed(row, proof.FLOORS))
                row[key] = bad
                self.assertFalse(self.verify(doc)["valid"])
                row[key] = old

    def test_catalog_and_stale_inputs(self):
        path, _ = proof.configured(self.root)[self.key]
        for f in [*self.inputs, path]:
            with self.subTest(file=f.name):
                content = f.read_bytes()
                try:
                    f.write_bytes(content + b" ")
                    self.assertFalse(self.verify(self.good)["valid"])
                    f.unlink()
                    self.assertFalse(self.verify(self.good)["valid"])
                finally:
                    f.write_bytes(content)

    def test_inconsistent_evidence(self):
        for mutate in (
            lambda r: r["manifest"]["build"].update(carview_sha256="f" * 64),
            lambda r: r["manifest"]["seed"].update(id="other"),
            lambda r: r["trace"]["brackets"].pop(),
            lambda r: r["trace"]["brackets"][0]["oracle"].__setitem__(0, 1),
            lambda r: r["trace"].update(valid=False),
            lambda r: r["visual_samples"].pop(),
            lambda r: r["visual_samples"][0].update(ms_ssim=0.1),
            lambda r: r["clocks"]["oracle"].update(exit_code=None),
            lambda r: r["clocks"]["shift"].update(first_frame_qpc_ns=None),
            lambda r: r["clocks"]["oracle"]["pad_writes"].pop(),
            lambda r: r["clocks"]["shift"]["pad_writes"][0]["state"].update(rt=128),
            lambda r: r["clocks"]["shift"]["pad_writes"][0].update(qpc_ns=1),
        ):
            doc = copy.deepcopy(self.good)
            mutate(doc["slices"][self.key])
            self.assertFalse(self.verify(doc)["valid"])

    def test_reject_duplicate_keys_nonfinite_and_truncation(self):
        for raw in ('{"a":1,"a":2}', '{"a":1e309}', '{"a":NaN}', '{"a": Infinity}', '{"a":'):
            with self.assertRaises(ValueError):
                parse_json(raw)

    def test_clock_alignment_skew_and_drops(self):
        tl = {"checkpoints": [{"id": "a", "t_s": 1}, {"id": "b", "t_s": 2}]}
        rows = samples(tl, 10**10, {"event": "sim_tick", "mode": 1, "player": {"pos_local": [2, 3, 4]}})
        result = analyze(self.root, tl, oracle=rows)
        self.assertTrue(result["valid"])
        self.assertFalse(result["positions_comparable"])
        self.assertIsNone(result["checkpoints"][0]["oracle"]["pos"])
        self.assertEqual(result["checkpoints"][1]["skew_ns"]["oracle"], [-10**7, 10**7])
        for broken in ([], rows[1:], rows[:-1], rows[::-1], rows[:1] + rows[2:],
                       [dict(rows[0], qpc_ns=1)] + rows[1:], [dict(rows[0], mode=None)] + rows[1:]):
            self.assertFalse(analyze(self.root, tl, oracle=broken)["valid"])
        self.assertEqual(analyze(self.root, tl, oracle=rows[1:])["dropped"]["oracle"], 1)
        self.assertFalse(analyze(self.root, tl, shift_timeline_zero_qpc_ns=None)["valid"])
        oracle = self.root / "oracle.jsonl"
        oracle.write_bytes(oracle.read_bytes() + b'{"event":"sim_tick"')
        result = trace.analyze_traces(oracle, self.root / "shift.jsonl", tl["checkpoints"],
                                      oracle_timeline_zero_qpc_ns=10**10, shift_timeline_zero_qpc_ns=9 * 10**10)
        self.assertFalse(result["valid"])
        self.assertIn("truncated", str(result["errors"]))


if __name__ == "__main__":
    unittest.main()
