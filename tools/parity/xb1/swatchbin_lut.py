#!/usr/bin/env python3
"""Clean-room FH2 Xbox One `.swatchbin` 3D LUT decoder & 8-LUT trilinear reference.

Parses Durango ForzaTech `burG` / `TXCB` / `TXCH` 16x16x16 3D LUT `.swatchbin`
containers (e.g. `PostEffects.zip/ColourGradingMaps/*.swatchbin`) and detiles
AMD GCN `1D_THIN` 8x8 Morton micro-tiles directly in pure Python + NumPy without
requiring `xg.dll`.

Also provides the reference 8-LUT trilinear composite (`Zone{A,B} x Weather{A,B}
x {Day,Night}`) and trilinear 3D LUT sampling helper for static & GPU compute
shader verification.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import zipfile
from pathlib import Path
from typing import Any

import numpy as np

BURG_MAGIC = b"burG"
TXCB_TAGS = (b"BCXT", b"TXCB")
TXCH_TAGS = (b"HCXT", b"TXCH")
DEFAULT_LUT_HEADER_BYTES = 0x53


def morton_index_8x8(lx: int, ly: int) -> int:
    """Return the element index inside an 8x8 AMD GCN 1D_THIN 32bpp micro-tile."""
    return (
        (lx & 1)
        | ((ly & 1) << 1)
        | (((lx >> 1) & 1) << 2)
        | (((ly >> 1) & 1) << 3)
        | (((lx >> 2) & 1) << 4)
        | (((ly >> 2) & 1) << 5)
    )


def _build_morton_8x8_table() -> tuple[np.ndarray, np.ndarray]:
    xs = np.zeros(64, dtype=np.int32)
    ys = np.zeros(64, dtype=np.int32)
    for ly in range(8):
        for lx in range(8):
            idx = morton_index_8x8(lx, ly)
            xs[idx] = lx
            ys[idx] = ly
    return xs, ys


_MORTON_X, _MORTON_Y = _build_morton_8x8_table()


def detile_gcn_1d_thin_3d(
    raw_mip0: bytes,
    width: int = 16,
    height: int = 16,
    depth: int = 16,
    *,
    bgra: bool = False,
) -> np.ndarray:
    """Detile an AMD GCN 1D_THIN 32bpp 3D texture into shape (depth, height, width, 4) uint8 RGBA."""
    tiles_x = max(1, (width + 7) // 8)
    tiles_y = max(1, (height + 7) // 8)
    expected_bytes = depth * tiles_y * tiles_x * 64 * 4
    if len(raw_mip0) < expected_bytes:
        raise ValueError(
            f"1D_THIN mip-0 buffer too small: got {len(raw_mip0)} B, need {expected_bytes} B "
            f"for {width}x{height}x{depth}"
        )

    tiled = np.frombuffer(raw_mip0[:expected_bytes], dtype=np.uint8).reshape(depth, tiles_y, tiles_x, 64, 4)
    padded = np.zeros((depth, tiles_y * 8, tiles_x * 8, 4), dtype=np.uint8)
    for ty in range(tiles_y):
        y0 = ty * 8
        for tx in range(tiles_x):
            x0 = tx * 8
            padded[:, y0 + _MORTON_Y, x0 + _MORTON_X, :] = tiled[:, ty, tx, :, :]

    linear = padded[:, :height, :width, :].copy()
    if bgra:
        linear = linear[..., [2, 1, 0, 3]]
    return linear


def encode_gcn_1d_thin_3d(linear_rgba: np.ndarray, *, bgra: bool = False) -> bytes:
    """Encode a linear (depth, height, width, 4) uint8 RGBA 3D array into AMD GCN 1D_THIN bytes."""
    if linear_rgba.ndim != 4 or linear_rgba.shape[3] != 4:
        raise ValueError(f"Expected (D, H, W, 4) array, got {linear_rgba.shape}")
    depth, height, width, _ = linear_rgba.shape
    src = linear_rgba[..., [2, 1, 0, 3]] if bgra else linear_rgba
    tiles_x = max(1, (width + 7) // 8)
    tiles_y = max(1, (height + 7) // 8)
    padded = np.zeros((depth, tiles_y * 8, tiles_x * 8, 4), dtype=np.uint8)
    padded[:, :height, :width, :] = src.astype(np.uint8)
    tiled = np.zeros((depth, tiles_y, tiles_x, 64, 4), dtype=np.uint8)
    for ty in range(tiles_y):
        y0 = ty * 8
        for tx in range(tiles_x):
            x0 = tx * 8
            tiled[:, ty, tx, :, :] = padded[:, y0 + _MORTON_Y, x0 + _MORTON_X, :]
    return tiled.tobytes()


def _find_any_tag(raw: bytes, tags: tuple[bytes, ...]) -> int:
    for tag in tags:
        off = raw.find(tag)
        if off >= 0:
            return off
    return -1


def _parse_swatchbin_header(raw: bytes) -> dict[str, Any]:
    """Parse ForzaTech `burG` / `TXCB` (`BCXT`) / `TXCH` (`HCXT`) header for a 3D LUT `.swatchbin`."""
    if len(raw) < 16 or raw[:4] != BURG_MAGIC:
        raise ValueError(f"Invalid swatchbin magic: expected {BURG_MAGIC!r}, got {raw[:4]!r}")

    txcb_off = _find_any_tag(raw, TXCB_TAGS)
    txch_off = _find_any_tag(raw, TXCH_TAGS)
    if txcb_off < 0:
        raise ValueError("Missing TXCB/BCXT chunk in swatchbin container")

    # Standard 16x16x16 Durango LUT layout: 0x53 header + 16384 B mip-0 + 3840 B mips 1..4 = 20307 B.
    width, height, depth, mip_count = 16, 16, 16, 5
    data_offset = DEFAULT_LUT_HEADER_BYTES
    encoding = "rgba8"
    txch_fields: dict[str, Any] = {}

    if txcb_off + 24 <= len(raw):
        _ver, _sub, _txch_ptr, blk_data_off, blk_data_sz = struct.unpack_from("<HHIII", raw, txcb_off + 4)
        if 0x28 <= blk_data_off < len(raw) and blk_data_off + blk_data_sz <= len(raw):
            data_offset = blk_data_off
            txch_fields["txcb_data_size"] = blk_data_sz

    if txch_off >= 0 and txch_off + 40 <= len(raw):
        txch_fields["txch_offset"] = txch_off
        if txch_off + 0x26 <= len(raw):
            # Verified Durango TXCH layout:
            # +0x18: width(u16), +0x1A: height(u16), +0x1C: depth(u16),
            # +0x1E..+0x23: mip0 dims(3x u16), +0x24: mip_count(u8)
            w, h, d = struct.unpack_from("<3H", raw, txch_off + 0x18)
            if w in (8, 16, 32, 64) and h in (8, 16, 32, 64) and d in (8, 16, 32, 64):
                width, height, depth = w, h, d
                mip_count = int(raw[txch_off + 0x24]) if txch_off + 0x25 <= len(raw) else 1
        elif len(raw) - DEFAULT_LUT_HEADER_BYTES in (16384, 16384 + 3840):
            data_offset = DEFAULT_LUT_HEADER_BYTES
            width, height, depth = 16, 16, 16
            mip_count = 5 if len(raw) - DEFAULT_LUT_HEADER_BYTES == 16384 + 3840 else 1

    return {
        "magic": "burG",
        "txcb_offset": txcb_off,
        "txch_offset": txch_off,
        "data_offset": data_offset,
        "width": width,
        "height": height,
        "depth": depth,
        "mip_count": mip_count,
        "encoding": encoding,
        "file_size": len(raw),
        **txch_fields,
    }


def _detect_channel_order_and_monotonicity(lut_rgba: np.ndarray) -> dict[str, Any]:
    """Verify decoded 3D LUT monotonicity along (x=R, y=G, z=B) axes (no retail data emitted)."""
    d, h, w, _ = lut_rgba.shape
    f = lut_rgba.astype(np.float32) / 255.0
    # Expected identity ramps along X(R), Y(G), Z(B)
    r_x = np.mean(f[:, :, -1, 0] - f[:, :, 0, 0])
    g_y = np.mean(f[:, -1, :, 1] - f[:, 0, :, 1])
    b_z = np.mean(f[-1, :, :, 2] - f[0, :, :, 2])
    # Check if B and R are swapped (BGRA)
    b_x = np.mean(f[:, :, -1, 2] - f[:, :, 0, 2])
    r_z = np.mean(f[-1, :, :, 0] - f[0, :, :, 0])
    likely_bgra = (b_x > r_x + 0.25) and (r_z > b_z + 0.25)
    return {
        "delta_r_along_x": round(float(r_x), 4),
        "delta_g_along_y": round(float(g_y), 4),
        "delta_b_along_z": round(float(b_z), 4),
        "likely_bgra": bool(likely_bgra),
        "min_rgb": [int(lut_rgba[..., c].min()) for c in range(3)],
        "max_rgb": [int(lut_rgba[..., c].max()) for c in range(3)],
        "mean_rgb": [round(float(f[..., c].mean()), 4) for c in range(3)],
        "alpha_min_max": [int(lut_rgba[..., 3].min()), int(lut_rgba[..., 3].max())],
    }


def parse_swatchbin_lut(
    raw: bytes,
    *,
    source_name: str = "",
    auto_channel_order: bool = True,
) -> tuple[np.ndarray, dict[str, Any]]:
    """Decode a `.swatchbin` 3D LUT into `(depth, height, width, 4)` uint8 RGBA + clean-room metadata."""
    hdr = _parse_swatchbin_header(raw)
    w, h, d = int(hdr["width"]), int(hdr["height"]), int(hdr["depth"])
    off = int(hdr["data_offset"])
    lut = detile_gcn_1d_thin_3d(raw[off:], w, h, d, bgra=False)
    stats = _detect_channel_order_and_monotonicity(lut)
    channel_order = "rgba8"
    if auto_channel_order and stats["likely_bgra"]:
        lut = lut[..., [2, 1, 0, 3]].copy()
        stats = _detect_channel_order_and_monotonicity(lut)
        channel_order = "bgra8_swizzled_to_rgba8"

    meta = {
        "source": source_name,
        "header": hdr,
        "channel_order": channel_order,
        "shape": [d, h, w, 4],
        "sha256_linear_rgba": hashlib.sha256(lut.tobytes()).hexdigest(),
        "diagnostics": stats,
    }
    return lut, meta


def make_synthetic_swatchbin_lut(linear_rgba: np.ndarray, *, bgra: bool = False) -> bytes:
    """Build a synthetic `burG`/`TXCB`/`TXCH` 16x16x16 `.swatchbin` buffer for unit tests."""
    d, h, w, c = linear_rgba.shape
    if (d, h, w, c) != (16, 16, 16, 4):
        raise ValueError("Synthetic swatchbin builder requires shape (16, 16, 16, 4)")
    header = bytearray(DEFAULT_LUT_HEADER_BYTES)
    header[0:4] = BURG_MAGIC
    struct.pack_into("<HHII", header, 4, 1, 1, DEFAULT_LUT_HEADER_BYTES, DEFAULT_LUT_HEADER_BYTES + 16384 + 3840)
    header[16:20] = TXCB_TAGS[0]
    struct.pack_into("<HHIIII", header, 20, 2, 1, 0x28, DEFAULT_LUT_HEADER_BYTES, 16384 + 3840, 16384 + 3840)
    header[0x28:0x2C] = TXCH_TAGS[0]
    struct.pack_into("<6HB", header, 0x40, w, h, d, w, h, d, 5)
    mip0 = encode_gcn_1d_thin_3d(linear_rgba, bgra=bgra)
    mips_1_to_4 = bytes(3840)
    return bytes(header) + mip0 + mips_1_to_4


def blend_8_luts_trilinear(
    luts: list[np.ndarray] | dict[str, np.ndarray],
    zone_w: float,
    weather_w: float,
    night_w: float,
) -> np.ndarray:
    """Trilinearly composite 8 16x16x16 3D LUTs matching Durango `blob_188` CS.

    Slot ordering when passing a list of 8 LUTs:
      [0] ZoneAWeatherA       (z=0, w=0, n=0)
      [1] ZoneAWeatherB       (z=0, w=1, n=0)
      [2] ZoneBWeatherA       (z=1, w=0, n=0)
      [3] ZoneBWeatherB       (z=1, w=1, n=0)
      [4] ZoneAWeatherANight  (z=0, w=0, n=1)
      [5] ZoneAWeatherBNight  (z=0, w=1, n=1)
      [6] ZoneBWeatherANight  (z=1, w=0, n=1)
      [7] ZoneBWeatherBNight  (z=1, w=1, n=1)
    Returns float32 RGBA in [0, 1] with shape (16, 16, 16, 4).
    """
    names = (
        "ZoneAWeatherA",
        "ZoneAWeatherB",
        "ZoneBWeatherA",
        "ZoneBWeatherB",
        "ZoneAWeatherANight",
        "ZoneAWeatherBNight",
        "ZoneBWeatherANight",
        "ZoneBWeatherBNight",
    )
    if isinstance(luts, dict):
        ordered = [luts[n] for n in names]
    else:
        if len(luts) != 8:
            raise ValueError(f"Expected 8 LUTs for trilinear blend, got {len(luts)}")
        ordered = list(luts)

    zw = float(np.clip(zone_w, 0.0, 1.0))
    ww = float(np.clip(weather_w, 0.0, 1.0))
    nw = float(np.clip(night_w, 0.0, 1.0))

    def _to_f32(arr: np.ndarray) -> np.ndarray:
        if arr.dtype == np.uint8:
            return arr.astype(np.float32) / 255.0
        return arr.astype(np.float32)

    f = [_to_f32(a) for a in ordered]
    day_za = f[0] * (1.0 - ww) + f[1] * ww
    day_zb = f[2] * (1.0 - ww) + f[3] * ww
    day = day_za * (1.0 - zw) + day_zb * zw

    ngt_za = f[4] * (1.0 - ww) + f[5] * ww
    ngt_zb = f[6] * (1.0 - ww) + f[7] * ww
    ngt = ngt_za * (1.0 - zw) + ngt_zb * zw

    return np.clip(day * (1.0 - nw) + ngt * nw, 0.0, 1.0).astype(np.float32)


def sample_lut_trilinear(lut_3d: np.ndarray, rgb: np.ndarray) -> np.ndarray:
    """Evaluate a (D, H, W, C) 3D LUT with standard half-texel-aligned trilinear interpolation."""
    lut = lut_3d.astype(np.float32) / 255.0 if lut_3d.dtype == np.uint8 else lut_3d.astype(np.float32)
    d, h, w, _ = lut.shape
    pts = np.clip(np.asarray(rgb, dtype=np.float32), 0.0, 1.0)
    orig_shape = pts.shape
    flat = pts.reshape(-1, 3)

    x = flat[:, 0] * (w - 1)
    y = flat[:, 1] * (h - 1)
    z = flat[:, 2] * (d - 1)

    x0 = np.floor(x).astype(np.int32)
    y0 = np.floor(y).astype(np.int32)
    z0 = np.floor(z).astype(np.int32)
    x1 = np.minimum(x0 + 1, w - 1)
    y1 = np.minimum(y0 + 1, h - 1)
    z1 = np.minimum(z0 + 1, d - 1)

    fx = (x - x0)[:, None]
    fy = (y - y0)[:, None]
    fz = (z - z0)[:, None]

    c000 = lut[z0, y0, x0, :3]
    c100 = lut[z0, y0, x1, :3]
    c010 = lut[z0, y1, x0, :3]
    c110 = lut[z0, y1, x1, :3]
    c001 = lut[z1, y0, x0, :3]
    c101 = lut[z1, y0, x1, :3]
    c011 = lut[z1, y1, x0, :3]
    c111 = lut[z1, y1, x1, :3]

    c00 = c000 * (1.0 - fx) + c100 * fx
    c10 = c010 * (1.0 - fx) + c110 * fx
    c01 = c001 * (1.0 - fx) + c101 * fx
    c11 = c011 * (1.0 - fx) + c111 * fx

    c0 = c00 * (1.0 - fy) + c10 * fy
    c1 = c01 * (1.0 - fy) + c11 * fy
    out = c0 * (1.0 - fz) + c1 * fz
    return out.reshape(orig_shape)


def scan_posteffects_luts(posteffects_zip: Path) -> dict[str, Any]:
    """Decode all `.swatchbin` 3D LUTs under `ColourGradingMaps/` in `PostEffects.zip`."""
    entries: list[dict[str, Any]] = []
    with zipfile.ZipFile(posteffects_zip, "r") as zf:
        members = [
            m
            for m in zf.namelist()
            if m.lower().endswith(".swatchbin") and "colourgradingmaps" in m.replace("\\", "/").lower()
        ]
        members.sort()
        for m in members:
            raw = zf.read(m)
            _lut, meta = parse_swatchbin_lut(raw, source_name=m)
            entries.append(meta)

    return {
        "schema_version": 1,
        "source_path": str(posteffects_zip),
        "lut_count": len(entries),
        "luts": entries,
    }


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--xb1-mount", type=Path, default=None, help="Root of extracted Spire 1.0.0.6 Mount directory")
    ap.add_argument("--posteffects-zip", type=Path, default=None, help="Path to media/PostEffects.zip")
    ap.add_argument("--file", type=Path, default=None, help="Single .swatchbin file to inspect")
    ap.add_argument("--out-dir", type=Path, default=None, help="Scratch directory for clean-room LUT manifest JSON")
    args = ap.parse_args(argv)

    if args.file:
        _lut, meta = parse_swatchbin_lut(args.file.read_bytes(), source_name=args.file.name)
        print(json.dumps(meta, indent=2))
        return 0

    zip_path = args.posteffects_zip or (args.xb1_mount / "media" / "PostEffects.zip" if args.xb1_mount else None)
    if zip_path is None or not zip_path.is_file():
        print(f"ERROR: PostEffects.zip not found: {zip_path}", file=sys.stderr)
        return 1

    rep = scan_posteffects_luts(zip_path)
    if args.out_dir:
        args.out_dir.mkdir(parents=True, exist_ok=True)
        (args.out_dir / "swatchbin_luts_manifest.json").write_text(json.dumps(rep, indent=2), encoding="utf-8")

    print(json.dumps(rep, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
