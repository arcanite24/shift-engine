// Slice FM3-R2B: 100%-RE FM3 Cockpit DriverHands & Exterior Driver Parity Checks
// (unit + GLSL/C++ source contract + mounted FM3 corpus + FH1/FH2 negative controls).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "fh1data/carbin.h"
#include "fh1data/xds.h"
#include "render/car_driver_attribs.h"
#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "world/world_anim.h"

namespace fm3_driver_hands_checks {

inline bool audit_fm3_driver_shader_source(std::string_view world_terrain_glsl, std::string& out_err) {
  const size_t drv_pos = world_terrain_glsl.find("if (is_driver_pix)");
  if (drv_pos == std::string_view::npos) {
    out_err = "world_terrain_road_family.glsl missing if (is_driver_pix) block";
    return false;
  }
  const size_t raw_len = std::min<size_t>(4800u, world_terrain_glsl.size() - drv_pos);
  const size_t end_if = world_terrain_glsl.find("#endif", drv_pos);
  const size_t blk_len =
      (end_if != std::string_view::npos && (end_if - drv_pos) < raw_len) ? (end_if - drv_pos) : raw_len;
  const std::string_view blk = world_terrain_glsl.substr(drv_pos, blk_len);
  if (blk.find("if (is_fm3)") == std::string_view::npos) {
    out_err = "is_driver_pix missing FM3 Apendages*.fxobj branch (crushes FM3 gloves with FH1 linear-HDR 0.10/0.23)";
    return false;
  }
  if (blk.find("max(shade, 0.25)") == std::string_view::npos || blk.find("hl * hl") == std::string_view::npos ||
      blk.find("0.90") == std::string_view::npos || blk.find("0.051") == std::string_view::npos ||
      blk.find("fm3_lin_to_srgb") == std::string_view::npos || blk.find("fm3_from_eval") == std::string_view::npos ||
      blk.find("fm3_srgb_to_lin") != std::string_view::npos || blk.find("orange_m") == std::string_view::npos ||
      blk.find("white_m") == std::string_view::npos || blk.find("0.50") == std::string_view::npos ||
      blk.find("max(drv_sh, 0.72)") == std::string_view::npos ||
      blk.find("0.94, 0.26, 0.14") != std::string_view::npos) {
    out_err =
        "FM3 is_driver_pix branch missing retail Apendages* PS [3] constants (hl^2, shadow floor 0.25, 0.90, "
        "0.051, retail Driver.xds direct RGB + orange_m/white_m AmbientAmt 0.50 / cockpit drv_sh, fm3_from_eval)";
    return false;
  }
  // FH1/FH2 regression guard: non-FM3 branch must preserve exact retail DiffNormSpec + CCarDriverModel constants.
  if (blk.find("0.015") == std::string_view::npos || blk.find("0.035") == std::string_view::npos ||
      blk.find("0.23") == std::string_view::npos || blk.find("0.10 * drv_sh") == std::string_view::npos) {
    out_err = "FH1/FH2 !is_fm3 driver branch lost retail DiffNormSpec (0.10/0.23) or CCarDriverModel (0.015/0.035)";
    return false;
  }
  return true;
}

inline bool audit_fm3_driver_rig_sources(std::string_view actors_cpp, std::string_view vfs_bake_cpp,
                                         std::string& out_err) {
  if (vfs_bake_cpp.find("carattribs.xml") == std::string_view::npos ||
      vfs_bake_cpp.find("parse_car_driver_attribs_xml") == std::string_view::npos) {
    out_err = "vfs_carbin_bake.cpp does not parse carattribs.xml (OpenCockpit / DriverHandsScale ignored on FM3)";
    return false;
  }
  if (actors_cpp.find("should_reach_console_shifter") == std::string_view::npos) {
    out_err = "showroom_actors.cpp missing should_reach_console_shifter gate (yanks RHD LMP1 left hand off-screen)";
    return false;
  }
  if (actors_cpp.find("resolve_driver_wheel_hand_lift(") == std::string_view::npos ||
      actors_cpp.find("apply_driver_hand_offsets(") == std::string_view::npos) {
    out_err = "showroom_actors.cpp missing resolve_driver_wheel_hand_lift / apply_driver_hand_offsets";
    return false;
  }
  if (actors_cpp.find("compute_rest_centroids(") == std::string_view::npos ||
      actors_cpp.find("solve_driver_arm_rig(") == std::string_view::npos ||
      actors_cpp.find("eval_wheel_locked_forearm_vertex") != std::string_view::npos) {
    out_err = "showroom_actors.cpp missing palm-hollow grip anchor + single wrist-anchored forearm IK";
    return false;
  }
  return true;
}

template <typename CheckFn>
inline void run_arx01b_and_grip_unit_tests(CheckFn&& check) {
  // ARX-01b steering wheel with bundled steering column (dz=0.331m > dy=0.186m):
  // must exclude column/shaft before YZ PCA so axis stays ~11 deg (NOT 89.88 deg!), butterfly=true, radius~0.11m.
  std::vector<std::array<float, 3>> arx01b_pts;
  for (int sx : {-1, 1}) {
    for (int sy : {-1, 0, 1}) {
      const float x = 0.192f + 0.1267f * float(sx);
      const float y = 0.478f + 0.0933f * float(sy);
      const float z = -0.647f + 0.137f + 0.018f * float(sy);
      arx01b_pts.push_back({x, y, z});
      arx01b_pts.push_back({x, y, z + 0.015f});
    }
  }
  for (int i = 0; i < 40; ++i) {
    const float t = float(i) / 39.0f;
    const float z = -0.647f - 0.1655f + 0.300f * t;
    for (float ox : {-0.018f, 0.018f}) arx01b_pts.push_back({0.192f + ox, 0.478f, z});
  }
  const auto arx01b_rig = carview::compute_steering_wheel_rig(arx01b_pts);
  check(arx01b_rig.valid && arx01b_rig.butterfly && std::fabs(arx01b_rig.axis[2]) > 0.90f &&
            arx01b_rig.radius >= 0.105f && arx01b_rig.radius <= 0.120f,
        "FM3-R2B unit: ARX01b bundled steering column excluded -> tilt <25 deg, butterfly=true, radius ~0.110m");

  carview::CarDriverAttribs arx_a{};
  arx_a.parsed = true;
  arx_a.steering_wheel_override_m = 0.22f;
  arx_a.butterfly_wheel = true;
  check(std::fabs(carview::resolve_driver_wheel_radius(0.182f, arx_a) - 0.110f) < 1e-4f,
        "FM3-R2B unit: steering_wheel_override_m=0.22 overrides radius to 0.110m");
  check(carview::resolve_driver_grip_bias(true, true, arx_a) > 0.05f,
        "FM3-R2B unit: ARX01b butterfly wheel grips flush w/ LCD");

  carview::CarDriverAttribs fiesta_a{};
  fiesta_a.parsed = true;
  fiesta_a.use_10_2_animations = false;
  check(std::fabs(carview::resolve_driver_grip_bias(true, false, fiesta_a) - 0.22f) < 1e-4f,
        "FM3-R2B unit: FOR_Fiesta_09 Use10_2Animations=0 uses 9:25/2:35 street grip bias (+0.22 rad)");
  carview::CarDriverAttribs fh1_a{};
  check(std::fabs(carview::resolve_driver_grip_bias(true, false, fh1_a) - 0.24f) < 1e-4f,
        "FH1/FH2 NC: unparsed carattribs preserves exact +0.24 rad cockpit grip bias");

  int last_g = 0;
  float timer = 0.0f, blend = 0.0f;
  carview::update_driver_shift_state(2, false, 0.016f, last_g, timer, blend);
  carview::update_driver_shift_state(3, false, 0.016f, last_g, timer, blend);
  check(blend < 1e-4f && last_g == 3,
        "FM3-R2B unit: Fiesta right hand stays on wheel when not actively shifting (shifting=false)");
  carview::update_driver_shift_state(4, true, 0.12f, last_g, timer, blend);
  check(blend > 0.5f, "FM3-R2B NC: active shifting=true ramps console shift blend > 0.5");
}

template <typename CheckFn>
inline void run_unit_and_negative_controls(const std::filesystem::path& repo, CheckFn&& check) {
  // 1. carattribs.xml parser: ACU_66_ARX02a_09 (open-cockpit LMP1) vs FOR_Fiesta_09 (closed street).
  constexpr std::string_view kAcuXml =
      "<CarAttributes Version=\"15\">"
      "<DriverHandsSteeringWheelOverride value=\"0.310000\"/>"
      "<Use10_2Animations value=\"0\"/>"
      "<DriverHandsOffset value.x=\"0.189721\" value.y=\"0.058545\" value.z=\"-0.110432\" value.w=\"0.000000\"/>"
      "<DriverHandsScale value=\"1.000000\"/>"
      "<Driver Version=\"6\" BodyScale=\"0.900000\" HasPaddleShifter=\"0\" HasNoHandBrake=\"0\"/>"
      "<General OpenCockpit=\"1\"/>"
      "</CarAttributes>";
  carview::CarDriverAttribs acu{};
  check(carview::parse_car_driver_attribs_xml(kAcuXml, acu) && acu.open_cockpit &&
            std::fabs(acu.steering_wheel_override_m - 0.31f) < 1e-4f &&
            std::fabs(acu.driver_hands_offset[0] - 0.189721f) < 1e-4f && std::fabs(acu.body_scale - 0.90f) < 1e-4f &&
            !carview::should_reach_console_shifter(acu),
        "FM3-R2B unit: ACU_66_ARX02a_09 carattribs parses OpenCockpit=1, override=0.31, suppresses floor-shifter yank");

  constexpr std::string_view kStreetXml =
      "<CarAttributes Version=\"15\">"
      "<DriverHandsScale value=\"0.950000\"/>"
      "<Driver Version=\"6\" BodyScale=\"1.000000\" HasPaddleShifter=\"0\" HasNoHandBrake=\"0\"/>"
      "<General OpenCockpit=\"0\"/>"
      "</CarAttributes>";
  carview::CarDriverAttribs street{};
  check(carview::parse_car_driver_attribs_xml(kStreetXml, street) && !street.open_cockpit &&
            std::fabs(street.driver_hands_scale - 0.95f) < 1e-4f && carview::should_reach_console_shifter(street),
        "FM3-R2B unit: closed-cockpit H-pattern street car retains console shift reach");

  carview::CarDriverAttribs empty_a{};
  check(!carview::parse_car_driver_attribs_xml("", empty_a) && !empty_a.parsed,
        "FM3-R2B NC1: empty carattribs XML fails cleanly");

  // 2. Butterfly LMP1 steering wheel vs round street wheel rig extraction.
  std::vector<std::array<float, 3>> butterfly_pts;
  for (int sx : {-1, 1}) {
    for (int sy : {-1, 0, 1}) {
      butterfly_pts.push_back({0.189f + 0.130f * float(sx), 0.496f + 0.084f * float(sy), -0.545f});
    }
  }
  const auto brig = carview::compute_steering_wheel_rig(butterfly_pts);
  check(brig.valid && brig.butterfly && brig.radius >= 0.105f && brig.radius <= 0.120f &&
            std::fabs(brig.pivot[0] - 0.189f) < 0.005f,
        "FM3-R2B unit: butterfly LMP1 wheel detects butterfly=true and lateral grip radius ~0.113m");

  std::vector<std::array<float, 3>> round_pts;
  for (int i = 0; i < 32; ++i) {
    const float a = float(i) * (6.2831853f / 32.0f);
    round_pts.push_back({-0.35f + 0.165f * std::cos(a), 0.72f + 0.165f * std::sin(a), -0.40f});
  }
  const auto rrig = carview::compute_steering_wheel_rig(round_pts);
  check(rrig.valid && !rrig.butterfly && rrig.radius >= 0.150f && rrig.radius <= 0.165f,
        "FM3-R2B unit: round street steering wheel keeps butterfly=false and round rim radius");

  run_arx01b_and_grip_unit_tests(check);

  const std::vector<std::array<float, 3>> degenerate = {{0.0f, 0.0f, 0.0f}};
  check(!carview::compute_steering_wheel_rig(degenerate).valid,
        "FM3-R2B NC2: degenerate <3-vertex steering wheel fails rig extraction cleanly");

  // 3. GLSL + C++ source contracts & mandatory negative controls.
  std::string terrain_glsl, actors_cpp, vfs_bake_cpp, err;
  if (shift::core::read_text_file(repo / "apps/carview/shaders/world_families/world_terrain_road_family.glsl",
                                  terrain_glsl)) {
    check(audit_fm3_driver_shader_source(terrain_glsl, err),
          "FM3-R2B shader: world_terrain_road_family.glsl implements retail FM3 Apendages*.fxobj lighting");
    std::string nc_err;
    const char* kLegacyFh1Only =
        "if (is_driver_pix) { if (draw.params.z >= 0.5) { drv_amb_c = 0.015; 0.035; } else { 0.23; 0.10 * drv_sh; } }";
    check(!audit_fm3_driver_shader_source(kLegacyFh1Only, nc_err),
          "FM3-R2B NC3: legacy FH1-only is_driver_pix without FM3 branch fails shader audit loudly");
    const char* kBrokenFh1Guard =
        "if (is_driver_pix) { if (is_fm3) { hl * hl; max(shade, 0.25); 0.90; 0.051; fm3_lin_to_srgb; fm3_srgb_to_lin; "
        "} }";
    check(!audit_fm3_driver_shader_source(kBrokenFh1Guard, nc_err),
          "FM3-R2B NC4: removing FH1/FH2 DiffNormSpec constants fails shader audit loudly");
  }
  if (shift::core::read_text_file(repo / "apps/carview/showroom_actors.cpp", actors_cpp) &&
      shift::core::read_text_file(repo / "apps/carview/titles/shared/vfs_carbin_bake.cpp", vfs_bake_cpp)) {
    check(audit_fm3_driver_rig_sources(actors_cpp, vfs_bake_cpp, err),
          "FM3-R2B rig: carattribs VFS wiring + palm anchor + butterfly/open-cockpit shifter gate present");
  }
}

template <typename CheckFn>
inline void run_corpus_checks(const shift::vfs::VirtualFileSystem& vfs, CheckFn&& check) {
  // 1. Retail FM3 Media/Cars/Driver/Driver.skinbin + Driver.xds decode & 13-bone rig audit.
  std::vector<uint8_t> skin_bytes, xds_bytes;
  check(vfs.read_file("media/cars/driver/driver.skinbin", skin_bytes, nullptr) && skin_bytes.size() > 10000u,
        "FM3-R2B corpus: media/cars/driver/driver.skinbin readable via VFS");
  world::SpectatorMeshLod drv{};
  check(world::parse_skinbin(skin_bytes, drv, 0) && drv.vertices.size() >= 1000u && drv.indices.size() >= 4000u,
        "FM3-R2B corpus: Driver.skinbin decodes cleanly (1156 verts, 4578 indices)");
  size_t b2 = 0u, b5 = 0u, b8 = 0u;
  for (const auto& v : drv.vertices) {
    if (v.bone0 == 2u)
      ++b2;
    else if (v.bone0 == 5u)
      ++b5;
    else if (v.bone0 == 8u)
      ++b8;
  }
  check(b2 >= 200u && b5 >= 200u && b8 >= 200u,
        "FM3-R2B corpus: Driver.skinbin preserves 13-bone head(2) + L/R glove(5,8) partition");

  // Negative control: corrupt Driver.skinbin fails cleanly.
  world::SpectatorMeshLod bad_drv{};
  const std::vector<uint8_t> bad_skin(64u, 0xFFu);
  check(!world::parse_skinbin(bad_skin, bad_drv, 0),
        "FM3-R2B corpus NC: corrupt Driver.skinbin fails parse_skinbin loudly");

  check(vfs.read_file("media/cars/driver/driver.xds", xds_bytes, nullptr) && xds_bytes.size() > 65536u,
        "FM3-R2B corpus: media/cars/driver/driver.xds readable via VFS");
  const auto xr = fh1::decode_xds(xds_bytes, false);
  check(!xr.levels.empty() && xr.levels[0].width == 512u && xr.levels[0].height == 512u,
        "FM3-R2B corpus: Driver.xds decodes to 512x512 RGBA8");

  // 2. Real mounted FM3 cars: ACU_66_ARX02a_09 (open-cockpit RHD butterfly LMP1) & FOR_Fiesta_09 (closed street).
  auto audit_car = [&](std::string_view zip_vp, std::string_view cockpit_member, bool expect_open,
                       bool expect_butterfly, float min_r, float max_r, const char* label) {
    shift::vfs::StreamingZipArchive sz;
    check(sz.open(vfs, zip_vp, nullptr), label);
    std::vector<uint8_t> xml_b, cb_b;
    carview::CarDriverAttribs attr{};
    const bool has_xml = sz.read_member("carattribs.xml", xml_b, nullptr) && !xml_b.empty();
    const bool ok_xml =
        has_xml && carview::parse_car_driver_attribs_xml(
                       std::string_view(reinterpret_cast<const char*>(xml_b.data()), xml_b.size()), attr);
    check(ok_xml && attr.open_cockpit == expect_open, label);
    std::string found_m;
    const bool has_cb =
        sz.find_by_basename(cockpit_member, found_m) && sz.read_member(found_m, cb_b, nullptr) && !cb_b.empty();
    fh1::Carbin cb{};
    check(has_cb && fh1::parse_carbin(cb_b, cb, nullptr), label);
    std::vector<std::array<float, 3>> sw_pos;
    for (const auto& part : cb.parts) {
      if (shift::core::lower_ascii(part.name) == "steering_wheel") {
        const auto& pool = !part.lod0_pool.vertices.empty() ? part.lod0_pool : part.lod_pool;
        for (const auto& v : pool.vertices) sw_pos.push_back(fh1::carbin_position(part, v));
        break;
      }
    }
    const auto rig = carview::compute_steering_wheel_rig(sw_pos);
    check(rig.valid && rig.butterfly == expect_butterfly && rig.radius >= min_r && rig.radius <= max_r, label);
  };
  audit_car("media/cars/acu_66_arx01b_08.zip", "acu_66_arx01b_08_cockpit.carbin", true, true, 0.105f, 0.120f,
            "FM3-R2B corpus: ACU_66_ARX01b_08 OpenCockpit=1 + column-excluded butterfly steering_wheel rig ~0.110m");
  audit_car("media/cars/acu_66_arx02a_09.zip", "acu_66_arx02a_09_cockpit.carbin", true, true, 0.105f, 0.120f,
            "FM3-R2B corpus: ACU_66_ARX02a_09 OpenCockpit=1 + butterfly steering_wheel rig ~0.113m");
  audit_car("media/cars/for_fiesta_09.zip", "for_fiesta_09_cockpit.carbin", false, false, 0.130f, 0.210f,
            "FM3-R2B corpus: FOR_Fiesta_09 closed-cockpit + round steering_wheel rig");
}

}  // namespace fm3_driver_hands_checks
