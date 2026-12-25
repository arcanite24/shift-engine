#include "render/particle_native_textures.h"

#include <algorithm>
#include <cmath>

namespace carview {

ParticleSubUv compute_native_particle_uv(uint32_t tex_w, uint32_t tex_h, int frames_x, int frames_y, int frame_index) {
  const uint32_t w = std::max(1u, tex_w);
  const uint32_t h = std::max(1u, tex_h);
  const int fx = std::max(1, frames_x);
  const int fy = std::max(1, frames_y);
  const int total = fx * fy;
  const int fi = std::max(0, frame_index) % total;
  const int fcol = fi % fx;
  const int frow = fi / fx;
  const float cell_u = 1.0f / float(fx);
  const float cell_v = 1.0f / float(fy);
  const float du = std::min(0.5f / float(w), cell_u * 0.25f);
  const float dv = std::min(0.5f / float(h), cell_v * 0.25f);
  return {
      float(fcol) * cell_u + du,
      float(frow) * cell_v + dv,
      std::max(cell_u - 2.0f * du, 1e-4f),
      std::max(cell_v - 2.0f * dv, 1e-4f),
  };
}

uint32_t compute_native_particle_mips(uint32_t tex_w, uint32_t tex_h) {
  uint32_t m = 1u;
  uint32_t d = std::max(1u, std::min(tex_w, tex_h));
  while (d > 1u) {
    d >>= 1u;
    ++m;
  }
  return m;
}

bool prepare_native_particle_image(uint8_t* rgba, size_t rgba_bytes, uint32_t width, uint32_t height,
                                   bool is_gradient) {
  if (!rgba || width == 0u || height == 0u || rgba_bytes < size_t(width) * height * 4u) return false;
  if (is_gradient) return true;
  // Never mutate retail textures that already carry an authored alpha channel.
  for (size_t i = 3u; i < rgba_bytes; i += 4u) {
    if (rgba[i] < 250u) return true;
  }
  // Only DXT1 / RGB-only opaque particle masks (all alpha == 255) need alpha derived from luminance,
  // preserving edge-to-edge RGB without artificial radial cropping.
  for (size_t i = 0u; i < rgba_bytes; i += 4u) {
    rgba[i + 3u] = std::max({rgba[i], rgba[i + 1u], rgba[i + 2u]});
  }
  return true;
}

float pack_particle_soft_and_grad(float soft_depth_m, bool use_gradient, float grad_v) {
  const float clamped_soft = std::clamp(soft_depth_m, 0.0f, 3.5f);
  if (!use_gradient) return clamped_soft;
  const uint32_t q = uint32_t(std::clamp(int(std::lround(std::clamp(grad_v, 0.0f, 1.0f) * 255.0f)), 0, 255));
  return clamped_soft + float(q + 1u) * 4.0f;
}

uint32_t pack_particle_gpu_flags(bool vel_aligned, bool dynamic_lighting, bool additive, bool use_gradient,
                                 bool force_edge_fade, bool facing_matches_vel, bool untextured, bool apply_fog,
                                 float frame_blend, float age_u) {
  uint32_t flags = (vel_aligned ? 1u : 0u) | (dynamic_lighting ? 2u : 0u) | (additive ? 4u : 0u) |
                   (use_gradient ? 8u : 0u) | (force_edge_fade ? 16u : 0u) | (facing_matches_vel ? 32u : 0u) |
                   (untextured ? 64u : 0u) | (apply_fog ? 128u : 0u);
  const uint32_t blend_q = uint32_t(std::clamp(int(std::lround(std::clamp(frame_blend, 0.0f, 1.0f) * 255.0f)), 0, 255));
  const uint32_t age_q = uint32_t(std::clamp(int(std::lround(std::clamp(age_u, 0.0f, 1.0f) * 255.0f)), 0, 255));
  flags |= (blend_q << 8u) | (age_q << 16u);
  return flags;
}

void compute_particle_dual_uvs(uint32_t tex_w, uint32_t tex_h, int frames_x, int frames_y, int frame0, int frame1,
                               bool has_custom_rect, const float custom_rect[4], float out_uv0[4], float out_uv1[4]) {
  if (has_custom_rect && custom_rect) {
    for (int i = 0; i < 4; ++i) {
      out_uv0[i] = custom_rect[i];
      out_uv1[i] = custom_rect[i];
    }
    return;
  }
  const ParticleSubUv u0 = compute_native_particle_uv(tex_w, tex_h, frames_x, frames_y, frame0);
  const ParticleSubUv u1 = compute_native_particle_uv(tex_w, tex_h, frames_x, frames_y, frame1);
  out_uv0[0] = u0.u0;
  out_uv0[1] = u0.v0;
  out_uv0[2] = u0.su;
  out_uv0[3] = u0.sv;
  out_uv1[0] = u1.u0;
  out_uv1[1] = u1.v0;
  out_uv1[2] = u1.su;
  out_uv1[3] = u1.sv;
}

}  // namespace carview
