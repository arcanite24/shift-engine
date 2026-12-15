// Title-agnostic ForzaTech 360 world-map tile streaming, UV/viewport math,
// road rendering, cursor/zoom stepping, and fast-travel modal presentation.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "screens/map/map_profile.h"
#include "screens/map/world_map_ux.h"
#include "screens/world_map_projection.h"
#include "ui.h"
#include "ui/map_cursor.h"

namespace shift::vfs {
class VirtualFileSystem;
}  // namespace shift::vfs

namespace traffic {
class Roads;
}  // namespace traffic

namespace carview {

struct RetailMenuContext;
struct RetailUiBridge;

// Title-agnostic world-map viewport state shared across map rendering and cursor stepping.
struct WorldMapViewParams {
  std::array<float, 4> frame_uv{0.0f, 0.0f, 1.0f, 1.0f};
  std::array<float, 2> default_center{0.5f, 0.5f};
  float zoom = 1.0f;
  float pan_u = 0.0f;
  float pan_v = 0.0f;
  int filter_mode = 0;
  uint32_t filter_mask = kDefaultWorldMapFilterMask;
};

// Title-agnostic interactive world-map cursor, zoom, filter, arrival reveal, snap, and FT modal state.
struct RetailWorldMapCursorState {
  SharedMapCursor map_cursor{};
  MapCursorParams map_cursor_params{};
  MapZoom map_zoom;
  WorldMapInputState map_input{};
  WorldMapFilterSet map_filter{};
  float map_cursor_m = 100.0f;
  float map_cursor_reference_m = 200.0f;
  float map_cursor_anark_size = 256.0f;
  std::array<float, 2> map_camera_distance_m{500.0f, 9000.0f};
  float detail_popup_delay_s = 0.30f;
  float detail_fade_delay_s = 0.30f;
  float snap_dwell_s = 0.0f;
  float route_reveal_mps = 12500.0f;
  float route_reveal_min_s = 0.33f;
  float route_reveal_progress = 1.0f;
  float route_reveal_duration_s = 0.33f;
  bool map_tuning_loaded = false;
  bool map_cursor_params_loaded = false;
  bool map_first_discovery_open = false;
  bool map_destination_arrival_open = false;
  MapRevealPlayback map_reveal;

  bool ft_confirm_open = false;
  int64_t ft_confirm_cost_cr = 0;

  bool map_snapped = false;
  bool map_snapped_is_hub = false;
  bool snapped_matches_active_route = false;
  int map_snapped_hub_idx = -1;
  int map_snapped_poi_idx = -1;
  float map_snapped_u = 0.5f;
  float map_snapped_v = 0.5f;
  double map_snapped_wx = 0.0;
  double map_snapped_wz = 0.0;
  std::string map_snapped_title;
  std::string map_snapped_subtitle;
  std::string map_snapped_detail;
  std::string_view pending_audio_cue{};

  int map_preview_route_id = 0;
  std::vector<std::array<double, 2>> map_course_preview;

  void trigger_route_reveal(double route_length_m) {
    const float mps = std::max(100.0f, route_reveal_mps);
    route_reveal_duration_s = std::max(route_reveal_min_s, float(std::max(0.0, route_length_m)) / mps);
    route_reveal_progress = 0.0f;
  }
};

constexpr int next_retail_map_filter(int mode) {
  return mode == 0 ? 1 : mode == 1 ? 2 : 0;
}

constexpr bool default_retail_map_icon_visible(int mode, uint8_t kind) {
  return mode == 1   ? (kind == 0u || kind == 5u || kind == 6u || kind == 8u)
         : mode == 2 ? ((kind >= 1u && kind <= 4u) || kind == 7u)
                     : true;
}

WorldMapBounds retail_map_bounds();
bool retail_map_world_to_uv(double wx, double wz, float& out_u, float& out_v);
bool retail_map_uv_to_world(float u, float v, double& out_wx, double& out_wz);
std::array<float, 4> retail_map_content_uv();
std::array<float, 2> retail_map_half_size(float zoom, float aspect, const std::array<float, 4>& frame_uv);
std::array<float, 4> retail_map_viewport(const WorldMapViewParams& view, float aspect);

// Returns the 256-entry Xbox 360 map gamma lift LUT for H_MAP satellite tiles.
const std::array<uint8_t, 256>& retail_map_gamma_lut();

void draw_retail_map_roads(ui::List& out_ui, const traffic::Roads* nav_roads, float vis_u0, float vis_v0, float vis_u1,
                           float vis_v1, float fw, float fh, float sc_val, const MapProfileStyle& profile);

namespace ui4retail {

bool read_bridge_asset(RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, std::string_view rel_path,
                       std::vector<uint8_t>& out);
void downsample_rgba_halving(uint32_t& width, uint32_t& height, std::vector<uint8_t>& rgba, uint32_t max_dim);
bool decode_xds_to_srgb_rgba(std::span<const uint8_t> raw, uint32_t& out_w, uint32_t& out_h,
                             std::vector<uint8_t>& out_rgba);
void ensure_map_profiles_loaded(RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs);
void ensure_map_icon_sheets_loaded(RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs,
                                   std::string_view lang);
std::array<float, 4> map_icon_cell_uv(const std::array<float, 4>& sheet_uv, int cx, int cy);
bool draw_retail_map_background(ui::List& out, RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs,
                                const std::array<float, 4>& viewport, float width, float height);

void load_world_map_controls(const shift::vfs::VirtualFileSystem& vfs, RetailWorldMapCursorState& state,
                             WorldMapViewParams& view);
void reset_world_map_on_open(RetailWorldMapCursorState& state, float focus_u, float focus_v);
void update_world_map_course_preview(const shift::vfs::VirtualFileSystem& vfs, RetailWorldMapCursorState& state,
                                     int route_id, std::string_view world_name,
                                     std::string_view ribbon_name = "Ribbon_00");
void advance_world_map_reveal(const RetailMenuContext& ctx, RetailWorldMapCursorState& state, float dt);
void step_world_map_cursor(const shift::vfs::VirtualFileSystem& vfs, const RetailMenuContext& ctx,
                           RetailWorldMapCursorState& state, WorldMapViewParams& view,
                           const std::optional<std::array<double, 4>>& nav_cursor_area_bounds,
                           std::optional<std::array<double, 2>> player_xz, float stick_x, float stick_y, float dt_sec,
                           uint32_t fb_w, uint32_t fb_h);
void draw_world_map_cursor_and_ft_modal(const RetailMenuContext& ctx, const RetailWorldMapCursorState& state,
                                        const std::array<float, 4>& vis_uv, bool route_active, bool can_travel,
                                        float fw, float fh, ui::List& out_ui);
void draw_world_map_filter_popup(const RetailMenuContext& ctx, const WorldMapFilterSet& filter, float fw, float fh,
                                 ui::List& out_ui);

}  // namespace ui4retail
}  // namespace carview
