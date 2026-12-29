#!/usr/bin/env python3
"""Self-Serve Playtest Session Triage Analyzer (FH1, FH2, FM3).

Analyzes a playtest recording directory produced by `-RecordSession`:
  - `session_manifest.json`
  - `timeline.jsonl`
  - `missing_ledger.jsonl`
  - `anomalies/` (JSON packets and/or subdirectories with audio/screenshot captures)
  - `bookmarks/BM_*/` (`bookmark.json`/`meta.json`, `xenos.png`, `native.png`,
    `audio_last10s_native.wav`, `audio_last10s_xenos.wav`)

Produces inside `<session_dir>`:
  - `bookmarks/BM_*/diff_heatmap.png` for every paired visual bookmark
  - `SESSION_REPORT.md` (human + agent-ready triage report with clickable relative links)
  - `issues_backlog.json` (structured ranked issue backlog)

Usage:
  python tools/analyze-playtest-session.py <session_dir>
"""
from __future__ import annotations

import argparse
import importlib.util
import json
import math
import sys
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

import numpy as np  # type: ignore
from PIL import Image  # type: ignore

ROOT = Path(__file__).resolve().parents[1]
DIFF_AUDIO_PATH = ROOT / "tools" / "parity" / "diff-audio.py"

RENDER_CATEGORY_NAMES: dict[int, str] = {
    1: "MISSING_TEXTURE",
    2: "MISSING_SHADER_TECH",
    3: "MISSING_MATERIAL_FALLBACK",
    4: "MISSING_CAR_PART",
    5: "MISSING_CAR_FALLBACK",
    6: "MISSING_UI4_TEXTURE",
    7: "MISSING_UI4_OPCODE",
    8: "MISSING_WORLD_ASSET",
    9: "MISSING_PARTICLE_PROP",
}

AUDIO_CATEGORY_NAMES: dict[int, str] = {
    1: "MISSING_FEV_EVENT",
    2: "MISSING_FSB_WAVE",
    3: "MISSING_XMA_MUSIC",
    4: "MISSING_VO_CUE",
    5: "MISSING_REVERB_XML",
    6: "MISSING_SURFACE",
    7: "AUDIO_STALL_DROPOUT",
}


def _load_diff_audio_module() -> Any:
    spec = importlib.util.spec_from_file_location("shift_diff_audio", str(DIFF_AUDIO_PATH))
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Unable to load diff-audio.py from {DIFF_AUDIO_PATH}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _read_json(path: Path) -> dict[str, Any]:
    if not path.exists():
        return {}
    try:
        data = json.loads(path.read_text(encoding="utf-8", errors="ignore"))
        return data if isinstance(data, dict) else {}
    except Exception:
        return {}


def _read_jsonl(path: Path) -> list[dict[str, Any]]:
    if not path.exists():
        return []
    rows: list[dict[str, Any]] = []
    for raw in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        raw = raw.strip()
        if not raw:
            continue
        try:
            obj = json.loads(raw)
            if isinstance(obj, dict):
                rows.append(obj)
        except Exception:
            continue
    return rows


def _srgb_to_lab(rgb_u8: np.ndarray) -> np.ndarray:
    """Vectorized sRGB uint8 [H, W, 3] -> CIE L*a*b* (D65) float64."""
    s = rgb_u8.astype(np.float64) / 255.0
    lin = np.where(s <= 0.04045, s / 12.92, ((s + 0.055) / 1.055) ** 2.4)
    r, g, b = lin[..., 0], lin[..., 1], lin[..., 2]
    x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047
    y = (0.2126729 * r + 0.7151522 * g + 0.0721750 * b) / 1.00000
    z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883
    eps = 216.0 / 24389.0
    kappa = 24389.0 / 27.0
    fx = np.where(x > eps, np.cbrt(np.maximum(x, 0.0)), (kappa * x + 16.0) / 116.0)
    fy = np.where(y > eps, np.cbrt(np.maximum(y, 0.0)), (kappa * y + 16.0) / 116.0)
    fz = np.where(z > eps, np.cbrt(np.maximum(z, 0.0)), (kappa * z + 16.0) / 116.0)
    L = 116.0 * fy - 16.0
    a = 500.0 * (fx - fy)
    b_ch = 200.0 * (fy - fz)
    return np.stack([L, a, b_ch], axis=-1)


def compute_ciede2000_map(rgb_a: np.ndarray, rgb_b: np.ndarray) -> np.ndarray:
    """Exact vectorized CIEDE2000 color difference map [H, W]."""
    lab1 = _srgb_to_lab(rgb_a)
    lab2 = _srgb_to_lab(rgb_b)
    L1, a1, b1 = lab1[..., 0], lab1[..., 1], lab1[..., 2]
    L2, a2, b2 = lab2[..., 0], lab2[..., 1], lab2[..., 2]
    C1 = np.sqrt(a1 * a1 + b1 * b1)
    C2 = np.sqrt(a2 * a2 + b2 * b2)
    C_bar = 0.5 * (C1 + C2)
    C_bar7 = C_bar ** 7
    G = 0.5 * (1.0 - np.sqrt(C_bar7 / (C_bar7 + 25.0 ** 7)))
    a1p = (1.0 + G) * a1
    a2p = (1.0 + G) * a2
    C1p = np.sqrt(a1p * a1p + b1 * b1)
    C2p = np.sqrt(a2p * a2p + b2 * b2)
    h1p = np.degrees(np.arctan2(b1, a1p)) % 360.0
    h2p = np.degrees(np.arctan2(b2, a2p)) % 360.0

    dLp = L2 - L1
    dCp = C2p - C1p
    c_prod = C1p * C2p
    dhp = h2p - h1p
    dhp = np.where(dhp > 180.0, dhp - 360.0, np.where(dhp < -180.0, dhp + 360.0, dhp))
    dhp = np.where(c_prod == 0.0, 0.0, dhp)
    dHp = 2.0 * np.sqrt(np.maximum(c_prod, 0.0)) * np.sin(np.radians(0.5 * dhp))

    L_bar_p = 0.5 * (L1 + L2)
    C_bar_p = 0.5 * (C1p + C2p)
    h_sum = h1p + h2p
    h_diff = np.abs(h1p - h2p)
    h_bar_p = np.where(
        c_prod == 0.0,
        h_sum,
        np.where(
            h_diff <= 180.0,
            0.5 * h_sum,
            np.where(h_sum < 360.0, 0.5 * (h_sum + 360.0), 0.5 * (h_sum - 360.0)),
        ),
    )
    T = (
        1.0
        - 0.17 * np.cos(np.radians(h_bar_p - 30.0))
        + 0.24 * np.cos(np.radians(2.0 * h_bar_p))
        + 0.32 * np.cos(np.radians(3.0 * h_bar_p + 6.0))
        - 0.20 * np.cos(np.radians(4.0 * h_bar_p - 63.0))
    )
    d_theta = 30.0 * np.exp(-(((h_bar_p - 275.0) / 25.0) ** 2))
    C_bar_p7 = C_bar_p ** 7
    R_C = 2.0 * np.sqrt(C_bar_p7 / (C_bar_p7 + 25.0 ** 7))
    L50_2 = (L_bar_p - 50.0) ** 2
    S_L = 1.0 + (0.015 * L50_2) / np.sqrt(20.0 + L50_2)
    S_C = 1.0 + 0.045 * C_bar_p
    S_H = 1.0 + 0.015 * C_bar_p * T
    R_T = -np.sin(np.radians(2.0 * d_theta)) * R_C

    tL = dLp / S_L
    tC = dCp / S_C
    tH = dHp / S_H
    return np.sqrt(np.maximum(tL * tL + tC * tC + tH * tH + R_T * tC * tH, 0.0))


def _box_mean(img: np.ndarray, k: int = 7) -> np.ndarray:
    """Fast separable box filter using summed-area tables (no scipy dependency)."""
    pad = k // 2
    p = np.pad(img, ((pad, pad), (pad, pad)), mode="reflect")
    cs = np.cumsum(np.cumsum(p, axis=0), axis=1)
    cs = np.pad(cs, ((1, 0), (1, 0)), mode="constant", constant_values=0.0)
    h, w = img.shape
    return (cs[k : h + k, k : w + k] - cs[:h, k : w + k] - cs[k : h + k, :w] + cs[:h, :w]) / float(k * k)


def _ssim_cs_maps(x: np.ndarray, y: np.ndarray, k: int = 7) -> tuple[np.ndarray, np.ndarray]:
    c1 = (0.01 * 255.0) ** 2
    c2 = (0.03 * 255.0) ** 2
    mx = _box_mean(x, k)
    my = _box_mean(y, k)
    vx = np.maximum(_box_mean(x * x, k) - mx * mx, 0.0)
    vy = np.maximum(_box_mean(y * y, k) - my * my, 0.0)
    vxy = _box_mean(x * y, k) - mx * my
    lum = (2.0 * mx * my + c1) / (mx * mx + my * my + c1)
    cs = (2.0 * vxy + c2) / (vx + vy + c2)
    return lum * cs, cs


def _downsample_2x(img: np.ndarray) -> np.ndarray:
    h = (img.shape[0] // 2) * 2
    w = (img.shape[1] // 2) * 2
    if h < 8 or w < 8:
        return img
    sub = img[:h, :w]
    return 0.25 * (sub[0::2, 0::2] + sub[1::2, 0::2] + sub[0::2, 1::2] + sub[1::2, 1::2])


def compute_ms_ssim(luma_a: np.ndarray, luma_b: np.ndarray) -> float:
    weights = [0.0448, 0.2856, 0.3001, 0.2363, 0.1333]
    a, b = luma_a, luma_b
    mcs: list[float] = []
    last_ssim = 1.0
    for idx, _ in enumerate(weights):
        ssim_map, cs_map = _ssim_cs_maps(a, b, k=7)
        if idx == len(weights) - 1 or min(a.shape) < 16:
            last_ssim = float(np.clip(np.mean(ssim_map), 1e-6, 1.0))
            break
        mcs.append(float(np.clip(np.mean(cs_map), 1e-6, 1.0)))
        a = _downsample_2x(a)
        b = _downsample_2x(b)
    used_w = weights[: len(mcs)]
    rem_w = 1.0 - sum(used_w)
    prod = last_ssim ** max(rem_w, 1e-4)
    for v, w in zip(mcs, used_w):
        prod *= v ** w
    return float(np.clip(prod, 0.0, 1.0))


def _write_diff_heatmap(
    native_rgb: np.ndarray,
    de_map: np.ndarray,
    ssim_map: np.ndarray,
    out_path: Path,
    tile_sz: int = 32,
) -> dict[str, Any]:
    """Compute p05 tile SSIM, find worst tile, and save an error-overlay `diff_heatmap.png`."""
    h, w = de_map.shape
    tile_ssims: list[float] = []
    worst_tile = {"x": 0, "y": 0, "ssim": 1.0, "de00": 0.0}
    heat = np.zeros((h, w, 3), dtype=np.float64)
    err_norm = np.clip(0.55 * (de_map / 25.0) + 0.45 * (1.0 - np.clip(ssim_map, 0.0, 1.0)), 0.0, 1.0)
    # Green -> Yellow -> Red ramp on error magnitude, blended over dimmed native frame.
    heat[..., 0] = np.clip(err_norm * 2.0, 0.0, 1.0) * 255.0
    heat[..., 1] = np.clip(2.0 - err_norm * 2.0, 0.0, 1.0) * 220.0
    heat[..., 2] = np.clip(0.25 - err_norm * 0.5, 0.0, 1.0) * 180.0
    alpha = np.clip(0.18 + 0.72 * err_norm, 0.18, 0.90)[..., None]
    blended = np.clip(native_rgb.astype(np.float64) * (1.0 - alpha) + heat * alpha, 0.0, 255.0).astype(np.uint8)

    for ty in range(0, h, tile_sz):
        y1 = min(h, ty + tile_sz)
        for tx in range(0, w, tile_sz):
            x1 = min(w, tx + tile_sz)
            ts = float(np.mean(ssim_map[ty:y1, tx:x1]))
            tde = float(np.mean(de_map[ty:y1, tx:x1]))
            tile_ssims.append(ts)
            if ts < worst_tile["ssim"]:
                worst_tile = {"x": tx, "y": ty, "ssim": round(ts, 4), "de00": round(tde, 2)}

    # Draw a bright cyan box around the worst tile for instant visual inspection.
    wx, wy = worst_tile["x"], worst_tile["y"]
    wx1, wy1 = min(w - 1, wx + tile_sz), min(h - 1, wy + tile_sz)
    if wx1 > wx and wy1 > wy:
        blended[wy : min(h, wy + 2), wx:wx1] = (0, 255, 255)
        blended[max(0, wy1 - 2) : wy1, wx:wx1] = (0, 255, 255)
        blended[wy:wy1, wx : min(w, wx + 2)] = (0, 255, 255)
        blended[wy:wy1, max(0, wx1 - 2) : wx1] = (0, 255, 255)

    Image.fromarray(blended, mode="RGB").save(out_path)
    p05 = float(np.percentile(tile_ssims, 5)) if tile_ssims else 1.0
    return {"p05_tile_ssim": round(p05, 4), "worst_tile": worst_tile}


def analyze_visual_pair(xenos_path: Path, native_path: Path, heatmap_path: Path) -> dict[str, Any]:
    ix = Image.open(xenos_path).convert("RGB")
    in_im = Image.open(native_path).convert("RGB")
    if in_im.size != ix.size:
        in_im = in_im.resize(ix.size, Image.BILINEAR)
    ax = np.asarray(ix, dtype=np.uint8)
    an = np.asarray(in_im, dtype=np.uint8)
    yx = 0.2126 * ax[..., 0] + 0.7152 * ax[..., 1] + 0.0722 * ax[..., 2]
    yn = 0.2126 * an[..., 0] + 0.7152 * an[..., 1] + 0.0722 * an[..., 2]
    ms_ssim = compute_ms_ssim(yx, yn)
    ssim_map, _ = _ssim_cs_maps(yx, yn, k=7)
    de_map = compute_ciede2000_map(ax, an)
    tile_info = _write_diff_heatmap(an, de_map, ssim_map, heatmap_path)
    return {
        "ms_ssim": round(ms_ssim, 4),
        "de00_mean": round(float(np.mean(de_map)), 3),
        "de00_p95": round(float(np.percentile(de_map, 95)), 3),
        "p05_tile_ssim": tile_info["p05_tile_ssim"],
        "luma_bias": round(float(np.mean(yn - yx)), 3),
        "worst_tile": tile_info["worst_tile"],
        "heatmap": heatmap_path.name,
    }


def detect_silence_gaps_ms(sr: int, samples: np.ndarray, min_gap_ms: float = 50.0, thresh_dbfs: float = -65.0) -> list[dict[str, float]]:
    """Scan stereo/mono PCM for interior silence/dropout gaps exceeding `min_gap_ms`."""
    if sr <= 0 or samples.size == 0:
        return []
    mono = np.mean(np.abs(samples), axis=1) if samples.ndim == 2 else np.abs(samples)
    win = max(1, int(round(0.010 * sr)))  # 10 ms blocks
    n_blk = len(mono) // win
    if n_blk < 3:
        return []
    rms = np.sqrt(np.mean(mono[: n_blk * win].reshape(n_blk, win) ** 2, axis=1))
    lin_thresh = 10.0 ** (thresh_dbfs / 20.0)
    active = rms > lin_thresh
    if not np.any(active):
        return [{"start_ms": 0.0, "duration_ms": round(n_blk * 10.0, 1)}]
    first_on = int(np.argmax(active))
    last_on = n_blk - 1 - int(np.argmax(active[::-1]))
    gaps: list[dict[str, float]] = []
    cur_start: int | None = None
    for i in range(first_on, last_on + 1):
        if not active[i]:
            if cur_start is None:
                cur_start = i
        elif cur_start is not None:
            dur = (i - cur_start) * 10.0
            if dur > min_gap_ms:
                gaps.append({"start_ms": round(cur_start * 10.0, 1), "duration_ms": round(dur, 1)})
            cur_start = None
    return gaps


def analyze_single_wav(diff_mod: Any, wav_path: Path) -> dict[str, Any]:
    sr, data = diff_mod.read_wav_multichannel(wav_path)
    mono = data.mean(axis=1) if data.ndim == 2 else data
    rms_db = float(diff_mod.rms_db_1d(mono))
    pk_db = float(diff_mod.peak_db(data))
    clipped = int(np.sum(np.abs(data) >= 0.999))
    gaps = detect_silence_gaps_ms(sr, data, min_gap_ms=50.0)
    return {
        "sample_rate": sr,
        "duration_s": round(len(mono) / float(max(1, sr)), 3),
        "rms_dbfs": round(rms_db, 2),
        "peak_dbfs": round(pk_db, 2),
        "clipped_samples": clipped,
        "dropout_gaps_gt50ms": gaps,
        "dropout_count": len(gaps),
    }


def analyze_audio_capture(diff_mod: Any, native_wav: Path | None, xenos_wav: Path | None) -> dict[str, Any] | None:
    if native_wav and native_wav.exists() and xenos_wav and xenos_wav.exists():
        res = diff_mod.compare_audio_pair(xenos_wav, native_wav, probe_name="bookmark")
        n_scan = analyze_single_wav(diff_mod, native_wav)
        x_scan = analyze_single_wav(diff_mod, xenos_wav)
        return {
            "paired": True,
            "lufs_delta_db": round(float(res.get("lufs_delta_db", 0.0)), 3),
            "oracle_lufs": round(float(res.get("oracle_lufs", -96.0)), 2),
            "native_lufs": round(float(res.get("shift_lufs", -96.0)), 2),
            "envelope_corr": round(float(res.get("envelope_corr", 0.0)), 4),
            "max_oct_db": round(float(res.get("max_oct_band_delta_db", 0.0)), 3),
            "lr_corr_delta": round(float(res.get("stereo", {}).get("interchannel_corr_delta", 0.0)), 4),
            "score_pct": round(float(res.get("score_pct", 0.0)), 2),
            "native_dropout_count": n_scan["dropout_count"],
            "xenos_dropout_count": x_scan["dropout_count"],
            "native_dropouts": n_scan["dropout_gaps_gt50ms"],
            "native_clipped_samples": n_scan["clipped_samples"],
        }
    if native_wav and native_wav.exists():
        scan = analyze_single_wav(diff_mod, native_wav)
        scan["paired"] = False
        return scan
    return None


def _bookmark_severity(bm: dict[str, Any]) -> float:
    score = 0.0
    vis = bm.get("visual")
    if isinstance(vis, dict):
        score += (1.0 - float(vis.get("ms_ssim", 1.0))) * 100.0
        score += float(vis.get("de00_mean", 0.0)) * 2.5
        score += max(0.0, 0.85 - float(vis.get("p05_tile_ssim", 1.0))) * 60.0
    aud = bm.get("audio")
    if isinstance(aud, dict):
        if aud.get("paired"):
            score += float(aud.get("lufs_delta_db", 0.0)) * 5.0
            score += float(aud.get("max_oct_db", 0.0)) * 2.0
            score += max(0.0, 1.0 - float(aud.get("envelope_corr", 1.0))) * 25.0
            score += int(aud.get("native_dropout_count", 0)) * 18.0
        else:
            score += int(aud.get("dropout_count", 0)) * 18.0
            if int(aud.get("clipped_samples", 0)) > 10:
                score += 10.0
    if bm.get("tags"):
        score += 5.0
    return round(score, 2)


def _ingest_missing_row(
    row: dict[str, Any],
    render_agg: dict[tuple[str, str], dict[str, Any]],
    audio_agg: dict[tuple[str, str], dict[str, Any]],
) -> None:
    domain = str(row.get("domain", row.get("source", ""))).lower()
    raw_cat = row.get("category", 0)
    cat_int = int(raw_cat) if isinstance(raw_cat, (int, float)) else 0
    if not domain:
        if isinstance(raw_cat, str) and ("AUDIO" in raw_cat.upper() or "FEV" in raw_cat.upper() or "XMA" in raw_cat.upper()):
            domain = "audio"
        else:
            domain = "render"
    is_audio = domain == "audio"
    cat_name = (
        str(raw_cat)
        if isinstance(raw_cat, str) and raw_cat
        else (AUDIO_CATEGORY_NAMES if is_audio else RENDER_CATEGORY_NAMES).get(cat_int, f"CAT_{cat_int}")
    )
    key = str(row.get("key", "<unnamed>"))
    detail = str(row.get("detail", ""))
    cnt = max(1, int(row.get("count", 1)))
    first_f = int(row.get("first_frame", row.get("frame_seq", 0)) or 0)
    last_f = int(row.get("last_frame", first_f) or first_f)
    car_id = int(row.get("car_id", 0) or 0)
    wpos = row.get("world_pos", [0.0, 0.0, 0.0])

    target = audio_agg if is_audio else render_agg
    lk = (cat_name, key)
    if lk not in target:
        target[lk] = {
            "domain": "audio" if is_audio else "render",
            "category": cat_name,
            "key": key,
            "detail": detail,
            "count": cnt,
            "first_frame": first_f,
            "last_frame": last_f,
            "car_id": car_id,
            "world_pos": wpos,
        }
    else:
        cur = target[lk]
        cur["count"] = max(int(cur["count"]), cnt) if row.get("cumulative") else (int(cur["count"]) + cnt)
        if first_f > 0 and (cur["first_frame"] == 0 or first_f < cur["first_frame"]):
            cur["first_frame"] = first_f
        if last_f > cur["last_frame"]:
            cur["last_frame"] = last_f
        if detail and not cur["detail"]:
            cur["detail"] = detail


def _rel_link(session_dir: Path, path: Path | None) -> str:
    if not path or not path.exists():
        return "-"
    rel = path.relative_to(session_dir).as_posix()
    return f"[{path.name}]({rel})"


def analyze_session(session_dir: Path) -> dict[str, Any]:
    diff_mod = _load_diff_audio_module()
    manifest = _read_json(session_dir / "session_manifest.json")
    timeline = _read_jsonl(session_dir / "timeline.jsonl")
    ledger_rows = _read_jsonl(session_dir / "missing_ledger.jsonl")

    render_agg: dict[tuple[str, str], dict[str, Any]] = {}
    audio_agg: dict[tuple[str, str], dict[str, Any]] = {}
    for row in ledger_rows:
        _ingest_missing_row(row, render_agg, audio_agg)

    # Scan bookmarks/BM_*
    bookmarks: list[dict[str, Any]] = []
    bm_root = session_dir / "bookmarks"
    if bm_root.exists():
        for bm_dir in sorted(p for p in bm_root.iterdir() if p.is_dir()):
            meta = _read_json(bm_dir / "bookmark.json") or _read_json(bm_dir / "meta.json")
            bm_id = str(meta.get("id", bm_dir.name))
            tags = meta.get("tags", [])
            if isinstance(tags, str):
                tags = [t.strip() for t in tags.split(",") if t.strip()]
            note = str(meta.get("note", meta.get("notes", "")))
            xenos_png = bm_dir / "xenos.png"
            native_png = bm_dir / "native.png"
            heatmap_png = bm_dir / "diff_heatmap.png"
            vis = analyze_visual_pair(xenos_png, native_png, heatmap_png) if (xenos_png.exists() and native_png.exists()) else None
            aud = analyze_audio_capture(
                diff_mod,
                bm_dir / "audio_last10s_native.wav",
                bm_dir / "audio_last10s_xenos.wav",
            )
            for row in meta.get("missing_events", []):
                if isinstance(row, dict):
                    _ingest_missing_row(row, render_agg, audio_agg)
            entry: dict[str, Any] = {
                "id": bm_id,
                "dir": bm_dir.relative_to(session_dir).as_posix(),
                "frame_seq": int(meta.get("frame_seq", 0) or 0),
                "world": str(meta.get("world", manifest.get("world", ""))),
                "car": str(meta.get("car", meta.get("car_media", ""))),
                "tags": tags,
                "note": note,
                "visual": vis,
                "audio": aud,
                "files": {
                    "native_png": native_png.relative_to(session_dir).as_posix() if native_png.exists() else None,
                    "xenos_png": xenos_png.relative_to(session_dir).as_posix() if xenos_png.exists() else None,
                    "diff_heatmap": heatmap_png.relative_to(session_dir).as_posix() if heatmap_png.exists() else None,
                    "audio_native": (bm_dir / "audio_last10s_native.wav").relative_to(session_dir).as_posix()
                    if (bm_dir / "audio_last10s_native.wav").exists()
                    else None,
                    "audio_xenos": (bm_dir / "audio_last10s_xenos.wav").relative_to(session_dir).as_posix()
                    if (bm_dir / "audio_last10s_xenos.wav").exists()
                    else None,
                },
            }
            entry["severity"] = _bookmark_severity(entry)
            bookmarks.append(entry)
    bookmarks.sort(key=lambda b: (-float(b["severity"]), b["id"]))

    # Scan anomalies/ and timeline.jsonl for hitches, unexpected Xenos fallbacks, and audio anomalies.
    xenos_fallbacks: list[dict[str, Any]] = []
    hitches: list[dict[str, Any]] = []
    audio_anomalies: list[dict[str, Any]] = []
    for row in timeline:
        ft = float(row.get("frame_ms", row.get("dt_ms", 0.0)) or 0.0)
        if ft >= 50.0 or row.get("hitch"):
            hitches.append(
                {
                    "frame_seq": int(row.get("frame_seq", 0) or 0),
                    "frame_ms": round(ft, 2),
                    "world": str(row.get("world", "")),
                    "reason": str(row.get("reason", "frame_hitch")),
                }
            )
        if row.get("unexpected_xenos_fallback") or (
            row.get("renderer") == "xenos" and row.get("gameplay_3d") and not row.get("expected_xenos")
        ):
            xenos_fallbacks.append(
                {
                    "frame_seq": int(row.get("frame_seq", 0) or 0),
                    "reason": str(row.get("fallback_reason", row.get("reason", "unexpected_xenos_fallback"))),
                    "world": str(row.get("world", "")),
                    "game_mode": row.get("game_mode"),
                }
            )

    anom_root = session_dir / "anomalies"
    if anom_root.exists():
        for item in sorted(anom_root.iterdir()):
            if item.is_file() and item.suffix.lower() == ".json":
                meta = _read_json(item)
                kind = str(meta.get("kind", meta.get("type", ""))).lower()
                if "hitch" in kind or float(meta.get("frame_ms", 0.0) or 0.0) >= 50.0:
                    hitches.append(
                        {
                            "frame_seq": int(meta.get("frame_seq", 0) or 0),
                            "frame_ms": round(float(meta.get("frame_ms", 0.0) or 0.0), 2),
                            "world": str(meta.get("world", "")),
                            "reason": str(meta.get("reason", item.stem)),
                        }
                    )
                if "xenos" in kind or "fallback" in kind:
                    xenos_fallbacks.append(
                        {
                            "frame_seq": int(meta.get("frame_seq", 0) or 0),
                            "reason": str(meta.get("reason", item.stem)),
                            "world": str(meta.get("world", "")),
                            "game_mode": meta.get("game_mode"),
                        }
                    )
            elif item.is_dir():
                meta = _read_json(item / "anomaly.json") or _read_json(item / "meta.json")
                aud = analyze_audio_capture(
                    diff_mod,
                    item / "audio_last10s_native.wav",
                    item / "audio_last10s_xenos.wav",
                )
                if aud:
                    audio_anomalies.append(
                        {
                            "id": item.name,
                            "dir": item.relative_to(session_dir).as_posix(),
                            "reason": str(meta.get("reason", meta.get("kind", item.name))),
                            "audio": aud,
                        }
                    )
                if meta.get("frame_ms") and float(meta["frame_ms"]) >= 50.0:
                    hitches.append(
                        {
                            "frame_seq": int(meta.get("frame_seq", 0) or 0),
                            "frame_ms": round(float(meta["frame_ms"]), 2),
                            "world": str(meta.get("world", "")),
                            "reason": str(meta.get("reason", item.name)),
                        }
                    )
                if "xenos" in str(meta.get("kind", "")).lower():
                    xenos_fallbacks.append(
                        {
                            "frame_seq": int(meta.get("frame_seq", 0) or 0),
                            "reason": str(meta.get("reason", item.name)),
                            "world": str(meta.get("world", "")),
                            "game_mode": meta.get("game_mode"),
                        }
                    )

    hitches.sort(key=lambda h: (-float(h["frame_ms"]), int(h["frame_seq"])))
    missing_render = sorted(render_agg.values(), key=lambda x: (-int(x["count"]), x["category"], x["key"]))
    missing_audio = sorted(audio_agg.values(), key=lambda x: (-int(x["count"]), x["category"], x["key"]))

    # Build unified ranked issues backlog.
    ranked_issues: list[dict[str, Any]] = []
    for bm in bookmarks:
        if bm["severity"] > 10.0 or bm["tags"]:
            ranked_issues.append(
                {
                    "type": "bookmark",
                    "id": bm["id"],
                    "severity": bm["severity"],
                    "tags": bm["tags"],
                    "note": bm["note"],
                    "visual": bm["visual"],
                    "audio": bm["audio"],
                }
            )
    for m in missing_render:
        ranked_issues.append({"type": "missing_render", "severity": round(10.0 + math.log2(m["count"] + 1) * 6.0, 2), **m})
    for m in missing_audio:
        ranked_issues.append({"type": "missing_audio", "severity": round(10.0 + math.log2(m["count"] + 1) * 6.0, 2), **m})
    for a in audio_anomalies:
        ad = a["audio"]
        drops = int(ad.get("native_dropout_count", ad.get("dropout_count", 0)))
        if drops > 0 or int(ad.get("clipped_samples", ad.get("native_clipped_samples", 0))) > 10:
            ranked_issues.append({"type": "audio_anomaly", "severity": round(15.0 + drops * 18.0, 2), **a})
    for xf in xenos_fallbacks:
        ranked_issues.append({"type": "xenos_fallback", "severity": 40.0, **xf})
    for h in hitches[:20]:
        ranked_issues.append({"type": "frame_hitch", "severity": round(min(60.0, h["frame_ms"] / 4.0), 2), **h})
    ranked_issues.sort(key=lambda x: -float(x["severity"]))

    backlog = {
        "schema": "shift.playtest_triage.v1",
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "session": manifest,
        "summary": {
            "bookmark_count": len(bookmarks),
            "missing_render_unique": len(missing_render),
            "missing_audio_unique": len(missing_audio),
            "audio_anomaly_count": len(audio_anomalies),
            "xenos_fallback_count": len(xenos_fallbacks),
            "hitch_count": len(hitches),
            "ranked_issue_count": len(ranked_issues),
        },
        "bookmarks": bookmarks,
        "missing_render": missing_render,
        "missing_audio": missing_audio,
        "audio_anomalies": audio_anomalies,
        "xenos_fallbacks": xenos_fallbacks,
        "hitches": hitches[:50],
        "ranked_issues": ranked_issues,
    }

    (session_dir / "issues_backlog.json").write_text(json.dumps(backlog, indent=2) + "\n", encoding="utf-8")
    _write_session_report_md(session_dir, backlog)
    return backlog


def _write_session_report_md(session_dir: Path, backlog: dict[str, Any]) -> None:
    sess = backlog["session"]
    summ = backlog["summary"]
    lines: list[str] = [
        f"# Playtest Session Triage Report — {sess.get('title', sess.get('game', 'ForzaTech'))}",
        "",
        f"- **Generated:** `{backlog['generated_at']}`",
        f"- **World / Car:** `{sess.get('world', 'unknown')}` / `{sess.get('car', 'unknown')}`",
        f"- **Summary:** `{summ['bookmark_count']}` bookmarks, `{summ['missing_render_unique']}` missing render/UI4 keys, "
        f"`{summ['missing_audio_unique']}` missing audio cues, `{summ['xenos_fallback_count']}` unexpected Xenos fallbacks, "
        f"`{summ['hitch_count']}` hitches (`>= 50 ms`).",
        "",
        "## Bookmarks (Ranked by Worst Visual / Audio Delta)",
        "",
    ]
    if backlog["bookmarks"]:
        lines.append("| Bookmark | Severity | Tags & Note | MS-SSIM / dE00 / p05 | Audio Delta / Dropouts | Artifacts |")
        lines.append("|---|---:|---|---|---|---|")
        for bm in backlog["bookmarks"]:
            vis = bm.get("visual") or {}
            aud = bm.get("audio") or {}
            vis_s = (
                f"`{vis['ms_ssim']:.4f}` / `{vis['de00_mean']:.2f}` / `{vis['p05_tile_ssim']:.4f}` (luma `{vis['luma_bias']:+.1f}`)"
                if vis
                else "-"
            )
            if aud and aud.get("paired"):
                aud_s = (
                    f"|ΔLUFS| `{aud['lufs_delta_db']:.2f} dB`, env `{aud['envelope_corr']:.3f}`, "
                    f"oct `{aud['max_oct_db']:.2f} dB`, lr `{aud['lr_corr_delta']:.3f}`, drops `{aud['native_dropout_count']}`"
                )
            elif aud:
                aud_s = f"RMS `{aud['rms_dbfs']:.1f} dBFS`, clip `{aud['clipped_samples']}`, drops `{aud['dropout_count']}`"
            else:
                aud_s = "-"
            files = bm["files"]
            links = [
                _rel_link(session_dir, session_dir / files[k])
                for k in ("native_png", "xenos_png", "diff_heatmap", "audio_native", "audio_xenos")
                if files.get(k)
            ]
            tag_str = ", ".join(f"`{t}`" for t in bm["tags"]) if bm["tags"] else "-"
            if bm["note"]:
                tag_str = f"{tag_str}: {bm['note']}" if tag_str != "-" else bm["note"]
            lines.append(f"| `{bm['id']}` | {bm['severity']:.1f} | {tag_str} | {vis_s} | {aud_s} | {' '.join(links) or '-'} |")
    else:
        lines.append("_No bookmarks recorded._")

    lines += ["", "## Missing Render / UI4 Assets (Sorted by Hit Count)", ""]
    if backlog["missing_render"]:
        lines.append("| Category | Key | Hits | First..Last Frame | Detail |")
        lines.append("|---|---|---:|---|---|")
        for m in backlog["missing_render"]:
            lines.append(
                f"| `{m['category']}` | `{m['key']}` | {m['count']} | `{m['first_frame']}..{m['last_frame']}` | {m['detail'] or '-'} |"
            )
    else:
        lines.append("_None recorded._")

    lines += ["", "## Missing Audio Cues & Dropouts (Sorted by Hit Count)", ""]
    if backlog["missing_audio"] or backlog["audio_anomalies"]:
        lines.append("| Category | Key / Anomaly | Hits / Drops | Detail |")
        lines.append("|---|---|---:|---|")
        for m in backlog["missing_audio"]:
            lines.append(f"| `{m['category']}` | `{m['key']}` | {m['count']} | {m['detail'] or '-'} |")
        for a in backlog["audio_anomalies"]:
            ad = a["audio"]
            drops = ad.get("native_dropout_count", ad.get("dropout_count", 0))
            lines.append(f"| `AUDIO_ANOMALY` | `{a['id']}` | {drops} | {a['reason']} |")
    else:
        lines.append("_None recorded._")

    lines += ["", "## Unexpected Xenos Fallbacks", ""]
    if backlog["xenos_fallbacks"]:
        lines.append("| Frame | World | Game Mode | Reason |")
        lines.append("|---:|---|---|---|")
        for xf in backlog["xenos_fallbacks"]:
            lines.append(f"| {xf['frame_seq']} | `{xf['world']}` | `{xf['game_mode']}` | {xf['reason']} |")
    else:
        lines.append("_None recorded._")

    lines += ["", "## Worst Frame Hitches (>= 50 ms)", ""]
    if backlog["hitches"]:
        lines.append("| Frame | Frame Time (ms) | World | Reason |")
        lines.append("|---:|---:|---|---|")
        for h in backlog["hitches"][:20]:
            lines.append(f"| {h['frame_seq']} | {h['frame_ms']:.2f} | `{h['world']}` | {h['reason']} |")
    else:
        lines.append("_None recorded._")

    (session_dir / "SESSION_REPORT.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Analyze a ForzaTech playtest recording session.")
    ap.add_argument("session_dir", type=Path, help="Path to recorded session directory")
    args = ap.parse_args(argv)
    if not args.session_dir.is_dir():
        print(f"error: session directory not found: {args.session_dir}", file=sys.stderr)
        return 2
    backlog = analyze_session(args.session_dir)
    s = backlog["summary"]
    print(
        f"SESSION_REPORT.md & issues_backlog.json written to {args.session_dir} "
        f"(bookmarks={s['bookmark_count']}, missing_render={s['missing_render_unique']}, "
        f"missing_audio={s['missing_audio_unique']}, xenos_fallbacks={s['xenos_fallback_count']}, "
        f"hitches={s['hitch_count']})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
