"""Check accounting of the async world timings without starting the game."""

import csv
import runpy
import tempfile
import unittest
from pathlib import Path

summary = runpy.run_path(str(Path(__file__).with_name("summarize-streaming.py")))


class StreamingSummaryTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "timings.csv"
        self.row = dict(status="swapped", request_ms=0, speed_mps=20, total_ms=9, read_ms=0.5,
                        reads=1, read_bytes=128, texture_blocked_frames=0, gpu_blocked_frames=0)
        self.row.update({phase + "_ms": 1 for phase in summary["PHASES"]})

    def write(self, *rows):
        with self.path.open("w", newline="") as output:
            writer = csv.DictWriter(output, fieldnames=self.row)
            writer.writeheader()
            writer.writerows(rows)

    def test_read_time_is_nested(self):
        self.write(self.row, dict(self.row, speed_mps=0), dict(self.row, status="worker_failed"))
        report = summary["summarize"](self.path, 5)
        self.assertEqual(report["statuses"], {"swapped": 2, "worker_failed": 1})
        self.assertEqual(report["driving_swaps"], 1)
        self.assertEqual(report["metrics"]["outside_reads_ms"]["median"], 8.5)
        self.assertEqual(report["totals"]["total_ms"], 9)

    def test_inconsistent_phases(self):
        self.write(dict(self.row, total_ms=99))
        with self.assertRaises(ValueError):
            summary["summarize"](self.path, 0)


if __name__ == "__main__":
    unittest.main()
