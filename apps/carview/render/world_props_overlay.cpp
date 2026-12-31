// Dynamic world-space overlay geometry builder for Showroom::set_world_overlay.
#include "render/world_props_overlay.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <unordered_set>

#include "shift/core/string_utils.h"
#include "world/open_world_async_streamer.h"

namespace carview {

std::vector<std::array<float, 4>> collect_world_hub_searchlight_anchors(const void* host_key);

namespace {

using V3 = std::array<float, 3>;

uint8_t f_to_u8(float v) {
  return uint8_t(std::clamp(int(std::lround(v * 255.0f)), 0, 255));
}

int8_t pack_n8(float v) {
  return int8_t(std::clamp(int(std::lround(std::clamp(v, -1.0f, 1.0f) * 127.0f)), -127, 127));
}

WorldVertex make_wv(const V3& p, const V3& n, std::array<uint8_t, 4> rgba, float u = 0.0f, float v = 0.0f) {
  WorldVertex wv{};
  wv.position[0] = p[0];
  wv.position[1] = p[1];
  wv.position[2] = p[2];
  wv.normal[0] = pack_n8(n[0]);
  wv.normal[1] = pack_n8(n[1]);
  wv.normal[2] = pack_n8(n[2]);
  wv.normal[3] = 0;
  wv.uv0[0] = u;
  wv.uv0[1] = v;
  wv.uv1[0] = u;
  wv.uv1[1] = v;
  wv.colour[0] = rgba[0];
  wv.colour[1] = rgba[1];
  wv.colour[2] = rgba[2];
  wv.colour[3] = rgba[3];
  return wv;
}

void push_quad(std::vector<WorldVertex>& out, const V3& a, const V3& b, const V3& c, const V3& d, const V3& n,
               std::array<uint8_t, 4> rgba) {
  // Keep non-driving-line overlay UVs away from (0, 0) / +-1 so Showroom::set_world_overlay
  // never misclassifies prop/ocean quads as a 3D driving-line ribbon.
  out.push_back(make_wv(a, n, rgba, 0.25f, 0.25f));
  out.push_back(make_wv(b, n, rgba, 0.75f, 0.25f));
  out.push_back(make_wv(c, n, rgba, 0.75f, 0.75f));
  out.push_back(make_wv(a, n, rgba, 0.25f, 0.25f));
  out.push_back(make_wv(c, n, rgba, 0.75f, 0.75f));
  out.push_back(make_wv(d, n, rgba, 0.25f, 0.75f));
}

void push_box(std::vector<WorldVertex>& out, const V3& center, float yaw_rad, const V3& half_ext,
              std::array<uint8_t, 4> rgba) {
  const float cy = std::cos(yaw_rad), sy = std::sin(yaw_rad);
  auto xform = [&](float lx, float ly, float lz) -> V3 {
    return {center[0] + cy * lx + sy * lz, center[1] + ly, center[2] - sy * lx + cy * lz};
  };
  const float hx = half_ext[0], hy = half_ext[1], hz = half_ext[2];
  const V3 p000 = xform(-hx, -hy, -hz), p100 = xform(hx, -hy, -hz);
  const V3 p110 = xform(hx, hy, -hz), p010 = xform(-hx, hy, -hz);
  const V3 p001 = xform(-hx, -hy, hz), p101 = xform(hx, -hy, hz);
  const V3 p111 = xform(hx, hy, hz), p011 = xform(-hx, hy, hz);
  push_quad(out, p001, p101, p111, p011, {sy, 0.0f, cy}, rgba);
  push_quad(out, p100, p000, p010, p110, {-sy, 0.0f, -cy}, rgba);
  push_quad(out, p101, p100, p110, p111, {cy, 0.0f, -sy}, rgba);
  push_quad(out, p000, p001, p011, p010, {-cy, 0.0f, sy}, rgba);
  push_quad(out, p011, p111, p110, p010, {0.0f, 1.0f, 0.0f}, rgba);
}

void append_skid_ribbon(std::span<const world::SkidVertex> src, double origin_x, double origin_z, float y_lift,
                        bool is_driving_line, std::vector<WorldVertex>& out) {
  const size_t n = (src.size() / 3u) * 3u;
  for (size_t i = 0; i < n; ++i) {
    const auto& s = src[i];
    const float u = is_driving_line ? s.uv[0] : 0.5f;
    const float v = is_driving_line ? s.uv[1] : 0.5f;
    out.push_back(make_wv({float(double(s.pos[0]) - origin_x), s.pos[1] + y_lift, float(double(s.pos[2]) - origin_z)},
                          s.normal, s.rgba, u, v));
  }
}

float smoothstep_f(float edge0, float edge1, float x) {
  const float t = std::clamp((x - edge0) / std::max(edge1 - edge0, 1e-4f), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

std::array<uint8_t, 4> ocean_vertex_rgba(float vx, float vz, float cx, float cz, const std::array<float, 3>& deep_rgb,
                                         float night_factor, bool has_horizon_fog,
                                         const std::array<float, 3>& horizon_fog_lin) {
  const float dist = std::hypot(vx - cx, vz - cz);
  const float n = std::clamp(night_factor, 0.0f, 1.0f);
  // Keep near shoreline clear for real animated coastal water, and dissolve alpha to 0 before the
  // horizon so kFlagUnlitVertexColor never renders a dark fogless band against the sky dome.
  const float near_in = smoothstep_f(180.0f, 440.0f, dist);
  const float far_out = 1.0f - smoothstep_f(900.0f, 2350.0f, dist);
  const float alpha = (0.55f - 0.18f * n) * near_in * far_out;
  const float haze_t = smoothstep_f(320.0f, 2100.0f, dist);
  // Compensate for world_frag.glsl pow(v_colour.rgb, 2.2) in daylight, and dissolve into the live
  // Time-of-Day horizon fog color so dawn, noon, golden hour, and night horizons match seamlessly.
  const std::array<float, 3> day_sea{
      std::max(deep_rgb[0], 0.26f),
      std::max(deep_rgb[1], 0.54f),
      std::max(deep_rgb[2], 0.72f),
  };
  constexpr std::array<float, 3> kDayHaze{0.66f, 0.78f, 0.88f};
  constexpr std::array<float, 3> kNightSea{0.04f, 0.07f, 0.14f};
  constexpr std::array<float, 3> kNightHaze{0.06f, 0.09f, 0.16f};
  std::array<float, 3> rgb{};
  for (size_t k = 0; k < 3u; ++k) {
    const float sea_k = day_sea[k] + (kNightSea[k] - day_sea[k]) * n;
    const float fb_haze = kDayHaze[k] + (kNightHaze[k] - kDayHaze[k]) * n;
    const float tod_haze =
        has_horizon_fog ? std::pow(std::clamp(horizon_fog_lin[k], 0.0f, 1.0f), 1.0f / 2.2f) : fb_haze;
    const float haze_k = has_horizon_fog ? (fb_haze * 0.25f + tod_haze * 0.75f) : fb_haze;
    rgb[k] = sea_k + (haze_k - sea_k) * haze_t;
  }
  return {f_to_u8(rgb[0]), f_to_u8(rgb[1]), f_to_u8(rgb[2]), f_to_u8(alpha)};
}

void append_ocean_grid(float sea_y, const std::array<float, 3>& deep_rgb, float night_factor, bool has_horizon_fog,
                       const std::array<float, 3>& horizon_fog_lin, double origin_x, double origin_z,
                       const V3& eye_world, std::vector<WorldVertex>& out) {
  constexpr int kGrid = 8;
  constexpr float kHalfSpan = 2600.0f;
  const float cx = float(double(eye_world[0]) - origin_x);
  const float cz = float(double(eye_world[2]) - origin_z);
  const float step = (2.0f * kHalfSpan) / float(kGrid);
  const V3 up{0.0f, 1.0f, 0.0f};
  for (int ix = 0; ix < kGrid; ++ix) {
    const float x0 = cx - kHalfSpan + step * float(ix);
    const float x1 = x0 + step;
    for (int iz = 0; iz < kGrid; ++iz) {
      const float z0 = cz - kHalfSpan + step * float(iz);
      const float z1 = z0 + step;
      const auto c00 = ocean_vertex_rgba(x0, z0, cx, cz, deep_rgb, night_factor, has_horizon_fog, horizon_fog_lin);
      const auto c10 = ocean_vertex_rgba(x1, z0, cx, cz, deep_rgb, night_factor, has_horizon_fog, horizon_fog_lin);
      const auto c11 = ocean_vertex_rgba(x1, z1, cx, cz, deep_rgb, night_factor, has_horizon_fog, horizon_fog_lin);
      const auto c01 = ocean_vertex_rgba(x0, z1, cx, cz, deep_rgb, night_factor, has_horizon_fog, horizon_fog_lin);
      if (c00[3] == 0u && c10[3] == 0u && c11[3] == 0u && c01[3] == 0u) continue;
      // Non-(0,0) UVs prevent Showroom::set_world_overlay from treating ocean quads as a driving line.
      out.push_back(make_wv({x0, sea_y, z0}, up, c00, 0.25f, 0.25f));
      out.push_back(make_wv({x1, sea_y, z0}, up, c10, 0.75f, 0.25f));
      out.push_back(make_wv({x1, sea_y, z1}, up, c11, 0.75f, 0.75f));
      out.push_back(make_wv({x0, sea_y, z0}, up, c00, 0.25f, 0.25f));
      out.push_back(make_wv({x1, sea_y, z1}, up, c11, 0.75f, 0.75f));
      out.push_back(make_wv({x0, sea_y, z1}, up, c01, 0.25f, 0.75f));
    }
  }
}

void append_checkpoints(const std::vector<CheckpointArchGpuPose>& cps, double origin_x, double origin_z,
                        std::vector<WorldVertex>& out) {
  for (const auto& cp : cps) {
    const float cx = float(double(cp.center[0]) - origin_x);
    const float cy = cp.center[1];
    const float cz = float(double(cp.center[2]) - origin_z);
    const float hw = std::clamp(cp.width_m * 0.5f, 3.0f, 22.0f);
    const float h = cp.is_finish ? 7.2f : 5.4f;
    const float cyaw = std::cos(cp.heading_rad), syaw = std::sin(cp.heading_rad);
    const std::array<uint8_t, 4> pillar_col =
        cp.is_finish ? std::array<uint8_t, 4>{245, 210, 48, 240}
                     : std::array<uint8_t, 4>{f_to_u8(cp.accent_rgb[0]), f_to_u8(cp.accent_rgb[1]),
                                              f_to_u8(cp.accent_rgb[2]), 235};
    const V3 left_p{cx - cyaw * hw, cy + h * 0.5f, cz + syaw * hw};
    const V3 right_p{cx + cyaw * hw, cy + h * 0.5f, cz - syaw * hw};
    push_box(out, left_p, cp.heading_rad, {0.35f, h * 0.5f, 0.35f}, pillar_col);
    push_box(out, right_p, cp.heading_rad, {0.35f, h * 0.5f, 0.35f}, pillar_col);
    push_box(out, {cx, cy + h - 0.55f, cz}, cp.heading_rad, {hw + 0.35f, 0.55f, 0.25f}, pillar_col);
  }
}

void append_festival_banners(const std::vector<FestivalBannerGpuPose>& banners, double origin_x, double origin_z,
                             float real_time_sec, std::vector<WorldVertex>& out) {
  for (const auto& bn : banners) {
    const float cx = float(double(bn.position[0]) - origin_x);
    const float cy = bn.position[1];
    const float cz = float(double(bn.position[2]) - origin_z);
    const float h = std::clamp(bn.height_m, 2.5f, 16.0f);
    const float flutter = std::sin(real_time_sec * 3.8f + bn.sway_rad) * 0.22f;
    const std::array<uint8_t, 4> col =
        bn.style == 0 ? std::array<uint8_t, 4>{255, 68, 128, 235} : std::array<uint8_t, 4>{38, 214, 245, 235};
    push_box(out, {cx, cy + h * 0.5f, cz}, bn.yaw_rad, {0.09f, h * 0.5f, 0.09f}, {225, 225, 230, 240});
    push_box(out, {cx + flutter * 0.35f, cy + h * 0.72f, cz}, bn.yaw_rad + flutter * 0.25f, {0.90f, h * 0.26f, 0.06f},
             col);
  }
}

void append_event_balloons(const std::vector<EventBalloonGpuPose>& balloons, float night_factor, double origin_x,
                           double origin_z, const V3& eye_world, float real_time_sec, std::vector<WorldVertex>& out) {
  // Render only regional festival hub marker balloons (pink); race/bucket balloons come from streamed .pgeo props.
  const float ex = float(double(eye_world[0]) - origin_x);
  const float ez = float(double(eye_world[2]) - origin_z);
  const float n = std::clamp(night_factor, 0.0f, 1.0f);
  const float lit = 1.0f - 0.58f * n;
  constexpr float kMinDist2 = 60.0f * 60.0f;
  constexpr float kMaxDist2 = 760.0f * 760.0f;
  constexpr int kSegs = 10;
  constexpr float kTwoPi = 6.2831853f;
  size_t emitted = 0u;
  for (const auto& b : balloons) {
    if (!(b.color_rgb[0] > 0.85f && b.color_rgb[2] > 0.40f)) continue;
    const float cx = float(double(b.base_pos[0]) - origin_x);
    const float cz = float(double(b.base_pos[2]) - origin_z);
    const float dx = cx - ex;
    const float dz = cz - ez;
    const float d2 = dx * dx + dz * dz;
    if (d2 < kMinDist2 || d2 > kMaxDist2) continue;
    const float dist = std::sqrt(d2);
    const float fade = smoothstep_f(60.0f, 110.0f, dist) * (1.0f - smoothstep_f(580.0f, 760.0f, dist));
    if (fade <= 0.02f) continue;

    // Orient balloon disc billboard-like toward the camera horizontally so it reads cleanly from any road.
    const float inv_d = 1.0f / std::max(dist, 1.0f);
    const float fwd_x = -dx * inv_d;
    const float fwd_z = -dz * inv_d;
    const float right_x = -fwd_z;
    const float right_z = fwd_x;
    const float bob = std::sin(real_time_sec * 1.15f + b.phase) * 0.75f;
    const float base_y = b.base_pos[1];
    const float top_y = base_y + b.tether_height_m + bob;
    const float r = b.radius_m * (0.85f + 0.35f * smoothstep_f(140.0f, 520.0f, dist));

    // Slender vertical tether line.
    const float tw = 0.14f;
    const std::array<uint8_t, 4> tether_col{f_to_u8(0.76f * lit), f_to_u8(0.80f * lit), f_to_u8(0.86f * lit),
                                            f_to_u8(0.45f * fade)};
    push_quad(out, {cx - right_x * tw, base_y, cz - right_z * tw}, {cx + right_x * tw, base_y, cz + right_z * tw},
              {cx + right_x * tw, top_y - r * 1.15f, cz + right_z * tw},
              {cx - right_x * tw, top_y - r * 1.15f, cz - right_z * tw}, {fwd_x, 0.0f, fwd_z}, tether_col);

    // Tethered Horizon teardrop marker pin (circular head + pointed lower tail + bold white 'H').
    const std::array<uint8_t, 4> pin_col{f_to_u8(0.95f * lit), f_to_u8(0.14f * lit), f_to_u8(0.47f * lit),
                                         f_to_u8(0.95f * fade)};
    const std::array<uint8_t, 4> h_col{f_to_u8(0.96f * lit), f_to_u8(0.97f * lit), f_to_u8(0.99f * lit),
                                       f_to_u8(0.97f * fade)};
    const float tip_y = top_y - r * 1.68f;
    const V3 ctr{cx, top_y, cz};
    const V3 nrm{fwd_x, 0.0f, fwd_z};
    for (int s = 0; s < kSegs; ++s) {
      const float a0 = kTwoPi * float(s) / float(kSegs);
      const float a1 = kTwoPi * float(s + 1) / float(kSegs);
      const V3 p0{cx + right_x * (std::cos(a0) * r), top_y + std::sin(a0) * r, cz + right_z * (std::cos(a0) * r)};
      const V3 p1{cx + right_x * (std::cos(a1) * r), top_y + std::sin(a1) * r, cz + right_z * (std::cos(a1) * r)};
      out.push_back(make_wv(ctr, nrm, pin_col, 0.5f, 0.5f));
      out.push_back(make_wv(p0, nrm, pin_col, 0.75f, 0.5f));
      out.push_back(make_wv(p1, nrm, pin_col, 0.5f, 0.75f));
    }
    const V3 tip{cx, tip_y, cz};
    const float tail_y = top_y - r * 0.42f;
    const float tail_rx = r * 0.88f;
    out.push_back(make_wv({cx - right_x * tail_rx, tail_y, cz - right_z * tail_rx}, nrm, pin_col, 0.25f, 0.25f));
    out.push_back(make_wv(tip, nrm, pin_col, 0.5f, 0.75f));
    out.push_back(make_wv({cx + right_x * tail_rx, tail_y, cz + right_z * tail_rx}, nrm, pin_col, 0.75f, 0.25f));

    auto push_h_bar = [&](float u0, float v0, float u1, float v1) {
      const float off_x = fwd_x * 0.12f;
      const float off_z = fwd_z * 0.12f;
      const V3 q0{cx + right_x * u0 + off_x, top_y + v0, cz + right_z * u0 + off_z};
      const V3 q1{cx + right_x * u1 + off_x, top_y + v0, cz + right_z * u1 + off_z};
      const V3 q2{cx + right_x * u1 + off_x, top_y + v1, cz + right_z * u1 + off_z};
      const V3 q3{cx + right_x * u0 + off_x, top_y + v1, cz + right_z * u0 + off_z};
      push_quad(out, q0, q1, q2, q3, nrm, h_col);
    };
    push_h_bar(-r * 0.36f, -r * 0.42f, -r * 0.12f, r * 0.42f);
    push_h_bar(r * 0.12f, -r * 0.42f, r * 0.36f, r * 0.42f);
    push_h_bar(-r * 0.14f, -r * 0.11f, r * 0.14f, r * 0.11f);
    if (++emitted >= 8u) break;
  }
}

void push_beam_quad(std::vector<WorldVertex>& out, const V3& a, const V3& b, const V3& c, const V3& d, const V3& n,
                    std::array<uint8_t, 4> ca, std::array<uint8_t, 4> cb, std::array<uint8_t, 4> cc,
                    std::array<uint8_t, 4> cd) {
  out.push_back(make_wv(a, n, ca, 0.25f, 0.25f));
  out.push_back(make_wv(b, n, cb, 0.75f, 0.25f));
  out.push_back(make_wv(c, n, cc, 0.75f, 0.75f));
  out.push_back(make_wv(a, n, ca, 0.25f, 0.25f));
  out.push_back(make_wv(c, n, cc, 0.75f, 0.75f));
  out.push_back(make_wv(d, n, cd, 0.25f, 0.75f));
}

V3 vnorm3(const V3& v) {
  const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  return l > 1e-5f ? V3{v[0] / l, v[1] / l, v[2] / l} : V3{1.0f, 0.0f, 0.0f};
}

V3 vcross3(const V3& a, const V3& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

uint64_t quantize_xz_key(float x, float z, float cell_m) {
  const int64_t qx = static_cast<int64_t>(std::llround(x / cell_m));
  const int64_t qz = static_cast<int64_t>(std::llround(z / cell_m));
  return (uint64_t(qx & 0xFFFFFFFFll) << 32u) ^ uint64_t(qz & 0xFFFFFFFFll);
}

struct SearchlightAnchor {
  V3 pos{};
  float yaw = 0.0f;
  float phase = 0.0f;
  float length_m = 130.0f;
  float dist2 = 0.0f;
  size_t color_idx = 0u;
};

void emit_sweeping_searchlight(const SearchlightAnchor& sl, float night_fade, double origin_x, double origin_z,
                               float real_time_sec, std::vector<WorldVertex>& out) {
  static constexpr std::array<std::array<float, 3>, 4> kBeamPal{{
      {0.72f, 0.84f, 0.98f},
      {0.80f, 0.88f, 1.00f},
      {0.68f, 0.78f, 0.96f},
      {0.76f, 0.82f, 0.96f},
  }};
  const float dist = std::sqrt(sl.dist2);
  const float dist_fade = 1.0f - smoothstep_f(650.0f, 950.0f, dist);
  const float peak = 0.055f * night_fade * dist_fade;
  if (peak <= 0.006f) return;

  const float az = sl.yaw + std::sin(real_time_sec * 0.72f + sl.phase) * 0.95f;
  const float tilt = 0.24f + 0.22f * std::cos(real_time_sec * 0.95f + sl.phase * 1.4f);
  const float st = std::sin(tilt), ct = std::cos(tilt);
  const V3 bdir{std::sin(az) * st, ct, std::cos(az) * st};
  const V3 ref = (std::fabs(bdir[2]) < 0.92f) ? V3{0.0f, 0.0f, 1.0f} : V3{1.0f, 0.0f, 0.0f};
  const V3 side1 = vnorm3(vcross3(bdir, ref));
  const V3 side2 = vnorm3(vcross3(bdir, side1));

  const V3 base{float(double(sl.pos[0]) - origin_x), sl.pos[1], float(double(sl.pos[2]) - origin_z)};
  const V3 mid{base[0] + bdir[0] * (sl.length_m * 0.32f), base[1] + bdir[1] * (sl.length_m * 0.32f),
               base[2] + bdir[2] * (sl.length_m * 0.32f)};
  const V3 tip{base[0] + bdir[0] * sl.length_m, base[1] + bdir[1] * sl.length_m, base[2] + bdir[2] * sl.length_m};

  const auto& rgb = kBeamPal[sl.color_idx % kBeamPal.size()];
  const uint8_t cr = f_to_u8(rgb[0]), cg = f_to_u8(rgb[1]), cb = f_to_u8(rgb[2]);
  const std::array<uint8_t, 4> c_base{cr, cg, cb, f_to_u8(peak)};
  const std::array<uint8_t, 4> c_mid{cr, cg, cb, f_to_u8(peak * 0.62f)};
  const std::array<uint8_t, 4> c_zero{cr, cg, cb, 0u};

  constexpr float kRBase = 0.45f, kRMid = 1.65f, kRTip = 3.80f;
  for (int card = 0; card < 2; ++card) {
    const V3& sd = (card == 0) ? side1 : side2;
    const V3& nrm = (card == 0) ? side2 : side1;
    auto off = [&](const V3& p, float r) -> V3 { return {p[0] + sd[0] * r, p[1] + sd[1] * r, p[2] + sd[2] * r}; };
    push_beam_quad(out, off(base, -kRBase), base, mid, off(mid, -kRMid), nrm, c_zero, c_base, c_mid, c_zero);
    push_beam_quad(out, base, off(base, kRBase), off(mid, kRMid), mid, nrm, c_base, c_zero, c_zero, c_mid);
    push_beam_quad(out, off(mid, -kRMid), mid, tip, off(tip, -kRTip), nrm, c_zero, c_mid, c_zero, c_zero);
    push_beam_quad(out, mid, off(mid, kRMid), off(tip, kRTip), tip, nrm, c_mid, c_zero, c_zero, c_zero);
  }
}

void append_festival_searchlights(float night_factor, double origin_x, double origin_z, const V3& eye_world,
                                  float real_time_sec, std::vector<WorldVertex>& out) {
  if (night_factor <= 0.15f) return;
  const float night_fade = smoothstep_f(0.15f, 0.45f, night_factor);
  if (night_fade <= 0.01f) return;

  constexpr float kMaxDist2 = 950.0f * 950.0f;
  thread_local std::vector<SearchlightAnchor> anchors;
  thread_local std::unordered_set<uint64_t> seen;
  anchors.clear();
  seen.clear();

  auto try_add = [&](const V3& p, float yaw, float phase, float len_m, size_t cidx) {
    const float dx = p[0] - eye_world[0], dz = p[2] - eye_world[2];
    const float d2 = dx * dx + dz * dz;
    if (d2 > kMaxDist2 || !std::isfinite(d2)) return;
    if (!seen.insert(quantize_xz_key(p[0], p[2], 6.0f)).second) return;
    anchors.push_back({p, yaw, phase, len_m, d2, cidx});
  };

  struct CachedPropAnchor {
    V3 pos;
    float yaw;
    float phase;
    size_t cidx;
  };
  thread_local uint64_t cached_pgeo_gen = UINT64_MAX;
  thread_local std::vector<CachedPropAnchor> cached_pgeo_anchors;
  const uint64_t cur_gen = world::streamed_pgeo_extras_generation();
  if (cur_gen != cached_pgeo_gen) {
    cached_pgeo_gen = cur_gen;
    cached_pgeo_anchors.clear();
    const auto extras_ptr = world::latest_streamed_pgeo_extras_shared();
    static const world::StreamedPgeoExtras kEmptyExtras{};
    const auto& extras = extras_ptr ? *extras_ptr : kEmptyExtras;
    for (size_t i = 0; i < extras.anim_props.size(); ++i) {
      const auto& ap = extras.anim_props[i];
      if (shift::core::icontains_ascii(ap.pgeo_name, "lightstrobe") ||
          shift::core::icontains_ascii(ap.pgeo_name, "mainstage_lights") ||
          shift::core::icontains_ascii(ap.pgeo_name, "substage_lights") ||
          shift::core::icontains_ascii(ap.pgeo_name, "autoshow_lights") ||
          shift::core::icontains_ascii(ap.pgeo_name, "laser")) {
        cached_pgeo_anchors.push_back({{ap.pos[0], ap.pos[1] + 2.5f, ap.pos[2]}, ap.yaw, float(i) * 1.15f, i});
      }
    }
  }
  for (const auto& a : cached_pgeo_anchors) {
    try_add(a.pos, a.yaw, a.phase, 130.0f, a.cidx);
  }

  static const auto hubs = collect_world_hub_searchlight_anchors(nullptr);
  static constexpr std::array<std::array<float, 2>, 4> kHubRing{{
      {-9.0f, -7.0f},
      {9.0f, -7.0f},
      {-8.0f, 8.0f},
      {8.0f, 8.0f},
  }};
  for (size_t hi = 0; hi < hubs.size(); ++hi) {
    const auto& h = hubs[hi];
    const float dx = h[0] - eye_world[0], dz = h[2] - eye_world[2];
    if (dx * dx + dz * dz > kMaxDist2) continue;
    size_t nearby = 0u;
    for (const auto& a : anchors) {
      const float ax = a.pos[0] - h[0], az = a.pos[2] - h[2];
      if (ax * ax + az * az < 45.0f * 45.0f) ++nearby;
    }
    if (nearby >= 3u) continue;
    const float len_m = (h[3] > 0.5f) ? 145.0f : 125.0f;
    for (size_t k = 0; k < kHubRing.size(); ++k) {
      try_add({h[0] + kHubRing[k][0], h[1] + 4.5f, h[2] + kHubRing[k][1]}, float(k) * 1.57f + float(hi) * 0.6f,
              float(hi * 4u + k) * 1.37f, len_m, hi + k);
    }
  }

  if (anchors.empty()) return;
  constexpr size_t kMaxBeams = 16u;
  if (anchors.size() > kMaxBeams) {
    std::partial_sort(anchors.begin(), anchors.begin() + ptrdiff_t(kMaxBeams), anchors.end(),
                      [](const SearchlightAnchor& a, const SearchlightAnchor& b) { return a.dist2 < b.dist2; });
    anchors.resize(kMaxBeams);
  }
  for (const auto& sl : anchors) {
    emit_sweeping_searchlight(sl, night_fade, origin_x, origin_z, real_time_sec, out);
  }
}

void append_fallback_showcase_rival(const ShowcaseRivalGpuPose& rv, double origin_x, double origin_z,
                                    std::vector<WorldVertex>& out) {
  if (!rv.active) return;
  const float cx = float(double(rv.position[0]) - origin_x);
  const float cy = rv.position[1];
  const float cz = float(double(rv.position[2]) - origin_z);
  const float s = std::clamp(rv.scale, 0.3f, 8.0f);
  const std::array<uint8_t, 4> col =
      rv.kind == 0 ? std::array<uint8_t, 4>{224, 38, 34, 245} : std::array<uint8_t, 4>{210, 214, 224, 245};
  push_box(out, {cx, cy, cz}, rv.yaw_rad, {1.2f * s, 1.1f * s, 6.2f * s}, col);
  if (rv.kind == 0) {
    push_box(out, {cx, cy + 0.2f * s, cz}, rv.yaw_rad, {6.5f * s, 0.22f * s, 1.5f * s}, col);
  }
}

}  // namespace

void WorldPropsOverlay::set_ocean_plane(bool enabled, float sea_level_y, std::array<float, 3> deep_color) {
  ocean_enabled_ = enabled;
  ocean_sea_level_y_ = std::isfinite(sea_level_y) ? sea_level_y : 0.0f;
  for (size_t i = 0; i < 3; ++i) {
    ocean_deep_color_[i] = std::isfinite(deep_color[i]) ? std::clamp(deep_color[i], 0.0f, 1.0f) : 0.0f;
  }
}

void WorldPropsOverlay::set_ocean_night_factor(float night_factor, std::array<float, 3> horizon_fog_rgb) {
  ocean_night_factor_ = std::isfinite(night_factor) ? std::clamp(night_factor, 0.0f, 1.0f) : 0.0f;
  ocean_has_horizon_fog_ = (horizon_fog_rgb[0] >= 0.0f && horizon_fog_rgb[1] >= 0.0f && horizon_fog_rgb[2] >= 0.0f);
  if (ocean_has_horizon_fog_) {
    for (size_t i = 0; i < 3u; ++i)
      ocean_horizon_fog_[i] = std::isfinite(horizon_fog_rgb[i]) ? std::clamp(horizon_fog_rgb[i], 0.0f, 2.0f) : 0.0f;
  }
}

void WorldPropsOverlay::set_checkpoints(std::span<const CheckpointArchGpuPose> checkpoints) {
  checkpoints_.assign(checkpoints.begin(), checkpoints.end());
}

void WorldPropsOverlay::set_bonus_boards(std::span<const BonusBoardPose> boards) {
  boards_.assign(boards.begin(), boards.end());
}

void WorldPropsOverlay::set_festival_banners(std::span<const FestivalBannerGpuPose> banners) {
  banners_.assign(banners.begin(), banners.end());
}

void WorldPropsOverlay::set_event_balloons(std::span<const EventBalloonGpuPose> balloons) {
  event_balloons_.assign(balloons.begin(), balloons.end());
}

void WorldPropsOverlay::set_world_markers(std::span<const WorldMarkerGpuPose> markers) {
  world_markers_.assign(markers.begin(), markers.end());
}

void WorldPropsOverlay::set_speed_traps(std::span<const SpeedTrapGpuPose> traps) {
  speed_traps_.assign(traps.begin(), traps.end());
}

void WorldPropsOverlay::set_showcase_rival(const ShowcaseRivalGpuPose& rival) {
  showcase_rival_ = rival;
}

void WorldPropsOverlay::set_racing_line(std::span<const world::SkidVertex> line_tris) {
  racing_line_.assign(line_tris.begin(), line_tris.end());
}

void WorldPropsOverlay::set_gps_ribbon(std::span<const world::SkidVertex> gps_tris) {
  gps_ribbon_.assign(gps_tris.begin(), gps_tris.end());
}

void WorldPropsOverlay::clear() {
  ocean_enabled_ = false;
  checkpoints_.clear();
  boards_.clear();
  banners_.clear();
  event_balloons_.clear();
  world_markers_.clear();
  speed_traps_.clear();
  showcase_rival_ = {};
  racing_line_.clear();
  gps_ribbon_.clear();
}

void WorldPropsOverlay::build_overlay(double origin_x, double origin_z, const std::array<float, 3>& eye_world,
                                      float real_time_sec, bool has_pgeo_showcase,
                                      std::vector<WorldVertex>& out_verts) const {
  out_verts.clear();
  // Emit 3D driving-line ribbon FIRST so Showroom::set_world_overlay splits [0, dl_count)
  // with params[3] = 2.0f (chevron shader) from all general overlays with params[3] = 1.0f.
  if (!racing_line_.empty()) append_skid_ribbon(racing_line_, origin_x, origin_z, 0.045f, true, out_verts);
  if (ocean_enabled_) {
    append_ocean_grid(ocean_sea_level_y_, ocean_deep_color_, ocean_night_factor_, ocean_has_horizon_fog_,
                      ocean_horizon_fog_, origin_x, origin_z, eye_world, out_verts);
  }
  if (!gps_ribbon_.empty()) append_skid_ribbon(gps_ribbon_, origin_x, origin_z, 0.065f, false, out_verts);
  if (!checkpoints_.empty()) append_checkpoints(checkpoints_, origin_x, origin_z, out_verts);
  // Real disc .pvsz Bonus Boards, Speed Camera poles, Hot-Air Balloons, and Stage Lights stream
  // natively via .pvsz/.pgeo (CRuntimeAnimatedScene); omit procedural placeholder pins/searchlights.
  if (!banners_.empty()) append_festival_banners(banners_, origin_x, origin_z, real_time_sec, out_verts);
  if (!world_markers_.empty()) {
    append_world_marker_pins(world_markers_, marker_ambient_rgb_, origin_x, origin_z, eye_world, out_verts);
  }
  if (showcase_rival_.active && !has_pgeo_showcase) {
    append_fallback_showcase_rival(showcase_rival_, origin_x, origin_z, out_verts);
  }
}

}  // namespace carview
