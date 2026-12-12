#include "runtime/session_hud.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "drive/motorsport_sim.h"
#include "drive/vehicle.h"
#include "minimap_hud.h"
#include "race/race_director.h"
#include "race/racing_line_provider.h"
#include "renderer.h"
#include "runtime/session_post.h"

namespace carview {
namespace {

void draw_top_left_info_pills(const SessionHudParams& p, const HudModeOverlay& mo, float vw, float pad, float mirror_x0,
                              float right_reserve, uint32_t accent, float& out_pill_h, ui::List& out_ui) {
  char line1_raw[192];
  if (mo.show_mirror) {
    std::snprintf(line1_raw, sizeof(line1_raw), "%.*s | %.*s | %.*s", int(p.badge.size()), p.badge.data(),
                  int(p.car_media.size()), p.car_media.data(), int(p.track_label.size()), p.track_label.data());
  } else {
    std::snprintf(line1_raw, sizeof(line1_raw), "%.*s  -  %.*s  -  %.*s", int(p.badge.size()), p.badge.data(),
                  int(p.car_media.size()), p.car_media.data(), int(p.track_label.size()), p.track_label.data());
  }
  ui::TextStyle st1{};
  st1.font = ui::Font::kE;
  st1.size = 13.0f;
  st1.color = ui::rgba(246, 248, 252, 255);

  int grounded = 0;
  for (const auto& w : p.vehicle->wheels()) {
    if (w.contact) ++grounded;
  }
  char line2_raw[200];
  if (mo.show_mirror) {
    std::snprintf(line2_raw, sizeof(line2_raw), "%.*s | %.*s | WHEELS %d/4", int(p.gpu_label.size()),
                  p.gpu_label.data(), int(p.cam_label.size()), p.cam_label.data(), grounded);
  } else {
    std::snprintf(line2_raw, sizeof(line2_raw), "GPU: %.*s  -  CAM: %.*s  -  WHEELS %d/4", int(p.gpu_label.size()),
                  p.gpu_label.data(), int(p.cam_label.size()), p.cam_label.data(), grounded);
  }
  ui::TextStyle st2{};
  st2.font = ui::Font::kB;
  st2.size = 10.0f;
  st2.color = ui::rgba(162, 180, 202, 235);

  float max_pill_w = std::max(300.0f, vw - 2.0f * pad - right_reserve);
  if (mo.show_mirror) {
    max_pill_w = std::min(max_pill_w, std::max(280.0f, mirror_x0 - pad - 14.0f));
  } else if (mo.show_skill_chain) {
    max_pill_w = std::min(max_pill_w, std::max(280.0f, 0.5f * vw - 156.0f - pad));
  }
  const float inner_w = max_pill_w - 24.0f;
  while (st1.size > 8.6f && ui::List::measure(line1_raw, st1) > inner_w) st1.size -= 0.7f;
  while (st2.size > 7.6f && ui::List::measure(line2_raw, st2) > inner_w) st2.size -= 0.5f;
  const std::string line1 = fit_hud_text(line1_raw, st1, inner_w);
  const std::string line2 = fit_hud_text(line2_raw, st2, inner_w);
  const float needed_w = std::max(ui::List::measure(line1, st1), ui::List::measure(line2, st2)) + 28.0f;
  const float pill_w = std::clamp(needed_w, std::min(360.0f, max_pill_w), max_pill_w);
  out_pill_h = 46.0f;

  out_ui.shadow(pad, pad, pad + pill_w, pad + out_pill_h, ui::rgba(0, 0, 0, 120), 6.0f, 10.0f);
  out_ui.rect(pad, pad, pad + pill_w, pad + out_pill_h, ui::rgba(14, 18, 25, 218), 6.0f);
  out_ui.rect(pad, pad, pad + 5.0f, pad + out_pill_h, accent, 2.0f);
  out_ui.text(pad + 14.0f, pad + 8.0f + 0.5f * (13.0f - st1.size), line1, st1);
  out_ui.text(pad + 14.0f, pad + 26.5f + 0.5f * (10.0f - st2.size), line2, st2);

  if (!p.career_status.empty()) {
    float max_cw = std::min(740.0f, vw - 2.0f * pad - right_reserve);
    if (mo.show_mirror) {
      max_cw = std::min(max_cw, std::max(280.0f, mirror_x0 - pad - 14.0f));
    } else if (mo.show_skill_chain) {
      max_cw = std::min(max_cw, std::max(280.0f, 0.5f * vw - 156.0f - pad));
    }
    ui::TextStyle cst{};
    cst.font = ui::Font::kD;
    cst.size = 9.5f;
    cst.color = ui::rgba(226, 236, 248, 240);
    while (cst.size > 7.4f && ui::List::measure(p.career_status, cst) > max_cw - 20.0f) cst.size -= 0.4f;
    const std::string ctext = fit_hud_text(p.career_status, cst, max_cw - 20.0f);
    const float cw = std::clamp(ui::List::measure(ctext, cst) + 24.0f, std::min(260.0f, max_cw), max_cw);
    const float cy = pad + out_pill_h + 6.0f;
    out_ui.rect(pad, cy, pad + cw, cy + 24.0f, ui::rgba(14, 18, 25, 198), 5.0f);
    out_ui.rect(pad, cy, pad + 4.0f, cy + 24.0f, accent, 2.0f);
    out_ui.text(pad + 12.0f, cy + 5.5f + 0.5f * (9.5f - cst.size), ctext, cst);
  }
}

void draw_mirror_bezel(float x0, float y0, float x1, float y1, ui::List& out_ui) {
  out_ui.frame(x0 - 3.0f, y0 - 3.0f, x1 + 3.0f, y1 + 3.0f, ui::rgba(14, 18, 24, 235), 4.0f, 6.0f);
  out_ui.frame(x0 - 1.0f, y0 - 1.0f, x1 + 1.0f, y1 + 1.0f, ui::rgba(182, 194, 210, 210), 1.5f, 4.0f);
  const float tag_w = 72.0f;
  const float tag_x = 0.5f * (x0 + x1 - tag_w);
  const float tag_y = y1 - 2.0f;
  out_ui.rect(tag_x, tag_y, tag_x + tag_w, tag_y + 14.0f, ui::rgba(14, 18, 24, 224), 3.0f);
  ui::TextStyle mst{};
  mst.font = ui::Font::kB;
  mst.size = 8.0f;
  mst.color = ui::rgba(196, 210, 226, 230);
  mst.align = ui::Align::kCenter;
  out_ui.text(0.5f * (x0 + x1), tag_y + 3.0f, "MIRROR", mst);
}

void draw_race_standings_pill(const SessionHudParams& p, float vw, float pad, uint32_t accent, ui::List& out_ui) {
  if (!p.player_prog || p.total_cars <= 1u) return;
  const float rw = 224.0f;
  const float rh = 46.0f;
  const float rx = vw - pad - rw;
  out_ui.shadow(rx, pad, rx + rw, pad + rh, ui::rgba(0, 0, 0, 120), 6.0f, 10.0f);
  out_ui.rect(rx, pad, rx + rw, pad + rh, ui::rgba(14, 18, 25, 218), 6.0f);
  out_ui.rect(rx + rw - 5.0f, pad, rx + rw, pad + rh, accent, 2.0f);
  char pbuf[64];
  if (p.minimap_line && !p.minimap_line->is_closed_circuit()) {
    std::snprintf(pbuf, sizeof(pbuf), "POS %u/%zu  SPRINT", p.player_prog->position, p.total_cars);
  } else {
    std::snprintf(pbuf, sizeof(pbuf), "POS %u/%zu  LAP %u/3", p.player_prog->position, p.total_cars,
                  p.player_prog->lap);
  }
  ui::TextStyle pst{};
  pst.font = ui::Font::kE;
  pst.size = 13.0f;
  pst.color = ui::rgba(250, 250, 252, 255);
  out_ui.text(rx + 12.0f, pad + 8.0f, pbuf, pst);

  char tbuf[64];
  std::snprintf(tbuf, sizeof(tbuf), "TIME %.2FS%s", p.player_prog->current_lap_s,
                p.player_prog->dirty_lap ? " [!]" : "");
  ui::TextStyle tst{};
  tst.font = ui::Font::kD;
  tst.size = 10.0f;
  tst.color = p.player_prog->dirty_lap ? ui::rgba(248, 178, 36, 245) : ui::rgba(130, 216, 152, 240);
  out_ui.text(rx + 12.0f, pad + 27.0f, tbuf, tst);
}

float draw_mode_banner_box(const HudModeOverlay& mo, float vw, float pad, float forced_y, float max_bw, uint32_t accent,
                           ui::List& out_ui) {
  ui::TextStyle btitle{};
  btitle.font = ui::Font::kE;
  btitle.size = mo.banner_top_right ? 11.0f : 13.0f;
  btitle.color = ui::rgba(252, 253, 255, 255);
  ui::TextStyle bdet{};
  bdet.font = ui::Font::kB;
  bdet.size = mo.banner_top_right ? 8.8f : 9.8f;
  bdet.color = ui::rgba(186, 204, 224, 242);

  while (btitle.size > 8.6f && ui::List::measure(mo.banner_title, btitle) > max_bw - 32.0f) btitle.size -= 0.5f;
  while (bdet.size > 7.4f && ui::List::measure(mo.banner_detail, bdet) > max_bw - 32.0f) bdet.size -= 0.4f;
  const std::string bt_str = fit_hud_text(mo.banner_title, btitle, max_bw - 32.0f);
  const std::string bd_str = fit_hud_text(mo.banner_detail, bdet, max_bw - 32.0f);
  const float text_w = std::max(ui::List::measure(bt_str, btitle), ui::List::measure(bd_str, bdet));
  const float bw = std::clamp(text_w + 34.0f, mo.banner_top_right ? 310.0f : 380.0f, max_bw);
  const float bh = (mo.banner_progress >= 0.0f) ? 58.0f : 46.0f;
  const float bx = mo.banner_top_right ? (vw - pad - bw) : (0.5f * (vw - bw));
  const uint32_t bacc = mo.banner_accent ? mo.banner_accent : accent;

  out_ui.shadow(bx, forced_y, bx + bw, forced_y + bh, ui::rgba(0, 0, 0, 145), 7.0f, 12.0f);
  out_ui.rect(bx, forced_y, bx + bw, forced_y + bh, ui::rgba(12, 16, 24, 228), 7.0f);
  if (mo.banner_top_right) {
    out_ui.rect(bx + bw - 5.0f, forced_y, bx + bw, forced_y + bh, bacc, 3.0f);
  } else {
    out_ui.rect(bx, forced_y, bx + 6.0f, forced_y + bh, bacc, 3.0f);
  }
  const float tx = bx + (mo.banner_top_right ? 12.0f : 16.0f);
  out_ui.text(tx, forced_y + 8.0f, bt_str, btitle);
  out_ui.text(tx, forced_y + 25.0f, bd_str, bdet);
  if (mo.banner_progress >= 0.0f) {
    const float p01 = std::clamp(mo.banner_progress, 0.0f, 1.0f);
    const float px1 = bx + bw - 14.0f;
    out_ui.rect(tx, forced_y + 43.0f, px1, forced_y + 50.0f, ui::rgba(46, 56, 72, 220), 3.0f);
    out_ui.rect(tx, forced_y + 43.0f, tx + (px1 - tx) * p01, forced_y + 50.0f, bacc, 3.0f);
  }
  return forced_y + bh;
}

void draw_gauge_and_assists(const SessionHudParams& p, const HudModeOverlay& mo, const TitleHudHooks& hooks, float vw,
                            float vh, float pad, float ui_scale, uint32_t accent, ui::List& out_ui) {
  if (mo.is_showroom) return;
  shift::ui::DigitalGaugeTelemetry tel{};
  tel.rpm = float(p.vehicle->rpm());
  tel.redline_rpm = float(p.vehicle->params().redline_rpm);
  tel.speed_kmh = float(std::fabs(p.vehicle->speed()) * 3.6);
  tel.metric_units = p.metric_units;
  tel.gear = p.vehicle->gear();
  tel.fuel_norm = float(p.consumables->fuel_fraction());
  tel.lap = p.player_prog ? int(p.player_prog->lap) : 1;
  tel.total_laps = int(p.total_laps);
  tel.lap_time_s = float(p.vehicle->time());

  const bool used_title_tach = hooks.try_draw_native_tachometer && hooks.try_draw_native_tachometer(p, tel, out_ui);
  const float gw = std::clamp(vw * 0.24f, 196.0f, 256.0f);
  const float gh = gw * 0.5f;
  if (!used_title_tach && p.gauge_host && p.renderer && p.ui_bridge) {
    const size_t gauge_start_idx = out_ui.items().size();
    p.gauge_host->append_hud_widget(p.renderer, *p.ui_bridge, tel, vw - pad - gw, vh - pad - gh, gw, gh, out_ui);
    out_ui.scale_from(gauge_start_idx, ui_scale);
  }

  if (!mo.assist_badge.empty()) {
    const size_t assist_start_idx = out_ui.items().size();
    ui::TextStyle ast{};
    ast.font = ui::Font::kD;
    ast.size = 9.0f;
    ast.color = ui::rgba(220, 236, 250, 240);
    const float aw = std::clamp(std::max(gw, ui::List::measure(mo.assist_badge, ast) + 24.0f), gw, vw * 0.45f);
    const float ah = 22.0f;
    const float ax = vw - pad - aw;
    const float ay = vh - pad - (used_title_tach ? 228.0f : gh) - ah - 6.0f;
    out_ui.rect(ax, ay, ax + aw, ay + ah, ui::rgba(14, 18, 25, 212), 4.0f);
    out_ui.rect(ax + aw - 4.0f, ay, ax + aw, ay + ah, accent, 2.0f);
    out_ui.text(ax + 10.0f, ay + 5.5f, mo.assist_badge, ast);
    out_ui.scale_from(assist_start_idx, ui_scale);
  }
}

}  // namespace

void build_session_hud(const SessionHudParams& p, const TitleHudHooks& hooks, ui::List& out_ui,
                       bool* out_title_hud_drawn) {
  out_ui.clear();
  if (out_title_hud_drawn) *out_title_hud_drawn = false;
  if (!p.mode_overlay || !p.vehicle || !p.consumables || p.mode_overlay->hide_all_hud) return;

  const HudModeOverlay& mo = *p.mode_overlay;
  const MultiGameUiScreen active_screen = p.ui4_host ? p.ui4_host->active_screen() : MultiGameUiScreen::kHud;
  const bool fullscreen_overlay = is_fullscreen_overlay_screen(active_screen);

  if (active_screen != MultiGameUiScreen::kHud) {
    if (hooks.try_draw_overlay_screen && hooks.try_draw_overlay_screen(active_screen, p, out_ui)) return;
    if (p.ui4_host && p.renderer && p.ui_bridge && p.ui_vm) {
      bool ui4_rendered =
          p.ui4_host->render_active(p.renderer, *p.ui_bridge, *p.ui_vm, p.dt_seconds, p.fb_w, p.fb_h, out_ui);
      if (!ui4_rendered && hooks.try_draw_overlay_fallback) {
        ui4_rendered = hooks.try_draw_overlay_fallback(active_screen, p, out_ui);
      }
      if (ui4_rendered || fullscreen_overlay) return;
    }
    if (fullscreen_overlay) return;
  }

  if (!mo.is_showroom && active_screen == MultiGameUiScreen::kHud && hooks.try_draw_native_hud &&
      hooks.try_draw_native_hud(p, out_ui)) {
    if (out_title_hud_drawn) *out_title_hud_drawn = true;
    return;
  }
  if (mo.is_showroom && p.suppress_showroom_dev_hud) return;

  const uint32_t accent = p.accent_rgba;
  const float ui_scale = std::clamp(float(p.fb_h) / 720.0f, 1.0f, 3.0f);
  const float vw = float(p.fb_w) / ui_scale;
  const float vh = float(p.fb_h) / ui_scale;
  const float pad = 14.0f;
  const size_t hud_start_idx = out_ui.items().size();

  if (hooks.draw_world_tags && !mo.is_showroom && active_screen == MultiGameUiScreen::kHud) {
    hooks.draw_world_tags(p, vw, vh, out_ui);
  }

  float mirror_x0 = 0.0f, mirror_y0 = 0.0f, mirror_x1 = 0.0f, mirror_y1 = 0.0f;
  std::array<float, 4> mirror_ndc{};
  if (mo.show_mirror) compute_mirror_layout(p.fb_w, p.fb_h, mirror_x0, mirror_y0, mirror_x1, mirror_y1, mirror_ndc);

  const float right_reserve = (mo.show_banner && mo.banner_top_right)
                                  ? std::min(448.0f, vw * 0.36f + 16.0f)
                                  : ((p.player_prog && p.total_cars > 1u) ? 236.0f : 0.0f);
  float pill_h = 46.0f;
  draw_top_left_info_pills(p, mo, vw, pad, mirror_x0, right_reserve, accent, pill_h, out_ui);
  if (mo.show_mirror) draw_mirror_bezel(mirror_x0, mirror_y0, mirror_x1, mirror_y1, out_ui);

  const float audio_bar_h = p.radio_label.empty() ? 0.0f : 28.0f;
  if (!p.radio_label.empty()) {
    const std::string full_radio = std::string("AUDIO: ") + std::string(p.radio_label);
    ui::TextStyle rst{};
    rst.font = ui::Font::kB;
    rst.size = 10.5f;
    rst.color = ui::rgba(220, 230, 244, 240);
    const float rw = std::clamp(ui::List::measure(full_radio, rst) + 26.0f, 260.0f, vw * 0.56f);
    const float ry = vh - pad - audio_bar_h;
    out_ui.rect(pad, ry, pad + rw, ry + audio_bar_h, ui::rgba(14, 18, 25, 200), 5.0f);
    out_ui.rect(pad, ry, pad + 4.0f, ry + audio_bar_h, accent, 2.0f);
    out_ui.text(pad + 12.0f, ry + 7.0f, full_radio, rst);
  }
  if (!p.vo_subtitle.empty()) {
    const float sw = std::min(680.0f, vw - 40.0f);
    const float sx = 0.5f * (vw - sw);
    const float sy = vh - 82.0f;
    out_ui.rect(sx, sy, sx + sw, sy + 30.0f, ui::rgba(8, 10, 14, 210), 6.0f);
    ui::TextStyle vst{};
    vst.font = ui::Font::kB;
    vst.size = 12.0f;
    vst.color = ui::rgba(250, 245, 224, 255);
    out_ui.text(sx + 14.0f, sy + 7.0f, std::string(p.vo_subtitle), vst);
  }

  draw_race_standings_pill(p, vw, pad, accent, out_ui);

  if (p.minimap_line && p.minimap_line->lap_length_m() > 10.0) {
    const float mw = std::clamp(vw * 0.16f, 132.0f, 168.0f);
    const float my = pad + pill_h + (p.career_status.empty() ? 10.0f : 38.0f);
    draw_circuit_minimap(*p.minimap_line, p.minimap_cars, p.track_label, pad, my, mw, mw * 0.85f, out_ui);
  }
  if (p.tel_page != TelemetryPage::kOff) {
    const float tw = std::clamp(vw * 0.30f, 236.0f, 290.0f);
    const float th = 164.0f;
    const float ty = vh - pad - (audio_bar_h > 0.0f ? (audio_bar_h + 8.0f) : 0.0f) - th;
    draw_motorsport_telemetry_hud(p.tel_page, *p.vehicle, *p.consumables, pad, ty, tw, th, out_ui);
  }
  if (mo.show_banner && mo.banner_top_right) {
    const float tr_y = (p.player_prog && p.total_cars > 1u) ? (pad + 54.0f) : pad;
    (void)draw_mode_banner_box(mo, vw, pad, tr_y, std::min(430.0f, vw * 0.35f), accent, out_ui);
  }

  float next_toast_y = mo.show_mirror ? (mirror_y1 + 18.0f) : (pad + 64.0f);
  if (hooks.draw_title_toasts) hooks.draw_title_toasts(p, vw, vh, next_toast_y, out_ui);

  if (mo.show_banner && !mo.banner_top_right) {
    const float center_y = std::max(next_toast_y, pad + 84.0f);
    const float center_max_bw = std::min(
        720.0f, vw - 2.0f * pad - ((p.minimap_line && p.minimap_line->lap_length_m() > 10.0) ? 380.0f : 40.0f));
    (void)draw_mode_banner_box(mo, vw, pad, center_y, std::max(380.0f, center_max_bw), accent, out_ui);
  }

  out_ui.scale_from(hud_start_idx, ui_scale);
  draw_gauge_and_assists(p, mo, hooks, vw, vh, pad, ui_scale, accent, out_ui);
}

}  // namespace carview
