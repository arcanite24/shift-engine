#include "screens/map/ui4_map_tiles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "shift/core/string_utils.h"
#include "titles/shared/forzatech_ui_codecs.h"
#include "traffic/roads.h"
#include "ui/ui4_retail_internal.h"

namespace carview {
namespace {

uint32_t read_be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24u) | (uint32_t(p[1]) << 16u) | (uint32_t(p[2]) << 8u) | uint32_t(p[3]);
}

bool xds_needs_linear_premul_to_srgb(std::span<const uint8_t> raw) {
  constexpr size_t kHeaderSize = 0x34u;
  constexpr size_t kFetchOffset = 0x1Cu;
  if (raw.size() < kHeaderSize || read_be32(raw.data()) != 3u) return false;
  const uint32_t f0 = read_be32(raw.data() + kFetchOffset);
  const uint32_t f1 = read_be32(raw.data() + kFetchOffset + 4u);
  if ((f0 & 3u) != 2u) return false;
  const uint32_t format = f1 & 0x3Fu;
  const bool gamma = (((f0 >> 2u) & 3u) == 3u) && (((f0 >> 4u) & 3u) == 3u) && (((f0 >> 6u) & 3u) == 3u);
  return !gamma && format == 6u;
}

void convert_rgba_linear_premul_to_srgb_straight(std::vector<uint8_t>& rgba) {
  auto lin_to_srgb_u8 = [](float c) -> uint8_t {
    c = std::clamp(c, 0.0f, 1.0f);
    const float s = (c <= 0.0031308f) ? (12.92f * c) : (1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f);
    return uint8_t(std::clamp(int(std::lround(s * 255.0f)), 0, 255));
  };
  static const std::array<uint8_t, 256> kAlphaLut = []() {
    std::array<uint8_t, 256> lut{};
    lut[0] = 0;
    lut[255] = 255;
    for (int i = 1; i < 255; ++i) {
      const float a_lin = float(i) / 255.0f;
      const float a_srgb = 1.0f - std::pow(1.0f - a_lin, 1.0f / 2.2f);
      lut[size_t(i)] = uint8_t(std::clamp(int(std::lround(a_srgb * 255.0f)), 0, 255));
    }
    return lut;
  }();
  const size_t px_count = rgba.size() / 4u;
  uint8_t* p = rgba.data();
  for (size_t i = 0; i < px_count; ++i, p += 4) {
    const uint8_t a = p[3];
    if (a == 0) {
      p[0] = p[1] = p[2] = 0;
      continue;
    }
    const float inv_a = 1.0f / float(a);
    p[0] = lin_to_srgb_u8(float(p[0]) * inv_a);
    p[1] = lin_to_srgb_u8(float(p[1]) * inv_a);
    p[2] = lin_to_srgb_u8(float(p[2]) * inv_a);
    p[3] = kAlphaLut[a];
  }
}

}  // namespace

const MapTileLayer* RetailUiBridge::map_layer(bool high) const {
  const auto matches = [high](const MapTileLayer& layer) { return (layer.columns * layer.rows > 1) == high; };
  const auto it = std::ranges::find_if(full_profile.backgrounds, matches);
  return it == full_profile.backgrounds.end() ? nullptr : &*it;
}

WorldMapBounds retail_map_bounds() {
  if (auto bridge = ui4retail::active_bridge()) {
    ui4retail::ensure_map_profiles_loaded(*bridge, bridge->vfs);
    if (const auto* layer = bridge->map_layer(true)) return layer->bounds();
    if (const auto* layer = bridge->map_layer(false)) return layer->bounds();
  }
  return {0.0, 0.0, 0.0, 0.0};
}

bool retail_map_world_to_uv(double wx, double wz, float& out_u, float& out_v) {
  return world_to_map_uv(retail_map_bounds(), wx, wz, out_u, out_v);
}

bool retail_map_uv_to_world(float u, float v, double& out_wx, double& out_wz) {
  return map_uv_to_world(retail_map_bounds(), u, v, out_wx, out_wz);
}

std::array<float, 2> retail_map_half_size(float zoom, float aspect, const std::array<float, 4>& uv) {
  const auto bounds = retail_map_bounds();
  const float ratio = bounds.height_z > 0.0 ? float(bounds.width_x / bounds.height_z) / aspect : 1.0f;
  const float half_u = 0.5f * std::min(uv[2] - uv[0], (uv[3] - uv[1]) / ratio) / std::max(1.0f, zoom);
  return {half_u, half_u * ratio};
}

std::array<float, 4> retail_map_viewport(const WorldMapViewParams& view, float aspect) {
  const auto [half_u, half_v] = retail_map_half_size(view.zoom, aspect, view.frame_uv);
  return clamp_map_viewport(view.default_center[0] + view.pan_u, view.default_center[1] + view.pan_v, half_u, half_v,
                            view.frame_uv);
}

const std::array<uint8_t, 256>& retail_map_gamma_lut() {
  static const std::array<uint8_t, 256> kLut = [] {
    std::array<uint8_t, 256> t{};
    for (int i = 0; i < 256; ++i) {
      t[size_t(i)] = uint8_t(std::clamp(int(std::pow(float(i) / 255.0f, 0.89f) * 255.0f + 0.5f), 0, 255));
    }
    return t;
  }();
  return kLut;
}

void draw_retail_map_roads(ui::List& out_ui, const traffic::Roads* nav_roads, float vis_u0, float vis_v0, float vis_u1,
                           float vis_v1, float fw, float fh, float sc_val, const MapProfileStyle& profile) {
  const float du = std::max(1e-4f, vis_u1 - vis_u0);
  const float dv = std::max(1e-4f, vis_v1 - vis_v0);
  const auto bounds = retail_map_bounds();
  if (!(bounds.width_x > 0.0) || !nav_roads || nav_roads->roads().empty()) return;
  auto uv_to_scr = [&](float u, float v) -> std::array<float, 2> {
    return {((u - vis_u0) / du) * fw, ((v - vis_v0) / dv) * fh};
  };

  const float pixels_per_meter = fw / (du * float(bounds.width_x));
  for (const auto& symbol : profile.roads) {
    const float w = std::max(0.8f, symbol.width * pixels_per_meter) + (symbol.fade ? 1.6f * sc_val : 0.0f);
    const auto c = symbol.color;
    const uint32_t col = ui::rgba(c.r, c.g, c.b, symbol.fade ? std::min<uint8_t>(c.a, 145) : c.a);
    for (const auto& rd : nav_roads->roads()) {
      if (rd.points.size() < 2u || !shift::core::iequals_ascii(rd.type, symbol.filter_value)) continue;
      const size_t step = (rd.points.size() > 60u) ? 2u : 1u;
      float pu0 = 0.0f, pv0 = 0.0f;
      if (!world_to_map_uv(bounds, rd.points[0].x, rd.points[0].z, pu0, pv0)) continue;
      auto p0 = uv_to_scr(pu0, pv0);
      for (size_t i = step; i < rd.points.size(); i += step) {
        float pu1 = 0.0f, pv1 = 0.0f;
        if (!world_to_map_uv(bounds, rd.points[i].x, rd.points[i].z, pu1, pv1)) continue;
        const auto p1 = uv_to_scr(pu1, pv1);
        const bool off = (p0[0] < -20.0f && p1[0] < -20.0f) || (p0[0] > fw + 20.0f && p1[0] > fw + 20.0f) ||
                         (p0[1] < -20.0f && p1[1] < -20.0f) || (p0[1] > fh + 20.0f && p1[1] > fh + 20.0f);
        if (!off) out_ui.line(p0[0], p0[1], p1[0], p1[1], w, col);
        p0 = p1;
      }
    }
  }
}

namespace ui4retail {
using shift::core::lower_ascii;

bool read_bridge_asset(RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, std::string_view rel_path,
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

bool decode_xds_to_srgb_rgba(std::span<const uint8_t> raw, uint32_t& out_w, uint32_t& out_h,
                             std::vector<uint8_t>& out_rgba) {
  if (!decode_forzatech_xds_base(raw, out_w, out_h, out_rgba)) return false;
  if (xds_needs_linear_premul_to_srgb(raw)) {
    convert_rgba_linear_premul_to_srgb_straight(out_rgba);
  }
  return true;
}

void downsample_rgba_halving(uint32_t& width, uint32_t& height, std::vector<uint8_t>& rgba, uint32_t max_dim) {
  while (width > max_dim || height > max_dim) {
    const uint32_t nw = std::max(1u, width >> 1u);
    const uint32_t nh = std::max(1u, height >> 1u);
    std::vector<uint8_t> next(size_t(nw) * nh * 4u);
    for (uint32_t y = 0; y < nh; ++y) {
      const uint32_t sy0 = std::min(y * 2u, height - 1u);
      const uint32_t sy1 = std::min(y * 2u + 1u, height - 1u);
      for (uint32_t x0 = 0; x0 < nw; ++x0) {
        const uint32_t sx0 = std::min(x0 * 2u, width - 1u);
        const uint32_t sx1 = std::min(x0 * 2u + 1u, width - 1u);
        const uint8_t* p00 = &rgba[(size_t(sy0) * width + sx0) * 4u];
        const uint8_t* p10 = &rgba[(size_t(sy0) * width + sx1) * 4u];
        const uint8_t* p01 = &rgba[(size_t(sy1) * width + sx0) * 4u];
        const uint8_t* p11 = &rgba[(size_t(sy1) * width + sx1) * 4u];
        uint8_t* dst = &next[(size_t(y) * nw + x0) * 4u];
        for (int c = 0; c < 4; ++c) {
          dst[c] = uint8_t((uint32_t(p00[c]) + p10[c] + p01[c] + p11[c] + 2u) >> 2u);
        }
      }
    }
    width = nw;
    height = nh;
    rgba = std::move(next);
  }
}

void ensure_map_profiles_loaded(RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs) {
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

void ensure_map_icon_sheets_loaded(RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs,
                                   std::string_view lang) {
  const std::string lcode = lang.empty() ? std::string("EN") : upper_utf8(lang);
  const std::string llo = lower_ascii(lcode);
  if (bridge.icon_sheet_lang == lcode &&
      (!bridge.has_icon_sheet_large || ui::atlas_find("ui4.map.icons.large." + llo, bridge.icon_sheet_large_uv)) &&
      (!bridge.has_icon_sheet_small || ui::atlas_find("ui4.map.icons.small." + llo, bridge.icon_sheet_small_uv)) &&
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
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (!decode_xds_to_srgb_rgba(raw, w, h, rgba)) return false;
    downsample_rgba_halving(w, h, rgba, 512u);
    return ui::atlas_image(key, w, h, rgba, out_uv, /*transient=*/false);
  };
  bridge.has_icon_sheet_large = load_sheet("MapIconSheet.xds", "ui4.map.icons.large", bridge.icon_sheet_large_uv);
  bridge.has_icon_sheet_small = load_sheet("MapIconSheetSmall.xds", "ui4.map.icons.small", bridge.icon_sheet_small_uv);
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

void load_map_tile(RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, const MapTileLayer& layer, int row,
                   int col, uint32_t limit, MapTileRgba& tile) {
  if (tile.attempted) return;
  tile.attempted = true;
  std::vector<uint8_t> raw;
  if (!read_bridge_asset(bridge, vfs, map_tile_path(layer, row, col), raw)) return;
  uint32_t w = 0, h = 0;
  std::vector<uint8_t> rgba;
  if (!decode_xds_to_srgb_rgba(raw, w, h, rgba)) return;
  downsample_rgba_halving(w, h, rgba, limit);
  const auto& gamma = retail_map_gamma_lut();
  for (size_t i = 0; i < rgba.size(); i += 4) {
    for (size_t ch = 0; ch < 3; ++ch) rgba[i + ch] = gamma[rgba[i + ch]];
    rgba[i + 3] = 255;
  }
  tile = {w, h, std::move(rgba), true};
}

MapTileRgba& high_tile(RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, const MapTileLayer& layer,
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

std::array<float, 4> map_content(RetailUiBridge& bridge) {
  if (const auto* layer = bridge.map_layer(true)) {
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

bool draw_retail_map_background(ui::List& out, RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs,
                                const std::array<float, 4>& viewport, float width, float height) {
  if (const auto* low = bridge.map_layer(false)) load_map_tile(bridge, vfs, *low, 0, 0, 1024u, bridge.low_map);
  bool drawn = draw_map_tile(out, bridge.low_map, "ui4.map.low", {0.0f, 0.0f, 1.0f, 1.0f}, viewport, width, height);
  if (const auto* layer = bridge.map_layer(true)) {
    const auto index = [](float uv, int span) { return std::clamp(int(uv * float(span)), 0, span - 1); };
    for (int r = index(viewport[1], layer->rows); r <= index(viewport[3], layer->rows); ++r) {
      for (int c = index(viewport[0], layer->columns); c <= index(viewport[2], layer->columns); ++c) {
        const std::array bounds{float(c) / layer->columns, float(r) / layer->rows, float(c + 1) / layer->columns,
                                float(r + 1) / layer->rows};
        const auto& tile = high_tile(bridge, vfs, *layer, r, c);
        const auto key = "ui4.map.tile." + std::to_string(r * layer->columns + c);
        drawn |= draw_map_tile(out, tile, key, bounds, viewport, width, height);
      }
    }
  }
  return drawn;
}

}  // namespace ui4retail

std::array<float, 4> retail_map_content_uv() {
  if (const auto bridge = ui4retail::active_bridge()) {
    ui4retail::ensure_map_profiles_loaded(*bridge, bridge->vfs);
    if (!bridge->map_content_uv) bridge->map_content_uv = ui4retail::map_content(*bridge);
    return *bridge->map_content_uv;
  }
  return {0.0f, 0.0f, 1.0f, 1.0f};
}

}  // namespace carview
