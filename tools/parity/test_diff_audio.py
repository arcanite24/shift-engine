#!/usr/bin/env python3
"""Unit tests & mandatory negative controls for tools/parity/diff-audio.py RPM pitch estimator."""
from __future__ import annotations

import importlib.util
import math
import tempfile
import unittest
from pathlib import Path

import numpy as np  # type: ignore

ROOT = Path(__file__).resolve().parents[2]
DIFF_AUDIO_PATH = ROOT / "tools" / "parity" / "diff-audio.py"


def _load_diff_audio():
    spec = importlib.util.spec_from_file_location("diff_audio_mod", DIFF_AUDIO_PATH)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _synth_engine(sr: int, f0_t: np.ndarray, amp: float = 0.25, h2_dominant: bool = False) -> np.ndarray:
    ph = 2.0 * math.pi * np.cumsum(f0_t) / float(sr)
    if h2_dominant:
        w = (0.24, 0.48, 0.32, 0.20, 0.12)
    else:
        w = (0.42, 0.34, 0.24, 0.16, 0.10)
    sig = sum(wk * np.sin((k + 1) * ph) for k, wk in enumerate(w))
    return amp * sig


def _synth_uncorrelated_music_and_tyres(sr: int, t: np.ndarray, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    beat_phase = np.mod(t, 0.5)
    kick = (
        0.28
        * np.exp(-beat_phase * 18.0)
        * np.sin(2.0 * math.pi * (55.0 + 70.0 * np.exp(-beat_phase * 25.0)) * beat_phase)
    )
    chords = np.zeros_like(t)
    step = int(0.35 * sr)
    for s0 in range(0, t.size, step):
        s1 = min(t.size, s0 + step)
        root = float(rng.choice([98.0, 110.0, 130.8, 146.8, 164.8, 196.0]))
        tt = t[s0:s1]
        chords[s0:s1] = (
            0.12 * np.sin(2.0 * math.pi * root * tt)
            + 0.09 * np.sin(2.0 * math.pi * root * 1.25 * tt)
            + 0.08 * np.sin(2.0 * math.pi * root * 1.5 * tt)
        )
    raw = rng.standard_normal(t.size)
    ff = np.fft.rfftfreq(t.size, d=1.0 / sr)
    tyre = 0.22 * np.fft.irfft(np.fft.rfft(raw) * ((ff >= 800.0) & (ff <= 12000.0)), n=t.size)
    return kick + chords + tyre


def _stereo(mono: np.ndarray) -> np.ndarray:
    return np.stack([mono, 0.96 * mono], axis=1)


class DiffAudioRpmPitchTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.mod = _load_diff_audio()
        cls.sr = 48000
        cls.t = np.arange(int(cls.sr * 3.0), dtype=np.float64) / float(cls.sr)
        # Sweeping rev curve with realistic gear shift at t = 1.8 s.
        cls.f_oracle = np.where(
            cls.t < 1.8,
            75.0 + 110.0 * (cls.t / 1.8),
            115.0 + 130.0 * ((cls.t - 1.8) / 1.2),
        )
        cls.rpm_tel = {"rpm_series": [float(v * 30.0) for v in cls.f_oracle[::1200]]}

    def test_matching_engine_with_loud_uncorrelated_music_and_tyres_passes(self) -> None:
        eng_o = _synth_engine(self.sr, self.f_oracle, h2_dominant=True)
        eng_n = _synth_engine(self.sr, self.f_oracle, h2_dominant=False)
        sa = _stereo(eng_o + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=101))
        sb = _stereo(eng_n + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=202))

        m_audio_only = self.mod.rpm_pitch_tracking_metrics(self.sr, sa, sb)
        self.assertTrue(m_audio_only["applicable"])
        self.assertGreaterEqual(m_audio_only["effective_corr"], 0.90, m_audio_only)
        self.assertLess(m_audio_only["median_pitch_err_oct"], 0.04, m_audio_only)

        m_with_tel = self.mod.rpm_pitch_tracking_metrics(self.sr, sa, sb, self.rpm_tel, self.rpm_tel)
        self.assertTrue(m_with_tel["applicable"])
        self.assertGreaterEqual(m_with_tel["effective_corr"], 0.90, m_with_tel)

    def test_nc_rpm1_shifted_pitch_plus20_and_minus15_must_fail(self) -> None:
        eng_o = _synth_engine(self.sr, self.f_oracle)
        sa = _stereo(eng_o + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=111))

        for label, ratio in (("+20%", 1.20), ("-15%", 0.85)):
            sb = _stereo(
                _synth_engine(self.sr, self.f_oracle * ratio)
                + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=222)
            )
            m = self.mod.rpm_pitch_tracking_metrics(self.sr, sa, sb, self.rpm_tel, self.rpm_tel)
            self.assertTrue(m["applicable"], f"NC-RPM1 ({label}) must be applicable")
            self.assertLess(m["effective_corr"], 0.70, f"NC-RPM1 ({label}) must fail <0.70: {m}")

            with tempfile.TemporaryDirectory() as td:
                wo = Path(td) / "o.wav"
                wn = Path(td) / "n.wav"
                self.mod.write_wav_multichannel(wo, self.sr, sa)
                self.mod.write_wav_multichannel(wn, self.sr, sb)
                res = self.mod.compare_live_audio_pair(
                    wo, wn, scenario="freeroam", oracle_telemetry=self.rpm_tel, native_telemetry=self.rpm_tel
                )
                self.assertFalse(res["passed"], f"NC-RPM1 ({label}) live_v2 gate must FAIL")
                self.assertTrue(
                    any("RPM pitch-tracking" in f for f in res["failures"]),
                    f"NC-RPM1 ({label}) must name RPM pitch-tracking failure: {res['failures']}",
                )

    def test_nc_rpm2_frozen_flat_rpm_must_fail(self) -> None:
        sa = _stereo(
            _synth_engine(self.sr, self.f_oracle)
            + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=133)
        )
        sb = _stereo(
            _synth_engine(self.sr, np.full_like(self.f_oracle, 75.0))
            + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=244)
        )
        m = self.mod.rpm_pitch_tracking_metrics(self.sr, sa, sb, self.rpm_tel, self.rpm_tel)
        self.assertTrue(m["applicable"])
        self.assertLess(m["effective_corr"], 0.50, f"NC-RPM2 (frozen RPM) must fail <0.50: {m}")

    def test_nc_rpm3_inverted_rev_curve_must_fail(self) -> None:
        sa = _stereo(
            _synth_engine(self.sr, self.f_oracle)
            + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=155)
        )
        sb = _stereo(
            _synth_engine(self.sr, self.f_oracle[::-1])
            + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=266)
        )
        m = self.mod.rpm_pitch_tracking_metrics(self.sr, sa, sb, self.rpm_tel, self.rpm_tel)
        self.assertTrue(m["applicable"])
        self.assertLess(m["effective_corr"], 0.0, f"NC-RPM3 (inverted rev curve) must fail <0.0: {m}")

    def test_v10_high_redline_above_500hz_tracks_cleanly_plus_nc(self) -> None:
        # AUD_R8Plus_13 V10 firing frequency: 5 * RPM / 60 spans ~167 Hz..721 Hz (8650 RPM).
        f_v10 = np.where(
            self.t < 1.8,
            240.0 + 480.0 * (self.t / 1.8),
            440.0 + 280.0 * ((self.t - 1.8) / 1.2),
        )
        rpm_v10 = {"rpm_series": [float(v * 12.0) for v in f_v10[::1200]]}
        sa = _stereo(
            _synth_engine(self.sr, f_v10, h2_dominant=True)
            + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=301)
        )
        sb = _stereo(
            _synth_engine(self.sr, f_v10, h2_dominant=False)
            + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=402)
        )
        m = self.mod.rpm_pitch_tracking_metrics(self.sr, sa, sb, rpm_v10, rpm_v10)
        self.assertTrue(m["applicable"], m)
        self.assertGreaterEqual(m["effective_corr"], 0.90, m)
        self.assertLess(m["median_pitch_err_oct"], 0.04, m)

        # Negative control: clamped/shifted V10 rev curve must fail loudly.
        sb_clamped = _stereo(
            _synth_engine(self.sr, np.minimum(f_v10, 480.0))
            + _synth_uncorrelated_music_and_tyres(self.sr, self.t, seed=503)
        )
        m_nc = self.mod.rpm_pitch_tracking_metrics(self.sr, sa, sb_clamped, rpm_v10, rpm_v10)
        self.assertTrue(m_nc["applicable"], m_nc)
        self.assertLess(m_nc["effective_corr"], 0.70, f"V10 clamped-at-480Hz NC must fail: {m_nc}")

    def test_diff_audio_builtin_self_test_and_negative_controls(self) -> None:
        self.assertEqual(self.mod.run_self_test(), 0)


if __name__ == "__main__":
    unittest.main()
