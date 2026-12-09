#include "render/render_depth.h"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "renderer.h"
#include "runtime/asset_audit.h"

namespace carview {
namespace {

std::atomic<bool> g_reverse_z_active{false};

struct Vec3d {
  double x, y, z;
};

Vec3d sub(Vec3d a, Vec3d b) {
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}
double dot(Vec3d a, Vec3d b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3d cross(Vec3d a, Vec3d b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3d norm(Vec3d v) {
  const double len = std::sqrt(dot(v, v));
  return (len > 1e-9) ? Vec3d{v.x / len, v.y / len, v.z / len} : Vec3d{0.0, 0.0, 1.0};
}

void mat4_mul_col_d(const double a[16], const double b[16], double out[16]) {
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      out[c * 4 + r] = a[0 * 4 + r] * b[c * 4 + 0] + a[1 * 4 + r] * b[c * 4 + 1] + a[2 * 4 + r] * b[c * 4 + 2] +
                       a[3 * 4 + r] * b[c * 4 + 3];
    }
  }
}

}  // namespace

void configure_multi_game_depth_options(bool& out_reverse_z, bool& out_backface_cull) {
  out_reverse_z = true;
  out_backface_cull = true;
  set_multi_game_reverse_z_active(true);
  auto& aud = active_multi_game_asset_audit();
  aud.reverse_z_enabled = true;
  aud.backface_cull_enabled = true;
}

void set_multi_game_reverse_z_active(bool enabled) {
  g_reverse_z_active.store(enabled, std::memory_order_relaxed);
}

bool multi_game_reverse_z_active() {
  return g_reverse_z_active.load(std::memory_order_relaxed);
}

void build_multi_game_camera_vp_d(const std::array<double, 3>& eye, const std::array<double, 3>& target,
                                  const std::array<double, 3>& up_vec, float fovy_deg, float aspect, float near_z,
                                  float far_z, bool reverse_z, double out_vp_d[16], float out_vp_f[16]) {
  constexpr double kPi = 3.14159265358979323846;
  const Vec3d e{eye[0], eye[1], eye[2]};
  const Vec3d t{target[0], target[1], target[2]};
  const Vec3d fwd = norm(sub(t, e));
  Vec3d ref_up = norm({up_vec[0], up_vec[1], up_vec[2]});
  if (std::fabs(dot(ref_up, fwd)) > 0.995) ref_up = {0.0, 0.0, 1.0};
  const Vec3d right = norm(cross(ref_up, fwd));
  const Vec3d up = cross(fwd, right);

  double view[16]{};
  view[0] = right.x;
  view[4] = right.y;
  view[8] = right.z;
  view[12] = -dot(right, e);
  view[1] = up.x;
  view[5] = up.y;
  view[9] = up.z;
  view[13] = -dot(up, e);
  view[2] = -fwd.x;
  view[6] = -fwd.y;
  view[10] = -fwd.z;
  view[14] = dot(fwd, e);
  view[15] = 1.0;

  const double safe_near = std::max(0.02, double(near_z));
  const double safe_far = std::max(safe_near + 1.0, double(far_z));
  const double f = 1.0 / std::tan(double(fovy_deg) * (kPi / 180.0) * 0.5);
  double proj[16]{};
  proj[0] = f / std::max(double(aspect), 0.25);
  proj[5] = -f;  // Vulkan Y-down NDC
  proj[11] = -1.0;
  if (reverse_z) {
    proj[10] = safe_near / (safe_far - safe_near);
    proj[14] = (safe_far * safe_near) / (safe_far - safe_near);
  } else {
    proj[10] = safe_far / (safe_near - safe_far);
    proj[14] = (safe_far * safe_near) / (safe_near - safe_far);
  }
  mat4_mul_col_d(proj, view, out_vp_d);
  if (out_vp_f) {
    for (int i = 0; i < 16; ++i) out_vp_f[i] = float(out_vp_d[i]);
  }
}

void build_multi_game_camera_vp(const std::array<float, 3>& eye, const std::array<float, 3>& target,
                                const std::array<float, 3>& up_vec, float fovy_deg, float aspect, float near_z,
                                float far_z, bool reverse_z, float out_vp[16]) {
  double vp_d[16]{};
  build_multi_game_camera_vp_d({eye[0], eye[1], eye[2]}, {target[0], target[1], target[2]},
                               {up_vec[0], up_vec[1], up_vec[2]}, fovy_deg, aspect, near_z, far_z, reverse_z, vp_d,
                               out_vp);
}

void model_to_world_d(double car_pitch, double car_lift, const drive::Quat& q, const drive::Vec3& p, double out[16]) {
  const double c = std::cos(car_pitch), s = std::sin(car_pitch);
  const double b[3][3] = {{1.0, 0.0, 0.0}, {0.0, c, s}, {0.0, s, -c}};
  const drive::Vec3 cols[3] = {drive::rotate(q, {1.0, 0.0, 0.0}), drive::rotate(q, {0.0, 1.0, 0.0}),
                               drive::rotate(q, {0.0, 0.0, 1.0})};
  for (int col = 0; col < 3; ++col) {
    drive::Vec3 r{};
    for (int k = 0; k < 3; ++k) {
      r.x += cols[k].x * b[k][col];
      r.y += cols[k].y * b[k][col];
      r.z += cols[k].z * b[k][col];
    }
    out[col * 4 + 0] = r.x;
    out[col * 4 + 1] = r.y;
    out[col * 4 + 2] = r.z;
    out[col * 4 + 3] = 0.0;
  }
  out[12] = cols[1].x * car_lift + p.x;
  out[13] = cols[1].y * car_lift + p.y;
  out[14] = cols[1].z * car_lift + p.z;
  out[15] = 1.0;
}

void mat4_inv_rigid_d(const double m[16], double out_inv[16]) {
  const double r00 = m[0], r01 = m[4], r02 = m[8], tx = m[12];
  const double r10 = m[1], r11 = m[5], r12 = m[9], ty = m[13];
  const double r20 = m[2], r21 = m[6], r22 = m[10], tz = m[14];
  out_inv[0] = r00;
  out_inv[1] = r01;
  out_inv[2] = r02;
  out_inv[3] = 0.0;
  out_inv[4] = r10;
  out_inv[5] = r11;
  out_inv[6] = r12;
  out_inv[7] = 0.0;
  out_inv[8] = r20;
  out_inv[9] = r21;
  out_inv[10] = r22;
  out_inv[11] = 0.0;
  out_inv[12] = -(r00 * tx + r10 * ty + r20 * tz);
  out_inv[13] = -(r01 * tx + r11 * ty + r21 * tz);
  out_inv[14] = -(r02 * tx + r12 * ty + r22 * tz);
  out_inv[15] = 1.0;
}

void mat4_mul_d_to_f(const double a[16], const double b[16], float out[16]) {
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      double s = 0.0;
      for (int k = 0; k < 4; ++k) s += a[k * 4 + row] * b[col * 4 + k];
      out[col * 4 + row] = float(s);
    }
  }
}

void mat4_mul_d_f_to_f(const double a[16], const float b[16], float out[16]) {
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      double s = 0.0;
      for (int k = 0; k < 4; ++k) s += a[k * 4 + row] * double(b[col * 4 + k]);
      out[col * 4 + row] = float(s);
    }
  }
}

std::array<float, 3> transform_pt_4x4_d(const double m[16], const std::array<double, 3>& p) {
  return {
      float(m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12]),
      float(m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13]),
      float(m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]),
  };
}

void sync_multi_game_motion_objects(Renderer& renderer, std::span<const GpuCarPose> cars,
                                    std::span<const std::array<float, 3>> half_extents) {
  Renderer::MotionSceneState ms{};
  const uint32_t count = uint32_t(std::min<size_t>(cars.size(), Renderer::MotionSceneState::kMaxDynamicCars));
  ms.dynamic_car_count = count;
  for (uint32_t i = 0; i < count; ++i) {
    const auto& c = cars[i];
    const std::array<float, 3> he =
        (i < half_extents.size()) ? half_extents[i] : std::array<float, 3>{0.95f, 0.68f, 2.25f};
    const drive::Vec3 rx = drive::rotate(c.orientation, {1.0, 0.0, 0.0});
    const drive::Vec3 ry = drive::rotate(c.orientation, {0.0, 1.0, 0.0});
    const drive::Vec3 rz = drive::rotate(c.orientation, {0.0, 0.0, 1.0});
    auto& dst = ms.dynamic_cars[i];
    dst.model_id = uintptr_t(i + 1u);
    const float m[16] = {
        float(rx.x),         float(rx.y),         float(rx.z),         0.0f,
        float(ry.x),         float(ry.y),         float(ry.z),         0.0f,
        float(rz.x),         float(rz.y),         float(rz.z),         0.0f,
        float(c.position.x), float(c.position.y), float(c.position.z), 1.0f,
    };
    for (int k = 0; k < 16; ++k) dst.model[k] = m[k];
    dst.bmin[0] = -he[0];
    dst.bmin[1] = 0.0f;
    dst.bmin[2] = -he[2];
    dst.bmax[0] = he[0];
    dst.bmax[1] = he[1] * 2.0f;
    dst.bmax[2] = he[2];
  }
  renderer.set_motion_scene(ms);
}

}  // namespace carview
