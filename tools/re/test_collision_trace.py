"""Verify real diagnostic hooks with synthetic geometry and check malformed join rejection."""

import copy
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

if __package__:
    from . import collision_trace
else:
    import collision_trace


ROOT = Path(__file__).resolve().parents[2]
BINARY = "world_collision_filter_tests" + (".exe" if os.name == "nt" else "")
TEST = Path(os.environ.get("SHIFT_COLLISION_TEST", ROOT / "build/tests" / BINARY))


@unittest.skipUnless(TEST.is_file(), "build world_collision_filter_tests or set SHIFT_COLLISION_TEST")
class CollisionTraceTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name) / "test.jsonl"
        subprocess.run([TEST], env=dict(os.environ, SHIFT_COLLISION_TRACE=str(self.path)), capture_output=True,
                       check=True, timeout=20)
        self.events = [json.loads(line) for line in self.path.read_text().splitlines()]
        self.routes = [(11, 1, 2)]
        cars = [e for e in self.events if e["event"] == "vehicle"]
        self.assertEqual(len(cars), 3)
        self.runs = {1: {1: [dict(qpc_ns=event["sample_qpc_ns"], t=round(i / 120, 5),
                                  x=x, y=y, z=z, gate=0, lap=1, wheels=4 if i < 3 else 0)
                             for i, event in enumerate(cars, 1) for x, y, z in [event["position"]]]}}

    def test_committed_mesh_and_wheel_support(self):
        stream = self.path.with_suffix(".csv")
        stream.write_text("status,request_qpc_ns,commit_qpc_ns,qpc_ns,target_x,target_z\n"
                          f"swapped,1,{self.events[-1]['qpc_ns']},{self.events[-1]['qpc_ns']},0,0\n")
        result = collision_trace.validate(self.path, self.runs, self.routes, stream)
        self.assertEqual(result["supported_wheels"], {"local": 4, "route": 4})
        self.assertEqual(result["missed_rays"], 4)
        self.assertEqual(result["recoveries"][0]["reason"], "test")
        self.assertEqual(result["stream_joins"]["matches"], 1)
        loss, = result["first_losses"]
        self.assertEqual({p["tile"] for p in loss["before"]["wheels"]}, {20})
        self.assertEqual(loss["active_meshes"]["local"], 0)
        self.assertTrue(all(not p["hit"] for p in loss["after"]["wheels"]))

    def test_fail_closed(self):
        for issue in ("qpc", "resident", "tile", "eviction", "ray", "seq", "partial"):
            with self.subTest(issue=issue):
                events = copy.deepcopy(self.events)
                vehicles = [e for e in events if e["event"] == "vehicle"]
                commits = [e for e in events if e["event"] == "commit"]
                if issue == "qpc":
                    vehicles[0]["sample_qpc_ns"] += 1
                elif issue == "resident":
                    commits[0]["resident"] = []
                elif issue == "tile":
                    vehicles[0]["wheels"][0]["tile"] = 20
                elif issue == "eviction":
                    commits[2]["evicted"] = []
                elif issue == "ray":
                    vehicles[0]["wheels"][0]["point"][0] += 1
                elif issue == "seq":
                    events.pop(3)
                else:
                    events = events[:7]
                self.path.write_text("".join(json.dumps(e) + "\n" for e in events))
                with self.assertRaises(ValueError):
                    collision_trace.validate(self.path, self.runs, self.routes)


if __name__ == "__main__":
    unittest.main()
