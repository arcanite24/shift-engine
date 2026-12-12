"""Join a private, offline PlayerDatabase.sqlite snapshot to mounted TU2 destination events."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import sqlite3
from contextlib import closing

import fh2_inspect


def read_rows(db, query, *args):
    return [dict(r) for r in db.execute(query, args)]


def evidence(player, data):
    event_id = data["event"]["Id"]
    progress = read_rows(player, """SELECT CarBucket,Place,SponsorDealComplete,RewardCarAwarded
                                     FROM RoadTripEventProgress WHERE EventId=? ORDER BY CarBucket""", event_id)
    for row in progress:
        if any(type(row[k]) is not int or row[k] not in (0, 1) for k in ("SponsorDealComplete", "RewardCarAwarded")):
            raise ValueError("Unknown progress flag encoding")
        row["matches_campaign_bucket"] = any(c["CarBucket"] == row["CarBucket"] for c in data["campaigns"])
        row["matches_parent_bucket"] = any(c["ParentBucketId"] == row["CarBucket"] for c in data["campaigns"])
    rewards = []
    for reward in data["reward_cars"]:
        count = player.execute("SELECT COUNT(*) FROM Career_Garage WHERE CarId=?", (reward["CarId"],)).fetchone()[0]
        claimed = player.execute("SELECT 1 FROM Career_EventCarsClaimed WHERE RewardsEventCarsId=?",
                                 (reward["Id"],)).fetchone() is not None
        rewards.append(dict(reward_id=reward["Id"], car_id=reward["CarId"], required_place=reward["MinFinishPlace"],
                            garage_count=count, claim_row=claimed))
    results = read_rows(player, "SELECT Place FROM Career_EventResults WHERE EventId=?", event_id)
    race_results = [dict(race_id=r["Id"], route=r["RouteId"], results=read_rows(
        player, "SELECT Place, TargetAchieved FROM Career_RaceResults WHERE RaceId=?", r["Id"]))
        for r in data["races"]]
    unlocked = player.execute("SELECT 1 FROM CareerEventUnlocks WHERE EventId=?", (event_id,)).fetchone() is not None
    return dict(event=event_id, routes=[r["RouteId"] for r in data["races"]], campaigns=data["campaigns"],
                unlocked=unlocked, career_results=results, race_results=race_results, progress=progress, rewards=rewards)


def championship(db, fields, requested_set):
    """Named TU2 fields from 824E7368 and 824EA3C0. Resolve slots by event ID."""
    def number(name):
        value = fields.get("Main/" + name)
        if type(value) is not int:
            raise ValueError("Missing or invalid championship field " + name)
        return value

    current = number("ChampionshipDestinationEventSetId")
    state = number("ChampionshipState")
    required = number("ChampionshipTrophiesRequired")
    won = number("ChampionshipTrophiesWon")
    finished = number("ChampionshipEventsFinished")
    completed = number("ChampionshipsCompleted")
    result = dict(state=state, destination_set_id=current, matches_requested_set=current == requested_set,
                  required=required, won=won, events_finished=finished, championships_completed=completed,
                  trophies=None, reached_requirement=None)
    if state not in (1, 2):
        return result
    # 824E8ED8 builds only type-zero rows. 824E75A0 counts distinct podiums.
    rows = read_rows(db, """SELECT d.EventId, s.TrophiesRequired FROM DestinationEvents d
                            JOIN DestinationEventSets s ON s.Id=d.DestinationEventSetId
                            WHERE d.DestinationEventSetId=? AND d.RoadTripEventType=0""", current)
    if not rows or not 0 < required <= len(rows) or any(r["TrophiesRequired"] != required for r in rows):
        raise ValueError("Championship requirement disagrees with mounted set")
    trophies = {}
    for slot in range(1, 11):
        event = number(f"ChampionshipTrophyEvent{slot}")
        place = number(f"ChampionshipTrophyType{slot}")
        if (event, place) == (-1, 0):
            continue
        if event in trophies or place not in (0, 1, 2, 3):
            raise ValueError("Ambiguous trophy slot or type")
        trophies[event] = place
    if (len(rows) != len(trophies) or set(trophies) != {r["EventId"] for r in rows}
            or won != sum(p > 0 for p in trophies.values())):
        raise ValueError("Trophy tally disagrees with saved slots or mounted events")
    result.update(trophies=[dict(event=k, best_podium=p or None) for k, p in sorted(trophies.items())],
                  reached_requirement=won >= required)
    return result


def read_championship(db, body, requested_set):
    decoder = Path(__file__).resolve().parents[1] / "parity/diff-gameplay.py"
    if not 0 < body.stat().st_size <= 16 << 20:
        raise ValueError("Invalid offline profile size")
    raw = body.read_bytes()
    api = runpy.run_path(str(decoder))
    fields = api["decode_profile_body"](raw).fields
    main, = [f for f in fields if f.name == "Main"]
    names = [f.name for f in main.children if f.name.startswith("Championship")]
    if len(set(names)) != len(names):
        raise ValueError("Duplicate championship field")
    result = championship(db, api["flatten_profile_fields"]([main]), requested_set)
    result.update(profile_sha256=hashlib.sha256(raw).hexdigest(),
                  decoder_sha256=hashlib.sha256(decoder.read_bytes()).hexdigest())
    return result


def inspect(mount, path, set_id, body=None):
    if type(set_id) is not int or not 0 <= set_id <= 0x7fffffff:
        raise ValueError("Expected a nonnegative destination set ID")
    if not 0 < path.stat().st_size <= 64 << 20:
        raise ValueError("Invalid player database size")
    for suffix in ("-wal", "-journal"):
        if Path(str(path) + suffix).exists():
            raise ValueError("Require a closed, offline SQLite snapshot")
    raw = path.read_bytes()
    with closing(sqlite3.connect(":memory:")) as player, mount.database() as db:
        player.deserialize(raw)
        player.execute("PRAGMA trusted_schema=OFF")
        player.execute("PRAGMA query_only=ON")
        player.row_factory = sqlite3.Row
        counters = None
        if body is not None:
            if body.resolve().parent != path.resolve().parent:
                raise ValueError("Use a body and database from the same offline export")
            counters = read_championship(db, body, set_id)
        if player.execute("PRAGMA quick_check").fetchone()[0] != "ok":
            raise ValueError("Invalid player database")
        events = db.execute("SELECT EventId FROM DestinationEvents WHERE DestinationEventSetId=? ORDER BY Id",
                            (set_id,)).fetchall()
        if not events or len({r[0] for r in events}) != len(events):
            raise ValueError("Unknown or ambiguous destination set")
        destination, = read_rows(db, """SELECT DestinationId, RoadTripId, TrophiesRequired
                                         FROM DestinationEventSets WHERE Id=?""", set_id)
        unlocked_sets = [r[0] for r in player.execute(
            "SELECT DestinationEventSetId FROM RoadTripDestinationEventSetUnlocks ORDER BY DestinationEventSetId")]
        details = [evidence(player, fh2_inspect._event(db, row[0], None)) for row in events]
        unlocked = player.execute("SELECT 1 FROM RoadTripDestinationEventSetUnlocks WHERE DestinationEventSetId=?",
                                  (set_id,)).fetchone() is not None
    return dict(schema="shift.fh2.progress.v1", destination_set_id=set_id, unlocked=unlocked, events=details,
                destination=destination, unlocked_sets=unlocked_sets, championship=counters,
                inputs=mount.inputs, player_database_sha256=hashlib.sha256(raw).hexdigest(),
                reader_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
                limits="A save records outcomes. It cannot prove event order, live eligibility, a payment or car origin.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("snapshot", type=Path)
    parser.add_argument("--set-id", required=True, type=int)
    parser.add_argument("--body", type=Path, help="ForzaProfile.body from the same closed export")
    parser.add_argument("--source", default=os.getenv("SHIFT_FH2_ISO"))
    parser.add_argument("--update", default=os.getenv("SHIFT_FH2_TU"))
    parser.add_argument("--tool", default=os.getenv("SHIFT_RE_TOOL"))
    args = parser.parse_args()
    if not args.source or not args.update or not args.tool:
        parser.error("Configure SHIFT_FH2_ISO, SHIFT_FH2_TU and SHIFT_RE_TOOL")
    mount = fh2_inspect.Mount(args.source, args.update, args.tool)
    print(json.dumps(inspect(mount, args.snapshot, args.set_id, args.body), indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
