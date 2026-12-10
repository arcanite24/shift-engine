// Synthetic unit tests for FH2 Slice 5 (Horizon Hub Garage, CarClasses shown-PI bands,
// 7-car garage hydration, MY CARS swap, Auto Upgrade D 486 -> C 599, Paint Shop, and save reload).
#include <sqlite3.h>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "cars/physics.h"
#include "games/fh2/fh2_session.h"
#include "garage/garage.h"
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
  CHECK(session.select_owned_car(1093) && session.select_owned_car(2010));
  const auto fitted = fh2::fh2_fit_upgrade_with_perks(owned, purchase_id, part, "Transmission", perks, credits);
  CHECK(fitted.ok && fitted.refit && fitted.charged == 0 && owned.bought.size() == 1);

  // Legacy profiles can carry the fitted slot without a corresponding purchase row.
  owned.bought.clear();
  credits = 0;
  const auto legacy = fh2::fh2_fit_upgrade_with_perks(owned, purchase_id, part, "Transmission", perks, credits);
  CHECK(legacy.ok && legacy.refit && legacy.charged == 0 && credits == 0);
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

}  // namespace

int main() {
  test_fh2_car_classes_shown_pi_bands();
  test_sqlite_load_pi_class_bands();
  test_seven_car_garage_swap_upgrade_paint_persistence();
  test_auto_upgrade_math_corvette_d486_to_c599();
  test_purchase_swap_and_refit_economy();
  test_parts_db_open_sqlite_bytes_and_load_class_bands();
  if (g_failures == 0) {
    std::printf("fh2_slice5_garage_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fh2_slice5_garage_tests: %d FAILED\n", g_failures);
  return 1;
}
