// Source & math parity audits for Issue 3B: 1:1 TU4 HUD minimap (negative controls included).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace minimap_parity_audit {

template <typename AuditFn, typename CheckFn>
bool audit_minimap_sources(const std::string& dm_h, const std::string& dm_cpp, const std::string& hud_cpp,
                           AuditFn make_res, CheckFn check_fn) {
  auto fail = [&](const char* msg) { return make_res(false, msg); };
  auto ok = [&]() { return make_res(true, ""); };

  auto check_dm_h = [&](const std::string& s) {
    if (s.find("kMinimapCotHalfFov = 1.92098213") == std::string::npos ||
        s.find("kMinimapCarNdcY = 0.313045") == std::string::npos ||
        s.find("kMinimapBaseRangeM = 179.778") == std::string::npos ||
        s.find("unproject_radar(") == std::string::npos) {
      return fail("minimap_camera_constants_missing");
    }
    return ok();
  };
  auto check_dm_cpp = [&](const std::string& s) {
    if (s.find("106.0f / 112.0f") != std::string::npos) return fail("minimap_stale_ppm_shrinkage");
    if (s.find("unproject_radar(px, py, wx, wz)") == std::string::npos &&
        s.find("const double rgt_scale = w_clip / kMinimapCotHalfFov;") == std::string::npos) {
      return fail("minimap_ellipse_stale_proj");
    }
    if (s.find("{14, 72, 24, 210}") != std::string::npos) return fail("minimap_invented_route_casing");
    if (s.find("outer * 0.22f") == std::string::npos) return fail("minimap_feather_width_mismatch");
    if (s.find("double(size_) / 256.0") == std::string::npos) return fail("minimap_feather_not_res_scaled");
    if (s.find("horizon_fade") == std::string::npos || s.find("fill_a * horizon_fade") == std::string::npos) {
      return fail("minimap_ellipse_missing_horizon_fade");
    }
    return ok();
  };
  auto check_hud_cpp = [&](const std::string& s) {
    if (s.find("constexpr uint32_t kMinimapPx = 512u;") == std::string::npos) return fail("minimap_px_below_512");
    if (s.find("rgba(255, 206, 48, 245)") != std::string::npos ||
        s.find("rgba(74, 238, 97, 255)") == std::string::npos) {
      return fail("minimap_checkpoint_not_retail_green");
    }
    if (s.find("const float hs = 16.0f * s * sc;") == std::string::npos) return fail("minimap_checkpoint_size_wrong");
    if (s.find("carview::kMinimapBaseRangeM") == std::string::npos) return fail("minimap_range_not_canonical");
    if (s.find("const float base_hw = 18.0f * s;") == std::string::npos) return fail("minimap_chevron_hw_wrong");
    if (s.find("draw_world_nametags(") == std::string::npos) return fail("minimap_nametags_not_delegated");
    return ok();
  };

  check_fn(check_dm_h(dm_h).ok, "minimap_parity: driving_minimap.h constants/unproject");
  check_fn(check_dm_cpp(dm_cpp).ok, "minimap_parity: driving_minimap.cpp exact math & no casing");
  check_fn(check_hud_cpp(hud_cpp).ok, "minimap_parity: forzatech_hud.cpp 512px/checkpoint/range/chevron");

  // Negative controls: deliberately inject each defect and verify audit catches it.
  check_fn(!check_dm_h("").ok, "negative control: missing camera constants must fail");
  check_fn(!check_dm_cpp("106.0f / 112.0f unproject_radar(px, py, wx, wz) outer * 0.22f double(size_) / 256.0").ok,
           "negative control: stale 106/112 ppm shrinkage must fail");
  check_fn(!check_dm_cpp("unproject_radar(px, py, wx, wz) {14, 72, 24, 210} outer * 0.22f double(size_) / 256.0").ok,
           "negative control: invented dark-green route casing must fail");
  check_fn(!check_dm_cpp("outer * 0.22f double(size_) / 256.0").ok,
           "negative control: stale ellipse unprojection must fail");
  check_fn(!check_hud_cpp("constexpr uint32_t kMinimapPx = 256u; rgba(74, 238, 97, 255)").ok,
           "negative control: 256px blurry desktop minimap must fail");
  check_fn(!check_hud_cpp("constexpr uint32_t kMinimapPx = 512u; rgba(255, 206, 48, 245) rgba(74, 238, 97, 255)").ok,
           "negative control: yellow checkpoint marker must fail");
  // Numerical round-trip check matching DrivingMinimapProjection::project/unproject_radar equations.
  constexpr double kCotHalfFov = 1.92098213, kCosPitch = 0.93969262, kCotSinPitch = 0.65701458, kCarNdcY = 0.313045;
  constexpr double kRange = 179.778;
  const double w0 = kRange * kCotHalfFov;
  auto proj = [&](double fwd, double rgt, double& rx, double& ry) {
    const double wc = std::max(w0 * 0.25, kCosPitch * fwd + w0);
    rx = (kCotHalfFov * rgt) / wc;
    ry = -((kCotSinPitch * fwd - kCarNdcY * w0) / wc);
  };
  auto unproj = [&](double rx, double ry, double& fwd, double& rgt) {
    const double denom = kCotSinPitch + ry * kCosPitch;
    fwd = ((kCarNdcY - ry) * w0) / denom;
    const double wc = std::max(w0 * 0.25, kCosPitch * fwd + w0);
    rgt = (rx * wc) / kCotHalfFov;
  };
  double rx = 0.0, ry = 0.0, uf = 0.0, ur = 0.0;
  proj(0.0, 0.0, rx, ry);
  check_fn(std::fabs(rx) < 1e-6 && std::fabs(ry - kCarNdcY) < 1e-6, "minimap_parity: player anchor at (0, +0.313045)");
  proj(85.0, -42.0, rx, ry);
  unproj(rx, ry, uf, ur);
  check_fn(std::fabs(uf - 85.0) < 1e-6 && std::fabs(ur + 42.0) < 1e-6, "minimap_parity: unproject round-trip < 1e-6 m");
  // Verify canonical 1280x720 player chevron screen anchor matches 4K f23185 (180.7, 518.7).
  proj(0.0, 0.0, rx, ry);
  const double anchor_y = (720.0 - 234.0) + ry * 104.0;
  check_fn(std::fabs(anchor_y - 518.56) < 0.1, "minimap_parity: 720p chevron anchor y == 518.56");
  // Verify outer top/bottom/left/right edge rows hit alpha == 0 under feather_minimap geometry.
  constexpr uint32_t kS = 512u;
  constexpr float kHalf = 0.5f * float(kS), kOuter = kHalf - 1.5f;
  for (uint32_t x = 0u; x < kS; ++x) {
    const float dx = float(x) + 0.5f - kHalf, dy_top = 0.5f - kHalf, dy_bot = float(kS - 1u) + 0.5f - kHalf;
    check_fn(dx * dx + dy_top * dy_top >= kOuter * kOuter, "minimap_parity: top row alpha must be 0");
    check_fn(dx * dx + dy_bot * dy_bot >= kOuter * kOuter, "minimap_parity: bottom row alpha must be 0");
  }
  // Verify barn-find horizon fade reaches 0 cleanly before unproject_radar's 8*range_m cutoff.
  const double py_edge = (kCarNdcY * kCotHalfFov - 7.5 * kCotSinPitch) / (kCotHalfFov + 7.5 * kCosPitch);
  const double denom_e = kCotSinPitch + py_edge * kCosPitch;
  const double fwd_e = ((kCarNdcY - py_edge) * w0) / denom_e;
  const float hf_edge = std::clamp(float((kRange * 7.5 - fwd_e) / (kRange * 5.0)), 0.0f, 1.0f);
  check_fn(hf_edge <= 0.01f && fwd_e < kRange * 8.0, "minimap_parity: ellipse horizon fade hits 0 before far cutoff");
  // Negative control: un-faded ellipse must fail audit.
  check_fn(!check_dm_cpp("unproject_radar(px, py, wx, wz) outer * 0.22f double(size_) / 256.0").ok,
           "negative control: ellipse without horizon_fade must fail");
  return true;
}

}  // namespace minimap_parity_audit
