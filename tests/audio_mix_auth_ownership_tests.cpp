// Slice 6 structural ownership & retail contract tests for guest-authoritative
// TU4 CAudioDynamics 10x22 category mix, snapshot authority, DSP routing, and zero Q020 oscillators.
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

#include "audio/audio_engine.h"
#include "audio/bake.h"
#include "audio/engine_player.h"
#include "audio/fmod_session_engine.h"
#include "audio/snapshot_routing.h"
#include "audio/snapshots.h"
#include "audio/sources.h"
#include "fh1data/db_upgrade_catalog.h"
#include "shift/core/io_utils.h"
#include "shift/forzatech_audio_api.h"
#include "shift/vfs/vfs.h"

namespace {

int g_failures = 0;

void check_true(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

struct AudioAuthAudit {
  bool ok = true;
  std::string offending;
};

AudioAuthAudit audit_auth_category_gains(const std::array<float, audio::kCategories>& expected,
                                         const std::array<float, audio::kCategories>& actual, bool check_rally_group9) {
  for (size_t i = 0; i < audio::kCategories; ++i) {
    if (!std::isfinite(actual[i]) || actual[i] < 0.0f || actual[i] > 1.0f) {
      return {false, "auth_mix_nonfinite_gain:cat_" + std::to_string(i)};
    }
  }
  if (std::fabs(actual[0] - expected[0]) > 1e-3f) {
    return {false, "auth_mix_focus_car_stomped"};
  }
  if (check_rally_group9 && std::fabs(actual[13] - expected[13]) > 0.05f) {
    return {false, "auth_mix_group9_rally_dropped"};
  }
  for (size_t i = 0; i < audio::kCategories; ++i) {
    if (expected[i] > 0.01f && actual[i] > 1e-4f) {
      const float db_err = std::fabs(20.0f * std::log10(actual[i] / expected[i]));
      if (db_err > 3.0f) {
        return {false, "auth_mix_lufs_drift:cat_" + std::to_string(i)};
      }
    } else if (std::fabs(actual[i] - expected[i]) > 0.02f) {
      return {false, "auth_mix_gain_mismatch:cat_" + std::to_string(i)};
    }
  }
  return {true, {}};
}

AudioAuthAudit verify_abi_and_wiring(const std::string& api_hdr, const std::string& ctx_src,
                                     const std::string& snap_hdr, const std::string& snap_src) {
  if constexpr (SHIFT_FORZATECH_AUDIO_ABI_VERSION < 6u) {
    return {false, "audio_abi_v6: SHIFT_FORZATECH_AUDIO_ABI_VERSION must be >= 6 for ShiftAudioAuthMixDesc"};
  }
  if (api_hdr.find("ShiftAudioAuthMixDesc") == std::string::npos ||
      api_hdr.find("shift_audio_sync_auth_mix") == std::string::npos) {
    return {false, "audio_abi_v6: missing ShiftAudioAuthMixDesc / shift_audio_sync_auth_mix in forzatech_audio_api.h"};
  }
  const bool has_v6_arrays = api_hdr.find("group_snapshot_ids[10]") != std::string::npos &&
                             api_hdr.find("category_gains[22]") != std::string::npos;
  const bool has_v7_arrays = api_hdr.find("SHIFT_AUDIO_CATEGORY_COUNT 22u") != std::string::npos &&
                             api_hdr.find("SHIFT_AUDIO_GROUP_COUNT 10u") != std::string::npos &&
                             api_hdr.find("group_snapshot_ids[SHIFT_AUDIO_MAX_GROUPS]") != std::string::npos &&
                             api_hdr.find("category_gains[SHIFT_AUDIO_MAX_CATEGORIES]") != std::string::npos;
  if (!has_v6_arrays && !has_v7_arrays) {
    return {false, "audio_abi_v6: ShiftAudioAuthMixDesc must carry 22 TU4 categories and 10 snapshot groups"};
  }
  if (ctx_src.find("shift_audio_sync_auth_mix") == std::string::npos ||
      ctx_src.find("set_auth_category_gains") == std::string::npos) {
    return {false, "forzatech_audio_context.cpp: shift_audio_sync_auth_mix not wired to set_auth_category_gains"};
  }
  if (ctx_src.find("std::sin(") != std::string::npos || ctx_src.find("sinf(") != std::string::npos) {
    return {false, "Q020_violation: synthetic oscillator found in forzatech_audio_context.cpp"};
  }
  if (snap_hdr.find("set_auth_category_gains") == std::string::npos ||
      snap_src.find("auth_mix_active()") == std::string::npos) {
    return {false, "SnapshotMatrix: missing lock-free guest-authoritative category gain override"};
  }
  return {true, {}};
}

void test_live_snapshot_matrix_auth_authority() {
  audio::SnapshotMatrix m;
  const char* xml =
      "<MixSnapshots>"
      "  <FreeRoam group=\"Gameplay\">"
      "    <FocusCar active=\"1\" destvolume=\"0.35\" fadetime=\"0.0\"/>"
      "    <GameMusic active=\"1\" destvolume=\"1.0\" fadetime=\"0.0\"/>"
      "  </FreeRoam>"
      "  <Paused group=\"Gameplay\">"
      "    <FocusCar active=\"1\" destvolume=\"0.0\" fadetime=\"0.0\"/>"
      "    <GameMusic active=\"1\" destvolume=\"0.25\" fadetime=\"0.0\"/>"
      "  </Paused>"
      "</MixSnapshots>";
  check_true(m.parse(xml), "SnapshotMatrix parses minimal retail XML");

  // 1. Push TU4 FreeRoam + RallyCoDriver group 9 (GameMusic=0.60) + PreEvent CarWind=0.0.
  std::array<float, audio::kCategories> expected{};
  expected.fill(1.0f);
  expected[int(audio::Category::kFocusCar)] = 0.35f;
  expected[int(audio::Category::kOppCar)] = 0.35f;
  expected[int(audio::Category::kCarWind)] = 0.0f;
  expected[int(audio::Category::kTire)] = 0.25f;
  expected[int(audio::Category::kGameMusic)] = 0.60f;
  expected[int(audio::Category::kRallyCoDriver)] = 1.0f;
  m.set_auth_category_gains(expected.data(), expected.size());
  check_true(m.auth_mix_active(), "SnapshotMatrix enables guest-authoritative mix mode");

  // 2. Attempt competing host snapshot stomp ("Paused" + dynamics crash): MUST be ignored under guest authority!
  check_true(!m.activate("Paused"), "competing host Paused activate rejected while guest auth is active");
  m.update_dynamics(0.05, 10.0f, 140.0f);

  std::array<float, audio::kCategories> actual{};
  for (int i = 0; i < audio::kCategories; ++i) actual[size_t(i)] = m.gain(audio::Category(i));
  const auto res = audit_auth_category_gains(expected, actual, true);
  check_true(res.ok, res.offending.c_str());
  check_true(std::fabs(m.bus_gain(audio::Bus::kEngine) - 0.35f) < 1e-5f, "Bus::kEngine matches FocusCar=0.35");
  check_true(std::fabs(m.bus_gain(audio::Bus::kWind) - 0.0f) < 1e-5f, "Bus::kWind matches PreEvent CarWind=0.0");
  check_true(std::fabs(m.bus_gain(audio::Bus::kMusic) - 0.60f) < 1e-5f, "Bus::kMusic matches RallyCoDriver=0.60");

  // 3. Push Paused state from TU4 (FocusCar=0.0, GameMusic=0.25) -> takes effect immediately.
  std::array<float, audio::kCategories> paused{};
  paused.fill(0.0f);
  paused[int(audio::Category::kGameMusic)] = 0.25f;
  paused[int(audio::Category::kGameUI)] = 1.0f;
  paused[int(audio::Category::kVO)] = 1.0f;
  m.set_auth_category_gains(paused.data(), paused.size());
  check_true(std::fabs(m.bus_gain(audio::Bus::kEngine) - 0.0f) < 1e-5f, "TU4 Paused silences Bus::kEngine");
  check_true(std::fabs(m.bus_gain(audio::Bus::kMusic) - 0.25f) < 1e-5f, "TU4 Paused ducks Bus::kMusic to 0.25");

  // 4. NaN / out-of-range sanitization: NaN -> 0.0, >1 -> 1.0 (zero NaN PCM).
  std::array<float, audio::kCategories> bad = expected;
  bad[int(audio::Category::kTurbo)] = std::numeric_limits<float>::quiet_NaN();
  bad[int(audio::Category::kBackfire)] = 3.5f;
  m.set_auth_category_gains(bad.data(), bad.size());
  check_true(m.gain(audio::Category::kTurbo) == 0.0f, "NaN gain sanitized to 0.0");
  check_true(m.gain(audio::Category::kBackfire) == 1.0f, "over-unity gain clamped to 1.0");

  // 5. Handback clears guest authority and restores XML matrix activation.
  m.clear_auth_category_gains();
  check_true(!m.auth_mix_active(), "clear_auth_category_gains restores host matrix mode");
  check_true(m.activate("Paused"), "XML Paused snapshot works again after handback");
  check_true(std::fabs(m.bus_gain(audio::Bus::kMusic) - 0.25f) < 1e-5f, "XML matrix Paused gain matches 0.25");
}

void run_negative_controls() {
  std::array<float, audio::kCategories> freeroam{};
  freeroam.fill(1.0f);
  freeroam[0] = 0.35f;   // FocusCar
  freeroam[1] = 0.35f;   // OppCar
  freeroam[13] = 0.60f;  // GameMusic under TU4 group 9 RallyCoDriverPlaying (0.60)

  // NC1: Competing host Paused snapshot stomps FocusCar (0.35 -> 0.0) -> fails naming auth_mix_focus_car_stomped.
  auto nc1_actual = freeroam;
  nc1_actual[0] = 0.0f;
  const auto nc1 = audit_auth_category_gains(freeroam, nc1_actual, false);
  check_true(!nc1.ok && nc1.offending == "auth_mix_focus_car_stomped",
             "NC1: host Paused stomp on FocusCar must fail naming auth_mix_focus_car_stomped");

  // NC2: Dropping 10th TU4 group (RallyCoDriver 0.60 duck -> 1.0) -> fails naming auth_mix_group9_rally_dropped.
  auto nc2_actual = freeroam;
  nc2_actual[13] = 1.0f;
  const auto nc2 = audit_auth_category_gains(freeroam, nc2_actual, true);
  check_true(!nc2.ok && nc2.offending == "auth_mix_group9_rally_dropped",
             "NC2: dropped group 9 RallyCoDriver duck must fail naming auth_mix_group9_rally_dropped");

  // NC3: Double-ducking VOPlaying (GameMusic 0.25 -> 0.125 = -6 dB > 3 dB LUFS) -> fails naming auth_mix_lufs_drift.
  auto vo_expected = freeroam;
  vo_expected[13] = 0.25f;
  auto nc3_actual = vo_expected;
  nc3_actual[13] = 0.125f;
  const auto nc3 = audit_auth_category_gains(vo_expected, nc3_actual, false);
  check_true(!nc3.ok && nc3.offending.find("auth_mix_lufs_drift") != std::string::npos,
             "NC3: double-ducking GameMusic (-6 dB) must fail naming auth_mix_lufs_drift");

  // NC4: Non-finite NaN gain injection -> fails naming auth_mix_nonfinite_gain.
  auto nc4_actual = freeroam;
  nc4_actual[4] = std::numeric_limits<float>::quiet_NaN();
  const auto nc4 = audit_auth_category_gains(freeroam, nc4_actual, false);
  check_true(!nc4.ok && nc4.offending.find("auth_mix_nonfinite_gain") != std::string::npos,
             "NC4: NaN category gain must fail naming auth_mix_nonfinite_gain");
}

AudioAuthAudit audit_external_mix_bus_parity(float opp_eff, float tyre_eff, float amb_eff, float engine_master) {
  auto err_db = [](float actual, float expected) {
    return (actual > 1e-5f && expected > 1e-5f) ? std::fabs(20.0f * std::log10(actual / expected)) : 99.0f;
  };
  if (err_db(opp_eff, 0.35f) > 0.1f) return {false, "auth_mix_double_atten:kOtherCars"};
  if (err_db(tyre_eff, 0.30f) > 0.1f) return {false, "auth_mix_double_atten:kTyres"};
  if (err_db(amb_eff, 1.00f) > 0.1f) return {false, "auth_mix_fh2_trim_leak:kAmbience"};
  if (err_db(engine_master, 1.20f) > 0.1f) return {false, "auth_mix_engine_master_drift"};
  return {true, {}};
}

bool has_early_return_before_render_mu(const std::string& src, const std::string& sig) {
  const size_t start = src.find(sig);
  if (start == std::string::npos) return false;
  const size_t body_end = src.find("\n}", start);
  const std::string body = src.substr(start, (body_end == std::string::npos ? src.size() : body_end) - start);
  const size_t ret_pos = body.find("return;");
  const size_t lock_pos = body.find("lock(render_mu_)");
  return ret_pos != std::string::npos && lock_pos != std::string::npos && ret_pos < lock_pos;
}

void test_fh1_external_mix_and_master_parity(const std::filesystem::path& root) {
  const auto tmp = std::filesystem::temp_directory_path() / "shift_fh1_audio_parity_test";
  std::filesystem::create_directories(tmp / "media/audio");
  std::ofstream(tmp / "media/audio/AudioEngineConfig.xml")
      << R"xml(<AudioEngineConfig gamePlayerEngine="0.45" gameOpponentEngine="0.25" gameTire="0.25" gameCarWind="1.0" gameAmbient="1.0" gameAmbientDynamic="1.0" gameMusic="0.40"/>)xml";

  // 1. FH1 load_for_title must ignore unused AudioEngineConfig game* levels and FH2 1.4x trim.
  audio::RetailMixLevels fh1_mix;
  fh1_mix.load_for_title(tmp, "fh1");
  check_true(std::fabs(fh1_mix.scale(audio::Bus::kOtherCars, "FreeRoam") - 1.0f) < 1e-5f,
             "FH1 RetailMixLevels keeps Bus::kOtherCars at 1.0 (no 0.25 double attenuation)");
  check_true(std::fabs(fh1_mix.scale(audio::Bus::kTyres, "FreeRoam") - 1.0f) < 1e-5f,
             "FH1 RetailMixLevels keeps Bus::kTyres at 1.0 (no 0.25 double attenuation)");
  check_true(std::fabs(fh1_mix.scale(audio::Bus::kAmbience, "FreeRoam") - 1.0f) < 1e-5f,
             "FH1 RetailMixLevels keeps Bus::kAmbience at 1.0 (no FH2 1.4x trim leak)");
  check_true(std::fabs(fh1_mix.scale(audio::Bus::kEngine, "FreeRoam") - 1.0f) < 1e-5f,
             "FH1 RetailMixLevels keeps Bus::kEngine at 1.0 (no FH2 1.4x trim leak)");

  // 2. FH2 load_for_title matches retail AudioEngineConfig.xml (1.0x driving bed, no synthetic 1.4x trim).
  audio::RetailMixLevels fh2_mix;
  fh2_mix.load_for_title(tmp, "fh2");
  check_true(std::fabs(fh2_mix.scale(audio::Bus::kAmbience, "FreeRoam") - 1.0f) < 1e-5f,
             "FH2 RetailMixLevels keeps Bus::kAmbience at exact retail 1.0x (no synthetic 1.4x trim)");

  // 3. Under auth_mix_active() == true, AudioEngine ignores even hostile synthetic RetailMixLevels overrides.
  audio::RetailMixLevels hostile_mix = fh2_mix;
  hostile_mix.driving_bed_gain = 1.4f;
  audio::AudioEngine eng(48000);
  check_true(eng.load_snapshot_matrix_xml(
                 R"xml(<MixSnapshots><FreeRoam group="Gameplay"><FocusCar active="1" destvolume="0.35"/>)"
                 R"xml(<OppCar active="1" destvolume="0.35"/><Tire active="1" destvolume="0.30"/>)"
                 R"xml(<AmbientStatic active="1" destvolume="1.0"/><GameMusic active="1" destvolume="1.0"/>)"
                 R"xml(</FreeRoam></MixSnapshots>)xml"),
             "AudioEngine parses snapshot XML");
  eng.set_master_dsp_config({.compressor_bypass = true, .saturator_bypass = true});
  eng.set_external_buses(
      [](void*, audio::Bus bus, float* out, int frames) {
        if (bus != audio::Bus::kAmbience && bus != audio::Bus::kMusic) return false;
        for (int i = 0; i < frames; ++i) out[2 * i + (bus == audio::Bus::kAmbience)] = 0.2f;
        return true;
      },
      nullptr, &hostile_mix);
  std::array<float, audio::kCategories> auth{};
  auth.fill(1.0f);
  auth[int(audio::Category::kFocusCar)] = 0.35f;
  auth[int(audio::Category::kOppCar)] = 0.35f;
  auth[int(audio::Category::kTire)] = 0.30f;
  auth[int(audio::Category::kGameMusic)] = 0.60f;
  eng.set_auth_category_gains(auth.data(), auth.size());
  std::array<float, 4096 * 2> pcm{};
  for (int i = 0; i < 4; ++i) eng.render_offline(pcm.data(), 4096);
  check_true(std::fabs(pcm[8190] - 0.12f) < 1e-4f, "auth_mix_active renders exact GameMusic=0.60 without scaling");
  check_true(std::fabs(pcm[8191] - 0.20f) < 1e-4f, "auth_mix_active blocks synthetic 1.4x trim on AmbientStatic");

  // 4. Non-auth FH1 and FH2 mixes both render AmbientStatic at exact retail 1.0x (0.20f).
  eng.clear_auth_category_gains();
  eng.set_external_buses(
      [](void*, audio::Bus bus, float* out, int frames) {
        if (bus != audio::Bus::kAmbience) return false;
        for (int i = 0; i < frames; ++i) out[2 * i + 1] = 0.2f;
        return true;
      },
      nullptr, &fh1_mix);
  eng.activate_matrix_snapshot("FreeRoam");
  for (int i = 0; i < 4; ++i) eng.render_offline(pcm.data(), 4096);
  check_true(std::fabs(pcm[8191] - 0.20f) < 1e-4f, "non-auth FH1 renders exact AmbientStatic=1.0x");
  eng.set_external_buses(
      [](void*, audio::Bus bus, float* out, int frames) {
        if (bus != audio::Bus::kAmbience) return false;
        for (int i = 0; i < frames; ++i) out[2 * i + 1] = 0.2f;
        return true;
      },
      nullptr, &fh2_mix);
  for (int i = 0; i < 4; ++i) eng.render_offline(pcm.data(), 4096);
  check_true(std::fabs(pcm[8191] - 0.20f) < 1e-4f, "non-auth FH2 renders exact retail AmbientStatic=1.0x");
  std::filesystem::remove_all(tmp);

  // 5. FmodSessionEngine FH1 master parity + lock-free unchanged setters (#157).
  check_true(std::fabs(audio::FmodSessionEngine::kFh1EngineMaster - 1.20) < 1e-6,
             "FmodSessionEngine::kFh1EngineMaster matches calibrated AudioHost::kEngineMaster=1.20");
  const auto ok_audit =
      audit_external_mix_bus_parity(0.35f, 0.30f, 1.00f, float(audio::FmodSessionEngine::kFh1EngineMaster));
  check_true(ok_audit.ok, ok_audit.offending.c_str());
  const auto nc5 = audit_external_mix_bus_parity(0.35f * 0.25f, 0.30f, 1.00f, 1.20f);
  check_true(!nc5.ok && nc5.offending == "auth_mix_double_atten:kOtherCars",
             "NC5: opponent=0.25 double attenuation must fail naming auth_mix_double_atten:kOtherCars");
  const auto nc6 = audit_external_mix_bus_parity(0.35f, 0.30f * 0.25f, 1.00f, 1.20f);
  check_true(!nc6.ok && nc6.offending == "auth_mix_double_atten:kTyres",
             "NC6: tyre=0.25 double attenuation must fail naming auth_mix_double_atten:kTyres");
  const auto nc7 = audit_external_mix_bus_parity(0.35f, 0.30f, 1.40f, 1.20f);
  check_true(!nc7.ok && nc7.offending == "auth_mix_fh2_trim_leak:kAmbience",
             "NC7: FH2 1.4x trim leak must fail naming auth_mix_fh2_trim_leak:kAmbience");
  const auto nc8 = audit_external_mix_bus_parity(0.35f, 0.30f, 1.00f, 0.60f);
  check_true(!nc8.ok && nc8.offending == "auth_mix_engine_master_drift",
             "NC8: kEngineMaster=0.60 drift must fail naming auth_mix_engine_master_drift");

  std::string fse_src;
  check_true(shift::core::read_text_file(root / "libs/audio/src/fmod_session_engine.cpp", fse_src),
             "read fmod_session_engine.cpp");
  check_true(fse_src.find("driving_bed_gain = 1.4f") == std::string::npos,
             "fmod_session_engine.cpp must not hardcode FH2 driving_bed_gain = 1.4f");
  check_true(has_early_return_before_render_mu(fse_src, "void FmodSessionEngine::set_master_gain("),
             "set_master_gain returns before locking render_mu_ when unchanged");
  check_true(has_early_return_before_render_mu(fse_src, "void FmodSessionEngine::set_mix_bus_gain("),
             "set_mix_bus_gain returns before locking render_mu_ when unchanged");
  check_true(has_early_return_before_render_mu(fse_src, "void FmodSessionEngine::set_music_gain("),
             "set_music_gain returns before locking render_mu_ when unchanged");
  check_true(has_early_return_before_render_mu(fse_src, "void FmodSessionEngine::set_snapshot_mode("),
             "set_snapshot_mode returns before locking render_mu_ when unchanged");

  audio::FmodSessionEngine session;
  session.set_master_gain(1.0f);
  session.set_mix_bus_gain(audio::Bus::kEngine, 1.0f);
  session.set_music_gain(0.0f);
  session.set_snapshot_mode(audio::AudioSnapshotMode::kFreeRoam);
}

double measure_player_rms_db(audio::EnginePlayer& ep, double rpm) {
  ep.master = audio::FmodSessionEngine::kFh1EngineMaster;
  ep.category_gain = 0.35;
  ep.category_applied_after = true;
  audio::EnginePlayer::Update u{};
  u.rpm = rpm;
  u.throttle = 1.0;
  u.pos_torque = 1.0;
  u.view = audio::View::kFollow;
  std::vector<float> buf(9600 * 2, 0.0f);
  for (int k = 0; k < 6; ++k) {
    ep.set(u);
    ep.render(buf.data(), 9600);
  }
  double sq = 0.0;
  for (float s : buf) sq += double(s) * double(s);
  const double rms = std::sqrt(sq / double(buf.size())) * 0.35;  // post-matrix FreeRoam FocusCar 0.35
  return 20.0 * std::log10(std::max(rms, 1e-6));
}

void test_stock_upgrade_descriptor_delta_contract() {
  // SPEC-ENGINE-SOUND Q322: descriptor_dsp_scalar uses fitted - stock (0 for stock cars even when stock is L1/L2).
  check_true(std::fabs(audio::EnginePlayer::descriptor_dsp_scalar(0, 0, 0) - 0.0) < 1e-6,
             "AUD-4b: stock car (fitted == stock) has descriptor_dsp_scalar == 0.0");
  // Career upgraded car: +2 intake, +2 exhaust, +1 cam over stock L(1/1/2) -> (0.33 + 1.34 + 0.165) / 3 = 0.61167.
  const double expected_up = (0.165 * 2 + 0.67 * 2 + 0.165 * 1) / 3.0;
  check_true(std::fabs(audio::EnginePlayer::descriptor_dsp_scalar(2, 2, 1) - expected_up) < 1e-6,
             "AUD-4b: upgraded car uses fitted - stock delta for descriptor_dsp_scalar");
}

void test_retail_fh2_r8_stock_upgrade_levels(const std::filesystem::path& root) {
  const auto fh2_disc = root.parent_path() / "lavender-shift/.local/game/disc";
  if (!std::filesystem::exists(fh2_disc / "media/db/gamedb.slt") ||
      !std::filesystem::exists(fh2_disc / "media/audio/cars/Engines/EngineTuning.zip")) {
    return;
  }
  shift::vfs::VirtualFileSystem vfs;
  auto dm = shift::vfs::DirectoryMount::open(fh2_disc);
  if (!dm) return;
  vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc);

  std::vector<uint8_t> db_bytes;
  check_true(vfs.read_file("media/db/gamedb.slt", db_bytes, nullptr), "AUD-4b: read FH2 gamedb.slt via VFS");
  std::unordered_map<std::string, fh1::StockEngineAudioLevels> stock_map;
  std::string db_err;
  check_true(fh1::load_stock_engine_audio_levels_from_sqlite_bytes(db_bytes, stock_map, &db_err),
             "AUD-4b: parse FH2 gamedb.slt IsStock upgrade levels");
  check_true(stock_map.size() >= 200u, "AUD-4b: FH2 gamedb.slt exposes >= 200 stock car audio rows");
  const auto r8_it = stock_map.find("aud_r8plus_13");
  check_true(r8_it != stock_map.end() && r8_it->second.intake_level == 1 && r8_it->second.exhaust_level == 1 &&
                 r8_it->second.cam_level == 2,
             "AUD-4b: retail FH2 AUD_R8Plus_13 IsStock levels are L(1/1/2), not L0");
  const auto hur_it = stock_map.find("lam_huracan_15");
  check_true(hur_it != stock_map.end() && hur_it->second.intake_level == 2 && hur_it->second.exhaust_level == 1,
             "AUD-4b: retail FH2 LAM_Huracan_15 IsStock levels are L(2/1/x)");
  const auto cor_it = stock_map.find("vw_corrado_95");
  check_true(cor_it != stock_map.end() && cor_it->second.intake_level == 0 && cor_it->second.exhaust_level == 0,
             "AUD-4b: retail FH2 VW_Corrado_95 IsStock levels stay L(0/0/0)");

  audio::ScopedVfsAudioMount vm(&vfs);
  audio::SoundFiles sf;
  if (!sf.open_from_vfs(vfs, vm.root())) return;
  const auto tmp_cache = std::filesystem::temp_directory_path() / "shift_aud4b_r8_probe";
  auto render_r8 = [&](int in_lv, int ex_lv, size_t& out_groups) {
    audio::BakedSound baked;
    std::string err;
    out_groups = 0;
    if (!audio::decode_engine_sound_runtime(sf, "AUD_R8Plus_13", tmp_cache, baked, &err, {in_lv, ex_lv})) {
      return -120.0;
    }
    out_groups = baked.loaded.sound.groups.size();
    audio::EnginePlayer ep(baked.loaded.sound, baked.table(), 48000, 800.0, 9000.0, baked.intake_chuff());
    ep.descriptor_scalar = audio::EnginePlayer::descriptor_dsp_scalar(0, 0, 0);
    return measure_player_rms_db(ep, 6000.0);
  };
  size_t groups_l0 = 0, groups_stock = 0;
  const double db_l0 = render_r8(0, 0, groups_l0);
  const double db_stock = render_r8(r8_it->second.intake_level, r8_it->second.exhaust_level, groups_stock);
  std::printf(
      "AUD-4b retail FH2 AUD_R8Plus_13: broken_L0(groups=%zu)=%.2f dBFS vs stock_L1(groups=%zu)=%.2f dBFS "
      "(recovery=+%.2f dB)\n",
      groups_l0, db_l0, groups_stock, db_stock, db_stock - db_l0);
  check_true(groups_stock == 4u && db_stock > -22.0,
             "AUD-4b: retail stock AUD_R8Plus_13 L(1/1) loads all 4 emission groups above -22 dBFS");
  // Negative control: hardcoded L0 omits Intake+Exhaust (NA.xml), collapsing to 1 group and dropping >= 6 dB.
  check_true(groups_l0 == 1u && db_l0 < db_stock - 6.0,
             "AUD-4b NC: hardcoded L0 on AUD_R8Plus_13 collapses to 1 group and loses >= 6 dB");
  std::error_code ec;
  std::filesystem::remove_all(tmp_cache, ec);
}

}  // namespace

int main() {
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  std::string api_hdr, ctx_src, snap_hdr, snap_src;
  check_true(shift::core::read_text_file(root / "libs/forzatech_audio/include/shift/forzatech_audio_api.h", api_hdr),
             "read forzatech_audio_api.h");
  check_true(shift::core::read_text_file(root / "libs/forzatech_audio/src/forzatech_audio_context.cpp", ctx_src),
             "read forzatech_audio_context.cpp");
  check_true(shift::core::read_text_file(root / "libs/audio/include/audio/snapshots.h", snap_hdr), "read snapshots.h");
  check_true(shift::core::read_text_file(root / "libs/audio/src/snapshots.cpp", snap_src), "read snapshots.cpp");

  const auto wiring = verify_abi_and_wiring(api_hdr, ctx_src, snap_hdr, snap_src);
  check_true(wiring.ok, wiring.offending.c_str());

  test_live_snapshot_matrix_auth_authority();
  test_fh1_external_mix_and_master_parity(root);
  test_stock_upgrade_descriptor_delta_contract();
  test_retail_fh2_r8_stock_upgrade_levels(root);
  run_negative_controls();

  if (g_failures == 0) {
    std::printf("audio_mix_auth_ownership_tests: ALL PASSED\n");
  }
  return g_failures == 0 ? 0 : 1;
}
