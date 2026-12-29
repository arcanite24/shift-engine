// Pass F / F.2 / F.3 100%-RE unit + negative-control tests:
// 1. Cockpit driver hands palm-hollow grip anchor, direct wrist 2-bone IK, single wrist-anchored
//    forearm/hand 1:1 roll with zero +/-90 deg inverted-U cuff hairpin across FH1/FH2/FM3 skins
//    on a real downward-tilted retail steering column ax=(0, -0.35, -0.94).
// 2. FM3 FOR_Fiesta_09 cockpit gloves Driver.xds logo preservation & fm3_from_eval gamma output.
// 3. FH2 AUD_R8Plus_13 cockpit_solid interior_lod0.xds sampling, linearized kCarbon mirrorL,
//    and active rear wing (`winga`) deployment.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "cars/visual_setup.h"
#include "fh1data/archive.h"
#include "render/driver_hand_rig.h"
#include "shift/core/io_utils.h"
#include "world/world_anim.h"

namespace pass_f_checks {

using ExpectFn = void (*)(bool, const char*);

inline std::vector<world::SpectatorMeshLod::Vertex> make_retail_driver_hand_fixture() {
  std::vector<world::SpectatorMeshLod::Vertex> verts;
  auto push = [&](uint8_t b, float x, float y, float z) {
    world::SpectatorMeshLod::Vertex v{};
    v.pos = {x, y, z};
    v.normal = {0.0f, 1.0f, 0.0f};
    v.bone0 = b;
    v.weight0 = 255u;
    verts.push_back(v);
  };
  push(2u, -0.430f, 0.960f, 0.100f);
  push(3u, -0.640f, 0.780f, 0.060f);
  push(6u, -0.220f, 0.780f, 0.060f);
  for (int i = 0; i < 40; ++i) {
    const float t = float(i) / 39.0f;
    push(5u, -0.564f - 0.114f * t, 0.660f + 0.072f * t, -0.466f + 0.080f * t);
    push(8u, -0.278f + 0.113f * t, 0.662f + 0.072f * t, -0.462f + 0.080f * t);
  }
  for (int i = 0; i < 80; ++i) {
    const float t = float(i) / 79.0f;
    push(5u, -0.648f - 0.045f * t, 0.700f - 0.060f * t, -0.310f + 0.215f * t);
    push(8u, -0.200f + 0.045f * t, 0.700f - 0.060f * t, -0.310f + 0.215f * t);
  }
  return verts;
}

struct HandSweepCtx {
  static constexpr float kScale = 0.92f;
  static constexpr float kRimR = 0.165f;
  static constexpr float kGripBias = 0.24f;
  std::array<float, 3> pivot{-0.36f, 0.63f, -0.38f};
  std::array<float, 3> ax{};
  std::array<float, 3> wheel_right{1.0f, 0.0f, 0.0f};
  std::array<float, 3> wheel_up{};
  float src_cx = -0.430f, src_hy = 0.0f, src_hz = 0.0f;
  std::array<float, 3> rest_l_sh{}, rest_r_sh{}, rest_l_el{}, rest_r_el{}, rest_l_wr{}, rest_r_wr{};
  float l_up_len = 0.24f, l_fo_len = 0.24f, r_up_len = 0.24f, r_fo_len = 0.24f;
  std::array<float, 3> l_up_ref{}, r_up_ref{}, l_pole{}, r_pole{};

  std::array<float, 3> map_rest(const std::array<float, 3>& pt) const noexcept {
    return {pivot[0] + (pt[0] - src_cx) * kScale, pivot[1] + (pt[1] - src_hy) * kScale,
            pivot[2] + (pt[2] - src_hz) * kScale};
  }
  std::array<float, 3> rim_dir(float ang, bool is_l) const noexcept {
    const float a = is_l ? (ang + kGripBias) : (ang - kGripBias);
    const float sx = is_l ? -std::cos(a) : std::cos(a), sy = is_l ? std::sin(a) : -std::sin(a);
    return {sx * wheel_right[0] + sy * wheel_up[0], sx * wheel_right[1] + sy * wheel_up[1],
            sx * wheel_right[2] + sy * wheel_up[2]};
  }
  std::array<float, 3> rim_pos(float ang, bool is_l) const noexcept {
    const auto d = rim_dir(ang, is_l);
    return {pivot[0] + d[0] * kRimR, pivot[1] + d[1] * kRimR, pivot[2] + d[2] * kRimR};
  }
  float radial_dist(const std::array<float, 3>& pt) const noexcept {
    const float dx = pt[0] - pivot[0], dy = pt[1] - pivot[1], dz = pt[2] - pivot[2];
    const float proj = dx * ax[0] + dy * ax[1] + dz * ax[2];
    const float rx = dx - ax[0] * proj, ry = dy - ax[1] * proj, rz = dz - ax[2] * proj;
    return std::sqrt(rx * rx + ry * ry + rz * rz);
  }
};

inline HandSweepCtx build_hand_sweep_ctx(const carview::driver_rig::RestCentroids& rc) noexcept {
  HandSweepCtx c{};
  const float ax_len = std::sqrt(0.35f * 0.35f + 0.94f * 0.94f);
  c.ax = {0.0f, -0.35f / ax_len, -0.94f / ax_len};  // real downward-tilted steering column
  c.wheel_up = {0.0f, -c.ax[2], c.ax[1]};
  c.src_cx = rc.head_cnt ? float(rc.head_sum[0] / double(rc.head_cnt)) : -0.430f;
  c.src_hy = 0.5f * (rc.lh_palm.anchor[1] + rc.rh_palm.anchor[1]);
  c.src_hz = 0.5f * (rc.lh_palm.anchor[2] + rc.rh_palm.anchor[2]);
  auto avg = [&](const std::array<double, 3>& s, uint32_t n, const std::array<float, 3>& fb) {
    return n ? c.map_rest({float(s[0] / n), float(s[1] / n), float(s[2] / n)}) : fb;
  };
  auto vlen = [](const std::array<float, 3>& a, const std::array<float, 3>& b) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
  };
  auto vnorm = [](const std::array<float, 3>& a) -> std::array<float, 3> {
    const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    return {a[0] / l, a[1] / l, a[2] / l};
  };
  c.rest_l_wr = c.map_rest(rc.lh_palm.anchor);
  c.rest_r_wr = c.map_rest(rc.rh_palm.anchor);
  c.rest_l_sh = avg(rc.lsh_sum, rc.lsh_cnt, {c.pivot[0] - 0.21f, c.pivot[1] + 0.08f, c.pivot[2] + 0.34f});
  c.rest_r_sh = avg(rc.rsh_sum, rc.rsh_cnt, {c.pivot[0] + 0.21f, c.pivot[1] + 0.08f, c.pivot[2] + 0.34f});
  c.rest_l_el = avg(rc.lel_sum, rc.lel_cnt, {c.pivot[0] - 0.24f, c.pivot[1] - 0.05f, c.pivot[2] + 0.28f});
  c.rest_r_el = avg(rc.rel_sum, rc.rel_cnt, {c.pivot[0] + 0.24f, c.pivot[1] - 0.05f, c.pivot[2] + 0.28f});
  c.l_up_len = std::clamp(vlen(c.rest_l_el, c.rest_l_sh), 0.18f, 0.38f);
  c.l_fo_len = std::clamp(vlen(c.rest_l_wr, c.rest_l_el), 0.18f, 0.38f);
  c.r_up_len = std::clamp(vlen(c.rest_r_el, c.rest_r_sh), 0.18f, 0.38f);
  c.r_fo_len = std::clamp(vlen(c.rest_r_wr, c.rest_r_el), 0.18f, 0.38f);
  c.l_up_ref = vnorm({-0.22f, 1.0f, 0.0f});
  c.r_up_ref = vnorm({0.22f, 1.0f, 0.0f});
  c.l_pole = vnorm({-0.26f, -0.94f, 0.22f});
  c.r_pole = vnorm({0.26f, -0.94f, 0.22f});
  return c;
}

inline void verify_old_rigid_cuff_nc(const HandSweepCtx& c, const carview::driver_rig::RestCentroids& rc,
                                     const carview::driver_rig::DriverArmRig& arm_l0, const char* tag,
                                     ExpectFn expect) {
  using namespace carview::driver_rig;
  // Negative control NC-F3: old Pass F.2 rigid 14.5 cm hand_z_cut cuff stub rotated +1.2 rad around ax
  // arches UPWARD above the 12-o'clock rim (bad_cuff.y > l_top.y + 0.01m vs Pass F.3 cuff < l_top.y - 0.03m).
  const auto l_top = c.rim_pos(1.2f, true);
  const auto al_top = solve_driver_arm_rig(c.rest_l_sh, c.rest_l_el, c.rest_l_wr, c.l_up_len, c.l_fo_len, c.l_up_ref,
                                           c.l_pole, l_top, c.ax, 1.2f, 1.0f, 0.0f);
  const float old_z_cut = std::min(rc.lh_palm.max_z - 0.04f, rc.lh_palm.min_z + 0.145f);
  const float old_ct = std::clamp(
      (old_z_cut - rc.lh_palm.anchor[2]) / std::max(0.05f, rc.lh_palm.max_z - rc.lh_palm.anchor[2]), 0.15f, 0.55f);
  const std::array<float, 3> old_rest_cuff{c.rest_l_wr[0] + (c.rest_l_el[0] - c.rest_l_wr[0]) * old_ct,
                                           c.rest_l_wr[1] + (c.rest_l_el[1] - c.rest_l_wr[1]) * old_ct,
                                           c.rest_l_wr[2] + (c.rest_l_el[2] - c.rest_l_wr[2]) * old_ct};
  const auto good_cuff = al_top.xf_fore.apply_pos(old_rest_cuff);
  RigidBoneXform old_stub{};
  old_stub.rest_origin = c.rest_l_wr;
  old_stub.pose_origin = l_top;
  old_stub.rot = mul_rot3(make_rodrigues_rot3(c.ax, 1.2f), arm_l0.xf_fore.rot);
  const auto bad_cuff = old_stub.apply_pos(old_rest_cuff);
  expect(bad_cuff[1] > l_top[1] + 0.010f && good_cuff[1] < l_top[1] - 0.030f && (bad_cuff[1] - good_cuff[1]) > 0.045f,
         (std::string(tag) + " NC-F3: old rigid hand_z_cut +1.2 rad cuff arches >4.5 cm higher (above 12-o'clock rim)")
             .c_str());
  // Negative control NC-F4: un-clamped 1.0 * +1.57 rad roll twists dorsal normal sideways (<0.35, karate-chop)
  // whereas Pass F.4 anatomical pronation keeps dorsal.y >= 0.72 (flat palm-down on 12-o'clock rim).
  const auto l_90 = c.rim_pos(1.57f, true);
  const auto al_90 = solve_driver_arm_rig(c.rest_l_sh, c.rest_l_el, c.rest_l_wr, c.l_up_len, c.l_fo_len, c.l_up_ref,
                                          c.l_pole, l_90, c.ax, 1.57f, 1.0f, 0.0f);
  const auto r_full = make_rodrigues_rot3(c.ax, 1.57f);
  std::array<float, 3> bad_up{
      r_full[0][0] * c.l_up_ref[0] + r_full[0][1] * c.l_up_ref[1] + r_full[0][2] * c.l_up_ref[2],
      r_full[1][0] * c.l_up_ref[0] + r_full[1][1] * c.l_up_ref[1] + r_full[1][2] * c.l_up_ref[2],
      r_full[2][0] * c.l_up_ref[0] + r_full[2][1] * c.l_up_ref[1] + r_full[2][2] * c.l_up_ref[2]};
  const float bl = std::sqrt(bad_up[0] * bad_up[0] + bad_up[1] * bad_up[1] + bad_up[2] * bad_up[2]);
  if (bl > 1e-6f) bad_up = {bad_up[0] / bl, bad_up[1] / bl, bad_up[2] / bl};
  const auto bad_fore = make_bone_xform(c.rest_l_wr, c.rest_l_el, c.l_up_ref, l_90, al_90.ik.elbow, bad_up);
  const float good_dy = al_90.xf_fore.apply_dir({0.0f, 1.0f, 0.0f})[1];
  const float bad_dy = bad_fore.apply_dir({0.0f, 1.0f, 0.0f})[1];
  expect(good_dy >= 0.72f && bad_dy < 0.35f,
         (std::string(tag) + " NC-F4: un-clamped 1.0*1.57 rad roll twists dorsal.y<0.35 vs Pass F.4 >=0.72").c_str());
}

inline void verify_skinbin_hand_sweep(const std::vector<world::SpectatorMeshLod::Vertex>& verts, const char* tag,
                                      ExpectFn expect) {
  using namespace carview::driver_rig;
  world::SpectatorMeshLod lod{};
  lod.vertices = verts;
  const RestCentroids rc = compute_rest_centroids(lod);
  expect(rc.lh_palm.valid && rc.rh_palm.valid,
         (std::string(tag) + ": computes valid L(b5) & R(b8) palm-hollow grip anchors").c_str());
  if (!rc.lh_palm.valid || !rc.rh_palm.valid) return;

  const HandSweepCtx c = build_hand_sweep_ctx(rc);
  const auto l_zero = c.rim_pos(0.0f, true), r_zero = c.rim_pos(0.0f, false);
  const auto arm_l0 = solve_driver_arm_rig(c.rest_l_sh, c.rest_l_el, c.rest_l_wr, c.l_up_len, c.l_fo_len, c.l_up_ref,
                                           c.l_pole, l_zero, c.ax, 0.0f, 1.0f, 0.0f);
  const auto arm_r0 = solve_driver_arm_rig(c.rest_r_sh, c.rest_r_el, c.rest_r_wr, c.r_up_len, c.r_fo_len, c.r_up_ref,
                                           c.r_pole, r_zero, c.ax, 0.0f, 1.0f, 0.0f);
  const std::array<float, 3> lf0{l_zero[0] - arm_l0.ik.elbow[0], l_zero[1] - arm_l0.ik.elbow[1],
                                 l_zero[2] - arm_l0.ik.elbow[2]};
  const std::array<float, 3> rf0{r_zero[0] - arm_r0.ik.elbow[0], r_zero[1] - arm_r0.ik.elbow[1],
                                 r_zero[2] - arm_r0.ik.elbow[2]};
  expect(std::fabs(lf0[2]) > 1.5f * std::fabs(lf0[0]) && lf0[1] > 0.04f &&
             std::fabs(rf0[2]) > 1.5f * std::fabs(rf0[0]) && rf0[1] > 0.04f,
         (std::string(tag) + ": wheel_rad=0 forearms run straight forward & upward from elbows").c_str());
  const auto xf_l0_ref = make_bone_xform(c.rest_l_el, c.rest_l_wr, c.l_up_ref, arm_l0.ik.elbow, l_zero, c.l_up_ref);
  float rot0_err = 0.0f;
  for (int r = 0; r < 3; ++r)
    for (int k = 0; k < 3; ++k)
      rot0_err = std::max(rot0_err, std::fabs(arm_l0.xf_fore.rot[r][k] - xf_l0_ref.rot[r][k]));
  expect(rot0_err < 1e-5f, (std::string(tag) + ": wheel_rad=0 rotation stays bit-identical to Pass F.2").c_str());

  const float angles[5] = {0.0f, 1.2f, -1.2f, 1.57f, -1.57f};
  std::array<float, 3> l_pose_at[5]{}, r_pose_at[5]{};
  bool all_rim_locked = true, all_no_hairpin = true, all_forearm_back = true, all_dorsal_up = true;
  float min_curl_r = 1e9f, max_curl_r = 0.0f, max_fore_dy = -1e9f, max_hand_dy = -1e9f, min_dorsal_y = 1e9f;
  for (int ai = 0; ai < 5; ++ai) {
    const float ang = angles[ai];
    const auto l_pos = c.rim_pos(ang, true), r_pos = c.rim_pos(ang, false);
    const auto al = solve_driver_arm_rig(c.rest_l_sh, c.rest_l_el, c.rest_l_wr, c.l_up_len, c.l_fo_len, c.l_up_ref,
                                         c.l_pole, l_pos, c.ax, ang, 1.0f, 0.0f);
    const auto ar = solve_driver_arm_rig(c.rest_r_sh, c.rest_r_el, c.rest_r_wr, c.r_up_len, c.r_fo_len, c.r_up_ref,
                                         c.r_pole, r_pos, c.ax, ang, 1.0f, 0.0f);
    l_pose_at[ai] = al.xf_fore.apply_pos(c.rest_l_wr);
    r_pose_at[ai] = ar.xf_fore.apply_pos(c.rest_r_wr);
    if (std::fabs(c.radial_dist(l_pose_at[ai]) - HandSweepCtx::kRimR) > 0.001f ||
        std::fabs(c.radial_dist(r_pose_at[ai]) - HandSweepCtx::kRimR) > 0.001f)
      all_rim_locked = false;
    if (al.ik.elbow[2] <= l_pos[2] + 0.14f || ar.ik.elbow[2] <= r_pos[2] + 0.14f ||
        (ang > 0.5f && al.ik.elbow[1] >= l_pos[1] - 0.08f) || (ang < -0.5f && ar.ik.elbow[1] >= r_pos[1] - 0.08f))
      all_forearm_back = false;
    const float l_dy = al.xf_fore.apply_dir({0.0f, 1.0f, 0.0f})[1];
    const float r_dy = ar.xf_fore.apply_dir({0.0f, 1.0f, 0.0f})[1];
    min_dorsal_y = std::min(min_dorsal_y, std::min(l_dy, r_dy));
    if (l_dy < 0.72f || r_dy < 0.72f) all_dorsal_up = false;
    for (const auto& v : verts) {
      if (v.bone0 != 5u && v.bone0 != 8u) continue;
      const bool is_l = (v.bone0 == 5u);
      const auto& hp = is_l ? l_pos : r_pos;
      const auto& palm = is_l ? rc.lh_palm : rc.rh_palm;
      const auto vp = (is_l ? al.xf_fore : ar.xf_fore).apply_pos(c.map_rest(v.pos));
      const float dy = vp[1] - hp[1];
      const bool is_upper = (ang == 0.0f) || (is_l && ang > 0.0f) || (!is_l && ang < 0.0f);
      if (is_upper) {
        if (v.pos[2] <= palm.min_z + 0.085f) {
          max_hand_dy = std::max(max_hand_dy, dy);
          if (dy > 0.065f) all_no_hairpin = false;
        } else {
          max_fore_dy = std::max(max_fore_dy, dy);
          if (dy > 0.055f) all_no_hairpin = false;
        }
      }
      if (v.pos[2] > palm.anchor[2] + 0.06f && vp[2] <= hp[2]) all_forearm_back = false;
      if (v.pos[2] <= palm.min_z + 0.085f) {
        const float rd_v = c.radial_dist(vp);
        min_curl_r = std::min(min_curl_r, rd_v);
        max_curl_r = std::max(max_curl_r, rd_v);
      }
    }
  }
  auto dist3 = [](const std::array<float, 3>& a, const std::array<float, 3>& b) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
  };
  std::printf("[PassF4 %s] fore_dy=%.4f hand_dy=%.4f min_dorsal_y=%.3f curl_r=[%.4f..%.4f] (rim=%.4f)\n", tag,
              max_fore_dy, max_hand_dy, min_dorsal_y, min_curl_r, max_curl_r, HandSweepCtx::kRimR);
  expect(all_rim_locked, (std::string(tag) + ": both palms lock to rim with <1 mm slip at 0/+/-1.2/+/-1.57").c_str());
  expect(all_no_hairpin,
         (std::string(tag) + ": NO-HAIRPIN forearm<=hand.y+0.055m & hand<=hand.y+0.065m across +/-90 deg").c_str());
  expect(
      all_forearm_back,
      (std::string(tag) + ": 12-o'clock forearm runs straight down-back (el.y<hand.y-0.08, el.z>hand.z+0.14)").c_str());
  expect(all_dorsal_up,
         (std::string(tag) + ": Pass F.4 anatomical roll keeps dorsal.y>=0.72 (flat palm-down on 12-o'clock rim)")
             .c_str());
  expect(min_curl_r >= HandSweepCtx::kRimR - 0.060f && max_curl_r > HandSweepCtx::kRimR + 0.025f,
         (std::string(tag) + ": curled fingers/thumb wrap rim without hub clip and knuckles stay outside rim").c_str());
  expect(dist3(l_pose_at[1], l_pose_at[2]) > 0.25f && dist3(r_pose_at[1], r_pose_at[2]) > 0.25f,
         (std::string(tag) + ": hands sweep >25 cm across +/-1.2 rad lock (never fixed/frozen)").c_str());
  verify_old_rigid_cuff_nc(c, rc, arm_l0, tag, expect);
}

inline void run_pass_f_checks(ExpectFn expect) {
  verify_skinbin_hand_sweep(make_retail_driver_hand_fixture(), "PassF2-SyntheticDriver", expect);

  auto try_retail_zip_skin = [&](const std::filesystem::path& zip_p, const char* member, const char* tag) {
    std::error_code ec;
    if (!std::filesystem::exists(zip_p, ec)) return;
    auto arc = fh1::Archive::open(zip_p, nullptr);
    if (!arc) return;
    const auto rd = arc->read(member);
    world::SpectatorMeshLod lod{};
    if (rd.ok() && world::parse_skinbin(rd.data, lod, 0) && !lod.vertices.empty()) {
      verify_skinbin_hand_sweep(lod.vertices, tag, expect);
    }
  };
  try_retail_zip_skin("C:/Users/neri/code/horizon1-recomp/.local/game/base/media/cars/Driver.zip", "Driver01.skinbin",
                      "PassF2-FH1-Driver01");
  try_retail_zip_skin("C:/Users/neri/code/lavender-shift/.local/game/disc/media/cars/Driver.zip", "Driver01.skinbin",
                      "PassF2-FH2-Driver01");
  {
    const std::filesystem::path fm3_skin(
        "C:/Users/neri/code/cobalt-shift/.local/game/disc/media/cars/Driver/Driver.skinbin");
    std::error_code ec;
    if (std::filesystem::exists(fm3_skin, ec)) {
      std::ifstream in(fm3_skin, std::ios::binary);
      const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      world::SpectatorMeshLod lod{};
      if (world::parse_skinbin(bytes, lod, 0) && !lod.vertices.empty()) {
        verify_skinbin_hand_sweep(lod.vertices, "PassF2-FM3-Driver", expect);
      }
    }
  }

  // Shoulder reach relaxation at full +/-90 deg steering lock.
  {
    const auto sh = carview::driver_rig::relax_shoulder_for_rim_reach({-0.55f, 0.70f, 0.05f}, {-0.30f, 0.78f, -0.38f},
                                                                      0.22f, 0.24f);
    const float dx = -0.30f - sh[0], dy = 0.78f - sh[1], dz = -0.38f - sh[2];
    expect(std::sqrt(dx * dx + dy * dy + dz * dz) <= 0.46f,
           "PassF2-Hands: shoulder reach relaxation keeps forearm connected at full +/-90 deg lock");
  }

  // Preserved Pass F FM3 gloves, FH2 R8 air-vent backing, kCarbon mirrorL, and winga contracts.
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  std::string wtr, mat_src, sr_frag, bake_src;
  expect(
      shift::core::read_text_file(root / "apps/carview/shaders/world_families/world_terrain_road_family.glsl", wtr) &&
          wtr.find("vec3(0.94, 0.26, 0.14)") == std::string::npos && wtr.find("glove_base") == std::string::npos &&
          wtr.find("orange_m") != std::string::npos &&
          wtr.find("albedo_shaded = fm3_from_eval(lit_g);") != std::string::npos &&
          wtr.find("albedo_shaded = fm3_srgb_to_lin(lit_g);") == std::string::npos,
      "PassF3-FM3Gloves: preserves retail Driver.xds logo & uses fm3_from_eval (zero FM3 double-gamma crush)");
  expect(shift::core::read_text_file(root / "apps/carview/showroom_car_material.cpp", mat_src) &&
             mat_src.find("if (base_name == \"solid\") return true;") == std::string::npos &&
             mat_src.find("push.tint[2] = 0.047f;") == std::string::npos,
         "PassF-R8Vents: cockpit_solid samples interior_lod0.xds (retail [348]/[73] PS) instead of 0.047 linear white");
  expect(shift::core::read_text_file(root / "apps/carview/shaders/showroom_frag.glsl", sr_frag) &&
             sr_frag.find("mix(vec3(0.0014), vec3(0.0063), cf_weave)") != std::string::npos &&
             sr_frag.find("mix(vec3(0.050), vec3(0.100), cf_weave)") == std::string::npos,
         "PassF-R8MirrorL: kCarbon linearizes Normal.xml sRGB CarbonFiberDiffuseColor (0.05..0.10 -> 0.0014..0.0063)");
  expect(shift::core::read_text_file(root / "apps/carview/titles/shared/vfs_carbin_bake.cpp", bake_src) &&
             bake_src.find("root_wing") != std::string::npos && bake_src.find("rearwing") != std::string::npos,
         "PassF-R8Winga: detects active rear wing from both caranimationevents.xml and CarAttribs.xml root_wing");
  const auto r8_up = cars::compute_active_wing_deploy(1.0f, 0.14f, 0.0f, false, false, false);
  const auto r8_down = cars::compute_active_wing_deploy(0.0f, 0.14f, 0.0f, false, false, false);
  expect(r8_up.lift_m >= 0.040f && r8_up.pitch_rad < -0.09f && r8_down.lift_m == 0.0f,
         "PassF-R8Winga: R8 winga lifts >=4 cm with negative pitch at deploy=1.0 and stows to 0.0 at deploy=0.0");
}

}  // namespace pass_f_checks
