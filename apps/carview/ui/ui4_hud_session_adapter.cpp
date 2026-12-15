#include "ui/ui4_hud_session_adapter.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "drive/motorsport_sim.h"
#include "drive/vehicle.h"
#include "minimap_hud.h"
#include "race/race_director.h"
#include "race/racing_line_provider.h"
#include "renderer.h"
#include "runtime/open_world_fx.h"
#include "runtime/session_post.h"
#include "ui/ui4_map_hud_widgets.h"
#include "ui/ui4_retail_internal.h"

namespace carview {
namespace {

void populate_retail_hud_toasts(const HudModeOverlay& mo, RetailHudInput& hin) {
  hin.show_skill_chain = mo.show_skill_chain;
  hin.skill_points = int(mo.skill_chain_points);
  hin.skill_mult = mo.skill_chain_mult;
  hin.skill_timer_01 = mo.skill_chain_timer_01;
  hin.skill_label = mo.skill_chain_label;
  hin.skill_song_active = mo.skill_chain_song_active;
  hin.speed_trap_flash_alpha = mo.speed_trap_flash_alpha;
  if (mo.show_speed_trap_banner) {
    hin.show_speed_trap = true;
    hin.speed_trap_kmh = mo.speed_trap_kmh;
    hin.speed_trap_pb = mo.speed_trap_pb;
    hin.speed_trap_name = mo.speed_trap_detail;
  }
  if (mo.show_board_toast && !mo.board_toast_title.empty()) {
    hin.show_notification = true;
    hin.notify_title = mo.board_toast_title;
    hin.notify_detail = mo.board_toast_detail;
    hin.notify_is_board = (mo.board_toast_title.find("BOARD") != std::string::npos);
    hin.notify_is_barn = (mo.board_toast_title.find("BARN") != std::string::npos);
  }
  hin.show_skill_banked = mo.show_skill_banked_toast;
  hin.skill_banked_title = mo.skill_banked_title;
  hin.skill_banked_detail = mo.skill_banked_detail;
  hin.skill_banked_alpha = mo.skill_banked_alpha;
  hin.show_fast_travel = mo.show_fast_travel_banner;
  hin.fast_travel_title = mo.fast_travel_title;
  hin.fast_travel_detail = mo.fast_travel_detail;
  hin.fast_travel_alpha = mo.fast_travel_alpha;
  hin.radio = &mo.radio;
  hin.radio_toast_alpha = mo.radio_toast_alpha;
}

bool draw_native_driving_hud(const SessionHudParams& p, const RetailMenuContext* menu_ctx, ui::List& out_ui) {
  const HudModeOverlay& mo = *p.mode_overlay;
  RetailHudInput hin{};
  hin.speed_kmh = std::fabs(p.vehicle->speed()) * 3.6;
  hin.rpm = p.vehicle->rpm();
  hin.redline_rpm = p.vehicle->params().redline_rpm;
  hin.gear = p.vehicle->gear();
  hin.metric_units = p.metric_units;
  hin.abs_enabled = mo.abs_enabled;
  hin.tcs_enabled = mo.tcs_enabled;
  hin.stm_enabled = mo.stm_enabled;
  hin.abs_active = mo.abs_active;
  hin.tcs_active = mo.tcs_active;
  hin.stm_active = mo.stm_active;
  hin.sim_time = p.vehicle->time();

  if (p.player_prog) {
    hin.in_race = true;
    hin.circuit = (p.minimap_line != nullptr && p.minimap_line->is_closed_circuit());
    hin.place = int(p.player_prog->position);
    hin.total_cars = int(p.total_cars);
    hin.lap = int(p.player_prog->lap);
    hin.total_laps = int(p.total_laps);
    hin.progress_01 = (p.minimap_line && p.minimap_line->lap_length_m() > 1.0)
                          ? std::clamp(p.player_prog->lap_distance_m / p.minimap_line->lap_length_m(), 0.0, 1.0)
                          : 0.0;
    hin.race_clock_s = std::max(0.0, p.player_prog->total_race_s);
    hin.current_lap_s = (menu_ctx && hin.lap == 1) ? menu_ctx->post_race_time_s : p.player_prog->current_lap_s;
    hin.last_lap_s = mo.last_lap_s;
    hin.best_lap_s = p.player_prog->best_lap_s;
    if (menu_ctx) hin.standings = menu_ctx->grid_rows;
  }
  hin.in_countdown = mo.in_countdown;
  hin.countdown_remaining_s = mo.countdown_remaining_s;
  hin.countdown_digit = mo.countdown_digit;
  populate_retail_hud_toasts(mo, hin);
  if (!menu_ctx || menu_ctx->subtitles_enabled) hin.vo_subtitle = p.vo_subtitle;
  hin.show_mode_banner = mo.show_banner;
  hin.mode_banner_top_right = mo.banner_top_right;
  hin.mode_banner_title = mo.banner_title;
  hin.mode_banner_detail = mo.banner_detail;
  hin.activation_icon = mo.activation_icon;
  hin.show_mirror_bezel = mo.show_mirror;
  hin.has_view_proj = mo.has_view_proj;
  hin.view_proj = mo.view_proj;
  hin.camera_eye = mo.camera_eye;
  hin.drivatars.reserve(mo.drivatar_tags.size());
  for (const auto& t : mo.drivatar_tags) {
    hin.drivatars.push_back(RetailNameTag{t.position, t.name, t.car_class, t.pi});
  }
  hin.minimap_line = p.minimap_line;
  if (menu_ctx) {
    hin.loc = menu_ctx->loc;
    hin.vfs = menu_ctx->vfs;
    hin.lang = menu_ctx->lang;
    hin.nav_roads = menu_ctx->nav_roads;
    hin.gps_route = menu_ctx->gps_route;
    if (!hin.in_race) hin.minimap_pois = &menu_ctx->map_pois;
    if (menu_ctx->callbacks) {
      hin.resolve_station_logo = menu_ctx->callbacks->resolve_station_logo;
      hin.draw_minimap_proximity_prompt = menu_ctx->callbacks->draw_minimap_proximity_prompt;
    }
  }
  hin.minimap_cars.reserve(p.minimap_cars.size());
  for (const auto& mc : p.minimap_cars) {
    hin.minimap_cars.push_back(RetailMinimapCar{mc.world_x, mc.world_z, mc.heading_rad, mc.is_player, mc.color_rgba});
  }
  const drive::Vec3 vp = p.vehicle->position();
  hin.player_x = vp.x;
  hin.player_z = vp.z;
  hin.player_heading_rad = p.minimap_cars.empty() ? 0.0 : p.minimap_cars[0].heading_rad;

  if (!draw_retail_hud(out_ui, hin, p.fb_w, p.fb_h)) return false;
  const float fw = float(std::max<uint32_t>(1u, p.fb_w));
  const float fh = float(std::max<uint32_t>(1u, p.fb_h));
  const float sc = std::min(fw / 1280.0f, fh / 720.0f);
  if (p.player_prog && p.player_prog->wrong_way && !hin.in_countdown && !p.player_prog->missed_checkpoint) {
    const RaceHud sign{.wrong_way = true};
    draw_hud_wrong_way(out_ui, sign, fw, fh, sc, 0, true);
  } else if (hin.in_countdown && hin.countdown_digit == 0) {
    const RaceHud go_rh{.phase = RaceHud::kRacing, .clock = 0.15};
    (void)carview::draw_hud_countdown(out_ui, go_rh, fw, fh, sc);
  }
  if (p.tel_page != TelemetryPage::kOff) {
    const float ui_scale = std::clamp(float(p.fb_h) / 720.0f, 1.0f, 3.0f);
    const float vw = float(p.fb_w) / ui_scale;
    const float vh = float(p.fb_h) / ui_scale;
    const float pad = 14.0f;
    const size_t tel_start = out_ui.items().size();
    const float tw = std::clamp(vw * 0.30f, 236.0f, 290.0f);
    const float th = 164.0f;
    const float ty = std::max(pad + 64.0f, vh - pad - 180.0f - th);
    draw_motorsport_telemetry_hud(p.tel_page, *p.vehicle, *p.consumables, pad, ty, tw, th, out_ui);
    out_ui.scale_from(tel_start, ui_scale);
  }
  return true;
}

}  // namespace

TitleHudHooks make_retail_hud_hooks(const RetailMenuContext* menu_ctx) {
  TitleHudHooks hooks{};
  hooks.try_draw_overlay_screen = [menu_ctx](MultiGameUiScreen screen, const SessionHudParams& p,
                                             ui::List& out_ui) -> bool {
    if (!menu_ctx || !p.ui4_host || !p.renderer || !p.ui_bridge || !p.ui_vm) return false;
    return draw_retail_overlay_screen(screen, p.renderer, *p.ui_bridge, *p.ui4_host, *p.ui_vm, *menu_ctx, p.fb_w,
                                      p.fb_h, out_ui);
  };
  hooks.try_draw_native_hud = [menu_ctx](const SessionHudParams& p, ui::List& out_ui) -> bool {
    return draw_native_driving_hud(p, menu_ctx, out_ui);
  };
  return hooks;
}

}  // namespace carview
