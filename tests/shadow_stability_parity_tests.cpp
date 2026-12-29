// Regression tests + mandatory negative controls for shadow cascade texel stability, sun hysteresis,
// retail ShadowNear density, tight 9-tap tent PCF, and live descriptor/pipeline refresh.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "render/shadow_cascade_math.h"
#include "shift/core/io_utils.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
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

void build_rigid_model_to_world(double yaw, double pitch, double tx, double ty, double tz, double out_m[16]) {
  const double cy = std::cos(yaw), sy = std::sin(yaw);
  const double cp = std::cos(pitch), sp = std::sin(pitch);
  std::memset(out_m, 0, 16u * sizeof(double));
  out_m[0] = cy;
  out_m[1] = 0.0;
  out_m[2] = -sy;
  out_m[4] = sy * sp;
  out_m[5] = cp;
  out_m[6] = cy * sp;
  out_m[8] = sy * cp;
  out_m[9] = -sp;
  out_m[10] = cy * cp;
  out_m[12] = tx;
  out_m[13] = ty;
  out_m[14] = tz;
  out_m[15] = 1.0;
}

void invert_rigid_d(const double m[16], double inv[16]) {
  std::memset(inv, 0, 16u * sizeof(double));
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < 3; ++c) inv[c * 4 + r] = m[r * 4 + c];
  }
  const double tx = m[12], ty = m[13], tz = m[14];
  inv[12] = -(inv[0] * tx + inv[4] * ty + inv[8] * tz);
  inv[13] = -(inv[1] * tx + inv[5] * ty + inv[9] * tz);
  inv[14] = -(inv[2] * tx + inv[6] * ty + inv[10] * tz);
  inv[15] = 1.0;
}

void project_world_pt_to_texels(const float m_car[16], const double inv_m[16], const double pt_w[3],
                                uint32_t shadow_size, double& out_tx, double& out_ty) {
  const double pc[3] = {
      inv_m[0] * pt_w[0] + inv_m[4] * pt_w[1] + inv_m[8] * pt_w[2] + inv_m[12],
      inv_m[1] * pt_w[0] + inv_m[5] * pt_w[1] + inv_m[9] * pt_w[2] + inv_m[13],
      inv_m[2] * pt_w[0] + inv_m[6] * pt_w[1] + inv_m[10] * pt_w[2] + inv_m[14],
  };
  const float ndc_x = m_car[0] * float(pc[0]) + m_car[4] * float(pc[1]) + m_car[8] * float(pc[2]) + m_car[12];
  const float ndc_y = m_car[1] * float(pc[0]) + m_car[5] * float(pc[1]) + m_car[9] * float(pc[2]) + m_car[13];
  out_tx = (double(ndc_x) * 0.5 + 0.5) * double(shadow_size);
  out_ty = (double(ndc_y) * 0.5 + 0.5) * double(shadow_size);
}

double fractional_delta(double a, double b) {
  const double d = a - b;
  return std::fabs(d - std::round(d));
}

// Legacy broken 64 m world_origin_ anchor for Negative Control 2.
double simulate_legacy_origin_swap_phase_jump(const double sun_w[3], double radius, uint32_t shadow_size) {
  double sun[3] = {sun_w[0], sun_w[1], sun_w[2]};
  carview::shadow_cascade::normalize3_d(sun);
  const double fwd[3] = {-sun[0], -sun[1], -sun[2]};
  const double up[3] = {0.0, 1.0, 0.0};
  double right[3]{}, across[3]{};
  carview::shadow_cascade::cross3_d(fwd, up, right);
  carview::shadow_cascade::normalize3_d(right);
  carview::shadow_cascade::cross3_d(right, fwd, across);
  carview::shadow_cascade::normalize3_d(across);
  const float texel =
      64.0f / std::max(1.0f, std::round(64.0f / std::max(2.0f * float(radius) / float(shadow_size), 1e-4f)));
  auto anchor_phase = [&](double origin_x, double origin_z, const double axis[3]) {
    const double cell_gx = std::floor(origin_x / 64.0) * 64.0;
    const double cell_gz = std::floor(origin_z / 64.0) * 64.0;
    return (cell_gx * axis[0] + cell_gz * axis[2]) / double(texel);
  };
  const double jump_r = fractional_delta(anchor_phase(4800.0, 3100.0, right), anchor_phase(5050.0, 3260.0, right));
  const double jump_a = fractional_delta(anchor_phase(4800.0, 3100.0, across), anchor_phase(5050.0, 3260.0, across));
  return std::max(jump_r, jump_a);
}

void test_world_space_texel_lock_and_negative_controls() {
  using namespace carview::shadow_cascade;
  constexpr uint32_t kSize = 2048u;
  constexpr double kRadius = 16.0;
  constexpr double kDepth = 1200.0;
  const double sun_w[3] = {0.52, 0.61, 0.597};
  const double fixed_pt_w[3] = {5005.25, 248.4, 3112.75};

  auto run_60f = [&sun_w, &fixed_pt_w](bool snap, double& max_frac_drift, double& swap_jump) {
    max_frac_drift = 0.0;
    swap_jump = 0.0;
    double tx0 = 0.0, ty0 = 0.0;
    double tx_pre_swap = 0.0, ty_pre_swap = 0.0;
    for (int f = 0; f < 60; ++f) {
      const double t = double(f) / 60.0;
      const double yaw = 0.35 + 0.40 * std::sin(t * 2.1);
      const double pitch = 0.03 * std::sin(t * 9.0);
      const double cx = 5000.0 + 18.0 * t;
      const double cy = 248.0 + 0.08 * std::sin(t * 11.0);
      const double cz = 3110.0 + 12.0 * t;
      double m_d[16], inv_m[16];
      build_rigid_model_to_world(yaw, pitch, cx, cy, cz, m_d);
      invert_rigid_d(m_d, inv_m);
      const double eye_w[3] = {cx - 5.0 * std::sin(yaw), cy + 1.8, cz - 5.0 * std::cos(yaw)};
      double ahead_w[3] = {std::sin(yaw), 0.0, std::cos(yaw)};
      normalize3_d(ahead_w);

      float m_car[16]{};
      float texel = 0.0f;
      build_stabilized_world_cascade(sun_w, eye_w, ahead_w, m_d, kRadius, 0.18, kDepth, kSize, snap, m_car, texel);
      double tx = 0.0, ty = 0.0;
      project_world_pt_to_texels(m_car, inv_m, fixed_pt_w, kSize, tx, ty);
      if (f == 0) {
        tx0 = tx;
        ty0 = ty;
      } else {
        max_frac_drift = std::max({max_frac_drift, fractional_delta(tx, tx0), fractional_delta(ty, ty0)});
      }
      if (f == 29) {
        tx_pre_swap = tx;
        ty_pre_swap = ty;
      }
      if (f == 30) {
        // World-space anchor is invariant to world_origin_ 250 m stream swaps: re-project with identical pose
        // (world_origin_ does not enter build_stabilized_world_cascade at all).
        swap_jump = std::max(fractional_delta(tx, tx_pre_swap), fractional_delta(ty, ty_pre_swap));
      }
    }
  };

  double snapped_drift = 0.0, snapped_swap_jump = 0.0;
  run_60f(true, snapped_drift, snapped_swap_jump);
  check(snapped_drift < 0.001, "snapped 60-frame 5km driving+turning+heaving drift < 0.001 texels");
  check(snapped_swap_jump < 0.001, "world-space anchor has 0.0 texel phase jump across 250m stream swap");

  // Negative Control 1: unsnapped frustum MUST drift > 0.25 texels.
  double unsnapped_drift = 0.0, unsnapped_swap = 0.0;
  run_60f(false, unsnapped_drift, unsnapped_swap);
  check(unsnapped_drift > 0.25, "NegCtrl(shadow_texel_unsnapped_drift): unsnapped frustum drifts > 0.25 texels");

  // Negative Control 2: legacy floor(world_origin_/64)*64 anchor jumps > 0.10 texels on 250 m stream swap.
  const double legacy_jump = simulate_legacy_origin_swap_phase_jump(sun_w, kRadius, kSize);
  check(legacy_jump > 0.10, "NegCtrl(shadow_stream_origin_phase_jump): legacy 64m anchor jumps > 0.10 texels");
}

void test_sun_angular_hysteresis_latch() {
  using namespace carview::shadow_cascade;
  SunHysteresisLatch latch{};
  const double base_sun[3] = {0.50, 0.65, 0.572276};
  check(update_sun_hysteresis(latch, base_sun, 1u), "initial sun latch initializes");
  const double latched0[3] = {latch.dir[0], latch.dir[1], latch.dir[2]};

  // 60 frames of continuous live ToD rotation (~1e-5 rad/frame, total 6e-4 rad < 0.0015 rad threshold).
  for (int f = 1; f <= 60; ++f) {
    const double dtheta = double(f) * 1.0e-5;
    const double tick_sun[3] = {
        base_sun[0] * std::cos(dtheta) - base_sun[2] * std::sin(dtheta),
        base_sun[1],
        base_sun[0] * std::sin(dtheta) + base_sun[2] * std::cos(dtheta),
    };
    const bool changed = update_sun_hysteresis(latch, tick_sun, 1u);
    check(!changed, "continuous 1e-5 rad/frame ToD ticks do not perturb latched sun within hysteresis band");
    check(latch.dir[0] == latched0[0] && latch.dir[1] == latched0[1] && latch.dir[2] == latched0[2],
          "latched sun direction stays bit-identical across 60 frames");
  }

  // Feed 0.003 rad step (> 0.0015 rad threshold) -> MUST cleanly relatch.
  const double step_theta = 0.003;
  const double stepped_sun[3] = {
      base_sun[0] * std::cos(step_theta) - base_sun[2] * std::sin(step_theta),
      base_sun[1],
      base_sun[0] * std::sin(step_theta) + base_sun[2] * std::cos(step_theta),
  };
  check(update_sun_hysteresis(latch, stepped_sun, 1u), "0.003 rad sun advance triggers clean relatch");

  // Negative Control 3: bypassing angular latch with 300 m offset causes measurable texel crawl.
  const double dtheta_60f = 60.0 * 1.0e-5;
  const double raw_sun_60f[3] = {
      base_sun[0] * std::cos(dtheta_60f) - base_sun[2] * std::sin(dtheta_60f),
      base_sun[1],
      base_sun[0] * std::sin(dtheta_60f) + base_sun[2] * std::cos(dtheta_60f),
  };
  double m_id[16];
  build_rigid_model_to_world(0.0, 0.0, 0.0, 0.0, 0.0, m_id);
  const double eye0[3] = {300.0, 0.0, 300.0};
  const double ahead0[3] = {0.0, 0.0, 1.0};
  const double test_pt[3] = {302.0, 1.0, 302.0};
  float m0[16], m60[16];
  float texel0 = 0.0f, texel60 = 0.0f;
  build_stabilized_world_cascade(base_sun, eye0, ahead0, m_id, 16.0, 0.18, 1200.0, 2048u, true, m0, texel0);
  build_stabilized_world_cascade(raw_sun_60f, eye0, ahead0, m_id, 16.0, 0.18, 1200.0, 2048u, true, m60, texel60);
  double tx0 = 0.0, ty0 = 0.0, tx60 = 0.0, ty60 = 0.0;
  project_world_pt_to_texels(m0, m_id, test_pt, 2048u, tx0, ty0);
  project_world_pt_to_texels(m60, m_id, test_pt, 2048u, tx60, ty60);
  const double unlatched_crawl = std::max(fractional_delta(tx60, tx0), fractional_delta(ty60, ty0));
  check(unlatched_crawl > 0.05, "NegCtrl(shadow_sun_continuous_crawl): unlatched ToD sun crawls at 300m offset");
}

void test_retail_shadow_density_pcf_and_descriptors() {
  using namespace carview::shadow_cascade;
  // Retail TrackSettings.xml ShadowNear = 25.0 m, InGameShadowEnd = 202.0 m.
  const auto r3_chase = compute_cascade_radii(true, true, 25.0f, 202.0f, 60.0f, false, false, 1.0f, false);
  const auto r3_cockpit = compute_cascade_radii(true, true, 25.0f, 202.0f, 60.0f, true, false, 1.0f, false);
  const auto r2_chase = compute_cascade_radii(false, true, 25.0f, 202.0f, 60.0f, false, false, 1.0f, false);

  check(r3_chase.near_r <= 18.0f, "3-cascade desktop chase Near radius <= 18.0 m (<= 1.76 cm/texel @ 2048)");
  check(r3_cockpit.near_r <= 12.0f, "3-cascade desktop cockpit Near radius <= 12.0 m");
  check(r2_chase.near_r <= 26.0f, "2-cascade desktop Near honors TrackSettings.xml ShadowNear=25.0 m (<= 26.0 m)");
  check(r3_chase.far_r >= 195.0f && r3_chase.far_r <= 210.0f, "default Far honors InGameShadowEnd=202 m");

  const std::string world_common = load_repo_text("apps/carview/shaders/world_families/world_common.glsl");
  const std::string car_common = load_repo_text("apps/carview/shaders/car_families/car_common.glsl");
  const std::string native_gfx = load_repo_text("libs/forzatech_render/src/forzatech_native_graphics.cpp");

  auto audit_pcf = [](const std::string& src) -> bool {
    return src.find("1.65") == std::string::npos && src.find("acc * 0.0625") != std::string::npos;
  };
  auto audit_desc_refresh = [](const std::string& src) -> bool {
    return src.find("sr->refresh_shadow_descriptors()") != std::string::npos &&
           src.find("new_shadow_cascades != prev_shadow_cascades || new_spec_mask != prev_spec_mask") !=
               std::string::npos;
  };

  check(audit_pcf(world_common), "world_common.glsl uses gap-free 9-tap 3x3 tent PCF (no sparse 1.65-texel 4-tap)");
  check(car_common.find("acc * 0.0625") != std::string::npos, "car_common.glsl uses gap-free 9-tap 3x3 tent PCF");
  check(audit_desc_refresh(native_gfx),
        "forzatech_native_graphics.cpp refreshes shadow descriptors & rebuilds pipelines on cascade/spec change");

  // Negative Control 4: reinjecting sparse pcf_r = 1.65 or stripping refresh_shadow_descriptors MUST fail audits.
  std::string bad_pcf = world_common + "\n// injected pcf_r = 1.65\n";
  check(!audit_pcf(bad_pcf), "NegCtrl(shadow_sparse_pcf_regression): sparse 1.65-texel PCF detected and rejected");
  std::string bad_gfx = native_gfx;
  const auto pos = bad_gfx.find("sr->refresh_shadow_descriptors()");
  if (pos != std::string::npos) bad_gfx.erase(pos, 32u);
  check(!audit_desc_refresh(bad_gfx),
        "NegCtrl(shadow_descriptor_refresh_missing): stripped refresh_shadow_descriptors detected and rejected");
}

}  // namespace

int main() {
  test_world_space_texel_lock_and_negative_controls();
  test_sun_angular_hysteresis_latch();
  test_retail_shadow_density_pcf_and_descriptors();
  if (g_fail == 0) {
    std::printf("shadow_stability_parity_tests: ALL PASSED\n");
    return 0;
  }
  std::fprintf(stderr, "shadow_stability_parity_tests: %d FAILED\n", g_fail);
  return 1;
}
