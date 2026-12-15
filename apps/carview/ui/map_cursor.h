// Shared world-map cursor, viewport framing, and screen-space POI snapping
// extracted from FH1's MapCursor / MapView model for FH1 & FH2 parity.
#pragma once

#include <array>
#include <vector>

namespace carview {

inline constexpr std::array<float, 4> kWholeMapUv{0.0f, 0.0f, 1.0f, 1.0f};

struct MapCursorPoi {
  float u = 0.5f;
  float v = 0.5f;
  int id = -1;
  bool priority = false;  // Hubs / major destinations win ties over nearby clutter.
  float snap_radius_px = -1.0f;  // Negative uses the cursor's default. Zero is non-selectable.
};

struct MapCursorSnapResult {
  bool snapped = false;
  int poi_index = -1;
  int poi_id = -1;
  float snap_u = 0.5f;
  float snap_v = 0.5f;
  float dist_px = 1e9f;
};

struct MapCursorParams {
  float pan_speed_u_per_s = 0.145f;
  float pan_speed_v_per_s = 0.145f;
  // Optional zoom-scaled pan speeds in UV/sec (min + (max - min) * zoom_scale).
  // When > 0, overrides the flat pan_speed_* values to match retail camera-scaled cursor speed.
  float pan_speed_min_u_per_s = 0.0f;
  float pan_speed_max_u_per_s = 0.0f;
  float pan_speed_min_v_per_s = 0.0f;
  float pan_speed_max_v_per_s = 0.0f;
  float position_spring = 0.0f;
  float position_damping = 0.0f;
  float stick_dead_zone = 0.20f;
  float stick_power = 2.6f;
  float min_u = 0.02f;
  float max_u = 0.98f;
  float min_v = 0.02f;
  float max_v = 0.98f;
  float snap_radius_px = 34.0f;
  float follow_margin_x = 0.24f;
  float follow_margin_y = 0.24f;
};

// Applies radial/axis deadzone remapping and non-linear response curve.
float shape_map_stick_axis(float value, float dead_zone, float power);

// Bounds a UV viewport to its source image without changing its size.
std::array<float, 4> clamp_map_viewport(float center_u, float center_v, float half_u, float half_v,
                                        const std::array<float, 4>& limits = kWholeMapUv);

struct MapZoomParams {
  float min_scale = 0.10f;
  float max_scale = 0.38f;
  float default_scale = 0.38f;
  float speed = 1.20f;
  float spring = 300.0f;
  float damping = 40.0f;
};

class MapZoom {
 public:
  void reset(const MapZoomParams& params);
  void reset_to_default();
  void adjust(float amount);
  float step(float axis, float dt);
  float step_shaped(float raw_axis, float dead_zone, float linearity, float dt);
  float authored_scale() const { return scale_; }
  float target_scale() const { return target_; }
  const MapZoomParams& params() const { return params_; }

 private:
  MapZoomParams params_;
  float target_ = 0.38f, scale_ = 0.38f, velocity_ = 0.0f;
};

class SharedMapCursor {
 public:
  void reset(float u, float v);
  void step(float stick_x, float stick_y, float dt_sec, const MapCursorParams& params);
  void step_with_zoom(float stick_x, float stick_y, float zoom_scale, float dt_sec, const MapCursorParams& params);

  // Computes viewport UV rectangle [vis_u0, vis_v0, vis_u1, vis_v1] around the current
  // pan center while keeping the cursor comfortably inside the visible screen margin.
  std::array<float, 4> update_viewport(float half_u, float half_v, const MapCursorParams& params,
                                       const std::array<float, 4>& limits = kWholeMapUv);

  // Finds the nearest POI within params.snap_radius_px (scaled by fw/1280, fh/720).
  MapCursorSnapResult snap_to_poi(const std::vector<MapCursorPoi>& pois, const std::array<float, 4>& vis_uv, float fw,
                                  float fh, const MapCursorParams& params) const;

  float u() const { return cursor_u_; }
  float v() const { return cursor_v_; }
  float target_u() const { return target_u_; }
  float target_v() const { return target_v_; }
  float cam_u() const { return cam_u_; }
  float cam_v() const { return cam_v_; }
  bool initialized() const { return initialized_; }

 private:
  float cursor_u_ = 0.5f;
  float cursor_v_ = 0.5f;
  float target_u_ = 0.5f;
  float target_v_ = 0.5f;
  float vel_u_ = 0.0f;
  float vel_v_ = 0.0f;
  float cam_u_ = 0.5f;
  float cam_v_ = 0.5f;
  bool initialized_ = false;
};

}  // namespace carview
