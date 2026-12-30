// Live Vulkan 2x2 512x512 (1024x1024) D32 headlight spot-shadow atlas pass.
// Renders GPU-driven world arena indirect casters + alpha cutouts + all cars (zero <3m rival cull),
// unified spot projection / Y-axis parity, separate player L/R slots 0..1 + nearest AI slots 2..3,
// and WeatherManager.fxb Rain.MistOpacity volumetric coupling. 0.0 ms overhead on Retail Pure.
#pragma once

#include <volk.h>

#include <array>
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

  // Unified Vulkan spot-projection builder shared across depth pass, world, car, volumetric & probes.
  // Uses Vulkan clip -up Y-down convention matching beam.proj so depth rasterization & sampling align 1:1.
  static void build_spot_vp(const std::array<float, 3>& origin, const std::array<float, 3>& dir,
                            const std::array<float, 3>& up_hint, float near_m, float far_m, float tan_x, float tan_y,
                            float out_vp[16]);

  // Descriptor lookup for Showroom set 0 binding 14 and Renderer volumetric set binding 4.
  // Always returns a valid DEPTH_STENCIL_READ_ONLY_OPTIMAL D32 view (never unsafe depth_resolved_view!).
  static bool descriptor_for(const Showroom* sr, VkSampler& out_sampler, VkImageView& out_view);
  static bool descriptor_for_renderer(const Renderer* r, VkSampler& out_sampler, VkImageView& out_view);

  // Resolves player left & right headlamp origins in car body space for separate Next-Gen slots 0 & 1.
  static void resolve_player_lr_origins(const Showroom& sr, const std::array<float, 3>& fallback_origin,
                                        std::array<float, 3>& out_left, std::array<float, 3>& out_right);

  // Packs active spotlight shadow frustums into HeadlightUbo (player L/R -> slots 0,1; nearest AI -> slots 2,3).
  static void prepare_tiles(Showroom& sr, Showroom::HeadlightUbo& hl, int beam_count, float beam_gate,
                            int player_beam_count);

  // Copies active spotlight shadow frustums & tile mapping into Renderer::VolumetricState.
  static void fill_volumetric(const Showroom& sr, Renderer::VolumetricState& vs);

  // Returns WeatherManager.fxb Rain.MistOpacity [0..1] for volumetric.frag (0.0 on Retail Pure).
  static float volumetric_mist_opacity(const Renderer* r);

  // Records the 2x2 D32 depth render pass into the atlas + dispatches Xb1ForwardPlus cluster cull.
  static void record_depth_pass(Showroom& sr, VkCommandBuffer cmd, uint32_t slot);

  struct AtlasState;

 private:
  static AtlasState* find_state(const Showroom* sr);
  static bool ensure_tile_sets(Showroom& sr, AtlasState& st);
  static void draw_tile_cars(Showroom& sr, VkCommandBuffer cmd, uint32_t slot, VkDescriptorSet tset,
                             const AtlasState& st, uint32_t t);
};

}  // namespace carview
