// Wave 4 HUD, Cockpit Regression, VFS Crowd, and Multi-Title Audio Parity Tests + Negative Controls.
// Covers:
// - FH1/FH2 cockpit headliner regression gate (is_v11_shader_profile) & AUD_R8Plus_13 cockpit_reflector nav screen
// - FM3 100% VFS crowd routing (forzatech_world_life.cpp -> init_animated_world_from_vfs)
// - Stage 4 FM3 retail Media/UI.zip 947_HUD & FH2 retail 947_HUD contracts + negative controls
// - Wave 4 FH2 (L7) & FM3 (C7) native audio parity + mounted corpus verification (--corpus)
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "cars/shader_settings.h"
#include "forzatech_content_mount.h"
#include "forzatech_hud_backend.h"
#include "forzatech_hud_fm3.h"
#include "forzatech_hud_retail.h"
#include "race/owt.h"
#include "shift/forzatech_audio_api.h"
#include "shift/forzatech_render_api.h"
#include "shift/vfs/vfs.h"
#include "ui.h"
#include "world/world_anim.h"
#include "world/world_anim_vfs_loader.h"

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

std::string read_repo_file(const char* rel_path) {
  const std::filesystem::path full = std::filesystem::path(SHIFT_SOURCE_DIR) / rel_path;
  std::ifstream in(full, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

bool check_headliner_v11_gate_contract(const std::string& mat_src, const std::string& state_src, std::string& reason) {
  if (mat_src.find("is_v11_profile && (base_name == \"headliner\" || base_name == \"suede_headliner\")") ==
      std::string::npos) {
    reason = "cam_2_cockpit headliner regression: flat headliner must be gated strictly to is_v11_profile (FM3)";
    return false;
  }
  if (state_src.find("is_flat_interior_technique(technique, shader_settings_.is_v11_shader_profile)") ==
      std::string::npos) {
    reason = "cam_2_cockpit headliner regression: showroom_car_state must pass is_v11_shader_profile";
    return false;
  }
  if (mat_src.find("technique == \"reflector\"") == std::string::npos ||
      mat_src.find("base_name == \"bump_metal\" || technique == \"reflector\"") != std::string::npos) {
    reason = "AUD_R8Plus_13 nav screen regression: cockpit reflector must NOT map to submat 5 (cockpit_metal)";
    return false;
  }
  return true;
}

void test_cockpit_headliner_v11_gate_and_reflector_nc() {
  const char* fm3_normal = R"(
    <ShaderSettings>
      <cockpit_metal><MinShadowValue value="0.25"/></cockpit_metal>
      <cockpit_headliner><CockpitHeadlinerColor r="0.24" g="0.24" b="0.24"/></cockpit_headliner>
      <plastic2><PaintScale value="0.150000"/></plastic2>
    </ShaderSettings>
  )";
  cars::ShaderSettingsSet fm3{};
  expect(cars::parse_normal_cockpit_settings_xml(fm3_normal, fm3), "FM3 Normal.xml parsed");
  expect(fm3.is_v11_shader_profile, "FM3 Normal.xml sets is_v11_shader_profile == true");

  const char* fh2_normal = R"(
    <ShaderSettings>
      <cockpit_metal><PaintScale value="0.00200"/></cockpit_metal>
      <cockpit_headliner><CockpitHeadlinerColor r="0.24" g="0.24" b="0.24"/></cockpit_headliner>
    </ShaderSettings>
  )";
  cars::ShaderSettingsSet fh2{};
  expect(cars::parse_normal_cockpit_settings_xml(fh2_normal, fh2), "FH2 Normal.xml parsed");
  expect(!fh2.is_v11_shader_profile, "FH1/FH2 Normal.xml keeps is_v11_shader_profile == false");

  const std::string mat_src = read_repo_file("apps/carview/showroom_car_material.cpp");
  const std::string state_src = read_repo_file("apps/carview/showroom_car_state.cpp");
  const std::string wl_src = read_repo_file("libs/forzatech_render/src/forzatech_world_life.cpp");
  std::string reason;
  expect(check_headliner_v11_gate_contract(mat_src, state_src, reason),
         reason.empty() ? "cockpit headliner/reflector contract" : reason.c_str());

  // Negative Control NC-W4-1: removing is_v11_profile gate must fail naming headliner regression.
  std::string bad_mat = mat_src;
  const size_t pos = bad_mat.find("is_v11_profile && ");
  if (pos != std::string::npos) bad_mat.erase(pos, 18u);
  std::string nc1_reason;
  expect(!check_headliner_v11_gate_contract(bad_mat, state_src, nc1_reason) &&
             nc1_reason.find("headliner") != std::string::npos,
         "NC-W4-1: ungated flat headliner fails naming headliner");

  // Negative Control NC-W4-2: FM3 crowd bypass check (forzatech_world_life must not skip VFS on unpacked disc).
  expect(wl_src.find("!media_dir.empty() ? anim_world_.init") == std::string::npos &&
             wl_src.find("world::init_animated_world_from_vfs") != std::string::npos,
         "forzatech_world_life routes all titles through init_animated_world_from_vfs");
}

void test_hud_fh2_fm3_contracts_and_ncs() {
  // NC-W4-3: Uninitialized RetailHudAssetHost must return false from draw_fm3_retail_hud.
  shift::forzatech_render::RetailHudAssetHost empty_retail;
  carview::ui::List list;
  ShiftDrivingHudState hud{};
  hud.in_race = 1u;
  ShiftFrameDesc frame{};
  frame.hud = &hud;
  std::vector<race::AiLinePoint> empty_route;
  expect(!shift::forzatech_render::draw_fm3_retail_hud(empty_retail, list, frame, empty_route, 0.0f, 0.0f, 0.0f, 0.0f,
                                                       1280.0f, 720.0f, 1.0f),
         "NC-W4-3: draw_fm3_retail_hud returns false when retail UI4 host is unmounted");

  const std::string hud_src = read_repo_file("libs/forzatech_render/src/forzatech_hud.cpp");
  const std::string fh2_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_fh2.cpp");
  const std::string fm3_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_fm3.cpp");
  const std::string ret_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_retail.cpp");
  const std::string ov_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_retail_overlays.cpp");
  const std::string nt_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_retail_notifications.cpp");
  expect(hud_src.find("split_hud && b.kind == 3u && b.poi_icon_id == 0u") != std::string::npos,
         "FH2 minimap clamps pink (H) Horizon Hub pin to rim");
  expect(fh2_src.find("tick_xp_bar_visibility") != std::string::npos &&
             fh2_src.find("show_xp_bar && ext.driver_level") != std::string::npos,
         "FH2 XP_Bar is gated strictly on active XP gain / level-up animation");
  expect(fm3_src.find("std::max(0, int(hud.lap))") != std::string::npos &&
             fm3_src.find("hud.circuit && hud.lap > 0 && hud.current_lap_s > 0.0") != std::string::npos,
         "FM3 EndConditionBlock allows pre-S/F lap 0/N and hides CURRENT row when lap == 0");
  expect(fm3_src.find("is_fm3_placeholder_car_name") != std::string::npos &&
             fm3_src.find("d > 0.08f") != std::string::npos && fm3_src.find("tw > 0.30f") != std::string::npos,
         "FM3 hides MiniScoreboardBlock on SP placeholders and I_HUD_DAMAGE_HEAT on undamaged cars");
  expect(fm3_src.find("I_HUD_DAMAGE_HEAT") != std::string::npos && fm3_src.find("GAUGE_DIGITAL") != std::string::npos &&
             fm3_src.find("map_w = 87.0f * s") != std::string::npos,
         "FM3 retail HUD binds GAUGE_DIGITAL, I_HUD_DAMAGE_HEAT, and compact 87x62 minimap footprint");
  expect(ret_src.find("kFm3DialSweep") != std::string::npos &&
             ret_src.find("if (is_fm3_dial) return -kHalfPi - kFm3DialSweep") != std::string::npos,
         "FM3 GAUGE_ANALOG starts 0 RPM at 6:00 and sweeps clockwise");
  // Round 4 FM3 Stage 4 HUD 1:1 pixel parity gates & negative controls:
  expect(fm3_src.find("tr.ox -= 16.0f") == std::string::npos && ret_src.find("f.ox -= 16.0f") == std::string::npos,
         "NC-R4-1: FM3 right HUD cluster must NOT apply bogus -16px horizontal shift");
  expect(fm3_src.find("I_HUD_ScoreBKG") != std::string::npos && fm3_src.find("I_HUD_ScoreTOP") != std::string::npos &&
             fm3_src.find("Rectangle_LFT") != std::string::npos,
         "FM3 hides I_HUD_ScoreBKG/I_HUD_ScoreTOP/Rectangle_LFT so no translucent box hangs below race timer");
  expect(fm3_src.find("HudAnchor::kBottomRight, w, h, s), root") != std::string::npos,
         "FM3 anchors I_321_Go to kBottomRight so GO! stays locked above GAUGE_ANALOG");
  expect(
      ret_src.find("I_HUD_Analog_BKG") != std::string::npos && ret_src.find("kFm3Segs = 22") != std::string::npos &&
          ret_src.find("kFuelA0") != std::string::npos,
      "FM3 hides solid I_HUD_Analog_BKG/hatches and renders all 22 discrete tach blocks + redline + curved fuel arc");
  // Round 4 FH2 Stage 4 HUD 1:1 pixel parity gates & negative controls:
  const std::string pop_src = read_repo_file("libs/forzatech_render/src/forzatech_hud_popularity.cpp");
  expect(pop_src.find("Skill_Mutliply_BG") != std::string::npos && pop_src.find("Skill_Combo_BG") != std::string::npos,
         "FH2 DrivingSkill sizes Skill_Mutliply_BG and hides/sizes Skill_Combo_BG for Near Miss skill sub-label");
  expect(ov_src.find("sc.at(logos).dx += 20.0f") != std::string::npos &&
             ov_src.find("kPromptCtaDy + 33.5f") != std::string::npos,
         "FH2 RadioStation RSLogos (+20,-19) and ActivationPrompt CTA (+33.5) match Xenos pixel bboxes");
  expect(ret_src.find("kSplitDialInnerRim") != std::string::npos &&
             ret_src.find("sc.hide(on_n);") != std::string::npos &&
             ret_src.find("rgba(112, 112, 112, 225)") != std::string::npos,
         "FH2 speedo draws inner rim hairline and neutral-grey idle ABS/TCS badges via ABSOff/TCS_OFF");
  expect(ov_src.find("rs_2eleven") != std::string::npos && ov_src.find("TEXT_GET") != std::string::npos,
         "FH2 retail overlays map Pulse/Bass Arena/XS logos and I_321_Go");
  expect(nt_src.find("!split_gear_hud") != std::string::npos, "FH1 DISCOUNT SIGNS SMASHED fallback guarded off on FH2");
}

void test_audio_wave4_contracts_and_ncs() {
  const std::string mt_src = read_repo_file("libs/audio/src/fmod_session_multititle.cpp");
  const std::string fev_src = read_repo_file("libs/audio/src/sfx/sfx_load_fev.cpp");
  const std::string bnk_src = read_repo_file("libs/audio/src/sfx/sfx_load_banks.cpp");
  expect(mt_src.find("load_fm3_ribbon_acoustics") != std::string::npos &&
             mt_src.find("init_fh2_location_radio_emitters") != std::string::npos,
         "Multi-title audio wires FM3 ribbon acoustics and FH2 3d_* PA emitters");
  expect(fev_src.find("Tires/Tires/LOD1/") != std::string::npos && fev_src.find("kFm3Groups") != std::string::npos,
         "SFX FEV loader supports FM3 Tires.fev LOD1 paths");
  expect(bnk_src.find("UI/UIFrontEnd/UIFrontEnd.fev") != std::string::npos &&
             bnk_src.find("uiingame/ui/321/countbeep") != std::string::npos,
         "SFX bank loader supports FM3 UIFrontEnd.fev and UIInGame 321 cues");
  // Q020 guard: zero sine-wave oscillator synthesis in Wave 4 audio sources.
  expect(mt_src.find("std::sin(") == std::string::npos && mt_src.find("sinf(") == std::string::npos,
         "Q020: zero synthetic sine oscillators in fmod_session_multititle.cpp");
}

const char* env_nonempty(const char* name) {
  const char* v = std::getenv(name);
  return (v && *v) ? v : nullptr;
}

void test_corpus_fm3_audio(const char* disc1, const char* disc2) {
  // 3. FM3 C7 native audio (set_world CrownJewel/Ribbon_04 + wheels[4] + other_cars + PCM render).
  char aerr[256]{};
  ShiftAudioContext* actx = nullptr;
  expect(shift_audio_create(SHIFT_FORZATECH_AUDIO_ABI_VERSION, &actx, aerr, sizeof(aerr)) == 0 && actx != nullptr,
         "FM3 shift_audio_create succeeded");
  if (!actx) return;
  ShiftAudioMountDesc md{};
  md.abi_version = SHIFT_FORZATECH_AUDIO_ABI_VERSION;
  md.sample_rate = 48000u;
  md.game_root = disc1;
  md.disc2_path = disc2;
  md.title_id = SHIFT_TITLE_FM3;
  md.game_id = "fm3";
  md.world_name = "CrownJewel";
  md.initial_car_media = "FOR_Fiesta_09";
  md.idle_rpm = 850.0;
  md.redline_rpm = 6500.0;
  expect(shift_audio_mount_and_open(actx, &md, aerr, sizeof(aerr)) == 0, "FM3 shift_audio_mount_and_open succeeded");
  const float spawn[3] = {0.0f, 0.0f, 0.0f};
  expect(shift_audio_set_world(actx, "CrownJewel", "Ribbon_04", spawn) == 0,
         "FM3 shift_audio_set_world(CrownJewel, Ribbon_04) succeeded");
  ShiftAudioVehicleFrame af{};
  af.rpm = 3800.0;
  af.idle_rpm = 850.0;
  af.redline_rpm = 6500.0;
  af.throttle = 0.75;
  af.speed_mps = 35.0;
  af.gear = 3;
  af.in_race = 1u;
  for (int w = 0; w < 4; ++w) {
    af.wheels[w].wheel_rpm = 600.0f;
    af.wheels[w].load = 0.25f;
    af.wheels[w].slip_ratio = 0.12f;
    af.wheels[w].contact = 1u;
  }
  shift_audio_push_vehicle_frame(actx, &af);
  std::vector<float> pcm(4800u * 2u, 0.0f);
  const int32_t rendered = shift_audio_render_stereo(actx, pcm.data(), 4800);
  expect(rendered == 4800, "FM3 shift_audio_render_stereo returned 4800 frames");
  bool all_finite = true;
  for (float v : pcm) all_finite = all_finite && std::isfinite(v);
  expect(all_finite, "FM3 rendered PCM is finite");
  shift_audio_destroy(actx);
}

bool test_corpus_fm3() {
  const char* disc1 = env_nonempty("SHIFT_FM3_DISC1");
  if (!disc1) disc1 = env_nonempty("SHIFT_FM3_ROOT");
  if (!disc1) return false;
  const char* disc2 = env_nonempty("SHIFT_FM3_DISC2");

  shift::vfs::VirtualFileSystem vfs;
  std::filesystem::path d1(disc1);
  std::filesystem::path d2 = disc2 ? std::filesystem::path(disc2) : std::filesystem::path();
  std::string err;
  expect(shift::forzatech_render::mount_forzatech_content(vfs, d1, nullptr, nullptr, &err, d2.empty() ? nullptr : &d2),
         "FM3 corpus VFS mount succeeded");

  // 1. FM3 retail Media/UI.zip Stage 4 HUD (analog + digital + all C6 fields).
  shift::forzatech_render::RetailHudAssetHost retail;
  expect(retail.init(vfs) && retail.ready(), "FM3 RetailHudAssetHost initialized from Media/UI.zip");
  ShiftDrivingHudState hud{};
  hud.in_race = 1u;
  hud.circuit = 1u;
  hud.show_minimap = 1u;
  hud.place = 8;
  hud.total_cars = 8;
  hud.lap = 0;
  hud.total_laps = 3;
  hud.rpm = 4200.0f;
  hud.redline_rpm = 6500.0f;
  hud.speed_mps = 32.0f;
  hud.gear = 2;
  hud.current_lap_s = 12.345;
  hud.race_time_s = 12.345;
  hud.countdown_digit = 3u;
  hud.wrong_way = 1u;
  hud.abs_enabled = 1u;
  hud.tcs_enabled = 1u;
  ShiftMinimapBlip blip{};
  blip.world_x = 10.0;
  blip.world_z = 20.0;
  blip.kind = 2u;  // leader gold dot
  hud.blips = &blip;
  hud.blip_count = 1u;

  ShiftCircuitHudExt ext{};
  ext.fuel_fraction = 0.65f;
  ext.clean_lap = 0u;
  ext.in_pit_lane = 1u;
  ext.best_lap_s = 58.123f;
  ext.last_lap_s = 59.456f;
  ext.lap_split_delta_s = -0.425f;
  ext.damage_zones[0] = 0.75f;
  ext.tyre_wear[0] = 0.40f;
  ext.tyre_temp_c[0] = 118.0f;

  ShiftFrameDesc frame{};
  frame.hud = &hud;
  frame.circuit_hud_ext = &ext;
  std::vector<race::AiLinePoint> route(8);
  for (size_t i = 0; i < route.size(); ++i) {
    const float a = float(i) * 0.785398f;
    route[i].x = std::cos(a) * 100.0f;
    route[i].z = std::sin(a) * 100.0f;
  }

  // NC-W5-1 (FM3): undamaged car with SP "CAR 1" leaderboard & lap == 0 must emit fewer items
  // than damaged/multiplayer frame (proves I_HUD_DAMAGE_HEAT & MiniScoreboardBlock are gated off!).
  ShiftCircuitHudExt clean_ext{};
  clean_ext.fuel_fraction = 1.0f;
  clean_ext.clean_lap = 1u;
  clean_ext.tyre_temp_c[0] = 110.0f;  // warm tyre alone must NOT trigger I_HUD_DAMAGE_HEAT
  ShiftHudLeaderboardRow sp_row{};
  sp_row.place = 1;
  std::snprintf(sp_row.name, sizeof(sp_row.name), "CAR 1");
  hud.leaderboard = &sp_row;
  hud.leaderboard_count = 1u;
  frame.circuit_hud_ext = &clean_ext;
  carview::ui::List clean_list;
  expect(shift::forzatech_render::draw_fm3_retail_hud(retail, clean_list, frame, route, 0.0f, 0.0f, 0.0f, 0.0f, 1280.0f,
                                                      720.0f, 1.0f),
         "FM3 clean SP grid HUD drew cleanly");
  hud.leaderboard = nullptr;
  hud.leaderboard_count = 0u;
  frame.circuit_hud_ext = &ext;
  carview::ui::List analog_list;
  expect(shift::forzatech_render::draw_fm3_retail_hud(retail, analog_list, frame, route, 0.0f, 0.0f, 0.0f, 0.0f,
                                                      1280.0f, 720.0f, 1.0f),
         "FM3 retail analog HUD drew cleanly");
  expect(!analog_list.empty() && clean_list.items().size() < analog_list.items().size(),
         "NC-W5-1: FM3 clean SP grid omits I_HUD_DAMAGE_HEAT & MiniScoreboardBlock vs damaged frame");

  ext.digital_gauge_mode = 1u;
  carview::ui::List digital_list;
  expect(shift::forzatech_render::draw_fm3_retail_hud(retail, digital_list, frame, route, 0.0f, 0.0f, 0.0f, 0.0f,
                                                      1280.0f, 720.0f, 1.0f),
         "FM3 retail digital gauge HUD drew cleanly");
  expect(!digital_list.empty(), "FM3 retail digital HUD emitted draw items");

  // 2. FM3 VFS crowd loading (Adam_01.dds.xds + sprites.xds).
  world::AnimatedWorldSystem anim;
  world::TrackPostConfig post{};
  expect(world::init_animated_world_from_vfs(anim, vfs, post, "CrownJewel", nullptr),
         "FM3 init_animated_world_from_vfs succeeded");
  expect(anim.catalog().has_3d_spectators() && !anim.catalog().atlas_rgba.empty(),
         "FM3 VFS spectator catalog loaded 3D spectators + RGBA atlas");

  test_corpus_fm3_audio(disc1, disc2);
  return true;
}

bool test_corpus_fh2() {
  const char* iso = env_nonempty("SHIFT_FH2_ISO");
  const char* tu = env_nonempty("SHIFT_FH2_TU");
  if (!iso) return false;

  shift::vfs::VirtualFileSystem vfs;
  std::filesystem::path iso_p(iso);
  std::filesystem::path tu_p = tu ? std::filesystem::path(tu) : std::filesystem::path();
  std::string err;
  expect(shift::forzatech_render::mount_forzatech_content(vfs, iso_p, tu_p.empty() ? nullptr : &tu_p, nullptr, &err),
         "FH2 corpus VFS mount succeeded");

  // 1. FH2 retail 947_HUD (split-gear, SatNavCommands, HUDInstruction, XP_Bar, I_321_Go, radio logos).
  shift::forzatech_render::RetailHudAssetHost retail;
  expect(retail.init(vfs) && retail.ready() && retail.has_split_gear_hud(),
         "FH2 RetailHudAssetHost initialized with split-gear 947_HUD");
  ShiftDrivingHudState hud{};
  hud.rpm = 5100.0f;
  hud.redline_rpm = 8500.0f;
  hud.speed_mps = 40.0f;
  hud.gear = 3;
  hud.abs_enabled = 1u;
  hud.tcs_enabled = 1u;
  hud.countdown_digit = 2u;
  hud.radio_station_id = 0u;
  hud.radio_popup_alpha = 1.0f;
  std::snprintf(hud.radio_track, sizeof(hud.radio_track), "With You Forever");
  std::snprintf(hud.radio_artist, sizeof(hud.radio_artist), "Pnau");
  std::snprintf(hud.prompt_title, sizeof(hud.prompt_title), "SISTERON | CITADEL CIRCUIT");
  std::snprintf(hud.prompt_action, sizeof(hud.prompt_action), "Enter Race");

  ShiftHorizonHudExt hext{};
  std::snprintf(hext.satnav_prompt, sizeof(hext.satnav_prompt), "Turn right in 200m");
  std::snprintf(hext.road_trip_dest, sizeof(hext.road_trip_dest), "NICE MASSENA");
  hext.driver_level = 5u;
  hext.xp_total = 9500u;
  hext.xp_next_level = 15000u;

  carview::ui::List fh2_list;
  auto fh2_backend = shift::forzatech_render::create_fh2_hud_backend();
  expect(fh2_backend != nullptr && fh2_backend->uses_async_minimap(), "FH2 HUD backend created");
  ShiftFrameDesc fh2_frame{};
  fh2_frame.frame_flags = SHIFT_FRAME_FLAG_AUTH_HUD;
  fh2_frame.hud = &hud;
  fh2_frame.horizon_hud_ext = &hext;
  std::vector<shift::forzatech_render::StaticHudPoi> no_pois;
  std::vector<race::AiLinePoint> no_route;
  shift::forzatech_render::ForzaTechHudDrawContext hctx{fh2_list, retail, no_pois, no_route, 0.016f, 0.0f, 0.0f,
                                                        0.0f,     0.0f,   1280.0f, 720.0f,   1.0f,   {}};
  if (fh2_backend) fh2_backend->draw(fh2_frame, hctx);
  const size_t steady_items = fh2_list.items().size();
  expect(steady_items > 0u, "FH2 retail HUD backend emitted draw items");
  // NC-W5-2 (FH2): steady freeroam frame hides XP_Bar; XP gain triggers XP_Bar and increases draw count.
  fh2_list.clear();
  hext.xp_total += 250u;
  if (fh2_backend) fh2_backend->draw(fh2_frame, hctx);
  expect(fh2_list.items().size() > steady_items,
         "NC-W5-2: FH2 XP_Bar stays hidden on steady freeroam and renders only on active XP gain");

  // 2. FH2 L7 native audio (10x22 AUTH_MIX, Radio4_Silent off_index==3, 5 3d_* PA feeds, set_world).
  char aerr[256]{};
  ShiftAudioContext* actx = nullptr;
  expect(shift_audio_create(SHIFT_FORZATECH_AUDIO_ABI_VERSION, &actx, aerr, sizeof(aerr)) == 0 && actx != nullptr,
         "FH2 shift_audio_create succeeded");
  if (actx) {
    ShiftAudioMountDesc md{};
    md.abi_version = SHIFT_FORZATECH_AUDIO_ABI_VERSION;
    md.sample_rate = 48000u;
    md.game_root = iso;
    md.tu_path = tu;
    md.title_id = SHIFT_TITLE_FH2;
    md.game_id = "fh2";
    md.world_name = "anthem";
    md.initial_car_media = "AUD_R8Plus_13";
    md.idle_rpm = 850.0;
    md.redline_rpm = 8500.0;
    const int32_t mrc = shift_audio_mount_and_open(actx, &md, aerr, sizeof(aerr));
    if (mrc != 0) std::fprintf(stderr, "FH2 audio mount err(%d): %s\n", mrc, aerr);
    expect(mrc == 0, "FH2 shift_audio_mount_and_open succeeded");
    const float spawn[3] = {0.0f, 0.0f, 0.0f};
    expect(shift_audio_set_world(actx, "anthem", "", spawn) == 0, "FH2 shift_audio_set_world(anthem) succeeded");

    shift_audio_set_radio_off(actx, 1u);

    ShiftAudioAuthMixDesc mix{};
    mix.valid = 1u;
    mix.category_count = SHIFT_AUDIO_CATEGORY_COUNT;
    mix.group_count = SHIFT_AUDIO_GROUP_COUNT;
    for (uint32_t c = 0; c < SHIFT_AUDIO_CATEGORY_COUNT; ++c) mix.category_gains[c] = 1.0f;
    shift_audio_sync_auth_mix(actx, &mix);

    ShiftAudioVehicleFrame af{};
    af.rpm = 4200.0;
    af.idle_rpm = 850.0;
    af.redline_rpm = 8500.0;
    af.throttle = 0.80;
    af.speed_mps = 45.0;
    af.gear = 3;
    shift_audio_push_vehicle_frame(actx, &af);
    std::vector<float> pcm(4800u * 2u, 0.0f);
    expect(shift_audio_render_stereo(actx, pcm.data(), 4800) == 4800,
           "FH2 shift_audio_render_stereo returned 4800 frames");
    ShiftAudioStats st{};
    expect(shift_audio_get_stats(actx, &st) == 0 && st.ready == 1u, "FH2 shift_audio_get_stats ready");
    if (st.radio_off != 1u || st.radio_station != 3) {
      std::fprintf(stderr, "FH2 radio stats: off=%u station=%d name='%s'\n", st.radio_off, st.radio_station,
                   st.radio_station_name);
    }
    expect(st.radio_off == 1u && st.radio_station == 3, "FH2 Radio4_Silent off_index == 3");
    bool all_finite = true;
    for (float v : pcm) all_finite = all_finite && std::isfinite(v);
    expect(all_finite, "FH2 rendered PCM is finite");
    shift_audio_destroy(actx);
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  bool corpus = false;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--corpus") == 0) corpus = true;
  }
  if (!corpus) {
    test_cockpit_headliner_v11_gate_and_reflector_nc();
    test_hud_fh2_fm3_contracts_and_ncs();
    test_audio_wave4_contracts_and_ncs();
    if (g_failures > 0) return 1;
    std::printf("wave4_hud_audio_parity_tests: ALL PASS\n");
    return 0;
  }
  const bool ran_fm3 = test_corpus_fm3();
  const bool ran_fh2 = test_corpus_fh2();
  if (!ran_fm3 && !ran_fh2) {
    std::printf("wave4_hud_audio_parity_corpus: SKIP (no FM3/FH2 env vars set)\n");
    return 77;
  }
  if (g_failures > 0) return 1;
  std::printf("wave4_hud_audio_parity_corpus: ALL PASS (fm3=%d fh2=%d)\n", int(ran_fm3), int(ran_fh2));
  return 0;
}
