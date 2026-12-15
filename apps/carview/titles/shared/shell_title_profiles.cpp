#include "titles/shared/shell_title_profiles.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

#include "shift/core/string_utils.h"
#include "ui.h"

namespace carview::shell_titles {

using shift::core::lower_ascii;
using shift::core::upper_ascii;

namespace {

constexpr std::array<const char*, 4> kClassicLiveries = {"motorsport", "horizon", "gulf", "none"};
constexpr std::array<const char*, 4> kFestivalLiveries = {"horizon", "motorsport", "gulf", "none"};

constexpr std::array<ShellMenuItem, 8> kFm3MainMenu = {{
    {"SEASON PLAY", "ADVANCE THROUGH MOTORSPORT WORLD TOUR"},
    {"EVENT LIST", "SELECT CIRCUITS, CLASSES & ENDURANCE"},
    {"BUY CARS", "DEALERSHIP SHOWROOM - BROWSE & PURCHASE"},
    {"MY CARS", "GARAGE TURNTABLE - EQUIP & INSPECT CARS"},
    {"UPGRADE & TUNING", "INSTALL RACE PARTS & LIVE TELEMETRY TUNE"},
    {"PAINT & LIVERY", "CUSTOM PAINT, VINYL SHAPES & LIVERIES"},
    {"FREE PLAY", "QUICK GRID SETUP & LIVE TRACK SESSIONS"},
    {"RESUME DRIVE", "RETURN DIRECTLY TO LIVE TRACK VIEW"},
}};

constexpr std::array<ShellMenuItem, 8> kFm4MainMenu = {{
    {"WORLD TOUR", "10-SEASON MOTORSPORT CHAMPIONSHIP"},
    {"EVENT LIST & RIVALS", "CIRCUITS, RIVALS GHOSTS & BOUNTY LADDERS"},
    {"BUY CARS", "DEALERSHIP SHOWROOM - BROWSE & PURCHASE"},
    {"MY CARS", "GARAGE TURNTABLE - EQUIP & INSPECT CARS"},
    {"UPGRADE & TUNING", "AFFINITY PARTS DISCOUNT & LIVE TELEMETRY"},
    {"PAINT & LIVERY", "CUSTOM PAINT, VINYL SHAPES & LIVERIES"},
    {"AUTOVISTA", "EXPLORE SHOWROOM DETAIL & WALKAROUND VIEW"},
    {"RESUME DRIVE", "RETURN DIRECTLY TO LIVE TRACK VIEW"},
}};

constexpr std::array<ShellMenuItem, 10> kFh2MainMenu = {{
    {"CAREER EVENTS", "CHAMPIONSHIPS, ROAD TRIPS, SHOWCASES & MEETS"},
    {"ROAD TRIP", "DRIVE ACROSS 6 SOUTHERN EUROPE HUBS"},
    {"BUCKET LISTS", "COMPLETE SIGNATURE OPEN-ROAD CHALLENGES"},
    {"PERKS & WHEELSPINS", "5X5 SKILL PERKS GRID & HORIZON WHEELSPINS"},
    {"WORLD MAP", "SOUTHERN EUROPE MAP, EVENTS & FAST TRAVEL"},
    {"AUTOSHOW", "FESTIVAL SHOWROOM - BROWSE & BUY NEW CARS"},
    {"GARAGE", "YOUR HORIZON COLLECTION - SWAP LIVE CAR"},
    {"UPGRADE & TUNING", "PERFORMANCE PARTS & LIVE HANDLING SETUP"},
    {"PAINT & LIVERY", "CUSTOM PAINT, VINYL SHAPES & LIVERIES"},
    {"RESUME DRIVE", "RETURN TO OPEN-WORLD ROAM & RACING"},
}};

constexpr std::array<const char*, 6> kFh2PauseTabNames = {
    "HOME", "MAP", "CARS", "SOCIAL", "PROGRESS", "OPTIONS",
};

constexpr std::array<ShellMenuItem, 6> kFh2PauseTabMap = {{
    {"WORLD MAP", "SOUTHERN EUROPE MAP, EVENTS & FAST TRAVEL"},
    {"ROAD TRIP", "DRIVE ACROSS 6 SOUTHERN EUROPE HUBS"},
    {"CAREER EVENTS", "CHAMPIONSHIPS, ROAD TRIPS & SHOWCASES"},
    {"BUCKET LISTS", "COMPLETE SIGNATURE OPEN-ROAD CHALLENGES"},
    {"SHOWCASES", "SPECIAL HORIZON SHOWCASE RIVAL EVENTS"},
    {"RESUME DRIVE", "RETURN TO OPEN-WORLD ROAM & RACING"},
}};

constexpr std::array<ShellMenuItem, 6> kFh2PauseTabCars = {{
    {"GARAGE", "YOUR HORIZON COLLECTION - SWAP LIVE CAR"},
    {"AUTOSHOW", "FESTIVAL SHOWROOM - BROWSE & BUY NEW CARS"},
    {"UPGRADE & TUNING", "PERFORMANCE PARTS & LIVE HANDLING SETUP"},
    {"PAINT & LIVERY", "CUSTOM PAINT, VINYL SHAPES & LIVERIES"},
    {"SHOWROOM TURNTABLE", "INSPECT YOUR CAR IN 360-DEGREE SHOWROOM VIEW"},
    {"RESUME DRIVE", "RETURN TO OPEN-WORLD ROAM & RACING"},
}};

constexpr std::array<ShellMenuItem, 5> kFh2PauseTabSocial = {{
    {"CAR MEET", "VISIT ROADSIDE SHOWCASE CAR MEET & SHOWDOWNS"},
    {"SHOWCASES", "SPECIAL HORIZON SHOWCASE RIVAL EVENTS"},
    {"PHOTO MODE", "FREE CAMERA & EDITORIAL COLOR GRADING"},
    {"CAREER EVENTS", "CHAMPIONSHIPS, ROAD TRIPS & SHOWCASES"},
    {"RESUME DRIVE", "RETURN TO OPEN-WORLD ROAM & RACING"},
}};

constexpr std::array<ShellMenuItem, 6> kFh2PauseTabProgress = {{
    {"PERKS", "5X5 SKILL PERKS GRID & FESTIVAL MODIFIERS"},
    {"HORIZON WHEELSPIN", "SPIN FOR CREDITS JACKPOTS & PRIZE CARS"},
    {"BUCKET LISTS", "COMPLETE SIGNATURE OPEN-ROAD CHALLENGES"},
    {"CAREER EVENTS", "CHAMPIONSHIPS, ROAD TRIPS & SHOWCASES"},
    {"SHOWCASES", "SPECIAL HORIZON SHOWCASE RIVAL EVENTS"},
    {"RESUME DRIVE", "RETURN TO OPEN-WORLD ROAM & RACING"},
}};

constexpr std::array<ShellMenuItem, 5> kFh2PauseTabOptions = {{
    {"CONTROLS", "GAMEPAD, STEERING WHEEL & KEYBOARD LAYOUT"},
    {"DIFFICULTY & ASSISTS", "CONFIGURE ABS, TCS, STM & BRAKING LINE"},
    {"PHOTO MODE", "FREE CAMERA & EDITORIAL COLOR GRADING"},
    {"TUNING SETUP", "FINE-TUNE TYRES, GEARING, AERO & DIFF"},
    {"RESUME DRIVE", "RETURN TO OPEN-WORLD ROAM & RACING"},
}};

void apply_horizon_festival_profile(ShellTitleProfile& p) {
  p.family = ShellTitleFamily::kHorizonFestival;
  p.uses_festival_difficulty_scale = true;
  p.has_pause_tabs = true;
  p.has_festival_career_events = true;
  p.has_horizon_perks = true;
  p.has_barn_finds = true;
  p.has_wristband_progression = true;
  p.has_garage_showroom_turntable = true;
  p.uses_festival_liveries = true;
  p.accent_color = ui::rgba(246, 152, 24, 255);
  p.main_menu_footer_color = ui::rgba(246, 212, 118, 245);
  p.main_menu_title = "FORZA HORIZON 2";
  p.main_menu_subtitle_default = "SOUTHERN EUROPE FESTIVAL HUB";
  p.main_menu_subtitle_prefix = "FESTIVAL PAUSE - ";
  p.autoshow_tab_label = "AUTOSHOW";
  p.garage_tab_label = "MY GARAGE";
  p.event_picker_header_title = "HORIZON HUBS & ROAD TRIPS";
  p.career_events_header_title = "HORIZON CAREER EVENTS";
  p.default_event_fallback_title = "HORIZON EXHIBITION";
  p.post_race_affinity_header = "HORIZON WRISTBAND";
  p.default_livery_name = "Horizon Custom";
}

void apply_motorsport_v4_profile(ShellTitleProfile& p) {
  p.family = ShellTitleFamily::kMotorsportV4;
  p.has_affinity_discount = true;
  p.has_rivals_panel = true;
  p.has_autovista = true;
  p.garage_detail_card_extra_h = 62.0f;
  p.accent_color = ui::rgba(198, 28, 42, 255);
  p.secondary_color = ui::rgba(166, 184, 206, 255);
  p.card_bg_top = ui::rgba(16, 21, 30, 232);
  p.card_bg_bottom = ui::rgba(11, 15, 23, 242);
  p.card_border = ui::fade(p.secondary_color, 0.30);
  p.chrome_top_tint_rgba = ui::rgba(13, 18, 26, 240);
  p.chrome_top_bottom_rgba = ui::rgba(18, 24, 35, 242);
  p.chrome_subline_rgba = ui::fade(p.secondary_color, 0.45);
  p.main_menu_subtitle_color = p.secondary_color;
  p.main_menu_divider_color = ui::fade(p.secondary_color, 0.34);
  p.vehicle_card_subtitle_color = p.secondary_color;
  p.vehicle_card_divider_color = ui::fade(p.secondary_color, 0.30);
  p.main_menu_title = "FORZA MOTORSPORT 4";
  p.event_picker_header_title = "WORLD TOUR & RIVALS";
  p.post_race_affinity_header = "MANUFACTURER AFFINITY";
  p.default_livery_name = "Motorsport 4 Custom";
}

}  // namespace

bool title_uses_horizon_pi_scale(std::string_view game_id) {
  const std::string id = lower_ascii(game_id);
  return id == "fh1" || id == "fh2";
}

ShellTitleProfile resolve_shell_title_profile(std::string_view game_id, std::string_view badge) {
  const std::string id = lower_ascii(game_id);
  const std::string bd = upper_ascii(badge);

  ShellTitleProfile p{};
  p.is_horizon_pi_scale = (id == "fh1" || id == "fh2");
  p.is_horizon_festival = (id == "fh2" || bd == "FH2");
  p.is_motorsport_v4 = (id == "fm4" || bd == "FM4");

  p.accent_color = (id == "fm3" || bd == "FM3") ? ui::rgba(220, 44, 40, 255) : ui::rgba(44, 206, 252, 255);
  p.secondary_color = ui::rgba(164, 182, 204, 235);
  p.card_bg_top = ui::rgba(13, 18, 28, 224);
  p.card_bg_bottom = ui::rgba(9, 13, 21, 236);
  p.card_border = ui::rgba(255, 255, 255, 32);
  p.chrome_top_tint_rgba = ui::rgba(10, 14, 22, 236);
  p.chrome_top_bottom_rgba = ui::rgba(14, 20, 30, 236);
  p.chrome_subline_rgba = 0u;
  p.main_menu_subtitle_color = ui::rgba(164, 184, 206, 235);
  p.main_menu_divider_color = ui::rgba(255, 255, 255, 32);
  p.main_menu_footer_color = ui::rgba(176, 194, 214, 235);
  p.vehicle_card_subtitle_color = ui::rgba(162, 180, 202, 235);
  p.vehicle_card_divider_color = ui::rgba(255, 255, 255, 28);

  if (p.is_horizon_festival) {
    apply_horizon_festival_profile(p);
  } else if (p.is_motorsport_v4) {
    apply_motorsport_v4_profile(p);
  }
  return p;
}

const char* pause_tab_name(int tab) {
  return kFh2PauseTabNames[static_cast<size_t>(std::clamp(tab, 0, 5))];
}

std::pair<const ShellMenuItem*, size_t> main_menu_items(const ShellTitleProfile& profile, int pause_tab) {
  if (profile.has_pause_tabs) {
    switch (std::clamp(pause_tab, 0, 5)) {
      case 1:
        return {kFh2PauseTabMap.data(), kFh2PauseTabMap.size()};
      case 2:
        return {kFh2PauseTabCars.data(), kFh2PauseTabCars.size()};
      case 3:
        return {kFh2PauseTabSocial.data(), kFh2PauseTabSocial.size()};
      case 4:
        return {kFh2PauseTabProgress.data(), kFh2PauseTabProgress.size()};
      case 5:
        return {kFh2PauseTabOptions.data(), kFh2PauseTabOptions.size()};
      case 0:
      default:
        return {kFh2MainMenu.data(), kFh2MainMenu.size()};
    }
  }
  if (profile.has_autovista) {
    return {kFm4MainMenu.data(), kFm4MainMenu.size()};
  }
  return {kFm3MainMenu.data(), kFm3MainMenu.size()};
}

const std::array<const char*, 4>& livery_keys_for_profile(const ShellTitleProfile& profile) {
  return profile.uses_festival_liveries ? kFestivalLiveries : kClassicLiveries;
}

std::vector<ShellEventEntry> default_events_for_profile(const ShellTitleProfile& profile) {
  switch (profile.family) {
    case ShellTitleFamily::kHorizonFestival:
      return {
          {"fh2_castelletto", "CASTELLETTO COASTAL SPRINT", "Castelletto -> Nice - 3 Laps - Class S1", "castelletto", 3,
           18000, 1400, false},
          {"fh2_nice", "NICE MASSENA PROMENADE", "Nice Massena - 3 Laps - Class A", "nice", 3, 20000, 1550, false},
          {"fh2_sisteron", "SISTERON ALPINE ROAD TRIP", "Nice -> Sisteron - 3 Laps - Class S1", "sisteron", 3, 24000,
           1800, false},
          {"fh2_saint_martin", "SAINT-MARTIN VINEYARD RUN", "Saint-Martin - 3 Laps - Class B", "saint_martin", 3, 16500,
           1300, false},
          {"fh2_san_giovanni", "SAN GIOVANNI CLIFF CIRCUIT", "San Giovanni - 4 Laps - Class S2", "san_giovanni", 4,
           28000, 2100, false},
          {"fh2_montellino", "MONTELLINO HORIZON FINALE", "Montellino -> Castelletto - 5 Laps - Class S2", "montellino",
           5, 45000, 3200, false},
      };
    case ShellTitleFamily::kMotorsportV4:
      return {
          {"fm4_bernese_alps", "BERNESE ALPS WORLD TOUR", "Bernese Alps - 3 Laps - Class A", "BerneseAlps", 3, 16000,
           1500, false},
          {"fm4_hockenheim", "HOCKENHEIMRING GT SHOWCASE", "Hockenheimring - 3 Laps - Class S", "Hockenheimring", 3,
           22000, 1900, false},
          {"fm4_topgear", "TOP GEAR POWER LAP RIVALS", "Top Gear Test Track - 4 Laps - Class B", "TopGear", 4, 14500,
           1350, false},
          {"fm4_benchmark", "BENCHMARK SPEED RING CUP", "PhysicsTrack - 4 Laps - Class A", "PhysicsTrack", 4, 18000,
           1600, false},
          {"fm4_laguna", "LAGUNA SECA MANUFACTURER CUP", "Laguna Seca - 3 Laps - Class R3", "LagunaSeca", 3, 26000,
           2150, false},
          {"fm4_lemans", "LE MANS WORLD CHAMPIONSHIP", "Le Mans Full - 3 Laps - Class R1", "LeMans", 3, 42000, 3400,
           false},
      };
    case ShellTitleFamily::kMotorsportClassic:
    default:
      return {
          {"fm3_laguna", "LAGUNA SECA LMP CUP", "Laguna Seca - 3 Laps - Class R3", "laguna_seca", 3, 18000, 1450,
           false},
          {"fm3_sebring", "SEBRING GT CHALLENGE", "Sebring Full - 4 Laps - Class R2", "sebring", 4, 24000, 1850, false},
          {"fm3_mugello", "MUGELLO CLUB SPRINT", "Mugello Full - 3 Laps - Class A", "mugello", 3, 15000, 1200, false},
          {"fm3_silverstone", "SILVERSTONE GRAND PRIX", "Silverstone GP - 5 Laps - Class R1", "silverstone", 5, 32000,
           2400, false},
          {"fm3_suzuka", "SUZUKA TOURING MASTERS", "Suzuka Full - 4 Laps - Class S", "suzuka", 4, 21000, 1650, false},
      };
  }
}

std::string format_post_race_affinity_line(const ShellTitleProfile& profile, uint32_t car_level,
                                           int affinity_discount_pct) {
  char buf[96];
  const int disc = std::max(0, affinity_discount_pct);
  if (profile.has_wristband_progression) {
    std::snprintf(buf, sizeof(buf), "WRISTBAND TIER %u  -  FESTIVAL REPUTATION +%d%%", car_level, disc);
  } else if (profile.has_affinity_discount && disc >= 100) {
    std::snprintf(buf, sizeof(buf), "AFFINITY LV %u  -  100%% FREE UPGRADE PARTS", car_level);
  } else if (profile.has_affinity_discount) {
    std::snprintf(buf, sizeof(buf), "AFFINITY LV %u  -  UPGRADE DISCOUNT -%d%%", car_level, disc);
  } else {
    std::snprintf(buf, sizeof(buf), "CAR LEVEL %u  -  UPGRADE DISCOUNT -%d%%", car_level, disc);
  }
  return buf;
}

}  // namespace carview::shell_titles
