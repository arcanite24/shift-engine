#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace carview {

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

struct MapProfileStyle {
  std::vector<MapLineSymbolizer> roads;
  std::vector<MapLineSymbolizer> track;
  std::vector<MapLineSymbolizer> route;
  MapRouteEndpoint endpoint;
  std::unordered_map<std::string, std::pair<int, int>> icon_cells;
};

bool parse_map_profile(std::string_view xml, MapProfileStyle& out);
const MapProfileStyle& default_minimap_profile();

}  // namespace carview
