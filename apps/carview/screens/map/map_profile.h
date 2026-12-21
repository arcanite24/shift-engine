#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "screens/world_map_projection.h"

namespace carview {

namespace ui {
class List;
}

struct MapProfileColor {
  uint8_t r = 255;
  uint8_t g = 255;
  uint8_t b = 255;
  uint8_t a = 255;
};

struct MapLineSymbolizer {
  std::string filter_value;
  int sort_order = 0;
  float width = 0.0f;
  bool fade = false;
  MapProfileColor color;
};

struct MapRouteEndpoint {
  int cell_x = -1;
  int cell_y = -1;
  float size = 0.0f;
  MapProfileColor color;

  bool valid() const { return cell_x >= 0 && cell_x < 8 && cell_y >= 0 && cell_y < 8 && size > 0.0f; }
};

struct MapEllipseStyle {
  MapProfileColor fill{255, 255, 255, 255};
  MapProfileColor alpha_mask{0, 0, 0, 51};
  int sort_order = 21;
  bool valid = false;
};

struct MapVisibleRange {
  float min_distance = 0.0f;
  float min_fade_distance = 0.0f;
  float max_distance = 2800.0f;
  float max_fade_distance = 2400.0f;
};

struct MapTileLayer {
  std::string texture;
  int columns = 0;
  int rows = 0;
  double west = 0.0;
  double south = 0.0;
  double height = 0.0;

  WorldMapBounds bounds() const;
};

struct MapActivityIcon {
  int x = 0, y = 0, w = 1, h = 1;
  int columns = 0, rows = 0;
  float size = 0.0f;
  MapProfileColor color;

  std::array<float, 4> atlas_uv(const std::array<float, 4>& sheet) const;
  float snap_size = 0.0f;
  int sort_order = 0;
};

enum class MapCareerEventStyle : uint8_t {
  kNone = 0,
  kCircuit = 1,
  kSprint = 2,
  kStreet = 3,
  kFinale = 4,
  kShowcase = 5,
};

struct MapActivityIconQuery {
  uint8_t kind = 0;
  std::string_view activity_type{};
  MapCareerEventStyle career_style = MapCareerEventStyle::kNone;
  bool completed = false;
  bool attempted = false;
};

struct ResolvedMapActivityIcon {
  MapActivityIcon icon{};
  bool show_new_badge = false;
  MapActivityIcon new_badge{};
  float new_badge_offset_z = 0.0f;
};

struct MapRevealCue {
  enum class Action { kReveal, kSetCursor };
  double time = 0.0;
  std::array<double, 2> focus{};
  Action action = Action::kReveal;
};

struct MapRevealTimeline {
  double duration = 0.0;
  std::vector<MapRevealCue> cues;
};

struct MapRevealMarker {
  int event_id = 0;
  std::array<double, 3> position{};
};

struct MapRevealPlayback {
  bool started = false;
  std::vector<MapRevealMarker> pending;
  double time = 0.0;
  size_t next_cue = 0;

  bool hides(int event_id) const;
  std::optional<std::array<double, 2>> step(const MapRevealTimeline& timeline, float dt);
};

struct MapProfileStyle {
  std::vector<MapLineSymbolizer> roads;
  std::vector<MapLineSymbolizer> track;
  std::vector<MapLineSymbolizer> route;
  std::vector<MapLineSymbolizer> group_route;
  std::vector<MapLineSymbolizer> boundary;
  MapEllipseStyle barn_find_ellipse;
  MapRouteEndpoint endpoint;
  std::unordered_map<std::string, std::pair<int, int>> icon_cells;
  std::vector<MapTileLayer> backgrounds;
  std::unordered_map<std::string, MapActivityIcon> activity_icons;
  std::unordered_map<std::string, MapVisibleRange> activity_visible_ranges;
  std::unordered_map<std::string, MapActivityIcon> career_new_icons;
  std::unordered_map<std::string, float> career_new_offset_z;
  std::unordered_map<std::string, MapRevealTimeline> reveals;
};

bool parse_map_profile(std::string_view xml, MapProfileStyle& out);
bool resolve_map_activity_icon(const MapProfileStyle& profile, const MapActivityIconQuery& query,
                               ResolvedMapActivityIcon& out);
void draw_resolved_map_icon(ui::List& out, float x, float y, float scale, const std::array<float, 4>& sheet_uv,
                            const ResolvedMapActivityIcon& resolved, bool draw_new_badge = true,
                            float icon_alpha = 1.0f);
const MapProfileStyle& default_minimap_profile();
void draw_map_polyline(ui::List& out, std::span<const std::array<double, 2>> points,
                       std::span<const MapLineSymbolizer> symbols, const WorldMapBounds& bounds,
                       const std::array<float, 4>& viewport, float width, float height);

}  // namespace carview
