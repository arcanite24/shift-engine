#!/usr/bin/env python3
"""SPVA Pillar 4 & 5 — Automated Render & UI Visual Diff Driver.

Compares matched PNG / PPM pairs between `.local/truth/<game>/oracles/<suite>/`
and Shift Engine `--headless --parity-retail` captures:
  - Pillar 4 (`--suite render`):
      * True 8x8 sliding-window luminance SSIM (`mean_ssim`, `p05_window_ssim`,
        `worst_tile_ssim` + `(x, y)` coordinates)
      * CIEDE2000 perceptual color difference (`mean_delta_e00`, `p95_delta_e00`)
      * Edge-gradient / FLIP-style perceptual error (`flip_edge_error`)
      * Amplified diff heatmap PNGs saved to `.local/truth/<game>/reports/latest/diffs/`
  - Pillar 5 (`--suite ui`):
      * Delegates masked SSIM + anchor IoU + filmstrip scoring directly to
        `tools/ui-parity-diff.py` (`evaluate_batch_manifest`)
      * Diffs optional `<shot>.ui.json` semantic UI4 node trees (100% text match,
        node count, active `.bgf` slide match, `median_anchor_px`, `p95_anchor_px`)
  - Writes `parity/<game>/render_parity.json` or `parity/<game>/ui_parity.json`

Usage:
  python tools/parity/diff-visual.py --game fh1 --suite render --oracle-dir <dirA> --shift-dir <dirB>
  python tools/parity/diff-visual.py --game fh1 --suite ui --oracle-dir <dirA> --shift-dir <dirB>
  python tools/parity/diff-visual.py --self-test
"""
from __future__ import annotations

import argparse
import fnmatch
import importlib.util
import json
import math
import statistics
import struct
import sys
import tempfile
import tomllib
import zlib
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

try:
    import numpy as np  # type: ignore

    HAS_NUMPY = True
except ImportError:
    np = None  # type: ignore
    HAS_NUMPY = False

ROOT = Path(__file__).resolve().parents[2]
UI_DIFF_SCRIPT = ROOT / "tools" / "ui-parity-diff.py"


def _load_ui_diff_module():
    spec = importlib.util.spec_from_file_location("ui_parity_diff_mod", UI_DIFF_SCRIPT)
    assert spec and spec.loader
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)  # type: ignore[union-attr]
    return mod


def _read_ppm_bytes(path: Path) -> tuple[int, int, bytes]:
    data = path.read_bytes()
    pos = 0
    n = len(data)

    def tok() -> bytes:
        nonlocal pos
        while pos < n:
            b = data[pos : pos + 1]
            if b in b" \t\r\n":
                pos += 1
            elif b == b"#":
                while pos < n and data[pos : pos + 1] != b"\n":
                    pos += 1
            else:
                break
        start = pos
        while pos < n and data[pos : pos + 1] not in b" \t\r\n#":
            pos += 1
        return data[start:pos]

    magic = tok()
    w = int(tok())
    h = int(tok())
    maxval = int(tok())
    if maxval != 255:
        raise ValueError(f"Unsupported PPM maxval={maxval}: {path}")
    if magic == b"P6":
        if pos < n and data[pos : pos + 1] in b" \t\r\n":
            pos += 1
        rgb = data[pos : pos + w * h * 3]
        if len(rgb) != w * h * 3:
            raise ValueError(f"Truncated P6 PPM: {path}")
        return w, h, rgb
    if magic == b"P3":
        vals = bytearray(int(tok()) & 0xFF for _ in range(w * h * 3))
        return w, h, bytes(vals)
    raise ValueError(f"Unsupported PPM header {magic!r}: {path}")


def _encode_png_rgb_bytes(w: int, h: int, rgb: bytes) -> bytes:
    def chunk(ctype: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + ctype + data + struct.pack(">I", zlib.crc32(ctype + data) & 0xFFFFFFFF)

    stride = w * 3
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw.extend(rgb[y * stride : (y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")


def load_image_array(path: Path) -> tuple[int, int, Any]:
    """Load `.png` or `.ppm` into an `(H, W, 3)` float64 numpy array (or flat RGB tuple list if numpy missing)."""
    suffix = path.suffix.lower()
    if suffix == ".ppm":
        try:
            from PIL import Image  # type: ignore

            with Image.open(path) as img:
                rgb = img.convert("RGB")
                if HAS_NUMPY:
                    arr = np.asarray(rgb, dtype=np.float64)
                    return rgb.width, rgb.height, arr
                return rgb.width, rgb.height, list(rgb.getdata())
        except ImportError:
            w, h, raw = _read_ppm_bytes(path)
            if HAS_NUMPY:
                arr = np.frombuffer(raw, dtype=np.uint8).reshape((h, w, 3)).astype(np.float64)
                return w, h, arr
            return w, h, [(raw[i], raw[i + 1], raw[i + 2]) for i in range(0, len(raw), 3)]

    try:
        from PIL import Image  # type: ignore

        with Image.open(path) as img:
            rgb = img.convert("RGB")
            if HAS_NUMPY:
                arr = np.asarray(rgb, dtype=np.float64)
                return rgb.width, rgb.height, arr
            return rgb.width, rgb.height, list(rgb.getdata())
    except ImportError:
        mod = _load_ui_diff_module()
        w, h, pix = mod._load_png_rgb(path)
        if HAS_NUMPY:
            arr = np.asarray(pix, dtype=np.float64).reshape((h, w, 3))
            return w, h, arr
        return w, h, pix


def _box_sum_2d(arr: Any, k: int) -> Any:
    """Exact O(HW) sliding k x k box sum via 2D integral image."""
    cs = np.pad(arr, ((1, 0), (1, 0)), mode="constant", constant_values=0.0)
    cs = np.cumsum(np.cumsum(cs, axis=0), axis=1)
    return cs[k:, k:] - cs[:-k, k:] - cs[k:, :-k] + cs[:-k, :-k]


def _srgb_to_lab_np(rgb_255: Any) -> tuple[Any, Any, Any]:
    """Convert `(H, W, 3)` sRGB [0..255] to CIE L*a*b* (D65)."""
    c = np.clip(rgb_255 / 255.0, 0.0, 1.0)
    lin = np.where(c <= 0.04045, c / 12.92, np.power((c + 0.055) / 1.055, 2.4))
    r, g, b = lin[..., 0], lin[..., 1], lin[..., 2]
    # sRGB D65 -> XYZ
    x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047
    y = (0.2126729 * r + 0.7151522 * g + 0.0721750 * b) / 1.00000
    z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883

    eps = 216.0 / 24389.0
    kappa = 24389.0 / 27.0

    def f(t: Any) -> Any:
        return np.where(t > eps, np.cbrt(t), (kappa * t + 16.0) / 116.0)

    fx, fy, fz = f(x), f(y), f(z)
    L = 116.0 * fy - 16.0
    a = 500.0 * (fx - fy)
    b_ch = 200.0 * (fy - fz)
    return L, a, b_ch


def _ciede2000_np(L1: Any, a1: Any, b1: Any, L2: Any, a2: Any, b2: Any) -> Any:
    """Exact Sharma et al. (2005) CIEDE2000 vectorized over `(H, W)` arrays."""
    C1 = np.hypot(a1, b1)
    C2 = np.hypot(a2, b2)
    C_bar = 0.5 * (C1 + C2)
    C_bar7 = np.power(C_bar, 7.0)
    G = 0.5 * (1.0 - np.sqrt(C_bar7 / (C_bar7 + 25.0 ** 7)))

    a1p = (1.0 + G) * a1
    a2p = (1.0 + G) * a2
    C1p = np.hypot(a1p, b1)
    C2p = np.hypot(a2p, b2)

    h1p = np.degrees(np.arctan2(b1, a1p)) % 360.0
    h2p = np.degrees(np.arctan2(b2, a2p)) % 360.0
    h1p = np.where((C1p < 1e-12), 0.0, h1p)
    h2p = np.where((C2p < 1e-12), 0.0, h2p)

    dLp = L2 - L1
    dCp = C2p - C1p

    dh_raw = h2p - h1p
    dhp = np.where(
        (C1p * C2p) < 1e-12,
        0.0,
        np.where(np.abs(dh_raw) <= 180.0, dh_raw, np.where(dh_raw > 180.0, dh_raw - 360.0, dh_raw + 360.0)),
    )
    dHp = 2.0 * np.sqrt(np.maximum(0.0, C1p * C2p)) * np.sin(np.radians(0.5 * dhp))

    L_barp = 0.5 * (L1 + L2)
    C_barp = 0.5 * (C1p + C2p)
    h_sum = h1p + h2p
    h_abs = np.abs(h1p - h2p)
    h_barp = np.where(
        (C1p * C2p) < 1e-12,
        h_sum,
        np.where(
            h_abs <= 180.0,
            0.5 * h_sum,
            np.where(h_sum < 360.0, 0.5 * (h_sum + 360.0), 0.5 * (h_sum - 360.0)),
        ),
    )

    T = (
        1.0
        - 0.17 * np.cos(np.radians(h_barp - 30.0))
        + 0.24 * np.cos(np.radians(2.0 * h_barp))
        + 0.32 * np.cos(np.radians(3.0 * h_barp + 6.0))
        - 0.20 * np.cos(np.radians(4.0 * h_barp - 63.0))
    )
    d_theta = 30.0 * np.exp(-np.square((h_barp - 275.0) / 25.0))
    C_barp7 = np.power(C_barp, 7.0)
    RC = 2.0 * np.sqrt(C_barp7 / (C_barp7 + 25.0 ** 7))
    Lm50_sq = np.square(L_barp - 50.0)
    SL = 1.0 + (0.015 * Lm50_sq) / np.sqrt(20.0 + Lm50_sq)
    SC = 1.0 + 0.045 * C_barp
    SH = 1.0 + 0.015 * C_barp * T
    RT = -np.sin(np.radians(2.0 * d_theta)) * RC

    tL = dLp / SL
    tC = dCp / SC
    tH = dHp / SH
    return np.sqrt(np.maximum(0.0, tL * tL + tC * tC + tH * tH + RT * tC * tH))


def _sobel_mag_np(ch: Any) -> Any:
    """Sobel gradient magnitude over a 2D array."""
    p = np.pad(ch, ((1, 1), (1, 1)), mode="edge")
    gx = (p[:-2, 2:] + 2.0 * p[1:-1, 2:] + p[2:, 2:]) - (p[:-2, :-2] + 2.0 * p[1:-1, :-2] + p[2:, :-2])
    gy = (p[2:, :-2] + 2.0 * p[2:, 1:-1] + p[2:, 2:]) - (p[:-2, :-2] + 2.0 * p[:-2, 1:-1] + p[:-2, 2:])
    return np.hypot(gx, gy)


def _write_heatmap_png(out_path: Path, o_arr: Any, s_arr: Any, worst_tile: dict[str, Any]) -> None:
    """Write an amplified perceptual diff heatmap PNG with a highlight box around the worst 8x8 tile."""
    out_path.parent.mkdir(parents=True, exist_ok=True)
    h, w, _ = o_arr.shape
    diff = np.max(np.abs(o_arr - s_arr), axis=2)
    amp = np.clip(diff * 6.0, 0.0, 255.0).astype(np.uint8)
    heat = np.zeros((h, w, 3), dtype=np.uint8)
    # Color ramp: dark slate for 0, amber->red for elevated diffs.
    heat[..., 0] = amp
    heat[..., 1] = np.minimum(255, (amp.astype(np.int32) // 2)).astype(np.uint8)
    heat[..., 2] = np.where(amp == 0, 28, 0).astype(np.uint8)

    # Draw a crisp 1px cyan box around worst_tile (expanded by 4px for visibility).
    wx = int(worst_tile.get("x", 0))
    wy = int(worst_tile.get("y", 0))
    ww = int(worst_tile.get("w", 8))
    wh = int(worst_tile.get("h", 8))
    x0, y0 = max(0, wx - 4), max(0, wy - 4)
    x1, y1 = min(w - 1, wx + ww + 4), min(h - 1, wy + wh + 4)
    heat[y0, x0 : x1 + 1] = (0, 255, 255)
    heat[y1, x0 : x1 + 1] = (0, 255, 255)
    heat[y0 : y1 + 1, x0] = (0, 255, 255)
    heat[y0 : y1 + 1, x1] = (0, 255, 255)

    try:
        from PIL import Image  # type: ignore

        Image.fromarray(heat, mode="RGB").save(out_path, format="PNG")
    except ImportError:
        out_path.write_bytes(_encode_png_rgb_bytes(w, h, heat.tobytes()))


def _downsample_2x_np(arr: Any) -> Any:
    """2x2 box-filter downsampling for 2D float64 array (trims odd trailing row/col)."""
    h, w = arr.shape
    h2, w2 = h // 2, w // 2
    if h2 < 1 or w2 < 1:
        return arr
    trimmed = arr[: h2 * 2, : w2 * 2]
    return 0.25 * (trimmed[0::2, 0::2] + trimmed[0::2, 1::2] + trimmed[1::2, 0::2] + trimmed[1::2, 1::2])


def _downsample_mask_2x_np(mask: Any, strict: bool = False) -> Any:
    """2x2 downsampling for boolean mask (`strict=True` requires all 4 pixels active to prevent HUD bleed)."""
    h, w = mask.shape
    h2, w2 = h // 2, w // 2
    if h2 < 1 or w2 < 1:
        return mask
    t = mask[: h2 * 2, : w2 * 2].astype(np.uint8)
    s = t[0::2, 0::2] + t[0::2, 1::2] + t[1::2, 0::2] + t[1::2, 1::2]
    return (s == 4) if strict else (s >= 2)


def _ssim_components_2d(luma_o: Any, luma_s: Any, win: int = 8) -> tuple[Any, Any, Any]:
    """Return `(lum_map, cs_map, ssim_map)` using exact O(HW) sliding `win x win` box sums."""
    h, w = luma_o.shape
    k = max(1, min(win, h, w))
    inv_n = 1.0 / (k * k)
    mu_o = _box_sum_2d(luma_o, k) * inv_n
    mu_s = _box_sum_2d(luma_s, k) * inv_n
    var_o = np.maximum(0.0, _box_sum_2d(luma_o * luma_o, k) * inv_n - mu_o * mu_o)
    var_s = np.maximum(0.0, _box_sum_2d(luma_s * luma_s, k) * inv_n - mu_s * mu_s)
    cov = _box_sum_2d(luma_o * luma_s, k) * inv_n - mu_o * mu_s
    c1 = (0.01 * 255.0) ** 2
    c2 = (0.03 * 255.0) ** 2
    lum_map = (2.0 * mu_o * mu_s + c1) / (mu_o * mu_o + mu_s * mu_s + c1)
    cs_map = (2.0 * cov + c2) / (var_o + var_s + c2)
    ssim_map = np.clip(lum_map * cs_map, -1.0, 1.0)
    return lum_map, cs_map, ssim_map


def _compute_3scale_ms_ssim(
    luma_o: Any, luma_s: Any, active_mask: Any | None = None, strict_mask: bool = False
) -> tuple[float, float]:
    """Compute 3-scale MS-SSIM (1x, 1/2x, 1/4x) and 5th-percentile tile MS-SSIM (`p05_tile_ms_ssim`)."""
    weights = (0.25, 0.35, 0.40)
    cur_o, cur_s, cur_m = luma_o, luma_s, active_mask
    cs_means: list[float] = []
    cs_maps: list[Any] = []
    lum_last_mean = 1.0
    lum_last_map = None
    last_win_mask = None

    for scale_idx in range(3):
        h, w = cur_o.shape
        k = max(1, min(8, h, w))
        lum_map, cs_map, _ = _ssim_components_2d(cur_o, cur_s, win=k)
        win_mask = None
        if cur_m is not None:
            thresh = (k * k - 0.5) if strict_mask else (0.5 * k * k)
            win_mask = _box_sum_2d(cur_m.astype(np.float64), k) >= thresh
            if not np.any(win_mask):
                win_mask = None
        cs_vals = cs_map[win_mask] if win_mask is not None else cs_map.ravel()
        cs_means.append(float(np.clip(np.mean(cs_vals), 0.0, 1.0)))
        cs_maps.append(np.clip(cs_map, 0.0, 1.0))
        if scale_idx == 2:
            lum_vals = lum_map[win_mask] if win_mask is not None else lum_map.ravel()
            lum_last_mean = float(np.clip(np.mean(lum_vals), 0.0, 1.0))
            lum_last_map = np.clip(lum_map, 0.0, 1.0)
            last_win_mask = win_mask
        else:
            if h >= 4 and w >= 4:
                cur_o = _downsample_2x_np(cur_o)
                cur_s = _downsample_2x_np(cur_s)
                if cur_m is not None:
                    cur_m = _downsample_mask_2x_np(cur_m, strict=strict_mask)

    ms_ssim = (
        (cs_means[0] ** weights[0])
        * (cs_means[1] ** weights[1])
        * ((cs_means[2] * lum_last_mean) ** weights[2])
    )

    # Spatial p05 tile MS-SSIM at coarsest (1/4x) grid by pooling cs_1 (4x) and cs_2 (2x) onto scale-3 grid.
    assert lum_last_map is not None
    cs0_ds = _downsample_2x_np(_downsample_2x_np(cs_maps[0]))
    cs1_ds = _downsample_2x_np(cs_maps[1])
    cs2_ds = cs_maps[2]
    th = min(cs0_ds.shape[0], cs1_ds.shape[0], cs2_ds.shape[0], lum_last_map.shape[0])
    tw = min(cs0_ds.shape[1], cs1_ds.shape[1], cs2_ds.shape[1], lum_last_map.shape[1])
    ms_map = (
        np.power(cs0_ds[:th, :tw], weights[0])
        * np.power(cs1_ds[:th, :tw], weights[1])
        * np.power(cs2_ds[:th, :tw] * lum_last_map[:th, :tw], weights[2])
    )
    if last_win_mask is not None:
        lm = last_win_mask[:th, :tw]
        tile_vals = ms_map[lm] if np.any(lm) else ms_map.ravel()
    else:
        tile_vals = ms_map.ravel()
    p05_tile_ms_ssim = float(np.percentile(tile_vals, 5)) if tile_vals.size > 0 else float(ms_ssim)
    return float(ms_ssim), p05_tile_ms_ssim


def compute_pair_metrics(
    oracle_img: Path,
    shift_img: Path,
    heatmap_out: Path | None = None,
    mask_img: Path | None = None,
    invert_mask: bool = False,
    shot_name: str | None = None,
) -> dict[str, Any]:
    """Compute 3-scale MS-SSIM, 8x8 sliding-window SSIM, regional CIEDE2000, FLIP edge delta, and PSNR.

    When `mask_img` is supplied:
      - `invert_mask=False` (default): white (`>= 128`) pixels are INCLUDED (UI mask).
      - `invert_mask=True` (`--exclude-ui-mask` for 3D render): white (`>= 128`) HUD pixels
        are EXCLUDED so 2D HUD overlays do not contaminate 3D render parity.
    """
    label = shot_name or oracle_img.stem
    ow, oh, o_raw = load_image_array(oracle_img)
    sw, sh, s_raw = load_image_array(shift_img)
    if (ow, oh) != (sw, sh):
        return {
            "shot": label,
            "resolution": f"{ow}x{oh} vs {sw}x{sh}",
            "error": f"dimension mismatch oracle={ow}x{oh} vs shift={sw}x{sh}",
            "ssim": 0.0,
            "ms_ssim": 0.0,
            "p05_tile_ms_ssim": 0.0,
            "p05_window_ssim": 0.0,
            "p01_window_ssim": 0.0,
            "worst_tile_ssim": 0.0,
            "worst_tile": {"x": 0, "y": 0, "w": 8, "h": 8, "ssim": 0.0},
            "psnr_db": 0.0,
            "mean_abs_rgb": 255.0,
            "mean_delta_e00": 100.0,
            "p95_delta_e00": 100.0,
            "regional_delta_e00": {"sky": 100.0, "center": 100.0, "ground": 100.0},
            "flip_edge_error": 1.0,
            "hud_excluded_pct": 0.0,
            "passed": False,
        }

    if not HAS_NUMPY:
        # Pure-Python fallback delegates windowed 8x8 SSIM to ui-parity-diff.py.
        mod = _load_ui_diff_module()
        m_px = load_image_array(mask_img)[2] if mask_img and mask_img.is_file() else None
        if m_px is not None and invert_mask:
            m_px = [(0, 0, 0) if p[0] >= 128 else (255, 255, 255) for p in m_px]
        m = mod.compute_masked_ssim_psnr(ow, oh, o_raw, s_raw, m_px)
        sval = round(float(m["ssim"]), 4)
        return {
            "shot": label,
            "resolution": f"{ow}x{oh}",
            "ssim": sval,
            "ms_ssim": sval,
            "p05_tile_ms_ssim": sval,
            "p05_window_ssim": sval,
            "p01_window_ssim": sval,
            "worst_tile_ssim": sval,
            "worst_tile": {"x": 0, "y": 0, "w": 8, "h": 8, "ssim": sval},
            "psnr_db": round(float(m["psnr"]), 2),
            "mean_abs_rgb": round(float(m["max_channel_delta"]), 2),
            "mean_delta_e00": 0.0,
            "p95_delta_e00": 0.0,
            "regional_delta_e00": {"sky": 0.0, "center": 0.0, "ground": 0.0},
            "flip_edge_error": 0.0,
            "hud_excluded_pct": 0.0,
            "passed": sval >= 0.88,
        }

    o_arr = o_raw
    s_arr = s_raw
    active_mask = None
    hud_excluded_pct = 0.0
    if mask_img and mask_img.is_file():
        mw, mh, m_arr = load_image_array(mask_img)
        if (mw, mh) == (ow, oh):
            is_white = m_arr[..., 0] >= 128.0
            if invert_mask:
                active_mask = ~is_white
                hud_excluded_pct = round(100.0 * float(np.mean(is_white)), 2)
            else:
                active_mask = is_white

    # Pixel RGB PSNR & MAE
    diff_rgb = o_arr - s_arr
    if active_mask is not None and np.any(active_mask):
        mse = float(np.mean(np.square(diff_rgb[active_mask])))
        mean_abs = float(np.mean(np.abs(diff_rgb[active_mask])))
    else:
        mse = float(np.mean(np.square(diff_rgb)))
        mean_abs = float(np.mean(np.abs(diff_rgb)))
    psnr = 99.0 if mse < 1e-9 else 10.0 * math.log10((255.0 * 255.0) / mse)

    # True 8x8 sliding-window luminance SSIM + 3-scale MS-SSIM via O(HW) integral images
    luma_o = 0.2126 * o_arr[..., 0] + 0.7152 * o_arr[..., 1] + 0.0722 * o_arr[..., 2]
    luma_s = 0.2126 * s_arr[..., 0] + 0.7152 * s_arr[..., 1] + 0.0722 * s_arr[..., 2]
    win = min(8, ow, oh)
    _, _, ssim_map = _ssim_components_2d(luma_o, luma_s, win=win)
    ms_ssim, p05_tile_ms_ssim = _compute_3scale_ms_ssim(luma_o, luma_s, active_mask=active_mask, strict_mask=invert_mask)

    if active_mask is not None:
        win_thresh = (win * win - 0.5) if invert_mask else (0.5 * win * win)
        win_mask = _box_sum_2d(active_mask.astype(np.float64), win) >= win_thresh
        if np.any(win_mask):
            vals = ssim_map[win_mask]
            masked_map = np.where(win_mask, ssim_map, 2.0)
            min_idx = int(np.argmin(masked_map))
            wy, wx = divmod(min_idx, ssim_map.shape[1])
            worst_val = float(masked_map[wy, wx])
        else:
            vals = ssim_map.ravel()
            min_idx = int(np.argmin(ssim_map))
            wy, wx = divmod(min_idx, ssim_map.shape[1])
            worst_val = float(ssim_map[wy, wx])
    else:
        vals = ssim_map.ravel()
        min_idx = int(np.argmin(ssim_map))
        wy, wx = divmod(min_idx, ssim_map.shape[1])
        worst_val = float(ssim_map[wy, wx])

    mean_ssim = float(np.mean(vals))
    p05_ssim = float(np.percentile(vals, 5))
    p01_ssim = float(np.percentile(vals, 1))
    worst_tile = {"x": int(wx), "y": int(wy), "w": int(win), "h": int(win), "ssim": round(worst_val, 4)}

    # CIEDE2000 perceptual color difference (global + sky / center / ground vertical thirds)
    L1, a1, b1 = _srgb_to_lab_np(o_arr)
    L2, a2, b2 = _srgb_to_lab_np(s_arr)
    de00 = _ciede2000_np(L1, a1, b1, L2, a2, b2)
    de_vals = de00[active_mask] if (active_mask is not None and np.any(active_mask)) else de00.ravel()
    mean_de00 = float(np.mean(de_vals))
    p95_de00 = float(np.percentile(de_vals, 95))

    y1 = oh // 3
    y2 = (2 * oh) // 3
    regional_de00: dict[str, float] = {}
    for rname, rs, re_y in (("sky", 0, max(1, y1)), ("center", y1, max(y1 + 1, y2)), ("ground", y2, oh)):
        sub_de = de00[rs:re_y, :]
        if active_mask is not None:
            sub_m = active_mask[rs:re_y, :]
            rvals = sub_de[sub_m] if np.any(sub_m) else sub_de.ravel()
        else:
            rvals = sub_de.ravel()
        regional_de00[rname] = round(float(np.mean(rvals)), 3) if rvals.size else 0.0

    # Edge-gradient / FLIP-style perceptual error (combines Lab color + luminance edge gradient mismatch)
    g_o = _sobel_mag_np(L1)
    g_s = _sobel_mag_np(L2)
    edge_diff = np.abs(g_o - g_s) / 400.0  # normalized to ~[0, 1]
    color_err = np.clip(de00 / 25.0, 0.0, 1.0)
    flip_map = np.clip(1.0 - (1.0 - color_err) * (1.0 - np.clip(edge_diff, 0.0, 1.0)), 0.0, 1.0)
    flip_vals = flip_map[active_mask] if (active_mask is not None and np.any(active_mask)) else flip_map.ravel()
    flip_mean = float(np.mean(flip_vals))
    flip_p95 = float(np.percentile(flip_vals, 95))

    heatmap_rel = None
    if heatmap_out is not None:
        try:
            _write_heatmap_png(heatmap_out, o_arr, s_arr, worst_tile)
            heatmap_rel = str(heatmap_out)
        except OSError:
            heatmap_rel = None

    res: dict[str, Any] = {
        "shot": label,
        "resolution": f"{ow}x{oh}",
        "ssim": round(mean_ssim, 4),
        "ms_ssim": ms_ssim,
        "p05_tile_ms_ssim": round(p05_tile_ms_ssim, 4),
        "p05_window_ssim": round(p05_ssim, 4),
        "p01_window_ssim": round(p01_ssim, 4),
        "worst_tile_ssim": round(worst_val, 4),
        "worst_tile": worst_tile,
        "psnr_db": round(psnr, 2),
        "mean_abs_rgb": round(mean_abs, 2),
        "mean_delta_e00": mean_de00,
        "p95_delta_e00": round(p95_de00, 3),
        "regional_delta_e00": regional_de00,
        "flip_edge_error": round(flip_mean, 4),
        "p95_flip_edge_error": round(flip_p95, 4),
        "hud_excluded_pct": hud_excluded_pct,
        "passed": ms_ssim >= 0.88 and mean_de00 <= 4.0 and p05_tile_ms_ssim >= 0.65,
    }
    if heatmap_rel:
        res["heatmap"] = heatmap_rel
    return res


def _extract_ui_nodes(doc: Any) -> dict[str, dict[str, Any]]:
    """Normalize `<shot>.ui.json` into a dict keyed by node path/name (supports `nodes` and fallback `items`)."""
    if isinstance(doc, dict) and isinstance(doc.get("nodes"), list):
        items = doc["nodes"]
    elif isinstance(doc, dict) and isinstance(doc.get("items"), list):
        items = doc["items"]
    elif isinstance(doc, list):
        items = doc
    else:
        return {}
    out: dict[str, dict[str, Any]] = {}
    for idx, n in enumerate(items):
        if not isinstance(n, dict):
            continue
        if n.get("visible") is False:
            continue
        key = str(n.get("path") or n.get("name") or f"node_{idx}")
        out[key] = n
    return out


def diff_ui_semantic_tree(oracle_ui_json: Path, shift_ui_json: Path) -> tuple[dict[str, Any], dict[str, list[float]], dict[str, list[float]]]:
    """Diff two `<shot>.ui.json` UI4 semantic node trees and extract bounding boxes for anchor IoU."""
    o_nodes = _extract_ui_nodes(json.loads(oracle_ui_json.read_text(encoding="utf-8")))
    s_nodes = _extract_ui_nodes(json.loads(shift_ui_json.read_text(encoding="utf-8")))

    all_keys = sorted(set(o_nodes) | set(s_nodes))
    missing = [k for k in all_keys if k not in s_nodes]
    extra = [k for k in all_keys if k not in o_nodes]
    common = [k for k in all_keys if k in o_nodes and k in s_nodes]

    text_checked = 0
    text_matched = 0
    text_mismatches: list[dict[str, Any]] = []
    slide_checked = 0
    slide_matched = 0
    slide_mismatches: list[dict[str, Any]] = []
    o_boxes: dict[str, list[float]] = {}
    s_boxes: dict[str, list[float]] = {}

    for k in common:
        on, sn = o_nodes[k], s_nodes[k]
        if on.get("text") is not None or sn.get("text") is not None:
            text_checked += 1
            if str(on.get("text", "")) == str(sn.get("text", "")):
                text_matched += 1
            else:
                text_mismatches.append({"node": k, "oracle": on.get("text"), "shift": sn.get("text")})
        if on.get("active_bgf_slide") is not None:
            slide_checked += 1
            if str(on.get("active_bgf_slide", "")) == str(sn.get("active_bgf_slide", "")):
                slide_matched += 1
            else:
                slide_mismatches.append(
                    {"node": k, "oracle": on.get("active_bgf_slide"), "shift": sn.get("active_bgf_slide")}
                )
        ob = on.get("screen_bbox") or on.get("bbox") or on.get("rect")
        sb = sn.get("screen_bbox") or sn.get("bbox") or sn.get("rect")
        if isinstance(ob, list) and len(ob) == 4 and isinstance(sb, list) and len(sb) == 4:
            o_boxes[k] = [float(v) for v in ob]
            s_boxes[k] = [float(v) for v in sb]

    text_pct = 100.0 if text_checked == 0 else round(100.0 * text_matched / text_checked, 2)
    slide_pct = 100.0 if slide_checked == 0 else round(100.0 * slide_matched / slide_checked, 2)
    sem = {
        "oracle_node_count": len(o_nodes),
        "shift_node_count": len(s_nodes),
        "missing_nodes": missing[:30],
        "extra_nodes": extra[:30],
        "text_checked": text_checked,
        "text_match_pct": text_pct,
        "text_mismatches": text_mismatches[:20],
        "bgf_slide_checked": slide_checked,
        "bgf_slide_match_pct": slide_pct,
        "bgf_slide_mismatches": slide_mismatches[:20],
        "semantic_passed": (len(missing) == 0 and text_pct == 100.0 and slide_pct == 100.0),
    }
    return sem, o_boxes, s_boxes


def _ncc_locate_patch(
    ref_luma: Any,
    cand_luma: Any,
    box: list[float],
    mask_bool: Any | None = None,
    rx: int = 96,
    ry: int = 64,
) -> tuple[float, float, float] | None:
    """Locate a candidate UI patch inside a pixel-only oracle image via 2D FFT normalized cross-correlation."""
    h, w = ref_luma.shape
    x0 = max(0, int(math.floor(box[0])))
    y0 = max(0, int(math.floor(box[1])))
    x1 = min(w, int(math.ceil(box[2])))
    y1 = min(h, int(math.ceil(box[3])))
    tw, th = x1 - x0, y1 - y0
    if tw < 12 or th < 10 or tw > int(0.85 * w) or th > int(0.85 * h):
        return None
    tpl = cand_luma[y0:y1, x0:x1]
    if mask_bool is not None:
        m = mask_bool[y0:y1, x0:x1]
        wt = m.astype(np.float64) if int(m.sum()) >= max(24, int(0.15 * tw * th)) else np.ones((th, tw), dtype=np.float64)
    else:
        wt = np.ones((th, tw), dtype=np.float64)
    wsum = float(wt.sum())
    tmean = float((tpl * wt).sum() / wsum)
    tz = (tpl - tmean) * wt
    tnorm = math.sqrt(float((tz * tz).sum()))
    if tnorm / math.sqrt(wsum) < 4.0:
        return None

    sx0, sy0 = max(0, x0 - rx), max(0, y0 - ry)
    sx1, sy1 = min(w, x1 + rx), min(h, y1 + ry)
    srch = ref_luma[sy0:sy1, sx0:sx1]
    sh, sw = srch.shape
    out_h, out_w = sh - th + 1, sw - tw + 1
    if out_h <= 0 or out_w <= 0:
        return None

    fh = 1 << (sh + th - 1).bit_length()
    fw = 1 << (sw + tw - 1).bit_length()
    f_s = np.fft.rfft2(srch, s=(fh, fw))
    f_s2 = np.fft.rfft2(srch * srch, s=(fh, fw))
    f_tz = np.fft.rfft2(tz[::-1, ::-1], s=(fh, fw))
    f_w = np.fft.rfft2(wt[::-1, ::-1], s=(fh, fw))

    num = np.fft.irfft2(f_s * f_tz, s=(fh, fw))[th - 1 : th - 1 + out_h, tw - 1 : tw - 1 + out_w]
    sum_r = np.fft.irfft2(f_s * f_w, s=(fh, fw))[th - 1 : th - 1 + out_h, tw - 1 : tw - 1 + out_w]
    sum_r2 = np.fft.irfft2(f_s2 * f_w, s=(fh, fw))[th - 1 : th - 1 + out_h, tw - 1 : tw - 1 + out_w]
    var_r = np.maximum(0.0, sum_r2 - (sum_r * sum_r) / wsum)
    ncc = num / (np.sqrt(var_r) * tnorm + 1e-9)

    py, px = divmod(int(np.argmax(ncc)), out_w)
    peak = float(ncc[py, px])
    sub_x = 0.0
    if 0 < px < out_w - 1:
        a, b, c = float(ncc[py, px - 1]), peak, float(ncc[py, px + 1])
        denom = a - 2.0 * b + c
        if abs(denom) > 1e-9:
            sub_x = max(-0.5, min(0.5, 0.5 * (a - c) / denom))
    sub_y = 0.0
    if 0 < py < out_h - 1:
        a, b, c = float(ncc[py - 1, px]), peak, float(ncc[py + 1, px])
        denom = a - 2.0 * b + c
        if abs(denom) > 1e-9:
            sub_y = max(-0.5, min(0.5, 0.5 * (a - c) / denom))
    return peak, (sx0 + px + sub_x) - x0, (sy0 + py + sub_y) - y0


def _cluster_draw_widgets(nodes: list[dict[str, Any]], w: int, h: int, pad: float = 18.0) -> dict[str, list[float]]:
    raw: list[list[float]] = []
    for n in nodes:
        if n.get("visible") is False:
            continue
        b = n.get("screen_bbox") or n.get("bbox") or n.get("rect")
        if not isinstance(b, list) or len(b) != 4:
            continue
        x0, x1 = max(0.0, min(float(w), float(b[0]))), max(0.0, min(float(w), float(b[2])))
        y0, y1 = max(0.0, min(float(h), float(b[1]))), max(0.0, min(float(h), float(b[3])))
        if (x1 - x0) < 4.0 or (y1 - y0) < 4.0 or (x1 - x0) * (y1 - y0) > 0.70 * w * h:
            continue
        raw.append([x0, y0, x1, y1])
    clusters: list[list[float]] = []
    for b in raw:
        merged = [b]
        keep: list[list[float]] = []
        for c in clusters:
            if not (b[2] + pad < c[0] or c[2] + pad < b[0] or b[3] + pad < c[1] or c[3] + pad < b[1]):
                merged.append(c)
            else:
                keep.append(c)
        keep.append([min(m[0] for m in merged), min(m[1] for m in merged), max(m[2] for m in merged), max(m[3] for m in merged)])
        clusters = keep
    out: dict[str, list[float]] = {}
    for idx, c in enumerate(sorted(clusters, key=lambda r: (round(r[1] / 40.0), r[0]))):
        if (c[2] - c[0]) >= 20.0 and (c[3] - c[1]) >= 14.0:
            out[f"widget_{idx}"] = c
    return out


def extract_visual_anchor_boxes(
    ref_png: Path,
    cand_png: Path,
    shift_ui_json: Path,
    mask_path: Path | None = None,
    min_ncc: float = 0.35,
) -> tuple[dict[str, list[float]], dict[str, list[float]]]:
    """Measure pixel anchor displacement for Shift `.ui.json` elements against a pixel-only oracle screenshot."""
    if not HAS_NUMPY or not shift_ui_json.is_file():
        return {}, {}
    ow, oh, o_arr = load_image_array(ref_png)
    cw, ch, c_arr = load_image_array(cand_png)
    if (ow, oh) != (cw, ch):
        return {}, {}
    ref_l = 0.2126 * o_arr[..., 0] + 0.7152 * o_arr[..., 1] + 0.0722 * o_arr[..., 2]
    cand_l = 0.2126 * c_arr[..., 0] + 0.7152 * c_arr[..., 1] + 0.0722 * c_arr[..., 2]
    mask_b = None
    if mask_path and mask_path.is_file():
        mw, mh, m_arr = load_image_array(mask_path)
        if (mw, mh) == (ow, oh):
            mask_b = m_arr[..., 0] >= 128.0

    doc = json.loads(shift_ui_json.read_text(encoding="utf-8"))
    raw_nodes = doc.get("nodes") if isinstance(doc, dict) and isinstance(doc.get("nodes"), list) else (
        doc.get("items") if isinstance(doc, dict) and isinstance(doc.get("items"), list) else (doc if isinstance(doc, list) else [])
    )
    cand_boxes: dict[str, list[float]] = {}
    draw_nodes: list[dict[str, Any]] = []
    for idx, n in enumerate(raw_nodes):
        if not isinstance(n, dict) or n.get("visible") is False:
            continue
        path = str(n.get("path") or n.get("name") or f"node_{idx}")
        if path.startswith("draw/"):
            draw_nodes.append(n)
            continue
        b = n.get("screen_bbox") or n.get("bbox") or n.get("rect")
        if not isinstance(b, list) or len(b) != 4:
            continue
        x0, y0, x1, y1 = [float(v) for v in b]
        if x1 <= 0.0 or x0 >= float(ow) or y1 <= 0.0 or y0 >= float(oh):
            continue
        cx0, cy0 = max(0.0, x0), max(0.0, y0)
        cx1, cy1 = min(float(ow), x1), min(float(oh), y1)
        if (cx1 - cx0) >= 12.0 and (cy1 - cy0) >= 10.0:
            cand_boxes[path] = [cx0, cy0, cx1, cy1]

    # Include any drawn widget cluster not already covered by semantic nodes (e.g. HUD/Minimap, ActivationPrompt).
    if draw_nodes:
        for wname, wb in _cluster_draw_widgets(draw_nodes, ow, oh).items():
            wa = max(1.0, (wb[2] - wb[0]) * (wb[3] - wb[1]))
            covered = False
            for sb in cand_boxes.values():
                ix0, iy0 = max(wb[0], sb[0]), max(wb[1], sb[1])
                ix1, iy1 = min(wb[2], sb[2]), min(wb[3], sb[3])
                if max(0.0, ix1 - ix0) * max(0.0, iy1 - iy0) / wa >= 0.40:
                    covered = True
                    break
            if not covered:
                cand_boxes[wname] = wb

    o_boxes: dict[str, list[float]] = {}
    s_boxes: dict[str, list[float]] = {}
    for name, cb in cand_boxes.items():
        loc = _ncc_locate_patch(ref_l, cand_l, cb, mask_b)
        if loc is None:
            continue
        peak, dx, dy = loc
        if peak >= min_ncc:
            o_boxes[name] = [cb[0] + dx, cb[1] + dy, cb[2] + dx, cb[3] + dy]
            s_boxes[name] = cb
        else:
            o_boxes[name] = cb
    return o_boxes, s_boxes


def _discover_images(directory: Path, recursive: bool = True) -> dict[str, Path]:
    """Discover `.png` and `.ppm` files recursively (excluding `*.mask.png` and `*_diff.png`), preferring `.png`.

    Keyed by POSIX relative path without extension (e.g. `pause/pause`, `map/map`, or `pause`).
    """
    found: dict[str, Path] = {}
    for ext in ("*.ppm", "*.png"):
        it = directory.rglob(ext) if recursive else directory.glob(ext)
        for p in sorted(it):
            low = p.name.lower()
            if low.endswith(".mask.png") or low.endswith("_diff.png"):
                continue
            rel = p.relative_to(directory).with_suffix("").as_posix()
            found[rel] = p
    return found


def _ensure_png_for_ui_diff(src: Path, tmp_dir: Path, stem_key: str | None = None) -> Path:
    if src.suffix.lower() == ".png":
        return src
    w, h, raw = _read_ppm_bytes(src)
    rel = (stem_key or src.stem).replace("/", "__")
    dst = tmp_dir / f"{rel}.png"
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_bytes(_encode_png_rgb_bytes(w, h, raw))
    return dst


def load_ui_overrides(game: str, overrides_path: Path | None = None) -> list[dict[str, Any]]:
    """Load intentional Shift enhancement overrides from `parity/<game>/ui_overrides.toml`."""
    path = overrides_path if overrides_path is not None else (ROOT / "parity" / game / "ui_overrides.toml")
    if not path.is_file():
        return []
    doc = tomllib.loads(path.read_text(encoding="utf-8"))
    out: list[dict[str, Any]] = []
    for item in doc.get("override", []):
        if not isinstance(item, dict):
            continue
        mode = str(item.get("mode", "")).strip().lower()
        shot = str(item.get("shot", "")).strip()
        if mode not in ("exempt", "mask_regions", "relaxed_gate") or not shot:
            continue
        out.append(
            {
                "suite": str(item.get("suite", "ui")).strip().lower(),
                "shot": shot,
                "mode": mode,
                "category": str(item.get("category", "shift_enhancement")),
                "reason": str(item.get("reason", "")),
                "ignore_rects": item.get("ignore_rects", []),
                "min_ssim": float(item["min_ssim"]) if "min_ssim" in item else None,
            }
        )
    return out


def match_override(overrides: list[dict[str, Any]], suite: str, shot: str) -> dict[str, Any] | None:
    shot_low = shot.lower()
    for ov in overrides:
        if ov["suite"] not in (suite, "all", "*"):
            continue
        if fnmatch.fnmatch(shot_low, ov["shot"].lower()):
            return ov
    return None


def _build_override_mask_png(
    w: int, h: int, ignore_rects: list[Any], base_mask_path: Path | None, out_path: Path
) -> Path:
    """Create a white=keep / black=ignore PNG mask combining optional base_mask and ignore_rects."""
    if HAS_NUMPY:
        if base_mask_path and base_mask_path.is_file():
            mw, mh, m_arr = load_image_array(base_mask_path)
            if (mw, mh) == (w, h):
                keep = (m_arr[..., 0] >= 128.0).copy()
            else:
                keep = np.ones((h, w), dtype=bool)
        else:
            keep = np.ones((h, w), dtype=bool)
        for rect in ignore_rects:
            if not isinstance(rect, (list, tuple)) or len(rect) < 4:
                continue
            rx, ry, rw, rh = [float(v) for v in rect[:4]]
            if 0.0 <= rx <= 1.0 and 0.0 <= ry <= 1.0 and 0.0 < rw <= 1.0 and 0.0 < rh <= 1.0:
                x0, y0 = int(round(rx * w)), int(round(ry * h))
                x1, y1 = int(round((rx + rw) * w)), int(round((ry + rh) * h))
            else:
                x0, y0 = int(round(rx)), int(round(ry))
                x1, y1 = int(round(rx + rw)), int(round(ry + rh))
            x0, x1 = max(0, min(w, x0)), max(0, min(w, x1))
            y0, y1 = max(0, min(h, y0)), max(0, min(h, y1))
            if x1 > x0 and y1 > y0:
                keep[y0:y1, x0:x1] = False
        rgb = np.zeros((h, w, 3), dtype=np.uint8)
        rgb[keep] = (255, 255, 255)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_bytes(_encode_png_rgb_bytes(w, h, rgb.tobytes()))
        return out_path
    return base_mask_path if base_mask_path else out_path


def run_ui_suite(
    game: str,
    odir: Path,
    sdir: Path,
    common: list[str],
    oimgs: dict[str, Path],
    simgs: dict[str, Path],
    heatmaps_dir: Path | None,
    overrides: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    """Delegate Pillar 5 UI scoring to `tools/ui-parity-diff.py` + optional `<shot>.ui.json` semantic diff."""
    ui_mod = _load_ui_diff_module()
    ov_list = overrides if overrides is not None else load_ui_overrides(game)
    ov_by_shot: dict[str, dict[str, Any]] = {}
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        screens_spec: list[dict[str, Any]] = []
        sem_by_shot: dict[str, dict[str, Any]] = {}

        for stem in common:
            ref_png = _ensure_png_for_ui_diff(oimgs[stem], tmp / "ref", stem_key=stem)
            cand_png = _ensure_png_for_ui_diff(simgs[stem], tmp / "cand", stem_key=stem)
            ref_png.parent.mkdir(parents=True, exist_ok=True)
            cand_png.parent.mkdir(parents=True, exist_ok=True)

            # Auto-discover optional 2D UI alpha mask (prefer shift-exported mask, fallback to oracle mask).
            mask_path = None
            for cand_mask in (
                simgs[stem].with_name(simgs[stem].stem + ".mask.png"),
                sdir / f"{stem}.mask.png",
                oimgs[stem].with_name(oimgs[stem].stem + ".mask.png"),
                odir / f"{stem}.mask.png",
            ):
                if cand_mask.is_file():
                    mask_path = cand_mask
                    break

            ov = match_override(ov_list, "ui", stem)
            if ov is not None:
                ov_by_shot[stem] = ov
                if ov["mode"] == "mask_regions" and ov.get("ignore_rects"):
                    ow, oh, _ = load_image_array(ref_png)
                    safe_stem = stem.replace("/", "__")
                    mask_path = _build_override_mask_png(
                        ow, oh, ov["ignore_rects"], mask_path, tmp / "masks" / f"{safe_stem}.mask.png"
                    )

            item: dict[str, Any] = {
                "screen": stem,
                "ref": str(ref_png),
                "cand": str(cand_png),
            }
            if mask_path:
                item["mask"] = str(mask_path)

            # Semantic UI4 node tree diff (`<shot>.ui.json`) + anchor boxes extraction.
            o_ui = odir / f"{stem}.ui.json"
            s_ui = sdir / f"{stem}.ui.json"
            if o_ui.is_file() and s_ui.is_file():
                sem, ob, sb = diff_ui_semantic_tree(o_ui, s_ui)
                sem_by_shot[stem] = sem
                if ob and sb:
                    item["boxes_ref"] = ob
                    item["boxes_cand"] = sb
            elif (odir / f"{stem}.boxes.json").is_file() and (sdir / f"{stem}.boxes.json").is_file():
                item["boxes_ref"] = str(odir / f"{stem}.boxes.json")
                item["boxes_cand"] = str(sdir / f"{stem}.boxes.json")
            elif s_ui.is_file() and HAS_NUMPY:
                ob, sb = extract_visual_anchor_boxes(ref_png, cand_png, s_ui, mask_path)
                if ob and sb:
                    item["boxes_ref"] = ob
                    item["boxes_cand"] = sb

            screens_spec.append(item)

        manifest_path = tmp / "ui_batch_manifest.json"
        manifest_path.write_text(json.dumps({"screens": screens_spec}, indent=2), encoding="utf-8")
        batch = ui_mod.evaluate_batch_manifest(
            manifest_path,
            min_mean_ssim=0.98,
            min_screen_ssim=0.95,
            max_anchor_px=2.0,
            include_heatmap=False,
        )

    # Merge semantic tree results, apply intentional enhancement overrides, and save heatmaps.
    shots_out: list[dict[str, Any]] = []
    gated_shots: list[dict[str, Any]] = []
    exempt_shots: list[str] = []
    overrides_applied: list[dict[str, Any]] = []
    sem_passes = True
    for entry in batch["screens"]:
        stem = entry["screen"]
        ov = ov_by_shot.get(stem)
        # Normalize psnr_db key so consumers never hit KeyError.
        shot_rec: dict[str, Any] = {
            **entry,
            "shot": stem,
            "psnr_db": round(float(entry.get("psnr", 0.0)), 2),
        }
        if stem in sem_by_shot:
            shot_rec["ui_semantic"] = sem_by_shot[stem]
            if not sem_by_shot[stem]["semantic_passed"] and not (ov and ov["mode"] == "exempt"):
                shot_rec["passed"] = False
                sem_passes = False
        if ov is not None:
            shot_rec["override"] = {
                "mode": ov["mode"],
                "category": ov["category"],
                "reason": ov["reason"],
            }
            overrides_applied.append({"shot": stem, **shot_rec["override"]})
            if ov["mode"] == "exempt":
                shot_rec["exempt"] = True
                shot_rec["passed"] = True
                exempt_shots.append(stem)
            elif ov["mode"] == "relaxed_gate" and ov.get("min_ssim") is not None:
                shot_rec["passed"] = float(shot_rec.get("ssim", 0.0)) >= float(ov["min_ssim"]) and bool(
                    shot_rec.get("anchor_ok", False)
                )
        if not shot_rec.get("exempt"):
            gated_shots.append(shot_rec)
        if heatmaps_dir is not None and not entry.get("error"):
            try:
                ow, oh, o_arr = load_image_array(oimgs[stem])
                sw, sh, s_arr = load_image_array(simgs[stem])
                if HAS_NUMPY and (ow, oh) == (sw, sh):
                    safe_stem = stem.replace("/", "__")
                    hm_path = heatmaps_dir / f"ui_{safe_stem}_diff.png"
                    _write_heatmap_png(hm_path, o_arr, s_arr, {"x": 0, "y": 0, "w": 8, "h": 8})
                    shot_rec["heatmap"] = str(hm_path)
            except Exception:
                pass
        shots_out.append(shot_rec)

    raw_mean_ssim = float(batch["mean_ssim"])
    eval_pool = gated_shots if gated_shots else shots_out
    mean_ssim = sum(float(s.get("ssim", 0.0)) for s in eval_pool) / max(1, len(eval_pool))
    min_ssim = min(float(s.get("ssim", 0.0)) for s in eval_pool) if eval_pool else 0.0
    mean_psnr = sum(s["psnr_db"] for s in eval_pool) / max(1, len(eval_pool))

    # Aggregate anchor metrics ONLY over gated shots with real measured anchor boxes (never vacuous 0.00px!).
    measured_medians = [
        float(s["median_anchor_px"])
        for s in eval_pool
        if s.get("anchor_measured") and s.get("median_anchor_px") is not None
    ]
    measured_p95s = [
        float(s["p95_anchor_px"])
        for s in eval_pool
        if s.get("anchor_measured") and s.get("p95_anchor_px") is not None
    ]
    all_anchors_measured = bool(eval_pool) and all(bool(s.get("anchor_measured", False)) for s in eval_pool)
    if measured_medians:
        med_anchor: float | None = round(statistics.median(measured_medians), 3)
        p95_sorted = sorted(measured_p95s)
        p95_idx = min(len(p95_sorted) - 1, int(math.ceil(0.95 * len(p95_sorted))) - 1)
        p95_anchor: float | None = round(p95_sorted[p95_idx], 3)
        anchor_ok = all_anchors_measured and med_anchor <= 2.0
    else:
        med_anchor = None
        p95_anchor = None
        anchor_ok = False

    # Overall UI score reflects masked SSIM (respecting enhancement overrides) and semantic penalties.
    score_pct = round(max(0.0, min(100.0, mean_ssim * 100.0)), 2)
    gated_sem = [sem_by_shot[s["shot"]] for s in eval_pool if s["shot"] in sem_by_shot]
    if gated_sem:
        avg_text = sum(v["text_match_pct"] for v in gated_sem) / len(gated_sem)
        avg_slide = sum(v["bgf_slide_match_pct"] for v in gated_sem) / len(gated_sem)
        score_pct = round(0.75 * score_pct + 0.15 * avg_text + 0.10 * avg_slide, 2)
    else:
        avg_text = None
        avg_slide = None

    batch_passed = (
        all(bool(s.get("passed", False)) for s in eval_pool)
        and (mean_ssim >= 0.980 and min_ssim >= 0.950 and anchor_ok if gated_shots else True)
    )

    return {
        "game": game,
        "suite": "ui",
        "status": "measured",
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "score_pct": score_pct,
        "mean_ssim": round(mean_ssim, 4),
        "raw_mean_ssim": round(raw_mean_ssim, 4),
        "min_ssim": round(min_ssim, 4),
        "mean_psnr_db": round(mean_psnr, 2),
        "anchor_measured": all_anchors_measured,
        "anchor_ok": anchor_ok,
        "median_anchor_px": med_anchor,
        "p95_anchor_px": p95_anchor,
        "semantic_text_match_pct": round(avg_text, 2) if avg_text is not None else None,
        "bgf_slide_match_pct": round(avg_slide, 2) if avg_slide is not None else None,
        "overrides_applied": overrides_applied,
        "exempt_shots": exempt_shots,
        "passed": batch_passed and sem_passes,
        "shots_compared": len(shots_out),
        "shots_gated": len(gated_shots),
        "shots": shots_out,
    }


def run_self_test() -> int:
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        hm_dir = tmp / "heatmaps"

        # 1. Negative control: 1280x720 image with 95%+ identical sky/road and a corrupted 160x60 HUD region!
        w, h = 1280, 720
        if HAS_NUMPY:
            yy = np.linspace(0, 1, h, dtype=np.float64)[:, None]
            xx = np.linspace(0, 1, w, dtype=np.float64)[None, :]
            sky = np.zeros((h, w, 3), dtype=np.uint8)
            sky[..., 0] = np.clip(40 + 140 * yy, 0, 255).astype(np.uint8)
            sky[..., 1] = np.clip(90 + 80 * (1 - yy), 0, 255).astype(np.uint8)
            sky[..., 2] = np.clip(180 - 90 * yy + 20 * xx, 0, 255).astype(np.uint8)
            # Draw crisp HUD speedometer box in bottom-right (x=1040..1200, y=620..680 -> 160x60)
            ref_img = sky.copy()
            ref_img[620:680, 1040:1200] = (240, 240, 245)
            ref_img[630:670, 1055:1185] = (20, 24, 30)
            ref_img[645:655, 1070:1170] = (255, 60, 20)

            cand_corrupt = ref_img.copy()
            # Corrupt the 160x60 HUD region with inverted high-frequency stripes!
            cand_corrupt[620:680, 1040:1200] = (15, 220, 30)
            cand_corrupt[620:680:2, 1040:1200] = (240, 10, 220)

            mask_hud = np.zeros((h, w, 3), dtype=np.uint8)
            mask_hud[620:680, 1040:1200] = (255, 255, 255)

            from PIL import Image  # type: ignore

            ref_p = tmp / "hud_720p.png"
            cand_p = tmp / "hud_720p_corrupt.png"
            mask_p = tmp / "hud_720p.mask.png"
            ppm_p = tmp / "hud_720p.ppm"
            Image.fromarray(ref_img, "RGB").save(ref_p)
            Image.fromarray(cand_corrupt, "RGB").save(cand_p)
            Image.fromarray(mask_hud, "RGB").save(mask_p)
            # Write genuine P6 PPM to test PPM support
            ppm_p.write_bytes(f"P6\n{w} {h}\n255\n".encode("ascii") + ref_img.tobytes())
        else:
            raise RuntimeError("numpy required for 1280x720 self-test")

        # 1a. Exact PNG vs PPM match -> SSIM 1.0, MS-SSIM 1.0, DeltaE00 0.0, regional DeltaE00 0.0
        m_exact = compute_pair_metrics(ref_p, ppm_p)
        assert (
            m_exact["ssim"] == 1.0
            and math.isclose(m_exact["ms_ssim"], 1.0, rel_tol=1e-11)
            and m_exact["p05_tile_ms_ssim"] == 1.0
            and m_exact["mean_delta_e00"] == 0.0
            and m_exact["regional_delta_e00"] == {"sky": 0.0, "center": 0.0, "ground": 0.0}
            and m_exact["worst_tile_ssim"] == 1.0
            and m_exact["passed"]
        ), m_exact

        # 1b. Corrupted 160x60 HUD region inside 1280x720 frame MUST fail worst_tile_ssim < 0.85 AND masked SSIM < 0.85!
        m_hud_unmasked = compute_pair_metrics(ref_p, cand_p, heatmap_out=hm_dir / "hud_diff.png")
        m_hud_masked = compute_pair_metrics(ref_p, cand_p, mask_img=mask_p)
        assert m_hud_unmasked["worst_tile_ssim"] < 0.85, f"expected worst_tile_ssim < 0.85, got {m_hud_unmasked}"
        assert m_hud_masked["ssim"] < 0.85, f"expected masked HUD SSIM < 0.85, got {m_hud_masked}"
        wt = m_hud_unmasked["worst_tile"]
        assert 1030 <= wt["x"] <= 1200 and 610 <= wt["y"] <= 680, f"worst_tile outside HUD box: {wt}"
        assert (hm_dir / "hud_diff.png").is_file() and (hm_dir / "hud_diff.png").read_bytes()[:8] == b"\x89PNG\r\n\x1a\n"

        # 1c. `--exclude-ui-mask` (invert_mask=True) excludes white HUD pixels so 3D render parity passes cleanly!
        m_hud_excl = compute_pair_metrics(ref_p, cand_p, mask_img=mask_p, invert_mask=True)
        assert (
            math.isclose(m_hud_excl["ms_ssim"], 1.0, rel_tol=1e-11)
            and m_hud_excl["mean_delta_e00"] == 0.0
            and m_hud_excl["hud_excluded_pct"] > 0.5
            and m_hud_excl["passed"]
        ), m_hud_excl

        # 2. Negative control: resolution mismatch MUST NOT raise KeyError('psnr_db')!
        small_p = tmp / "small.png"
        Image.fromarray(np.zeros((32, 32, 3), dtype=np.uint8), "RGB").save(small_p)
        m_mis = compute_pair_metrics(ref_p, small_p)
        assert "error" in m_mis and m_mis["psnr_db"] == 0.0 and m_mis["ssim"] == 0.0 and not m_mis["passed"], m_mis

        # 3. `--suite ui` recursive multi-suite discovery (`pause/pause`, `map/map`) + `"nodes"` / `"items"` semantic tree!
        uo, us = tmp / "ui_oracle", tmp / "ui_shift"
        (uo / "pause").mkdir(parents=True)
        (uo / "map").mkdir(parents=True)
        (us / "pause").mkdir(parents=True)
        (us / "map").mkdir(parents=True)
        Image.fromarray(ref_img[:128, :128], "RGB").save(uo / "pause" / "pause.png")
        Image.fromarray(ref_img[:128, :128], "RGB").save(us / "pause" / "pause.png")
        Image.fromarray(ref_img[:128, :128], "RGB").save(uo / "map" / "map.png")
        Image.fromarray(ref_img[:128, :128], "RGB").save(us / "map" / "map.png")
        (uo / "pause" / "pause.ui.json").write_text(
            json.dumps(
                {
                    "nodes": [
                        {
                            "path": "Root/Title",
                            "visible": True,
                            "text": "HORIZON FESTIVAL",
                            "active_bgf_slide": "INTRO_IN",
                            "screen_bbox": [10, 10, 110, 30],
                        }
                    ]
                }
            ),
            encoding="utf-8",
        )
        (us / "pause" / "pause.ui.json").write_text(
            (uo / "pause" / "pause.ui.json").read_text(encoding="utf-8"),
            encoding="utf-8",
        )
        # Map uses fallback `"items"` key in `.ui.json`!
        (uo / "map" / "map.ui.json").write_text(
            json.dumps({"items": [{"name": "MapPin", "text": "COLORADO", "screen_bbox": [20, 20, 80, 40]}]}),
            encoding="utf-8",
        )
        (us / "map" / "map.ui.json").write_text(
            (uo / "map" / "map.ui.json").read_text(encoding="utf-8"),
            encoding="utf-8",
        )
        o_rec = _discover_images(uo)
        s_rec = _discover_images(us)
        assert sorted(o_rec.keys()) == ["map/map", "pause/pause"], o_rec
        ui_ok = run_ui_suite("fh1", uo, us, sorted(o_rec.keys()), o_rec, s_rec, hm_dir)
        assert (
            ui_ok["passed"]
            and ui_ok["shots_compared"] == 2
            and ui_ok["anchor_measured"]
            and ui_ok["anchor_ok"]
            and ui_ok["mean_ssim"] >= 0.999
            and ui_ok["semantic_text_match_pct"] == 100.0
        ), ui_ok

        # Mutate text & slide -> semantic tree MUST fail!
        (us / "pause" / "pause.ui.json").write_text(
            json.dumps(
                {
                    "nodes": [
                        {
                            "path": "Root/Title",
                            "visible": True,
                            "text": "WRONG LABEL",
                            "active_bgf_slide": "IDLE",
                            "screen_bbox": [20, 10, 120, 30],
                        }
                    ]
                }
            ),
            encoding="utf-8",
        )
        ui_bad = run_ui_suite("fh1", uo, us, ["pause/pause"], {"pause/pause": uo / "pause" / "pause.png"}, {"pause/pause": us / "pause" / "pause.png"}, None)
        assert not ui_bad["passed"] and ui_bad["semantic_text_match_pct"] == 0.0 and ui_bad["median_anchor_px"] == 10.0, ui_bad

        # 3b. Negative control: missing anchor boxes MUST yield anchor_measured=False, median_anchor_px=None, anchor_ok=False!
        nb_o, nb_s = tmp / "nobox_o", tmp / "nobox_s"
        nb_o.mkdir()
        nb_s.mkdir()
        Image.fromarray(ref_img[:128, :128], "RGB").save(nb_o / "hud.png")
        Image.fromarray(ref_img[:128, :128], "RGB").save(nb_s / "hud.png")
        ui_nobox = run_ui_suite("fh1", nb_o, nb_s, ["hud"], {"hud": nb_o / "hud.png"}, {"hud": nb_s / "hud.png"}, None)
        assert (
            not ui_nobox["anchor_measured"]
            and not ui_nobox["anchor_ok"]
            and ui_nobox["median_anchor_px"] is None
            and ui_nobox["shots"][0]["mean_iou"] is None
            and not ui_nobox["passed"]
        ), ui_nobox

        # 3c. Visual NCC anchor extraction against pixel-only oracle (candidate-only `.ui.json`):
        #     exact match passes with ~0px error; shifted element (+7, +4 px) is honestly detected & fails anchor_ok!
        va_o, va_s = tmp / "vis_anch_o", tmp / "vis_anch_s"
        va_o.mkdir()
        va_s.mkdir()
        Image.fromarray(ref_img, "RGB").save(va_o / "hud.png")
        Image.fromarray(ref_img, "RGB").save(va_s / "hud.png")
        (va_s / "hud.ui.json").write_text(
            json.dumps({"nodes": [{"path": "HUD/Speedo", "visible": True, "screen_bbox": [1040, 620, 1200, 680]}]}),
            encoding="utf-8",
        )
        ui_va_ok = run_ui_suite("fh1", va_o, va_s, ["hud"], {"hud": va_o / "hud.png"}, {"hud": va_s / "hud.png"}, None)
        assert (
            ui_va_ok["anchor_measured"]
            and ui_va_ok["anchor_ok"]
            and ui_va_ok["median_anchor_px"] is not None
            and ui_va_ok["median_anchor_px"] < 0.5
        ), ui_va_ok

        cand_shift = sky.copy()
        cand_shift[624:684, 1047:1207] = ref_img[620:680, 1040:1200]
        Image.fromarray(cand_shift, "RGB").save(va_s / "hud.png")
        (va_s / "hud.ui.json").write_text(
            json.dumps({"nodes": [{"path": "HUD/Speedo", "visible": True, "screen_bbox": [1047, 624, 1207, 684]}]}),
            encoding="utf-8",
        )
        ui_va_bad = run_ui_suite("fh1", va_o, va_s, ["hud"], {"hud": va_o / "hud.png"}, {"hud": va_s / "hud.png"}, None)
        assert (
            ui_va_bad["anchor_measured"]
            and not ui_va_bad["anchor_ok"]
            and not ui_va_bad["passed"]
            and ui_va_bad["median_anchor_px"] is not None
            and 7.0 <= ui_va_bad["median_anchor_px"] <= 9.0
        ), ui_va_bad

        # 4. Enhancement overrides: `exempt` skips gate failure on redesigned settings screen while preserving raw SSIM,
        #    and `mask_regions` masks ONLY the declared extra-button rect while still catching bugs outside it!
        ov_o, ov_s = tmp / "ov_oracle", tmp / "ov_shift"
        ov_o.mkdir()
        ov_s.mkdir()
        Image.fromarray(ref_img, "RGB").save(ov_o / "settings_gfx.png")
        Image.fromarray(cand_corrupt, "RGB").save(ov_s / "settings_gfx.png")
        Image.fromarray(ref_img, "RGB").save(ov_o / "pause_extra.png")
        Image.fromarray(cand_corrupt, "RGB").save(ov_s / "pause_extra.png")
        (ov_o / "pause_extra.boxes.json").write_text(json.dumps({"menu": [40, 40, 400, 120]}), encoding="utf-8")
        (ov_s / "pause_extra.boxes.json").write_text(json.dumps({"menu": [40, 40, 400, 120]}), encoding="utf-8")
        test_ovs = [
            {
                "suite": "ui",
                "shot": "settings*",
                "mode": "exempt",
                "category": "shift_enhancement",
                "reason": "Extended Shift graphics settings",
                "ignore_rects": [],
                "min_ssim": None,
            },
            {
                "suite": "ui",
                "shot": "pause_extra",
                "mode": "mask_regions",
                "category": "shift_enhancement",
                "reason": "Extra Shift button at bottom-right",
                "ignore_rects": [[1040, 620, 160, 60]],
                "min_ssim": None,
            },
        ]
        ui_ov = run_ui_suite(
            "fh1",
            ov_o,
            ov_s,
            ["pause_extra", "settings_gfx"],
            {"pause_extra": ov_o / "pause_extra.png", "settings_gfx": ov_o / "settings_gfx.png"},
            {"pause_extra": ov_s / "pause_extra.png", "settings_gfx": ov_s / "settings_gfx.png"},
            None,
            overrides=test_ovs,
        )
        assert ui_ov["passed"] and ui_ov["mean_ssim"] >= 0.999, ui_ov
        assert ui_ov["exempt_shots"] == ["settings_gfx"] and len(ui_ov["overrides_applied"]) == 2, ui_ov

        # Negative control on mask_regions: corrupting pixels OUTSIDE the ignored rect MUST still fail!
        cand_outside = cand_corrupt.copy()
        cand_outside[40:360, 40:560] = (255, 0, 255)
        cand_outside[40:360:2, 40:560] = (0, 255, 0)
        Image.fromarray(cand_outside, "RGB").save(ov_s / "pause_extra.png")
        ui_ov_fail = run_ui_suite(
            "fh1",
            ov_o,
            ov_s,
            ["pause_extra"],
            {"pause_extra": ov_o / "pause_extra.png"},
            {"pause_extra": ov_s / "pause_extra.png"},
            None,
            overrides=test_ovs,
        )
        assert not ui_ov_fail["passed"] and ui_ov_fail["mean_ssim"] < 0.98, ui_ov_fail

    print(
        f"diff-visual self-test PASSED: ms_ssim_exact={m_exact['ms_ssim']:.4f}, "
        f"hud_excluded_ms_ssim={m_hud_excl['ms_ssim']:.4f} (excl={m_hud_excl['hud_excluded_pct']}%), "
        f"720p_corrupt_worst_tile={m_hud_unmasked['worst_tile_ssim']:.4f}, "
        f"recursive_ui={ui_ok['shots_compared']} shots (pass={ui_ok['passed']}), "
        f"nobox_anchor_ok={ui_nobox['anchor_ok']}, overrides_pass={ui_ov['passed']}"
    )
    return 0


def main() -> None:
    parser = argparse.ArgumentParser(description="SPVA Visual & UI4 Oracle Diff Runner.")
    parser.add_argument("--self-test", action="store_true", help="Run synthetic & negative-control self-tests")
    parser.add_argument("--game", default="fh1")
    parser.add_argument("--suite", choices=["render", "ui"], default="render")
    parser.add_argument("--oracle-dir", default="")
    parser.add_argument("--shift-dir", default="")
    parser.add_argument("--heatmaps-dir", default="", help="Optional output folder for amplified diff heatmap PNGs")
    parser.add_argument("--overrides", default="", help="Optional path to ui_overrides.toml")
    parser.add_argument(
        "--exclude-ui-mask",
        action=argparse.BooleanOptionalAction,
        default=True,
        help="Exclude 2D HUD pixels via `<shot>.mask.png` in shift_dir for `--suite render` (default: True)",
    )
    args = parser.parse_args()

    if args.self_test:
        sys.exit(run_self_test())

    if not args.oracle_dir or not args.shift_dir:
        parser.error("--oracle-dir and --shift-dir are required unless --self-test is passed")

    odir = Path(args.oracle_dir)
    sdir = Path(args.shift_dir)
    oimgs = _discover_images(odir, recursive=True)
    simgs = _discover_images(sdir, recursive=True)
    common = sorted(set(oimgs) & set(simgs))
    if not common:
        sys.exit(f"No matching PNG/PPM stems between {odir} and {sdir}")

    heatmaps_dir = Path(args.heatmaps_dir) if args.heatmaps_dir else (ROOT / ".local" / "truth" / args.game / "reports" / "latest" / "diffs")
    try:
        heatmaps_dir.mkdir(parents=True, exist_ok=True)
    except OSError:
        heatmaps_dir = None

    overrides = load_ui_overrides(args.game, Path(args.overrides) if args.overrides else None)

    if args.suite == "ui":
        report = run_ui_suite(args.game, odir, sdir, common, oimgs, simgs, heatmaps_dir, overrides=overrides)
        out_name = "ui_parity.json"
    else:
        shots = []
        for k in common:
            safe_k = k.replace("/", "__")
            hm = (heatmaps_dir / f"render_{safe_k}_diff.png") if heatmaps_dir is not None else None
            ui_mask_path = None
            if args.exclude_ui_mask:
                cand_m = simgs[k].with_name(simgs[k].stem + ".mask.png")
                if cand_m.is_file():
                    ui_mask_path = cand_m
            shots.append(
                compute_pair_metrics(
                    oimgs[k],
                    simgs[k],
                    heatmap_out=hm,
                    mask_img=ui_mask_path,
                    invert_mask=bool(ui_mask_path is not None),
                    shot_name=k,
                )
            )
        mean_ssim = sum(s["ssim"] for s in shots) / len(shots)
        min_ssim = min(s["ssim"] for s in shots)
        mean_ms_ssim = sum(s["ms_ssim"] for s in shots) / len(shots)
        min_ms_ssim = min(s["ms_ssim"] for s in shots)
        mean_p05_tile_ms = sum(s["p05_tile_ms_ssim"] for s in shots) / len(shots)
        min_p05_tile_ms = min(s["p05_tile_ms_ssim"] for s in shots)
        mean_p05 = sum(s["p05_window_ssim"] for s in shots) / len(shots)
        worst_tile_ssim = min(s["worst_tile_ssim"] for s in shots)
        mean_psnr = sum(s["psnr_db"] for s in shots) / len(shots)
        mean_de00 = sum(s["mean_delta_e00"] for s in shots) / len(shots)
        p95_de00 = max(s["p95_delta_e00"] for s in shots)
        mean_flip = sum(s["flip_edge_error"] for s in shots) / len(shots)
        mean_hud_excl = sum(s.get("hud_excluded_pct", 0.0) for s in shots) / len(shots)
        mean_reg_de = {
            reg: round(sum(s.get("regional_delta_e00", {}).get(reg, 0.0) for s in shots) / len(shots), 3)
            for reg in ("sky", "center", "ground")
        }
        score_pct = round(max(0.0, min(100.0, mean_ms_ssim * 100.0)), 2)
        report = {
            "game": args.game,
            "suite": "render",
            "status": "measured",
            "generated_at": datetime.now(timezone.utc).isoformat(),
            "score_pct": score_pct,
            "mean_ms_ssim": round(mean_ms_ssim, 4),
            "min_ms_ssim": round(min_ms_ssim, 4),
            "mean_p05_tile_ms_ssim": round(mean_p05_tile_ms, 4),
            "min_p05_tile_ms_ssim": round(min_p05_tile_ms, 4),
            "mean_ssim": round(mean_ssim, 4),
            "min_ssim": round(min_ssim, 4),
            "mean_p05_window_ssim": round(mean_p05, 4),
            "worst_tile_ssim": round(worst_tile_ssim, 4),
            "mean_psnr_db": round(mean_psnr, 2),
            "mean_delta_e00": mean_de00,
            "max_p95_delta_e00": round(p95_de00, 3),
            "mean_regional_delta_e00": mean_reg_de,
            "mean_flip_edge_error": round(mean_flip, 4),
            "hud_excluded_pct": round(mean_hud_excl, 2),
            "passed": (
                all(s.get("passed", False) for s in shots)
                and mean_ms_ssim >= 0.88
                and mean_de00 <= 4.0
                and mean_p05_tile_ms >= 0.65
            ),
            "shots_compared": len(shots),
            "shots": shots,
        }
        out_name = "render_parity.json"

    out_path = ROOT / "parity" / args.game / out_name
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    metric_txt = (
        f"MS-SSIM={report['mean_ms_ssim']:.4f}, dE00={report['mean_delta_e00']:.2f}, p05_tile={report['mean_p05_tile_ms_ssim']:.4f}"
        if args.suite == "render"
        else f"mean SSIM={report['mean_ssim']:.4f}, anchor_ok={report.get('anchor_ok')}"
    )
    print(
        f"[diff-visual] {args.game}/{args.suite}: {report['shots_compared']} shots, "
        f"{metric_txt}, mean PSNR={report['mean_psnr_db']:.2f} dB -> {report['score_pct']:.2f}%"
    )
    for s in sorted(report["shots"], key=lambda x: x.get("ms_ssim", x["ssim"]))[:10]:
        extra = (
            f" MS-SSIM={s['ms_ssim']:.4f} dE00={s['mean_delta_e00']:.2f} p05_tile={s['p05_tile_ms_ssim']:.3f}"
            if "ms_ssim" in s
            else ""
        )
        print(f"  {s['shot']:<36s} SSIM={s['ssim']:.4f} PSNR={s['psnr_db']:5.2f} dB{extra}")


if __name__ == "__main__":
    main()
