import os
from pathlib import Path
import sqlite3
import unittest

import fh2_progress as progress


class ProfileEvidence(unittest.TestCase):
    def setUp(self):
        self.player = sqlite3.connect(":memory:")
        self.addCleanup(self.player.close)
        self.player.row_factory = sqlite3.Row
        self.player.executescript("""
        CREATE TABLE RoadTripEventProgress(EventId, CarBucket, Place, SponsorDealComplete, RewardCarAwarded);
        CREATE TABLE Career_Garage(CarId);
        CREATE TABLE Career_EventCarsClaimed(RewardsEventCarsId);
        CREATE TABLE Career_EventResults(EventId, Place);
        CREATE TABLE Career_RaceResults(RaceId, Place, TargetAchieved);
        INSERT INTO Career_RaceResults VALUES (3,1,1), (13,5,0);
        CREATE TABLE CareerEventUnlocks(EventId);
        INSERT INTO CareerEventUnlocks VALUES (3);
        INSERT INTO Career_Garage VALUES (17);
        """)
        self.data = dict(event=dict(Id=3), reward_cars=[dict(Id=10, CarId=17, MinFinishPlace=1)],
                         campaigns=[dict(CarBucket=12, ParentBucketId=7)], races=[dict(Id=13, RouteId=55)])

    def test_separate_unlock_progress_reward_and_ownership(self):
        row = progress.evidence(self.player, self.data)
        self.assertTrue(row["unlocked"])
        self.assertEqual(row["rewards"][0]["garage_count"], 1)
        self.assertEqual(row["progress"], [])
        self.assertEqual(row["career_results"], [])
        self.assertEqual(row["race_results"], [dict(race_id=13, route=55, results=[dict(Place=5, TargetAchieved=0)])])
        self.player.execute("INSERT INTO RoadTripEventProgress VALUES (3,7,1,0,1)")
        row = progress.evidence(self.player, self.data)
        self.assertFalse(row["rewards"][0]["claim_row"])
        self.assertEqual(row["progress"][0]["RewardCarAwarded"], 1)
        self.assertTrue(row["progress"][0]["matches_parent_bucket"])
        self.assertFalse(row["progress"][0]["matches_campaign_bucket"])

    def test_unknown_flag(self):
        self.player.execute("INSERT INTO RoadTripEventProgress VALUES (3,7,1,0,255)")
        with self.assertRaisesRegex(ValueError, "flag"):
            progress.evidence(self.player, self.data)

    def test_trophy_slots_use_event_identity_and_distinct_podiums(self):
        self.player.executescript("""
        CREATE TABLE DestinationEventSets(Id, TrophiesRequired);
        CREATE TABLE DestinationEvents(DestinationEventSetId, EventId, RoadTripEventType);
        INSERT INTO DestinationEventSets VALUES (10, 2);
        INSERT INTO DestinationEvents VALUES (10, 33, 0), (10, 15, 0), (10, 17, 1);
        """)
        fields = {"Main/Championship" + key: value for key, value in
                  dict(DestinationEventSetId=10, State=1, TrophiesRequired=2, TrophiesWon=1,
                       EventsFinished=4, sCompleted=0).items()}
        for slot in range(1, 11):
            fields[f"Main/ChampionshipTrophyEvent{slot}"] = {1: 33, 3: 15}.get(slot, -1)
            fields[f"Main/ChampionshipTrophyType{slot}"] = 3 if slot == 1 else 0
        tally = progress.championship(self.player, fields, 5)
        self.assertFalse(tally["matches_requested_set"])
        self.assertFalse(tally["reached_requirement"])
        self.assertEqual(tally["trophies"], [dict(event=15, best_podium=None), dict(event=33, best_podium=3)])
        for field, value in (("TrophyEvent3", 33), ("TrophyEvent3", 17), ("TrophyType1", 4),
                             ("TrophiesRequired", 1), ("TrophiesWon", 2), ("State", True)):
            with self.subTest(field=field), self.assertRaises(ValueError):
                progress.championship(self.player, {**fields, "Main/Championship" + field: value}, 10)

    @unittest.skipUnless(os.getenv("SHIFT_PLAYER_DATABASE") and os.getenv("SHIFT_RE_TOOL")
                         and os.getenv("SHIFT_FH2_ISO") and os.getenv("SHIFT_FH2_TU"), "requires private snapshot")
    def test_mounted_set(self):
        mount = progress.fh2_inspect.Mount(os.environ["SHIFT_FH2_ISO"], os.environ["SHIFT_FH2_TU"],
                                           os.environ["SHIFT_RE_TOOL"])
        result = progress.inspect(mount, Path(os.environ["SHIFT_PLAYER_DATABASE"]), 1)
        rows = {r["event"]: r for r in result["events"]}
        self.assertEqual(set(rows), {217, 240, 223, 5, 561})
        self.assertEqual(rows[561]["rewards"][0]["car_id"], 513)
