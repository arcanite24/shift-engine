#include <sqlite3.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "fh2_test_fixtures.h"
#include "games/fh2/fh2_session.h"
#include "games/fh2/fh2_showcases.h"
#include "race/owt.h"
#include "shift/vfs/vfs.h"

namespace {
namespace fh2 = shift::games::fh2;
namespace fs = std::filesystem;

int g_failed = 0;

void check(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    ++g_failed;
  }
}

#define CHECK(x) check(static_cast<bool>(x), #x, __LINE__)

struct TempDir {
  fs::path path;
  explicit TempDir(const char* tag) {
    path = fs::temp_directory_path() / (std::string("shift_fh2_m4_") + tag);
    std::error_code ec;
    fs::remove_all(path, ec);
    fs::create_directories(path, ec);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

std::shared_ptr<shift::vfs::MemoryMount> build_m41_retail_schema_mount() {
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> guard(db, sqlite3_close);

  const char* sql = R"(
    CREATE TABLE RoadTripLocations(Id INT, Name TEXT, ImagePath TEXT, LocationType INT);
    INSERT INTO RoadTripLocations VALUES
      (3,'Sisteron','Sisteron',1),(4,'Nice','NiceMassena',1),
      (5,'Saint-Martin','SaintMartin',1),(6,'Castelletto','Castelletto',1),
      (7,'Montellino','Montellino',1),(8,'San Giovanni','SanGimignano',1);

    CREATE TABLE RoadTrips(Id INT, Name TEXT, [Order] INT, Credits INT, XP INT);
    INSERT INTO RoadTrips VALUES
      (1,'RoadTrip1',1,30000,10000),
      (2,'RoadTrip2',2,40000,15000),
      (3,'RoadTrip3',3,50000,20000);

    CREATE TABLE DestinationEventSets(Id INT, Name TEXT, DestinationId INT, RoadTripId INT, [Order] INT, InvisibleInMP INT, TrophiesRequired INT);
    INSERT INTO DestinationEventSets VALUES
      (0,'Festival Return',0,-1,-1,1,6),
      (1,'Castelletto 1',6,1,1,0,4),(3,'San Gimignano 1',8,1,2,0,4),
      (4,'Sisteron 1',3,1,3,0,4),(5,'Nice Massena 1',4,1,4,0,4),
      (6,'Saint Martin 1',5,2,1,0,4),(2,'Montellino 1',7,2,2,0,4),
      (7,'San Gimignano 2',8,2,3,0,4),(10,'Nice Massena 2',4,2,4,0,4),
      (9,'Castelletto 2',6,3,1,0,4),(11,'Sisteron 2',3,3,2,0,4),
      (12,'Saint Martin 2',5,3,3,0,4),(8,'Montellino 2',7,3,4,0,4);

    CREATE TABLE CarBuckets(Id INT, Name TEXT, ParentBucketId INT);
    INSERT INTO CarBuckets VALUES
      (1,'Classic Muscle',0),(2,'Retro Sports',0),(15,'Classic Muscle Child',1),(24,'Retro Sports Child',2);

    CREATE TABLE Data_Car_Buckets(CarId INT, CarBucket INT);
    INSERT INTO Data_Car_Buckets VALUES (289,15),(461,24);

    CREATE TABLE DestinationEvents(Id INT, DestinationEventSetId INT, EventId INT, RoadTripEventType INT, ImagePath TEXT);
    CREATE TABLE Races(EventId INT, TrackId INT, NumLaps INT, RaceModeId INT);
    CREATE TABLE Tracks(Id INT, RouteId INT, RibbonConfiguration INT, Length INT);
    CREATE TABLE Events(Id INT, Name TEXT, CashPrize INT);
    CREATE TABLE EventRestrictions(ID INT, EventID INT, BucketId INT, Value TEXT);
  )";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);

  int row_id = 1;
  for (int set_id = 1; set_id <= 12; ++set_id) {
    for (int stage = 1; stage <= 4; ++stage) {
      const int eid = set_id * 10 + stage;
      const int tid = 1000 + eid;
      const int rid = 4000 + eid;
      const std::string ins = "INSERT INTO DestinationEvents VALUES(" + std::to_string(row_id++) + "," +
                              std::to_string(set_id) + "," + std::to_string(eid) + ",0,'00" + std::to_string(stage) +
                              "');"
                              "INSERT INTO Races VALUES(" +
                              std::to_string(eid) + "," + std::to_string(tid) + "," + (stage == 1 ? "3" : "1") +
                              ",0);"
                              "INSERT INTO Tracks VALUES(" +
                              std::to_string(tid) + "," + std::to_string(rid) +
                              ",1,4500);"
                              "INSERT INTO Events VALUES(" +
                              std::to_string(eid) + ",'Event " + std::to_string(eid) + "',12000);";
      CHECK(sqlite3_exec(db, ins.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK);
    }
  }
  const char* specials = R"(
    INSERT INTO DestinationEvents VALUES(900,-1,208,4,''),(901,-1,201,3,'');
    INSERT INTO Races VALUES(208,10580,1,0),(201,10560,2,0);
    INSERT INTO Tracks VALUES(10580,6800,2,3500),(10560,6801,2,18000);
    INSERT INTO Events VALUES(208,'Opening Heat',0),(201,'Horizon Finale',100000);
    INSERT INTO EventRestrictions VALUES(1,11,0,'0001000000000007C6');
  )";
  // 0001000000 + 000007C6 -> bit 8 (YearMin) = 1990 on EventId=11 (Set 1 Stage 1).
  CHECK(sqlite3_exec(db, specials, nullptr, nullptr, nullptr) == SQLITE_OK);

  sqlite3_int64 db_size = 0;
  std::unique_ptr<unsigned char, decltype(&sqlite3_free)> bytes(sqlite3_serialize(db, "main", &db_size, 0),
                                                                sqlite3_free);
  CHECK(bytes && db_size > 0);
  auto mem = std::make_shared<shift::vfs::MemoryMount>("m41_mem");
  mem->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes.get(), bytes.get() + db_size));

  const char* areas_xml = R"(<Activities>
    <Activity><AreaTriggerZone object="castelletto" radius="200" maxMPH="150" requires_input="false"/><RoadTrip locationId="6"/></Activity>
    <Activity><AreaTriggerZone object="sangimignano" radius="200" maxMPH="150" requires_input="false"/><RoadTrip locationId="8"/></Activity>
    <Activity><AreaTriggerZone object="sisteron" radius="200" maxMPH="150" requires_input="false"/><RoadTrip locationId="3"/></Activity>
    <Activity><AreaTriggerZone object="nicemassena" radius="200" maxMPH="150" requires_input="false"/><RoadTrip locationId="4"/></Activity>
    <Activity><AreaTriggerZone object="saintmartin" radius="200" maxMPH="150" requires_input="false"/><RoadTrip locationId="5"/></Activity>
    <Activity><AreaTriggerZone object="montellino" radius="200" maxMPH="150" requires_input="false"/><RoadTrip locationId="7"/></Activity>
  </Activities>)";
  const char* gameobjs_xml = R"(<GameObjs>
    <Obj1 GameplayID="castelletto"><Pos x="100" y="0" z="100"/></Obj1>
    <Obj2 GameplayID="sangimignano"><Pos x="200" y="0" z="100"/></Obj2>
    <Obj3 GameplayID="sisteron"><Pos x="300" y="0" z="100"/></Obj3>
    <Obj4 GameplayID="nicemassena"><Pos x="400" y="0" z="100"/></Obj4>
    <Obj5 GameplayID="saintmartin"><Pos x="500" y="0" z="100"/></Obj5>
    <Obj6 GameplayID="montellino"><Pos x="600" y="0" z="100"/></Obj6>
    <Obj7 GameplayID="e201"><Pos x="700" y="0" z="100"/></Obj7>
  </GameObjs>)";
  const char* activations_xml = R"(<Activities>
    <Activity type="ActivityCareerEventActivation" name="e201"><TriggerZone object="e201" radius="30" maxMPH="150"/></Activity>
  </Activities>)";
  mem->add_text("media/gamemodes/Anthem/Anthem_DestinationAreas.xml", areas_xml);
  mem->add_text("media/tracks/Anthem/Ribbon_00/GameObjs.xml", gameobjs_xml);
  mem->add_text("media/gamemodes/Anthem/career_event_activations.xml", activations_xml);
  return mem;
}

void test_m41_road_trips_divisions_heats_finale_postgame() {
  TempDir dir("m41");
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(build_m41_retail_schema_mount(), shift::vfs::MountLayer::kBaseDisc);

  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, dir.path));
  const auto& cat = session.catalog();

  // Verify retail RoadTrips (3 x 4 = 12 sets), Festival Return (Set 0), and Opening Heat (208).
  CHECK(cat.road_trips.size() == 12);
  CHECK(cat.festival_return_trophies_required == 6);
  CHECK(cat.opening_heat_event_id == 208);
  CHECK(cat.road_trips[0].id == 1 && cat.road_trips[0].event_set_id == 1 && cat.road_trips[0].reward_credits == 30000 &&
        cat.road_trips[0].reward_xp == 10000);
  CHECK(cat.road_trips[4].id == 2 && cat.road_trips[4].event_set_id == 6 && cat.road_trips[4].reward_credits == 40000 &&
        cat.road_trips[4].reward_xp == 15000);
  CHECK(cat.road_trips[8].id == 3 && cat.road_trips[8].event_set_id == 9 && cat.road_trips[8].reward_credits == 50000 &&
        cat.road_trips[8].reward_xp == 20000);

  // Verify CarBuckets parent/child division enforcement + EventRestrictions enforcement.
  CHECK(cat.is_car_in_division(289, 1));
  CHECK(!cat.is_car_in_division(461, 1));
  CHECK(cat.is_car_in_division(461, 2));

  // Verify Finale 201 is locked at start.
  CHECK(!session.start_championship(201));
  const auto* finale_trigger = [&]() -> const fh2::Fh2EventTriggerDef* {
    for (const auto& e : cat.event_triggers)
      if (e.event_id == 201) return &e;
    return nullptr;
  }();
  CHECK(finale_trigger && finale_trigger->road_trip_event_type == fh2::Fh2RoadTripEventType::kFinale);
  if (finale_trigger) CHECK(!session.destination_event_available(*finale_trigger, nullptr));

  // Kick off Road Trip 1 (Set 1, Castelletto 1).
  const int first_hub = session.first_road_trip_hub_index();
  CHECK(first_hub >= 0);
  CHECK(session.start_road_trip(first_hub));

  // Set 1 division 1 championship (id = 10101): reject wrong-division car 461 and pre-1990 car 289 (EventRestriction).
  fh2::Fh2CarEligibilityInput wrong_div{};
  wrong_div.car_id = 461;
  wrong_div.props.year = 1998;
  std::string err;
  CHECK(!session.start_championship(10101, wrong_div, &err));

  fh2::Fh2CarEligibilityInput too_old{};
  too_old.car_id = 289;
  too_old.props.year = 1969;
  CHECK(!session.start_championship(10101, too_old, &err));

  fh2::Fh2CarEligibilityInput valid_div1{};
  valid_div1.car_id = 289;
  valid_div1.props.year = 1995;

  // Complete all 12 destination sets across all 3 Road Trips.
  int64_t total_rt_credits = 0;
  int total_rt_xp = 0;
  for (size_t i = 0; i < cat.road_trips.size(); ++i) {
    const auto& step = cat.road_trips[i];
    const auto* hub = session.road_trip().active_hub();
    CHECK(hub && hub->id == step.destination_hub_id);
    CHECK(session.road_trip().state().destination_event_set_id == step.event_set_id);

    const traffic::P3 pos{hub->position[0], hub->position[1], hub->position[2]};
    CHECK(session.road_trip().update_convoy(pos));
    const auto* series = session.destination_championship(289);
    CHECK(series && series->destination_event_set_id == step.event_set_id);
    CHECK(session.start_championship(series->id, valid_div1, &err));
    for (size_t s = 0; s < series->stages.size(); ++s) {
      (void)session.complete_championship_stage(1);
      (void)session.advance_championship_stage();
    }
    const auto out = session.finalize_championship();
    CHECK(out.finished && out.won);
    if (i == 3) {
      CHECK(out.completed_road_trip_id == 1 && out.road_trip_bonus_credits == 30000 && out.road_trip_bonus_xp == 10000);
    } else if (i == 7) {
      CHECK(out.completed_road_trip_id == 2 && out.road_trip_bonus_credits == 40000 && out.road_trip_bonus_xp == 15000);
    } else if (i == 11) {
      CHECK(out.completed_road_trip_id == 3 && out.road_trip_bonus_credits == 50000 && out.road_trip_bonus_xp == 20000);
    } else {
      CHECK(out.completed_road_trip_id == 0 && out.road_trip_bonus_credits == 0 && out.road_trip_bonus_xp == 0);
    }
    total_rt_credits += out.road_trip_bonus_credits;
    total_rt_xp += out.road_trip_bonus_xp;
    CHECK(session.road_trip().state().finale_unlocked == (i == 11));
  }
  CHECK(total_rt_credits == 120000 && total_rt_xp == 45000);
  CHECK(session.road_trip().completed_road_trip_ids().size() == 3);
  CHECK(session.road_trip().unlocked_event_sets().size() == 12);
  if (finale_trigger) CHECK(session.destination_event_available(*finale_trigger, nullptr));

  // Verify hub visit counts (each of the 6 hubs visited twice across 12 sets).
  for (const auto& hp : session.road_trip().hub_progress()) CHECK(hp.visit_count == 2);

  // Run and win Horizon Finale (EventId=201) -> unlocks Post-Game + PostFinalEvent.wmv path.
  CHECK(std::string_view(fh2::Fh2OpenWorldSession::kPostFinalEventVideoVpath) ==
        "Media/ui/Videos/Anthem/PostFinalEvent.wmv");
  CHECK(session.start_championship(201, valid_div1, &err));
  (void)session.complete_championship_stage(1);
  const auto fin = session.finalize_championship();
  CHECK(fin.finished && fin.won && fin.is_finale && fin.post_game_unlocked);
  CHECK(session.road_trip().state().finale_won && session.road_trip().state().is_post_game());
  CHECK(session.hud_summary().post_game_unlocked);

  // Post-game free destination set selection (e.g. jump back to Set 6 Saint Martin 1, division 2).
  CHECK(session.road_trip().select_post_game_event_set(6, cat.road_trips));
  CHECK(session.road_trip().state().destination_event_set_id == 6);
  const auto* pg_series = session.destination_championship(461);
  CHECK(pg_series && pg_series->car_bucket_id == 2 && pg_series->destination_event_set_id == 6);
}

std::vector<uint8_t> build_straight_owt_v1(uint32_t count) {
  std::vector<uint8_t> owt;
  auto push_be32 = [&](uint32_t v) {
    owt.push_back(uint8_t(v >> 24));
    owt.push_back(uint8_t(v >> 16));
    owt.push_back(uint8_t(v >> 8));
    owt.push_back(uint8_t(v));
  };
  auto push_bef = [&](float f) {
    uint32_t u = 0;
    std::memcpy(&u, &f, sizeof(u));
    push_be32(u);
  };
  owt.insert(owt.end(), {'O', 'W', 'T', 'M'});
  push_be32(1u);
  push_be32(0u);
  push_be32(0u);
  push_be32(count);
  for (int i = 0; i < 3; ++i) push_be32(0u);
  for (uint32_t i = 0; i < count; ++i) {
    for (float v : {static_cast<float>(i) * 100.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f})
      push_bef(v);
  }
  owt.insert(owt.end(), {'O', 'W', 'T', 'M'});
  push_be32(1u);
  push_be32(0u);
  push_be32(0u);
  return owt;
}

void test_m42_retail_showcases() {
  TempDir dir("m42");
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> guard(db, sqlite3_close);
  const char* sql = R"(
    CREATE TABLE RoadTripLocations(Id INT, Name TEXT, ImagePath TEXT, LocationType INT);
    INSERT INTO RoadTripLocations VALUES(5,'Saint-Martin','SaintMartin',1),(6,'Castelletto','Castelletto',1),(8,'San Giovanni','SanGimignano',1);
    CREATE TABLE RoadTrips(Id INT, Name TEXT, [Order] INT, Credits INT, XP INT);
    INSERT INTO RoadTrips VALUES(1,'RT1',1,30000,10000),(2,'RT2',2,40000,15000),(3,'RT3',3,50000,20000);
    CREATE TABLE DestinationEventSets(Id INT, Name TEXT, DestinationId INT, RoadTripId INT, [Order] INT, TrophiesRequired INT);
    INSERT INTO DestinationEventSets VALUES(1,'Castelletto 1',6,1,1,4),(3,'San Gimignano 1',8,1,2,4),(6,'Saint Martin 1',5,2,1,4),(9,'Castelletto 2',6,3,1,4);
    CREATE TABLE DestinationEvents(Id INT, DestinationEventSetId INT, EventId INT, RoadTripEventType INT, PlayerCarId INT, ImagePath TEXT);
    INSERT INTO DestinationEvents VALUES
      (2,1,561,2,513,''),(19,3,544,2,1494,''),(38,6,92,2,1093,''),(57,9,210,2,1683,'');
    CREATE TABLE Races(EventId INT, TrackId INT, NumLaps INT, RaceModeId INT);
    INSERT INTO Races VALUES(561,911,1,0),(544,904,1,0),(92,578,1,0),(210,902,1,0);
    CREATE TABLE Tracks(Id INT, RouteId INT, RibbonConfiguration INT, Length INT);
    INSERT INTO Tracks VALUES(911,8005,2,7165),(904,8002,2,8454),(578,8001,2,6155),(902,8003,2,5694);
    CREATE TABLE Events(Id INT, Name TEXT, CashPrize INT);
    INSERT INTO Events VALUES(561,'Crop Duster',0),(544,'Attack Helicopter',0),(92,'Horizon Express',0),(210,'Red Arrows',0);
    CREATE TABLE Rewards_EventCars(Id INT, EventId INT, CarId INT, ColorIndex INT, UpgradesFile TEXT, MinFinishPlace INT);
    INSERT INTO Rewards_EventCars VALUES(1,92,1093,1,'',1),(2,561,513,1,'',1),(3,544,1494,1,'',1),(4,210,1683,1,'',1);
    CREATE TABLE Data_Car(Id INT, MediaName TEXT);
    INSERT INTO Data_Car VALUES(513,'DOD_ChargerRT_69'),(1494,'BOW_NemesisEXR_12'),(1093,'CHE_Corvette_60'),(1683,'AST_Vanquish_13');
  )";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_int64 db_size = 0;
  std::unique_ptr<unsigned char, decltype(&sqlite3_free)> bytes(sqlite3_serialize(db, "main", &db_size, 0),
                                                                sqlite3_free);
  auto mem = std::make_shared<shift::vfs::MemoryMount>("m42_mem");
  mem->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes.get(), bytes.get() + db_size));

  const char* airborne = R"(<EventIDtoShowcaseMap>
    <ShowcaseEvent eventid="92" refname="Horizon Express">
      <Names objectfilename="Anim_WBTrain.pgeo" anim_in_race="Anim_WBTrain"/>
      <Opponent LocStringDriverName="IDS_Showcase_Pilot1" LocStringVehicleName="IDS_Showcase_Vehicle1"/>
      <Timing in_race_anim_cross_start_time="2.869" in_race_anim_cross_finish_time="155.775"/>
      <TimingCheckpoints><CheckPoint Time="0.0" SplineDistToNext="215.228" AdditionalRubberBandOffset="0.0"/><CheckPoint Time="155.775" SplineDistToNext="1027.105" AdditionalRubberBandOffset="0.002"/></TimingCheckpoints>
    </ShowcaseEvent>
    <ShowcaseEvent eventid="561" refname="Crop_Duster">
      <Names objectfilename="ANIM_Crop_Duster_Showcase.pgeo" anim_in_race="ANIM_Crop_Duster_Showcase"/>
      <Opponent LocStringDriverName="IDS_Showcase_Pilot2" LocStringVehicleName="IDS_Showcase_Vehicle2"/>
      <Timing in_race_anim_cross_start_time="4.8" in_race_anim_cross_finish_time="180.2"/>
    </ShowcaseEvent>
    <ShowcaseEvent eventid="544" refname="Attack_Helicopter">
      <Names objectfilename="ANIM_Attack_Helicopter_Showcase.pgeo" anim_in_race="ANIM_Attack_Helicopter_Showcase"/>
      <Timing in_race_anim_cross_start_time="3.0" in_race_anim_cross_finish_time="166.33"/>
    </ShowcaseEvent>
    <ShowcaseEvent eventid="210" refname="Red_Arrows">
      <Names objectfilename="Red_Arrows.pgeo" anim_in_race="Red_Arrows"/>
      <Timing in_race_anim_cross_start_time="2.9" in_race_anim_cross_finish_time="125.749"/>
    </ShowcaseEvent>
    <ShowcaseEvent eventid="560" refname="Cargo_Plane"><Names objectfilename="Anim_Cargo_Plane_Showcase.pgeo"/></ShowcaseEvent>
    <ShowcaseEvent eventid="562" refname="Balloon"><Names objectfilename="Anim_Balloon_Showcase.pgeo"/></ShowcaseEvent>
  </EventIDtoShowcaseMap>)";
  mem->add_text("media/tracks/anthem/airborne_challenges.xml", airborne);

  const auto owt = build_straight_owt_v1(12u);
  for (int rid : {8005, 8002, 8001, 8003})
    mem->add_file("media/aiopenworld/anthem/ribbon_00/Route" + std::to_string(rid) + ".owt", owt);

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, dir.path));
  const auto& cat = session.catalog();

  // Only 4 retail showcases loaded; cut 560/562 filtered out; ShowcaseEvent XML & Rewards_EventCars bound.
  CHECK(cat.showcases.size() == 4u);
  CHECK(cat.find_showcase_by_event_id(560) == nullptr && cat.find_showcase_by_event_id(562) == nullptr);
  const auto* s561 = cat.find_showcase_by_event_id(561);
  const auto* s544 = cat.find_showcase_by_event_id(544);
  const auto* s92 = cat.find_showcase_by_event_id(92);
  const auto* s210 = cat.find_showcase_by_event_id(210);
  CHECK(s561 && s561->route_id == 8005 && s561->player_car_id == 513 && s561->player_car_media == "DOD_ChargerRT_69" &&
        s561->reward_car_id == 513 && s561->pgeo_stem == "ANIM_Crop_Duster_Showcase" &&
        std::fabs(s561->duration_s - 175.4) < 1e-2);
  CHECK(s544 && s544->route_id == 8002 && s544->player_car_id == 1494 &&
        s544->player_car_media == "BOW_NemesisEXR_12" && s544->reward_car_id == 1494);
  CHECK(s92 && s92->route_id == 8001 && s92->player_car_id == 1093 && s92->player_car_media == "CHE_Corvette_60" &&
        s92->reward_car_id == 1093 && s92->pilot_name_ids == "IDS_Showcase_Pilot1");
  CHECK(s210 && s210->route_id == 8003 && s210->player_car_id == 1683 && s210->player_car_media == "AST_Vanquish_13" &&
        s210->reward_car_id == 1683);

  // OWT route binding in Fh2ShowcaseDirector.
  fh2::Fh2ShowcaseDirector director;
  CHECK(director.load_from_vfs(vfs, &cat) == 4u);
  CHECK(director.loaded_airborne_xml());
  CHECK(director.start_showcase(561));
  CHECK(director.using_real_recording() && std::fabs(director.duration_sec() - 175.4) < 0.2);

  // Prize cars awarded once on victory for all 4 retail showcases.
  session.opening().mark_completed();
  for (const auto [eid, car_id] :
       std::array<std::pair<int, int64_t>, 4>{{{561, 513}, {544, 1494}, {92, 1093}, {210, 1683}}}) {
    const auto before = session.garage().cars.size();
    const auto paid = session.complete_showcase(eid, true, 40000, 3500);
    CHECK(paid.first > 0 && session.garage().cars.size() == before + 1);
    CHECK(session.garage().cars.back().car_id == car_id && session.garage().cars.back().is_prize);
    CHECK(session.complete_showcase(eid, true, 40000, 3500).first == 0);
  }
}

void test_m43_retail_economy_wristbands_affinity() {
  TempDir dir("m43");
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> guard(db, sqlite3_close);
  const char* sql = R"(
    CREATE TABLE PlayerLevelDef(Id INT, XP INT, MaxGiftCars INT);
    INSERT INTO PlayerLevelDef VALUES(1,0,0),(2,10000,0),(3,20000,0),(4,30000,0),(5,40000,0),(10,90000,0);
    CREATE TABLE Wristbands(Id INT, Level INT, Name TEXT, Credits INT);
    INSERT INTO Wristbands VALUES
      (0,0,'Yellow',0),(1,5,'Green',10000),(2,10,'Blue',25000),(3,20,'Pink',50000),(4,35,'Orange',75000),
      (5,50,'Purple',100000),(6,75,'Red',125000),(7,100,'Turquoise',150000),(8,150,'Bronze',175000),
      (9,250,'Silver',200000),(10,500,'Gold',250000);
    CREATE TABLE AffinityLevelDef(Id INT, XP INT, Discount REAL, BonusCredits INT);
    INSERT INTO AffinityLevelDef VALUES(0,0,0.0,0),(1,2500,0.25,1000),(2,9000,0.5,2000),(3,16000,0.75,4000),(4,24500,1.0,7000);
  )";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_int64 db_size = 0;
  std::unique_ptr<unsigned char, decltype(&sqlite3_free)> bytes(sqlite3_serialize(db, "main", &db_size, 0),
                                                                sqlite3_free);
  auto mem = std::make_shared<shift::vfs::MemoryMount>("m43_mem");
  mem->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes.get(), bytes.get() + db_size));
  mem->add_text("media/gametunablesettings/Economy.xml", R"(<Economy>
    <OfflineXPPerKm Value="900.0"/><minFinishLineXP Value="700.0"/><CreditsPerKm Value="1000.0"/>
    <CreditsPerKmRaceEncounter Value="900.0"/><RaceEncounterXPPerKm Value="900.0"/>
    <BucketListCRScalar Value="1.0"/><BucketListXPScalar Value="1.0"/>
    <Flyer_Credit_Tiers TierA="1000" TierB="5000" TierC="10000"/>
    <FlyerFastTravelDiscountPerFlyer Value="2"/><Road_Discovery_Credit Value="250"/>
    <FastTravelCost Value="10000"/><CreditsBonusPerXPLevel Value="2500"/>
    <DestinationRewardXPAmount Value="2000"/>
  </Economy>)");
  mem->add_text("media/gametunablesettings/FirstTimeCareerAnthem.xml",
                R"(<FirstTimeSettings><InitialCredits Credits="0"/></FirstTimeSettings>)");
  mem->add_text("media/tracks/anthem/ribbon_00/gameobjs.xml", fh2_test::make_canonical_gameobjs_xml());

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, dir.path));
  const auto& eco = session.catalog().economy;

  // Verify Economy.xml + FirstTimeCareerAnthem.xml + 11 Wristbands + AffinityLevelDef.
  CHECK(eco.has_initial_credits && eco.initial_credits == 0);
  CHECK(session.progression().credits() == 0);
  CHECK(eco.destination_reward_xp == 2000 && eco.credits_per_level == 2500 && eco.road_discovery_credit == 250);
  CHECK(eco.fast_travel_cost == 10000 && eco.flyer_fast_travel_discount_pct == 2);
  CHECK(eco.flyer_credit_tiers == (std::array<int, 3>{1000, 5000, 10000}));
  CHECK(session.catalog().wristbands.size() == 11u);
  CHECK(session.catalog().levels.affinity_levels.size() == 5u);

  // Level up from 1 -> 5 (+4 levels = 10,000 CR level-up bonus + Green Wristband 10,000 CR, 0 Wheelspins).
  const auto xp_res = session.progression().add_xp(40000, false);
  CHECK(xp_res.levels_gained == 4 && xp_res.new_level == 5);
  CHECK(xp_res.wheelspins_earned == 0 && session.progression().pending_wheelspins() == 0);
  CHECK(xp_res.level_up_credits == 10000 && xp_res.wristband_upgraded && xp_res.new_wristband_tier == 1 &&
        xp_res.wristband_credits == 10000);
  CHECK(session.progression().credits() == 20000);

  // Manufacturer Affinity: 0 -> level 4 (24,500 XP) pays 1k+2k+4k+7k = 14,000 CR and reaches 100% upgrade discount.
  const auto aff = session.progression().add_make_affinity_xp(12, 25000);
  CHECK(aff.old_level == 0 && aff.new_level == 4 && aff.bonus_credits == 14000 && std::fabs(aff.discount - 1.0) < 1e-6);
  CHECK(session.progression().make_affinity_level(12) == 4 &&
        std::fabs(session.progression().make_affinity_discount(12) - 1.0) < 1e-6);
  CHECK(session.progression().credits() == 34000);

  // Flyer Credit Tiers + Fast Travel 2% per board discount.
  int64_t board_cr = 0;
  CHECK(session.collectibles().smash_board(0, nullptr, &board_cr) && board_cr == 1000);
  CHECK(session.collectibles().smash_board(50, nullptr, &board_cr) && board_cr == 5000);
  CHECK(session.collectibles().smash_board(85, nullptr, &board_cr) && board_cr == 10000);
  CHECK(session.fast_travel_cost_cr() == 10000);
  CHECK(session.collectibles().smash_board(100));
  CHECK(session.fast_travel_cost_cr() == 9800);
}

void test_m44_retail_perks_and_sponsorships() {
  TempDir dir("m44");
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> guard(db, sqlite3_close);
  const char* sql = R"(
    CREATE TABLE RoadTripLocations(Id INT, Name TEXT, ImagePath TEXT, LocationType INT);
    INSERT INTO RoadTripLocations VALUES(6,'Castelletto','Castelletto',1);
    CREATE TABLE DestinationEventSets(Id INT, Name TEXT, DestinationId INT, RoadTripId INT, [Order] INT, TrophiesRequired INT);
    INSERT INTO DestinationEventSets VALUES(1,'Castelletto 1',6,1,1,1);
    CREATE TABLE CarBuckets(Id INT, Name TEXT, ParentBucketId INT);
    INSERT INTO CarBuckets VALUES(1,'Division 1',0);
    CREATE TABLE DestinationEvents(Id INT, DestinationEventSetId INT, EventId INT, RoadTripEventType INT, SponsorshipDealID INT, ImagePath TEXT);
    INSERT INTO DestinationEvents VALUES(1,1,217,0,15,'');
    CREATE TABLE Races(EventId INT, TrackId INT, NumLaps INT, RaceModeId INT);
    INSERT INTO Races VALUES(217,100,1,0);
    CREATE TABLE Tracks(Id INT, RouteId INT, RibbonConfiguration INT, Length INT);
    INSERT INTO Tracks VALUES(100,4251,2,4000);
    CREATE TABLE Events(Id INT, Name TEXT, CashPrize INT);
    INSERT INTO Events VALUES(217,'Doro Cliff',10000);
    CREATE TABLE SponsorshipDeals(Id INT, BucketId INT, Description TEXT, CreditReward INT, IconPath TEXT, ImagePath TEXT, Value TEXT);
    INSERT INTO SponsorshipDeals VALUES
      (15,0,'_&100',5000,'icon','L_MAN_Ford_Logo.tga','08000800040000000E'),
      (40,0,'_&101',100000,'icon','L_MAN_Pagani_Logo.tga','080008000400000022');
    CREATE TABLE Perks(Id INT, SlotId INT, PerkType TEXT, Name TEXT, DisplayName TEXT, Cost INT, Modifier REAL, UnitType TEXT, FractionDigits INT, Description TEXT, LargeIcon TEXT);
    INSERT INTO Perks VALUES
      (5,0,'BribeRide','Bribe Ride','_&1',10,2,'None',0,'_&2',''),(8,1,'Modifier','Hot Lapper','_&1',5,10,'Percentage',0,'_&2',''),
      (9,2,'Modifier','Et tu, Brute?','_&1',3,25,'Percentage',0,'_&2',''),(12,3,'Modifier','Discount Parts','_&1',5,10,'Percentage',0,'_&2',''),
      (1,4,'Modifier','Fast Travel Anywhere','_&1',10,0,'None',0,'_&2',''),(10,5,'Modifier','Clubbed Up','_&1',5,10,'Percentage',0,'_&2',''),
      (11,6,'Modifier','Profit Share','_&1',3,25,'Percentage',0,'_&2',''),(4,7,'Modifier','Bounty Hunter','_&1',1,0,'None',0,'_&2',''),
      (14,8,'Modifier','Eagle Eyes','_&1',3,50,'Percentage',0,'_&2',''),(7,9,'Modifier','Bargain Hunter','_&1',5,10,'Percentage',0,'_&2',''),
      (3,10,'ImmuneSystem','Immune System','_&1',3,15,'Seconds_Time_Long',0,'_&2',''),(2,11,'GhostKing','Ghost King','_&1',1,2,'Seconds_Time_Long',0,'_&2',''),
      (0,12,'Modifier','Chameleon','_&1',1,25,'Percentage',0,'_&2',''),(13,13,'Modifier','Sell-out','_&1',1,25,'Percentage',0,'_&2',''),
      (6,14,'Modifier','Hard Core','_&1',3,25,'Percentage',0,'_&2',''),(22,15,'Modifier','Hang On','_&1',5,1,'Seconds_Time_Long',1,'_&2',''),
      (15,16,'Modifier','Challenger','_&1',3,5,'Percentage',0,'_&2',''),(20,17,'Modifier','Its Not Easy Being Clean','_&1',1,25,'Percentage',0,'_&2',''),
      (18,18,'Modifier','Drift Star','_&1',3,10,'Percentage',0,'_&2',''),(17,19,'Modifier','Most Wanted','_&1',5,25,'Percentage',0,'_&2',''),
      (24,20,'Modifier','Skill Legend','_&1',10,6,'None',0,'_&2',''),(23,21,'Modifier','Skill Shortcut','_&1',5,0.2,'None',1,'_&2',''),
      (21,22,'Modifier','Life in the Fast Lane','_&1',3,10,'Percentage',0,'_&2',''),(19,23,'Modifier','Risk Taker','_&1',5,10,'Percentage',0,'_&2',''),
      (16,24,'Modifier','Show Off','_&1',10,25,'Percentage',0,'_&2','');
  )";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_int64 db_size = 0;
  std::unique_ptr<unsigned char, decltype(&sqlite3_free)> bytes(sqlite3_serialize(db, "main", &db_size, 0),
                                                                sqlite3_free);
  auto mem = std::make_shared<shift::vfs::MemoryMount>("m44_mem");
  mem->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes.get(), bytes.get() + db_size));
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, dir.path));
  const auto& cat = session.catalog();

  // All 25 retail Perks classify cleanly with 0 kNone effects despite _& loc-hash Descriptions.
  CHECK(cat.perks.size() == 25u);
  for (const auto& p : cat.perks) CHECK(p.effect != fh2::Fh2PerkEffect::kNone);
  session.progression().perks().set_unlocked_mask((1u << 25) - 1u);
  CHECK(session.progression().perks().fast_travel_anywhere());
  CHECK(session.progression().perks().upgrade_discount_pct() == 10);
  CHECK(session.progression().perks().autoshow_discount_pct() == 10);
  CHECK(std::fabs(session.progression().perks().wristband_bonus_multiplier() - 1.25) < 1e-6);
  CHECK(std::fabs(session.progression().perks().sponsor_bonus_multiplier() - 1.25) < 1e-6);
  CHECK(session.progression().perks().grid_position_boost() == 2);
  CHECK(std::fabs(session.progression().perks().skill_chain_grace_sec() - 1.0) < 1e-6);
  CHECK(std::fabs(session.progression().perks().skill_chain_multiplier_bonus() - 1.0) < 1e-6);

  // SponsorshipDeals decode bit 3 + kMake (Ford=14, Pagani=34) and bind to DestinationEvents.
  const auto* ford = cat.find_sponsorship_deal(15);
  const auto* pagani = cat.find_sponsorship_deal(40);
  CHECK(ford && ford->reward_credits == 5000 && ford->restrictions.make == 14u);
  CHECK(pagani && pagani->reward_credits == 100000 && pagani->restrictions.make == 34u);

  // Wrong manufacturer does not complete sponsor deal; matching Ford pays 5000 * 1.25 (Sell-out) = 6250 once.
  shift::data::CarProperties chevy{};
  chevy.make = 9u;
  shift::data::CarProperties ford_car{};
  ford_car.make = 14u;
  CHECK(session.progression().try_complete_event_sponsor(217, *ford, chevy) == 0);
  CHECK(!session.progression().is_event_sponsor_complete(217));

  CHECK(session.start_championship(10101));
  const auto payout = session.complete_championship_stage(1, {}, 0, 0, &ford_car);
  CHECK(payout.sponsor_credits == 6250);
  CHECK(session.progression().is_event_sponsor_complete(217));
  CHECK(session.progression().try_complete_event_sponsor(217, *ford, ford_car) == 0);
}

void test_m45_retail_barn_finds() {
  TempDir dir("m45_barns");
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> guard(db, sqlite3_close);
  const char* sql = R"(
    CREATE TABLE Data_Car(Id INT, MediaName TEXT);
    INSERT INTO Data_Car VALUES
      (358,'FER_GTO_84'),(637,'LAM_MiuraP400_67'),(1485,'JAG_XK120_54'),(1524,'MAS_Tipo61_60'),
      (1578,'FER_250GTLusso_63'),(2049,'JEE_WillysMB_45'),(2151,'VW_Type2_63'),(2161,'ALF_GiuliaTZ2_65'),
      (51529,'FOR_Capri_74'),(51536,'REN_AlpineA110_73');
    CREATE TABLE BarnfindCars(Ordinal INT);
    INSERT INTO BarnfindCars VALUES(358),(637),(1485),(1524),(1578),(2049),(2151),(2161),(51529),(51536);
  )";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_int64 db_size = 0;
  std::unique_ptr<unsigned char, decltype(&sqlite3_free)> bytes(sqlite3_serialize(db, "main", &db_size, 0),
                                                                sqlite3_free);
  auto mem = std::make_shared<shift::vfs::MemoryMount>("m45_barns_mem");
  mem->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes.get(), bytes.get() + db_size));
  mem->add_text("media/gametunablesettings/GlobalRegistry.xml", R"(<Registry>
    <Value id="Activities/BarnFinds/MinSpeedBeforeSpawn" type="float" value="8.940800"/>
    <Value id="Activities/BarnFinds/MinDistanceBeforeNextSpawn" type="float" value="48280.32"/>
  </Registry>)");
  mem->add_text("media/tracks/anthem/ribbon_00/gameobjs.xml", R"(<GameObjs>
    <Obj0 GameplayID="BARN_FIND_56_N66_OPEN"><Pos x="5610.0" y="95.0" z="-6620.0"/></Obj0>
    <Obj1 GameplayID="BARN_FIND_89_N59_OPEN"><Pos x="8910.0" y="110.0" z="-5920.0"/></Obj1>
  </GameObjs>)");
  mem->add_text("media/gamemodes/anthem/barnfinds.xml", R"(<ActivityManager>
    <Activity type="ActivityBarnFind" name="BARN_FIND_01">
      <StateGroup id="BARN_FIND_01"><State id="Outro"><Behaviour id="CShowMovieScreen" filename="GAME:\Media\UI\Videos\Anthem\Barn_Find_01.wmv"/></State></StateGroup>
      <HintRegion x_offset="-123" y_offset="89" angle="0" x_radius="445" y_radius="445"/>
      <DoorInfo open_id="BARN_FIND_56_N66_OPEN" closed_id="BARN_FIND_56_N66_CLOSED"/>
      <TriggerZone object="BARN_FIND_56_N66_OPEN" radius="10" maxMPH="50"/>
      <DistanceDriven distanceMin="5" distanceMax="10" threshold="10"/><UnlockCar id="637"/>
    </Activity>
    <Activity type="ActivityBarnFind" name="BARN_FIND_02">
      <HintRegion x_offset="-123" y_offset="89" angle="0" x_radius="445" y_radius="445"/>
      <DoorInfo open_id="BARN_FIND_89_N59_OPEN" closed_id="BARN_FIND_89_N59_CLOSED"/>
      <TriggerZone object="BARN_FIND_89_N59_OPEN" radius="10" maxMPH="50"/>
      <DistanceDriven distanceMin="5" distanceMax="10" threshold="10"/><UnlockCar id="1578"/>
    </Activity>
  </ActivityManager>)");

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, dir.path));
  const auto& cat = session.catalog();
  CHECK(cat.barn_finds.size() == 10u);
  CHECK(cat.barn_finds[0].car_id == 637 && cat.barn_finds[0].car_media == "LAM_MiuraP400_67");
  CHECK(cat.barn_finds[1].car_id == 1578 && cat.barn_finds[1].car_media == "FER_250GTLusso_63");
  CHECK(std::fabs(cat.barn_finds[0].position[0] - 5610.0) < 1e-3 &&
        std::fabs(cat.barn_finds[0].rumour_center[0] - 5487.0) < 1e-3);
  CHECK(std::fabs(cat.barn_finds[0].restore_distance_m - 16093.44) < 1.0);
  CHECK(cat.barn_finds[0].fmv_vpath == "Media/UI/Videos/Anthem/Barn_Find_01.wmv");
  for (const auto& b : cat.barn_finds) CHECK(b.car_id != 7001 && b.car_id != 7002);

  auto& col = session.collectibles();
  CHECK(col.trigger_barn_pending(0));
  (void)col.step(1.0, 1.0, 0.0, 0.0, {5.0, 0.0, 0.0}, 6.0, 6.0);
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kPending);
  (void)col.step(1.0, 2.0, 5.0, 0.0, {15.0, 0.0, 0.0}, 10.0, 10.0);
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kRumour);
  (void)col.step(1.0, 3.0, 5600.0, -6620.0, {5610.0, 95.0, -6620.0}, 35.0, 10.0);
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kRumour);
  (void)col.step(1.0, 4.0, 5605.0, -6620.0, {5610.0, 95.0, -6620.0}, 12.0, 5.0);
  CHECK(col.barn_state(0) == fh2::Fh2BarnState::kFound);
  CHECK(col.advance_barn_restoration(0, 17000.0) && col.collect_barn(0, &session.garage()));
  CHECK(session.garage().cars.back().car_id == 637);
}

void test_m45_retail_bucket_list() {
  TempDir dir("m45_bucket");
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> guard(db, sqlite3_close);
  const char* sql = R"(
    CREATE TABLE Data_Car(Id INT, MediaName TEXT);
    INSERT INTO Data_Car VALUES
      (1534,'LAN_DeltaS4_86'),(1108,'FOR_RS200Evolution_87'),(1260,'LEX_LFA_10'),
      (1433,'RUF_Rt12S_11'),(1032,'ALF_8C_08');
  )";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_int64 db_size = 0;
  std::unique_ptr<unsigned char, decltype(&sqlite3_free)> bytes(sqlite3_serialize(db, "main", &db_size, 0),
                                                                sqlite3_free);
  auto mem = std::make_shared<shift::vfs::MemoryMount>("m45_bucket_mem");
  mem->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes.get(), bytes.get() + db_size));
  mem->add_text("media/tracks/anthem/ribbon_00/gameobjs.xml", R"(<GameObjs>
    <Obj0 GameplayID="SPEEDCAMERA_014_A"><Pos x="2100.0" y="50.0" z="-3100.0"/></Obj0>
    <Obj1 GameplayID="SPEEDCAMERA_014_B"><Pos x="2120.0" y="50.0" z="-3100.0"/></Obj1>
    <Obj2 GameplayID="SPEEDCAMERAZONE_005_1"><Pos x="4000.0" y="40.0" z="-4000.0"/></Obj2>
    <Obj3 GameplayID="SPEEDCAMERAZONE_005_2"><Pos x="4400.0" y="40.0" z="-4000.0"/></Obj3>
  </GameObjs>)");
  mem->add_text("media/tracks/anthem/ribbon_00/bucket_challenges_startend_locations.xml",
                R"(<TrackRoute><NamedTransforms>
    <NamedTransform name="bucket_list_slot_62_start1"><Transform pos.x="3100.0" pos.y="130.0" pos.z="-6200.0" facing.x="0" facing.z="1"/></NamedTransform>
    <NamedTransform name="bucket_list_slot_50_start1"><Transform pos.x="1900.0" pos.y="50.0" pos.z="-3000.0" facing.x="1" facing.z="0"/></NamedTransform>
    <NamedTransform name="bucket_list_slot_45_start1"><Transform pos.x="6200.0" pos.y="107.0" pos.z="-21700.0" facing.x="0" facing.z="1"/></NamedTransform>
    <NamedTransform name="bucket_list_slot_35_start1"><Transform pos.x="-1700.0" pos.y="5.0" pos.z="-6600.0" facing.x="0" facing.z="1"/></NamedTransform>
    <NamedTransform name="bucket_list_slot_47_start1"><Transform pos.x="3800.0" pos.y="40.0" pos.z="-4000.0" facing.x="1" facing.z="0"/></NamedTransform>
  </NamedTransforms></TrackRoute>)");
  mem->add_text("media/gamemodes/anthem/bucketlist_activations.xml", R"(<ActivityManager>
    <Activity type="ActivityBucketlistActivation" name="bl62"><TriggerZone object="bl62" radius="15" maxMPH="150"/><BucketList activity="destination10"/><DiscoveryZone radius="50"/></Activity>
    <Activity type="ActivityBucketlistActivation" name="bl50"><TriggerZone object="bl50" radius="15" maxMPH="150"/><BucketList activity="speedstunt22"/><DiscoveryZone radius="50"/></Activity>
  </ActivityManager>)");
  mem->add_text("media/gamemodes/anthem/mission_destinations.xml",
                R"(<ActivityManager><Activity type="ActivityDestination" name="destination10">
    <Mission id="10" difficulty="1" description="IDS_BucketlistChallenge_10" slotID="62"><Car carID="1534"/></Mission>
    <Destination x="3547.57" y="138.82" z="-6637.87"/><TimeLimit value="46"/>
  </Activity></ActivityManager>)");
  mem->add_text("media/gamemodes/anthem/mission_speedstunts.xml",
                R"(<ActivityManager><Activity type="ActivitySpeedStunt" name="speedstunt22">
    <Mission id="22" difficulty="1" description="IDS_BucketlistChallenge_22" slotID="50"><Car carID="1108"/></Mission>
    <SpeedTrap name="SPEEDCAMERA_014"/><Speed value="100"/><Time value="180"/>
  </Activity></ActivityManager>)");
  mem->add_text("media/gamemodes/anthem/mission_prstunts.xml",
                R"(<ActivityManager><Activity type="ActivityPRStunt" name="prstunt27">
    <Mission id="27" difficulty="2" description="IDS_BucketlistChallenge_27" slotID="45"><Car carID="1260"/></Mission>
    <Destination x="6252.88" y="107.68" z="-21785.11"/><Popularity value="30000"/><TimeLimit value="150"/>
  </Activity></ActivityManager>)");
  mem->add_text("media/gamemodes/anthem/mission_skillmastery.xml",
                R"(<ActivityManager><Activity type="ActivitySkillMastery" name="skillmastery21">
    <Mission id="21" difficulty="1" description="IDS_BucketlistChallenge_21" slotID="35"><Car carID="1433"/></Mission>
    <Destination x="-1830.12" y="4.2" z="-6653.86"/><Target amount="6" skill="8" rank="3"/><TimeLimit value="180"/>
  </Activity></ActivityManager>)");
  mem->add_text("media/gamemodes/anthem/mission_speedzones.xml",
                R"(<ActivityManager><Activity type="ActivitySpeedZone" name="speedzone09">
    <Mission id="9" difficulty="1" description="IDS_BucketlistChallenge_09" slotID="47"><Car carID="1032"/></Mission>
    <SpeedZone name="SPEEDCAMERAZONE_005"/><Speed value="130"/><Time value="140"/>
  </Activity></ActivityManager>)");

  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, dir.path));
  const auto& cat = session.catalog();
  CHECK(cat.bucket_lists.size() == 5u);
  const auto* bl10 = cat.find_bucket_list(10);
  const auto* bl22 = cat.find_bucket_list(22);
  const auto* bl27 = cat.find_bucket_list(27);
  const auto* bl21 = cat.find_bucket_list(21);
  const auto* bl9 = cat.find_bucket_list(9);
  CHECK(bl10 && bl10->slot_id == 62 && bl10->hero_car_id == 1534 && bl10->hero_car_media == "LAN_DeltaS4_86");
  CHECK(bl10 && std::fabs(bl10->start_pos[0] - 3100.0) < 1e-3 && std::fabs(bl10->end_pos[0] - 3547.57) < 1e-2);
  CHECK(bl22 && bl22->slot_id == 50 && bl22->hero_car_media == "FOR_RS200Evolution_87" &&
        std::fabs(bl22->end_pos[0] - 2110.0) < 1e-2 && std::fabs(bl22->target_value - 100.0) < 1e-3);
  CHECK(bl27 && bl27->slot_id == 45 && bl27->objective == fh2::Fh2BucketListObjective::kSkillScore &&
        std::fabs(bl27->target_value - 30000.0) < 1e-3);
  CHECK(bl21 && bl21->slot_id == 35 && bl21->objective == fh2::Fh2BucketListObjective::kNearMiss &&
        std::fabs(bl21->target_value - 6.0) < 1e-3);
  CHECK(bl9 && bl9->slot_id == 47 && bl9->objective == fh2::Fh2BucketListObjective::kSpeed &&
        std::fabs(bl9->end_pos[0] - 4200.0) < 1e-2 && std::fabs(bl9->target_value - 130.0) < 1e-3);
}

}  // namespace

int main() {
  test_m41_road_trips_divisions_heats_finale_postgame();
  test_m42_retail_showcases();
  test_m43_retail_economy_wristbands_affinity();
  test_m44_retail_perks_and_sponsorships();
  test_m45_retail_barn_finds();
  test_m45_retail_bucket_list();
  if (g_failed == 0) std::printf("PASS: fh2_m4_career_tests\n");
  return g_failed == 0 ? 0 : 1;
}
