#!/usr/bin/env python3
"""SPVA Pillar 6 — Headless Audio, BS.1770-4 LUFS, Stereo & Spectral Parity Diff.

Compares matched `.wav` captures (16-bit PCM, 24-bit PCM, or 32-bit IEEE float)
from Oracle (recomp / Xenia) and Shift Engine (`carview --audio-out <wav> --parity-retail`),
measuring:
  - ITU-R BS.1770-4 K-weighted gated loudness delta (LUFS)
  - Stereo L/R balance delta (dB), inter-channel L-R cross-correlation delta, and
    per-channel phase correlation (catches swapped L/R panning & phase inversion)
  - 3-band spectral energy delta (Low 20-250 Hz, Mid 250-4000 Hz, High 4-16 kHz)
  - First-onset cue timing delta (ms) — missing or spurious cues hard-fail (0% onset)
  - Explicit sample-rate mismatch handling (linear resample or fail under --strict-sample-rate)
  - Writes `parity/<game>/audio_parity.json` for `tools/parity/scorecard.py`

Usage:
  python tools/parity/diff-audio.py --game fh1 --oracle-dir <dirA> --shift-dir <dirB>
  python tools/parity/diff-audio.py --self-test
"""
from __future__ import annotations

import argparse
import json
import math
import struct
import sys
import tempfile
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

import numpy as np  # type: ignore

ROOT = Path(__file__).resolve().parents[2]

# Standard PCM / IEEE Float GUIDs for WAVE_FORMAT_EXTENSIBLE (0xFFFE).
_GUID_PCM = bytes.fromhex("0100000000001000800000aa00389b71")
_GUID_IEEE_FLOAT = bytes.fromhex("0300000000001000800000aa00389b71")


class AudioValidationError(ValueError):
    """Raised when WAV decoding or sample-rate validation fails."""


def read_wav_multichannel(path: Path) -> tuple[int, np.ndarray]:
    """Read 16-bit PCM, 24-bit PCM, or 32-bit IEEE float WAV -> `(sample_rate, float64[frames, channels])`."""
    raw = path.read_bytes()
    if len(raw) < 12 or raw[:4] != b"RIFF" or raw[8:12] != b"WAVE":
        raise AudioValidationError(f"Not a RIFF/WAVE file: {path}")

    pos = 12
    fmt_tag: int | None = None
    channels = 0
    sample_rate = 0
    bits_per_sample = 0
    data_bytes: bytes | None = None

    while pos + 8 <= len(raw):
        cid = raw[pos : pos + 4]
        csize = struct.unpack_from("<I", raw, pos + 4)[0]
        cstart = pos + 8
        cend = min(len(raw), cstart + csize)
        if cid == b"fmt ":
            if cend - cstart < 16:
                raise AudioValidationError(f"Truncated fmt chunk in {path}")
            fmt_tag, channels, sample_rate, _byte_rate, _block_align, bits_per_sample = struct.unpack_from(
                "<HHIIHH", raw, cstart
            )
            if fmt_tag == 0xFFFE and cend - cstart >= 40:
                sub_guid = raw[cstart + 24 : cstart + 40]
                if sub_guid == _GUID_PCM:
                    fmt_tag = 1
                elif sub_guid == _GUID_IEEE_FLOAT:
                    fmt_tag = 3
        elif cid == b"data":
            data_bytes = raw[cstart:cend]
        pos = cstart + csize + (csize & 1)

    if fmt_tag is None or data_bytes is None or channels <= 0 or sample_rate <= 0:
        raise AudioValidationError(f"Missing fmt or data chunk in {path}")

    if fmt_tag == 1 and bits_per_sample == 16:
        n_samp = len(data_bytes) // 2
        arr = np.frombuffer(data_bytes[: n_samp * 2], dtype="<i2").astype(np.float64) / 32768.0
    elif fmt_tag == 1 and bits_per_sample == 24:
        n_samp = len(data_bytes) // 3
        b = np.frombuffer(data_bytes[: n_samp * 3], dtype=np.uint8).reshape((n_samp, 3))
        vals = b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16)
        vals = np.where(vals & 0x800000, vals - 0x1000000, vals)
        arr = vals.astype(np.float64) / 8388608.0
    elif fmt_tag == 1 and bits_per_sample == 32:
        n_samp = len(data_bytes) // 4
        arr = np.frombuffer(data_bytes[: n_samp * 4], dtype="<i4").astype(np.float64) / 2147483648.0
    elif fmt_tag == 3 and bits_per_sample == 32:
        n_samp = len(data_bytes) // 4
        arr = np.frombuffer(data_bytes[: n_samp * 4], dtype="<f4").astype(np.float64)
    else:
        raise AudioValidationError(f"Unsupported WAV format tag={fmt_tag} bits={bits_per_sample}: {path}")

    n_frames = len(arr) // channels
    if n_frames == 0:
        raise AudioValidationError(f"WAV contains 0 frames: {path}")
    return sample_rate, arr[: n_frames * channels].reshape((n_frames, channels))


def write_wav_multichannel(path: Path, sr: int, data: np.ndarray, bit_depth: int = 16, ieee_float: bool = False) -> None:
    """Write 16-bit PCM, 24-bit PCM, or 32-bit float WAV (used by self-tests)."""
    arr = np.asarray(data, dtype=np.float64)
    if arr.ndim == 1:
        arr = arr[:, None]
    n_frames, ch = arr.shape
    if ieee_float:
        fmt_tag = 3
        bits = 32
        payload = np.clip(arr, -1.0, 1.0).astype("<f4").tobytes()
    elif bit_depth == 24:
        fmt_tag = 1
        bits = 24
        scaled = np.clip(np.round(arr * 8388607.0), -8388608, 8388607).astype(np.int32).ravel()
        u = np.where(scaled < 0, scaled + 0x1000000, scaled)
        b = np.empty((u.size, 3), dtype=np.uint8)
        b[:, 0] = u & 0xFF
        b[:, 1] = (u >> 8) & 0xFF
        b[:, 2] = (u >> 16) & 0xFF
        payload = b.tobytes()
    else:
        fmt_tag = 1
        bits = 16
        payload = np.clip(np.round(arr * 32767.0), -32768, 32767).astype("<i2").tobytes()

    block_align = ch * (bits // 8)
    byte_rate = sr * block_align
    fmt_chunk = struct.pack("<4sIHHIIHH", b"fmt ", 16, fmt_tag, ch, sr, byte_rate, block_align, bits)
    data_chunk = struct.pack("<4sI", b"data", len(payload)) + payload
    riff = struct.pack("<4sI4s", b"RIFF", 4 + len(fmt_chunk) + len(data_chunk), b"WAVE")
    path.write_bytes(riff + fmt_chunk + data_chunk)


def resample_linear(samples: np.ndarray, src_sr: int, dst_sr: int) -> np.ndarray:
    """Linearly resample `(frames, channels)` from `src_sr` to `dst_sr`."""
    if src_sr == dst_sr:
        return samples
    src_n, ch = samples.shape
    dst_n = max(1, int(round(src_n * (dst_sr / float(src_sr)))))
    src_t = np.arange(src_n, dtype=np.float64)
    dst_t = np.linspace(0.0, max(0.0, src_n - 1.0), dst_n, dtype=np.float64)
    out = np.empty((dst_n, ch), dtype=np.float64)
    for c in range(ch):
        out[:, c] = np.interp(dst_t, src_t, samples[:, c])
    return out


def _k_weighting_biquads(sr: int) -> tuple[tuple[float, float, float, float, float], tuple[float, float, float, float, float]]:
    """ITU-R BS.1770-4 Stage 1 (pre-filter high-shelf) & Stage 2 (RLB high-pass) biquad coeffs for any `sr`."""
    if sr == 48000:
        # Exact published BS.1770-4 coefficients at 48 kHz.
        s1 = (1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585)
        s2 = (1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621)
        return s1, s2

    # Analytical bilinear transform of BS.1770-4 analog prototypes (Brecht De Man / pyloudnorm standard).
    db = 3.999843853973347
    f0 = 1681.974450955533
    Q = 0.7071752369554196
    K = math.tan(math.pi * f0 / sr)
    Vh = 10.0 ** (db / 20.0)
    Vb = Vh ** 0.4996667741545416
    a0 = 1.0 + K / Q + K * K
    b0 = (Vh + Vb * K / Q + K * K) / a0
    b1 = 2.0 * (K * K - Vh) / a0
    b2 = (Vh - Vb * K / Q + K * K) / a0
    a1 = 2.0 * (K * K - 1.0) / a0
    a2 = (1.0 - K / Q + K * K) / a0
    s1 = (b0, b1, b2, a1, a2)

    f0_hp = 38.13547087602444
    Q_hp = 0.5003270373238773
    K2 = math.tan(math.pi * f0_hp / sr)
    a0_2 = 1.0 + K2 / Q_hp + K2 * K2
    s2 = (
        1.0 / a0_2,
        -2.0 / a0_2,
        1.0 / a0_2,
        2.0 * (K2 * K2 - 1.0) / a0_2,
        (1.0 - K2 / Q_hp + K2 * K2) / a0_2,
    )
    return s1, s2


def _apply_biquad(x: np.ndarray, coeffs: tuple[float, float, float, float, float]) -> np.ndarray:
    """Direct Form II Transposed IIR biquad filter over 1D float64 array."""
    b0, b1, b2, a1, a2 = coeffs
    y = np.empty_like(x)
    z1 = 0.0
    z2 = 0.0
    # Tight loop over Python float scalars is fast enough for short clips; chunk-free & exact.
    for i, xi in enumerate(x.tolist()):
        yi = b0 * xi + z1
        z1 = b1 * xi - a1 * yi + z2
        z2 = b2 * xi - a2 * yi
        y[i] = yi
    return y


def integrated_lufs(sr: int, samples: np.ndarray) -> float:
    """Compute ITU-R BS.1770-4 K-weighted gated integrated loudness (LUFS)."""
    n_frames, ch = samples.shape
    if n_frames == 0:
        return -96.0

    s1, s2 = _k_weighting_biquads(sr)
    # Channel weights per BS.1770-4 (L, R, C = 1.0; Ls, Rs = 1.41; LFE = 0.0).
    weights = [1.0] * ch
    if ch >= 6:
        weights[3] = 0.0
        weights[4] = 1.41
        weights[5] = 1.41

    kw = np.empty_like(samples)
    for c in range(ch):
        kw[:, c] = _apply_biquad(_apply_biquad(samples[:, c], s1), s2)

    win = max(1, int(round(0.400 * sr)))
    hop = max(1, int(round(0.100 * sr)))

    if n_frames < win:
        # Short clip fallback: single block over available audio.
        energy = sum(weights[c] * float(np.mean(kw[:, c] ** 2)) for c in range(ch))
        return -96.0 if energy < 1e-12 else (-0.691 + 10.0 * math.log10(energy))

    block_energies: list[float] = []
    for start in range(0, n_frames - win + 1, hop):
        seg = kw[start : start + win]
        e = sum(weights[c] * float(np.mean(seg[:, c] ** 2)) for c in range(ch))
        block_energies.append(e)

    # Stage 1: Absolute gate at -70.0 LUFS
    abs_gated = [e for e in block_energies if e > 1e-12 and (-0.691 + 10.0 * math.log10(e)) > -70.0]
    if not abs_gated:
        return -96.0
    l_ungated = -0.691 + 10.0 * math.log10(sum(abs_gated) / len(abs_gated))

    # Stage 2: Relative gate at L_ungated - 10.0 LU
    rel_thresh = l_ungated - 10.0
    rel_gated = [e for e in abs_gated if (-0.691 + 10.0 * math.log10(e)) > rel_thresh]
    if not rel_gated:
        return -96.0
    return -0.691 + 10.0 * math.log10(sum(rel_gated) / len(rel_gated))


def downmix_to_stereo_bs775(sr: int, samples: np.ndarray, preserve_bs1770_lufs: bool = True) -> np.ndarray:
    """Fold 5.1+ surround `(frames, ch)` to 2-ch stereo per ITU-R BS.775 (LFE omitted).

    Applies `L' = L + sqrt(0.5)*C + sqrt(0.5)*Ls`, `R' = R + sqrt(0.5)*C + sqrt(0.5)*Rs`.
    When `preserve_bs1770_lufs` is True, scales the stereo fold so its BS.1770-4 loudness
    equals the native BS.1770-4 5.1 loudness (eliminating coherent-summing inflation on
    correlated center/surround stems while keeping exact BS.775 balance and spectrum).
    """
    ch = samples.shape[1]
    if ch < 6:
        return samples
    k = math.sqrt(0.5)
    l_out = samples[:, 0] + k * samples[:, 2] + k * samples[:, 4]
    r_out = samples[:, 1] + k * samples[:, 2] + k * samples[:, 5]
    dm = np.stack([l_out, r_out], axis=1)
    if preserve_bs1770_lufs:
        lufs_51 = integrated_lufs(sr, samples)
        lufs_dm = integrated_lufs(sr, dm)
        if lufs_51 > -90.0 and lufs_dm > -90.0:
            dm = dm * (10.0 ** ((lufs_51 - lufs_dm) / 20.0))
    return dm


def rms_db_1d(x: np.ndarray) -> float:
    if x.size == 0:
        return -96.0
    m = float(np.mean(x * x))
    return -96.0 if m < 1e-12 else 10.0 * math.log10(m)


def peak_db(samples: np.ndarray) -> float:
    p = float(np.max(np.abs(samples))) if samples.size else 0.0
    return -96.0 if p < 1e-6 else 20.0 * math.log10(p)


def onset_ms(sr: int, samples: np.ndarray, thresh: float = 0.01) -> float:
    mag = np.max(np.abs(samples), axis=1)
    hits = np.flatnonzero(mag >= thresh)
    if hits.size == 0:
        return -1.0
    return 1000.0 * float(hits[0]) / float(sr)


def envelope_corr(sr: int, a: np.ndarray, b: np.ndarray, win_ms: int = 20) -> float:
    win = max(1, int(sr * win_ms / 1000))
    n = min(a.shape[0], b.shape[0]) // win
    if n < 2:
        return 1.0
    fa = a[: n * win].reshape((n, win, a.shape[1]))
    fb = b[: n * win].reshape((n, win, b.shape[1]))
    ea = np.sqrt(np.mean(fa * fa, axis=(1, 2)))
    eb = np.sqrt(np.mean(fb * fb, axis=(1, 2)))
    da = ea - np.mean(ea)
    db = eb - np.mean(eb)
    den = float(np.sqrt(np.sum(da * da) * np.sum(db * db)))
    if den < 1e-12:
        # Both constant envelopes (e.g. steady sine or silence): compare level closeness instead of returning 1.0 blindly.
        ra, rb = rms_db_1d(a[: n * win]), rms_db_1d(b[: n * win])
        return 1.0 if abs(ra - rb) < 1.5 else 0.0
    return float(max(0.0, min(1.0, float(np.sum(da * db)) / den)))


def _norm_corr_1d(x: np.ndarray, y: np.ndarray) -> float:
    n = min(x.size, y.size)
    if n == 0:
        return 0.0
    a = x[:n] - np.mean(x[:n])
    b = y[:n] - np.mean(y[:n])
    den = float(np.sqrt(np.sum(a * a) * np.sum(b * b)))
    if den < 1e-12:
        return 1.0 if (np.max(np.abs(x[:n])) < 1e-5 and np.max(np.abs(y[:n])) < 1e-5) else 0.0
    return float(max(-1.0, min(1.0, float(np.sum(a * b)) / den)))


def stereo_metrics(
    a: np.ndarray,
    b: np.ndarray,
    raw_channels_oracle: int | None = None,
    raw_channels_shift: int | None = None,
) -> dict[str, Any]:
    """Preserve stereo channels: measure L/R balance delta, inter-channel L-R corr delta, and per-channel phase corr."""
    ch_a, ch_b = a.shape[1], b.shape[1]
    rep_ch_a = raw_channels_oracle if raw_channels_oracle is not None else ch_a
    rep_ch_b = raw_channels_shift if raw_channels_shift is not None else ch_b
    n = min(a.shape[0], b.shape[0])
    if ch_a < 2 or ch_b < 2:
        c0 = _norm_corr_1d(a[:n, 0], b[:n, 0])
        return {
            "channels_oracle": rep_ch_a,
            "channels_shift": rep_ch_b,
            "lr_balance_delta_db": 0.0 if ch_a == ch_b else 12.0,
            "oracle_lr_corr": 1.0,
            "shift_lr_corr": 1.0,
            "interchannel_corr_delta": 0.0,
            "min_channel_corr": round(c0, 4),
        }

    o_bal = rms_db_1d(a[:n, 0]) - rms_db_1d(a[:n, 1])
    s_bal = rms_db_1d(b[:n, 0]) - rms_db_1d(b[:n, 1])
    lr_bal_delta = abs(o_bal - s_bal)

    o_lr = _norm_corr_1d(a[:n, 0], a[:n, 1])
    s_lr = _norm_corr_1d(b[:n, 0], b[:n, 1])
    ic_delta = abs(o_lr - s_lr)

    corr_l = _norm_corr_1d(a[:n, 0], b[:n, 0])
    corr_r = _norm_corr_1d(a[:n, 1], b[:n, 1])
    return {
        "channels_oracle": rep_ch_a,
        "channels_shift": rep_ch_b,
        "lr_balance_delta_db": round(lr_bal_delta, 3),
        "oracle_lr_corr": round(o_lr, 4),
        "shift_lr_corr": round(s_lr, 4),
        "interchannel_corr_delta": round(ic_delta, 4),
        "channel_corr_l": round(corr_l, 4),
        "channel_corr_r": round(corr_r, 4),
        "min_channel_corr": round(min(corr_l, corr_r), 4),
    }


ISO_OCTAVE_CENTERS_HZ: tuple[tuple[str, float], ...] = (
    ("31.5hz", 31.5),
    ("63hz", 63.0),
    ("125hz", 125.0),
    ("250hz", 250.0),
    ("500hz", 500.0),
    ("1000hz", 1000.0),
    ("2000hz", 2000.0),
    ("4000hz", 4000.0),
    ("8000hz", 8000.0),
    ("16000hz", 16000.0),
)


def _power_spectrum_dbfs(sr: int, a: np.ndarray, b: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Return `(freqs, pa, pb)` Parseval-normalized one-sided power spectra averaged across channels."""
    n = min(a.shape[0], b.shape[0])
    win = np.hanning(n)
    w_norm = max(1e-12, 0.5 * n * float(np.sum(win * win)))
    freqs = np.fft.rfftfreq(n, d=1.0 / sr)
    pa = np.zeros(freqs.size, dtype=np.float64)
    pb = np.zeros(freqs.size, dtype=np.float64)
    for c in range(a.shape[1]):
        pa += (np.abs(np.fft.rfft(a[:n, c] * win)) ** 2) / w_norm
    for c in range(b.shape[1]):
        pb += (np.abs(np.fft.rfft(b[:n, c] * win)) ** 2) / w_norm
    pa /= max(1, a.shape[1])
    pb /= max(1, b.shape[1])
    return freqs, pa, pb


def spectral_3band_delta(sr: int, a: np.ndarray, b: np.ndarray) -> dict[str, float]:
    """3-band spectral energy delta (dB): Low 20-250 Hz, Mid 250-4000 Hz, High 4-16 kHz."""
    n = min(a.shape[0], b.shape[0])
    if n < 32:
        return {"low_20_250hz": 0.0, "mid_250_4000hz": 0.0, "high_4000_16000hz": 0.0, "max_band_delta_db": 0.0}

    freqs, pa, pb = _power_spectrum_dbfs(sr, a, b)
    bands = [
        ("low_20_250hz", 20.0, 250.0),
        ("mid_250_4000hz", 250.0, 4000.0),
        ("high_4000_16000hz", 4000.0, min(16000.0, 0.49 * sr)),
    ]
    total_ea = float(np.sum(pa))
    total_eb = float(np.sum(pb))
    total_db = -96.0 if max(total_ea, total_eb) < 1e-10 else 10.0 * math.log10(max(total_ea, total_eb))
    band_floor = max(-65.0, total_db - 45.0)
    out: dict[str, float] = {}
    for name, f_lo, f_hi in bands:
        mask = (freqs >= f_lo) & (freqs < f_hi)
        if not np.any(mask):
            out[name] = 0.0
            continue
        ea = float(np.sum(pa[mask]))
        eb = float(np.sum(pb[mask]))
        da = -96.0 if ea < 1e-10 else 10.0 * math.log10(ea)
        db = -96.0 if eb < 1e-10 else 10.0 * math.log10(eb)
        if da < band_floor and db < band_floor:
            out[name] = 0.0
        else:
            out[name] = round(abs(max(da, band_floor) - max(db, band_floor)), 3)
    out["max_band_delta_db"] = round(max(out.values()), 3)
    return out


def spectral_octave_band_delta(sr: int, a: np.ndarray, b: np.ndarray) -> dict[str, float]:
    """10 ISO octave-band spectral energy deltas (dB): 31.5 Hz .. 16 kHz, each ±0.5 octave."""
    n = min(a.shape[0], b.shape[0])
    if n < 64:
        res = {name: 0.0 for name, _ in ISO_OCTAVE_CENTERS_HZ}
        res["max_oct_band_delta_db"] = 0.0
        return res

    freqs, pa, pb = _power_spectrum_dbfs(sr, a, b)
    total_ea = float(np.sum(pa))
    total_eb = float(np.sum(pb))
    total_db = -96.0 if max(total_ea, total_eb) < 1e-10 else 10.0 * math.log10(max(total_ea, total_eb))
    # Psychoacoustic / resampling-artifact floor: ignore empty bands >45 dB below broadband signal energy.
    band_floor = max(-65.0, total_db - 45.0)
    nyq = 0.49 * sr
    half_oct = math.sqrt(2.0)
    out: dict[str, float] = {}
    for name, fc in ISO_OCTAVE_CENTERS_HZ:
        f_lo = fc / half_oct
        f_hi = min(fc * half_oct, nyq)
        if f_lo >= nyq:
            out[name] = 0.0
            continue
        mask = (freqs >= f_lo) & (freqs < f_hi)
        if not np.any(mask):
            out[name] = 0.0
            continue
        ea = float(np.sum(pa[mask]))
        eb = float(np.sum(pb[mask]))
        da = -96.0 if ea < 1e-10 else 10.0 * math.log10(ea)
        db = -96.0 if eb < 1e-10 else 10.0 * math.log10(eb)
        if da < band_floor and db < band_floor:
            out[name] = 0.0
        else:
            out[name] = round(abs(max(da, band_floor) - max(db, band_floor)), 3)
    out["max_oct_band_delta_db"] = round(max(out.values()), 3) if out else 0.0
    return out


def spectral_centroid_trajectory_err_pct(
    sr: int, a: np.ndarray, b: np.ndarray, frame_ms: int = 100, active_dbfs: float = -50.0
) -> float:
    """Time-windowed spectral centroid trajectory relative error (%) across 100 ms active frames (> -50 dBFS)."""
    n = min(a.shape[0], b.shape[0])
    win_n = max(64, int(round(sr * frame_ms / 1000.0)))
    n_frames = n // win_n
    if n_frames == 0:
        return 0.0

    win = np.hanning(win_n)
    freqs = np.fft.rfftfreq(win_n, d=1.0 / sr)
    f_mask = freqs >= 20.0
    f_use = freqs[f_mask]
    errs: list[float] = []

    for idx in range(n_frames):
        s0 = idx * win_n
        s1 = s0 + win_n
        fa = a[s0:s1]
        fb = b[s0:s1]
        ra = rms_db_1d(fa)
        rb = rms_db_1d(fb)
        a_act = ra > active_dbfs
        b_act = rb > active_dbfs
        if not a_act and not b_act:
            continue
        if a_act != b_act:
            errs.append(1.0)
            continue
        ma = np.zeros(freqs.size, dtype=np.float64)
        mb = np.zeros(freqs.size, dtype=np.float64)
        for c in range(fa.shape[1]):
            ma += np.abs(np.fft.rfft(fa[:, c] * win))
        for c in range(fb.shape[1]):
            mb += np.abs(np.fft.rfft(fb[:, c] * win))
        ma_u = ma[f_mask]
        mb_u = mb[f_mask]
        sa_sum = float(np.sum(ma_u))
        sb_sum = float(np.sum(mb_u))
        if sa_sum < 1e-12 and sb_sum < 1e-12:
            continue
        ca = float(np.sum(f_use * ma_u) / max(1e-12, sa_sum))
        cb = float(np.sum(f_use * mb_u) / max(1e-12, sb_sum))
        errs.append(min(2.0, abs(ca - cb) / max(50.0, ca)))

    if not errs:
        return 0.0
    return round(100.0 * (sum(errs) / len(errs)), 2)


def _discover_wavs(directory: Path, recursive: bool = True) -> dict[str, Path]:
    """Recursively discover `.wav` captures keyed by relative POSIX stem."""
    it = directory.rglob("*.wav") if recursive else directory.glob("*.wav")
    return {p.relative_to(directory).with_suffix("").as_posix(): p for p in sorted(it) if p.is_file()}


def audio_overlap_windows(
    oracle_start: float, oracle_duration: float, shift_start: float, shift_duration: float,
) -> tuple[tuple[float, float], tuple[float, float]] | None:
    start = max(0.0, oracle_start, shift_start)
    end = min(oracle_start + oracle_duration, shift_start + shift_duration)
    if end - start < 0.25:
        return None
    return (start - oracle_start, end - oracle_start), (start - shift_start, end - shift_start)


def compare_audio_pair(
    oracle_wav: Path,
    shift_wav: Path,
    probe_name: str | None = None,
    strict_sample_rate: bool = False,
    max_lufs_delta_db: float = 1.5,
    *,
    oracle_window_s: tuple[float, float] | None = None,
    shift_window_s: tuple[float, float] | None = None,
) -> dict[str, Any]:
    sr_o, sa = read_wav_multichannel(oracle_wav)
    sr_s, sb = read_wav_multichannel(shift_wav)
    if oracle_window_s is not None:
        start, end = oracle_window_s
        sa = sa[round(start * sr_o):round(end * sr_o)]
    if shift_window_s is not None:
        start, end = shift_window_s
        sb = sb[round(start * sr_s):round(end * sr_s)]

    resampled_from = None
    if sr_o != sr_s:
        if strict_sample_rate:
            raise AudioValidationError(f"Sample rate mismatch for '{probe_name or oracle_wav.stem}': oracle={sr_o}Hz vs shift={sr_s}Hz")
        sb = resample_linear(sb, sr_s, sr_o)
        resampled_from = sr_s

    raw_ch_o, raw_ch_s = sa.shape[1], sb.shape[1]
    lufs_o = integrated_lufs(sr_o, sa)
    lufs_s = integrated_lufs(sr_o, sb)
    d_lufs = abs(lufs_o - lufs_s)

    # Fold 5.1+ surround captures to stereo via ITU-R BS.775 (loudness-matched to BS.1770-4)
    # so RMS, peak, stereo balance/correlation, envelope, and spectral diffs compare 2ch vs 2ch.
    sa_eval = downmix_to_stereo_bs775(sr_o, sa, preserve_bs1770_lufs=True) if raw_ch_o >= 6 else sa
    sb_eval = downmix_to_stereo_bs775(sr_o, sb, preserve_bs1770_lufs=True) if raw_ch_s >= 6 else sb

    d_rms = abs(rms_db_1d(sa_eval) - rms_db_1d(sb_eval))
    d_peak = abs(peak_db(sa_eval) - peak_db(sb_eval))

    dur_o = len(sa) / float(sr_o)
    dur_s = len(sb) / float(sr_o)
    dur_delta_s = abs(dur_o - dur_s)
    duration_mismatch = dur_delta_s > 0.25

    o_o, o_s = onset_ms(sr_o, sa_eval), onset_ms(sr_o, sb_eval)
    onset_error = None
    continuous_stream = (0.0 <= o_o < 50.0) and (0.0 <= o_s < 50.0)
    if o_o >= 0.0 and o_s >= 0.0:
        d_onset: float | None = abs(o_o - o_s)
        onset_score = None if continuous_stream else max(0.0, min(100.0, 100.0 - max(0.0, d_onset - 30.0) * 0.5))
    elif o_o >= 0.0 and o_s < 0.0:
        d_onset = None
        onset_score = 0.0
        onset_error = "missing_cue_in_shift"
    elif o_o < 0.0 and o_s >= 0.0:
        d_onset = None
        onset_score = 0.0
        onset_error = "spurious_cue_in_shift"
    else:
        d_onset = 0.0
        onset_score = 100.0

    env_corr = envelope_corr(sr_o, sa_eval, sb_eval)
    st = stereo_metrics(sa_eval, sb_eval, raw_channels_oracle=raw_ch_o, raw_channels_shift=raw_ch_s)
    bands = spectral_3band_delta(sr_o, sa_eval, sb_eval)
    oct_bands = spectral_octave_band_delta(sr_o, sa_eval, sb_eval)
    max_oct_d = float(oct_bands["max_oct_band_delta_db"])
    centroid_err_pct = spectral_centroid_trajectory_err_pct(sr_o, sa_eval, sb_eval)

    lufs_score = max(0.0, min(100.0, 100.0 - max(0.0, d_lufs - max_lufs_delta_db) * 8.0))
    oct_score = max(0.0, min(100.0, 100.0 - max(0.0, max_oct_d - 2.0) * 5.0))
    centroid_score = max(0.0, min(100.0, 100.0 - max(0.0, centroid_err_pct - 5.0) * 2.0))
    polarity_inverted = st["oracle_lr_corr"] >= 0.0 and st["shift_lr_corr"] < -0.25
    stereo_pen = max(0.0, st["lr_balance_delta_db"] - 1.5) * 8.0 + max(0.0, st["interchannel_corr_delta"] - 0.15) * 60.0
    if polarity_inverted:
        stereo_pen += 50.0
    stereo_score = max(0.0, min(100.0, 100.0 - stereo_pen))

    if onset_score is None:
        # Continuous steady-state stream: redistribute onset's 10% weight across LUFS/env/oct/centroid.
        score_pct = round(
            0.28 * lufs_score
            + 0.24 * (env_corr * 100.0)
            + 0.14 * stereo_score
            + 0.17 * oct_score
            + 0.17 * centroid_score,
            2,
        )
    else:
        score_pct = round(
            0.25 * lufs_score
            + 0.20 * (env_corr * 100.0)
            + 0.10 * onset_score
            + 0.15 * stereo_score
            + 0.15 * oct_score
            + 0.15 * centroid_score,
            2,
        )
    if onset_error is not None or duration_mismatch:
        score_pct = min(score_pct, 45.0)

    passed = (
        not duration_mismatch
        and onset_error is None
        and (onset_score is None or onset_score > 0.0)
        and d_lufs <= max_lufs_delta_db
        and env_corr >= 0.85
        and max_oct_d <= 3.0
        and centroid_err_pct <= 15.0
        and st["lr_balance_delta_db"] <= 1.5
        and st["interchannel_corr_delta"] <= 0.25
        and not polarity_inverted
        and score_pct >= 90.0
    )

    return {
        "probe": probe_name or oracle_wav.stem,
        "sample_rate_hz": sr_o,
        "resampled_from_hz": resampled_from,
        "oracle_lufs": round(lufs_o, 2),
        "shift_lufs": round(lufs_s, 2),
        "lufs_delta_db": d_lufs,
        "rms_delta_db": round(d_rms, 2),
        "peak_delta_db": round(d_peak, 2),
        "oracle_duration_s": round(dur_o, 3),
        "shift_duration_s": round(dur_s, 3),
        "duration_delta_s": round(dur_delta_s, 3),
        "duration_mismatch": duration_mismatch,
        "onset_oracle_ms": round(o_o, 1) if o_o >= 0 else None,
        "onset_shift_ms": round(o_s, 1) if o_s >= 0 else None,
        "onset_delta_ms": round(d_onset, 1) if d_onset is not None else None,
        "onset_score": round(onset_score, 2) if onset_score is not None else None,
        "onset_error": onset_error,
        "envelope_corr": env_corr,
        "centroid_rel_err_pct": centroid_err_pct,
        "stereo": st,
        "spectral_band_delta_db": bands,
        "octave_band_delta_db": oct_bands,
        "max_oct_band_delta_db": max_oct_d,
        "score_pct": score_pct,
        "passed": passed,
    }


def momentary_lufs_blocks(sr: int, samples: np.ndarray) -> np.ndarray:
    """Compute ITU-R BS.1770-4 K-weighted 400 ms momentary LUFS series (100 ms hop)."""
    n_frames, ch = samples.shape
    if n_frames == 0:
        return np.array([-96.0], dtype=np.float64)
    s1, s2 = _k_weighting_biquads(sr)
    weights = [1.0] * ch
    if ch >= 6:
        weights[3] = 0.0
        weights[4] = 1.41
        weights[5] = 1.41
    kw = np.empty_like(samples)
    for c in range(ch):
        kw[:, c] = _apply_biquad(_apply_biquad(samples[:, c], s1), s2)
    win = max(1, int(round(0.400 * sr)))
    hop = max(1, int(round(0.100 * sr)))
    if n_frames < win:
        e = sum(weights[c] * float(np.mean(kw[:, c] ** 2)) for c in range(ch))
        return np.array([-96.0 if e < 1e-12 else (-0.691 + 10.0 * math.log10(e))], dtype=np.float64)
    vals: list[float] = []
    for start in range(0, n_frames - win + 1, hop):
        seg = kw[start : start + win]
        e = sum(weights[c] * float(np.mean(seg[:, c] ** 2)) for c in range(ch))
        vals.append(-96.0 if e < 1e-12 else (-0.691 + 10.0 * math.log10(e)))
    return np.asarray(vals, dtype=np.float64)


def momentary_lufs_delta(sr: int, sa: np.ndarray, sb: np.ndarray) -> dict[str, Any]:
    """Compare 400 ms momentary LUFS trajectories across active blocks."""
    ma = momentary_lufs_blocks(sr, sa)
    mb = momentary_lufs_blocks(sr, sb)
    n = min(ma.size, mb.size)
    if n == 0:
        return {"p95_delta_db": 0.0, "max_delta_db": 0.0, "mean_delta_db": 0.0, "active_blocks": 0}
    ma_n, mb_n = ma[:n], mb[:n]
    active = (ma_n > -70.0) | (mb_n > -70.0)
    if not np.any(active):
        return {"p95_delta_db": 0.0, "max_delta_db": 0.0, "mean_delta_db": 0.0, "active_blocks": 0}
    diffs = np.abs(ma_n[active] - mb_n[active])
    return {
        "p95_delta_db": round(float(np.percentile(diffs, 95)), 3),
        "max_delta_db": round(float(np.max(diffs)), 3),
        "mean_delta_db": round(float(np.mean(diffs)), 3),
        "active_blocks": int(np.sum(active)),
    }


def _dominant_pitch_series(sr: int, samples: np.ndarray, win_ms: int = 80, hop_ms: int = 25) -> np.ndarray:
    """Extract engine fundamental pitch trajectory (Hz) via pre-whitened harmonic-comb Viterbi tracking.

    Subtracts the local spectral envelope (~100 Hz) so broadband tyre/wind noise and impacts cancel out,
    scores multi-harmonic engine combs (1..5*f0) over a dense log-frequency grid (35..850 Hz) with
    subharmonic/octave-up disambiguation, and decodes a smooth trajectory via Viterbi DP so isolated
    music chords and kick-drum hits cannot cause spurious bin hops.
    """
    mono = np.mean(samples, axis=1) if samples.ndim == 2 else np.asarray(samples, dtype=np.float64)
    win = max(64, int(sr * win_ms / 1000))
    hop = max(32, int(sr * hop_ms / 1000))
    if mono.size < win:
        return np.zeros(0, dtype=np.float64)

    nfft = 1 << int(math.ceil(math.log2(win * 4)))
    w = np.hanning(win)
    freqs = np.fft.rfftfreq(nfft, d=1.0 / sr)
    df = float(freqs[1] - freqs[0])
    f_max_idx = int(min(freqs.size - 1, math.ceil(4400.0 / max(df, 1e-6))))

    f_grid = np.geomspace(35.0, 850.0, 260)
    log_f = np.log2(f_grid)
    harmonics = np.array([1.0, 2.0, 3.0, 4.0, 5.0], dtype=np.float64)
    h_weights = np.array([1.00, 0.90, 0.78, 0.62, 0.48], dtype=np.float64)
    h_weights /= float(np.sum(h_weights))

    h_bins = np.clip(np.round((harmonics[:, None] * f_grid[None, :]) / df).astype(int), 1, max(1, f_max_idx - 1))
    sub_bins = np.clip(np.round((0.5 * f_grid) / df).astype(int), 1, max(1, f_max_idx - 1))
    has_sub = (0.5 * f_grid) >= 35.0

    bg_half = max(4, int(round(50.0 / max(df, 1e-6))))
    bg_win = 2 * bg_half + 1
    kernel = np.ones(bg_win, dtype=np.float64) / float(bg_win)

    n_frames = 1 + (mono.size - win) // hop
    scores = np.zeros((n_frames, f_grid.size), dtype=np.float64)
    active = np.zeros(n_frames, dtype=bool)

    for i in range(n_frames):
        seg = mono[i * hop : i * hop + win]
        if float(np.sqrt(np.mean(seg * seg))) < 1e-4:
            continue
        mag = np.abs(np.fft.rfft(seg * w, n=nfft))[: f_max_idx + 1]
        if float(np.max(mag)) < 1e-9:
            continue
        active[i] = True
        log_mag = np.log(mag + 1e-9)
        bg = np.convolve(log_mag, kernel, mode="same")
        prom = np.maximum(0.0, log_mag - bg)
        # 3-bin peak pooling around each harmonic eliminates log-grid quantization misses.
        h_prom = np.maximum(np.maximum(prom[h_bins - 1], prom[h_bins]), prom[h_bins + 1])
        add_s = np.sum(h_weights[:, None] * h_prom, axis=0)
        geo_s = np.cbrt(
            np.maximum(h_prom[0], 0.05) * np.maximum(h_prom[1], 0.05) * np.maximum(h_prom[2], 0.05)
        )
        sub_p = np.maximum(np.maximum(prom[sub_bins - 1], prom[sub_bins]), prom[sub_bins + 1])
        sub_pen = np.where(has_sub, 0.35 * sub_p, 0.0)
        scores[i] = 0.55 * add_s + 0.45 * geo_s - sub_pen

    k_states = f_grid.size
    dp = np.full((n_frames, k_states), -1e18, dtype=np.float64)
    back = np.zeros((n_frames, k_states), dtype=np.int32)
    diff_oct = np.abs(log_f[:, None] - log_f[None, :])
    # Smooth quadratic transition cost capped at 0.45 oct so genuine gear shifts stay allowed while noise hops fail.
    trans = -14.0 * np.minimum(diff_oct, 0.45) ** 2 - 2.0 * np.maximum(0.0, diff_oct - 0.45)
    for i in range(n_frames):
        if not active[i]:
            continue
        if i == 0 or not active[i - 1]:
            dp[i] = scores[i]
        else:
            cand = dp[i - 1][:, None] + trans
            best_prev = np.argmax(cand, axis=0)
            back[i] = best_prev
            dp[i] = cand[best_prev, np.arange(k_states)] + scores[i]

    path = np.zeros(n_frames, dtype=np.int32)
    i = n_frames - 1
    while i >= 0:
        if not active[i]:
            i -= 1
            continue
        path[i] = int(np.argmax(dp[i]))
        j = i
        while j > 0 and active[j - 1]:
            path[j - 1] = back[j, path[j]]
            j -= 1
        i = j - 1
    return np.where(active, f_grid[path], 0.0)


def _pearson_corr(a: np.ndarray, b: np.ndarray) -> float:
    n = min(a.size, b.size)
    if n < 3:
        return 1.0
    x, y = a[:n], b[:n]
    sx, sy = float(np.std(x)), float(np.std(y))
    if sx < 1e-9 and sy < 1e-9:
        return 1.0
    if sx < 1e-9 or sy < 1e-9:
        return 0.0
    c = float(np.corrcoef(x, y)[0, 1])
    return 0.0 if not math.isfinite(c) else round(c, 4)


def _extract_telemetry_series(tel: dict[str, Any] | None, key: str) -> np.ndarray:
    if not tel:
        return np.zeros(0, dtype=np.float64)
    if isinstance(tel.get(f"{key}_series"), list):
        return np.asarray([float(v) for v in tel[f"{key}_series"]], dtype=np.float64)
    frames = tel.get("frames")
    if isinstance(frames, list) and frames:
        vals = [float(f[key]) for f in frames if isinstance(f, dict) and key in f]
        if vals:
            return np.asarray(vals, dtype=np.float64)
    return np.zeros(0, dtype=np.float64)


def rpm_pitch_tracking_metrics(
    sr: int,
    sa: np.ndarray,
    sb: np.ndarray,
    oracle_tel: dict[str, Any] | None = None,
    native_tel: dict[str, Any] | None = None,
) -> dict[str, Any]:
    """Compute engine RPM pitch-tracking correlation between oracle/RPM and native pitch trajectory."""
    pa = _dominant_pitch_series(sr, sa)
    pb = _dominant_pitch_series(sr, sb)
    n = min(pa.size, pb.size)
    if n < 4:
        return {
            "applicable": False,
            "pitch_corr": 1.0,
            "rpm_pitch_corr": None,
            "effective_corr": 1.0,
            "median_pitch_err_oct": 0.0,
            "oracle_pitch_std_hz": 0.0,
            "native_pitch_std_hz": 0.0,
        }
    pa, pb = pa[:n], pb[:n]
    o_act = pa > 0.0
    n_act = pb > 0.0
    both_act = o_act & n_act
    any_act = o_act | n_act
    if int(np.sum(any_act)) < 4:
        return {
            "applicable": False,
            "pitch_corr": 1.0,
            "rpm_pitch_corr": None,
            "effective_corr": 1.0,
            "median_pitch_err_oct": 0.0,
            "oracle_pitch_std_hz": 0.0,
            "native_pitch_std_hz": 0.0,
        }

    std_a = float(np.std(pa[o_act])) if int(np.sum(o_act)) >= 2 else 0.0
    std_b = float(np.std(pb[n_act])) if int(np.sum(n_act)) >= 2 else 0.0
    err_oct = 0.0
    if int(np.sum(o_act)) >= 4 and int(np.sum(both_act)) < max(4, int(0.5 * int(np.sum(o_act)))):
        pitch_corr = 0.0
        err_oct = 1.0
    elif int(np.sum(both_act)) < 4:
        pitch_corr = 0.0
        err_oct = 1.0
    else:
        log_pa = np.log2(pa[both_act])
        log_pb = np.log2(pb[both_act])
        raw_corr = _pearson_corr(log_pa, log_pb)
        err_oct = float(np.median(np.abs(log_pb - log_pa)))
        # Penalize constant pitch-ratio shifts (e.g. +20% / -15% cylinder/gear error) while preserving negative sign.
        if raw_corr > 0.0:
            pitch_corr = round(raw_corr * math.exp(-((err_oct / 0.16) ** 2)), 4)
        else:
            pitch_corr = raw_corr

    rpm_series = _extract_telemetry_series(native_tel, "rpm")
    if rpm_series.size < 4:
        rpm_series = _extract_telemetry_series(oracle_tel, "rpm")
    rpm_pitch_corr: float | None = None
    rpm_varying = rpm_series.size >= 4 and float(np.std(rpm_series)) > 50.0
    if rpm_varying:
        t_rpm = np.linspace(0.0, 1.0, rpm_series.size)
        t_pb = np.linspace(0.0, 1.0, pb.size)
        rpm_interp = np.interp(t_pb, t_rpm, rpm_series)
        rpm_mask = n_act & (rpm_interp > 100.0)
        if int(np.sum(rpm_mask)) >= 4:
            rpm_pitch_corr = _pearson_corr(np.log2(rpm_interp[rpm_mask]), np.log2(pb[rpm_mask]))
        else:
            rpm_pitch_corr = 0.0

    applicable = (std_a >= 10.0) or (std_b >= 10.0) or rpm_varying or (err_oct >= 0.12)
    effective = rpm_pitch_corr if rpm_pitch_corr is not None else pitch_corr
    if rpm_pitch_corr is not None and (std_a >= 10.0 or err_oct >= 0.12):
        effective = min(rpm_pitch_corr, pitch_corr)
    return {
        "applicable": applicable,
        "pitch_corr": pitch_corr,
        "rpm_pitch_corr": rpm_pitch_corr,
        "effective_corr": round(float(effective), 4),
        "median_pitch_err_oct": round(err_oct, 4),
        "oracle_pitch_std_hz": round(std_a, 2),
        "native_pitch_std_hz": round(std_b, 2),
    }


def transient_onset_metrics(sr: int, sa: np.ndarray, sb: np.ndarray, win_ms: int = 10) -> dict[str, Any]:
    """Measure transient onset alignment (ms) across sharp energy rises."""
    win = max(1, int(sr * win_ms / 1000))
    n = min(sa.shape[0], sb.shape[0]) // win
    if n < 4:
        return {"applicable": False, "median_delta_ms": 0.0, "max_delta_ms": 0.0, "matched_transients": 0}

    def _detect(x: np.ndarray) -> list[float]:
        frames = x[: n * win].reshape((n, win, x.shape[1]))
        rms = np.sqrt(np.mean(frames * frames, axis=(1, 2)))
        db = 20.0 * np.log10(np.maximum(rms, 1e-6))
        hits: list[float] = []
        last_idx = -10
        for i in range(1, n):
            if (i - last_idx) >= 5 and db[i] > -38.0 and (db[i] - db[i - 1]) >= 8.0:
                hits.append(i * float(win_ms))
                last_idx = i
        return hits

    ha = _detect(sa)
    hb = _detect(sb)
    if not ha and not hb:
        return {"applicable": False, "median_delta_ms": 0.0, "max_delta_ms": 0.0, "matched_transients": 0}
    if bool(ha) != bool(hb):
        return {
            "applicable": True,
            "median_delta_ms": 999.0,
            "max_delta_ms": 999.0,
            "matched_transients": 0,
            "oracle_transients": len(ha),
            "native_transients": len(hb),
        }
    deltas = [min(abs(t - tb) for tb in hb) for t in ha]
    return {
        "applicable": True,
        "median_delta_ms": round(float(np.median(deltas)), 1),
        "max_delta_ms": round(float(np.max(deltas)), 1),
        "matched_transients": len(deltas),
        "oracle_transients": len(ha),
        "native_transients": len(hb),
    }


def _normalize_stem_dbfs(tel: dict[str, Any] | None) -> dict[str, float]:
    """Extract per-stem peak/active dBFS values from telemetry JSON."""
    if not tel:
        return {}
    canonical = ("engine", "other_cars", "tyres", "wind", "ambience", "music", "vo", "reverb_wet")
    acc: dict[str, list[float]] = {k: [] for k in canonical}

    def _ingest_dict(d: dict[str, Any]) -> None:
        stems_sub = d.get("stems_dbfs")
        if isinstance(stems_sub, dict):
            for k in canonical:
                if k in stems_sub and stems_sub[k] is not None:
                    acc[k].append(float(stems_sub[k]))
        for k in canonical:
            if f"{k}_dbfs" in d and d[f"{k}_dbfs"] is not None:
                acc[k].append(float(d[f"{k}_dbfs"]))
            elif f"{k}_rms" in d and d[f"{k}_rms"] is not None:
                v = float(d[f"{k}_rms"])
                acc[k].append(-120.0 if v <= 1e-6 else round(20.0 * math.log10(v), 2))

    _ingest_dict(tel)
    if isinstance(tel.get("frames"), list):
        for fr in tel["frames"]:
            if isinstance(fr, dict):
                _ingest_dict(fr)
    # Use 90th percentile of active frames so transient/scenario stems aren't washed out by silence.
    return {k: round(float(np.percentile(vs, 90)), 2) for k, vs in acc.items() if vs}


def _required_stems_for_scenario(scenario: str) -> list[str]:
    lo = (scenario or "").lower()
    req: list[str] = []
    if any(tok in lo for tok in ("freeroam", "highway", "cruise", "race", "circuit", "offroad", "skid", "drift", "tunnel", "reverb", "pack", "grid")):
        req.append("engine")
    if any(tok in lo for tok in ("offroad", "skid", "drift", "gravel", "brake")):
        req.append("tyres")
    if any(tok in lo for tok in ("tunnel", "reverb", "bridge")):
        req.append("reverb_wet")
    if any(tok in lo for tok in ("music", "radio", "track_skip", "soundtrack")):
        req.append("music")
    if any(tok in lo for tok in ("vo", "gps", "anna", "callout", "countdown")):
        req.append("vo")
    if any(tok in lo for tok in ("traffic", "pack", "ai_grid", "race_start", "overtake")):
        req.append("other_cars")
    if any(tok in lo for tok in ("high_speed", "wind")):
        req.append("wind")
    if any(tok in lo for tok in ("freeroam", "festival", "ambience")):
        req.append("ambience")
    return sorted(set(req))


def evaluate_stem_telemetry(
    oracle_tel: dict[str, Any] | None,
    native_tel: dict[str, Any] | None,
    scenario: str,
    active_floor_dbfs: float = -45.0,
) -> dict[str, Any]:
    """Validate per-stem bus telemetry against scenario requirements and oracle activity."""
    o_stems = _normalize_stem_dbfs(oracle_tel)
    n_stems = _normalize_stem_dbfs(native_tel)
    required = _required_stems_for_scenario(scenario)
    for stem, db in o_stems.items():
        if db > -40.0 and stem not in required:
            required.append(stem)

    errors: list[str] = []
    for stem in required:
        if stem not in n_stems:
            errors.append(f"missing stem telemetry '{stem}' for scenario '{scenario}'")
        elif n_stems[stem] <= active_floor_dbfs:
            errors.append(
                f"stem '{stem}' silent/muted in native ({n_stems[stem]:.1f} dBFS <= {active_floor_dbfs:.1f} dBFS)"
            )
    return {
        "available": bool(n_stems or o_stems),
        "scenario": scenario,
        "required_stems": required,
        "oracle_stems_dbfs": o_stems,
        "native_stems_dbfs": n_stems,
        "errors": errors,
        "passed": len(errors) == 0,
    }


def evaluate_track_skip_divergence(
    sr: int,
    sa: np.ndarray,
    sb: np.ndarray,
    skip_time_s: float | None,
    oracle_tel: dict[str, Any] | None = None,
    native_tel: dict[str, Any] | None = None,
) -> dict[str, Any]:
    """Verify that a track-skip event produces a real spectral & track-index transition in native."""
    if skip_time_s is None:
        return {"applicable": False, "passed": True, "errors": []}
    split = int(round(skip_time_s * sr))
    margin = int(round(0.05 * sr))
    min_len = int(round(0.20 * sr))
    if split - margin < min_len or min(sa.shape[0], sb.shape[0]) - (split + margin) < min_len:
        return {"applicable": False, "passed": True, "errors": []}

    o_pre, o_post = sa[: split - margin], sa[split + margin :]
    n_pre, n_post = sb[: split - margin], sb[split + margin :]
    o_change = float(spectral_octave_band_delta(sr, o_pre, o_post)["max_oct_band_delta_db"])
    n_change = float(spectral_octave_band_delta(sr, n_pre, n_post)["max_oct_band_delta_db"])
    post_diff = float(spectral_octave_band_delta(sr, o_post, n_post)["max_oct_band_delta_db"])

    errors: list[str] = []
    if o_change >= 3.0 and n_change < 2.0:
        errors.append(
            f"track_skip failed: oracle shifted spectrally ({o_change:.1f} dB) after {skip_time_s:.2f}s "
            f"but native stayed static/looped ({n_change:.1f} dB)"
        )
    if post_diff > 6.0:
        errors.append(f"track_skip post-skip spectrum diverged from oracle ({post_diff:.1f} dB > 6.0 dB)")

    # Also check telemetry track index transition if present.
    if native_tel:
        idxs = _extract_telemetry_series(native_tel, "music_track_index")
        if idxs.size >= 2 and float(np.max(idxs) - np.min(idxs)) < 1.0:
            errors.append("track_skip failed: native telemetry music_track_index never incremented")

    return {
        "applicable": True,
        "skip_time_s": skip_time_s,
        "oracle_pre_post_oct_db": round(o_change, 2),
        "native_pre_post_oct_db": round(n_change, 2),
        "post_skip_oracle_vs_native_oct_db": round(post_diff, 2),
        "errors": errors,
        "passed": len(errors) == 0,
    }


def compare_live_audio_pair(
    oracle_wav: Path,
    native_wav: Path,
    *,
    scenario: str = "gameplay",
    oracle_telemetry: dict[str, Any] | None = None,
    native_telemetry: dict[str, Any] | None = None,
    skip_time_s: float | None = None,
    require_telemetry: bool = False,
    strict_sample_rate: bool = False,
) -> dict[str, Any]:
    """Paired Live Audio Diff v2 gate (Master Plan Section 2.2) — zero silent N/A passes."""
    if not oracle_wav.is_file():
        raise AudioValidationError(f"Missing oracle WAV: {oracle_wav}")
    if not native_wav.is_file():
        raise AudioValidationError(f"Missing native WAV: {native_wav}")

    base = compare_audio_pair(
        oracle_wav,
        native_wav,
        probe_name=scenario,
        strict_sample_rate=strict_sample_rate,
        max_lufs_delta_db=3.0,
    )
    sr_o, sa = read_wav_multichannel(oracle_wav)
    sr_s, sb = read_wav_multichannel(native_wav)
    if sr_o != sr_s:
        sb = resample_linear(sb, sr_s, sr_o)
    sa_eval = downmix_to_stereo_bs775(sr_o, sa, preserve_bs1770_lufs=True) if sa.shape[1] >= 6 else sa
    sb_eval = downmix_to_stereo_bs775(sr_o, sb, preserve_bs1770_lufs=True) if sb.shape[1] >= 6 else sb

    mom = momentary_lufs_delta(sr_o, sa, sb)
    rpm_m = rpm_pitch_tracking_metrics(sr_o, sa_eval, sb_eval, oracle_telemetry, native_telemetry)
    trans_m = transient_onset_metrics(sr_o, sa_eval, sb_eval)
    stems_m = evaluate_stem_telemetry(oracle_telemetry, native_telemetry, scenario)
    eff_skip = skip_time_s
    if eff_skip is None and native_telemetry and "skip_time_s" in native_telemetry:
        eff_skip = float(native_telemetry["skip_time_s"])
    if eff_skip is None and oracle_telemetry and "skip_time_s" in oracle_telemetry:
        eff_skip = float(oracle_telemetry["skip_time_s"])
    if eff_skip is None and ("skip" in scenario.lower()):
        eff_skip = min(base["oracle_duration_s"], base["shift_duration_s"]) * 0.5
    skip_m = evaluate_track_skip_divergence(sr_o, sa_eval, sb_eval, eff_skip, oracle_telemetry, native_telemetry)

    failures: list[str] = []
    if base["duration_mismatch"]:
        failures.append(f"duration mismatch ({base['duration_delta_s']:.3f}s > 0.25s)")
    if base["onset_error"] is not None:
        failures.append(f"onset error: {base['onset_error']}")
    if base["lufs_delta_db"] > 3.0:
        failures.append(f"integrated |ΔLUFS|={base['lufs_delta_db']:.2f} dB > 3.0 dB")
    if mom["p95_delta_db"] > 3.0:
        failures.append(f"momentary p95 |ΔLUFS|={mom['p95_delta_db']:.2f} dB > 3.0 dB")
    if base["envelope_corr"] < 0.75:
        failures.append(f"envelope_corr={base['envelope_corr']:.3f} < 0.75")
    if base["max_oct_band_delta_db"] > 6.0:
        oct_only = {k: v for k, v in base["octave_band_delta_db"].items() if k != "max_oct_band_delta_db"}
        worst_band = max(oct_only, key=lambda k: oct_only[k]) if oct_only else "unknown"
        failures.append(
            f"10-band octave max delta={base['max_oct_band_delta_db']:.2f} dB > 6.0 dB (worst={worst_band})"
        )
    st = base["stereo"]
    if st["lr_balance_delta_db"] > 2.0:
        failures.append(f"stereo L/R balance delta={st['lr_balance_delta_db']:.2f} dB > 2.0 dB")
    if st["interchannel_corr_delta"] > 0.15:
        failures.append(f"stereo phase corr delta={st['interchannel_corr_delta']:.3f} > 0.15")
    if st["oracle_lr_corr"] >= 0.0 and st["shift_lr_corr"] < -0.25:
        failures.append("stereo polarity inverted")
    if rpm_m["applicable"] and rpm_m["effective_corr"] < 0.90:
        failures.append(f"RPM pitch-tracking corr={rpm_m['effective_corr']:.3f} < 0.90")
    if trans_m["applicable"] and trans_m["median_delta_ms"] > 50.0:
        failures.append(f"transient onset alignment={trans_m['median_delta_ms']:.1f} ms > 50.0 ms")
    if base["onset_delta_ms"] is not None and base["onset_delta_ms"] > 50.0 and base["onset_score"] is not None:
        failures.append(f"first onset delta={base['onset_delta_ms']:.1f} ms > 50.0 ms")
    if require_telemetry and not stems_m["available"]:
        failures.append(f"missing required stem telemetry JSON for scenario '{scenario}'")
    elif stems_m["available"]:
        failures.extend(stems_m["errors"])
    if skip_m["applicable"] and not skip_m["passed"]:
        failures.extend(skip_m["errors"])

    res = dict(base)
    res.update(
        {
            "mode": "live_v2",
            "scenario": scenario,
            "momentary_lufs_delta": mom,
            "rpm_pitch_tracking": rpm_m,
            "transient_onset": trans_m,
            "stem_telemetry": stems_m,
            "track_skip": skip_m,
            "failures": failures,
            "passed": len(failures) == 0,
        }
    )
    return res


def run_audio_negative_controls() -> tuple[bool, list[str]]:
    """Mandatory Audio Negative Controls NC-A1..NC-A4 (Master Plan Section 2.2)."""
    notes: list[str] = []
    all_ok = True
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        sr = 48000
        dur = 2.0
        t = np.arange(int(sr * dur), dtype=np.float64) / sr
        # Sweeping engine fundamental 80 -> 260 Hz (simulating RPM 1600 -> 5200) + tire scrub 4-8 kHz.
        rpm_t = 1600.0 + 1800.0 * t
        phase = 2.0 * math.pi * np.cumsum(80.0 + 90.0 * t) / sr
        env_mod = 0.55 + 0.45 * np.sin(2.0 * math.pi * 1.5 * t)
        engine = env_mod * (0.28 * np.sin(phase) + 0.14 * np.sin(2.0 * phase) + 0.07 * np.sin(3.0 * phase))
        rng = np.random.default_rng(77)
        raw_n = rng.standard_normal(t.size)
        ff = np.fft.rfftfreq(t.size, d=1.0 / sr)
        spec_hi = np.fft.rfft(raw_n) * ((ff >= 3500.0) & (ff <= 9500.0))
        tire_hi = 0.18 * env_mod * np.fft.irfft(spec_hi, n=t.size)
        base_tel = {
            "rpm_series": [float(1600.0 + 1800.0 * (i / 40.0)) for i in range(41)],
            "stems_dbfs": {
                "engine": -14.0,
                "tyres": -20.0,
                "ambience": -26.0,
                "music": -18.0,
                "reverb_wet": -24.0,
            },
        }

        # Clean baseline must PASS first.
        sig_clean = np.stack([engine + tire_hi, 0.96 * (engine + tire_hi)], axis=1)
        w_o = tmp / "oracle_skid.wav"
        w_n = tmp / "native_skid_clean.wav"
        write_wav_multichannel(w_o, sr, sig_clean)
        write_wav_multichannel(w_n, sr, sig_clean)
        clean_res = compare_live_audio_pair(
            w_o, w_n, scenario="offroad_skid", oracle_telemetry=base_tel, native_telemetry=base_tel, require_telemetry=True
        )
        if not clean_res["passed"]:
            return False, [f"Clean live_v2 baseline failed unexpectedly: {clean_res['failures']}"]

        # NC-A1: Mute tire bus -> fails skid/offroad stem AND high-band octave delta.
        sig_no_tire = np.stack([engine, 0.96 * engine], axis=1)
        w_nc1 = tmp / "native_nc_a1.wav"
        write_wav_multichannel(w_nc1, sr, sig_no_tire)
        tel_nc1 = json.loads(json.dumps(base_tel))
        tel_nc1["stems_dbfs"]["tyres"] = -96.0
        r1 = compare_live_audio_pair(
            w_o, w_nc1, scenario="offroad_skid", oracle_telemetry=base_tel, native_telemetry=tel_nc1, require_telemetry=True
        )
        f1 = " | ".join(r1["failures"])
        ok1 = (not r1["passed"]) and ("tyres" in f1) and ("octave" in f1)
        all_ok = all_ok and ok1
        notes.append(f"NC-A1 [{'PASS' if ok1 else 'FAIL'}]: mute tire bus -> {f1}")

        # NC-A2: Loop track 0 on track-skip -> fails track-skip divergence.
        half = t.size // 2
        track0 = 0.25 * np.sin(2.0 * math.pi * 180.0 * t) + 0.12 * np.sin(2.0 * math.pi * 360.0 * t)
        track1 = 0.22 * np.sin(2.0 * math.pi * 1500.0 * t) + 0.15 * np.sin(2.0 * math.pi * 4200.0 * t)
        o_skip = np.concatenate([track0[:half], track1[half:]])
        n_loop = track0.copy()
        w_os = tmp / "oracle_skip.wav"
        w_ns = tmp / "native_loop.wav"
        write_wav_multichannel(w_os, sr, np.stack([o_skip, o_skip], axis=1))
        write_wav_multichannel(w_ns, sr, np.stack([n_loop, n_loop], axis=1))
        tel_o_skip = {"stems_dbfs": {"music": -16.0}, "music_track_index_series": [0, 0, 1, 1], "skip_time_s": 1.0}
        tel_n_loop = {"stems_dbfs": {"music": -16.0}, "music_track_index_series": [0, 0, 0, 0], "skip_time_s": 1.0}
        r2 = compare_live_audio_pair(
            w_os, w_ns, scenario="fm3_track_skip", oracle_telemetry=tel_o_skip, native_telemetry=tel_n_loop, skip_time_s=1.0
        )
        f2 = " | ".join(r2["failures"])
        ok2 = (not r2["passed"]) and ("track_skip" in f2)
        all_ok = all_ok and ok2
        notes.append(f"NC-A2 [{'PASS' if ok2 else 'FAIL'}]: loop track 0 on track-skip -> {f2}")

        # NC-A3: Strip reverb wet bus -> fails tunnel/reverb stem.
        tel_nc3 = json.loads(json.dumps(base_tel))
        tel_nc3["stems_dbfs"]["reverb_wet"] = -96.0
        r3 = compare_live_audio_pair(
            w_o, w_n, scenario="tunnel_reverb", oracle_telemetry=base_tel, native_telemetry=tel_nc3, require_telemetry=True
        )
        f3 = " | ".join(r3["failures"])
        ok3 = (not r3["passed"]) and ("reverb_wet" in f3)
        all_ok = all_ok and ok3
        notes.append(f"NC-A3 [{'PASS' if ok3 else 'FAIL'}]: strip reverb wet bus -> {f3}")

        # NC-A4: Replace native WAV with 440 Hz sine -> fails env_corr + octave + RPM pitch tracking.
        sine440 = 0.25 * np.sin(2.0 * math.pi * 440.0 * t)
        w_nc4 = tmp / "native_sine440.wav"
        write_wav_multichannel(w_nc4, sr, np.stack([sine440, 0.96 * sine440], axis=1))
        r4 = compare_live_audio_pair(
            w_o, w_nc4, scenario="freeroam", oracle_telemetry=base_tel, native_telemetry=base_tel, require_telemetry=True
        )
        f4 = " | ".join(r4["failures"])
        ok4 = (not r4["passed"]) and ("envelope_corr" in f4) and ("octave" in f4) and ("RPM pitch-tracking" in f4)
        all_ok = all_ok and ok4
        notes.append(f"NC-A4 [{'PASS' if ok4 else 'FAIL'}]: 440 Hz sine substitution -> {f4}")

    return all_ok, notes


def run_self_test() -> int:
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        sr = 48000
        dur = 1.2
        t = np.arange(int(sr * dur), dtype=np.float64) / sr
        # Stereo signal starting at t = 0.15s: 440 Hz + 120 Hz + 6000 Hz, slight L/R pan.
        env = np.where(t >= 0.15, 1.0, 0.0)
        sig_l = env * (0.25 * np.sin(2 * math.pi * 120 * t) + 0.25 * np.sin(2 * math.pi * 440 * t) + 0.10 * np.sin(2 * math.pi * 6000 * t))
        sig_r = env * (0.20 * np.sin(2 * math.pi * 120 * t) + 0.20 * np.sin(2 * math.pi * 440 * t) + 0.08 * np.sin(2 * math.pi * 6000 * t))
        stereo = np.stack([sig_l, sig_r], axis=1)

        # 1. 16-bit PCM vs 24-bit PCM vs 32-bit float -> all decode cleanly & pass!
        w16 = tmp / "ref_16.wav"
        w24 = tmp / "cand_24.wav"
        w32 = tmp / "cand_32f.wav"
        write_wav_multichannel(w16, sr, stereo, bit_depth=16)
        write_wav_multichannel(w24, sr, stereo, bit_depth=24)
        write_wav_multichannel(w32, sr, stereo, bit_depth=32, ieee_float=True)

        assert audio_overlap_windows(0.0, 1.0, 0.25, 1.0) == ((0.25, 1.0), (0.0, 0.75))
        assert audio_overlap_windows(0.0, 1.0, -0.25, 1.0) == ((0.0, 0.75), (0.25, 1.0))
        assert audio_overlap_windows(0.0, 1.0, 1.0, 1.0) is None
        late = tmp / "late.wav"
        silence = np.zeros_like(stereo[:sr // 10])
        write_wav_multichannel(late, sr, np.concatenate((silence, silence, stereo)), bit_depth=16)
        windows = audio_overlap_windows(0.0, dur, -0.1, dur + 0.2)
        aligned = compare_audio_pair(w16, late, oracle_window_s=windows[0], shift_window_s=windows[1])
        assert aligned["onset_delta_ms"] >= 90.0, aligned

        m24 = compare_audio_pair(w16, w24, "pcm24")
        m32 = compare_audio_pair(w16, w32, "float32")
        assert m24["passed"] and m24["lufs_delta_db"] < 0.05 and m24["score_pct"] >= 99.5, m24
        assert m32["passed"] and m32["lufs_delta_db"] < 0.05 and m32["score_pct"] >= 99.5, m32

        # 2. Negative control: silent candidate -> onset_score == 0.0 & passed == False!
        w_silent = tmp / "silent.wav"
        write_wav_multichannel(w_silent, sr, np.zeros_like(stereo), bit_depth=16)
        m_silent = compare_audio_pair(w16, w_silent, "silent_cand")
        assert m_silent["onset_score"] == 0.0 and not m_silent["passed"] and m_silent["onset_error"] == "missing_cue_in_shift", m_silent

        # 3. Negative control: inverted-phase stereo (-R) -> fails inter-channel correlation & passed == False!
        w_inv = tmp / "inverted_stereo.wav"
        write_wav_multichannel(w_inv, sr, np.stack([sig_l, -sig_r], axis=1), bit_depth=16)
        m_inv = compare_audio_pair(w16, w_inv, "inverted_stereo")
        assert not m_inv["passed"] and m_inv["stereo"]["interchannel_corr_delta"] > 1.5, m_inv

        # 4. Sample-rate mismatch: 48 kHz vs 44.1 kHz -> resamples cleanly in default mode, fails in strict mode!
        sr2 = 44100
        t2 = np.arange(int(sr2 * dur), dtype=np.float64) / sr2
        env2 = np.where(t2 >= 0.15, 1.0, 0.0)
        s2_l = env2 * (0.25 * np.sin(2 * math.pi * 120 * t2) + 0.25 * np.sin(2 * math.pi * 440 * t2) + 0.10 * np.sin(2 * math.pi * 6000 * t2))
        s2_r = env2 * (0.20 * np.sin(2 * math.pi * 120 * t2) + 0.20 * np.sin(2 * math.pi * 440 * t2) + 0.08 * np.sin(2 * math.pi * 6000 * t2))
        w44 = tmp / "cand_44100.wav"
        write_wav_multichannel(w44, sr2, np.stack([s2_l, s2_r], axis=1), bit_depth=16)

        m_44 = compare_audio_pair(w16, w44, "sr_44100")
        assert m_44["resampled_from_hz"] == 44100 and m_44["lufs_delta_db"] < 0.5 and m_44["passed"], m_44
        try:
            compare_audio_pair(w16, w44, "sr_strict", strict_sample_rate=True)
            raise AssertionError("Expected AudioValidationError under strict_sample_rate")
        except AudioValidationError:
            pass

        # 5. 6-ch 5.1 surround vs BS.775 stereo downmix (loudness-preserved) -> 0.0 dB delta & 100% pass!
        fl = env * (0.20 * np.sin(2 * math.pi * 120 * t) + 0.15 * np.sin(2 * math.pi * 440 * t))
        fr = env * (0.18 * np.sin(2 * math.pi * 120 * t) + 0.14 * np.sin(2 * math.pi * 440 * t))
        fc = env * (0.22 * np.sin(2 * math.pi * 300 * t) + 0.10 * np.sin(2 * math.pi * 6000 * t))
        lfe = env * (0.35 * np.sin(2 * math.pi * 55 * t))
        sl = env * (0.10 * np.sin(2 * math.pi * 220 * t))
        sr_ch = env * (0.09 * np.sin(2 * math.pi * 220 * t))
        wav51 = np.stack([fl, fr, fc, lfe, sl, sr_ch], axis=1)
        dm51 = downmix_to_stereo_bs775(sr, wav51, preserve_bs1770_lufs=True)
        w_51 = tmp / "oracle_51.wav"
        w_dm = tmp / "shift_bs775.wav"
        write_wav_multichannel(w_51, sr, wav51, bit_depth=16)
        write_wav_multichannel(w_dm, sr, dm51, bit_depth=16)
        m_51 = compare_audio_pair(w_51, w_dm, "surround51_vs_bs775")
        assert (
            m_51["passed"]
            and m_51["lufs_delta_db"] < 0.05
            and m_51["spectral_band_delta_db"]["max_band_delta_db"] < 0.1
            and m_51["stereo"]["channels_oracle"] == 6
            and m_51["stereo"]["channels_shift"] == 2
            and m_51["score_pct"] >= 99.5
        ), m_51

        # 6. Uncorrelated 5.1 (FL, FR, C + hot LFE, zero surrounds) vs raw unscaled BS.775 -> LFE ignored, ~0.0 dB!
        k = math.sqrt(0.5)
        u_fl = env * (0.18 * np.sin(2 * math.pi * 130 * t))
        u_fr = env * (0.18 * np.sin(2 * math.pi * 370 * t))
        u_fc = env * (0.20 * np.sin(2 * math.pi * 1000 * t))
        u_lfe = env * (0.50 * np.sin(2 * math.pi * 50 * t))
        u_51 = np.stack([u_fl, u_fr, u_fc, u_lfe, np.zeros_like(t), np.zeros_like(t)], axis=1)
        u_dm = np.stack([u_fl + k * u_fc, u_fr + k * u_fc], axis=1)
        w_u51 = tmp / "oracle_u51.wav"
        w_udm = tmp / "shift_raw_bs775.wav"
        write_wav_multichannel(w_u51, sr, u_51, bit_depth=16)
        write_wav_multichannel(w_udm, sr, u_dm, bit_depth=16)
        m_u51 = compare_audio_pair(w_u51, w_udm, "uncorr51_lfe_ignored")
        assert m_u51["passed"] and m_u51["lufs_delta_db"] < 0.05, m_u51

        # 7. Negative control: swapped L/R panning -> fails lr_balance_delta_db & passed == False!
        w_swap = tmp / "swapped_lr.wav"
        write_wav_multichannel(w_swap, sr, np.stack([sig_r, sig_l], axis=1), bit_depth=16)
        m_swap = compare_audio_pair(w16, w_swap, "swapped_lr")
        assert not m_swap["passed"] and m_swap["stereo"]["lr_balance_delta_db"] > 3.0, m_swap

        # 8. Negative control: broadband noise matched to exact -18 LUFS AND matching 3-band tilt MUST FAIL `passed`!
        rng = np.random.default_rng(12345)
        n_samp = t.size
        # Reference: engine-like modulated harmonic sweep normalized to exactly -18.0 LUFS.
        mod = env * (0.55 + 0.45 * np.sin(2 * math.pi * 2.5 * t))
        ref_eng_l = mod * (0.30 * np.sin(2 * math.pi * 110 * t) + 0.25 * np.sin(2 * math.pi * 330 * t) + 0.08 * np.sin(2 * math.pi * 5500 * t))
        ref_eng_r = 0.95 * ref_eng_l
        ref_eng = np.stack([ref_eng_l, ref_eng_r], axis=1)
        ref_lufs = integrated_lufs(sr, ref_eng)
        ref_eng = ref_eng * (10.0 ** ((-18.0 - ref_lufs) / 20.0))

        # Synthesize broadband noise shaped in the 3 coarse bands (Low/Mid/High) to match ref_eng's exact 3-band energy AND -18.0 LUFS!
        raw_n = rng.standard_normal(n_samp)
        spec_n = np.fft.rfft(raw_n)
        spec_r = np.fft.rfft(ref_eng[:, 0])
        ff = np.fft.rfftfreq(n_samp, d=1.0 / sr)
        shaped = np.zeros_like(spec_n)
        for f_lo, f_hi in ((20.0, 250.0), (250.0, 4000.0), (4000.0, 16000.0)):
            m = (ff >= f_lo) & (ff < f_hi)
            er = float(np.sum(np.abs(spec_r[m]) ** 2))
            en = float(np.sum(np.abs(spec_n[m]) ** 2))
            if en > 1e-12:
                shaped[m] = spec_n[m] * math.sqrt(er / en)
        noise_1d = env * np.fft.irfft(shaped, n=n_samp)
        noise_st = np.stack([noise_1d, 0.95 * noise_1d], axis=1)
        noise_lufs = integrated_lufs(sr, noise_st)
        noise_st = np.clip(noise_st * (10.0 ** ((-18.0 - noise_lufs) / 20.0)), -1.0, 1.0)

        w_eng = tmp / "ref_engine_m18.wav"
        w_noise = tmp / "noise_matched_3band_m18.wav"
        write_wav_multichannel(w_eng, sr, ref_eng, bit_depth=16)
        write_wav_multichannel(w_noise, sr, noise_st, bit_depth=16)
        m_noise = compare_audio_pair(w_eng, w_noise, "broadband_noise_m18")
        assert m_noise["lufs_delta_db"] < 0.25, m_noise
        # Verify the old 3-band gate (<= 3.5 dB) would have passed, while the new 10-octave + centroid + env gate FAILS!
        assert m_noise["spectral_band_delta_db"]["max_band_delta_db"] <= 3.5, m_noise
        assert not m_noise["passed"], f"broadband noise matched to -18 LUFS & 3-band MUST FAIL: {m_noise}"
        assert (
            m_noise["max_oct_band_delta_db"] > 3.0
            or m_noise["centroid_rel_err_pct"] > 15.0
            or m_noise["envelope_corr"] < 0.85
        ), m_noise

        # 9. Recursive WAV discovery in nested probe folders.
        rec_dir = tmp / "rec_audio"
        (rec_dir / "rally").mkdir(parents=True)
        (rec_dir / "freeroam").mkdir(parents=True)
        write_wav_multichannel(rec_dir / "rally" / "stage1.wav", sr, stereo, bit_depth=16)
        write_wav_multichannel(rec_dir / "freeroam" / "idle.wav", sr, stereo, bit_depth=16)
        found_wavs = _discover_wavs(rec_dir, recursive=True)
        assert sorted(found_wavs.keys()) == ["freeroam/idle", "rally/stage1"], found_wavs

    nc_ok, nc_notes = run_audio_negative_controls()
    for line in nc_notes:
        print(f"  {line}")
    assert nc_ok, f"Audio negative controls NC-A1..NC-A4 failed: {nc_notes}"

    print(
        f"diff-audio self-test PASSED: 24b/32f LUFS_d={m32['lufs_delta_db']:.4f}dB, "
        f"5.1_vs_bs775 LUFS_d={m_51['lufs_delta_db']:.4f}dB (score={m_51['score_pct']}%), "
        f"noise_m18_3band_matched FAIL (passed={m_noise['passed']}, max_oct={m_noise['max_oct_band_delta_db']:.1f}dB, "
        f"centroid_err={m_noise['centroid_rel_err_pct']:.1f}%, env_corr={m_noise['envelope_corr']:.3f}), "
        f"silent_onset={m_silent['onset_score']}, inverted_pass={m_inv['passed']}, recursive_wavs=2, NC-A1..A4=PASS"
    )
    return 0


def _load_optional_json(path_str: str) -> dict[str, Any] | None:
    if not path_str:
        return None
    p = Path(path_str)
    if not p.is_file():
        raise AudioValidationError(f"Missing telemetry JSON: {p}")
    return json.loads(p.read_text(encoding="utf-8"))


def _write_json_atomic(out_path: Path, payload: dict[str, Any]) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    tmp = tempfile.NamedTemporaryFile(dir=out_path.parent, delete=False, mode="w", encoding="utf-8")
    tmp_path = Path(tmp.name)
    try:
        with tmp:
            json.dump(payload, tmp, indent=2)
            tmp.write("\n")
        tmp_path.replace(out_path)
    finally:
        tmp_path.unlink(missing_ok=True)


def write_audio_report(out_path: Path, game: str, probes: list[dict[str, Any]], capture_source: str) -> dict[str, Any]:
    score_pct = round(sum(p["score_pct"] for p in probes) / len(probes), 2)
    report = {
        "game": game,
        "status": "measured",
        "capture_source": capture_source,
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "probes_compared": len(probes),
        "max_lufs_delta_db": round(max(p["lufs_delta_db"] for p in probes), 3),
        "min_envelope_corr": round(min(p["envelope_corr"] for p in probes), 4),
        "max_oct_band_delta_db": round(max(p["max_oct_band_delta_db"] for p in probes), 3),
        "max_centroid_rel_err_pct": round(max(p["centroid_rel_err_pct"] for p in probes), 2),
        "passed": all(p["passed"] for p in probes),
        "score_pct": score_pct,
        "probes": probes,
    }
    _write_json_atomic(out_path, report)
    return report


def main(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(description="SPVA Pillar 6 Audio, BS.1770-4 LUFS & Paired Live Audio Diff v2.")
    parser.add_argument("--self-test", action="store_true", help="Run synthetic & negative-control self-tests")
    parser.add_argument("--negative-control", action="store_true", help="Run mandatory NC-A1..NC-A4 audio negative controls")
    parser.add_argument("--game", default="fh1")
    parser.add_argument("--oracle-dir", default="")
    parser.add_argument("--shift-dir", default="")
    parser.add_argument("--oracle-wav", default="", help="Single-pair Oracle WAV path (enables paired live_v2 gate)")
    parser.add_argument("--native-wav", default="", help="Single-pair Native WAV path (enables paired live_v2 gate)")
    parser.add_argument("--oracle-telemetry", default="", help="Optional Oracle per-frame stem telemetry JSON")
    parser.add_argument("--native-telemetry", default="", help="Optional Native per-frame stem telemetry JSON")
    parser.add_argument("--scenario", default="gameplay", help="Scenario name for active-stem requirements")
    parser.add_argument("--skip-time-s", type=float, default=None, help="Track-skip timestamp in seconds")
    parser.add_argument("--require-telemetry", action="store_true", help="Hard-fail if stem telemetry JSON is missing")
    parser.add_argument("--mode", default="legacy", choices=("legacy", "live_v2"), help="Gate mode for directory diffs")
    parser.add_argument("--out-json", default="", help="Explicit output JSON report path")
    parser.add_argument("--fail-on-error", action="store_true", help="Exit 1 if report.passed is False")
    parser.add_argument("--strict-sample-rate", action="store_true", help="Fail instead of resampling if sr_o != sr_s")
    parser.add_argument(
        "--capture-source",
        default="offline",
        choices=("live_sdl_tap", "offline"),
        help="Record whether Shift WAVs came from the unified live SDL callback tap or offline render",
    )
    args = parser.parse_args(argv)

    if args.self_test:
        sys.exit(run_self_test())

    if args.negative_control:
        ok, notes = run_audio_negative_controls()
        for line in notes:
            print(line)
        sys.exit(0 if ok else 1)

    if args.oracle_wav or args.native_wav:
        if not args.oracle_wav or not args.native_wav:
            parser.error("Both --oracle-wav and --native-wav are required in single-pair mode")
        try:
            o_tel = _load_optional_json(args.oracle_telemetry)
            n_tel = _load_optional_json(args.native_telemetry)
            probe = compare_live_audio_pair(
                Path(args.oracle_wav),
                Path(args.native_wav),
                scenario=args.scenario,
                oracle_telemetry=o_tel,
                native_telemetry=n_tel,
                skip_time_s=args.skip_time_s,
                require_telemetry=args.require_telemetry,
                strict_sample_rate=args.strict_sample_rate,
            )
        except AudioValidationError as exc:
            print(f"[diff-audio] VALIDATION ERROR: {exc}", file=sys.stderr)
            sys.exit(2)
        out_path = Path(args.out_json) if args.out_json else (ROOT / "parity" / args.game / "audio_parity.json")
        report = write_audio_report(out_path, args.game, [probe], args.capture_source)
        status_str = "PASS" if probe["passed"] else "FAIL"
        print(
            f"[diff-audio live_v2] {args.game}/{args.scenario}: {status_str} "
            f"|ΔLUFS|={probe['lufs_delta_db']:.2f}dB mom_p95={probe['momentary_lufs_delta']['p95_delta_db']:.2f}dB "
            f"env={probe['envelope_corr']:.3f} oct_max={probe['max_oct_band_delta_db']:.2f}dB "
            f"lr={probe['stereo']['lr_balance_delta_db']:.2f}dB phase_d={probe['stereo']['interchannel_corr_delta']:.3f}"
        )
        for f in probe["failures"]:
            print(f"  FAIL: {f}", file=sys.stderr)
        sys.exit(0 if report["passed"] else 1)

    if not args.oracle_dir or not args.shift_dir:
        parser.error("--oracle-dir and --shift-dir (or --oracle-wav and --native-wav) are required")

    odir, sdir = Path(args.oracle_dir), Path(args.shift_dir)
    owavs = _discover_wavs(odir, recursive=True)
    swavs = _discover_wavs(sdir, recursive=True)
    common = sorted(set(owavs) & set(swavs))
    if not common:
        sys.exit(f"No matching .wav stems between {odir} and {sdir}")

    probes = []
    try:
        for k in common:
            if args.mode == "live_v2":
                o_side = owavs[k].with_suffix(".telemetry.json")
                if not o_side.is_file():
                    o_side = owavs[k].with_suffix(".json")
                n_side = swavs[k].with_suffix(".telemetry.json")
                if not n_side.is_file():
                    n_side = swavs[k].with_suffix(".json")
                o_tel = json.loads(o_side.read_text(encoding="utf-8")) if o_side.is_file() else None
                n_tel = json.loads(n_side.read_text(encoding="utf-8")) if n_side.is_file() else None
                probes.append(
                    compare_live_audio_pair(
                        owavs[k],
                        swavs[k],
                        scenario=k,
                        oracle_telemetry=o_tel,
                        native_telemetry=n_tel,
                        require_telemetry=args.require_telemetry,
                        strict_sample_rate=args.strict_sample_rate,
                    )
                )
            else:
                probes.append(
                    compare_audio_pair(owavs[k], swavs[k], probe_name=k, strict_sample_rate=args.strict_sample_rate)
                )
    except AudioValidationError as exc:
        print(f"[diff-audio] VALIDATION ERROR: {exc}", file=sys.stderr)
        sys.exit(2)

    out_path = Path(args.out_json) if args.out_json else (ROOT / "parity" / args.game / "audio_parity.json")
    report = write_audio_report(out_path, args.game, probes, args.capture_source)
    print(
        f"[diff-audio] {args.game}: {len(probes)} probes, max LUFS delta={report['max_lufs_delta_db']:.2f} dB, "
        f"min_env={report['min_envelope_corr']:.3f}, max_oct={report['max_oct_band_delta_db']:.2f} dB, "
        f"centroid_err={report['max_centroid_rel_err_pct']:.1f}% "
        f"-> {report['score_pct']:.2f}% (passed={report['passed']})"
    )
    if (args.mode == "live_v2" or args.fail_on_error) and not report["passed"]:
        sys.exit(1)


if __name__ == "__main__":
    main()
