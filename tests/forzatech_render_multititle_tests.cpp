// Multi-title Native ForzaTech render foundation tests (ABI v24, title profiles,
// Disc 2 STFS & unpacked Marketplace VFS mounting without Fonts.zip shadowing,
// FH2 Ribbon_00/TimeOfDay.xml posteffects fallback & ToD A/B blending,
// AUTH_LIGHTING, AUTH_WORLD_OIDS, zero host-FS bypasses, and negative controls).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "forzatech_auth_lighting.h"
#include "forzatech_auth_lighting_fm4.h"
#include "forzatech_content_mount.h"
#include "forzatech_title_profile.h"
#include "shift/core/io_utils.h"
#include "shift/forzatech_render_api.h"
#include "shift/forzatech_render_stats.h"
#include "shift/vfs/title_update_mount.h"
#include "shift/vfs/vfs.h"
#include "world/fm4_circuit_manifest.h"
#include "world/tod.h"
#include "world/tod_posteffects.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

void write_u16_le(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back(uint8_t(v & 0xFFu));
  out.push_back(uint8_t((v >> 8) & 0xFFu));
}

void write_u32_le(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(uint8_t(v & 0xFFu));
  out.push_back(uint8_t((v >> 8) & 0xFFu));
  out.push_back(uint8_t((v >> 16) & 0xFFu));
  out.push_back(uint8_t((v >> 24) & 0xFFu));
}

uint32_t ieee_crc32(const std::string& data) {
  uint32_t crc = 0xFFFFFFFFu;
  for (unsigned char b : data) {
    crc ^= uint32_t(b);
    for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

// Writes a minimal uncompressed (method 0) ZIP archive with one or more files.
bool write_store_zip(const std::filesystem::path& path,
                     const std::vector<std::pair<std::string, std::string>>& entries) {
  std::vector<uint8_t> buf;
  std::vector<uint32_t> offsets;
  std::vector<uint32_t> crcs;
  offsets.reserve(entries.size());
  crcs.reserve(entries.size());
  for (const auto& [name, data] : entries) {
    const uint32_t crc = ieee_crc32(data);
    offsets.push_back(uint32_t(buf.size()));
    crcs.push_back(crc);
    write_u32_le(buf, 0x04034B50u);
    write_u16_le(buf, 20u);
    write_u16_le(buf, 0u);
    write_u16_le(buf, 0u);  // stored
    write_u16_le(buf, 0u);
    write_u16_le(buf, 0u);
    write_u32_le(buf, crc);
    write_u32_le(buf, uint32_t(data.size()));
    write_u32_le(buf, uint32_t(data.size()));
    write_u16_le(buf, uint16_t(name.size()));
    write_u16_le(buf, 0u);
    buf.insert(buf.end(), name.begin(), name.end());
    buf.insert(buf.end(), data.begin(), data.end());
  }
  const uint32_t cd_off = uint32_t(buf.size());
  for (size_t i = 0; i < entries.size(); ++i) {
    const auto& [name, data] = entries[i];
    write_u32_le(buf, 0x02014B50u);
    write_u16_le(buf, 20u);
    write_u16_le(buf, 20u);
    write_u16_le(buf, 0u);
    write_u16_le(buf, 0u);
    write_u16_le(buf, 0u);
    write_u16_le(buf, 0u);
    write_u32_le(buf, crcs[i]);
    write_u32_le(buf, uint32_t(data.size()));
    write_u32_le(buf, uint32_t(data.size()));
    write_u16_le(buf, uint16_t(name.size()));
    write_u16_le(buf, 0u);
    write_u16_le(buf, 0u);
    write_u16_le(buf, 0u);
    write_u16_le(buf, 0u);
    write_u32_le(buf, 0u);
    write_u32_le(buf, offsets[i]);
    buf.insert(buf.end(), name.begin(), name.end());
  }
  const uint32_t cd_sz = uint32_t(buf.size()) - cd_off;
  write_u32_le(buf, 0x06054B50u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, 0u);
  write_u16_le(buf, uint16_t(entries.size()));
  write_u16_le(buf, uint16_t(entries.size()));
  write_u32_le(buf, cd_sz);
  write_u32_le(buf, cd_off);
  write_u16_le(buf, 0u);
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::ofstream f(path, std::ios::binary);
  if (!f) return false;
  f.write(reinterpret_cast<const char*>(buf.data()), std::streamsize(buf.size()));
  return f.good();
}

void test_abi_v24_and_title_profiles() {
  static_assert(SHIFT_FORZATECH_RENDER_ABI_VERSION == 30u, "Render ABI must be v30");
  static_assert(SHIFT_UI4_STREAM_ABI_VERSION == 1u, "UI4 fixed-function command stream ABI must be v1");
  static_assert(sizeof(ShiftWorldMarkerState) >= 32u, "ShiftWorldMarkerState must carry double pos[3] + metadata");
  static_assert(sizeof(ShiftUi4FixedFuncCommandStream) >= 32u,
                "ShiftUi4FixedFuncCommandStream must expose full ABI v1 header");
  static_assert(SHIFT_FRAME_FLAG_AUTH_DIGITAL_GAUGES == (1u << 7), "Digital gauge flag bit");
  static_assert(SHIFT_TITLE_AUTO == 0 && SHIFT_TITLE_FH1 == 1 && SHIFT_TITLE_FH2 == 2 && SHIFT_TITLE_FM3 == 3 &&
                    SHIFT_TITLE_FM4 == 4,
                "ShiftTitleId enum values");

  ShiftTitleCapabilities fh1_caps{}, fh2_caps{}, fm3_caps{}, fm4_caps{};
  shift::forzatech_render::fill_title_capabilities(SHIFT_TITLE_FH1, fh1_caps);
  shift::forzatech_render::fill_title_capabilities(SHIFT_TITLE_FH2, fh2_caps);
  shift::forzatech_render::fill_title_capabilities(SHIFT_TITLE_FM3, fm3_caps);
  shift::forzatech_render::fill_title_capabilities(SHIFT_TITLE_FM4, fm4_caps);

  check(fh1_caps.default_world_mode == SHIFT_WORLD_MODE_OPEN_WORLD && fh1_caps.has_dynamic_tod == 1u &&
            fh1_caps.has_digital_gauges == 0u,
        "FH1 caps match retail");
  check(fh2_caps.default_world_mode == SHIFT_WORLD_MODE_OPEN_WORLD && fh2_caps.has_dynamic_tod == 1u &&
            fh2_caps.radio_player_stations == 3u && fh2_caps.radio_off_index == 3u &&
            fh2_caps.radio_3d_pa_stations == 5u,
        "FH2 360 caps match retail");
  check(fm3_caps.default_world_mode == SHIFT_WORLD_MODE_CIRCUIT && fm3_caps.has_dynamic_tod == 0u &&
            fm3_caps.has_digital_gauges == 1u && fm3_caps.has_disc2_stfs == 1u &&
            fm3_caps.uses_loose_xma_soundtrack == 1u,
        "FM3 caps match retail");
  check(fm4_caps.default_world_mode == SHIFT_WORLD_MODE_CIRCUIT && fm4_caps.has_digital_gauges == 1u,
        "FM4 caps match retail");

  shift::vfs::VirtualFileSystem empty_vfs;
  check(shift::forzatech_render::resolve_title_id(empty_vfs, SHIFT_TITLE_FH2, nullptr, nullptr) == SHIFT_TITLE_FH2,
        "resolve_title_id FH2");
  check(shift::forzatech_render::resolve_title_id(empty_vfs, SHIFT_TITLE_FM3, nullptr, nullptr) == SHIFT_TITLE_FM3,
        "resolve_title_id FM3");
  check(std::string(shift::forzatech_render::title_id_to_game_id(SHIFT_TITLE_FM3)) == "fm3", "title_id_to_game_id FM3");

  // Verify ABI v24 struct fields compile and preserve AUTH_LIGHTING / AUTH_WORLD_OIDS / HUD ext wiring.
  ShiftContentMountDesc mount{};
  mount.title_id = SHIFT_TITLE_FM3;
  mount.disc2_path = "disc2";
  mount.ribbon_name = "ribbon_01";
  ShiftCircuitHudExt circuit_ext{};
  circuit_ext.fuel_fraction = 0.85f;
  circuit_ext.clean_lap = 1u;
  ShiftHorizonHudExt horizon_ext{};
  horizon_ext.skill_bank = 4500;
  horizon_ext.skill_multiplier = 3.0f;
  std::snprintf(horizon_ext.satnav_prompt, sizeof(horizon_ext.satnav_prompt), "Turn left in 200m");
  ShiftAuthLightingState auth_light{};
  auth_light.valid = 1u;
  uint32_t hidden_oids[2] = {101u, 202u};
  ShiftFrameDesc frame{};
  frame.gameplay_phase = SHIFT_GAMEPLAY_PHASE_RACING;
  frame.tod_preset_b_active = 1u;
  frame.tod_preset_blend = 0.5f;
  frame.circuit_hud_ext = &circuit_ext;
  frame.horizon_hud_ext = &horizon_ext;
  frame.auth_lighting = &auth_light;
  frame.hidden_world_oid_count = 2u;
  frame.hidden_world_oids = hidden_oids;
  frame.frame_flags =
      SHIFT_FRAME_FLAG_AUTH_LIGHTING | SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS | SHIFT_FRAME_FLAG_AUTH_DIGITAL_GAUGES;
  check(shift::forzatech_render::resolve_gameplay_phase(frame, false) == SHIFT_GAMEPLAY_PHASE_RACING &&
            frame.hidden_world_oid_count == 2u && (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_DIGITAL_GAUGES) != 0u,
        "ShiftFrameDesc ABI v24 fields & flags");
}

void test_disc2_unpacked_mount_and_no_fonts_shadowing() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path tmp = fs::temp_directory_path(ec) / "shift_render_disc2_multititle_test";
  fs::remove_all(tmp, ec);
  const fs::path disc1 = tmp / "disc1";
  const fs::path disc2 = tmp / "disc2";
  const fs::path pkg = disc2 / "4D53084D0CCF0013" / "Media" / "DLCZips";
  fs::create_directories(disc1 / "Media" / "UI", ec);
  fs::create_directories(disc2 / "Media" / "UI", ec);
  fs::create_directories(pkg, ec);

  // Disc 1 real Fonts.zip vs Disc 2 CHT installer root Fonts.zip (MUST NOT shadow Disc 1!).
  {
    std::ofstream f(disc1 / "Media" / "UI" / "Fonts.zip", std::ios::binary);
    f << "DISC1_EN_FONTS";
  }
  {
    std::ofstream f(disc2 / "Media" / "UI" / "Fonts.zip", std::ios::binary);
    f << "DISC2_CHT_INSTALLER_FONTS_BAD";
  }
  // Unpacked Marketplace package with retail zipmount.xml (<zip Name="..." Mount="..."/>).
  {
    std::ofstream z(pkg / "zipmount.xml", std::ios::binary);
    z << "<zipmount>\n"
      << "  <zip Name=\"Amalfi_pri_65.zip\" Mount=\"game:\\Media\\Tracks\\Amalfi\\bin\\\" />\n"
      << "  <zip Name=\"EngineTuning_pri_173.zip\" Mount=\"game:\\Media\\Audio\\Cars\\Engines\\EngineTuning\\\" />\n"
      << "</zipmount>\n";
  }
  check(write_store_zip(pkg / "Amalfi_pri_65.zip", {{"amalfi_track_00.col", "AMALFI_COL"}}), "write Amalfi zip");
  check(write_store_zip(pkg / "EngineTuning_pri_173.zip", {{"FER_F430_04_ET.xml", "<EngineTuning/>"}}),
        "write EngineTuning zip");
  // Also test loose <pack>_pri_<N>/Media/... subtree inside unpacked Marketplace folder.
  fs::create_directories(pkg / "0045_pri_65" / "Media" / "Tracks" / "FujimiKaido" / "bin", ec);
  {
    std::ofstream f(pkg / "0045_pri_65" / "Media" / "Tracks" / "FujimiKaido" / "bin" / "fujimi_00.pvs",
                    std::ios::binary);
    f << "FUJIMI_PVS";
  }

  shift::vfs::VirtualFileSystem vfs;
  std::string err;
  check(shift::forzatech_render::mount_forzatech_content(vfs, disc1, nullptr, nullptr, &err, &disc2),
        "mount Disc 1 + unpacked Disc 2");

  // 1. Disc 1 Fonts.zip MUST NOT be shadowed by Disc 2 root Fonts.zip!
  std::vector<uint8_t> fonts_bytes;
  check(vfs.read_file("media/ui/fonts.zip", fonts_bytes, nullptr), "read media/ui/fonts.zip");
  const std::string fonts_str(fonts_bytes.begin(), fonts_bytes.end());
  check(fonts_str == "DISC1_EN_FONTS", "Disc 2 root Fonts.zip must NOT shadow Disc 1 Fonts.zip");

  // 2. Unpacked Marketplace zipmount.xml track & tuning zips + loose _pri_ subtrees resolve cleanly.
  std::vector<uint8_t> amalfi_bytes, et_bytes, fujimi_bytes;
  check(vfs.read_file("media/tracks/amalfi/bin/amalfi_track_00.col", amalfi_bytes, nullptr) &&
            std::string(amalfi_bytes.begin(), amalfi_bytes.end()) == "AMALFI_COL",
        "Disc 2 Amalfi zipmount.xml resolved");
  check(vfs.read_file("media/audio/cars/engines/enginetuning/fer_f430_04_et.xml", et_bytes, nullptr),
        "Disc 2 EngineTuning_pri_173.zip resolved");
  check(vfs.read_file("media/tracks/fujimikaido/bin/fujimi_00.pvs", fujimi_bytes, nullptr) &&
            std::string(fujimi_bytes.begin(), fujimi_bytes.end()) == "FUJIMI_PVS",
        "Disc 2 loose _pri_ subtree resolved");

  // Negative control: if a Disc 2 root directory is forcibly mounted at kInstallDisc2, Fonts.zip WOULD shadow.
  {
    shift::vfs::VirtualFileSystem bad_vfs;
    bad_vfs.mount(shift::vfs::DirectoryMount::open(disc1), shift::vfs::MountLayer::kBaseDisc, 0);
    bad_vfs.mount(shift::vfs::DirectoryMount::open(disc2), shift::vfs::MountLayer::kInstallDisc2, 0);
    std::vector<uint8_t> bad_fonts;
    check(bad_vfs.read_file("media/ui/fonts.zip", bad_fonts, nullptr) &&
              std::string(bad_fonts.begin(), bad_fonts.end()) == "DISC2_CHT_INSTALLER_FONTS_BAD",
          "neg_ctrl: unguarded root Disc 2 mount reproduces Fonts.zip shadowing bug");
  }
  fs::remove_all(tmp, ec);
}

void test_fh2_ribbon_tod_posteffects_and_ab_blend() {
  // 1. FH2-style TrackSettings.xml with omitted/zeroed posteffects -> falls back to Ribbon_00/TimeOfDay.xml.
  const std::string empty_ts = "<TrackSettings><fog start=\"50\" end=\"2000\"/></TrackSettings>";
  const std::string tod_xml =
      "<TimeOfDay>"
      "  <posteffects>"
      "    <filmicTone white=\"11.2\" exposure=\"1.05\" shoulderStrength=\"0.42\" linearStrength=\"0.28\" "
      "                linearAngle=\"0.12\" toeStrength=\"0.22\" toeNumerator=\"0.02\" toeDenominator=\"0.30\"/>"
      "    <toneAdaptiveExposure key_extradark=\"0.1\" key_dark=\"0.2\" key_light=\"0.4\" key_extralight=\"0.8\" "
      "                          exp_extradark=\"-1.0\" exp_dark=\"-0.5\" exp_light=\"0.5\" exp_extralight=\"1.0\"/>"
      "    <bloom bloomCutoff=\"1.25\" bloomScale=\"0.65\" bloomPersist=\"0.3\"/>"
      "  </posteffects>"
      "</TimeOfDay>";

  world::TrackPostConfig pe{};
  pe.white_day = 0.0f;
  pe.bloom_cutoff = 0.0f;
  pe.bloom_scale = 0.0f;
  std::memset(pe.exterior_keys, 0, sizeof(pe.exterior_keys));
  std::memset(pe.exterior_ev, 0, sizeof(pe.exterior_ev));
  check(world::apply_tod_posteffects_xml(tod_xml, pe, empty_ts), "Ribbon_00/TimeOfDay.xml updates omitted posteffects");
  check(std::fabs(pe.hable_day[0] - 0.42f) < 1e-4f && std::fabs(pe.white_day - 11.2f) < 1e-4f &&
            std::fabs(pe.bloom_cutoff - 1.25f) < 1e-4f && std::fabs(pe.exterior_keys[3] - 0.8f) < 1e-4f,
        "Ribbon_00/TimeOfDay.xml parsed filmicTone, bloom, and toneAdaptiveExposure");

  // 2. FH1 non-regression: existing TrackSettings.xml <filmicTone> MUST NOT be overwritten!
  const std::string fh1_ts =
      "<TrackSettings><filmicTone white=\"12.0\" shoulderStrength=\"0.700001\"/></TrackSettings>";
  world::TrackPostConfig fh1_pe{};
  fh1_pe.white_day = 12.0f;
  fh1_pe.hable_day[0] = 0.700001f;
  (void)world::apply_tod_posteffects_xml(tod_xml, fh1_pe, fh1_ts);
  check(std::fabs(fh1_pe.hable_day[0] - 0.700001f) < 1e-5f && std::fabs(fh1_pe.white_day - 12.0f) < 1e-4f,
        "FH1 TrackSettings.xml filmicTone preserved over Ribbon_00/TimeOfDay.xml");

  // 3. ToD A/B preset blending (preset_blend == 0 returns TimeOfDayA unchanged).
  world::TodSystem tod;
  world::TodClock clk{};
  clk.tod_sec = 43200.0;
  const world::TodState a = tod.evaluate(clk);
  const world::TodState unblended = world::evaluate_tod_blended(tod, clk, false, 0.0f);
  check(std::fabs(unblended.sun_dir[1] - a.sun_dir[1]) < 1e-5f && std::fabs(unblended.sky_gain - a.sky_gain) < 1e-5f,
        "neg_ctrl: preset_b_active=false, blend=0 leaves TimeOfDayA unchanged");
}

void test_zero_raw_game_root_host_fs_bypasses() {
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  const char* files[] = {
      "libs/forzatech_render/src/forzatech_render_context.cpp",
      "libs/forzatech_render/src/forzatech_hud.cpp",
      "libs/forzatech_render/src/forzatech_livery_bridge.cpp",
      "libs/forzatech_render/src/forzatech_vfx_surface.cpp",
      "libs/forzatech_render/src/forzatech_car_streamer.h",
      "libs/forzatech_render/src/forzatech_sh_scenarios.cpp",
      "libs/forzatech_render/src/forzatech_world_life.cpp",
      "libs/forzatech_render/src/forzatech_guest_smashables.cpp",
      "libs/forzatech_render/src/forzatech_fmv_bridge.cpp",
  };
  for (const char* rel : files) {
    std::string txt;
    check(shift::core::read_text_file(root / rel, txt), rel);
    check(txt.find("mounted_game_root") == std::string::npos,
          "zero mounted_game_root host-FS bypass in libs/forzatech_render/src/");
  }
  std::string cmake_txt;
  check(shift::core::read_text_file(root / "libs/forzatech_render/CMakeLists.txt", cmake_txt),
        "read libs/forzatech_render/CMakeLists.txt");
  check(cmake_txt.find("fh1_disc_car_cache.cpp") == std::string::npos &&
            cmake_txt.find("fh1_car_loader.cpp") == std::string::npos,
        "retired host-FS fh1_disc_car_cache.cpp and fh1_car_loader.cpp from shift_forzatech_render");
}

void test_circuit_auth_lighting_and_negative_controls() {
  ShiftAuthLightingState src{};
  src.valid = 1u;
  src.sun_dir[0] = -0.714145f;
  src.sun_dir[1] = 0.680362f;
  src.sun_dir[2] = 0.164636f;
  src.sun_color[0] = src.sun_color[1] = src.sun_color[2] = 1.0f;
  src.sun_color[3] = 20.0f;
  src.amb_color[0] = 0.32f;
  src.amb_color[1] = 0.37f;
  src.amb_color[2] = 0.45f;
  src.sky_color[0] = 1.58f;
  src.sky_color[1] = 1.57f;
  src.sky_color[2] = 1.50f;
  src.ground_color[0] = 0.14f;
  src.ground_color[1] = 0.14f;
  src.ground_color[2] = 0.18f;
  src.fog_consts[0] = 59.51633f;
  src.fog_consts[1] = 7.677e-5f;
  src.fog_consts[2] = 0.00228f;
  src.fog_consts[3] = 0.11179f;
  src.fog_color[0] = 0.45731f;
  src.fog_color[1] = 0.63959f;
  src.fog_color[2] = 0.81366f;
  src.fog_color[3] = 1.0f;
  src.fog_consts2[0] = 0.0f;
  src.fog_consts2[1] = 1000.0f;
  src.fog_consts2[2] = 0.0f;
  src.fog_consts2[3] = 1.0f;
  src.fog_color2[0] = 0.430084f;
  src.fog_color2[1] = 0.610091f;
  src.fog_color2[2] = 0.800042f;
  src.fog_color2[3] = 1.0f;
  src.emissive_switch[0] = -1.0f;
  src.emissive_switch[1] = 0.0f;
  src.emissive_switch[2] = 1.0f;
  src.time_gain[0] = 9.21f;
  src.time_gain[3] = 1.0f;

  world::SkyLightingSample sky{};
  world::CircuitTrackLighting track_lit{};
  track_lit.parsed = true;
  track_lit.shadow_color_rgb = {0.22f, 0.24f, 0.28f};
  world::TodState tod{};
  check(shift::forzatech_render::apply_circuit_guest_auth_lighting(src, sky, &track_lit, tod),
        "circuit AUTH_LIGHTING positive control accepts valid FM3 constants");
  check(tod.auth_lighting_active && tod.fog_linear_mode && std::fabs(tod.fog_density) < 1e-6f &&
            std::fabs(tod.sun_dir[0] - src.sun_dir[0]) < 1e-4f && std::fabs(tod.ambient_color[0] - 0.32f) < 1e-4f &&
            std::fabs(tod.fog_color[2] - 0.81366f) < 1e-4f && std::fabs(tod.fog_linear_max - 0.11179f) < 1e-5f &&
            std::fabs(tod.shadow_color[0] - 0.22f) < 1e-4f && std::fabs(tod.time_gain_sec - 9.21f) < 1e-4f,
        "circuit AUTH_LIGHTING populates TodState + FM3 linear fog verbatim");

  // Retail FM3 CrownJewel Draw #618 c241 linear-clamped fog parity (no opaque white wall at 100m!).
  const auto f50 = shift::forzatech_render::eval_retail_world_fog(tod, 50.0f, 10.0f, 0.5f);
  const auto f100 = shift::forzatech_render::eval_retail_world_fog(tod, 100.0f, 10.0f, 0.5f);
  const auto f5000 = shift::forzatech_render::eval_retail_world_fog(tod, 5000.0f, 10.0f, 0.5f);
  check(std::fabs(f50.transmittance - (1.0f - 0.00154943f)) < 1e-4f &&
            std::fabs(f100.transmittance - (1.0f - 0.00538793f)) < 1e-4f &&
            std::fabs(f5000.transmittance - (1.0f - 0.11179f)) < 1e-4f &&
            std::fabs(f100.fog_rgb[2] - 0.81366f) < 1e-4f && f100.scatter_dist_factor == 0.0f,
        "FM3 c241 linear-clamped fog matches retail Draw #618 at 50m, 100m, and 5000m");

  // FH1/FH2 non-regression: open-world apply_guest_auth_lighting MUST stay exponential+height fog.
  world::TodState fh_tod{};
  auto fh_src = src;
  fh_src.fog_consts[0] = 250.0f;
  fh_src.fog_consts[3] = 0.00012f;
  check(shift::forzatech_render::apply_guest_auth_lighting(fh_src, fh_tod) && !fh_tod.fog_linear_mode &&
            std::fabs(fh_tod.fog_density - 0.012f) < 1e-5f,
        "FH1/FH2 apply_guest_auth_lighting keeps exponential+height fog untouched");

  // Negative controls: invalid flag, zero sun_dir, NaN sun_color, negative slope, and fog_max > 1 MUST reject.
  auto bad_valid = src;
  bad_valid.valid = 0u;
  check(!shift::forzatech_render::apply_circuit_guest_auth_lighting(bad_valid, sky, &track_lit, tod) &&
            !tod.auth_lighting_active,
        "circuit AUTH_LIGHTING NC1: valid=0 rejected");
  auto bad_dir = src;
  bad_dir.sun_dir[0] = bad_dir.sun_dir[1] = bad_dir.sun_dir[2] = 0.0f;
  check(!shift::forzatech_render::apply_circuit_guest_auth_lighting(bad_dir, sky, &track_lit, tod) &&
            !tod.auth_lighting_active,
        "circuit AUTH_LIGHTING NC2: zero sun_dir rejected");
  auto bad_nan = src;
  bad_nan.sun_color[0] = std::nanf("");
  check(!shift::forzatech_render::apply_circuit_guest_auth_lighting(bad_nan, sky, &track_lit, tod) &&
            !tod.auth_lighting_active,
        "circuit AUTH_LIGHTING NC3: NaN sun_color rejected");
  auto bad_fog_max = src;
  bad_fog_max.fog_consts[3] = 1.5f;
  check(!shift::forzatech_render::apply_circuit_guest_auth_lighting(bad_fog_max, sky, &track_lit, tod) &&
            !tod.auth_lighting_active,
        "circuit AUTH_LIGHTING NC4: out-of-range fog_consts.w > 1 rejected");
  auto bad_slope = src;
  bad_slope.fog_consts[1] = -0.01f;
  check(!shift::forzatech_render::apply_circuit_guest_auth_lighting(bad_slope, sky, &track_lit, tod) &&
            !tod.auth_lighting_active,
        "circuit AUTH_LIGHTING NC5: negative linear fog slope rejected");
}

void test_wave2_shader_and_cockpit_contracts() {
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  std::string wc, cc, wt, gl, bk, rm, rh;
  check(shift::core::read_text_file(root / "apps/carview/shaders/world_families/world_common.glsl", wc) &&
            wc.find("frame.fog_params.w < -0.5") != std::string::npos,
        "world_common.glsl handles FM3 linear-clamped c241 fog sentinel");
  check(shift::core::read_text_file(root / "apps/carview/shaders/car_families/car_common.glsl", cc) &&
            cc.find("frame.fog_params.w < -0.5") != std::string::npos,
        "car_common.glsl handles FM3 linear-clamped c241 fog sentinel");
  check(shift::core::read_text_file(root / "apps/carview/shaders/world_families/world_terrain_road_family.glsl", wt) &&
            wt.find("if (is_lit_beam)") != std::string::npos,
        "world_terrain_road_family.glsl applies retail beam_lit to untextured VFS .pgeo beams");
  check(shift::core::read_text_file(root / "apps/carview/shaders/car_families/car_glass_lamp_family.glsl", gl) &&
            gl.find("3.60") == std::string::npos && gl.find("mix(0.55, 2.2") == std::string::npos,
        "car_glass_lamp_family.glsl retires synthetic 3.60x/2.20x night taillight bloom boost");
  check(
      shift::core::read_text_file(root / "libs/cars/src/bake.cpp", bk) && bk.find("digital_gauge") != std::string::npos,
      "bake.cpp leaves digital_gauge slot 1 unbound until guest pushes live @digital_gauge RT");
  check(shift::core::read_text_file(root / "libs/forzatech_render/src/forzatech_render_mount.cpp", rm) &&
            rm.find("load_driver_assets_from_vfs") != std::string::npos,
        "forzatech_render_mount.cpp loads Driver.zip via VFS (no game_root host-FS gate)");
  check(shift::core::read_text_file(root / "libs/forzatech_render/src/forzatech_race_helpers.cpp", rh),
        "read forzatech_race_helpers.cpp");
  const size_t pos_poll = rh.find("ShiftRenderContext::poll_frame_world_stream(");
  const size_t pos_oids =
      (pos_poll != std::string::npos) ? rh.find("SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS", pos_poll) : std::string::npos;
  const size_t pos_circuit =
      (pos_poll != std::string::npos) ? rh.find("world::WorldKind::kCircuit", pos_poll) : std::string::npos;
  check(pos_poll != std::string::npos && pos_oids != std::string::npos && pos_circuit != std::string::npos &&
            pos_oids < pos_circuit,
        "forzatech_race_helpers.cpp syncs AUTH_WORLD_OIDS + hash BEFORE kCircuit early return");
}

void test_fm4_abi_v26_manifest_and_lighting() {
  // 1. ABI v26 struct fields & diagnostic counter.
  ShiftContentMountDesc mount{};
  mount.title_id = SHIFT_TITLE_FM4;
  mount.tod_index = 2u;
  ShiftCarState car{};
  car.bone_offset = 16u;
  car.bone_count = 64u;
  ShiftCircuitHudExt hud{};
  hud.challenge_mode = 2u;
  hud.rival_gap_s = -0.42f;
  hud.challenge_score = 3500u;
  hud.pins_knocked = 12u;
  hud.pins_total = 30u;
  ShiftFrameDesc frame{};
  frame.tod_index = 2u;
  frame.circuit_hud_ext = &hud;
  ShiftRenderDebugStats dbg{};
  dbg.car_procedural_fallbacks = 0u;
  check(mount.tod_index == 2u && car.bone_offset == 16u && car.bone_count == 64u && frame.tod_index == 2u &&
            hud.challenge_mode == 2u && hud.pins_knocked == 12u && dbg.car_procedural_fallbacks == 0u,
        "FM4 ABI v26 fields & car_procedural_fallbacks compile cleanly");

  // 2. FM4 auto-detect MUST win strictly BEFORE LagunaSeca (shared between FM3 and FM4).
  {
    shift::vfs::VirtualFileSystem vfs;
    auto mem = std::make_shared<shift::vfs::MemoryMount>("fm4_detect");
    mem->add_text("media/tracks/lagunaseca/bin.zip", "FM4_SHARED_LS");
    mem->add_text("media/tracks/alps/bin.zip", "FM4_ALPS");
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc, 0);
    check(shift::forzatech_render::resolve_game_id(vfs, nullptr, nullptr) == "fm4",
          "FM4 auto-detect resolves fm4 before lagunaseca");
    check(shift::forzatech_render::resolve_title_id(vfs, SHIFT_TITLE_AUTO, nullptr, nullptr) == SHIFT_TITLE_FM4,
          "FM4 resolve_title_id(AUTO) resolves SHIFT_TITLE_FM4");
  }
  {
    shift::vfs::VirtualFileSystem vfs;
    auto mem = std::make_shared<shift::vfs::MemoryMount>("fm3_detect");
    mem->add_text("media/tracks/lagunaseca/bin.zip", "FM3_LS");
    vfs.mount(mem, shift::vfs::MountLayer::kBaseDisc, 0);
    check(shift::forzatech_render::resolve_game_id(vfs, nullptr, nullptr) == "fm3",
          "NC: FM3-only LagunaSeca VFS still resolves fm3");
  }

  // 3. FM4 manifest: reverse ribbon, _track_ crowd infix, .pvspatch, patch_bin/, *.sh, Multi-TOD.
  {
    const auto m = world::make_fm4_circuit_manifest("PhysicsTrack", "Ribbon_07_R", 1u);
    check(m.game_id == "fm4" && m.pvs_vpath == "media/tracks/physicstrack/ribbon_07_r/physicstrack_07_r.pvs" &&
              m.crowd_vpath == "media/tracks/physicstrack/ribbon_07_r/physicstrack_track_07_r.crowd" &&
              m.pvs_patch_vpath == "media/tracks/physicstrack/ribbon_07_r/physicstrack_07_r.pvspatch" &&
              m.sh_probe_vpath == "media/tracks/physicstrack/physicstrack_ribbon07.sh" &&
              m.patch_bin_prefix == "media/tracks/physicstrack/patch_bin" && m.tod_index == 1u,
          "FM4 manifest supports reverse Ribbon_07_R, _track_ crowd, pvspatch, sh_probe, patch_bin, tod_index");
    bool is_show = false;
    const auto alps = shift::forzatech_render::select_world_manifest("fm4", "BerneseAlps", is_show, 0u);
    check(!is_show && alps.bin_zip_vpath == "media/tracks/alps/bin.zip",
          "FM4 select_world_manifest maps BerneseAlps -> Alps");
  }

  // 4. FM4 guest AUTH_LIGHTING preserves exponential-2 fog (fog_linear_mode == false) + negative control.
  {
    ShiftAuthLightingState src{};
    src.valid = 1u;
    src.sun_dir[0] = 0.4f;
    src.sun_dir[1] = 0.8f;
    src.sun_dir[2] = 0.4f;
    src.sun_color[0] = src.sun_color[1] = src.sun_color[2] = 1.2f;
    src.fog_consts[0] = 40.0f;
    src.fog_consts[3] = 0.00025f;
    src.fog_color[0] = 0.5f;
    src.fog_color[1] = 0.6f;
    src.fog_color[2] = 0.7f;
    world::SkyLightingSample sky{};
    world::TodState tod{};
    check(shift::forzatech_render::apply_fm4_guest_auth_lighting(src, sky, nullptr, tod) && tod.auth_lighting_active &&
              !tod.fog_linear_mode && std::fabs(tod.fog_start - 40.0f) < 1e-4f &&
              std::fabs(tod.fog_density - 0.025f) < 1e-5f,
          "FM4 apply_fm4_guest_auth_lighting preserves exponential-2 fog (fog_linear_mode=false)");
    src.sun_color[1] = std::nanf("");
    check(!shift::forzatech_render::apply_fm4_guest_auth_lighting(src, sky, nullptr, tod) && !tod.auth_lighting_active,
          "NC: FM4 apply_fm4_guest_auth_lighting rejects NaN sun_color");
  }
}

void test_fm4_vfs_tu_and_porsche_mount() {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path tmp = fs::temp_directory_path(ec) / "shift_fm4_vfs_tu_porsche_test";
  fs::remove_all(tmp, ec);
  const fs::path tu_dir = tmp / "tu4";
  const fs::path dlc_dir = tmp / "porsche" / "Media" / "DLCZips";
  fs::create_directories(tu_dir / "disc001" / "Media" / "tracks" / "LeMans", ec);
  fs::create_directories(dlc_dir / "UI_pri_25034", ec);
  const std::string tu_xml =
      "<tumount><looseZip Name=\"Media\\tracks\\LeMans\\patch_bin.zip\" "
      "Mount=\"game:\\Media\\tracks\\LeMans\\patch_bin\\\" /></tumount>";
  check(write_store_zip(tu_dir / "disc001" / "media.zip", {{"tu_mount.xml", tu_xml}}), "write FM4 TU media.zip");
  check(write_store_zip(tu_dir / "disc001" / "Media" / "tracks" / "LeMans" / "patch_bin.zip",
                        {{"lemans_patch_01.rmb.bin", "PATCH_RMB"}}),
        "write FM4 TU patch_bin.zip");
  {
    std::ofstream z(dlc_dir / "zipmount.xml", std::ios::binary);
    z << "<zipmount><zip Name=\"UI_pri_25034\" Mount=\"game:\\Media\\audio\\UI\\\" /></zipmount>\n";
    std::ofstream f(dlc_dir / "UI_pri_25034" / "UI_Porsche.fev", std::ios::binary);
    f << "FEV_PORSCHE";
  }
  shift::vfs::VirtualFileSystem vfs;
  shift::vfs::TitleUpdateMountStats tu_stats{};
  check(shift::vfs::mount_title_update_path(vfs, tu_dir, tu_stats, 30, nullptr),
        "mount FM4 TU directory with disc001/media.zip + tu_mount.xml");
  std::vector<uint8_t> patch_bytes;
  check(vfs.read_file("media/tracks/lemans/patch_bin/lemans_patch_01.rmb.bin", patch_bytes, nullptr) &&
            std::string(patch_bytes.begin(), patch_bytes.end()) == "PATCH_RMB",
        "FM4 tu_mount.xml <looseZip> mounts patch_bin.zip at media/tracks/lemans/patch_bin");
  check(!vfs.exists("lemans_patch_01.rmb.bin"), "NC: FM4 patch_bin.zip does NOT leak to VFS root");
  size_t pkgs = 0u;
  check(shift::vfs::mount_disc2_stfs_directory_or_iso(vfs, tmp / "porsche", shift::vfs::MountPriority::kDisc2, &pkgs,
                                                      nullptr),
        "mount Porsche loose-dir zipmount.xml");
  std::vector<uint8_t> ui_bytes;
  check(vfs.read_file("media/audio/ui/ui_porsche.fev", ui_bytes, nullptr) &&
            std::string(ui_bytes.begin(), ui_bytes.end()) == "FEV_PORSCHE",
        "FM4 Porsche loose-dir zipmount.xml resolves UI_pri_25034 without .zip suffix");
  fs::remove_all(tmp, ec);
}

void test_fh2_r345_exposure_and_shader_contracts() {
  // 1. FH2 TrackSettings.xml bumper & hood adaptive exposure parsing + camera_mode selection + NC.
  const std::string xml =
      "<TrackSettings>"
      "<ToneMapAdaptiveExposure Key_ExtraDark=\"0\" Key_Dark=\"4\" Key_Light=\"13\" Key_ExtraLight=\"65\" "
      "Exp_ExtraDark=\"1.30\" Exp_Dark=\"0.437\" Exp_Light=\"0.001\" Exp_ExtraLight=\"-0.80\"/>"
      "<ToneMapHighBumperExposure Key_ExtraDark=\"0\" Key_Dark=\"10\" Key_Light=\"22\" Key_ExtraLight=\"65\" "
      "Exp_ExtraDark=\"1.30\" Exp_Dark=\"1.00\" Exp_Light=\"0.101\" Exp_ExtraLight=\"-0.80\"/>"
      "<ToneMapHoodExposure Key_ExtraDark=\"0\" Key_Dark=\"7\" Key_Light=\"16\" Key_ExtraLight=\"65\" "
      "Exp_ExtraDark=\"1.30\" Exp_Dark=\"1.00\" Exp_Light=\"0.100\" Exp_ExtraLight=\"-0.80\"/>"
      "</TrackSettings>";
  world::TrackPostConfig cfg{};
  check(cfg.load_xml(xml) && cfg.has_bumper_exposure && cfg.has_hood_exposure &&
            std::fabs(cfg.bumper_keys[1] - 10.0f) < 1e-4f && std::fabs(cfg.bumper_ev[1] - 1.0f) < 1e-4f &&
            std::fabs(cfg.hood_keys[1] - 7.0f) < 1e-4f && std::fabs(cfg.hood_ev[2] - 0.10f) < 1e-4f,
        "FH2-R5: TrackPostConfig parses ToneMapHighBumperExposure & ToneMapHoodExposure");

  // Negative control: XML without bumper/hood tags leaves has_* flags false.
  world::TrackPostConfig cfg_nc{};
  check(cfg_nc.load_xml("<TrackSettings><ToneMapAdaptiveExposure Key_Dark=\"4\" Exp_Dark=\"0.4\"/></TrackSettings>") &&
            !cfg_nc.has_bumper_exposure && !cfg_nc.has_hood_exposure,
        "FH2-R5 NC: TrackPostConfig without bumper/hood tags leaves has_bumper_exposure/has_hood_exposure false");

  // 2. Static source-of-truth contract checks for Wave P1-B (#416 SLOD, FH2-R3 mirrors/nav/hands, R4 backfire/diffuser,
  // R5 clouds/fireflies/SH).
  auto read_src = [](const char* rel) -> std::string {
    std::ifstream in(std::filesystem::path(SHIFT_SOURCE_DIR) / rel);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  const std::string sh_frag = read_src("apps/carview/shaders/showroom_frag.glsl");
  check(
      sh_frag.find("kAllowFullSpecial && (flags & kFlagMirror) != 0u") != std::string::npos &&
          sh_frag.find("kCarPassMode == 0 && (flags & kFlagMirror)") == std::string::npos &&
          sh_frag.find("submat == 16u") != std::string::npos &&
          sh_frag.find("mix(0.95, 1.0, lit)") != std::string::npos,
      "FH2-R3: showroom_frag dispatches mirrors via kAllowFullSpecial and applies 0.95 floor on submat 16 nav screen");
  const std::string rim_glsl = read_src("apps/carview/shaders/car_families/car_rim_tyre_family.glsl");
  check(rim_glsl.find("s.base *= 0.24") == std::string::npos,
        "FH2-R4: car_rim_tyre_family removes unverified 0.24 crush on submat 28 diffuser");
  const std::string fol_glsl = read_src("apps/carview/shaders/world_families/world_foliage_family.glsl");
  check(fol_glsl.find("texture(headlight_cookie, buv)") != std::string::npos &&
            fol_glsl.find("near_fade") != std::string::npos && fol_glsl.find("vec3(4.0)") != std::string::npos,
        "FH2-R5: world_foliage_family projects headlight_cookie + near_fade + clamp(4.0) to stop midnight fireflies");
  const std::string sky_glsl = read_src("apps/carview/shaders/sky.frag");
  check(sky_glsl.find("far_horiz_pow") != std::string::npos &&
            sky_glsl.find("sky.far_thin.w * 0.03") == std::string::npos,
        "FH2-R5: sky.frag applies FarCloudAlphaPower to horizon falloff instead of density*0.03");
  const std::string tr_glsl = read_src("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  check(tr_glsl.find("mix(0.20, 1.0, shade)") != std::string::npos &&
            tr_glsl.find("sun_col * (0.10 * drv_sh)") != std::string::npos &&
            tr_glsl.find("drv_l0 * (0.23 * mix(1.0, 0.45, night_amb_w))") != std::string::npos &&
            tr_glsl.find("4.0 * 0.23") == std::string::npos,
        "FH2-R3c: DriverHands/DiffNormSpec uses exact c115=(0.20, 40.0, 0.23, 0.10) without spurious 4x/2.5x boost");
  const std::string car_br = read_src("libs/forzatech_render/src/forzatech_car_bridge.cpp");
  check((car_br.find("kMaxCachedSlodCarKeys = 12u") != std::string::npos ||
         car_br.find("kMaxCachedSlodCarKeys = 48u") != std::string::npos) &&
            car_br.find("active_car_keys_this_frame") != std::string::npos,
        "#416: SLOD cache cap >= 12 and active-frame eviction guard present");
  const std::string pr_cpp = read_src("libs/forzatech_render/src/forzatech_particle_reconcile.cpp");
  const std::string wl_cpp = read_src("libs/forzatech_render/src/forzatech_world_life.cpp");
  check(pr_cpp.find("-double(player_exhaust_tips[ti][2])") == std::string::npos &&
            wl_cpp.find("-double(tips[ti][2])") == std::string::npos,
        "FH2-R4: backfire exhaust tip transforms preserve body-frame +Z/-Z without erroneous negation");
  const std::string ctx_cpp = read_src("libs/forzatech_render/src/forzatech_render_context.cpp");
  check(ctx_cpp.find("if (!tod_state.has_auth_sh_l1)") != std::string::npos,
        "FH2-R5: sh_scenarios does not overwrite guest auth_sh_l1");
  check(ctx_cpp.find("shift_render_submit_ui4_stream") != std::string::npos &&
            ctx_cpp.find("SHIFT_UI4_STREAM_ABI_VERSION") != std::string::npos,
        "ABI v27: shift_render_submit_ui4_stream validates SHIFT_UI4_STREAM_ABI_VERSION");

  // ABI v27 struct wiring: ShiftFrameDesc carries world_markers + ShiftUi4FixedFuncCommandStream fields.
  ShiftWorldMarkerState wm{};
  wm.pos[0] = -4254.51;
  wm.pos[1] = 67.83;
  wm.pos[2] = -1727.37;
  wm.color_rgba = 0xE5336AFFu;
  wm.stem_height_m = 42.0f;
  wm.kind = 1u;
  wm.is_active = 1u;
  ShiftFrameDesc fd{};
  fd.world_marker_count = 1u;
  fd.world_markers = &wm;
  check(fd.world_marker_count == 1u && fd.world_markers->kind == 1u && fd.world_markers->stem_height_m == 42.0f,
        "ABI v27: ShiftFrameDesc binds ShiftWorldMarkerState list");

  ShiftUi4FixedFuncCommandStream ui4{};
  ui4.abi_version = SHIFT_UI4_STREAM_ABI_VERSION;
  ui4.canvas_width = 1280u;
  ui4.canvas_height = 720u;
  check(ui4.abi_version == 1u && ui4.canvas_width == 1280u && SHIFT_UI4_CMD_DRAW_FF_MESH == 3,
        "ABI v27: ShiftUi4FixedFuncCommandStream exposes exact Wave P2-0 ABI fields and opcodes");
}

void test_fm3_r3c_and_wave_p23_contracts() {
  auto read_src = [](const char* rel) -> std::string {
    std::ifstream f(std::filesystem::path(SHIFT_SOURCE_DIR) / rel);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
  };
  const std::string ctx_cpp = read_src("libs/forzatech_render/src/forzatech_render_context.cpp");
  // FM3-R3c: apply_circuit_guest_auth_lighting preserves TrackSettings SHDir=(0.80,0.80,0.80) in car_sun_color
  // and apply_circuit_filmic_post maps LightCurveWhitePoint (275->1.0784, 296.6->1.1631) into ps.white.
  ShiftAuthLightingState auth{};
  auth.valid = 1u;
  auth.sun_dir[1] = 1.0f;
  auth.sun_color[0] = auth.sun_color[1] = auth.sun_color[2] = 1.0f;
  auth.fog_consts[0] = 50.0f;
  auth.fog_consts[1] = 0.001f;
  auth.fog_consts[3] = 0.5f;
  world::SkyLightingSample sky{};
  sky.sun_direction = {0.0f, 1.0f, 0.0f};
  world::CircuitTrackLighting ui_tl{};
  ui_tl.parsed = true;
  ui_tl.sh_dir_rgb = {0.80f, 0.80f, 0.80f};
  ui_tl.tone_map_white_point = 275.0f;
  world::TodState tod_with_tl{}, tod_no_tl{};
  check(shift::forzatech_render::apply_circuit_guest_auth_lighting(auth, sky, &ui_tl, tod_with_tl) &&
            std::fabs(tod_with_tl.car_sun_color[0] - 0.80f) < 1e-4f &&
            std::fabs(tod_with_tl.sun_color[0] - 1.0f) < 1e-4f,
        "FM3-R3c: circuit guest auth preserves TrackSettings SHDir=(0.80) for car_sun_color");
  check(shift::forzatech_render::apply_circuit_guest_auth_lighting(auth, sky, nullptr, tod_no_tl) &&
            std::fabs(tod_no_tl.car_sun_color[0] - 1.0f) < 1e-4f,
        "NC-FM3-R3c: circuit guest auth without TrackSettings falls back to guest sun_color=(1.0)");
  const std::string ps_h = read_src("libs/forzatech_render/src/forzatech_post_sync.h");
  check(ps_h.find("tl.tone_map_white_point") != std::string::npos &&
            ps_h.find("ps.white = std::clamp(wp_light / 255.0f") != std::string::npos,
        "FM3-R3c/R3e: apply_circuit_filmic_post maps LightCurveWhitePoint/255 into ps.white for FM3 gamma-space");

  // Wave P2-3: direct GPU VkImageView binding for FM3 512x288 DigitalGaugeTexture -> submat==16u + custom bridge.
  const std::string dg_cpp = read_src("apps/carview/render/showroom_digital_gauge.cpp");
  const std::string shv_cpp = read_src("apps/carview/render/scene_host_visual.cpp");
  const std::string p23_cpp = read_src("libs/forzatech_render/src/forzatech_ui4_custom_bridge.cpp");
  check(dg_cpp.find("set_digital_gauge_external_view") != std::string::npos &&
            shv_cpp.find("clear_cockpit_gauge_3d()") != std::string::npos &&
            ctx_cpp.find("last_digital_gauge_rtt_id()") != std::string::npos &&
            p23_cpp.find("apply_ui4_movie_color_grade") != std::string::npos &&
            p23_cpp.find("snap_ui4_map_vp_dim") != std::string::npos,
        "Wave P2-3: direct FM3 512x288 DigitalGaugeTexture -> submat==16u binding + Map/Movie/Present custom bridge");
}

}  // namespace

int main() {
  test_abi_v24_and_title_profiles();
  test_disc2_unpacked_mount_and_no_fonts_shadowing();
  test_fh2_ribbon_tod_posteffects_and_ab_blend();
  test_zero_raw_game_root_host_fs_bypasses();
  test_circuit_auth_lighting_and_negative_controls();
  test_wave2_shader_and_cockpit_contracts();
  test_fm4_abi_v26_manifest_and_lighting();
  test_fm4_vfs_tu_and_porsche_mount();
  test_fh2_r345_exposure_and_shader_contracts();
  test_fm3_r3c_and_wave_p23_contracts();
  if (g_fail == 0) {
    std::printf("forzatech_render_multititle_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "forzatech_render_multititle_tests: %d FAILED\n", g_fail);
  return 1;
}
