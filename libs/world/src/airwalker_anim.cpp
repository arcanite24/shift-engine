#include "world/airwalker_anim.h"

#include <algorithm>
#include <cmath>

namespace world {
namespace {

struct AirwalkerRig {
  float b_cx = 0.0f;
  float b_cy = 0.0f;
  float b_cz = 0.0f;
  float b_h = 1.0f;
  float arm_half_span = 1.0f;
  float torso_r = 0.35f;
  bool arm_is_x = true;
  float cos_yaw = 1.0f;
  float sin_yaw = 0.0f;
  float local_wx = 1.0f;
  float local_wz = 0.0f;
  float sway_amp = 0.16f;
};

AirwalkerRig build_rig(const AirwalkerEmitParams& p) {
  AirwalkerRig r{};
  r.b_cx = 0.5f * (p.bounds_min[0] + p.bounds_max[0]);
  r.b_cy = p.bounds_min[1];
  r.b_cz = 0.5f * (p.bounds_min[2] + p.bounds_max[2]);
  r.b_h = std::max(p.bounds_max[1] - p.bounds_min[1], 1.0f);
  const float span_x = std::max(p.bounds_max[0] - p.bounds_min[0], 0.2f);
  const float span_z = std::max(p.bounds_max[2] - p.bounds_min[2], 0.2f);
  r.arm_is_x = (span_x >= span_z);
  r.arm_half_span = 0.5f * std::max(span_x, span_z);
  const float narrow_half = 0.5f * std::min(span_x, span_z);
  r.torso_r = std::clamp(std::max(narrow_half * 1.15f, r.b_h * 0.11f), 0.12f, r.arm_half_span * 0.55f);
  r.cos_yaw = std::cos(p.yaw);
  r.sin_yaw = std::sin(p.yaw);
  // Project world wind into the airwalker's local XZ frame so sway leans downwind.
  r.local_wx = p.wind_x * r.cos_yaw - p.wind_z * r.sin_yaw;
  r.local_wz = p.wind_x * r.sin_yaw + p.wind_z * r.cos_yaw;
  const float wlen = std::hypot(r.local_wx, r.local_wz);
  if (wlen > 1e-4f) {
    r.local_wx /= wlen;
    r.local_wz /= wlen;
  } else {
    r.local_wx = 1.0f;
    r.local_wz = 0.0f;
  }
  r.sway_amp = (0.13f + 0.09f * std::clamp(p.wind_amp, 0.0f, 1.5f)) * r.b_h;
  return r;
}

std::array<float, 3> deform_vertex(const AnimatedPgeoSubmesh::Vertex& v, const AirwalkerEmitParams& p,
                                   const AirwalkerRig& r) {
  float lx = v.pos[0] - r.b_cx;
  float ly = v.pos[1] - r.b_cy;
  float lz = v.pos[2] - r.b_cz;
  const float h = std::clamp(ly / r.b_h, 0.0f, 1.0f);
  // Pin the lower 10% solidly to the blower pedestal.
  const float flex_h = std::clamp((h - 0.08f) / 0.92f, 0.0f, 1.0f);
  const float env = flex_h * flex_h;

  // 1. Arm articulation: smooth shoulder collar blend into waving "Y" pose (zero crease pinch).
  float& lat = r.arm_is_x ? lx : lz;
  float& perp = r.arm_is_x ? lz : lx;
  const float abs_lat = std::fabs(lat);
  const float collar_h = std::clamp((h - 0.30f) / 0.14f, 0.0f, 1.0f);
  const float collar_s = collar_h * collar_h * (3.0f - 2.0f * collar_h);
  const float lat_t = std::clamp((abs_lat - r.torso_r * 0.85f) / std::max(r.torso_r * 0.50f, 0.12f), 0.0f, 1.0f);
  const float collar_w = collar_s * (lat_t * lat_t * (3.0f - 2.0f * lat_t));
  if (collar_w > 1e-4f) {
    const float arm_span = std::max(r.arm_half_span - r.torso_r, 0.2f);
    const float arm_u = std::clamp((abs_lat - r.torso_r) / arm_span, 0.0f, 1.0f) * collar_w;
    const float arm_sign = (lat >= 0.0f) ? 1.0f : -1.0f;
    const float wave_a = std::sin(p.time_sec * 5.2f + p.phase + arm_sign * 1.45f - arm_u * 2.9f);
    const float wave_b = std::cos(p.time_sec * 4.4f + p.phase + arm_sign * 0.85f - arm_u * 2.3f);
    const float lift = arm_u * (0.14f + 0.21f * wave_a) * r.b_h;
    ly += lift;
    perp += arm_u * 0.16f * r.b_h * wave_b;
    const float shrink = std::clamp(1.0f - 0.18f * arm_u * std::fabs(0.45f + 0.55f * wave_a), 0.72f, 1.0f);
    lat = arm_sign * (r.torso_r * 0.85f + (abs_lat - r.torso_r * 0.85f) * shrink);
  }

  // 2. Subtle air-pressure breathing pulse & travelling torso twist.
  const float breath = 1.0f + 0.032f * std::sin(p.time_sec * 7.4f + p.phase - h * 4.2f) * flex_h;
  lx *= breath;
  lz *= breath;
  const float twist = 0.28f * std::sin(p.time_sec * 2.4f + p.phase - h * 1.9f) * flex_h;
  const float ct = std::cos(twist);
  const float st = std::sin(twist);
  const float tx = lx * ct - lz * st;
  const float tz = lx * st + lz * ct;
  lx = tx;
  lz = tz;

  // 3. Multi-harmonic travelling S-curve sway along downwind + crosswind axes.
  const float s_main = std::sin(p.time_sec * 3.1f + p.phase - h * 2.7f) +
                       0.32f * std::sin(p.time_sec * 6.3f + p.phase * 1.7f - h * 5.1f);
  const float s_cross = 0.55f * std::cos(p.time_sec * 2.5f + p.phase * 1.3f - h * 2.2f);
  const float dx = (r.local_wx * s_main - r.local_wz * s_cross) * r.sway_amp * env;
  const float dz = (r.local_wz * s_main + r.local_wx * s_cross) * r.sway_amp * env;
  // Conserve tube arc length when bending laterally.
  const float dy = -0.32f * (dx * dx + dz * dz) / std::max(r.b_h, 1.0f);

  lx = (lx + dx) * p.scale;
  ly = std::max(0.0f, (ly + dy)) * p.scale;
  lz = (lz + dz) * p.scale;

  const float wx = p.world_x + lx * r.cos_yaw + lz * r.sin_yaw;
  const float wy = p.world_y + ly;
  const float wz = p.world_z - lx * r.sin_yaw + lz * r.cos_yaw;
  return {wx, wy, wz};
}

std::array<float, 3> compute_tri_normal(const std::array<float, 3>& a, const std::array<float, 3>& b,
                                        const std::array<float, 3>& c, const std::array<float, 3>& fallback_n) {
  const float e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2];
  const float e2x = c[0] - a[0], e2y = c[1] - a[1], e2z = c[2] - a[2];
  float nx = e1y * e2z - e1z * e2y;
  float ny = e1z * e2x - e1x * e2z;
  float nz = e1x * e2y - e1y * e2x;
  const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
  if (len <= 1e-6f) return fallback_n;
  nx /= len;
  ny /= len;
  nz /= len;
  if (nx * fallback_n[0] + ny * fallback_n[1] + nz * fallback_n[2] < 0.0f) {
    nx = -nx;
    ny = -ny;
    nz = -nz;
  }
  return {nx, ny, nz};
}

}  // namespace

void emit_airwalker_debris(const AnimatedPgeoObject& obj, const AirwalkerEmitParams& params,
                           std::vector<DebrisVertex>& out) {
  const AirwalkerRig rig = build_rig(params);
  const size_t start_v = out.size();
  constexpr std::array<uint8_t, 4> kWhite{255, 255, 255, 255};
  thread_local std::vector<std::array<float, 3>> posed_pos;
  thread_local std::vector<uint32_t> posed_stamp;
  thread_local uint32_t posed_gen = 1u;

  for (const auto& sm : obj.submeshes) {
    if ((out.size() - start_v) >= params.max_verts_budget) break;
    const size_t tri_count = sm.indices.size() / 3u;
    if (tri_count == 0u || sm.vertices.empty()) continue;
    const size_t tri_step = (params.dist_m > 220.0 && tri_count > 1200u) ? 2u : 1u;
    out.reserve(out.size() + (tri_count / tri_step) * 3u);
    if (posed_pos.size() < sm.vertices.size()) {
      posed_pos.resize(sm.vertices.size());
      posed_stamp.resize(sm.vertices.size(), 0u);
    }
    if (++posed_gen == 0u) {
      std::fill(posed_stamp.begin(), posed_stamp.end(), 0u);
      posed_gen = 1u;
    }
    const uint32_t cur_gen = posed_gen;
    auto get_pos = [&](uint16_t idx) -> const std::array<float, 3>& {
      if (posed_stamp[idx] != cur_gen) {
        posed_stamp[idx] = cur_gen;
        posed_pos[idx] = deform_vertex(sm.vertices[idx], params, rig);
      }
      return posed_pos[idx];
    };

    for (size_t t = 0; t < tri_count; t += tri_step) {
      if ((out.size() - start_v) + 3u > params.max_verts_budget) break;
      const uint16_t i0 = sm.indices[t * 3u + 0u];
      const uint16_t i1 = sm.indices[t * 3u + 1u];
      const uint16_t i2 = sm.indices[t * 3u + 2u];
      const auto& v0 = sm.vertices[i0];
      const auto& v1 = sm.vertices[i1];
      const auto& v2 = sm.vertices[i2];

      const auto& p0 = get_pos(i0);
      const auto& p1 = get_pos(i1);
      const auto& p2 = get_pos(i2);
      const std::array<float, 3> ref_n{v0.normal[0] * rig.cos_yaw + v0.normal[2] * rig.sin_yaw, v0.normal[1],
                                       -v0.normal[0] * rig.sin_yaw + v0.normal[2] * rig.cos_yaw};
      const auto fn = compute_tri_normal(p0, p1, p2, ref_n);

      out.push_back({p0, fn, kWhite, v0.uv, kAirwalkerTexRecord, 0u});
      out.push_back({p1, fn, kWhite, v1.uv, kAirwalkerTexRecord, 0u});
      out.push_back({p2, fn, kWhite, v2.uv, kAirwalkerTexRecord, 0u});
    }
  }
}

}  // namespace world
