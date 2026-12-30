#!/usr/bin/env python3
"""Clean-room pure-Python SM5.0 DXBC container inspector for FH2 Xbox One.

Parses Direct3D 11 SM4/SM5.0 DXBC containers directly from raw bytes,
`Shaders.zip` (`*.pc.pso`, `*.pc.vso`, `*.pc.gso`, `*.pc.cso`), or embedded
DXBC blobs inside `forza_durango_release_final.exe` (`--scan-exe`).

Extracts strictly clean-room structural metadata (constant buffer layouts and
member byte offsets/types from `RDEF`, SRVs/UAVs/samplers, `ISGN`/`OSGN`,
`STAT` counters, and `SHEX`/`SHDR` SHA-256 digests). Never emits retail
bytecode or disassembly into tracked repository files.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import zipfile
from collections import Counter
from pathlib import Path
from typing import Any

DXBC_MAGIC = b"DXBC"
SHADER_EXTS = (".pc.pso", ".pc.vso", ".pc.gso", ".pc.cso", ".pc.hso", ".pc.dso")

RDEF_PROGRAM_TYPES: dict[int, str] = {
    0xFFFF: "ps",
    0xFFFE: "vs",
    0x4753: "gs",
    0x4853: "hs",
    0x4453: "ds",
    0x4353: "cs",
}

SHEX_PROGRAM_TYPES: dict[int, str] = {
    0: "ps",
    1: "vs",
    2: "gs",
    3: "hs",
    4: "ds",
    5: "cs",
}

CB_TYPES: dict[int, str] = {
    0: "cbuffer",
    1: "tbuffer",
    2: "interface_pointers",
    3: "resource_bind_info",
}

VAR_CLASSES: dict[int, str] = {
    0: "scalar",
    1: "vector",
    2: "matrix_rows",
    3: "matrix_columns",
    4: "object",
    5: "struct",
    6: "interface_class",
    7: "interface_pointer",
}

VAR_TYPES: dict[int, str] = {
    0: "void",
    1: "bool",
    2: "int",
    3: "float",
    4: "string",
    5: "texture",
    6: "texture1d",
    7: "texture2d",
    8: "texture3d",
    9: "texturecube",
    10: "sampler",
    11: "sampler1d",
    12: "sampler2d",
    13: "sampler3d",
    14: "samplercube",
    15: "pixelshader",
    16: "vertexshader",
    17: "pixelfragment",
    18: "vertexfragment",
    19: "uint",
    20: "uint8",
    21: "geometryshader",
    22: "rasterizer",
    23: "depthstencil",
    24: "blend",
    25: "buffer",
    26: "cbuffer",
    27: "tbuffer",
    28: "texture1darray",
    29: "texture2darray",
    30: "rendertargetview",
    31: "depthstencilview",
    32: "texture2dms",
    33: "texture2dmsarray",
    34: "texturecubearray",
    35: "hullshader",
    36: "domainshader",
    37: "interface_pointer",
    38: "computeshader",
    39: "double",
    40: "rwtexture1d",
    41: "rwtexture1darray",
    42: "rwtexture2d",
    43: "rwtexture2darray",
    44: "rwtexture3d",
    45: "rwbuffer",
    46: "byteaddress_buffer",
    47: "rwbyteaddress_buffer",
    48: "structured_buffer",
    49: "rwstructured_buffer",
    50: "append_structured_buffer",
    51: "consume_structured_buffer",
    52: "min8float",
    53: "min10float",
    54: "min16float",
    55: "min12int",
    56: "min16int",
    57: "min16uint",
}

RESOURCE_INPUT_TYPES: dict[int, str] = {
    0: "cbuffer",
    1: "tbuffer",
    2: "texture",
    3: "sampler",
    4: "uav_rwtyped",
    5: "structured",
    6: "uav_rwstructured",
    7: "byteaddress",
    8: "uav_rwbyteaddress",
    9: "uav_append_structured",
    10: "uav_consume_structured",
    11: "uav_rwstructured_with_counter",
}

RESOURCE_RETURN_TYPES: dict[int, str] = {
    0: "none",
    1: "unorm",
    2: "snorm",
    3: "sint",
    4: "uint",
    5: "float",
    6: "mixed",
    7: "double",
    8: "continued",
}

RESOURCE_DIMENSIONS: dict[int, str] = {
    0: "unknown",
    1: "buffer",
    2: "texture1d",
    3: "texture1darray",
    4: "texture2d",
    5: "texture2darray",
    6: "texture2dms",
    7: "texture2dmsarray",
    8: "texture3d",
    9: "texturecube",
    10: "texturecubearray",
    11: "bufferex",
}

SIGNATURE_COMPONENT_TYPES: dict[int, str] = {
    0: "unknown",
    1: "uint32",
    2: "sint32",
    3: "float32",
}

SIGNATURE_SYS_VALUES: dict[int, str] = {
    0: "UNDEFINED",
    1: "POSITION",
    2: "CLIP_DISTANCE",
    3: "CULL_DISTANCE",
    4: "RENDER_TARGET_ARRAY_INDEX",
    5: "VIEWPORT_ARRAY_INDEX",
    6: "VERTEX_ID",
    7: "PRIMITIVE_ID",
    8: "INSTANCE_ID",
    9: "IS_FRONT_FACE",
    10: "SAMPLE_INDEX",
    64: "TARGET",
    65: "DEPTH",
    66: "COVERAGE",
    67: "DEPTH_GREATER_EQUAL",
    68: "DEPTH_LESS_EQUAL",
    69: "STENCIL_REF",
}


def _read_cstr(buf: bytes, offset: int) -> str:
    if offset <= 0 or offset >= len(buf):
        return ""
    end = buf.find(b"\x00", offset)
    if end < 0:
        end = len(buf)
    return buf[offset:end].decode("ascii", errors="replace")


def _format_type_name(var_class: str, var_type: str, rows: int, cols: int, elements: int) -> str:
    if var_class == "struct":
        base = "struct"
    elif var_class == "scalar":
        base = var_type
    elif var_class == "vector":
        dim = cols if cols > 1 else rows
        base = f"{var_type}{dim}"
    elif var_class in ("matrix_rows", "matrix_columns"):
        base = f"{var_type}{rows}x{cols}"
    else:
        base = var_type
    return f"{base}[{elements}]" if elements > 0 else base


def _parse_rdef_type(data: bytes, offset: int, depth: int = 0) -> dict[str, Any]:
    if offset <= 0 or offset + 16 > len(data) or depth > 8:
        return {
            "class": "unknown",
            "type": "unknown",
            "rows": 0,
            "cols": 0,
            "elements": 0,
            "hlsl_type": "unknown",
        }
    vc_id, vt_id, rows, cols, elements, member_count, member_off = struct.unpack_from("<HHHHHHI", data, offset)
    var_class = VAR_CLASSES.get(vc_id, f"class_{vc_id}")
    var_type = VAR_TYPES.get(vt_id, f"type_{vt_id}")
    out: dict[str, Any] = {
        "class": var_class,
        "type": var_type,
        "rows": rows,
        "cols": cols,
        "elements": elements,
        "hlsl_type": _format_type_name(var_class, var_type, rows, cols, elements),
    }
    if member_count > 0 and 0 < member_off and member_off + member_count * 12 <= len(data):
        members: list[dict[str, Any]] = []
        for mi in range(member_count):
            m_name_off, m_type_off, m_off = struct.unpack_from("<III", data, member_off + mi * 12)
            m_type = _parse_rdef_type(data, m_type_off, depth + 1)
            members.append({
                "name": _read_cstr(data, m_name_off),
                "offset": m_off,
                "type": m_type,
            })
        out["members"] = members
    return out


def parse_rdef_chunk(data: bytes) -> dict[str, Any]:
    """Parse an RDEF chunk into constant buffers, variables, and resource bindings."""
    if len(data) < 28:
        raise ValueError(f"RDEF chunk too small ({len(data)} bytes)")
    cb_count, cb_off, rb_count, rb_off = struct.unpack_from("<4I", data, 0)
    minor, major, prog_type = struct.unpack_from("<BBH", data, 16)
    flags, creator_off = struct.unpack_from("<II", data, 20)
    creator = _read_cstr(data, creator_off)

    is_rd11 = len(data) >= 60 and data[28:32] == b"RD11"
    if is_rd11:
        _hdr_sz, cb_stride, rb_stride, var_stride, _type_stride, _member_stride = struct.unpack_from("<6I", data, 32)
        cb_stride = cb_stride if 24 <= cb_stride <= 64 else 24
        rb_stride = rb_stride if 32 <= rb_stride <= 64 else 32
        var_stride = var_stride if 24 <= var_stride <= 64 else 40
    else:
        cb_stride = 24
        var_stride = 24
        rb_stride = 40 if (major > 5 or (major == 5 and minor >= 1)) else 32

    cbuffers: list[dict[str, Any]] = []
    if cb_count > 0 and cb_off + cb_count * cb_stride <= len(data):
        for i in range(cb_count):
            pos = cb_off + i * cb_stride
            name_off, var_count, var_off, size_bytes, cb_flags, cb_type_id = struct.unpack_from("<6I", data, pos)
            variables: list[dict[str, Any]] = []
            if var_count > 0 and var_off + var_count * var_stride <= len(data):
                for vi in range(var_count):
                    vpos = var_off + vi * var_stride
                    v_name_off, v_start, v_size, v_flags, v_type_off, _v_def = struct.unpack_from("<6I", data, vpos)
                    v_type = _parse_rdef_type(data, v_type_off)
                    variables.append({
                        "name": _read_cstr(data, v_name_off),
                        "offset": v_start,
                        "size": v_size,
                        "used": bool(v_flags & 0x2),
                        "flags": v_flags,
                        "hlsl_type": v_type["hlsl_type"],
                        "type": v_type,
                    })
            cbuffers.append({
                "name": _read_cstr(data, name_off),
                "size": size_bytes,
                "flags": cb_flags,
                "type": CB_TYPES.get(cb_type_id, f"cb_{cb_type_id}"),
                "variables": variables,
            })

    resources: list[dict[str, Any]] = []
    if rb_count > 0 and rb_off + rb_count * rb_stride <= len(data):
        for i in range(rb_count):
            pos = rb_off + i * rb_stride
            name_off, in_type, ret_type, dim, num_samples, bind_point, bind_count, uflags = struct.unpack_from(
                "<8I", data, pos
            )
            entry: dict[str, Any] = {
                "name": _read_cstr(data, name_off),
                "type": RESOURCE_INPUT_TYPES.get(in_type, f"type_{in_type}"),
                "return_type": RESOURCE_RETURN_TYPES.get(ret_type, f"ret_{ret_type}"),
                "dimension": RESOURCE_DIMENSIONS.get(dim, f"dim_{dim}"),
                "num_samples": num_samples,
                "bind_point": bind_point,
                "bind_count": bind_count,
                "flags": uflags,
            }
            if rb_stride >= 40 and pos + 40 <= len(data):
                space, range_id = struct.unpack_from("<2I", data, pos + 32)
                entry["space"] = space
                entry["range_id"] = range_id
            resources.append(entry)

    stage = RDEF_PROGRAM_TYPES.get(prog_type, f"unk_{prog_type:#x}")
    return {
        "stage": stage,
        "target": f"{stage}_{major}_{minor}",
        "major": major,
        "minor": minor,
        "flags": flags,
        "creator": creator,
        "is_rd11": is_rd11,
        "cbuffers": cbuffers,
        "resources": resources,
    }


def parse_signature_chunk(fourcc: str, data: bytes) -> list[dict[str, Any]]:
    """Parse ISGN/OSGN/PCSG/ISG1/OSG1/OSG5 signature chunks."""
    if len(data) < 8:
        return []
    count, _unk = struct.unpack_from("<2I", data, 0)
    if fourcc in ("ISG1", "OSG1"):
        stride = 32
    elif fourcc == "OSG5":
        stride = 28
    else:
        stride = 24
    if 8 + count * stride > len(data):
        return []
    elements: list[dict[str, Any]] = []
    for i in range(count):
        pos = 8 + i * stride
        if stride == 32:
            stream, name_off, sem_idx, sys_val, comp_type, reg, mask, rw_mask, _pad, min_prec = struct.unpack_from(
                "<6IBBHI", data, pos
            )
        elif stride == 28:
            stream, name_off, sem_idx, sys_val, comp_type, reg, mask, rw_mask, _pad = struct.unpack_from(
                "<6IBBH", data, pos
            )
            min_prec = 0
        else:
            stream = 0
            min_prec = 0
            name_off, sem_idx, sys_val, comp_type, reg, mask, rw_mask, _pad = struct.unpack_from("<5IBBH", data, pos)
        elements.append({
            "semantic": _read_cstr(data, name_off),
            "index": sem_idx,
            "system_value": SIGNATURE_SYS_VALUES.get(sys_val, f"SV_{sys_val}"),
            "component_type": SIGNATURE_COMPONENT_TYPES.get(comp_type, f"comp_{comp_type}"),
            "register": reg,
            "mask": mask,
            "rw_mask": rw_mask,
            "stream": stream,
            "min_precision": min_prec,
        })
    return elements


def parse_stat_chunk(data: bytes) -> dict[str, Any]:
    """Parse DXBC STAT chunk counters."""
    n_dwords = len(data) // 4
    vals = struct.unpack_from(f"<{n_dwords}I", data, 0) if n_dwords > 0 else ()

    def get(idx: int) -> int:
        return int(vals[idx]) if idx < len(vals) else 0

    return {
        "instruction_count": get(0),
        "temp_register_count": get(1),
        "def_count": get(2),
        "dcl_count": get(3),
        "float_instruction_count": get(4),
        "int_instruction_count": get(5),
        "uint_instruction_count": get(6),
        "static_flow_control_count": get(7),
        "dynamic_flow_control_count": get(8),
        "macro_instruction_count": get(9),
        "temp_array_count": get(10),
        "array_instruction_count": get(11),
        "cut_instruction_count": get(12),
        "emit_instruction_count": get(13),
        "texture_normal_instructions": get(14),
        "texture_load_instructions": get(15),
        "texture_comp_instructions": get(16),
        "texture_bias_instructions": get(17),
        "texture_gradient_instructions": get(18),
        "mov_instruction_count": get(19),
        "movc_instruction_count": get(20),
        "conversion_instruction_count": get(21),
        "barrier_instructions": get(34),
        "interlocked_instructions": get(35),
        "texture_store_instructions": get(36),
    }


def parse_shex_chunk(fourcc: str, data: bytes) -> dict[str, Any]:
    """Parse SHEX/SHDR header & cryptographic identity (no bytecode dumped)."""
    if len(data) < 8:
        raise ValueError(f"{fourcc} chunk too small ({len(data)} bytes)")
    ver_tok, dword_count = struct.unpack_from("<2I", data, 0)
    prog_id = (ver_tok >> 16) & 0xFFFF
    major = (ver_tok >> 4) & 0xF
    minor = ver_tok & 0xF
    stage = SHEX_PROGRAM_TYPES.get(prog_id, f"unk_{prog_id}")
    return {
        "chunk": fourcc,
        "stage": stage,
        "target": f"{stage}_{major}_{minor}",
        "major": major,
        "minor": minor,
        "dword_count": dword_count,
        "byte_size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def is_valid_dxbc_at(buf: bytes, offset: int) -> int | None:
    """Validate a DXBC container starting at `offset`; return total_size or None."""
    if offset < 0 or offset + 32 > len(buf):
        return None
    if buf[offset : offset + 4] != DXBC_MAGIC:
        return None
    version, total_size, chunk_count = struct.unpack_from("<3I", buf, offset + 20)
    if version != 1:
        return None
    if total_size < 32 or offset + total_size > len(buf):
        return None
    if chunk_count == 0 or chunk_count > 64:
        return None
    table_end = 32 + 4 * chunk_count
    if table_end > total_size:
        return None
    prev_off = table_end - 1
    for ci in range(chunk_count):
        coff = struct.unpack_from("<I", buf, offset + 32 + ci * 4)[0]
        if coff < table_end or coff + 8 > total_size or coff <= prev_off:
            return None
        tag = buf[offset + coff : offset + coff + 4]
        if not all(32 <= b <= 126 for b in tag):
            return None
        csize = struct.unpack_from("<I", buf, offset + coff + 4)[0]
        if coff + 8 + csize > total_size:
            return None
        prev_off = coff
    return int(total_size)


def parse_dxbc_bytes(raw: bytes, *, source_name: str = "") -> dict[str, Any]:
    """Parse a single DXBC container (or wrapper containing one DXBC container)."""
    start = raw.find(DXBC_MAGIC)
    while start != -1:
        total_size = is_valid_dxbc_at(raw, start)
        if total_size is not None:
            break
        start = raw.find(DXBC_MAGIC, start + 4)
    else:
        raise ValueError(f"No valid DXBC container found in {source_name or '<bytes>'}")

    blob = raw[start : start + total_size]
    digest_hex = blob[4:20].hex()
    version, _total_size, chunk_count = struct.unpack_from("<3I", blob, 20)
    chunk_offsets = struct.unpack_from(f"<{chunk_count}I", blob, 32)

    chunk_tags: list[str] = []
    rdef: dict[str, Any] | None = None
    isgn: list[dict[str, Any]] = []
    osgn: list[dict[str, Any]] = []
    pcsg: list[dict[str, Any]] = []
    stat: dict[str, Any] | None = None
    shex: dict[str, Any] | None = None

    for coff in chunk_offsets:
        fourcc = blob[coff : coff + 4].decode("ascii", errors="replace")
        csize = struct.unpack_from("<I", blob, coff + 4)[0]
        cdata = blob[coff + 8 : coff + 8 + csize]
        chunk_tags.append(fourcc)
        if fourcc == "RDEF":
            rdef = parse_rdef_chunk(cdata)
        elif fourcc in ("ISGN", "ISG1"):
            isgn = parse_signature_chunk(fourcc, cdata)
        elif fourcc in ("OSGN", "OSG1", "OSG5"):
            osgn = parse_signature_chunk(fourcc, cdata)
        elif fourcc == "PCSG":
            pcsg = parse_signature_chunk(fourcc, cdata)
        elif fourcc == "STAT":
            stat = parse_stat_chunk(cdata)
        elif fourcc in ("SHEX", "SHDR"):
            shex = parse_shex_chunk(fourcc, cdata)

    stage = (shex or {}).get("stage") or (rdef or {}).get("stage") or "unknown"
    target = (shex or {}).get("target") or (rdef or {}).get("target") or "unknown"

    cbuffers = (rdef or {}).get("cbuffers", [])
    resources = (rdef or {}).get("resources", [])
    srvs = [r for r in resources if r["type"] in ("texture", "tbuffer", "structured", "byteaddress")]
    uavs = [r for r in resources if r["type"].startswith("uav_")]
    samplers = [r for r in resources if r["type"] == "sampler"]
    cb_bindings = [r for r in resources if r["type"] == "cbuffer"]

    return {
        "source": source_name,
        "dxbc_offset": start,
        "size_bytes": total_size,
        "version": version,
        "dxbc_digest": digest_hex,
        "container_sha256": hashlib.sha256(blob).hexdigest(),
        "chunks": chunk_tags,
        "stage": stage,
        "target": target,
        "shex_sha256": (shex or {}).get("sha256", ""),
        "shex": shex,
        "stat": stat,
        "cbuffers": cbuffers,
        "cbuffer_bindings": cb_bindings,
        "srvs": srvs,
        "uavs": uavs,
        "samplers": samplers,
        "isgn": isgn,
        "osgn": osgn,
        "pcsg": pcsg,
        "creator": (rdef or {}).get("creator", ""),
    }


def scan_exe_dxbc_blobs(exe_path: Path) -> dict[str, Any]:
    """Scan a PE executable (e.g. `forza_durango_release_final.exe`) for embedded DXBC blobs."""
    data = exe_path.read_bytes()
    blobs: list[dict[str, Any]] = []
    stage_counts: Counter[str] = Counter()
    cb_names: set[str] = set()
    res_names: set[str] = set()

    pos = 0
    while True:
        idx = data.find(DXBC_MAGIC, pos)
        if idx == -1:
            break
        total_size = is_valid_dxbc_at(data, idx)
        if total_size is None:
            pos = idx + 4
            continue
        blob_id = f"blob_{len(blobs):03d}"
        parsed = parse_dxbc_bytes(data[idx : idx + total_size], source_name=blob_id)
        parsed["blob_id"] = blob_id
        parsed["file_offset"] = idx
        blobs.append(parsed)
        stage_counts[parsed["stage"]] += 1
        for cb in parsed["cbuffers"]:
            if cb["name"]:
                cb_names.add(cb["name"])
        for res in parsed["cbuffer_bindings"] + parsed["srvs"] + parsed["uavs"] + parsed["samplers"]:
            if res["name"]:
                res_names.add(res["name"])
        pos = idx + total_size

    return {
        "schema_version": 1,
        "source_type": "exe_embedded_dxbc",
        "source_path": str(exe_path),
        "blob_count": len(blobs),
        "stage_counts": dict(sorted(stage_counts.items())),
        "unique_cbuffer_count": len(cb_names),
        "unique_resource_binding_count": len(res_names),
        "blobs": blobs,
    }


def scan_shaders_zip(zip_path: Path, *, limit: int = 0) -> dict[str, Any]:
    """Scan `Shaders.zip` for all compiled `.pc.{pso,vso,gso,cso,hso,dso}` DXBC containers."""
    shaders: list[dict[str, Any]] = []
    ext_counts: Counter[str] = Counter()
    stage_counts: Counter[str] = Counter()
    errors: list[dict[str, str]] = []

    with zipfile.ZipFile(zip_path, "r") as zf:
        members = [m for m in zf.namelist() if m.lower().endswith(SHADER_EXTS)]
        members.sort()
        if limit > 0:
            members = members[:limit]
        for name in members:
            low = name.lower()
            for ext in SHADER_EXTS:
                if low.endswith(ext):
                    ext_counts[ext] += 1
                    break
            raw = zf.read(name)
            try:
                parsed = parse_dxbc_bytes(raw, source_name=name)
                stage_counts[parsed["stage"]] += 1
                shaders.append(parsed)
            except Exception as exc:
                errors.append({"member": name, "error": str(exc)})

    return {
        "schema_version": 1,
        "source_type": "shaders_zip",
        "source_path": str(zip_path),
        "shader_count": len(shaders),
        "error_count": len(errors),
        "ext_counts": dict(sorted(ext_counts.items())),
        "stage_counts": dict(sorted(stage_counts.items())),
        "errors": errors[:50],
        "shaders": shaders,
    }


def decode_cbuffer_bin(raw_bytes: bytes, rdef_cbuffer: dict[str, Any]) -> dict[str, Any]:
    """Decode raw D3D12 constant-buffer bytes using an RDEF `cbuffer` variable table."""
    out: dict[str, Any] = {}
    for var in rdef_cbuffer.get("variables") or []:
        name = str(var.get("name") or "")
        off = int(var.get("offset", 0))
        sz = int(var.get("size", 0))
        vtype = var.get("type") or {}
        base_t = str(vtype.get("type", "float"))
        rows = max(1, int(vtype.get("rows", 1)))
        cols = max(1, int(vtype.get("cols", 1)))
        elems = int(vtype.get("elements", 0))
        if not name or off < 0 or off + 4 > len(raw_bytes):
            continue
        fmt_ch = "f" if base_t == "float" else ("I" if base_t in ("uint", "bool") else ("i" if base_t == "int" else ""))
        if not fmt_ch:
            continue
        count = min(max(1, sz // 4), rows * cols * max(1, elems))
        if off + count * 4 > len(raw_bytes):
            count = (len(raw_bytes) - off) // 4
        if count <= 0:
            continue
        vals = list(struct.unpack_from(f"<{count}{fmt_ch}", raw_bytes, off))
        if base_t == "bool" and count == 1:
            out[name] = bool(vals[0] != 0)
        elif count == 1:
            out[name] = float(vals[0]) if fmt_ch == "f" else int(vals[0])
        else:
            out[name] = [round(float(v), 6) if fmt_ch == "f" else int(v) for v in vals]
    return out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--xb1-mount", type=Path, default=None, help="Root of extracted Spire 1.0.0.6 Mount directory")
    ap.add_argument("--exe", type=Path, default=None, help="Path to forza_durango_release_final.exe")
    ap.add_argument("--shaders-zip", type=Path, default=None, help="Path to media/_library/Shaders.zip")
    ap.add_argument("--file", type=Path, default=None, help="Single DXBC/.pc.pso/.pc.vso file to inspect")
    ap.add_argument("--scan-exe", action="store_true", help="Scan embedded DXBC blobs in the EXE")
    ap.add_argument("--scan-shaders-zip", action="store_true", help="Scan Shaders.zip material shaders")
    ap.add_argument("--zip-limit", type=int, default=0, help="Optional limit on Shaders.zip entries (0=all)")
    ap.add_argument("--out-dir", type=Path, default=None, help="Scratch directory for clean-room JSON manifests")
    args = ap.parse_args(argv)

    exe_path = args.exe or (args.xb1_mount / "forza_durango_release_final.exe" if args.xb1_mount else None)
    zip_path = args.shaders_zip or (
        args.xb1_mount / "media" / "_library" / "Shaders.zip" if args.xb1_mount else None
    )

    if args.file:
        parsed = parse_dxbc_bytes(args.file.read_bytes(), source_name=args.file.name)
        print(json.dumps(parsed, indent=2))
        return 0

    do_exe = args.scan_exe or (args.xb1_mount is not None and not args.scan_shaders_zip)
    do_zip = args.scan_shaders_zip or (args.xb1_mount is not None and not args.scan_exe)

    summary: dict[str, Any] = {}
    if args.out_dir:
        args.out_dir.mkdir(parents=True, exist_ok=True)

    if do_exe and exe_path is not None:
        if not exe_path.is_file():
            print(f"ERROR: EXE not found: {exe_path}", file=sys.stderr)
            return 1
        exe_rep = scan_exe_dxbc_blobs(exe_path)
        summary["exe"] = {
            "blob_count": exe_rep["blob_count"],
            "stage_counts": exe_rep["stage_counts"],
            "unique_cbuffer_count": exe_rep["unique_cbuffer_count"],
            "unique_resource_binding_count": exe_rep["unique_resource_binding_count"],
        }
        if args.out_dir:
            (args.out_dir / "dxbc_exe_manifest.json").write_text(json.dumps(exe_rep, indent=2), encoding="utf-8")

    if do_zip and zip_path is not None:
        if not zip_path.is_file():
            print(f"ERROR: Shaders.zip not found: {zip_path}", file=sys.stderr)
            return 1
        zip_rep = scan_shaders_zip(zip_path, limit=args.zip_limit)
        summary["shaders_zip"] = {
            "shader_count": zip_rep["shader_count"],
            "error_count": zip_rep["error_count"],
            "ext_counts": zip_rep["ext_counts"],
            "stage_counts": zip_rep["stage_counts"],
        }
        if args.out_dir:
            (args.out_dir / "dxbc_shaders_zip_manifest.json").write_text(
                json.dumps(zip_rep, separators=(",", ":")), encoding="utf-8"
            )

    if not summary:
        ap.print_help()
        return 1

    print(json.dumps(summary, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
