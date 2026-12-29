// Retail FH1 CUIMapRenderer 8x8 icon atlas loader and perspective sprite/chevron rasterizer.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include "screens/map/driving_minimap.h"

namespace shift::vfs {
class VirtualFileSystem;
}  // namespace shift::vfs

namespace shift::forzatech_render {

struct CustomMapIconAtlas {
  uint32_t width = 0u;
  uint32_t height = 0u;
  std::vector<uint8_t> rgba;

  bool valid() const {
    return width >= 8u && height >= 8u && (width % 8u) == 0u && (height % 8u) == 0u &&
           rgba.size() == size_t(width) * size_t(height) * 4u;
  }
};

struct CustomMapBlip {
  double x = 0.0;
  double z = 0.0;
  uint32_t color_rgba = 0u;
  uint8_t kind = 0u;
  uint8_t poi_icon_id = 0u;
  uint8_t is_new = 0u;
  uint8_t is_completed = 0u;
};

struct CustomMapSpriteStats {
  uint32_t blitted_sprites = 0u;
  uint32_t unresolved_atlas_sprites = 0u;
  bool player_arrow_blitted = false;
};

enum class CustomMapTitle : uint8_t {
  kFh1 = 0u,
  kFh2 = 1u,
};

// Loads retail 512x512 8x8 MapIconSheetSmall.xds from VFS (Horizon.zip / Textures.zip) as RGBA8.
bool load_custom_map_icon_atlas_from_vfs(const shift::vfs::VirtualFileSystem& vfs, CustomMapIconAtlas& out);

// Loads retail 8x8 MapIconSheet.xds (large atlas, used by FH2 destinationarea 1x2 pink (H) pin) from VFS.
bool load_custom_map_large_icon_atlas_from_vfs(const shift::vfs::VirtualFileSystem& vfs, CustomMapIconAtlas& out);

// Retail CUIMapRenderer camera-facing billboard size in pixels on a dim x dim RTT:
// world_edge = dynamic_size * (1.50 + 0.0025 * w_clip), projected by (dim * 0.5) * cot(fov/2) / w_clip.
float custom_map_billboard_size_px(uint32_t dim, double w_clip, float dynamic_size);

// Retail CUIMapRenderer DynamicFinalOffset Z shift (upward in RTT pixels) for "NEW" badges.
float custom_map_new_badge_offset_y_px(float icon_size_px, float dynamic_size, float offset_z);

// Resolves authoritative map anchor (x, z) for CUIMapRenderer:
// - Driving minimap (raw_w < 640): uses player world_pos (DrivingMinimapProjection already places the car
//   at y_ndc = -0.313045; using CMapCamera+16 look-ahead focus_xyz would double-shift the map forward by ~50 m!).
// - Fullscreen World Map (raw_w >= 640) or synthetic fixtures with zero world_pos: uses ext_focus_xyz.
inline std::array<double, 2> resolve_ui4_map_focus_xz(float raw_w, const std::array<float, 3>& player_world_pos,
                                                      const float* ext_focus_xyz) {
  const bool is_world_map = (raw_w >= 640.0f);
  const bool has_player = std::isfinite(player_world_pos[0]) && std::isfinite(player_world_pos[2]) &&
                          (std::fabs(player_world_pos[0]) > 1e-3f || std::fabs(player_world_pos[2]) > 1e-3f);
  const bool has_ext = ext_focus_xyz && std::isfinite(ext_focus_xyz[0]) && std::isfinite(ext_focus_xyz[2]) &&
                       (std::fabs(ext_focus_xyz[0]) > 1e-3f || std::fabs(ext_focus_xyz[2]) > 1e-3f);
  if (!is_world_map && has_player) return {double(player_world_pos[0]), double(player_world_pos[2])};
  if (has_ext) return {double(ext_focus_xyz[0]), double(ext_focus_xyz[2])};
  return {double(player_world_pos[0]), double(player_world_pos[2])};
}

// Composites retail MapProfileMinimap.xml sort-ordered 8x8 atlas sprites (vehicles, POIs,
// wristband rings, completion wreaths, NEW badges, and ground-plane perspective player arrow)
// onto an already-rasterized dim x dim RGBA8 minimap buffer. Zero silent solid-circle fallbacks.
CustomMapSpriteStats render_custom_map_sprites_rgba(std::vector<uint8_t>& out_rgba, uint32_t dim,
                                                    const carview::DrivingMinimapProjection& proj,
                                                    const CustomMapIconAtlas& atlas,
                                                    std::span<const CustomMapBlip> blips, bool draw_player_arrow,
                                                    CustomMapTitle title = CustomMapTitle::kFh1,
                                                    const CustomMapIconAtlas* large_atlas = nullptr);

}  // namespace shift::forzatech_render
