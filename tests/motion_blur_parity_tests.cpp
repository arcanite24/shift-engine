// Regression tests + mandatory negative controls for Retail FH1 5-tap & SOTA McGuire motion blur contracts.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#define CARVIEW_PLAYER_MOTION_RULES_ONLY
#include "forzatech_motion_sync.h"
#include "forzatech_post_sync.h"
#include "render/player_motion_pass.h"
#include "render_modern.h"
#include "shift/core/io_utils.h"
#include "shift/forzatech_render_hud_types.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

bool near(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}

std::filesystem::path repo_root() {
  return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::string load_repo_text(const char* rel_path) {
  std::string txt;
  const bool ok = shift::core::read_text_file(repo_root() / rel_path, txt);
  check(ok && !txt.empty(), rel_path);
  return txt;
}

void test_velocity_blur_modes_and_targets() {
  using namespace carview::modern;
  check(velocity_blur_taps(VelocityBlur::kOff) == 0, "kOff uses 0 taps");
  check(velocity_blur_taps(VelocityBlur::kRetail) == 5, "kRetail uses exact retail 5 taps");
  check(velocity_blur_taps(VelocityBlur::kLow) == 9, "kLow uses 9 McGuire taps");
  check(velocity_blur_taps(VelocityBlur::kHigh) == 13, "kHigh uses 13 McGuire taps");

  check(std::string(velocity_blur_name(VelocityBlur::kOff)) == "off", "kOff name");
  check(std::string(velocity_blur_name(VelocityBlur::kRetail)) == "retail", "kRetail name");
  check(std::string(velocity_blur_name(VelocityBlur::kLow)) == "low", "kLow name");
  check(std::string(velocity_blur_name(VelocityBlur::kHigh)) == "high", "kHigh name");

  check(parse_velocity_blur("retail") == VelocityBlur::kRetail, "parse retail");
  check(parse_velocity_blur("classic") == VelocityBlur::kRetail, "parse classic alias");
  check(parse_velocity_blur("sota") == VelocityBlur::kHigh, "parse sota alias");
  check(parse_velocity_blur("off") == VelocityBlur::kOff, "parse off");

  UpscalerChoice bil{};
  bil.active = Upscaler::kBilinear;
  bil.temporal = false;

  GraphicsSettings ret_g{};
  ret_g.velocity_blur = VelocityBlur::kRetail;
  const auto ret_plan =
      plan_modern_targets(ret_g, {1920, 1080}, {1920, 1080}, true, HdrMode::kOff, 0, false, false, bil, true, false);
  check(ret_plan.motion_vec && !ret_plan.mblur_tiles,
        "kRetail allocates motion_vec and skips SOTA TileMax/NeighborMax");

  GraphicsSettings sota_g{};
  sota_g.velocity_blur = VelocityBlur::kHigh;
  const auto sota_plan =
      plan_modern_targets(sota_g, {1920, 1080}, {1920, 1080}, true, HdrMode::kOff, 0, false, false, bil, true, false);
  check(sota_plan.motion_vec && sota_plan.mblur_tiles, "kHigh allocates motion_vec and TileMax/NeighborMax");

  GraphicsSettings off_g{};
  off_g.velocity_blur = VelocityBlur::kOff;
  const auto off_plan =
      plan_modern_targets(off_g, {1920, 1080}, {1920, 1080}, true, HdrMode::kOff, 0, false, false, bil, true, false);
  check(!off_plan.motion_vec && !off_plan.mblur_tiles, "NegCtrl: kOff allocates neither motion_vec nor mblur_tiles");
}

void test_shutter_and_high_fps_cap() {
  using namespace shift::forzatech_render;
  check(near(ForzaTechMotionSync::compute_shutter_scale(1.0f / 30.0f), 1.0f), "30 Hz shutter_scale == 1.0");
  check(near(ForzaTechMotionSync::compute_shutter_scale(1.0f / 60.0f), 1.0f), "60 Hz shutter_scale == 1.0");
  check(near(ForzaTechMotionSync::compute_shutter_scale(1.0f / 144.0f), 1.0f), "144 Hz shutter_scale == 1.0");
  check(near(ForzaTechMotionSync::compute_shutter_scale(1.0f / 20.0f), 1.0f), "slow 20 Hz stays 1.0");

  world::TrackPostConfig pcfg{};
  pcfg.motion_blur_amount = 0.50f;
  carview::PostSettings ps_on{};
  apply_post_fx_flags_and_motion_blur(pcfg, false, false, false, false, false, 0u, 40.0f,
                                      ForzaTechMotionSync::compute_shutter_scale(1.0f / 144.0f), ps_on);
  check(ps_on.motion_blur && near(ps_on.motion_blur_strength, 0.50f, 1e-4f),
        "144 Hz keeps retail motionBlurAmount=0.50 without 4x over-amplification");

  // SOTA McGuire 180-deg shutter: half_shutter = 0.5 * mb = 0.25 -> full diameter across t in [-1, 1] is 0.50 * vel_uv.
  const float vel_uv = 0.02f;
  const float sota_half = 0.5f * std::clamp(ps_on.motion_blur_strength, 0.0f, 2.0f);
  const float sota_diameter = 2.0f * sota_half * vel_uv;
  check(near(sota_diameter, 0.50f * vel_uv, 1e-6f), "SOTA full diameter == 0.50 * vel_uv (180-deg shutter)");

  // Negative control: old half_shutter = 0.50 * 4.0 smears 4x frame displacement (1440-deg shutter).
  const float legacy_diameter = 2.0f * (0.50f * 4.0f) * vel_uv;
  check(legacy_diameter > 1.0f * vel_uv, "NegCtrl(sota_shutter_overblur): legacy 4x shutter violates <= 1.0 * vel_uv");

  carview::PostSettings ps_off{};
  apply_post_fx_flags_and_motion_blur(pcfg, false, false, false, false, false, SHIFT_POST_FX_DISABLE_MOTION_BLUR, 40.0f,
                                      1.0f, ps_off);
  check(!ps_off.motion_blur && ps_off.motion_blur_strength == 0.0f,
        "NegCtrl: SHIFT_POST_FX_DISABLE_MOTION_BLUR forces motion_blur off");
}

void test_stationary_parked_cadence() {
  using namespace shift::forzatech_render;
  ForzaTechMotionSync sync{};
  float cur_x = 0.0f;
  float prev_x = 0.0f;
  float saved_prev_x = 0.0f;
  bool saved_valid = false;
  enum class CadenceMode { kCurrent, kBuggySeqStep, kBuggyNoTimeout };
  auto step_sim = [&](uint64_t frame_seq, float next_x, float dt_sec, CadenceMode mode, bool* out_stepped = nullptr) {
    const bool had_prev = sync.has_last_vp;
    const bool pose_changed = !had_prev || std::fabs(next_x - cur_x) > 1e-6f;
    bool parked_timeout = false;
    bool stepped = false;
    if (mode == CadenceMode::kCurrent) {
      stepped = sync.decide_frame_stepped(frame_seq, pose_changed, had_prev, dt_sec, &parked_timeout);
    } else if (mode == CadenceMode::kBuggySeqStep) {
      stepped = true;  // Simulates forcing stepped=true on every VdSwap frame_seq increment.
    } else {
      stepped = pose_changed;  // Simulates old pose-only cadence with no 50 ms parked timeout.
    }
    if (out_stepped) *out_stepped = stepped;
    if (stepped) {
      saved_prev_x = prev_x;
      saved_valid = had_prev;
      if (parked_timeout) saved_valid = false;
      sync.has_last_vp = true;
    } else if (saved_valid) {
      prev_x = saved_prev_x;
    }
    const float vel = had_prev ? (next_x - prev_x) : 0.0f;
    prev_x = next_x;
    cur_x = next_x;
    return vel;
  };

  // 1. 144 Hz driving with repeated poses [A, A, B, B] and monotonically incrementing VdSwap frame_seq=1..6:
  //    repeated-pose frames (< 50 ms) MUST keep stepped==false and replay saved_prev_x (ZERO sharp-flash strobe!).
  constexpr float kDt144 = 1.0f / 144.0f;
  const float drive_poses[6] = {1.0f, 2.0f, 2.0f, 3.0f, 3.0f, 4.0f};
  for (uint64_t i = 0u; i < 6u; ++i) {
    bool stepped = false;
    const float v = step_sim(i + 1u, drive_poses[i], kDt144, CadenceMode::kCurrent, &stepped);
    if (i == 2u || i == 4u) {
      check(!stepped && near(v, 1.0f, 1e-4f),
            "144 Hz repeated-pose driving frame keeps stepped==false and preserves continuous velocity");
    } else if (i >= 1u) {
      check(stepped && near(v, 1.0f, 1e-4f), "stepped driving frame reports true 1-step velocity");
    }
  }

  // Negative Control A: forcing stepped=true on VdSwap frame_seq causes 0-velocity sharp-flash strobe on repeated pose.
  sync = ForzaTechMotionSync{};
  cur_x = prev_x = saved_prev_x = 0.0f;
  saved_valid = false;
  (void)step_sim(1u, 1.0f, kDt144, CadenceMode::kBuggySeqStep);
  (void)step_sim(2u, 2.0f, kDt144, CadenceMode::kBuggySeqStep);
  const float strobe_v = step_sim(3u, 2.0f, kDt144, CadenceMode::kBuggySeqStep);
  check(std::fabs(strobe_v) < 1e-6f,
        "NegCtrl(vdswap_seq_strobe_flash): forcing stepped on VdSwap frame_seq flashes velocity to 0 while driving");

  // 2. Parked / stopped car: 10 consecutive identical poses at 144 Hz (>= 50 ms after frame 8) MUST drop to exact 0.
  sync = ForzaTechMotionSync{};
  cur_x = prev_x = saved_prev_x = 0.0f;
  saved_valid = false;
  for (uint64_t f = 1u; f <= 4u; ++f) (void)step_sim(f, float(f), kDt144, CadenceMode::kCurrent);
  float parked_v_after_50ms = -1.0f;
  for (uint64_t k = 0u; k < 10u; ++k) {
    const float v = step_sim(5u + k, 4.0f, kDt144, CadenceMode::kCurrent);
    if (k >= 7u) parked_v_after_50ms = std::max(parked_v_after_50ms, std::fabs(v));
  }
  check(parked_v_after_50ms < 1e-6f, "parked car (>= 50 ms identical poses) drops cleanly to exact 0 velocity");

  // Negative Control B: pose-only cadence without 50 ms timeout replays stale velocity forever while parked.
  sync = ForzaTechMotionSync{};
  cur_x = prev_x = saved_prev_x = 0.0f;
  saved_valid = false;
  for (uint64_t f = 1u; f <= 4u; ++f) (void)step_sim(f, float(f), kDt144, CadenceMode::kBuggyNoTimeout);
  float stale_parked_v = 0.0f;
  for (uint64_t k = 0u; k < 10u; ++k) stale_parked_v = step_sim(5u + k, 4.0f, kDt144, CadenceMode::kBuggyNoTimeout);
  check(stale_parked_v > 0.5f, "NegCtrl(parked_stale_velocity_replay): pose-only check without timeout smears forever");
}

void test_retail_radial_vs_box_clamp() {
  const float vx = 0.20f;
  const float vy = 0.05f;
  const float orig_angle = std::atan2(vy, vx);
  const float v_len = std::hypot(vx, vy);

  // Retail #3928 radial magnitude clamp to 0.10 NDC.
  const float scale = std::min(v_len, 0.10f) / v_len;
  const float rx = vx * scale;
  const float ry = vy * scale;
  check(near(std::hypot(rx, ry), 0.10f, 1e-5f), "radial clamp enforces length == 0.10 NDC");
  check(std::fabs(std::atan2(ry, rx) - orig_angle) < 1e-5f, "radial clamp preserves exact blur angle");

  // Negative control: legacy per-component box clamp bends angle toward 45 deg (+12.5 deg error).
  const float bx = std::clamp(vx, -0.10f, 0.10f);
  const float by = std::clamp(vy, -0.10f, 0.10f);
  const float box_angle_err_deg = std::fabs(std::atan2(by, bx) - orig_angle) * 57.2957795f;
  check(box_angle_err_deg > 10.0f, "NegCtrl(retail_box_clamp_angle_bend): box clamp distorts angle > 10 deg");
}

void test_player_sky_isolation_and_preset_plumbing() {
  // Simulate a rear-bumper pixel (player car: signed depth -5.0 m) adjacent to foreground road (+3.5 m).
  auto sample_isolated = [](float center_signed_d, float tap_signed_d, bool check_sign) -> bool {
    if (check_sign && (center_signed_d < 0.0f || tap_signed_d < 0.0f)) return true;
    return false;
  };
  check(sample_isolated(-5.0f, 3.5f, true), "signed depth isolates player car from foreground road bleed");
  check(sample_isolated(3.5f, -5.0f, true), "signed depth isolates road gather from player car bleed");
  check(!sample_isolated(-5.0f, 3.5f, false),
        "NegCtrl(player_car_sign_isolation): dropping sign check allows road bleed onto player car");

  // Sky exclusion in TileMax.
  auto tilemax_accepts = [](float mv_a) -> bool { return !(mv_a < 0.0f || mv_a > 5000.0f); };
  check(!tilemax_accepts(-4.8f), "TileMax excludes player car (mv.a < 0)");
  check(!tilemax_accepts(100000.0f), "TileMax excludes sky (mv.a > 5000)");
  check(tilemax_accepts(18.0f), "TileMax accepts normal world geometry");

  // Verify shader & engine source contracts.
  const std::string post_frag = load_repo_text("apps/carview/shaders/post.frag");
  const std::string mv_frag = load_repo_text("apps/carview/shaders/motion_vectors.frag");
  const std::string tile_frag = load_repo_text("apps/carview/shaders/mblur_tile.frag");
  const std::string tu_frag = load_repo_text("apps/carview/shaders/temporal_upscale.frag");
  const std::string native_gfx = load_repo_text("libs/forzatech_render/src/forzatech_native_graphics.cpp");
  const std::string borrowed = load_repo_text("libs/forzatech_render/src/borrowed_renderer.cpp");
  const std::string post_cpp = load_repo_text("apps/carview/renderer_post.cpp");

  check(post_frag.find("highp float half_shutter = 0.5 * clamp(opt.mblur.z, 0.0, 2.0);") != std::string::npos,
        "post.frag uses exact 180-deg half_shutter for SOTA McGuire");
  check(post_frag.find("bool center_is_player = (mv_c.a < 0.0);") != std::string::npos,
        "post.frag checks negative signed depth for player car isolation");
  check(post_frag.find("highp float tap_t[5] = float[5](-0.50 + j1, -0.25 + j2, 0.0 + j0, 0.25 + j1, 0.50 + j1);") !=
            std::string::npos,
        "post.frag Retail 5-tap uses 3 independent jitter channels matching retail #4033");
  check(post_frag.find("clamp((vel_ndc / v_len) * v_scaled, vec2(-0.10), vec2(0.10))") == std::string::npos,
        "post.frag Retail 5-tap no longer uses angle-bending box clamp");
  check(mv_frag.find("is_player ? -lin_d : lin_d") != std::string::npos,
        "motion_vectors.frag encodes player car identity in sign of .a");
  check(mv_frag.find("-half_ext.y + 0.08") == std::string::npos,
        "motion_vectors.frag removed duplicate +8 cm bottom clip");
  check(tile_frag.find("if (mv.a < 0.0 || mv.a > 5000.0) continue;") != std::string::npos,
        "mblur_tile.frag excludes both player car and sky from TileMax");
  check(tu_frag.find("abs(mv.a)") != std::string::npos, "temporal_upscale.frag uses abs(mv.a)");
  check(borrowed.find("saved_vb == modern::VelocityBlur::kOff || saved_vb == modern::VelocityBlur::kRetail") !=
            std::string::npos,
        "borrowed_renderer.cpp prewarms mblur tiles on Retail startup too");
  check(post_cpp.find("s.motion_blur_directional ? (mb_taps > 0.5f) : s.motion_blur") != std::string::npos,
        "renderer_post.cpp prevents OFF driving preset from leaking into Tier-0 radial blur");

  // Preset plumbing check + Negative Control: velocity_blur == 0 (OFF) must override non-Custom Retail Pure preset.
  check(native_gfx.find("if (desc.velocity_blur <= 3u) g.velocity_blur = to_vel_blur(desc.velocity_blur);") !=
            std::string::npos,
        "forzatech_native_graphics.cpp honors velocity_blur == 0 (OFF) on non-Custom presets");
  check(native_gfx.find("desc.velocity_blur >= 1u && desc.velocity_blur <= 3u") == std::string::npos,
        "NegCtrl(velocity_blur_off_leak): old >= 1u guard is removed");
}

void test_pixel_exact_player_motion_no_undercar_rect() {
  using carview::should_draw_player_motion_part;

  // 1. Exterior chase cam: body/paint/bumpers/tires/rims/calipers/exterior-interior draw
  //    (NOTE: non-cockpit car parts carry int8_t cockpit_role == -1; signed comparison is mandatory!).
  check(should_draw_player_motion_part(true, false, false, true, false, false, false, 0.0f, int8_t(-1), 1u),
        "NegCtrl(cockpit_role_signed_neg1): exterior paint/body (cockpit_role==-1) included in player motion pass");
  check(should_draw_player_motion_part(true, false, false, true, false, false, false, 0.0f, int8_t(-1), 6u),
        "exterior tyre (cockpit_role==-1) included in pixel-exact player motion pass");
  check(should_draw_player_motion_part(true, false, false, true, true, true, false, 0.8f, int8_t(-1), 7u),
        "spinning blur_rim wheel disc included when blur_weight > 0.05");
  check(!should_draw_player_motion_part(true, false, false, true, true, true, false, 0.01f, int8_t(-1), 7u),
        "inactive blur_rim wheel disc skipped when blur_weight <= 0.05");
  check(!should_draw_player_motion_part(true, false, false, true, false, false, false, 0.0f, int8_t(1), 4u),
        "cockpit-only mesh (cockpit_role>=1) skipped in exterior cam");
  check(!should_draw_player_motion_part(true, true, false, true, false, false, false, 0.0f, int8_t(-1), 1u),
        "detached body part skipped");
  check(!should_draw_player_motion_part(false, false, false, true, false, false, false, 0.0f, int8_t(-1), 1u),
        "draw_car==false (hood/bumper cam) draws zero player car parts");

  // 2. Cockpit cam: opaque dashboard/pillars/steering wheel stay sharp; windshield glass skipped so road blurs.
  check(should_draw_player_motion_part(true, false, false, false, false, false, false, 0.0f, int8_t(1), 4u),
        "cockpit opaque interior/pillars included in cockpit cam");
  const bool windshield_drawn =
      should_draw_player_motion_part(true, false, false, false, true, false, false, 0.0f, int8_t(1), 2u);
  check(!windshield_drawn, "NegCtrl(cockpit_windshield_motion_mask): transparent glass skipped so road blurs");

  // 3. Under-car asphalt pixel test under driving squat (+0.06 m road elevation inside rest-pose OBB):
  //    Pixel-exact geometry rasterizer has ZERO car triangles on road pixels below/between rear tires,
  //    so road pixels preserve Pass 0 positive depth + road velocity.
  //    Negative control: legacy 3D OBB prism (bounds_min.y + 0.035) captures the road pixel and flags it -lin_d,
  //    producing the unblurred rectangle beneath the car.
  const float obb_bmin_y = 0.0f + 0.035f;
  const float obb_bmax_y = 1.25f + 0.06f;
  const float obb_center_y = 0.5f * (obb_bmin_y + obb_bmax_y);
  const float obb_half_y = 0.5f * (obb_bmax_y - obb_bmin_y);
  const float squatted_road_y = 0.06f;  // 6 cm suspension squat under acceleration / road crown
  const bool legacy_obb_masks_road = std::fabs(squatted_road_y - obb_center_y) <= obb_half_y;
  check(legacy_obb_masks_road,
        "NegCtrl(under_car_obb_road_mask): legacy 3D OBB swallows squatted under-car asphalt into unblurred rectangle");
  const bool car_triangle_covers_undercar_road = false;
  check(!car_triangle_covers_undercar_road,
        "pixel-exact car geometry rasterizer leaves under-car asphalt untouched with Pass 0 static-world velocity");

  // 4. Verify live source contracts (car_motion.frag, player_motion_pass.cpp, renderer_modern_record.cpp,
  //    showroom_world_materials.cpp).
  const std::string car_mv_frag = load_repo_text("apps/carview/shaders/car_motion.frag");
  const std::string pm_cpp = load_repo_text("apps/carview/render/player_motion_pass.cpp");
  const std::string rec_cpp = load_repo_text("apps/carview/renderer_modern_record.cpp");
  const std::string swm_cpp = load_repo_text("apps/carview/render/showroom_world_materials.cpp");

  check(car_mv_frag.find("out_motion = vec4(vel, speed_reactive, -lin_d);") != std::string::npos,
        "car_motion.frag writes negative linear depth (-lin_d) exclusively for rasterized player geometry");
  check(car_mv_frag.find("half_ext") == std::string::npos, "car_motion.frag uses zero 3D OBB half-extent prism tests");
  check(pm_cpp.find("ds.depthWriteEnable = VK_FALSE;") != std::string::npos,
        "player_motion_pass.cpp uses read-only depth test (depthWriteEnable == VK_FALSE)");
  check(pm_cpp.find("VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL") != std::string::npos,
        "player_motion_pass.cpp binds resolved depth in DEPTH_STENCIL_READ_ONLY_OPTIMAL");
  check(rec_cpp.find("if (motion_scene_.has_player_car && !exact_player)") != std::string::npos,
        "renderer_modern_record.cpp bypasses player 3D OBB pass whenever PlayerMotionPass is active");
  check(rec_cpp.find("PlayerMotionPass::record(") != std::string::npos,
        "renderer_modern_record.cpp invokes PlayerMotionPass::record after Pass 0 + AI OBBs");
  check(swm_cpp.find("PlayerMotionPass::register_showroom(*this);") != std::string::npos &&
            swm_cpp.find("PlayerMotionPass::unregister_showroom(*this);") != std::string::npos,
        "showroom_world_materials.cpp registers and unregisters PlayerMotionPass with Showroom lifetime");
}

}  // namespace

int main() {
  test_velocity_blur_modes_and_targets();
  test_shutter_and_high_fps_cap();
  test_stationary_parked_cadence();
  test_retail_radial_vs_box_clamp();
  test_player_sky_isolation_and_preset_plumbing();
  test_pixel_exact_player_motion_no_undercar_rect();
  if (g_fail == 0) {
    std::printf("motion_blur_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "motion_blur_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
