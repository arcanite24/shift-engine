// Native-aspect retail .xds particle texture UV/mip contract and Vulkan descriptor pool.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace carview {

struct ParticleTexSpec {
  uint32_t width = 0u;
  uint32_t height = 0u;
  uint32_t mip_levels = 1u;
  bool preserve_authored_alpha = true;
};

struct ParticleSubUv {
  float u0 = 0.0f;
  float v0 = 0.0f;
  float su = 1.0f;
  float sv = 1.0f;
};

// Computes native-aspect flipbook UV rect with exact half-texel inset in native
// texture space so non-square sheets (e.g. 512x64 8x1) never squash or bleed.
ParticleSubUv compute_native_particle_uv(uint32_t tex_w, uint32_t tex_h, int frames_x, int frames_y, int frame_index);

// Computes safe mip chain length for a native-aspect retail .xds particle sheet
// (capped so flipbook cells do not collapse below 1 texel when frames_x/y > 1).
uint32_t compute_native_particle_mips(uint32_t tex_w, uint32_t tex_h);

// Validates and prepares a decoded RGBA8 particle texture without mutating
// authored alpha channels (returns true if alpha was preserved or derived).
bool prepare_native_particle_image(uint8_t* rgba, size_t rgba_bytes, uint32_t width, uint32_t height, bool is_gradient);

// Packs soft-particle density [0..3.5] and exact gradient V coordinate [0..1]
// into a single float without 4-bit row quantization loss.
float pack_particle_soft_and_grad(float soft_depth_m, bool use_gradient, float grad_v);

}  // namespace carview
