// Per-title shell theme tokens, capability flags, labels & PI scale adapters.
// Isolates title-ID checks outside apps/carview/screens/ to satisfy Q015.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "screens/shell_types.h"

namespace carview::shell_titles {

struct ShellMenuItem {
  const char* title = "";
  const char* desc = "";
};

enum class ShellTitleFamily : uint8_t {
  kMotorsportClassic = 0,
  kMotorsportV4 = 1,
  kHorizonFestival = 2,
};

struct ShellTitleProfile {
  ShellTitleFamily family = ShellTitleFamily::kMotorsportClassic;

  // PI & ruleset capabilities
  bool is_horizon_pi_scale = false;
  bool is_horizon_festival = false;
  bool is_motorsport_v4 = false;
  bool uses_festival_difficulty_scale = false;

  // Feature capabilities
  bool has_pause_tabs = false;
  bool has_festival_career_events = false;
  bool has_affinity_discount = false;
  bool has_horizon_perks = false;
  bool has_barn_finds = false;
  bool has_rivals_panel = false;
  bool has_wristband_progression = false;
  bool has_autovista = false;
  bool has_garage_showroom_turntable = false;
  bool uses_festival_liveries = false;

  // Layout adjustments
  float garage_detail_card_extra_h = 0.0f;

  // Theme palette tokens
  uint32_t accent_color = 0;
  uint32_t secondary_color = 0;
  uint32_t card_bg_top = 0;
  uint32_t card_bg_bottom = 0;
  uint32_t card_border = 0;
  uint32_t chrome_top_tint_rgba = 0;
  uint32_t chrome_top_bottom_rgba = 0;
  uint32_t chrome_subline_rgba = 0;
  uint32_t main_menu_subtitle_color = 0;
  uint32_t main_menu_divider_color = 0;
  uint32_t main_menu_footer_color = 0;
  uint32_t vehicle_card_subtitle_color = 0;
  uint32_t vehicle_card_divider_color = 0;

  // Per-title UI copy
  const char* main_menu_title = "FORZA MOTORSPORT 3";
  const char* main_menu_subtitle_default = "WORLD TOUR CAREER HUB";
  const char* main_menu_subtitle_prefix = "";
  const char* autoshow_tab_label = "BUY CARS";
  const char* garage_tab_label = "MY CARS";
  const char* event_picker_header_title = "CAREER EVENT LIST";
  const char* career_events_header_title = "HORIZON CAREER EVENTS";
  const char* default_event_fallback_title = "FREE PLAY RACE";
  const char* post_race_affinity_header = "CAR LEVEL & AFFINITY";
  const char* default_livery_name = "Motorsport Custom";
};

ShellTitleProfile resolve_shell_title_profile(std::string_view game_id, std::string_view badge);
bool title_uses_horizon_pi_scale(std::string_view game_id);

const char* pause_tab_name(int tab);
std::pair<const ShellMenuItem*, size_t> main_menu_items(const ShellTitleProfile& profile, int pause_tab);
const std::array<const char*, 4>& livery_keys_for_profile(const ShellTitleProfile& profile);
std::vector<ShellEventEntry> default_events_for_profile(const ShellTitleProfile& profile);
std::string format_post_race_affinity_line(const ShellTitleProfile& profile, uint32_t car_level,
                                           int affinity_discount_pct);

}  // namespace carview::shell_titles
