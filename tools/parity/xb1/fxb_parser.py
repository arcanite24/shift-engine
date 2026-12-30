#!/usr/bin/env python3
"""Clean-room pure-Python parser & evaluator for FH2 Xbox One `FxBk` curve banks.

Decodes ForzaTech `FxBk` (`ver=0x5208`, `plat='XOne'`) binary curve banks such as
`TimeOfDay.fxb` (227 parameters + 4 weather overrides) and `WeatherManager.fxb`
(45 parameters), supporting:
  - Piecewise linear float curves (`interp_mode=0`)
  - Piecewise cubic polynomial float curves (`interp_mode=1`)
  - Piecewise linear ARGB color curves (`prop_type=3`)
  - Inline int/bool (`0`), inline float32 (`4`), vec2 range (`5`), and string (`8`)

Provides `FxbBank.evaluate(tod_hours, weather_preset)` for arbitrary `(tod_hours,
weather_preset)` queries and a synthetic `FxBk` builder for clean-room unit tests.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

FXBK_MAGIC = b"FxBk"
FXBK_VERSION_XB1 = 0x5208
FXBK_PLAT_XONE = b"XOne"

PROP_TYPE_INT = 0
PROP_TYPE_COLOR_CURVE = 3
PROP_TYPE_FLOAT = 4
PROP_TYPE_VEC2 = 5
PROP_TYPE_FLOAT_CURVE = 7
PROP_TYPE_STRING = 8


def _read_cstr(buf: bytes, off: int) -> str:
    if off <= 0 or off >= len(buf):
        return ""
    end = buf.find(b"\x00", off)
    if end < 0:
        end = len(buf)
    return buf[off:end].decode("ascii", errors="replace")


def _unpack_argb_u32(val: int) -> list[float]:
    a = ((val >> 24) & 0xFF) / 255.0
    r = ((val >> 16) & 0xFF) / 255.0
    g = ((val >> 8) & 0xFF) / 255.0
    b = (val & 0xFF) / 255.0
    return [r, g, b, a]


def _pack_argb_u32(r: float, g: float, b: float, a: float = 1.0) -> int:
    ai = max(0, min(255, int(round(a * 255.0))))
    ri = max(0, min(255, int(round(r * 255.0))))
    gi = max(0, min(255, int(round(g * 255.0))))
    bi = max(0, min(255, int(round(b * 255.0))))
    return (ai << 24) | (ri << 16) | (gi << 8) | bi


@dataclass(frozen=True)
class FloatCurve:
    interp_mode: int
    # For interp_mode == 0: list of (t, val)
    # For interp_mode == 1: list of (t_end, a, b, c, d)
    keys: tuple[tuple[float, ...], ...]

    def evaluate(self, t_norm: float) -> float:
        t = max(0.0, min(1.0, float(t_norm)))
        if not self.keys:
            return 0.0
        if self.interp_mode == 1:
            t_prev = 0.0
            for seg in self.keys:
                t_end, a, b, c, d = seg[0], seg[1], seg[2], seg[3], seg[4]
                if t <= t_end or seg is self.keys[-1]:
                    dt = max(0.0, min(t, t_end) - t_prev)
                    return float(((a * dt + b) * dt + c) * dt + d)
                t_prev = t_end
            last = self.keys[-1]
            return float(last[4])

        # Piecewise linear interpolation (interp_mode == 0)
        if t <= self.keys[0][0]:
            return float(self.keys[0][1])
        for i in range(len(self.keys) - 1):
            t0, v0 = self.keys[i][0], self.keys[i][1]
            t1, v1 = self.keys[i + 1][0], self.keys[i + 1][1]
            if t <= t1:
                span = t1 - t0
                if span <= 1e-9:
                    return float(v1)
                frac = (t - t0) / span
                return float(v0 + (v1 - v0) * frac)
        return float(self.keys[-1][1])


@dataclass(frozen=True)
class ColorCurve:
    # Tuple of (t, r, g, b, a) in [0, 1]
    keys: tuple[tuple[float, float, float, float, float], ...]

    def evaluate(self, t_norm: float) -> list[float]:
        t = max(0.0, min(1.0, float(t_norm)))
        if not self.keys:
            return [0.0, 0.0, 0.0, 1.0]
        if t <= self.keys[0][0]:
            return list(self.keys[0][1:])
        for i in range(len(self.keys) - 1):
            k0 = self.keys[i]
            k1 = self.keys[i + 1]
            if t <= k1[0]:
                span = k1[0] - k0[0]
                if span <= 1e-9:
                    return list(k1[1:])
                frac = (t - k0[0]) / span
                return [float(k0[c] + (k1[c] - k0[c]) * frac) for c in range(1, 5)]
        return list(self.keys[-1][1:])


@dataclass(frozen=True)
class FxbPropertyDef:
    schema: str
    name: str
    prop_type: int
    default_value: Any


@dataclass
class FxbComponent:
    schema: str
    name: str
    start: float
    duration: float
    overrides: dict[str, Any] = field(default_factory=dict)


@dataclass
class FxbBank:
    root_name: str
    version: int
    platform: str
    file_size: int
    schemas: dict[str, list[FxbPropertyDef]]
    components: list[FxbComponent]
    source_path: str = ""

    @property
    def primary_schema_name(self) -> str:
        if self.root_name in self.schemas:
            return self.root_name
        return next(iter(self.schemas), "")

    @property
    def param_names(self) -> list[str]:
        """Return parameter names in the primary schema (excluding metadata `Name`)."""
        props = self.schemas.get(self.primary_schema_name, [])
        return [p.name for p in props if p.name != "Name"]

    @property
    def param_count(self) -> int:
        return len(self.param_names)

    @property
    def preset_names(self) -> list[str]:
        return [c.name for c in self.components if c.name]

    def _find_base_component(self) -> FxbComponent | None:
        primary = self.primary_schema_name
        for c in self.components:
            if c.schema == primary:
                return c
        return self.components[0] if self.components else None

    def _find_preset_component(self, preset: str | None) -> FxbComponent | None:
        if not preset:
            return None
        want = preset.strip().casefold()
        for c in self.components:
            if c.name.casefold() == want:
                return c
        return None

    def evaluate(
        self,
        tod_hours: float = 12.0,
        weather_preset: str | None = None,
        *,
        t_norm: float | None = None,
    ) -> dict[str, Any]:
        """Evaluate all parameters in the primary schema at `(tod_hours, weather_preset)`."""
        if t_norm is None:
            if abs(tod_hours - 24.0) <= 1e-6:
                t = 1.0
            else:
                t = (float(tod_hours) % 24.0) / 24.0
        else:
            t = max(0.0, min(1.0, float(t_norm)))

        primary = self.primary_schema_name
        defs = self.schemas.get(primary, [])
        raw_vals: dict[str, Any] = {p.name: p.default_value for p in defs if p.name != "Name"}

        base_comp = self._find_base_component()
        if base_comp is not None:
            for k, v in base_comp.overrides.items():
                if k != "Name":
                    raw_vals[k] = v

        preset_comp = self._find_preset_component(weather_preset)
        if preset_comp is not None and preset_comp is not base_comp:
            for k, v in preset_comp.overrides.items():
                if k != "Name":
                    raw_vals[k] = v

        evaluated: dict[str, Any] = {}
        for name, val in raw_vals.items():
            if isinstance(val, FloatCurve):
                evaluated[name] = val.evaluate(t)
            elif isinstance(val, ColorCurve):
                evaluated[name] = val.evaluate(t)
            else:
                evaluated[name] = val
        return evaluated

    def summary(self) -> dict[str, Any]:
        return {
            "source_path": self.source_path,
            "root_name": self.root_name,
            "version": f"0x{self.version:04x}",
            "platform": self.platform,
            "file_size": self.file_size,
            "primary_schema": self.primary_schema_name,
            "param_count": self.param_count,
            "schema_counts": {k: len(v) for k, v in self.schemas.items()},
            "presets": self.preset_names,
            "component_details": [
                {
                    "name": c.name,
                    "schema": c.schema,
                    "start": c.start,
                    "duration": c.duration,
                    "override_count": len(c.overrides),
                }
                for c in self.components
            ],
        }


def _decode_value(buf: bytes, prop_type: int, voff: int) -> Any:
    if prop_type == PROP_TYPE_INT:
        return int(struct.unpack("<i", struct.pack("<I", voff))[0])
    if prop_type == PROP_TYPE_FLOAT:
        return float(struct.unpack("<f", struct.pack("<I", voff))[0])
    if prop_type == PROP_TYPE_STRING:
        return _read_cstr(buf, voff)
    if prop_type == PROP_TYPE_VEC2:
        if 0 < voff and voff + 8 <= len(buf):
            x, y = struct.unpack_from("<2f", buf, voff)
            return [float(x), float(y)]
        return [0.0, 0.0]
    if prop_type == PROP_TYPE_COLOR_CURVE:
        if 0 < voff and voff + 4 <= len(buf):
            cnt = struct.unpack_from("<I", buf, voff)[0]
            if cnt <= 4096 and voff + 4 + cnt * 8 <= len(buf):
                keys = []
                for k in range(cnt):
                    tk, col_u32 = struct.unpack_from("<fI", buf, voff + 4 + k * 8)
                    r, g, b, a = _unpack_argb_u32(col_u32)
                    keys.append((float(tk), r, g, b, a))
                return ColorCurve(tuple(keys))
        return ColorCurve(())
    if prop_type == PROP_TYPE_FLOAT_CURVE:
        if 0 < voff and voff + 8 <= len(buf):
            im, cnt = struct.unpack_from("<2I", buf, voff)
            if im == 1 and cnt <= 4096 and voff + 8 + cnt * 20 <= len(buf):
                segs = [tuple(float(x) for x in struct.unpack_from("<5f", buf, voff + 8 + k * 20)) for k in range(cnt)]
                return FloatCurve(1, tuple(segs))
            if im == 0 and cnt <= 4096 and voff + 8 + cnt * 8 <= len(buf):
                pts = [tuple(float(x) for x in struct.unpack_from("<2f", buf, voff + 8 + k * 8)) for k in range(cnt)]
                return FloatCurve(0, tuple(pts))
        return FloatCurve(0, ())
    return voff


def parse_fxb_bytes(buf: bytes, *, source_path: str = "") -> FxbBank:
    """Parse a Durango `FxBk` (`ver=0x5208`, `plat='XOne'`) binary curve bank."""
    if len(buf) < 0x60:
        raise ValueError(f"FxBk buffer too small ({len(buf)} bytes)")
    magic = buf[0:4]
    if magic != FXBK_MAGIC:
        raise ValueError(f"Invalid FxBk magic: expected {FXBK_MAGIC!r}, got {magic!r}")
    version = struct.unpack_from("<I", buf, 4)[0]
    plat = buf[8:12].decode("ascii", errors="replace")
    if version != FXBK_VERSION_XB1:
        raise ValueError(f"Unsupported FxBk version 0x{version:x} (expected 0x{FXBK_VERSION_XB1:x})")

    hdr = struct.unpack_from("<24I", buf, 0)
    file_size = hdr[3]
    root_name = _read_cstr(buf, hdr[4])
    num_schemas = hdr[15]
    schema_off = hdr[16]
    num_effects = hdr[22]
    effects_off = hdr[23]

    schemas: dict[str, list[FxbPropertyDef]] = {}
    prop_by_off: dict[int, FxbPropertyDef] = {}
    schema_name_by_off: dict[int, str] = {}

    pos = schema_off
    for _ in range(num_schemas):
        if pos + 8 > len(buf):
            break
        sname_off, n_props = struct.unpack_from("<2I", buf, pos)
        sname = _read_cstr(buf, sname_off)
        schema_name_by_off[pos] = sname
        pos += 8
        defs: list[FxbPropertyDef] = []
        for _pi in range(n_props):
            if pos + 16 > len(buf):
                break
            p_off = pos
            noff, ptype, _unk, voff = struct.unpack_from("<4I", buf, pos)
            pname = _read_cstr(buf, noff)
            pdef = FxbPropertyDef(
                schema=sname,
                name=pname,
                prop_type=ptype,
                default_value=_decode_value(buf, ptype, voff),
            )
            defs.append(pdef)
            prop_by_off[p_off] = pdef
            pos += 16
        schemas[sname] = defs

    components: list[FxbComponent] = []
    # Walk effect table (header[22] effects starting at header[23]).
    # Each effect header is followed by timeline pointers and a linked component list.
    epos = effects_off
    seen_comp_offsets: set[int] = set()
    for _ei in range(max(num_effects, 0)):
        if epos <= 0 or epos + 44 > len(buf):
            break
        ename_off, _st, _dur, _u3, _u4, _tl_hdr_off, _u6, n_tl = struct.unpack_from("<Iff5I", buf, epos)
        ename = _read_cstr(buf, ename_off)
        # Timeline entries start at epos + 32 (12 bytes each: tl_hdr_ptr, n_comp, first_comp_off)
        next_epos = 0
        for ti in range(max(n_tl, 1)):
            t_entry = epos + 32 + ti * 12
            if t_entry + 12 > len(buf):
                break
            _tl_ptr, n_comp, cpos = struct.unpack_from("<3I", buf, t_entry)
            for _ci in range(n_comp):
                if cpos <= 0 or cpos + 40 > len(buf) or cpos in seen_comp_offsets:
                    break
                seen_comp_offsets.add(cpos)
                s_ptr, cst, cdur, _cfl, n_ov, ov_off, _u6c, nxt, _u8, _u9 = struct.unpack_from("<Iff7I", buf, cpos)
                sname = schema_name_by_off.get(s_ptr) or _read_cstr(buf, struct.unpack_from("<I", buf, s_ptr)[0])
                overrides: dict[str, Any] = {}
                cname = ""
                if ov_off > 0 and ov_off + n_ov * 8 <= len(buf):
                    for oi in range(n_ov):
                        po, vo = struct.unpack_from("<2I", buf, ov_off + oi * 8)
                        pdef = prop_by_off.get(po)
                        if pdef is None:
                            continue
                        val = _decode_value(buf, pdef.prop_type, vo)
                        overrides[pdef.name] = val
                        if pdef.name == "Name" and isinstance(val, str):
                            cname = val
                if not cname:
                    cname = ename or sname
                components.append(
                    FxbComponent(
                        schema=sname,
                        name=cname,
                        start=float(cst),
                        duration=float(cdur),
                        overrides=overrides,
                    )
                )
                next_epos = max(next_epos, nxt)
                cpos = nxt
        if next_epos <= epos:
            break
        epos = next_epos

    return FxbBank(
        root_name=root_name,
        version=version,
        platform=plat,
        file_size=file_size,
        schemas=schemas,
        components=components,
        source_path=source_path,
    )


def parse_fxb_file(path: Path) -> FxbBank:
    return parse_fxb_bytes(path.read_bytes(), source_path=str(path))


def build_synthetic_fxb(
    root_name: str,
    float_params: dict[str, list[tuple[float, float]]],
    *,
    color_params: dict[str, list[tuple[float, float, float, float, float]]] | None = None,
    presets: dict[str, dict[str, list[tuple[float, float]]]] | None = None,
) -> bytes:
    """Build a valid minimal `FxBk` (`ver=0x5208`, `plat='XOne'`) binary for unit tests."""
    color_params = color_params or {}
    presets = presets or {}
    buf = bytearray(0x60)

    # 1. String pool
    str_offs: dict[str, int] = {}
    buf.append(0)  # offset 0x60 = empty string

    def add_str(s: str) -> int:
        if s not in str_offs:
            str_offs[s] = len(buf)
            buf.extend(s.encode("ascii") + b"\x00")
        return str_offs[s]

    root_off = add_str(root_name)
    add_str("Name")
    add_str("WeatherOverride")
    for k in float_params:
        add_str(k)
    for k in color_params:
        add_str(k)
    for pname in presets:
        add_str(pname)
    while len(buf) % 4 != 0:
        buf.append(0)

    # 2. Color curves
    ccurve_base = len(buf)
    default_cc = len(buf)
    buf.extend(struct.pack("<IfIfI", 2, 0.0, 0xFFFFFFFF, 1.0, 0xFFFFFFFF))
    color_offs: dict[str, int] = {}
    for k, keys in color_params.items():
        color_offs[k] = len(buf)
        buf.extend(struct.pack("<I", len(keys)))
        for tk, r, g, b, a in keys:
            buf.extend(struct.pack("<fI", tk, _pack_argb_u32(r, g, b, a)))

    # 3. Float curves
    fcurve_base = len(buf)
    default_fc = len(buf)
    buf.extend(struct.pack("<2I4f", 0, 2, 0.0, 0.0, 1.0, 0.0))
    float_offs: dict[str, int] = {}
    for k, keys in float_params.items():
        float_offs[k] = len(buf)
        buf.extend(struct.pack("<2I", 0, len(keys)))
        for tk, val in keys:
            buf.extend(struct.pack("<2f", tk, val))

    preset_curve_offs: dict[tuple[str, str], int] = {}
    for pname, overrides in presets.items():
        for k, keys in overrides.items():
            preset_curve_offs[(pname, k)] = len(buf)
            buf.extend(struct.pack("<2I", 0, len(keys)))
            for tk, val in keys:
                buf.extend(struct.pack("<2f", tk, val))

    # 4. Schema blocks
    schema_base = len(buf)
    base_schema_off = len(buf)
    base_props = [("Name", PROP_TYPE_STRING, 0x60)]
    for k in float_params:
        base_props.append((k, PROP_TYPE_FLOAT_CURVE, default_fc))
    for k in color_params:
        base_props.append((k, PROP_TYPE_COLOR_CURVE, default_cc))
    buf.extend(struct.pack("<2I", root_off, len(base_props)))
    base_prop_offs: dict[str, int] = {}
    for pname, ptype, voff in base_props:
        base_prop_offs[pname] = len(buf)
        buf.extend(struct.pack("<4I", add_str(pname), ptype, 0, voff))

    ov_schema_off = len(buf)
    ov_props = [("Name", PROP_TYPE_STRING, 0x60)] + [(k, PROP_TYPE_FLOAT_CURVE, default_fc) for k in float_params]
    buf.extend(struct.pack("<2I", add_str("WeatherOverride"), len(ov_props)))
    ov_prop_offs: dict[str, int] = {}
    for pname, ptype, voff in ov_props:
        ov_prop_offs[pname] = len(buf)
        buf.extend(struct.pack("<4I", add_str(pname), ptype, 0, voff))

    # 5. Effect + timeline + components
    eff_off = len(buf)
    n_comp = 1 + len(presets)
    tl_hdr_off = eff_off + 44
    first_comp_off = tl_hdr_off + 12
    buf.extend(struct.pack("<Iff5I", root_off, 0.0, 1440.0, 0xFFFFFFFF, 0, tl_hdr_off, 0, 1))
    buf.extend(struct.pack("<3I", tl_hdr_off, n_comp, first_comp_off))
    buf.extend(struct.pack("<IfI", root_off, 1440.0, 0xFFFFFFFF))

    def append_component(schema_ptr: int, ov_pairs: list[tuple[int, int]]) -> None:
        comp_start = len(buf)
        ov_off = comp_start + 40
        nxt = ov_off + len(ov_pairs) * 8
        buf.extend(struct.pack("<Iff7I", schema_ptr, 0.0, 1440.0, 0, len(ov_pairs), ov_off, 0, nxt, 0, 0))
        for po, vo in ov_pairs:
            buf.extend(struct.pack("<2I", po, vo))

    base_ov = [(base_prop_offs["Name"], root_off)]
    for k in float_params:
        base_ov.append((base_prop_offs[k], float_offs[k]))
    for k in color_params:
        base_ov.append((base_prop_offs[k], color_offs[k]))
    append_component(base_schema_off, base_ov)

    for pname, overrides in presets.items():
        pov = [(ov_prop_offs["Name"], add_str(pname))]
        for k in overrides:
            pov.append((ov_prop_offs[k], preset_curve_offs[(pname, k)]))
        append_component(ov_schema_off, pov)

    # 6. Patch 0x60 header
    total_size = len(buf)
    struct.pack_into(
        "<4sI4s21I",
        buf,
        0,
        FXBK_MAGIC,
        FXBK_VERSION_XB1,
        FXBK_PLAT_XONE,
        total_size,
        root_off,
        0x60,
        ccurve_base,
        ccurve_base,
        ccurve_base,
        ccurve_base,
        ccurve_base,
        ccurve_base,
        fcurve_base,
        schema_base,
        schema_base,
        2,
        schema_base,
        0,
        eff_off,
        eff_off,
        eff_off,
        eff_off,
        1,
        eff_off,
    )
    return bytes(buf)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--xb1-mount", type=Path, default=None, help="Root of extracted Spire 1.0.0.6 Mount directory")
    ap.add_argument("--file", type=Path, default=None, help="Single .fxb file to inspect")
    ap.add_argument("--tod", type=float, default=12.0, help="Time of day in hours [0..24] for sample evaluation")
    ap.add_argument("--preset", type=str, default="Clear", help="Weather preset name (e.g. Clear, Storm1, Threatening, Storm3)")
    ap.add_argument("--out-dir", type=Path, default=None, help="Scratch directory for clean-room JSON summary")
    args = ap.parse_args(argv)

    if args.file:
        bank = parse_fxb_file(args.file)
        rep = {
            "summary": bank.summary(),
            "sample_eval": {"tod_hours": args.tod, "preset": args.preset, "param_count": len(bank.evaluate(args.tod, args.preset))},
        }
        print(json.dumps(rep, indent=2))
        return 0

    if args.xb1_mount is None:
        ap.print_help()
        return 1

    weather_p = args.xb1_mount / "media" / "weather" / "xboxone" / "WeatherManager.fxb"
    tod_p = args.xb1_mount / "media" / "timeofday" / "xboxone" / "TimeOfDay.fxb"

    out: dict[str, Any] = {"schema_version": 1, "banks": {}}
    for key, p in (("weather_manager", weather_p), ("time_of_day", tod_p)):
        if p.is_file():
            bank = parse_fxb_file(p)
            out["banks"][key] = bank.summary()
        else:
            out["banks"][key] = {"missing": True, "expected_path": str(p)}

    if args.out_dir:
        args.out_dir.mkdir(parents=True, exist_ok=True)
        (args.out_dir / "fxb_banks_manifest.json").write_text(json.dumps(out, indent=2), encoding="utf-8")

    print(json.dumps(out, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
