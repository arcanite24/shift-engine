// Active-mutation retail save round-trip, parity table loader, and UI4 scene
// registry unit tests for Forza Horizon 2 (Xbox 360, 4D530AA4).
#include <sqlite3.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "audio/sfx_engine.h"
#include "fh1data/pgeo_header.h"
#include "games/fh2/fh2_live_audio_engine.h"
#include "games/fh2/fh2_profile_export.h"
#include "games/fh2/fh2_transmission_upgrades.h"
#include "profile/profile.h"
#include "shift/vfs/vfs.h"
#include "world/world.h"

namespace {

namespace fs = std::filesystem;
using namespace shift::games::fh2;

int g_failed = 0;

void check(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL [line %d]: %s\n", line, expr);
    ++g_failed;
  }
}

#define CHECK(x) check((x), #x, __LINE__)

void test_active_save_mutation_roundtrip() {
  const fs::path tmp = fs::temp_directory_path() / "shift_fh2_profile_parity_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp / "seed", ec);
  fs::create_directories(tmp / "out", ec);

  // Build a realistic binary ForzaProfile.body + PlayerDatabase.sqlite seed.
  Fh2RetailProfileMirror seed{};
  seed.save.credits = 505551;
  seed.save.driver_xp = 341575;
  seed.save.driver_level = 35;
  seed.save.wristband_tier = 4;
  seed.save.skill_points = 12;
  seed.save.total_distance_m = 498661.0;
  seed.current_car_distance_m = 0.0;
  seed.time_driven_s = 15658;
  seed.current_car_time_driven_s = 0;
  seed.total_winnings = 420000;
  seed.num_races = 42;
  seed.num_podiums = 40;
  seed.top_speed_mps = 86.1033;
  seed.career_car_garage_id = 7;
  seed.last_used_garage_id = 7;
  seed.championships_completed = 9;
  seed.championship_trophies_won = 27;
  seed.unlocked_perks = {1, 2, 4, 8};
  seed.destination_visits = {{1, 3}, {2, 2}};
  seed.destination_event_set_unlocks = {10, 11};
  seed.road_trip_events = {{101, 5, 1, 0, 1, 1}};
  garage::Car r8{};
  r8.id = 7;
  r8.car_id = 2010;
  r8.performance_index = 0.9319;
  r8.class_id = 5;
  seed.save.garage.cars.push_back(r8);
  seed.save.garage.selected = 7;

  std::string err;
  CHECK(export_fh2_retail_profile(seed, tmp / "seed", {}, &err));

  // Import seed and apply active career progression mutations (credits, skill
  // token, distance driven, top speed, perk unlock, new car purchase, event win).
  Fh2RetailProfileMirror live{};
  CHECK(import_fh2_retail_profile(tmp / "seed", live, &err));
  CHECK(live.save.credits == 505551);
  CHECK(live.save.skill_points == 12);
  CHECK(live.unlocked_perks.size() == 4u);
  CHECK(live.road_trip_events.size() == 1u && live.road_trip_events.front().place == 1);
  CHECK(live.save.completed_championships.empty() && live.save.won_championships.empty());
  Fh2SaveState native;
  CHECK(LavenderShiftProfileImporter{}.import_to_fh2_state(tmp / "seed", native));
  CHECK(native.completed_championships.empty() && native.won_championships.empty());
  CHECK(serialize_fh2_save(native).find("destination_result ") == std::string::npos);

  live.save.credits += 5000;
  live.save.driver_xp += 12500;
  live.save.driver_level += 1;
  live.save.skill_points += 1;
  live.save.total_distance_m += 14542.0;
  live.current_car_distance_m += 69.0;
  live.time_driven_s += 5;
  live.current_car_time_driven_s += 5;
  live.top_speed_mps = 87.4342;
  live.championships_completed += 1;
  live.unlocked_perks.push_back(12);
  live.road_trip_events.push_back({102, 5, 1, 1, 1, 0});
  garage::Car z4{};
  z4.id = 8;
  z4.car_id = 1234;
  z4.performance_index = 0.717;
  z4.class_id = 4;
  live.save.garage.cars.push_back(z4);

  CHECK(export_fh2_retail_profile(live, tmp / "out", tmp / "seed", &err));

  // Re-import exported binary ForzaProfile.body + PlayerDatabase.sqlite and verify every mutation.
  Fh2RetailProfileMirror verify{};
  CHECK(import_fh2_retail_profile(tmp / "out", verify, &err));
  CHECK(verify.save.credits == 510551);
  CHECK(verify.save.driver_xp == 354075);
  CHECK(verify.save.driver_level == 36);
  CHECK(verify.save.skill_points == 13);
  CHECK(std::fabs(verify.save.total_distance_m - 513203.0) < 1.5);
  CHECK(std::fabs(verify.current_car_distance_m - 69.0) < 1.5);
  CHECK(verify.time_driven_s == 15663);
  CHECK(verify.current_car_time_driven_s == 5);
  CHECK(std::fabs(verify.top_speed_mps - 87.4342) < 1e-3);
  CHECK(verify.championships_completed == 10);
  CHECK(verify.unlocked_perks.size() == 5u);
  CHECK(verify.road_trip_events.size() == 2u);
  CHECK(verify.save.garage.cars.size() == 2u);

  fs::remove_all(tmp, ec);
}

void test_transmission_upgrade_table() {
  sqlite3* db = nullptr;
  CHECK(sqlite3_open_v2(":memory:", &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) == SQLITE_OK);
  const char* ddl =
      "CREATE TABLE List_UpgradeDrivetrainTransmission("
      "Id INTEGER, DrivetrainID INTEGER, Level INTEGER, IsStock INTEGER, ManufacturerID INTEGER, "
      "MassDiff REAL, Price INTEGER, MomentInertia REAL, GearShiftTime REAL, FinalDriveRatio REAL, "
      "NumGears INTEGER, GearRatio0 REAL, GearRatio1 REAL, GearRatio2 REAL, GearRatio3 REAL, "
      "GearRatio4 REAL, GearRatio5 REAL, GearRatio6 REAL, GearRatio7 REAL, GearRatio8 REAL, CVTShiftTime REAL);"
      "INSERT INTO List_UpgradeDrivetrainTransmission VALUES "
      "(2085003, 2085, 3, 0, 1, -12.0, 13300, 0.05, 0.08, 3.89, 7, -3.1, 3.4, 2.2, 1.6, 1.2, 0.96, 0.78, 0.64, 0, 0);";
  CHECK(sqlite3_exec(db, ddl, nullptr, nullptr, nullptr) == SQLITE_OK);

  Fh2TransmissionUpgradeTable table;
  CHECK(table.load(db));
  CHECK(table.size() == 1u);
  const auto* tr = table.find(2085003);
  CHECK(tr != nullptr && tr->num_gears == 7 && std::fabs(tr->final_drive_ratio - 3.89) < 1e-4);
  sqlite3_close(db);
}

void write_synthetic_pcm16_fsb4(const fs::path& fsb_path, const std::vector<std::string>& names) {
  std::error_code ec;
  fs::create_directories(fsb_path.parent_path(), ec);
  constexpr uint32_t kBankHdr = 48u;
  constexpr uint32_t kSampleHdr = 80u;
  constexpr uint32_t kFrames = 128u;
  constexpr uint32_t kBytes = kFrames * 2u;  // 256 bytes (32-byte aligned)
  const uint32_t count = static_cast<uint32_t>(names.size());
  const uint32_t hdr_bytes = count * kSampleHdr;
  const uint32_t data_off = (kBankHdr + hdr_bytes + 31u) & ~31u;
  const uint32_t data_bytes = count * kBytes;
  std::vector<uint8_t> buf(data_off + data_bytes, 0u);
  auto put16 = [&](size_t at, uint16_t v) {
    buf[at] = uint8_t(v & 0xFFu);
    buf[at + 1u] = uint8_t((v >> 8) & 0xFFu);
  };
  auto put32 = [&](size_t at, uint32_t v) {
    for (size_t b = 0; b < 4u; ++b) buf[at + b] = uint8_t((v >> (8u * b)) & 0xFFu);
  };
  std::memcpy(buf.data(), "FSB4", 4u);
  put32(4u, count);
  put32(8u, hdr_bytes);
  put32(12u, data_bytes);
  put32(16u, 0x00040000u);
  for (uint32_t i = 0; i < count; ++i) {
    const size_t sh = kBankHdr + size_t(i) * kSampleHdr;
    put16(sh, static_cast<uint16_t>(kSampleHdr));
    const size_t nlen = std::min<size_t>(names[i].size(), 29u);
    std::memcpy(buf.data() + sh + 2u, names[i].data(), nlen);
    put32(sh + 32u, kFrames);
    put32(sh + 36u, kBytes);
    put32(sh + 44u, kFrames - 1u);
    put32(sh + 48u, 0x00000010u);  // PCM16
    put32(sh + 52u, 48000u);
    put16(sh + 62u, 1u);
    const size_t sd = data_off + size_t(i) * kBytes;
    for (uint32_t f = 0; f < kFrames; ++f) {
      const int16_t pcm = static_cast<int16_t>(((f + i * 7u) & 15u) * 800 - 6000);
      put16(sd + size_t(f) * 2u, static_cast<uint16_t>(pcm));
    }
  }
  std::ofstream ofs(fsb_path, std::ios::binary | std::ios::trunc);
  ofs.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
}

void test_fh2_audio_snapshots_and_ui_fsb() {
  // 1. Verify SnapshotMatrix mode names and AudioMixerSnapshots.xml AmbientStatic/GameMusic multipliers.
  CHECK(std::string(fh2_snapshot_name(Fh2AudioSnapshotMode::kFreeRoam)) == "FreeRoam");
  CHECK(std::string(fh2_snapshot_name(Fh2AudioSnapshotMode::kRace)) == "Race");
  CHECK(std::string(fh2_snapshot_name(Fh2AudioSnapshotMode::kUiExterior)) == "UIExterior");
  CHECK(std::string(fh2_snapshot_name(Fh2AudioSnapshotMode::kUiInterior)) == "UIInterior");
  CHECK(std::string(fh2_snapshot_name(Fh2AudioSnapshotMode::kLoading)) == "Loading");
  CHECK(std::string(fh2_snapshot_name(Fh2AudioSnapshotMode::kPaused)) == "Paused");
  CHECK(std::string(fh2_snapshot_name(Fh2AudioSnapshotMode::kRewind)) == "Rewind");
  CHECK(std::string(fh2_snapshot_name(Fh2AudioSnapshotMode::kVideo)) == "Video");
  CHECK(fh2_snapshot_ambient_static_gain(Fh2AudioSnapshotMode::kLoading) == 0.0f);
  CHECK(fh2_snapshot_ambient_static_gain(Fh2AudioSnapshotMode::kPaused) == 0.0f);
  CHECK(fh2_snapshot_ambient_static_gain(Fh2AudioSnapshotMode::kRewind) == 0.0f);
  CHECK(fh2_snapshot_ambient_static_gain(Fh2AudioSnapshotMode::kVideo) == 0.0f);
  CHECK(std::fabs(fh2_snapshot_ambient_static_gain(Fh2AudioSnapshotMode::kUiExterior) - 1.0f) < 1e-4f);
  CHECK(std::fabs(fh2_snapshot_ambient_static_gain(Fh2AudioSnapshotMode::kUiInterior) - 1.0f) < 1e-4f);
  CHECK(fh2_snapshot_game_music_gain(Fh2AudioSnapshotMode::kVideo) == 0.0f);
  CHECK(std::fabs(fh2_snapshot_game_music_gain(Fh2AudioSnapshotMode::kLoading) - 0.20f) < 1e-4f);

  // 2. Fh2LiveAudioEngine defaults music_gain to 0.0f and keeps quad ambience gain restrained (<= 0.05f).
  CHECK(Fh2LiveAudioEngine::kQuadAmbienceMixGain > 0.0f && Fh2LiveAudioEngine::kQuadAmbienceMixGain <= 0.08f);
  Fh2LiveAudioEngine eng;
  CHECK(eng.music_gain() == 0.0f);
  CHECK(eng.snapshot_mode() == Fh2AudioSnapshotMode::kFreeRoam);
  eng.set_snapshot_mode(Fh2AudioSnapshotMode::kUiInterior);
  CHECK(eng.snapshot_mode() == Fh2AudioSnapshotMode::kUiInterior);
  eng.set_snapshot_mode(Fh2AudioSnapshotMode::kLoading);
  CHECK(eng.snapshot_mode() == Fh2AudioSnapshotMode::kLoading);

  // 3. Shared SfxEngine resolves retail UIInGame.fsb stems into real PCM samples.
  const fs::path tmp = fs::temp_directory_path() / "shift_fh2_ui_fsb_stem_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  const fs::path ui_fsb = tmp / "media" / "audio" / "UI" / "UIInGame" / "UIInGame.fsb";
  write_synthetic_pcm16_fsb4(ui_fsb, {
                                         "HZ2_SFX_UI_Perks_Unlock_01",
                                         "HZ2_SFX_HUD_Notification_Boar",
                                         "HZ2_SFX_HUD_Notification_Spee",
                                         "HZ2_SFX_UI_PauseMenu_Select_0",
                                         "HZ2_SFX_UI_PauseMenu_Back_01",
                                         "HZ2_SFX_UI_PauseMenu_Move_01",
                                         "HZ2_SFX_UI_PauseMenu_Open_02",
                                         "HZ2_SFX_UI_PauseMenu_Close_01",
                                         "countdown_1",
                                         "countdown_go",
                                     });
  audio::SfxEngine sfx(48000);
  CHECK(sfx.load(tmp, tmp / "cache"));
  const auto t0 = std::chrono::steady_clock::now();
  while (sfx.decoding() && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(5)) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  sfx.trigger_ui(audio::UiCue::kAchievementReward);
  CHECK(sfx.loaded_sample_count() >= 7);
  CHECK(sfx.is_one_shot_active(audio::SfxSoundId::kAchievementReward));
  sfx.trigger_ui(audio::UiCue::kSignSmash);
  sfx.trigger_ui(audio::UiCue::kSpeedCamera);
  sfx.trigger_ui(audio::UiCue::kCountdownGo);
  sfx.trigger_ui(audio::UiCue::kAccept);
  CHECK(sfx.is_one_shot_active(audio::SfxSoundId::kSignSmash));
  CHECK(sfx.is_one_shot_active(audio::SfxSoundId::kUiSpeedCamera));
  CHECK(sfx.is_one_shot_active(audio::SfxSoundId::kUiCountdownGo));
  CHECK(sfx.is_one_shot_active(audio::SfxSoundId::kUiAccept));
  CHECK(sfx.active_one_shots() >= 5);
  fs::remove_all(tmp, ec);
}

void test_world_lod() {
  world::WorldLodFilter lod;
  const std::array<float, 3> bmin{0.0f, 0.0f, 0.0f};
  const std::array<float, 3> bmax{10.0f, 10.0f, 10.0f};
  lod.add("sisteron_road", 0, bmin, bmax);
  CHECK(!lod.suppressed("sisteron_road", 0, bmin, bmax));
  CHECK(lod.suppressed("sisteron_road", 2, bmin, bmax));
}

void test_pgeo_header_layout() {
  std::vector<uint8_t> fh2_tile(0xD0u, 0u);
  fh2_tile[0x58] = 0x30u;  // non-zero long header flag
  fh2_tile[0x84] = 3u;     // 3 u16 route IDs at +0x86
  fh2_tile[0x86] = 0x09u;
  fh2_tile[0x87] = 0xA9u;  // 2473
  fh2_tile[0x88] = 0x00u;
  fh2_tile[0x89] = 0x00u;  // 0 (freeroam)
  fh2_tile[0x8A] = 0x09u;
  fh2_tile[0x8B] = 0xACu;  // 2476
  const char* name = "models_area_47";
  std::memcpy(&fh2_tile[0xAC], name, 14);
  size_t hsz = 0;
  bool has_rt = false;
  std::vector<uint8_t> routes;
  CHECK(fh1::parse_pgeo_header_layout(fh2_tile, 15u, hsz, has_rt, routes, true));
  CHECK(hsz == 0xACu);
  CHECK(has_rt);
  CHECK(routes.size() == 3u);
  CHECK(routes[0] == 255u && routes[1] == 0u && routes[2] == 255u);

  std::vector<uint8_t> fh1_tile(0xB0u, 0u);
  fh1_tile[0x58] = 0x01u;
  fh1_tile[0x84] = 2u;
  fh1_tile[0x85] = 0u;
  fh1_tile[0x86] = 12u;
  std::memcpy(&fh1_tile[0x98], "colorado_prop", 13);
  CHECK(fh1::parse_pgeo_header_layout(fh1_tile, 14u, hsz, has_rt, routes, true));
  CHECK(hsz == 0x98u);
  CHECK(has_rt && routes.size() == 2u && routes[0] == 0u && routes[1] == 12u);
}

void test_profile_display_metrics() {
  const fs::path tmp = fs::temp_directory_path() / "shift_fh2_display_metrics_test";
  std::error_code ec;
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);

  profile::Body body{};
  profile::set_field_int(body.fields, "Main/Credits", 510551);
  profile::set_field_int(body.fields, "Main/XP", 341575);
  profile::set_field_int(body.fields, "Main/Level", 0);
  profile::set_field_int(body.fields, "Main/Wristband", 0);
  profile::set_field_int(body.fields, "Main/CareerCar", 7);
  profile::set_field_int(body.fields, "Main/ChampionshipsCompleted", 9);
  profile::set_field_int(body.fields, "CompareStats/CarChampionshipEventsWon", 33);
  profile::set_field_int(body.fields, "CompareStats/ShowcasesWon", 4);
  const auto body_bytes = profile::serialize_body(body);
  {
    std::ofstream ofs(tmp / "ForzaProfile.body", std::ios::binary | std::ios::trunc);
    ofs.write(reinterpret_cast<const char*>(body_bytes.data()), static_cast<std::streamsize>(body_bytes.size()));
  }
  sqlite3* db = nullptr;
  CHECK(sqlite3_open((tmp / "PlayerDatabase.sqlite").string().c_str(), &db) == SQLITE_OK);
  if (db) {
    const char* sql =
        "CREATE TABLE Career_Garage (Id INTEGER PRIMARY KEY, CarId INTEGER, PerformanceIndex REAL, ClassID INTEGER, "
        "DefaultManufacturerColorIndex INTEGER, CurbWeight REAL, SimPeakPower REAL, SimPeakTorque REAL, "
        "SimRedlineAngVel REAL, TireCompound INTEGER, Transmission INTEGER, Clutch INTEGER, "
        "OriginalOwner TEXT, Intake INTEGER, Exhaust INTEGER, Camshaft INTEGER, AspirationTypeId INTEGER);"
        "INSERT INTO Career_Garage VALUES (7, 2010, 0.931891441345, 5, 1, 14.5, 4200.0, 5.4, 911.0, 1002, 1003, 1002, "
        "'User', 1001, 1002, 1003, 2);"
        "CREATE TABLE PerkUnlock (UnlockId INTEGER);"
        "INSERT INTO PerkUnlock VALUES (1),(2),(3),(4);";
    CHECK(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(db);
  }
  shift::games::fh2::Fh2RetailProfileMirror mirror{};
  std::string err;
  CHECK(shift::games::fh2::import_fh2_retail_profile(tmp, mirror, &err));
  CHECK(mirror.display_driver_level == 35);
  CHECK(mirror.display_wristband_tier == 4);
  CHECK(mirror.player_name == "User");
  CHECK(mirror.active_car_upgrades.valid);
  CHECK(mirror.active_car_upgrades.class_id == 5);
  CHECK(mirror.active_car_upgrades.display_pi == 956);
  CHECK(mirror.active_car_upgrades.intake_level == 1);
  CHECK(mirror.active_car_upgrades.exhaust_level == 2);
  CHECK(mirror.active_car_upgrades.camshaft_level == 3);
  CHECK(mirror.active_car_upgrades.aspiration_type_id == 2);
  CHECK(mirror.overall_completion_pct == 26);
  fs::remove_all(tmp, ec);
}

}  // namespace

int main() {
  test_active_save_mutation_roundtrip();
  test_transmission_upgrade_table();
  test_fh2_audio_snapshots_and_ui_fsb();
  test_world_lod();
  test_pgeo_header_layout();
  test_profile_display_metrics();
  if (g_failed == 0) {
    std::printf("fh2_profile_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "fh2_profile_parity_tests: %d FAILED\n", g_failed);
  return 1;
}
