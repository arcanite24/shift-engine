// Multi-Game Live Photo Mode Controller, Free-Orbit Camera with Dutch Tilt/FOV/Dolly,
// Photographic Presets & Deterministic Post-Grade RGBA Filter (Pillar 4 Track 4B).
// Clean-room C++20 with zero Vulkan/SDL dependencies (100% headless-testable).
#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace carview {

enum class PhotoFilterPreset : uint8_t {
  kNatural = 0,
  kMotorsportEditorial = 1,
  kGoldenWarm = 2,
  kNoirSepia = 3,
  kHighContrast = 4,
};

const char* photo_filter_preset_name(PhotoFilterPreset p);

struct PhotoCameraSettings {
  float exposure_ev = 0.0f;     // [-2.0 .. +2.0]
  float contrast = 1.0f;        // [0.6 .. 1.6]
  float saturation = 1.0f;      // [0.0 .. 1.8]
  float sepia = 0.0f;           // [0.0 .. 1.0]
  float vignette = 0.20f;       // [0.0 .. 1.0]
  float fov_deg = 42.0f;        // [22.0 .. 85.0]
  float roll_deg = 0.0f;        // [-35.0 .. +35.0] Dutch tilt
  float aperture_fstop = 4.0f;  // [1.4 .. 16.0]
  float focus_distance_m = 5.2f;  // [1.0 .. 120.0] optical DoF focal plane distance
  float shutter_speed = 20.0f;    // [0.0 .. 100.0] radial/panning shutter motion blur
  bool tracking_panning = false;  // false = Panning (background blur), true = Tracking
  bool hide_car = false;          // hide player car for landscape shots
  PhotoFilterPreset preset = PhotoFilterPreset::kNatural;
};

struct PhotoGpuOpticalPost {
  bool dof = true;
  float dof_focal_distance = 5.2f;
  float dof_focal_range = 16.0f;
  float dof_max_blur = 0.45f;
  bool motion_blur = false;
  float motion_blur_strength = 0.0f;
  bool motion_blur_directional = false;
  float exposure_mult = 1.0f;
  float contrast = 1.0f;
  float saturation = 1.0f;
  float sepia = 0.0f;
  float vignette_amount = 0.20f;
};

struct PhotoCameraPose {
  std::array<float, 3> eye{};
  std::array<float, 3> target{};
  std::array<float, 3> up{0.0f, 1.0f, 0.0f};  // incorporates Dutch roll_deg around view axis
  float fovy_deg = 42.0f;
  float near_z = 0.2f;
  float far_z = 4500.0f;
};

class MultiGamePhotoMode {
 public:
  static constexpr float kMinDistanceM = 1.6f;
  static constexpr float kMaxDistanceM = 24.0f;
  static constexpr float kMinPitchRad = -0.35f;
  static constexpr float kMaxPitchRad = 1.38f;
  static constexpr float kMaxPanRadiusM = 8.0f;
  static constexpr float kGroundClearanceM = 0.25f;

  MultiGamePhotoMode() = default;

  bool active() const { return active_; }

  void enter(const std::array<float, 3>& car_pos, float car_yaw_rad, float start_yaw_offset = 0.55f,
             float start_dist = 5.2f, float start_height = 1.45f);
  void exit();

  void apply_preset(PhotoFilterPreset preset);
  void cycle_preset(int delta = 1);

  void orbit(float dyaw_rad, float dpitch_rad);
  void dolly(float ddist_m);
  void pan_local(float right_m, float forward_m, float up_m);

  void adjust_fov(float delta_deg);
  void adjust_roll(float delta_deg);
  void adjust_exposure(float delta_ev);
  void adjust_vignette(float delta_v);
  void adjust_aperture(float delta_fstop);
  void adjust_shutter(float delta_shutter);
  void adjust_focus(float delta_m);
  void autofocus_to_anchor();
  void toggle_tracking() { settings_.tracking_panning = !settings_.tracking_panning; }
  void toggle_hide_car() { settings_.hide_car = !settings_.hide_car; }

  void set_ground_floor_y(float y);

  PhotoCameraPose evaluate_pose() const;
  PhotoGpuOpticalPost evaluate_gpu_post() const;

  const PhotoCameraSettings& settings() const { return settings_; }
  PhotoCameraSettings& settings_mut() { return settings_; }

  std::string status_summary() const;

  static void apply_photo_grade_rgba(uint8_t* rgba, uint32_t width, uint32_t height,
                                     const PhotoCameraSettings& settings);

 private:
  void clamp_focus_offset();

  bool active_ = false;
  std::array<float, 3> anchor_{0.0f, 0.0f, 0.0f};
  std::array<float, 3> focus_offset_{0.0f, 0.80f, 0.0f};
  float ground_floor_y_ = 0.0f;
  float yaw_ = 0.55f;
  float pitch_ = 0.125f;
  float distance_ = 5.2f;
  PhotoCameraSettings settings_{};
};

}  // namespace carview
