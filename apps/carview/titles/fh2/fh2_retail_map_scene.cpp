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
#include "runtime/game_session.h"
#include "scene_screen.h"
#include "scene_timeline.h"
#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_director.h"
#include "titles/fh2/fh2_freeroam_menus.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "traffic/roads.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using shift::core::iends_with_ascii;
using shift::core::lower_ascii;
using namespace fh2ui;
namespace fh2ui {
void draw_fh2_map_pois_and_player(ui::List& out_ui, const Fh2RetailMenuContext& ctx,
                                  const Fh2RetailUiBridge* retail_bridge,
                                  const std::array<std::array<float, 2>, 6>& hub_uv, int sel_idx, int filter_mode,
                                  float vis_u0, float vis_v0, float vis_u1, float vis_v1, float fw, float fh,
                                  float sc_val) {
  auto uv_to_screen = [&](float u, float v) -> std::array<float, 2> {
    return {((u - vis_u0) / std::max(1e-4f, vis_u1 - vis_u0)) * fw,
            ((v - vis_v0) / std::max(1e-4f, vis_v1 - vis_v0)) * fh};
  };
  const bool have_icons = retail_bridge && retail_bridge->has_icon_sheet_large;
  auto draw_sheet_icon = [&](float sx, float sy, float half_sz, int cx, int cy, uint32_t tint) {
    if (!have_icons) return false;
    out_ui.image(sx - half_sz, sy - half_sz, sx + half_sz, sy + half_sz,
                 map_icon_cell_uv(retail_bridge->icon_sheet_large_uv, cx, cy), tint);
    return true;
  };
  for (const auto& poi : ctx.map_pois) {
    const bool is_hub_or_event = (poi.kind == 0u || poi.kind == 5u || poi.kind == 6u);
    const bool is_collectible = (poi.kind == 1u || poi.kind == 2u || poi.kind == 3u || poi.kind == 4u);
    if ((filter_mode == 1 && !is_hub_or_event) || (filter_mode == 2 && !is_collectible) || poi.kind == 0u) continue;
    float pu = 0.0f, pv = 0.0f;
    if (!fh2_map_world_to_uv(poi.x, poi.z, pu, pv)) continue;
    const auto p = uv_to_screen(pu, pv);
    if (p[0] < 18.0f * sc_val || p[0] > fw - 18.0f * sc_val || p[1] < 72.0f * sc_val || p[1] > fh - 72.0f * sc_val) {
      continue;
    }
    int icx = 5, icy = 0;
    uint32_t fb_col = ui::rgba(255, 255, 255, 240);
    float icon_r = 14.0f * sc_val;
    if (poi.kind == 1u) {
      icx = poi.completed ? 0 : 1;
      icy = 3;
      fb_col = ui::rgba(36, 214, 248, 245);
    } else if (poi.kind == 2u) {
      icx = poi.completed ? 1 : 0;
      icy = 4;
      fb_col = ui::rgba(255, 188, 52, 245);
      icon_r = 16.0f * sc_val;
    } else if (poi.kind == 3u) {
      icx = poi.completed ? 7 : 6;
      icy = 3;
      fb_col = ui::rgba(246, 134, 18, 240);
      icon_r = 12.0f * sc_val;
    } else if (poi.kind == 4u) {
      icx = poi.completed ? 4 : 3;
      icy = 1;
      fb_col = ui::rgba(146, 86, 255, 240);
      icon_r = 12.0f * sc_val;
    } else if (poi.kind == 5u) {
      icx = 1;
      icy = 1;
      fb_col = ui::rgba(255, 206, 46, 250);
      icon_r = 16.0f * sc_val;
    } else if (poi.kind == 6u) {
      icx = 4;
      icy = 2;
      fb_col = ui::rgba(244, 58, 98, 255);
      icon_r = 19.0f * sc_val;
    }
    const uint32_t tint = poi.completed ? ui::rgba(195, 200, 210, 220) : ui::rgba(255, 255, 255, 255);
    if (!draw_sheet_icon(p[0], p[1], icon_r, icx, icy, tint)) {
      out_ui.circle(p[0], p[1], icon_r * 0.55f, ui::rgba(10, 14, 22, 220));
      out_ui.circle(p[0], p[1], icon_r * 0.42f, fb_col);
    }
  }
  for (int i = 0; i < 6; ++i) {
    const auto p = uv_to_screen(hub_uv[size_t(i)][0], hub_uv[size_t(i)][1]);
    if (p[0] < 16.0f * sc_val || p[0] > fw - 16.0f * sc_val || p[1] < 64.0f * sc_val || p[1] > fh - 64.0f * sc_val)
      continue;
    const float icon_r = 18.0f * sc_val;
    out_ui.add_hit(p[0] - icon_r, p[1] - icon_r, p[0] + icon_r, p[1] + icon_r, kFh2HitMapHub, i);
  }
  float pu = hub_uv[size_t(sel_idx)][0];
  float pv = hub_uv[size_t(sel_idx)][1];
  if (std::fabs(ctx.map_player_x) > 1e-2f || std::fabs(ctx.map_player_z) > 1e-2f) {
    (void)fh2_map_world_to_uv(double(ctx.map_player_x), double(ctx.map_player_z), pu, pv);
  }
  const auto pp = uv_to_screen(pu, pv);
  if (pp[0] >= 12.0f * sc_val && pp[0] <= fw - 12.0f * sc_val && pp[1] >= 56.0f * sc_val &&
      pp[1] <= fh - 56.0f * sc_val) {
    if (!draw_sheet_icon(pp[0], pp[1], 15.0f * sc_val, 2, 3, ui::rgba(255, 224, 72, 255))) {
      out_ui.circle(pp[0], pp[1], 8.5f * sc_val, ui::rgba(255, 206, 48, 245));
      out_ui.line(pp[0], pp[1] - 6.0f * sc_val, pp[0] - 4.5f * sc_val, pp[1] + 4.0f * sc_val, 2.2f * sc_val,
                  ui::rgba(16, 20, 28, 255));
      out_ui.line(pp[0], pp[1] - 6.0f * sc_val, pp[0] + 4.5f * sc_val, pp[1] + 4.0f * sc_val, 2.2f * sc_val,
                  ui::rgba(16, 20, 28, 255));
    }
  }
}

bool draw_fh2_map_scene_chrome(const Fh2RetailMenuContext& ctx, const SceneFrame& f, float fw, float fh,
                               ui::List& out_ui) {
  SceneScreen sc("H_MAP");
  if (!sc.ok()) return false;
  const SceneDraw& sd = sc.scene();
  sc.bindings().fit_text = false;
  if (const fh1::UiScene* raw_sc = sd.scene()) {
    for (size_t ni = 0; ni < raw_sc->nodes.size(); ++ni) {
      const int oi = raw_sc->nodes[ni].object_index;
      if (oi < 0 || size_t(oi) >= raw_sc->objects.size()) continue;
      const auto& obj = raw_sc->objects[size_t(oi)];
      if (obj.kind != fh1::UiObjectKind::kModel || obj.name == "ButtonGrad") continue;
      const auto r = sd.rect(int(ni));
      if (std::fabs(r[2] - r[0]) > 700.0f && std::fabs(r[3] - r[1]) > 380.0f) sc.hide(int(ni));
    }
  }
  if (const int ov = sc.node("MAP_OVERLAY"); ov >= 0) {
    sc.show(ov, 1.0f);
    sc.hide(child(sd, ov, "CURSOR_WINDOW"));
    sc.hide(child(sd, ov, "CURSOR"));
    sc.hide(child(sd, ov, "CURSOR_SNAP"));
    sc.hide(child(sd, ov, "CONTEXT_POPUP"));
    sc.hide(child(sd, ov, "STATISTICS"));
    if (const int det = child(sd, ov, "DETAIL"); det >= 0) {
      for (int c : sd.children_of(det)) sc.hide(c);
    }
  }
  prepare_inline_button_bar(sc, sc.node("ButtonBar"));
  bind_anthem_player_bar(sc, sc.node("PlayerBar"), ctx);
  sc.hide(sc.node("Tip"));
  return sc.draw(out_ui, f) > 0;
}

bool draw_fh2_map_scene(Renderer* renderer, Ui4GpuBridge& bridge, MultiGameUi4Host& ui4_host,
                        const shift::ui::UiViewModel& vm, const Fh2RetailMenuContext& ctx, float fw, float fh,
                        ui::List& out_ui) {
  (void)vm;
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const float sc_val = f.s;
  bool drew_bg = false;

  out_ui.rect(0.0f, 0.0f, fw, fh, ui::rgba(14, 28, 44, 255));

  const auto& mstate = ui4_host.fh2_map_state();
  const int sel_idx = std::clamp(mstate.selected_hub_idx, 0, 5);
  const float pan_u = std::clamp(mstate.pan_u, -0.35f, 0.35f);
  const float pan_v = std::clamp(mstate.pan_v, -0.35f, 0.35f);
  const int filter_mode = std::clamp(mstate.filter_mode, 0, 2);

  static constexpr std::array<const char*, 6> kHubKeys = {
      "sisteron", "saint_martin", "nice", "castelletto", "san_giovanni", "montellino",
  };
  const auto& cat = shift::games::fh2::Fh2Catalog::active_or_canonical();
  std::array<std::array<float, 2>, 6> hub_uv{};
  for (size_t i = 0; i < kHubKeys.size(); ++i) {
    float hu = 0.5f, hv = 0.5f;
    if (const auto* h = cat.find_hub_by_key(kHubKeys[i])) {
      (void)fh2_map_world_to_uv(h->position[0], h->position[2], hu, hv);
    }
    hub_uv[i] = {std::clamp(hu, 0.02f, 0.98f), std::clamp(hv, 0.02f, 0.98f)};
  }

  const auto mf = fh2_default_map_framing(mstate.zoom, pan_u, pan_v);
  const float center_u = mf[0];
  const float center_v = mf[1];
  const float half_u = mf[2];
  const float half_v = mf[3];
  const float vis_u0 = center_u - half_u;
  const float vis_u1 = center_u + half_u;
  const float vis_v0 = center_v - half_v;
  const float vis_v1 = center_v + half_v;

  auto uv_to_screen = [&](float u, float v) -> std::array<float, 2> {
    const float nu = (u - vis_u0) / std::max(1e-4f, vis_u1 - vis_u0);
    const float nv = (v - vis_v0) / std::max(1e-4f, vis_v1 - vis_v0);
    return {nu * fw, nv * fh};
  };

  auto retail_bridge = fh2ui::active_bridge();
  if (retail_bridge) {
    ensure_map_profiles_loaded(*retail_bridge, ctx.vfs);
    ensure_map_icon_sheets_loaded(*retail_bridge, ctx.vfs, ctx.lang);
    std::array<float, 4> vp_uv{};
    if (update_map_viewport_composite(*retail_bridge, ctx.vfs, vis_u0, vis_v0, vis_u1, vis_v1, vp_uv)) {
      out_ui.image(0.0f, 0.0f, fw, fh, vp_uv, ui::rgba(255, 255, 255, 255));
      drew_bg = true;
    }
  }
  if (!drew_bg && ctx.vfs) {
    const Ui4AtlasSlot map_slot =
        bridge.resolve_horizon_sprite(renderer, *ctx.vfs, "Map/background/low-0-0.xds", 1024u);
    if (map_slot.valid) {
      const std::array<float, 4> cropped = {
          map_slot.uv[0] + vis_u0 * (map_slot.uv[2] - map_slot.uv[0]),
          map_slot.uv[1] + vis_v0 * (map_slot.uv[3] - map_slot.uv[1]),
          map_slot.uv[0] + vis_u1 * (map_slot.uv[2] - map_slot.uv[0]),
          map_slot.uv[1] + vis_v1 * (map_slot.uv[3] - map_slot.uv[1]),
      };
      out_ui.image(0.0f, 0.0f, fw, fh, cropped, ui::rgba(255, 255, 255, 255));
      drew_bg = true;
    }
  }

  // Subtle top/bottom vignette so H_MAP's PlayerBar and ButtonBar stay legible.
  draw_fh2_map_roads_and_player(out_ui, ctx, vis_u0, vis_v0, vis_u1, vis_v1, fw, fh, sc_val);
  out_ui.fullscreen_band(0.0f, 0.0f, fw, 92.0f * sc_val, ui::rgba(8, 12, 20, 130), ui::rgba(8, 12, 20, 0));
  out_ui.fullscreen_band(0.0f, fh - 96.0f * sc_val, fw, fh, ui::rgba(8, 12, 20, 0), ui::rgba(8, 12, 20, 115));

  // GPS route polyline projected through fh2_map_world_to_uv().
  if (ctx.gps_route.size() >= 2u) {
    const uint32_t glow_col = ui::rgba(24, 212, 255, 120);
    const uint32_t core_col = ui::rgba(88, 238, 255, 252);
    for (size_t i = 1; i < ctx.gps_route.size(); ++i) {
      float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
      if (!fh2_map_world_to_uv(ctx.gps_route[i - 1][0], ctx.gps_route[i - 1][1], u0, v0) ||
          !fh2_map_world_to_uv(ctx.gps_route[i][0], ctx.gps_route[i][1], u1, v1)) {
        continue;
      }
      const auto p0 = uv_to_screen(u0, v0);
      const auto p1 = uv_to_screen(u1, v1);
      if ((p0[0] < -24.0f && p1[0] < -24.0f) || (p0[0] > fw + 24.0f && p1[0] > fw + 24.0f) ||
          (p0[1] < -24.0f && p1[1] < -24.0f) || (p0[1] > fh + 24.0f && p1[1] > fh + 24.0f)) {
        continue;
      }
      out_ui.line(p0[0], p0[1], p1[0], p1[1], 7.0f * sc_val, glow_col);
      out_ui.line(p0[0], p0[1], p1[0], p1[1], 3.0f * sc_val, core_col);
    }
  }

  draw_fh2_map_pois_and_player(out_ui, ctx, retail_bridge.get(), hub_uv, sel_idx, filter_mode, vis_u0, vis_v0, vis_u1,
                               vis_v1, fw, fh, sc_val);
  const bool drew_chrome = draw_fh2_map_scene_chrome(ctx, f, fw, fh, out_ui);
  return drew_bg || drew_chrome;
}

void draw_fh2_map_cursor_and_ft_modal(const Fh2RetailMenuContext& ctx, const Fh2FreeroamUiFlowState& flow,
                                      const std::array<float, 4>& vis_uv, bool route_active, float fw, float fh,
                                      ui::List& out_ui) {
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const float s = f.s;
  const float du = std::max(1e-4f, vis_uv[2] - vis_uv[0]);
  const float dv = std::max(1e-4f, vis_uv[3] - vis_uv[1]);
  const float cu = flow.map_snapped ? flow.map_snapped_u : flow.map_cursor.u();
  const float cv = flow.map_snapped ? flow.map_snapped_v : flow.map_cursor.v();
  const float sx = ((cu - vis_uv[0]) / du) * fw;
  const float sy = ((cv - vis_uv[1]) / dv) * fh;
  const float cx_canvas = (sx - f.ox) / std::max(1e-4f, f.s);
  const float cy_canvas = (sy - f.oy) / std::max(1e-4f, f.s);

  // Drive native H_MAP MAP_OVERLAY cursor / lock-on / context popup nodes.
  SceneScreen sc("H_MAP");
  if (sc.ok()) {
    const SceneDraw& sd = sc.scene();
    sc.bindings().fit_text = false;
    const int ov = sc.node("MAP_OVERLAY");
    if (ov >= 0) {
      sc.show(ov, 1.0f);
      sc.hide(child(sd, ov, "CURSOR_WINDOW"));
      sc.hide(child(sd, ov, "STATISTICS"));
      sc.hide(child(sd, ov, "DETAIL"));
      const int cur_n = child(sd, ov, "CURSOR");
      const int snap_n = child(sd, ov, "CURSOR_SNAP");
      const int pop_n = child(sd, ov, "CONTEXT_POPUP");
      if (flow.map_snapped && flow.map_snapped_is_hub) {
        sc.hide(cur_n);
        if (snap_n >= 0) {
          ui4kit::show_subtree_raised(sc, snap_n, 1.0f);
          const auto p = sd.at(snap_n);
          sc.at(snap_n).dx = cx_canvas - p[0];
          sc.at(snap_n).dy = cy_canvas - p[1];
        }
        if (pop_n >= 0) {
          ui4kit::show_subtree_raised(sc, pop_n, 1.0f);
          sc.hide(child(sd, pop_n, "InfoBoxClass"));
          const int ib = child(sd, pop_n, "InfoBox");
          std::string tip = flow.map_snapped_title;
          if (!flow.map_snapped_sub1.empty()) tip += "\n" + flow.map_snapped_sub1;
          if (!flow.map_snapped_sub2.empty()) tip += "\n" + flow.map_snapped_sub2;
          sc.text(sd.find("TEXT_INFO", ib >= 0 ? ib : pop_n), tip);
          const auto pp = sd.at(pop_n);
          sc.at(pop_n).dx = std::clamp(cx_canvas, 130.0f, 1130.0f) - pp[0];
          sc.at(pop_n).dy = std::max(120.0f, cy_canvas - 72.0f) - pp[1];
        }
      } else {
        sc.hide(snap_n);
        sc.hide(pop_n);
        if (cur_n >= 0) {
          ui4kit::show_subtree_raised(sc, cur_n, 1.0f);
          const auto p = sd.at(cur_n);
          sc.at(cur_n).dx = cx_canvas - p[0];
          sc.at(cur_n).dy = cy_canvas - p[1];
        }
      }
      (void)sc.draw(out_ui, f, ov);
    }
  }
  if (flow.map_snapped && flow.map_snapped_is_hub) {
    const float pw = 29.0f * s, ph = 36.0f * s;
    std::array<float, 4> huv{};
    if (carview::ui_texture("T:UI4/Anthem/HudEventIcons/Hub", huv)) {
      out_ui.image(sx - pw, sy - ph * 1.95f, sx + pw, sy + ph * 0.05f, huv, ui::rgba(255, 255, 255, 255));
    }
  }

  if (flow.ft_confirm_open) {
    ui4kit::ModalSpec ms{};
    ms.title = "FAST TRAVEL";
    const std::string cost_line =
        (flow.ft_confirm_cost_cr <= 0) ? "free?" : (format_credits(flow.ft_confirm_cost_cr) + " credits?");
    ms.message = "Are you sure you want to fast travel here for " + cost_line;
    ms.prompts = {{"A", "Ok"}, {"B", "Cancel"}};
    (void)ui4kit::draw_retail_message_modal(out_ui, ms, fw, fh, 1.0f / 60.0f);
    return;
  }

  std::vector<std::pair<std::string, std::string>> prompts;
  prompts.push_back({"A", route_active ? "Clear Route" : "Set Route"});
  prompts.push_back({"B", "Exit Map"});
  if (flow.map_snapped_is_hub || ctx.fast_travel_free) {
    const std::string ft_lbl = (ctx.fast_travel_cost_cr <= 0)
                                   ? "Fast Travel (Free)"
                                   : ("Fast Travel (" + format_credits(ctx.fast_travel_cost_cr) + " Cr)");
    prompts.push_back({"X", ft_lbl});
  }
  prompts.push_back({"LB", "Filter"});
  draw_fh2_help_bar(out_ui, fw, fh, prompts);
}

}  // namespace fh2ui

void Fh2SessionDirector::update_world_map_cursor(GameSession& s, float dt_sec) {
  auto& ms = s.sys.ui4_host.fh2_map_state();
  auto& fu = freeroam_ui_;
  if (!fu.map_cursor.initialized()) {
    float pu = 0.4210f, pv = 0.3812f;
    if (!s.sys.vehicles.empty()) {
      const drive::Vec3 p0 = s.sys.vehicles[0]->position();
      (void)fh2_map_world_to_uv(p0.x, p0.z, pu, pv);
    }
    fu.map_cursor.reset(pu, pv);
    ms.pan_u = 0.0f;
    ms.pan_v = 0.0f;
  }
  MapCursorParams params{};
  // Calibrated to retail Xbox 360 FH2 H_MAP isotropic cursor speed and playable landmass bounds
  // (matches both Slice 4 Top-Right -> Montellino and Slice 6 Bottom-Left -> Nice Massena snaps).
  params.pan_speed_u_per_s = 0.2296f;
  params.pan_speed_v_per_s = 0.2512f;
  params.min_u = 0.1029f;
  params.max_u = 0.9270f;
  params.min_v = 0.2129f;
  params.max_v = 0.7871f;
  params.snap_radius_px = 64.0f;
  params.follow_margin_x = 0.18f;
  params.follow_margin_y = 0.18f;
  if (!fu.ft_confirm_open) {
    fu.map_cursor.step(map_stick_x_, map_stick_y_, dt_sec, params);
  }
  const float eff_zoom = std::clamp((ms.zoom <= 1.01f) ? 1.51f : ms.zoom, 1.0f, 2.6f);
  const float base_hu = 0.5f / eff_zoom;
  const float base_hv = base_hu * 0.9375f;
  const auto vis_uv = fu.map_cursor.update_viewport(1.0f, base_hu, base_hv, params);
  const float cam_u = 0.5f * (vis_uv[0] + vis_uv[2]);
  const float cam_v = 0.5f * (vis_uv[1] + vis_uv[3]);
  ms.pan_u = std::clamp(cam_u - 0.4210f, -0.35f, 0.35f);
  ms.pan_v = std::clamp(cam_v - 0.3812f, -0.35f, 0.35f);

  const auto mf = fh2_default_map_framing(ms.zoom, ms.pan_u, ms.pan_v);
  const std::array<float, 4> exact_vis = {mf[0] - mf[2], mf[1] - mf[3], mf[0] + mf[2], mf[1] + mf[3]};
  const auto& cat = fh2_session_ ? fh2_session_->catalog() : shift::games::fh2::Fh2Catalog::active_or_canonical();
  struct HubPin {
    std::string name;
    const char* sub1;
    std::string sub2;
    double wx;
    double wz;
    int map_hub_idx;
  };
  static constexpr std::array<const char*, 6> kOrderedKeys = {
      "sisteron", "saint_martin", "nice", "castelletto", "san_giovanni", "montellino",
  };
  std::vector<HubPin> pins;
  pins.reserve(kOrderedKeys.size() + cat.festival_hub_triggers.size());
  for (int i = 0; i < int(kOrderedKeys.size()); ++i) {
    if (const auto* h = cat.find_hub_by_key(kOrderedKeys[size_t(i)])) {
      const int total = !h->event_ids.empty() ? int(h->event_ids.size()) : 8;
      int done = 0;
      if (fh2_session_ && !h->event_ids.empty()) {
        const auto& done_ids = fh2_session_->road_trip().completed_championship_ids();
        for (int64_t eid : h->event_ids)
          if (done_ids.count(eid) > 0u) ++done;
      }
      pins.push_back({shift::core::upper_ascii(h->display_name), "Destination Progress",
                      std::to_string(done) + "/" + std::to_string(total) + " Events", h->position[0], h->position[2],
                      i});
    }
  }
  for (const auto& f : cat.festival_hub_triggers) {
    pins.push_back(
        {shift::core::upper_ascii(f.display_name), "Horizon Festival", "6/6 Events", f.position[0], f.position[2], 3});
  }
  std::vector<MapCursorPoi> pois;
  pois.reserve(pins.size());
  for (int i = 0; i < int(pins.size()); ++i) {
    float hu = 0.5f, hv = 0.5f;
    if (fh2_map_world_to_uv(pins[size_t(i)].wx, pins[size_t(i)].wz, hu, hv)) {
      pois.push_back({hu, hv, i, true});
    }
  }
  const float fw = float(std::max<uint32_t>(1u, s.fb_w));
  const float fh = float(std::max<uint32_t>(1u, s.fb_h));
  const auto snap = fu.map_cursor.snap_to_poi(pois, exact_vis, fw, fh, params);
  fu.map_snapped = snap.snapped;
  fu.map_snapped_is_hub = snap.snapped && snap.poi_id >= 0 && snap.poi_id < int(pins.size());
  if (fu.map_snapped_is_hub) {
    const auto& hp = pins[size_t(snap.poi_id)];
    fu.map_snapped_hub_idx = hp.map_hub_idx;
    fu.map_snapped_u = snap.snap_u;
    fu.map_snapped_v = snap.snap_v;
    fu.map_snapped_wx = hp.wx;
    fu.map_snapped_wz = hp.wz;
    fu.map_snapped_title = hp.name;
    fu.map_snapped_sub1 = hp.sub1;
    fu.map_snapped_sub2 = hp.sub2;
    ms.selected_hub_idx = hp.map_hub_idx;
  } else {
    fu.map_snapped_hub_idx = -1;
    fu.map_snapped_u = fu.map_cursor.u();
    fu.map_snapped_v = fu.map_cursor.v();
    (void)fh2_map_uv_to_world(fu.map_snapped_u, fu.map_snapped_v, fu.map_snapped_wx, fu.map_snapped_wz);
  }
}

void Fh2SessionDirector::draw_world_map_cursor_and_modals(const GameSession& s, float fw, float fh,
                                                          ui::List& out_ui) const {
  const auto& ms = s.sys.ui4_host.fh2_map_state();
  const auto mf =
      fh2_default_map_framing(ms.zoom, std::clamp(ms.pan_u, -0.35f, 0.35f), std::clamp(ms.pan_v, -0.35f, 0.35f));
  const std::array<float, 4> vis_uv = {mf[0] - mf[2], mf[1] - mf[3], mf[0] + mf[2], mf[1] + mf[3]};
  const Fh2RetailMenuContext mctx = build_retail_menu_ctx(s, s.vfx_time);
  fh2ui::draw_fh2_map_cursor_and_ft_modal(mctx, freeroam_ui_, vis_uv, map_waypoint_active_, fw, fh, out_ui);
}

}  // namespace carview
