#include "titles/fh2/fh2_hud_overlays.h"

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
#include "runtime/session_post.h"
#include "titles/fh2/fh2_ftue_screens.h"
#include "titles/fh2/fh2_retail_ui_internal.h"
#include "titles/fh2/fh2_world_fx.h"
#include "ui/ui4_map_hud_widgets.h"

namespace carview {
namespace {

void draw_fh2_race_rival_tags(const SessionHudParams& p, ui::List& out_ui) {
  const HudModeOverlay& mo = *p.mode_overlay;
  if (!mo.has_view_proj || mo.drivatar_tags.empty()) return;
  const float fw = float(std::max<uint32_t>(1u, p.fb_w));
  const float fh = float(std::max<uint32_t>(1u, p.fb_h));
  const float sc = std::min(fw / 1280.0f, fh / 720.0f);

  struct ProjectedTag {
    float sx = 0.0f;
    float sy = 0.0f;
    float x0 = 0.0f;
    float y0 = 0.0f;
    float pill_w = 0.0f;
    float pill_h = 0.0f;
    float rank_w = 0.0f;
    float tip_x = 0.0f;
    float dist = 0.0f;
    float alpha = 1.0f;
    const DrivatarHudTag* tag = nullptr;
  };
  std::vector<ProjectedTag> visible;
  visible.reserve(mo.drivatar_tags.size());
  const auto& vp = mo.view_proj;
  const auto& eye = mo.camera_eye;
  ui::TextStyle name_measure{};
  name_measure.font = ui::Font::kB;
  name_measure.size = 11.0f * sc;
  name_measure.keep_case = true;
  for (const auto& tag : mo.drivatar_tags) {
    if (tag.car_class != "RACE") continue;
    const float wx = tag.position[0];
    const float wy = tag.position[1] + 2.05f;
    const float wz = tag.position[2];
    const float dist =
        std::sqrt((wx - eye[0]) * (wx - eye[0]) + (wy - eye[1]) * (wy - eye[1]) + (wz - eye[2]) * (wz - eye[2]));
    if (dist < 6.0f || dist > 78.0f) continue;
    const float cx = vp[0] * wx + vp[4] * wy + vp[8] * wz + vp[12];
    const float cy = vp[1] * wx + vp[5] * wy + vp[9] * wz + vp[13];
    const float cz = vp[2] * wx + vp[6] * wy + vp[10] * wz + vp[14];
    const float cw = vp[3] * wx + vp[7] * wy + vp[11] * wz + vp[15];
    if (cw <= 0.1f) continue;
    const float ndc_x = cx / cw;
    const float ndc_y = cy / cw;
    const float ndc_z = cz / cw;
    if (!std::isfinite(ndc_x) || !std::isfinite(ndc_y) || ndc_z < 0.0f || ndc_z > 1.0f) continue;
    if (ndc_x < -0.98f || ndc_x > 0.98f || ndc_y < -0.95f || ndc_y > 0.95f) continue;
    const float sx = (ndc_x * 0.5f + 0.5f) * fw;
    const float sy = (ndc_y * 0.5f + 0.5f) * fh;
    const float alpha = (dist <= 52.0f) ? 1.0f : std::clamp((78.0f - dist) / 26.0f, 0.0f, 1.0f);
    if (alpha <= 0.05f) continue;
    const float rank_w = 18.0f * sc;
    const float name_w =
        std::max(34.0f * sc, ui::List::measure(ui4hud::compact_race_driver_name(tag.name), name_measure) + 12.0f * sc);
    const float pill_w = rank_w + name_w;
    const float pill_h = 19.0f * sc;
    const float x0 = std::clamp(sx - 0.5f * pill_w, 12.0f * sc, fw - pill_w - 12.0f * sc);
    const float y0 = sy - 6.0f * sc - pill_h;
    const float tip_x = std::clamp(sx, x0 + 6.0f * sc, x0 + pill_w - 6.0f * sc);
    visible.push_back(ProjectedTag{sx, sy, x0, y0, pill_w, pill_h, rank_w, tip_x, dist, alpha, &tag});
  }
  std::sort(visible.begin(), visible.end(),
            [](const ProjectedTag& a, const ProjectedTag& b) { return a.dist > b.dist; });
  for (int pass = 0; pass < 3; ++pass) {
    for (size_t i = 0; i < visible.size(); ++i) {
      for (size_t j = i + 1; j < visible.size(); ++j) {
        auto& a = visible[i];
        auto& b = visible[j];
        if (a.x0 >= b.x0 + b.pill_w + 4.0f * sc || b.x0 >= a.x0 + a.pill_w + 4.0f * sc) continue;
        const float min_dy = a.pill_h + 4.0f * sc;
        if (std::fabs(a.y0 - b.y0) < min_dy) a.y0 = std::max(14.0f * sc, b.y0 - min_dy);
      }
    }
  }

  for (const auto& pt : visible) {
    const auto& tag = *pt.tag;
    const uint8_t a_hi = uint8_t(std::clamp(pt.alpha * 246.0f, 0.0f, 255.0f));
    const uint8_t a_bg = uint8_t(std::clamp(pt.alpha * 212.0f, 0.0f, 255.0f));
    const std::string rank_s = std::to_string(std::max(1, tag.pi));
    ui::TextStyle rank_st{};
    rank_st.font = ui::Font::kE;
    rank_st.size = 11.5f * sc;
    rank_st.align = ui::Align::kCenter;
    rank_st.color = ui::rgba(18, 22, 28, a_hi);
    ui::TextStyle name_st = name_measure;
    name_st.color = ui::rgba(248, 250, 254, a_hi);

    const float y1 = pt.y0 + pt.pill_h;
    out_ui.shadow(pt.x0, pt.y0, pt.x0 + pt.pill_w, y1, ui::rgba(0, 0, 0, uint8_t(pt.alpha * 95.0f)), 1.5f * sc,
                  5.0f * sc);
    out_ui.rect(pt.x0, pt.y0, pt.x0 + pt.rank_w, y1, ui::rgba(246, 248, 252, a_hi), 1.5f * sc);
    out_ui.rect(pt.x0 + pt.rank_w, pt.y0, pt.x0 + pt.pill_w, y1, ui::rgba(26, 32, 42, a_bg), 1.5f * sc);
    out_ui.text(pt.x0 + 0.5f * pt.rank_w, pt.y0 + 3.5f * sc, rank_s, rank_st);
    out_ui.text(pt.x0 + pt.rank_w + 6.0f * sc, pt.y0 + 4.0f * sc, ui4hud::compact_race_driver_name(tag.name), name_st);
    out_ui.line(pt.tip_x - 3.5f * sc, y1, pt.tip_x, y1 + 4.5f * sc, 1.5f * sc, ui::rgba(230, 236, 244, a_hi));
    out_ui.line(pt.tip_x + 3.5f * sc, y1, pt.tip_x, y1 + 4.5f * sc, 1.5f * sc, ui::rgba(230, 236, 244, a_hi));
  }
}

void populate_fh2_hud_toasts(const HudModeOverlay& mo, Fh2RetailHudInput& hin) {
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

bool draw_fh2_native_driving_hud(const SessionHudParams& p, const Fh2RetailMenuContext* fh2_menu_ctx,
                                 ui::List& out_ui) {
  const HudModeOverlay& mo = *p.mode_overlay;
  Fh2RetailHudInput hin{};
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
    hin.current_lap_s = (fh2_menu_ctx && hin.lap == 1) ? fh2_menu_ctx->post_race_time_s : p.player_prog->current_lap_s;
    hin.last_lap_s = mo.last_lap_s;
    hin.best_lap_s = p.player_prog->best_lap_s;
    if (fh2_menu_ctx) hin.standings = fh2_menu_ctx->grid_rows;
  }
  hin.in_countdown = mo.in_countdown;
  hin.countdown_remaining_s = mo.countdown_remaining_s;
  hin.countdown_digit = mo.countdown_digit;
  populate_fh2_hud_toasts(mo, hin);
  const auto* boot = active_fh2_boot_flow_host();
  if (!boot || boot->video_settings().subtitles) hin.vo_subtitle = p.vo_subtitle;
  hin.show_mode_banner = mo.show_banner;
  hin.mode_banner_top_right = mo.banner_top_right;
  hin.mode_banner_title = mo.banner_title;
  hin.mode_banner_detail = mo.banner_detail;
  hin.activation_icon = mo.activation_icon;
  hin.show_mirror_bezel = mo.show_mirror;
  hin.has_view_proj = mo.has_view_proj;
  hin.view_proj = mo.view_proj;
  hin.camera_eye = mo.camera_eye;
  if (!hin.in_race) {
    hin.drivatars.reserve(mo.drivatar_tags.size());
    for (const auto& t : mo.drivatar_tags) {
      hin.drivatars.push_back(Fh2RetailNameTag{t.position, t.name, t.car_class, t.pi});
    }
  }
  hin.minimap_line = p.minimap_line;
  if (fh2_menu_ctx) {
    hin.loc = fh2_menu_ctx->loc;
    hin.vfs = fh2_menu_ctx->vfs;
    hin.lang = fh2_menu_ctx->lang;
    hin.nav_roads = fh2_menu_ctx->nav_roads;
    hin.gps_route = fh2_menu_ctx->gps_route;
    if (!hin.in_race) hin.minimap_pois = &fh2_menu_ctx->map_pois;
  }
  hin.minimap_cars.reserve(p.minimap_cars.size());
  for (const auto& mc : p.minimap_cars) {
    hin.minimap_cars.push_back(
        Fh2RetailMinimapCar{mc.world_x, mc.world_z, mc.heading_rad, mc.is_player, mc.color_rgba});
  }
  const drive::Vec3 vp = p.vehicle->position();
  hin.player_x = vp.x;
  hin.player_z = vp.z;
  hin.player_heading_rad = p.minimap_cars.empty() ? 0.0 : p.minimap_cars[0].heading_rad;

  if (!draw_fh2_retail_hud(out_ui, hin, p.fb_w, p.fb_h)) return false;
  const float fw = float(std::max<uint32_t>(1u, p.fb_w));
  const float fh = float(std::max<uint32_t>(1u, p.fb_h));
  const float sc = std::min(fw / 1280.0f, fh / 720.0f);
  if (hin.in_race) draw_fh2_race_rival_tags(p, out_ui);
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

TitleHudHooks make_fh2_hud_hooks(const Fh2RetailMenuContext* fh2_menu_ctx) {
  TitleHudHooks hooks{};
  hooks.try_draw_overlay_screen = [fh2_menu_ctx](MultiGameUiScreen screen, const SessionHudParams& p,
                                                 ui::List& out_ui) -> bool {
    if (!fh2_menu_ctx || !p.ui4_host || !p.renderer || !p.ui_bridge || !p.ui_vm) return false;
    return draw_fh2_retail_overlay_screen(screen, p.renderer, *p.ui_bridge, *p.ui4_host, *p.ui_vm, *fh2_menu_ctx,
                                          p.fb_w, p.fb_h, out_ui);
  };
  hooks.try_draw_native_hud = [fh2_menu_ctx](const SessionHudParams& p, ui::List& out_ui) -> bool {
    return draw_fh2_native_driving_hud(p, fh2_menu_ctx, out_ui);
  };
  return hooks;
}

}  // namespace carview
