"""Unit and negative-control tests for tools/analyze-playtest-session.py."""
from __future__ import annotations

import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

import numpy as np  # type: ignore
from PIL import Image  # type: ignore

ROOT = Path(__file__).resolve().parents[2]
ANALYZER_PATH = ROOT / "tools" / "analyze-playtest-session.py"
DIFF_AUDIO_PATH = ROOT / "tools" / "parity" / "diff-audio.py"


def _load_mod(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, str(path))
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class AnalyzePlaytestSessionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.analyzer = _load_mod("analyze_playtest_session", ANALYZER_PATH)
        cls.diff_audio = _load_mod("shift_diff_audio_test", DIFF_AUDIO_PATH)

    def _make_base_image(self, w: int = 128, h: int = 96) -> np.ndarray:
        yy, xx = np.mgrid[0:h, 0:w]
        img = np.zeros((h, w, 3), dtype=np.uint8)
        img[..., 0] = (40 + (xx * 160) // max(1, w - 1)).astype(np.uint8)
        img[..., 1] = (50 + (yy * 140) // max(1, h - 1)).astype(np.uint8)
        img[..., 2] = 90
        return img

    def _make_stereo_tone(self, dur_s: float = 1.0, amp: float = 0.25, sr: int = 48000) -> np.ndarray:
        t = np.arange(int(dur_s * sr), dtype=np.float64) / float(sr)
        l = amp * np.sin(2.0 * np.pi * 440.0 * t)
        r = amp * np.sin(2.0 * np.pi * 660.0 * t)
        return np.stack([l, r], axis=1)

    def test_injected_defects_and_negative_controls(self) -> None:
        with tempfile.TemporaryDirectory(prefix="shift_playtest_triage_") as tmp:
            sdir = Path(tmp)
            (sdir / "session_manifest.json").write_text(
                json.dumps({"title": "FM3", "world": "CrownJewel", "car": "FOR_Fiesta_09"}), encoding="utf-8"
            )
            (sdir / "timeline.jsonl").write_text(
                "\n".join(
                    [
                        json.dumps({"frame_seq": 100, "frame_ms": 16.6, "world": "CrownJewel"}),
                        json.dumps({"frame_seq": 220, "frame_ms": 184.5, "world": "CrownJewel", "reason": "car_upload_hitch"}),
                        json.dumps(
                            {
                                "frame_seq": 350,
                                "frame_ms": 16.7,
                                "world": "CrownJewel",
                                "unexpected_xenos_fallback": True,
                                "game_mode": 4,
                                "fallback_reason": "hud_mode_mismatch",
                            }
                        ),
                    ]
                )
                + "\n",
                encoding="utf-8",
            )
            (sdir / "missing_ledger.jsonl").write_text(
                "\n".join(
                    [
                        json.dumps(
                            {
                                "domain": "render",
                                "category": 1,
                                "key": "world/billboard_07.xds",
                                "detail": "placeholder_white",
                                "count": 14,
                                "first_frame": 120,
                                "last_frame": 280,
                            }
                        ),
                        json.dumps(
                            {
                                "domain": "render",
                                "category": 6,
                                "key": "ui/hud_missing_icon.xds",
                                "detail": "missing_vfs_xds",
                                "count": 9,
                                "first_frame": 130,
                                "last_frame": 250,
                            }
                        ),
                        json.dumps(
                            {
                                "domain": "audio",
                                "category": 1,
                                "key": "UI/Missing_Cue",
                                "detail": "ui_fev_unmapped",
                                "count": 5,
                                "first_frame": 140,
                                "last_frame": 200,
                            }
                        ),
                    ]
                )
                + "\n",
                encoding="utf-8",
            )

            # Bookmark 1: Clean control (identical visual + identical audio).
            bm_clean = sdir / "bookmarks" / "BM_001_clean"
            bm_clean.mkdir(parents=True)
            base_img = self._make_base_image()
            Image.fromarray(base_img, mode="RGB").save(bm_clean / "xenos.png")
            Image.fromarray(base_img, mode="RGB").save(bm_clean / "native.png")
            base_wav = self._make_stereo_tone()
            self.diff_audio.write_wav_multichannel(bm_clean / "audio_last10s_xenos.wav", 48000, base_wav)
            self.diff_audio.write_wav_multichannel(bm_clean / "audio_last10s_native.wav", 48000, base_wav)
            (bm_clean / "bookmark.json").write_text(
                json.dumps({"id": "BM_001_clean", "frame_seq": 100, "tags": [], "note": "control"}), encoding="utf-8"
            )

            # Bookmark 2: Injected visual defect (bright magenta box) + paired audio level drop & 120 ms dropout.
            bm_bad = sdir / "bookmarks" / "BM_002_defect"
            bm_bad.mkdir(parents=True)
            bad_img = base_img.copy()
            bad_img[16:64, 32:96] = (255, 0, 255)
            Image.fromarray(base_img, mode="RGB").save(bm_bad / "xenos.png")
            Image.fromarray(bad_img, mode="RGB").save(bm_bad / "native.png")
            bad_wav = base_wav * 0.25  # -12 dB loudness drop
            bad_wav[14400:20160] = 0.0  # 120 ms interior silence dropout
            self.diff_audio.write_wav_multichannel(bm_bad / "audio_last10s_xenos.wav", 48000, base_wav)
            self.diff_audio.write_wav_multichannel(bm_bad / "audio_last10s_native.wav", 48000, bad_wav)
            (bm_bad / "bookmark.json").write_text(
                json.dumps(
                    {
                        "id": "BM_002_defect",
                        "frame_seq": 220,
                        "tags": ["missing_tex", "audio_drop"],
                        "note": "magenta billboard and dropout",
                    }
                ),
                encoding="utf-8",
            )

            # Native-only audio anomaly with 100 ms dropout.
            anom = sdir / "anomalies" / "ANOM_001_audio"
            anom.mkdir(parents=True)
            anom_wav = base_wav.copy()
            anom_wav[10000:14800] = 0.0
            self.diff_audio.write_wav_multichannel(anom / "audio_last10s_native.wav", 48000, anom_wav)
            (anom / "anomaly.json").write_text(json.dumps({"kind": "audio_dropout", "reason": "stutter"}), encoding="utf-8")

            backlog = self.analyzer.analyze_session(sdir)
            report_md = (sdir / "SESSION_REPORT.md").read_text(encoding="utf-8")
            self.assertTrue((sdir / "issues_backlog.json").exists())
            self.assertTrue((bm_bad / "diff_heatmap.png").exists())
            self.assertEqual(backlog["summary"]["bookmark_count"], 2)
            self.assertEqual(backlog["summary"]["missing_render_unique"], 2)
            self.assertEqual(backlog["summary"]["missing_audio_unique"], 1)
            self.assertEqual(backlog["summary"]["xenos_fallback_count"], 1)
            self.assertEqual(backlog["summary"]["hitch_count"], 1)

            # Defect bookmark must rank #1 strictly above clean control.
            bms = backlog["bookmarks"]
            self.assertEqual(bms[0]["id"], "BM_002_defect")
            self.assertEqual(bms[1]["id"], "BM_001_clean")
            self.assertGreater(bms[0]["visual"]["de00_mean"], 8.0)
            self.assertLess(bms[0]["visual"]["ms_ssim"], 0.85)
            self.assertGreater(bms[0]["audio"]["lufs_delta_db"], 6.0)
            self.assertGreaterEqual(bms[0]["audio"]["native_dropout_count"], 1)
            # Clean control negative check: near-zero delta & 0 dropouts.
            self.assertGreater(bms[1]["visual"]["ms_ssim"], 0.999)
            self.assertLess(bms[1]["visual"]["de00_mean"], 0.01)
            self.assertLess(bms[1]["audio"]["lufs_delta_db"], 0.01)
            self.assertEqual(bms[1]["audio"]["native_dropout_count"], 0)

            for token in (
                "BM_002_defect",
                "magenta billboard and dropout",
                "diff_heatmap.png",
                "world/billboard_07.xds",
                "ui/hud_missing_icon.xds",
                "UI/Missing_Cue",
                "hud_mode_mismatch",
                "car_upload_hitch",
                "ANOM_001_audio",
            ):
                self.assertIn(token, report_md)

    def test_negative_control_empty_session_reports_no_false_positives(self) -> None:
        with tempfile.TemporaryDirectory(prefix="shift_playtest_empty_") as tmp:
            sdir = Path(tmp)
            (sdir / "session_manifest.json").write_text(json.dumps({"title": "FH1"}), encoding="utf-8")
            backlog = self.analyzer.analyze_session(sdir)
            self.assertEqual(backlog["summary"]["ranked_issue_count"], 0)
            self.assertEqual(backlog["summary"]["missing_render_unique"], 0)
            self.assertEqual(backlog["summary"]["missing_audio_unique"], 0)
            self.assertEqual(backlog["summary"]["hitch_count"], 0)


if __name__ == "__main__":
    unittest.main()
