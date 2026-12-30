// FH2 Xbox One (Durango ForzaTech) 4-Cascade World CSM (CSM0..3) + 3-Cascade Hero Car PSSM (PSSM0..2)
// with 5% cascade border blend & 16-tap gather4_c tent PCF (zero cost & zero change on Retail Pure).
#pragma once

#include <volk.h>

#include <cstdint>
#include <string>

#include "renderer.h"
#include "showroom.h"

namespace carview {

struct Xb1ShadowFrameInfo {
  bool csm4_active = false;
  bool pssm_active = false;
  float csm3_bias = 0.25f;
  float pssm_inv_size = 1.0f / 1024.0f;
  float pssm_biases[3]{0.008f, 0.016f, 0.032f};
  float csm3_matrix[16]{};
  float pssm_matrix[3][16]{};
};

struct Xb1ShadowPass {
  struct Impl;
  static constexpr uint32_t kCsmLayers = 4u;
  static constexpr uint32_t kPssmLayers = 3u;
  static constexpr uint32_t kTotalLayers = kCsmLayers + kPssmLayers;  // 7 layers in unified D32 array

  static void destroy(const Showroom& sr);

  // Descriptor lookup when Next-Gen 7-layer shadow array is active (returns false on Retail Pure).
  static bool descriptor_for(const Showroom* sr, VkSampler& out_cmp, VkSampler& out_raw, VkImageView& out_view);
  static bool descriptor_for_renderer(const Renderer* r, VkSampler& out_cmp, VkImageView& out_view);

  // Queries current frame's CSM3 + PSSM0..2 matrices for Xb1ForwardPlus upload.
  static bool query_frame_info(const Showroom* sr, Xb1ShadowFrameInfo& out);

  // Renders 4-cascade World CSM + 3-cascade Hero Car PSSM when Next-Gen is active (returns true).
  // Returns false immediately with 0.0 ms overhead on Retail Pure (falling through to Retail record_shadow).
  static bool record_nextgen_shadows(Showroom& sr, VkCommandBuffer cmd, uint32_t slot);

  // Shared GPU-driven world arena indirect shadow caster draw helper (used by both CSM4/PSSM3 and headlights).
  static void record_gpu_world_shadow_casters(Showroom& sr, VkCommandBuffer cmd, VkDescriptorSet frame_set,
                                              bool include_cutouts);
};

}  // namespace carview
