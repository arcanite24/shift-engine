#include "ui/map_cursor.h"

#include <algorithm>
#include <cmath>

namespace carview {

float shape_map_stick_axis(float value, float dead_zone, float power) {
  const float dz = std::clamp(dead_zone, 0.0f, 0.99f);
  const float amount = std::min(std::fabs(value), 1.0f);
  return amount <= dz ? 0.0f : std::copysign(std::pow(amount, std::max(0.1f, power)), value);
}

std::array<float, 4> clamp_map_viewport(float center_u, float center_v, float half_u, float half_v,
                                        const std::array<float, 4>& limits) {
  const float u0 = std::clamp(center_u - half_u, limits[0], std::max(limits[0], limits[2] - 2.0f * half_u));
  const float v0 = std::clamp(center_v - half_v, limits[1], std::max(limits[1], limits[3] - 2.0f * half_v));
  return {u0, v0, u0 + 2.0f * half_u, v0 + 2.0f * half_v};
}

void MapZoom::reset(const MapZoomParams& params) {
  params_ = params;
  reset_to_default();
}

void MapZoom::reset_to_default() {
  target_ = scale_ = std::clamp(params_.default_scale, params_.min_scale, params_.max_scale);
  velocity_ = 0.0f;
}

void MapZoom::adjust(float amount) {
  target_ = std::clamp(target_ - amount * params_.speed, params_.min_scale, params_.max_scale);
}

float MapZoom::step(float axis, float dt) {
  const float frame_dt = std::clamp(dt, 0.0f, 1.0f / 30.0f);
  adjust(std::clamp(axis, -1.0f, 1.0f) * frame_dt);
  const float step_dt = frame_dt * 0.25f;
  for (int i = 0; i < 4; ++i) {
    velocity_ += ((target_ - scale_) * params_.spring - velocity_ * params_.damping) * step_dt;
    scale_ = std::clamp(scale_ + velocity_ * step_dt, params_.min_scale, params_.max_scale);
  }
  return params_.max_scale / scale_;
}

float MapZoom::step_shaped(float raw_axis, float dead_zone, float linearity, float dt) {
  return step(shape_map_stick_axis(raw_axis, dead_zone, linearity), dt);
}

void SharedMapCursor::reset(float u, float v) {
  cursor_u_ = target_u_ = std::clamp(u, 0.02f, 0.98f);
  cursor_v_ = target_v_ = std::clamp(v, 0.02f, 0.98f);
  vel_u_ = 0.0f;
  vel_v_ = 0.0f;
  cam_u_ = cursor_u_;
  cam_v_ = cursor_v_;
  initialized_ = true;
}

void SharedMapCursor::step(float stick_x, float stick_y, float dt_sec, const MapCursorParams& params) {
  step_with_zoom(stick_x, stick_y, 0.0f, dt_sec, params);
}

void SharedMapCursor::step_with_zoom(float stick_x, float stick_y, float zoom_scale, float dt_sec,
                                     const MapCursorParams& params) {
  if (!initialized_) return;
  const float dt = std::clamp(dt_sec, 0.0f, 0.25f);
  if (dt <= 0.0f) return;
  const float sx = shape_map_stick_axis(stick_x, params.stick_dead_zone, params.stick_power);
  const float sy = shape_map_stick_axis(stick_y, params.stick_dead_zone, params.stick_power);
  const float z = std::max(0.0f, zoom_scale);
  const float speed_u =
      (params.pan_speed_min_u_per_s > 0.0f && params.pan_speed_max_u_per_s >= params.pan_speed_min_u_per_s)
          ? (params.pan_speed_min_u_per_s + (params.pan_speed_max_u_per_s - params.pan_speed_min_u_per_s) * z)
          : params.pan_speed_u_per_s;
  const float speed_v =
      (params.pan_speed_min_v_per_s > 0.0f && params.pan_speed_max_v_per_s >= params.pan_speed_min_v_per_s)
          ? (params.pan_speed_min_v_per_s + (params.pan_speed_max_v_per_s - params.pan_speed_min_v_per_s) * z)
          : params.pan_speed_v_per_s;
  target_u_ = std::clamp(target_u_ + sx * speed_u * dt, params.min_u, params.max_u);
  target_v_ = std::clamp(target_v_ + sy * speed_v * dt, params.min_v, params.max_v);
  if (params.position_spring > 0.0f && params.position_damping > 0.0f) {
    const float frame_dt = std::min(dt, 1.0f / 30.0f);
    const float sub_dt = frame_dt * 0.25f;
    for (int i = 0; i < 4; ++i) {
      vel_u_ += ((target_u_ - cursor_u_) * params.position_spring - vel_u_ * params.position_damping) * sub_dt;
      vel_v_ += ((target_v_ - cursor_v_) * params.position_spring - vel_v_ * params.position_damping) * sub_dt;
      cursor_u_ = std::clamp(cursor_u_ + vel_u_ * sub_dt, params.min_u, params.max_u);
      cursor_v_ = std::clamp(cursor_v_ + vel_v_ * sub_dt, params.min_v, params.max_v);
    }
  } else {
    cursor_u_ = target_u_;
    cursor_v_ = target_v_;
    vel_u_ = 0.0f;
    vel_v_ = 0.0f;
  }
}

std::array<float, 4> SharedMapCursor::update_viewport(float half_u, float half_v, const MapCursorParams& params,
                                                      const std::array<float, 4>& limits) {
  const float allow_u = std::max(0.01f, half_u * (1.0f - 2.0f * params.follow_margin_x));
  const float allow_v = std::max(0.01f, half_v * (1.0f - 2.0f * params.follow_margin_y));

  if (cursor_u_ < cam_u_ - allow_u) cam_u_ = cursor_u_ + allow_u;
  if (cursor_u_ > cam_u_ + allow_u) cam_u_ = cursor_u_ - allow_u;
  if (cursor_v_ < cam_v_ - allow_v) cam_v_ = cursor_v_ + allow_v;
  if (cursor_v_ > cam_v_ + allow_v) cam_v_ = cursor_v_ - allow_v;

  const auto view = clamp_map_viewport(cam_u_, cam_v_, half_u, half_v, limits);
  cam_u_ = view[0] + half_u;
  cam_v_ = view[1] + half_v;
  return view;
}

MapCursorSnapResult SharedMapCursor::snap_to_poi(const std::vector<MapCursorPoi>& pois,
                                                 const std::array<float, 4>& vis_uv, float fw, float fh,
                                                 const MapCursorParams& params) const {
  MapCursorSnapResult best{};
  const float du = std::max(1e-4f, vis_uv[2] - vis_uv[0]);
  const float dv = std::max(1e-4f, vis_uv[3] - vis_uv[1]);
  const float sc = std::min(fw / 1280.0f, fh / 720.0f);
  const float max_r = std::max(8.0f, params.snap_radius_px * sc);
  const float cx = ((cursor_u_ - vis_uv[0]) / du) * fw;
  const float cy = ((cursor_v_ - vis_uv[1]) / dv) * fh;

  float best_score = 1e9f;
  for (size_t i = 0; i < pois.size(); ++i) {
    const auto& poi = pois[i];
    const float px = ((poi.u - vis_uv[0]) / du) * fw;
    const float py = ((poi.v - vis_uv[1]) / dv) * fh;
    if (px < 0.0f || px > fw || py < 0.0f || py > fh) continue;
    const float dist = std::hypot(px - cx, py - cy);
    const float radius = poi.snap_radius_px < 0.0f ? max_r : poi.snap_radius_px * sc;
    if (radius <= 0.0f || dist > radius) continue;
    const float score = poi.priority ? (dist * 0.72f) : dist;
    if (score < best_score) {
      best_score = score;
      best.snapped = true;
      best.poi_index = int(i);
      best.poi_id = poi.id;
      best.snap_u = poi.u;
      best.snap_v = poi.v;
      best.dist_px = dist;
    }
  }
  return best;
}

}  // namespace carview
