"""Graph reader from the Shift career controller for diagnostic input only."""
import hashlib
import heapq
import math
import struct


def read_roads(raw):
    if len(raw) < 44:
        raise ValueError("Truncated NAV")
    magic, nodes, ways, tags, refs, back, keys, vals, key_bytes, val_bytes = struct.unpack_from(">10I", raw)
    size = 44 + nodes*32 + ways*16 + (tags + back)*8 + (refs + keys + vals)*4 + key_bytes + val_bytes
    if magic != 0x0E177551 or raw[-4:] != raw[:4] or size != len(raw):
        raise ValueError("Invalid NAV header, trailer or size")
    offset = 40
    points = [struct.unpack_from(">fff", raw, offset + i * 32 + 4)[::2] for i in range(nodes)]
    offset += 32 * nodes
    sections = [struct.unpack_from(">4I", raw, offset + i * 16) for i in range(ways)]
    offset += 16 * ways
    way_nodes = struct.unpack_from(f">{refs}I", raw, offset)
    if any(n >= nodes for n in way_nodes) or not all(math.isfinite(v) for p in points for v in p):
        raise ValueError("Invalid NAV node")
    offset += 4 * refs + 8 * back
    labels = [struct.unpack_from(">2I", raw, offset + i * 8) for i in range(tags)]
    offset += 8 * tags
    key_offsets = struct.unpack_from(f">{keys}I", raw, offset)
    offset += 4 * keys
    val_offsets = struct.unpack_from(f">{vals}I", raw, offset)
    offset += 4 * vals

    def strings(base, positions, length):
        if any(p >= length for p in positions):
            raise ValueError("Invalid NAV string offset")
        return [raw[base + p:raw.index(b"\x00", base + p, base + length)].decode() for p in positions]

    names = strings(offset, key_offsets, key_bytes)
    values = strings(offset + key_bytes, val_offsets, val_bytes)
    if any(k >= keys or v >= vals for k, v in labels):
        raise ValueError("Invalid NAV tag")
    paths = []
    for size, start, tag_size, tag_start in sections:
        if start + size > refs or tag_start + tag_size > tags:
            raise ValueError("Invalid NAV way")
        attributes = {names[k]: values[v] for k, v in labels[tag_start:tag_start + tag_size]}
        if attributes.get("road_type") in {"a", "b", "freeway", "dirt"}:
            paths.append((way_nodes[start:start + size], attributes))
    return points, paths, hashlib.sha256(raw).hexdigest()


def route_between(roads, start_pos, end_pos, opening):
    nodes, paths, _ = roads
    graph = {}
    for indices, tags in paths:
        if opening and tags.get("initial_experience") != "true":
            continue
        one_way = tags.get("oneway_forward") == "true"
        for a, b in zip(indices, indices[1:]):
            weight = math.dist(nodes[a], nodes[b])
            graph.setdefault(a, []).append((b, weight))
            graph.setdefault(b, [])
            if not one_way:
                graph[b].append((a, weight))
    if not graph:
        raise ValueError("No eligible NAV roads")
    start = min(graph, key=lambda i: math.dist(nodes[i], start_pos))
    end = min(graph, key=lambda i: math.dist(nodes[i], end_pos))
    if start == end:
        raise ValueError("Already at nearest approach node. Check for the interaction prompt.")
    distances = {start: 0}
    previous = {}
    queue = [(0, start)]
    while queue:
        distance, i = heapq.heappop(queue)
        if i == end:
            path = [end]
            while path[-1] != start:
                path.append(previous[path[-1]])
            return [nodes[i] for i in reversed(path)], distance
        if distance != distances[i]:
            continue
        for j, weight in graph[i]:
            candidate = distance + weight
            if candidate < distances.get(j, math.inf):
                previous[j] = i
                distances[j] = candidate
                heapq.heappush(queue, (candidate, j))
    raise RuntimeError(f"No authored road path from {start_pos} to {end_pos}")
