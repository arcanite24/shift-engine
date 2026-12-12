#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "freeroam/tunables.h"
#include "race/route_grid_builder.h"
#include "runtime/game_session.h"
#include "scene_screen.h"
#include "titles/fh2/fh2_director.h"
#include "titles/fh2/fh2_freeroam_menus.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
using namespace fh2ui;
namespace fh2ui {
bool map_poi_visible(const Fh2RetailMenuContext& ctx, const Fh2RetailMapPoi& poi, int filter) {
  return fh2_map_icon_visible(filter, poi.kind) &&
         (!ctx.map_reveal || poi.reveal_event_id == 0 ||
          (ctx.map_reveal->started && !ctx.map_reveal->hides(poi.reveal_event_id)));
}

bool marker_on_screen(float x, float y, float width, float height, float scale) {
  return x >= 0.0f && x <= width && y >= 56.0f * scale && y <= height - 56.0f * scale;
}

void update_map_course_preview(const GameSession& s, Fh2FreeroamUiFlowState& flow, int route_id) {
  if (flow.map_preview_route_id == route_id) return;
  flow.map_preview_route_id = route_id;
  flow.map_course_preview = race::load_route_polyline_xz(s.vfs, route_id, "Anthem", "Ribbon_00");
}

void advance_arrival_reveal(const Fh2RetailMenuContext& ctx, Fh2FreeroamUiFlowState& flow, float dt) {
  const auto bridge = active_bridge();
  if (!ctx.map_reveal || !bridge) return;
  ensure_map_profiles_loaded(*bridge, ctx.vfs);
  const auto timeline = bridge->full_profile.reveals.find("discover_atrani_events");
  auto& reveal = flow.map_reveal;
  if (timeline == bridge->full_profile.reveals.end()) {
    reveal.started = true;
    return;
  }
  if (!reveal.started)
    for (const auto& poi : ctx.map_pois)
      if (poi.reveal_event_id > 0) reveal.pending.push_back({poi.reveal_event_id, {poi.x, poi.altitude, poi.z}});
  if (const auto cursor = reveal.step(timeline->second, dt)) {
    float u, v;
    if (fh2_map_world_to_uv((*cursor)[0], (*cursor)[1], u, v)) flow.map_cursor.reset(u, v);
  }
}

const MapActivityIcon* authored_marker(const MapProfileStyle& profile, const Fh2RetailMapPoi& poi) {
  static constexpr std::array<std::pair<const char*, const char*>, 9> activity_keys = {
      std::pair{"destinationarea", "destinationarea"},
      {"speed_camera_discovered", "speed_camera_completed"},
      {"barnfind", "barnfind_collected"},
      {"flyer_credits_a", "flyer_collected"},
      {"flyer_fasttravel", "flyer_fast_collected"},
      {"bucket_list_slot", "bucket_list_slot"},
      {"destinationarea", "destinationarea"},
      {"average_speed_camera_discovered", "average_speed_camera_completed"},
      {"race", "race"},
  };
  if (poi.kind >= activity_keys.size()) return nullptr;
  const auto& keys = activity_keys[poi.kind];
  const auto key = poi.activity_type.empty() ? (poi.completed ? keys.second : keys.first) : poi.activity_type;
  const auto icon = profile.activity_icons.find(std::string(key));
  return icon != profile.activity_icons.end() ? &icon->second : nullptr;
}

void load_map_controls(const GameSession& s, Fh2FreeroamUiFlowState& flow, Fh2WorldMapState& map) {
  std::vector<uint8_t> bytes;
  shift::vfs::StreamingZipArchive archive;
  if (!s.vfs.read_file("media/gametunablesettings/GlobalRegistry.xml", bytes) &&
      archive.open(s.vfs, "media/gametunablesettings.zip"))
    (void)archive.read_member("GlobalRegistry.xml", bytes);
  freeroam::Registry registry;
  if (!bytes.empty())
    (void)freeroam::parse_registry({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, registry, nullptr);
  auto get = [&registry](std::string_view field, float fallback) {
    const float value = float(registry.get(field, fallback));
    return std::isfinite(value) && value > 0.0f ? value : fallback;
  };
  MapZoomParams zoom;
  zoom.min_scale = get("UI/Map/Cursor_Zoom_Min", zoom.min_scale);
  zoom.max_scale = std::max(zoom.min_scale, get("UI/Map/Cursor_Zoom_Max", zoom.max_scale));
  zoom.default_scale = get("UI/Map/Zoom_Default", zoom.default_scale);
  zoom.speed = get("UI/Map/Zoom_Speed", zoom.speed);
  zoom.spring = get("UI/Map/Zoom_Inertia_Spring", zoom.spring);
  zoom.damping = get("UI/Map/Zoom_Inertia_Damping", zoom.damping);
  flow.map_zoom.reset(zoom);
  flow.map_cursor_m = get("UI/Map/cursorSize", flow.map_cursor_m);
  flow.map_cursor_reference_m = get("UI/Map/cursorSizeDistance", flow.map_cursor_reference_m);
  flow.map_cursor_anark_size = get("UI/Map/cursorAnarkSize", flow.map_cursor_anark_size);
  flow.map_camera_distance_m = {get("UI/Map/Map_Distance_Min", 500.0f), get("UI/Map/Map_Distance_Max", 9000.0f)};
  flow.map_cursor_params.stick_power = get("UI/Map/Input_Linearity", flow.map_cursor_params.stick_power);
  flow.map_cursor_params.snap_radius_px = 1280.0f * get("UI/Map/contextSnapSize", 0.02f);
  map.frame_uv = fh2_map_content_uv();
  auto [left, top, right, bottom] = map.frame_uv;
  const auto edge = [&registry](std::string_view name) {
    return registry.get(name, std::numeric_limits<double>::quiet_NaN());
  };
  if (fh2_map_world_to_uv(edge("UI/Map/ViewEdgeLeft"), edge("UI/Map/ViewEdgeTop"), left, top) &&
      fh2_map_world_to_uv(edge("UI/Map/ViewEdgeRight"), edge("UI/Map/ViewEdgeBottom"), right, bottom)) {
    const auto& art = map.frame_uv;
    const std::array frame{std::max(left, art[0]), std::max(top, art[1]), std::min(right, art[2]),
                           std::min(bottom, art[3])};
    if (frame[0] < frame[2] && frame[1] < frame[3]) map.frame_uv = frame;
  }
  flow.map_tuning_loaded = true;
}

void draw_fh2_map_pois_and_player(ui::List& out_ui, const Fh2RetailMenuContext& ctx,
                                  const Fh2RetailUiBridge* retail_bridge, int filter_mode,
                                  const std::array<float, 4>& viewport, float fw, float fh, float sc_val) {
  const auto bounds = fh2_map_bounds();
  std::vector<std::pair<const Fh2RetailMapPoi*, const MapActivityIcon*>> ordered;
  ordered.reserve(ctx.map_pois.size());
  for (const auto& poi : ctx.map_pois) {
    if (!map_poi_visible(ctx, poi, filter_mode)) continue;
    const auto* icon = retail_bridge && retail_bridge->has_icon_sheet_large
                           ? authored_marker(retail_bridge->full_profile, poi)
                           : nullptr;
    ordered.emplace_back(&poi, icon);
  }
  std::ranges::stable_sort(ordered, {}, [](const auto& pin) { return pin.second ? pin.second->sort_order : -1; });
  for (const auto& [marker, icon] : ordered) {
    const auto& poi = *marker;
    float u = 0.0f, v = 0.0f;
    if (!world_to_map_uv(bounds, poi.x, poi.z, u, v)) continue;
    const auto [x, y] = map_uv_to_screen(viewport, u, v, fw, fh);
    if (!marker_on_screen(x, y, fw, fh, sc_val)) continue;
    if (poi.hub_index >= 0) {
      const float r = 18.0f * sc_val;
      out_ui.add_hit(x - r, y - r, x + r, y + r, kFh2HitMapHub, poi.hub_index);
    }
    if (icon) {
      const float r = icon->size * sc_val * 0.5f;
      const auto c = icon->color;
      out_ui.image(x - r * icon->w, y - r * icon->h, x + r * icon->w, y + r * icon->h,
                   icon->atlas_uv(retail_bridge->icon_sheet_large_uv), ui::rgba(c.r, c.g, c.b, c.a));
    } else {
      out_ui.circle(x, y, 5.0f * sc_val, ui::rgba(255, 224, 72, 255));
    }
  }
  float pu = 0.0f, pv = 0.0f;
  if (!world_to_map_uv(bounds, ctx.map_player_x, ctx.map_player_z, pu, pv)) return;
  const auto pp = map_uv_to_screen(viewport, pu, pv, fw, fh);
  if (pp[0] >= 12.0f * sc_val && pp[0] <= fw - 12.0f * sc_val && pp[1] >= 56.0f * sc_val &&
      pp[1] <= fh - 56.0f * sc_val) {
    out_ui.circle(pp[0], pp[1], 8.5f * sc_val, ui::rgba(255, 206, 48, 245));
    out_ui.line(pp[0], pp[1] - 6.0f * sc_val, pp[0] - 4.5f * sc_val, pp[1] + 4.0f * sc_val, 2.2f * sc_val,
                ui::rgba(16, 20, 28, 255));
    out_ui.line(pp[0], pp[1] - 6.0f * sc_val, pp[0] + 4.5f * sc_val, pp[1] + 4.0f * sc_val, 2.2f * sc_val,
                ui::rgba(16, 20, 28, 255));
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

bool draw_fh2_map_scene(Renderer*, Ui4GpuBridge&, MultiGameUi4Host& ui4_host, const shift::ui::UiViewModel&,
                        const Fh2RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui) {
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const float sc_val = f.s;
  bool drew_bg = false;

  out_ui.fullscreen_backdrop(0.0f, 0.0f, fw, fh, ui::rgba(14, 28, 44, 255));

  const auto& mstate = ui4_host.fh2_map_state();
  const int filter_mode = std::clamp(mstate.filter_mode, 0, 2);

  const auto viewport = fh2_map_viewport(mstate, fw / fh);
  const auto [vis_u0, vis_v0, vis_u1, vis_v1] = viewport;

  auto retail_bridge = fh2ui::active_bridge();
  if (retail_bridge) {
    ensure_map_profiles_loaded(*retail_bridge, ctx.vfs);
    ensure_map_icon_sheets_loaded(*retail_bridge, ctx.vfs, ctx.lang);
    drew_bg = draw_fh2_map_background(out_ui, *retail_bridge, ctx.vfs, viewport, fw, fh);
  }
  const auto& profile = retail_bridge ? retail_bridge->full_profile : default_minimap_profile();
  draw_fh2_map_roads(out_ui, ctx, vis_u0, vis_v0, vis_u1, vis_v1, fw, fh, sc_val, profile);
  out_ui.fullscreen_band(0.0f, 0.0f, fw, 92.0f * sc_val, ui::rgba(8, 12, 20, 130), ui::rgba(8, 12, 20, 0));
  out_ui.fullscreen_band(0.0f, fh - 96.0f * sc_val, fw, fh, ui::rgba(8, 12, 20, 0), ui::rgba(8, 12, 20, 115));

  const auto bounds = fh2_map_bounds();
  if (ctx.map_course_preview)
    draw_map_polyline(out_ui, *ctx.map_course_preview, profile.track, bounds, viewport, fw, fh);
  draw_map_polyline(out_ui, ctx.gps_route, profile.route, bounds, viewport, fw, fh);
  if (ctx.gps_route.size() >= 2u && bounds.width_x > 0.0) {
    const float pixels_per_meter = fw / ((vis_u1 - vis_u0) * float(bounds.width_x));
    const auto& icon = profile.endpoint;
    float u = 0.0f, v = 0.0f;
    const auto& destination = ctx.gps_route.back();
    if (retail_bridge && retail_bridge->has_icon_sheet_large && icon.valid() &&
        fh2_map_world_to_uv(destination[0], destination[1], u, v) && u >= vis_u0 && u <= vis_u1 && v >= vis_v0 &&
        v <= vis_v1) {
      const auto [x, y] = map_uv_to_screen(viewport, u, v, fw, fh);
      const float r = 0.5f * icon.size * pixels_per_meter;
      const auto c = icon.color;
      out_ui.image(x - r, y - r, x + r, y + r,
                   map_icon_cell_uv(retail_bridge->icon_sheet_large_uv, icon.cell_x, icon.cell_y),
                   ui::rgba(c.r, c.g, c.b, c.a));
    }
  }

  draw_fh2_map_pois_and_player(out_ui, ctx, retail_bridge.get(), filter_mode, viewport, fw, fh, sc_val);
  const bool drew_chrome = draw_fh2_map_scene_chrome(ctx, f, fw, fh, out_ui);
  return drew_bg || drew_chrome;
}

void draw_fh2_map_cursor_and_ft_modal(const Fh2RetailMenuContext& ctx, const Fh2FreeroamUiFlowState& flow,
                                      const std::array<float, 4>& vis_uv, bool route_active, bool can_travel, float fw,
                                      float fh, ui::List& out_ui) {
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const float cu = flow.map_snapped ? flow.map_snapped_u : flow.map_cursor.u();
  const float cv = flow.map_snapped ? flow.map_snapped_v : flow.map_cursor.v();
  const auto [sx, sy] = map_uv_to_screen(vis_uv, cu, cv, fw, fh);
  const auto [near_m, far_m] = flow.map_camera_distance_m;
  const float distance = std::lerp(near_m, far_m, std::clamp(flow.map_zoom.authored_scale(), 0.0f, 1.0f));
  // Match the visible footprint within the authored 1000px cursor window.
  const float footprint = flow.map_snapped ? 90.0f * 124.0f / 128.0f : 81.0f;
  const float r = 0.5f * f.s * (1000.0f * footprint / flow.map_cursor_anark_size) * flow.map_cursor_m *
                  (0.75f / distance + 0.25f / flow.map_cursor_reference_m);
  out_ui.frame(sx - r, sy - r, sx + r, sy + r, ui::rgba(12, 16, 22), 4.0f * f.s, 4.0f * f.s);
  out_ui.frame(sx - r, sy - r, sx + r, sy + r, ui::rgba(255, 255, 255), 2.0f * f.s, 4.0f * f.s);
  if (flow.map_snapped && !flow.map_snapped_title.empty()) {
    ui::TextStyle style{.size = 16.0f * f.s, .keep_case = true};
    const float pad = 8.0f * f.s;
    const float text_w = ui::List::measure(flow.map_snapped_title, style);
    if (text_w > fw - 4.0f * pad) style.size *= (fw - 4.0f * pad) / text_w;
    const float width = ui::List::measure(flow.map_snapped_title, style) + 2.0f * pad;
    const float top = std::max(48.0f * f.s, sy - r - style.size - 3.0f * pad);
    const float left = std::clamp(sx - width * 0.5f, pad, fw - pad - width);
    out_ui.rect(left, top, left + width, top + style.size + 2.0f * pad, ui::rgba(14, 20, 28, 245), 4.0f * f.s);
    out_ui.text(left + pad, top + pad, flow.map_snapped_title, style);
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
  if (can_travel && !flow.map_first_discovery_open) {
    const std::string ft_lbl = (ctx.fast_travel_cost_cr <= 0)
                                   ? "Fast Travel (Free)"
                                   : ("Fast Travel (" + format_credits(ctx.fast_travel_cost_cr) + " Cr)");
    prompts.push_back({"X", ctx.credits >= ctx.fast_travel_cost_cr
                                ? ft_lbl
                                : "Need " + format_credits(ctx.fast_travel_cost_cr) + " Cr"});
  }
  if (!flow.map_first_discovery_open && !flow.map_destination_arrival_open) prompts.push_back({"LB", "Filter"});
  prompts.push_back({"LT", "Zoom Out"});
  prompts.push_back({"RT", "Zoom In"});
  draw_fh2_help_bar(out_ui, fw, fh, prompts);
}

}  // namespace fh2ui

void Fh2SessionDirector::update_world_map_cursor(GameSession& s, float dt_sec) {
  auto& ms = s.sys.ui4_host.fh2_map_state();
  auto& fu = freeroam_ui_;
  auto& params = fu.map_cursor_params;
  if (!fu.map_tuning_loaded) load_map_controls(s, fu, ms);
  if (!fu.map_cursor_params_loaded && fh2_session_ && fh2_session_->navigation().ready()) {
    const auto area = fh2_session_->navigation().nav().cursor_area_bounds();
    if (!area || (fh2_map_world_to_uv((*area)[0], (*area)[3], params.min_u, params.min_v) &&
                  fh2_map_world_to_uv((*area)[1], (*area)[2], params.max_u, params.max_v))) {
      fu.map_cursor_params_loaded = true;
    }
  }
  if (!fu.map_cursor.initialized() || fu.map_cursor.u() < params.min_u || fu.map_cursor.u() > params.max_u ||
      fu.map_cursor.v() < params.min_v || fu.map_cursor.v() > params.max_v) {
    auto [pu, pv] = kFh2MapCenter;
    if (!s.sys.vehicles.empty()) {
      const drive::Vec3 p0 = s.sys.vehicles[0]->position();
      (void)fh2_map_world_to_uv(p0.x, p0.z, pu, pv);
    }
    fu.map_cursor.reset(std::clamp(pu, params.min_u, params.max_u), std::clamp(pv, params.min_v, params.max_v));
    ms.pan_u = 0.0f;
    ms.pan_v = 0.0f;
  }
  if (!fu.ft_confirm_open) {
    fu.map_cursor.step(map_stick_x_, map_stick_y_, dt_sec, params);
    ms.zoom = fu.map_zoom.step(fu.map_zoom_triggers[1] - fu.map_zoom_triggers[0], dt_sec);
  }
  const auto map_ctx = build_retail_menu_ctx(s, s.vfx_time);
  advance_arrival_reveal(map_ctx, fu, dt_sec);
  const auto [half_u, half_v] =
      fh2_map_half_size(ms.zoom, float(std::max(1u, s.fb_w)) / float(std::max(1u, s.fb_h)), ms.frame_uv);
  const auto vis_uv = fu.map_cursor.update_viewport(half_u, half_v, params, ms.frame_uv);
  ms.pan_u = fu.map_cursor.cam_u() - kFh2MapCenter[0];
  ms.pan_v = fu.map_cursor.cam_v() - kFh2MapCenter[1];
  std::vector<MapCursorPoi> pois;
  pois.reserve(map_ctx.map_pois.size());
  const auto bridge = active_bridge();
  const auto& profile = bridge ? bridge->full_profile : default_minimap_profile();
  const float fw = float(std::max<uint32_t>(1u, s.fb_w));
  const float fh = float(std::max<uint32_t>(1u, s.fb_h));
  const float scale = SceneScreen::frame(fw, fh).s;
  for (size_t i = 0; i < map_ctx.map_pois.size(); ++i) {
    const auto& pin = map_ctx.map_pois[i];
    if (!map_poi_visible(map_ctx, pin, ms.filter_mode)) continue;
    float hu = 0.5f, hv = 0.5f;
    if (fh2_map_world_to_uv(pin.x, pin.z, hu, hv)) {
      const auto [x, y] = map_uv_to_screen(vis_uv, hu, hv, fw, fh);
      if (!marker_on_screen(x, y, fw, fh, scale)) continue;
      const auto* icon = authored_marker(profile, pin);
      pois.push_back({hu, hv, int(i), false, icon ? icon->snap_size : -1.0f});
    }
  }
  const auto snap = fu.map_cursor.snap_to_poi(pois, vis_uv, fw, fh, params);
  fu.map_snapped = snap.snapped;
  update_map_course_preview(s, fu, snap.snapped ? map_ctx.map_pois[size_t(snap.poi_id)].route_id : 0);
  fu.map_snapped_is_hub = false;
  if (snap.snapped) {
    const auto& pin = map_ctx.map_pois[size_t(snap.poi_id)];
    fu.map_snapped_hub_idx = pin.hub_index;
    fu.map_snapped_u = snap.snap_u;
    fu.map_snapped_v = snap.snap_v;
    fu.map_snapped_wx = pin.x;
    fu.map_snapped_wz = pin.z;
    fu.map_snapped_title = pin.label;
    fu.map_snapped_is_hub = pin.hub_index >= 0 || pin.kind == 6u;
  } else {
    fu.map_snapped_hub_idx = -1;
    fu.map_snapped_title.clear();
    fu.map_snapped_u = fu.map_cursor.u();
    fu.map_snapped_v = fu.map_cursor.v();
    if (!fh2_map_uv_to_world(fu.map_snapped_u, fu.map_snapped_v, fu.map_snapped_wx, fu.map_snapped_wz))
      fu.map_snapped_wx = fu.map_snapped_wz = std::numeric_limits<double>::quiet_NaN();
  }
}

void Fh2SessionDirector::draw_world_map_cursor_and_modals(const GameSession& s, float fw, float fh,
                                                          ui::List& out_ui) const {
  const auto& ms = s.sys.ui4_host.fh2_map_state();
  const auto vis_uv = fh2_map_viewport(ms, fw / fh);
  const Fh2RetailMenuContext mctx = build_retail_menu_ctx(s, s.vfx_time);
  const bool can_travel =
      fh2_session_ && !s.sys.vehicles.empty() && fh2_session_->can_fast_travel(freeroam_ui_.map_snapped_is_hub);
  fh2ui::draw_fh2_map_cursor_and_ft_modal(mctx, freeroam_ui_, vis_uv, map_waypoint_active_, can_travel, fw, fh, out_ui);
}

}  // namespace carview
