#pragma once

#include "drive/cameras.h"
#include "runtime/camera_rig.h"

namespace carview {

struct CameraFrame {
  std::array<double, 3> eye{}, target{}, up{0, 1, 0};
  double fov_deg = 48.5, near_clip = 0.3;
  bool interior = false;
};

// Own one controller per session; the retail rig owns all camera springs and effects.
class DriveCameraController {
 public:
  DriveCameraController();
  drive::DriveCamera& rig() { return rig_; }
  void set_tuning(const drive::CameraTuning& tuning) { rig_.set_tuning(tuning); }
  void set_car(const drive::CameraCar& car);
  void set_mode(DriveCameraMode mode);
  DriveCameraMode mode() const { return mode_; }
  void set_look(float x, float y, bool back = false);
  void add_orbit(float yaw, float pitch, float zoom = 0.0f);
  void reset();
  void snap_interpolation();
  // Use either update once per render, or step_substep plus evaluate(render_pose, alpha).
  void step_substep(const drive::Vehicle& vehicle, const drive::Ground* ground, double dt);
  CameraFrame update(const drive::Vehicle& vehicle, const drive::Ground* ground, double dt,
                     const drive::Vehicle::Pose* render_pose = nullptr);
  CameraFrame evaluate(const drive::Vehicle& vehicle, const drive::Vehicle::Pose& render_pose,
                       double alpha = 1.0) const;

 private:
  drive::CameraInput sample(const drive::Vehicle& vehicle, const drive::Vehicle::Pose& pose,
                            const drive::Ground* ground, double dt);
  void sample_wheels(drive::CameraInput& input, const drive::Vehicle& vehicle, const drive::Vehicle::Pose& pose,
                     const drive::Ground* ground, double dt);
  CameraFrame frame(const drive::CameraView& view) const;
  CameraFrame orbit_frame(const drive::Vehicle& vehicle, const drive::Vehicle::Pose& pose) const;
  drive::DriveCamera rig_;
  DriveCameraMode mode_ = DriveCameraMode::kChase;
  drive::Vehicle::Pose prev_sampled_pose_{};
  drive::Vehicle::Pose sampled_pose_{};
  drive::CameraView prev_view_{};
  drive::CameraView view_{};
  std::array<double, 4> previous_compression_{};
  drive::Vec3 previous_velocity_{};
  bool sampled_ = false, has_prev_view_ = false, explicit_car_ = false;
  int previous_gear_ = 0;
  uint64_t impact_count_ = 0;
  double shift_impulse_ = 0, vertical_g_ = 0;
  double orbit_yaw_ = 0.55, orbit_pitch_ = 0.24, orbit_distance_ = 5.4;
};

}  // namespace carview
