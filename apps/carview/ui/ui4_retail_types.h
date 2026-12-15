// Title-agnostic ForzaTech 360 Anark UI4 retail scene & HUD bridge types.
// Loads disc Scenes/ui4/*.{fbf,bsg,bgf} and *.xds textures through VFS archives
// and renders the driving HUD (947_HUD) and retail overlay/shell scenes via SceneScreen.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "game_hud.h"
#include "hud_screen.h"
#include "race/racing_line_provider.h"
#include "screens/shell_host.h"
#include "shift/catalog/string_table_resolver.h"
#include "ui.h"
#include "ui/ui4_gpu_bridge.h"

namespace traffic {
class Roads;
}  // namespace traffic

namespace carview {

struct GameSession;
struct MapRevealPlayback;
struct RadioHudMetadata;
struct RetailMenuContext;
struct RetailUiBridge;
struct TitleMenu;

// HitZone group IDs emitted by retail Anark UI4 screens (paired with ui::kHitRow..kHitCancel).
inline constexpr uint16_t kRetailHitWheelspin = 10;
inline constexpr uint16_t kRetailHitFilter = 11;
inline constexpr uint16_t kRetailHitMapHub = 12;
inline constexpr uint16_t kRetailHitHelpBtn = 13;

// Configuration for mounting disc UI/texture/horizon VFS archives into the retail UI4 bridge.
struct RetailUiVfsOptions {
  std::string title_id = "shared";
  std::string loading_images_prefix = "ui4/anthem/loadingimages_1280x720/";
  std::string ui_zip_vpath = "media/ui.zip";
  std::string tex_zip_vpath = "media/ui/textures.zip";
  std::string horizon_zip_vpath = "media/ui/textures/horizon.zip";
};

// Installs disc VFS scene, texture, localization, and help-bar providers into carview's
// SceneDraw / SceneScreen / HudScreen globals. Keep the returned handle alive for the
// lifetime of the title session.
std::shared_ptr<RetailUiBridge> install_retail_ui_vfs(const shift::vfs::VirtualFileSystem& vfs,
                                                      const shift::catalog::StringTableResolver& loc,
                                                      const RetailUiVfsOptions& opts = {});

struct RetailNameTag {
  std::array<float, 3> position{0.0f, 0.0f, 0.0f};
  std::string name;
  std::string car_class;
  int pi = 700;
};

struct RetailMinimapCar {
  double x = 0.0;
  double z = 0.0;
  double heading_rad = 0.0;
  bool is_player = false;
  uint32_t color = 0;
};

struct RetailMapPoi {
  double x = 0.0;
  double z = 0.0;
  uint8_t kind = 0;
  bool completed = false;
  std::string label;
  int route_id = 0;
  int hub_index = -1;
  int reveal_event_id = 0;
  double altitude = 0.0;
  std::string_view activity_type{};
  uint8_t career_style = 0;
  bool attempted = false;
  std::string detail;
};

struct RetailAutoUpgradePreview {
  int prev_pi = 0;
  int new_pi = 0;
  std::string prev_class;
  std::string new_class;
  int prev_weight_kg = 1400;
  int new_weight_kg = 1300;
  int prev_power_kw = 200;
  int new_power_kw = 250;
  float prev_lat_g = 0.75f;
  float new_lat_g = 0.82f;
  int64_t cost_cr = 0;
  bool valid = false;
};

// Optional title-supplied callbacks decoupling shared UI4 rendering from title-specific catalogs/flows.
struct RetailUiCallbacks {
  std::function<std::string(int driver_level)> resolve_wristband_texture;
  std::function<std::string(int32_t car_ordinal)> resolve_car_division_name;
  std::function<std::vector<size_t>(const MultiGameShell&)> collect_owned_garage_order;
  std::function<void(const RetailMenuContext&, float fw, float fh, ui::List&)> draw_garage_top_bar;
  std::function<bool(const RetailMenuContext&, const MultiGameShell*, float fw, float fh, ui::List&)> draw_pause_scene;
  std::function<bool(const MultiGameShell&, const RetailMenuContext&, float fw, float fh, ui::List&)>
      draw_garage_shell_scene;
  std::function<bool(const MultiGameShell&, const RetailMenuContext&, float fw, float fh, ui::List&)>
      draw_skill_tree_shell_scene;
  std::function<bool(const MultiGameShell&, const RetailMenuContext&, float fw, float fh, ui::List&)>
      draw_event_hub_shell_scene;
  std::function<std::string_view(std::string_view station)> resolve_station_logo;
  std::function<void(ui::List&, float cx, float cy, float rad, float fw, float fh, float sc_val)>
      draw_minimap_proximity_prompt;
  std::function<bool(int filter_mode, uint8_t poi_kind)> map_poi_filter;
  std::function<int(const MultiGameShell&)> get_pause_tab;
};

struct RetailHudInput {
  // Vehicle telemetry
  double speed_kmh = 0.0;
  double rpm = 0.0;
  double redline_rpm = 7500.0;
  int gear = 1;
  bool metric_units = false;
  bool abs_enabled = true;
  bool tcs_enabled = true;
  bool stm_enabled = false;
  bool abs_active = false;
  bool tcs_active = false;
  bool stm_active = false;
  double sim_time = 0.0;

  // Race state (when total_cars > 1)
  bool in_race = false;
  bool circuit = true;
  int place = 1;
  int total_cars = 1;
  int lap = 1;
  int total_laps = 3;
  double progress_01 = 0.0;
  double race_clock_s = 0.0;
  double current_lap_s = 0.0;
  double last_lap_s = 0.0;
  double best_lap_s = 0.0;
  std::vector<RaceHudRow> standings;

  // Countdown ("3", "2", "1", "GO!")
  bool in_countdown = false;
  double countdown_remaining_s = 0.0;
  int countdown_digit = 0;

  // Skill chain (DrivingSkill)
  bool show_skill_chain = false;
  int skill_points = 0;
  float skill_mult = 1.0f;
  float skill_timer_01 = 0.0f;
  std::string skill_label;

  // Transient speed trap / bonus board / radio toast (CombinedNotification)
  bool show_speed_trap = false;
  double speed_trap_kmh = 0.0;
  bool speed_trap_pb = false;
  std::string speed_trap_name;

  bool show_notification = false;
  std::string notify_title;
  std::string notify_detail;
  bool notify_is_barn = false;
  bool notify_is_board = false;

  // 3D-to-2D Drivatar overhead nameplates
  bool has_view_proj = false;
  std::array<float, 16> view_proj{};
  std::array<float, 3> camera_eye{0.0f, 0.0f, 0.0f};
  std::vector<RetailNameTag> drivatars;

  // Minimap spline, road network, GPS route & cars
  const race::IRacingLineProvider* minimap_line = nullptr;
  const traffic::Roads* nav_roads = nullptr;
  std::vector<std::array<double, 2>> gps_route;
  std::vector<RetailMinimapCar> minimap_cars;
  const std::vector<RetailMapPoi>* minimap_pois = nullptr;
  double player_x = 0.0;
  double player_z = 0.0;
  double player_heading_rad = 0.0;

  // Extended retail HUD state (skill song, flash, toasts, radio, VO, mode banner, mirror, loc)
  bool skill_song_active = false;
  float speed_trap_flash_alpha = 0.0f;
  bool show_skill_banked = false;
  std::string skill_banked_title;
  std::string skill_banked_detail;
  float skill_banked_alpha = 0.0f;
  bool show_fast_travel = false;
  std::string fast_travel_title;
  std::string fast_travel_detail;
  float fast_travel_alpha = 0.0f;
  const RadioHudMetadata* radio = nullptr;
  float radio_toast_alpha = 0.0f;
  std::string vo_subtitle;
  bool show_mode_banner = false;
  bool mode_banner_top_right = false;
  std::string mode_banner_title;
  std::string mode_banner_detail;
  std::string_view activation_icon;
  bool show_mirror_bezel = false;
  std::string lang = "EN";
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  const shift::catalog::StringTableResolver* loc = nullptr;
  std::function<std::string_view(std::string_view station)> resolve_station_logo;
  std::function<void(ui::List&, float cx, float cy, float rad, float fw, float fh, float sc_val)>
      draw_minimap_proximity_prompt;
};

// Renders the retail 947_HUD driving HUD (GAUGE_ANALOG, EndConditionBlock, PlaceBlock,
// HUDTimes, PositionIndicators, DrivingSkill, CombinedNotification, I_321_Go, circular
// minimap, and 3D-to-2D overhead nameplates).
bool draw_retail_hud(ui::List& out_ui, const RetailHudInput& in, uint32_t fb_w, uint32_t fb_h);

struct RetailMenuContext {
  std::string title_id = "shared";
  std::string hub_name;
  std::string car_name;
  std::string car_class = "S1";
  int car_pi = 800;
  std::string player_name = "DRIVER";
  int64_t credits = 25000;
  int driver_level = 1;
  int wristband_tier = 1;
  int hubs_unlocked = 1;
  int hubs_total = 6;
  int boards_smashed = 0;
  int boards_total = 150;
  int barns_found = 0;
  int barns_total = 10;
  int championships_won = 0;
  int championships_total = 28;
  int hub_events_completed = 0;
  int hub_events_total = 0;
  int completion_pct = 0;
  int speed_traps_cleared = 0;
  int speed_traps_total = 28;
  int skill_points_avail = 2;
  bool pause_racing = false;
  int pause_tab = 0;
  int pause_tile = 0;
  int loading_tip_index = 0;
  size_t loading_bg_index = 0;
  double anim_time = 0.0;
  bool fast_travel_free = false;
  int64_t fast_travel_cost_cr = 10000;
  float map_player_x = 0.0f;
  float map_player_z = 0.0f;
  float map_player_heading_rad = 0.0f;
  std::string map_world_name;
  std::string map_ribbon_name = "Ribbon_00";
  std::string map_reveal_name;
  bool map_reveal_all = false;
  int map_icon_filter = 0;
  uint32_t map_filter_mask = 0x1FDu;
  float map_route_reveal_01 = 1.0f;
  bool map_has_active_route = false;
  double map_route_dest_x = 0.0;
  double map_route_dest_z = 0.0;
  std::array<float, 4> map_frame_uv{0.0f, 0.0f, 1.0f, 1.0f};
  std::array<float, 2> map_default_center{0.5f, 0.5f};
  float map_zoom = 1.0f;
  float map_pan_u = 0.0f;
  float map_pan_v = 0.0f;
  bool subtitles_enabled = true;
  bool video_calibration_active = false;
  const TitleMenu* video_settings = nullptr;
  bool fresh_boot_loading = false;
  const std::string* active_title_prompt = nullptr;
  std::string loading_title;
  std::string loading_tip;
  std::string loading_event;
  std::string loading_group = "freeroam";
  int loading_layout = 1;
  std::vector<RaceHudRow> grid_rows;
  bool result_by_completion = false;
  double post_race_time_s = 0.0;
  const PostRaceSummary* post_race = nullptr;
  const traffic::Roads* nav_roads = nullptr;
  std::vector<std::array<double, 2>> gps_route;
  std::vector<RetailMapPoi> map_pois;
  int map_snapped_poi_idx = -1;
  const std::vector<std::array<double, 2>>* map_course_preview = nullptr;
  const MapRevealPlayback* map_reveal = nullptr;
  std::string lang = "EN";
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  const shift::catalog::StringTableResolver* loc = nullptr;
  const RetailUiCallbacks* callbacks = nullptr;
};

// Renders an active overlay screen (Title, Loading, Controls, Pause, World Map, Pre-Race Grid,
// Post-Race Results) using its retail Anark UI4 scene from Media/UI.zip.
bool draw_retail_overlay_screen(MultiGameUiScreen screen, Renderer* renderer, Ui4GpuBridge& bridge,
                                MultiGameUi4Host& ui4_host, const shift::ui::UiViewModel& vm,
                                const RetailMenuContext& ctx, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui);

// Renders an active MultiGameShell screen (Main Menu / Pause, Garage / Autoshow, Perks Tree,
// Career Events, Pre-Race Assists, Post-Race) using retail Anark UI4 scenes.
bool draw_retail_shell_screen(const MultiGameShell& shell, const RetailMenuContext& ctx, uint32_t fb_w, uint32_t fb_h,
                              ui::List& out_ui);

}  // namespace carview
