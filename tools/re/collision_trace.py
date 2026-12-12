"""Validate SHIFT_COLLISION_TRACE against exact race QPC stamps and active meshes.

Mesh IDs are selection sequence numbers. A triangle ID indexes the filtered
mesh. Ranges are [tile, cell, first_triangle, exclusive_end]. Decoded-tile LRU
evictions do not remove triangles from an already committed physics mesh.
"""

from __future__ import annotations

from collections import Counter
import csv
import json
import math


def require(condition, message):
    if not condition:
        raise ValueError(message)


def vector(values, size=3):
    require(isinstance(values, list) and len(values) == size and all(math.isfinite(v) for v in values),
            "invalid coordinates")
    return values


class Trace:
    def __init__(self, runs, routes):
        self.routes = {i: route for i, (route, _, _) in enumerate(routes, 1)}
        self.rows = {}
        for race, slots in runs.items():
            for slot, samples in slots.items():
                for row in samples:
                    key = (race, slot, row.get("qpc_ns"))
                    require(key[2] and key not in self.rows, "missing or duplicate race QPC key")
                    self.rows[key] = row
        self.events = Counter()
        self.requests = {}
        self.meshes = {0: {}}
        self.active = {"route": 0, "local": 0}
        self.last_vehicle = {}
        self.losses = {}
        self.recoveries = []
        self.support = Counter()
        self.misses = 0
        self.commits = []
        self.last_stamp = 0
        self.seq = 0

    def selection(self, event):
        mesh = event["mesh"]
        candidates = event["candidates"]
        require(mesh == self.seq and len(candidates) == len(set(candidates)), "bad selection or duplicate tile")
        if event["focus"] is not None:
            vector(event["focus"], 2)
            require(math.isfinite(event["radius"]) and event["radius"] > 0, "bad selection radius")
        self.requests[mesh] = event

    def prepared(self, event):
        mesh = event["mesh"]
        require(mesh in self.requests and mesh not in self.meshes, "mesh lacks a unique selection")
        request = self.requests[mesh]
        candidates = set(request["candidates"])
        ranges = {}
        seen = set()
        start = 0
        for tile, cell, begin, end in event["ranges"]:
            require(tile in candidates and tile not in seen and start == begin <= end, "bad filtered mesh ranges")
            seen.add(tile)
            if begin < end:
                ranges[tile] = (cell, begin, end)
            start = end
        require(len(seen) <= request["limit"] and start == event["triangles"] > 0, "bad mesh count")
        self.meshes[mesh] = ranges

    def commit(self, event):
        layer, mesh = event["layer"], event["mesh"]
        prior = self.active[layer]
        require(event["previous"] == prior and mesh in self.meshes, "unknown or stale committed mesh")
        require(bool(mesh) == bool(event["mapped"]) and not (mesh and event["cleared"]), "ambiguous commit state")
        require(sorted(event["resident"]) == sorted(self.meshes[mesh]), "residency mismatch")
        evicted = set(self.meshes[prior]) - set(self.meshes[mesh])
        require(sorted(event["evicted"]) == sorted(evicted), "eviction mismatch")
        if mesh:
            request = self.requests[mesh]
            require((request["focus"] is None) == (layer == "route"), "incorrect mesh layer")
            require(request["route"] == event["route"] and request["focus"] == event["focus"], "focus mismatch")
            if layer == "local":
                self.commits.append((request["qpc_ns"], event["qpc_ns"], event["focus"], mesh))
        self.active[layer] = mesh

    def wheel(self, probe, event):
        require(probe and all(probe[k] in (0, 1) for k in ("contact", "attempted", "hit")), "missing wheel probe")
        require(probe["contact"] <= probe["hit"] <= probe["attempted"], "impossible wheel flags")
        origin, direction = vector(probe["origin"]), vector(probe["direction"])
        require(math.isfinite(probe["reach"]) and probe["reach"] >= 0, "invalid wheel probe length")
        if not probe["hit"]:
            require("tile" not in probe and "mesh" not in probe, "miss carries a supporting tile")
            self.misses += int(probe["attempted"])
            return
        distance = probe["distance"]
        require(0 <= distance <= probe["reach"] + 1e-5, "invalid ray distance")
        point = [o + d * distance for o, d in zip(origin, direction)]
        require(math.dist(vector(probe["point"]), point) < 1e-5, "ray and contact point disagree")
        layer, mesh, tile = probe["layer"], probe["mesh"], probe["tile"]
        require(mesh and self.active[layer] == mesh, "wheel hit an uncommitted mesh")
        require(self.requests[mesh]["route"] == event["route"], "wheel hit an inactive route")
        require(tile in self.meshes[mesh], "wheel hit a nonresident tile")
        cell, begin, end = self.meshes[mesh][tile]
        require(probe["cell"] == cell and begin <= probe["triangle"] < end, "wrong supporting triangle")
        if probe["contact"]:
            self.support[layer] += 1

    def vehicle(self, event):
        race, slot, stamp = event["race"], event["slot"], event["sample_qpc_ns"]
        row = self.rows.pop((race, slot, stamp), None)
        require(row and stamp <= event["qpc_ns"], "missing exact race QPC match")
        require(abs(row["t"] - event["t"]) <= 0.0000051 and row["gate"] == event["gate"]
                and row["lap"] == event["lap"] and event["route"] == self.routes[race], "race identity mismatch")
        require(math.dist([row[k] for k in "xyz"], vector(event["position"])) < 1e-5, "position mismatch")
        require(event["mode"] == "vehicle_step" and len(event["wheels"]) == 4, "incomplete vehicle step")
        for probe in event["wheels"]:
            self.wheel(probe, event)
        count = sum(p["contact"] for p in event["wheels"])
        require(count == row["wheels"], "contact count mismatch")
        key = (race, slot)
        previous = self.last_vehicle.get(key)
        if previous and not count and any(p["contact"] for p in previous["wheels"]):
            self.losses.setdefault(key, dict(before=previous, after=event, active_meshes=self.active.copy()))
        self.last_vehicle[key] = event

    def accept(self, event):
        self.seq += 1
        require(event["seq"] == self.seq and event["qpc_ns"] > 0 and self.last_stamp <= event["qpc_ns"],
                "discontinuous sequence or clock")
        self.last_stamp = event["qpc_ns"]
        kind = event["event"]
        self.events[kind] += 1
        if kind == "selection":
            self.selection(event)
        elif kind == "prepared":
            self.prepared(event)
        elif kind == "commit":
            self.commit(event)
        elif kind == "vehicle":
            self.vehicle(event)
        elif kind == "recovery":
            vector(event["from"])
            vector(event["to"])
            require(event["reason"] and self.routes[event["race"]] == event["route"]
                    and (event["race"], event["slot"]) in self.last_vehicle, "unbound recovery")
            self.recoveries.append(event)
        elif kind == "cache_evict":
            require(event["tile"] >= 0, "invalid cache eviction")
        else:
            raise ValueError(f"unknown event {kind}")

    def stream_matches(self, path):
        if path is None or not path.is_file():
            return None
        matched = set()
        swaps = 0
        with path.open(encoding="utf-8-sig", newline="") as source:
            reader = csv.DictReader(source)
            if "request_qpc_ns" not in (reader.fieldnames or []):
                return None
            for row in reader:
                if row["status"] != "swapped":
                    continue
                swaps += 1
                start, commit, end = (int(row[k]) for k in ("request_qpc_ns", "commit_qpc_ns", "qpc_ns"))
                require(0 < start <= commit <= end, "unordered render QPC")
                target = (float(row["target_x"]), float(row["target_z"]))
                # The worker selects after request. Collision commits before render submit.
                matches = [m for a, b, focus, m in self.commits if start <= a <= b <= commit
                           and math.dist(target, focus) < 0.00072]
                require(len(matches) <= 1, "ambiguous stream commit")
                if matches:
                    require(matches[0] not in matched, "duplicate stream commit")
                    matched.add(matches[0])
        return dict(swaps=swaps, matches=len(matched), unmatched=swaps - len(matched))


def validate(path, runs, routes, streams=None):
    trace = Trace(runs, routes)
    with path.open(encoding="utf-8") as source:
        for number, line in enumerate(source, 1):
            try:
                require(line.endswith("\n"), "incomplete event")
                trace.accept(json.loads(line))
            except (ValueError, KeyError, TypeError, IndexError) as exc:
                raise ValueError(f"{path}:{number}: {exc}") from exc
    require(not trace.rows and trace.events["vehicle"] and trace.support, "missing matched samples or supporting hits")
    return dict(events=dict(trace.events), supported_wheels=dict(trace.support), missed_rays=trace.misses,
                first_losses=list(trace.losses.values()), recoveries=trace.recoveries,
                stream_joins=trace.stream_matches(streams))
