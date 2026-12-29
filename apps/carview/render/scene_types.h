// Shared title-agnostic 3D scene pose, prop overlay, grading, and car stats types.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "drive/lamps.h"
#include "drive/vehicle.h"
#include "render/showroom_autovista_bones.h"

namespace carview {

struct GpuWheelPose {
  std::array<float, 3> local_centre{0.0f, 0.33f, 0.0f};
  float steer_rad = 0.0f;
  float spin_rad = 0.0f;
  float radius = 0.33f;
  bool right_side = false;
  float omega_rad_s = 0.0f;
};

struct GpuCarPose {
  drive::Vec3 position{};
  drive::Quat orientation{};
  std::array<float, 3> paint{0.82f, 0.14f, 0.12f};
  bool has_paint_override = true;  // false = keep baked OEM swatch instead of overriding paint_rgb
  int8_t paint_finish = -1;        // -1 = auto/OEM, 0..5 = cars::PaintFinish override
  std::array<GpuWheelPose, 4> wheels{};
  size_t asset_index = 0;  // index into uploaded car assets (0 = player car)
  float brake_glow_front = 0.0f;
  float brake_glow_rear = 0.0f;
  float active_aero_deploy = 0.0f;
  float steer_wheel_rad = 0.0f;
  float speed_norm = 0.0f;
  float tach_norm = 0.0f;
  float boost_norm = 0.0f;
  float hood_open = 0.0f;        // [0..1] articulated hood/bonnet open amount
  float door_left_open = 0.0f;   // [0..1] articulated left door open amount
  float door_right_open = 0.0f;  // [0..1] articulated right door open amount
  float trunk_open = 0.0f;       // [0..1] articulated trunk/boot/rear deck open amount
  bool headlights_on = false;
  bool brake_lights_on = false;
  bool reverse_lights_on = false;
  bool turn_left_on = false;
  bool turn_right_on = false;
  bool hazard_on = false;
  bool is_cockpit_view = false;
  bool has_wheel_suspension = false;
  bool exact_chassis_transform = false;
  float fade_alpha = 1.0f;
  int gear = 1;
  float speed_mps = 0.0f;
  bool handbrake_on = false;
  bool shifting = false;
  bool has_lamp_vectors = false;
  drive::LampShaderVectors lamp_vectors{};
  std::vector<AutovistaBoneMatrix> autovista_bones;
};

struct BonusBoardPose {
  std::array<float, 3> position{};
  float yaw_rad = 0.0f;
  bool is_fast_travel = false;
};

struct FestivalBannerGpuPose {
  std::array<float, 3> position{};
  float yaw_rad = 0.0f;
  float sway_rad = 0.0f;
  float height_m = 4.5f;
  uint8_t style = 0;  // 0 = primary accent, 1 = secondary accent
};

struct EventBalloonGpuPose {
  std::array<float, 3> base_pos{};
  std::array<float, 3> color_rgb{0.14f, 0.56f, 0.94f};
  float tether_height_m = 44.0f;
  float radius_m = 4.6f;
  float phase = 0.0f;
};

struct ShowcaseRivalGpuPose {
  bool active = false;
  std::array<float, 3> position{};
  float yaw_rad = 0.0f;
  float pitch_rad = 0.0f;
  float roll_rad = 0.0f;
  float scale = 1.0f;
  uint8_t kind = 0;  // 0 = Jet, 1 = Train/Airship/Cargo
};

struct SpeedTrapGpuPose {
  std::array<float, 3> position{};
  float yaw_rad = 0.0f;
  bool triggered = false;
};

struct CheckpointArchGpuPose {
  std::array<float, 3> center{0.0f, 0.0f, 0.0f};
  float heading_rad = 0.0f;
  float width_m = 14.0f;
  std::array<float, 3> accent_rgb{1.0f, 0.38f, 0.06f};
  bool is_finish = false;
};

struct RegionalGradingParams {
  bool active = false;
  std::array<float, 3> tint_rgb{1.0f, 1.0f, 1.0f};
  std::array<float, 3> fog_rgb{0.72f, 0.84f, 0.95f};
  float fog_density = 1.0f;
  float warmth = 0.0f;
  float saturation = 1.0f;
};

struct LoadedCarStats {
  std::string media_name;
  std::string carbin_member;
  std::string texture_member;
  uint32_t format_version = 0;
  uint32_t tex_width = 0;
  uint32_t tex_height = 0;
  size_t part_count = 0;
  size_t body_triangles = 0;
  size_t wheel_triangles = 0;
  size_t brake_triangles = 0;
  bool has_real_xds_texture = false;
  bool has_real_wheel_mesh = false;
  bool has_real_brake_mesh = false;
  bool is_slod = false;
  bool has_hood_mesh = false;
  bool has_door_left_mesh = false;
  bool has_door_right_mesh = false;
  bool has_trunk_mesh = false;
};

// Column-major perspective * look_at camera helpers matching Renderer's Vulkan clip space.
void build_vulkan_camera_vp(const std::array<float, 3>& eye, const std::array<float, 3>& target, float fovy_deg,
                            float aspect, float near_z, float far_z, float out_vp[16]);
void build_vulkan_camera_vp_with_up(const std::array<float, 3>& eye, const std::array<float, 3>& target,
                                    const std::array<float, 3>& up_vec, float fovy_deg, float aspect, float near_z,
                                    float far_z, float out_vp[16]);
void build_vulkan_camera_vp_with_up_d(const std::array<double, 3>& eye, const std::array<double, 3>& target,
                                      const std::array<double, 3>& up_vec, float fovy_deg, float aspect, float near_z,
                                      float far_z, double out_vp_d[16], float out_vp_f[16] = nullptr);
void build_rearview_mirror_camera(const drive::Vehicle& car, float aspect, float out_vp[16],
                                  std::array<float, 3>& out_eye);

}  // namespace carview
