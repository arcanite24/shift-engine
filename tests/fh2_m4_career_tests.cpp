#include <sqlite3.h>

#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "games/fh2/fh2_session.h"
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

}  // namespace

int main() {
  test_m41_road_trips_divisions_heats_finale_postgame();
  if (g_failed == 0) std::printf("PASS: fh2_m4_career_tests\n");
  return g_failed == 0 ? 0 : 1;
}
