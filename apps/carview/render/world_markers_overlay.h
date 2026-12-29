// Retail Sumo_Marker SDF 3D World Event Pin billboard builder (ABI v27+; #386/#393).
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "showroom.h"

namespace carview {

// Retail Sumo_Marker VS vc255=(0.0002, 0, 2048, 19) constants & retail Hub reference distance (108.46m).
inline constexpr float kSumoMarkerDistScale = 0.0002f;
inline constexpr float kSumoMarkerMaxDistM = 2048.0f;
inline constexpr float kSumoMarkerMinDistM = 19.0f;
inline constexpr float kSumoMarkerRefDistM = 108.46f;
inline constexpr float kSumoMarkerHubRefRadiusM = 2.1928f;
inline constexpr float kSumoMarkerPinRefRadiusM = 1.4952f;

struct WorldMarkerGpuPose {
  std::array<double, 3> pos{};
  uint32_t color_rgba = 0u;
  float stem_height_m = 26.0f;
  uint8_t kind = 0u;  // 0=generic, 1=festival_hub (H), 2=race, 3=xp/smash, 4=bucket_list.
  uint8_t poi_icon_id = 0u;
  uint8_t is_completed = 0u;
  uint8_t is_active = 1u;
};

// Exact retail Sumo_Marker PS SDF smoothstep(0.375, 0.625, sdf) cubic Hermite.
float sumo_marker_sdf_smoothstep(float sdf);

// Exact retail Sumo_Marker distance-scale factor saturate(dist * 0.0002), or -1 if culled (dist <= 19m or >= 2048m).
float sumo_marker_distance_scale(float dist_m);

// Retail Sumo_Marker VS distance-scaled stem height (ref_stem_m anchored at kSumoMarkerRefDistM = 108.46m).
float sumo_marker_scaled_stem_height(float ref_stem_m, float dist_m);

// Retail Sumo_Marker VS distance-scaled head radius (anchored at kSumoMarkerRefDistM = 108.46m).
float sumo_marker_scaled_head_radius(uint8_t kind, float dist_m);

// Exact retail Sumo_Marker ambient luminance scale 1.4 * dot(ambient.bgr, (0.114, 0.299, 0.587)) clamped for legibility.
float sumo_marker_ambient_luma_scale(const std::array<float, 3>& ambient_rgb);

// Appends camera-facing 3D world event pins into the world overlay vertex buffer.
void append_world_marker_pins(std::span<const WorldMarkerGpuPose> markers, const std::array<float, 3>& ambient_rgb,
                              double origin_x, double origin_z, const std::array<float, 3>& eye_world,
                              std::vector<WorldVertex>& out);

}  // namespace carview
