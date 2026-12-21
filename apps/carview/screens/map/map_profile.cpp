#include "screens/map/map_profile.h"

#include <algorithm>
#include <cmath>

#include "audio/xml.h"
#include "shift/core/string_utils.h"
#include "ui.h"

namespace carview {

bool MapRevealPlayback::hides(int event_id) const {
  return std::ranges::find(pending, event_id, &MapRevealMarker::event_id) != pending.end();
}

std::optional<std::array<double, 2>> MapRevealPlayback::step(const MapRevealTimeline& timeline, float dt) {
  started = true;
  time += std::clamp(double(dt), 0.0, 1.0 / 30.0);
  std::optional<std::array<double, 2>> cursor;
  while (next_cue < timeline.cues.size() && timeline.cues[next_cue].time <= time) {
    const auto& cue = timeline.cues[next_cue++];
    if (cue.action == MapRevealCue::Action::kSetCursor) {
      cursor = cue.focus;
    } else if (!pending.empty()) {
      const auto distance_sq = [&cue](const MapRevealMarker& marker) {
        const auto [x, y, z] = marker.position;
        const double dx = x - cue.focus[0], dz = z - cue.focus[1];
        return dx * dx + y * y + dz * dz;
      };
      pending.erase(std::ranges::min_element(pending, {}, distance_sq));
    }
  }
  if (time >= timeline.duration) pending.clear();
  return cursor;
}

void draw_map_polyline(ui::List& out, std::span<const std::array<double, 2>> points,
                       std::span<const MapLineSymbolizer> symbols, const WorldMapBounds& bounds,
                       const std::array<float, 4>& viewport, float width, float height) {
  const auto [u0, v0, u1, v1] = viewport;
  if (bounds.width_x <= 0.0 || u1 <= u0 || v1 <= v0 || symbols.empty()) return;
  const float scale_x = width / (u1 - u0), scale_y = height / (v1 - v0);
  const float pixels_per_meter = scale_x / float(bounds.width_x);
  auto project = [&](const std::array<double, 2>& world, float& x, float& y) {
    if (!world_to_map_uv(bounds, world[0], world[1], x, y)) return false;
    x = (x - u0) * scale_x;
    y = (y - v0) * scale_y;
    return true;
  };
  for (size_t i = 1; i < points.size(); ++i) {
    float ax, ay, bx, by;
    if (!project(points[i - 1], ax, ay) || !project(points[i], bx, by)) continue;
    if ((ax < 0 && bx < 0) || (ay < 0 && by < 0) || (ax > width && bx > width) || (ay > height && by > height))
      continue;
    for (const auto& symbol : symbols) {
      const auto c = symbol.color;
      out.line(ax, ay, bx, by, std::max(1.0f, symbol.width * pixels_per_meter), ui::rgba(c.r, c.g, c.b, c.a));
    }
  }
}

namespace {

using shift::core::lower_ascii;

MapRevealTimeline read_map_reveal(const audio::XmlNode& animation) {
  MapRevealTimeline timeline;
  std::array<std::optional<double>, 4> coordinates{};
  constexpr std::array<std::string_view, 4> keys{"posX", "posY", "posX2", "posY2"};
  for (const auto& frame : animation.children) {
    if (frame.name != "frame") continue;
    const double advance = frame.number("advance");
    if (std::isfinite(advance) && advance > 0.0) timeline.duration += advance;
    for (const auto& key : frame.children) {
      if (key.name != "key") continue;
      const auto match = std::ranges::find(keys, key.attr("type"));
      if (match != keys.end()) coordinates[size_t(match - keys.begin())] = key.number("value");
    }
    const std::array focus{coordinates[2].value_or(coordinates[0].value_or(0.0)),
                           coordinates[3].value_or(coordinates[1].value_or(0.0))};
    if ((!coordinates[0] && !coordinates[2]) || (!coordinates[1] && !coordinates[3])) continue;
    for (const auto& trigger : frame.children) {
      if (trigger.name != "trigger") continue;
      const auto type = trigger.attr("type"), value = trigger.attr("value");
      if (type == "reveal" && value == "next")
        timeline.cues.push_back({timeline.duration, focus, MapRevealCue::Action::kReveal});
      else if (type == "set_cursor" && value == "set")
        timeline.cues.push_back({timeline.duration, focus, MapRevealCue::Action::kSetCursor});
    }
  }
  return timeline;
}

MapProfileColor profile_color(const audio::XmlNode* node, MapProfileColor fallback = {}) {
  if (!node) return fallback;
  auto channel = [node](std::string_view key, uint8_t value) {
    const double number = node->number(key, value);
    return std::isfinite(number) ? uint8_t(std::lround(std::clamp(number, 0.0, 255.0))) : value;
  };
  return {channel("r", fallback.r), channel("g", fallback.g), channel("b", fallback.b), channel("a", fallback.a)};
}

void read_line_symbolizer(const audio::XmlNode& sym, std::string_view type, const std::string& filter,
                          std::vector<MapLineSymbolizer>& out) {
  const auto* size = sym.child("Size");
  const double width = size ? size->number("value") : 0.0;
  if (!std::isfinite(width) || width <= 0.0) return;
  const bool fade = type.starts_with("line_fade");
  if (!fade && !type.starts_with("line_coloured")) return;
  const auto primary = profile_color(sym.child("ColourPrimary"));
  const auto secondary = profile_color(sym.child("ColourSecondary"), primary);
  // A transparent secondary defines the edge fade. It leaves the primary route color visible.
  const bool use_secondary = !fade && secondary.a != 0 && !shift::core::iequals_ascii(filter, "route");
  out.push_back({filter, int(sym.number("sort_order", 0)), float(width), fade, use_secondary ? secondary : primary});
}

void read_activity_icon(const audio::XmlNode& symbol, const audio::XmlNode& atlas, const std::string& key,
                        std::unordered_map<std::string, MapActivityIcon>& dst,
                        std::unordered_map<std::string, float>* offset_z = nullptr) {
  const auto* size = symbol.child("DynamicSize");
  if (!size) size = symbol.child("Size");
  if (!size) return;
  const auto* snap = symbol.child("DynamicSnapSize");
  if (!snap) snap = symbol.child("SnapSize");
  const auto axis = [&atlas](std::string_view key, int fallback) {
    const double value = atlas.number(key, fallback);
    return value >= 0 && value <= 256 && std::trunc(value) == value ? int(value) : -1;
  };
  const MapActivityIcon icon{axis("x", -1),
                             axis("y", -1),
                             axis("w", 1),
                             axis("h", 1),
                             axis("x_slots", 0),
                             axis("y_slots", 0),
                             float(size->number("value")),
                             profile_color(symbol.child("ColourPrimary")),
                             snap ? float(snap->number("value")) : 0.0f,
                             int(symbol.number("sort_order"))};
  if (icon.x < 0 || icon.y < 0 || icon.w < 1 || icon.h < 1 || icon.columns < icon.x + icon.w ||
      icon.rows < icon.y + icon.h || !(icon.size > 0.0f) || !std::isfinite(icon.size))
    return;
  if (dst.try_emplace(key, icon).second && offset_z) {
    const auto* off = symbol.child("DynamicFinalOffset");
    if (!off) off = symbol.child("DynamicOffset");
    const double z = off ? off->number("z", 0.0) : 0.0;
    if (std::isfinite(z) && z > 0.0) offset_z->emplace(key, float(z));
  }
}

void read_visible_range(const audio::XmlNode& sym, const std::string& key,
                        std::unordered_map<std::string, MapVisibleRange>& out) {
  const auto* vr = sym.child("VisibleRange");
  if (!vr) return;
  MapVisibleRange r{};
  r.min_distance = float(vr->number("min_distance", 0.0));
  r.min_fade_distance = float(vr->number("min_fade_distance", 0.0));
  r.max_distance = float(vr->number("max_distance", 2800.0));
  r.max_fade_distance = float(vr->number("max_fade_distance", 2400.0));
  out.try_emplace(key, r);
}

}  // namespace

WorldMapBounds MapTileLayer::bounds() const {
  if (columns <= 0 || rows <= 0 || !(height > 0.0)) return {0.0, 0.0, 0.0, 0.0};
  const double width = height * (double(columns) / rows);
  const double north = south + height;
  return std::isfinite(width) && std::isfinite(north) ? WorldMapBounds{west, width, north, height}
                                                      : WorldMapBounds{0.0, 0.0, 0.0, 0.0};
}

bool parse_map_profile(std::string_view xml, MapProfileStyle& out) {
  audio::XmlNode root;
  if (!audio::parse_xml(xml, root, nullptr)) return false;
  const auto* profile = audio::iequals(root.name, "Profile") ? &root : root.child("Profile");
  if (!profile) return false;
  MapProfileStyle style;
  if (const auto* animations = profile->child("animations")) {
    for (const auto& animation : animations->children) {
      if (animation.name != "animation" || animation.attr("name").empty()) continue;
      auto reveal = read_map_reveal(animation);
      if (!reveal.cues.empty()) style.reveals.emplace(animation.attr("name"), std::move(reveal));
    }
  }
  for (const auto& group : profile->children) {
    const auto* filter = group.child("Filter");
    if (!audio::iequals(group.name, "Group") || !filter) continue;
    const std::string tag = lower_ascii(filter->attr("tag"));
    const std::string value = lower_ascii(filter->attr("value"));
    const bool route = tag == "type" && value == "route";
    for (const auto& sym : group.children) {
      if (!audio::iequals(sym.name, "Symbolizer")) continue;
      const std::string type = lower_ascii(sym.attr("type"));
      const auto* atlas = sym.child("Atlas");
      if (tag == "grid_control" && value == "north" && type == "tiles") {
        const auto* image = sym.child("Texture");
        const auto* grid = sym.child("Tiles");
        const auto* offset = sym.child("Offset");
        const auto* size = sym.child("Size");
        if (!image || image->attr("value").empty() || !grid || !offset || !size) continue;
        const double cols = grid->number("horizontal"), rows = grid->number("vertical");
        const double height = size->number("value"), west = offset->number("x"), south = offset->number("z");
        if (!(cols >= 1 && cols <= 32 && rows >= 1 && rows <= 32 && std::trunc(cols) == cols &&
              std::trunc(rows) == rows && height > 0 && std::isfinite(height) && std::isfinite(west) &&
              std::isfinite(south)))
          continue;
        style.backgrounds.push_back({std::string(image->attr("value")), int(cols), int(rows), west, south, height});
      } else if (tag == "road_type") {
        read_line_symbolizer(sym, type, value, style.roads);
      } else if (tag == "type" && value == "track") {
        read_line_symbolizer(sym, type, value, style.track);
      } else if (tag == "type" && value == "group_route") {
        read_line_symbolizer(sym, type, value, style.group_route);
      } else if (tag == "type" && value == "boundary") {
        read_line_symbolizer(sym, type, value, style.boundary);
      } else if (tag == "type" && value == "barn_find_region") {
        if (type == "ellipse") {
          style.barn_find_ellipse.fill = profile_color(sym.child("ColourPrimary"), {255, 255, 255, 255});
          style.barn_find_ellipse.sort_order = int(sym.number("sort_order", 21));
          style.barn_find_ellipse.valid = true;
        } else if (type == "ellipse_alpha") {
          style.barn_find_ellipse.alpha_mask = profile_color(sym.child("ColourPrimary"), {0, 0, 0, 51});
          style.barn_find_ellipse.valid = true;
        }
      } else if (route) {
        read_line_symbolizer(sym, type, value, style.route);
        if (atlas && type.starts_with("icon_")) {
          const auto* size = sym.child("DynamicSize");
          if (!size) size = sym.child("Size");
          style.endpoint = {int(atlas->number("x", -1)), int(atlas->number("y", -1)),
                            size ? float(size->number("value")) : 0.0f, profile_color(sym.child("ColourPrimary"))};
        }
      } else if (atlas && (tag == "activity_type" || tag == "vehicle_type")) {
        style.icon_cells.try_emplace(value, int(atlas->number("x", 0)), int(atlas->number("y", 0)));
        read_visible_range(sym, value, style.activity_visible_ranges);
        if (type == "icon_up" || type == "icon_up_career" || type == "icon_facing" || type == "icon_facing_career" ||
            type == "icon_facing_stunt") {
          read_activity_icon(sym, *atlas, value, style.activity_icons);
        } else if (type == "icon_up_career_new" || type == "icon_facing_career_new") {
          read_activity_icon(sym, *atlas, value, style.career_new_icons, &style.career_new_offset_z);
        }
      }
    }
  }
  auto by_sort_order = [](const MapLineSymbolizer& a, const MapLineSymbolizer& b) {
    return a.sort_order < b.sort_order;
  };
  std::stable_sort(style.roads.begin(), style.roads.end(), by_sort_order);
  std::stable_sort(style.track.begin(), style.track.end(), by_sort_order);
  std::stable_sort(style.route.begin(), style.route.end(), by_sort_order);
  out = std::move(style);
  return true;
}

bool resolve_map_activity_icon(const MapProfileStyle& profile, const MapActivityIconQuery& query,
                               ResolvedMapActivityIcon& out) {
  static constexpr std::array<std::pair<const char*, const char*>, 9> kActivityKeys = {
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
  if (query.kind >= kActivityKeys.size()) return false;
  const auto& keys = kActivityKeys[query.kind];
  const std::string key(query.activity_type.empty() ? (query.completed ? keys.second : keys.first)
                                                    : query.activity_type);
  const auto found = profile.activity_icons.find(key);
  if (found == profile.activity_icons.end()) return false;
  out = {};
  out.icon = found->second;
  // Retail career map icons distinguish race style and podium (blue) vs non-podium/unplayed (orange).
  switch (query.career_style) {
    case MapCareerEventStyle::kCircuit:
      out.icon.x = query.completed ? 3 : 2;
      out.icon.y = 0;
      break;
    case MapCareerEventStyle::kSprint:
      out.icon.x = query.completed ? 0 : 1;
      out.icon.y = 0;
      break;
    case MapCareerEventStyle::kStreet:
      out.icon.x = query.completed ? 4 : 2;
      out.icon.y = query.completed ? 0 : 1;
      break;
    case MapCareerEventStyle::kFinale:
      out.icon.x = 0;
      out.icon.y = 1;
      break;
    case MapCareerEventStyle::kShowcase:
      if (query.completed) out.icon.color.a = 89;
      break;
    case MapCareerEventStyle::kNone:
      break;
  }
  if (query.career_style != MapCareerEventStyle::kNone && !query.completed && !query.attempted) {
    if (const auto nb = profile.career_new_icons.find(key); nb != profile.career_new_icons.end()) {
      out.show_new_badge = true;
      out.new_badge = nb->second;
      if (const auto oz = profile.career_new_offset_z.find(key); oz != profile.career_new_offset_z.end())
        out.new_badge_offset_z = oz->second;
    }
  }
  return true;
}

void draw_resolved_map_icon(ui::List& out, float x, float y, float scale, const std::array<float, 4>& sheet_uv,
                            const ResolvedMapActivityIcon& resolved, bool draw_new_badge, float icon_alpha) {
  const auto& icon = resolved.icon;
  const float r = icon.size * scale * 0.5f;
  const auto c = icon.color;
  const uint8_t a = uint8_t(std::lround(float(c.a) * std::clamp(icon_alpha, 0.0f, 1.0f)));
  out.image(x - r * icon.w, y - r * icon.h, x + r * icon.w, y + r * icon.h, icon.atlas_uv(sheet_uv),
            ui::rgba(c.r, c.g, c.b, a));
  if (draw_new_badge && resolved.show_new_badge) {
    const auto& nb = resolved.new_badge;
    const float nr = nb.size * scale * 0.42f;
    const float ny = y - r - nr * 0.35f;
    const auto nc = nb.color;
    const uint8_t na = uint8_t(std::lround(float(nc.a) * std::clamp(icon_alpha, 0.0f, 1.0f)));
    out.image(x - nr * nb.w, ny - nr * nb.h, x + nr * nb.w, ny + nr * nb.h, nb.atlas_uv(sheet_uv),
              ui::rgba(nc.r, nc.g, nc.b, na));
  }
}

const MapProfileStyle& default_minimap_profile() {
  static const MapProfileStyle profile{
      .roads = {{"dirt", 90, 10.0f, true, {0, 0, 0, 128}},
                {"b", 90, 14.0f, true, {0, 0, 0, 128}},
                {"a", 90, 14.0f, true, {0, 0, 0, 128}},
                {"freeway", 90, 14.0f, true, {0, 0, 0, 128}},
                {"dirt", 100, 10.0f, false, {253, 193, 145, 255}},
                {"b", 110, 14.0f, false, {255, 255, 255, 255}},
                {"a", 110, 14.0f, false, {255, 255, 255, 255}},
                {"freeway", 130, 14.0f, false, {199, 182, 99, 255}}},
      .track = {{"track", 90, 14.0f, true, {0, 0, 0, 128}}, {"track", 155, 14.0f, false, {46, 130, 74, 255}}},
      .route = {{"route", 165, 14.0f, false, {74, 238, 97, 255}}},
      .endpoint = {2, 4, 75.0f, {74, 238, 97, 255}},
      .icon_cells = {},
      .backgrounds = {},
      .activity_icons = {},
      .reveals = {}};
  return profile;
}

std::array<float, 4> MapActivityIcon::atlas_uv(const std::array<float, 4>& sheet) const {
  const float du = (sheet[2] - sheet[0]) / float(columns);
  const float dv = (sheet[3] - sheet[1]) / float(rows);
  return {sheet[0] + x * du, sheet[1] + y * dv, sheet[0] + (x + w) * du, sheet[1] + (y + h) * dv};
}

}  // namespace carview
