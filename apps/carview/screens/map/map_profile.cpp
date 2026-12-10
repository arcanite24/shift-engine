#include "screens/map/map_profile.h"

#include <algorithm>
#include <cmath>

#include "audio/xml.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {

using shift::core::lower_ascii;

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

}  // namespace

bool parse_map_profile(std::string_view xml, MapProfileStyle& out) {
  audio::XmlNode root;
  if (!audio::parse_xml(xml, root, nullptr)) return false;
  const auto* profile = audio::iequals(root.name, "Profile") ? &root : root.child("Profile");
  if (!profile) return false;
  MapProfileStyle style;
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
      if (tag == "road_type") {
        read_line_symbolizer(sym, type, value, style.roads);
      } else if (tag == "type" && value == "track") {
        read_line_symbolizer(sym, type, value, style.track);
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
      .endpoint = {3, 5, 75.0f, {74, 238, 97, 255}},
      .icon_cells = {}};
  return profile;
}

}  // namespace carview
