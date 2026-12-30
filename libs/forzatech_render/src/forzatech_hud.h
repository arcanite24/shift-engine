// Native FH1 driving HUD and circular tilted Colorado minimap for shift_forzatech_render.dll.
#pragma once

#include <array>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "forzatech_custom_map.h"
#include "forzatech_hud_backend.h"
#include "forzatech_hud_cache.h"
#include "forzatech_hud_pois.h"
#include "forzatech_hud_retail.h"
#include "race/owt.h"
#include "screens/map/map_profile.h"
#include "traffic/roads.h"
#include "ui.h"

namespace carview {
class Renderer;
}  // namespace carview

namespace shift::vfs {
class VirtualFileSystem;
}  // namespace shift::vfs

namespace shift::forzatech_render {

struct MinimapUpdateState {
  bool uploaded = false;
  uint64_t route_sig = 0u;
  double x = 1e9;
  double z = 1e9;
  double range_m = 220.0;
  float heading_rad = 1e9f;
};

// Returns true whenever pose, zoom range, or route changed enough to warrant a
// minimap raster — no fixed Hz cap so updates track the active display/renderer rate.
inline bool should_dispatch_minimap_update(const MinimapUpdateState& prev, double x, double z, double range_m,
                                           float heading_rad, uint64_t route_sig, double min_pos_m = 0.15,
                                           float min_hdg_rad = 0.004f, double min_range_m = 0.25) {
  if (!prev.uploaded || route_sig != prev.route_sig) return true;
  const double dpos = std::hypot(x - prev.x, z - prev.z);
  float dhdg = std::fabs(heading_rad - prev.heading_rad);
  if (dhdg > 3.14159265f) dhdg = 6.28318531f - dhdg;
  const double drange = std::fabs(range_m - prev.range_m);
  return dpos > min_pos_m || dhdg > min_hdg_rad || drange > min_range_m;
}

class ForzaTechHud {
 public:
  ForzaTechHud() = default;
  ~ForzaTechHud();
  ForzaTechHud(const ForzaTechHud&) = delete;
  ForzaTechHud& operator=(const ForzaTechHud&) = delete;

  void init(const shift::vfs::VirtualFileSystem& vfs, const std::string& world_name,
            const std::string& default_world = "colorado", const std::string& mlp_stem = "",
            const std::string& game_id = "");

  void set_race_route(std::vector<race::AiLinePoint> route_pts);

  void build_and_push(const ShiftFrameDesc& frame, uint32_t target_w, uint32_t target_h, carview::Renderer& renderer);

  // Draws only 3D-projected driver nametags (retail CPresentationView::RenderDriverLabels)
  // when Anark UI4 owns the 2D HUD stream so rival tags (e.g. FLYNT) still render above cars.
  void build_and_push_nametags_only(const ShiftFrameDesc& frame, uint32_t target_w, uint32_t target_h,
                                    carview::Renderer& renderer);

  using CustomMapBlip = shift::forzatech_render::CustomMapBlip;

  bool has_roads() const { return roads_loaded_ || !cached_race_route_.empty(); }
  void set_custom_map_icon_atlas(CustomMapIconAtlas atlas) { custom_map_atlas_ = std::move(atlas); }

  // Rasterizes a native RGBA8 road/minimap view + retail MapIconSheetSmall sprites & player arrow for CUSTOM_MAP.
  bool render_custom_map_rgba(double focus_x, double focus_z, float heading_rad, double range_m, uint32_t dim,
                              std::vector<uint8_t>& out_rgba, std::span<const CustomMapBlip> blips = {},
                              std::span<const std::array<double, 2>> gps_route = {},
                              std::span<const carview::MinimapEllipse> ellipses = {}, bool in_race = false) const;

  // Rasterizes FM4's car-centered heading-up transparent circuit minimap for inline CUIMinimapRenderer CUSTOM_MAP.
  bool render_fm4_inline_minimap_rgba(double focus_x, double focus_z, float heading_rad, uint32_t w, uint32_t h,
                                      std::vector<uint8_t>& out_rgba, std::span<const CustomMapBlip> blips = {}) const;

 private:
  struct MinimapJob {
    double x = 0.0;
    double z = 0.0;
    double range_m = 220.0;
    float heading_rad = 0.0f;
    float real_time_sec = 0.0f;
    uint64_t route_sig = 0u;
    std::vector<race::AiLinePoint> track;
    std::vector<std::array<double, 2>> route;
    std::vector<carview::MinimapEllipse> ellipses;
  };
  struct MinimapResult {
    double x = 0.0;
    double z = 0.0;
    double range_m = 220.0;
    float heading_rad = 0.0f;
    float real_time_sec = 0.0f;
    uint64_t route_sig = 0u;
    std::vector<uint8_t> rgba;
  };

  void start_minimap_worker();
  void stop_minimap_worker();
  void minimap_worker_loop();
  void fill_minimap_route_scratch(const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame);
  bool poll_async_minimap(float real_time_sec);
  void draw_minimap(const ShiftDrivingHudState& hud, const ShiftFrameDesc& frame, float w, float h, float s);

  traffic::Roads roads_;
  RetailHudAssetHost retail_;
  std::unique_ptr<IForzaTechHudBackend> backend_;
  std::string game_id_;
  std::vector<StaticHudPoi> static_pois_;
  bool roads_loaded_ = false;
  bool fonts_loaded_ = false;
  carview::MapProfileStyle map_style_{};
  CustomMapIconAtlas custom_map_atlas_{};
  CustomMapIconAtlas custom_map_large_atlas_{};
  carview::ui::List list_;
  std::vector<uint8_t> minimap_rgba_;
  std::vector<race::AiLinePoint> cached_race_route_;
  std::vector<race::AiLinePoint> track_scratch_;
  std::vector<std::array<double, 2>> route_scratch_;
  std::vector<carview::MinimapEllipse> ellipses_scratch_;
  double last_map_x_ = 1e9;
  double last_map_z_ = 1e9;
  double last_map_range_ = 220.0;
  float last_map_heading_ = 1e9f;
  float last_map_time_sec_ = -1e9f;
  uint64_t last_route_sig_ = 0u;
  bool minimap_uploaded_ = false;
  bool minimap_has_uv_ = false;
  std::array<float, 4> minimap_uv_{};
  uint64_t minimap_upload_seq_ = 0u;
  uint64_t route_gen_ = 0u;
  HudBuildCacheKey hud_cache_{};
  bool last_ui_empty_ = false;
  std::string last_logged_nametag_;
  float prev_rpm_ = 0.0f;
  float rpm_rate_ = 0.0f;
  float abs_flash_ = 0.0f;
  float tcs_flash_ = 0.0f;
  float stm_flash_ = 0.0f;

  std::mutex minimap_mtx_;
  std::condition_variable minimap_cv_;
  std::thread minimap_thread_;
  bool minimap_stop_ = false;
  bool minimap_job_pending_ = false;
  bool minimap_job_running_ = false;
  bool minimap_result_ready_ = false;
  MinimapJob minimap_job_;
  MinimapResult minimap_result_;
};

}  // namespace shift::forzatech_render
