// Wave 5 Slice 3: Sisteron Citadel Circuit Championship, TrackRoute411 8-car grid,
// RaceDirector Lap-1 pre-start monotonicity, 4-stage podium/CR/XP payouts, and save continuity.
#include <sqlite3.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "drive/from_physics.h"
#include "drive/vehicle.h"
#include "fh2_opening_fixture.h"
#include "fh2_test_fixtures.h"
#include "games/fh2/fh2_road_trip.h"
#include "games/fh2/fh2_save.h"
#include "games/fh2/fh2_session.h"
#include "race/event.h"
#include "race/owt.h"
#include "race/race_director.h"
#include "race/racing_line_provider.h"
#include "race/route.h"
#include "race/route_grid_builder.h"
#include "race/session.h"
#include "shift/vfs/vfs.h"

namespace {

namespace fh2 = shift::games::fh2;
namespace fs = std::filesystem;
int g_failures = 0;

void check(bool condition, const char* expression, int line) {
  if (condition) return;
  std::cerr << "FAIL line " << line << ": " << expression << '\n';
  ++g_failures;
}

#define CHECK(expression) check(static_cast<bool>(expression), #expression, __LINE__)

struct TempDir {
  fs::path path;
  explicit TempDir(const char* tag) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    path = fs::temp_directory_path() / ("shift_fh2_slice3_" + std::string(tag) + std::to_string(stamp));
    CHECK(fs::create_directory(path));
  }
  ~TempDir() {
    std::error_code error;
    fs::remove_all(path, error);
  }
};

void push_be32(std::vector<uint8_t>& buf, uint32_t v) {
  buf.push_back(uint8_t((v >> 24) & 0xFFu));
  buf.push_back(uint8_t((v >> 16) & 0xFFu));
  buf.push_back(uint8_t((v >> 8) & 0xFFu));
  buf.push_back(uint8_t(v & 0xFFu));
}

void push_bef(std::vector<uint8_t>& buf, float f) {
  uint32_t u = 0;
  std::memcpy(&u, &f, 4);
  push_be32(buf, u);
}

// Builds a valid OWTM v1 circular track centered at (0, 0) with radius R meters.
race::AiLineFile make_oval_ai_line(double radius_m, size_t npts) {
  race::AiLineFile line{};
  line.version = 1;
  line.closed = true;
  line.points.reserve(npts);
  constexpr double kTwoPi = 6.28318530717958647692;
  for (size_t i = 0; i < npts; ++i) {
    const double th = (kTwoPi * double(i)) / double(npts);
    const double x = radius_m * std::sin(th);
    const double z = radius_m * std::cos(th);
    // Outward radial left vector with 8m half-width.
    const double lx = -8.0 * std::sin(th);
    const double lz = -8.0 * std::cos(th);
    race::AiLinePoint pt{};
    pt.x = float(x);
    pt.y = 0.0f;
    pt.z = float(z);
    pt.lx = float(lx);
    pt.ly = 0.0f;
    pt.lz = float(lz);
    pt.offset = 0.0f;
    line.points.push_back(pt);
  }
  return line;
}

std::vector<uint8_t> serialize_owt_v1(const race::AiLineFile& line) {
  std::vector<uint8_t> b;
  b.reserve(32u + line.points.size() * 48u + 16u);
  b.insert(b.end(), {'O', 'W', 'T', 'M'});
  push_be32(b, 1u);
  push_be32(b, 0u);
  push_be32(b, 0u);
  push_be32(b, uint32_t(line.points.size()));
  push_be32(b, line.closed ? 1u : 0u);
  push_be32(b, 0u);
  push_be32(b, 0u);
  for (const auto& pt : line.points) {
    push_bef(b, pt.x);
    push_bef(b, pt.y);
    push_bef(b, pt.z);
    push_bef(b, 0.0f);
    push_bef(b, pt.lx);
    push_bef(b, pt.ly);
    push_bef(b, pt.lz);
    push_bef(b, 0.0f);
    push_bef(b, pt.offset);
    push_bef(b, 0.0f);
    push_bef(b, 0.0f);
    push_bef(b, 0.0f);
  }
  b.insert(b.end(), {'O', 'W', 'T', 'M'});
  push_be32(b, 1u);
  push_be32(b, 0u);
  push_be32(b, 0u);
  return b;
}

void test_citadel_championship_def_and_retail_owt_loading() {
  const auto def = fh2_test::citadel_championship_fixture();
  CHECK(def.stages.size() == 4u);
  CHECK(def.stages[0].name == "Citadel Circuit");
  CHECK(def.stages[0].route_id == 411);
  CHECK(def.stages[0].laps == 3);
  CHECK(fh2::parse_race_type(def.stages[0].race_type) == fh2::Fh2RaceType::kCircuit);

  const auto line = make_oval_ai_line(260.0, 96u);
  const auto bytes = serialize_owt_v1(line);
  auto mem = std::make_shared<shift::vfs::MemoryMount>("slice3_test");
  mem->add_file("media/aiopenworld/anthem/ribbon_00/Route411.owt", bytes);
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);

  fh2::Fh2ChampionshipSession champ;
  fh2::Fh2CarEligibilityInput car{};
  car.pi = 956;
  car.class_id = 6;
  CHECK(champ.start(def, nullptr, car, &vfs, nullptr));
  CHECK(champ.has_owt_route());
  CHECK(champ.active_owt().closed);
  CHECK(champ.active_owt().points.size() == 96u);
}

void test_championship_divisions_and_retail_rivals() {
  sqlite3* db = nullptr;
  const int open_result = sqlite3_open(":memory:", &db);
  std::unique_ptr<sqlite3, decltype(&sqlite3_close)> database(db, sqlite3_close);
  CHECK(open_result == SQLITE_OK);
  if (open_result != SQLITE_OK) return;
  const char* sql = R"(
    CREATE TABLE CarBuckets(Id INT, Name TEXT, ParentBucketId INT);
    INSERT INTO CarBuckets VALUES(1,'Division A',0),(2,'Division B',0),(3,'Subclass',1);
    CREATE TABLE Data_Car_Buckets(CarId INTEGER, CarBucket INTEGER);
    INSERT INTO Data_Car_Buckets VALUES(2001,3),(2002,2),(2003,999);
    CREATE TABLE AIPlayers(Id INT, Name TEXT, IsFreeRoam INT);
    INSERT INTO AIPlayers VALUES(1,'Story Driver',0),(2,'_&1234',1),(3,'Other Rival',1),(4,'_&99',1);
  )";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_int64 size = 0;
  const auto bytes =
      std::unique_ptr<unsigned char, decltype(&sqlite3_free)>(sqlite3_serialize(db, "main", &size, 0), sqlite3_free);
  CHECK(bytes && size > 0);
  if (!bytes || size <= 0) return;
  auto mem = std::make_shared<shift::vfs::MemoryMount>("championship_data");
  mem->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes.get(), bytes.get() + size));
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  fh2::Fh2Catalog cat;
  CHECK(cat.load_from_vfs(vfs));
  CHECK(cat.car_buckets.size() == 3);
  CHECK(std::ranges::count_if(cat.car_buckets, &fh2::Fh2CarBucketDef::is_division) == 2);
  CHECK(cat.find_car_division(2001) == cat.find_bucket(1));
  CHECK(cat.find_car_division(2002) == cat.find_bucket(2));
  CHECK(cat.find_car_division(2003) == nullptr);
  CHECK(cat.find_car_division(2004) == nullptr);

  const auto names = race::load_freeroam_ai_player_names(
      db, [](const std::string& raw) { return raw == "_&1234" ? "Localized Rival" : raw; });
  CHECK((names == std::vector<std::string>{"Localized Rival", "Other Rival"}));
  fh2::Fh2ChampionshipSession champ;
  CHECK(champ.start(fh2_test::citadel_championship_fixture(), nullptr, {}));
  champ.set_rival_names(names);
  CHECK(champ.rival_name(1) == "Localized Rival");
  CHECK(champ.rival_name(2) == "Other Rival");
  (void)champ.complete_current_stage(8, {2, 1, 3, 4, 5, 6, 7});
  CHECK(champ.standings().front().driver_name == "Other Rival");
  (void)champ.complete_current_stage(8, {7, 6, 5, 4, 3, 2, 1});
  CHECK(champ.rival_name(1) == "Localized Rival");
  for (const auto& row : champ.standings())
    if (row.racer_index == 1) CHECK(row.last_race_place == 7);
}

void test_authored_route_anchor() {
  race::Route route{0, {{"start_location_00", 100.0}, {"finish_line", 200.0}}};
  race::AiLineFile sprint{};
  for (float x : {0.0f, 50.0f, 100.0f, 150.0f, 200.0f, 250.0f, 300.0f}) sprint.points.push_back({x});
  auto circuit = sprint;
  circuit.closed = true;
  race::align_racing_line_to_route(route, circuit);
  CHECK(circuit.points.size() == 7 && circuit.points[0].x == 200.0f && circuit.points[1].x == 250.0f);
  race::align_racing_line_to_route(route, sprint);
  CHECK(sprint.points.size() == 5 && sprint.points.front().x == 50.0f && sprint.points.back().x == 250.0f);
}

void test_route_grid_builder_and_start_line() {
  constexpr const char* kRouteXml = R"(
<TrackRoute>
  <NamedTransforms>
    <NamedTransform name='start_location_00' width='4.0'>
      <Transform pos.x='-4170.19' pos.y='71.51' pos.z='-1742.39' facing.x='4.0' facing.y='0.0' facing.z='0.06'/>
    </NamedTransform>
    <NamedTransform name='start_location_01' width='4.0'>
      <Transform pos.x='-4180.27' pos.y='70.98' pos.z='-1737.53' facing.x='4.0' facing.y='0.0' facing.z='0.06'/>
    </NamedTransform>
    <NamedTransform name='start_location_02' width='4.0'>
      <Transform pos.x='-4190.19' pos.y='69.81' pos.z='-1742.70' facing.x='4.0' facing.y='0.0' facing.z='0.06'/>
    </NamedTransform>
    <NamedTransform name='start_location_03' width='4.0'>
      <Transform pos.x='-4200.27' pos.y='69.06' pos.z='-1737.84' facing.x='4.0' facing.y='0.0' facing.z='0.06'/>
    </NamedTransform>
    <NamedTransform name='start_location_04' width='4.0'>
      <Transform pos.x='-4209.36' pos.y='67.73' pos.z='-1743.58' facing.x='3.96' facing.y='0.0' facing.z='0.57'/>
    </NamedTransform>
    <NamedTransform name='start_location_05' width='4.0'>
      <Transform pos.x='-4219.97' pos.y='66.58' pos.z='-1740.03' facing.x='3.96' facing.y='0.0' facing.z='0.57'/>
    </NamedTransform>
    <NamedTransform name='start_location_06' width='4.0'>
      <Transform pos.x='-4228.81' pos.y='65.16' pos.z='-1747.18' facing.x='3.92' facing.y='0.0' facing.z='0.77'/>
    </NamedTransform>
    <NamedTransform name='start_location_07' width='4.0'>
      <Transform pos.x='-4239.59' pos.y='64.32' pos.z='-1744.19' facing.x='3.92' facing.y='0.0' facing.z='0.77'/>
    </NamedTransform>
    <NamedTransform name='finish_line' width='2.5'>
      <Transform pos.x='-4156.83' pos.y='72.80' pos.z='-1739.65' facing.x='3.99' facing.y='0.0' facing.z='-0.15'/>
    </NamedTransform>
  </NamedTransforms>
</TrackRoute>
)";
  race::Route route{};
  auto mem = std::make_shared<shift::vfs::MemoryMount>("authored_grid");
  mem->add_file("media/tracks/Anthem/Ribbon_00/TrackRoute411.xml",
                std::vector<uint8_t>(kRouteXml, kRouteXml + std::strlen(kRouteXml)));
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  CHECK(race::load_route(vfs, 411, route, "Anthem", "Ribbon_00"));
  CHECK(route.slots().size() == 8u);

  const auto grid = race::build_grid_from_route_slots(route, 8u, 7u);
  CHECK(grid.size() == 8u);
  // Keep each car's authored longitudinal position, including the player's P8 slot.
  const auto slots = route.slots();
  for (size_t place = 0; place < grid.size(); ++place) {
    const auto& pose = grid[(place + 1u) % grid.size()];
    const double shift = (pose.x - slots[place]->x) * std::sin(pose.heading_rad) +
                         (pose.z - slots[place]->z) * std::cos(pose.heading_rad);
    CHECK(std::fabs(shift) < 1e-6);
  }
  CHECK(grid[0].heading_rad == grid[7].heading_rad);
  CHECK(grid[0].heading_rad < grid[1].heading_rad);
  for (size_t place = 0; place < 7u; ++place) {
    const auto& a = grid[place + 1u];
    const auto& b = grid[(place + 2u) % grid.size()];
    const double stagger = (a.x - b.x) * std::sin(a.heading_rad) + (a.z - b.z) * std::cos(a.heading_rad);
    const double lateral = (a.x - b.x) * std::cos(a.heading_rad) - (a.z - b.z) * std::sin(a.heading_rad);
    CHECK(stagger >= 7.0 && stagger <= 12.0);
    CHECK(std::fabs(lateral) >= 3.0);
  }
  race::Route short_grid_route = route;
  short_grid_route.transforms.resize(6u);
  const auto extended_grid = race::build_grid_from_route_slots(short_grid_route, 8u, 7u);
  CHECK(std::fabs(std::hypot(extended_grid[0].x - extended_grid[6].x, extended_grid[0].z - extended_grid[6].z) - 18.0) <
        0.01);

  std::array<double, 2> lpos{}, ldir{};
  CHECK(race::extract_route_start_line(route, lpos, ldir));
  CHECK(std::fabs(lpos[0] - (-4156.83)) < 0.05);
  CHECK(ldir[0] > 0.95);
  race::CheckpointGate goal{};
  goal.dir_x = -1.0;
  race::align_finish_checkpoint(route, goal);
  CHECK(goal.x == lpos[0] && goal.z == lpos[1]);
  CHECK(goal.dir_x < 0.0);
  CHECK(race::crossed_start_line_forward(lpos, ldir, {-4160.0, -1739.5}, {-4153.0, -1739.5}, 24.0));
  CHECK(!race::crossed_start_line_forward(lpos, ldir, {-4170.0, -1739.5}, {-4160.0, -1739.5}, 24.0));
  CHECK(!race::crossed_start_line_forward(lpos, ldir, {-4153.0, -1739.5}, {-4160.0, -1739.5}, 24.0));
  CHECK(!race::crossed_start_line_forward(lpos, ldir, {-4160.0, -1700.0}, {-4153.0, -1700.0}, 24.0));
  race::AiLineFile line{};
  race::AiLinePoint center{};
  center.x = -4210.0f;
  center.z = -1741.7f;
  center.lz = 8.0f;
  line.points.push_back(center);
  CHECK(race::grid_lane_bias(grid[3], line) < 0.0);
  CHECK(race::grid_lane_bias(grid[4], line) > 0.0);

  // A narrow launch corridor with canted slot facings and insufficient authored P7/P8 clearance.
  auto straight_route = route;
  for (size_t place = 0; place < 8u; ++place) {
    auto& slot = straight_route.transforms[place];
    const double side = place % 2u == 0u ? -1.0 : 1.0;
    slot.x = side * (place < 6u ? 3.4 : 0.5);
    slot.z = -7.5 * double(place);
    slot.fx = -0.6;
    slot.fz = 1.0;
  }
  const auto centred_grid = race::build_grid_from_route_slots(straight_route, 8u, 7u);
  CHECK(centred_grid.size() == 8u);
  for (size_t place = 0; place < centred_grid.size(); ++place) {
    const auto& car = centred_grid[(place + 1u) % centred_grid.size()];
    const double side = place % 2u == 0u ? -1.0 : 1.0;
    CHECK(std::fabs(car.x - side * (place < 6u ? 2.0 : 1.5)) < 1e-6);
    CHECK(std::fabs(car.heading_rad) < 1e-6);
    CHECK(std::fabs(car.z + 7.5 * double(place)) < 1e-6);
    CHECK(std::fabs(car.x) + 1.0 < 3.2);
    for (size_t other = 0; other < place; ++other) {
      const auto& rival = centred_grid[(other + 1u) % centred_grid.size()];
      CHECK(std::fabs(car.x - rival.x) >= 2.0 || std::fabs(car.z - rival.z) >= 4.8);
    }
  }
}

int test_race_director_pre_start_grid_ordering_and_3lap_finish() {
  const auto line = make_oval_ai_line(260.0, 120u);
  race::OwtRacingLineProvider provider(line);
  race::RaceDirector dir;
  race::RaceRulesConfig rules{};
  rules.mode = race::RaceModeKind::kCircuitRace;
  rules.total_laps = 3u;
  dir.configure(provider, rules, 8u);
  dir.set_checkpoint_gates(
      race::RaceDirector::build_checkpoint_gates_from_spline(provider.ai_line().points, 250.0, 16.0, true));

  // Place 8 cars behind start/finish: car 1 at pole (-10m), ..., car 0 (player) at P8 (-80m).
  drive::CarParams params{};
  std::vector<std::unique_ptr<drive::Vehicle>> vehs;
  std::vector<const drive::Vehicle*> ptrs;
  const auto raw_grid = dir.build_starting_grid(8u, 10.0, 2.0);
  CHECK(raw_grid.size() == 8u);
  for (size_t i = 0; i < 8u; ++i) {
    auto v = std::make_unique<drive::Vehicle>(params);
    const size_t slot = (i == 0) ? 7u : (i - 1u);
    v->reset({raw_grid[slot].x, 0.2, raw_grid[slot].z}, raw_grid[slot].heading_rad);
    ptrs.push_back(v.get());
    vehs.push_back(std::move(v));
  }

  // Initial grid step: player must be P8 and zero missed checkpoints.
  dir.step(ptrs, 0.01);
  CHECK(dir.racer(0) != nullptr);
  CHECK(dir.racer(0)->position == 8u);
  CHECK(!dir.racer(0)->missed_checkpoint);
  CHECK(dir.racer(1)->position == 1u);

  // Move P1 (car 1) past start/finish into Lap 1 positive s while P8 (player) is still behind s=0:
  // P1 must remain 1st and player must remain 8th (no start-line wraparound position inversion!).
  const auto& pts = provider.ai_line().points;
  vehs[1]->reset({double(pts[3].x), 0.2, double(pts[3].z)}, 0.0);
  dir.step(ptrs, 0.05);
  CHECK(dir.racer(1)->position == 1u);
  CHECK(dir.racer(1)->next_checkpoint_index == 0u);
  CHECK(!dir.racer(1)->missed_checkpoint);
  CHECK(dir.racer(0)->position == 8u);
  CHECK(!dir.racer(0)->missed_checkpoint);

  // Advance player through 3 full laps around all checkpoint gates and verify clean finish.
  for (int lap = 0; lap < 3; ++lap) {
    for (size_t idx = 0; idx < pts.size(); ++idx) {
      vehs[0]->reset({double(pts[idx].x), 0.2, double(pts[idx].z)}, 0.0);
      dir.step(ptrs, 0.05);
    }
    // Cross the closing start/finish gate cleanly at point 0.
    vehs[0]->reset({double(pts[0].x), 0.2, double(pts[0].z)}, 0.0);
    dir.step(ptrs, 0.05);
  }
  CHECK(dir.racer(0)->finished);
  CHECK(dir.racer(0)->lap_times_s.size() == 3u);
  CHECK(dir.racer(0)->finish_order == 1u);
  CHECK(dir.racer(0)->best_lap_s > 0.0);
  return int(dir.racer(0)->position);
}

void test_road_trip_championship_podium_payout_and_save_continuity(int circuit_finish_place) {
  TempDir dir("champ_save");
  const auto vfs = fh2_test::make_canonical_vfs();
  fh2::Fh2OpenWorldSession session;
  std::string err;
  CHECK(session.init(vfs, dir.path, &err));
  session.opening().mark_completed();
  session.set_active_car_media("AUD_R8Plus_13");
  session.set_active_hub("sisteron");
  session.set_tod_hour(23.5f);

  // 1. Road Trip convoy to Sisteron (hub index 1).
  CHECK(session.start_road_trip(1));
  CHECK(session.hud_summary().road_trip_active);
  const auto* sisteron = session.catalog().find_hub_by_key("sisteron");
  CHECK(sisteron != nullptr);
  const int xp_before_rt = session.progression().driver_xp();
  fh2::Fh2VehicleInput vin{};
  vin.position = sisteron ? sisteron->position : std::array<double, 3>{-4150.0, 67.8, -1727.4};
  session.step(0.1, vin);
  CHECK(!session.hud_summary().road_trip_active);
  CHECK(session.road_trip().state().convoy_arrived);
  CHECK(session.road_trip().state().road_trips_completed == 1);
  CHECK(session.progression().driver_xp() >= xp_before_rt + 1500);

  // 2. Run all 4 stages of Sisteron Citadel Circuit Championship -> Podium/Victory payout.
  const auto def = fh2_test::citadel_championship_fixture();
  fh2::Fh2CarEligibilityInput elig{};
  elig.pi = 956;
  elig.class_id = 6;
  CHECK(session.championship().start(def, nullptr, elig, &vfs.get(), &err));
  const int64_t cr_before = session.progression().credits();
  const int xp_before = session.progression().driver_xp();
  CHECK(!session.advance_championship_stage());
  CHECK(!session.finalize_championship().finished);
  CHECK(session.championship().current_stage_index() == 0u);

  const std::array<int, 4> places = {circuit_finish_place, 2, 1, 1};
  int total_stage_pts = 0;
  for (size_t s = 0; s < 4u; ++s) {
    const auto pay = session.complete_championship_stage(places[s], {0, 3, 3, 9});
    CHECK(pay.place == places[s]);
    CHECK(pay.credits > 0);
    CHECK(pay.xp > 0);
    std::array<bool, 9> assigned{};
    for (const auto& row : session.championship().standings()) {
      const int place = row.last_race_place;
      CHECK(place >= 1 && place <= 8);
      if (place < 1 || place > 8) continue;
      CHECK(!assigned[size_t(place)]);
      assigned[size_t(place)] = true;
      if (row.racer_index == 2u) CHECK(place == 3);
    }
    total_stage_pts += pay.points_awarded;
    const bool has_next = session.advance_championship_stage();
    CHECK(has_next == (s < 3u));
    CHECK(!session.advance_championship_stage());
    CHECK(session.championship().current_stage_index() == s + 1u);
  }
  CHECK(total_stage_pts == 16 + 20 + 20 + 20);
  const auto outcome = session.finalize_championship();
  CHECK(outcome.finished);
  CHECK(outcome.podium);
  CHECK(outcome.won);
  CHECK(outcome.trophy_awarded);
  CHECK(outcome.player_points == 76);
  CHECK(outcome.bonus_credits > 0);
  CHECK(outcome.bonus_xp > 0);
  CHECK(session.progression().credits() > cr_before + outcome.bonus_credits);
  CHECK(session.progression().driver_xp() > xp_before + outcome.bonus_xp);
  CHECK(session.road_trip().completed_championship_ids().count(def.id) == 1u);
  CHECK(session.road_trip().won_championship_ids().count(def.id) == 1u);
  const int road_trip_count = session.road_trip().total_championships_completed();
  session.road_trip().record_championship_result(outcome);
  CHECK(session.road_trip().total_championships_completed() == road_trip_count);
  CHECK(!session.finalize_championship().finished);
  CHECK(session.championship().start(def, nullptr, elig, &vfs.get(), &err));
  session.championship().cancel();
  CHECK(!session.championship().current_stage());
  CHECK(session.championship().total_stages() == 0u);
  CHECK(session.championship().standings().empty());
  CHECK(session.championship().active_waypoints().empty());
  CHECK(!session.championship().has_owt_route());

  // 3. Save & reload continuity.
  const int64_t saved_cr = session.progression().credits();
  const int saved_xp = session.progression().driver_xp();
  const int saved_lvl = session.progression().driver_level();
  CHECK(session.save(&err));

  fh2::Fh2OpenWorldSession reloaded;
  CHECK(reloaded.init(vfs, dir.path, &err));
  CHECK(reloaded.has_loaded_save());
  CHECK(reloaded.progression().credits() == saved_cr);
  CHECK(reloaded.progression().driver_xp() == saved_xp);
  CHECK(reloaded.progression().driver_level() == saved_lvl);
  CHECK(reloaded.road_trip().completed_championship_ids().count(def.id) == 1u);
  CHECK(reloaded.road_trip().won_championship_ids().count(def.id) == 1u);
  CHECK(reloaded.road_trip().state().road_trips_completed == 1);
  CHECK(std::fabs(reloaded.saved_tod_hour() - 23.5f) < 0.01f);
}

void test_between_stage_checkpoint(const shift::vfs::VirtualFileSystem& vfs, int64_t series_id) {
  TempDir dir("series_checkpoint");
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, dir.path));
  const auto& definition = *session.catalog().find_championship(series_id);
  CHECK(session.championship().start(definition, nullptr, {}, &vfs, nullptr, int(definition.stages.back().id)));
  session.championship().set_rival_names({"Driver One"});
  const auto payout = session.complete_championship_stage(1);
  CHECK(session.advance_championship_stage() && payout.credits > 0);
  const auto earned = session.export_save_state();
  CHECK(session.save());
  fh2::Fh2OpenWorldSession loaded;
  CHECK(loaded.init(vfs, dir.path));
  const auto& series = loaded.championship();
  CHECK(series.is_active() && series.current_stage_index() == 1);
  CHECK(series.current_stage() && series.current_stage()->id == definition.stages.front().id);
  CHECK(series.rival_name(1) == "Driver One");
  CHECK(!series.standings().empty() && series.standings().front().total_points == payout.points_awarded);
  CHECK(!loaded.advance_championship_stage());
  CHECK(loaded.progression().credits() == earned.credits && loaded.progression().driver_xp() == earned.driver_xp);
  CHECK(loaded.complete_championship_stage(1).stage_index == 1);
}

void test_authored_next_objective() {
  std::vector<fh2::Fh2DestinationHub> hubs(3);
  for (size_t i = 0; i < hubs.size(); ++i) {
    hubs[i].id = static_cast<int64_t>(i + 1);
    hubs[i].area_trigger_max_mph = 100.0;
    hubs[i].radius_m = 25.0;
  }
  const std::array<fh2::Fh2RoadTripDef, 2> itinerary{{{1, {}, 1, 1, 17}, {1, {}, 3, 1, 41}}};
  fh2::Fh2RoadTripDirector trip;
  trip.init(hubs);
  CHECK(trip.start_road_trip(0, {}, nullptr, 17) && trip.update_convoy({}));
  fh2::Fh2ChampionshipOutcome outbound{.finished = true, .championship_id = 3, .hub_id = 1};
  trip.record_championship_result(outbound, itinerary, 99);
  CHECK(!trip.state().active && trip.state().destination_event_set_id == 17);
  trip.record_championship_result(outbound, itinerary, 17);
  CHECK(trip.state().active && trip.state().active_hub_index == 2 && trip.state().destination_event_set_id == 41);
  trip.record_championship_result(outbound, itinerary, 17);
  CHECK(trip.state().destination_event_set_id == 41);
  CHECK(trip.total_championships_completed() == 1 && trip.total_championships_won() == 0);
}

void test_full_campaign() {
  TempDir dir("career");
  sqlite3* db = nullptr;
  const int opened = sqlite3_open(":memory:", &db);
  const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> database(db, sqlite3_close);
  CHECK(opened == SQLITE_OK);
  if (opened != SQLITE_OK) return;
  const char* sql = R"(
    CREATE TABLE RoadTripLocations(Id INT, Name TEXT, ImagePath TEXT, LocationType INT);
    INSERT INTO RoadTripLocations VALUES(3,'Sisteron','Sisteron',1),(4,'Nice','NiceMassena',1),
      (5,'Saint-Martin','SaintMartin',1),(6,'Castelletto','Castelletto',1),
      (7,'Montellino','Montellino',1),(8,'San Giovanni','SanGimignano',1);
    CREATE TABLE CarBuckets(Id INT, Name TEXT, ParentBucketId INT);
    WITH RECURSIVE divisions(id) AS (VALUES(1) UNION ALL SELECT id+1 FROM divisions WHERE id<28)
      INSERT INTO CarBuckets SELECT id,'Division '||id,0 FROM divisions;
    CREATE TABLE Data_Car_Buckets(CarId INT, CarBucket INT);
    INSERT INTO Data_Car_Buckets VALUES(2001,1);
    CREATE TABLE DestinationEventSets(Id INT, DestinationId INT);
    INSERT INTO DestinationEventSets SELECT Id,Id FROM RoadTripLocations;
    CREATE TABLE DestinationEvents(Id INT, DestinationEventSetId INT, EventId INT, RoadTripEventType INT, ImagePath TEXT);
    WITH stages(idx) AS (VALUES(1),(2),(3),(4))
      INSERT INTO DestinationEvents SELECT Id*10+idx,Id,Id*10+idx,0,printf('%03d',idx) FROM RoadTripLocations, stages;
    INSERT INTO DestinationEvents VALUES(201,-1,201,3,'');
    CREATE TABLE Events AS SELECT EventId AS Id,'Race '||EventId AS Name,20000 AS CashPrize FROM DestinationEvents;
    CREATE TABLE Races(EventId INT, TrackId INT, NumLaps INT, RaceModeId INT);
    INSERT INTO Races SELECT Id,Id,CASE WHEN Id=201 THEN 2 ELSE 3 END,0 FROM Events;
    CREATE TABLE Tracks(Id INT, RouteId INT, RibbonConfiguration INT);
    INSERT INTO Tracks SELECT Id,Id+1000,CASE WHEN Id%2=0 THEN 2 ELSE 0 END FROM Events;
  )";
  CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
  sqlite3_int64 size = 0;
  const auto bytes =
      std::unique_ptr<unsigned char, decltype(&sqlite3_free)>(sqlite3_serialize(db, "main", &size, 0), sqlite3_free);
  CHECK(bytes && size > 0);
  if (!bytes || size <= 0) return;
  auto mem = std::make_shared<shift::vfs::MemoryMount>("career_data");
  mem->add_file("media/db/gamedb.slt", std::vector<uint8_t>(bytes.get(), bytes.get() + size));
  const auto owt = serialize_owt_v1(make_oval_ai_line(80, 64));
  for (int hub = 3; hub <= 8; ++hub)
    for (int stage = 1; stage <= 4; ++stage)
      mem->add_file("media/aiopenworld/anthem/ribbon_00/Route" + std::to_string(1000 + hub * 10 + stage) + ".owt", owt);
  mem->add_file("media/aiopenworld/anthem/ribbon_00/Route1201.owt", owt);
  shift::vfs::VirtualFileSystem vfs;
  vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
  fh2::Fh2OpenWorldSession session;
  CHECK(session.init(vfs, dir.path));
  auto& trip = session.road_trip();
  const auto& catalog = session.catalog();
  CHECK(catalog.hubs.size() == 6);
  CHECK(catalog.championships.size() == 169);
  const auto* opening = catalog.find_hub_championship(catalog.hubs.front().id, 2001, {});
  CHECK(opening);
  if (opening) test_between_stage_checkpoint(vfs, opening->id);
  CHECK(!session.start_championship(201));
  auto finish = [](fh2::Fh2OpenWorldSession& career, int64_t id, bool replay = false) {
    CHECK(career.start_championship(id));
    auto& championship = career.championship();
    championship.set_finale_replay(replay);
    const size_t stages = championship.total_stages();
    CHECK(stages == (id == 201 ? 1u : 4u));
    for (size_t i = 0; i < stages; ++i) {
      const auto* stage = championship.current_stage();
      CHECK(stage && stage->championship_id == id && stage->id > 0 && stage->route_id == stage->id + 1000);
      CHECK(stage && stage->laps == (id == 201 ? 2 : 3) && championship.has_owt_route());
      CHECK(stage && stage->point_to_point == (stage->id % 2 == 0));
      CHECK(stage && stage->ticket_image_key == (id == 201 ? "" : "00" + std::to_string(i + 1)));
      const auto payout = career.complete_championship_stage(1);
      CHECK((payout.credits > 0) == !replay);
      CHECK(career.advance_championship_stage() == (i + 1 < stages));
    }
    const auto result = career.finalize_championship();
    CHECK(result.finished && result.won && result.trophy_awarded == !replay);
    CHECK((result.bonus_credits > 0) == !replay && (result.bonus_xp > 0) == !replay);
  };

  CHECK(trip.start_road_trip(0, {}));
  for (int completed = 0; completed < 15; ++completed) {
    const int hub_index = trip.state().active_hub_index;
    const auto& hub = catalog.hubs.at(completed % 6);
    const traffic::P3 pos{hub.position[0], hub.position[1], hub.position[2]};
    CHECK(trip.active_hub() && trip.active_hub()->id == hub.id);
    CHECK(trip.update_convoy(pos));
    CHECK(!trip.update_convoy(pos));
    CHECK(!trip.start_road_trip(hub_index, pos));
    CHECK(trip.state().road_trips_completed == completed + 1);
    const auto* division = catalog.find_hub_championship(hub.id, 2001, {});
    const auto* next = catalog.find_hub_championship(hub.id, 2001, trip.completed_championship_ids());
    CHECK((next != nullptr) == (completed < 6));
    CHECK(division && division->hub_id == hub.id && division->car_bucket_id == 1);
    if (!division) return;
    const int64_t champ_id = division->id + completed / 6;
    CHECK(session.start_championship(champ_id));
    session.championship().cancel();
    CHECK(!session.finalize_championship().finished);
    CHECK(trip.total_championships_completed() == completed);
    finish(session, champ_id);
    if (completed == 0) finish(session, champ_id);
    CHECK(trip.total_championships_completed() == completed + 1);
    CHECK(trip.total_championships_won() == completed + 1);
    CHECK(trip.state().finale_unlocked == (completed == 14));
    CHECK(trip.state().active == (completed < 14));
    if (completed < 14) CHECK(trip.state().active_hub_index != hub_index);
  }

  finish(session, 201);
  CHECK(trip.state().finale_won && trip.total_championships_won() == 15);
  CHECK(session.save());
  fh2::Fh2OpenWorldSession reloaded;
  CHECK(reloaded.init(vfs, dir.path));
  const auto& progress = reloaded.road_trip();
  CHECK(progress.state().finale_unlocked && progress.state().finale_won);
  CHECK(progress.total_championships_completed() == 15 && progress.total_championships_won() == 15);
  const auto credits = reloaded.progression().credits();
  const auto xp = reloaded.progression().driver_xp();
  finish(reloaded, 201, progress.state().finale_won);
  CHECK(reloaded.progression().credits() == credits && reloaded.progression().driver_xp() == xp);
  for (const auto& ch : reloaded.catalog().championships)
    if (!ch.is_finale && !progress.completed_championship_ids().contains(ch.id)) finish(reloaded, ch.id);
  CHECK(progress.total_championships_completed() == 168 && progress.total_championships_won() == 168);
}

class UphillSlopeGround final : public drive::Ground {
 public:
  explicit UphillSlopeGround(double slope_dz) : slope_(slope_dz) {}
  bool raycast(const drive::Vec3& o, const drive::Vec3& d, double max_t, drive::Hit& h) const override {
    // Plane y = slope_ * z, normal = normalize(0, 1, -slope_).
    const double denom = d.y - slope_ * d.z;
    if (std::fabs(denom) < 1e-9) return false;
    const double t = (slope_ * o.z - o.y) / denom;
    if (t < 0.0 || t > max_t) return false;
    const double nlen = std::hypot(1.0, slope_);
    h.distance = t;
    h.normal = {0.0, 1.0 / nlen, -slope_ / nlen};
    h.grip = 1.0;
    h.surface = 0;
    return true;
  }

 private:
  double slope_ = 0.0;
};

void test_pack_follows_own_column() {
  race::AiLineFile line{};
  for (int i = 0; i < 50; ++i) {
    race::AiLinePoint p{};
    p.z = float(i * 2);
    p.lx = -5.0f;
    p.offset = -0.55f;
    line.points.push_back(p);
  }
  const race::OwtRacingLineProvider provider(line);
  race::AiDriverProfile profile{};
  profile.preferred_lane = 0.40;
  profile.hold_grid_lane = true;
  race::UnifiedSplineAiBrain brain(provider, profile);
  drive::Vehicle self(drive::CarParams{}), peer(drive::CarParams{});
  const std::array<const drive::Vehicle*, 2> field{&self, &peer};
  self.launch({-2.0, 0.0, 20.0}, 0.0, 30.0);
  peer.launch({2.0, 0.0, 28.0}, 0.0, 15.0);
  const auto adjacent = brain.compute_input(0, self, field, nullptr, nullptr, drive::Vehicle::kStep);
  CHECK(adjacent.throttle > 0.0 && adjacent.brake == 0.0);
  CHECK(std::fabs(adjacent.steer) < 0.05);

  peer.launch({-2.0, 0.0, 28.0}, 0.0, 15.0);
  const auto closing = brain.compute_input(0, self, field, nullptr, nullptr, drive::Vehicle::kStep);
  CHECK(closing.brake > 0.0 && closing.throttle == 0.0);
  CHECK(std::fabs(closing.steer) < 0.05);

  peer.launch({-2.0, 0.0, 32.0}, 0.0, 30.0);
  const auto matched = brain.compute_input(0, self, field, nullptr, nullptr, drive::Vehicle::kStep);
  CHECK(matched.brake == 0.0);
}

void test_countdown_rev_and_uphill_launch_physics() {
  // 1. RaceDirector::start_countdown(10.0) must hold kCountdown and keep race_clock_s()==0.0
  //    for the full 4 s GET/READY window until start_countdown(0.0) releases GO!.
  race::AiLineFile owt = make_oval_ai_line(80.0, 64u);
  race::OwtRacingLineProvider line(std::move(owt));
  race::RaceDirector dir;
  race::RaceRulesConfig cfg{};
  cfg.mode = race::RaceModeKind::kCircuitRace;
  cfg.total_laps = 3u;
  dir.configure(line, cfg, 1u);
  dir.set_phase(race::RacePhase::kPreRace);

  drive::CarParams params = drive::build_car_params_from_rows({});
  params.layout = drive::CarParams::Layout::kAll;
  params.rear_split = 0.65;
  params.mass = 1670.0;
  params.torque_scale = 540.0;
  params.redline_rpm = 8500.0;
  params.launch_rpm = 5500.0;
  drive::Vehicle veh(params);
  UphillSlopeGround ground(0.114);  // Sisteron Citadel Circuit 11.4% uphill grid slope.
  veh.reset({0.0, 0.85, 0.0}, 0.0);
  veh.settle_on_ground(ground);
  std::vector<const drive::Vehicle*> ptrs{&veh};
  const auto idle_hold = race::countdown_grid_input({});
  CHECK(idle_hold.throttle == 0.0 && idle_hold.handbrake > 0.0 && idle_hold.brake < 0.5);
  drive::Input player_rev{};
  player_rev.throttle = 0.52;
  const auto rev_hold = race::countdown_grid_input(player_rev);
  CHECK(rev_hold.throttle == player_rev.throttle && rev_hold.handbrake > 0.0 && rev_hold.brake > 0.5);

  // Pre-race stationary hold (brake=0.25, throttle=0.0).
  for (int k = 0; k < 30; ++k) {
    drive::Input in{};
    in.brake = 0.25;
    veh.step(in, ground);
  }
  dir.start_countdown(10.0);
  double peak_countdown_rpm = 0.0;
  const int countdown_steps = int(std::lround(4.0 / drive::Vehicle::kStep));
  for (int k = 0; k < countdown_steps; ++k) {
    drive::Input in{};
    in.brake = 0.25;
    const double target_rpm = std::clamp(params.launch_rpm * 0.98, 3800.0, params.redline_rpm * 0.66);
    in.throttle = std::clamp((target_rpm - veh.rpm()) / 1200.0 + 0.22, 0.0, 0.85);
    veh.step(in, ground);
    dir.step(ptrs, drive::Vehicle::kStep);
    peak_countdown_rpm = std::max(peak_countdown_rpm, veh.rpm());
  }
  CHECK(dir.phase() == race::RacePhase::kCountdown);
  CHECK(dir.race_clock_s() == 0.0);
  CHECK(std::fabs(veh.speed()) < 0.08);
  CHECK(peak_countdown_rpm >= 4500.0);

  // GO! release -> immediate launch with RT=0.86, zero uphill rollback.
  dir.start_countdown(0.0);
  CHECK(dir.phase() == race::RacePhase::kRacing);
  double min_launch_speed = 1e9;
  const int launch_steps = int(std::lround(1.0 / drive::Vehicle::kStep));
  for (int k = 0; k < launch_steps; ++k) {
    drive::Input in{};
    in.throttle = 220.0 / 255.0;
    veh.step(in, ground);
    dir.step(ptrs, drive::Vehicle::kStep);
    min_launch_speed = std::min(min_launch_speed, veh.speed());
  }
  CHECK(min_launch_speed > -0.05);
  CHECK(veh.speed() * 3.6 >= 18.0);
  CHECK(dir.race_clock_s() > 0.8 && dir.race_clock_s() < 1.2);
}

}  // namespace

int main() {
  test_citadel_championship_def_and_retail_owt_loading();
  test_championship_divisions_and_retail_rivals();
  test_route_grid_builder_and_start_line();
  test_authored_route_anchor();
  const int circuit_finish_place = test_race_director_pre_start_grid_ordering_and_3lap_finish();
  test_road_trip_championship_podium_payout_and_save_continuity(circuit_finish_place);
  test_authored_next_objective();
  test_full_campaign();
  test_pack_follows_own_column();
  test_countdown_rev_and_uphill_launch_physics();
  if (g_failures != 0) return 1;
  std::cout << "fh2_slice3_championship_tests: all assertions passed.\n";
  return 0;
}
