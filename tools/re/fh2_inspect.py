#!/usr/bin/env python3
"""Resolve FH2 records from mounted media. Only the operator configures file paths."""
from __future__ import annotations

import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import re
import sqlite3
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "parity"))
from xpad_inputs import parse_json
from fh2_inspect_traces import inspect_callers, inspect_draws, snapshot_transitions


def _require(condition, message):
    if not condition:
        raise ValueError(message)


def _segment(key):
    _require(isinstance(key, str) and re.fullmatch(r"[a-zA-Z0-9_][a-zA-Z0-9_. -]{0,119}", key)
             and key == key.rstrip(". "), "invalid asset segment")
    return key.lower()


def _id(key):
    _require(type(key) is str and re.fullmatch(r"[1-9][0-9]{0,8}", key), "expected positive numeric ID")
    return int(key)


class Mount:
    def __init__(self, source, update, tool):
        self.source, self.update, self.tool = (Path(p).resolve(strict=True) for p in (source, update, tool))
        _require(self.tool.is_file(), "missing shift-re-tool")
        self.inputs = {}

    def _resolve(self, key, member="", inspector="", output=None):
        args = [str(self.tool), "extract" if output else "explain", str(self.source), key,
                "--tu", str(self.update), "--json"]
        if member:
            args.extend(["--member", member])
        if inspector:
            args.append("--inspect-" + inspector)
        if output:
            args.extend(["--out", str(output)])
        p = subprocess.run(args, capture_output=True, timeout=90, check=False)
        if p.returncode:
            raise ValueError(p.stderr.decode("utf8", "replace")[:500] or f"could not resolve {key}")
        result = parse_json(p.stdout)
        _require(result["policy"] == "layer_then_loose" and result["update"]
                 and result["winner"] == result["candidates"][0]
                 and result["winner"]["layer"] in ("title_update", "base_disc")
                 and result["size"] > 0 and re.fullmatch("[a-f0-9]{64}", result["sha256"]),
                 "unverified resolver result")
        item = result.pop(inspector) if inspector else None
        self.inputs[key + ("!" + member if member else "")] = result
        return item

    def inspect(self, key, inspector, member=""):
        return self._resolve(key, member=member, inspector=inspector)

    def read(self, key, member=""):
        with tempfile.TemporaryDirectory(prefix="fh2-inspect-") as folder:
            path = Path(folder) / "asset"
            self._resolve(key, member=member, output=path)
            result = self.inputs[key + ("!" + member if member else "")]
            _require(path.stat().st_size == result["size"] <= 32 << 20, "unexpected asset size")
            data = path.read_bytes()
            _require(hashlib.sha256(data).hexdigest() == result["sha256"], "extraction digest mismatch")
            return data

    def xml(self, key, member=""):
        data = self.read(key, member)
        _require(b"<!ENTITY" not in data and b"<!DOCTYPE" not in data, "unexpected XML declaration")
        return ET.fromstring(data)

    @contextmanager
    def database(self):
        db = sqlite3.connect(":memory:")
        try:
            db.deserialize(self.read("media/db/gamedb.slt"))
            db.execute("pragma trusted_schema=off")
            db.execute("pragma query_only=on")
            db.row_factory = sqlite3.Row
            yield db
        finally:
            db.close()

    def report(self, kind, key, detail):
        with self.tool.open("rb") as f:
            parser_hash = hashlib.file_digest(f, "sha256").hexdigest()
        return {"schema": "shift.fh2.inspection.v1", "kind": kind, "key": key, "inputs": self.inputs,
                "parser_sha256": parser_hash, "reader_sha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
                "detail": detail}


def _ui4(mount, key):
    stem = "scenes/ui4/" + _segment(key)
    fbf, bsg, bgf = (mount.inspect("media/ui.zip", "ui4", stem + ext) for ext in (".fbf", ".bsg", ".bgf"))
    objects = {o["id"]: o for o in fbf["objects"]}
    _require(objects and len(objects) == len(fbf["objects"]), "duplicate or absent scene object IDs")
    ids = set(objects)
    nodes = bsg["nodes"]
    items = bgf["items"]
    missing = {
        "bsg_nodes": sorted({node["object"] for node in nodes} - ids),
        "bsg_pool": sorted(set(bsg["pool"]) - ids),
        "bgf_items": sorted({it["value"] for it in items if 1 <= it["kind"] <= 7} - ids),
    }
    _require(nodes and items and not any(missing.values()), f"inconsistent UI4 references {missing}")
    contracts = []
    for c in bgf["contracts"]:
        _require(0 <= c["item"] < len(items), "invalid contract item")
        related = [a for a in bgf["actions"] if a["owner"] == c["item"]]
        contracts.append({**c, "actions": len(related), "handlers": sorted({a["handler"] for a in related})})
    return {
        "version": fbf["version"], "objects": len(ids), "nodes": len(nodes), "items": len(items),
        "timeline_decoded": bgf["has_timeline"], "slides": bgf["slides"], "actions": len(bgf["actions"]),
        "contract_count": len(contracts), "contracts": contracts[:150],
        "contracts_truncated": len(contracts) > 150, "missing_references": missing,
        "fonts": sorted({o["font"] for o in objects.values() if o.get("font")}),
        "runtime_binding_observed": False,
    }


def _rows(db, sql, *args):
    return [dict(row) for row in db.execute(sql, args)]


def _one(db, sql, *args):
    rows = _rows(db, sql, *args)
    _require(len(rows) == 1, "expected exactly one matching DB row")
    return rows[0]


def _event(db, event_id, car_id):
    event = _one(db, """SELECT Id,Name,CareerStage,CampaignId,PlayerCarId,TargetClass,UnlockPointsReq,
                      PopularityPointsReq,CashPrize,CreditsMultiplier,BonusId,IsDLC FROM Events WHERE Id=?""", event_id)
    campaigns = _rows(db, """SELECT ce.*,c.Name,c.CarBucket,b.ParentBucketId FROM CampaignEvents ce
                        JOIN Campaigns c ON c.Id=ce.CampaignId LEFT JOIN CarBuckets b ON b.Id=c.CarBucket
                        WHERE ce.EventId=?""", event_id)
    sets = _rows(db, """SELECT d.Id,d.DestinationEventSetId,d.RoadTripEventType,d.IsBlockingEvent,d.PlayerCarId,
                   s.DestinationId,s.RoadTripId,s.TrophiesRequired,j.Credits AS trip_credits,j.XP AS trip_xp,
                   d.SponsorshipDealID,p.CreditReward AS sponsor_credits FROM DestinationEvents d
                   LEFT JOIN DestinationEventSets s ON s.Id=d.DestinationEventSetId
                   LEFT JOIN RoadTrips j ON j.Id=s.RoadTripId
                   LEFT JOIN SponsorshipDeals p ON p.Id=d.SponsorshipDealID WHERE d.EventId=? ORDER BY d.Id""", event_id)
    races = _rows(db, """SELECT r.Id,r.TrackId,r.NumLaps,r.RaceModeId,t.RouteId FROM Races r
                    JOIN Tracks t ON t.Id=r.TrackId WHERE r.EventId=? ORDER BY r.RaceNumber""", event_id)
    memberships = []
    if car_id is not None:
        _one(db, "SELECT Id FROM Data_Car WHERE Id=?", car_id)
        memberships = _rows(db, """SELECT m.CarBucket,b.ParentBucketId FROM Data_Car_Buckets m
                            JOIN CarBuckets b ON b.Id=m.CarBucket WHERE m.CarId=?""", car_id)
    buckets = [m["CarBucket"] for m in memberships]
    parents = [m["ParentBucketId"] or m["CarBucket"] for m in memberships]
    return {
        "event": event, "races": races, "campaigns": campaigns, "destinations": sets,
        "restrictions": _rows(db, "SELECT * FROM EventRestrictions WHERE EventID=?", event_id),
        "car_id": car_id, "car_buckets": buckets, "car_divisions": parents,
        "campaign_bucket_match": (any(c["CarBucket"] in buckets for c in campaigns) if buckets and campaigns else None),
        "campaign_division_match": (any((c["ParentBucketId"] or c["CarBucket"]) in parents for c in campaigns)
                                    if parents and campaigns else None),
        "reward_cars": _rows(db, "SELECT * FROM Rewards_EventCars WHERE EventId=?", event_id),
        "unlock_events": _rows(db, "SELECT * FROM Rewards_EventUnlock WHERE EventId=?", event_id),
        "prerequisite_events": _rows(db, "SELECT * FROM Rewards_EventUnlock WHERE UnlockEventId=?", event_id),
        "bonuses": _rows(db, "SELECT * FROM EventBonuses WHERE Id=?", event["BonusId"]),
        "runtime_eligible": None, "awarded": None,
        "scope": "Database predicates only. Trip, sponsor, race and car awards have separate consumers.",
    }


def _engine(mount, db, car_id):
    media = _segment(_one(db, "SELECT MediaName FROM Data_Car WHERE Id=?", car_id)["MediaName"])
    base = "media/audio/cars/"
    root = base + "engines/"
    model = mount.xml(base + "carmodeltuning.zip", "./" + media + "_cmt.xml")
    engine = mount.xml(root + "enginetuning.zip", "./" + media + "_et.xml")
    groups = []
    for group in engine:
        upgrade = group.find("Upgrade")
        if upgrade is None or not upgrade.get("L0"):
            continue
        harmonic = _segment(upgrade.get("L0"))
        tuning = mount.xml(root + "harmonictuning.zip", "./" + harmonic)
        bank = _segment(tuning.get("name"))
        samples = mount.inspect(root + "soundbanks/lod1/" + bank, "fsb")["samples"]
        loops = []
        for loop in tuning.iter("Loop"):
            index = int(loop.attrib["wavebankindex"])
            _require(0 <= index < len(samples), f"unresolved subsound {bank}[{index}]")
            loops.append({"index": index, "sample": samples[index]["name"],
                          "rpm": [float(loop.attrib["rpm_" + k]) for k in ("min", "sample", "max")]})
        groups.append({"name": group.tag, "upgrade_levels": upgrade.attrib, "stock_harmonic": harmonic,
                       "lod1_bank": bank, "sample_count": len(samples), "loops": loops})
    _require(groups, "no stock engine tuning groups")
    return {"car_id": car_id, "media": media, "model_root": model.tag, "groups": groups, "playing": None}


def _fev(mount, key):
    _require(re.fullmatch(r"media/audio/(?:[a-zA-Z0-9_][a-zA-Z0-9_ -]*/){0,8}[a-zA-Z0-9_][a-zA-Z0-9_. -]*\.fev",
                          key, re.IGNORECASE), "expected full media/audio/...fev key")
    project = mount.inspect(key.lower(), "fev")
    events = project["events"]
    return {"project": project["project"], "version": project["version"], "banks": project["banks"],
            "event_count": len(events), "events": events[:200], "events_truncated": len(events) > 200}


def _cue(mount, key):
    name = _segment(key)
    mapping = mount.inspect("media/audio/ui/ui4audio.xml", "ui-audio")
    defaults = [event for event in mapping["defaults"] if event["play"].lower() == name]
    _require(defaults, "no default UI play name")
    path = defaults[0]["path"]
    base = "media/audio/ui/uiingame/"
    project = mount.inspect(base + "uiingame.fev", "fev")
    events = [event for event in project["events"] if event["path"].lower() == path.lower()]
    _require(len(events) <= 1, "ambiguous FEV event path")
    banks, sounds = {}, []
    for event in events:
        for idx in event["sound_defs"]:
            _require(0 <= idx < len(project["sound_defs"]), "out of range sound definition")
            for entry in project["sound_defs"][idx]["entries"]:
                if entry["type"] != 0:
                    continue
                bank = _segment(entry["bank"])
                if bank not in banks:
                    banks[bank] = mount.inspect(base + bank + ".fsb", "fsb")["samples"]
                index = entry["subsound"]
                _require(0 <= index < len(banks[bank]), "out of range subsound")
                sounds.append({"bank": bank, "index": index, "sample": banks[bank][index]})
    return {"default": defaults[0], "matching_defaults": len(defaults), "resolved": bool(events),
            "event": events[0] if events else None, "sounds": sounds, "playing": None}


def _snapshots(mount):
    return mount.inspect("media/audio/audiomixersnapshots.xml", "snapshots")["snapshots"]


def inspect_snapshots(source: Path, update: Path, tool: Path, trace: Path) -> dict:
    mount = Mount(source, update, tool)
    return mount.report("snapshots", "audio_snaps", snapshot_transitions(trace, _snapshots(mount)))


def inspect_asset(kind: str, key: str, *, source: Path, update: Path, tool: Path, car_id: int | None = None) -> dict:
    _require(isinstance(key, str) and 0 < len(key) <= 220, "invalid query key")
    _require(car_id is None or (kind == "event" and type(car_id) is int and 0 < car_id < 10**9), "invalid car ID")
    mount = Mount(source, update, tool)
    if kind in ("event", "engine"):
        query_id = _id(key)
        with mount.database() as db:
            detail = _event(db, query_id, car_id) if kind == "event" else _engine(mount, db, query_id)
    elif kind == "snapshot":
        name = _segment(key)
        rows = [{"index": i, **s} for i, s in enumerate(_snapshots(mount)) if s["name"].lower() == name]
        _require(len(rows) == 1, "no unique snapshot")
        detail = rows[0]
    else:
        _require(kind in ("ui4", "fev", "cue"), "unknown inspection")
        detail = {"ui4": _ui4, "fev": _fev, "cue": _cue}[kind](mount, key)
    return mount.report(kind, key, detail)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("kind", choices=["ui4", "event", "engine", "fev", "cue", "snapshot", "snapshots", "draws", "callers"])
    ap.add_argument("key", help="Scene stem, positive ID, media/audio/...fev, play name, snapshot name or local trace")
    ap.add_argument("--source", type=Path, default=os.getenv("SHIFT_FH2_ISO"))
    ap.add_argument("--update", type=Path, default=os.getenv("SHIFT_FH2_TU"))
    ap.add_argument("--tool", type=Path, default=os.getenv("SHIFT_RE_TOOL") or
                    HERE.parents[1] / "build/apps/re-tool" / ("shift-re-tool.exe" if os.name == "nt" else "shift-re-tool"))
    ap.add_argument("--car-id", type=int, help="Evaluate campaign bucket membership for an event")
    ap.add_argument("--shader", default="")
    ap.add_argument("--entry", action="append", default=[], help="TU2 draw function address for folded profiles")
    args = ap.parse_args()
    try:
        _require(args.kind in ("draws", "callers") or args.source and args.update, "configure the ISO and TU2 paths")
        _require(not args.shader or args.kind == "draws", "--shader requires draws")
        _require(not args.entry or args.kind == "callers", "--entry requires callers")
        _require(args.car_id is None or args.kind == "event", "--car-id requires event")
        if args.kind == "draws":
            result = inspect_draws(Path(args.key), args.shader)
        elif args.kind == "callers":
            result = inspect_callers(Path(args.key), args.entry)
        elif args.kind == "snapshots":
            result = inspect_snapshots(args.source, args.update, args.tool, Path(args.key))
        else:
            result = inspect_asset(args.kind, args.key, source=args.source, update=args.update,
                                   tool=args.tool, car_id=args.car_id)
        print(json.dumps(result, indent=2, allow_nan=False))
    except (ValueError, OSError, KeyError, TypeError, sqlite3.Error, ET.ParseError, subprocess.TimeoutExpired) as exc:
        ap.error(str(exc))


if __name__ == "__main__":
    main()
