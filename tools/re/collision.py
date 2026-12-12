"""Inspect the mounted ForzaTech 360 collision lattice and supporting triangles.

Examples (SHIFT_RE_TOOL, SHIFT_FH2_ISO, SHIFT_FH2_TU can supply the inputs):
    python -B tools/re/collision.py index
    python -B tools/re/collision.py ground 9600 -6306 --route 243
    python -B tools/re/collision.py series .local/a1b/series

Adapted from the FH1 collision.py inspection workflow. The .col defines the
coordinate system. Points are in game metres, X and Z in the ground plane.
The inspector reports geometry at a point, never a live wheel or residency hit.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "build/apps/re-tool" / ("shift-re-tool.exe" if os.name == "nt" else "shift-re-tool")


class Mount:
    """Read each requested asset in isolation and verify identity before parsing."""

    def __init__(self, source, tu=None, tool=TOOL):
        self.source, self.tu, self.tool = source, tu, tool
        self.assets = {}

    def run(self, command, key, *args):
        options = ["--tu", self.tu] if self.tu else []
        result = subprocess.run([self.tool, command, self.source, key, *options, *args, "--json"],
                                text=True, capture_output=True, timeout=120)
        if result.returncode:
            raise ValueError(result.stderr.strip() or f"resolver exited with {result.returncode}")
        return json.loads(result.stdout)

    def read(self, key, member=None, *, inspect=True):
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp) / "asset"
            flags = ["--member", member] if member else []
            if inspect:
                flags.append("--inspect-collision")
            report = self.run("extract", key, *flags, "--out", out)
            data = out.read_bytes()
        if len(data) != report["size"] or hashlib.sha256(data).hexdigest() != report["sha256"]:
            raise ValueError(f"resolver digest mismatch for {key} {member}")
        self.assets[key + ("!" + member if member else "")] = report
        return data, report["collision"] if inspect else None

    def reset_threshold(self, profile):
        data, _ = self.read("media/gametunablesettings.zip", "airacing.xml", inspect=False)
        settings = [s for s in ET.fromstring(data).findall("./Settings") if s.get("name") == profile]
        if len(settings) != 1:
            raise ValueError(f"missing or ambiguous AI profile {profile!r}")
        reset = settings[0].findall("./Batch/MetaAIDriver/ResetParameters")
        if len(reset) != 1:
            raise ValueError("missing or ambiguous MetaAIDriver/ResetParameters")
        return finite(reset[0].attrib["ResetIfFellThisLow"])


def finite(value):
    number = float(value)
    if not math.isfinite(number):
        raise ValueError(f"non-finite value {value!r}")
    return number


@dataclass(frozen=True)
class Record:
    tile: int
    block: int


class Index:
    def __init__(self, data):
        self.width, self.height, self.x0, self.z0 = struct.unpack_from(">IIff", data)
        self.size, = struct.unpack_from(">f", data, 52)
        count, offset = struct.unpack_from(">II", data, 76)
        if (not self.width or not self.height or not count or self.size <= 0 or offset < 84
                or offset + count * 24 > len(data) or not all(map(math.isfinite, (self.size, self.x0, self.z0)))):
            raise ValueError("invalid collision lattice")
        self.records = {}
        numbers = set()
        for i in range(count):
            _, tile, cell, _, block, _ = struct.unpack_from(">6I", data, offset + i * 24)
            if cell >= self.width * self.height or cell in self.records or tile in numbers or not block:
                raise ValueError(f"invalid or duplicate collision record {i}")
            self.records[cell] = Record(tile, block)
            numbers.add(tile)

    def summary(self):
        return dict(width=self.width, height=self.height, records=len(self.records))

    def cell(self, x, z):
        i, j = math.floor((x - self.x0) / self.size), math.floor((z - self.z0) / self.size)
        if 0 <= i < self.width and 0 <= j < self.height:
            return j * self.width + i
        return None

    def center(self, cell):
        return (self.x0 + (cell % self.width + 0.5) * self.size, self.z0 + (cell // self.width + 0.5) * self.size)


def plane_height(x, z, a, b, c):
    """Barycentric projection, omitting vertical and XZ-degenerate faces."""
    ax, az = a[0] - c[0], a[2] - c[2]
    bx, bz = b[0] - c[0], b[2] - c[2]
    det = ax * bz - bx * az
    if abs(det) < 1e-12:
        return None
    u = ((x - c[0]) * bz - (z - c[2]) * bx) / det
    v = (ax * (z - c[2]) - az * (x - c[0])) / det
    w = 1 - u - v
    return a[1] * u + b[1] * v + c[1] * w if min(u, v, w) >= -1e-6 else None


class Tile:
    def __init__(self, raw, block):
        magic, version, size, tail = struct.unpack_from(">4sIII", raw)
        if magic != b"fiz " or version != 1 or size != block or len(raw) != 32 + size + tail:
            raise ValueError("invalid FIZ version or block size disagreement with COL")
        data = memoryview(raw)[32:32 + size]
        nv, nt, voff, toff, self.nx, self.nz = struct.unpack_from(">6I", data)
        self.x0, self.z0, self.x1, self.z1, _, _, self.ix, self.iz = struct.unpack_from(">8f", data, 24)
        grid, = struct.unpack_from(">I", data, 56)
        nr, = struct.unpack_from(">H", data, 122)
        if (not 0 < self.nx <= 256 or not 0 < self.nz <= 256 or nr > 15
                or voff + 16 * nv > size or toff + 32 * nt > size or grid + 4 * self.nx * self.nz > size
                or not all(map(math.isfinite, (self.x0, self.z0, self.x1, self.z1, self.ix, self.iz)))
                or min(self.ix, self.iz) <= 0 or self.x1 <= self.x0 or self.z1 <= self.z0):
            raise ValueError("invalid FIZ grid, arrays or route count")
        self.routes = list(struct.unpack_from(f">{nr}H", data, 60))
        self.vertices = [struct.unpack_from(">fff", data, voff + i * 16) for i in range(nv)]
        self.triangles = []
        for i in range(nt):
            flags, surface, word, a, b, c, *normal = struct.unpack_from(">BBH3I3f", data, toff + 32 * i)
            refs = [p - voff for p in (a, b, c)]
            if any(p % 16 or not 0 <= p < nv * 16 for p in refs):
                raise ValueError(f"invalid vertex reference on triangle {i}")
            vertices = [self.vertices[p // 16] for p in refs]
            self.triangles.append((flags, surface, word, vertices, normal))
        self.grid = []
        for i in range(self.nx * self.nz):
            offset, = struct.unpack_from(">I", data, grid + 4 * i)
            count = struct.unpack_from(">H", data, offset)[0] if offset else 0
            refs = struct.unpack_from(f">{count}H", data, offset + 2)
            if any(ref >= nt for ref in refs):
                raise ValueError(f"invalid grid reference in cell {i}")
            self.grid.append(refs)

    def summary(self):
        return dict(vertices=len(self.vertices), triangles=len(self.triangles), grid=[self.nx, self.nz],
                    routes=self.routes)

    def hits(self, x, z, route, index):
        if not (self.x0 <= x <= self.x1 and self.z0 <= z <= self.z1):
            raise ValueError("COL point falls outside the declared FIZ bounds")
        gx = min(int((x - self.x0) * self.ix), self.nx - 1)
        gz = min(int((z - self.z0) * self.iz), self.nz - 1)
        # Match the shared Shift collision filter. A missing route means only unconditional geometry.
        mask = 0x8000 | sum(1 << i for i, candidate in enumerate(self.routes) if candidate == route)
        for i in self.grid[gz * self.nx + gx]:
            flags, surface, word, vertices, normal = self.triangles[i]
            y = plane_height(x, z, *vertices)
            if y is None:
                continue
            centroid = [sum(p[k] for p in vertices) / 3 for k in (0, 2)]
            owner = index.records.get(index.cell(*centroid))
            yield dict(triangle=i, height=y, surface=surface, normal=normal, flags=flags, route_word=word,
                       route_mask=mask, matches_car_filter=bool(word & mask and flags & 8 and surface != 49),
                       centroid_tile=owner.tile if owner else None)


class World:
    def __init__(self, mount, track="Anthem", ribbon="00"):
        self.mount = mount
        self.archive = f"media/tracks/{track}/bin.zip"
        key = f"media/tracks/{track}/Ribbon_{ribbon}/{track}_track_{ribbon}.col"
        data, shared = mount.read(key)
        self.index = Index(data)
        if self.index.summary() != shared:
            raise ValueError("shared COL parser disagreement")
        self.cache = {}

    def inventory(self):
        listing = self.mount.run("list-zip", self.archive)
        members = {item["key"] for item in listing["items"] if item["key"].endswith(".fiz")}
        expected = {f"{r.tile}.fiz" for r in self.index.records.values()}
        return dict(archive=self.archive, candidates=listing["archive_candidates"], fiz_members=len(members),
                    missing_from_archive=sorted(expected - members), unindexed=sorted(members - expected))

    def ground(self, x, z, route):
        cell = self.index.cell(x, z)
        record = self.index.records.get(cell)
        if not record:
            return dict(cell=cell, tile=None, hits=[], status="outside_lattice" if cell is None else "no_core_record")
        if record.tile not in self.cache:
            data, shared = self.mount.read(self.archive, f"./{record.tile}.fiz")
            tile = Tile(data, record.block)
            if tile.summary() != shared:
                raise ValueError(f"shared FIZ parser disagreement on {record.tile}")
            self.cache[record.tile] = tile
        tile = self.cache[record.tile]
        hits = sorted(tile.hits(x, z, route, self.index), key=lambda h: h["height"])
        return dict(cell=cell, tile=record.tile, center=self.index.center(cell), hits=hits, status="core_tile_only")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--source", default=os.getenv("SHIFT_FH2_ISO"))
    parser.add_argument("--tu", default=os.getenv("SHIFT_FH2_TU"))
    parser.add_argument("--tool", default=os.getenv("SHIFT_RE_TOOL", TOOL))
    parser.add_argument("--track", default="Anthem")
    parser.add_argument("--ribbon", default="00")
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("index")
    point = sub.add_parser("ground")
    point.add_argument("x", type=finite)
    point.add_argument("z", type=finite)
    point.add_argument("--route", type=int)
    series = sub.add_parser("series")
    series.add_argument("directory", type=Path)
    series.add_argument("--profile", default="default")
    series.add_argument("--trace", type=Path, help="override the adjacent collision.jsonl")
    args = parser.parse_args()
    if not args.source:
        parser.error("provide --source or SHIFT_FH2_ISO")
    mount = Mount(args.source, args.tu, args.tool)
    world = World(mount, args.track, args.ribbon)
    index = world.index
    report = dict(index=index.summary(), origin=[index.x0, index.z0], cell_size=index.size, assets=mount.assets)
    if args.command == "index":
        report["inventory"] = world.inventory()
    elif args.command == "ground":
        report.update(x=args.x, z=args.z, route=args.route, ground=world.ground(args.x, args.z, args.route))
    else:
        if __package__:
            from .collision_series import analyze_series
        else:
            from collision_series import analyze_series
        report["series"] = analyze_series(args.directory, world, args.profile, args.trace)
    print(json.dumps(report, indent=2, allow_nan=False))


if __name__ == "__main__":
    try:
        main()
    except (OSError, KeyError, ValueError, struct.error, ET.ParseError, subprocess.SubprocessError) as exc:
        sys.exit(f"collision inspection failed: {exc}")
