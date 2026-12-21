#include "cars/mods.h"
#include "fh1data/archive.h"
#include "fh1data/xds.h"
#include "render/showroom_driver_variants.h"
#include "showroom_internal.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <mutex>
#include <unordered_map>

namespace carview {

namespace {

// Synced Horizon Festival wristband tier colour (0xRRGGBBAA; default Yellow).
std::atomic<uint32_t> g_driver_wristband_rgba{0xFFD628FFu};

std::array<uint8_t, 4> current_driver_wristband_rgba() {
  const uint32_t c = g_driver_wristband_rgba.load(std::memory_order_relaxed);
  return {
      uint8_t((c >> 24) & 0xFFu),
      uint8_t((c >> 16) & 0xFFu),
      uint8_t((c >> 8) & 0xFFu),
      uint8_t(c & 0xFFu),
  };
}

struct DriverPoseParams {
  std::array<float, 3> pivot{-0.36f, 0.72f, 0.08f};
  std::array<float, 3> axis{0.0f, -0.25f, -0.968f};
  float rim_r = 0.165f;
  float wheel_rad = 0.0f;
  float shift_blend = 0.0f;
  float handbrake_blend = 0.0f;
  float hand_scale = 1.0f;
  bool clamp_roof = false;
  float roof_max_y = 0.0f;
  bool cockpit_only = false;
  std::array<uint8_t, 4> wristband_rgba{255, 214, 40, 255};
};

struct DriverEmitResult {
  uint32_t hands_count = 0;
  uint32_t main_count = 0;
  uint32_t wristband_first = 0;
  uint32_t wristband_count = 0;
  uint32_t total_count = 0;
  float head_above_pivot_y = 0.33f;
  float back_behind_pivot_z = 0.48f;
  bool used_skin_mesh = false;
};

struct PlayerDriverRanges {
  uint32_t main_first = 0;
  uint32_t main_count = 0;
  uint32_t wristband_first = 0;
  uint32_t wristband_count = 0;
  bool built_for_cockpit = false;
  bool used_skin_mesh = false;
};

// Per-Showroom static neutral seated driver vertex buffers for AI/traffic guest cars
// so guest cars never mirror the player's live steering/shift pose or LHD/RHD seat.
// Slot 0 = Festival racer (`Driver01`), slots 1..2 = civilian traffic (`DriverTraffic01`/`02`).
struct GuestDriverSlot {
  Renderer::Buffer vb;
  void* mapped = nullptr;
  uint32_t vert_count = 0;
  float head_above_pivot_y = 0.33f;
  float back_behind_pivot_z = 0.48f;
  bool built = false;
};
struct GuestDriverCache {
  GuestDriverSlot slots[3];
};

std::mutex g_guest_driver_mutex;
std::unordered_map<const Showroom*, std::unique_ptr<GuestDriverCache>> g_guest_driver_caches;

// 2-bone analytical rotational IK solver (shoulder -> elbow -> wrist) using Law of Cosines.
// Preserves upper-arm length L1 and forearm length L2 without shearing or stretching at any lock.
struct TwoBoneIkResult {
  std::array<float, 3> shoulder{};
  std::array<float, 3> elbow{};
  std::array<float, 3> wrist{};
  float upper_len = 0.0f;
  float fore_len = 0.0f;
};

struct RigidBoneXform {
  std::array<float, 3> rest_origin{};
  std::array<float, 3> pose_origin{};
  std::array<std::array<float, 3>, 3> rot{{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};

  std::array<float, 3> apply_pos(const std::array<float, 3>& p) const {
    const float dx = p[0] - rest_origin[0];
    const float dy = p[1] - rest_origin[1];
    const float dz = p[2] - rest_origin[2];
    return {
        pose_origin[0] + rot[0][0] * dx + rot[0][1] * dy + rot[0][2] * dz,
        pose_origin[1] + rot[1][0] * dx + rot[1][1] * dy + rot[1][2] * dz,
        pose_origin[2] + rot[2][0] * dx + rot[2][1] * dy + rot[2][2] * dz,
    };
  }

  std::array<float, 3> apply_dir(const std::array<float, 3>& n) const {
    return {
        rot[0][0] * n[0] + rot[0][1] * n[1] + rot[0][2] * n[2],
        rot[1][0] * n[0] + rot[1][1] * n[1] + rot[1][2] * n[2],
        rot[2][0] * n[0] + rot[2][1] * n[1] + rot[2][2] * n[2],
    };
  }
};

TwoBoneIkResult solve_two_bone_ik(const std::array<float, 3>& shoulder, const std::array<float, 3>& target_wrist,
                                  float upper_len, float fore_len, const std::array<float, 3>& pole_hint) {
  auto vadd = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
  };
  auto vsub = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
  };
  auto vscale = [](const std::array<float, 3>& a, float s) -> std::array<float, 3> {
    return {a[0] * s, a[1] * s, a[2] * s};
  };
  auto vdot = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> float {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  };
  auto vcross = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
  };
  auto vlen = [&](const std::array<float, 3>& a) -> float { return std::sqrt(vdot(a, a)); };

  const float l1 = std::max(upper_len, 1e-3f);
  const float l2 = std::max(fore_len, 1e-3f);
  const auto to_t = vsub(target_wrist, shoulder);
  const float raw_d = vlen(to_t);
  const float min_d = std::fabs(l1 - l2) + 1e-3f;
  const float max_d = (l1 + l2) * 0.998f;
  const float d = std::clamp(raw_d, min_d, max_d);
  const std::array<float, 3> dir = (raw_d > 1e-5f) ? vscale(to_t, 1.0f / raw_d) : std::array<float, 3>{0.0f, 0.0f, -1.0f};

  std::array<float, 3> pole = vsub(pole_hint, vscale(dir, vdot(pole_hint, dir)));
  float pl = vlen(pole);
  if (pl < 1e-4f) {
    const std::array<float, 3> fb = std::fabs(dir[1]) < 0.9f ? std::array<float, 3>{0.0f, 1.0f, 0.0f}
                                                             : std::array<float, 3>{1.0f, 0.0f, 0.0f};
    pole = vcross(dir, fb);
    pl = vlen(pole);
  }
  pole = (pl > 1e-6f) ? vscale(pole, 1.0f / pl) : std::array<float, 3>{0.0f, -1.0f, 0.0f};

  const float cos_a = std::clamp((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f);
  const float sin_a = std::sqrt(std::max(0.0f, 1.0f - cos_a * cos_a));

  TwoBoneIkResult res{};
  res.shoulder = shoulder;
  res.elbow = vadd(shoulder, vadd(vscale(dir, l1 * cos_a), vscale(pole, l1 * sin_a)));
  res.wrist = vadd(shoulder, vscale(dir, d));
  res.upper_len = l1;
  res.fore_len = l2;
  return res;
}

RigidBoneXform make_bone_xform(const std::array<float, 3>& rest_a, const std::array<float, 3>& rest_b,
                               const std::array<float, 3>& rest_up, const std::array<float, 3>& pose_a,
                               const std::array<float, 3>& pose_b, const std::array<float, 3>& pose_up) {
  auto vsub = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
  };
  auto vcross = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
  };
  auto vnorm = [](const std::array<float, 3>& a, const std::array<float, 3>& fb) -> std::array<float, 3> {
    const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    return l > 1e-6f ? std::array<float, 3>{a[0] / l, a[1] / l, a[2] / l} : fb;
  };
  auto make_basis = [&](const std::array<float, 3>& a, const std::array<float, 3>& b,
                        const std::array<float, 3>& up_ref, std::array<float, 3>& bx, std::array<float, 3>& by,
                        std::array<float, 3>& bz) {
    bz = vnorm(vsub(b, a), {0.0f, 0.0f, -1.0f});
    std::array<float, 3> u = up_ref;
    const float dot_u = std::fabs(u[0] * bz[0] + u[1] * bz[1] + u[2] * bz[2]);
    if (dot_u > 0.96f) {
      u = (std::fabs(bz[1]) < 0.9f) ? std::array<float, 3>{0.0f, 1.0f, 0.0f} : std::array<float, 3>{1.0f, 0.0f, 0.0f};
    }
    bx = vnorm(vcross(u, bz), {1.0f, 0.0f, 0.0f});
    by = vnorm(vcross(bz, bx), {0.0f, 1.0f, 0.0f});
  };

  std::array<float, 3> rx, ry, rz, px, py, pz;
  make_basis(rest_a, rest_b, rest_up, rx, ry, rz);
  make_basis(pose_a, pose_b, pose_up, px, py, pz);

  RigidBoneXform xf{};
  xf.rest_origin = rest_a;
  xf.pose_origin = pose_a;
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < 3; ++c) {
      xf.rot[size_t(r)][size_t(c)] = px[size_t(r)] * rx[size_t(c)] + py[size_t(r)] * ry[size_t(c)] +
                                     pz[size_t(r)] * rz[size_t(c)];
    }
  }
  return xf;
}

DriverEmitResult emit_driver_geometry(const world::SpectatorMeshLod* body_mesh,
                                      const world::SpectatorMeshLod* hands_mesh,
                                      const world::SpectatorMeshLod* wristband_mesh, const DriverPoseParams& p,
                                      WorldVertex* dst, uint32_t max_verts) {
  DriverEmitResult res{};
  if (!dst || max_verts < 3u) return res;

  auto vadd = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
  };
  auto vsub = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
  };
  auto vscale = [](const std::array<float, 3>& a, float s) -> std::array<float, 3> {
    return {a[0] * s, a[1] * s, a[2] * s};
  };
  auto vlerp = [](const std::array<float, 3>& a, const std::array<float, 3>& b, float t) -> std::array<float, 3> {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
  };
  auto vdot = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> float {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  };
  auto vcross = [](const std::array<float, 3>& a, const std::array<float, 3>& b) -> std::array<float, 3> {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
  };
  auto vnorm = [](const std::array<float, 3>& a) -> std::array<float, 3> {
    const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    return l > 1e-6f ? std::array<float, 3>{a[0] / l, a[1] / l, a[2] / l} : std::array<float, 3>{0, 1, 0};
  };
  auto snorm8 = [](float x) -> int8_t {
    return int8_t(std::clamp(std::lround(double(x) * 127.0), -127l, 127l));
  };

  uint32_t count = 0;
  auto push_tri = [&](const std::array<float, 3>& a, const std::array<float, 3>& b, const std::array<float, 3>& c,
                      const std::array<uint8_t, 4>& col) {
    if (count + 3u > max_verts) return;
    // world_opaque_ uses VK_FRONT_FACE_CLOCKWISE (for det=-1 world_transform_); emit CW order
    // (a, c, b) while keeping the outward CCW geometric normal so car-space det=+1 faces draw.
    const auto n = vnorm(vcross(vsub(b, a), vsub(c, a)));
    const std::array<float, 3>* pts[3] = {&a, &c, &b};
    for (int k = 0; k < 3; ++k) {
      WorldVertex& o = dst[count++];
      o = WorldVertex{};
      o.position[0] = (*pts[k])[0];
      o.position[1] = (*pts[k])[1];
      o.position[2] = (*pts[k])[2];
      o.normal[0] = snorm8(n[0]);
      o.normal[1] = snorm8(n[1]);
      o.normal[2] = snorm8(n[2]);
      for (int j = 0; j < 4; ++j) o.colour[j] = col[j];
    }
  };
  auto push_quad = [&](const std::array<float, 3>& a, const std::array<float, 3>& b, const std::array<float, 3>& c,
                       const std::array<float, 3>& d, const std::array<uint8_t, 4>& col) {
    push_tri(a, b, c, col);
    push_tri(a, c, d, col);
  };
  auto push_box = [&](const std::array<float, 3>& c, const std::array<float, 3>& rx, const std::array<float, 3>& ry,
                      const std::array<float, 3>& rz, const std::array<uint8_t, 4>& col) {
    auto pt = [&](float sx, float sy, float sz) -> std::array<float, 3> {
      return {c[0] + rx[0] * sx + ry[0] * sy + rz[0] * sz, c[1] + rx[1] * sx + ry[1] * sy + rz[1] * sz,
              c[2] + rx[2] * sx + ry[2] * sy + rz[2] * sz};
    };
    const auto p000 = pt(-1, -1, -1), p100 = pt(1, -1, -1), p110 = pt(1, 1, -1), p010 = pt(-1, 1, -1);
    const auto p001 = pt(-1, -1, 1), p101 = pt(1, -1, 1), p111 = pt(1, 1, 1), p011 = pt(-1, 1, 1);
    push_quad(p001, p101, p111, p011, col);
    push_quad(p100, p000, p010, p110, col);
    push_quad(p011, p111, p110, p010, col);
    push_quad(p000, p100, p101, p001, col);
    push_quad(p101, p100, p110, p111, col);
    push_quad(p000, p001, p011, p010, col);
  };
  auto push_limb = [&](const std::array<float, 3>& a, const std::array<float, 3>& b, float rad,
                       const std::array<uint8_t, 4>& col) {
    const auto dir = vsub(b, a);
    const float len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (len < 1e-4f) return;
    const auto f = vscale(dir, 0.5f);
    const auto mid = vadd(a, f);
    const auto u = vnorm(dir);
    const std::array<float, 3> ref = std::fabs(u[1]) < 0.9f ? std::array<float, 3>{0, 1, 0} : std::array<float, 3>{1, 0, 0};
    const auto r1 = vscale(vnorm(vcross(ref, u)), rad);
    const auto r2 = vscale(vnorm(vcross(u, r1)), rad);
    push_box(mid, r1, r2, f, col);
  };

  // Orthonormal wheel plane basis perpendicular to steering column axis.
  const auto ax = vnorm(p.axis);
  const auto wheel_right = vnorm(vcross({0.0f, 1.0f, 0.0f}, vscale(ax, -1.0f)));
  const auto wheel_up = vnorm(vcross(vscale(ax, -1.0f), wheel_right));

  // Hand-over-hand steering animation from 0 to +/-270 deg (+/-4.712 rad).
  constexpr float kPi = 3.14159265358979323846f;
  constexpr float kCrossoverRad = 2.3561945f;  // 135 deg
  constexpr float kLockRad = 4.7123890f;       // 270 deg
  const float w_clamped = std::clamp(p.wheel_rad, -kLockRad, kLockRad);
  float l_ang = w_clamped;
  float r_ang = w_clamped;
  float l_lift = 0.0f;
  float r_lift = 0.0f;
  if (w_clamped > kCrossoverRad) {
    const float ex = std::clamp((w_clamped - kCrossoverRad) / (kLockRad - kCrossoverRad), 0.0f, 1.0f);
    const float smooth_ex = ex * ex * (3.0f - 2.0f * ex);
    l_ang = kCrossoverRad + (w_clamped - kCrossoverRad) * 0.48f;
    r_ang = kCrossoverRad + (w_clamped - kPi - kCrossoverRad) * smooth_ex;
    r_lift = std::sin(kPi * ex) * 0.048f;
  } else if (w_clamped < -kCrossoverRad) {
    const float ex = std::clamp((-w_clamped - kCrossoverRad) / (kLockRad - kCrossoverRad), 0.0f, 1.0f);
    const float smooth_ex = ex * ex * (3.0f - 2.0f * ex);
    r_ang = -kCrossoverRad + (w_clamped + kCrossoverRad) * 0.48f;
    l_ang = -kCrossoverRad + (w_clamped + kPi + kCrossoverRad) * smooth_ex;
    l_lift = std::sin(kPi * ex) * 0.048f;
  }
  const auto l_dir = vadd(vscale(wheel_right, -std::cos(l_ang)), vscale(wheel_up, std::sin(l_ang)));
  const auto r_dir = vadd(vscale(wheel_right, std::cos(r_ang)), vscale(wheel_up, -std::sin(r_ang)));
  std::array<float, 3> l_hand = vadd(vadd(p.pivot, vscale(l_dir, p.rim_r)), vscale(ax, -l_lift));
  std::array<float, 3> r_hand = vadd(vadd(p.pivot, vscale(r_dir, p.rim_r)), vscale(ax, -r_lift));

  // Smooth gear-shift reach and handbrake pull animations on the center-console hand
  // (right on LHD, left on RHD, and right sill on center-seat F1 cars where |seat_x| < 0.08; CAR-26).
  const bool center_seat = std::fabs(p.pivot[0]) < 0.08f;
  const bool rhd = !center_seat && (p.pivot[0] > 0.05f);
  auto& console_hand = rhd ? l_hand : r_hand;
  if (p.handbrake_blend > 0.01f) {
    const float hb = p.handbrake_blend;
    const float s_hb = hb * hb * (3.0f - 2.0f * hb);
    const float hb_x = center_seat ? (p.pivot[0] + 0.28f) : (rhd ? -0.04f : 0.04f);
    const std::array<float, 3> hb_target{hb_x, p.pivot[1] - 0.21f + 0.055f * s_hb, p.pivot[2] + 0.27f};
    console_hand = vlerp(console_hand, hb_target, s_hb);
    console_hand[1] += std::sin(kPi * s_hb) * 0.025f;
  } else if (p.shift_blend > 0.01f) {
    const float sh = p.shift_blend;
    const float s_sh = sh * sh * (3.0f - 2.0f * sh);
    const float sh_x = center_seat ? (p.pivot[0] + 0.32f) : 0.0f;
    const std::array<float, 3> shift_target{sh_x, p.pivot[1] - 0.23f, p.pivot[2] + 0.16f};
    console_hand = vlerp(console_hand, shift_target, s_sh);
    console_hand[1] += std::sin(kPi * s_sh) * 0.032f;
  }

  // Seated festival driver behind steering wheel (+Z rearward in model space).
  const float lean = std::clamp(w_clamped * 0.024f, -0.055f, 0.055f);
  const std::array<float, 3> chest{p.pivot[0] + lean * 0.4f, p.pivot[1] - 0.06f, p.pivot[2] + 0.36f};
  const std::array<float, 3> head{p.pivot[0] + lean, p.pivot[1] + 0.21f, p.pivot[2] + 0.38f};
  const std::array<float, 3> l_sh{chest[0] - 0.21f, chest[1] + 0.14f, chest[2] - 0.02f};
  const std::array<float, 3> r_sh{chest[0] + 0.21f, chest[1] + 0.14f, chest[2] - 0.02f};
  const std::array<float, 3> l_pole_hint = vnorm({-0.78f, -0.56f, 0.28f});
  const std::array<float, 3> r_pole_hint = vnorm({0.78f, -0.56f, 0.28f});
  const TwoBoneIkResult proc_l_ik = solve_two_bone_ik(l_sh, l_hand, 0.26f, 0.25f, l_pole_hint);
  const TwoBoneIkResult proc_r_ik = solve_two_bone_ik(r_sh, r_hand, 0.26f, 0.25f, r_pole_hint);
  const std::array<float, 3> l_el = proc_l_ik.elbow;
  const std::array<float, 3> r_el = proc_r_ik.elbow;
  const std::array<float, 3> l_hand_ik = proc_l_ik.wrist;
  const std::array<float, 3> r_hand_ik = proc_r_ik.wrist;

  // Emit authentic skinned driver meshes from media/cars/Driver.zip:
  //   - Cockpit view: high-detail `DriverHands01.skinbin` (fallback: `Driver01.skinbin` arm partition)
  //                   + Horizon tier-tinted `DriverWristBand.skinbin`
  //   - Exterior view: full `Driver01.skinbin` + `DriverWristBand.skinbin`
  // All arm articulation uses 2-bone analytical rotational IK (zero linear shearing).
  const bool have_body = body_mesh && !body_mesh->vertices.empty() && body_mesh->indices.size() >= 3;
  const bool have_hands = hands_mesh && !hands_mesh->vertices.empty() && hands_mesh->indices.size() >= 3;
  const bool have_band = wristband_mesh && !wristband_mesh->vertices.empty() && wristband_mesh->indices.size() >= 3;

  if (have_body || (p.cockpit_only && have_hands)) {
    const auto& ref_mesh = have_body ? *body_mesh : *hands_mesh;
    // Cache invariant rest-pose bone centroids once per static skinbin mesh instead of
    // rescanning every vertex twice per frame.
    struct RestCentroids {
      float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f, min_z = 1e9f, max_z = -1e9f;
      std::array<double, 3> lh_sum{0, 0, 0}, rh_sum{0, 0, 0}, head_sum{0, 0, 0};
      std::array<double, 3> lsh_sum{0, 0, 0}, rsh_sum{0, 0, 0};
      std::array<double, 3> lel_sum{0, 0, 0}, rel_sum{0, 0, 0};
      uint32_t lh_cnt = 0, rh_cnt = 0, head_cnt = 0;
      uint32_t lsh_cnt = 0, rsh_cnt = 0, lel_cnt = 0, rel_cnt = 0;
      float head_max_y = -1e9f;
      float lh_min_z = 1e9f, lh_max_z = -1e9f;
      float rh_min_z = 1e9f, rh_max_z = -1e9f;
    };
    struct RestCacheKey {
      const world::SpectatorMeshLod* ptr = nullptr;
      size_t vcount = 0;
      uint64_t sig = 0;
      bool operator==(const RestCacheKey& o) const noexcept = default;
    };
    struct RestCacheKeyHash {
      size_t operator()(const RestCacheKey& k) const noexcept {
        return size_t(reinterpret_cast<uintptr_t>(k.ptr) ^ (k.vcount * 0x9e3779b97f4a7c15ull) ^ k.sig);
      }
    };
    auto mesh_sig = [](const world::SpectatorMeshLod& m) noexcept -> uint64_t {
      uint64_t h = uint64_t(m.vertices.size()) * 0x9e3779b97f4a7c15ull;
      if (!m.vertices.empty()) {
        const size_t idxs[3] = {0, m.vertices.size() / 2, m.vertices.size() - 1};
        for (size_t idx : idxs) {
          uint32_t bx = 0, by = 0, bz = 0;
          std::memcpy(&bx, &m.vertices[idx].pos[0], 4);
          std::memcpy(&by, &m.vertices[idx].pos[1], 4);
          std::memcpy(&bz, &m.vertices[idx].pos[2], 4);
          h ^= (uint64_t(bx) << 32) ^ uint64_t(by) ^ (uint64_t(bz) << 17);
          h *= 0xbf58476d1ce4e5b9ull;
        }
      }
      return h;
    };
    static std::mutex s_rest_mu;
    static std::unordered_map<RestCacheKey, RestCentroids, RestCacheKeyHash> s_rest_cache;
    const RestCacheKey rkey{&ref_mesh, ref_mesh.vertices.size(), mesh_sig(ref_mesh)};
    RestCentroids rc{};
    {
      std::lock_guard<std::mutex> rlk(s_rest_mu);
      if (auto it = s_rest_cache.find(rkey); it != s_rest_cache.end()) {
        rc = it->second;
      } else {
        float lu_min_z = 1e9f, ru_min_z = 1e9f;
        for (const auto& v : ref_mesh.vertices) {
          rc.min_x = std::min(rc.min_x, v.pos[0]); rc.max_x = std::max(rc.max_x, v.pos[0]);
          rc.min_y = std::min(rc.min_y, v.pos[1]); rc.max_y = std::max(rc.max_y, v.pos[1]);
          rc.min_z = std::min(rc.min_z, v.pos[2]); rc.max_z = std::max(rc.max_z, v.pos[2]);
          if (v.bone0 == 5) {
            rc.lh_sum[0] += v.pos[0]; rc.lh_sum[1] += v.pos[1]; rc.lh_sum[2] += v.pos[2];
            ++rc.lh_cnt;
            rc.lh_min_z = std::min(rc.lh_min_z, v.pos[2]);
            rc.lh_max_z = std::max(rc.lh_max_z, v.pos[2]);
          } else if (v.bone0 == 8) {
            rc.rh_sum[0] += v.pos[0]; rc.rh_sum[1] += v.pos[1]; rc.rh_sum[2] += v.pos[2];
            ++rc.rh_cnt;
            rc.rh_min_z = std::min(rc.rh_min_z, v.pos[2]);
            rc.rh_max_z = std::max(rc.rh_max_z, v.pos[2]);
          } else if (v.bone0 == 4) {
            lu_min_z = std::min(lu_min_z, v.pos[2]);
          } else if (v.bone0 == 7) {
            ru_min_z = std::min(ru_min_z, v.pos[2]);
          } else if (v.bone0 == 3) {
            rc.lsh_sum[0] += v.pos[0]; rc.lsh_sum[1] += v.pos[1]; rc.lsh_sum[2] += v.pos[2];
            ++rc.lsh_cnt;
          } else if (v.bone0 == 6) {
            rc.rsh_sum[0] += v.pos[0]; rc.rsh_sum[1] += v.pos[1]; rc.rsh_sum[2] += v.pos[2];
            ++rc.rsh_cnt;
          } else if (v.bone0 == 2) {
            rc.head_sum[0] += v.pos[0]; rc.head_sum[1] += v.pos[1]; rc.head_sum[2] += v.pos[2];
            ++rc.head_cnt;
            rc.head_max_y = std::max(rc.head_max_y, v.pos[1]);
          }
        }
        const float lu_elbow_z = (lu_min_z < 1e8f) ? (lu_min_z + 0.05f) : (rc.lh_max_z - 0.05f);
        const float ru_elbow_z = (ru_min_z < 1e8f) ? (ru_min_z + 0.05f) : (rc.rh_max_z - 0.05f);
        for (const auto& v : ref_mesh.vertices) {
          if ((v.bone0 == 4 && v.pos[2] <= lu_elbow_z) || (v.bone0 == 5 && v.pos[2] >= rc.lh_max_z - 0.06f)) {
            rc.lel_sum[0] += v.pos[0]; rc.lel_sum[1] += v.pos[1]; rc.lel_sum[2] += v.pos[2];
            ++rc.lel_cnt;
          } else if ((v.bone0 == 7 && v.pos[2] <= ru_elbow_z) || (v.bone0 == 8 && v.pos[2] >= rc.rh_max_z - 0.06f)) {
            rc.rel_sum[0] += v.pos[0]; rc.rel_sum[1] += v.pos[1]; rc.rel_sum[2] += v.pos[2];
            ++rc.rel_cnt;
          }
        }
        if (s_rest_cache.size() >= 16) s_rest_cache.clear();
        s_rest_cache.emplace(rkey, rc);
      }
    }
    const float min_x = rc.min_x, max_x = rc.max_x, min_y = rc.min_y, max_y = rc.max_y, min_z = rc.min_z;
    const auto& lh_sum = rc.lh_sum;
    const auto& rh_sum = rc.rh_sum;
    const auto& head_sum = rc.head_sum;
    const auto& lsh_sum = rc.lsh_sum;
    const auto& rsh_sum = rc.rsh_sum;
    const auto& lel_sum = rc.lel_sum;
    const auto& rel_sum = rc.rel_sum;
    const uint32_t lh_cnt = rc.lh_cnt, rh_cnt = rc.rh_cnt, head_cnt = rc.head_cnt;
    const uint32_t lsh_cnt = rc.lsh_cnt, rsh_cnt = rc.rsh_cnt, lel_cnt = rc.lel_cnt, rel_cnt = rc.rel_cnt;
    const float head_max_y = rc.head_max_y;
    const float lh_min_z = rc.lh_min_z, rh_min_z = rc.rh_min_z;

    const float src_cx = (head_cnt > 0) ? float(head_sum[0] / double(head_cnt)) : 0.5f * (min_x + max_x);
    const std::array<float, 3> src_lh =
        (lh_cnt > 0) ? std::array<float, 3>{float(lh_sum[0] / lh_cnt), float(lh_sum[1] / lh_cnt), lh_min_z + 0.08f}
                     : std::array<float, 3>{src_cx - 0.19f, min_y + 0.56f * (max_y - min_y), min_z + 0.08f};
    const std::array<float, 3> src_rh =
        (rh_cnt > 0) ? std::array<float, 3>{float(rh_sum[0] / rh_cnt), float(rh_sum[1] / rh_cnt), rh_min_z + 0.08f}
                     : std::array<float, 3>{src_cx + 0.19f, min_y + 0.56f * (max_y - min_y), min_z + 0.08f};
    const float src_hand_y = 0.5f * (src_lh[1] + src_rh[1]);
    const float src_hand_z = 0.5f * (src_lh[2] + src_rh[2]);
    const float src_top_y = (head_cnt > 0) ? head_max_y : max_y;

    const float scale = 0.92f;
    res.head_above_pivot_y = std::max(0.20f, (src_top_y - src_hand_y) * scale);
    res.back_behind_pivot_z = std::clamp((rc.max_z - src_hand_z) * scale, 0.35f, 0.58f);
    float seat_dy = 0.0f;
    if (p.clamp_roof && !p.cockpit_only) {
      const float head_top_y = p.pivot[1] + res.head_above_pivot_y;
      const float roof_limit = p.roof_max_y - 0.075f;
      if (head_top_y > roof_limit) {
        seat_dy = -std::min(head_top_y - roof_limit, 0.12f);
      }
    }
    auto map_rest = [&](const std::array<float, 3>& pt) -> std::array<float, 3> {
      return {
          p.pivot[0] + (pt[0] - src_cx) * scale,
          p.pivot[1] + seat_dy + (pt[1] - src_hand_y) * scale,
          p.pivot[2] + (pt[2] - src_hand_z) * scale,
      };
    };

    const auto rest_l_wr = map_rest(src_lh);
    const auto rest_r_wr = map_rest(src_rh);
    auto vlen = [&](const std::array<float, 3>& a) -> float { return std::sqrt(vdot(a, a)); };

    std::array<float, 3> rest_l_sh =
        (lsh_cnt > 0) ? map_rest({float(lsh_sum[0] / lsh_cnt), float(lsh_sum[1] / lsh_cnt), float(lsh_sum[2] / lsh_cnt)})
                      : std::array<float, 3>{p.pivot[0] - 0.21f, p.pivot[1] + seat_dy + 0.08f, p.pivot[2] + 0.34f};
    std::array<float, 3> rest_r_sh =
        (rsh_cnt > 0) ? map_rest({float(rsh_sum[0] / rsh_cnt), float(rsh_sum[1] / rsh_cnt), float(rsh_sum[2] / rsh_cnt)})
                      : std::array<float, 3>{p.pivot[0] + 0.21f, p.pivot[1] + seat_dy + 0.08f, p.pivot[2] + 0.34f};
    std::array<float, 3> rest_l_el =
        (lel_cnt > 0) ? map_rest({float(lel_sum[0] / lel_cnt), float(lel_sum[1] / lel_cnt), float(lel_sum[2] / lel_cnt)})
                      : std::array<float, 3>{0.5f * (rest_l_sh[0] + rest_l_wr[0]) - 0.06f,
                                             0.5f * (rest_l_sh[1] + rest_l_wr[1]) - 0.08f,
                                             0.5f * (rest_l_sh[2] + rest_l_wr[2]) + 0.04f};
    std::array<float, 3> rest_r_el =
        (rel_cnt > 0) ? map_rest({float(rel_sum[0] / rel_cnt), float(rel_sum[1] / rel_cnt), float(rel_sum[2] / rel_cnt)})
                      : std::array<float, 3>{0.5f * (rest_r_sh[0] + rest_r_wr[0]) + 0.06f,
                                             0.5f * (rest_r_sh[1] + rest_r_wr[1]) - 0.08f,
                                             0.5f * (rest_r_sh[2] + rest_r_wr[2]) + 0.04f};

    float l_upper_len = vlen(vsub(rest_l_el, rest_l_sh));
    float l_fore_len = vlen(vsub(rest_l_wr, rest_l_el));
    if (l_upper_len < 0.14f || l_upper_len > 0.45f || l_fore_len < 0.14f || l_fore_len > 0.45f) {
      rest_l_sh = {p.pivot[0] - 0.21f, p.pivot[1] + seat_dy + 0.08f, p.pivot[2] + 0.34f};
      rest_l_el = {0.5f * (rest_l_sh[0] + rest_l_wr[0]) - 0.06f,
                   0.5f * (rest_l_sh[1] + rest_l_wr[1]) - 0.08f,
                   0.5f * (rest_l_sh[2] + rest_l_wr[2]) + 0.04f};
      l_upper_len = std::clamp(vlen(vsub(rest_l_el, rest_l_sh)), 0.18f, 0.36f);
      l_fore_len = std::clamp(vlen(vsub(rest_l_wr, rest_l_el)), 0.18f, 0.36f);
    }
    float r_upper_len = vlen(vsub(rest_r_el, rest_r_sh));
    float r_fore_len = vlen(vsub(rest_r_wr, rest_r_el));
    if (r_upper_len < 0.14f || r_upper_len > 0.45f || r_fore_len < 0.14f || r_fore_len > 0.45f) {
      rest_r_sh = {p.pivot[0] + 0.21f, p.pivot[1] + seat_dy + 0.08f, p.pivot[2] + 0.34f};
      rest_r_el = {0.5f * (rest_r_sh[0] + rest_r_wr[0]) + 0.06f,
                   0.5f * (rest_r_sh[1] + rest_r_wr[1]) - 0.08f,
                   0.5f * (rest_r_sh[2] + rest_r_wr[2]) + 0.04f};
      r_upper_len = std::clamp(vlen(vsub(rest_r_el, rest_r_sh)), 0.18f, 0.36f);
      r_fore_len = std::clamp(vlen(vsub(rest_r_wr, rest_r_el)), 0.18f, 0.36f);
    }

    // Solve 2-bone analytical rotational IK for both arms (shoulder -> elbow -> wrist).
    const std::array<float, 3> pose_l_sh = {rest_l_sh[0] + lean * 0.45f, rest_l_sh[1], rest_l_sh[2]};
    const std::array<float, 3> pose_r_sh = {rest_r_sh[0] + lean * 0.45f, rest_r_sh[1], rest_r_sh[2]};
    const TwoBoneIkResult ik_l = solve_two_bone_ik(pose_l_sh, l_hand, l_upper_len, l_fore_len, l_pole_hint);
    const TwoBoneIkResult ik_r = solve_two_bone_ik(pose_r_sh, r_hand, r_upper_len, r_fore_len, r_pole_hint);

    // Subtle natural forearm roll following wheel rim angle (clamped to +/-38 deg pronation/supination).
    const std::array<float, 3> l_up_ref = vnorm({-0.22f, 1.0f, 0.0f});
    const std::array<float, 3> r_up_ref = vnorm({0.22f, 1.0f, 0.0f});
    const float l_roll = std::clamp(l_ang * 0.28f, -0.66f, 0.66f);
    const float r_roll = std::clamp(r_ang * 0.28f, -0.66f, 0.66f);
    const std::array<float, 3> l_fore_up = vnorm({-0.22f - std::sin(l_roll) * 0.45f, std::cos(l_roll), 0.0f});
    const std::array<float, 3> r_fore_up = vnorm({0.22f - std::sin(r_roll) * 0.45f, std::cos(r_roll), 0.0f});

    const RigidBoneXform xf_l_upper =
        make_bone_xform(rest_l_sh, rest_l_el, l_up_ref, ik_l.shoulder, ik_l.elbow, l_up_ref);
    const RigidBoneXform xf_l_fore =
        make_bone_xform(rest_l_el, rest_l_wr, l_up_ref, ik_l.elbow, ik_l.wrist, l_fore_up);
    const RigidBoneXform xf_r_upper =
        make_bone_xform(rest_r_sh, rest_r_el, r_up_ref, ik_r.shoulder, ik_r.elbow, r_up_ref);
    const RigidBoneXform xf_r_fore =
        make_bone_xform(rest_r_el, rest_r_wr, r_up_ref, ik_r.elbow, ik_r.wrist, r_fore_up);

    // Clavicle/torso/head transforms (rigid translation + subtle cornering head yaw).
    RigidBoneXform xf_identity{};
    RigidBoneXform xf_torso{};
    xf_torso.pose_origin = {lean * 0.45f, 0.0f, 0.0f};
    RigidBoneXform xf_head{};
    const std::array<float, 3> head_rest =
        (head_cnt > 0) ? map_rest({float(head_sum[0] / head_cnt), float(head_sum[1] / head_cnt),
                                   float(head_sum[2] / head_cnt)})
                       : head;
    xf_head.rest_origin = head_rest;
    xf_head.pose_origin = {head_rest[0] + lean, head_rest[1], head_rest[2]};
    // CAR-26: Use retail GlobalCarAttribs.xml DriverHeadAngleScale = 0.40 scaled by normalized lock.
    constexpr float kDriverHeadAngleScale = 0.40f;
    const float head_yaw = std::clamp(-(w_clamped / kLockRad) * kDriverHeadAngleScale, -0.40f, 0.40f);
    const float hy_c = std::cos(head_yaw), hy_s = std::sin(head_yaw);
    xf_head.rot = {{{hy_c, 0.0f, hy_s}, {0.0f, 1.0f, 0.0f}, {-hy_s, 0.0f, hy_c}}};

    auto eval_body_bone = [&](uint8_t bone, const std::array<float, 3>& base_p, const std::array<float, 3>& base_n,
                              std::array<float, 3>& out_p, std::array<float, 3>& out_n) {
      switch (bone) {
        case 5:
          out_p = xf_l_fore.apply_pos(base_p);
          out_n = xf_l_fore.apply_dir(base_n);
          return;
        case 4:
          out_p = xf_l_upper.apply_pos(base_p);
          out_n = xf_l_upper.apply_dir(base_n);
          return;
        case 3:
          out_p = vlerp(xf_torso.apply_pos(base_p), xf_l_upper.apply_pos(base_p), 0.25f);
          out_n = vnorm(vlerp(base_n, xf_l_upper.apply_dir(base_n), 0.25f));
          return;
        case 8:
          out_p = xf_r_fore.apply_pos(base_p);
          out_n = xf_r_fore.apply_dir(base_n);
          return;
        case 7:
          out_p = xf_r_upper.apply_pos(base_p);
          out_n = xf_r_upper.apply_dir(base_n);
          return;
        case 6:
          out_p = vlerp(xf_torso.apply_pos(base_p), xf_r_upper.apply_pos(base_p), 0.25f);
          out_n = vnorm(vlerp(base_n, xf_r_upper.apply_dir(base_n), 0.25f));
          return;
        case 2:
          out_p = xf_head.apply_pos(base_p);
          out_n = xf_head.apply_dir(base_n);
          return;
        case 1:
          out_p = xf_torso.apply_pos(base_p);
          out_n = base_n;
          return;
        default:
          out_p = xf_identity.apply_pos(base_p);
          out_n = base_n;
          return;
      }
    };

    auto fast_snorm8 = [](float x) noexcept -> int8_t {
      const int v = int(x * 127.0f + (x >= 0.0f ? 0.5f : -0.5f));
      return int8_t(v < -127 ? -127 : (v > 127 ? 127 : v));
    };
    auto is_arm_bone = [](uint8_t b) { return b == 4 || b == 5 || b == 7 || b == 8; };
    auto is_forearm_bone = [](uint8_t b) { return b == 5 || b == 8; };
    auto emit_body_pass = [&](const world::SpectatorMeshLod& mesh, bool arms_only) {
      const size_t n_verts = mesh.vertices.size();
      const size_t n_idx = (mesh.indices.size() / 3u) * 3u;
      if (n_verts == 0 || n_idx == 0) return;
      // Skin each unique vertex at most once (instead of 3-6x per triangle index).
      struct SkinnedV {
        std::array<float, 3> pos{};
        int8_t nrm[3]{};
        bool ready = false;
      };
      static thread_local std::vector<SkinnedV> s_skinned;
      s_skinned.resize(n_verts);
      for (auto& sv : s_skinned) sv.ready = false;
      auto is_arm_vert = [&](uint16_t vi) {
        const auto& v = mesh.vertices[vi];
        if (p.cockpit_only) {
          // Strict forearm/hand filter in cockpit view & cockpit cutscenes: excludes
          // upper-arm T-shirt sleeve & torso-blended vertices so chopped shirt edges
          // never float in front of close cockpit cameras.
          return is_forearm_bone(v.bone0) && (v.weight1 < 48u || is_forearm_bone(v.bone1));
        }
        return is_arm_bone(v.bone0) || (v.weight1 >= 96u && is_arm_bone(v.bone1));
      };
      for (size_t i = 0; i < n_idx; i += 3) {
        if (count + 3u > max_verts) break;
        const uint16_t i0 = mesh.indices[i + 0];
        const uint16_t i1 = mesh.indices[i + 1];
        const uint16_t i2 = mesh.indices[i + 2];
        if (i0 >= n_verts || i1 >= n_verts || i2 >= n_verts) continue;
        // Exterior passes use majority arm-bone (arm_v >= 2) so both passes stay
        // watertight; cockpit-only requires all 3 vertices on arm bones (arm_v == 3)
        // to eliminate floating torso-straddle spikes across the steering wheel/dash.
        const int arm_v = int(is_arm_vert(i0)) + int(is_arm_vert(i1)) + int(is_arm_vert(i2));
        const bool tri_is_arm = p.cockpit_only ? (arm_v == 3) : (arm_v >= 2);
        if (tri_is_arm != arms_only) continue;
        // Positive-determinant transform in car space; flip parse_skinbin CCW -> CW for world_opaque_.
        const uint16_t tri[3] = {i0, i2, i1};
        for (int k = 0; k < 3; ++k) {
          const uint16_t vi = tri[k];
          const auto& sv = mesh.vertices[vi];
          SkinnedV& sk = s_skinned[vi];
          if (!sk.ready) {
            const auto base_p = map_rest(sv.pos);
            const float w0 = float(sv.weight0) / 255.0f;
            const float w1 = float(sv.weight1) / 255.0f;
            const float wsum = w0 + w1;
            std::array<float, 3> pos_out{}, nrm_out{};
            if (wsum > 1e-4f && w1 > 1e-4f) {
              std::array<float, 3> p0{}, n0{}, p1{}, n1{};
              eval_body_bone(sv.bone0, base_p, sv.normal, p0, n0);
              eval_body_bone(sv.bone1, base_p, sv.normal, p1, n1);
              const float inv = 1.0f / wsum;
              pos_out = vscale(vadd(vscale(p0, w0), vscale(p1, w1)), inv);
              nrm_out = vnorm(vadd(vscale(n0, w0), vscale(n1, w1)));
            } else {
              eval_body_bone(sv.bone0, base_p, sv.normal, pos_out, nrm_out);
            }
            sk.pos = pos_out;
            sk.nrm[0] = fast_snorm8(nrm_out[0]);
            sk.nrm[1] = fast_snorm8(nrm_out[1]);
            sk.nrm[2] = fast_snorm8(nrm_out[2]);
            sk.ready = true;
          }
          WorldVertex& o = dst[count++];
          o.position[0] = sk.pos[0];
          o.position[1] = sk.pos[1];
          o.position[2] = sk.pos[2];
          o.normal[0] = sk.nrm[0];
          o.normal[1] = sk.nrm[1];
          o.normal[2] = sk.nrm[2];
          o.normal[3] = 0;
          o.uv0[0] = sv.uv[0];
          o.uv0[1] = sv.uv[1];
          o.uv1[0] = o.uv1[1] = 0.0f;
          o.colour[0] = o.colour[1] = o.colour[2] = o.colour[3] = 255;
          o.centre[0] = o.centre[1] = o.centre[2] = o.centre[3] = 0;
          o.uv2[0] = o.uv2[1] = 0;
        }
      }
    };

    // High-detail cockpit `DriverHands01.skinbin` fallback emitter (used only when
    // `Driver01.skinbin` is unavailable). Uses DriverHands01's own bone-4/6 & 30/32
    // forearm/palm joints so it never inherits Driver01's incompatible rest frame.
    auto emit_cockpit_hands = [&](const world::SpectatorMeshLod& hmesh) {
      struct HandRigRest {
        std::array<float, 3> l_el{}, l_wr{}, r_el{}, r_wr{};
        float cx = 0.0f;
      };
      static std::mutex s_hb_mu;
      static std::unordered_map<RestCacheKey, HandRigRest, RestCacheKeyHash> s_hb_cache;
      const RestCacheKey hkey{&hmesh, hmesh.vertices.size(), mesh_sig(hmesh)};
      HandRigRest hr{};
      {
        std::lock_guard<std::mutex> lk(s_hb_mu);
        if (auto it = s_hb_cache.find(hkey); it != s_hb_cache.end()) {
          hr = it->second;
        } else {
          std::array<double, 3> lel_s{0, 0, 0}, lwr_s{0, 0, 0}, rel_s{0, 0, 0}, rwr_s{0, 0, 0};
          uint32_t lel_c = 0, lwr_c = 0, rel_c = 0, rwr_c = 0;
          float hmin_x = 1e9f, hmax_x = -1e9f, hmin_y = 1e9f, hmax_y = -1e9f, hmin_z = 1e9f, hmax_z = -1e9f;
          for (const auto& v : hmesh.vertices) {
            hmin_x = std::min(hmin_x, v.pos[0]); hmax_x = std::max(hmax_x, v.pos[0]);
            hmin_y = std::min(hmin_y, v.pos[1]); hmax_y = std::max(hmax_y, v.pos[1]);
            hmin_z = std::min(hmin_z, v.pos[2]); hmax_z = std::max(hmax_z, v.pos[2]);
            if (v.bone0 == 4) { lel_s[0] += v.pos[0]; lel_s[1] += v.pos[1]; lel_s[2] += v.pos[2]; ++lel_c; }
            else if (v.bone0 == 6) { lwr_s[0] += v.pos[0]; lwr_s[1] += v.pos[1]; lwr_s[2] += v.pos[2]; ++lwr_c; }
            else if (v.bone0 == 30) { rel_s[0] += v.pos[0]; rel_s[1] += v.pos[1]; rel_s[2] += v.pos[2]; ++rel_c; }
            else if (v.bone0 == 32) { rwr_s[0] += v.pos[0]; rwr_s[1] += v.pos[1]; rwr_s[2] += v.pos[2]; ++rwr_c; }
          }
          hr.cx = 0.5f * (hmin_x + hmax_x);
          const float hy = 0.5f * (hmin_y + hmax_y);
          hr.l_el = lel_c ? std::array<float, 3>{float(lel_s[0] / lel_c), float(lel_s[1] / lel_c), float(lel_s[2] / lel_c)}
                          : std::array<float, 3>{hmin_x + 0.08f, hy, hmax_z - 0.08f};
          hr.l_wr = lwr_c ? std::array<float, 3>{float(lwr_s[0] / lwr_c), float(lwr_s[1] / lwr_c), float(lwr_s[2] / lwr_c)}
                          : std::array<float, 3>{hmin_x + 0.10f, hy, hmin_z + 0.12f};
          hr.r_el = rel_c ? std::array<float, 3>{float(rel_s[0] / rel_c), float(rel_s[1] / rel_c), float(rel_s[2] / rel_c)}
                          : std::array<float, 3>{hmax_x - 0.08f, hy, hmax_z - 0.08f};
          hr.r_wr = rwr_c ? std::array<float, 3>{float(rwr_s[0] / rwr_c), float(rwr_s[1] / rwr_c), float(rwr_s[2] / rwr_c)}
                          : std::array<float, 3>{hmax_x - 0.10f, hy, hmin_z + 0.12f};
          if (s_hb_cache.size() >= 16) s_hb_cache.clear();
          s_hb_cache.emplace(hkey, hr);
        }
      }
      // Build hand-local forearm transforms anchored directly at the palm -> ik.wrist
      // so the palms always land squarely on the steering wheel rim.
      const RigidBoneXform h_xf_l = make_bone_xform(hr.l_wr, hr.l_el, l_up_ref, ik_l.wrist, ik_l.elbow, l_fore_up);
      const RigidBoneXform h_xf_r = make_bone_xform(hr.r_wr, hr.r_el, r_up_ref, ik_r.wrist, ik_r.elbow, r_fore_up);
      const float hscale = std::clamp(p.hand_scale, 0.65f, 1.45f) * scale;

      auto fast_snorm8_h = [](float x) noexcept -> int8_t {
        const int v = int(x * 127.0f + (x >= 0.0f ? 0.5f : -0.5f));
        return int8_t(v < -127 ? -127 : (v > 127 ? 127 : v));
      };
      static thread_local std::vector<WorldVertex> s_hand_skinned;
      const size_t nv = hmesh.vertices.size();
      s_hand_skinned.resize(nv);
      for (size_t vi = 0; vi < nv; ++vi) {
        const auto& sv = hmesh.vertices[vi];
        const bool is_left = (sv.pos[0] < hr.cx);
        const auto& xf_h = is_left ? h_xf_l : h_xf_r;
        const auto& wrist_anchor = is_left ? ik_l.wrist : ik_r.wrist;
        std::array<float, 3> pos_out = xf_h.apply_pos(sv.pos);
        const std::array<float, 3> nrm_out = vnorm(xf_h.apply_dir(sv.normal));
        pos_out = vadd(wrist_anchor, vscale(vsub(pos_out, wrist_anchor), hscale));
        WorldVertex o{};
        o.position[0] = pos_out[0];
        o.position[1] = pos_out[1];
        o.position[2] = pos_out[2];
        o.normal[0] = fast_snorm8_h(nrm_out[0]);
        o.normal[1] = fast_snorm8_h(nrm_out[1]);
        o.normal[2] = fast_snorm8_h(nrm_out[2]);
        o.uv0[0] = sv.uv[0];
        o.uv0[1] = sv.uv[1];
        o.colour[0] = o.colour[1] = o.colour[2] = o.colour[3] = 255;
        s_hand_skinned[vi] = o;
      }

      const size_t n_idx = (hmesh.indices.size() / 3u) * 3u;
      for (size_t i = 0; i < n_idx; i += 3) {
        if (count + 3u > max_verts) break;
        const uint16_t i0 = hmesh.indices[i + 0];
        const uint16_t i1 = hmesh.indices[i + 1];
        const uint16_t i2 = hmesh.indices[i + 2];
        if (i0 >= nv || i1 >= nv || i2 >= nv) continue;
        dst[count++] = s_hand_skinned[i0];
        dst[count++] = s_hand_skinned[i2];
        dst[count++] = s_hand_skinned[i1];
      }
    };

    // Horizon Festival wristband (`DriverWristBand.skinbin`) rigidly attached to the wrist IK bone
    // and tinted by the player's current Horizon wristband tier colour (unique-vertex skinned).
    auto emit_wristband = [&](const world::SpectatorMeshLod& bmesh) {
      res.wristband_first = count;
      static std::mutex s_wb_mu;
      static std::unordered_map<RestCacheKey, std::array<float, 3>, RestCacheKeyHash> s_wb_cache;
      const RestCacheKey wkey{&bmesh, bmesh.vertices.size(), mesh_sig(bmesh)};
      std::array<float, 3> b_cent{};
      {
        std::lock_guard<std::mutex> lk(s_wb_mu);
        if (auto it = s_wb_cache.find(wkey); it != s_wb_cache.end()) {
          b_cent = it->second;
        } else {
          std::array<double, 3> bsum{0, 0, 0};
          for (const auto& v : bmesh.vertices) {
            bsum[0] += v.pos[0]; bsum[1] += v.pos[1]; bsum[2] += v.pos[2];
          }
          const double inv_n = 1.0 / double(std::max<size_t>(1, bmesh.vertices.size()));
          b_cent = {float(bsum[0] * inv_n), float(bsum[1] * inv_n), float(bsum[2] * inv_n)};
          if (s_wb_cache.size() >= 16) s_wb_cache.clear();
          s_wb_cache.emplace(wkey, b_cent);
        }
      }
      const bool near_lh = have_body && vlen(vsub(b_cent, src_lh)) < 0.35f;
      const bool near_rh = have_body && vlen(vsub(b_cent, src_rh)) < 0.35f;
      const bool on_left = near_lh ? true : (near_rh ? false : (b_cent[0] <= src_cx));
      const bool same_frame = near_lh || near_rh;
      const auto& xf_f = on_left ? xf_l_fore : xf_r_fore;
      const auto& rest_wr = on_left ? rest_l_wr : rest_r_wr;
      const auto& rest_el = on_left ? rest_l_el : rest_r_el;
      const auto& pose_wr = on_left ? ik_l.wrist : ik_r.wrist;
      const auto rest_wrist_cuff = vlerp(rest_el, rest_wr, 0.86f);
      const float hscale = (p.cockpit_only && !have_body && have_hands) ? std::clamp(p.hand_scale, 0.65f, 1.45f) : 1.0f;
      const bool do_hscale = std::fabs(hscale - 1.0f) > 1e-3f;

      auto fast_snorm8_w = [](float x) noexcept -> int8_t {
        const int v = int(x * 127.0f + (x >= 0.0f ? 0.5f : -0.5f));
        return int8_t(v < -127 ? -127 : (v > 127 ? 127 : v));
      };
      static thread_local std::vector<WorldVertex> s_wb_skinned;
      const size_t nv = bmesh.vertices.size();
      s_wb_skinned.resize(nv);
      for (size_t vi = 0; vi < nv; ++vi) {
        const auto& sv = bmesh.vertices[vi];
        const std::array<float, 3> base_p =
            same_frame ? map_rest(sv.pos)
                       : std::array<float, 3>{
                             rest_wrist_cuff[0] + (sv.pos[0] - b_cent[0]) * scale,
                             rest_wrist_cuff[1] + (sv.pos[1] - b_cent[1]) * scale,
                             rest_wrist_cuff[2] + (sv.pos[2] - b_cent[2]) * scale,
                         };
        std::array<float, 3> pos_out = xf_f.apply_pos(base_p);
        const std::array<float, 3> nrm_out = vnorm(xf_f.apply_dir(sv.normal));
        if (do_hscale) {
          pos_out = vadd(pose_wr, vscale(vsub(pos_out, pose_wr), hscale));
        }
        const float weave = 0.90f + 0.10f * std::sin(sv.uv[0] * 6.2831853f);
        WorldVertex o{};
        o.position[0] = pos_out[0];
        o.position[1] = pos_out[1];
        o.position[2] = pos_out[2];
        o.normal[0] = fast_snorm8_w(nrm_out[0]);
        o.normal[1] = fast_snorm8_w(nrm_out[1]);
        o.normal[2] = fast_snorm8_w(nrm_out[2]);
        o.uv0[0] = sv.uv[0];
        o.uv0[1] = sv.uv[1];
        o.colour[0] = uint8_t(std::clamp(int(float(p.wristband_rgba[0]) * weave), 0, 255));
        o.colour[1] = uint8_t(std::clamp(int(float(p.wristband_rgba[1]) * weave), 0, 255));
        o.colour[2] = uint8_t(std::clamp(int(float(p.wristband_rgba[2]) * weave), 0, 255));
        o.colour[3] = 255;
        s_wb_skinned[vi] = o;
      }

      const uint8_t wrist_bone = on_left ? 5u : 8u;
      const size_t n_idx = (bmesh.indices.size() / 3u) * 3u;
      for (size_t i = 0; i < n_idx; i += 3) {
        if (count + 3u > max_verts) break;
        const uint16_t i0 = bmesh.indices[i + 0];
        const uint16_t i1 = bmesh.indices[i + 1];
        const uint16_t i2 = bmesh.indices[i + 2];
        if (i0 >= nv || i1 >= nv || i2 >= nv) continue;
        // Skip stray non-wrist vertices in DriverWristBand.skinbin (e.g. bone 2/5) so
        // they never stretch across the cockpit when skinned by xf_r_fore.
        if (same_frame &&
            (bmesh.vertices[i0].bone0 != wrist_bone || bmesh.vertices[i1].bone0 != wrist_bone ||
             bmesh.vertices[i2].bone0 != wrist_bone)) {
          continue;
        }
        dst[count++] = s_wb_skinned[i0];
        dst[count++] = s_wb_skinned[i2];
        dst[count++] = s_wb_skinned[i1];
      }
      res.wristband_count = count - res.wristband_first;
    };

    if (p.cockpit_only) {
      // Driver01.skinbin's arm/hand partition is sculpted in a closed steering-wheel
      // grip and shares the exact rest frame used by our 2-bone IK solver (whereas
      // DriverHands01.skinbin is an unposed 54-bone open-palm bind pose).
      if (have_body) {
        emit_body_pass(*body_mesh, true);
      } else if (have_hands) {
        emit_cockpit_hands(*hands_mesh);
      }
      res.hands_count = count;
      res.main_count = count;
    } else if (have_body) {
      emit_body_pass(*body_mesh, true);
      res.hands_count = count;
      emit_body_pass(*body_mesh, false);
      res.main_count = count;
    }

    if (have_band && count > 0) {
      emit_wristband(*wristband_mesh);
    }

    res.total_count = count;
    res.used_skin_mesh = true;
    if (res.total_count > 0) return res;
  }

  // Improved procedural fallback driver when media/cars/Driver.zip is absent.
  auto push_ellipsoid = [&](const std::array<float, 3>& c, float rx, float ry, float rz,
                            const std::array<uint8_t, 4>& col, int stacks = 8, int slices = 14) {
    auto pt = [&](int st, int sl) -> std::array<float, 3> {
      const float phi = -0.5f * kPi + kPi * float(st) / float(stacks);
      const float th = 2.0f * kPi * float(sl) / float(slices);
      const float cp = std::cos(phi);
      return {c[0] + rx * cp * std::cos(th), c[1] + ry * std::sin(phi), c[2] + rz * cp * std::sin(th)};
    };
    for (int st = 0; st < stacks; ++st) {
      for (int sl = 0; sl < slices; ++sl) {
        const auto p00 = pt(st, sl);
        const auto p10 = pt(st + 1, sl);
        const auto p11 = pt(st + 1, sl + 1);
        const auto p01 = pt(st, sl + 1);
        if (st + 1 < stacks) push_tri(p00, p10, p11, col);
        if (st > 0) push_tri(p00, p11, p01, col);
      }
    }
  };

  res.head_above_pivot_y = 0.325f;
  std::array<float, 3> head_clamped = head;
  if (p.clamp_roof) {
    const float roof_limit = p.roof_max_y - 0.19f;
    if (head_clamped[1] > roof_limit) head_clamped[1] = std::max(chest[1] + 0.18f, roof_limit);
  }

  const std::array<uint8_t, 4> jacket{56, 66, 82, 255};
  const std::array<uint8_t, 4> cuff{38, 44, 54, 255};
  const std::array<uint8_t, 4> wristband = p.wristband_rgba;
  const std::array<uint8_t, 4> collar{168, 52, 68, 255};
  const std::array<uint8_t, 4> skin{184, 140, 114, 255};
  const std::array<uint8_t, 4> hair{48, 38, 32, 255};
  const std::array<uint8_t, 4> shades{22, 24, 30, 255};
  const std::array<uint8_t, 4> glove{38, 40, 46, 255};

  const auto l_wrist = vlerp(l_el, l_hand_ik, 0.82f);
  const auto r_wrist = vlerp(r_el, r_hand_ik, 0.82f);
  push_limb(l_el, l_wrist, 0.038f * p.hand_scale, jacket);
  push_limb(r_el, r_wrist, 0.038f * p.hand_scale, jacket);
  push_limb(l_wrist, l_hand_ik, 0.032f * p.hand_scale, wristband);
  push_limb(r_wrist, r_hand_ik, 0.032f * p.hand_scale, cuff);
  push_ellipsoid(l_hand_ik, 0.042f * p.hand_scale, 0.036f * p.hand_scale, 0.046f * p.hand_scale, glove, 6, 10);
  push_ellipsoid(r_hand_ik, 0.042f * p.hand_scale, 0.036f * p.hand_scale, 0.046f * p.hand_scale, glove, 6, 10);
  res.hands_count = count;

  if (!p.cockpit_only) {
    push_limb(l_sh, l_el, 0.048f, jacket);
    push_limb(r_sh, r_el, 0.048f, jacket);
    push_box(chest, {0.19f, 0, 0}, {0, 0.21f, 0}, {0, 0, 0.105f}, jacket);
    push_box({chest[0], chest[1] + 0.16f, chest[2] - 0.02f}, {0.205f, 0, 0}, {0, 0.048f, 0}, {0, 0, 0.11f}, collar);
    push_box({head_clamped[0], head_clamped[1] - 0.11f, head_clamped[2]}, {0.052f, 0, 0}, {0, 0.060f, 0}, {0, 0, 0.052f}, skin);
    push_ellipsoid(head_clamped, 0.098f, 0.115f, 0.112f, skin, 8, 14);
    push_ellipsoid({head_clamped[0], head_clamped[1] + 0.042f, head_clamped[2] + 0.015f}, 0.104f, 0.088f, 0.114f, hair, 8, 14);
    push_ellipsoid({head_clamped[0], head_clamped[1] + 0.008f, head_clamped[2] - 0.084f}, 0.078f, 0.028f, 0.032f, shades, 5, 10);
  }

  res.main_count = count;
  res.total_count = count;
  return res;
}

}  // namespace

void set_driver_wristband_color(uint32_t rgba) {
  g_driver_wristband_rgba.store(rgba, std::memory_order_relaxed);
}

bool Showroom::load_showcase_texture(const std::filesystem::path& game_root, int aircraft_kind, std::string& error) {
  (void)game_root;
  if (guest_ || !r_.device_) return true;
  if (showcase_tex_kind_ == aircraft_kind && showcase_tex_set_ != VK_NULL_HANDLE) return true;

  // Procedural Showcase aircraft meshes use cylindrical fuselage/wing UVs rather than the
  // retail .pgeo packed UV atlas (binding the packed .pgeo atlas smeared unrelated patches
  // and dark islands onto the wings/fuselage). Generate a crisp 256x256 brushed-metal /
  // riveted panel albedo detail map modulated by per-part vertex colours (fuse, trim, canopy).
  bake::Texture tex;
  tex.format = bake::TextureFormat::kRgba8;
  constexpr uint32_t kS = 256;
  std::vector<uint8_t> px(kS * kS * 4, 255);
  for (uint32_t y = 0; y < kS; ++y) {
    const float v = float(y) / float(kS - 1);
    for (uint32_t x = 0; x < kS; ++x) {
      const float u = float(x) / float(kS - 1);
      const size_t idx = (size_t(y) * kS + x) * 4;
      const bool panel_v = (y % 32 == 0) || (y % 32 == 1);
      const bool panel_u = (x % 64 == 0);
      const bool rivet = ((y % 32 == 4 || y % 32 == 28) && (x % 8 == 4)) ||
                         ((x % 64 == 4 || x % 64 == 60) && (y % 8 == 4));
      // Subtle brushed metallic grain + panel variation modulated cleanly by vertex color.
      const float grain = 0.96f + 0.04f * std::sin(u * 18.0f + float(y % 7) * 0.7f);
      const float panel_tint = (((x / 64) + (y / 32)) & 1) ? 0.95f : 1.00f;
      float shade = grain * panel_tint;
      if (panel_v || panel_u) shade *= 0.76f;
      else if (rivet) shade *= 0.86f;
      // Subtle top/bottom ambient shading along longitudinal seam.
      shade *= (0.94f + 0.06f * std::sin(v * 3.14159265f));
      const uint8_t c = uint8_t(std::clamp(int(std::lround(shade * 248.0f)), 0, 255));
      px[idx + 0] = c;
      px[idx + 1] = c;
      px[idx + 2] = c;
      px[idx + 3] = 255;
    }
  }
  tex.levels.push_back({kS, kS, std::move(px)});

  r_.wait_idle();
  r_.destroy_image(showcase_tex_);
  if (!upload_texture(&tex, true, showcase_tex_, error)) return false;
  if (showcase_tex_set_ == VK_NULL_HANDLE) {
    if (!create_world_single_set(showcase_tex_.view, showcase_tex_set_, error)) return false;
  } else {
    VkDescriptorImageInfo di{sampler_, showcase_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet wd{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    wd.dstSet = showcase_tex_set_;
    wd.dstBinding = 0;
    wd.descriptorCount = 1;
    wd.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    wd.pImageInfo = &di;
    vkUpdateDescriptorSets(r_.device_, 1, &wd, 0, nullptr);
  }
  showcase_tex_kind_ = aircraft_kind;
  return true;
}

void Showroom::set_showcase_mesh(const std::vector<ShowcaseVertex>& tris) {
  showcase_count_ = 0;
  if (!vfx_ready_ || !showcase_buf_.ready() || tris.empty()) return;
  const uint32_t n = uint32_t(std::min(tris.size(), size_t(kMaxShowcaseVerts)));
  auto* dst = static_cast<WorldVertex*>(showcase_buf_.data());
  auto snorm8 = [](float x) -> int8_t {
    return int8_t(std::clamp(std::lround(double(x) * 127.0), -127l, 127l));
  };
  for (uint32_t i = 0; i < n; ++i) {
    const auto& v = tris[i];
    WorldVertex& o = dst[i];
    o = WorldVertex{};
    o.position[0] = float(double(v.pos[0]) - world_origin_[0]);
    o.position[1] = v.pos[1];
    o.position[2] = float(double(v.pos[2]) - world_origin_[1]);
    o.normal[0] = snorm8(v.normal[0]);
    o.normal[1] = snorm8(v.normal[1]);
    o.normal[2] = snorm8(v.normal[2]);
    o.normal[3] = 0;
    o.uv0[0] = v.uv[0];
    o.uv0[1] = v.uv[1];
    for (int c = 0; c < 4; ++c) o.colour[c] = v.rgba[c];
  }
  showcase_count_ = n;
  ++showcase_buf_.ver;
}

bool Showroom::load_driver_assets() {
  if (guest_ || !r_.device_ || options_.game_root.empty()) return false;
  driver_assets_tried_ = true;
  driver_assets_loaded_ = false;

  std::error_code ec;
  std::filesystem::path zip_path = cars::mods::resolve(options_.game_root / "media" / "cars" / "Driver.zip");
  if (!std::filesystem::exists(zip_path, ec)) {
    zip_path = cars::mods::resolve(options_.game_root / "media" / "cars" / "driver.zip");
  }
  if (!std::filesystem::exists(zip_path, ec)) return false;

  std::string aerr;
  auto arc = fh1::Archive::open(zip_path, &aerr);
  if (!arc) return false;

  std::string body_mem, race_body_mem, hands_mem, band_mem, tex_mem, race_tex_mem;
  std::string traffic_body_mem[2], traffic_tex_mem[2];
  for (const auto& m : arc->members()) {
    const std::string ln = lower(m.name);
    const size_t slash = ln.find_last_of("/\\");
    const std::string base = (slash == std::string::npos) ? ln : ln.substr(slash + 1);
    if (ends_with(base, ".skinbin")) {
      if (base == "driverhands01.skinbin" || (hands_mem.empty() && base.find("driverhands") != std::string::npos))
        hands_mem = m.name;
      else if (base == "driverwristband.skinbin" || (band_mem.empty() && base.find("wrist") != std::string::npos))
        band_mem = m.name;
      else if (base == "drivertraffic01.skinbin")
        traffic_body_mem[0] = m.name;
      else if (base == "drivertraffic02.skinbin")
        traffic_body_mem[1] = m.name;
      else if (base == "driver01.skinbin")
        body_mem = m.name;
      else if (base == "driver02.skinbin") {
        race_body_mem = m.name;
        if (body_mem.empty()) body_mem = m.name;
      } else if (body_mem.empty() && base.rfind("driver", 0) == 0 && base.find("temp") == std::string::npos &&
                 base.find("hands") == std::string::npos && base.find("wrist") == std::string::npos &&
                 base.find("left") == std::string::npos && base.find("traffic") == std::string::npos)
        body_mem = m.name;
    } else if (ends_with(base, ".xds")) {
      if (base == "driver01_d.xds")
        tex_mem = m.name;
      else if (base == "driver02_d.xds") {
        race_tex_mem = m.name;
        if (tex_mem.empty()) tex_mem = m.name;
      } else if (base == "drivertraffic01_d.xds")
        traffic_tex_mem[0] = m.name;
      else if (base == "drivertraffic02_d.xds")
        traffic_tex_mem[1] = m.name;
      else if (tex_mem.empty() && base.find("driver") != std::string::npos &&
               base.find("traffic") == std::string::npos && base.find("_d.") != std::string::npos)
        tex_mem = m.name;
    }
  }
  auto try_skin = [&](const std::string& mem, world::SpectatorMeshLod& dst) {
    if (mem.empty()) return;
    const auto rd = arc->read(mem);
    if (rd.ok() && !rd.data.empty()) (void)world::parse_skinbin(rd.data, dst, 0);
  };
  try_skin(body_mem, driver_body_mesh_);
  try_skin(hands_mem, driver_hands_mesh_);
  try_skin(band_mem, driver_wristband_mesh_);
  for (int i = 0; i < 2; ++i) try_skin(traffic_body_mem[i], driver_traffic_mesh_[i]);
  if (driver_body_mesh_.vertices.empty() || driver_body_mesh_.indices.size() < 3) return false;
  auto load_driver_tex = [&](const std::string& mem, GpuTexture& gpu_tex, VkDescriptorSet& tex_set) {
    if (mem.empty() || tex_set != VK_NULL_HANDLE) return;
    const auto rd = arc->read(mem);
    if (!rd.ok() || rd.data.empty()) return;
    auto xr = fh1::decode_xds(rd.data, false);
    if (!xr.levels.empty() && xr.levels[0].width > 0 && xr.levels[0].height > 0 &&
        xr.levels[0].rgba.size() == size_t(xr.levels[0].width) * xr.levels[0].height * 4) {
      bake::Texture tex;
      tex.name = mem;
      tex.format = bake::TextureFormat::kRgba8;
      tex.levels.push_back({xr.levels[0].width, xr.levels[0].height, std::move(xr.levels[0].rgba)});
      std::string uerr;
      if (upload_texture(&tex, true, gpu_tex, uerr)) (void)create_world_single_set(gpu_tex.view, tex_set, uerr);
    }
  };
  load_driver_tex(tex_mem, driver_tex_, driver_tex_set_);
  for (int i = 0; i < 2; ++i) load_driver_tex(traffic_tex_mem[i], driver_traffic_tex_[i], driver_traffic_tex_set_[i]);
  if (!race_body_mem.empty() || !race_tex_mem.empty()) {
    auto& rv = driver_race_variant(this);
    try_skin(race_body_mem, rv.body_mesh);
    auto rtex = std::make_shared<GpuTexture>();
    load_driver_tex(race_tex_mem, *rtex, rv.tex_set);
    if (rtex->view) {
      rv.tex_view = rtex->view;
      rv.destroy_tex = [rptr = &r_, rtex]() mutable { rptr->destroy_image(*rtex); };
    }
    rv.loaded = !rv.body_mesh.vertices.empty() && rv.tex_set != VK_NULL_HANDLE;
  }

  driver_assets_loaded_ = true;
  return true;
}

void Showroom::update_driver_mesh(float wheel_rad) {
  if (!driver_buf_.ready()) {
    driver_count_ = 0;
    driver_hands_count_ = 0;
    driver_pose_cached_ = false;
    return;
  }
  if (!driver_assets_tried_ && !guest_ && r_.device_ && !options_.game_root.empty()) (void)load_driver_assets();
  // Steering wheel centre, axis & grip radius in car model space (+X right, +Y up, -Z forward, +Z rearward).
  DriverPoseParams params{};
  if (cockpit_rigs_[0].valid) {
    params.pivot = cockpit_rigs_[0].pivot;
    params.axis = cockpit_rigs_[0].axis;
    params.rim_r = cockpit_rigs_[0].radius;
  } else {
    // CAR-26: Fallback seat origin from Data_Car part_positions[9] via body_to_model_.
    const auto& seat_b = car_.car.part_positions[9];
    const float mag2 = seat_b[0] * seat_b[0] + seat_b[1] * seat_b[1] + seat_b[2] * seat_b[2];
    if (mag2 > 1e-4f) {
      const float sx = body_to_model_[0] * seat_b[0] + body_to_model_[4] * seat_b[1] +
                       body_to_model_[8] * seat_b[2] + body_to_model_[12];
      const float sy = body_to_model_[1] * seat_b[0] + body_to_model_[5] * seat_b[1] +
                       body_to_model_[9] * seat_b[2] + body_to_model_[13];
      const float sz = body_to_model_[2] * seat_b[0] + body_to_model_[6] * seat_b[1] +
                       body_to_model_[10] * seat_b[2] + body_to_model_[14];
      params.pivot = {sx, sy + 0.36f, sz - 0.36f};
    }
  }
  if (std::fabs(cockpit_wheel_rot_offset_rad_) > 1e-5f) {
    const float cr = std::cos(cockpit_wheel_rot_offset_rad_), sr = std::sin(cockpit_wheel_rot_offset_rad_);
    const float ny = cr * params.axis[1] - sr * params.axis[2];
    const float nz = sr * params.axis[1] + cr * params.axis[2];
    params.axis[1] = ny;
    params.axis[2] = nz;
  }
  // Apply only the relative cockpit wheel delta (DriverHandsOffset is an absolute rig origin).
  params.pivot[0] += cockpit_wheel_pos_offset_[0];
  params.pivot[1] += cockpit_wheel_pos_offset_[1];
  params.pivot[2] -= cockpit_wheel_pos_offset_[2];
  params.wheel_rad = wheel_rad;
  params.shift_blend = driver_shift_blend_;
  params.handbrake_blend = driver_handbrake_blend_;
  params.hand_scale = std::clamp(driver_hands_scale_, 0.65f, 1.45f);
  // CAR-26: Disable roof head-clamp on open-top cars.
  const std::string car_l = lower(car_.car.media_name + " " + car_.car.display_name);
  static constexpr const char* kOpenTopKeys[] = {"spider",    "spyder",    "roadster", "cabrio", "convertible",
                                                 "barchetta", "speedster", "targa",    "open",   "cobra",
                                                 "ariel",     "radical",   "caterham", "x-bow",  "xbow"};
  const bool open_top_car = std::any_of(std::begin(kOpenTopKeys), std::end(kOpenTopKeys),
                                        [&](const char* k) { return car_l.find(k) != std::string::npos; });
  const bool want_race_drv = (current_driver_hands_mode() == 0u);
  const DriverRaceVariant* race_var = find_driver_race_variant(this);
  const bool use_race_skin = want_race_drv && race_var && !race_var->body_mesh.vertices.empty();
  set_driver_open_cockpit(this, open_top_car);
  params.clamp_roof = have_bounds_ && !open_top_car;
  params.roof_max_y = bounds_max_[1];
  params.cockpit_only = cockpit_camera_active_;
  params.wristband_rgba = current_driver_wristband_rgba();
  params.wristband_rgba[3] = use_race_skin ? 254u : 255u;  // encodes active variant in cache key
  const float wheel_eps = cockpit_camera_active_ ? 0.002f : 0.015f;
  if (driver_pose_cached_ && driver_count_ > 0 && driver_cached_cockpit_ == cockpit_camera_active_ &&
      driver_cached_assets_ == driver_assets_loaded_ && driver_cached_band_ == params.wristband_rgba &&
      std::fabs(params.wheel_rad - driver_cached_wheel_rad_) < wheel_eps &&
      std::fabs(params.shift_blend - driver_cached_shift_) < 0.005f &&
      std::fabs(params.handbrake_blend - driver_cached_handbrake_) < 0.005f &&
      std::fabs(params.hand_scale - driver_cached_hand_scale_) < 0.002f &&
      std::fabs(params.pivot[0] - driver_cached_pivot_[0]) < 1e-4f &&
      std::fabs(params.pivot[1] - driver_cached_pivot_[1]) < 1e-4f &&
      std::fabs(params.pivot[2] - driver_cached_pivot_[2]) < 1e-4f) {
    return;
  }
  params.wristband_rgba[3] = 255u;
  driver_count_ = driver_hands_count_ = 0;
  const world::SpectatorMeshLod* body_skin =
      driver_assets_loaded_ ? (use_race_skin ? &race_var->body_mesh : &driver_body_mesh_) : nullptr;
  auto valid_skin = [&](const world::SpectatorMeshLod& m) {
    return (driver_assets_loaded_ && !m.vertices.empty() && m.indices.size() >= 3) ? &m : nullptr;
  };
  const world::SpectatorMeshLod* hands_skin = valid_skin(driver_hands_mesh_);
  const world::SpectatorMeshLod* band_skin = valid_skin(driver_wristband_mesh_);
  const DriverEmitResult res = emit_driver_geometry(
      body_skin, hands_skin, band_skin, params, static_cast<WorldVertex*>(driver_buf_.data()), kMaxDriverVerts);
  driver_hands_count_ = res.hands_count;
  driver_count_ = res.total_count;
  player_driver_ranges_ = {
      0u, res.main_count, res.wristband_first, res.wristband_count, cockpit_camera_active_, res.used_skin_mesh,
  };
  has_player_driver_ranges_ = true;
  driver_pose_cached_ = (driver_count_ > 0);
  driver_cached_cockpit_ = cockpit_camera_active_;
  driver_cached_assets_ = driver_assets_loaded_;
  driver_cached_wheel_rad_ = params.wheel_rad;
  driver_cached_shift_ = params.shift_blend;
  driver_cached_handbrake_ = params.handbrake_blend;
  driver_cached_hand_scale_ = params.hand_scale;
  driver_cached_pivot_ = params.pivot;
  driver_cached_band_ = params.wristband_rgba;
  driver_cached_band_[3] = use_race_skin ? 254u : 255u;
  if (driver_count_ > 0) ++driver_buf_.ver;
}

void Showroom::record_driver_draw(VkCommandBuffer cmd) {
  if (!draw_driver_ || hub_room_active_ || !vfx_ready_ || !world_opaque_ || !world_white_set_) return;
  if (!driver_assets_tried_ && !guest_ && r_.device_ && !options_.game_root.empty()) {
    (void)load_driver_assets();
  }
  const PlayerDriverRangeState ranges = player_driver_ranges_;
  const bool have_ranges = has_player_driver_ranges_;
  const uint32_t fallback_verts = cockpit_camera_active_ ? driver_hands_count_ : driver_count_;
  const uint32_t main_verts =
      have_ranges
          ? ((cockpit_camera_active_ && !ranges.built_for_cockpit)
                 ? std::min(driver_hands_count_, driver_count_)
                 : std::min(ranges.main_count, driver_count_))
          : fallback_verts;
  const uint32_t band_first = have_ranges ? std::min(ranges.wristband_first, driver_count_) : 0u;
  const uint32_t band_verts =
      (have_ranges && band_first + ranges.wristband_count <= driver_count_) ? ranges.wristband_count : 0u;
  const bool draw_player = draw_car_ && (main_verts > 0 || band_verts > 0) && driver_buf_.ready();
  const bool has_guests = !instances_.empty();
  if (!draw_player && !has_guests) return;

  const DriverRaceVariant* race_var = find_driver_race_variant(this);
  const VkDescriptorSet player_tex_set =
      (current_driver_hands_mode() == 0u && race_var && race_var->tex_set != VK_NULL_HANDLE) ? race_var->tex_set
                                                                                             : driver_tex_set_;
  const bool use_tex =
      driver_assets_loaded_ && player_tex_set != VK_NULL_HANDLE && (!have_ranges || ranges.used_skin_mesh);
  const bool sc_day_only =
      !(vol_beam_count_ > 0u && vol_night_factor_ > 0.015f) &&
      (frame_.dyn_light_meta[0] < 0.5f) && (frame_.ground_color[3] >= -0.5f);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, (sc_day_only && world_opaque_day_) ? world_opaque_day_ : world_opaque_);
  vkCmdSetDepthBias(cmd, 0.0f, 0.0f, 0.0f);
  r_.apply_vrs(cmd);
  const VkDescriptorSet sets[2] = {frame_set_, use_tex ? player_tex_set : world_white_set_};
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, sets, 0, nullptr);

  ShowroomPush pc{};
  for (int i = 0; i < 3; ++i) {
    pc.uv0[i] = world_sun_[i];
    pc.uv1[i] = world_up_[i];
  }
  pc.uv0[3] = 2.0f;  // swap = none
  pc.uv1[3] = world_up_[3];
  pc.tint[0] = pc.tint[1] = pc.tint[2] = pc.tint[3] = 1.0f;
  pc.params[0] = 0.0f;                             // kOpaque
  pc.params[1] = use_tex ? (1.0f + 4194304.0f) : (65536.0f + 4194304.0f);  // kFlagDriver + kFlagTextured/VertexLit
  pc.params[2] = cockpit_camera_active_ ? 0.0f : (is_driver_open_cockpit(this) ? 2.0f : 1.0f);
  pc.params[3] = 1.0f;

  bool bound_white_for_band = false;
  if (draw_player) {
    VkDeviceSize at = dyn_sync(driver_buf_, VkDeviceSize(driver_count_) * sizeof(WorldVertex));
    vkCmdBindVertexBuffers(cmd, 0, 1, &driver_buf_.buf.buffer, &at);
    identity(pc.model);  // player driver vertices are in car model space
    if (main_verts > 0) {
      vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof pc, &pc);
      vkCmdDraw(cmd, main_verts, 1, ranges.main_first, 0);
    }
    if (band_verts > 0) {
      // Draw Horizon wristband (`DriverWristBand.skinbin`) with vertex-lit tier tinting.
      if (use_tex) {
        const VkDescriptorSet wsets[2] = {frame_set_, world_white_set_};
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, wsets, 0, nullptr);
        bound_white_for_band = true;
      }
      pc.params[1] = 65536.0f + 4194304.0f;  // kFlagDriver | kFlagVertexLit
      vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                         sizeof pc, &pc);
      vkCmdDraw(cmd, band_verts, 1, band_first, 0);
    }
  }

  // Render an independent neutral-pose seated driver inside nearby AI / festival / traffic cars,
  // positioned at each guest car's own LHD/RHD/center seat (never cloning the player's driver_buf_).
  if (!has_guests) return;
  if (bound_white_for_band && use_tex) {
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, sets, 0, nullptr);
    pc.params[1] = 1.0f + 4194304.0f;  // restore kFlagDriver | kFlagTextured for guest driver body mesh
  }
  GuestDriverCache* guest_cache = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_guest_driver_mutex);
    auto& ptr = g_guest_driver_caches[this];
    if (!ptr) {
      auto c = std::make_unique<GuestDriverCache>();
      auto build_slot = [&](GuestDriverSlot& sl, const world::SpectatorMeshLod* skin) {
        const VkDeviceSize bytes = VkDeviceSize(kMaxDriverVerts) * sizeof(WorldVertex);
        if (!r_.create_buffer(bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, sl.vb)) {
          return;
        }
        if (vmaMapMemory(r_.allocator_, sl.vb.allocation, &sl.mapped) != VK_SUCCESS) {
          sl.mapped = nullptr;
          r_.destroy_buffer(sl.vb);
          return;
        }
        DriverPoseParams neutral{};
        neutral.pivot = {0.0f, 0.0f, 0.0f};
        neutral.wheel_rad = 0.0f;
        neutral.shift_blend = 0.0f;
        neutral.handbrake_blend = 0.0f;
        neutral.hand_scale = 1.0f;
        neutral.clamp_roof = false;
        neutral.cockpit_only = false;
        const DriverEmitResult gr = emit_driver_geometry(
            skin, nullptr, nullptr, neutral, static_cast<WorldVertex*>(sl.mapped), kMaxDriverVerts);
        sl.vert_count = gr.main_count;
        sl.head_above_pivot_y = gr.head_above_pivot_y;
        sl.back_behind_pivot_z = gr.back_behind_pivot_z;
        sl.built = (sl.vert_count > 0);
      };
      build_slot(c->slots[0], driver_assets_loaded_ ? &driver_body_mesh_ : nullptr);
      for (int i = 0; i < 2; ++i) {
        if (driver_assets_loaded_ && !driver_traffic_mesh_[i].vertices.empty() &&
            driver_traffic_mesh_[i].indices.size() >= 3) {
          build_slot(c->slots[1 + i], &driver_traffic_mesh_[i]);
        }
      }
      if (c->slots[0].built) {
        ptr = std::move(c);
        Renderer* rptr = &r_;
        const Showroom* key = this;
        {
          std::lock_guard<std::mutex> rlock(retired_mutex_);
          retired_.push_back({std::numeric_limits<uint64_t>::max(), [rptr, key]() {
                                std::unique_ptr<GuestDriverCache> doomed;
                                {
                                  std::lock_guard<std::mutex> lk(g_guest_driver_mutex);
                                  auto jt = g_guest_driver_caches.find(key);
                                  if (jt != g_guest_driver_caches.end()) {
                                    doomed = std::move(jt->second);
                                    g_guest_driver_caches.erase(jt);
                                  }
                                }
                                if (doomed) {
                                  for (auto& sl : doomed->slots) {
                                    if (sl.vb.allocation) {
                                      if (sl.mapped) vmaUnmapMemory(rptr->allocator_, sl.vb.allocation);
                                      rptr->destroy_buffer(sl.vb);
                                    }
                                  }
                                }
                              }});
        }
      } else {
        for (auto& sl : c->slots) {
          if (sl.vb.allocation) {
            if (sl.mapped) vmaUnmapMemory(r_.allocator_, sl.vb.allocation);
            r_.destroy_buffer(sl.vb);
          }
        }
      }
    }
    guest_cache = ptr.get();
  }
  if (!guest_cache || !guest_cache->slots[0].built || guest_cache->slots[0].vert_count == 0) return;

  auto guest_has_baked_driver = [](const Showroom* g) -> bool {
    if (!g) return false;
    // When we stripped the baked collapsed-UV mannequin from a traffic car's `seatL`,
    // replace it with an authentic textured `DriverTraffic01`/`02` civilian driver.
    if (g->stripped_baked_driver_) return false;
    if (g->options_.is_traffic || !g->has_drivable_mesh_) return true;
    for (const auto& d : g->draws_) {
      if (d.part_name.find("driver") != std::string::npos || d.part_name.find("silhouette") != std::string::npos) {
        return true;
      }
    }
    return false;
  };

  auto resolve_guest_seat = [&](const Showroom* g, const GuestDriverSlot& slot) -> std::array<float, 3> {
    // Colorado US default: LHD seat (-X left, +Y up, -Z forward in car model space).
    std::array<float, 3> seat{-0.34f, 0.72f, 0.08f};
    if (!g) return seat;
    if (g->stripped_baked_driver_) {
      seat[0] = 0.5f * (g->baked_driver_min_[0] + g->baked_driver_max_[0]);
      seat[1] = g->baked_driver_max_[1] - slot.head_above_pivot_y;
      seat[2] = std::clamp(g->baked_driver_max_[2] - slot.back_behind_pivot_z,
                           g->baked_driver_min_[2], g->baked_driver_max_[2]);
    } else if (g->cockpit_rigs_[0].valid) {
      seat = g->cockpit_rigs_[0].pivot;
    } else {
      const auto& sw = g->car_.car.part_positions[9];
      if ((std::fabs(sw[0]) + std::fabs(sw[1]) + std::fabs(sw[2])) > 1e-4f) {
        // CarPartPositions[9] is in body frame (y=0 at ground, +Z forward); transform directly
        // through g->body_to_model_ (column-major) into car model space (-Z forward) so SUVs
        // and sedans seat the driver inside the cabin instead of +lift through the roof.
        const float* m = g->body_to_model_;
        const float mx = m[0] * sw[0] + m[4] * sw[1] + m[8] * sw[2] + m[12];
        const float my = m[1] * sw[0] + m[5] * sw[1] + m[9] * sw[2] + m[13];
        const float mz = m[2] * sw[0] + m[6] * sw[1] + m[10] * sw[2] + m[14];
        seat = {mx, my, mz};
      } else if (g->have_bounds_) {
        seat[0] = -0.34f;
        seat[1] = std::clamp(g->bounds_max_[1] - slot.head_above_pivot_y - 0.16f, 0.45f, 1.15f);
        seat[2] = 0.08f;
      }
    }
    if (g->have_bounds_) {
      // Apply floor minimum BEFORE roof clearance so low-slung supercars never push the head through the roof.
      const float floor_limit = g->bounds_min_[1] + 0.30f;
      if (seat[1] < floor_limit) seat[1] = floor_limit;
      const float head_top_y = seat[1] + slot.head_above_pivot_y;
      const float roof_limit = g->bounds_max_[1] - 0.13f;
      if (head_top_y > roof_limit) {
        seat[1] -= (head_top_y - roof_limit);
      }
    }
    return seat;
  };

  int bound_variant = -1;
  const VkDeviceSize zero_off = 0;
  for (const auto& in : instances_) {
    if (!in.car || in.fade_alpha < 0.5f) continue;
    if (guest_has_baked_driver(in.car)) continue;
    const float dx = in.model[12] - frame_.eye[0];
    const float dy = in.model[13] - frame_.eye[1];
    const float dz = in.model[14] - frame_.eye[2];
    if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz)) continue;
    if (dx * dx + dy * dy + dz * dz > 95.0f * 95.0f) continue;

    int variant = 0;
    if (in.car->options_.is_traffic || !in.car->has_drivable_mesh_) {
      uint64_t h = reinterpret_cast<uintptr_t>(in.car) * 0x9e3779b97f4a7c15ull;
      if (in.has_paint) {
        h ^= uint64_t(std::lround(in.paint_rgb[0] * 255.0f)) * 0xbf58476d1ce4e5b9ull;
        h ^= uint64_t(std::lround(in.paint_rgb[1] * 255.0f)) * 0x94d049bb133111ebull;
        h ^= uint64_t(std::lround(in.paint_rgb[2] * 255.0f)) * 0x517cc1b727220a95ull;
      }
      const int pick = 1 + int((h >> 32) & 1u);
      const int alt = (pick == 1) ? 2 : 1;
      if (guest_cache->slots[pick].built) variant = pick;
      else if (guest_cache->slots[alt].built) variant = alt;
    }

    const GuestDriverSlot& slot = guest_cache->slots[variant];
    if (variant != bound_variant) {
      vkCmdBindVertexBuffers(cmd, 0, 1, &slot.vb.buffer, &zero_off);
      VkDescriptorSet tex_set = (variant > 0 && driver_traffic_tex_set_[variant - 1] != VK_NULL_HANDLE)
                                    ? driver_traffic_tex_set_[variant - 1]
                                    : (use_tex ? driver_tex_set_ : world_white_set_);
      const bool slot_textured = (tex_set != world_white_set_);
      const VkDescriptorSet vsets[2] = {frame_set_, tex_set};
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, vsets, 0, nullptr);
      pc.params[1] = (slot_textured ? 1.0f : 65536.0f) + 4194304.0f;
      pc.params[2] = 1.0f;
      bound_variant = variant;
    }

    const auto seat = resolve_guest_seat(in.car, slot);
    float seat_m[16];
    identity(seat_m);
    seat_m[12] = seat[0];
    seat_m[13] = seat[1];
    seat_m[14] = seat[2];
    multiply(in.model, seat_m, pc.model);
    vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof pc, &pc);
    vkCmdDraw(cmd, slot.vert_count, 1, 0, 0);
  }
}


void Showroom::record_showcase_draw(VkCommandBuffer cmd) {
  if (!vfx_ready_ || showcase_count_ == 0 || !world_opaque_) return;
  // Procedural Showcase Event 223 balloon uses vertex-colored Festival gores,
  // wicker basket, burner & cables; binding the packed .pgeo atlas smeared
  // arbitrary atlas patches onto the sphere and cables. Use kFlagVertexLit for
  // the procedural balloon (kind == 1) and the loaded texture for aircraft.
  const bool use_showcase_tex = (showcase_tex_set_ != VK_NULL_HANDLE) && (showcase_tex_kind_ != 1);
  VkDescriptorSet mat_set = use_showcase_tex ? showcase_tex_set_ : world_white_set_;
  if (!mat_set) return;
  const bool sc_day_only =
      !(vol_beam_count_ > 0u && vol_night_factor_ > 0.015f) &&
      (frame_.dyn_light_meta[0] < 0.5f) && (frame_.ground_color[3] >= -0.5f);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, (sc_day_only && world_opaque_day_) ? world_opaque_day_ : world_opaque_);
  vkCmdSetDepthBias(cmd, 0.0f, 0.0f, 0.0f);
  r_.apply_vrs(cmd);
  const VkDescriptorSet sets[2] = {frame_set_, mat_set};
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, world_pipeline_layout_, 0, 2, sets, 0, nullptr);
  ShowroomPush pc{};
  std::memcpy(pc.model, world_transform_, sizeof pc.model);
  for (int i = 0; i < 3; ++i) {
    pc.uv0[i] = world_sun_[i];
    pc.uv1[i] = world_up_[i];
  }
  pc.uv0[3] = 2.0f;  // swap = none
  pc.uv1[3] = world_up_[3];
  pc.tint[0] = pc.tint[1] = pc.tint[2] = pc.tint[3] = 1.0f;  // UV tiling 1x1
  pc.params[0] = 0.0f;  // kOpaque
  // Combine kFlagTextured (1) with kFlagVertexLit (65536) for aircraft so the brushed-aluminum
  // panel texture modulates each part's per-vertex livery colour cleanly.
  pc.params[1] = use_showcase_tex ? float(1u | 65536u) : 65536.0f;
  pc.params[2] = 0.0f;
  pc.params[3] = 1.0f;
  vkCmdPushConstants(cmd, world_pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                     sizeof pc, &pc);
  VkDeviceSize at = dyn_sync(showcase_buf_, VkDeviceSize(showcase_count_) * sizeof(WorldVertex));
  vkCmdBindVertexBuffers(cmd, 0, 1, &showcase_buf_.buf.buffer, &at);
  vkCmdDraw(cmd, showcase_count_, 1, 0, 0);
}


}  // namespace carview
