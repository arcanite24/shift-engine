#pragma once

#include <cstdint>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

#include "fh1data/bytes.h"
#include "fh1data/collision.h"

namespace re_tool {

// Cross-check the independent inspector against the engine parser on the same bytes.
inline std::string inspect_collision(std::string_view name, std::span<const uint8_t> bytes) {
  std::string error;
  std::ostringstream out;
  if (name.ends_with(".col")) {
    if (bytes.size() < 84 || fh1::load_be32(bytes.data() + 76) > bytes.size() / 24)
      throw std::runtime_error("invalid collision index size");
    fh1::ColIndex index;
    if (!fh1::parse_col(bytes, index, &error)) throw std::runtime_error(error);
    out << "{\"width\":" << index.width << ",\"height\":" << index.height << ",\"records\":" << index.records.size()
        << '}';
  } else if (name.ends_with(".fiz")) {
    if (bytes.size() < 40 || fh1::load_be32(bytes.data() + 32) > bytes.size() / 16 ||
        fh1::load_be32(bytes.data() + 36) > bytes.size() / 32)
      throw std::runtime_error("invalid collision tile size");
    fh1::FizTile tile;
    if (!fh1::parse_fiz(bytes, tile, &error)) throw std::runtime_error(error);
    out << "{\"vertices\":" << tile.vertices.size() << ",\"triangles\":" << tile.triangles.size() << ",\"grid\":["
        << tile.grid_x << ',' << tile.grid_z << "],\"routes\":[";
    for (size_t i = 0; i < tile.routes.size(); ++i) {
      if (i) out << ',';
      out << tile.routes[i];
    }
    out << "]}";
  } else {
    throw std::invalid_argument("collision inspection requires a .col or .fiz file");
  }
  return out.str();
}

}  // namespace re_tool
