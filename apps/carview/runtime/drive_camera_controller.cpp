#include "runtime/drive_camera_controller.h"

#include <algorithm>
#include <cmath>

namespace carview {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegrees = 180.0 / kPi;

double sane_dt(double dt) {
  return std::isfinite(dt) ? std::clamp(dt, 0.0, 0.25) : 0.0;
}

std::array<double, 3> array(drive::Vec3 p) {
  return {p.x, p.y, p.z};
}

drive::Vec3 vector(const std::array<double, 3>& p) {
  return {p[0], p[1], p[2]};
}

drive::Vec3 lerp_vec(const drive::Vec3& a, const drive::Vec3& b, double t) {
  return a + (b - a) * t;
}

drive::Vec3 normalize_or(const drive::Vec3& v, const drive::Vec3& fallback) {
  const double len = std::sqrt(drive::dot(v, v));
  return (std::isfinite(len) && len > 1e-9) ? v * (1.0 / len) : fallback;
}

void ground_callbacks(drive::CameraInput& in, const drive::Ground* ground, const drive::Vec3& pos) {
  if (ground) {
    in.ground_below = [ground](double x, double y, double z, double& height) {
      drive::Hit hit;
      if (!ground->raycast({x, y, z}, {0, -1, 0}, 60, hit)) return false;
      height = y - hit.distance;
      return true;
    };
    in.ceiling_above = [ground](double x, double y, double z, double& height) {
      drive::Hit hit;
      if (!ground->raycast({x, y, z}, {0, 1, 0}, 6, hit) || std::abs(hit.normal.y) < 0.35) return false;
      height = y + hit.distance;
      return true;
    };
  }
  in.obstacle_ray = [ground, pos](const std::array<double, 3>& origin, const std::array<double, 3>& dir, double reach,
                                  double& distance) {
    bool blocked = false;
    drive::Hit hit;
    if (ground && ground->raycast(vector(origin), vector(dir), reach, hit)) {
      reach = hit.distance;
      blocked = true;
    }
    double obb_distance = reach;
    if (drive::intersect_camera_vehicle_obbs(origin, dir, reach, array(pos), 12.0, obb_distance)) {
      reach = std::min(reach, obb_distance);
      blocked = true;
    }
    if (blocked) distance = reach;
    return blocked;
  };
}

}  // namespace

DriveCameraController::DriveCameraController() {
  drive::CameraTuning tuning;
  for (size_t i = 0; i < 2; ++i) {
    auto& chase = tuning.chase[i];
    chase.fov = i == 0 ? 48.5 : 58.0;
    chase.height_min = 1.0;
    chase.height_max = 3.0;
    chase.yaw_k = 30.0;
    chase.yaw_d = 10.0;
    chase.height_k = 40.0;
    chase.height_d = 12.0;
    drive::CameraLayer speed;
    speed.input = drive::CameraLayer::Input::kSpeed;
    speed.output = drive::CameraLayer::Output::kFov;
    speed.mapping = drive::CameraLayer::Mapping::kPoints;
    speed.points = {{0, 0}, {1, 9}};
    speed.param[0] = 1;
    speed.sprung = true;
    speed.spring_k = 40;
    speed.spring_d_percent = 0.7;
    tuning.layers[i].push_back(speed);
  }
  rig_.set_tuning(tuning);
}

void DriveCameraController::set_car(const drive::CameraCar& car) {
  rig_.set_car(car);
  explicit_car_ = true;
  reset();
}

void DriveCameraController::set_mode(DriveCameraMode mode) {
  switch (mode) {
    case DriveCameraMode::kChase:
      rig_.set_mode(drive::CameraMode::kFollowLow);
      break;
    case DriveCameraMode::kFarChase:
      rig_.set_mode(drive::CameraMode::kFollowHigh);
      break;
    case DriveCameraMode::kCockpit:
      rig_.set_mode(drive::CameraMode::kCockpit);
      break;
    case DriveCameraMode::kHood:
      rig_.set_mode(drive::CameraMode::kHood);
      break;
    case DriveCameraMode::kBumper:
      rig_.set_mode(drive::CameraMode::kBumper);
      break;
    case DriveCameraMode::kOrbit:
      break;
    default:
      return;
  }
  if (mode_ != mode) has_prev_view_ = false;
  mode_ = mode;
}

void DriveCameraController::set_look(float x, float y, bool back) {
  const double horizontal = std::isfinite(x) ? std::clamp(double(x), -1.0, 1.0) : 0;
  const double vertical = std::isfinite(y) ? std::clamp(double(y), -1.0, 1.0) : 0;
  // A downward stick selects rearward look; sideways selects the corresponding window.
  const double angle =
      back ? kPi : (std::hypot(horizontal, vertical) > 0.15 ? std::atan2(horizontal, -vertical + 0.001) : 0.0);
  rig_.set_look(angle);
}

void DriveCameraController::add_orbit(float yaw, float pitch, float zoom) {
  if (std::isfinite(yaw)) orbit_yaw_ = std::remainder(orbit_yaw_ + yaw, 2 * kPi);
  if (std::isfinite(pitch)) orbit_pitch_ = std::clamp(orbit_pitch_ + pitch, 0.04, 1.25);
  if (std::isfinite(zoom)) orbit_distance_ = std::clamp(orbit_distance_ + zoom, 2.6, 18.0);
}

void DriveCameraController::reset() {
  rig_.restart();
  sampled_ = false;
  has_prev_view_ = false;
  shift_impulse_ = vertical_g_ = 0;
  previous_compression_ = {};
}

void DriveCameraController::snap_interpolation() {
  has_prev_view_ = false;
}

void DriveCameraController::sample_wheels(drive::CameraInput& in, const drive::Vehicle& v,
                                          const drive::Vehicle::Pose& pose, const drive::Ground* ground, double dt) {
  const auto body_origin = v.position();
  double contacts = 0;
  for (size_t i = 0; i < pose.wheels.size(); ++i) {
    const auto& wheel = pose.wheels[i];
    contacts += wheel.contact ? 1 : 0;
    in.wheel_ground_y[i] = wheel.centre.y - v.params().tyre_radius[i];
    in.slip_longitudinal += wheel.slip_ratio * 0.25;
    in.slip_lateral += wheel.slip_angle * 0.25;
    if (wheel.contact && sampled_ && dt > 1e-4 && dt < 0.1) {
      in.surface_bump[i] = std::clamp((wheel.compression - previous_compression_[i]) / (60 * dt), -0.25, 0.25);
    }
    if (wheel.contact && ground) {
      const auto point = body_origin + drive::rotate(pose.rot, wheel.centre);
      drive::Hit hit;
      if (ground->raycast(point + drive::Vec3{0, 0.25, 0}, {0, -1, 0}, v.params().tyre_radius[i] + 1, hit)) {
        in.surface_bump[i] += drive::eval_surface_bumpiness(hit.tyre, point.x, point.z).height;
      }
    }
    previous_compression_[i] = wheel.compression;
  }
  in.contact = contacts * 0.25;
  in.suspension_bias_longitudinal = 0.5 * (pose.wheels[0].compression + pose.wheels[1].compression -
                                           pose.wheels[2].compression - pose.wheels[3].compression);
  in.suspension_bias_lateral = 0.5 * (pose.wheels[1].compression + pose.wheels[3].compression -
                                      pose.wheels[0].compression - pose.wheels[2].compression);
}

drive::CameraInput DriveCameraController::sample(const drive::Vehicle& v, const drive::Vehicle::Pose& pose,
                                                 const drive::Ground* ground, double dt) {
  drive::CameraInput in;
  const auto forward = drive::rotate(pose.rot, {0, 0, 1});
  const auto right = drive::rotate(pose.rot, {1, 0, 0});
  const auto up = drive::rotate(pose.rot, {0, 1, 0});
  // Wheel centres and collision bounds share the body frame's origin.
  const drive::Vec3 axes[] = {right, up, forward, v.position()};
  for (size_t i = 0; i < 4; ++i) {
    in.car_to_world[i * 4] = axes[i].x;
    in.car_to_world[i * 4 + 1] = axes[i].y;
    in.car_to_world[i * 4 + 2] = axes[i].z;
  }
  in.speed = std::sqrt(drive::dot(pose.vel, pose.vel));
  in.heading = std::atan2(forward.x, forward.z);
  in.yaw_rate = drive::dot(pose.ang, up);
  in.pitch_degrees = std::asin(std::clamp(forward.y, -1.0, 1.0)) * kDegrees;
  in.roll_degrees = std::atan2(-right.y, up.y) * kDegrees;
  if (sampled_ && dt > 1e-4) {
    const auto accel = (pose.vel - previous_velocity_) * (1 / (dt * 9.81));
    in.g_longitudinal = std::clamp(drive::dot(accel, forward), -6.0, 6.0);
    in.g_lateral = std::clamp(drive::dot(accel, right), -6.0, 6.0);
    vertical_g_ += (std::clamp(drive::dot(accel, up), -6.0, 6.0) - vertical_g_) * (1 - std::exp(-14 * dt));
  }
  previous_velocity_ = pose.vel;
  in.g_vertical = vertical_g_;
  const int gear = v.gear();
  if (sampled_ && gear > 0 && previous_gear_ > 0 && gear != previous_gear_) {
    shift_impulse_ = gear > previous_gear_ ? 1 : -1;
  } else {
    shift_impulse_ = std::copysign(std::max(0.0, std::abs(shift_impulse_) - dt / 0.18), shift_impulse_);
  }
  if (gear != 0) previous_gear_ = gear;
  in.shift_impulse = shift_impulse_;
  const auto& impact = v.last_body_impact();
  if (sampled_ && impact.count != impact_count_) {
    in.world_collision_longitudinal = impact.speed * drive::dot(impact.normal, forward);
    in.world_collision_lateral = impact.speed * drive::dot(impact.normal, right);
  }
  impact_count_ = impact.count;
  in.engine_norm_rpm = std::clamp(
      (v.rpm() - v.params().idle_rpm) / std::max(500.0, v.params().redline_rpm - v.params().idle_rpm), 0.0, 1.15);
  in.steer_input = v.shaped_input().steer;
  in.throttle = v.shaped_input().throttle;
  in.brake = v.shaped_input().brake;
  in.chase_cam_spring_mult = v.surface_chase_cam_spring_mult();
  const double along = drive::dot(pose.vel, forward), across = drive::dot(pose.vel, right);
  if (along > 0.5 && in.speed > 1.5) {
    in.drift_angle_degrees = std::atan2(across, along) * kDegrees * std::clamp((in.speed - 1.5) / 2.5, 0.0, 1.0);
  }
  sample_wheels(in, v, pose, ground, dt);
  ground_callbacks(in, ground, pose.pos);
  return in;
}

void DriveCameraController::step_substep(const drive::Vehicle& v, const drive::Ground* ground, double dt) {
  if (!explicit_car_ && !sampled_) {
    drive::CameraCar car;
    const auto& p = v.params();
    car.box_min = {-p.size.x * 0.5, 0, p.body_box_z - p.size.z * 0.5};
    car.box_max = {p.size.x * 0.5, p.sill_height + p.size.y, p.body_box_z + p.size.z * 0.5};
    car.com = array(p.centre_of_mass);
    car.steering_wheel = {-0.34, 0.87, 0.37};
    rig_.set_car(car);
  }
  const drive::Vehicle::Pose next_pose = v.pose();
  const drive::Vec3 jump = next_pose.pos - sampled_pose_.pos;
  const bool continuous = sampled_ && drive::dot(jump, jump) < 225.0;
  if (continuous) {
    prev_sampled_pose_ = sampled_pose_;
    prev_view_ = view_;
    has_prev_view_ = true;
  } else {
    has_prev_view_ = false;
  }
  sampled_pose_ = next_pose;
  view_ = rig_.update(sane_dt(dt), sample(v, sampled_pose_, ground, sane_dt(dt)));
  if (has_prev_view_) {
    const drive::Vec3 eye_jump = vector(view_.eye) - vector(prev_view_.eye);
    if (prev_view_.interior != view_.interior || drive::dot(eye_jump, eye_jump) > 625.0) has_prev_view_ = false;
  }
  sampled_ = true;
}

CameraFrame DriveCameraController::frame(const drive::CameraView& view) const {
  CameraFrame result;
  result.eye = view.eye;
  result.target = array(vector(view.eye) + vector(view.forward));
  result.up = view.up;
  result.fov_deg = view.fov_degrees;
  result.near_clip = view.near_clip;
  result.interior = view.interior;
  return result;
}

CameraFrame DriveCameraController::orbit_frame(const drive::Vehicle& v, const drive::Vehicle::Pose& pose) const {
  CameraFrame result;
  const auto fwd = drive::rotate(pose.rot, {0, 0, 1});
  const double azimuth = std::atan2(fwd.x, fwd.z) + kPi + orbit_yaw_;
  result.target = {pose.pos.x, pose.pos.y + v.params().size.y * 0.55, pose.pos.z};
  result.eye = {result.target[0] + std::sin(azimuth) * orbit_distance_ * std::cos(orbit_pitch_),
                result.target[1] + orbit_distance_ * std::sin(orbit_pitch_),
                result.target[2] + std::cos(azimuth) * orbit_distance_ * std::cos(orbit_pitch_)};
  return result;
}

CameraFrame DriveCameraController::evaluate(const drive::Vehicle& v, const drive::Vehicle::Pose& render_pose,
                                            double alpha) const {
  if (mode_ == DriveCameraMode::kOrbit) return orbit_frame(v, render_pose);
  const double a = std::isfinite(alpha) ? std::clamp(alpha, 0.0, 1.0) : 1.0;
  const bool rigid_mount =
      mode_ == DriveCameraMode::kCockpit || mode_ == DriveCameraMode::kHood || mode_ == DriveCameraMode::kBumper;
  if (has_prev_view_ && prev_view_.interior == view_.interior) {
    CameraFrame result;
    result.fov_deg = prev_view_.fov_degrees + (view_.fov_degrees - prev_view_.fov_degrees) * a;
    result.near_clip = prev_view_.near_clip + (view_.near_clip - prev_view_.near_clip) * a;
    result.interior = view_.interior;
    if (rigid_mount) {
      const auto local_eye_0 =
          drive::rotate_inverse(prev_sampled_pose_.rot, vector(prev_view_.eye) - prev_sampled_pose_.pos);
      const auto local_eye_1 = drive::rotate_inverse(sampled_pose_.rot, vector(view_.eye) - sampled_pose_.pos);
      const auto local_fwd_0 = drive::rotate_inverse(prev_sampled_pose_.rot, vector(prev_view_.forward));
      const auto local_fwd_1 = drive::rotate_inverse(sampled_pose_.rot, vector(view_.forward));
      const auto local_up_0 = drive::rotate_inverse(prev_sampled_pose_.rot, vector(prev_view_.up));
      const auto local_up_1 = drive::rotate_inverse(sampled_pose_.rot, vector(view_.up));
      const auto eye = render_pose.pos + drive::rotate(render_pose.rot, lerp_vec(local_eye_0, local_eye_1, a));
      const auto fwd = normalize_or(drive::rotate(render_pose.rot, lerp_vec(local_fwd_0, local_fwd_1, a)), {0, 0, 1});
      const auto up = normalize_or(drive::rotate(render_pose.rot, lerp_vec(local_up_0, local_up_1, a)), {0, 1, 0});
      result.eye = array(eye);
      result.target = array(eye + fwd);
      result.up = array(up);
      return result;
    }
    // World-sprung chase cameras interpolate directly between solved substep views so high-FPS
    // frames (144/165/240 Hz) advance monotonically with zero lever-arm overswing or step snap-back.
    const auto blended_car = lerp_vec(prev_sampled_pose_.pos, sampled_pose_.pos, a);
    const auto pose_delta = render_pose.pos - blended_car;
    const auto eye = lerp_vec(vector(prev_view_.eye), vector(view_.eye), a) + pose_delta;
    const auto fwd = normalize_or(lerp_vec(vector(prev_view_.forward), vector(view_.forward), a), {0, 0, 1});
    const auto up = normalize_or(lerp_vec(vector(prev_view_.up), vector(view_.up), a), {0, 1, 0});
    result.eye = array(eye);
    result.target = array(eye + fwd);
    result.up = array(up);
    return result;
  }
  CameraFrame result = frame(view_);
  // Keep the spring solution, moving it with the same interpolated rigid pose as the rendered chassis.
  const auto local_eye = drive::rotate_inverse(sampled_pose_.rot, vector(result.eye) - sampled_pose_.pos);
  const auto local_target = drive::rotate_inverse(sampled_pose_.rot, vector(result.target) - sampled_pose_.pos);
  result.eye = array(render_pose.pos + drive::rotate(render_pose.rot, local_eye));
  result.target = array(render_pose.pos + drive::rotate(render_pose.rot, local_target));
  result.up = array(drive::rotate(render_pose.rot, drive::rotate_inverse(sampled_pose_.rot, vector(result.up))));
  return result;
}

CameraFrame DriveCameraController::update(const drive::Vehicle& v, const drive::Ground* ground, double dt,
                                          const drive::Vehicle::Pose* render_pose) {
  step_substep(v, ground, dt);
  return evaluate(v, render_pose ? *render_pose : sampled_pose_, 1.0);
}

}  // namespace carview
