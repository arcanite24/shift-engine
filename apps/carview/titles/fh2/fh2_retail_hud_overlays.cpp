#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "game_hud.h"
#include "hud_scene.h"
#include "runtime/driving_hud_state.h"
#include "scene_screen.h"
#include "screens/map/driving_minimap.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui/driving_hud_widgets.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_map_hud_widgets.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::iends_with_ascii;
using namespace fh2ui;
namespace fh2ui {
// --- 947_HUD Notifications (Priority Queue: Speed Trap > Barn/Board > Skill Banked > Fast Travel > Radio) ---

std::string_view station_logo(std::string_view station) {
  if (shift::core::iequals_ascii(station, "Horizon Pulse")) return "Hud/Radio/RS_Pulse";
  if (shift::core::iequals_ascii(station, "Horizon Bass Arena")) return "Hud/Radio/RS_BassArena";
  return {};
}

bool draw_fh2_speed_camera_native(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  SceneScreen sc(kHudScene);
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  const int root = sc.node("SpeedCamera");
  const int group = child(sd, root, "SpeedGroup");
  if (root < 0 || group < 0) return false;

  const double val = in.metric_units ? in.speed_trap_kmh : (in.speed_trap_kmh * 0.62137119);
  char sbuf[32];
  std::snprintf(sbuf, sizeof(sbuf), "%.1f", val);
  const std::string unit_s = in.metric_units ? loc_upper(in.loc, "Activities", "IDS_KmPerHour", "KM/H")
                                             : loc_upper(in.loc, "Activities", "IDS_Mph", "MPH");
  const std::string title_s = in.speed_trap_name.empty()
                                  ? loc_upper(in.loc, "Activities", "IDS_Description_SpeedCamera", "SPEED TRAP")
                                  : upper_utf8(in.speed_trap_name);
  const std::string new_pb_s = loc_upper(in.loc, "Activities", "IDS_NewPB", "NEW PB!");

  sc.bindings().fit_text = false;
  sc.show(root, 1.0f);
  sc.show(group, 1.0f);
  if (const int title = child(sd, group, "Title"); title >= 0) {
    show_subtree_raised(sc, title, 1.0f);
    sc.text(child(sd, title, "Text"), title_s);
  }
  if (const int speed = child(sd, group, "Speed"); speed >= 0) {
    show_subtree_raised(sc, speed, 1.0f);
    sc.text(child(sd, speed, "speed"), sbuf);
    sc.text(child(sd, speed, "mph"), unit_s);
  }
  sc.hide(child(sd, group, "SpeedPB"));
  if (const int icon = child(sd, group, "PBIcon"); icon >= 0) {
    if (in.speed_trap_pb) {
      show_subtree_raised(sc, icon, 1.0f);
      sc.text(child(sd, icon, "NEW_PB"), new_pb_s);
    } else {
      sc.hide(icon);
    }
  }
  sc.hide(child(sd, root, "CompLines"));
  sc.hide(child(sd, root, "Summary"));
  sc.hide(child(sd, root, "LeaderboardText"));
  return sc.draw(l, hud_frame(HudAnchor::kBottom, fw, fh, sc_val), root) > 0;
}

void draw_fh2_notification(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  // Speed trap camera flash border (independent of notification card so it flashes crisply on pass).
  if (in.speed_trap_flash_alpha > 0.01f) {
    const float fa = std::clamp(in.speed_trap_flash_alpha, 0.0f, 1.0f);
    const float edge = 28.0f * sc_val;
    const uint32_t flash_hi = ui::rgba(255, 255, 255, uint8_t(210.0f * fa));
    const uint32_t flash_lo = ui::rgba(255, 255, 255, 0);
    l.fullscreen_band(0.0f, 0.0f, fw, edge, flash_hi, flash_lo);
    l.fullscreen_band(0.0f, fh - edge, fw, fh, flash_lo, flash_hi);
    l.frame(0.0f, 0.0f, fw, fh, ui::rgba(255, 255, 255, uint8_t(235.0f * fa)), 6.0f * sc_val);
  }

  // Priority queue: Speed Trap > Barn/Board > Skill Banked > Fast Travel > Radio Toast.
  std::string title, detail;
  const char* icon_pick = "MiscIcon";
  float card_alpha = 1.0f;
  uint32_t bg_tint = 0u;

  if (in.show_speed_trap) {
    if (draw_fh2_speed_camera_native(l, in, fw, fh, sc_val)) return;
    char spd[80];
    const double val = in.metric_units ? in.speed_trap_kmh : (in.speed_trap_kmh * 0.62137119);
    const std::string unit_s = in.metric_units ? loc_upper(in.loc, "Activities", "IDS_KmPerHour", "KM/H")
                                               : loc_upper(in.loc, "Activities", "IDS_Mph", "MPH");
    const std::string pb_s = in.speed_trap_pb ? ("  " + loc_upper(in.loc, "Activities", "IDS_NewPB", "NEW PB!")) : "";
    std::snprintf(spd, sizeof(spd), "%.1f %s%s", val, unit_s.c_str(), pb_s.c_str());
    title = in.speed_trap_name.empty() ? loc_upper(in.loc, "Activities", "IDS_Description_SpeedCamera", "SPEED TRAP")
                                       : upper_utf8(in.speed_trap_name);
    detail = spd;
    icon_pick = "SponsorIcon";
  } else if (in.show_notification && !in.notify_title.empty()) {
    title = in.notify_title;
    detail = in.notify_detail;
    icon_pick = in.notify_is_barn ? "Icon_Barnfind" : (in.notify_is_board ? "Icon_CrashBoard" : "MiscIcon");
  } else if (in.show_skill_banked && !in.skill_banked_title.empty()) {
    title = in.skill_banked_title;
    detail = in.skill_banked_detail;
    card_alpha = std::clamp(in.skill_banked_alpha > 0.0f ? in.skill_banked_alpha : 1.0f, 0.0f, 1.0f);
    bg_tint = ui::rgba(56, 40, 10, 255);
    icon_pick = "MiscIcon";
  } else if (in.show_fast_travel && !in.fast_travel_title.empty()) {
    title = in.fast_travel_title;
    detail = in.fast_travel_detail;
    card_alpha = std::clamp(in.fast_travel_alpha > 0.0f ? in.fast_travel_alpha : 1.0f, 0.0f, 1.0f);
    icon_pick = "MiscIcon";
  } else if (in.radio && in.radio_toast_alpha > 0.0f) {
    const auto& radio = *in.radio;
    const std::string label =
        radio.off ? loc_upper(in.loc, "InGame", "IDS_RadioOff", "RADIO OFF") : upper_utf8(radio.station);
    const std::string_view track = radio.track.empty() ? label : radio.track;
    if (render_radio_hud(l,
                         {track, radio.artist, station_logo(radio.station), radio.off, in.radio_toast_alpha,
                          ui::rgba(246, 134, 18, 248)},
                         fw, fh))
      return;
    title = label;
    detail = radio.track;
    card_alpha = in.radio_toast_alpha;
    icon_pick = "MiscIcon";
  } else {
    return;
  }

  if (card_alpha <= 0.01f) return;

  SceneScreen sc(kHudScene);
  if (!sc.ok()) return;
  const SceneDraw& sd = sc.scene();
  const int root = sc.node("CombinedNotification");
  if (root < 0) return;
  const int dt = child_path(sd, root, "State/DoubleTape");
  if (dt < 0) return;

  sc.bindings().opacity = card_alpha;
  sc.show(root, 1.0f);
  sc.show(dt, 1.0f);
  sc.hide(child(sd, dt, "RankIcon"));
  sc.hide(child(sd, dt, "Credits"));
  sc.hide(child(sd, dt, "TEXT3"));
  if (const int icons = child(sd, dt, "Icons"); icons >= 0) {
    for (int c : sd.children_of(icons)) sc.hide(c);
    sc.show(child(sd, icons, icon_pick), 1.0f);
  }
  sc.show(child(sd, dt, "TEXT2"), 1.0f);
  sc.text(child(sd, dt, "TEXT2"), title);
  sc.show(child(sd, dt, "TEXT1"), 1.0f);
  sc.text(child(sd, dt, "TEXT1"), detail);
  if (const int bg = child(sd, dt, "Speed_cam_bg"); bg >= 0) {
    sc.show(bg, 0.85f);
    if (bg_tint != 0u) sc.at(bg).tint = bg_tint;
    sc.at(bg).visible_width = 420.0f;
  }
  sc.draw(l, hud_frame(HudAnchor::kBottom, fw, fh, sc_val), root);
}

// --- 947_HUD Native Overlays: VO Subtitle (HUDInstruction), Mode Banner (Central_Notification), Mirror (I_HUD_Mirror) ---

void draw_fh2_vo_subtitle(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  if (in.vo_subtitle.empty()) return;
  ui4hud::HudInstructionSpec spec{};
  spec.text = in.vo_subtitle;
  spec.show_info_icon = false;
  spec.bottom_subtitle = true;
  spec.max_width = 760.0f;
  spec.anchor = HudAnchor::kBottom;
  (void)ui4hud::render_hud_instruction(l, spec, fw, fh, sc_val);
}

void draw_fh2_mode_banner(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  if (!in.show_mode_banner || in.mode_banner_title.empty()) return;
  if (!in.activation_icon.empty()) {
    const ui4hud::HudActivationPromptSpec prompt{
        .event_name = in.mode_banner_title, .action_text = "Enter Event", .icon_name = std::string(in.activation_icon)};
    if (ui4hud::render_hud_activation_prompt(l, prompt, fw, fh, sc_val)) return;
  }
  SceneScreen sc(kHudScene);
  if (!sc.ok()) return;
  const SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;
  // Use compact dark-backed 947_HUD CombinedNotification/State/DoubleTape (not giant Central_Notification).
  const int root = sc.node("CombinedNotification");
  const int dt = child_path(sd, root, "State/DoubleTape");
  if (root < 0 || dt < 0) return;
  sc.show(root, 1.0f);
  ui4kit::show_subtree_raised(sc, dt, 1.0f);
  sc.hide(child(sd, dt, "RankIcon"));
  sc.hide(child(sd, dt, "Credits"));
  sc.hide(child(sd, dt, "TEXT3"));
  sc.text(child(sd, dt, "TEXT2"), in.mode_banner_title);
  sc.text(child(sd, dt, "TEXT1"), in.mode_banner_detail);
  (void)sc.draw(l, hud_frame(in.mode_banner_top_right ? HudAnchor::kTopRight : HudAnchor::kTop, fw, fh, sc_val), root);
}

void draw_fh2_mirror_bezel(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  if (!in.show_mirror_bezel) return;
  SceneScreen sc(kHudScene);
  if (!sc.ok()) return;
  const int mir = sc.node("I_HUD_Mirror");
  if (mir < 0) return;
  sc.bindings().fit_text = false;
  ui4kit::show_subtree_raised(sc, mir, 1.0f);
  // Hide the opaque interior quad so the live 3D rearview mirror texture shines through the native bezel.
  if (const int inner = sc.scene().find("Mirror", mir); inner >= 0) sc.hide(inner);
  (void)sc.draw(l, hud_frame(HudAnchor::kTop, fw, fh, sc_val), mir);
}

void draw_fh2_retail_minimap(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  const float rad = 104.0f * sc_val;
  const float cx = 179.0f * sc_val;
  const float cy = 537.0f * sc_val;
  constexpr uint32_t kSize = Fh2RetailUiBridge::kMinimapSize;
  const DrivingMinimapProjection projection(in.player_x, in.player_z, in.player_heading_rad,
                                            in.in_race ? 160.0 : 155.0);

  const auto bridge = active_bridge();
  if (bridge) {
    ensure_map_profiles_loaded(*bridge, in.vfs);
    ensure_map_icon_sheets_loaded(*bridge, in.vfs, in.lang);
  }
  const auto& profile = bridge ? bridge->mini_profile : default_minimap_profile();
  std::vector<uint8_t> local_buf;
  auto& buf = bridge ? bridge->minimap_rgba : local_buf;
  std::span<const race::AiLinePoint> track;
  if (in.minimap_line && in.minimap_line->lap_length_m() > 10.0) track = in.minimap_line->ai_line().points;
  raster_driving_minimap(buf, kSize, projection, in.nav_roads, track, in.gps_route, profile);

  std::array<float, 4> uv{};
  if (ui::atlas_update("fh2.hud.minimap", kSize, kSize, buf, uv))
    l.image(cx - rad, cy - rad, cx + rad, cy + rad, uv, ui::rgba(255, 255, 255, 255));

  const bool has_icons = bridge && bridge->has_icon_sheet_small;
  if (has_icons && in.minimap_pois) {
    for (const auto& poi : *in.minimap_pois) {
      if ((poi.kind == 3u || poi.kind == 4u) && poi.completed) continue;
      ResolvedMapActivityIcon resolved{};
      const MapActivityIconQuery q{poi.kind, poi.activity_type, static_cast<MapCareerEventStyle>(poi.career_style),
                                   poi.completed, poi.attempted};
      if (!resolve_map_activity_icon(profile, q, resolved)) continue;
      const auto p = projection.project(poi.x, poi.z);
      if (std::hypot(p.x, p.y) > 0.85f) continue;
      const auto [x, y] = projection.to_radar(p, cx, cy, rad);
      draw_resolved_map_icon(l, x, y, 0.58f * sc_val * std::clamp(p.scale, 0.55f, 1.0f), bridge->icon_sheet_small_uv,
                             resolved, false);
    }
  }
  const auto ai = profile.icon_cells.find("ai");
  const auto ai_cell = ai != profile.icon_cells.end() ? ai->second : std::pair{5, 3};
  for (const auto& car : in.minimap_cars) {
    if (car.is_player) continue;
    const auto p = projection.project(car.x, car.z);
    if (std::hypot(p.x, p.y) > 0.92f) continue;
    const auto [x, y] = projection.to_radar(p, cx, cy, rad);
    const float r = 7.5f * sc_val;
    if (has_icons) {
      l.image(x - r, y - r, x + r, y + r, map_icon_cell_uv(bridge->icon_sheet_small_uv, ai_cell.first, ai_cell.second),
              ui::rgba(255, 255, 255, 245));
    } else {
      l.circle(x, y, 4.2f * sc_val, ui::rgba(10, 12, 16, 220));
      l.circle(x, y, 3.0f * sc_val, ui::rgba(255, 255, 255, 240));
    }
  }

  const auto& icon = profile.endpoint;
  if (has_icons && icon.valid() && in.gps_route.size() >= 2) {
    const auto& destination = in.gps_route.back();
    auto p = projection.project(destination[0], destination[1]);
    const float distance = std::hypot(p.x, p.y);
    if (distance > 0.82f) {
      p.x *= 0.82f / distance;
      p.y *= 0.82f / distance;
    }
    const auto [x, y] = projection.to_radar(p, cx, cy, rad);
    const float r = icon.size * 0.31f * sc_val * std::clamp(p.scale, 0.50f, 1.0f);
    const auto c = icon.color;
    l.image(x - r, y - r, x + r, y + r, map_icon_cell_uv(bridge->icon_sheet_small_uv, icon.cell_x, icon.cell_y),
            ui::rgba(c.r, c.g, c.b, c.a));
  }
  if (in.gps_route.size() >= 2u) {
    double route_m = 0.0;
    for (size_t i = 1u; i < in.gps_route.size(); ++i)
      route_m += std::hypot(in.gps_route[i][0] - in.gps_route[i - 1u][0], in.gps_route[i][1] - in.gps_route[i - 1u][1]);
    ui4hud::draw_minimap_gps_distance_pin(l, cx, cy, rad, sc_val, route_m, in.metric_units);
  }
  draw_fh2_hud_minimap_overlays(l, in, cx, cy, rad, projection, fw, fh, sc_val);
}

}  // namespace fh2ui

bool draw_fh2_retail_hud(ui::List& out_ui, const Fh2RetailHudInput& in, uint32_t fb_w, uint32_t fb_h) {
  if (carview::ui_scene(std::string(kHudScene)) == nullptr) return false;
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  const float sc = std::min(fw / 1280.0f, fh / 720.0f);
  if (!draw_fh2_gauge_analog(out_ui, in, hud_frame(HudAnchor::kBottomRight, fw, fh, sc))) return false;

  // 1. Real 3D-to-2D Drivatar overhead nameplates.
  if (in.has_view_proj && !in.drivatars.empty()) {
    std::vector<carview::NameTagHud> tags;
    tags.reserve(in.drivatars.size());
    const auto& vp = in.view_proj;
    const auto& eye = in.camera_eye;
    for (const auto& tag : in.drivatars) {
      const float wx = tag.position[0], wy = tag.position[1] + 2.15f, wz = tag.position[2];
      const float dist =
          std::sqrt((wx - eye[0]) * (wx - eye[0]) + (wy - eye[1]) * (wy - eye[1]) + (wz - eye[2]) * (wz - eye[2]));
      const float min_d = in.in_race ? 4.0f : 10.0f;
      if (dist < min_d || dist > 140.0f) continue;
      const float cx = vp[0] * wx + vp[4] * wy + vp[8] * wz + vp[12];
      const float cy = vp[1] * wx + vp[5] * wy + vp[9] * wz + vp[13];
      const float cz = vp[2] * wx + vp[6] * wy + vp[10] * wz + vp[14];
      const float cw = vp[3] * wx + vp[7] * wy + vp[11] * wz + vp[15];
      if (cw <= 0.1f) continue;
      const float ndc_x = cx / cw, ndc_y = cy / cw, ndc_z = cz / cw;
      if (!std::isfinite(ndc_x) || !std::isfinite(ndc_y) || ndc_z < 0.0f || ndc_z > 1.0f) continue;
      if (ndc_x < -1.0f || ndc_x > 1.0f || ndc_y < -1.0f || ndc_y > 1.0f) continue;
      carview::NameTagHud nt{};
      nt.screen_x = (ndc_x * 0.5f + 0.5f) * fw;
      nt.screen_y = (ndc_y * 0.5f + 0.5f) * fh;
      nt.name = in.in_race ? std::string(ui4hud::compact_race_driver_name(tag.name)) : tag.name;
      nt.distance_m = dist;
      nt.car_class = tag.car_class;
      nt.pi = tag.pi;
      nt.race_rank = (in.in_race && tag.car_class == "RACE") ? std::max(1, tag.pi) : 0;
      tags.push_back(std::move(nt));
    }
    if (!tags.empty()) {
      carview::render_world_labels_and_nameplates(out_ui, tags, nullptr, in.in_race, fw, fh, in.metric_units);
    }
  }

  // 3. Real 947_HUD Race Blocks.
  if (in.in_race) {
    (void)draw_fh2_race_blocks(out_ui, in, fw, fh, sc);
  }

  // 4. Real 947_HUD Countdown (I_321_Go).
  if (in.in_countdown) {
    carview::RaceHud rh{};
    rh.phase = carview::RaceHud::kCountdown;
    rh.clock = -in.countdown_remaining_s;
    rh.digit = in.countdown_digit;
    (void)carview::draw_hud_countdown(out_ui, rh, fw, fh, sc);
  }

  // 5. Real 947_HUD Skill Chain (DrivingSkill + timer bar + 2X Skill Song gold state).
  draw_fh2_skill_chain(out_ui, in, fw, fh, sc);

  // 6. Real 947_HUD Priority Notification Queue & Speed Trap Flash.
  draw_fh2_notification(out_ui, in, fw, fh, sc);

  // 7. Heading-Up Circular Radar Minimap (3x5 tiles + nav_roads + GPS + spline + compass).
  draw_fh2_retail_minimap(out_ui, in, fw, fh, sc);

  // 8. Extended Anthem Overlays: Mode Banner, Rearview Mirror Bezel, VO Subtitle.
  draw_fh2_mode_banner(out_ui, in, fw, fh, sc);
  draw_fh2_mirror_bezel(out_ui, in, fw, fh, sc);
  draw_fh2_vo_subtitle(out_ui, in, fw, fh, sc);

  return true;
}

}  // namespace carview
