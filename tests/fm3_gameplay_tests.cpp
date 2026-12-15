// Comprehensive synthetic CI unit tests & optional local-disc `--corpus` checks for
// Pillar 3B (FM3 Motorsport Core Loop: FM3-26, FM3-27, FM3-28, FM3-29, FM3-32).
#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "data/event_restrictions.h"
#include "drive/motorsport_sim.h"
#include "drive/surface_types.h"
#include "drive/vehicle.h"
#include "games/fm3/fm3_calendar.h"
#include "games/fm3/fm3_module.h"
#include "games/fm3/fm3_progression.h"
#include "games/fm3/fm3_race_modes.h"
#include "games/fm3/fm3_save.h"
#include "games/fm3/fm3_session.h"
#include "games/fm3/fm3_tuning_pi.h"
#include "garage/garage.h"
#include "garage/pi_calc.h"
#include "profile/profile.h"
#include "race/race_director.h"
#include "race/racing_line_provider.h"
#include "shift/vfs/vfs.h"

namespace fs = std::filesystem;
using namespace shift::games::fm3;
namespace {
int g_failures = 0;
void check(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    ++g_failures;
  }
}
#define CHECK(expr) check(static_cast<bool>(expr), #expr, __LINE__)
struct TempDir {
  fs::path path;
  explicit TempDir(const char* tag) {
    path = fs::temp_directory_path() / ("shift_fm3_gp_" + std::string(tag));
    std::error_code ec;
    fs::remove_all(path, ec);
    fs::create_directories(path, ec);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};
std::vector<uint8_t> build_sqlite_bytes(std::string_view ddl_and_inserts) {
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
  char* errmsg = nullptr;
  const std::string sql(ddl_and_inserts);
  const int rc = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &errmsg);
  if (rc != SQLITE_OK) {
    std::fprintf(stderr, "SQLite test setup error: %s\n", errmsg ? errmsg : "unknown");
    sqlite3_free(errmsg);
    ++g_failures;
  }
  sqlite3_int64 sz = 0;
  unsigned char* raw = sqlite3_serialize(db, "main", &sz, 0);
  std::vector<uint8_t> out;
  if (raw && sz > 0) {
    out.assign(raw, raw + sz);
  }
  sqlite3_free(raw);
  sqlite3_close(db);
  return out;
}
drive::CarParams make_test_car_params(double torque_nm = 420.0, double mass_kg = 1350.0) {
  drive::CarParams cp{};
  const double wr = 0.32;
  cp.wheel_centres = {drive::Vec3{-0.78, wr, 1.30}, drive::Vec3{0.78, wr, 1.30}, drive::Vec3{-0.79, wr, -1.25},
                      drive::Vec3{0.79, wr, -1.25}};
  cp.tyre_radius = {wr, wr, wr, wr};
  cp.centre_of_mass = {0.0, 0.48, 0.05};
  cp.mass = mass_kg;
  cp.torque_scale = torque_nm;
  cp.redline_rpm = 7500.0;
  cp.final_drive = 3.70;
  cp.gears = {3.30, 2.13, 1.55, 1.21, 1.00, 0.82};
  cp.aero_drag_long = 0.28;
  cp.aero_df_front = 0.14;
  cp.aero_df_rear = 0.22;
  return cp;
}
race::MlpCircuitData make_synthetic_circuit(bool closed, size_t point_count = 64, double radius_m = 120.0) {
  race::MlpCircuitData data;
  data.track_stem = closed ? "SynCircuit" : "SynMountain";
  data.closed = closed;
  data.line.closed = closed;
  data.line.points.resize(point_count);
  constexpr double kTwoPi = 6.28318530717958647692;
  for (size_t i = 0; i < point_count; ++i) {
    race::AiLinePoint pt{};
    if (closed) {
      const double a = kTwoPi * double(i) / double(point_count);
      pt.x = static_cast<float>(std::sin(a) * radius_m);
      pt.y = 0.0f;
      pt.z = static_cast<float>(std::cos(a) * radius_m);
      pt.lx = static_cast<float>(-std::sin(a) * 6.0);
      pt.ly = 0.0f;
      pt.lz = static_cast<float>(-std::cos(a) * 6.0);
    } else {
      pt.x = 0.0f;
      pt.y = 0.0f;
      pt.z = static_cast<float>(double(i) * 15.0);
      pt.lx = 6.0f;
      pt.ly = 0.0f;
      pt.lz = 0.0f;
    }
    pt.offset = 0.0f;
    data.line.points[i] = pt;
  }
  // Add 3 .seg sectors.
  data.sectors = {
      {0, int32_t(point_count / 6), int32_t(point_count / 3), int32_t(point_count / 3), 0.01f, 1},
      {int32_t(point_count / 3), int32_t(point_count / 2), int32_t((2 * point_count) / 3), int32_t(point_count / 3),
       0.01f, 1},
      {int32_t((2 * point_count) / 3), int32_t((5 * point_count) / 6), int32_t(point_count - 1),
       int32_t(point_count / 3), 0.01f, 1},
  };
  // Simple pit-in & pit-out splines.
  data.pit_lane.track_name = data.track_stem;
  data.pit_lane.pit_in = {{0.0f, 0.0f, 120.0f}, {8.0f, 0.0f, 125.0f}, {12.0f, 0.0f, 130.0f}};
  data.pit_lane.pit_out = {{12.0f, 0.0f, 135.0f}, {8.0f, 0.0f, 140.0f}, {0.0f, 0.0f, 145.0f}};
  return data;
}
// 1. FM3-26: Calendar, Career Catalog, Eligibility, Season Play & Event List
void test_fm3_26_calendar_and_career() {
  // 1a. Binary calendar.cal exact round-trip (2,728 bytes, 10 season dates, 448 days).
  {
    const Fm3Calendar synth = Fm3Calendar::make_synthetic();
    const auto bytes = serialize_calendar_cal(synth);
    CHECK(bytes.size() == Fm3Calendar::kExpectedBytes);
    CHECK(bytes.size() == 2728u);
    Fm3Calendar parsed;
    std::string err;
    CHECK(parse_calendar_cal(bytes, parsed, &err));
    CHECK(parsed.valid());
    CHECK(parsed.days.size() == 448u);
    CHECK(parsed.season_start_dates[0] == synth.season_start_dates[0]);
    CHECK(parsed.season_start_dates[9].year == 2018);
    CHECK(parsed.count_by_type(static_cast<uint16_t>(Fm3DayType::kIntroWeekday)) == 1u);
    CHECK(parsed.count_by_type(static_cast<uint16_t>(Fm3DayType::kStandardWeekday)) == 63u);
    CHECK(parsed.count_by_type(static_cast<uint16_t>(Fm3DayType::kChampionshipCup)) == 32u);
    CHECK(parsed.count_by_type(static_cast<uint16_t>(Fm3DayType::kOffDay)) == 352u);
    // Reject truncated buffer.
    std::vector<uint8_t> bad(100, 0);
    Fm3Calendar bad_out;
    CHECK(!parse_calendar_cal(bad, bad_out, &err));
  }
  // 1b. Schema-adaptive SQLite catalog + Disc 2 merge overlay + restriction_rules_fm3().
  {
    shift::data::RestrictionSet rset;
    rset.year_min = 2005;
    rset.year_max = 2012;
    rset.drive_type = shift::data::kDriveRwd;
    rset.extra_fields = {
        {shift::data::restriction_bit::kClass, 5u},           {shift::data::restriction_bit::kFamilySpecial, 2u},
        {shift::data::restriction_bit::kCarModel, 333u},      {shift::data::restriction_bit::kEngineConfig, 3u},
        {shift::data::restriction_bit::kEnginePlacement, 2u}, {shift::data::restriction_bit::kCylinders, 8u},
        {shift::data::restriction_bit::kAspirationMin, 2u},   {shift::data::restriction_bit::kAspiration, 2u},
        {shift::data::restriction_bit::kCarType, 1u},
    };
    const std::string hex_val = shift::data::encode_restriction_value(rset, shift::data::restriction_rules_fm3());
    std::string sql = R"(
      CREATE TABLE CarClasses (Id INTEGER PRIMARY KEY, DisplayName TEXT, MinPerformanceIndex REAL, MaxPerformanceIndex REAL, DisplayMaxPI INTEGER);
      INSERT INTO CarClasses VALUES (0,'F',0.0,0.200,200),(1,'E',0.200,0.275,275),(2,'D',0.275,0.350,350),
        (3,'C',0.350,0.425,425),(4,'B',0.425,0.500,500),(5,'A',0.500,0.600,600),
        (6,'S',0.600,0.700,700),(7,'R3',0.700,0.800,800),(8,'R2',0.800,0.875,875),
        (9,'R1',0.875,0.998,998),(10,'U',0.998,1.000,999);
      CREATE TABLE ChampSeries (Season INTEGER PRIMARY KEY, EventID INTEGER, TargetClass INTEGER, Name TEXT);
      INSERT INTO ChampSeries VALUES (1,507,1,'Year 1 Cup'),(2,57,3,'Year 2 Cup'),(3,58,5,'Year 3 Cup'),
        (4,502,7,'Year 4 Cup'),(5,501,8,'Year 5 Cup'),(6,59,9,'Year 6 Cup');
      CREATE TABLE Events (EventID INTEGER PRIMARY KEY, Name TEXT, Level INTEGER, TargetClass INTEGER,
        CareerMinEligiblePI INTEGER, GroupMask INTEGER, DayPattern INTEGER, CashPrize INTEGER,
        SeriesPrize INTEGER, NumberOfRaces INTEGER, NumberOfDrivers INTEGER, GameTypeId INTEGER, ScoringID INTEGER);
      INSERT INTO Events VALUES
        (507,'Year 1 Cup',0,1,150,1,8,5000,25000,3,8,1,1),
        (57,'Year 2 Cup',5,3,300,1,8,10000,50000,3,8,1,1),
        (58,'Year 3 Cup',10,5,450,1,8,15000,75000,3,8,1,1),
        (502,'Year 4 Cup',15,7,650,1,8,20000,100000,3,8,1,1),
        (501,'Year 5 Cup',20,8,750,1,8,25000,125000,3,8,1,1),
        (59,'Year 6 Cup',25,9,850,1,8,30000,150000,3,8,1,1),
        (700,'Class A V8 Mid-Engine Special',3,5,520,2,1,8000,0,1,8,1,1);
      CREATE TABLE EventRestrictions (EventID INTEGER, Value TEXT);
      INSERT INTO EventRestrictions VALUES (700,')" +
                      hex_val + R"(');
      CREATE TABLE Races (RaceID INTEGER PRIMARY KEY, EventID INTEGER, TrackID INTEGER, RibbonIndex INTEGER,
        Laps INTEGER, RaceIndex INTEGER, GameTypeId INTEGER, WinningsScalar REAL, DriftScoreScalar REAL);
      INSERT INTO Races VALUES (9001,507,1,0,3,0,1,1.0,1.0),(9002,507,2,0,3,1,1,1.0,1.0),(9003,507,3,0,4,2,1,1.25,1.0),
        (9700,700,4,0,5,0,1,1.1,1.5);
      CREATE TABLE EventScoring (ScoringID INTEGER, Place INTEGER, Points INTEGER, CashShare REAL);
      INSERT INTO EventScoring VALUES (1,1,20,1.0),(1,2,16,0.65),(1,3,12,0.45),(1,4,10,0.30);
      CREATE TABLE CareerGridOrdering (Id INTEGER PRIMARY KEY, Name TEXT, OrderBy INTEGER, Reverse INTEGER);
      INSERT INTO CareerGridOrdering VALUES (1,'PI Ascending',0,0);
      CREATE TABLE PlayerLevelDef (Level INTEGER PRIMARY KEY, XP INTEGER, Title TEXT);
      INSERT INTO PlayerLevelDef VALUES (1,0,'Rookie'),(2,1500,'Amateur'),(10,120000,'Pro'),(50,2030000,'Legend');
      CREATE TABLE Rewards_DriverLevelv3 (Level INTEGER, InitialCarID INTEGER, CarID INTEGER, Cash INTEGER);
      INSERT INTO Rewards_DriverLevelv3 VALUES (2,101,888,5000),(2,102,889,5000),(10,0,910,25000),(50,0,950,250000);
      CREATE TABLE Rewards_CarPartDiscounts (Level INTEGER, DiscountPercent INTEGER, RequiredXP INTEGER, MakeID INTEGER);
      INSERT INTO Rewards_CarPartDiscounts VALUES (0,0,0,0),(1,10,1500,0),(2,20,5000,0),(3,30,15000,0),(4,50,30000,0),(5,100,45000,0);
      CREATE TABLE Tuning_Options (Id INTEGER PRIMARY KEY, Name TEXT, Category INTEGER, MinVal REAL, MaxVal REAL, DefaultVal REAL, Step REAL, Units TEXT);
      INSERT INTO Tuning_Options VALUES (1,'FinalDrive',1,2.20,6.10,3.70,0.05,'');
    )";
    const auto base_db = build_sqlite_bytes(sql);
    const auto d2_merge = build_sqlite_bytes(R"(
      CREATE TABLE Events (EventID INTEGER PRIMARY KEY, Name TEXT, Level INTEGER, TargetClass INTEGER,
        CareerMinEligiblePI INTEGER, GroupMask INTEGER, DayPattern INTEGER, CashPrize INTEGER,
        SeriesPrize INTEGER, NumberOfRaces INTEGER, NumberOfDrivers INTEGER, GameTypeId INTEGER, ScoringID INTEGER);
      INSERT INTO Events VALUES (701,'Disc 2 Fujimi Touge',1,3,350,4,1,9500,0,1,8,2,1);
    )");
    auto mem = std::make_shared<shift::vfs::MemoryMount>("fm3_test_d1");
    mem->add_file("Media/DB/gamedb.slt", base_db);
    auto mem_d2 = std::make_shared<shift::vfs::MemoryMount>("fm3_test_d2");
    mem_d2->add_file("Media/DLCZips/trackpack_pri_65/Media/db/patch/d2_merge.slt", d2_merge);
    shift::vfs::VirtualFileSystem vfs;
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc);
    vfs.mount(mem_d2, shift::vfs::MountLayer::kInstallDisc2);
    Fm3CareerCatalog cat;
    std::string err;
    CHECK(cat.load_from_vfs(vfs, &err));
    CHECK(cat.champ_series().size() == 6u);
    CHECK(cat.find_champ_series_for_season(1)->event_id == 507);
    CHECK(cat.find_champ_series_for_season(6)->event_id == 59);
    CHECK(cat.car_classes().size() == 11u);
    CHECK(cat.restriction_rows_total() == 1u && cat.restriction_rows_decoded() == 1u);
    CHECK(cat.find_event(701) != nullptr);  // Disc 2 merge overlay applied!
    CHECK(cat.patches_applied().size() == 1u);
    // Test every FM3 extra_fields restriction bit + TargetClass + CareerMinEligiblePI.
    const Fm3EventDef* ev700 = cat.find_event(700);
    CHECK(ev700 != nullptr);
    Fm3CarSpec good_car{};
    good_car.id = 333;
    good_car.car_model_id = 333;
    good_car.year = 2009;
    good_car.class_id = 5;
    good_car.shown_pi = 560;
    good_car.drive_type_id = shift::data::kDriveRwd;
    good_car.family_special = 2;
    good_car.engine_config_id = 3;
    good_car.engine_placement_id = 2;
    good_car.cylinders = 8;
    good_car.aspiration_id = 2;
    good_car.car_type_id = 1;
    CHECK(evaluate_car_eligibility(*ev700, good_car).eligible);
    // Check failure on each constraint individually.
    auto check_fails = [&](auto mutate) {
      Fm3CarSpec c = good_car;
      mutate(c);
      CHECK(!evaluate_car_eligibility(*ev700, c).eligible);
    };
    check_fails([](Fm3CarSpec& c) { c.shown_pi = 500; });           // CareerMinEligiblePI
    check_fails([](Fm3CarSpec& c) { c.class_id = 6; });             // bit 0 kClass
    check_fails([](Fm3CarSpec& c) { c.family_special = 1; });       // bit 13 kFamilySpecial
    check_fails([](Fm3CarSpec& c) { c.car_model_id = 999; });       // bit 23 kCarModel
    check_fails([](Fm3CarSpec& c) { c.engine_config_id = 1; });     // bit 27 kEngineConfig
    check_fails([](Fm3CarSpec& c) { c.engine_placement_id = 1; });  // bit 29 kEnginePlacement
    check_fails([](Fm3CarSpec& c) { c.cylinders = 6; });            // bit 31 kCylinders
    check_fails([](Fm3CarSpec& c) { c.aspiration_id = 1; });        // bit 32/33 Aspiration
    check_fails([](Fm3CarSpec& c) { c.car_type_id = 2; });          // bit 36 kCarType
  }
  // 1c. Season Play 6-year progression (E -> C -> A -> R3 -> R2 -> R1), weekly 3-choices,
  //     Championship Cup points standings & series prize, rollover, and Event List trophies.
  {
    const Fm3Calendar cal = Fm3Calendar::make_synthetic();
    const Fm3CareerCatalog cat = Fm3CareerCatalog::make_synthetic();
    Fm3SeasonPlayDirector dir;
    dir.configure(&cal, &cat);
    CHECK(dir.state().year == 1 && dir.state().current_target_class == 1);  // E
    CHECK(std::string_view(Fm3SeasonPlayDirector::season_class_name(1)) == "E");
    CHECK(std::string_view(Fm3SeasonPlayDirector::season_class_name(6)) == "R1");
    const Fm3CarSpec* car_e = cat.find_car(101);
    CHECK(car_e != nullptr);
    const auto choices = dir.generate_weekly_choices(*car_e, 10, 3);
    CHECK(choices.size() == 3u);
    for (const auto* ev : choices) {
      CHECK(evaluate_car_eligibility(*ev, *car_e).eligible);
    }
    // Advance to bi-weekly weekend Championship Cup day and verify ChampSeries event returned.
    bool saw_champ = false;
    for (int step = 0; step < 10; ++step) {
      if (dir.current_day_type() == Fm3DayType::kChampionshipCup) {
        saw_champ = true;
        const auto cup_choices = dir.generate_weekly_choices(*car_e, 10, 3);
        CHECK(cup_choices.size() == 1u && cup_choices[0]->id == 507);
        break;
      }
      dir.advance_day();
    }
    CHECK(saw_champ);
    // Run 3-race Year 1 Championship Cup (Event 507) -> win overall & earn SeriesPrize.
    CHECK(dir.start_championship(507, 8));
    const auto r1 = dir.record_championship_race(1);
    CHECK(!r1.championship_finished && r1.race_points_awarded == 20);
    const auto r2 = dir.record_championship_race(2);
    CHECK(!r2.championship_finished && r2.race_points_awarded == 16);
    const auto r3 = dir.record_championship_race(1);
    CHECK(r3.championship_finished && r3.won_championship && r3.overall_standing == 1);
    CHECK(r3.series_prize_awarded == 20000);
    CHECK(dir.state().championships_won == 1);
    // Verify 6-year class promotion rollover: E(1) -> C(3) -> A(5) -> R3(7) -> R2(8) -> R1(9).
    const std::array<int, 6> expected_classes{1, 3, 5, 7, 8, 9};
    for (int yr = 1; yr <= 6; ++yr) {
      CHECK(dir.state().year == yr);
      CHECK(dir.state().current_target_class == expected_classes[size_t(yr - 1)]);
      const bool cont = dir.rollover_season();
      CHECK(cont == (yr < 6));
    }
    CHECK(dir.state().season_play_complete);
    // Event List unlock gating, trophy non-downgrade, and completion percentages.
    Fm3EventList elist;
    elist.bind_catalog(&cat);
    const auto unlocked_lv1 = elist.unlocked_events(1);
    const auto unlocked_lv50 = elist.unlocked_events(50);
    CHECK(!unlocked_lv1.empty() && unlocked_lv50.size() == cat.events().size());
    CHECK(unlocked_lv50.size() > unlocked_lv1.size());
    CHECK(elist.record_event_result(507, 3) == Fm3Trophy::kBronze);
    CHECK(elist.record_event_result(507, 1) == Fm3Trophy::kGold);
    CHECK(elist.record_event_result(507, 4) == Fm3Trophy::kGold);  // never downgrades!
    CHECK(elist.best_place_for(507) == 1);
    CHECK(elist.record_event_result(57, 2) == Fm3Trophy::kSilver);
    const auto comp = elist.completion_summary();
    CHECK(comp.total_events == cat.events().size());
    CHECK(comp.completed_events == 2u && comp.gold_count == 1u && comp.silver_count == 1u);
    CHECK(comp.completion_pct > 0.0 && comp.gold_pct > 0.0);
  }
}
// 2. FM3-27: Driver Level 1..50, Car Level 1..5, Affinity Discounts & Payouts
void test_fm3_27_progression_and_payouts() {
  const Fm3CareerCatalog cat = Fm3CareerCatalog::make_synthetic();
  // Verify FM3 Difficulty/Assist bonus % across min (0%) and max (115%).
  Fm3DifficultyConfig easy_all_assists;
  easy_all_assists.autobrake = true;
  easy_all_assists.abs = true;
  easy_all_assists.stm = true;
  easy_all_assists.tcs = true;
  easy_all_assists.steering = Fm3SteeringAssist::kAssisted;
  easy_all_assists.shifting = Fm3ShiftingMode::kAutomatic;
  easy_all_assists.suggested_line = Fm3SuggestedLine::kFull;
  easy_all_assists.damage = Fm3DamageMode::kCosmetic;
  easy_all_assists.ai_difficulty = Fm3AiDifficulty::kEasy;
  CHECK(easy_all_assists.difficulty_bonus_percent() == 0);
  Fm3DifficultyConfig pro_no_assists;
  pro_no_assists.autobrake = false;                              // +15
  pro_no_assists.abs = false;                                    // +10
  pro_no_assists.stm = false;                                    // +10
  pro_no_assists.tcs = false;                                    // +15
  pro_no_assists.steering = Fm3SteeringAssist::kNormal;          // +10
  pro_no_assists.shifting = Fm3ShiftingMode::kManualWithClutch;  // +10
  pro_no_assists.suggested_line = Fm3SuggestedLine::kOff;        // +10
  pro_no_assists.damage = Fm3DamageMode::kSimulation;            // +15
  pro_no_assists.ai_difficulty = Fm3AiDifficulty::kHard;         // +20
  CHECK(pro_no_assists.difficulty_bonus_percent() == 115);
  // Exact Race Payout calculation check.
  Fm3RacePayoutInput pin;
  pin.event_cash_prize = 10000;
  pin.scoring_share = 1.0;
  pin.winnings_scalar = 1.0;
  pin.difficulty = pro_no_assists;  // +115% -> 11500
  pin.car_level = 5;                // +20%  -> 2000
  pin.clean_lap = true;             // +10%  -> 1000
  pin.championship_series_prize = 20000;
  const auto br = compute_fm3_race_payout(pin);
  CHECK(br.base_cr == 10000);
  CHECK(br.difficulty_bonus_cr == 11500);
  CHECK(br.car_level_bonus_cr == 2000);
  CHECK(br.clean_lap_bonus_cr == 1000);
  CHECK(br.series_prize_cr == 20000);
  CHECK(br.total_cr == 44500);
  // Car Level 1..5 & Manufacturer Affinity progressive discounts: 0% -> 10% -> 20% -> 30% -> 50% -> 100%.
  Fm3ProgressionSystem prog;
  prog.set_initial_car_id(101);
  CHECK(prog.part_discount_percent(10, 101, cat) == 0);
  prog.add_car_xp(101, 10, 1500, cat);
  CHECK(prog.part_discount_percent(10, 101, cat) == 10);
  prog.add_car_xp(101, 10, 3500, cat);  // total 5000 -> L2
  CHECK(prog.car_progress(101)->level == 2);
  CHECK(prog.part_discount_percent(10, 101, cat) == 20);
  prog.add_car_xp(101, 10, 10000, cat);  // total 15000 -> L3
  CHECK(prog.car_progress(101)->level == 3);
  CHECK(prog.part_discount_percent(10, 101, cat) == 30);
  prog.add_car_xp(101, 10, 15000, cat);  // total 30000 -> L4
  CHECK(prog.car_progress(101)->level == 4);
  CHECK(prog.part_discount_percent(10, 101, cat) == 50);
  prog.add_car_xp(101, 10, 15000, cat);  // total 45000 -> L5
  CHECK(prog.car_progress(101)->level == 5);
  CHECK(prog.part_discount_percent(10, 101, cat) == 100);
  // Driver Level 1..50 XP accumulation + starter-specific milestone prize car (Rewards_DriverLevelv3).
  const auto aw_lvl2 = prog.add_driver_xp(2000, cat);
  CHECK(prog.driver_level() >= 2);
  bool got_starter_101_reward = false;
  for (const auto& a : aw_lvl2) {
    if (a.driver_level == 2 && a.car_id == 201) got_starter_101_reward = true;
  }
  CHECK(got_starter_101_reward);
  const auto aw_max = prog.add_driver_xp(2030000, cat);
  CHECK(prog.driver_level() == 50);
  CHECK(!aw_max.empty());
  bool got_lvl50_car = false;
  for (const auto& a : aw_max) {
    if (a.driver_level == 50 && a.car_id == 250) got_lvl50_car = true;
  }
  CHECK(got_lvl50_car);
}
// 3. FM3-28: All 7 Single-Player Modes + Ghost Recording/Playback
void test_fm3_28_race_modes_and_ghost() {
  const auto cp = make_test_car_params();
  const auto circuit_data = make_synthetic_circuit(true, 64, 120.0);
  const race::MlpRacingLineProvider circuit_line(circuit_data);
  const auto p2p_data = make_synthetic_circuit(false, 40, 0.0);
  const race::MlpRacingLineProvider p2p_line(p2p_data);
  // 3a. CircuitRace: pit-stop consumables service + dirty-lap flag.
  {
    Fm3MotorsportRaceSession sess;
    Fm3RaceConfig cfg;
    cfg.mode = Fm3RaceMode::kCircuitRace;
    cfg.total_laps = 2;
    cfg.grid_size = 2;
    CHECK(sess.start(circuit_line, cfg));
    CHECK(sess.starting_grid().size() == 2u);
    drive::Vehicle v0(cp), v1(cp);
    v0.launch({circuit_data.line.points[0].x, 0.0, circuit_data.line.points[0].z}, 0.0, 25.0);
    v1.launch({circuit_data.line.points[1].x, 0.0, circuit_data.line.points[1].z}, 0.0, 22.0);
    std::array<drive::Vehicle*, 2> vehs{&v0, &v1};
    std::array<drive::ConsumablesState, 2> cons{};
    const drive::MotorsportTuning tuning{};
    drive::init_consumables(cons[0], cp, tuning, 55.0);
    drive::init_consumables(cons[1], cp, tuning, 55.0);
    cons[0].tyres[0].wear = 0.85;
    cons[0].fuel_liters = 10.0;
    sess.request_pit_stop(0);
    drive::FlatGround flat(0.0);
    for (int i = 0; i < 4000; ++i) {
      const auto step_out = sess.step(drive::Vehicle::kStep, vehs, cons, &tuning);
      drive::Input in = (!step_out.pit_override_inputs.empty() && step_out.pit_override_active[0])
                            ? step_out.pit_override_inputs[0]
                            : drive::Input{};
      v0.step(in, flat);
      if (sess.pit_controllers()[0].stops_completed > 0) break;
    }
    CHECK(sess.pit_controllers()[0].stops_completed >= 1u);
    CHECK(cons[0].tyres[0].wear < 0.05 && cons[0].fuel_liters > 50.0);
    sess.notify_wall_hit(0);
    const auto out = sess.step(0.05, vehs, cons, &tuning);
    CHECK(out.player_dirty_lap);
  }
  // 3b. PointToPoint (open spline completion).
  {
    Fm3MotorsportRaceSession sess;
    Fm3RaceConfig cfg;
    cfg.mode = Fm3RaceMode::kPointToPoint;
    cfg.total_laps = 1;
    cfg.grid_size = 1;
    CHECK(sess.start(p2p_line, cfg));
    drive::Vehicle v0(cp);
    std::array<drive::Vehicle*, 1> vehs{&v0};
    bool finished = false;
    for (size_t i = 0; i < p2p_data.line.points.size(); ++i) {
      const auto& pt = p2p_data.line.points[i];
      v0.launch({pt.x, pt.y, pt.z}, 0.0, 30.0);
      const auto out = sess.step(0.5, vehs);
      if (out.player_finished) {
        finished = true;
        break;
      }
    }
    CHECK(finished);
  }
  // 3c. MultiClass (both overall and per-class 1..N podium standings).
  {
    Fm3MotorsportRaceSession sess;
    Fm3RaceConfig cfg;
    cfg.mode = Fm3RaceMode::kMultiClass;
    cfg.total_laps = 2;
    cfg.grid_size = 4;
    cfg.car_classes = {7, 5, 7, 5};  // two R3 cars (0, 2) and two A-class cars (1, 3)
    CHECK(sess.start(circuit_line, cfg));
    drive::Vehicle v0(cp), v1(cp), v2(cp), v3(cp);
    // Order along spline: v2 (R3) furthest, then v0 (R3), then v3 (A), then v1 (A).
    v2.launch({circuit_data.line.points[20].x, 0.0, circuit_data.line.points[20].z}, 0.0, 40.0);
    v0.launch({circuit_data.line.points[15].x, 0.0, circuit_data.line.points[15].z}, 0.0, 35.0);
    v3.launch({circuit_data.line.points[10].x, 0.0, circuit_data.line.points[10].z}, 0.0, 30.0);
    v1.launch({circuit_data.line.points[5].x, 0.0, circuit_data.line.points[5].z}, 0.0, 25.0);
    std::array<drive::Vehicle*, 4> vehs{&v0, &v1, &v2, &v3};
    sess.step(0.1, vehs);
    const auto r3_standings = sess.standings_for_class(7);
    const auto a_standings = sess.standings_for_class(5);
    CHECK(r3_standings.size() == 2u && a_standings.size() == 2u);
    CHECK(r3_standings[0].car_index == 2 && r3_standings[0].class_position == 1);
    CHECK(r3_standings[1].car_index == 0 && r3_standings[1].class_position == 2);
    CHECK(a_standings[0].car_index == 3 && a_standings[0].class_position == 1 && a_standings[0].overall_position == 3);
    CHECK(a_standings[1].car_index == 1 && a_standings[1].class_position == 2 && a_standings[1].overall_position == 4);
  }
  // 3d. Drag: distance presets, Christmas tree, red-light DQ, and clean run ET + trap speed.
  {
    CHECK(std::fabs(drag_distance_meters(Fm3DragDistance::kEighthMile) - 201.168) < 1e-3);
    CHECK(std::fabs(drag_distance_meters(Fm3DragDistance::kQuarterMile) - 402.336) < 1e-3);
    CHECK(std::fabs(drag_distance_meters(Fm3DragDistance::kHalfMile) - 804.672) < 1e-3);
    CHECK(std::fabs(drag_distance_meters(Fm3DragDistance::kOneMile) - 1609.344) < 1e-3);
    Fm3MotorsportRaceSession sess;
    Fm3RaceConfig cfg;
    cfg.mode = Fm3RaceMode::kDrag;
    cfg.drag_distance = Fm3DragDistance::kQuarterMile;
    cfg.drag_tree_step_s = 0.5;
    cfg.grid_size = 2;
    CHECK(sess.start(p2p_line, cfg));
    drive::Vehicle clean_car(cp), jump_car(cp);
    clean_car.reset({0.0, 0.0, 0.0}, 0.0);
    jump_car.launch({3.0, 0.0, 0.0}, 0.0, 5.0);  // jumps before green!
    std::array<drive::Vehicle*, 2> vehs{&clean_car, &jump_car};
    // Advance through amber lights (1.5 s).
    for (int i = 0; i < 14; ++i) sess.step(0.1, vehs);
    CHECK(sess.drag_results()[1].red_light_dq);
    CHECK(!sess.drag_results()[0].red_light_dq);
    // Cross green at 1.5s, launch clean_car at 1.6s (reaction time ~0.1s).
    sess.step(0.1, vehs);  // t=1.5 -> Green
    sess.step(0.1, vehs);  // t=1.6 -> still stationary
    clean_car.launch({0.0, 0.0, 0.0}, 0.0, 45.0);
    for (int i = 0; i < 120; ++i) {
      sess.step(0.1, vehs);
      if (sess.drag_results()[0].finished) break;
    }
    const auto& r0 = sess.drag_results()[0];
    CHECK(r0.finished && !r0.red_light_dq);
    CHECK(r0.reaction_time_s > 0.05 && r0.reaction_time_s < 0.35);
    CHECK(r0.elapsed_time_s > 8.0 && r0.elapsed_time_s < 11.0);
    CHECK(r0.trap_speed_mph > 95.0);
  }
  // 3e. Drift: live slip-angle + speed + line multiplier, combo banking, and spin-out / wall-hit cancel.
  {
    Fm3MotorsportRaceSession sess;
    Fm3RaceConfig cfg;
    cfg.mode = Fm3RaceMode::kDrift;
    cfg.grid_size = 1;
    cfg.drift_score_scalar = 1.5;
    CHECK(sess.start(circuit_line, cfg));
    drive::Vehicle v(cp);
    std::array<drive::Vehicle*, 1> vehs{&v};
    // Facing +Z, moving diagonally (~35 deg slip) at 25 m/s.
    v.reset({circuit_data.line.points[0].x, 0.0, circuit_data.line.points[0].z}, 0.0);
    v.set_velocity({14.0, 0.0, 20.0}, {0.0, 0.0, 0.0});
    for (int i = 0; i < 10; ++i) sess.step(0.1, vehs);
    CHECK(sess.drift_states()[0].current_combo_points > 100.0);
    // Straighten out cleanly for > 0.5s -> combo banks.
    v.set_velocity({0.0, 0.0, 25.0}, {0.0, 0.0, 0.0});
    for (int i = 0; i < 8; ++i) sess.step(0.1, vehs);
    CHECK(sess.drift_states()[0].combos_banked == 1u);
    CHECK(sess.drift_states()[0].banked_points > 100.0);
    CHECK(sess.drift_states()[0].current_combo_points == 0.0);
    // Start another drift combo then trigger wall hit -> cancelled without adding to banked.
    const double banked_before = sess.drift_states()[0].banked_points;
    v.set_velocity({14.0, 0.0, 20.0}, {0.0, 0.0, 0.0});
    for (int i = 0; i < 5; ++i) sess.step(0.1, vehs);
    CHECK(sess.drift_states()[0].current_combo_points > 0.0);
    sess.notify_wall_hit(0);
    CHECK(sess.drift_states()[0].current_combo_points == 0.0);
    CHECK(sess.drift_states()[0].combos_cancelled == 1u);
    CHECK(std::fabs(sess.drift_states()[0].banked_points - banked_before) < 1e-6);
    // Start another combo then spin out (> 85 deg slip) -> cancelled!
    v.set_velocity({14.0, 0.0, 20.0}, {0.0, 0.0, 0.0});
    for (int i = 0; i < 5; ++i) sess.step(0.1, vehs);
    CHECK(sess.drift_states()[0].current_combo_points > 0.0);
    v.set_velocity({5.0, 0.0, -15.0}, {0.0, 0.0, 0.0});  // > 100 deg slip = spin-out
    sess.step(0.1, vehs);
    CHECK(sess.drift_states()[0].current_combo_points == 0.0);
    CHECK(sess.drift_states()[0].combos_cancelled == 2u);
  }
  // 3f. TimeTrial / HotLap: clean/dirty certification, .seg sector split deltas, ghost recording + playback.
  {
    Fm3MotorsportRaceSession sess;
    Fm3RaceConfig cfg;
    cfg.mode = Fm3RaceMode::kTimeTrial;
    cfg.grid_size = 1;
    cfg.player_car_id = 103;
    CHECK(sess.start(circuit_line, cfg));
    drive::Vehicle v(cp);
    std::array<drive::Vehicle*, 1> vehs{&v};
    // Drive Lap 1 cleanly at dt = 0.20s per point (~12.8s lap).
    for (size_t i = 0; i <= circuit_data.line.points.size(); ++i) {
      const auto& pt = circuit_data.line.points[i % circuit_data.line.points.size()];
      v.launch({pt.x, pt.y, pt.z}, 0.0, 40.0);
      sess.step(0.20, vehs);
    }
    CHECK(sess.time_trial().certified_clean_laps == 1u);
    CHECK(sess.time_trial().best_clean_lap_s > 10.0);
    CHECK(sess.best_ghost().valid() && sess.best_ghost().clean);
    // Verify ghost playback interpolation & serialization round-trip.
    Fm3GhostSample gs{};
    CHECK(sess.sample_ghost(sess.best_ghost().lap_time_s * 0.5, gs));
    CHECK(gs.speed_ms > 30.0);
    const std::string ghost_txt = serialize_ghost_lap(sess.best_ghost());
    Fm3GhostLap reparsed;
    std::string gerr;
    CHECK(parse_ghost_lap(ghost_txt, reparsed, &gerr));
    CHECK(reparsed.samples.size() == sess.best_ghost().samples.size());
    // Drive Lap 2 faster (dt = 0.15s per point) -> negative sector split deltas + faster best clean lap!
    const double lap1_best = sess.time_trial().best_clean_lap_s;
    for (size_t i = 1; i <= circuit_data.line.points.size(); ++i) {
      const auto& pt = circuit_data.line.points[i % circuit_data.line.points.size()];
      v.launch({pt.x, pt.y, pt.z}, 0.0, 50.0);
      const auto out = sess.step(0.15, vehs);
      if (i == 25) {
        CHECK(sess.time_trial().sector_deltas_s[0] < 0.0);
        CHECK(out.has_ghost_sample);
      }
    }
    CHECK(sess.time_trial().certified_clean_laps == 2u);
    CHECK(sess.time_trial().best_clean_lap_s < lap1_best);
  }
  // 3g. FreePlay / QuickRace configurable run.
  {
    Fm3MotorsportRaceSession sess;
    Fm3RaceConfig cfg;
    cfg.mode = Fm3RaceMode::kFreePlay;
    cfg.track_name = "MapleValley";
    cfg.ribbon_name = "ribbon_01";
    cfg.total_laps = 4;
    cfg.grid_size = 6;
    cfg.ai_difficulty = Fm3AiDifficulty::kHard;
    CHECK(sess.start(circuit_line, cfg));
    CHECK(sess.active() && sess.starting_grid().size() == 6u);
  }
}
// 4. FM3-29: carperfpred.bin MLP, PI.xml Benchmarks, Upgrade Shop & Tuning Store
void test_fm3_29_tuning_pi_and_upgrades() {
  // 4a. carperfpred.bin exact 7,297-byte binary round-trip + manual forward-pass parity.
  {
    const auto synth = Fm3CarPerfPredModel::make_synthetic();
    const auto bytes = serialize_car_perf_pred(synth);
    CHECK(bytes.size() == Fm3CarPerfPredModel::kExpectedRetailBytes);
    CHECK(bytes.size() == 7297u);
    Fm3CarPerfPredModel parsed;
    std::string err;
    CHECK(parse_car_perf_pred(bytes, parsed, &err));
    CHECK(parsed.valid() && parsed.weights.size() == 891u);
    CHECK(parsed.input_dim == 18 && parsed.h0_size == 30 && parsed.h1_size == 10 && parsed.out_size == 1);
    std::array<double, 18> x{};
    for (size_t i = 0; i < 18; ++i) x[i] = 0.05 * double(i + 1);
    const double pred = predict_car_perf(parsed, x);
    // Independent manual forward pass verification.
    size_t wi = 0;
    std::array<double, 30> h0{};
    for (size_t j = 0; j < 30; ++j) {
      double s = 0.0;
      for (size_t k = 0; k < 18; ++k) s += parsed.weights[wi++] * x[k];
      s += parsed.weights[wi++];
      h0[j] = std::tanh(s);
    }
    std::array<double, 10> h1{};
    for (size_t j = 0; j < 10; ++j) {
      double s = 0.0;
      for (size_t k = 0; k < 30; ++k) s += parsed.weights[wi++] * h0[k];
      s += parsed.weights[wi++];
      h1[j] = std::tanh(s);
    }
    double ref_out = 0.0;
    for (size_t k = 0; k < 10; ++k) ref_out += parsed.weights[wi++] * h1[k];
    ref_out += parsed.weights[wi++];
    CHECK(wi == 891u);
    CHECK(std::fabs(pred - ref_out) < 1e-12);
  }
  // 4b. PI.xml VFS loading + FM3 11-band benchmarks + TuningStore live recalculation + persistence.
  {
    const auto pi_cfg = garage::synthetic_pi_config();
    const auto bands = default_fm3_class_bands();
    CHECK(bands.size() == 11u);
    const auto mlp = Fm3CarPerfPredModel::make_synthetic();
    const auto base_params = make_test_car_params(420.0, 1350.0);
    cars::CarPhysics phys{};
    const auto bm_stock = compute_fm3_benchmarks(base_params, phys, pi_cfg, bands, &mlp);
    CHECK(bm_stock.pi.shown_pi >= 100 && bm_stock.pi.shown_pi <= 999);
    CHECK(bm_stock.top_speed_mph > 100.0);
    CHECK(bm_stock.quarter_mile_s > 7.0 && bm_stock.quarter_mile_s < 20.0);
    CHECK(bm_stock.quarter_mile_trap_mph > 70.0);
    CHECK(bm_stock.has_mlp_score && std::isfinite(bm_stock.mlp_perf_score));
    // MotorsportTuning <-> CarTune round-trip & live benchmark change.
    drive::MotorsportTuning tune{};
    tune.final_drive = 4.65;
    tune.downforce_front_n = 950.0;
    tune.downforce_rear_n = 1350.0;
    tune.tyre_psi_front = 28.5;
    tune.tyre_psi_rear = 27.5;
    const drive::CarTune ct = Fm3TuningStore::to_car_tune(tune);
    const drive::MotorsportTuning roundtrip = Fm3TuningStore::from_car_tune(ct);
    CHECK(std::fabs(roundtrip.final_drive - 4.65) < 1e-6);
    CHECK(std::fabs(roundtrip.tyre_psi_front - 28.5) < 1e-6);
    CHECK(std::fabs(roundtrip.downforce_rear_n - 1350.0) < 1e-3);
    const auto bm_tuned = Fm3TuningStore::recalculate_benchmarks(base_params, phys, tune, pi_cfg, bands, &mlp);
    CHECK(std::fabs(bm_tuned.quarter_mile_s - bm_stock.quarter_mile_s) > 1e-3 ||
          std::fabs(bm_tuned.pi.lap_time_s - bm_stock.pi.lap_time_s) > 1e-3);
    // Save/Load/List/Delete named tunes under state_root/games/fm3/tunes/.
    TempDir tmp("tunes");
    Fm3TuningStore store;
    Fm3NamedTune named{"Laguna Grip Setup", 103, "High downforce Laguna Seca tune", tune};
    std::string err;
    CHECK(store.save_setup(tmp.path, named, &err));
    const auto list = store.list_setups(tmp.path);
    CHECK(list.size() == 1u && list[0] == "laguna_grip_setup");
    Fm3NamedTune loaded;
    CHECK(store.load_setup(tmp.path, "Laguna Grip Setup", loaded, &err));
    CHECK(loaded.car_id == 103 && std::fabs(loaded.tuning.final_drive - 4.65) < 1e-6);
    CHECK(store.delete_setup(tmp.path, "Laguna Grip Setup", &err));
    CHECK(store.list_setups(tmp.path).empty());
  }
  // 4c. Fm3UpgradeShop with progressive Affinity Discounts (0%, 50%, 100%), swaps & Quick Upgrade.
  {
    const Fm3CareerCatalog cat = Fm3CareerCatalog::make_synthetic();
    const auto bands = default_fm3_class_bands();
    Fm3ProgressionSystem prog;
    Fm3UpgradeShop shop;
    garage::Garage g;
    int64_t credits = 100000;
    int64_t gid = 0;
    CHECK(garage::buy_car(g, 101, 15000, 0.25, 1, 0, {{"Brakes", 1}, {"SingleTurbo", -1}}, credits, &gid));
    CHECK(credits == 85000);
    // At 0% discount, 4000 CR turbo costs 4000 CR.
    CHECK(shop.quote_part_price(4000, 10, 101, prog, cat) == 4000);
    // Reach Car Level 4 (50% discount) -> 4000 CR part costs 2000 CR.
    prog.add_car_xp(101, 10, 30000, cat);
    CHECK(shop.quote_part_price(4000, 10, 101, prog, cat) == 2000);
    // Install forced-induction swap (SingleTurbo enum 25) -> clears conflicting aspiration slots & charges 2000 CR.
    cars::PartRow turbo{25, "List_UpgradeSingleTurbo", 2501, 3, false, 4000, 10};
    const auto fit = shop.install_part(g, gid, 10, turbo, "SingleTurbo", prog, cat, credits);
    CHECK(fit.ok && fit.rekeyed && fit.charged == 2000 && credits == 83000);
    CHECK(g.find(gid)->slots["TwinTurbo"] == -1);
    // Reach Car Level 5 (100% discount) -> Quick Upgrade to Class C (class_id 3) is completely free (0 CR)!
    prog.add_car_xp(101, 10, 15000, cat);
    CHECK(shop.quote_part_price(9000, 10, 101, prog, cat) == 0);
    std::vector<Fm3SyntheticUpgradePart> parts = {
        {cars::PartRow{0, "List_UpgradeEngine", 1001, 3, false, 12000, 10}, "Engine", 100, 0.10},
        {cars::PartRow{4, "List_UpgradeBrakes", 1002, 3, false, 3500, 10}, "Brakes", 40, 0.04},
        {cars::PartRow{11, "List_UpgradeTireCompound", 1003, 3, false, 5000, 10}, "TireCompound", 35, 0.035},
    };
    const auto plan = shop.plan_quick_upgrade_synthetic(g, gid, 10, 3, parts, prog, cat, bands);
    CHECK(plan.ok && plan.discount_percent == 100 && plan.total_cost == 0);
    CHECK(plan.end_shown_pi >= 351 && plan.end_shown_pi <= 425);
    std::string msg;
    CHECK(shop.apply_quick_upgrade_synthetic(g, gid, 10, plan, prog, cat, credits, bands, &msg));
    CHECK(credits == 83000);  // 100% discount!
    CHECK(g.find(gid)->class_id == 3);
  }
}
// 5. FM3-32: Native Career Save Round-Trip, Fm3ProfileImporter & Fm3MotorsportSession
void test_fm3_32_save_importer_and_session() {
  // 5a. Native save round-trip under state_root/games/fm3/saves/default/.
  {
    TempDir tmp("save_rt");
    Fm3CareerSave save;
    save.season.year = 3;
    save.season.week = 14;
    save.season.day_of_week = 6;
    save.season.current_target_class = 5;
    save.season.championships_won = 2;
    save.credits = 245000;
    save.total_winnings = 410000;
    save.driver_level = 18;
    save.driver_xp = 310000;
    save.last_rewarded_level = 18;
    save.initial_car_id = 101;
    save.awarded_prize_cars = {201, 205, 210};
    save.car_progress = {{103, 30, 48000, 5}};
    save.manufacturer_affinity = {{30, 48000, 5}};
    save.event_results = {{507, 1, Fm3Trophy::kGold, 3, 3}, {57, 2, Fm3Trophy::kSilver, 3, 3}};
    save.stats = {25, 19, 23, 185400.5, 89.4};
    save.difficulty.abs = false;
    save.difficulty.tcs = false;
    save.difficulty.damage = Fm3DamageMode::kSimulation;
    int64_t cr = 500000;
    garage::buy_car(save.garage, 103, 95000, 0.58, 5, 2, {{"Brakes", 301}}, cr);
    Fm3NamedTune nt;
    nt.name = "A-Class Track";
    nt.car_id = 103;
    nt.tuning.final_drive = 4.10;
    save.saved_tunes.push_back(nt);
    Fm3GhostLap gl;
    gl.track_id = "LagunaSeca/ribbon_00";
    gl.car_id = 103;
    gl.lap_time_s = 91.234;
    gl.clean = true;
    gl.samples = {
        {0.0, {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0, 1.0}, 45.0, 0.0},
        {91.234, {0.0, 0.0, 10.0}, {0.0, 0.0, 0.0, 1.0}, 48.0, 0.05},
    };
    save.ghosts.push_back(gl);
    std::string err;
    CHECK(save_fm3_career(tmp.path, save, &err));
    CHECK(fs::exists(fm3_save_directory(tmp.path) / "fm3_career.txt"));
    CHECK(fs::exists(fm3_save_directory(tmp.path) / "garage.txt"));
    Fm3CareerSave loaded;
    CHECK(load_fm3_career(tmp.path, loaded, &err));
    CHECK(loaded.season.year == 3 && loaded.season.week == 14 && loaded.season.championships_won == 2);
    CHECK(loaded.credits == 245000 && loaded.driver_level == 18 && loaded.driver_xp == 310000);
    CHECK(loaded.initial_car_id == 101 && loaded.awarded_prize_cars.size() == 3u);
    CHECK(loaded.car_progress.size() == 1u && loaded.car_progress[0].level == 5);
    CHECK(loaded.manufacturer_affinity.size() == 1u && loaded.manufacturer_affinity[0].level == 5);
    CHECK(loaded.event_results.size() == 2u && loaded.event_results[0].trophy == Fm3Trophy::kGold);
    CHECK(loaded.difficulty.damage == Fm3DamageMode::kSimulation && !loaded.difficulty.abs);
    CHECK(loaded.garage.cars.size() == 1u && loaded.garage.cars[0].car_id == 103);
    CHECK(loaded.saved_tunes.size() == 1u && std::fabs(loaded.saved_tunes[0].tuning.final_drive - 4.10) < 1e-6);
    CHECK(loaded.ghosts.size() == 1u && std::fabs(loaded.ghosts[0].lap_time_s - 91.234) < 1e-3);
  }
  // 5b. Synthetic Fm3ProfileImporter (read-only Cobalt Shift / FM3-ReGPU / Xenia export).
  {
    TempDir tmp("profile_import");
    profile::Body body;
    profile::set_field_int(body.fields, "Main/Credits", 175000);
    profile::set_field_int(body.fields, "Main/TotalWinnings", 320000);
    profile::set_field_int(body.fields, "Main/DriverXP", 125000);
    profile::set_field_int(body.fields, "Main/Level", 12);
    profile::set_field_int(body.fields, "Main/InitialCarId", 101);
    profile::set_field_int(body.fields, "Main/CareerCar", 2);
    profile::set_field_int(body.fields, "Main/NumRaces", 14);
    profile::set_field_int(body.fields, "Main/NumVictories", 11);
    profile::set_field_int(body.fields, "Main/NumPodiums", 13);
    profile::set_field_double(body.fields, "Main/TotalDistanceDriven", 95000.0);
    profile::set_field_double(body.fields, "Main/TopSpeed", 78.5);
    const auto body_bytes = profile::serialize_body(body);
    {
      std::ofstream f(tmp.path / "ForzaProfile.body", std::ios::binary);
      f.write(reinterpret_cast<const char*>(body_bytes.data()), static_cast<std::streamsize>(body_bytes.size()));
    }
    const auto pdb_bytes = build_sqlite_bytes(R"(
      CREATE TABLE Career_Garage (Id INTEGER PRIMARY KEY, CarId INTEGER, MakeId INTEGER, PerformanceIndex REAL,
        ClassId INTEGER, ColorIndex INTEGER, PartsValue INTEGER, Lvl INTEGER, XP INTEGER, Brakes INTEGER,
        Tuning_finalDrive REAL);
      INSERT INTO Career_Garage VALUES (1,101,10,0.26,1,0,2500,5,48000,1002,4.15);
      INSERT INTO Career_Garage VALUES (2,103,30,0.58,5,3,8000,3,16500,3002,3.85);
      CREATE TABLE Career_PurchasedParts (GarageId INTEGER, PartEnum INTEGER, PartId INTEGER, ManufacturerId INTEGER, PricePaid INTEGER);
      INSERT INTO Career_PurchasedParts VALUES (1,4,1002,10,1200),(2,4,3002,30,4000);
      CREATE TABLE Career_EventResults (EventId INTEGER, BestPlace INTEGER, RacesCompleted INTEGER);
      INSERT INTO Career_EventResults VALUES (507,1,3),(57,2,3);
      CREATE TABLE Career_RaceResults (RaceId INTEGER, BestPlace INTEGER);
      INSERT INTO Career_RaceResults VALUES (9001,1),(9002,1),(9003,2);
    )");
    {
      std::ofstream f(tmp.path / "PlayerDatabase.sqlite", std::ios::binary);
      f.write(reinterpret_cast<const char*>(pdb_bytes.data()), static_cast<std::streamsize>(pdb_bytes.size()));
    }
    Fm3ProfileImporter importer;
    CHECK(importer.importer_id() == "fm3_plaintext");
    CHECK(importer.source_game_id() == "fm3");
    CHECK(importer.can_import(tmp.path));
    Fm3CareerSave imported_career;
    profile::ProfileImportResult generic_res;
    std::string err;
    CHECK(importer.import_fm3_career(tmp.path, imported_career, &generic_res, &err));
    CHECK(generic_res.ok && generic_res.source_game_id == "fm3");
    CHECK(imported_career.credits == 175000 && imported_career.driver_level == 12 &&
          imported_career.driver_xp == 125000);
    CHECK(imported_career.garage.cars.size() == 2u && imported_career.garage.selected == 2);
    CHECK(imported_career.garage.bought.size() == 2u);
    CHECK(imported_career.car_progress.size() == 2u && imported_career.car_progress[0].level == 5 &&
          imported_career.car_progress[0].xp == 48000);
    CHECK(imported_career.event_results.size() == 2u && imported_career.event_results[0].trophy == Fm3Trophy::kGold);
    CHECK(imported_career.race_results.size() == 3u);
    CHECK(std::fabs(imported_career.garage.cars[0].tune.final_drive - 4.15) < 1e-4);
    // Also check IProfileImporter polymorphic entry point.
    const profile::IProfileImporter& iface = importer;
    const auto poly_res = iface.import_read_only(tmp.path);
    CHECK(poly_res.ok && poly_res.save.credits == 175000 && poly_res.garage.cars.size() == 2u);
  }
  // 5c. Unified Fm3MotorsportSession facade end-to-end.
  {
    TempDir tmp("session_e2e");
    shift::vfs::VirtualFileSystem empty_vfs;
    Fm3MotorsportSession session;
    std::string err;
    CHECK(session.init(empty_vfs, tmp.path, &err));
    CHECK(session.initialized());
    const auto circuit_data = make_synthetic_circuit(true, 32, 100.0);
    const race::MlpRacingLineProvider line(circuit_data);
    Fm3RaceConfig cfg;
    cfg.track_name = "LagunaSeca";
    cfg.total_laps = 1;
    cfg.grid_size = 1;
    CHECK(session.start_mode(Fm3RaceMode::kCircuitRace, line, cfg));
    const auto cp = make_test_car_params();
    drive::Vehicle v(cp);
    v.launch({circuit_data.line.points[0].x, 0.0, circuit_data.line.points[0].z}, 0.0, 30.0);
    std::array<drive::Vehicle*, 1> vehs{&v};
    std::array<drive::ConsumablesState, 1> cons{};
    drive::init_consumables(cons[0], cp, session.active_tuning());
    session.step(0.1, vehs, cons);
    const std::string hud = session.hud_summary();
    CHECK(hud.find("FM3") != std::string::npos && hud.find("CircuitRace") != std::string::npos);
    const auto award = session.complete_current_race(1010, 101, 10);
    CHECK(award.payout.total_cr > 0 && session.progression().credits() > 0);
    CHECK(session.save(&err));
    // Re-init fresh session from same state_root and verify restored progression!
    Fm3MotorsportSession reloaded;
    CHECK(reloaded.init(empty_vfs, tmp.path, &err));
    CHECK(reloaded.progression().credits() == session.progression().credits());
    CHECK(reloaded.event_list().trophy_for(1010) == Fm3Trophy::kGold);
  }
}
// 6. FM3-14: Surface Physics Table (`surfaceTypes.xml`) & Vehicle Modifiers
void test_fm3_14_surface_physics() {
  // 6a. FM3 default surface table (asphalt, rumble curb, concrete, grass, gravel trap, dirt, wall).
  {
    const auto fm3 = drive::SurfacePhysicsTable::make_fm3_defaults();
    CHECK(fm3.size() >= 7u);
    const auto& asphalt = fm3.lookup_by_name("Asphalt");
    const auto& curb = fm3.lookup_by_name("RumbleStrip");
    const auto& concrete = fm3.lookup_by_name("Concrete");
    const auto& grass = fm3.lookup_by_name("Grass");
    const auto& gravel = fm3.lookup_by_name("Gravel");
    const auto& dirt = fm3.lookup_by_name("Dirt");
    const auto& wall = fm3.lookup_by_name("Wall");
    CHECK(asphalt.category == drive::SurfaceCategory::kAsphalt);
    CHECK(std::fabs(asphalt.grip_mult - 1.00) < 1e-6);
    CHECK(curb.category == drive::SurfaceCategory::kRumbleCurb);
    CHECK(std::fabs(curb.grip_mult - 0.92) < 1e-6 && curb.rumble_amp >= 0.30 && curb.rumble_hz >= 35.0);
    CHECK(concrete.category == drive::SurfaceCategory::kConcrete && std::fabs(concrete.grip_mult - 0.96) < 1e-6);
    CHECK(grass.category == drive::SurfaceCategory::kGrass && grass.grip_mult < 0.65 &&
          grass.rolling_resistance > asphalt.rolling_resistance * 3.0);
    CHECK(gravel.category == drive::SurfaceCategory::kGravelTrap && std::fabs(gravel.grip_mult - 0.42) < 1e-6 &&
          gravel.rolling_resistance >= 0.135);
    CHECK(dirt.category == drive::SurfaceCategory::kDirt && std::fabs(dirt.grip_mult - 0.62) < 1e-6);
    CHECK(wall.category == drive::SurfaceCategory::kWall && std::fabs(wall.grip_mult - 0.30) < 1e-6);
    // Lookup by numeric ID and ground material classification.
    CHECK(fm3.lookup(gravel.id).category == drive::SurfaceCategory::kGravelTrap);
    CHECK(fm3.classify_from_ground_material(static_cast<uint8_t>(gravel.id), false).category ==
          drive::SurfaceCategory::kGravelTrap);
    CHECK(fm3.classify_from_ground_material(static_cast<uint8_t>(dirt.id), true).grip_mult > dirt.grip_mult);
  }
  // 6b. FH2 off-road default surface table (asphalt, cobble, dirt, grass, vineyard, gravel).
  {
    const auto fh2 = drive::SurfacePhysicsTable::make_fh2_offroad_defaults();
    CHECK(fh2.size() >= 6u);
    const auto& asphalt = fh2.lookup_by_name("Asphalt");
    const auto& cobble = fh2.lookup_by_name("Cobble");
    const auto& dirt = fh2.lookup_by_name("Dirt");
    const auto& grass = fh2.lookup_by_name("Grass");
    const auto& vineyard = fh2.lookup_by_name("Vineyard");
    const auto& gravel = fh2.lookup_by_name("Gravel");
    CHECK(std::fabs(asphalt.grip_mult - 1.00) < 1e-6);
    CHECK(cobble.category == drive::SurfaceCategory::kCobble && std::fabs(cobble.grip_mult - 0.91) < 1e-6 &&
          std::fabs(cobble.rumble_hz - 28.0) < 1e-6);
    CHECK(dirt.category == drive::SurfaceCategory::kDirt && std::fabs(dirt.grip_mult - 0.76) < 1e-6 &&
          dirt.dust_weight >= 0.80f);
    CHECK(grass.category == drive::SurfaceCategory::kGrass && std::fabs(grass.grip_mult - 0.68) < 1e-6 &&
          grass.dust_weight >= 0.60f);
    CHECK(vineyard.category == drive::SurfaceCategory::kVineyard && std::fabs(vineyard.grip_mult - 0.62) < 1e-6 &&
          vineyard.dust_weight >= 0.85f);
    CHECK(gravel.category == drive::SurfaceCategory::kGravelTrap && std::fabs(gravel.grip_mult - 0.64) < 1e-6 &&
          gravel.dust_weight >= 0.90f);
    const auto vine_classified = fh2.classify_from_ground_material(static_cast<uint8_t>(vineyard.id), true);
    CHECK(vine_classified.category == drive::SurfaceCategory::kVineyard && vine_classified.dust_weight >= 0.85f);
  }
  // 6c. XML parser on synthetic FM3-schema `surfaceTypes.xml` + invalid input rejection.
  {
    constexpr std::string_view kSyntheticFm3Xml = R"(<?xml version="1.0" ?>
<Root>
  <!-- Synthetic FM3-style surfaceTypes.xml -->
  <SurfaceCategories>
    <HardWorld />
    <SoftWorld />
    <RumbleStrip />
  </SurfaceCategories>
  <SurfaceTypes>
    <Asphalt Category="HardWorld">
      <Friction>
        <FrictionScale value="1.0" />
        <VelDepFriction>
          <LongCoeff value="0.01" />
        </VelDepFriction>
      </Friction>
      <Bumpiness>
        <NoiseType value="None" />
        <Frequency value="0.12" />
        <Rumble value="0.0" />
      </Bumpiness>
      <SkidData>
        <SmokeType Smoke="1" Dust="0" Grass="0" Dirt="0" />
      </SkidData>
    </Asphalt>
    <RumbleStrip Category="RumbleStrip">
      <Friction>
        <FrictionScale value="0.92" />
        <VelDepFriction>
          <LongCoeff value="0.02" />
        </VelDepFriction>
      </Friction>
      <Bumpiness>
        <NoiseType value="SinWave" />
        <Frequency value="1.9" />
        <Rumble value="0.35" />
      </Bumpiness>
      <SkidData>
        <SmokeType Smoke="0.3" Dust="0" Grass="0" Dirt="0" />
      </SkidData>
    </RumbleStrip>
    <Gravel Category="SoftWorld">
      <Friction>
        <FrictionScale value="0.45" />
        <VelDepFriction>
          <LongCoeff value="5.0" />
        </VelDepFriction>
      </Friction>
      <Bumpiness>
        <NoiseType value="HeightGrid" />
        <Frequency value="2.4" />
        <Rumble value="0.40" />
      </Bumpiness>
      <SkidData>
        <SmokeType Smoke="0" Dust="0" Grass="0" Dirt="1" />
      </SkidData>
    </Gravel>
    <ConcreteBarrier Category="HardWorld">
      <Friction>
        <FrictionScale value="0.2" />
        <VelDepFriction>
          <LongCoeff value="0.01" />
        </VelDepFriction>
      </Friction>
      <Bumpiness>
        <NoiseType value="None" />
        <Frequency value="3.5" />
        <Rumble value="0.0" />
      </Bumpiness>
    </ConcreteBarrier>
  </SurfaceTypes>
</Root>)";
    drive::SurfacePhysicsTable parsed;
    std::string err;
    CHECK(drive::parse_surface_types_xml(kSyntheticFm3Xml, parsed, &err));
    CHECK(parsed.size() == 4u);
    const auto& p_asphalt = parsed.lookup(0);
    const auto& p_curb = parsed.lookup_by_name("RumbleStrip");
    const auto& p_gravel = parsed.lookup_by_name("Gravel");
    const auto& p_wall = parsed.lookup_by_name("ConcreteBarrier");
    CHECK(p_asphalt.category == drive::SurfaceCategory::kAsphalt && std::fabs(p_asphalt.grip_mult - 1.0) < 1e-6);
    CHECK(p_asphalt.rumble_amp == 0.0 && p_asphalt.rumble_hz == 0.0 && p_asphalt.smoke_weight > 0.9f);
    CHECK(p_curb.category == drive::SurfaceCategory::kRumbleCurb && p_curb.rumble_amp >= 0.34 &&
          p_curb.rumble_hz >= 30.0);
    CHECK(p_gravel.category == drive::SurfaceCategory::kGravelTrap && p_gravel.grip_mult < 0.50 &&
          p_gravel.rolling_resistance > 0.13 && p_gravel.dust_weight >= 0.95f && p_gravel.smoke_weight == 0.0f);
    CHECK(p_wall.category == drive::SurfaceCategory::kWall && std::fabs(p_wall.grip_mult - 0.2) < 1e-6);
    // Reject malformed / empty XML cleanly.
    drive::SurfacePhysicsTable bad;
    CHECK(!drive::parse_surface_types_xml("", bad, &err));
    CHECK(!drive::parse_surface_types_xml("<Root></Root>", bad, &err));
  }
  // 6d. `surface_to_vehicle_mods`: gravel trap reduces tyre grip & increases drag vs asphalt,
  //     producing measurably stronger deceleration in 360 Hz vehicle physics.
  {
    const auto fm3 = drive::SurfacePhysicsTable::make_fm3_defaults();
    const auto& asphalt = fm3.lookup_by_name("Asphalt");
    const auto& gravel = fm3.lookup_by_name("Gravel");
    drive::DamageMods base{};
    const drive::DamageMods mods_asphalt = drive::surface_to_vehicle_mods(asphalt, base);
    const drive::DamageMods mods_gravel = drive::surface_to_vehicle_mods(gravel, base);
    CHECK(std::fabs(mods_asphalt.tyre_grip[0] - 1.0) < 1e-6);
    CHECK(std::fabs(mods_asphalt.aero_drag - 1.0) < 1e-6);
    for (size_t w = 0; w < 4; ++w) {
      CHECK(mods_gravel.tyre_grip[w] < mods_asphalt.tyre_grip[w] * 0.5);
    }
    CHECK(mods_gravel.aero_drag > mods_asphalt.aero_drag * 2.5);
    const auto cp = make_test_car_params();
    drive::Vehicle v_asphalt(cp), v_gravel(cp);
    v_asphalt.launch({0.0, 0.0, 0.0}, 0.0, 42.0);
    v_gravel.launch({0.0, 0.0, 0.0}, 0.0, 42.0);
    v_asphalt.set_damage_mods(mods_asphalt);
    v_gravel.set_damage_mods(mods_gravel);
    drive::FlatGround flat(0.0);
    const drive::Input coast{};
    for (int i = 0; i < 240; ++i) {
      v_asphalt.step(coast, flat);
      v_gravel.step(coast, flat);
    }
    CHECK(v_gravel.speed() < v_asphalt.speed() - 2.0);
  }
}
// 7. FM3-18 / FM3-21: Multi-Class Circuit AI & Blue-Flag Passing Simulation
void test_fm3_18_21_multiclass_ai_blue_flag() {
  // 1,000 m Mulsanne-style straight with 5 m spline spacing and 7 m half-width.
  race::MlpCircuitData straight_data;
  straight_data.track_stem = "SynLeMansStraight";
  straight_data.closed = false;
  straight_data.line.closed = false;
  straight_data.line.points.resize(200);
  for (size_t i = 0; i < 200; ++i) {
    race::AiLinePoint pt{};
    pt.x = 0.0f;
    pt.y = 0.0f;
    pt.z = static_cast<float>(double(i) * 5.0);
    pt.lx = 7.0f;
    pt.ly = 0.0f;
    pt.lz = 0.0f;
    pt.offset = 0.0f;
    straight_data.line.points[i] = pt;
  }
  const race::MlpRacingLineProvider straight_line(straight_data);
  // 7a. Backwards-compatible single-class default leaves blue-flag telemetry inactive.
  {
    const auto cp = make_test_car_params();
    drive::Vehicle v0(cp), v1(cp);
    v0.launch({0.0, 0.0, 20.0}, 0.0, 35.0);
    v1.launch({0.0, 0.0, 50.0}, 0.0, 35.0);
    race::UnifiedSplineAiBrain single_brain(straight_line);
    std::array<const drive::Vehicle*, 2> field{&v0, &v1};
    const auto in = single_brain.compute_input(0, v0, field, nullptr, nullptr, drive::Vehicle::kStep);
    CHECK(std::isfinite(in.steer) && std::isfinite(in.throttle));
    CHECK(!single_brain.last_blue_flag().blue_flag_active);
    CHECK(!single_brain.last_blue_flag().overtaking_slower_class);
    CHECK(std::fabs(single_brain.last_blue_flag().lateral_yield_offset_m) < 1e-9);
  }
  // 7b. Multi-class Le Mans straight simulation: LMP1 (tier 3) cleanly overtakes GT2 (tier 1)
  //     with blue-flag yielding on GT2, passing lane on LMP1, and zero contact.
  {
    const auto lmp1_params = make_test_car_params(680.0, 950.0);
    const auto gt2_params = make_test_car_params(420.0, 1350.0);
    drive::Vehicle lmp1(lmp1_params);
    drive::Vehicle gt2(gt2_params);
    lmp1.set_ai_controls(true);
    gt2.set_ai_controls(true);
    // Start nose-to-tail 38 m apart on the racing line.
    lmp1.launch({0.0, 0.0, 20.0}, 0.0, 52.0);
    gt2.launch({0.0, 0.0, 58.0}, 0.0, 34.0);
    race::AiDriverProfile lmp1_prof;
    lmp1_prof.skill = 0.95;
    lmp1_prof.aggression = 0.75;
    lmp1_prof.race_class_tier = 3;
    lmp1_prof.class_pace_scale = 1.05;
    lmp1_prof.yield_under_blue_flag = true;
    race::AiDriverProfile gt2_prof;
    gt2_prof.skill = 0.85;
    gt2_prof.aggression = 0.45;
    gt2_prof.race_class_tier = 1;
    gt2_prof.class_pace_scale = 0.78;
    gt2_prof.yield_under_blue_flag = true;
    race::UnifiedSplineAiBrain lmp1_brain(straight_line, lmp1_prof);
    race::UnifiedSplineAiBrain gt2_brain(straight_line, gt2_prof);
    const std::vector<int> class_tiers{3, 1};
    lmp1_brain.set_field_class_tiers(class_tiers);
    gt2_brain.set_field_class_tiers(class_tiers);
    std::array<const drive::Vehicle*, 2> field_const{&lmp1, &gt2};
    std::array<drive::Vehicle*, 2> field_mut{&lmp1, &gt2};
    drive::FlatGround flat(0.0);
    bool saw_lmp1_overtaking = false;
    bool saw_gt2_blue_flag = false;
    bool saw_gt2_lateral_yield = false;
    uint32_t total_contacts = 0;
    double min_pass_clearance_m = 1e9;
    for (int step = 0; step < 600; ++step) {
      const auto in_lmp1 = lmp1_brain.compute_input(0, lmp1, field_const, nullptr, nullptr, drive::Vehicle::kStep);
      const auto in_gt2 = gt2_brain.compute_input(1, gt2, field_const, nullptr, nullptr, drive::Vehicle::kStep);
      const auto bf_lmp1 = lmp1_brain.last_blue_flag();
      const auto bf_gt2 = gt2_brain.last_blue_flag();
      if (bf_lmp1.overtaking_slower_class) saw_lmp1_overtaking = true;
      if (bf_gt2.blue_flag_active) saw_gt2_blue_flag = true;
      if (std::fabs(bf_gt2.lateral_yield_offset_m) >= 2.0) saw_gt2_lateral_yield = true;
      lmp1.step(in_lmp1, flat);
      gt2.step(in_gt2, flat);
      const auto cstats = drive::resolve_multi_car_contacts(field_mut);
      total_contacts += cstats.contact_pairs;
      const drive::Vec3 p_lmp = lmp1.position();
      const drive::Vec3 p_gt = gt2.position();
      if (std::fabs(p_lmp.z - p_gt.z) < 4.5) {
        min_pass_clearance_m = std::min(min_pass_clearance_m, std::fabs(p_lmp.x - p_gt.x));
      }
    }
    CHECK(saw_lmp1_overtaking);
    CHECK(saw_gt2_blue_flag);
    CHECK(saw_gt2_lateral_yield);
    CHECK(total_contacts == 0u);
    CHECK(min_pass_clearance_m > 2.2 && min_pass_clearance_m < 1e8);
    CHECK(lmp1.position().z > gt2.position().z + 10.0);
  }
}
void test_fm3_m64_vfs_ribbons_pi_and_garage() {
  TempDir tmp("m64_wiring");
  auto write_file_bytes = [&](const fs::path& p, const std::vector<uint8_t>& b) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary);
    CHECK(static_cast<bool>(f));
    if (!b.empty()) f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
  };
  const std::vector<uint8_t> stub{1u, 2u, 3u, 4u};
  write_file_bytes(tmp.path / "media/tracks/camino/bin.zip", stub);
  write_file_bytes(tmp.path / "media/tracks/camino/ribbon_00/camino_track_00.col", stub);
  write_file_bytes(tmp.path / "media/tracks/camino/ribbon_01/camino_track_01.pvs", stub);
  write_file_bytes(tmp.path / "media/ai/tracks/camino_02.geo", stub);
  write_file_bytes(tmp.path / "media/tracks/sebring/bin.zip", stub);
  write_file_bytes(tmp.path / "media/tracks/sebring/ribbon_01/sebring_track_01.col", stub);
  write_file_bytes(tmp.path / "media/tracks/uitrack/bin.zip", stub);
  write_file_bytes(tmp.path / "Media/AI/PerfPrediction/carperfpred.bin",
                   serialize_car_perf_pred(Fm3CarPerfPredModel::make_synthetic()));
  const auto p1 = Fm3GameModule::parse_track_ribbon_spec("Camino/ribbon_01");
  CHECK(p1.first == "Camino" && p1.second == "ribbon_01");
  const auto p2 = Fm3GameModule::parse_track_ribbon_spec("Sebring:2");
  CHECK(p2.first == "Sebring" && p2.second == "ribbon_02");
  const auto p3 = Fm3GameModule::parse_track_ribbon_spec("Tsukuba");
  CHECK(p3.first == "Tsukuba" && p3.second.empty());
  Fm3GameModule mod;
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  CHECK(mod.mount_content(vfs, tmp.path, nullptr, nullptr, &err));
  const auto tracks = mod.discover_tracks(vfs);
  CHECK(tracks.size() == 2u);
  CHECK(std::find(tracks.begin(), tracks.end(), "camino") != tracks.end());
  CHECK(std::find(tracks.begin(), tracks.end(), "sebring") != tracks.end());
  const auto cam_ribs = mod.discover_track_ribbons(vfs, "camino");
  CHECK(cam_ribs.size() == 3u && cam_ribs[0] == "ribbon_00" && cam_ribs[1] == "ribbon_01" &&
        cam_ribs[2] == "ribbon_02");
  const auto seb_ribs = mod.discover_track_ribbons(vfs, "sebring");
  CHECK(seb_ribs.size() == 1u && seb_ribs[0] == "ribbon_01");
  Fm3MotorsportSession sess;
  CHECK(sess.init(vfs, tmp.path / "state", &err));
  CHECK(sess.has_vfs_perf_model());
  const auto bm = sess.evaluate_vehicle_benchmarks(make_test_car_params());
  CHECK(bm.has_mlp_score && std::isfinite(bm.mlp_perf_score) && bm.pi.shown_pi >= 100 && !bm.class_label.empty());
  CHECK(!sess.owns_car(501));
  CHECK(sess.ensure_car_owned(501, 0.55, 5, false, true));
  CHECK(sess.owns_car(501));
  const int64_t ev_id = sess.catalog().events().front().id;
  const auto aw = sess.complete_current_race(ev_id, 501, 10, 1, 1);
  CHECK(aw.payout.total_cr > 0 && sess.event_list().trophy_for(ev_id) == Fm3Trophy::kGold);
  CHECK(sess.save(&err));
  Fm3MotorsportSession restored;
  CHECK(restored.init(vfs, tmp.path / "state", &err));
  CHECK(restored.owns_car(501));
  CHECK(restored.progression().credits() == sess.progression().credits());
}
// Optional `--corpus` verification against real FM3 Disc 1 ISO / Directory
int run_corpus() {
  const char* fm3_env = std::getenv("SHIFT_FM3_ROOT");
  if (!fm3_env || !*fm3_env) fm3_env = std::getenv("SHIFT_FM3_ISO");
  if (!fm3_env || !*fm3_env) {
    return 77;  // CTest skip code when local FM3 disc/ISO is unset
  }
  const fs::path root(fm3_env);
  Fm3GameModule mod;
  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  CHECK(mod.mount_content(vfs, root, nullptr, nullptr, &err));
  // 1. Media/ProfileSchema/calendar.cal (2,728 bytes, 448 days)
  std::vector<uint8_t> cal_bytes;
  CHECK(vfs.read_file("Media/ProfileSchema/calendar.cal", cal_bytes, &err));
  CHECK(cal_bytes.size() == 2728u);
  Fm3Calendar cal;
  CHECK(parse_calendar_cal(cal_bytes, cal, &err));
  CHECK(cal.valid() && cal.days.size() == 448u);
  std::printf("[corpus] FM3 calendar.cal: %zu bytes, 448 days (std=%zu intro=%zu cup=%zu off=%zu)\n", cal_bytes.size(),
              cal.count_by_type(static_cast<uint16_t>(Fm3DayType::kStandardWeekday)),
              cal.count_by_type(static_cast<uint16_t>(Fm3DayType::kIntroWeekday)),
              cal.count_by_type(static_cast<uint16_t>(Fm3DayType::kChampionshipCup)),
              cal.count_by_type(static_cast<uint16_t>(Fm3DayType::kOffDay)));
  // 2. Media/AI/PerfPrediction/carperfpred.bin (7,297 bytes, 891 weights)
  std::vector<uint8_t> mlp_bytes;
  CHECK(vfs.read_file("Media/AI/PerfPrediction/carperfpred.bin", mlp_bytes, &err));
  CHECK(mlp_bytes.size() == 7297u);
  Fm3CarPerfPredModel mlp;
  CHECK(parse_car_perf_pred(mlp_bytes, mlp, &err));
  CHECK(mlp.valid() && mlp.weights.size() == 891u);
  std::array<double, 18> probe{};
  probe.fill(0.5);
  const double pred = predict_car_perf(mlp, probe);
  CHECK(std::isfinite(pred));
  std::printf("[corpus] FM3 carperfpred.bin: %zu bytes, %zu weights, probe=%.6f\n", mlp_bytes.size(),
              mlp.weights.size(), pred);
  // 3. Media/DB/gamedb.slt (ChampSeries, 221 Events, 910 Races, 11 CarClasses, etc.)
  Fm3CareerCatalog cat;
  CHECK(cat.load_from_vfs(vfs, &err));
  CHECK(cat.champ_series().size() >= 6u);
  CHECK(cat.events().size() >= 220u);
  CHECK(cat.races().size() >= 900u);
  CHECK(cat.car_classes().size() == 11u);
  CHECK(!cat.player_levels().empty());
  CHECK(!cat.driver_level_rewards().empty());
  CHECK(!cat.part_discounts().empty());
  CHECK(cat.restriction_rows_decoded() == cat.restriction_rows_total());
  std::printf(
      "[corpus] FM3 gamedb.slt: champ=%zu events=%zu races=%zu classes=%zu levels=%zu rewards=%zu discounts=%zu\n",
      cat.champ_series().size(), cat.events().size(), cat.races().size(), cat.car_classes().size(),
      cat.player_levels().size(), cat.driver_level_rewards().size(), cat.part_discounts().size());
  // 4. Media/Physics/PI.xml
  garage::PiConfig pi_cfg;
  CHECK(load_fm3_pi_config_from_vfs(vfs, pi_cfg, &err));
  CHECK(pi_cfg.loaded_from_xml && !pi_cfg.segments.empty());
  std::printf("[corpus] FM3 PI.xml: segments=%zu min_t=%.2f max_t=%.2f\n", pi_cfg.segments.size(), pi_cfg.min_pi_time_s,
              pi_cfg.max_pi_time_s);
  // 5. Media/Physics/surfaceTypes.xml
  std::vector<uint8_t> surf_bytes;
  CHECK(vfs.read_file("Media/Physics/surfaceTypes.xml", surf_bytes, &err));
  CHECK(!surf_bytes.empty());
  drive::SurfacePhysicsTable surf_table;
  const std::string_view surf_xml(reinterpret_cast<const char*>(surf_bytes.data()), surf_bytes.size());
  CHECK(drive::parse_surface_types_xml(surf_xml, surf_table, &err));
  CHECK(surf_table.size() >= 50u);
  const auto& c_asphalt = surf_table.lookup_by_name("Asphalt");
  const auto& c_gravel = surf_table.lookup_by_name("Gravel");
  const auto& c_curb = surf_table.lookup_by_name("RumbleStrip");
  const auto& c_grass = surf_table.lookup_by_name("Grass");
  CHECK(c_asphalt.category == drive::SurfaceCategory::kAsphalt && c_asphalt.grip_mult >= 0.95);
  CHECK(c_gravel.category == drive::SurfaceCategory::kGravelTrap &&
        c_gravel.rolling_resistance > c_asphalt.rolling_resistance * 4.0);
  CHECK(c_curb.category == drive::SurfaceCategory::kRumbleCurb && c_curb.rumble_amp > 0.0);
  CHECK(c_grass.category == drive::SurfaceCategory::kGrass &&
        c_grass.rolling_resistance > c_asphalt.rolling_resistance);
  std::printf("[corpus] FM3 surfaceTypes.xml: %zu bytes, %zu surfaces (gravel rr=%.3f curb rumble=%.3f/%.1fHz)\n",
              surf_bytes.size(), surf_table.size(), c_gravel.rolling_resistance, c_curb.rumble_amp, c_curb.rumble_hz);
  return g_failures ? 1 : 0;
}
}  // namespace
int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::string_view(argv[i]) == "--corpus") {
      return run_corpus();
    }
  }
  test_fm3_26_calendar_and_career();
  test_fm3_27_progression_and_payouts();
  test_fm3_28_race_modes_and_ghost();
  test_fm3_29_tuning_pi_and_upgrades();
  test_fm3_32_save_importer_and_session();
  test_fm3_14_surface_physics();
  test_fm3_18_21_multiclass_ai_blue_flag();
  test_fm3_m64_vfs_ribbons_pi_and_garage();
  if (g_failures) {
    std::fprintf(stderr, "fm3_gameplay_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("fm3_gameplay_tests: all synthetic checks passed\n");
  return 0;
}
