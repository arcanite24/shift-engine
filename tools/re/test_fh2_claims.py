import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import fh2_claims as kb


class Claims(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.file = self.root / "example"
        self.file.write_bytes(b"sample")
        self.build = {"example": "v1"}
        self.draft = {k: "value" for k in kb.TEXT}
        self.draft.update(id="example", asset_keys=["media/data/settings.xml"], functions=["ABCDEF01"],
                          confidence="inferred", dependencies=[dict(role=k, path=str(self.file),
                          key="media/data/settings.xml") for k in kb.ROLES])
        self.record = kb.seal(self.draft, self.build)

    def test_invalidation(self):
        kb.verify(self.record, self.build)
        for field, bad in (("finding", "changed"), ("version", 2), ("confidence", "wrong")):
            with self.assertRaises(ValueError):
                kb.verify({**self.record, field: bad}, self.build)
        with self.assertRaisesRegex(ValueError, "build"):
            kb.verify(self.record, {})
        self.file.write_bytes(b"mutated")
        with self.assertRaisesRegex(ValueError, "Stale"):
            kb.verify(self.record, self.build)

    def test_bad_paths_and_missing_evidence(self):
        for changes in (dict(asset_keys=["media/../x"]), dict(id="../x"), dict(functions=[]),
                        dict(dependencies=self.draft["dependencies"][:-1])):
            with self.assertRaises(ValueError):
                kb.validate(dict(self.draft, **changes))
        with self.assertRaisesRegex(ValueError, "oracle manifest"):
            kb.seal(dict(self.draft, confidence="observed"), self.build)

    @patch.dict("os.environ", SHIFT_FH2_ISO="disc", SHIFT_FH2_TU="update")
    @patch("fh2_inspect.Mount")
    def test_changed_overlay_invalidates_observation(self, mount):
        key = self.draft["asset_keys"][0]
        capture = self.root / "run.json"
        run = dict(manifest=dict(build=dict(oracle_sha256="test")), runs=dict(
            oracle=dict(trace_jsonl=str(self.file), exit_code=0, crashed=False)))
        capture.write_text(json.dumps(run))
        self.draft.update(confidence="observed")
        self.draft["dependencies"].append(dict(role="runtime", path=str(capture)))
        mount.return_value.inputs = {key: {"sha256": kb.sha256(self.file)}}
        build = dict(oracle_exe_sha256="test")
        record = kb.seal(self.draft, build)
        kb.verify(record, build)
        second = self.root / "second.json"
        self.draft["dependencies"].append(dict(role="runtime", path=str(second)))
        second.write_text(json.dumps(dict(run, trace_sha256="bad")))
        with self.assertRaisesRegex(ValueError, "Trace digest"):
            kb.seal(self.draft, build)
        second.write_text(json.dumps(dict(run, manifest=dict(build=dict(oracle_sha256="other")))))
        with self.assertRaisesRegex(ValueError, "Mixed oracle"):
            kb.seal(self.draft, build)
        mount.return_value.inputs[key]["sha256"] = "changed"
        with self.assertRaisesRegex(ValueError, "mounted winner"):
            kb.verify(record, build)

    def test_exclusive_and_filtered(self):
        p = kb.publish(self.record, self.root)
        with self.assertRaises(FileExistsError):
            kb.publish(self.record, self.root)
        self.assertEqual(json.loads(p.read_bytes()), self.record)
        with patch.object(kb, "context", return_value=self.build):
            self.assertEqual(kb.search("abcdef01", None, store=self.root)["claims"], [self.record])
            self.file.unlink()
            result = kb.search("settings", None, store=self.root)
            self.assertFalse(result["claims"])
            self.assertEqual(result["invalid"][0]["id"], "example")
