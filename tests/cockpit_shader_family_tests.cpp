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

// Contract 1b: Digital gauge (submat == 16u) split between FM3 shaders_v11 (DigitalGaugeScale=0.70, unshadowed)
// and FH1/FH2 shaders_v16 (DigitalGaugeScale=0.09, MinShadowValue=0.95).
CockpitContractResult verify_digital_gauge_submat16_contract(const std::string& cockpit_src,
                                                             const std::string& showroom_src) {
  const size_t pos = cockpit_src.find("submat == 16u");
  if (pos == std::string::npos) {
    return {false, "digital_gauge_submat16: missing submat == 16u branch in car_cockpit_family.glsl"};
  }
  const std::string block = cockpit_src.substr(pos, 720u);
  if (block.find("frame.fog_params.w < -0.5") == std::string::npos) {
    return {false, "digital_gauge_submat16: missing shaders_v11 FM3 sentinel (frame.fog_params.w < -0.5)"};
  }
  if (block.find("0.70") == std::string::npos) {
    return {false, "digital_gauge_submat16: missing FM3 Normal.xml DigitalGaugeScale 0.70"};
  }
  if (block.find("0.09") == std::string::npos) {
    return {false, "digital_gauge_submat16: missing FH1/FH2 Normal.xml DigitalGaugeScale 0.09"};
  }
  if (block.find("s.emissive = dig_tex * 0.09;") != std::string::npos) {
    return {false, "digital_gauge_submat16: unconditional 0.09 crush overrides FM3 DigitalGaugeScale 0.70"};
  }
  const size_t em_pos = showroom_src.find("submat == 16u");
  if (em_pos == std::string::npos) {
    return {false, "digital_gauge_submat16: missing submat == 16u emissive line in showroom_frag.glsl"};
  }
  const std::string em_line = showroom_src.substr(em_pos, 180u);
  if (em_line.find("frame.fog_params.w < -0.5") == std::string::npos && em_line.find("is_v11") == std::string::npos) {
    return {false, "digital_gauge_submat16: showroom_frag.glsl must not apply v16 MinShadowValue 0.95 to FM3 v11"};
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
  if (src.find("is_v11_cp ? 1.0") == std::string::npos) {
    return {false, "fm3_cockpit_prt_vis (#776): FM3 shaders_v11 must bypass FH1 prt_vis (0.637x) darkening"};
  }
  if (src.find("submat == 33u") == std::string::npos || src.find("1.50") == std::string::npos) {
    return {false,
            "fm3_cockpit_plastic_minshadow (#776): FM3 cockpit_plastic missing retail Normal.xml MinShadowValue 1.50"};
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

  // Negative Control 11 (FM3 submat 16): Unconditional FH1 0.09 crush on FM3 digital gauge -> must fail.
  const auto nc11 = verify_digital_gauge_submat16_contract(
      "else if (kAllowFullSpecial && submat == 16u) { s.emissive = dig_tex * 0.09; }",
      "vec3 cp_em = (klass == kGauge && submat == 16u && !(frame.fog_params.w < -0.5)) ? s.emissive * 0.95 : "
      "s.emissive;");
  check_true(!nc11.ok && nc11.reason.find("digital_gauge_submat16") != std::string::npos,
             "NC11: unconditional 0.09 digital gauge crush without FM3 0.70 must fail");

  // Negative Control 12 (FM3 submat 16): Dropping FH1/FH2 0.09 scale -> must fail.
  const auto nc12 = verify_digital_gauge_submat16_contract(
      "else if (kAllowFullSpecial && submat == 16u) { bool is_v11 = (frame.fog_params.w < -0.5); s.emissive = dig_tex "
      "* 0.70; }",
      "vec3 cp_em = (klass == kGauge && submat == 16u && !(frame.fog_params.w < -0.5)) ? s.emissive * 0.95 : "
      "s.emissive;");
  check_true(!nc12.ok && nc12.reason.find("0.09") != std::string::npos,
             "NC12: dropping FH1/FH2 DigitalGaugeScale 0.09 must fail");

  // Negative Control 13 (FM3 submat 16): Applying v16 0.95 shadow floor unconditionally in showroom_frag -> must fail.
  const auto nc13 = verify_digital_gauge_submat16_contract(
      "else if (kAllowFullSpecial && submat == 16u) { bool is_v11 = (frame.fog_params.w < -0.5); s.emissive = dig_tex "
      "* (is_v11 ? 0.70 : 0.09); }",
      "vec3 cp_em = (klass == kGauge && submat == 16u) ? (s.emissive * mix(0.95, 1.0, lit)) : s.emissive;");
  check_true(!nc13.ok && nc13.reason.find("MinShadowValue") != std::string::npos,
             "NC13: unconditional v16 MinShadowValue 0.95 on FM3 submat 16 must fail");

  // Negative Control 14 (FM3 #776): Dropping FM3 prt_vis bypass or cockpit_plastic MinShadowValue=1.50 -> must fail.
  const auto nc14 = verify_interior_lighting_contract(
      "float a=4.0; float b=2.5; float c=0.047; float d=0.02; float prt_vis = mix(0.16, 0.92, prt_l0);");
  check_true(!nc14.ok && nc14.reason.find("fm3_cockpit_prt_vis") != std::string::npos,
             "NC14: dropping FM3 shaders_v11 prt_vis=1.0 bypass must fail");
  const auto nc15 = verify_interior_lighting_contract(
      "float a=4.0; float b=2.5; float c=0.047; float d=0.02; float prt_vis = is_v11_cp ? 1.0 : 0.5;");
  check_true(!nc15.ok && nc15.reason.find("fm3_cockpit_plastic_minshadow") != std::string::npos,
             "NC15: dropping FM3 cockpit_plastic submat 33 MinShadowValue=1.50 must fail");
}

void verify_pass_c_needle_vent_grille_contracts(const std::string& car_state_src, const std::string& cockpit_src,
                                                const std::string& rim_src, const std::string& showroom_src) {
  // Pass C2 (#930): Opaque needle hubs inside tach_min/speed_min must NOT be hijacked to submat 15 (GaugeEmissiveScale=5).
  check_true(car_state_src.find("(d.cockpit_role >= 1 && klass == MaterialClass::kGauge)") != std::string::npos &&
                 car_state_src.find("d.cockpit_role >= 1 || technique == \"gauge_needle\"") == std::string::npos,
             "Pass C2: needle hub submeshes require kGauge (non-kGauge hubs keep retail dark interior material)");

  // Pass C3a (#928): Retail FH1/FH2 Normal.xml <cockpit_metal> (95.0/8.5, 0.75/0.25, MinSpec=0.10, CubeScale=0.04)
  // & <cockpit_chrome> zero invented sun specular highlight.
  check_true(cockpit_src.find("0.10 * aa_damp") != std::string::npos &&
                 cockpit_src.find("is_v11_cp ? 40.0 : 95.0") != std::string::npos &&
                 cockpit_src.find("is_v11_cp ? 5.0 : 8.5") != std::string::npos &&
                 cockpit_src.find("* 0.75 + float(safe_spec_pow(rdotl_bump, m2)) * 0.25") != std::string::npos,
             "Pass C3a: cockpit_metal uses retail FH1/FH2 Normal.xml (95/8.5, 0.75/0.25, MinCockpitSpecular=0.10)");
  check_true(showroom_src.find("submat == 5u && !(frame.fog_params.w < -0.5)) ? 0.04 : 0.0") != std::string::npos &&
                 showroom_src.find("(klass == kChrome && submat == 24u && !in_cockpit_interior)") == std::string::npos,
             "Pass C3a: cockpit_metal uses CubeScale=0.04 and cockpit_chrome has zero invented sun specular highlight");

  // Pass C3b (#928): Retail shaders_v16::grille1_alpha/p0 ([424] PS) pure diffuse (GrilleColor=0.80, zero env/spec).
  check_true(rim_src.find("s.base *= 0.80;") != std::string::npos &&
                 showroom_src.find("if ((flags & kFlagGrille) != 0u) { env_gain = 0.0; }") != std::string::npos &&
                 showroom_src.find("((klass == kChrome && submat == 24u) || (flags & kFlagGrille) != 0u)") !=
                     std::string::npos,
             "Pass C3b: grille1/grille1_alpha uses retail GrilleColor=0.80 pure diffuse with zero cubemap/specular");
}

CockpitContractResult verify_pass_d_contracts(const std::string& car_state_src, const std::string& cockpit_src,
                                              const std::string& paint_src, const std::string& rim_src,
                                              const std::string& showroom_src, const std::string& vfs_bake_src,
                                              const std::string& bake_asm_src) {
  if (car_state_src.find("if (technique == \"badge\") flags |= kFlagCutout;") == std::string::npos) {
    return {false, "cockpit_badge_cutout: cockpit badge reclassified to kInterior missing kFlagCutout"};
  }
  if (cockpit_src.find("if (!is_v11_cp && klass == kChrome && submat == 24u)") == std::string::npos ||
      showroom_src.find("std_env = min(std_env, vec3(1.0))") == std::string::npos ||
      showroom_src.find("? max(lit, 0.20) : occ_refl") == std::string::npos) {
    return {false, "cockpit_chrome_unorm_env: missing retail shaders_v16 UNORM [0,1] cubemap clamp or 0.02 ambient"};
  }
  if (paint_src.find("raw_coat_env = min(raw_coat_env, vec3(1.0));") == std::string::npos) {
    return {false, "carbon_unorm_env: carbon_fiber missing retail Xenos UNORM [0,1] cubemap clamp"};
  }
  if (showroom_src.find("(submat == 27u || (submat == 28u && !car_is_fm3))") == std::string::npos ||
      showroom_src.find("0.5908 + 0.5112 * dot(s.n, key)") == std::string::npos ||
      rim_src.find("m_env = min(m_env, vec3(1.0))") == std::string::npos) {
    return {false, "misc_plastic2_l1_sh: misc/plastic2 missing retail L1 SH directional + MinShadowValue=0.10"};
  }
  if (vfs_bake_src.find("caranimationevents.xml") == std::string::npos ||
      bake_asm_src.find("paint->has_rear_wing_anim") == std::string::npos) {
    return {false, "rear_wing_anim_wire: showroom_bake_assembly still hardcodes has_rear_wing_anim=false"};
  }
  return {true, {}};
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

  const auto r1b = verify_digital_gauge_submat16_contract(active_cockpit, showroom_src);
  check_true(r1b.ok, r1b.reason.c_str());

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

  std::string rim_src, paint_src, vfs_bake_src, bake_asm_src;
  check_true(read_text(root / "apps/carview/shaders/car_families/car_rim_tyre_family.glsl", rim_src),
             "read car_rim_tyre_family.glsl");
  check_true(read_text(root / "apps/carview/shaders/car_families/car_paint_family.glsl", paint_src),
             "read car_paint_family.glsl");
  check_true(read_text(root / "apps/carview/titles/shared/vfs_carbin_bake.cpp", vfs_bake_src),
             "read vfs_carbin_bake.cpp");
  check_true(read_text(root / "apps/carview/render/showroom_bake_assembly.cpp", bake_asm_src),
             "read showroom_bake_assembly.cpp");
  verify_pass_c_needle_vent_grille_contracts(car_state_src, active_cockpit, rim_src, showroom_src);
  const auto r_d = verify_pass_d_contracts(car_state_src, active_cockpit, paint_src, rim_src, showroom_src,
                                           vfs_bake_src, bake_asm_src);
  check_true(r_d.ok, r_d.reason.c_str());
  // Negative controls for Pass D1/D2: dropping cockpit badge cutout or carbon UNORM clamp must fail loudly.
  const auto nc_d1 = verify_pass_d_contracts("if (is_cockpit_badge_or_refl) { klass = kInterior; }", active_cockpit,
                                             paint_src, rim_src, showroom_src, vfs_bake_src, bake_asm_src);
  check_true(!nc_d1.ok && nc_d1.reason.find("cockpit_badge_cutout") != std::string::npos,
             "NC-D1: dropping kFlagCutout on cockpit badge must fail");
  const auto nc_d2 = verify_pass_d_contracts(car_state_src, active_cockpit, "vec3 coat_refl = env(r_coat, 0.2);",
                                             rim_src, showroom_src, vfs_bake_src, bake_asm_src);
  check_true(!nc_d2.ok && nc_d2.reason.find("carbon_unorm_env") != std::string::npos,
             "NC-D2: dropping UNORM cubemap clamp on carbon_fiber must fail");

  run_negative_controls(root);

  if (g_failures == 0) {
    std::printf("cockpit_shader_family_tests: ALL PASSED\n");
  }
  return g_failures == 0 ? 0 : 1;
}
