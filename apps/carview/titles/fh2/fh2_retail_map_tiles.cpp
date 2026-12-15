#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"

namespace carview {
const MapTileLayer* Fh2RetailUiBridge::map_layer(bool high) const {
  const auto matches = [high](const MapTileLayer& layer) { return (layer.columns * layer.rows > 1) == high; };
  const auto it = std::ranges::find_if(full_profile.backgrounds, matches);
  return it == full_profile.backgrounds.end() ? nullptr : &*it;
}

WorldMapBounds fh2_map_bounds() {
  if (auto bridge = fh2ui::active_bridge()) {
    fh2ui::ensure_map_profiles_loaded(*bridge, bridge->vfs);
    if (const auto* layer = bridge->map_layer(true)) return layer->bounds();
    if (const auto* layer = bridge->map_layer(false)) return layer->bounds();
  }
  return {0.0, 0.0, 0.0, 0.0};
}

bool fh2_map_world_to_uv(double wx, double wz, float& out_u, float& out_v) {
  return world_to_map_uv(fh2_map_bounds(), wx, wz, out_u, out_v);
}

bool fh2_map_uv_to_world(float u, float v, double& out_wx, double& out_wz) {
  return map_uv_to_world(fh2_map_bounds(), u, v, out_wx, out_wz);
}

namespace fh2ui {
using shift::core::lower_ascii;

bool read_bridge_asset(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, std::string_view rel_path,
                       std::vector<uint8_t>& out) {
  out.clear();
  const std::string lo = lower_ascii(rel_path);
  const size_t slash = lo.find_last_of('/');
  const std::string base = (slash == std::string::npos) ? lo : lo.substr(slash + 1);

  auto try_zip = [&](shift::vfs::StreamingZipArchive& z) -> bool {
    if (!z.is_open()) return false;
    if (z.has_member(lo) && z.read_member(lo, out, nullptr)) return !out.empty();
    std::string matched;
    if (!base.empty() && z.find_by_basename(base, matched) && z.read_member(matched, out, nullptr)) {
      return !out.empty();
    }
    return false;
  };
  const shift::vfs::VirtualFileSystem* use_vfs = vfs ? vfs : bridge.vfs;
  if (use_vfs) {
    if (use_vfs->read_file(lo, out, nullptr) && !out.empty()) return true;
    if (use_vfs->read_file("media/ui/" + lo, out, nullptr) && !out.empty()) return true;
    if (use_vfs->read_file("media/ui/textures/" + lo, out, nullptr) && !out.empty()) return true;
    if (use_vfs->read_file("media/ui/textures/horizon/" + lo, out, nullptr) && !out.empty()) return true;
  }
  return try_zip(bridge.horizon_zip) || try_zip(bridge.tex_zip) || try_zip(bridge.ui_zip);
}

void downsample_halving_to_limit(fh1::RgbaImage& img, uint32_t max_dim) {
  while (img.width > max_dim || img.height > max_dim) {
    const uint32_t nw = std::max(1u, img.width >> 1u);
    const uint32_t nh = std::max(1u, img.height >> 1u);
    fh1::RgbaImage next{};
    next.width = nw;
    next.height = nh;
    next.rgba.resize(size_t(nw) * nh * 4u);
    for (uint32_t y = 0; y < nh; ++y) {
      const uint32_t sy0 = std::min(y * 2u, img.height - 1u);
      const uint32_t sy1 = std::min(y * 2u + 1u, img.height - 1u);
      for (uint32_t x0 = 0; x0 < nw; ++x0) {
        const uint32_t sx0 = std::min(x0 * 2u, img.width - 1u);
        const uint32_t sx1 = std::min(x0 * 2u + 1u, img.width - 1u);
        const uint8_t* p00 = &img.rgba[(size_t(sy0) * img.width + sx0) * 4u];
        const uint8_t* p10 = &img.rgba[(size_t(sy0) * img.width + sx1) * 4u];
        const uint8_t* p01 = &img.rgba[(size_t(sy1) * img.width + sx0) * 4u];
        const uint8_t* p11 = &img.rgba[(size_t(sy1) * img.width + sx1) * 4u];
        uint8_t* dst = &next.rgba[(size_t(y) * nw + x0) * 4u];
        for (int c = 0; c < 4; ++c) {
          dst[c] = uint8_t((uint32_t(p00[c]) + p10[c] + p01[c] + p11[c] + 2u) >> 2u);
        }
      }
    }
    img = std::move(next);
  }
}

void ensure_map_profiles_loaded(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs) {
  if (bridge.profiles_loaded) return;
  bridge.profiles_loaded = true;
  std::vector<uint8_t> bytes;
  if (read_bridge_asset(bridge, vfs, "media/ui/mapprofilefullscreen.xml", bytes) ||
      read_bridge_asset(bridge, vfs, "mapprofilefullscreen.xml", bytes)) {
    std::string_view sv(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    parse_map_profile(sv, bridge.full_profile);
  }
  if (read_bridge_asset(bridge, vfs, "media/ui/mapprofileminimap.xml", bytes) ||
      read_bridge_asset(bridge, vfs, "mapprofileminimap.xml", bytes)) {
    std::string_view sv(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    parse_map_profile(sv, bridge.mini_profile);
  }
}

void ensure_map_icon_sheets_loaded(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs,
                                   std::string_view lang) {
  const std::string lcode = lang.empty() ? std::string("EN") : upper_utf8(lang);
  const std::string llo = lower_ascii(lcode);
  if (bridge.icon_sheet_lang == lcode &&
      (!bridge.has_icon_sheet_large || ui::atlas_find("fh2.map.icons.large." + llo, bridge.icon_sheet_large_uv)) &&
      (!bridge.has_icon_sheet_small || ui::atlas_find("fh2.map.icons.small." + llo, bridge.icon_sheet_small_uv)) &&
      (bridge.has_icon_sheet_large || bridge.has_icon_sheet_small)) {
    return;
  }
  bridge.icon_sheet_lang = lcode;
  auto load_sheet = [&](std::string_view filename, std::string_view atlas_key, std::array<float, 4>& out_uv) -> bool {
    const std::string key = std::string(atlas_key) + "." + lower_ascii(lcode);
    if (ui::atlas_find(key, out_uv)) return true;
    std::vector<uint8_t> raw;
    const std::string loc_p = "map/icons/mapicons/" + lower_ascii(lcode) + "/" + lower_ascii(filename);
    const std::string en_p = "map/icons/mapicons/en/" + lower_ascii(filename);
    bool got = false;
    if (bridge.horizon_zip.is_open()) {
      if (lcode != "EN" && bridge.horizon_zip.has_member(loc_p)) {
        got = bridge.horizon_zip.read_member(loc_p, raw, nullptr);
      }
      if (!got && bridge.horizon_zip.has_member(en_p)) {
        got = bridge.horizon_zip.read_member(en_p, raw, nullptr);
      }
    }
    if (!got) {
      got = (lcode != "EN" && read_bridge_asset(bridge, vfs, loc_p, raw)) || read_bridge_asset(bridge, vfs, en_p, raw);
    }
    if (!got || raw.empty()) return false;
    fh1::XdsResult x = fh1::decode_xds(raw, /*base_only=*/true);
    if (x.levels.empty() || x.levels[0].rgba.empty()) return false;
    if (!x.header.gamma && x.header.format == 6u) {
      fh1::convert_linear_premul_to_srgb_straight(x.levels[0]);
    }
    fh1::RgbaImage img = std::move(x.levels[0]);
    downsample_halving_to_limit(img, 512u);
    return ui::atlas_image(key, img.width, img.height, img.rgba, out_uv, /*transient=*/false);
  };
  bridge.has_icon_sheet_large = load_sheet("MapIconSheet.xds", "fh2.map.icons.large", bridge.icon_sheet_large_uv);
  bridge.has_icon_sheet_small = load_sheet("MapIconSheetSmall.xds", "fh2.map.icons.small", bridge.icon_sheet_small_uv);
}

std::array<float, 4> map_icon_cell_uv(const std::array<float, 4>& sheet_uv, int cx, int cy) {
  const float du = (sheet_uv[2] - sheet_uv[0]) / 8.0f;
  const float dv = (sheet_uv[3] - sheet_uv[1]) / 8.0f;
  const float eps_u = du * 0.02f;
  const float eps_v = dv * 0.02f;
  return {
      sheet_uv[0] + float(cx) * du + eps_u,
      sheet_uv[1] + float(cy) * dv + eps_v,
      sheet_uv[0] + float(cx + 1) * du - eps_u,
      sheet_uv[1] + float(cy + 1) * dv - eps_v,
  };
}

namespace {

std::string map_tile_path(const MapTileLayer& layer, int row, int column) {
  std::string path = lower_ascii(layer.texture);
  std::ranges::replace(path, '\\', '/');
  if (path.starts_with("horizon/")) path.erase(0, sizeof("horizon/") - 1);
  if (const auto dot = path.find_last_of('.'); dot != std::string::npos) path.resize(dot);
  return path + "-" + std::to_string(row) + "-" + std::to_string(column) + ".xds";
}

void load_map_tile(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, const MapTileLayer& layer,
                   int row, int col, uint32_t limit, MapTileRgba& tile) {
  if (tile.attempted) return;
  tile.attempted = true;
  std::vector<uint8_t> raw;
  if (!read_bridge_asset(bridge, vfs, map_tile_path(layer, row, col), raw)) return;
  auto x = fh1::decode_xds(raw, /*base_only=*/true);
  if (x.levels.empty() || x.levels[0].rgba.empty()) return;
  auto& image = x.levels[0];
  if (!x.header.gamma && x.header.format == 6u) fh1::convert_linear_premul_to_srgb_straight(image);
  downsample_halving_to_limit(image, limit);
  const auto& gamma = fh2_map_gamma_lut();
  for (size_t i = 0; i < image.rgba.size(); i += 4) {
    for (size_t ch = 0; ch < 3; ++ch) image.rgba[i + ch] = gamma[image.rgba[i + ch]];
    image.rgba[i + 3] = 255;
  }
  tile = {image.width, image.height, std::move(image.rgba), true};
}

MapTileRgba& high_tile(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, const MapTileLayer& layer,
                       int row, int col) {
  if (bridge.high_tiles.empty()) bridge.high_tiles.resize(size_t(layer.rows * layer.columns));
  auto& tile = bridge.high_tiles[size_t(row * layer.columns + col)];
  load_map_tile(bridge, vfs, layer, row, col, 512u, tile);
  return tile;
}

float tile_padding(const MapTileRgba& tile, bool right) {
  if (tile.rgba.empty()) return 0.0f;
  for (uint32_t i = 0; i < tile.w; ++i) {
    const uint32_t x = right ? tile.w - 1 - i : i;
    for (uint32_t y = 0; y < tile.h; ++y) {
      const auto* pixel = &tile.rgba[(size_t(y) * tile.w + x) * 4];
      if (pixel[0] || pixel[1] || pixel[2]) return float(i) / float(tile.w);
    }
  }
  return 1.0f;
}

std::array<float, 4> map_content(Fh2RetailUiBridge& bridge) {
  if (const auto* layer = bridge.map_layer(true)) {
    // Outside tiles include black padding across all rows of the authored map.
    std::array<float, 2> padding{1.0f, 1.0f};
    for (int row = 0; row < layer->rows; ++row) {
      padding[0] = std::min(padding[0], tile_padding(high_tile(bridge, bridge.vfs, *layer, row, 0), false));
      padding[1] =
          std::min(padding[1], tile_padding(high_tile(bridge, bridge.vfs, *layer, row, layer->columns - 1), true));
    }
    const float left = padding[0] / float(layer->columns), right = padding[1] / float(layer->columns);
    if (left + right < 1.0f) return {left, 0.0f, 1.0f - right, 1.0f};
  }
  return {0.0f, 0.0f, 1.0f, 1.0f};
}

bool draw_map_tile(ui::List& out, const MapTileRgba& tile, const std::string& key, const std::array<float, 4>& bounds,
                   const std::array<float, 4>& viewport, float width, float height) {
  const float u0 = std::max(bounds[0], viewport[0]), v0 = std::max(bounds[1], viewport[1]);
  const float u1 = std::min(bounds[2], viewport[2]), v1 = std::min(bounds[3], viewport[3]);
  if (tile.rgba.empty() || u1 <= u0 || v1 <= v0) return false;
  std::array<float, 4> uv;
  if (!ui::atlas_image(key, tile.w, tile.h, tile.rgba, uv, /*transient=*/true)) return false;
  const auto [x0, y0] = map_uv_to_screen(viewport, u0, v0, width, height);
  const auto [x1, y1] = map_uv_to_screen(viewport, u1, v1, width, height);
  const auto u = [&](float p) { return std::lerp(uv[0], uv[2], (p - bounds[0]) / (bounds[2] - bounds[0])); };
  const auto v = [&](float p) { return std::lerp(uv[1], uv[3], (p - bounds[1]) / (bounds[3] - bounds[1])); };
  out.image(x0, y0, x1, y1, {u(u0), v(v0), u(u1), v(v1)}, ui::rgba(255, 255, 255, 255));
  return true;
}

}  // namespace

bool draw_fh2_map_background(ui::List& out, Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs,
                             const std::array<float, 4>& viewport, float width, float height) {
  if (const auto* low = bridge.map_layer(false)) load_map_tile(bridge, vfs, *low, 0, 0, 1024u, bridge.low_map);
  bool drawn = draw_map_tile(out, bridge.low_map, "fh2.map.low", {0.0f, 0.0f, 1.0f, 1.0f}, viewport, width, height);
  if (const auto* layer = bridge.map_layer(true)) {
    const auto index = [](float uv, int span) { return std::clamp(int(uv * float(span)), 0, span - 1); };
    for (int r = index(viewport[1], layer->rows); r <= index(viewport[3], layer->rows); ++r) {
      for (int c = index(viewport[0], layer->columns); c <= index(viewport[2], layer->columns); ++c) {
        const std::array bounds{float(c) / layer->columns, float(r) / layer->rows, float(c + 1) / layer->columns,
                                float(r + 1) / layer->rows};
        const auto& tile = high_tile(bridge, vfs, *layer, r, c);
        const auto key = "fh2.map.tile." + std::to_string(r * layer->columns + c);
        drawn |= draw_map_tile(out, tile, key, bounds, viewport, width, height);
      }
    }
  }
  return drawn;
}

}  // namespace fh2ui

std::array<float, 4> fh2_map_content_uv() {
  if (const auto bridge = fh2ui::active_bridge()) {
    fh2ui::ensure_map_profiles_loaded(*bridge, bridge->vfs);
    if (!bridge->map_content_uv) bridge->map_content_uv = fh2ui::map_content(*bridge);
    return *bridge->map_content_uv;
  }
  return {0.0f, 0.0f, 1.0f, 1.0f};
}

}  // namespace carview
