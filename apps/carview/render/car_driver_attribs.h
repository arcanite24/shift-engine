// Pure C++20 ForzaTech carattribs.xml driver metadata parser, steering-wheel rig
// extractor, and shifter-reach gating shared across Showroom and parity tests.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <span>
#include <string>
#include <string_view>

#include "shift/core/string_utils.h"

namespace carview {

struct CarDriverAttribs {
  bool parsed = false;
  bool open_cockpit = false;
  bool has_paddle_shifter = false;
  bool has_no_handbrake = false;
  bool use_10_2_animations = false;
  bool butterfly_wheel = false;
  float driver_hands_scale = 1.0f;
  float steering_wheel_override_m = 0.0f;
  float body_scale = 1.0f;
  std::array<float, 3> driver_hands_offset{0.0f, 0.0f, 0.0f};
  std::array<float, 3> left_hand_offset{0.0f, 0.0f, 0.0f};
  std::array<float, 3> right_hand_offset{0.0f, 0.0f, 0.0f};
  std::array<float, 3> left_hand_offset_lod0{0.0f, 0.0f, 0.0f};
  std::array<float, 3> right_hand_offset_lod0{0.0f, 0.0f, 0.0f};
  bool has_hand_offset_lod0 = false;
};

struct SteeringWheelRigResult {
  std::array<float, 3> pivot{0.0f, 0.0f, 0.0f};
  std::array<float, 3> axis{0.0f, 0.0f, -1.0f};
  float radius = 0.165f;
  bool butterfly = false;
  bool valid = false;
};

namespace detail {

inline bool read_xml_attr_float(std::string_view tag_body, std::string_view attr_lower, float& out) {
  size_t pos = 0u;
  while (pos < tag_body.size()) {
    const size_t hit = tag_body.find(attr_lower, pos);
    if (hit == std::string_view::npos) return false;
    const bool boundary_ok = (hit == 0u) || (tag_body[hit - 1u] == ' ' || tag_body[hit - 1u] == '\t' ||
                                             tag_body[hit - 1u] == '\r' || tag_body[hit - 1u] == '\n');
    size_t i = hit + attr_lower.size();
    if (!boundary_ok) {
      pos = i;
      continue;
    }
    while (i < tag_body.size() && (tag_body[i] == ' ' || tag_body[i] == '\t')) ++i;
    if (i >= tag_body.size() || tag_body[i] != '=') {
      pos = i;
      continue;
    }
    ++i;
    while (i < tag_body.size() &&
           (tag_body[i] == ' ' || tag_body[i] == '\t' || tag_body[i] == '"' || tag_body[i] == '\'')) {
      ++i;
    }
    const std::string num_s(tag_body.substr(i, std::min<size_t>(32u, tag_body.size() - i)));
    char* endp = nullptr;
    const float v = std::strtof(num_s.c_str(), &endp);
    if (endp != num_s.c_str() && std::isfinite(v)) {
      out = v;
      return true;
    }
    pos = i;
  }
  return false;
}

inline std::string_view find_xml_tag_body(std::string_view lower_xml, std::string_view tag_lower) {
  const std::string needle = "<" + std::string(tag_lower);
  size_t pos = 0u;
  while (pos < lower_xml.size()) {
    const size_t hit = lower_xml.find(needle, pos);
    if (hit == std::string_view::npos) return {};
    const size_t after = hit + needle.size();
    if (after >= lower_xml.size()) return {};
    const char ch = lower_xml[after];
    if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n' && ch != '/' && ch != '>') {
      pos = after;
      continue;
    }
    const size_t close = lower_xml.find('>', after);
    if (close == std::string_view::npos) return {};
    return lower_xml.substr(after, close - after);
  }
  return {};
}

}  // namespace detail

inline bool parse_car_driver_attribs_xml(std::string_view xml, CarDriverAttribs& out) {
  out = CarDriverAttribs{};
  if (xml.empty()) return false;
  const std::string lx = shift::core::lower_ascii(xml);
  bool any = false;
  if (const auto gen = detail::find_xml_tag_body(lx, "general"); !gen.empty()) {
    float oc = 0.0f;
    if (detail::read_xml_attr_float(gen, "opencockpit", oc)) {
      out.open_cockpit = (oc >= 0.5f);
      any = true;
    }
  }
  if (const auto drv = detail::find_xml_tag_body(lx, "driver"); !drv.empty()) {
    float v = 0.0f;
    if (detail::read_xml_attr_float(drv, "haspaddleshifter", v)) {
      out.has_paddle_shifter = (v >= 0.5f);
      any = true;
    }
    if (detail::read_xml_attr_float(drv, "hasnohandbrake", v)) {
      out.has_no_handbrake = (v >= 0.5f);
      any = true;
    }
    if (detail::read_xml_attr_float(drv, "bodyscale", v) && v >= 0.5f && v <= 1.5f) {
      out.body_scale = v;
      any = true;
    }
    auto parse_vec3 = [&](std::string_view base, std::array<float, 3>& dst) -> bool {
      bool ok = detail::read_xml_attr_float(drv, std::string(base) + ".x", dst[0]);
      ok |= detail::read_xml_attr_float(drv, std::string(base) + ".y", dst[1]);
      ok |= detail::read_xml_attr_float(drv, std::string(base) + ".z", dst[2]);
      return ok;
    };
    any |= parse_vec3("lefthandoffset", out.left_hand_offset);
    any |= parse_vec3("righthandoffset", out.right_hand_offset);
    bool lod0_ok = parse_vec3("lefthandoffsetlod0", out.left_hand_offset_lod0);
    lod0_ok |= parse_vec3("righthandoffsetlod0", out.right_hand_offset_lod0);
    if (lod0_ok) out.has_hand_offset_lod0 = true, any = true;
  }
  if (const auto sc = detail::find_xml_tag_body(lx, "driverhandsscale"); !sc.empty()) {
    float v = 1.0f;
    if (detail::read_xml_attr_float(sc, "value", v) && v >= 0.5f && v <= 1.6f) {
      out.driver_hands_scale = v;
      any = true;
    }
  }
  if (const auto ov = detail::find_xml_tag_body(lx, "driverhandssteeringwheeloverride"); !ov.empty()) {
    float v = 0.0f;
    if (detail::read_xml_attr_float(ov, "value", v) && v > 0.05f && v < 1.0f) {
      out.steering_wheel_override_m = v;
      any = true;
    }
  }
  if (const auto u10 = detail::find_xml_tag_body(lx, "use10_2animations"); !u10.empty()) {
    float v = 0.0f;
    if (detail::read_xml_attr_float(u10, "value", v)) {
      out.use_10_2_animations = (v >= 0.5f);
      any = true;
    }
  }
  if (const auto ho = detail::find_xml_tag_body(lx, "driverhandsoffset"); !ho.empty()) {
    bool h_ok = detail::read_xml_attr_float(ho, "value.x", out.driver_hands_offset[0]);
    h_ok |= detail::read_xml_attr_float(ho, "value.y", out.driver_hands_offset[1]);
    h_ok |= detail::read_xml_attr_float(ho, "value.z", out.driver_hands_offset[2]);
    any |= h_ok;
  }
  out.parsed = any;
  return any;
}

// Paddle-shift, open-cockpit prototype/formula, and butterfly-wheel race cars keep both
// hands on the steering wheel during gear changes instead of yanking one hand off-screen
// to a synthetic floor console shifter.
inline bool should_reach_console_shifter(const CarDriverAttribs& attribs) {
  return !attribs.open_cockpit && !attribs.has_paddle_shifter && !attribs.butterfly_wheel;
}

inline float resolve_driver_wheel_radius(float extracted_radius, const CarDriverAttribs& attribs) {
  if (attribs.steering_wheel_override_m > 0.05f) {
    return std::clamp(0.5f * attribs.steering_wheel_override_m, 0.09f, 0.22f);
  }
  return extracted_radius;
}

inline float resolve_driver_grip_bias(bool cockpit_only, bool butterfly_wheel, const CarDriverAttribs& attribs) {
  if (!attribs.parsed) return cockpit_only ? 0.24f : 0.22f;
  if (butterfly_wheel) return 0.14f;
  // Retail Use10_2Animations="1" places hands high at ~10-and-2; Use10_2Animations="0" places hands
  // on round street wheels at ~9:25/2:35 with thumbs resting over the horizontal spokes (FH2 R8 / FM3 Fiesta).
  if (attribs.use_10_2_animations) return cockpit_only ? 0.32f : 0.26f;
  return cockpit_only ? 0.22f : 0.16f;
}

// Place cockpit hands directly on the steering wheel rim without rearward column pull-back so
// street-wheel hands and wrists (including FH2 Festival wristband & FM3 racing gloves) align with Xenos.
inline float resolve_driver_wheel_hand_lift(bool cockpit_only, bool butterfly_wheel, bool is_v11_profile) {
  (void)cockpit_only;
  (void)butterfly_wheel;
  (void)is_v11_profile;
  return 0.0f;
}

inline void apply_driver_hand_offsets(bool cockpit_only, const CarDriverAttribs& da, std::array<float, 3>& l_hand,
                                      std::array<float, 3>& r_hand) {
  const auto& lo = (cockpit_only && da.has_hand_offset_lod0) ? da.left_hand_offset_lod0 : da.left_hand_offset;
  const auto& ro = (cockpit_only && da.has_hand_offset_lod0) ? da.right_hand_offset_lod0 : da.right_hand_offset;
  // Retail CarAttribs car space (+X right, +Y up, +Z forward) -> model space (+X right, +Y up, -Z forward).
  l_hand[0] += lo[0], l_hand[1] += lo[1], l_hand[2] -= lo[2];
  r_hand[0] += ro[0], r_hand[1] += ro[1], r_hand[2] -= ro[2];
}

inline void apply_wheel_axis_rot_offset(std::array<float, 3>& axis, float rot_offset_rad) {
  if (std::fabs(rot_offset_rad) <= 1e-5f) return;
  const float cr = std::cos(rot_offset_rad), sr = std::sin(rot_offset_rad);
  const float ny = cr * axis[1] - sr * axis[2];
  axis[2] = sr * axis[1] + cr * axis[2];
  axis[1] = ny;
}

// Retail Forza 360 (FM3/FH1/FH2) cockpit steering wheel animation spans strictly [-90, +90] deg
// (+/-pi/2 rad) lock-to-lock, and rejects spurious >95 deg angles when front wheels are straight.
inline float clamp_cockpit_steer_wheel_rad(float wheel_rad, float front_steer_l, float front_steer_r) {
  constexpr float kCockpitHalfPi = 1.5707963f;
  if (!std::isfinite(wheel_rad)) return 0.0f;
  const float max_front = std::max(std::fabs(front_steer_l), std::fabs(front_steer_r));
  if (std::fabs(wheel_rad) > 1.65f && max_front < 0.02f) return 0.0f;
  return std::clamp(wheel_rad, -kCockpitHalfPi, kCockpitHalfPi);
}

inline void update_driver_shift_state(int gear, bool shifting, float dt_sec, int& last_gear, float& timer,
                                      float& out_blend) {
  const float safe_dt = std::clamp(dt_sec, 0.0f, 0.15f);
  if (last_gear == 0 && gear != 0) {
    last_gear = gear;
  } else if (gear != last_gear && gear != 0) {
    last_gear = gear;
    if (shifting) timer = 0.36f;
  }
  if (shifting && timer < 0.22f) timer = 0.22f;
  if (timer > 0.0f) {
    timer = std::max(0.0f, timer - safe_dt);
    const float u = 1.0f - (timer / 0.36f);
    if (u < 0.30f)
      out_blend = std::clamp(u / 0.30f, 0.0f, 1.0f);
    else if (u < 0.65f)
      out_blend = 1.0f;
    else
      out_blend = std::clamp((1.0f - u) / 0.35f, 0.0f, 1.0f);
  } else {
    out_blend = std::max(0.0f, out_blend - safe_dt * 6.0f);
  }
}

namespace detail {

inline void solve_yz_minor_axis(std::span<const std::array<float, 3>> positions, const std::array<double, 3>& center,
                                float cx, float min_abs_x, std::array<float, 3>& out_axis) {
  double syy = 0.0, syz = 0.0, szz = 0.0;
  for (const auto& p : positions) {
    if (std::fabs(p[0] - cx) < min_abs_x) continue;
    const double dy = double(p[1]) - center[1];
    const double dz = double(p[2]) - center[2];
    syy += dy * dy;
    syz += dy * dz;
    szz += dz * dz;
  }
  const double theta = 0.5 * std::atan2(2.0 * syz, syy - szz);
  const double ay1 = std::cos(theta), az1 = std::sin(theta);
  const double ay2 = -az1, az2 = ay1;
  const double v1 = ay1 * ay1 * syy + 2.0 * ay1 * az1 * syz + az1 * az1 * szz;
  const double v2 = ay2 * ay2 * syy + 2.0 * ay2 * az2 * syz + az2 * az2 * szz;
  float ay = float(v1 < v2 ? ay1 : ay2);
  float az = float(v1 < v2 ? az1 : az2);
  if (az > 0.0f) {
    ay = -ay;
    az = -az;
  }
  const float alen = std::sqrt(ay * ay + az * az);
  out_axis =
      (alen > 1e-6f) ? std::array<float, 3>{0.0f, ay / alen, az / alen} : std::array<float, 3>{0.0f, 0.0f, -1.0f};
}

}  // namespace detail

inline SteeringWheelRigResult compute_steering_wheel_rig(std::span<const std::array<float, 3>> positions) {
  SteeringWheelRigResult out{};
  if (positions.size() < 3u) return out;
  std::array<float, 3> bmin{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                            std::numeric_limits<float>::max()};
  std::array<float, 3> bmax{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                            std::numeric_limits<float>::lowest()};
  for (const auto& p : positions) {
    for (size_t k = 0; k < 3u; ++k) {
      bmin[k] = std::min(bmin[k], p[k]);
      bmax[k] = std::max(bmax[k], p[k]);
    }
  }
  const float cx = 0.5f * (bmin[0] + bmax[0]);
  const float half_x = 0.5f * (bmax[0] - bmin[0]);
  const float side_thresh = 0.45f * half_x;

  // Pass 1: exclude narrow steering-column/shaft vertices (|x - cx| < 0.45 * half_x) before YZ PCA
  // so bundled shafts (e.g. ACU_66_ARX01b_08 dz=0.331m > dy=0.186m) never flip axis to ~90 deg.
  std::array<float, 3> rmin{bmin[0], std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
  std::array<float, 3> rmax{bmax[0], std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
  size_t side_cnt = 0u;
  for (const auto& p : positions) {
    if (std::fabs(p[0] - cx) >= side_thresh) {
      rmin[1] = std::min(rmin[1], p[1]);
      rmax[1] = std::max(rmax[1], p[1]);
      rmin[2] = std::min(rmin[2], p[2]);
      rmax[2] = std::max(rmax[2], p[2]);
      ++side_cnt;
    }
  }
  const bool use_rim_filter = (side_cnt >= 6u && half_x > 0.05f);
  const std::array<double, 3> center{
      double(cx),
      0.5 * double(use_rim_filter ? (rmin[1] + rmax[1]) : (bmin[1] + bmax[1])),
      0.5 * double(use_rim_filter ? (rmin[2] + rmax[2]) : (bmin[2] + bmax[2])),
  };
  detail::solve_yz_minor_axis(positions, center, cx, use_rim_filter ? side_thresh : -1.0f, out.axis);
  out.pivot = {float(center[0]), float(center[1]), float(center[2])};
  out.valid = true;

  // Pass 2: measure full 360-deg rim extents inside a tight plane slab around the rim pivot,
  // excluding shaft vertices extending forward along the steering column.
  const float slab_half = use_rim_filter ? std::max(0.06f, 0.35f * half_x) : 1e6f;
  float max_r = 0.0f, max_rx = 0.0f, max_ry = 0.0f;
  for (const auto& p : positions) {
    const float dx = p[0] - out.pivot[0];
    const float dy = p[1] - out.pivot[1];
    const float dz = p[2] - out.pivot[2];
    const float proj = dx * out.axis[0] + dy * out.axis[1] + dz * out.axis[2];
    if (std::fabs(proj) > slab_half) continue;
    const float rx = dx - out.axis[0] * proj;
    const float ry = dy - out.axis[1] * proj;
    const float rz = dz - out.axis[2] * proj;
    max_r = std::max(max_r, std::sqrt(rx * rx + ry * ry + rz * rz));
    max_rx = std::max(max_rx, std::fabs(rx));
    max_ry = std::max(max_ry, std::hypot(ry, rz));
  }
  double rim_proj_sum = 0.0;
  size_t rim_proj_cnt = 0u;
  const float rim_r_thresh = max_r * 0.82f;
  for (const auto& p : positions) {
    const float dx = p[0] - out.pivot[0];
    const float dy = p[1] - out.pivot[1];
    const float dz = p[2] - out.pivot[2];
    const float proj = dx * out.axis[0] + dy * out.axis[1] + dz * out.axis[2];
    if (std::fabs(proj) > slab_half) continue;
    const float rx = dx - out.axis[0] * proj;
    const float ry = dy - out.axis[1] * proj;
    const float rz = dz - out.axis[2] * proj;
    if (std::sqrt(rx * rx + ry * ry + rz * rz) >= rim_r_thresh) {
      rim_proj_sum += double(proj);
      ++rim_proj_cnt;
    }
  }
  if (rim_proj_cnt > 0u) {
    const float rim_proj = float(rim_proj_sum / double(rim_proj_cnt));
    for (size_t k = 0; k < 3u; ++k) out.pivot[k] += out.axis[k] * rim_proj;
  }
  // LMP1/F1 rectangular/U-shaped butterfly steering wheels (e.g. ACU_66_ARX02a_09: half_x=0.130m,
  // half_y=0.084m, aspect=0.645) have diagonal corner radius > actual lateral grip bar offset (~0.87*half_x).
  out.butterfly = (max_rx > 0.08f) && (max_ry / max_rx < 0.78f);
  if (out.butterfly) {
    out.radius = std::clamp(max_rx * 0.87f, 0.10f, 0.18f);
  } else {
    out.radius = (max_r > 0.08f) ? std::clamp(max_r * 0.95f, 0.13f, 0.22f) : 0.165f;
  }
  return out;
}

}  // namespace carview
