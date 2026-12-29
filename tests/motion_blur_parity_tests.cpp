// Regression tests + negative controls for Retail FH1 5-tap & SOTA McGuire motion blur contracts.
#include <cmath>
#include <cstdio>
#include <string>

#include "forzatech_motion_sync.h"
#include "forzatech_post_sync.h"
#include "render_modern.h"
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

  // Retail 5-tap allocates motion_vec but skips Tile-Max/Neighbor-Max passes.
  GraphicsSettings ret_g{};
  ret_g.velocity_blur = VelocityBlur::kRetail;
  const auto ret_plan =
      plan_modern_targets(ret_g, {1920, 1080}, {1920, 1080}, true, HdrMode::kOff, 0, false, false, bil, true, false);
  check(ret_plan.motion_vec && !ret_plan.mblur_tiles,
        "kRetail allocates motion_vec and skips SOTA TileMax/NeighborMax");

  // SOTA High allocates both motion_vec and TileMax/NeighborMax.
  GraphicsSettings sota_g{};
  sota_g.velocity_blur = VelocityBlur::kHigh;
  const auto sota_plan =
      plan_modern_targets(sota_g, {1920, 1080}, {1920, 1080}, true, HdrMode::kOff, 0, false, false, bil, true, false);
  check(sota_plan.motion_vec && sota_plan.mblur_tiles, "kHigh allocates motion_vec and TileMax/NeighborMax");

  // Negative control: kOff allocates neither.
  GraphicsSettings off_g{};
  off_g.velocity_blur = VelocityBlur::kOff;
  const auto off_plan =
      plan_modern_targets(off_g, {1920, 1080}, {1920, 1080}, true, HdrMode::kOff, 0, false, false, bil, true, false);
  check(!off_plan.motion_vec && !off_plan.mblur_tiles, "NegCtrl: kOff allocates neither motion_vec nor mblur_tiles");
}

void test_shutter_scale_and_post_fx_flags() {
  using namespace shift::forzatech_render;
  check(near(ForzaTechMotionSync::compute_shutter_scale(1.0f / 30.0f), 1.0f), "30 Hz shutter_scale == 1.0 (retail)");
  check(near(ForzaTechMotionSync::compute_shutter_scale(1.0f / 60.0f), 2.0f), "60 Hz shutter_scale == 2.0");
  check(near(ForzaTechMotionSync::compute_shutter_scale(1.0f / 144.0f), 4.0f), "144 Hz shutter_scale clamped to 4.0");
  check(near(ForzaTechMotionSync::compute_shutter_scale(1.0f / 20.0f), 1.0f), "slow 20 Hz lockstep stays 1.0");

  world::TrackPostConfig pcfg{};
  pcfg.motion_blur_amount = 0.50f;
  pcfg.detail_blur_mph_max = 89.4774f;  // 40 m/s -> 1.0

  // Positive control 1: moderate speed (20 m/s = 45 mph) keeps full retail motionBlurAmount=0.50
  // at shutter_scale=1.0 (no quadratic speed attenuation; velocity from motion_tex scales linearly).
  carview::PostSettings ps_mid{};
  apply_post_fx_flags_and_motion_blur(pcfg, false, false, false, false, false, 0u, 20.0f, 1.0f, ps_mid);
  check(ps_mid.motion_blur && near(ps_mid.motion_blur_strength, 0.50f, 0.01f),
        "20 m/s with motionBlurAmount=0.50 and shutter_scale=1.0 preserves strength=0.50");

  // Positive control 2: driving at 40 m/s with 144 Hz shutter_scale=4.0 -> 0.50 * 4.0 = 2.0.
  carview::PostSettings ps_on{};
  apply_post_fx_flags_and_motion_blur(pcfg, false, false, false, false, false, 0u, 40.0f, 4.0f, ps_on);
  check(ps_on.motion_blur && near(ps_on.motion_blur_strength, 2.0f, 0.05f),
        "40 m/s with motionBlurAmount=0.50 and shutter_scale=4.0 gives strength=2.0");

  // Negative control: SHIFT_POST_FX_DISABLE_MOTION_BLUR disables motion blur completely.
  carview::PostSettings ps_off{};
  apply_post_fx_flags_and_motion_blur(pcfg, false, false, false, false, false, SHIFT_POST_FX_DISABLE_MOTION_BLUR, 40.0f,
                                      4.0f, ps_off);
  check(!ps_off.motion_blur && ps_off.motion_blur_strength == 0.0f,
        "NegCtrl: SHIFT_POST_FX_DISABLE_MOTION_BLUR forces motion_blur off");
}

}  // namespace

int main() {
  test_velocity_blur_modes_and_targets();
  test_shutter_scale_and_post_fx_flags();
  if (g_fail == 0) {
    std::printf("motion_blur_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "motion_blur_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
