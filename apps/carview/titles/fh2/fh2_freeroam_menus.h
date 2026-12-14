#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "screens/map/map_profile.h"
#include "titles/fh2/fh2_retail_ui.h"
#include "ui.h"
#include "ui/map_cursor.h"
#include "ui/ui4_screen_stack.h"
namespace carview {
constexpr int next_fh2_map_filter(int mode) {
  return mode == 0 ? 1 : mode == 1 ? 2 : 0;
}
constexpr bool fh2_map_icon_visible(int mode, uint8_t kind) {
  return mode == 1   ? (kind == 0u || kind == 5u || kind == 6u || kind == 8u)
         : mode == 2 ? ((kind >= 1u && kind <= 4u) || kind == 7u)
                     : true;
}
struct GameSession;
class MultiGameShell;
struct Fh2FreeroamUiFlowState {
  enum class PausePage { kNone, kStats, kRivals, kOffline, kLocked, kRestart, kQuit };
  struct RivalEvent {
    std::string name, target;
    double x, z;
  };
  PausePage pause_page = PausePage::kNone;
  std::vector<RivalEvent> rival_events;
  size_t rival_cursor = 0;
  bool perk_confirm_open = false;
  int perk_confirm_cursor = 0;  // 0 = YES, UNLOCK PERK, 1 = NO
  int perk_confirm_id = -1;
  int perk_confirm_cost = 1;
  double perk_flash_timer_s = 0.0;
  double saving_toast_timer_s = 0.0;
  SharedMapCursor map_cursor{};
  MapCursorParams map_cursor_params{};
  MapZoom map_zoom;
  std::array<float, 2> map_zoom_triggers{};
  float map_cursor_m = 100.0f;
  float map_cursor_reference_m = 200.0f;
  float map_cursor_anark_size = 256.0f;
  std::array<float, 2> map_camera_distance_m{500.0f, 9000.0f};
  bool map_tuning_loaded = false;
  bool map_cursor_params_loaded = false;
  bool map_first_discovery_open = false;
  bool map_destination_arrival_open = false;
  MapRevealPlayback map_reveal;
  bool ft_confirm_open = false, ft_confirm_is_hub = false;
  int ft_confirm_hub_idx = -1;
  double ft_confirm_wx = 0.0;
  double ft_confirm_wz = 0.0;
  std::string ft_confirm_label;
  int64_t ft_confirm_cost_cr = 6600;
  double ft_loading_timer_s = 0.0;
  Ui4WorkTransition ft_transition{}, shell_launch_tx{};
  std::string pending_shell_mode;
  int64_t pending_shell_id = 0;
  double ft_rollout_timer_s = 0.0;
  bool map_snapped = false;
  bool map_snapped_is_hub = false;
  int map_snapped_hub_idx = -1, map_snapped_poi_idx = -1;
  float map_snapped_u = 0.5f;
  float map_snapped_v = 0.5f;
  double map_snapped_wx = 0.0;
  double map_snapped_wz = 0.0;
  std::string map_snapped_title, map_snapped_subtitle, map_snapped_detail;
  int map_preview_route_id = 0;
  std::vector<std::array<double, 2>> map_course_preview;
  bool hub_garage_menu_open = false;
};
namespace fh2ui {
bool draw_fh2_retail_pause_4tab(const Fh2RetailMenuContext& ctx, const MultiGameShell* shell, float fw, float fh,
                                ui::List& out_ui, bool interactive = true);
bool draw_fh2_retail_perks_grid(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx,
                                const Fh2FreeroamUiFlowState* flow, float fw, float fh, ui::List& out_ui);
bool draw_fh2_retail_buy_car_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                   ui::List& out_ui);
void draw_fh2_map_cursor_and_ft_modal(const Fh2RetailMenuContext& ctx, const Fh2FreeroamUiFlowState& flow,
                                      const std::array<float, 4>& vis_uv, bool route_active, bool can_travel, float fw,
                                      float fh, ui::List& out_ui);
void draw_fh2_saving_spinner_toast(double anim_time_s, float alpha, float fw, float fh, ui::List& out_ui);
void handle_fh2_pause_4tab_nav(GameSession& s, int nav_input);
void set_fh2_live_perks_mask(uint32_t mask);
void prefetch_fh2_buy_car_thumbnails(GameSession& s);
}  // namespace fh2ui
}  // namespace carview
