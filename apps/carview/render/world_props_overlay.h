// Dynamic world-space overlay builder (ocean horizon plane, race checkpoint arches,
// bonus boards, festival banners, speed traps, racing line, GPS ribbon, and fallback
// showcase rival geometry) targeting Showroom::set_world_overlay.
#pragma once

#include <array>
#include <span>
#include <vector>

#include "render/scene_types.h"
#include "render/world_markers_overlay.h"
#include "showroom.h"
#include "world/vfx.h"

namespace carview {

class WorldPropsOverlay {
 public:
  void set_ocean_plane(bool enabled, float sea_level_y, std::array<float, 3> deep_color);
  void set_ocean_night_factor(float night_factor, std::array<float, 3> horizon_fog_rgb = {-1.0f, -1.0f, -1.0f});
  void set_checkpoints(std::span<const CheckpointArchGpuPose> checkpoints);
  void set_bonus_boards(std::span<const BonusBoardPose> boards);
  void set_festival_banners(std::span<const FestivalBannerGpuPose> banners);
  void set_event_balloons(std::span<const EventBalloonGpuPose> balloons);
  void set_world_markers(std::span<const WorldMarkerGpuPose> markers);
  void set_world_marker_ambient(const std::array<float, 3>& ambient_rgb) { marker_ambient_rgb_ = ambient_rgb; }
  void set_speed_traps(std::span<const SpeedTrapGpuPose> traps);
  void set_showcase_rival(const ShowcaseRivalGpuPose& rival);
  void set_racing_line(std::span<const world::SkidVertex> line_tris);
  void set_gps_ribbon(std::span<const world::SkidVertex> gps_tris);

  const ShowcaseRivalGpuPose& showcase_rival() const { return showcase_rival_; }
  bool has_event_balloons() const { return !event_balloons_.empty(); }
  void clear();

  void build_overlay(double origin_x, double origin_z, const std::array<float, 3>& eye_world, float real_time_sec,
                     bool has_pgeo_showcase, std::vector<WorldVertex>& out_verts) const;

 private:
  bool ocean_enabled_ = false;
  float ocean_sea_level_y_ = 0.0f;
  float ocean_night_factor_ = 0.0f;
  bool ocean_has_horizon_fog_ = false;
  std::array<float, 3> ocean_horizon_fog_{0.66f, 0.78f, 0.88f};
  std::array<float, 3> ocean_deep_color_{0.03f, 0.24f, 0.40f};
  std::vector<CheckpointArchGpuPose> checkpoints_;
  std::vector<BonusBoardPose> boards_;
  std::vector<FestivalBannerGpuPose> banners_;
  std::vector<EventBalloonGpuPose> event_balloons_;
  std::vector<WorldMarkerGpuPose> world_markers_;
  std::array<float, 3> marker_ambient_rgb_{0.55f, 0.55f, 0.55f};
  std::vector<SpeedTrapGpuPose> speed_traps_;
  ShowcaseRivalGpuPose showcase_rival_{};
  std::vector<world::SkidVertex> racing_line_;
  std::vector<world::SkidVertex> gps_ribbon_;
};

}  // namespace carview
