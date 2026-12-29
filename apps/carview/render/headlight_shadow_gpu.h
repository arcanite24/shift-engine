// Live Vulkan 2x2 512x512 (1024x1024) D32 headlight spot-shadow atlas pass.
// Gated strictly on Next-Gen headlight_shadows > 0 and active night/tunnel headlight frames
// so daytime and Retail..Ultra presets incur 0.0 ms GPU/CPU pass overhead.
#pragma once

#include <volk.h>
#include <cstdint>
#include <string>

#include "renderer.h"
#include "showroom.h"

namespace carview {

struct HeadlightShadowGpu {
  static constexpr uint32_t kTileSize = 512u;
  static constexpr uint32_t kAtlasSize = kTileSize * 2u;  // 1024x1024 2x2 atlas
  static constexpr uint32_t kMaxTiles = 4u;

  static bool init(Showroom& sr, std::string& error);
  static void destroy(const Showroom& sr);

  // Descriptor lookup for Showroom set 0 binding 14 and Renderer volumetric set binding 4.
  static bool descriptor_for(const Showroom* sr, VkSampler& out_sampler, VkImageView& out_view);
  static bool descriptor_for_renderer(const Renderer* r, VkSampler& out_sampler, VkImageView& out_view);

  // Packs active spotlight shadow frustums into HeadlightUbo (beams[i].color.w = tile_idx, count_night.w = tile_count).
  static void prepare_tiles(Showroom& sr, Showroom::HeadlightUbo& hl, int beam_count, float beam_gate,
                            bool player_has_beam);

  // Copies active spotlight shadow frustums & tile mapping into Renderer::VolumetricState.
  static void fill_volumetric(const Showroom& sr, Renderer::VolumetricState& vs);

  // Records the 2x2 D32 depth render pass into the atlas (0.0 ms no-op when inactive).
  static void record_depth_pass(Showroom& sr, VkCommandBuffer cmd, uint32_t slot);

  struct AtlasState;

 private:
  static AtlasState* find_state(const Showroom* sr);
  static bool ensure_tile_sets(Showroom& sr, AtlasState& st);
  static void draw_tile_cars(Showroom& sr, VkCommandBuffer cmd, uint32_t slot, VkDescriptorSet tset,
                             const AtlasState& st, uint32_t t);
};

}  // namespace carview
