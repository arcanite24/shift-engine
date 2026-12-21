// Unit tests for Granny2 v7 6-format curve evaluators and hierarchical skeleton FK.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

#include "world/gr2_curve_eval.h"

namespace {

int g_fails = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fails;
  }
}

bool near_f(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}

uint16_t pack_c15(float v) {
  constexpr float kInvSqrt2 = 0.70710678118654752440f;
  const float u = std::clamp((v + kInvSqrt2) / (2.0f * kInvSqrt2), 0.0f, 1.0f);
  return uint16_t(std::lround(u * 32767.0f)) & 0x7FFFu;
}

uint8_t pack_c7(float v) {
  constexpr float kInvSqrt2 = 0.70710678118654752440f;
  const float u = std::clamp((v + kInvSqrt2) / (2.0f * kInvSqrt2), 0.0f, 1.0f);
  return uint8_t(std::lround(u * 127.0f)) & 0x7Fu;
}

}  // namespace

int main() {
  using namespace world;

  // 1. DaIdentity
  {
    Gr2CurveData id{};
    id.format = Gr2CurveFormat::kDaIdentity;
    const auto v = eval_gr2_curve_vec3(id, 0.5f, {1.0f, 2.0f, 3.0f});
    check(near_f(v[0], 1.0f) && near_f(v[1], 2.0f) && near_f(v[2], 3.0f), "DaIdentity vec3");
    const auto q = eval_gr2_curve_quat(id, 0.5f);
    check(near_f(q[0], 0.0f) && near_f(q[1], 0.0f) && near_f(q[2], 0.0f) && near_f(q[3], 1.0f), "DaIdentity quat");
  }

  // 2. D3Constant32f & D4Constant32f
  {
    Gr2CurveData c3{};
    c3.format = Gr2CurveFormat::kD3Constant32f;
    c3.controls = {4.0f, -2.5f, 8.0f};
    const auto v = eval_gr2_curve_vec3(c3, 1.25f);
    check(near_f(v[0], 4.0f) && near_f(v[1], -2.5f) && near_f(v[2], 8.0f), "D3Constant32f");

    Gr2CurveData c4{};
    c4.format = Gr2CurveFormat::kD4Constant32f;
    c4.controls = {0.0f, 0.70710678f, 0.0f, 0.70710678f};
    const auto q = eval_gr2_curve_quat(c4, 0.3f);
    check(near_f(q[1], 0.7071f) && near_f(q[3], 0.7071f), "D4Constant32f");
  }

  // 3. DaK32fC32f (position + quaternion)
  {
    Gr2CurveData vp{};
    vp.format = Gr2CurveFormat::kDaK32fC32f;
    vp.dim = 3u;
    vp.knots = {0.0f, 2.0f};
    vp.controls = {0.0f, 1.0f, 2.0f, 4.0f, 5.0f, 10.0f};
    const auto m = eval_gr2_curve_vec3(vp, 1.0f);
    check(near_f(m[0], 2.0f) && near_f(m[1], 3.0f) && near_f(m[2], 6.0f), "DaK32fC32f vec3 midpoint");

    Gr2CurveData vq{};
    vq.format = Gr2CurveFormat::kDaK32fC32f;
    vq.dim = 4u;
    vq.knots = {0.0f, 1.0f};
    vq.controls = {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    const auto qm = eval_gr2_curve_quat(vq, 0.5f);
    check(near_f(qm[1], 0.7071f, 2e-3f) && near_f(qm[3], 0.7071f, 2e-3f), "DaK32fC32f quat midpoint");
  }

  // 4. D4nK16uC15u (15-bit smallest-three quaternion curve)
  {
    Gr2CurveData q15{};
    q15.format = Gr2CurveFormat::kD4nK16uC15u;
    q15.one_over_knot_scale = 0.01f;
    q15.knots_u16 = {0u, 100u};
    // Knot 0: identity (w=1 dropped -> selector=3 => c1 top bit=1, c2 top bit=1)
    const uint16_t id0 = pack_c15(0.0f);
    const uint16_t id1 = uint16_t(0x8000u | pack_c15(0.0f));
    const uint16_t id2 = uint16_t(0x8000u | pack_c15(0.0f));
    // Knot 1: 90 deg yaw (x=0, y=0.7071, z=0, w=0.7071 -> drop w, selector=3)
    const uint16_t y0 = pack_c15(0.0f);
    const uint16_t y1 = uint16_t(0x8000u | pack_c15(0.70710678f));
    const uint16_t y2 = uint16_t(0x8000u | pack_c15(0.0f));
    q15.controls_u16 = {id0, id1, id2, y0, y1, y2};
    const auto q_end = eval_gr2_curve_quat(q15, 1.0f);
    check(near_f(q_end[1], 0.7071f, 2e-3f) && near_f(q_end[3], 0.7071f, 2e-3f), "D4nK16uC15u 90deg yaw");
  }

  // 5. D4nK8uC7u (7-bit smallest-three quaternion curve)
  {
    Gr2CurveData q7{};
    q7.format = Gr2CurveFormat::kD4nK8uC7u;
    q7.one_over_knot_scale = 0.05f;
    q7.knots_u8 = {0u, 20u};
    const uint8_t a0 = pack_c7(0.0f);
    const uint8_t a1 = uint8_t(0x80u | pack_c7(0.5f));
    const uint8_t a2 = uint8_t(0x80u | pack_c7(0.0f));
    q7.controls_u8 = {a0, a1, a2, a0, a1, a2};
    const auto q = eval_gr2_curve_quat(q7, 0.5f);
    check(near_f(q[1], 0.5f, 0.02f) && near_f(q[3], 0.8660f, 0.02f), "D4nK8uC7u 60deg yaw");
  }

  // 6. Hierarchical skeleton FK
  {
    std::vector<Gr2SkeletonBone> skel(2);
    skel[0].parent_index = -1;
    skel[1].parent_index = 0;
    std::vector<Gr2BoneLocalPose> poses(2);
    poses[0].position = {10.0f, 0.0f, 0.0f};
    poses[0].orientation = {0.0f, 0.70710678f, 0.0f, 0.70710678f};  // +90 deg around Y (Z -> X, X -> -Z)
    poses[1].position = {0.0f, 0.0f, 2.0f};
    std::vector<std::array<float, 16>> mats;
    compute_gr2_skeleton_fk(skel, poses, mats);
    check(mats.size() == 2u, "FK count");
    check(near_f(mats[1][12], 12.0f, 2e-3f) && near_f(mats[1][13], 0.0f, 2e-3f) && near_f(mats[1][14], 0.0f, 2e-3f),
          "FK child world translation");
  }

  if (g_fails == 0) {
    std::printf("gr2_curve_eval_tests: PASS (6 formats + skeleton FK)\n");
    return 0;
  }
  return 1;
}
