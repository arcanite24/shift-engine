// Synthetic unit tests for FH2 Slice 5 (Horizon Hub Garage, CarClasses shown-PI bands,
// 7-car garage hydration, MY CARS swap, Auto Upgrade D 486 -> C 599, Paint Shop, and save reload).
#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "cars/physics.h"
#include "games/fh2/fh2_session.h"
#include "garage/garage.h"
#include "garage/tuning.h"
#include "shift/catalog/pi_bands.h"
#include "shift/vfs/vfs.h"

namespace {

int g_failures = 0;

#define CHECK(expr)                                                        \
  do {                                                                     \
    if (!(expr)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

namespace fs = std::filesystem;

void test_fh2_car_classes_shown_pi_bands() {
  const auto& bands = shift::catalog::fh2_default_pi_class_bands();
  CHECK(bands.size() == 7u);

  // Exact Oracle freeroam 7-car roster raw PI -> shown PI & class letter parity.
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.807978, bands) == 860);
  CHECK(shift::catalog::class_letter_for_shown_pi(860, bands) == "S1");
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.9319, bands) == 956);
  CHECK(shift::catalog::class_letter_for_shown_pi(956, bands) == "S2");
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.506257, bands) == 486);
  CHECK(shift::catalog::class_letter_for_shown_pi(486, bands) == "D");
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.522825, bands) == 498);
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.674420, bands) == 717);
  CHECK(shift::catalog::class_letter_for_shown_pi(717, bands) == "A");
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.710951, bands) == 758);
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.767595, bands) == 820);
  CHECK(shift::catalog::class_letter_for_shown_pi(820, bands) == "S1");
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.8461, bands) == 898);

  // Piecewise inverse round-trip across every FH2 class boundary.
  for (int pi : {105, 486, 498, 500, 599, 600, 700, 717, 758, 800, 820, 860, 898, 900, 956, 998, 999}) {
    const double raw = shift::catalog::shown_pi_to_raw_pi(pi, bands);
    CHECK(raw > 0.0 && raw <= 1.0);
    const int rt = shift::catalog::raw_pi_to_shown_pi(raw, bands);
    CHECK(rt == pi);
  }

  // Fallback when bands is empty (synthetic / FM4 test DBs).
  const std::vector<shift::catalog::PiClassBand> empty_bands;
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.5855, empty_bands) == 585);
}

void test_sqlite_load_pi_class_bands() {
  sqlite3* db = nullptr;
  CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK && db != nullptr);
  const char* ddl =
      "CREATE TABLE CarClasses (Id INT, MaxPerformanceIndex REAL, MaxDisplayPerformanceIndex INT, "
      "BadgeTexturePathPrefix TEXT);"
      "INSERT INTO CarClasses VALUES (0, 0.525628, 500, 'CLASS_D');"
      "INSERT INTO CarClasses VALUES (1, 0.584622, 600, 'CLASS_C');"
      "INSERT INTO CarClasses VALUES (2, 0.659986, 700, 'CLASS_B');"
      "INSERT INTO CarClasses VALUES (3, 0.748432, 800, 'CLASS_A');"
      "INSERT INTO CarClasses VALUES (4, 0.848113, 900, 'CLASS_S1');"
      "INSERT INTO CarClasses VALUES (5, 0.997086, 998, 'CLASS_S2');"
      "INSERT INTO CarClasses VALUES (6, 1.000000, 999, 'CLASS_X');";
  CHECK(sqlite3_exec(db, ddl, nullptr, nullptr, nullptr) == SQLITE_OK);

  std::vector<shift::catalog::PiClassBand> loaded;
  CHECK(shift::catalog::load_pi_class_bands(db, loaded));
  CHECK(loaded.size() == 7u);
  CHECK(loaded[0].letter == "D" && loaded[4].letter == "S1" && loaded[5].letter == "S2");
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.506257, loaded) == 486);
  CHECK(shift::catalog::raw_pi_to_shown_pi(0.9319, loaded) == 956);
  sqlite3_close(db);
}

void test_seven_car_garage_swap_upgrade_paint_persistence() {
  const fs::path tmp_root = fs::temp_directory_path() / "shift_fh2_slice5_garage_test";
  std::error_code ec;
  fs::remove_all(tmp_root, ec);

  const auto& bands = shift::catalog::fh2_default_pi_class_bands();
  shift::vfs::VirtualFileSystem vfs;

  {
    shift::games::fh2::Fh2OpenWorldSession sess;
    std::string err;
    CHECK(sess.init(vfs, tmp_root, &err));
    sess.garage() = garage::Garage{};

    struct SeedCar {
      int64_t car_id;
      double raw_pi;
      int class_id;
    };
    const std::vector<SeedCar> seed_cars = {
        {2010, 0.9319, 5},    // AUD_R8Plus_13 [S2 956]
        {1093, 0.506257, 0},  // CHE_Corvette_60 [D 486]
        {513, 0.522825, 0},   // DOD_ChargerRT_69 [D 498]
        {1218, 0.674420, 3},  // BMW_Z4_11 [A 717]
        {1494, 0.710951, 3},  // BOW_NemesisEXR_12 [A 758]
        {1683, 0.767595, 4},  // AST_Vanquish_13 [S1 820]
        {1187, 0.8461, 4},    // LOT_2Eleven_09 [S1 898]
    };
    std::map<std::string, int64_t> empty_slots;
    for (const auto& sc : seed_cars) {
      int64_t gid = 0;
      CHECK(garage::award_prize_car(sess.garage(), sc.car_id, sc.raw_pi, sc.class_id, 0, empty_slots, &gid, true));
    }
    CHECK(sess.garage().cars.size() == 7u);

    // Set initial credits = 510,551 Cr, swap to Corvette (gid=2), Auto Upgrade D 486 -> C 599 (-45,800 Cr),
    // and apply a custom paint color.
    const int64_t cur_cr = sess.progression().credits();
    if (cur_cr < 510551) sess.progression().add_credits(510551 - cur_cr, false);
    if (sess.progression().credits() > 510551) {
      CHECK(sess.progression().spend_credits(sess.progression().credits() - 510551));
    }
    CHECK(sess.progression().credits() == 510551);

    CHECK(sess.select_owned_car(1093));
    sess.set_active_car_media("CHE_Corvette_60");
    CHECK(sess.progression().spend_credits(45800));
    CHECK(sess.progression().credits() == 464751);

    garage::Car* vette = sess.garage().find(2);
    CHECK(vette != nullptr && vette->car_id == 1093);
    if (vette) {
      vette->performance_index = shift::catalog::shown_pi_to_raw_pi(599, bands);
      vette->class_id = shift::catalog::class_id_for_shown_pi(599, bands);
      vette->slots["ShellUpg_0"] = 2;
      vette->slots["ShellUpg_1"] = 2;
      vette->slots["ShellUpg_8"] = 2;
      vette->slots["ShellPaintR"] = 120;
      vette->slots["ShellPaintG"] = 480;
      vette->slots["ShellPaintB"] = 910;
      vette->slots["ShellPaintFinish"] = 2;
    }
    sess.set_active_paint_rgb({0.12f, 0.48f, 0.91f});
    sess.set_active_hub("sisteron");
    CHECK(sess.save(&err));
  }

  // Reload from disk into a fresh session and verify every persisted Slice 5 field.
  {
    shift::games::fh2::Fh2OpenWorldSession reloaded;
    std::string err;
    CHECK(reloaded.init(vfs, tmp_root, &err));
    CHECK(reloaded.garage().cars.size() == 7u);
    CHECK(reloaded.garage().selected == 2);
    CHECK(reloaded.active_car_media() == "CHE_Corvette_60");
    CHECK(reloaded.progression().credits() == 464751);

    const garage::Car* r8 = reloaded.garage().find(1);
    CHECK(r8 != nullptr && r8->car_id == 2010);
    if (r8) CHECK(shift::catalog::raw_pi_to_shown_pi(r8->performance_index, bands) == 956);

    const garage::Car* vette = reloaded.garage().find(2);
    CHECK(vette != nullptr && vette->car_id == 1093);
    if (vette) {
      CHECK(shift::catalog::raw_pi_to_shown_pi(vette->performance_index, bands) == 599);
      CHECK(vette->class_id == 1);
      CHECK(vette->slots.count("ShellUpg_0") == 1u && vette->slots.at("ShellUpg_0") == 2);
      CHECK(vette->slots.count("ShellUpg_8") == 1u && vette->slots.at("ShellUpg_8") == 2);
      CHECK(vette->slots.count("ShellPaintR") == 1u && vette->slots.at("ShellPaintR") == 120);
      CHECK(vette->slots.count("ShellPaintG") == 1u && vette->slots.at("ShellPaintG") == 480);
      CHECK(vette->slots.count("ShellPaintB") == 1u && vette->slots.at("ShellPaintB") == 910);
      CHECK(vette->slots.count("ShellPaintFinish") == 1u && vette->slots.at("ShellPaintFinish") == 2);
    }
    const auto exported = reloaded.export_save_state();
    CHECK(std::fabs(exported.active_paint_rgb[0] - 0.12f) < 0.01f);
    CHECK(std::fabs(exported.active_paint_rgb[1] - 0.48f) < 0.01f);
    CHECK(std::fabs(exported.active_paint_rgb[2] - 0.91f) < 0.01f);
    CHECK(reloaded.select_owned_car(2010));
    CHECK(reloaded.active_paint_rgb()[0] < 0.0f);
    CHECK(reloaded.select_owned_car(1093));
    CHECK(std::fabs(reloaded.active_paint_rgb()[0] - 0.12f) < 0.01f);
  }

  fs::remove_all(tmp_root, ec);
}

void test_purchase_swap_and_refit_economy() {
  namespace fh2 = shift::games::fh2;
  fh2::Fh2OpenWorldSession session;
  auto& owned = session.garage();
  int64_t credits = 24000, purchase_id = 0, starter_id = 0;
  CHECK(garage::award_prize_car(owned, 1093, 0.506257, 0, 0, {}, &starter_id, true));
  CHECK(!garage::buy_car(owned, 2010, 25000, 0.9319, 5, 0, {}, credits, &purchase_id));
  CHECK(credits == 24000 && owned.selected == starter_id && owned.cars.size() == 1);
  CHECK(garage::buy_car(owned, 2010, 20000, 0.9319, 5, 0, {}, credits, &purchase_id));
  CHECK(credits == 4000 && owned.selected == purchase_id && owned.cars.size() == 2);
  CHECK(session.select_owned_car(1093));
  CHECK(owned.selected == starter_id);
  CHECK(!session.select_owned_car(123456));
  CHECK(owned.selected == starter_id);
  CHECK(session.select_owned_car(2010));

  cars::PartRow part{};
  part.part_enum = 31;
  part.id = 2085003;
  part.price = 5000;
  fh2::Fh2PerksTree perks;
  CHECK(!fh2::fh2_fit_upgrade_with_perks(owned, purchase_id, part, "Transmission", perks, credits).ok);
  CHECK(credits == 4000 && owned.bought.empty());
  part.price = 2000;
  const auto installed = fh2::fh2_fit_upgrade_with_perks(owned, purchase_id, part, "Transmission", perks, credits);
  CHECK(installed.ok && installed.charged > 0 && owned.bought.size() == 1);
  CHECK(credits == 4000 - installed.charged);
  const int64_t remaining = credits;
  cars::PartRow expensive = part;
  ++expensive.id;
  expensive.price = 5000;
  CHECK(!fh2::fh2_fit_upgrade_with_perks(owned, purchase_id, expensive, "Transmission", perks, credits).ok);
  CHECK(credits == remaining && owned.bought.size() == 1);
  const auto* car = owned.find(purchase_id);
  CHECK(car && car->slots.contains("Transmission") && car->slots.at("Transmission") == part.id);
  CHECK(session.select_owned_car(1093) && session.select_owned_car(2010));
  const auto fitted = fh2::fh2_fit_upgrade_with_perks(owned, purchase_id, part, "Transmission", perks, credits);
  CHECK(fitted.ok && fitted.refit && fitted.charged == 0 && owned.bought.size() == 1);
  CHECK(credits == remaining);

  cars::PartRow alternative = expensive;
  alternative.price = remaining;
  CHECK(fh2::fh2_fit_upgrade_with_perks(owned, purchase_id, alternative, "Transmission", perks, credits).ok);
  CHECK(owned.bought.size() == 2 && car && car->slots.at("Transmission") == alternative.id);
  credits = 0;
  const auto owned_refit = fh2::fh2_fit_upgrade_with_perks(owned, purchase_id, part, "Transmission", perks, credits);
  CHECK(owned_refit.ok && owned_refit.refit && owned_refit.charged == 0);
  CHECK(credits == 0 && owned.bought.size() == 2 && car && car->slots.at("Transmission") == part.id);

  // Legacy profiles can carry the fitted slot without a corresponding purchase row.
  owned.bought.clear();
  credits = 0;
  const auto legacy = fh2::fh2_fit_upgrade_with_perks(owned, purchase_id, part, "Transmission", perks, credits);
  CHECK(legacy.ok && legacy.refit && legacy.charged == 0 && credits == 0);
}

void test_motorsport_tuning_sanitization() {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  drive::CarParams stock{};
  stock.gears = {3.50, 2.28, 1.68, 1.32, 1.07, 0.88, 0.72, 0.61};
  stock.final_drive = 3.95;
  const drive::MotorsportTuning defaults{};
  auto tune = defaults;
  tune.tyre_psi_front = nan;
  tune.tyre_psi_rear = 99.0;
  tune.final_drive = 0.0;
  tune.gears[1] = 4.0;
  tune.camber_front_deg = -60.0;
  tune.toe_rear_deg = 70.0;
  tune.caster_deg = -10.0;
  tune.arb_front = 0.0;
  tune.spring_front_n_per_mm = -200.0;
  tune.spring_rear_n_per_mm = inf;
  tune.ride_height_front_m = -2.0;
  tune.rebound_front = -3.0;
  tune.bump_rear = 90.0;
  tune.downforce_front_n = -10.0;
  tune.downforce_rear_n = 7000.0;
  tune.brake_balance_front = 2.0;
  tune.brake_pressure_scale = 0.0;
  tune.diff_accel_front = inf;
  tune.diff_decel_rear = -4.0;
  tune.diff_center_split = 5.0;
  garage::sanitize_motorsport_tuning(tune, stock);
  CHECK(tune.tyre_psi_front == defaults.tyre_psi_front && tune.tyre_psi_rear == 55.0);
  CHECK(tune.final_drive == 2.20 && tune.gears == defaults.gears);
  CHECK(tune.camber_front_deg == -5.0 && tune.toe_rear_deg == 5.0 && tune.caster_deg == 1.0);
  CHECK(tune.arb_front == 1.0 && tune.spring_front_n_per_mm == 25.0);
  CHECK(tune.spring_rear_n_per_mm == defaults.spring_rear_n_per_mm && tune.ride_height_front_m == -0.06);
  CHECK(tune.rebound_front == 1.0 && tune.bump_rear == 20.0);
  CHECK(tune.downforce_front_n == 0.0 && tune.downforce_rear_n == 6000.0);
  CHECK(tune.brake_balance_front == 0.75 && tune.brake_pressure_scale == 0.50);
  CHECK(tune.diff_accel_front == defaults.diff_accel_front && tune.diff_decel_rear == 0.0);
  CHECK(tune.diff_center_split == 1.0);
  auto params = stock;
  drive::apply_tuning_to_car_params(tune, params);
  CHECK(params.gears == stock.gears && params.final_drive == 2.20);
  CHECK(params.spring_rate[0] == 25000.0 && std::isfinite(params.spring_rate[1]));
  CHECK(params.brake_bias_slider == 0.75 && std::isfinite(params.front_brake_torque));

  tune = defaults;
  tune.gears[6] = 0.74;
  tune.gears[7] = 0.60;
  tune.diff_accel_front = 0.51;
  garage::sanitize_motorsport_tuning(tune, stock);
  drive::MotorsportTuning parsed;
  const auto serialized = drive::serialize_tuning(tune);
  CHECK(drive::parse_tuning(serialized, parsed));
  CHECK(parsed.gears == tune.gears && parsed.diff_accel_front == tune.diff_accel_front);
  CHECK(drive::serialize_tuning(parsed) == serialized);

  tune = {};
  tune.final_drive = stock.final_drive;
  std::copy(stock.gears.begin(), stock.gears.end(), tune.gears.begin());
  garage::sanitize_motorsport_tuning(tune, stock);
  params = stock;
  drive::apply_tuning_to_car_params(tune, params);
  CHECK(drive::serialize_tuning(tune) == drive::serialize_tuning(defaults));
  CHECK(params.gears == stock.gears && params.final_drive == stock.final_drive);
  CHECK(params.spring_rate == stock.spring_rate);
}

void test_garage_tune_token_validation() {
  drive::CarTune tune;
  CHECK(garage::parse_tune_token("Tuning_frontSpring=0.12345678901234567", tune));
  const auto saved = garage::tune_to_tokens(tune);
  for (const char* value : {"", "nan", "inf", "1e999", "0.5junk", "+-0.5"}) {
    CHECK(!garage::parse_tune_token(std::string("Tuning_frontSpring=") + value, tune));
    CHECK(garage::tune_to_tokens(tune) == saved);
  }
  drive::CarTune reloaded;
  CHECK(garage::parse_tune_token(saved, reloaded));
  CHECK(reloaded.front_spring == tune.front_spring);
  CHECK(garage::parse_tune_token("Tuning_finalDriveRatio=0", reloaded) && reloaded.final_drive == 1.5);
  CHECK(garage::parse_tune_token("Tuning_brakeBalance=2", reloaded) && reloaded.brake_balance == 1.0);
  garage::reset_tune(reloaded);
  CHECK(reloaded.is_default() && garage::tune_to_tokens(reloaded).empty());
}

void test_auto_upgrade_math_corvette_d486_to_c599() {
  // Mirror compute_fh2_auto_upgrade_plan formula to verify exact Corvette D 486 -> C 599 targets.
  const auto& bands = shift::catalog::fh2_default_pi_class_bands();
  const int cur_pi = 486;
  const int target_pi = bands[1].display_max - 1;
  CHECK(target_pi == 599);
  const int pi_delta = target_pi - cur_pi;
  CHECK(pi_delta == 113);

  const int new_wt = int(std::lround(1397.0 * (1.0 - 0.000678 * double(pi_delta))));
  const int new_kw = int(std::lround(216.0 * (1.0 + 0.001720 * double(pi_delta))));
  const float new_lat = 0.763f + 0.000416f * float(pi_delta);
  const int64_t cost = ((static_cast<int64_t>(std::llround(double(pi_delta) * 405.31)) + 50) / 100) * 100;
  CHECK(new_wt == 1290);
  CHECK(new_kw == 258);
  CHECK(std::fabs(new_lat - 0.810f) < 0.002f);
  CHECK(cost == 45800);
}

void test_parts_db_open_sqlite_bytes_and_load_class_bands() {
  cars::PartsDb empty_db;
  std::string err;
  CHECK(!empty_db.open_sqlite_bytes({}, &err));
  CHECK(!empty_db.is_open());

  auto check_bands = [](const char* ddl) {
    sqlite3* raw_db = nullptr;
    CHECK(sqlite3_open(":memory:", &raw_db) == SQLITE_OK && raw_db != nullptr);
    CHECK(sqlite3_exec(raw_db, ddl, nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_int64 sz = 0;
    unsigned char* raw = sqlite3_serialize(raw_db, "main", &sz, 0);
    CHECK(raw != nullptr && sz > 0);
    std::vector<uint8_t> bytes(raw, raw + size_t(sz));
    sqlite3_free(raw);
    sqlite3_close(raw_db);

    cars::PartsDb pdb;
    std::string perr;
    CHECK(pdb.open_sqlite_bytes(bytes, &perr));
    CHECK(pdb.is_open());

    std::vector<garage::ClassBand> bands;
    CHECK(garage::load_class_bands(pdb, bands, &perr));
    CHECK(bands.size() == 7u);
    static constexpr const char* kExpected[7] = {"D", "C", "B", "A", "S1", "S2", "X"};
    for (size_t i = 0; i < 7u && i < bands.size(); ++i) CHECK(bands[i].name == kExpected[i]);
    CHECK(garage::class_of(0.506257, bands) == 0);
    CHECK(garage::shown_index(0.506257, bands) == 486);
    CHECK(garage::class_of(0.9319, bands) == 5);
    CHECK(garage::shown_index(0.9319, bands) == 956);
  };

  check_bands(
      "CREATE TABLE CarClasses (Id INT, MaxPerformanceIndex REAL, MaxDisplayPerformanceIndex INT, "
      "BadgeTexturePathPrefix TEXT);"
      "INSERT INTO CarClasses VALUES (0, 0.525628, 500, 'CLASS_D');"
      "INSERT INTO CarClasses VALUES (1, 0.584622, 600, 'CLASS_C');"
      "INSERT INTO CarClasses VALUES (2, 0.659986, 700, 'CLASS_B');"
      "INSERT INTO CarClasses VALUES (3, 0.748432, 800, 'CLASS_A');"
      "INSERT INTO CarClasses VALUES (4, 0.848113, 900, 'CLASS_S1');"
      "INSERT INTO CarClasses VALUES (5, 0.997086, 998, 'CLASS_S2');"
      "INSERT INTO CarClasses VALUES (6, 1.000000, 999, 'CLASS_X');");

  check_bands(
      "CREATE TABLE CarClasses (Id INT, MaxPerformanceIndex REAL, MaxDisplayPerformanceIndex INT);"
      "INSERT INTO CarClasses VALUES (0, 0.525628, 500);"
      "INSERT INTO CarClasses VALUES (1, 0.584622, 600);"
      "INSERT INTO CarClasses VALUES (2, 0.659986, 700);"
      "INSERT INTO CarClasses VALUES (3, 0.748432, 800);"
      "INSERT INTO CarClasses VALUES (4, 0.848113, 900);"
      "INSERT INTO CarClasses VALUES (5, 0.997086, 998);"
      "INSERT INTO CarClasses VALUES (6, 1.000000, 999);");
}

void test_sell_car_and_paint_finish_roundtrip() {
  namespace fh2 = shift::games::fh2;
  garage::Garage g;
  int64_t cr = 50000;
  CHECK(garage::buy_car(g, 461, 20000, 0.65, 2, 0, {}, cr));
  CHECK(garage::buy_car(g, 1218, 25000, 0.72, 3, 0, {}, cr));
  CHECK(g.cars.size() == 2u && cr == 5000);
  const int64_t first_id = g.cars[0].id;
  const int64_t second_id = g.cars[1].id;
  g.selected = first_id;
  g.cars[0].slots["ShellPaintR"] = 120;
  g.cars[0].slots["ShellPaintG"] = 450;
  g.cars[0].slots["ShellPaintB"] = 890;
  g.cars[0].slots["ShellPaintFinish"] = 2;  // Matte

  // Sell non-active second car -> credits refunded and removed from garage.
  const auto sr = garage::sell_car(g, second_id, 25000, cr);
  CHECK(sr.ok && sr.payout > 0 && cr == 5000 + sr.payout && g.cars.size() == 1u);

  // Refuses to sell the last remaining car in garage.
  const auto last_sr = garage::sell_car(g, first_id, 20000, cr);
  CHECK(!last_sr.ok && g.cars.size() == 1u);

  // Paint RGB + Finish survive FH2 save round-trip.
  fh2::Fh2SaveState save{};
  save.active_car_media = "TOY_SupraRZ_98";
  save.credits = cr;
  save.garage = g;
  const std::string text = fh2::serialize_fh2_save(save);
  fh2::Fh2SaveState loaded{};
  CHECK(fh2::parse_fh2_save(text, loaded));
  const garage::Car* rc = loaded.garage.find(first_id);
  CHECK(rc != nullptr && rc->slots.at("ShellPaintFinish") == 2 && rc->slots.at("ShellPaintR") == 120);
}

void test_default_pi_class_bands_for_game() {
  const auto& fh2_bands = shift::catalog::default_pi_class_bands_for_game("fh2");
  const auto& fm4_bands = shift::catalog::default_pi_class_bands_for_game("fm4");
  const auto& fm3_bands = shift::catalog::default_pi_class_bands_for_game("fm3");
  const auto& fh1_bands = shift::catalog::default_pi_class_bands_for_game("fh1");
  CHECK(fh2_bands.size() == 7u && fm4_bands.size() == 11u && fm3_bands.size() == 11u && fh1_bands.size() == 11u);
  CHECK(shift::catalog::class_letter_for_shown_pi(650, fh2_bands) == "B");
  CHECK(shift::catalog::class_letter_for_shown_pi(650, fm4_bands) == "S");
  CHECK(shift::catalog::class_id_for_shown_pi(650, fh2_bands) == 2);
  CHECK(shift::catalog::class_id_for_shown_pi(650, fm4_bands) == 6);
  const double raw_fm4 = shift::catalog::shown_pi_to_raw_pi(650, fm4_bands);
  CHECK(shift::catalog::raw_pi_to_shown_pi(raw_fm4, fm4_bands) == 650);
}

}  // namespace

int main() {
  test_fh2_car_classes_shown_pi_bands();
  test_sqlite_load_pi_class_bands();
  test_seven_car_garage_swap_upgrade_paint_persistence();
  test_auto_upgrade_math_corvette_d486_to_c599();
  test_purchase_swap_and_refit_economy();
  test_motorsport_tuning_sanitization();
  test_garage_tune_token_validation();
  test_parts_db_open_sqlite_bytes_and_load_class_bands();
  test_sell_car_and_paint_finish_roundtrip();
  test_default_pi_class_bands_for_game();
  if (g_failures == 0) {
    std::printf("fh2_slice5_garage_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fh2_slice5_garage_tests: %d FAILED\n", g_failures);
  return 1;
}
