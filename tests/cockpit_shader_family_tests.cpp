#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "shift/core/io_utils.h"

namespace {

int g_failures = 0;

void check_true(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

size_t count_lines(const std::string& text) {
  size_t n = 0;
  for (char c : text) {
    if (c == '\n') ++n;
  }
  return n + (text.empty() ? 0u : 1u);
}

bool read_text(const std::filesystem::path& p, std::string& out) {
  return shift::core::read_text_file(p, out);
}

struct CockpitContractResult {
  bool ok = true;
  std::string reason;
};

// Contract 1: Gauge dial/needle daylight shading & emissive gate (retail PS#316/#318/#1180).
CockpitContractResult verify_gauge_contract(const std::string& src) {
  if (src.find("0.009") == std::string::npos) {
    return {false, "gauge_emissive (#1180): missing retail CockpitPlasticPaintScale 0.009 on gauge dials"};
  }
  if (src.find("cp_lightmap") != std::string::npos) {
    return {false, "gauge_emissive (#1180): fabricated cp_lightmap present (retail psLightMapColour is 0)"};
  }
  if (src.find("0.003") == std::string::npos) {
    return {false, "gauge_needle (#1179): missing retail GaugeAmbientAmt 0.003"};
  }
  if (src.find("0.30") == std::string::npos) {
    return {false, "gauge_emissive (#1179/#1180): missing retail CockpitGaugesEmissive 0.30 scale"};
  }
  if (src.find("max(lit, 0.10)") != std::string::npos) {
    return {false, "gauge_daytime_shadow_floor_overglow: submat 17 retains non-retail max(lit, 0.10) floor"};
  }
  if (src.find("0.003 * 4.0 / 0.009") == std::string::npos) {
    return {false, "gauge_daytime_overglow: submat 17 missing retail Draw #1062 GaugeAmbientAmt 0.003*4.0"};
  }
  return {true, {}};
}

// Contract 2: Cockpit interior/headliner/dash lighting & specular (retail PS#348/#1177/#1187/#1190/#1191).
CockpitContractResult verify_interior_lighting_contract(const std::string& src) {
  if (src.find("4.0") == std::string::npos || src.find("2.5") == std::string::npos) {
    return {false, "cockpit_interior (#1177/#1190): missing retail shLightScalars (2.5, 4.0)"};
  }
  if (src.find("cp_hemi_k = in_cockpit_interior ? 2.5") != std::string::npos) {
    return {false, "cockpit_headliner (#1190): legacy crushed cp_hemi_k=2.5 still present"};
  }
  if (src.find("cp_hemi_k * occlusion") != std::string::npos) {
    return {false, "cockpit_headliner (#1190): double-darkening * occlusion on cockpit SH ambient"};
  }
  if (src.find("0.047") == std::string::npos) {
    return {false, "cockpit_solid (#1190): missing retail flat headliner albedo 0.047"};
  }
  if (src.find("0.02") == std::string::npos) {
    return {false, "cockpit_plastic (#1177): missing retail MinCockpitSpecular 0.02"};
  }
  return {true, {}};
}

// Contract 3: Single rear-camera mirror pass & 3-band UV mapping (retail #824..#1115, #1162/#1165/#1193).
CockpitContractResult verify_mirror_contract(const std::string& cockpit_src, const std::string& env_src,
                                             const std::string& post_src) {
  if (cockpit_src.find("0.338") != std::string::npos || cockpit_src.find("0.662") != std::string::npos) {
    return {false, "mirrorMiddle (#1193): legacy 3-camera center band [0.338, 0.662] still present"};
  }
  if (cockpit_src.find("0.70") == std::string::npos || cockpit_src.find("0.30") == std::string::npos) {
    return {false, "mirrorLeft/mirrorRight (#1162/#1165): missing retail 0.30/0.70 mirror U bands"};
  }
  if (env_src.find("0.592") == std::string::npos || env_src.find("0.132") == std::string::npos) {
    return {false, "mirror_pass (#899): missing retail single-camera rear frustum (tx=0.592, ty=0.132)"};
  }
  if (env_src.find("-0.32f * sl") != std::string::npos) {
    return {false, "mirrorLeft (#1162): legacy yawed side mirror camera (-0.32f * sl) still active"};
  }
  if (post_src.find("0.338") != std::string::npos || post_src.find("0.662") != std::string::npos) {
    return {false, "virtual_mirror (post.frag): legacy center band [0.338, 0.662] still present"};
  }
  return {true, {}};
}

// Contract 4: Clean .fxobj-family shader module split & CMake DEPENDS wiring.
CockpitContractResult verify_shader_family_split(const std::filesystem::path& root, const std::string& showroom_src,
                                                 const std::string& world_src, const std::string& cmake_src) {
  const std::vector<std::string> car_mods = {
      "car_families/car_common.glsl",          "car_families/car_cockpit_family.glsl",
      "car_families/car_paint_family.glsl",    "car_families/car_glass_lamp_family.glsl",
      "car_families/car_rim_tyre_family.glsl",
  };
  for (const auto& mod : car_mods) {
    if (!std::filesystem::exists(root / "apps/carview/shaders" / mod)) {
      return {false, "showroom_frag.glsl split: missing module " + mod};
    }
    if (showroom_src.find(mod) == std::string::npos) {
      return {false, "showroom_frag.glsl split: missing #include for " + mod};
    }
    if (cmake_src.find(mod) == std::string::npos) {
      return {false, "ShiftShaders.cmake: missing DEPENDS for " + mod};
    }
  }
  const std::vector<std::string> world_mods = {
      "world_families/world_common.glsl",
      "world_families/world_water_family.glsl",
      "world_families/world_foliage_family.glsl",
      "world_families/world_terrain_road_family.glsl",
  };
  for (const auto& mod : world_mods) {
    if (!std::filesystem::exists(root / "apps/carview/shaders" / mod)) {
      return {false, "world_frag.glsl split: missing module " + mod};
    }
    if (world_src.find(mod) == std::string::npos) {
      return {false, "world_frag.glsl split: missing #include for " + mod};
    }
    if (cmake_src.find(mod) == std::string::npos) {
      return {false, "ShiftShaders.cmake: missing DEPENDS for " + mod};
    }
  }
  if (count_lines(showroom_src) > 450u) {
    return {false, "showroom_frag.glsl split: dispatch root exceeds 450 lines"};
  }
  if (count_lines(world_src) > 450u) {
    return {false, "world_frag.glsl split: dispatch root exceeds 450 lines"};
  }
  return {true, {}};
}

// Contract 5: Slice 5 Bose flipbook TimeGain.x (c249.x), retail wmat.c0.z=1.2, guest mirror camera,
// DriverHands01 diffuseApendages01.xds, and cockpit_z_gauge_emissive_alpha / cockpit_solid classification.
CockpitContractResult verify_slice5_contracts(const std::string& tr_src, const std::string& auth_src,
                                              const std::string& sky_draw_src, const std::string& scene_host_src,
                                              const std::string& env_src, const std::string& mirror_hdr_src,
                                              const std::string& rival_drv_src, const std::string& actors_src,
                                              const std::string& bake_src, const std::string& lamps_src,
                                              const std::string& car_state_src) {
  const size_t fb_pos = tr_src.find("H_DIFF_FLIPBOOK_NOLIGHT_MASKED_1");
  const size_t fb_end = (fb_pos != std::string::npos) ? tr_src.find("vec3 led_rgb", fb_pos) : std::string::npos;
  if (fb_pos == std::string::npos || fb_end == std::string::npos ||
      tr_src.substr(fb_pos, fb_end - fb_pos).find("1.85") != std::string::npos ||
      tr_src.substr(fb_pos, fb_end - fb_pos).find("wmat.c0.z") == std::string::npos) {
    return {false, "bose_flipbook_hardcoded_185: flipbook must use retail wmat.c0.z (1.2), not 1.85"};
  }
  if (auth_src.find("time_gain_sec") == std::string::npos || sky_draw_src.find("time_gain_sec") == std::string::npos) {
    return {false, "bose_flipbook_missing_time_gain: c249.x TimeGain.x not bridged to tod_real_time_"};
  }
  if (scene_host_src.find("/*mirror_vp*/") != std::string::npos ||
      env_src.find("rear_fwd = {0.0f, -0.02f") != std::string::npos ||
      mirror_hdr_src.find("apply_showroom_mirror_camera") == std::string::npos) {
    return {false, "mirror_camera_hardcoded_downward: guest mirror_vp/mirror_eye must drive mirror pass"};
  }
  if (rival_drv_src.find("diffuseapendages01.xds") == std::string::npos ||
      actors_src.find("hands_tex_mem") == std::string::npos || actors_src.find("grip_bias") == std::string::npos) {
    return {false, "driver_hands_missing_apendages_tex: DriverHands01 diffuseApendages01.xds / grip_bias missing"};
  }
  const size_t gp = bake_src.find("cockpit_z_gauge_emissive_alpha");
  const size_t tp = bake_src.find("if (transparent) return MaterialClass::kGlass;");
  if (gp == std::string::npos || lamps_src.find("cockpit_z_gauge_emissive_alpha") == std::string::npos) {
    return {false, "gauge_classify_missing_cockpit_z_gauge: cockpit_z_gauge_emissive_alpha must map to kGauge"};
  }
  if (tp != std::string::npos && gp > tp) {
    return {false,
            "gauge_classify_after_transparent: alpha-blended gauge dials must classify before transparent->kGlass"};
  }
  if (actors_src.find("hands_tex_set") == std::string::npos) {
    return {false, "driver_hands_tex_not_bound: showroom_actors.cpp must bind hands_tex_set for DriverHands01"};
  }
  if (actors_src.find("(cockpit_camera_active_ && race_var && race_var->hands_tex_set)") != std::string::npos ||
      actors_src.find("used_hands_skin") == std::string::npos) {
    return {false,
            "cockpit_driver_body_uv_texture_mismatch: hands_tex_set (diffuseApendages01) must only bind when "
            "DriverHands01.skinbin (used_hands_skin) is emitted, not onto Driver01.skinbin"};
  }
  if (car_state_src.find("cockpit_solid") == std::string::npos &&
      car_state_src.find("is_flat_interior_technique") == std::string::npos) {
    return {false, "cockpit_solid_forced_slot1: untextured cockpit_solid must not force car:interior_lod0.xds"};
  }
  return {true, {}};
}

void run_negative_controls(const std::filesystem::path& root) {
  // Negative Control 1: Drop 0.009 CockpitPlasticPaintScale -> must fail naming gauge_emissive (#1180).
  const auto nc1 = verify_gauge_contract("float x = 0.003; float y = 0.30;");
  check_true(!nc1.ok && nc1.reason.find("gauge_emissive (#1180)") != std::string::npos,
             "NC1: missing 0.009 gauge scale must fail naming gauge_emissive (#1180)");

  // Negative Control 2: Legacy [0.338, 0.662] mirror band -> must fail naming mirrorMiddle (#1193).
  const auto nc2 = verify_mirror_contract("u_lo = 0.338; u_hi = 0.662;", "0.592 0.132", "0.004 0.996");
  check_true(!nc2.ok && nc2.reason.find("mirrorMiddle (#1193)") != std::string::npos,
             "NC2: legacy [0.338, 0.662] mirror band must fail naming mirrorMiddle (#1193)");

  // Negative Control 3: Legacy double-darkening * occlusion -> must fail naming cockpit_headliner (#1190).
  const auto nc3 = verify_interior_lighting_contract(
      "float a=4.0; float b=2.5; float c=0.047; float d=0.02; x = cp_hemi_k * occlusion;");
  check_true(!nc3.ok && nc3.reason.find("cockpit_headliner (#1190)") != std::string::npos,
             "NC3: double-darkening * occlusion must fail naming cockpit_headliner (#1190)");

  // Negative Control 4: Missing car_families/car_cockpit_family.glsl include -> must fail naming module.
  const auto nc4 = verify_shader_family_split(
      root,
      "#include \"car_families/car_common.glsl\"\n#include \"car_families/car_paint_family.glsl\"\n"
      "#include \"car_families/car_glass_lamp_family.glsl\"\n#include \"car_families/car_rim_tyre_family.glsl\"",
      "// no includes", "car_families/car_common.glsl");
  check_true(!nc4.ok && nc4.reason.find("car_cockpit_family.glsl") != std::string::npos,
             "NC4: missing car_cockpit_family.glsl must fail naming the missing module");

  // Negative Control 5 (Slice 5): Hardcoded 1.85 Bose flipbook emissive -> must fail.
  const auto nc5 = verify_slice5_contracts(
      "H_DIFF_FLIPBOOK_NOLIGHT_MASKED_1 emissive_boost = 1.85; vec3 led_rgb", "time_gain_sec", "time_gain_sec", "ok",
      "ok", "apply_showroom_mirror_camera", "diffuseapendages01.xds", "hands_tex_mem grip_bias",
      "cockpit_z_gauge_emissive_alpha", "cockpit_z_gauge_emissive_alpha", "cockpit_solid");
  check_true(!nc5.ok && nc5.reason.find("bose_flipbook_hardcoded_185") != std::string::npos,
             "NC5: hardcoded 1.85 Bose flipbook emissive must fail");

  // Negative Control 6 (Slice 5): Commented-out mirror_vp -> must fail.
  const auto nc6 = verify_slice5_contracts(
      "H_DIFF_FLIPBOOK_NOLIGHT_MASKED_1 wmat.c0.z vec3 led_rgb", "time_gain_sec", "time_gain_sec", "/*mirror_vp*/",
      "ok", "apply_showroom_mirror_camera", "diffuseapendages01.xds", "hands_tex_mem grip_bias",
      "cockpit_z_gauge_emissive_alpha", "cockpit_z_gauge_emissive_alpha", "cockpit_solid");
  check_true(!nc6.ok && nc6.reason.find("mirror_camera_hardcoded_downward") != std::string::npos,
             "NC6: ignored /*mirror_vp*/ must fail");

  // Negative Control 7 (Slice 5): Missing diffuseApendages01.xds -> must fail.
  const auto nc7 = verify_slice5_contracts("H_DIFF_FLIPBOOK_NOLIGHT_MASKED_1 wmat.c0.z vec3 led_rgb", "time_gain_sec",
                                           "time_gain_sec", "ok", "ok", "apply_showroom_mirror_camera",
                                           "driver01_d.xds", "hands_tex_mem", "cockpit_z_gauge_emissive_alpha",
                                           "cockpit_z_gauge_emissive_alpha", "cockpit_solid");
  check_true(!nc7.ok && nc7.reason.find("driver_hands_missing_apendages_tex") != std::string::npos,
             "NC7: missing diffuseApendages01.xds must fail");

  // Negative Control 8 (Slice 5): Re-introducing max(lit, 0.10) on gauge dials -> must fail.
  const auto nc8 = verify_gauge_contract("0.009 0.003 0.30 max(lit, 0.10) 0.003 * 4.0 / 0.009");
  check_true(!nc8.ok && nc8.reason.find("gauge_daytime_shadow_floor_overglow") != std::string::npos,
             "NC8: max(lit, 0.10) gauge shadow floor must fail");

  // Negative Control 9 (Slice 5): transparent->kGlass before cockpit_z_gauge_emissive_alpha -> must fail.
  const auto nc9 = verify_slice5_contracts(
      "H_DIFF_FLIPBOOK_NOLIGHT_MASKED_1 wmat.c0.z vec3 led_rgb", "time_gain_sec", "time_gain_sec", "ok", "ok",
      "apply_showroom_mirror_camera", "diffuseapendages01.xds", "hands_tex_mem grip_bias hands_tex_set used_hands_skin",
      "if (transparent) return MaterialClass::kGlass;\ncockpit_z_gauge_emissive_alpha",
      "cockpit_z_gauge_emissive_alpha", "cockpit_solid");
  check_true(!nc9.ok && nc9.reason.find("gauge_classify_after_transparent") != std::string::npos,
             "NC9: transparent->kGlass before cockpit_z_gauge_emissive_alpha must fail");

  // Negative Control 10 (Gap 1): binding hands_tex_set unconditionally on cockpit_camera_active_ -> must fail.
  const auto nc10 =
      verify_slice5_contracts("H_DIFF_FLIPBOOK_NOLIGHT_MASKED_1 wmat.c0.z vec3 led_rgb", "time_gain_sec",
                              "time_gain_sec", "ok", "ok", "apply_showroom_mirror_camera", "diffuseapendages01.xds",
                              "hands_tex_mem grip_bias (cockpit_camera_active_ && race_var && race_var->hands_tex_set)",
                              "cockpit_z_gauge_emissive_alpha", "cockpit_z_gauge_emissive_alpha", "cockpit_solid");
  check_true(!nc10.ok && nc10.reason.find("cockpit_driver_body_uv_texture_mismatch") != std::string::npos,
             "NC10: binding diffuseApendages01 onto Driver01.skinbin in cockpit view must fail");
}

}  // namespace

int main() {
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  std::string showroom_src, world_src, env_src, post_src, cmake_src, cockpit_src;
  check_true(read_text(root / "apps/carview/shaders/showroom_frag.glsl", showroom_src), "read showroom_frag.glsl");
  check_true(read_text(root / "apps/carview/shaders/world_frag.glsl", world_src), "read world_frag.glsl");
  check_true(read_text(root / "apps/carview/showroom_env.cpp", env_src), "read showroom_env.cpp");
  check_true(read_text(root / "apps/carview/shaders/post.frag", post_src), "read post.frag");
  check_true(read_text(root / "cmake/ShiftShaders.cmake", cmake_src), "read ShiftShaders.cmake");

  const bool has_cockpit_mod =
      read_text(root / "apps/carview/shaders/car_families/car_cockpit_family.glsl", cockpit_src);
  const std::string& active_cockpit = has_cockpit_mod ? cockpit_src : showroom_src;

  const auto r1 = verify_gauge_contract(active_cockpit);
  check_true(r1.ok, r1.reason.c_str());

  const auto r2 = verify_interior_lighting_contract(active_cockpit);
  check_true(r2.ok, r2.reason.c_str());

  const auto r3 = verify_mirror_contract(active_cockpit, env_src, post_src);
  check_true(r3.ok, r3.reason.c_str());

  const auto r4 = verify_shader_family_split(root, showroom_src, world_src, cmake_src);
  check_true(r4.ok, r4.reason.c_str());

  std::string tr_src, auth_src, sky_draw_src, scene_host_src, mirror_hdr_src, rival_drv_src, actors_src, bake_src,
      lamps_src, car_state_src, car_mat_src;
  (void)read_text(root / "apps/carview/shaders/world_families/world_terrain_road_family.glsl", tr_src);
  (void)read_text(root / "libs/forzatech_render/src/forzatech_auth_lighting.cpp", auth_src);
  (void)read_text(root / "apps/carview/render/showroom_sky_draw.cpp", sky_draw_src);
  (void)read_text(root / "apps/carview/render/scene_host.cpp", scene_host_src);
  (void)read_text(root / "apps/carview/render/showroom_mirror_override.h", mirror_hdr_src);
  (void)read_text(root / "apps/carview/render/showroom_rival_drivers.h", rival_drv_src);
  (void)read_text(root / "apps/carview/showroom_actors.cpp", actors_src);
  (void)read_text(root / "libs/cars/src/bake.cpp", bake_src);
  (void)read_text(root / "libs/drive/src/lamps.cpp", lamps_src);
  (void)read_text(root / "apps/carview/showroom_car_state.cpp", car_state_src);
  (void)read_text(root / "apps/carview/showroom_car_material.cpp", car_mat_src);
  const auto r5 =
      verify_slice5_contracts(tr_src, auth_src, sky_draw_src, scene_host_src, env_src, mirror_hdr_src, rival_drv_src,
                              actors_src, bake_src, lamps_src, car_state_src + "\n" + car_mat_src);
  check_true(r5.ok, r5.reason.c_str());

  run_negative_controls(root);

  if (g_failures == 0) {
    std::printf("cockpit_shader_family_tests: ALL PASSED\n");
  }
  return g_failures == 0 ? 0 : 1;
}
