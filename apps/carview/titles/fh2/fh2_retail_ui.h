// Authentic retail Forza Horizon 2 (Xbox 360 / Anthem) Anark UI4 scene bridge.
// Loads real Scenes/ui4/*.{fbf,bsg,bgf} and *.xds textures directly from the player's
// disc Media/UI.zip, Media/ui/Textures.zip, and Media/ui/Textures/Horizon.zip, and
// renders the driving HUD (947_HUD) and all retail Anthem menu scenes via SceneScreen.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "game_hud.h"
#include "hud_screen.h"
#include "race/racing_line_provider.h"
#include "screens/shell_host.h"
#include "shift/catalog/string_table_resolver.h"
#include "shift/ui/anark_runtime.h"
#include "shift/vfs/vfs.h"
#include "ui.h"
#include "ui/ui4_gpu_bridge.h"

namespace traffic {
class Roads;
}  // namespace traffic

namespace carview {
struct MapRevealPlayback;

struct RadioHudMetadata;

// HitZone group IDs emitted by FH2 retail Anark UI4 screens (paired with ui::kHitRow..kHitCancel).
inline constexpr uint16_t kFh2HitWheelspin = 10;
inline constexpr uint16_t kFh2HitFilter = 11;
inline constexpr uint16_t kFh2HitMapHub = 12;
inline constexpr uint16_t kFh2HitHelpBtn = 13;

// Southern Europe Anthem world (wx, wz) <-> Horizon.zip map UV [0..1] calibration.
bool fh2_map_world_to_uv(double wx, double wz, float& out_u, float& out_v);
bool fh2_map_uv_to_world(float u, float v, double& out_wx, double& out_wz);

struct Fh2RetailUiBridge;

// Installs FH2's disc VFS scene, texture, localization, and help-bar providers into
// carview's SceneDraw / SceneScreen / HudScreen globals. Keep the returned handle alive
// for the lifetime of the FH2 session.
std::shared_ptr<Fh2RetailUiBridge> install_fh2_retail_ui_vfs(const shift::vfs::VirtualFileSystem& vfs,
                                                             const shift::catalog::StringTableResolver& loc);

struct Fh2RetailNameTag {
  std::array<float, 3> position{0.0f, 0.0f, 0.0f};
  std::string name;
  std::string car_class;
  int pi = 700;
};

struct Fh2RetailMinimapCar {
  double x = 0.0;
  double z = 0.0;
  double heading_rad = 0.0;
  bool is_player = false;
  uint32_t color = 0;
};

struct Fh2RetailMapPoi {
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

struct Fh2RetailHudInput {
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
  std::vector<Fh2RetailNameTag> drivatars;

  // Minimap spline, road network, GPS route & cars
  const race::IRacingLineProvider* minimap_line = nullptr;
  const traffic::Roads* nav_roads = nullptr;
  std::vector<std::array<double, 2>> gps_route;
  std::vector<Fh2RetailMinimapCar> minimap_cars;
  const std::vector<Fh2RetailMapPoi>* minimap_pois = nullptr;
  double player_x = 0.0;
  double player_z = 0.0;
  double player_heading_rad = 0.0;

  // Extended Wave B retail HUD state (skill song, flash, toasts, radio, VO, mode banner, mirror, loc)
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
};

// Renders FH2's authentic 947_HUD driving HUD (GAUGE_ANALOG with clean RPM/redline arcs,
// EndConditionBlock, PlaceBlock, HUDTimes, PositionIndicators, DrivingSkill,
// CombinedNotification, I_321_Go, retail circular minimap, and Drivatar nameplates).
// Zero developer telemetry chrome.
bool draw_fh2_retail_hud(ui::List& out_ui, const Fh2RetailHudInput& in, uint32_t fb_w, uint32_t fb_h);

struct Fh2RetailMenuContext {
  std::string hub_name = "Nice";
  std::string car_name = "1987 Ferrari F40";
  std::string car_class = "S1";
  int car_pi = 835;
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
  std::vector<Fh2RetailMapPoi> map_pois;
  int map_snapped_poi_idx = -1;
  const std::vector<std::array<double, 2>>* map_course_preview = nullptr;
  const MapRevealPlayback* map_reveal = nullptr;
  std::string lang = "EN";
  const shift::vfs::VirtualFileSystem* vfs = nullptr;
  const shift::catalog::StringTableResolver* loc = nullptr;
};

// Renders an active FH2 overlay screen (Title, Loading, Controls, Pause, World Map,
// Pre-Race Grid, Post-Race Results) using its real retail Anark UI4 scene from Media/UI.zip.
bool draw_fh2_retail_overlay_screen(MultiGameUiScreen screen, Renderer* renderer, Ui4GpuBridge& bridge,
                                    MultiGameUi4Host& ui4_host, const shift::ui::UiViewModel& vm,
                                    const Fh2RetailMenuContext& ctx, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui);

// Renders an active MultiGameShell menu screen on FH2 (Main Menu / Pause, Garage / Autoshow,
// Perks Tree, Career Events / Road Trip / Bucket List, Post-Race) using real retail Anthem
// Anark UI4 scenes (Anth_925_PAUSE_MENU_FIRSTPASS, Anth_Garage, Anth_Skill_Tree,
// Anth_EventHub, H_POST_RACE_RESULTS) instead of dark C++ boxes.
bool draw_fh2_retail_shell_screen(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, uint32_t fb_w,
                                  uint32_t fb_h, ui::List& out_ui);

}  // namespace carview
