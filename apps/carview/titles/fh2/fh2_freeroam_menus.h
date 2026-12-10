#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "titles/fh2/fh2_retail_ui.h"
#include "ui.h"
#include "ui/map_cursor.h"
#include "ui/ui4_screen_stack.h"
namespace carview {
constexpr int next_fh2_map_filter(int mode) {
  return mode == 0 ? 1 : mode == 1 ? 2 : 0;
}
constexpr bool fh2_map_icon_visible(int mode, uint8_t kind) {
  return mode == 1   ? (kind == 0u || kind == 5u || kind == 6u)
         : mode == 2 ? ((kind >= 1u && kind <= 4u) || kind == 7u)
                     : true;
}
struct GameSession;
class MultiGameShell;
struct Fh2FreeroamUiFlowState {
  enum class PausePage { kNone, kStats, kRivals };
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
  bool ft_confirm_open = false;
  int ft_confirm_hub_idx = -1;
  double ft_confirm_wx = 0.0;
  double ft_confirm_wz = 0.0;
  std::string ft_confirm_label;
  int64_t ft_confirm_cost_cr = 6600;
  double ft_loading_timer_s = 0.0;
  Ui4WorkTransition ft_transition{};
  double ft_rollout_timer_s = 0.0;
  bool map_snapped = false;
  bool map_snapped_is_hub = false;
  int map_snapped_hub_idx = -1;
  float map_snapped_u = 0.5f;
  float map_snapped_v = 0.5f;
  double map_snapped_wx = 0.0;
  double map_snapped_wz = 0.0;
  std::string map_snapped_title;
  std::string map_snapped_sub1;
  std::string map_snapped_sub2;
  bool hub_garage_menu_open = false;
};
namespace fh2ui {
bool draw_fh2_retail_pause_4tab(const Fh2RetailMenuContext& ctx, const MultiGameShell* shell, float fw, float fh,
                                ui::List& out_ui);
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
