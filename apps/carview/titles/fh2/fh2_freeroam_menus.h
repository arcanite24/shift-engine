// FH2 Slice 4 Freeroam Core Loop UI state and retail screen renderers:
// 4-tab Pause Menu, Perks 5x5 + UNLOCK PERK modal, instant BUY CAR Autoshow,
// Hub GARAGE menu, World Map cursor/tooltip/FAST TRAVEL modal, and FT rollout.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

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
  // Perks unlock confirmation modal + feedback
  bool perk_confirm_open = false;
  int perk_confirm_cursor = 0;  // 0 = YES, UNLOCK PERK, 1 = NO
  int perk_confirm_id = -1;
  int perk_confirm_cost = 1;
  double perk_flash_timer_s = 0.0;
  double saving_toast_timer_s = 0.0;

  // World Map cursor + Fast Travel confirmation modal + loading/rollout transition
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

  // Snapped map POI readout (populated by update_world_map_cursor)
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

  // Horizon Hub GARAGE 4-tile menu (PAINT SHOP / UPGRADES / MY CARS / BARN FINDS)
  bool hub_garage_menu_open = false;
};

namespace fh2ui {

// Retail 4-tab FH2 Pause Menu (HOME, SOCIAL, CARS, PROGRESS) matching lavender_shift.exe.
bool draw_fh2_retail_pause_4tab(const Fh2RetailMenuContext& ctx, const MultiGameShell* shell, float fw, float fh,
                                ui::List& out_ui);

// Retail 5x5 Perks Grid (Anth_Skill_Tree layout) + optional UNLOCK PERK? modal + SAVING spinner.
bool draw_fh2_retail_perks_grid(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx,
                                const Fh2FreeroamUiFlowState* flow, float fw, float fh, ui::List& out_ui);

// Retail instant BUY CAR Autoshow & MY CARS carousel over blurred freeroam.
bool draw_fh2_retail_buy_car_scene(const MultiGameShell& shell, const Fh2RetailMenuContext& ctx, float fw, float fh,
                                   ui::List& out_ui);

// World Map interactive cursor ring, enlarged snapped pink Hub pin, tooltip card,
// context-sensitive footer, and dimmed FAST TRAVEL confirmation modal.
void draw_fh2_map_cursor_and_ft_modal(const Fh2RetailMenuContext& ctx, const Fh2FreeroamUiFlowState& flow,
                                      const std::array<float, 4>& vis_uv, bool route_active, bool can_travel, float fw,
                                      float fh, ui::List& out_ui);

// Bottom-left retail SAVING spinner toast (shown after Perk unlock / Buy Car / Save).
void draw_fh2_saving_spinner_toast(double anim_time_s, float alpha, float fw, float fh, ui::List& out_ui);

// Handles 4-tab retail Pause navigation (LB/RB clamp [0..3], 2D D-pad grid, A confirm).
void handle_fh2_pause_4tab_nav(GameSession& s, int nav_input);

// Syncs live 25-bit perk unlock mask for Pause CARS tab when shell pointer is absent.
void set_fh2_live_perks_mask(uint32_t mask);

// Resolves car thumbnails & manufacturer logos for the PI-sorted BUY CAR carousel window.
void prefetch_fh2_buy_car_thumbnails(GameSession& s);

}  // namespace fh2ui
}  // namespace carview
