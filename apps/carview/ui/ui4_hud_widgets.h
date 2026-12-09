// Shared title-agnostic Anark UI4 947_HUD widgets, TitleTape fitter, and
// 554_D_INSTALL_UPGRADES native upgrade confirmation modal binder.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hud_screen.h"
#include "scene_screen.h"
#include "ui.h"
#include "ui/ui4_scene_toolkit.h"

namespace shift::catalog {
class StringTableResolver;
}

namespace carview::ui4hud {

// Crops TitleTape backing strips (Crisp_Tape, Smudge_Tape, ScreenTitleBg) tightly
// to fit `text` (and hides Clipon), preventing oversized yellow title banners.
void fit_title_tape(SceneScreen& sc, int title_tape_node, std::string_view text, float extra_pad = 36.0f);

// Selective 947_HUD/ActivationPrompt binder modeled on retail All/{Title, Event_Name, Call_to_Action}
// traversal (never calls blanket show_subtree_raised which exposes hidden sibling icons/bars).
struct HudActivationPromptSpec {
  std::string sponsor;      // Optional upper Title strip (e.g. hub / sponsor name)
  std::string event_name;   // Main Event_Name label
  std::string action_text;  // Call_to_Action label (e.g. "Enter Now", "Enter Race")
  std::string icon_tex;     // Optional texture override for Event_Name/Icon/DEFAULT
  bool eligible = true;
  HudAnchor anchor = HudAnchor::kTopLeft;
};

bool render_hud_activation_prompt(ui::List& out_ui, const HudActivationPromptSpec& spec, float fw, float fh,
                                  float sc_val);

// Selective 947_HUD/HUDInstruction binder: explicitly hides mode sibling icons under
// ObjectiveIcon (e.g. Infected/King/Mouse) so only the info icon + text render cleanly.
struct HudInstructionSpec {
  std::string text;
  bool show_info_icon = true;
  bool bottom_subtitle = false;
  float max_width = 760.0f;
  float dt_sec = 1.0f / 60.0f;
  HudAnchor anchor = HudAnchor::kTopLeft;
};

bool render_hud_instruction(ui::List& out_ui, const HudInstructionSpec& spec, float fw, float fh, float sc_val);

// Shared 947_HUD activity & autosave widgets (SpeedCamera, CombinedNotification,
// RaceEncounter + H_RACE_ENCOUNTER / H_POST_RACE_ENCOUNTER, AutosaveIcon).
struct HudActivityWidgetsState {
  // Speed Trap / Speed Zone (947_HUD/SpeedCamera)
  bool speed_camera_active = false;
  bool speed_camera_is_zone = false;
  bool speed_camera_live_zone = false;
  bool speed_camera_new_pb = false;
  double speed_camera_kmh = 0.0;
  double speed_camera_best_kmh = 0.0;
  float speed_camera_elapsed_s = 0.0f;
  float speed_camera_alpha = 1.0f;
  int64_t speed_camera_reward_cr = 100;
  std::string speed_camera_name;

  // Notification banner (947_HUD/CombinedNotification)
  bool notify_active = false;
  bool notify_is_barn = false;
  float notify_alpha = 1.0f;
  std::string notify_title;
  std::string notify_detail;

  // Head-to-Head / Encounter (947_HUD/RaceEncounter + H_RACE_ENCOUNTER / H_POST_RACE_ENCOUNTER)
  bool encounter_active = false;
  bool encounter_finished = false;
  bool encounter_player_won = false;
  bool encounter_leading = true;
  double encounter_dist_remaining_m = 0.0;
  double encounter_total_distance_m = 0.0;
  double encounter_elapsed_s = 0.0;
  int64_t encounter_stake_cr = 5000;
  std::string encounter_rival_name;
  std::string encounter_rival_make;
  std::string encounter_rival_car;
  std::string encounter_rival_class;
  int encounter_rival_pi = 800;

  // Autosave Indicator (947_HUD/AutosaveIcon)
  bool saving_active = false;
  float saving_alpha = 1.0f;
  double saving_anim_time_s = 0.0;

  // Common context
  bool metric_units = false;
  float dt_sec = 1.0f / 60.0f;
  const shift::catalog::StringTableResolver* loc = nullptr;
};

bool render_hud_activity_widgets(const HudActivityWidgetsState& st, uint32_t fb_w, uint32_t fb_h, ui::List& out_ui);

bool render_hud_autosave_icon(double anim_time_s, float alpha, float dt_sec, uint32_t fb_w, uint32_t fb_h,
                              ui::List& out_ui, const shift::catalog::StringTableResolver* loc = nullptr);

// Native 554_D_INSTALL_UPGRADES confirmation modal (2-column PREVIOUS / NEW stats table,
// Weight, Peak Power, Lateral G's, Class badges, price, available credits, orange BUY bar).
struct InstallUpgradesModalSpec {
  std::string title = "BUY AND INSTALL";
  std::string message;
  std::string prev_weight;
  std::string new_weight;
  std::string prev_power;
  std::string new_power;
  std::string prev_lat_g;
  std::string new_lat_g;
  int prev_pi = 0;
  int new_pi = 0;
  std::string prev_class_tex;
  std::string new_class_tex;
  std::string price_text;
  std::string credits_text;
  std::string buy_button_text;
  std::vector<ui4kit::ButtonPrompt> prompts;
  bool draw_footer = true;
  const shift::catalog::StringTableResolver* loc = nullptr;
};

bool draw_install_upgrades_modal(ui::List& out_ui, const InstallUpgradesModalSpec& spec, float fw, float fh,
                                 float dt_sec = 0.0f);

}  // namespace carview::ui4hud
