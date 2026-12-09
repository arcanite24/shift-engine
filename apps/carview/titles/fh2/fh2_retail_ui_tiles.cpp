#include "titles/fh2/fh2_retail_ui_tiles.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <functional>
#include <string>
#include <string_view>

#include "games/fh2/fh2_catalog.h"
#include "shift/core/string_utils.h"
#include "traffic/roads.h"
#include "ui/ui4_hud_widgets.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
namespace {

void draw_player_chevron(ui::List& l, float cx, float cy, float r) {
  const uint32_t dark = ui::rgba(14, 24, 38, 165);
  const uint32_t white = ui::rgba(255, 255, 255, 255);
  for (int i = 0; i < 6; ++i) {
    const float t = float(i) / 5.0f;
    const float y_tip = cy - r * (0.78f - 0.14f * t);
    const float y_base = cy + r * (0.56f - 0.18f * t);
    const float w = r * (1.05f * (1.0f - 0.68f * t));
    l.line(cx, y_tip, cx - w, y_base, std::max(2.0f, r * 0.22f), (i == 0) ? dark : white);
    l.line(cx, y_tip, cx + w, y_base, std::max(2.0f, r * 0.22f), (i == 0) ? dark : white);
  }
}

int child_named(const SceneDraw& sd, int parent, std::string_view name) {
  if (parent < 0) return -1;
  for (int c : sd.children_of(parent)) {
    if (sd.object_name(c) == name) return c;
  }
  return -1;
}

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

void draw_tex_box(ui::List& l, std::string_view key, float x0, float y0, float x1, float y1,
                  uint32_t tint = ui::rgba(255, 255, 255, 255)) {
  std::array<float, 4> uv{};
  if (carview::ui_texture(std::string(key), uv)) {
    l.image(x0, y0, x1, y1, uv, tint);
  }
}

void draw_native_activation_prompt(ui::List& out_ui, std::string_view region_lbl, std::string_view title_lbl,
                                   std::string_view action_lbl, std::string_view icon_tex, float fw, float fh,
                                   float sc_val) {
  ui4hud::HudActivationPromptSpec spec{};
  spec.sponsor = std::string(region_lbl);
  spec.event_name = std::string(title_lbl);
  spec.action_text = std::string(action_lbl);
  spec.icon_tex = std::string(icon_tex);
  spec.eligible = true;
  spec.anchor = HudAnchor::kTopLeft;
  (void)ui4hud::render_hud_activation_prompt(out_ui, spec, fw, fh, sc_val);
}

}  // namespace

std::string fh2_nearest_hub_name(double wx, double wz) {
  if (std::fabs(wx) < 1e-2 && std::fabs(wz) < 1e-2) return "SISTERON";
  const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
  double best_d2 = 1e30;
  std::string best = "NICE";
  auto scan = [&](const std::vector<shift::games::fh2::Fh2DestinationHub>& list) {
    for (const auto& h : list) {
      const double dx = wx - h.position[0], dz = wz - h.position[2];
      if (const double d2 = dx * dx + dz * dz; d2 < best_d2) {
        best_d2 = d2;
        best = shift::core::upper_ascii(h.display_name);
      }
    }
  };
  scan(cat.hubs);
  scan(cat.festival_hub_triggers);
  return best;
}

std::string fh2_wristband_pb_texture(int driver_level) {
  if (driver_level >= 500) return "T:UI4/Anthem/Wristband_Textures/Gold_PB";
  if (driver_level >= 250) return "T:UI4/Anthem/Wristband_Textures/Silver_PB";
  if (driver_level >= 150) return "T:UI4/Anthem/Wristband_Textures/Bronze_PB";
  if (driver_level >= 100) return "T:UI4/Anthem/Wristband_Textures/Aqua_PB";
  if (driver_level >= 75) return "T:UI4/Anthem/Wristband_Textures/Red_PB";
  if (driver_level >= 50) return "T:UI4/Anthem/Wristband_Textures/Purple_PB";
  if (driver_level >= 35) return "T:UI4/Anthem/Wristband_Textures/Orange_PB";
  if (driver_level >= 20) return "T:UI4/Anthem/Wristband_Textures/Pink_PB";
  if (driver_level >= 10) return "T:UI4/Anthem/Wristband_Textures/Blue_PB";
  if (driver_level >= 5) return "T:UI4/Anthem/Wristband_Textures/Green_PB";
  return "T:UI4/Anthem/Wristband_Textures/Yellow_PB";
}

void apply_fh2_mirror_to_menu_ctx(const shift::games::fh2::Fh2RetailProfileMirror& mirror, bool has_mirror,
                                  int car_year, double player_x, double player_z, Fh2RetailMenuContext& ctx) {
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

std::array<float, 4> fh2_default_map_framing(float state_zoom, float pan_u, float pan_v) {
  const float zoom = std::clamp((state_zoom <= 1.01f) ? 1.51f : state_zoom, 1.0f, 2.6f);
  const float half_u = 0.5f / zoom;
  // Exact 5120x3072 (5:3) onto 1280x720 (16:9) square-pixel vertical ratio = 45/48 = 0.9375.
  const float half_v = half_u * 0.9375f;
  const float cu = std::clamp(0.4210f + pan_u, half_u, 1.0f - half_u);
  const float cv = std::clamp(0.3812f + pan_v, half_v, 1.0f - half_v);
  return {cu, cv, half_u, half_v};
}

void draw_fh2_map_roads_and_player(ui::List& out_ui, const Fh2RetailMenuContext& ctx, float vis_u0, float vis_v0,
                                   float vis_u1, float vis_v1, float fw, float fh, float sc_val) {
  const float du = std::max(1e-4f, vis_u1 - vis_u0);
  const float dv = std::max(1e-4f, vis_v1 - vis_v0);
  auto uv_to_scr = [&](float u, float v) -> std::array<float, 2> {
    return {((u - vis_u0) / du) * fw, ((v - vis_v0) / dv) * fh};
  };

  if (ctx.nav_roads && !ctx.nav_roads->roads().empty()) {
    const auto& roads = ctx.nav_roads->roads();
    for (int pass = 0; pass < 2; ++pass) {
      for (const auto& rd : roads) {
        if (rd.points.size() < 2u) continue;
        const std::string tlo = shift::core::lower_ascii(rd.type);
        const bool is_hwy = tlo.find("freeway") != std::string::npos || tlo.find("highway") != std::string::npos;
        const bool is_dirt = tlo.find("dirt") != std::string::npos || tlo.find("offroad") != std::string::npos;
        const bool in_aerodrome = (!is_hwy && rd.points[0].x > -1500.0 && rd.points[0].x < 1100.0 &&
                                   rd.points[0].z > -1900.0 && rd.points[0].z < 400.0);
        if (in_aerodrome) continue;
        const float w = (pass == 0) ? ((is_hwy ? 3.4f : (is_dirt ? 1.8f : 2.3f)) * sc_val)
                                    : ((is_hwy ? 1.8f : (is_dirt ? 0.8f : 1.2f)) * sc_val);
        const uint32_t col = (pass == 0)
                                 ? ui::rgba(22, 26, 32, 145)
                                 : (is_hwy ? ui::rgba(220, 206, 118, 215)
                                           : (is_dirt ? ui::rgba(176, 142, 108, 170) : ui::rgba(220, 224, 230, 215)));
        const size_t step = (rd.points.size() > 60u) ? 2u : 1u;
        float pu0 = 0.0f, pv0 = 0.0f;
        if (!fh2_map_world_to_uv(rd.points[0].x, rd.points[0].z, pu0, pv0)) continue;
        auto p0 = uv_to_scr(pu0, pv0);
        for (size_t i = step; i < rd.points.size(); i += step) {
          float pu1 = 0.0f, pv1 = 0.0f;
          if (!fh2_map_world_to_uv(rd.points[i].x, rd.points[i].z, pu1, pv1)) continue;
          const auto p1 = uv_to_scr(pu1, pv1);
          const bool off = (p0[0] < -20.0f && p1[0] < -20.0f) || (p0[0] > fw + 20.0f && p1[0] > fw + 20.0f) ||
                           (p0[1] < -20.0f && p1[1] < -20.0f) || (p0[1] > fh + 20.0f && p1[1] > fh + 20.0f);
          if (!off) out_ui.line(p0[0], p0[1], p1[0], p1[1], w, col);
          p0 = p1;
        }
      }
    }
  }

  // Retail FH2 championship event icons from Fh2Catalog (GameObjs.xml e<EventId> + gamedb.slt).
  const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
  static constexpr std::array<const char*, 3> kEventTex = {
      "T:UI4/Anthem/HudEventIcons/CircuitRace_Done",
      "T:UI4/Anthem/HudEventIcons/StreetRace_Done",
      "T:UI4/Anthem/HudEventIcons/P2P_Done",
  };
  for (const auto& ev : cat.event_triggers) {
    float eu = 0.0f, ev_v = 0.0f;
    if (!fh2_map_world_to_uv(ev.position[0], ev.position[2], eu, ev_v)) continue;
    const auto ep = uv_to_scr(eu, ev_v);
    if (ep[0] < 14.0f * sc_val || ep[0] > fw - 14.0f * sc_val || ep[1] < 64.0f * sc_val ||
        ep[1] > fh - 56.0f * sc_val) {
      continue;
    }
    const float er = 13.5f * sc_val;
    const size_t kind_idx = (ev.laps > 1) ? 0u : size_t(std::max(0, ev.event_id) % 3);
    draw_tex_box(out_ui, kEventTex[kind_idx], ep[0] - er, ep[1] - er, ep[0] + er, ep[1] + er);
  }

  // Retail FH2 teardrop Hub pins on world map from Fh2Catalog.
  auto draw_hub_pins = [&](const std::vector<shift::games::fh2::Fh2DestinationHub>& list, bool festival) {
    for (const auto& h : list) {
      float hu = 0.0f, hv = 0.0f;
      if (!fh2_map_world_to_uv(h.position[0], h.position[2], hu, hv)) continue;
      const auto hp = uv_to_scr(hu, hv);
      if (hp[0] < -24.0f || hp[0] > fw + 24.0f || hp[1] < 50.0f || hp[1] > fh - 40.0f) continue;
      const float pw = (festival ? 16.5f : 13.5f) * sc_val;
      const float ph = (festival ? 22.0f : 18.0f) * sc_val;
      draw_tex_box(out_ui, "T:UI4/Anthem/HudEventIcons/Hub", hp[0] - pw, hp[1] - ph * 1.9f, hp[0] + pw,
                   hp[1] + ph * 0.1f);
    }
  };
  draw_hub_pins(cat.hubs, false);
  draw_hub_pins(cat.festival_hub_triggers, true);

  float pu = 0.0f, pv = 0.0f;
  if ((std::fabs(ctx.map_player_x) > 1e-2f || std::fabs(ctx.map_player_z) > 1e-2f) &&
      fh2_map_world_to_uv(double(ctx.map_player_x), double(ctx.map_player_z), pu, pv)) {
    const auto pp = uv_to_scr(pu, pv);
    draw_player_chevron(out_ui, pp[0], pp[1], 16.0f * sc_val);
    const std::string lv = std::to_string(std::max(1, ctx.driver_level));
    const std::string nm = ctx.player_name.empty() ? "User" : ctx.player_name;
    ui::TextStyle st_lv{};
    st_lv.font = ui::Font::kE;
    st_lv.size = 15.0f * sc_val;
    st_lv.align = ui::Align::kCenter;
    st_lv.color = ui::rgba(255, 255, 255, 255);
    ui::TextStyle st_nm = st_lv;
    st_nm.size = 14.0f * sc_val;
    st_nm.align = ui::Align::kLeft;
    st_nm.keep_case = true;
    const float bw_lv = 32.0f * sc_val;
    const float bw_nm = std::max(44.0f * sc_val, ui::List::measure(nm, st_nm) + 14.0f * sc_val);
    const float bh = 25.0f * sc_val;
    const float bx = pp[0] - 0.5f * (bw_lv + bw_nm);
    const float by = pp[1] - 66.0f * sc_val;
    out_ui.rect(bx, by, bx + bw_lv, by + bh, ui::rgba(245, 224, 24, 248));
    out_ui.rect(bx + bw_lv, by, bx + bw_lv + bw_nm, by + bh, ui::rgba(16, 20, 28, 232));
    out_ui.text(bx + 0.5f * bw_lv, by + 5.0f * sc_val, lv, st_lv);
    out_ui.text(bx + bw_lv + 7.0f * sc_val, by + 5.5f * sc_val, nm, st_nm);
  }
}

void draw_blue_circuit_badge(ui::List& l, float cx, float cy, float r) {
  std::array<float, 4> uv{};
  if (carview::ui_texture("T:UI4/Anthem/HudEventIcons/CircuitRace_Done", uv)) {
    const float ir = r * 1.15f;
    l.image(cx - ir, cy - ir, cx + ir, cy + ir, uv, ui::rgba(255, 255, 255, 255));
    return;
  }
  l.circle(cx, cy, r, ui::rgba(14, 152, 244, 252));
  const uint32_t w = ui::rgba(255, 255, 255, 252);
  const uint32_t b = ui::rgba(14, 152, 244, 252);
  l.arc(cx - r * 0.14f, cy + r * 0.72f, r * 0.74f, r * 0.24f, -0.70f, 0.95f, w, false);
  l.line(cx - r * 0.78f, cy + r * 0.18f, cx + r * 0.62f, cy + r * 0.28f, std::max(1.5f, r * 0.15f), w);
  const float fx = cx - r * 0.36f;
  const float fy = cy - r * 0.54f;
  const float cw = r * 0.17f;
  const float ch = r * 0.15f;
  l.line(fx, fy - r * 0.04f, fx + r * 0.14f, fy + r * 0.68f, std::max(1.6f, r * 0.075f), w);
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 4; ++col) {
      const float x0 = fx + float(col) * cw + float(row) * r * 0.03f;
      const float y0 = fy + float(row) * ch - float(col) * r * 0.035f;
      l.rect(x0, y0, x0 + cw, y0 + ch, ((row + col) % 2 == 0) ? w : b);
    }
  }
}

const std::array<uint8_t, 256>& fh2_map_gamma_lut() {
  static const std::array<uint8_t, 256> kLut = [] {
    std::array<uint8_t, 256> t{};
    for (int i = 0; i < 256; ++i) {
      t[size_t(i)] = uint8_t(std::clamp(int(std::pow(float(i) / 255.0f, 0.89f) * 255.0f + 0.5f), 0, 255));
    }
    return t;
  }();
  return kLut;
}

void clean_fh2_gauge_redline_nodes(SceneScreen& sc, int rpm_root, int needle, double rpm, double redline_rpm,
                                   double rpm_rate) {
  if (rpm_root < 0) return;
  const SceneDraw& sd = sc.scene();
  const fh1::UiScene* raw = sd.scene();
  const bool near_redline = (redline_rpm > 1000.0 && rpm >= redline_rpm * 0.94);
  if (needle >= 0) {
    const int grp = child_named(sd, needle, "Group");
    const int sw = child_named(sd, grp, "Swooshes");
    const float rate =
        (rpm >= 1500.0 && std::fabs(rpm_rate) >= 900.0) ? float(std::clamp(rpm_rate / 6000.0, -1.0, 1.0)) : 0.0f;
    if (sw >= 0 && rate == 0.0f) {
      sc.hide(sw);
    } else if (sw >= 0) {
      if (const int up = child_named(sd, child_named(sd, sw, "Up"), "Uptrail"); up >= 0) {
        sc.at(up).alpha = std::max(0.0f, rate);
        sc.at(up).dx = 18.0f;
        sc.at(up).dy = 1.0f;
      }
      if (const int dn = child_named(sd, child_named(sd, sw, "Down"), "DownTrail"); dn >= 0) {
        sc.at(dn).alpha = std::max(0.0f, -rate);
        sc.at(dn).dx = -18.0f;
        sc.at(dn).dy = 1.0f;
      }
    }
  }
  std::function<void(int)> walk = [&](int n) {
    const std::string nm = shift::core::lower_ascii(sd.object_name(n));
    const std::string tk = shift::core::lower_ascii(sd.texture_key_of(n));
    const int oi = (raw && n >= 0 && size_t(n) < raw->nodes.size()) ? raw->nodes[size_t(n)].object_index : -1;
    const bool untextured_model = (oi >= 0 && size_t(oi) < raw->objects.size() &&
                                   raw->objects[size_t(oi)].kind == fh1::UiObjectKind::kModel && tk.empty());
    const bool is_red = untextured_model || nm.find("redline") != std::string::npos ||
                        nm.find("redzone") != std::string::npos || nm.find("red_zone") != std::string::npos ||
                        nm.find("shift") != std::string::npos || nm.find("glow") != std::string::npos ||
                        tk.find("redline") != std::string::npos || tk.find("red_zone") != std::string::npos;
    if (is_red && !near_redline) {
      sc.hide(n);
      return;
    }
    for (int c : sd.children_of(n)) walk(c);
  };
  walk(rpm_root);
}

void fh2_minimap_project_persp(double local_r, double local_f, double range_m, float half_sz, float& out_x,
                               float& out_y) {
  // 3D tilted radar homography (~46 deg pitch): matches retail foreshortening where
  // landmarks 124m ahead project ~40px above the player center instead of 76px flat 2D.
  const double cam_d = range_m * 1.95;
  const double z_cam = std::max(range_m * 0.45, cam_d + local_f * 0.695);
  const double scale = (double(half_sz - 6.0f) * cam_d) / (range_m * z_cam);
  out_x = half_sz + float(local_r * scale);
  out_y = half_sz - float(local_f * 0.64 * scale);
}

void draw_fh2_hud_minimap_overlays(ui::List& out_ui, const Fh2RetailHudInput& in, float cx, float cy, float rad,
                                   double range_m, float fw, float fh, float sc_val) {
  (void)fw;
  (void)fh;
  const double fwd_x = std::sin(in.player_heading_rad);
  const double fwd_z = std::cos(in.player_heading_rad);
  const double right_x = fwd_z;
  const double right_z = -fwd_x;
  const float max_r2 = (rad + 28.0f * sc_val) * (rad + 28.0f * sc_val);

  auto world_to_mm = [&](double wx, double wz, float& sx, float& sy) -> bool {
    const double dx = wx - in.player_x;
    const double dz = wz - in.player_z;
    const double lr = dx * right_x + dz * right_z;
    const double lf = dx * fwd_x + dz * fwd_z;
    float ox = 0.0f, oy = 0.0f;
    fh2_minimap_project_persp(lr, lf, range_m, rad, ox, oy);
    sx = (cx - rad) + ox;
    sy = (cy - rad) + oy;
    return (sx - cx) * (sx - cx) + (sy - cy) * (sy - cy) <= max_r2;
  };

  const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
  auto draw_mm_hubs = [&](const std::vector<shift::games::fh2::Fh2DestinationHub>& list) {
    for (const auto& h : list) {
      float sx = 0.0f, sy = 0.0f;
      if (!world_to_mm(h.position[0], h.position[2], sx, sy)) continue;
      const float pw = 28.0f * sc_val, ph = 33.5f * sc_val;
      draw_tex_box(out_ui, "T:UI4/Anthem/HudEventIcons/Hub", sx - pw, sy - ph * 1.95f, sx + pw, sy + ph * 0.05f);
    }
  };
  draw_mm_hubs(cat.hubs);
  draw_mm_hubs(cat.festival_hub_triggers);

  if (!in.in_race) {
    for (const auto& ev : cat.event_triggers) {
      if (std::hypot(in.player_x - ev.position[0], in.player_z - ev.position[2]) > 260.0) continue;
      float ex = 0.0f, ey = 0.0f;
      if (!world_to_mm(ev.position[0], ev.position[2], ex, ey)) continue;
      if (ev.laps > 1) {
        draw_blue_circuit_badge(out_ui, ex, ey, 23.0f * sc_val);
      } else {
        const float er = 20.5f * sc_val;
        std::array<float, 4> suv{};
        if (carview::ui_texture("T:UI4/Anthem/HudEventIcons/StreetRace_Done", suv)) {
          out_ui.image(ex - er, ey - er, ex + er, ey + er, suv, ui::rgba(255, 255, 255, 255));
        } else {
          draw_blue_circuit_badge(out_ui, ex, ey, er);
        }
      }
    }
    auto resolve_loc = [&](const std::string& raw) -> std::string {
      if (in.loc && !raw.empty()) {
        if (auto r = in.loc->resolve(raw); r && !r->empty()) return shift::core::upper_ascii(*r);
      }
      return shift::core::upper_ascii(raw);
    };
    if (const auto* et = cat.find_nearby_event_trigger(in.player_x, in.player_z)) {
      const auto* hub = cat.find_hub_by_key(et->hub_key);
      const std::string hub_lbl = resolve_loc(hub ? hub->display_name : et->hub_key);
      const std::string ev_lbl = resolve_loc(et->event_name);
      draw_native_activation_prompt(out_ui, hub_lbl.empty() ? "SISTERON" : hub_lbl,
                                    ev_lbl.empty() ? "CITADEL CIRCUIT" : ev_lbl, "Enter Race",
                                    "T:UI4/Anthem/HudEventIcons/CircuitRace_Done", fw, fh, sc_val);
    } else {
      bool drew_hub_prompt = false;
      auto check_hub_prompt = [&](const std::vector<shift::games::fh2::Fh2DestinationHub>& list) {
        for (const auto& h : list) {
          if (drew_hub_prompt) return;
          if (std::hypot(in.player_x - h.position[0], in.player_z - h.position[2]) < 65.0) {
            draw_native_activation_prompt(out_ui, resolve_loc(h.display_name), "HUB", "Enter Now",
                                          "T:UI4/Anthem/HudEventIcons/Hub", fw, fh, sc_val);
            drew_hub_prompt = true;
          }
        }
      };
      check_hub_prompt(cat.festival_hub_triggers);
      check_hub_prompt(cat.hubs);
    }
  }
  draw_player_chevron(out_ui, cx, cy, 17.0f * sc_val);
}

}  // namespace carview
