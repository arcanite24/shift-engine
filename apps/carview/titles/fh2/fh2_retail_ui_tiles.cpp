#include "titles/fh2/fh2_retail_ui_tiles.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>

#include "games/fh2/fh2_catalog.h"
#include "screens/map/driving_minimap.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_retail_ui_internal.h"
#include "traffic/roads.h"
#include "ui/map_cursor.h"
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
  return fh2ui::upper_utf8(best);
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

std::array<float, 2> fh2_map_half_size(float zoom, float aspect, const std::array<float, 4>& uv) {
  const auto bounds = fh2_map_bounds();
  const float ratio = bounds.height_z > 0.0 ? float(bounds.width_x / bounds.height_z) / aspect : 1.0f;
  const float half_u = 0.5f * std::min(uv[2] - uv[0], (uv[3] - uv[1]) / ratio) / std::max(1.0f, zoom);
  return {half_u, half_u * ratio};
}

std::array<float, 4> fh2_map_viewport(const Fh2WorldMapState& state, float aspect) {
  const auto [half_u, half_v] = fh2_map_half_size(state.zoom, aspect, state.frame_uv);
  return clamp_map_viewport(kFh2MapCenter[0] + state.pan_u, kFh2MapCenter[1] + state.pan_v, half_u, half_v,
                            state.frame_uv);
}

void draw_fh2_map_roads(ui::List& out_ui, const Fh2RetailMenuContext& ctx, float vis_u0, float vis_v0, float vis_u1,
                        float vis_v1, float fw, float fh, float sc_val, const MapProfileStyle& profile) {
  const float du = std::max(1e-4f, vis_u1 - vis_u0);
  const float dv = std::max(1e-4f, vis_v1 - vis_v0);
  const auto bounds = fh2_map_bounds();
  if (!(bounds.width_x > 0.0)) return;
  auto uv_to_scr = [&](float u, float v) -> std::array<float, 2> {
    return {((u - vis_u0) / du) * fw, ((v - vis_v0) / dv) * fh};
  };

  if (ctx.nav_roads && !ctx.nav_roads->roads().empty()) {
    const float pixels_per_meter = fw / (du * float(bounds.width_x));
    for (const auto& symbol : profile.roads) {
      const float w = std::max(0.8f, symbol.width * pixels_per_meter) + (symbol.fade ? 1.6f * sc_val : 0.0f);
      const auto c = symbol.color;
      const uint32_t col = ui::rgba(c.r, c.g, c.b, symbol.fade ? std::min<uint8_t>(c.a, 145) : c.a);
      for (const auto& rd : ctx.nav_roads->roads()) {
        if (rd.points.size() < 2u || !shift::core::iequals_ascii(rd.type, symbol.filter_value)) continue;
        const size_t step = (rd.points.size() > 60u) ? 2u : 1u;
        float pu0 = 0.0f, pv0 = 0.0f;
        if (!world_to_map_uv(bounds, rd.points[0].x, rd.points[0].z, pu0, pv0)) continue;
        auto p0 = uv_to_scr(pu0, pv0);
        for (size_t i = step; i < rd.points.size(); i += step) {
          float pu1 = 0.0f, pv1 = 0.0f;
          if (!world_to_map_uv(bounds, rd.points[i].x, rd.points[i].z, pu1, pv1)) continue;
          const auto p1 = uv_to_scr(pu1, pv1);
          const bool off = (p0[0] < -20.0f && p1[0] < -20.0f) || (p0[0] > fw + 20.0f && p1[0] > fw + 20.0f) ||
                           (p0[1] < -20.0f && p1[1] < -20.0f) || (p0[1] > fh + 20.0f && p1[1] > fh + 20.0f);
          if (!off) out_ui.line(p0[0], p0[1], p1[0], p1[1], w, col);
          p0 = p1;
        }
      }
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

void draw_fh2_hud_minimap_overlays(ui::List& out_ui, const Fh2RetailHudInput& in, float cx, float cy, float rad,
                                   const DrivingMinimapProjection& projection, float fw, float fh, float sc_val) {
  if (in.in_race) {
    draw_player_chevron(out_ui, cx, cy, 17.0f * sc_val);
    return;
  }
  auto world_to_mm = [&](double wx, double wz, float& sx, float& sy) -> bool {
    const auto p = projection.project(wx, wz);
    const auto screen = projection.to_radar(p, cx, cy, rad);
    sx = screen[0];
    sy = screen[1];
    return std::hypot(p.x, p.y) <= 1.0f;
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

  auto check_hub_prompt = [&](const std::vector<shift::games::fh2::Fh2DestinationHub>& hubs) {
    for (const auto& hub : hubs) {
      if (std::hypot(in.player_x - hub.position[0], in.player_z - hub.position[2]) >= hub.hub_trigger_radius_m)
        continue;
      const auto localized = in.loc ? in.loc->resolve(hub.display_name) : std::nullopt;
      const ui4hud::HudActivationPromptSpec prompt{.sponsor = localized.value_or(hub.display_name),
                                                   .event_name = "HUB",
                                                   .action_text = "Enter Now",
                                                   .icon_name = "Hub"};
      (void)ui4hud::render_hud_activation_prompt(out_ui, prompt, fw, fh, sc_val);
      return true;
    }
    return false;
  };
  if (!in.show_mode_banner && !check_hub_prompt(cat.festival_hub_triggers)) check_hub_prompt(cat.hubs);
  draw_player_chevron(out_ui, cx, cy, 17.0f * sc_val);
}

}  // namespace carview
