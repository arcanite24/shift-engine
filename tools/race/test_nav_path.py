import hashlib
import struct
import unittest

from nav_path import read_roads, route_between


def nav():
    keys = b"road_type\0oneway_forward\0"
    values = b"b\0true\0"
    header = struct.pack(">10I", 0x0E177551, 3, 1, 2, 3, 0, 2, 2, len(keys), len(values))
    nodes = b"".join(struct.pack(">Ifff16x", i, i*3, 42, i*4) for i in range(3))
    way = struct.pack(">4I3I", 3, 0, 2, 0, 0, 1, 2)
    tags = struct.pack(">8I", 0, 0, 1, 1, 0, 10, 0, 2)
    return header + nodes + way + tags + keys + values + header[:4]


class Navigation(unittest.TestCase):
    def test_authored_direction_and_restricted_roads(self):
        raw = nav()
        graph = read_roads(raw)
        self.assertEqual(graph[2], hashlib.sha256(raw).hexdigest())
        self.assertEqual(route_between(graph, (0, 0), (6, 8), False), ([(0, 0), (3, 4), (6, 8)], 10))
        with self.assertRaises(RuntimeError):
            route_between(graph, (6, 8), (0, 0), False)
        for end, intro in (((6, 8), True), ((0, 0), False)):
            with self.assertRaises(ValueError):
                route_between(graph, (0, 0), end, intro)

    def test_bounded_arrays_and_strings(self):
        raw = nav()
        for off in (0, 44, 136, 152, 164, 180, 188):
            with self.subTest(offset=off), self.assertRaises(ValueError):
                read_roads(raw[:off] + b"\xff"*4 + raw[off+4:])
        for bad in (raw[:-1], raw[:40], raw[:-5] + b"x" + raw[-4:]):
            with self.assertRaises(ValueError):
                read_roads(bad)
