// Clean-room Granny2 v7 curve evaluators (DaIdentity, DaK32fC32f, D3Constant32f,
// D4Constant32f, D4nK16uC15u, D4nK8uC7u) and hierarchical skeleton FK for Kind-4 .pgeo.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace world {

enum class Gr2CurveFormat : uint8_t {
  kDaIdentity = 0u,
  kDaK32fC32f = 1u,
  kD3Constant32f = 2u,
  kD4Constant32f = 3u,
  kD4nK16uC15u = 6u,
  kD4nK8uC7u = 7u,
};

struct Gr2CurveData {
  Gr2CurveFormat format = Gr2CurveFormat::kDaIdentity;
  uint8_t degree = 1u;
  uint8_t dim = 3u;
  float one_over_knot_scale = 1.0f;
  // Raw big-endian knot and control arrays for kDaK32fC32f / kD4nK16uC15u / kD4nK8uC7u,
  // or decoded constant controls for kD3Constant32f / kD4Constant32f.
  std::vector<float> knots;
  std::vector<float> controls;
  std::vector<uint16_t> knots_u16;
  std::vector<uint16_t> controls_u16;
  std::vector<uint8_t> knots_u8;
  std::vector<uint8_t> controls_u8;
};

struct Gr2BoneLocalPose {
  std::array<float, 3> position{0.0f, 0.0f, 0.0f};
  std::array<float, 4> orientation{0.0f, 0.0f, 0.0f, 1.0f};  // (x, y, z, w)
  std::array<float, 3> scale{1.0f, 1.0f, 1.0f};
};

struct Gr2SkeletonBone {
  int32_t parent_index = -1;
  Gr2BoneLocalPose rest_pose{};
};

// Decodes a 3x15-bit smallest-three quaternion (Granny2 D4nK16uC15u) into unit (x, y, z, w).
std::array<float, 4> decode_gr2_quat_c15u(uint16_t c0, uint16_t c1, uint16_t c2);

// Decodes a 3x7-bit smallest-three quaternion (Granny2 D4nK8uC7u) into unit (x, y, z, w).
std::array<float, 4> decode_gr2_quat_c7u(uint8_t c0, uint8_t c1, uint8_t c2);

// Evaluates a Granny2 v7 3D vector curve (position / scale) at `time_s`.
std::array<float, 3> eval_gr2_curve_vec3(const Gr2CurveData& curve, float time_s,
                                         const std::array<float, 3>& identity = {0.0f, 0.0f, 0.0f});

// Evaluates a Granny2 v7 unit quaternion curve (orientation) at `time_s`.
std::array<float, 4> eval_gr2_curve_quat(const Gr2CurveData& curve, float time_s);

// Computes column-major 4x4 world matrices for a skeleton hierarchy from local TRS poses.
void compute_gr2_skeleton_fk(std::span<const Gr2SkeletonBone> skeleton, std::span<const Gr2BoneLocalPose> local_poses,
                             std::vector<std::array<float, 16>>& out_world_mats);

}  // namespace world
