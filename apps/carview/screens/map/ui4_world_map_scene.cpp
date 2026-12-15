#include "screens/map/ui4_map_tiles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "freeroam/tunables.h"
#include "race/route_grid_builder.h"
#include "scene_screen.h"
#include "ui/ui4_map_hud_widgets.h"
#include "ui/ui4_retail_internal.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
namespace ui4retail {
namespace {

bool map_poi_visible(const RetailMenuContext& ctx, const RetailMapPoi& poi, int filter) {
  const bool passes_filter = (ctx.callbacks && ctx.callbacks->map_poi_filter)
                                 ? ctx.callbacks->map_poi_filter(filter, poi.kind)
                                 : default_retail_map_icon_visible(filter, poi.kind);
  if (!passes_filter) return false;
  if (ctx.map_reveal_all) return true;
  return !ctx.map_reveal || poi.reveal_event_id == 0 ||
         (ctx.map_reveal->started && !ctx.map_reveal->hides(poi.reveal_event_id));
}

bool marker_on_screen(float x, float y, float width, float height, float scale) {
  return x >= 0.0f && x <= width && y >= 56.0f * scale && y <= height - 56.0f * scale;
}

bool resolve_poi_icon(const MapProfileStyle& profile, const RetailMapPoi& poi, ResolvedMapActivityIcon& out) {
  return resolve_map_activity_icon(
      profile,
      {poi.kind, poi.activity_type, static_cast<MapCareerEventStyle>(poi.career_style), poi.completed, poi.attempted},
      out);
}

void draw_map_pois_and_player(ui::List& out_ui, const RetailMenuContext& ctx, const RetailUiBridge* retail_bridge,
                              int filter_mode, const std::array<float, 4>& viewport, float fw, float fh, float sc_val) {
  const auto bounds = retail_map_bounds();
  std::vector<std::tuple<int, const RetailMapPoi*, std::optional<ResolvedMapActivityIcon>>> ordered;
  ordered.reserve(ctx.map_pois.size());
  for (size_t i = 0; i < ctx.map_pois.size(); ++i) {
    const auto& poi = ctx.map_pois[i];
    if (!map_poi_visible(ctx, poi, filter_mode)) continue;
    std::optional<ResolvedMapActivityIcon> resolved;
    ResolvedMapActivityIcon tmp{};
    if (retail_bridge && retail_bridge->has_icon_sheet_large && resolve_poi_icon(retail_bridge->full_profile, poi, tmp))
      resolved = tmp;
    ordered.emplace_back(int(i), &poi, resolved);
  }
  std::ranges::stable_sort(ordered, {}, [&](const auto& p) {
    const int idx = std::get<0>(p);
    const auto& res = std::get<2>(p);
    return (idx == ctx.map_snapped_poi_idx) ? 10000 : (res ? res->icon.sort_order : -1);
  });
  for (const auto& [idx, marker, resolved] : ordered) {
    const auto& poi = *marker;
    float u = 0.0f, v = 0.0f;
    if (!world_to_map_uv(bounds, poi.x, poi.z, u, v)) continue;
    const auto [x, y] = map_uv_to_screen(viewport, u, v, fw, fh);
    if (!marker_on_screen(x, y, fw, fh, sc_val)) continue;
    if (poi.hub_index >= 0) {
      const float r = 18.0f * sc_val;
      out_ui.add_hit(x - r, y - r, x + r, y + r, kRetailHitMapHub, poi.hub_index);
    }
    const bool is_snapped = (idx == ctx.map_snapped_poi_idx);
    if (resolved) {
      draw_resolved_map_icon(out_ui, x, y, (is_snapped ? 1.08f : 0.72f) * sc_val, retail_bridge->icon_sheet_large_uv,
                             *resolved, false, is_snapped ? 1.0f : 0.56f);
    } else {
      out_ui.circle(x, y, 5.0f * sc_val, ui::rgba(255, 224, 72, is_snapped ? 255 : 160));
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

bool draw_world_map_scene_chrome(const RetailMenuContext& ctx, const SceneFrame& f, ui::List& out_ui) {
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
  bind_player_bar(sc, sc.node("PlayerBar"), ctx);
  sc.hide(sc.node("Tip"));
  return sc.draw(out_ui, f) > 0;
}

}  // namespace

void update_world_map_course_preview(const shift::vfs::VirtualFileSystem& vfs, RetailWorldMapCursorState& state,
                                     int route_id, std::string_view world_name, std::string_view ribbon_name) {
  if (state.map_preview_route_id == route_id) return;
  state.map_preview_route_id = route_id;
  if (route_id <= 0 || world_name.empty()) {
    state.map_course_preview.clear();
    return;
  }
  state.map_course_preview = race::load_route_polyline_xz(vfs, route_id, world_name, ribbon_name);
}

void advance_world_map_reveal(const RetailMenuContext& ctx, RetailWorldMapCursorState& state, float dt) {
  const auto bridge = active_bridge();
  if (!ctx.map_reveal || !bridge) return;
  ensure_map_profiles_loaded(*bridge, ctx.vfs);
  auto& reveal = state.map_reveal;
  if (ctx.map_reveal_name.empty()) {
    reveal.started = true;
    return;
  }
  const auto timeline = bridge->full_profile.reveals.find(ctx.map_reveal_name);
  if (timeline == bridge->full_profile.reveals.end()) {
    reveal.started = true;
    return;
  }
  if (!reveal.started) {
    for (const auto& poi : ctx.map_pois) {
      if (poi.reveal_event_id > 0) reveal.pending.push_back({poi.reveal_event_id, {poi.x, poi.altitude, poi.z}});
    }
  }
  if (const auto cursor = reveal.step(timeline->second, dt)) {
    float u = 0.0f, v = 0.0f;
    if (retail_map_world_to_uv((*cursor)[0], (*cursor)[1], u, v)) state.map_cursor.reset(u, v);
  }
}

void load_world_map_controls(const shift::vfs::VirtualFileSystem& vfs, RetailWorldMapCursorState& state,
                             WorldMapViewParams& view) {
  std::vector<uint8_t> bytes;
  shift::vfs::StreamingZipArchive archive;
  if (!vfs.read_file("media/gametunablesettings/GlobalRegistry.xml", bytes) &&
      archive.open(vfs, "media/gametunablesettings.zip")) {
    (void)archive.read_member("GlobalRegistry.xml", bytes);
  }
  freeroam::Registry registry;
  if (!bytes.empty()) {
    (void)freeroam::parse_registry({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, registry, nullptr);
  }
  auto get = [&registry](std::string_view field, float fallback) {
    const float value = float(registry.get(field, fallback));
    return std::isfinite(value) && value > 0.0f ? value : fallback;
  };
  MapZoomParams zoom;
  zoom.min_scale = get("UI/Map/Cursor_Zoom_Min", zoom.min_scale);
  zoom.max_scale = std::max(zoom.min_scale, get("UI/Map/Cursor_Zoom_Max", zoom.max_scale));
  zoom.default_scale = std::min(get("UI/Map/Zoom_Default", zoom.default_scale),
                                zoom.min_scale + 0.52f * (zoom.max_scale - zoom.min_scale));
  zoom.speed = get("UI/Map/Zoom_Speed", zoom.speed);
  zoom.spring = get("UI/Map/Zoom_Inertia_Spring", zoom.spring);
  zoom.damping = get("UI/Map/Zoom_Inertia_Damping", zoom.damping);
  state.map_zoom.reset(zoom);
  state.map_cursor_m = get("UI/Map/cursorSize", state.map_cursor_m);
  state.map_cursor_reference_m = get("UI/Map/cursorSizeDistance", state.map_cursor_reference_m);
  state.map_cursor_anark_size = get("UI/Map/cursorAnarkSize", state.map_cursor_anark_size);
  state.map_camera_distance_m = {get("UI/Map/Map_Distance_Min", 500.0f), get("UI/Map/Map_Distance_Max", 9000.0f)};
  state.map_cursor_params.stick_power = get("UI/Map/Input_Linearity", state.map_cursor_params.stick_power);
  state.map_cursor_params.snap_radius_px = 1280.0f * get("UI/Map/contextSnapSize", 0.02f);
  view.frame_uv = retail_map_content_uv();
  auto [left, top, right, bottom] = view.frame_uv;
  const auto edge = [&registry](std::string_view name) {
    return registry.get(name, std::numeric_limits<double>::quiet_NaN());
  };
  if (retail_map_world_to_uv(edge("UI/Map/ViewEdgeLeft"), edge("UI/Map/ViewEdgeTop"), left, top) &&
      retail_map_world_to_uv(edge("UI/Map/ViewEdgeRight"), edge("UI/Map/ViewEdgeBottom"), right, bottom)) {
    const auto& art = view.frame_uv;
    const std::array frame{std::max(left, art[0]), std::max(top, art[1]), std::min(right, art[2]),
                           std::min(bottom, art[3])};
    if (frame[0] < frame[2] && frame[1] < frame[3]) view.frame_uv = frame;
  }
  state.map_tuning_loaded = true;
}

bool draw_world_map_scene(Renderer*, Ui4GpuBridge&, MultiGameUi4Host&, const shift::ui::UiViewModel&,
                          const RetailMenuContext& ctx, float fw, float fh, ui::List& out_ui) {
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const float sc_val = f.s;
  bool drew_bg = false;

  out_ui.fullscreen_backdrop(0.0f, 0.0f, fw, fh, ui::rgba(14, 28, 44, 255));

  WorldMapViewParams view{};
  view.frame_uv = ctx.map_frame_uv;
  view.default_center = ctx.map_default_center;
  view.zoom = ctx.map_zoom;
  view.pan_u = ctx.map_pan_u;
  view.pan_v = ctx.map_pan_v;
  view.filter_mode = std::clamp(ctx.map_icon_filter, 0, 2);

  const auto viewport = retail_map_viewport(view, fw / fh);
  const auto [vis_u0, vis_v0, vis_u1, vis_v1] = viewport;

  auto retail_bridge = active_bridge();
  if (retail_bridge) {
    ensure_map_profiles_loaded(*retail_bridge, ctx.vfs);
    ensure_map_icon_sheets_loaded(*retail_bridge, ctx.vfs, ctx.lang);
    drew_bg = draw_retail_map_background(out_ui, *retail_bridge, ctx.vfs, viewport, fw, fh);
  }
  const auto& profile = retail_bridge ? retail_bridge->full_profile : default_minimap_profile();
  draw_retail_map_roads(out_ui, ctx.nav_roads, vis_u0, vis_v0, vis_u1, vis_v1, fw, fh, sc_val, profile);
  out_ui.fullscreen_band(0.0f, 0.0f, fw, 92.0f * sc_val, ui::rgba(8, 12, 20, 130), ui::rgba(8, 12, 20, 0));
  out_ui.fullscreen_band(0.0f, fh - 96.0f * sc_val, fw, fh, ui::rgba(8, 12, 20, 0), ui::rgba(8, 12, 20, 115));

  const auto bounds = retail_map_bounds();
  if (ctx.map_course_preview) {
    draw_map_polyline(out_ui, *ctx.map_course_preview, profile.track, bounds, viewport, fw, fh);
  }
  draw_map_polyline(out_ui, ctx.gps_route, profile.route, bounds, viewport, fw, fh);
  if (ctx.gps_route.size() >= 2u && bounds.width_x > 0.0) {
    const float pixels_per_meter = fw / ((vis_u1 - vis_u0) * float(bounds.width_x));
    const auto& icon = profile.endpoint;
    float u = 0.0f, v = 0.0f;
    const auto& destination = ctx.gps_route.back();
    if (retail_bridge && retail_bridge->has_icon_sheet_large && icon.valid() &&
        retail_map_world_to_uv(destination[0], destination[1], u, v) && u >= vis_u0 && u <= vis_u1 && v >= vis_v0 &&
        v <= vis_v1) {
      const auto [x, y] = map_uv_to_screen(viewport, u, v, fw, fh);
      const float r = 0.5f * icon.size * pixels_per_meter;
      const auto c = icon.color;
      out_ui.image(x - r, y - r, x + r, y + r,
                   map_icon_cell_uv(retail_bridge->icon_sheet_large_uv, icon.cell_x, icon.cell_y),
                   ui::rgba(c.r, c.g, c.b, c.a));
    }
  }

  draw_map_pois_and_player(out_ui, ctx, retail_bridge.get(), view.filter_mode, viewport, fw, fh, sc_val);
  const bool drew_chrome = draw_world_map_scene_chrome(ctx, f, out_ui);
  return drew_bg || drew_chrome;
}

void draw_world_map_cursor_and_ft_modal(const RetailMenuContext& ctx, const RetailWorldMapCursorState& state,
                                        const std::array<float, 4>& vis_uv, bool route_active, bool can_travel,
                                        float fw, float fh, ui::List& out_ui) {
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const float cu = state.map_snapped ? state.map_snapped_u : state.map_cursor.u();
  const float cv = state.map_snapped ? state.map_snapped_v : state.map_cursor.v();
  const auto [sx, sy] = map_uv_to_screen(vis_uv, cu, cv, fw, fh);
  const auto [near_m, far_m] = state.map_camera_distance_m;
  const float distance = std::lerp(near_m, far_m, std::clamp(state.map_zoom.authored_scale(), 0.0f, 1.0f));
  const float footprint = state.map_snapped ? 90.0f * 124.0f / 128.0f : 81.0f;
  const float r = 0.5f * f.s * (1000.0f * footprint / state.map_cursor_anark_size) * state.map_cursor_m *
                  (0.75f / distance + 0.25f / state.map_cursor_reference_m);
  ui4hud::draw_world_map_cursor_and_card(out_ui, sx, sy, r, fw, fh, f.s, state.map_snapped, state.map_snapped_title,
                                         state.map_snapped_subtitle, state.map_snapped_detail);
  if (state.ft_confirm_open) {
    ui4kit::ModalSpec ms{};
    ms.title = "FAST TRAVEL";
    const std::string cost_line =
        (state.ft_confirm_cost_cr <= 0) ? "free?" : (format_credits(state.ft_confirm_cost_cr) + " credits?");
    ms.message = "Are you sure you want to fast travel here for " + cost_line;
    ms.prompts = {{"A", "Ok"}, {"B", "Cancel"}};
    (void)ui4kit::draw_retail_message_modal(out_ui, ms, fw, fh, 1.0f / 60.0f);
    return;
  }

  std::vector<std::pair<std::string, std::string>> prompts;
  prompts.push_back({"A", route_active ? "Clear Route" : "Set Route"});
  prompts.push_back({"B", "Exit Map"});
  if (can_travel && !state.map_first_discovery_open) {
    const std::string ft_lbl = (ctx.fast_travel_cost_cr <= 0)
                                   ? "Fast Travel (Free)"
                                   : ("Fast Travel (" + format_credits(ctx.fast_travel_cost_cr) + " Cr)");
    prompts.push_back({"X", ctx.credits >= ctx.fast_travel_cost_cr
                                ? ft_lbl
                                : "Need " + format_credits(ctx.fast_travel_cost_cr) + " Cr"});
  }
  if (!state.map_first_discovery_open && !state.map_destination_arrival_open) prompts.push_back({"LB", "Filter"});
  prompts.push_back({"LT", "Zoom Out"});
  prompts.push_back({"RT", "Zoom In"});
  draw_retail_help_bar(out_ui, fw, fh, prompts);
}

void step_world_map_cursor(const shift::vfs::VirtualFileSystem& vfs, const RetailMenuContext& ctx,
                           RetailWorldMapCursorState& state, WorldMapViewParams& view,
                           const std::optional<std::array<double, 4>>& nav_cursor_area_bounds,
                           std::optional<std::array<double, 2>> player_xz, float stick_x, float stick_y, float dt_sec,
                           uint32_t fb_w, uint32_t fb_h) {
  auto& params = state.map_cursor_params;
  if (!state.map_tuning_loaded) load_world_map_controls(vfs, state, view);
  if (!state.map_cursor_params_loaded) {
    if (!nav_cursor_area_bounds || (retail_map_world_to_uv((*nav_cursor_area_bounds)[0], (*nav_cursor_area_bounds)[3],
                                                           params.min_u, params.min_v) &&
                                    retail_map_world_to_uv((*nav_cursor_area_bounds)[1], (*nav_cursor_area_bounds)[2],
                                                           params.max_u, params.max_v))) {
      state.map_cursor_params_loaded = true;
    }
  }
  if (!state.map_cursor.initialized() || state.map_cursor.u() < params.min_u || state.map_cursor.u() > params.max_u ||
      state.map_cursor.v() < params.min_v || state.map_cursor.v() > params.max_v) {
    auto [pu, pv] = view.default_center;
    if (player_xz) (void)retail_map_world_to_uv((*player_xz)[0], (*player_xz)[1], pu, pv);
    state.map_cursor.reset(std::clamp(pu, params.min_u, params.max_u), std::clamp(pv, params.min_v, params.max_v));
    view.pan_u = 0.0f;
    view.pan_v = 0.0f;
  }
  if (!state.ft_confirm_open) {
    state.map_cursor.step(stick_x, stick_y, dt_sec, params);
    view.zoom = state.map_zoom.step(state.map_zoom_triggers[1] - state.map_zoom_triggers[0], dt_sec);
  }
  advance_world_map_reveal(ctx, state, dt_sec);
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  const auto [half_u, half_v] = retail_map_half_size(view.zoom, fw / fh, view.frame_uv);
  const auto vis_uv = state.map_cursor.update_viewport(half_u, half_v, params, view.frame_uv);
  view.pan_u = state.map_cursor.cam_u() - view.default_center[0];
  view.pan_v = state.map_cursor.cam_v() - view.default_center[1];

  std::vector<MapCursorPoi> pois;
  pois.reserve(ctx.map_pois.size());
  const auto bridge = active_bridge();
  const auto& profile = bridge ? bridge->full_profile : default_minimap_profile();
  const float scale = SceneScreen::frame(fw, fh).s;
  for (size_t i = 0; i < ctx.map_pois.size(); ++i) {
    const auto& pin = ctx.map_pois[i];
    if (!map_poi_visible(ctx, pin, view.filter_mode)) continue;
    float hu = 0.5f, hv = 0.5f;
    if (retail_map_world_to_uv(pin.x, pin.z, hu, hv)) {
      const auto [x, y] = map_uv_to_screen(vis_uv, hu, hv, fw, fh);
      if (!marker_on_screen(x, y, fw, fh, scale)) continue;
      ResolvedMapActivityIcon resolved{};
      const bool ok = resolve_poi_icon(profile, pin, resolved);
      pois.push_back({hu, hv, int(i), false, ok ? resolved.icon.snap_size : -1.0f});
    }
  }
  const auto snap = state.map_cursor.snap_to_poi(pois, vis_uv, fw, fh, params);
  state.map_snapped = snap.snapped;
  update_world_map_course_preview(vfs, state, snap.snapped ? ctx.map_pois[size_t(snap.poi_id)].route_id : 0,
                                  ctx.map_world_name, ctx.map_ribbon_name);
  state.map_snapped_is_hub = false;
  if (snap.snapped) {
    const auto& pin = ctx.map_pois[size_t(snap.poi_id)];
    state.map_snapped_poi_idx = snap.poi_id;
    state.map_snapped_hub_idx = pin.hub_index;
    state.map_snapped_u = snap.snap_u;
    state.map_snapped_v = snap.snap_v;
    state.map_snapped_wx = pin.x;
    state.map_snapped_wz = pin.z;
    state.map_snapped_title = pin.label;
    state.map_snapped_subtitle = std::string(ui4hud::map_poi_card_subtitle(pin.kind, pin.career_style));
    state.map_snapped_detail = pin.detail;
    state.map_snapped_is_hub = pin.hub_index >= 0 || pin.kind == 6u;
  } else {
    state.map_snapped_poi_idx = -1;
    state.map_snapped_hub_idx = -1;
    state.map_snapped_title.clear();
    state.map_snapped_subtitle.clear();
    state.map_snapped_detail.clear();
    state.map_snapped_u = state.map_cursor.u();
    state.map_snapped_v = state.map_cursor.v();
    if (!retail_map_uv_to_world(state.map_snapped_u, state.map_snapped_v, state.map_snapped_wx, state.map_snapped_wz)) {
      state.map_snapped_wx = state.map_snapped_wz = std::numeric_limits<double>::quiet_NaN();
    }
  }
}

}  // namespace ui4retail
}  // namespace carview
