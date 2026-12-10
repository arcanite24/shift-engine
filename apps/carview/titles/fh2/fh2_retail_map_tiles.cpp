#include "titles/fh2/fh2_retail_ui_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "shift/core/string_utils.h"
#include "titles/fh2/fh2_retail_ui_tiles.h"

namespace carview::fh2ui {
using shift::core::lower_ascii;
// --- Horizon.zip Map Tile Cache, MapProfile XML & MapIconSheet -------------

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
  if (try_zip(bridge.horizon_zip)) return true;
  if (try_zip(bridge.tex_zip)) return true;
  if (try_zip(bridge.ui_zip)) return true;

  const shift::vfs::VirtualFileSystem* use_vfs = vfs ? vfs : bridge.vfs;
  if (use_vfs) {
    if (use_vfs->read_file(lo, out, nullptr) && !out.empty()) return true;
    if (use_vfs->read_file("media/ui/" + lo, out, nullptr) && !out.empty()) return true;
    if (use_vfs->read_file("media/ui/textures/" + lo, out, nullptr) && !out.empty()) return true;
    if (use_vfs->read_file("media/ui/textures/horizon/" + lo, out, nullptr) && !out.empty()) return true;
  }
  return false;
}

bool decode_xds_into_tile(std::span<const uint8_t> raw, MapTileRgba& dst) {
  fh1::XdsResult x = fh1::decode_xds(raw, /*base_only=*/true);
  if (x.levels.empty() || x.levels[0].rgba.empty()) return false;
  if (!x.header.gamma && x.header.format == 6u) {
    fh1::convert_linear_premul_to_srgb_straight(x.levels[0]);
  }
  dst.w = x.levels[0].width;
  dst.h = x.levels[0].height;
  dst.rgba = std::move(x.levels[0].rgba);
  dst.valid = (dst.w > 0u && dst.h > 0u);
  return dst.valid;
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
  if (bridge.icon_sheet_lang == lcode && (bridge.has_icon_sheet_large || bridge.has_icon_sheet_small)) {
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

void ensure_low_map_loaded(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs) {
  if (bridge.low_map.attempted) return;
  bridge.low_map.attempted = true;
  std::vector<uint8_t> raw;
  if (read_bridge_asset(bridge, vfs, "map/background/low-0-0.xds", raw)) {
    (void)decode_xds_into_tile(raw, bridge.low_map);
  }
}

void detect_high_tile_order(Fh2RetailUiBridge& bridge) {
  if (bridge.high_tile_order != 0 || !bridge.horizon_zip.is_open()) return;
  // Probe an asymmetric (r=0, c=3) coordinate to tell high-{r}-{c}.xds from high-{c}-{r}.xds cleanly.
  if (bridge.horizon_zip.has_member("map/background/high-0-3.xds")) {
    bridge.high_tile_order = 1;
  } else if (bridge.horizon_zip.has_member("map/background/high-3-0.xds")) {
    bridge.high_tile_order = 2;
  } else {
    bridge.high_tile_order = 1;
  }
}

void ensure_high_tile_loaded(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, int r, int c) {
  if (r < 0 || r >= Fh2RetailUiBridge::kHighRows || c < 0 || c >= Fh2RetailUiBridge::kHighCols) return;
  MapTileRgba& tile = bridge.high_tiles[size_t(r * Fh2RetailUiBridge::kHighCols + c)];
  if (tile.attempted) return;
  tile.attempted = true;
  detect_high_tile_order(bridge);

  const std::string rc_path = "map/background/high-" + std::to_string(r) + "-" + std::to_string(c) + ".xds";
  const std::string cr_path = "map/background/high-" + std::to_string(c) + "-" + std::to_string(r) + ".xds";
  const std::string& primary = (bridge.high_tile_order == 2) ? cr_path : rc_path;
  const std::string& fallback = (bridge.high_tile_order == 2) ? rc_path : cr_path;

  std::vector<uint8_t> raw;
  bool got = false;
  if (bridge.horizon_zip.is_open()) {
    if (bridge.horizon_zip.has_member(primary)) {
      got = bridge.horizon_zip.read_member(primary, raw, nullptr);
    } else if (bridge.horizon_zip.has_member(fallback)) {
      got = bridge.horizon_zip.read_member(fallback, raw, nullptr);
    }
  }
  if (!got) {
    got = read_bridge_asset(bridge, vfs, primary, raw) || read_bridge_asset(bridge, vfs, fallback, raw);
  }
  if (got && !raw.empty()) {
    (void)decode_xds_into_tile(raw, tile);
  }
}

inline void sample_tile_bilinear(const MapTileRgba& tile, float fx, float fy, uint8_t out_rgb[3]) {
  const float px = std::clamp(fx * float(tile.w) - 0.5f, 0.0f, float(tile.w - 1u));
  const float py = std::clamp(fy * float(tile.h) - 0.5f, 0.0f, float(tile.h - 1u));
  const uint32_t x0 = uint32_t(px);
  const uint32_t y0 = uint32_t(py);
  const uint32_t x1 = std::min(x0 + 1u, tile.w - 1u);
  const uint32_t y1 = std::min(y0 + 1u, tile.h - 1u);
  const float tx = px - float(x0);
  const float ty = py - float(y0);
  const float w00 = (1.0f - tx) * (1.0f - ty);
  const float w10 = tx * (1.0f - ty);
  const float w01 = (1.0f - tx) * ty;
  const float w11 = tx * ty;
  const uint8_t* p00 = &tile.rgba[(size_t(y0) * tile.w + x0) * 4u];
  const uint8_t* p10 = &tile.rgba[(size_t(y0) * tile.w + x1) * 4u];
  const uint8_t* p01 = &tile.rgba[(size_t(y1) * tile.w + x0) * 4u];
  const uint8_t* p11 = &tile.rgba[(size_t(y1) * tile.w + x1) * 4u];
  for (int ch = 0; ch < 3; ++ch) {
    const float v = p00[ch] * w00 + p10[ch] * w10 + p01[ch] * w01 + p11[ch] * w11;
    out_rgb[ch] = uint8_t(std::clamp(int(v + 0.5f), 0, 255));
  }
}

bool sample_map_uv_rgb(const Fh2RetailUiBridge& bridge, float u, float v, uint8_t out_rgb[3]) {
  const float cu = std::clamp(u, 0.0f, 0.99999f);
  const float cv = std::clamp(v, 0.0f, 0.99999f);
  const float gx = cu * float(Fh2RetailUiBridge::kHighCols);
  const float gy = cv * float(Fh2RetailUiBridge::kHighRows);
  const int c = std::clamp(int(gx), 0, Fh2RetailUiBridge::kHighCols - 1);
  const int r = std::clamp(int(gy), 0, Fh2RetailUiBridge::kHighRows - 1);
  const MapTileRgba& ht = bridge.high_tiles[size_t(r * Fh2RetailUiBridge::kHighCols + c)];
  if (ht.valid) {
    sample_tile_bilinear(ht, gx - float(c), gy - float(r), out_rgb);
    return true;
  }
  if (bridge.low_map.valid) {
    sample_tile_bilinear(bridge.low_map, cu, cv, out_rgb);
    return true;
  }
  out_rgb[0] = 18;
  out_rgb[1] = 32;
  out_rgb[2] = 48;
  return false;
}

bool update_map_viewport_composite(Fh2RetailUiBridge& bridge, const shift::vfs::VirtualFileSystem* vfs, float vis_u0,
                                   float vis_v0, float vis_u1, float vis_v1, std::array<float, 4>& out_uv) {
  ensure_low_map_loaded(bridge, vfs);
  const int c0 =
      std::clamp(int(std::floor(vis_u0 * float(Fh2RetailUiBridge::kHighCols))), 0, Fh2RetailUiBridge::kHighCols - 1);
  const int c1 =
      std::clamp(int(std::floor(vis_u1 * float(Fh2RetailUiBridge::kHighCols))), 0, Fh2RetailUiBridge::kHighCols - 1);
  const int r0 =
      std::clamp(int(std::floor(vis_v0 * float(Fh2RetailUiBridge::kHighRows))), 0, Fh2RetailUiBridge::kHighRows - 1);
  const int r1 =
      std::clamp(int(std::floor(vis_v1 * float(Fh2RetailUiBridge::kHighRows))), 0, Fh2RetailUiBridge::kHighRows - 1);
  uint32_t loaded_mask = bridge.low_map.valid ? (1u << 16u) : 0u;
  for (int r = r0; r <= r1; ++r) {
    for (int c = c0; c <= c1; ++c) {
      ensure_high_tile_loaded(bridge, vfs, r, c);
      const size_t idx = size_t(r * Fh2RetailUiBridge::kHighCols + c);
      if (bridge.high_tiles[idx].valid) loaded_mask |= (1u << uint32_t(idx));
    }
  }
  if (loaded_mask == 0u) return false;

  const bool same_view = bridge.viewport_valid && std::fabs(bridge.last_vis_u0 - vis_u0) < 1e-4f &&
                         std::fabs(bridge.last_vis_v0 - vis_v0) < 1e-4f &&
                         std::fabs(bridge.last_vis_u1 - vis_u1) < 1e-4f &&
                         std::fabs(bridge.last_vis_v1 - vis_v1) < 1e-4f && bridge.last_loaded_mask == loaded_mask;
  if (same_view && ui::atlas_find("fh2.map.viewport", out_uv)) {
    return true;
  }

  constexpr uint32_t W = Fh2RetailUiBridge::kMapViewW;
  constexpr uint32_t H = Fh2RetailUiBridge::kMapViewH;
  bridge.viewport_rgba.resize(size_t(W) * size_t(H) * 4u);
  const float du = (vis_u1 - vis_u0) / float(W);
  const float dv = (vis_v1 - vis_v0) / float(H);

  const auto& map_gamma = fh2_map_gamma_lut();
  static constexpr float kTap[4][2] = {{-0.25f, -0.25f}, {0.25f, -0.25f}, {-0.25f, 0.25f}, {0.25f, 0.25f}};
  for (uint32_t y = 0; y < H; ++y) {
    const float v = vis_v0 + (float(y) + 0.5f) * dv;
    uint8_t* row = &bridge.viewport_rgba[size_t(y) * size_t(W) * 4u];
    for (uint32_t x = 0; x < W; ++x) {
      const float u = vis_u0 + (float(x) + 0.5f) * du;
      int acc[3] = {0, 0, 0};
      for (const auto& t : kTap) {
        uint8_t rgb[3];
        (void)sample_map_uv_rgb(bridge, u + t[0] * du, v + t[1] * dv, rgb);
        acc[0] += rgb[0];
        acc[1] += rgb[1];
        acc[2] += rgb[2];
      }
      uint8_t* dst = row + size_t(x) * 4u;
      dst[0] = map_gamma[acc[0] >> 2];
      dst[1] = map_gamma[acc[1] >> 2];
      dst[2] = map_gamma[acc[2] >> 2];
      dst[3] = 255u;
    }
  }

  if (!ui::atlas_update("fh2.map.viewport", W, H, bridge.viewport_rgba, bridge.viewport_uv)) {
    return false;
  }
  bridge.viewport_valid = true;
  bridge.last_vis_u0 = vis_u0;
  bridge.last_vis_v0 = vis_v0;
  bridge.last_vis_u1 = vis_u1;
  bridge.last_vis_v1 = vis_v1;
  bridge.last_loaded_mask = loaded_mask;
  out_uv = bridge.viewport_uv;
  return true;
}

}  // namespace carview::fh2ui
