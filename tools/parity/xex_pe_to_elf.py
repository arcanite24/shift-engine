#!/usr/bin/env python3
"""Convert an unpacked Xbox 360 PowerPC PE image (machine 0x01F2) into a
64-bit big-endian PowerPC ELF (EM_PPC64, ELFv2 e_flags=2) for Zword.

Zword natively disassembles, lifts, and decompiles PowerPC64 big-endian ELF
images (`ppc64`) with full `.symtab` symbol discovery, cross-references, and
strings. Xbox 360 retail executables (`default.bin`, `default_tu2_ghidra.pe`,
`base.bin`) are unpacked PE32 images with `IMAGE_FILE_MACHINE_POWERPCBE`
(`0x01F2`), which Zword's PE loader does not recognize directly. This module
wraps the PE's sections losslessly as ELF64 `PT_LOAD` segments + matching
`SHT_PROGBITS` sections at their exact virtual addresses (`0x82000000+`), and
populates `.symtab`/`.strtab` with function starts, knowledge-base symbol
names, and RTTI vtable labels.

Usage:
  python tools/parity/xex_pe_to_elf.py --input default.bin --output tu4.elf
"""
from __future__ import annotations

import argparse
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

# ELF64 constants (big-endian EM_PPC64, ELFv2 direct code addresses)
EI_CLASS_64 = 2
EI_DATA_BE = 2
EV_CURRENT = 1
ET_EXEC = 2
EM_PPC64 = 21
EF_PPC64_ABI_V2 = 2

PT_LOAD = 1
PF_X = 1
PF_W = 2
PF_R = 4

SHT_NULL = 0
SHT_PROGBITS = 1
SHT_SYMTAB = 2
SHT_STRTAB = 3

SHF_WRITE = 1
SHF_ALLOC = 2
SHF_EXECINSTR = 4

STB_LOCAL = 0
STB_GLOBAL = 1
STT_NOTYPE = 0
STT_OBJECT = 1
STT_FUNC = 2

# Zword ELF reader caps (src/image.rs): 250k symbols, 8 MiB per table, 256 B name.
ZWORD_MAX_SYMBOLS = 240_000
ZWORD_MAX_TABLE_BYTES = 7 * 1024 * 1024
ZWORD_MAX_NAME_BYTES = 240


@dataclass(frozen=True)
class PeSection:
    name: str
    vaddr: int
    vsize: int
    raw_offset: int
    raw_size: int
    readable: bool
    writable: bool
    executable: bool
    data: bytes


@dataclass(frozen=True)
class PeImage:
    machine: int
    image_base: int
    entry_va: int
    sections: list[PeSection]


def parse_pe(pe_path: Path) -> PeImage:
    raw = pe_path.read_bytes()
    if len(raw) < 0x40 or raw[:2] != b"MZ":
        raise ValueError(f"{pe_path}: not a PE image (missing MZ header)")
    e_lfanew = struct.unpack_from("<I", raw, 0x3C)[0]
    if e_lfanew + 24 > len(raw):
        raise ValueError(f"{pe_path}: invalid e_lfanew 0x{e_lfanew:x}")
    sig, machine, num_sections = struct.unpack_from("<4sHH", raw, e_lfanew)
    if sig != b"PE\x00\x00":
        raise ValueError(f"{pe_path}: missing PE signature at 0x{e_lfanew:x}")
    opt_size, _chars = struct.unpack_from("<HH", raw, e_lfanew + 20)
    opt_off = e_lfanew + 24
    opt_magic = struct.unpack_from("<H", raw, opt_off)[0]
    if opt_magic != 0x010B:
        raise ValueError(f"{pe_path}: expected PE32 optional header (0x10b), got 0x{opt_magic:x}")
    ep_rva = struct.unpack_from("<I", raw, opt_off + 16)[0]
    image_base = struct.unpack_from("<I", raw, opt_off + 28)[0]

    sec_off = opt_off + opt_size
    sections: list[PeSection] = []
    for idx in range(num_sections):
        off = sec_off + idx * 40
        if off + 40 > len(raw):
            raise ValueError(f"{pe_path}: truncated section table at index {idx}")
        name_b, vsz, va, rsz, rptr, _, _, _, _, schars = struct.unpack_from("<8sIIIIIIHHI", raw, off)
        name = name_b.rstrip(b"\x00").decode("ascii", errors="replace") or f".sec{idx}"
        end_raw = min(len(raw), rptr + rsz)
        payload = raw[rptr:end_raw] if rptr < len(raw) and rsz > 0 else b""
        sections.append(
            PeSection(
                name=name,
                vaddr=image_base + va,
                vsize=max(vsz, len(payload)),
                raw_offset=rptr,
                raw_size=len(payload),
                readable=bool(schars & 0x40000000),
                writable=bool(schars & 0x80000000),
                executable=bool(schars & 0x20000000),
                data=payload,
            )
        )
    sections.sort(key=lambda s: s.vaddr)
    return PeImage(
        machine=machine,
        image_base=image_base,
        entry_va=image_base + ep_rva,
        sections=sections,
    )


def _align_up(val: int, align: int) -> int:
    return (val + align - 1) & ~(align - 1)


def _sanitize_symbol_name(name: str) -> str:
    clean = " ".join(name.split()).strip()
    if len(clean.encode("utf-8", errors="ignore")) > ZWORD_MAX_NAME_BYTES:
        clean = clean[:ZWORD_MAX_NAME_BYTES]
    return clean


def convert_pe_to_ppc64_elf(
    pe_path: Path,
    elf_path: Path,
    *,
    func_symbols: dict[int, str] | None = None,
    data_symbols: dict[int, str] | None = None,
) -> dict[str, int]:
    """Write an ELF64 big-endian EM_PPC64 image wrapping `pe_path`."""
    pe = parse_pe(pe_path)
    if pe.machine != 0x01F2:
        print(
            f"[xex_pe_to_elf] warning: PE machine is 0x{pe.machine:04x} (expected 0x01f2 PPCBE)",
            file=sys.stderr,
        )

    # Filter out zero-size sections and prevent overlapping virtual ranges.
    load_secs: list[PeSection] = []
    for sec in pe.sections:
        if sec.vsize == 0 and sec.raw_size == 0:
            continue
        if load_secs and sec.vaddr < load_secs[-1].vaddr + load_secs[-1].vsize:
            prev = load_secs[-1]
            clipped_vsize = max(prev.raw_size, sec.vaddr - prev.vaddr)
            load_secs[-1] = PeSection(
                name=prev.name,
                vaddr=prev.vaddr,
                vsize=clipped_vsize,
                raw_offset=prev.raw_offset,
                raw_size=min(prev.raw_size, clipped_vsize),
                readable=prev.readable,
                writable=prev.writable,
                executable=prev.executable,
                data=prev.data[: min(prev.raw_size, clipped_vsize)],
            )
        load_secs.append(sec)

    # Layout:
    #   [0x0000] ELF64 header (64 bytes)
    #   [0x0040] Program headers (56 * len(load_secs))
    #   [aligned 0x1000] Section payloads (each aligned to 0x100)
    #   [.shstrtab]
    #   [.strtab]
    #   [.symtab]
    #   [Section headers (64 * (1 + len(load_secs) + 3))]
    ehdr_size = 64
    phdr_size = 56
    shdr_size = 64
    num_phdrs = len(load_secs)
    phoff = ehdr_size
    cursor = _align_up(phoff + num_phdrs * phdr_size, 0x1000)

    sec_file_offsets: list[int] = []
    out_chunks: list[tuple[int, bytes]] = []
    for sec in load_secs:
        # Preserve low alignment bits relative to page/section alignment where convenient.
        sec_off = _align_up(cursor, 0x100)
        sec_file_offsets.append(sec_off)
        out_chunks.append((sec_off, sec.data))
        cursor = sec_off + len(sec.data)

    # Map virtual address -> ELF section index (1-based; 0 is SHT_NULL).
    # Build sorted ranges for quick lookup.
    exec_ranges: list[tuple[int, int, int]] = []
    data_ranges: list[tuple[int, int, int]] = []
    for idx, sec in enumerate(load_secs, start=1):
        end = sec.vaddr + sec.vsize
        if sec.executable:
            exec_ranges.append((sec.vaddr, end, idx))
        else:
            data_ranges.append((sec.vaddr, end, idx))

    def find_shndx(addr: int, ranges: list[tuple[int, int, int]]) -> int | None:
        for lo, hi, idx in ranges:
            if lo <= addr < hi:
                return idx
        return None

    # Build .strtab and .symtab (index 0 is mandatory NULL symbol).
    strtab = bytearray(b"\x00")
    str_offsets: dict[str, int] = {}

    def intern_str(s: str) -> int | None:
        off = str_offsets.get(s)
        if off is not None:
            return off
        encoded = s.encode("utf-8", errors="replace") + b"\x00"
        if len(strtab) + len(encoded) > ZWORD_MAX_TABLE_BYTES:
            return None
        off = len(strtab)
        strtab.extend(encoded)
        str_offsets[s] = off
        return off

    # ELF64_Sym: st_name(I), st_info(B), st_other(B), st_shndx(H), st_value(Q), st_size(Q) = 24 bytes
    sym_rows: list[bytes] = [struct.pack(">IBBHQQ", 0, 0, 0, 0, 0, 0)]
    func_written = 0
    data_written = 0
    seen_addrs: set[int] = set()

    # Sort function symbols by address so sizes can be bounded cleanly by next start (if desired).
    func_items = sorted((func_symbols or {}).items())
    for addr, raw_name in func_items:
        if len(sym_rows) >= ZWORD_MAX_SYMBOLS or len(sym_rows) * 24 >= ZWORD_MAX_TABLE_BYTES:
            break
        if addr in seen_addrs:
            continue
        shndx = find_shndx(addr, exec_ranges)
        if shndx is None:
            continue
        name = _sanitize_symbol_name(raw_name)
        if not name:
            continue
        name_off = intern_str(name)
        if name_off is None:
            break
        st_info = (STB_GLOBAL << 4) | STT_FUNC
        sym_rows.append(struct.pack(">IBBHQQ", name_off, st_info, 0, shndx, addr, 0))
        seen_addrs.add(addr)
        func_written += 1

    data_items = sorted((data_symbols or {}).items())
    for addr, raw_name in data_items:
        if len(sym_rows) >= ZWORD_MAX_SYMBOLS or len(sym_rows) * 24 >= ZWORD_MAX_TABLE_BYTES:
            break
        if addr in seen_addrs:
            continue
        shndx = find_shndx(addr, data_ranges) or find_shndx(addr, exec_ranges)
        if shndx is None:
            continue
        name = _sanitize_symbol_name(raw_name)
        if not name:
            continue
        name_off = intern_str(name)
        if name_off is None:
            break
        st_info = (STB_GLOBAL << 4) | STT_OBJECT
        sym_rows.append(struct.pack(">IBBHQQ", name_off, st_info, 0, shndx, addr, 0))
        seen_addrs.add(addr)
        data_written += 1

    symtab_bytes = b"".join(sym_rows)
    strtab_bytes = bytes(strtab)

    # Build .shstrtab
    shstrtab = bytearray(b"\x00")

    def add_shstr(name: str) -> int:
        off = len(shstrtab)
        shstrtab.extend(name.encode("ascii", errors="replace") + b"\x00")
        return off

    sec_name_offs = [add_shstr(sec.name) for sec in load_secs]
    shstrtab_name_off = add_shstr(".shstrtab")
    strtab_name_off = add_shstr(".strtab")
    symtab_name_off = add_shstr(".symtab")
    shstrtab_bytes = bytes(shstrtab)

    shstrtab_off = _align_up(cursor, 8)
    out_chunks.append((shstrtab_off, shstrtab_bytes))
    cursor = shstrtab_off + len(shstrtab_bytes)

    strtab_off = _align_up(cursor, 8)
    out_chunks.append((strtab_off, strtab_bytes))
    cursor = strtab_off + len(strtab_bytes)

    symtab_off = _align_up(cursor, 8)
    out_chunks.append((symtab_off, symtab_bytes))
    cursor = symtab_off + len(symtab_bytes)

    shoff = _align_up(cursor, 8)
    shstrtab_idx = 1 + len(load_secs)
    strtab_idx = shstrtab_idx + 1
    symtab_idx = strtab_idx + 1
    num_shdrs = symtab_idx + 1

    # Assemble ELF64 header
    e_ident = struct.pack(
        ">4sBBBBB7x",
        b"\x7fELF",
        EI_CLASS_64,
        EI_DATA_BE,
        EV_CURRENT,
        0,  # ELFOSABI_NONE (not Cell OS 0x66)
        0,
    )
    ehdr = e_ident + struct.pack(
        ">HHIQQQIHHHHHH",
        ET_EXEC,
        EM_PPC64,
        EV_CURRENT,
        pe.entry_va,
        phoff,
        shoff,
        EF_PPC64_ABI_V2,
        ehdr_size,
        phdr_size,
        num_phdrs,
        shdr_size,
        num_shdrs,
        shstrtab_idx,
    )

    # Assemble program headers (PT_LOAD per section)
    phdrs = bytearray()
    for sec, file_off in zip(load_secs, sec_file_offsets):
        p_flags = (
            (PF_R if sec.readable else 0)
            | (PF_W if sec.writable else 0)
            | (PF_X if sec.executable else 0)
        )
        if p_flags == 0:
            p_flags = PF_R
        phdrs.extend(
            struct.pack(
                ">IIQQQQQQ",
                PT_LOAD,
                p_flags,
                file_off,
                sec.vaddr,
                sec.vaddr,
                len(sec.data),
                sec.vsize,
                0x100,
            )
        )

    # Assemble section headers
    shdrs = bytearray()
    # [0] SHT_NULL
    shdrs.extend(struct.pack(">IIQQQQIIQQ", 0, SHT_NULL, 0, 0, 0, 0, 0, 0, 0, 0))
    # [1..N] PE sections
    for sec, name_off, file_off in zip(load_secs, sec_name_offs, sec_file_offsets):
        sh_flags = (
            SHF_ALLOC
            | (SHF_WRITE if sec.writable else 0)
            | (SHF_EXECINSTR if sec.executable else 0)
        )
        # Note: keep sh_size == len(sec.data) for SHT_PROGBITS so file-backed checks match PT_LOAD.
        sh_size = len(sec.data) if sec.data else sec.vsize
        shdrs.extend(
            struct.pack(
                ">IIQQQQIIQQ",
                name_off,
                SHT_PROGBITS,
                sh_flags,
                sec.vaddr,
                file_off,
                sh_size,
                0,
                0,
                0x100,
                0,
            )
        )
    # .shstrtab
    shdrs.extend(
        struct.pack(
            ">IIQQQQIIQQ",
            shstrtab_name_off,
            SHT_STRTAB,
            0,
            0,
            shstrtab_off,
            len(shstrtab_bytes),
            0,
            0,
            1,
            0,
        )
    )
    # .strtab
    shdrs.extend(
        struct.pack(
            ">IIQQQQIIQQ",
            strtab_name_off,
            SHT_STRTAB,
            0,
            0,
            strtab_off,
            len(strtab_bytes),
            0,
            0,
            1,
            0,
        )
    )
    # .symtab (sh_link = strtab_idx, sh_info = 1 [first non-local symbol], sh_entsize = 24)
    shdrs.extend(
        struct.pack(
            ">IIQQQQIIQQ",
            symtab_name_off,
            SHT_SYMTAB,
            0,
            0,
            symtab_off,
            len(symtab_bytes),
            strtab_idx,
            1,
            8,
            24,
        )
    )

    total_size = shoff + len(shdrs)
    elf_path.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = elf_path.with_suffix(elf_path.suffix + ".tmp")
    with tmp_path.open("wb") as f:
        f.truncate(total_size)
        f.seek(0)
        f.write(ehdr)
        f.seek(phoff)
        f.write(phdrs)
        for off, blob in out_chunks:
            if blob:
                f.seek(off)
                f.write(blob)
        f.seek(shoff)
        f.write(shdrs)
    tmp_path.replace(elf_path)

    return {
        "sections": len(load_secs),
        "func_symbols": func_written,
        "data_symbols": data_written,
        "elf_bytes": total_size,
        "entry_va": pe.entry_va,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--input", required=True, help="Unpacked Xbox 360 PE image (.bin/.pe)")
    parser.add_argument("--output", required=True, help="Output PPC64 BE ELF path (.elf)")
    args = parser.parse_args()
    stats = convert_pe_to_ppc64_elf(Path(args.input), Path(args.output))
    print(f"[xex_pe_to_elf] wrote {args.output}: {stats}")


if __name__ == "__main__":
    main()
