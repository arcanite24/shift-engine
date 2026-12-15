#include "titles/fh2/fh2_retail_ui_tiles.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>

#include "games/fh2/fh2_catalog.h"
#include "screens/map/ui4_map_tiles.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_freeroam_menus.h"
#include "titles/fh2/fh2_ftue_screens.h"
#include "titles/fh2/fh2_garage_flow.h"
#include "ui/ui4_gpu_bridge.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_retail_internal.h"

namespace carview {

namespace fh2ui {
bool draw_fh2_garage_scene(const MultiGameShell& shell, const RetailMenuContext& ctx, float fw, float fh,
                           ui::List& out_ui);
bool draw_fh2_skill_tree_scene(const MultiGameShell& shell, const RetailMenuContext& ctx, float fw, float fh,
                               ui::List& out_ui);
bool draw_fh2_event_hub_scene(const MultiGameShell& shell, const RetailMenuContext& ctx, float fw, float fh,
                              ui::List& out_ui);
}  // namespace fh2ui

namespace {

std::string class_letter_from_fh2_id(int class_id, int pi) {
  switch (class_id) {
    case 0:
      return "D";
    case 1:
      return "C";
    case 2:
      return "B";
    case 3:
      return "A";
    case 4:
      return "S1";
    case 5:
      return "S2";
    case 6:
      return "X";
    default:
      break;
  }
  if (pi >= 999) return "X";
  if (pi > 900) return "S2";
  if (pi > 800) return "S1";
  if (pi > 700) return "A";
  if (pi > 600) return "B";
  if (pi > 500) return "C";
  return "D";
}

bool starts_with_year(std::string_view s) {
  return s.size() >= 5 && std::isdigit(static_cast<unsigned char>(s[0])) &&
         std::isdigit(static_cast<unsigned char>(s[1])) && std::isdigit(static_cast<unsigned char>(s[2])) &&
         std::isdigit(static_cast<unsigned char>(s[3])) && s[4] == ' ';
}

}  // namespace

std::string fh2_nearest_hub_name(double wx, double wz) {
  if (std::fabs(wx) < 1e-2 && std::fabs(wz) < 1e-2) return "SISTERON";
  const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
  double best_d2 = 1e30;
  std::string_view best = "Nice";
  for (const auto* hubs : {&cat.hubs, &cat.festival_hub_triggers}) {
    for (const auto& h : *hubs) {
      const double dx = wx - h.position[0], dz = wz - h.position[2];
      if (const double d2 = dx * dx + dz * dz; d2 < best_d2) {
        best_d2 = d2;
        best = h.display_name;
      }
    }
  }
  return ui4retail::upper_utf8(best);
}

std::string fh2_wristband_pb_texture(int driver_level) {
  static constexpr std::array<int, 10> kThresholds = {5, 10, 20, 35, 50, 75, 100, 150, 250, 500};
  int tier = 0;
  for (int t : kThresholds) {
    if (driver_level >= t) ++tier;
  }
  return "T:UI4/Anthem/Wristband_Textures/PlayerBar/Wristband_Text_" + std::to_string(tier);
}

std::string_view fh2_station_logo_texture(std::string_view station) {
  const std::string lo = shift::core::lower_ascii(station);
  if (lo.find("bass") != std::string::npos) return "T:UI4/Anthem/RadioStation/BassArena";
  if (lo.find("pulse") != std::string::npos) return "T:UI4/Anthem/RadioStation/Pulse";
  if (lo.find("xs") != std::string::npos) return "T:UI4/Anthem/RadioStation/XS";
  if (lo.find("hospital") != std::string::npos) return "T:UI4/Anthem/RadioStation/Hospital";
  if (lo.find("levante") != std::string::npos || lo.find("classic") != std::string::npos)
    return "T:UI4/Anthem/RadioStation/Levante";
  if (lo.find("ninja") != std::string::npos) return "T:UI4/Anthem/RadioStation/NinjaTune";
  if (lo.find("vagrant") != std::string::npos) return "T:UI4/Anthem/RadioStation/Vagrant";
  return {};
}

void apply_fh2_mirror_to_menu_ctx(const shift::games::fh2::Fh2RetailProfileMirror& mirror, bool has_mirror,
                                  int car_year, double player_x, double player_z, RetailMenuContext& ctx) {
  if (car_year >= 1900 && car_year <= 2030 && !ctx.car_name.empty() && !starts_with_year(ctx.car_name)) {
    ctx.car_name = std::to_string(car_year) + " " + ctx.car_name;
  }
  ctx.car_name = ui::unicode_uppercase_utf8(ctx.car_name);
  if (std::fabs(player_x) > 1e-2 || std::fabs(player_z) > 1e-2) {
    ctx.hub_name = fh2_nearest_hub_name(player_x, player_z);
  }
  if (!has_mirror) return;

  ctx.credits = mirror.save.credits;
  ctx.driver_level = std::max(1, mirror.display_driver_level);
  ctx.wristband_tier = std::max(1, mirror.display_wristband_tier + 1);
  ctx.completion_pct = mirror.overall_completion_pct;
  ctx.championships_won = int(std::max<int64_t>(0, mirror.championships_completed));
  ctx.skill_points_avail = std::max(ctx.skill_points_avail, mirror.save.skill_points);
  if (!mirror.player_name.empty()) {
    ctx.player_name = mirror.player_name;
  }
  if (mirror.active_car_upgrades.valid && mirror.active_car_upgrades.display_pi > 0) {
    ctx.car_pi = mirror.active_car_upgrades.display_pi;
    ctx.car_class = class_letter_from_fh2_id(mirror.active_car_upgrades.class_id, ctx.car_pi);
  }
}

RetailUiCallbacks build_fh2_retail_ui_callbacks() {
  RetailUiCallbacks cb{};
  cb.resolve_wristband_texture = [](int level) { return fh2_wristband_pb_texture(level); };
  cb.resolve_car_division_name = [](int32_t ordinal) -> std::string {
    const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
    if (const auto* div = cat.find_car_division(ordinal)) return div->name;
    return {};
  };
  cb.collect_owned_garage_order = [](const MultiGameShell& sh) { return fh2ui::collect_fh2_owned_garage_order(sh); };
  cb.draw_garage_top_bar = [](const RetailMenuContext& ctx, float fw, float fh, ui::List& out) {
    fh2ui::draw_fh2_garage_top_bar(ctx, fw, fh, out);
  };
  cb.draw_pause_scene = [](const RetailMenuContext& ctx, const MultiGameShell* sh, float fw, float fh, ui::List& out) {
    return fh2ui::draw_fh2_retail_pause_4tab(ctx, sh, fw, fh, out);
  };
  cb.draw_garage_shell_scene = [](const MultiGameShell& sh, const RetailMenuContext& ctx, float fw, float fh,
                                  ui::List& out) { return fh2ui::draw_fh2_garage_scene(sh, ctx, fw, fh, out); };
  cb.draw_skill_tree_shell_scene = [](const MultiGameShell& sh, const RetailMenuContext& ctx, float fw, float fh,
                                      ui::List& out) { return fh2ui::draw_fh2_skill_tree_scene(sh, ctx, fw, fh, out); };
  cb.draw_event_hub_shell_scene = [](const MultiGameShell& sh, const RetailMenuContext& ctx, float fw, float fh,
                                     ui::List& out) { return fh2ui::draw_fh2_event_hub_scene(sh, ctx, fw, fh, out); };
  cb.resolve_station_logo = [](std::string_view station) { return fh2_station_logo_texture(station); };
  cb.map_poi_filter = [](int mode, uint8_t kind) { return default_retail_map_icon_visible(mode, kind); };
  cb.get_pause_tab = [](const MultiGameShell& sh) { return sh.fh2_pause_tab(); };
  return cb;
}

void draw_fh2_hub_proximity_prompt(ui::List& out_ui, double px, double pz,
                                   const shift::catalog::StringTableResolver* loc, float fw, float fh, float sc_val) {
  const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
  auto check_hubs = [&](const std::vector<shift::games::fh2::Fh2DestinationHub>& hubs) {
    for (const auto& hub : hubs) {
      if (std::hypot(px - hub.position[0], pz - hub.position[2]) >= hub.hub_trigger_radius_m) continue;
      const auto localized = loc ? loc->resolve(hub.display_name) : std::nullopt;
      const ui4hud::HudActivationPromptSpec prompt{.sponsor = localized.value_or(hub.display_name),
                                                   .event_name = "HUB",
                                                   .action_text = "Enter Now",
                                                   .icon_name = "Hub"};
      (void)ui4hud::render_hud_activation_prompt(out_ui, prompt, fw, fh, sc_val);
      return true;
    }
    return false;
  };
  if (!check_hubs(cat.festival_hub_triggers)) (void)check_hubs(cat.hubs);
}

void init_fh2_retail_menu_ctx(const MultiGameUi4Host& ui4_host, const Fh2BootFlowHost& boot_flow,
                              const RetailUiCallbacks& cb, RetailMenuContext& ctx) {
  ctx.title_id = "fh2";
  ctx.map_world_name = "Anthem";
  ctx.map_reveal_name = "discover_atrani_events";
  ctx.map_default_center = kFh2MapCenter;
  const auto& ms = ui4_host.fh2_map_state();
  ctx.map_icon_filter = ms.filter_mode;
  ctx.map_frame_uv = ms.frame_uv;
  ctx.map_zoom = ms.zoom;
  ctx.map_pan_u = ms.pan_u;
  ctx.map_pan_v = ms.pan_v;
  ctx.subtitles_enabled = boot_flow.video_settings().subtitles;
  ctx.video_calibration_active = boot_flow.is_video_calibration_active();
  ctx.video_settings = &boot_flow.video_settings();
  ctx.fresh_boot_loading = boot_flow.is_fresh_boot_loading();
  static const std::string kLoadingWaitPrompt = "LOADING... PLEASE WAIT";
  if (boot_flow.enabled() && boot_flow.controller().stage() == shift::games::fh2::Fh2FlowStage::kLoading &&
      boot_flow.is_press_start_backdrop_active()) {
    ctx.active_title_prompt = &kLoadingWaitPrompt;
  }
  ctx.callbacks = &cb;
}

}  // namespace carview
