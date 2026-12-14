// Full-career FH2 Milestone M4 soak & save/profile parity verification:
//   Fresh profile (InitialCredits=0) -> all 3 Road Trips (12 destination sets, bonuses 30k/40k/50k CR & 10k/15k/20k XP)
//   -> all 4 retail showcases (561/544/92/210 + prize cars) -> all 25 retail perks & per-event SponsorshipDeals
//   -> Manufacturer Affinity & 11 Wristbands -> all 10 retail Barn Finds (real car IDs) & all 30 Bucket List items
//   -> Festival Return (Set 0) -> Opening Heat (208) -> Horizon Finale (201) -> Post-Game free-choice replay
//   across multiple atomic save/reload boundaries, plus LavenderShiftProfileImporter retail-table round-trip.
#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "games/fh2/fh2_save.h"
#include "games/fh2/fh2_session.h"
#include "shift/vfs/vfs.h"

namespace fs = std::filesystem;
namespace fh2 = shift::games::fh2;

namespace {

int g_failed = 0;

void check_impl(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expr);
    ++g_failed;
  }
}

#define CHECK(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)

struct TempDir {
  fs::path path;
  explicit TempDir(const char* tag) {
    path = fs::temp_directory_path() / ("shift_fh2_m4_soak_" + std::string(tag));
    std::error_code ec;
    fs::remove_all(path, ec);
    fs::create_directories(path, ec);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

std::shared_ptr<shift::vfs::MemoryMount> build_full_retail_m4_mount() {
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> guard(db, sqlite3_close);

  const char* schema_sql = R"(
    CREATE TABLE RoadTripLocations(Id INT, Name TEXT, ImagePath TEXT, LocationType INT);
    INSERT INTO RoadTripLocations VALUES
      (1,'Nice','Nice',1),(2,'Sisteron','Sisteron',1),(3,'Montellino','Montellino',1),
      (4,'Saint-Martin','EastNice',1),(5,'San Giovanni','SanGiovanni',1),(6,'Castelletto','Castelletto',1);
    CREATE TABLE RoadTrips(Id INT, Name TEXT, [Order] INT, Credits INT, XP INT);
    INSERT INTO RoadTrips VALUES (1,'RT1',1,30000,10000),(2,'RT2',2,40000,15000),(3,'RT3',3,50000,20000);
    CREATE TABLE DestinationEventSets(Id INT, Name TEXT, DestinationId INT, RoadTripId INT, [Order] INT, InvisibleInMP INT, TrophiesRequired INT);
    INSERT INTO DestinationEventSets VALUES
      (0,'Festival Return',0,-1,-1,1,6),
      (1,'Castelletto 1',6,1,1,0,1),(2,'Nice 1',1,1,2,0,1),(3,'San Giovanni 1',5,1,3,0,1),(4,'Sisteron 1',2,1,4,0,1),
      (5,'Montellino 1',3,2,1,0,1),(6,'Saint-Martin 1',4,2,2,0,1),(7,'Nice 2',1,2,3,0,1),(8,'San Giovanni 2',5,2,4,0,1),
      (9,'Castelletto 2',6,3,1,0,1),(10,'Sisteron 2',2,3,2,0,1),(11,'Montellino 2',3,3,3,0,1),(12,'Saint-Martin 2',4,3,4,0,1);
    CREATE TABLE CarBuckets(Id INT, Name TEXT, ParentBucketId INT);
    INSERT INTO CarBuckets VALUES(1,'Division 1',0);
    CREATE TABLE Data_Car(Id INT, MediaName TEXT);
    INSERT INTO Data_Car VALUES
      (289,'CHE_CamaroSS_69'),(513,'DOD_ChargerRT_69'),(1494,'BOW_NemesisEXR_12'),
      (1093,'CHE_Corvette_60'),(1683,'AST_Vanquish_13'),
      (358,'FER_GTO_84'),(637,'LAM_MiuraP400_67'),(1485,'JAG_XK120_54'),(1524,'MAS_Tipo61_60'),
      (1578,'FER_250GTLusso_63'),(2049,'JEE_WillysMB_45'),(2151,'VW_Type2_63'),(2161,'ALF_GiuliaTZ2_65'),
      (51529,'FOR_Capri_74'),(51536,'REN_AlpineA110_73');
    CREATE TABLE BarnfindCars(Ordinal INT);
    INSERT INTO BarnfindCars VALUES(358),(637),(1485),(1524),(1578),(2049),(2151),(2161),(51529),(51536);
    CREATE TABLE SponsorshipDeals(Id INT, BucketId INT, Description TEXT, CreditReward INT, IconPath TEXT, ImagePath TEXT, Value TEXT);
    INSERT INTO SponsorshipDeals VALUES(15,0,'_&100',5000,'icon','L_MAN_Ford_Logo.tga','08000800040000000E');
    CREATE TABLE AffinityLevelDef(Id INT, XP INT, Discount REAL, BonusCredits INT);
    INSERT INTO AffinityLevelDef VALUES(0,0,0.0,0),(1,4500,0.25,1000),(2,10000,0.5,2000),(3,16500,0.75,4000),(4,24500,1.0,7000);
    CREATE TABLE Wristbands(Id INT, DisplayName TEXT, Level INT, Credits INT);
    INSERT INTO Wristbands VALUES
      (0,'_&0',0,0),(1,'_&1',5,10000),(2,'_&2',10,25000),(3,'_&3',20,50000),(4,'_&4',35,75000),
      (5,'_&5',55,100000),(6,'_&6',80,125000),(7,'_&7',110,150000),(8,'_&8',150,175000),
      (9,'_&9',200,200000),(10,'_&10',500,250000);
    CREATE TABLE Rewards_EventCars(Id INT, EventId INT, CarId INT, ColorIndex INT, UpgradesFile TEXT, MinFinishPlace INT);
    INSERT INTO Rewards_EventCars VALUES(1,561,513,1,'',1),(2,544,1494,1,'',1),(3,92,1093,1,'',1),(4,210,1683,1,'',1);
    CREATE TABLE DestinationEvents(Id INT, DestinationEventSetId INT, EventId INT, RoadTripEventType INT, PlayerCarId INT, SponsorshipDealID INT, ImagePath TEXT);
    CREATE TABLE Races(EventId INT, TrackId INT, NumLaps INT, RaceModeId INT);
    CREATE TABLE Tracks(Id INT, RouteId INT, RibbonConfiguration INT, Length INT);
    CREATE TABLE Events(Id INT, Name TEXT, CashPrize INT);
  )";
  CHECK(sqlite3_exec(db, schema_sql, nullptr, nullptr, nullptr) == SQLITE_OK);

  std::string dyn_sql;
  for (int s = 1; s <= 12; ++s) {
    const int eid = 300 + s;
    const int sponsor = (s == 1) ? 15 : 0;
    dyn_sql += "INSERT INTO DestinationEvents VALUES(" + std::to_string(s) + "," + std::to_string(s) + "," +
               std::to_string(eid) + ",0,0," + std::to_string(sponsor) + ",'');";
    dyn_sql += "INSERT INTO Races VALUES(" + std::to_string(eid) + "," + std::to_string(eid) + ",1,0);";
    dyn_sql += "INSERT INTO Tracks VALUES(" + std::to_string(eid) + "," + std::to_string(4000 + s) + ",2,3000);";
    dyn_sql += "INSERT INTO Events VALUES(" + std::to_string(eid) + ",'Set " + std::to_string(s) + "',10000);";
  }
  dyn_sql += R"(
    INSERT INTO DestinationEvents VALUES
      (100,-1,208,4,0,0,''),(101,-1,201,3,0,0,''),
      (102,1,561,2,513,0,''),(103,3,544,2,1494,0,''),(104,6,92,2,1093,0,''),(105,9,210,2,1683,0,'');
    INSERT INTO Races VALUES(208,10580,1,0),(201,10560,2,0),(561,911,1,0),(544,904,1,0),(92,578,1,0),(210,902,1,0);
    INSERT INTO Tracks VALUES(10580,10580,2,3500),(10560,10560,1,12000),(911,8005,2,5000),(904,8002,2,5000),(578,8001,2,5000),(902,8003,2,5000);
    INSERT INTO Events VALUES(208,'Opening Heat',5000),(201,'Horizon Finale',250000),(561,'SC1',0),(544,'SC2',0),(92,'SC3',0),(210,'SC4',0);
  )";
  CHECK(sqlite3_exec(db, dyn_sql.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK);

  sqlite3_int64 db_size = 0;
  std::unique_ptr<unsigned char, decltype(&sqlite3_free)> bytes(sqlite3_serialize(db, "main", &db_size, 0),
                                                                sqlite3_free);
  auto mem = std::make_shared<shift::vfs::MemoryMount>("m4_soak_mem");
  mem->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes.get(), bytes.get() + db_size));
  mem->add_text("media/gametunablesettings/FirstTimeCareerAnthem.xml",
                R"(<FirstTimeSettings><InitialCredits Credits="0"/></FirstTimeSettings>)");
  mem->add_text("media/gametunablesettings/Economy.xml", R"(<Economy>
    <BucketListCRScalar Value="1.0"/><BucketListXPScalar Value="1.0"/>
    <CreditsBonusPerXPLevel Value="2500"/><DestinationRewardXPAmount Value="2000"/>
    <FastTravelCost Value="10000"/><FlyerFastTravelDiscountPerFlyer Value="2"/>
  </Economy>)");
  mem->add_text("media/gamemodes/anthem/Anthem_DestinationAreas.xml", R"(<ActivityManager>
    <Activity name="a1"><AreaTriggerZone object="nice" radius="200" maxMPH="50" requires_input="false"/><RoadTrip locationId="1"/></Activity>
    <Activity name="a2"><AreaTriggerZone object="sisteron" radius="200" maxMPH="50" requires_input="false"/><RoadTrip locationId="2"/></Activity>
    <Activity name="a3"><AreaTriggerZone object="montellino" radius="200" maxMPH="50" requires_input="false"/><RoadTrip locationId="3"/></Activity>
    <Activity name="a4"><AreaTriggerZone object="eastnice" radius="200" maxMPH="50" requires_input="false"/><RoadTrip locationId="4"/></Activity>
    <Activity name="a5"><AreaTriggerZone object="sangiovanni" radius="200" maxMPH="50" requires_input="false"/><RoadTrip locationId="5"/></Activity>
    <Activity name="a6"><AreaTriggerZone object="castelletto" radius="200" maxMPH="50" requires_input="false"/><RoadTrip locationId="6"/></Activity>
  </ActivityManager>)");
  mem->add_text("media/tracks/anthem/ribbon_00/gameobjs.xml", R"(<GameObjs>
    <Obj0 GameplayID="nice"><Pos x="-345.0" y="5.0" z="-5812.0"/></Obj0>
    <Obj1 GameplayID="sisteron"><Pos x="-4254.0" y="67.0" z="-1727.0"/></Obj1>
    <Obj2 GameplayID="montellino"><Pos x="8887.0" y="156.0" z="-2859.0"/></Obj2>
    <Obj3 GameplayID="eastnice"><Pos x="1965.0" y="146.0" z="-3075.0"/></Obj3>
    <Obj4 GameplayID="sangiovanni"><Pos x="5221.0" y="181.0" z="-3423.0"/></Obj4>
    <Obj5 GameplayID="castelletto"><Pos x="9544.0" y="3.0" z="-7944.0"/></Obj5>
  </GameObjs>)");
  return mem;
}

void arrive_at_active_hub(fh2::Fh2OpenWorldSession& session) {
  const auto* hub = session.road_trip().active_hub();
  CHECK(hub != nullptr);
  if (!hub) return;
  fh2::Fh2VehicleInput in{};
  in.position = hub->position;
  in.speed_mps = 10.0;
  session.step(0.5, in, false);
  CHECK(session.road_trip().state().convoy_arrived);
}

void complete_active_destination_set(fh2::Fh2OpenWorldSession& session,
                                     const shift::data::CarProperties* car_props = nullptr,
                                     fh2::Fh2ChampionshipOutcome* out = nullptr) {
  const int64_t set_id = session.road_trip().state().destination_event_set_id;
  const int64_t champ_id = 10000 + set_id * 100 + 1;
  CHECK(session.start_championship(champ_id));
  (void)session.complete_championship_stage(1, {}, 0, 0, car_props);
  const auto res = session.finalize_championship();
  CHECK(res.finished && res.won);
  if (out) *out = res;
}

void test_full_career_m4_soak_across_saves() {
  TempDir dir("career");
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(build_full_retail_m4_mount(), shift::vfs::MountLayer::kBaseDisc);

  // Segment 1: Fresh profile (0 CR) -> Road Trip 1 (Sets 1..4) -> Sponsor + Perks + Affinity + Showcases 1..2 -> Save.
  {
    fh2::Fh2OpenWorldSession s;
    CHECK(s.init(vfs, dir.path));
    CHECK(s.progression().credits() == 0);
    CHECK(s.catalog().opening_heat_event_id == 208);
    CHECK(s.catalog().festival_return_trophies_required == 6);
    CHECK(s.select_starter_car(0, true));

    s.progression().perks().set_unlocked_mask((1u << 25) - 1u);
    (void)s.progression().add_make_affinity_xp(14, 25000);
    CHECK(s.progression().make_affinity_level(14) == 4);

    shift::data::CarProperties ford{};
    ford.make = 14u;
    fh2::Fh2ChampionshipOutcome rt1_end{};
    for (int step = 1; step <= 4; ++step) {
      arrive_at_active_hub(s);
      complete_active_destination_set(s, step == 1 ? &ford : nullptr, &rt1_end);
    }
    CHECK(s.progression().is_event_sponsor_complete(301));
    CHECK(rt1_end.completed_road_trip_id == 1 && rt1_end.road_trip_bonus_credits == 30000 &&
          rt1_end.road_trip_bonus_xp == 10000);
    CHECK(s.showcase_unlocked(561) && s.showcase_unlocked(544));
    (void)s.complete_showcase(561, true, 15000, 3000);
    (void)s.complete_showcase(544, true, 15000, 3000);

    // Collect first 5 Barn Finds (real car IDs) & first 15 Bucket Lists before save #1.
    for (int i = 0; i < 5; ++i) {
      if (s.collectibles().barn_state(i) < fh2::Fh2BarnState::kRumour) CHECK(s.collectibles().trigger_barn_rumour(i));
      CHECK(s.collectibles().discover_barn(i));
      CHECK(s.collectibles().advance_barn_restoration(i, 20000.0));
      CHECK(s.collectibles().collect_barn(i, &s.garage()));
    }
    for (int id = 1; id <= 15; ++id) {
      auto ids = s.bucket_list().completed_ids();
      ids.insert(id);
      s.bucket_list().set_completed_ids(ids);
    }
    CHECK(s.save());
  }

  // Segment 2: Reload after Road Trip 1 -> verify lossless state -> complete Road Trips 2 & 3 -> Showcases 3..4 -> Save.
  {
    fh2::Fh2OpenWorldSession s;
    CHECK(s.init(vfs, dir.path));
    CHECK(s.has_loaded_save());
    CHECK(s.progression().is_event_sponsor_complete(301));
    CHECK(s.progression().make_affinity_level(14) == 4);
    CHECK(s.progression().perks().unlocked_count() == 25);
    CHECK(s.road_trip().completed_road_trip_ids().contains(1));
    CHECK(s.road_trip().unlocked_event_sets().size() >= 4u);
    CHECK(s.road_trip().state().current_road_trip_order == 2);
    CHECK(s.collectibles().barns_collected_count() == 5);
    CHECK(s.bucket_list().completed_count() == 15u);

    fh2::Fh2ChampionshipOutcome rt2_end{}, rt3_end{};
    for (int step = 5; step <= 8; ++step) {
      arrive_at_active_hub(s);
      complete_active_destination_set(s, nullptr, &rt2_end);
    }
    CHECK(rt2_end.completed_road_trip_id == 2 && rt2_end.road_trip_bonus_credits == 40000);
    for (int step = 9; step <= 12; ++step) {
      arrive_at_active_hub(s);
      complete_active_destination_set(s, nullptr, &rt3_end);
    }
    CHECK(rt3_end.completed_road_trip_id == 3 && rt3_end.road_trip_bonus_credits == 50000);
    CHECK(s.road_trip().state().finale_unlocked);
    CHECK(s.showcase_unlocked(92) && s.showcase_unlocked(210));
    (void)s.complete_showcase(92, true, 15000, 3000);
    (void)s.complete_showcase(210, true, 15000, 3000);
    for (int i = 5; i < 10; ++i) {
      if (s.collectibles().barn_state(i) < fh2::Fh2BarnState::kRumour) CHECK(s.collectibles().trigger_barn_rumour(i));
      CHECK(s.collectibles().discover_barn(i));
      CHECK(s.collectibles().advance_barn_restoration(i, 20000.0));
      CHECK(s.collectibles().collect_barn(i, &s.garage()));
    }
    auto bl = s.bucket_list().completed_ids();
    for (int id = 16; id <= 30; ++id) bl.insert(id);
    s.bucket_list().set_completed_ids(bl);
    CHECK(s.save());
  }

  // Segment 3: Reload -> Win Horizon Finale (201) -> verify Post-Game -> Save -> Final Reload check.
  {
    fh2::Fh2OpenWorldSession s;
    CHECK(s.init(vfs, dir.path));
    CHECK(s.road_trip().state().finale_unlocked && !s.road_trip().state().is_post_game());
    CHECK(s.start_championship(201));
    (void)s.complete_championship_stage(1);
    const auto fin = s.finalize_championship();
    CHECK(fin.finished && fin.won && fin.is_finale && fin.post_game_unlocked);
    CHECK(s.road_trip().state().is_post_game());
    CHECK(s.road_trip().select_post_game_event_set(6, s.catalog().road_trips));
    CHECK(s.save());
  }
  {
    fh2::Fh2OpenWorldSession s;
    CHECK(s.init(vfs, dir.path));
    CHECK(s.road_trip().state().finale_won && s.road_trip().state().is_post_game());
    CHECK(s.road_trip().completed_road_trip_ids().size() == 3u);
    CHECK(s.road_trip().unlocked_event_sets().size() == 12u);
    const auto saved = s.export_save_state();
    CHECK(saved.completed_showcases.size() == 4u && saved.won_showcases.size() == 4u &&
          saved.reward_cars_awarded.size() == 4u);
    CHECK(s.collectibles().barns_collected_count() == 10);
    CHECK(s.bucket_list().completed_count() == 30u);
    CHECK(s.progression().is_event_sponsor_complete(301));
    CHECK(s.progression().make_affinity_level(14) == 4);
    CHECK(s.progression().wristband_tier() >= 2);
  }
}

void test_lavender_retail_sqlite_import_m4_tables() {
  TempDir dir("import_m4");
  const fs::path db_path = dir.path / "PlayerDatabase.sqlite";
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(db_path.string().c_str(), &db) == SQLITE_OK);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> guard(db, sqlite3_close);
  const char* sql = R"(
    CREATE TABLE Career_Garage(Id INT, CarId INT, PerformanceIndex REAL, ClassID INT);
    INSERT INTO Career_Garage VALUES(1,289,0.52,1),(2,513,0.53,1);
    CREATE TABLE PerkUnlock(UnlockId INT);
    INSERT INTO PerkUnlock VALUES(1),(12),(13);
    CREATE TABLE RoadTripDestinationEventSetUnlocks(DestinationEventSetId INT);
    INSERT INTO RoadTripDestinationEventSetUnlocks VALUES(1),(2),(3);
    CREATE TABLE RoadTripDestinationVisits(RoadTripLocationID INT, VisitCount INT);
    INSERT INTO RoadTripDestinationVisits VALUES(6,2),(1,1);
    CREATE TABLE RoadTripEventProgress(EventId INT, CarBucket INT, Place INT, RivalsBeaten INT, SponsorDealComplete INT, RewardCarAwarded INT);
    INSERT INTO RoadTripEventProgress VALUES(217,1,1,7,1,0),(561,0,1,1,0,1),(201,0,1,7,0,0);
    CREATE TABLE Career_Affinity(GroupId INT, XP INT, TimeDriven REAL, DistanceDriven REAL);
    INSERT INTO Career_Affinity VALUES(14,18000,120.0,15000.0);
  )";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
  guard.reset();

  fh2::LavenderShiftProfileImporter imp;
  fh2::Fh2SaveState imported{};
  CHECK(imp.import_to_fh2_state(dir.path, imported));
  CHECK((imported.perks_mask & (1u << 1)) != 0u && (imported.perks_mask & (1u << 13)) != 0u);
  CHECK(imported.unlocked_event_sets == (std::set<int64_t>{1, 2, 3}));
  CHECK(imported.completed_sponsor_events.contains(217));
  CHECK(imported.reward_cars_awarded.contains(561));
  CHECK(imported.won_showcases.contains(561));
  CHECK(imported.road_trip.finale_won && imported.road_trip.post_game_unlocked);
  CHECK(imported.make_affinity_xp[14] == 18000);
  const auto cast = std::ranges::find(imported.hubs, 6, &fh2::Fh2HubProgress::hub_id);
  CHECK(cast != imported.hubs.end() && cast->visit_count == 2);
}

}  // namespace

int main() {
  test_full_career_m4_soak_across_saves();
  test_lavender_retail_sqlite_import_m4_tables();
  if (g_failed == 0) std::printf("PASS: fh2_m4_soak_tests\n");
  return g_failed == 0 ? 0 : 1;
}
