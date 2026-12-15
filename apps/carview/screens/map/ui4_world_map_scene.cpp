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
#include "shift/catalog/string_table_resolver.h"
#include "shift/core/string_utils.h"
#include "ui/ui4_map_hud_widgets.h"
#include "ui/ui4_retail_internal.h"
#include "ui/ui4_scene_toolkit.h"
#include "ui4_chrome.h"

namespace carview {
namespace ui4retail {
namespace {

std::string map_help_text(const RetailMenuContext& ctx, std::string_view key, std::string_view fallback) {
  if (ctx.loc) {
    if (auto s = ctx.loc->resolve_in_table("HelpButtons", key); s && !s->empty()) return *s;
    if (auto s = ctx.loc->resolve(key); s && !s->empty()) return *s;
  }
  return std::string(fallback);
}

bool map_poi_visible(const RetailMenuContext& ctx, const RetailMapPoi& poi, int filter, uint32_t filter_mask) {
  bool passes_filter = true;
  if (filter_mask != kDefaultWorldMapFilterMask || !ctx.callbacks || !ctx.callbacks->map_poi_filter || filter == 0) {
    passes_filter = world_map_filter_mask_matches(filter_mask, poi.kind, poi.career_style, poi.completed);
  } else {
    passes_filter = ctx.callbacks->map_poi_filter(filter, poi.kind);
  }
  if (!passes_filter) return false;
  if (ctx.map_reveal_all) return true;
  return !ctx.map_reveal || poi.reveal_event_id == 0 ||
         (ctx.map_reveal->started && !ctx.map_reveal->hides(poi.reveal_event_id));
}

void draw_revealed_route_polyline(ui::List& out_ui, std::span<const std::array<double, 2>> points, float reveal_01,
                                  std::span<const MapLineSymbolizer> symbols, const WorldMapBounds& bounds,
                                  const std::array<float, 4>& viewport, float fw, float fh) {
  if (points.size() < 2u || reveal_01 <= 0.0f) return;
  if (reveal_01 >= 0.999f) {
    draw_map_polyline(out_ui, points, symbols, bounds, viewport, fw, fh);
    return;
  }
  double total_len = 0.0;
  for (size_t i = 1; i < points.size(); ++i) {
    total_len += std::hypot(points[i][0] - points[i - 1][0], points[i][1] - points[i - 1][1]);
  }
  const double target_len = total_len * double(std::clamp(reveal_01, 0.0f, 1.0f));
  std::vector<std::array<double, 2>> partial;
  partial.reserve(points.size());
  partial.push_back(points.front());
  double accum = 0.0;
  for (size_t i = 1; i < points.size(); ++i) {
    const double seg = std::hypot(points[i][0] - points[i - 1][0], points[i][1] - points[i - 1][1]);
    if (accum + seg >= target_len && seg > 1e-6) {
      const double t = std::clamp((target_len - accum) / seg, 0.0, 1.0);
      partial.push_back({std::lerp(points[i - 1][0], points[i][0], t), std::lerp(points[i - 1][1], points[i][1], t)});
      break;
    }
    accum += seg;
    partial.push_back(points[i]);
  }
  draw_map_polyline(out_ui, partial, symbols, bounds, viewport, fw, fh);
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
                              int filter_mode, uint32_t filter_mask, const std::array<float, 4>& viewport, float fw,
                              float fh, float sc_val) {
  const auto bounds = retail_map_bounds();
  std::vector<std::tuple<int, const RetailMapPoi*, std::optional<ResolvedMapActivityIcon>>> ordered;
  ordered.reserve(ctx.map_pois.size());
  for (size_t i = 0; i < ctx.map_pois.size(); ++i) {
    const auto& poi = ctx.map_pois[i];
    if (!map_poi_visible(ctx, poi, filter_mode, filter_mask)) continue;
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
    out_ui.circle(pp[0], pp[1], 10.5f * sc_val, ui::rgba(14, 18, 26, 175));
    out_ui.circle(pp[0], pp[1], 8.5f * sc_val, ui::rgba(255, 206, 48, 235));
    out_ui.turn(pp[0], pp[1], ctx.map_player_heading_rad);
    ui4hud::draw_minimap_player_chevron(out_ui, pp[0], pp[1], 9.2f * sc_val);
    out_ui.unturn();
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
  zoom.default_scale = std::clamp(get("UI/Map/Zoom_Default", zoom.default_scale), zoom.min_scale, zoom.max_scale);
  zoom.speed = get("UI/Map/Zoom_Speed", zoom.speed);
  zoom.spring = get("UI/Map/Zoom_Inertia_Spring", zoom.spring);
  zoom.damping = get("UI/Map/Zoom_Inertia_Damping", zoom.damping);
  state.map_zoom.reset(zoom);
  state.map_cursor_m = get("UI/Map/cursorSize", state.map_cursor_m);
  state.map_cursor_reference_m = get("UI/Map/cursorSizeDistance", state.map_cursor_reference_m);
  state.map_cursor_anark_size = get("UI/Map/cursorAnarkSize", state.map_cursor_anark_size);
  state.map_camera_distance_m = {get("UI/Map/Map_Distance_Min", 500.0f), get("UI/Map/Map_Distance_Max", 9000.0f)};
  const auto bounds = retail_map_bounds();
  const float speed_min_m = get("UI/Map/Cursor_Speed_Min", 900.0f);
  const float speed_max_m = std::max(speed_min_m, get("UI/Map/Cursor_Speed_Max", 10000.0f));
  if (bounds.width_x > 1.0 && bounds.height_z > 1.0) {
    // Retail Cursor_Speed_Max (10 km/s) assumes 3D map camera projection; scale calmly into UV/sec
    // so fine POI targeting stays controllable when zoomed in and cross-map panning never slingshots.
    constexpr float kMapCursorUvScale = 0.34f;
    state.map_cursor_params.pan_speed_min_u_per_s =
        std::min((speed_min_m * kMapCursorUvScale) / float(bounds.width_x), 0.045f);
    state.map_cursor_params.pan_speed_max_u_per_s =
        std::min((speed_max_m * kMapCursorUvScale) / float(bounds.width_x), 0.26f);
    state.map_cursor_params.pan_speed_min_v_per_s =
        std::min((speed_min_m * kMapCursorUvScale) / float(bounds.height_z), 0.045f);
    state.map_cursor_params.pan_speed_max_v_per_s =
        std::min((speed_max_m * kMapCursorUvScale) / float(bounds.height_z), 0.26f);
  }
  state.map_cursor_params.position_spring = std::max(get("UI/Map/Position_Inertia_Spring", 100.0f), 140.0f);
  state.map_cursor_params.position_damping = std::max(get("UI/Map/Position_Inertia_Damping", 20.0f), 24.0f);
  state.map_cursor_params.stick_power =
      std::max(get("UI/Map/Input_Linearity", state.map_cursor_params.stick_power), 2.2f);
  state.map_cursor_params.snap_radius_px = 1280.0f * get("UI/Map/contextSnapSize", 0.02f);
  state.detail_popup_delay_s = get("UI/Map/detailPopupDelay", state.detail_popup_delay_s);
  state.detail_fade_delay_s = get("UI/Map/fadeDelay", state.detail_fade_delay_s);
  state.route_reveal_mps = get("UI/Map/RouteReveal_MetersPerSecond", state.route_reveal_mps);
  state.route_reveal_min_s = get("UI/Map/RouteReveal_MinimumSeconds", state.route_reveal_min_s);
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

void reset_world_map_on_open(RetailWorldMapCursorState& state, float focus_u, float focus_v) {
  state.map_reveal = {};
  state.map_cursor.reset(focus_u, focus_v);
  state.map_input.reset();
  state.map_filter.open = false;
  if (state.map_tuning_loaded) state.map_zoom.reset_to_default();
  state.snap_dwell_s = 1.0f;
  state.ft_confirm_open = false;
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
  view.filter_mask = ctx.map_filter_mask;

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
  draw_revealed_route_polyline(out_ui, ctx.gps_route, ctx.map_route_reveal_01, profile.route, bounds, viewport, fw, fh);
  if (ctx.gps_route.size() >= 2u && ctx.map_route_reveal_01 >= 0.98f && bounds.width_x > 0.0) {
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

  draw_map_pois_and_player(out_ui, ctx, retail_bridge.get(), view.filter_mode, view.filter_mask, viewport, fw, fh,
                           sc_val);
  const bool drew_chrome = draw_world_map_scene_chrome(ctx, f, out_ui);
  return drew_bg || drew_chrome;
}

void draw_world_map_cursor_and_ft_modal(const RetailMenuContext& ctx, const RetailWorldMapCursorState& state,
                                        const std::array<float, 4>& vis_uv, bool route_active, bool can_travel,
                                        float fw, float fh, ui::List& out_ui) {
  if (state.map_filter.open) {
    draw_world_map_filter_popup(ctx, state.map_filter, fw, fh, out_ui);
    return;
  }
  const SceneFrame f = SceneScreen::frame(fw, fh);
  const float cu = state.map_snapped ? state.map_snapped_u : state.map_cursor.u();
  const float cv = state.map_snapped ? state.map_snapped_v : state.map_cursor.v();
  const auto [sx, sy] = map_uv_to_screen(vis_uv, cu, cv, fw, fh);
  const auto [near_m, far_m] = state.map_camera_distance_m;
  const float distance = std::lerp(near_m, far_m, std::clamp(state.map_zoom.authored_scale(), 0.0f, 1.0f));
  const float footprint = state.map_snapped ? 90.0f * 124.0f / 128.0f : 81.0f;
  const float r = 0.5f * f.s * (1000.0f * footprint / state.map_cursor_anark_size) * state.map_cursor_m *
                  (0.75f / distance + 0.25f / state.map_cursor_reference_m);
  const float fade_start = std::min(0.10f, 0.35f * state.detail_popup_delay_s);
  const float fade_span = std::max(0.12f, 0.65f * state.detail_fade_delay_s);
  const float card_alpha =
      state.map_snapped ? std::clamp((state.snap_dwell_s - fade_start) / fade_span, 0.0f, 1.0f) : 0.0f;
  ui4hud::draw_world_map_cursor_and_card(out_ui, sx, sy, r, fw, fh, f.s, state.map_snapped, state.map_snapped_title,
                                         state.map_snapped_subtitle, state.map_snapped_detail, card_alpha);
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

  const bool clear_route = route_active && state.snapped_matches_active_route;
  std::vector<std::pair<std::string, std::string>> prompts;
  prompts.push_back({"A", clear_route ? map_help_text(ctx, "IDS_ClearDestination", "Clear Route")
                                      : map_help_text(ctx, "IDS_SetDestination", "Set Route")});
  prompts.push_back({"B", map_help_text(ctx, "IDS_ExitMap", "Exit Map")});
  if (can_travel && !state.map_first_discovery_open) {
    const std::string ft_base = map_help_text(ctx, "IDS_FastTravel", "Fast Travel");
    const std::string ft_lbl = (ctx.fast_travel_cost_cr <= 0)
                                   ? (ft_base + " (Free)")
                                   : (ft_base + " (" + format_credits(ctx.fast_travel_cost_cr) + " Cr)");
    prompts.push_back({"X", ctx.credits >= ctx.fast_travel_cost_cr
                                ? ft_lbl
                                : "Need " + format_credits(ctx.fast_travel_cost_cr) + " Cr"});
  }
  if (!state.map_first_discovery_open && !state.map_destination_arrival_open) {
    prompts.push_back({"LB", map_help_text(ctx, "IDS_Filter_Map", "Filter")});
  }
  prompts.push_back({"LS", map_help_text(ctx, "IDS_Move", "Move")});
  prompts.push_back({"RS", map_help_text(ctx, "IDS_Zoom", "Zoom")});
  draw_retail_help_bar(out_ui, fw, fh, prompts);
}

void step_world_map_cursor(const shift::vfs::VirtualFileSystem& vfs, const RetailMenuContext& ctx,
                           RetailWorldMapCursorState& state, WorldMapViewParams& view,
                           const std::optional<std::array<double, 4>>& nav_cursor_area_bounds,
                           std::optional<std::array<double, 2>> player_xz, float stick_x, float stick_y, float dt_sec,
                           uint32_t fb_w, uint32_t fb_h) {
  auto& params = state.map_cursor_params;
  state.pending_audio_cue = {};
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
  const float pan_x = (state.map_input.combined_pan_x() != 0.0f) ? state.map_input.combined_pan_x() : stick_x;
  const float pan_y = (state.map_input.combined_pan_y() != 0.0f) ? state.map_input.combined_pan_y() : stick_y;
  if (!state.ft_confirm_open && !state.map_filter.open) {
    view.zoom =
        state.map_zoom.step_shaped(state.map_input.zoom_axis(), params.stick_dead_zone, params.stick_power, dt_sec);
    state.map_cursor.step_with_zoom(pan_x, pan_y, state.map_zoom.authored_scale(), dt_sec, params);
  }
  if (state.route_reveal_progress < 1.0f && dt_sec > 0.0f) {
    const float dur = std::max(0.05f, state.route_reveal_duration_s);
    state.route_reveal_progress = std::min(1.0f, state.route_reveal_progress + std::clamp(dt_sec, 0.0f, 0.1f) / dur);
  }
  advance_world_map_reveal(ctx, state, dt_sec);
  const float fw = float(std::max<uint32_t>(1u, fb_w));
  const float fh = float(std::max<uint32_t>(1u, fb_h));
  const auto [half_u, half_v] = retail_map_half_size(view.zoom, fw / fh, view.frame_uv);
  const auto vis_uv = state.map_cursor.update_viewport(half_u, half_v, params, view.frame_uv);
  view.pan_u = state.map_cursor.cam_u() - view.default_center[0];
  view.pan_v = state.map_cursor.cam_v() - view.default_center[1];

  const uint32_t filter_mask = state.map_filter.to_bitmask();
  view.filter_mask = filter_mask;
  std::vector<MapCursorPoi> pois;
  pois.reserve(ctx.map_pois.size());
  const auto bridge = active_bridge();
  const auto& profile = bridge ? bridge->full_profile : default_minimap_profile();
  const float scale = SceneScreen::frame(fw, fh).s;
  for (size_t i = 0; i < ctx.map_pois.size(); ++i) {
    const auto& pin = ctx.map_pois[i];
    if (!map_poi_visible(ctx, pin, view.filter_mode, filter_mask)) continue;
    float hu = 0.5f, hv = 0.5f;
    if (retail_map_world_to_uv(pin.x, pin.z, hu, hv)) {
      const auto [x, y] = map_uv_to_screen(vis_uv, hu, hv, fw, fh);
      if (!marker_on_screen(x, y, fw, fh, scale)) continue;
      ResolvedMapActivityIcon resolved{};
      const bool ok = resolve_poi_icon(profile, pin, resolved);
      pois.push_back({hu, hv, int(i), false, ok ? resolved.icon.snap_size : -1.0f});
    }
  }
  const int prev_poi_idx = state.map_snapped ? state.map_snapped_poi_idx : -1;
  const auto snap = state.map_cursor.snap_to_poi(pois, vis_uv, fw, fh, params);
  state.map_snapped = snap.snapped;
  if (snap.snapped) {
    if (snap.poi_id != prev_poi_idx) {
      state.snap_dwell_s = (dt_sec <= 0.0f) ? 1.0f : 0.0f;
      if (dt_sec > 0.0f) state.pending_audio_cue = "Map_Snap";
    } else {
      state.snap_dwell_s = std::min(5.0f, state.snap_dwell_s + std::max(0.0f, dt_sec));
    }
  } else {
    state.snap_dwell_s = 0.0f;
  }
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
  state.snapped_matches_active_route =
      ctx.map_has_active_route && std::isfinite(state.map_snapped_wx) && std::isfinite(state.map_snapped_wz) &&
      std::hypot(ctx.map_route_dest_x - state.map_snapped_wx, ctx.map_route_dest_z - state.map_snapped_wz) < 35.0;
}

void draw_world_map_filter_popup(const RetailMenuContext& ctx, const WorldMapFilterSet& filter, float fw, float fh,
                                 ui::List& out_ui) {
  auto draw_check = [&](float cx, float cy, float s) {
    const uint32_t w = ui::rgba(255, 255, 255, 255);
    out_ui.line(cx - 7.0f * s, cy, cx - 2.0f * s, cy + 5.0f * s, 3.0f * s, w);
    out_ui.line(cx - 2.0f * s, cy + 5.0f * s, cx + 8.0f * s, cy - 6.0f * s, 3.0f * s, w);
  };
  const SceneFrame f = SceneScreen::frame(fw, fh);
  out_ui.fullscreen_backdrop(0.0f, 0.0f, fw, fh, ui::rgba(8, 12, 18, 152));
  const std::string title_text = shift::core::upper_ascii(
      ctx.loc ? ctx.loc->resolve_in_table("InGame", "IDS_FilterMap_Title").value_or("FILTER") : "FILTER");

  bool drew_scene = false;
  SceneScreen sc("H_FIXED_SETTING_LIST");
  std::array<int, 5> bars{-1, -1, -1, -1, -1};
  if (sc.ok()) {
    for (int i = 0; i < 5; ++i)
      bars[size_t(i)] = sc.node(i == 0 ? "FixedSettingsBar" : "FixedSettingsBar" + std::to_string(i + 1));
  }
  if (sc.ok() && bars[0] >= 0) {
    drew_scene = true;
    const SceneDraw& sd = sc.scene();
    sc.bindings().fit_text = false;
    sc.hide(sc.node("HELP_BUTTON_BAR"));
    sc.hide(sc.node("ButtonBar"));
    float pitch = 36.0f;
    if (bars[1] >= 0) {
      const float dp = sd.at(bars[1])[1] - sd.at(bars[0])[1];
      if (dp >= 18.0f && dp <= 44.0f) pitch = dp;
    }
    const int title_node = sc.node("TitleTapeText");
    sc.text(title_node, title_text);
    if (title_node >= 0) sc.at(title_node).dy = -28.0f;
    if (const int clip = sc.node("Clipon_2"); clip >= 0) sc.at(clip).dy = -28.0f;
    sc.hide(sc.node("TitleTape/Group/Clipon"));
    sc.hide(sc.node("TitleTape/Group/Dirt_Tile"));
    sc.hide(sc.node("TitleTape/Group/Smudge_Tape"));
    if (const int tape = sc.node("TitleTape/Group/Crisp_Tape"); tape >= 0) {
      sc.at(tape).tint = ui::rgba(226, 226, 226, 255);
      sc.at(tape).dx = 362.0f - sd.rect(tape)[0];
      sc.at(tape).visible_width = 498.0f;
      sc.at(tape).dy = 14.0f;
    }
    const int bars_group = child(sd, sc.node("SCROLLING_LIST"), "Group");
    sc.hide(bars_group);
    sc.hide(sc.node("NAV_POSITION_INDICATOR"));
    sc.bindings().dy = -30.0f;
    sc.draw(out_ui, f);
    sc.at(bars_group) = NodeOverride{};
    const int first = std::clamp(filter.scroll_first, 0, std::max(0, kWorldMapFilterRowCount - 8));
    for (int slot = 0; slot < 8 && first + slot < kWorldMapFilterRowCount; ++slot) {
      const int bar = bars[size_t(slot % 5)];
      if (bar < 0) continue;
      const int row = first + slot;
      const int g = child(sd, bar, "Group");
      const int pill = child(sd, child(sd, g, "_6pxPill"), "Pill");
      const int name = child(sd, g, "TEXT_SETTING_NAME");
      SceneBindings& b = sc.bindings();
      b.by_node.clear();
      b.dx = (name >= 0) ? (371.0f + float(slot) * pitch * 0.052f - sd.rect(name)[0]) : 0.0f;
      b.dy = -30.0f + float(slot / 5) * 5.0f * pitch;
      sc.text(name, world_map_filter_row_label(ctx.loc, row));
      sc.hide(child(sd, g, "TEXT_SETTING"));
      if (pill >= 0) {
        sc.at(pill).tint = (row == filter.focused_row) ? ui4::kPink : ui::rgba(14, 16, 22, 232);
        const auto pr = sd.rect(pill);
        if (const float pw = pr[2] - pr[0]; pw > 494.0f) {
          sc.at(pill).stretch_x = 494.0f / pw;
          sc.at(pill).dx = -0.5f * (pw - 494.0f);
        }
      }
      sc.draw(out_ui, f, bar);
      if (pill >= 0) {
        const auto pr = sd.rect(pill);
        out_ui.add_hit(f.x(pr[0] + b.dx), f.y(pr[1] + b.dy), f.x(pr[0] + std::min(pr[2] - pr[0], 494.0f) + b.dx),
                       f.y(pr[3] + b.dy), ui::kHitRow, row);
        if (filter.ticked[size_t(row)])
          draw_check(f.x(pr[2] - 41.0f + b.dx), f.y(0.5f * (pr[1] + pr[3]) + b.dy - 13.0f), f.s);
      }
    }
  }
  if (!drew_scene) {
    const float px = 400.0f, py = 148.0f, pw = 480.0f, hh = 46.0f, rh = 38.0f;
    out_ui.rect(f.x(px), f.y(py), f.x(px + pw), f.y(py + hh), ui::rgba(246, 237, 38, 250));
    ui::TextStyle tst{.size = 20.0f * f.s, .color = ui::rgba(14, 16, 22, 255), .font = ui::Font::kE, .keep_case = true};
    out_ui.text(f.x(px + 18.0f), f.y(py + 12.0f), title_text, tst);
    ui::TextStyle rst{.size = 16.5f * f.s, .font = ui::Font::kB, .keep_case = true};
    for (int row = 0; row < kWorldMapFilterRowCount; ++row) {
      const float ry0 = py + hh + 6.0f + float(row) * (rh + 3.0f);
      const bool focus = (row == filter.focused_row);
      out_ui.rect(f.x(px), f.y(ry0), f.x(px + pw), f.y(ry0 + rh),
                  focus ? ui::rgba(235, 36, 114, 245) : ui::rgba(20, 24, 32, 232));
      out_ui.add_hit(f.x(px), f.y(ry0), f.x(px + pw), f.y(ry0 + rh), ui::kHitRow, row);
      rst.color = ui::rgba(255, 255, 255, focus ? 255 : 230);
      out_ui.text(f.x(px + 18.0f), f.y(ry0 + 10.0f), world_map_filter_row_label(ctx.loc, row), rst);
      if (filter.ticked[size_t(row)]) draw_check(f.x(px + pw - 28.0f), f.y(ry0 + 0.5f * rh), f.s);
    }
  }
  draw_retail_help_bar(
      out_ui, fw, fh,
      {{"A", map_help_text(ctx, "IDS_Toggle", "Toggle")}, {"B", map_help_text(ctx, "IDS_Back", "Back")}});
}

}  // namespace ui4retail
}  // namespace carview
