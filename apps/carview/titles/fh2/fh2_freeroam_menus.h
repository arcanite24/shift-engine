#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "screens/map/ui4_map_tiles.h"
#include "ui.h"
#include "ui/ui4_retail_types.h"
#include "ui/ui4_screen_stack.h"

namespace carview {

struct GameSession;
class MultiGameShell;

struct Fh2FreeroamUiFlowState : RetailWorldMapCursorState {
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
  bool ft_confirm_is_hub = false;
  int ft_confirm_hub_idx = -1;
  double ft_confirm_wx = 0.0;
  double ft_confirm_wz = 0.0;
  std::string ft_confirm_label;
  double ft_loading_timer_s = 0.0;
  Ui4WorkTransition ft_transition{}, shell_launch_tx{};
  std::string pending_shell_mode;
  int64_t pending_shell_id = 0;
  double ft_rollout_timer_s = 0.0;
  bool hub_garage_menu_open = false;
};

namespace fh2ui {
bool draw_fh2_retail_pause_4tab(const RetailMenuContext& ctx, const MultiGameShell* shell, float fw, float fh,
                                ui::List& out_ui, bool interactive = true);
bool draw_fh2_retail_perks_grid(const MultiGameShell& shell, const RetailMenuContext& ctx,
                                const Fh2FreeroamUiFlowState* flow, float fw, float fh, ui::List& out_ui);
void draw_fh2_saving_spinner_toast(double anim_time_s, float alpha, float fw, float fh, ui::List& out_ui);
void set_fh2_live_perks_mask(uint32_t mask);
void prefetch_fh2_buy_car_thumbnails(GameSession& s);
}  // namespace fh2ui

}  // namespace carview
