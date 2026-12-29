// FH2-R3b/R5b 100%-RE vertical slice structural + shader contract tests and negative controls:
//   1. Cockpit DriverHands pose (rim AABB center, 9:30/2:30 grip_bias) & retail DriverHands/DiffNormSpec
//      SH ambient/directional lighting (no dark-reddish crushed hemi_amb * 0.23).
//   2. Retail DriverHands/Wristband.fxobj textured wristbandDiffuse1..7.xds classification & binding
//      (retiring untextured world_white_set_ neon-yellow plastic band).
//   3. AUD_R8Plus_13 center nav screen (<cockpit_reflector> submat 31) blurredCubemapSampler LOD
//      (matching retail Cars/reflector.fxobj without sharp mip-0 dark roof/tree reflection).
//   4. tod_night headlight_beam_dip.xds sRGB (_AS_16_16_16_16 gamma) upload & 2-sided sky-matched
//      Festival searchlight cones (Anim_ANIM_MainStage_Lasers0).
//   5. burst_parked / burst_drive foliage firefly elimination: true MSAA A2C coverage (no hard
//      t.a < 0.42 binary kill before A2C on kWorldPassMode==2) & kWmfTreeLeafFlutter bit-18 gate.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "cars/bake.h"
#include "pass_f_hands_gloves_r8_checks.h"
#include "render/showroom_driver_variants.h"
#include "render/showroom_rival_drivers.h"
#include "render/world_markers_overlay.h"
#include "shift/core/io_utils.h"

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

std::filesystem::path repo_root() {
  return std::filesystem::path(SHIFT_SOURCE_DIR);
}

std::string read_repo_file(const char* rel) {
  std::string out;
  if (!shift::core::read_text_file(repo_root() / rel, out)) {
    std::fprintf(stderr, "FAIL: could not read %s\n", rel);
    ++g_failures;
  }
  return out;
}

bool audit_cockpit_driver_contracts(const std::string& actors_src, const std::string& wtr_src) {
  const bool has_textured_wb = actors_src.find("select_driver_wristband_tex_set") != std::string::npos &&
                               actors_src.find("wristband_tex_mem") != std::string::npos;
  const bool has_raised_grip = actors_src.find("p.cockpit_only ? 0.24f") != std::string::npos &&
                               actors_src.find("resolve_driver_wheel_hand_lift(") != std::string::npos &&
                               actors_src.find("apply_driver_hand_offsets(") != std::string::npos;
  const bool has_sh_driver_lit = wtr_src.find("frame.sh_l1_r.x") != std::string::npos &&
                                 wtr_src.find("0.23 * mix(1.0, 0.45, night_amb_w)") != std::string::npos &&
                                 wtr_src.find("sun_col * (0.10 * drv_sh)") != std::string::npos &&
                                 wtr_src.find("4.0 * 0.23") == std::string::npos &&
                                 wtr_src.find("2.5 * 0.10") == std::string::npos &&
                                 wtr_src.find("hemi_amb * 0.23") == std::string::npos;
  return has_textured_wb && has_raised_grip && has_sh_driver_lit;
}

bool audit_r8_nav_reflector_contract(const std::string& sr_frag_src) {
  const bool has_blurred_lod = sr_frag_src.find("submat == 31u") != std::string::npos &&
                               sr_frag_src.find("is_cp_refl ? 4.5") != std::string::npos;
  const bool has_retail_fresnel_lerp =
      sr_frag_src.find("(0.3086 + (1.0 - 0.3086) * omv_std5) * 0.20") != std::string::npos &&
      sr_frag_src.find("is_cp_refl ? (mix(cp_lit, reflection, fresnel) + cp_em)") != std::string::npos;
  return has_blurred_lod && has_retail_fresnel_lerp;
}

bool audit_tod_night_lights_contract(const std::string& lights_src, const std::string& wtr_src) {
  const bool has_xds_gamma_srgb = lights_src.find("xr.header.gamma") != std::string::npos &&
                                  lights_src.find("upload_texture(&tex, false, full_cookie") == std::string::npos;
  const bool has_twosided_beam = wtr_src.find("abs(dot(n_geom, sun))") != std::string::npos &&
                                 wtr_src.find("sqrt(max(sky_col") != std::string::npos &&
                                 wtr_src.find("vec3(0.32) + add_alpha * beam_sqrt") == std::string::npos;
  return has_xds_gamma_srgb && has_twosided_beam;
}

bool audit_foliage_firefly_contract(const std::string& wf_src, const std::string& wtr_src, const std::string& wv_src) {
  const bool has_smooth_early_a2c =
      wf_src.find("clamp(max(fwidth(early_cutout_t.a), 1e-4), 0.12, 0.35)") != std::string::npos &&
      wf_src.find("(kWorldPassMode != 2 || kMobileFast)") != std::string::npos;
  const bool has_smooth_main_a2c = wtr_src.find("clamp(max(fwidth(t.a), 1e-4), 0.12, 0.35)") != std::string::npos &&
                                   wtr_src.find("(kWorldPassMode != 2 || kMobileFast)") != std::string::npos;
  const bool has_flutter_bit18 = wv_src.find("(wmf_v & (1u << 18)) != 0u") != std::string::npos &&
                                 wv_src.find("smoothstep(12.0, 24.0") != std::string::npos;
  return has_smooth_early_a2c && has_smooth_main_a2c && has_flutter_bit18;
}

void test_wristband_classification_and_tier_selection() {
  carview::rival_drivers::DriverZipMembers dm{};
  carview::rival_drivers::classify_driver_zip_member(dm, "driverwristband_d.xds", "DriverWristBand_D.xds");
  carview::rival_drivers::classify_driver_zip_member(dm, "wristbanddiffuse1.xds", "Textures/wristbandDiffuse1.xds");
  carview::rival_drivers::classify_driver_zip_member(dm, "wristbanddiffuse4.xds", "Textures/wristbandDiffuse4.xds");
  carview::rival_drivers::classify_driver_zip_member(dm, "wristbanddiffuse0.xds", "Textures/wristbandDiffuse0.xds");

  expect(dm.wristband_tex_mem[0] == "DriverWristBand_D.xds",
         "R3b: DriverWristBand_D.xds classified into wristband fallback slot 0");
  expect(dm.wristband_tex_mem[1] == "Textures/wristbandDiffuse1.xds",
         "R3b: wristbandDiffuse1.xds classified into tier slot 1");
  expect(dm.wristband_tex_mem[4] == "Textures/wristbandDiffuse4.xds",
         "R3b: wristbandDiffuse4.xds classified into tier slot 4");

  carview::DriverRaceVariant rv{};
  const auto fake_s0 = reinterpret_cast<VkDescriptorSet>(uintptr_t(0x100));
  const auto fake_s1 = reinterpret_cast<VkDescriptorSet>(uintptr_t(0x101));
  const auto fake_s4 = reinterpret_cast<VkDescriptorSet>(uintptr_t(0x104));
  rv.wristband_tex_set[0] = fake_s0;
  rv.wristband_tex_set[1] = fake_s1;
  rv.wristband_tex_set[4] = fake_s4;
  expect(carview::select_driver_wristband_tex_set(&rv, 0u) == fake_s1,
         "R3b: wristband_tier 0 selects retail wristbandDiffuse1.xds (never blank tier 0)");
  expect(carview::select_driver_wristband_tex_set(&rv, 4u) == fake_s4,
         "R3b: wristband_tier 4 selects wristbandDiffuse4.xds");
  expect(carview::select_driver_wristband_tex_set(&rv, 6u) == fake_s1,
         "R3b: unloaded tier falls back cleanly to wristbandDiffuse1.xds");
  rv.wristband_tex_set[1] = VK_NULL_HANDLE;
  expect(carview::select_driver_wristband_tex_set(&rv, 0u) == fake_s0,
         "R3b: missing wristbandDiffuse1 falls back to DriverWristBand_D.xds");
  expect(carview::select_driver_wristband_tex_set(nullptr, 1u) == VK_NULL_HANDLE,
         "NC-R3b-1: null DriverRaceVariant returns VK_NULL_HANDLE cleanly");
}

void test_steering_wheel_rig_aabb_center() {
  // Construct an asymmetric steering wheel like AUD_R8Plus_13:
  // circular rim centered at (-0.359, 0.634, -0.380) radius 0.17m + dense lower spoke/hub cluster
  // pulled 6 cm down and 4 cm back (which drags naive vertex-mean down by ~2.5 cm).
  std::vector<cars::bake::Vertex> pool;
  constexpr float kCx = -0.359f, kCy = 0.634f, kCz = -0.380f, kR = 0.170f;
  for (int i = 0; i < 64; ++i) {
    const float a = float(i) * (6.2831853f / 64.0f);
    cars::bake::Vertex v{};
    v.position = {kCx + kR * std::cos(a), kCy + kR * std::sin(a), kCz};
    pool.push_back(v);
  }
  for (int i = 0; i < 120; ++i) {
    cars::bake::Vertex v{};
    v.position = {kCx + (float(i % 7) - 3.0f) * 0.01f, kCy - 0.07f, kCz + 0.04f};
    pool.push_back(v);
  }
  std::array<float, 3> pivot{}, axis{};
  float radius = 0.0f;
  bool valid = false;
  carview::compute_steering_wheel_pivot_and_axis(pool, pivot, axis, radius, valid);
  expect(valid, "R3b: compute_steering_wheel_pivot_and_axis succeeds on asymmetric wheel");
  expect(std::fabs(pivot[1] - kCy) < 0.003f,
         "R3c: wheel pivot Y matches geometric rim AABB center (not pulled down by dense lower hub)");
  expect(std::fabs(pivot[2] - kCz) < 0.005f,
         "R3c: wheel pivot Z locks onto outer rim plane (not pulled forward/rearward by hub/spokes)");
  expect(radius >= 0.155f && radius <= 0.175f,
         "R3c: extracted rim radius (~0.95*max_r) keeps hands gripping outer rim clear of spokes");
}

void test_sumo_marker_scale_and_night_color_with_negative_controls() {
  // 1. Night ambient luma must follow retail 1.4*dot(c221.bgr, (0.114,0.299,0.587)) without a fake 0.35 floor,
  //    and noon must stay <= 0.85 so Festival Hub magenta c1=(0.898,0.200,0.4156) never red-clips into pastel pink.
  const float night_luma = carview::sumo_marker_ambient_luma_scale({0.05f, 0.05f, 0.06f});
  const float noon_luma = carview::sumo_marker_ambient_luma_scale({0.95f, 0.95f, 0.95f});
  expect(night_luma >= 0.05f && night_luma <= 0.12f,
         "R2b: Sumo_Marker night ambient luma drops to ~0.07 (no fake 0.35 white-bloom floor)");
  expect(noon_luma >= 0.70f && noon_luma <= 0.85f,
         "R2b: Sumo_Marker noon ambient luma stays <= 0.85 (no red-clipping pastel washout)");

  // 2. Festival Hub (H) pin at retail 108.46m keeps exact stem height (42m) while shrinking diameter to ~4.7m (~33px).
  carview::WorldMarkerGpuPose hub{};
  hub.pos = {108.46, 67.83, 0.0};
  hub.kind = 1u;
  hub.stem_height_m = 42.0f;
  hub.is_active = 1u;
  std::vector<carview::WorldVertex> night_verts;
  const std::array<carview::WorldMarkerGpuPose, 1> list{hub};
  carview::append_world_marker_pins(list, {0.05f, 0.05f, 0.06f}, 0.0, 0.0, {0.0f, 68.0f, 0.0f}, night_verts);
  expect(!night_verts.empty(), "R2b: append_world_marker_pins emits Hub pin geometry");
  float min_z = 1e9f, max_z = -1e9f, max_y = -1e9f;
  uint8_t max_r = 0u, max_g = 0u, max_b = 0u;
  for (const auto& v : night_verts) {
    if (v.position[1] > 67.83f + 35.0f) {
      min_z = std::min(min_z, v.position[2]);
      max_z = std::max(max_z, v.position[2]);
      max_y = std::max(max_y, v.position[1]);
      if (v.colour[0] > v.colour[1] + 20u) {  // pink disc vertices
        max_r = std::max(max_r, v.colour[0]);
        max_g = std::max(max_g, v.colour[1]);
        max_b = std::max(max_b, v.colour[2]);
      }
    }
  }
  const float diam_m = max_z - min_z;
  expect(diam_m >= 3.5f && diam_m <= 5.2f,
         "R2b: Hub (H) pin head diameter is ~4.7m (~33px at 105m, not old 8.7m / 60px)");
  expect(max_y >= 67.83f + 43.5f && max_y <= 67.83f + 45.2f,
         "R2b: Hub (H) pin top Y preserves exact 42m stem height alignment");
  expect(max_r > 40u && max_r < 115u && max_g < 55u && max_b < 80u,
         "R2b: Night Hub (H) pin stays dark muted red-pink (never blown-out pastel [249,174,223])");

  // 3. Retail Sumo_Marker VS (07800d79da19) scales entire local mesh (including stem height) by saturate(0.0002 * dist).
  //    At close range (35m), a ref 27.7m pin must shrink proportionally (~8.94m stem, top Y < ground + 13m), NOT float at 27.7m!
  expect(std::fabs(carview::sumo_marker_scaled_stem_height(27.7f, 108.46f) - 27.7f) < 1e-3f,
         "Sumo_Marker: sumo_marker_scaled_stem_height preserves exact ref stem at 108.46m");
  expect(std::fabs(carview::sumo_marker_scaled_stem_height(27.7f, 35.0f) - 8.9388f) < 0.05f,
         "Sumo_Marker: sumo_marker_scaled_stem_height scales 27.7m ref to ~8.94m at 35m");
  expect(carview::sumo_marker_scaled_stem_height(27.7f, 18.0f) == 0.0f,
         "NC-SumoMarker: sumo_marker_scaled_stem_height returns 0 when culled <= 19m");
  expect(std::fabs(carview::sumo_marker_scaled_head_radius(1u, 108.46f) - carview::kSumoMarkerHubRefRadiusM) < 1e-3f,
         "Sumo_Marker: sumo_marker_scaled_head_radius preserves exact Hub ref radius at 108.46m");
  expect(std::fabs(carview::sumo_marker_scaled_head_radius(1u, 35.0f) - 0.7076f) < 0.02f,
         "Sumo_Marker: sumo_marker_scaled_head_radius shrinks Hub radius proportionally at 35m (~0.71m)");
  expect(carview::sumo_marker_scaled_head_radius(1u, 18.0f) == 0.0f,
         "NC-SumoMarker: sumo_marker_scaled_head_radius returns 0 when culled <= 19m");
  carview::WorldMarkerGpuPose near_pin{};
  near_pin.pos = {35.0, 67.83, 0.0};
  near_pin.kind = 1u;
  near_pin.stem_height_m = 42.0f;
  near_pin.is_active = 1u;
  std::vector<carview::WorldVertex> near_verts;
  const std::array<carview::WorldMarkerGpuPose, 1> near_list{near_pin};
  carview::append_world_marker_pins(near_list, {0.6f, 0.6f, 0.6f}, 0.0, 0.0, {0.0f, 68.0f, 0.0f}, near_verts);
  expect(!near_verts.empty(), "Sumo_Marker: 35m pin emits scaled geometry");
  float near_max_y = -1e9f, near_min_z = 1e9f, near_max_z = -1e9f;
  for (const auto& v : near_verts) {
    near_max_y = std::max(near_max_y, v.position[1]);
    if (v.position[1] > 67.83f + 10.0f) {
      near_min_z = std::min(near_min_z, v.position[2]);
      near_max_z = std::max(near_max_z, v.position[2]);
    }
  }
  const float near_diam_m = near_max_z - near_min_z;
  expect(near_max_y >= 67.83f + 13.0f && near_max_y <= 67.83f + 16.0f,
         "Sumo_Marker: 35m Hub pin scales stem proportionally (~13.55m, not unscaled 42m)");
  expect(near_diam_m >= 1.2f && near_diam_m <= 1.75f,
         "Sumo_Marker: 35m Hub pin head diameter scales by dscale/kRefScale (~1.53m, not unscaled 4.3m balloon)");

  // Negative control: dist=200m grows proportionally above 108.46m ref; dist=18.5m culls cleanly to 0 verts.
  carview::WorldMarkerGpuPose far_pin = near_pin;
  far_pin.pos = {200.0, 67.83, 0.0};
  std::vector<carview::WorldVertex> far_verts;
  const std::array<carview::WorldMarkerGpuPose, 1> far_list{far_pin};
  carview::append_world_marker_pins(far_list, {0.6f, 0.6f, 0.6f}, 0.0, 0.0, {0.0f, 68.0f, 0.0f}, far_verts);
  float far_max_y = -1e9f;
  for (const auto& v : far_verts) far_max_y = std::max(far_max_y, v.position[1]);
  expect(far_max_y > near_max_y + 30.0f, "NC-SumoMarker: 200m pin stem scales proportionally taller than 35m pin");
  carview::WorldMarkerGpuPose cull_pin = near_pin;
  cull_pin.pos = {18.5, 67.83, 0.0};
  std::vector<carview::WorldVertex> cull_verts;
  const std::array<carview::WorldMarkerGpuPose, 1> cull_list{cull_pin};
  carview::append_world_marker_pins(cull_list, {0.6f, 0.6f, 0.6f}, 0.0, 0.0, {0.0f, 68.0f, 0.0f}, cull_verts);
  expect(cull_verts.empty(), "NC-SumoMarker: dist <= 19m still culls cleanly");
}

bool audit_fh2_normal_xml_trim_contracts(const std::string& rim_glsl, const std::string& sr_frag,
                                         const std::string& car_state) {
  const size_t p18 = rim_glsl.find("submat == 18u");
  const std::string b18 = p18 != std::string::npos ? rim_glsl.substr(p18, 1300) : "";
  const bool black_ok = b18.find("vec3(0.20)") != std::string::npos && b18.find("s.gloss = 0.0;") != std::string::npos;

  const size_t p28 = rim_glsl.find("submat == 28u");
  const std::string b28 = p28 != std::string::npos ? rim_glsl.substr(p28, 1100) : "";
  const bool plastic2_no_crush = !b28.empty() && b28.find("mix(vec3(0.0), t0.rgb, t0.a)") == std::string::npos &&
                                 b28.find("draw.tint.r < 0.99") != std::string::npos &&
                                 b28.find("0.75") != std::string::npos;
  const bool plastic2_spec = rim_glsl.find("eval_car_plastic2_shading") != std::string::npos &&
                             rim_glsl.find("dot(s.r, key)") != std::string::npos &&
                             rim_glsl.find("spec_aa_power(8.0") != std::string::npos &&
                             sr_frag.find("eval_car_plastic2_shading") != std::string::npos;

  const bool exhaust_ext = car_state.find("part_name_l.rfind(\"exhaust\", 0) == 0") != std::string::npos;
  const size_t p24 = rim_glsl.find("submat == 24u");
  const std::string bchr = p24 != std::string::npos ? rim_glsl.substr(p24, 720) : "";
  const bool chrome_ok = bchr.find("s.metal = 1.0;") != std::string::npos && bchr.find("0.80") != std::string::npos;

  const bool emblem_fh2 =
      sr_frag.find("frame.fog_params.w < -0.5 && klass == kOpaque && submat == 26u") == std::string::npos &&
      sr_frag.find("klass == kOpaque && submat == 26u") != std::string::npos;
  const bool carbon_ok = sr_frag.find("mix(vec3(0.015), vec3(0.050), cf_weave)") == std::string::npos &&
                         sr_frag.find("mix(vec3(0.050), vec3(0.100), cf_weave)") == std::string::npos &&
                         sr_frag.find("mix(vec3(0.0014), vec3(0.0063), cf_weave)") != std::string::npos &&
                         sr_frag.find("mix(vec3(0.0001), vec3(0.0063), cf_weave)") != std::string::npos;
  return black_ok && plastic2_no_crush && plastic2_spec && exhaust_ext && chrome_ok && emblem_fh2 && carbon_ok;
}

bool audit_fh2_5tap_mblur_and_shadow_contracts(const std::string& post_frag, const std::string& post_cpp,
                                               const std::string& ctx_cpp, const std::string& shadows_cpp) {
  const size_t p5 = post_frag.find("mcguire_taps == 5");
  const size_t p_end = (p5 != std::string::npos) ? post_frag.find("} else if ((oflags & 64u)", p5) : std::string::npos;
  const std::string b5 =
      (p5 != std::string::npos && p_end != std::string::npos) ? post_frag.substr(p5, p_end - p5) : "";
  const bool has_5tap_rolloff =
      b5.find("0.83770") != std::string::npos && b5.find("16.66667") != std::string::npos &&
      b5.find("x2 * x2") != std::string::npos && b5.find("0.25 * amount_scale") != std::string::npos &&
      b5.find("mv_c.rg * 2.0") != std::string::npos &&
      b5.find("tap_t[5] = float[5](-0.50 + j1, -0.25 + j2, 0.0 + j0, 0.25 + j1, 0.50 + j1)") != std::string::npos &&
      b5.find("depth_edge") != std::string::npos;
  const bool has_5tap_protect_and_clamp =
      b5.find("center_fg ? vec2(0.0)") != std::string::npos && b5.find("tap_is_player") != std::string::npos &&
      b5.find("tap_dist < protect_m") != std::string::npos &&
      b5.find("length(mv_c.rg) < 0.0025") == std::string::npos && b5.find("min(v_scaled, 0.10)") != std::string::npos &&
      b5.find("max_full_uv = 0.025 * amount_scale") != std::string::npos &&
      b5.find("vec2(-0.025), vec2(0.025)") == std::string::npos &&
      b5.find("opt.mblur.z * 2.0, 0.0, 2.0") == std::string::npos;
  const bool no_tile_or_pow_in_5tap =
      !b5.empty() && b5.find("mblur_neighbor_tex") == std::string::npos && b5.find("pow(") == std::string::npos;
  const bool keeps_fh1_mcguire = post_frag.find("mcguire_taps >= 7") != std::string::npos &&
                                 post_frag.find("mblur_neighbor_tex") != std::string::npos;
  const bool wired_fh2_only = post_cpp.find("motion_blur_per_pixel_5tap") != std::string::npos &&
                              ctx_cpp.find("ps.motion_blur_per_pixel_5tap = (game_id == \"fh2\")") != std::string::npos;
  const size_t p_cut = shadows_cpp.find("Pass 2: alpha-tested shadow cutouts");
  const std::string b_cut = (p_cut != std::string::npos) ? shadows_cpp.substr(p_cut, 900) : "";
  const bool shadow_no_white_fallback = !b_cut.empty() && b_cut.find("set = world_white_set_") == std::string::npos &&
                                        b_cut.find("if (!set) continue;") != std::string::npos;
  const bool shadow_skips_grass_always =
      shadows_cpp.find("if (!is_far && (fl & 262144u) != 0u && (fl & 131072u) == 0u) continue;") != std::string::npos;
  return has_5tap_rolloff && has_5tap_protect_and_clamp && no_tile_or_pow_in_5tap && keeps_fh1_mcguire &&
         wired_fh2_only && shadow_no_white_fallback && shadow_skips_grass_always;
}

void test_fh2_trim_mblur_and_shadow_re_contracts() {
  const std::string rim = read_repo_file("apps/carview/shaders/car_families/car_rim_tyre_family.glsl");
  const std::string sr_frag = read_repo_file("apps/carview/shaders/showroom_frag.glsl");
  const std::string car_state = read_repo_file("apps/carview/showroom_car_state.cpp");
  const std::string post_frag = read_repo_file("apps/carview/shaders/post.frag");
  const std::string post_cpp = read_repo_file("apps/carview/renderer_post.cpp");
  const std::string ctx_cpp = read_repo_file("libs/forzatech_render/src/forzatech_render_context.cpp");
  const std::string shadows_cpp = read_repo_file("apps/carview/showroom_shadows.cpp");

  expect(audit_fh2_normal_xml_trim_contracts(rim, sr_frag, car_state),
         "FH2-RE: Normal.xml car trim (<black>, <plastic2>, <chrome>+exhaust, <emblem>, <carbon_fiber>) verified");
  expect(!audit_fh2_normal_xml_trim_contracts(
             "submat == 18u vec3(0.028) submat == 28u mix(vec3(0.0), t0.rgb, t0.a) submat == 24u s.metal = 0.92;",
             sr_frag, car_state),
         "NC-Trim-1: crushed black/plastic2/chrome regression must fail audit");
  expect(
      !audit_fh2_normal_xml_trim_contracts(
          rim, "frame.fog_params.w < -0.5 && klass == kOpaque && submat == 26u mix(vec3(0.015), vec3(0.050), cf_weave)",
          car_state),
      "NC-Trim-2: FM3-only emblem gate or crushed 0.015 carbon_fiber must fail audit");
  expect(!audit_fh2_normal_xml_trim_contracts(rim, sr_frag, "part_name_l.rfind(\"bumper\", 0) == 0;"),
         "NC-Trim-3: missing exhaust* exterior chrome classification must fail audit");

  expect(audit_fh2_5tap_mblur_and_shadow_contracts(post_frag, post_cpp, ctx_cpp, shadows_cpp),
         "FH2-RE: 5-tap per-pixel motion blur (zero TileMax/pow, FH1 McGuire preserved) + cutout/grass shadow fix");
  expect(!audit_fh2_5tap_mblur_and_shadow_contracts(
             "mcguire_taps == 5 0.83770 16.66667 x2 * x2 0.25 0.20 mblur_neighbor_tex } else if ((oflags & 64u)",
             post_cpp, ctx_cpp, shadows_cpp),
         "NC-MBlur-1: TileMax neighbor read inside FH2 5-tap branch must fail audit");
  expect(!audit_fh2_5tap_mblur_and_shadow_contracts(
             "mcguire_taps == 5 0.83770 16.66667 x2 * x2 pow(x, 4.0) 0.25 0.20 } else if ((oflags & 64u)", post_cpp,
             ctx_cpp, shadows_cpp),
         "NC-MBlur-2: pow() inside FH2 5-tap branch must fail audit");
  expect(!audit_fh2_5tap_mblur_and_shadow_contracts(post_frag, post_cpp, "ps.motion_blur_per_pixel_5tap = true;",
                                                    shadows_cpp),
         "NC-MBlur-3: enabling 5-tap on FH1 (unconditional true) must fail audit");
  expect(!audit_fh2_5tap_mblur_and_shadow_contracts(
             "mcguire_taps == 5 0.83770 16.66667 x2 * x2 0.25 mv_c.rg * 2.0 (float(i) - 2.0) * 0.5 "
             "length(mv_c.rg) < 0.0025 opt.mblur.z * 2.0, 0.0, 2.0 } else if ((oflags & 64u)",
             post_cpp, ctx_cpp, shadows_cpp),
         "NC-MBlur-4: missing player car velocity zeroing or unclamped 2.0x span must fail audit");
  expect(!audit_fh2_5tap_mblur_and_shadow_contracts(
             "mcguire_taps == 5 0.83770 16.66667 x2 * x2 0.25 mv_c.rg * 2.0 (float(i) - 2.0) * 0.5 "
             "center_fg ? vec2(0.0) tap_dist < protect_m vec2(-0.025), vec2(0.025) } else if ((oflags & 64u)",
             post_cpp, ctx_cpp, shadows_cpp),
         "NC-MBlur-5: unscaled 0.025 UV span (missing NDC->UV *0.5) or missing depth_edge guard must fail audit");
  expect(!audit_fh2_5tap_mblur_and_shadow_contracts(post_frag, post_cpp, ctx_cpp,
                                                    "Pass 2: alpha-tested shadow cutouts set = world_white_set_;"),
         "NC-Shadow-1: solid world_white_set_ cutout shadow fallback must fail audit");
}

void test_shader_and_source_contracts_with_negative_controls() {
  const std::string actors = read_repo_file("apps/carview/showroom_actors.cpp");
  const std::string lights = read_repo_file("apps/carview/showroom_lights.cpp");
  const std::string sr_frag = read_repo_file("apps/carview/shaders/showroom_frag.glsl");
  const std::string wtr = read_repo_file("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  const std::string wf = read_repo_file("apps/carview/shaders/world_frag.glsl");
  const std::string wv = read_repo_file("apps/carview/shaders/world_vert.glsl");

  expect(audit_cockpit_driver_contracts(actors, wtr),
         "R3b: cockpit DriverHands uses textured wristband, 9:30/2:30 grip_bias, and SH L0 lighting");
  expect(!audit_cockpit_driver_contracts("world_white_set_", "4.0 * 0.23"),
         "NC-R3c-1: over-bright 4.0*0.23 SH ambient regression must fail audit");

  expect(audit_r8_nav_reflector_contract(sr_frag),
         "R3b: cockpit_reflector (submat 31) samples blurredCubemapSampler LOD 4.5 without PRT crush");
  expect(!audit_r8_nav_reflector_contract("submat == 31u ? 0.72 : 0.0"),
         "NC-R3b-3: sharp mip-0 PRT-crushed cockpit reflector must fail audit");

  expect(audit_tod_night_lights_contract(lights, wtr),
         "R5b: headlight cookies honor XDS sRGB gamma flag and lasers use 2-sided sky-matched sqrt blend");
  expect(
      !audit_tod_night_lights_contract("upload_texture(&tex, false, full_cookie", "vec3(0.32) + add_alpha * beam_sqrt"),
      "NC-R5b-1: UNORM headlight cookie or hardcoded 0.32 beam blowout must fail audit");

  expect(audit_foliage_firefly_contract(wf, wtr, wv),
         "R5b: MSAA A2C coverage avoids binary t.a<0.42 kill and gates leaf flutter on kWmfTreeLeafFlutter bit 18");
  expect(!audit_foliage_firefly_contract("early_cutout_t.a < 0.42", "t.a < 0.42", "(wmf_v & (1u << 17)) == 0u"),
         "NC-R5b-2: hard binary cutout or un-gated leaf flutter must fail audit");
}

}  // namespace

int main() {
  test_wristband_classification_and_tier_selection();
  test_steering_wheel_rig_aabb_center();
  test_sumo_marker_scale_and_night_color_with_negative_controls();
  test_fh2_trim_mblur_and_shadow_re_contracts();
  test_shader_and_source_contracts_with_negative_controls();
  // 4. FH2/FM3 street-wheel DriverHands 9:25/2:35 grip_bias (Use10_2Animations=0) + butterfly/10-2 preservation.
  {
    carview::CarDriverAttribs fiesta{};
    fiesta.parsed = true;
    fiesta.use_10_2_animations = false;
    const float gb_fiesta = carview::resolve_driver_grip_bias(true, false, fiesta);
    expect(std::fabs(gb_fiesta - 0.22f) < 1e-4f,
           "PassA-Hands: Use10_2Animations=0 round street wheel uses 9:25/2:35 grip (+0.22 rad over spokes)");
    carview::CarDriverAttribs r102 = fiesta;
    r102.use_10_2_animations = true;
    expect(std::fabs(carview::resolve_driver_grip_bias(true, false, r102) - 0.32f) < 1e-4f,
           "NC-PassA-Hands: Use10_2Animations=1 preserves elevated 10-and-2 grip (+0.32 rad)");
    expect(std::fabs(carview::resolve_driver_grip_bias(true, true, fiesta) - 0.14f) < 1e-4f,
           "NC-Polish: ARX01b butterfly wheel preserves +0.14 rad grip untouched");
    expect(carview::clamp_cockpit_steer_wheel_rad(3.14f, 0.0f, 0.0f) == 0.0f,
           "FM3-Polish: bogus >95 deg steer_wheel_rad with straight front wheels resets to 0.0");
    expect(std::fabs(carview::clamp_cockpit_steer_wheel_rad(-2.4f, -0.35f, -0.35f) - (-1.5707963f)) < 1e-4f,
           "FM3-Polish: active turn clamps cockpit wheel to retail +/-90 deg (+/-pi/2)");
    expect(std::fabs(carview::clamp_cockpit_steer_wheel_rad(0.65f, 0.18f, 0.18f) - 0.65f) < 1e-5f,
           "NC-Polish: normal +/-90 deg steering angle passes through unmodified");
  }
  pass_f_checks::run_pass_f_checks(expect);
  if (g_failures > 0) {
    std::fprintf(stderr, "fh2_r3b_r5b_parity_tests: %d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("fh2_r3b_r5b_parity_tests: PASS\n");
  return 0;
}
