#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "game_hud.h"
#include "hud_scene.h"
#include "scene_screen.h"
#include "scene_timeline.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "traffic/roads.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;
using namespace fh2ui;
namespace fh2ui {
// --- 947_HUD Notifications (Priority Queue: Speed Trap > Barn/Board > Skill Banked > Fast Travel > Radio) ---

bool draw_fh2_radio_toast_scene(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  const float alpha = std::clamp(in.radio_toast_alpha > 0.0f ? in.radio_toast_alpha : 1.0f, 0.0f, 1.0f);
  if (alpha <= 0.01f) return false;
  SceneScreen sc("H_RADIO_ONLY");
  const int rs = sc.ok() ? sc.node("RadioStation") : -1;
  if (!sc.ok() || rs < 0) return false;
  const SceneDraw& sd = sc.scene();
  const SceneFrame f = SceneScreen::frame(fw, fh);
  sc.bindings().fit_text = false;
  sc.bindings().opacity = alpha;
  sc.hide(sc.node("HUDInstruction"));

  const int content = sc.node("CompleteElement/Content", rs);
  if (content >= 0) sc.show(content, 1.0f);
  const int logos = sc.node("RSLogos", content);
  const int off_grp = sc.node("RadioOffIcon", logos);
  const bool radio_off = in.radio_track.empty() && lower_ascii(in.radio_station).find("off") != std::string::npos;
  if (radio_off) {
    if (logos >= 0) {
      for (int c : sd.children_of(logos)) {
        if (c != off_grp) sc.hide(c);
      }
    }
    if (off_grp >= 0) {
      sc.show(off_grp, 1.0f);
      sc.text(sc.node("Text", off_grp),
              in.radio_station.empty() ? loc_upper(in.loc, "InGame", "IDS_RadioOff", "RADIO OFF") : in.radio_station);
    }
    sc.hide(sc.node("Track", content));
    sc.hide(sc.node("Artist", content));
  } else {
    sc.hide(off_grp);
    if (logos >= 0) {
      bool shown_one = false;
      for (int c : sd.children_of(logos)) {
        if (c == off_grp) continue;
        if (!shown_one) {
          sc.show(c, 1.0f);
          shown_one = true;
        } else {
          sc.hide(c);
        }
      }
    }
    const std::string track_s =
        in.radio_track.empty() ? loc_upper(in.loc, "Radio", "IDS_HorizonRadio", "HORIZON RADIO") : in.radio_track;
    const std::string station_s =
        in.radio_station.empty() ? loc_upper(in.loc, "Radio", "IDS_HorizonPulse", "HORIZON PULSE") : in.radio_station;
    if (const int trk = sc.node("Track", content); trk >= 0) {
      sc.show(trk, 1.0f);
      const int tt = sc.node("Text", trk);
      const int tb = sc.node("Bar", trk);
      sc.text(tt, track_s);
      if (tb >= 0 && tt >= 0) {
        const float tw = sd.measure(tt, track_s);
        const auto br = sd.rect(tb);
        sc.at(tb).dx = (sd.at(tt)[0] - tw - 18.0f) - br[0];
        sc.at(tb).visible_width = std::clamp(tw + 32.0f, 84.0f, std::max(84.0f, br[2] - br[0]));
        sc.at(tb).tint = ui::rgba(16, 20, 28, 240);
      }
    }
    if (const int art = sc.node("Artist", content); art >= 0) {
      sc.show(art, 1.0f);
      const int at = sc.node("Text", art);
      const int ab = sc.node("Bar", art);
      sc.text(at, station_s);
      if (ab >= 0 && at >= 0) {
        const float aw = sd.measure(at, station_s);
        const auto br = sd.rect(ab);
        sc.at(ab).dx = (sd.at(at)[0] - aw - 18.0f) - br[0];
        sc.at(ab).visible_width = std::clamp(aw + 32.0f, 84.0f, std::max(84.0f, br[2] - br[0]));
        sc.at(ab).tint = ui::rgba(246, 134, 18, 248);
      }
    }
  }
  (void)sc_val;
  return sc.draw(l, f, rs) > 0;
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
  } else if (in.show_radio_toast) {
    if (draw_fh2_radio_toast_scene(l, in, fw, fh, sc_val)) return;
    title = in.radio_station.empty() ? loc_upper(in.loc, "Radio", "IDS_HorizonRadio", "HORIZON RADIO")
                                     : upper_utf8(in.radio_station);
    detail = in.radio_track;
    card_alpha = std::clamp(in.radio_toast_alpha > 0.0f ? in.radio_toast_alpha : 1.0f, 0.0f, 1.0f);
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

// --- Circular Heading-Up 947_HUD Minimap (3x5 Tiles + nav_roads + GPS + Line + Compass) ---

void raster_minimap_capsule(std::vector<uint8_t>& buf, uint32_t sz, float ax, float ay, float bx, float by, float width,
                            uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) {
  if (ca == 0u) return;
  const float half_r = 0.5f * width;
  const float r_out = half_r + 0.65f;
  const float r_in = std::max(0.0f, half_r - 0.5f);
  const float r_out2 = r_out * r_out;
  const float r_in2 = r_in * r_in;
  const int x0 = std::max(0, int(std::floor(std::min(ax, bx) - r_out)));
  const int x1 = std::min(int(sz) - 1, int(std::ceil(std::max(ax, bx) + r_out)));
  const int y0 = std::max(0, int(std::floor(std::min(ay, by) - r_out)));
  const int y1 = std::min(int(sz) - 1, int(std::ceil(std::max(ay, by) + r_out)));
  if (x0 > x1 || y0 > y1) return;

  const float dx = bx - ax;
  const float dy = by - ay;
  const float len2 = dx * dx + dy * dy;
  const float inv_len2 = (len2 > 1e-5f) ? (1.0f / len2) : 0.0f;
  const float base_a = float(ca) / 255.0f;

  for (int y = y0; y <= y1; ++y) {
    const float py = float(y) + 0.5f - ay;
    uint8_t* row = &buf[size_t(y) * size_t(sz) * 4u];
    for (int x = x0; x <= x1; ++x) {
      const float px = float(x) + 0.5f - ax;
      const float t = (len2 > 1e-5f) ? std::clamp((px * dx + py * dy) * inv_len2, 0.0f, 1.0f) : 0.0f;
      const float ex = px - t * dx;
      const float ey = py - t * dy;
      const float d2 = ex * ex + ey * ey;
      if (d2 >= r_out2) continue;
      const float cov = (d2 <= r_in2) ? 1.0f : std::clamp((r_out - std::sqrt(d2)) / (r_out - r_in), 0.0f, 1.0f);
      const float a = cov * base_a;
      if (a <= 1e-3f) continue;
      uint8_t* dst = row + size_t(x) * 4u;
      const float dst_a = float(dst[3]) / 255.0f;
      const float out_a = a + dst_a * (1.0f - a);
      const float k = (out_a > 1e-4f) ? (1.0f / out_a) : 0.0f;
      const float dmul = dst_a * (1.0f - a);
      dst[0] = uint8_t(std::clamp(int((float(dst[0]) * dmul + float(cr) * a) * k + 0.5f), 0, 255));
      dst[1] = uint8_t(std::clamp(int((float(dst[1]) * dmul + float(cg) * a) * k + 0.5f), 0, 255));
      dst[2] = uint8_t(std::clamp(int((float(dst[2]) * dmul + float(cb) * a) * k + 0.5f), 0, 255));
      dst[3] = uint8_t(std::clamp(int(out_a * 255.0f + 0.5f), 0, 255));
    }
  }
}

void raster_minimap_routes_and_feather(std::vector<uint8_t>& buf, uint32_t sz, const Fh2RetailHudInput& in,
                                       const Fh2RetailUiBridge* bridge, double range_m, double fwd_x, double fwd_z,
                                       double right_x, double right_z) {
  const float half_sz = 0.5f * float(sz);
  auto world_to_buf = [&](double wx, double wz, float& bx, float& by) {
    const double dx = wx - in.player_x;
    const double dz = wz - in.player_z;
    fh2_minimap_project_persp(dx * right_x + dz * right_z, dx * fwd_x + dz * fwd_z, range_m, half_sz, bx, by);
  };
  if (in.minimap_line && in.minimap_line->lap_length_m() > 10.0) {
    const auto& pts = in.minimap_line->ai_line().points;
    const size_t stride = std::max<size_t>(1u, pts.size() / 240u);
    const ProfileColor rcol = in.in_race ? ProfileColor{44, 152, 62, 252} : ProfileColor{214, 222, 234, 225};
    const float w0 = in.in_race ? 9.2f : 7.0f;
    const float w1 = in.in_race ? 6.0f : 4.2f;
    for (int pass = 0; pass < 2; ++pass) {
      for (size_t i = stride; i < pts.size(); i += stride) {
        float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
        world_to_buf(double(pts[i - stride].x), double(pts[i - stride].z), ax, ay);
        world_to_buf(double(pts[i].x), double(pts[i].z), bx, by);
        if ((ax < -8.0f && bx < -8.0f) || (ax > float(sz) + 8.0f && bx > float(sz) + 8.0f) ||
            (ay < -8.0f && by < -8.0f) || (ay > float(sz) + 8.0f && by > float(sz) + 8.0f)) {
          continue;
        }
        raster_minimap_capsule(buf, sz, ax, ay, bx, by, pass == 0 ? w0 : w1, pass == 0 ? 18u : rcol.r,
                               pass == 0 ? 24u : rcol.g, pass == 0 ? 34u : rcol.b, pass == 0 ? 220u : rcol.a);
      }
    }
  }
  if (in.gps_route.size() >= 2u) {
    const ProfileColor g_edge =
        (bridge && bridge->mini_profile.parsed) ? bridge->mini_profile.route_edge : ProfileColor{8, 72, 108, 235};
    const ProfileColor g_core =
        (bridge && bridge->mini_profile.parsed) ? bridge->mini_profile.route_core : ProfileColor{24, 220, 255, 255};
    for (int pass = 0; pass < 2; ++pass) {
      for (size_t i = 1; i < in.gps_route.size(); ++i) {
        float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
        world_to_buf(in.gps_route[i - 1][0], in.gps_route[i - 1][1], ax, ay);
        world_to_buf(in.gps_route[i][0], in.gps_route[i][1], bx, by);
        if ((ax < -8.0f && bx < -8.0f) || (ax > float(sz) + 8.0f && bx > float(sz) + 8.0f) ||
            (ay < -8.0f && by < -8.0f) || (ay > float(sz) + 8.0f && by > float(sz) + 8.0f)) {
          continue;
        }
        const ProfileColor& c = (pass == 0) ? g_edge : g_core;
        raster_minimap_capsule(buf, sz, ax, ay, bx, by, pass == 0 ? 7.6f : 4.6f, c.r, c.g, c.b, c.a);
      }
    }
  }
  const float disc_r = half_sz - 2.0f;
  const float feather_r0 = disc_r * 0.58f;
  for (uint32_t y = 0; y < sz; ++y) {
    const float dy_px = (float(y) + 0.5f) - half_sz;
    const float dy2 = dy_px * dy_px;
    uint8_t* row = &buf[size_t(y) * size_t(sz) * 4u];
    for (uint32_t x = 0; x < sz; ++x) {
      const float dx_px = (float(x) + 0.5f) - half_sz;
      const float r = std::sqrt(dx_px * dx_px + dy2);
      uint8_t& a = row[size_t(x) * 4u + 3u];
      if (r >= disc_r) {
        a = 0u;
      } else if (r > feather_r0 && a > 0u) {
        const float edge_a = std::clamp((disc_r - r) / (disc_r - feather_r0), 0.0f, 1.0f);
        a = uint8_t(std::clamp(int(float(a) * edge_a + 0.5f), 0, 255));
      }
    }
  }
}

void draw_fh2_retail_minimap(ui::List& l, const Fh2RetailHudInput& in, float fw, float fh, float sc_val) {
  (void)fw;
  const float rad = 104.0f * sc_val;
  const float cx = 179.0f * sc_val;
  const float cy = 537.0f * sc_val;

  constexpr uint32_t kSz = Fh2RetailUiBridge::kMinimapSize;
  const float half_sz = 0.5f * float(kSz);
  const double range_m = in.in_race ? 160.0 : 155.0;

  // Heading-up basis: forward=(sin h, cos h), right=(cos h, -sin h) in ForzaTech (+X right, +Z north).
  const double fwd_x = std::sin(in.player_heading_rad);
  const double fwd_z = std::cos(in.player_heading_rad);
  const double right_x = fwd_z;
  const double right_z = -fwd_x;

  auto world_to_buf = [&](double wx, double wz, float& bx, float& by) {
    const double dx = wx - in.player_x;
    const double dz = wz - in.player_z;
    fh2_minimap_project_persp(dx * right_x + dz * right_z, dx * fwd_x + dz * fwd_z, range_m, half_sz, bx, by);
  };

  auto bridge = fh2ui::active_bridge();
  if (bridge) {
    ensure_map_profiles_loaded(*bridge, in.vfs);
    ensure_map_icon_sheets_loaded(*bridge, in.vfs, in.lang);
    ensure_low_map_loaded(*bridge, in.vfs);
    float pu = 0.5f, pv = 0.5f;
    if (fh2_map_world_to_uv(in.player_x, in.player_z, pu, pv)) {
      const int cc = std::clamp(int(pu * float(Fh2RetailUiBridge::kHighCols)), 0, Fh2RetailUiBridge::kHighCols - 1);
      const int rr = std::clamp(int(pv * float(Fh2RetailUiBridge::kHighRows)), 0, Fh2RetailUiBridge::kHighRows - 1);
      for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
          ensure_high_tile_loaded(*bridge, in.vfs, rr + dr, cc + dc);
        }
      }
    }
  }

  std::vector<uint8_t> local_buf;
  std::vector<uint8_t>& buf = bridge ? bridge->minimap_rgba : local_buf;
  buf.assign(size_t(kSz) * size_t(kSz) * 4u, 0u);

  // 1. Retail FH2 translucent feathered road radar (transparent background, no opaque satellite disc).
  const float disc_r = half_sz - 2.0f;
  const float feather_r0 = disc_r * 0.58f;

  // 2. Rasterize real nav_roads segments around the player (free roam & races).
  if (in.nav_roads && !in.nav_roads->roads().empty()) {
    const auto segs = in.nav_roads->segments_within(in.player_x, in.player_z, range_m * 1.15);
    const auto& roads = in.nav_roads->roads();
    for (int pass = 0; pass < 2; ++pass) {
      for (const auto& [ri, si] : segs) {
        if (ri < 0 || size_t(ri) >= roads.size()) continue;
        const auto& rd = roads[size_t(ri)];
        if (si < 0 || size_t(si + 1) >= rd.points.size()) continue;
        float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
        world_to_buf(rd.points[size_t(si)].x, rd.points[size_t(si)].z, ax, ay);
        world_to_buf(rd.points[size_t(si + 1)].x, rd.points[size_t(si + 1)].z, bx, by);
        const bool is_dirt = lower_ascii(rd.type).find("dirt") != std::string::npos;
        const bool is_hwy = lower_ascii(rd.type).find("freeway") != std::string::npos;
        float w = is_hwy ? 18.0f : (is_dirt ? 11.5f : 15.5f);
        ProfileColor col = (pass == 0)
                               ? ProfileColor{14, 18, 26, 200}
                               : (is_dirt ? ProfileColor{215, 198, 174, 248} : ProfileColor{246, 248, 252, 252});
        raster_minimap_capsule(buf, kSz, ax, ay, bx, by, pass == 0 ? (w + 4.0f) : w, col.r, col.g, col.b, col.a);
      }
    }
  }

  raster_minimap_routes_and_feather(buf, kSz, in, bridge.get(), range_m, fwd_x, fwd_z, right_x, right_z);

  std::array<float, 4> mm_uv{};
  if (ui::atlas_update("fh2.hud.minimap", kSz, kSz, buf, mm_uv)) {
    if (bridge) bridge->minimap_uv = mm_uv;
    l.image(cx - rad, cy - rad, cx + rad, cy + rad, mm_uv, ui::rgba(255, 255, 255, 255));
  }

  // Rival car dots inside radar.
  const float scale_screen = (rad - 6.0f * sc_val) / float(range_m);
  const float max_dot_r2 = (rad - 7.0f * sc_val) * (rad - 7.0f * sc_val);
  for (const auto& car : in.minimap_cars) {
    if (car.is_player) continue;
    const double dx = car.x - in.player_x;
    const double dz = car.z - in.player_z;
    const double local_r = dx * right_x + dz * right_z;
    const double local_f = dx * fwd_x + dz * fwd_z;
    const float sx = cx + float(local_r) * scale_screen;
    const float sy = cy - float(local_f) * scale_screen;
    if ((sx - cx) * (sx - cx) + (sy - cy) * (sy - cy) > max_dot_r2) continue;
    if (bridge && bridge->has_icon_sheet_small) {
      const auto cell = resolve_profile_icon_cell(bridge->mini_profile, "ai", 4, 3);
      const float ir = 7.5f * sc_val;
      l.image(sx - ir, sy - ir, sx + ir, sy + ir,
              map_icon_cell_uv(bridge->icon_sheet_small_uv, cell.first, cell.second),
              car.color ? car.color : ui::rgba(255, 255, 255, 245));
    } else {
      l.circle(sx, sy, 4.2f * sc_val, ui::rgba(10, 12, 16, 220));
      l.circle(sx, sy, 3.0f * sc_val, car.color ? car.color : ui::rgba(255, 255, 255, 240));
    }
  }

  if (!in.in_race) {
    draw_fh2_hud_minimap_overlays(l, in, cx, cy, rad, range_m, fw, fh, sc_val);
  } else {
    const float cr = 17.0f * sc_val;
    for (int i = 0; i < 6; ++i) {
      const float t = float(i) / 5.0f;
      const float y_tip = cy - cr * (0.78f - 0.14f * t);
      const float y_base = cy + cr * (0.56f - 0.18f * t);
      const float w = cr * (1.05f * (1.0f - 0.68f * t));
      const uint32_t col = (i == 0) ? ui::rgba(14, 24, 38, 165) : ui::rgba(255, 255, 255, 255);
      l.line(cx, y_tip, cx - w, y_base, std::max(2.0f, cr * 0.22f), col);
      l.line(cx, y_tip, cx + w, y_base, std::max(2.0f, cr * 0.22f), col);
    }
  }
}

}  // namespace fh2ui

bool draw_fh2_retail_hud(ui::List& out_ui, const Fh2RetailHudInput& in, uint32_t fb_w, uint32_t fb_h) {
  if (carview::ui_scene(std::string(kHudScene)) == nullptr) return false;
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  const float sc = std::min(fw / 1280.0f, fh / 720.0f);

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
      if (dist < 10.0f || dist > 140.0f) continue;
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
      nt.name = tag.name;
      nt.distance_m = dist;
      nt.car_class = tag.car_class;
      nt.pi = tag.pi;
      tags.push_back(std::move(nt));
    }
    if (!tags.empty()) {
      carview::render_world_labels_and_nameplates(out_ui, tags, nullptr, in.in_race, fw, fh, in.metric_units);
    }
  }

  // 2. Real 947_HUD Analog Tachometer / Speedo / Gear / Assist Icons.
  const bool drew_dial = draw_fh2_gauge_analog(out_ui, in, hud_frame(HudAnchor::kBottomRight, fw, fh, sc));

  // 3. Real 947_HUD Race Blocks.
  if (in.in_race && in.total_cars > 1) {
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

  return drew_dial;
}

}  // namespace carview
