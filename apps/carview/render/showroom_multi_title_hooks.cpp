// Multi-title Showroom hooks: in-memory car hot-swap, dynamic cubemap upload,
// external spectator atlas/mesh binding, and extra scene render hooks.
#include "showroom_internal.h"

#include "render/car_shadow_spans.h"
#include "render/spectator_gpu_buffer.h"
#include "render/spectator_prepack.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace carview {
namespace {

void append_srgb_rgba_mips(std::vector<bake::TextureLevel>& levels, uint32_t max_levels) {
  if (levels.empty() || max_levels <= 1u) return;
  float srgb_lut[256];
  for (int i = 0; i < 256; ++i) srgb_lut[i] = std::pow(float(i) / 255.0f, 2.2f);
  auto to_srgb = [](float lin) -> uint8_t {
    const float s = std::pow(std::clamp(lin, 0.0f, 1.0f), 1.0f / 2.2f);
    return uint8_t(std::clamp(int(std::lround(s * 255.0f)), 0, 255));
  };
  levels.reserve(max_levels);
  for (uint32_t lvl = 1u; lvl < max_levels; ++lvl) {
    const auto& prev = levels[lvl - 1u];
    if (prev.width <= 1u && prev.height <= 1u) break;
    const uint32_t mw = prev.width, mh = prev.height;
    const uint32_t nw = std::max(1u, mw / 2u), nh = std::max(1u, mh / 2u);
    bake::TextureLevel dst{nw, nh, std::vector<uint8_t>(size_t(nw) * nh * 4u)};
    const uint8_t* src = prev.data.data();
    uint8_t* out = dst.data.data();
    for (uint32_t y = 0; y < nh; ++y) {
      const uint32_t sy0 = std::min(y * 2u, mh - 1u), sy1 = std::min(sy0 + 1u, mh - 1u);
      for (uint32_t x = 0; x < nw; ++x) {
        const uint32_t sx0 = std::min(x * 2u, mw - 1u), sx1 = std::min(sx0 + 1u, mw - 1u);
        const uint8_t* p00 = src + (size_t(sy0) * mw + sx0) * 4u;
        const uint8_t* p10 = src + (size_t(sy0) * mw + sx1) * 4u;
        const uint8_t* p01 = src + (size_t(sy1) * mw + sx0) * 4u;
        const uint8_t* p11 = src + (size_t(sy1) * mw + sx1) * 4u;
        uint8_t* d = out + (size_t(y) * nw + x) * 4u;
        for (int c = 0; c < 3; ++c) {
          d[c] = to_srgb(0.25f * (srgb_lut[p00[c]] + srgb_lut[p10[c]] + srgb_lut[p01[c]] + srgb_lut[p11[c]]));
        }
        d[3] = uint8_t((uint32_t(p00[3]) + p10[3] + p01[3] + p11[3] + 2u) / 4u);
      }
    }
    levels.push_back(std::move(dst));
  }
}

}  // namespace

// Showroom::reload_car (disc-folder path) lives in titles/fh1/fh1_disc_car_cache.cpp.

bool Showroom::reload_car_from_bakes(cars::bake::Bake car, cars::bake::Bake wheel, cars::bake::Bake tyre,
                                     cars::bake::Bake tyre_textures, cars::bake::Bake shared,
                                     const ShowroomOptions& options, std::string& error) {
  if (!r_.device_ || !sampler_ || !material_layout_) {
    error = "showroom not uploaded";
    return false;
  }
  clear_digital_gauge_texture();
  if (!load_from_bakes(std::move(car), std::move(wheel), std::move(tyre), std::move(tyre_textures), std::move(shared),
                       options, error)) {
    return false;
  }
#ifdef __ANDROID__
  const bool skip_interior_sh = true;
#else
  const bool skip_interior_sh = false;
#endif
  const auto& ssrc = !far_draws_.empty() ? far_draws_ : draws_;
  rebuild_car_shadow_spans(ssrc, indices_, guest_, have_drive_lod1_, skip_interior_sh, shadow_body_first_,
                           shadow_body_count_, shadow_body_model_, shadow_wheel_slices_);
  return upload_reloaded_car_gpu(error);
}

void Showroom::invalidate_world_hiz() {
  if (gpu_world_) gpu_world_->invalidate_hiz();
}

bool Showroom::upload_environment_faces(uint32_t size, const std::array<std::vector<std::array<float, 3>>, 6>& faces,
                                        std::string& error) {
  if (size == 0 || (size & (size - 1u)) != 0u) {
    error = "environment cubemap size must be a power of two";
    return false;
  }
  const size_t expected = size_t(size) * size_t(size);
  for (size_t f = 0; f < 6; ++f) {
    if (faces[f].size() != expected) {
      error = "environment cubemap face texel count mismatch";
      return false;
    }
  }
  env_override_size_ = size;
  env_override_faces_ = faces;
  if (!r_.device_ || !sampler_ || !frame_layout_ || guest_) return true;

  r_.wait_idle();
  r_.destroy_image(environment_);
  if (!upload_environment(error)) return false;

  const VkImageView cube_view = bound_dyn_env_view_
                                    ? bound_dyn_env_view_
                                    : ((dyn_env_bound_ && dyn_env_.view) ? dyn_env_.view : environment_.view);
  const VkImageView mirror_view = (dyn_env_ready_ && mirror_tex_.view)
                                      ? mirror_tex_.view
                                      : (gpu_textures_.size() > 1 ? gpu_textures_[1].view : VK_NULL_HANDLE);
  const VkImageView black_view = gpu_textures_.size() > 1 ? gpu_textures_[1].view : VK_NULL_HANDLE;
  for (uint32_t s = 0; s < Renderer::kFramesInFlight; ++s) {
    if (frame_sets_dip_[s]) {
      write_frame_set(frame_sets_dip_[s], s, frame_buffer_.buf.buffer, frame_buffer_.offset(s), cube_view, sampler_,
                      headlight_cookie_.view, mirror_view);
    }
    if (shadow_sets_[s]) {
      write_frame_set(shadow_sets_[s], s, shadow_frame_buffer_.buf.buffer, shadow_frame_buffer_.offset(s),
                      environment_.view, sampler_, headlight_cookie_.view, black_view);
    }
    if (shadow_sets_mid_[s]) {
      write_frame_set(shadow_sets_mid_[s], s, shadow_frame_mid_buffer_.buf.buffer, shadow_frame_mid_buffer_.offset(s),
                      environment_.view, sampler_, headlight_cookie_.view, black_view);
    }
    if (shadow_sets_far_[s]) {
      write_frame_set(shadow_sets_far_[s], s, shadow_frame_far_buffer_.buf.buffer, shadow_frame_far_buffer_.offset(s),
                      environment_.view, sampler_, headlight_cookie_.view, black_view);
    }
    for (uint32_t v = 0; v < kMaxEnvViews; ++v) {
      if (env_frame_sets_[s][v]) {
        const uint32_t ring_idx = s * kMaxEnvViews + v;
        write_frame_set(env_frame_sets_[s][v], s, env_frame_buffer_.buf.buffer, env_frame_buffer_.offset(ring_idx),
                        environment_.view, sampler_, headlight_cookie_.view, black_view);
      }
    }
  }
  sync_fullbeam_frame_sets(cube_view, sampler_);
  return true;
}

void Showroom::set_dynamic_cubemap_enabled(bool enabled) {
  const bool want_bound = enabled && dyn_env_ready_ && r_.post();
  const bool changed = (allow_dyn_env_ != enabled) || (dyn_env_bound_ != want_bound);
  allow_dyn_env_ = enabled;
  dyn_env_bound_ = want_bound;
  if (!enabled) {
    dyn_env_initialized_ = false;
    dyn_env_pending_prefilter_face_ = -1;
  }
  if (!changed || !r_.device_ || !sampler_ || !frame_layout_ || guest_) return;
  r_.wait_idle();
  const VkImageView cube_view = bound_dyn_env_view_
                                    ? bound_dyn_env_view_
                                    : ((dyn_env_bound_ && dyn_env_.view) ? dyn_env_.view : environment_.view);
  const VkImageView mirror_view = (dyn_env_ready_ && mirror_tex_.view)
                                      ? mirror_tex_.view
                                      : (gpu_textures_.size() > 1 ? gpu_textures_[1].view : VK_NULL_HANDLE);
  for (uint32_t s = 0; s < Renderer::kFramesInFlight; ++s) {
    if (frame_sets_dip_[s]) {
      write_frame_set(frame_sets_dip_[s], s, frame_buffer_.buf.buffer, frame_buffer_.offset(s), cube_view, sampler_,
                      headlight_cookie_.view, mirror_view);
    }
  }
  sync_fullbeam_frame_sets(cube_view, sampler_);
  refresh_world_cubemap_descriptors();
}

void Showroom::set_extra_scene_hooks(std::function<void(VkCommandBuffer)> before,
                                     std::function<void(VkCommandBuffer)> draw) {
  extra_before_hook_ = std::move(before);
  extra_draw_hook_ = std::move(draw);
}

bool Showroom::upload_spectator_atlas(const world::SpectatorCatalog& cat, std::string& error) {
  if (!r_.device_ || !sampler_ || gpu_textures_.size() < 2) {
    error = "showroom not initialized for spectator atlas";
    return false;
  }
  const uint32_t sz = world::SpectatorCatalog::kAtlasSize;
  if (!cat.has_3d_spectators() || cat.atlas_rgba.size() != size_t(sz) * size_t(sz) * 4u) {
    return true;
  }
  r_.wait_idle();
  r_.destroy_image(spectator_atlas_);

  bake::Texture bt{};
  bt.name = "spectator_atlas";
  bt.format = bake::TextureFormat::kRgba8;
  bt.srgb = true;
  bt.levels.push_back({sz, sz, cat.atlas_rgba});
  append_srgb_rgba_mips(bt.levels, world::SpectatorCatalog::kAtlasMipLevels);
  if (!upload_texture(&bt, true, spectator_atlas_, error)) return false;

  if (!spectator_set_ && !allocate_world_set(spectator_set_, error)) return false;
  constexpr uint32_t kInitialStagedSpecVerts = 262144u;
  if (!spectator_gpu_buffer::init(this, r_.allocator_, VkDeviceSize(kInitialStagedSpecVerts) * sizeof(WorldVertex)) &&
      !spectator_buf_.ready()) {
    if (!create_dyn_buffer(spectator_buf_, VkDeviceSize(kMaxSpectatorVerts) * sizeof(WorldVertex), error)) {
      return false;
    }
  }

  const VkImageView white = gpu_textures_[0].view;
  const VkImageView flat_n = flat_normal_tex_.view ? flat_normal_tex_.view : white;
  const VkImageView views[8] = {
      spectator_atlas_.view, white, white, spectator_atlas_.view, flat_n, white, white, white};
  VkDescriptorImageInfo imgs[8]{};
  VkWriteDescriptorSet writes[8]{};
  for (uint32_t b = 0; b < 8; ++b) {
    imgs[b] = {sampler_, views[b], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[b].dstSet = spectator_set_;
    writes[b].dstBinding = b;
    writes[b].descriptorCount = 1;
    writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[b].pImageInfo = &imgs[b];
  }
  vkUpdateDescriptorSets(r_.device_, 8, writes, 0, nullptr);
  spectator_has_shadow_tex_ = cat.has_shadow_tex;
  upload_spectator_sprites_tex(cat);
  external_spectators_active_ = true;
  return true;
}

void Showroom::upload_spectator_sprites_tex(const world::SpectatorCatalog& cat) {
  spectator_has_shadow_tex_ = cat.has_shadow_tex;
  if (!r_.device_ || !sampler_ || gpu_textures_.size() < 2) return;
  if (cat.sprites_rgba.empty() || cat.sprites_w == 0u || cat.sprites_h == 0u) return;
  r_.destroy_image(spectator_sprites_tex_);
  bake::Texture st{};
  st.name = "spectator_sprites";
  st.format = bake::TextureFormat::kRgba8;
  st.srgb = true;
  st.levels.push_back({cat.sprites_w, cat.sprites_h, cat.sprites_rgba});
  append_srgb_rgba_mips(st.levels, 5u);
  std::string err;
  if (!upload_texture(&st, true, spectator_sprites_tex_, err)) return;
  if (!spectator_sprites_set_ && !allocate_world_set(spectator_sprites_set_, err)) return;
  const VkImageView white = gpu_textures_[0].view;
  const VkImageView flat_n = flat_normal_tex_.view ? flat_normal_tex_.view : white;
  const VkImageView lm = spectator_atlas_.view ? spectator_atlas_.view : white;
  const VkImageView views[8] = {spectator_sprites_tex_.view, white, white, lm, flat_n, white, white, white};
  VkDescriptorImageInfo imgs[8]{};
  VkWriteDescriptorSet writes[8]{};
  for (uint32_t b = 0; b < 8; ++b) {
    imgs[b] = {sampler_, views[b], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[b].dstSet = spectator_sprites_set_;
    writes[b].dstBinding = b;
    writes[b].descriptorCount = 1;
    writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[b].pImageInfo = &imgs[b];
  }
  vkUpdateDescriptorSets(r_.device_, 8, writes, 0, nullptr);
}

uint32_t Showroom::pack_spectator_buffer(std::span<const world::SpectatorVertex> verts,
                                         std::span<const std::array<float, 4>> shadow_discs, float night_f,
                                         uint32_t& out_solid, uint32_t& out_shadow) {
  out_solid = 0u;
  out_shadow = 0u;
  const bool use_staged = external_spectators_active_ && spectator_gpu_buffer::has_device_buffer(this);
  if ((!use_staged && !spectator_buf_.ready()) || verts.empty()) return 0u;
  const uint32_t max_sh = uint32_t(shadow_discs.size()) * 6u;
  uint32_t max_v = use_staged ? kMaxSpectatorVerts : uint32_t(spectator_buf_.cap / sizeof(WorldVertex));
  const uint32_t spec_cap = (max_v > max_sh) ? (max_v - max_sh) : max_v;
  const uint32_t n = (uint32_t(std::min(verts.size(), size_t(spec_cap))) / 3u) * 3u;
  if (n == 0u) return 0u;

  WorldVertex* dst = nullptr;
  if (use_staged) {
    const VkDeviceSize want_bytes =
        VkDeviceSize(std::min<uint32_t>(n + max_sh, kMaxSpectatorVerts)) * sizeof(WorldVertex);
    VkDeviceSize cap_bytes = 0u;
    void* ptr = spectator_gpu_buffer::acquire_write_ptr(
        this, r_.allocator_, want_bytes, [this](std::function<void()> fn) { retire(std::move(fn)); }, cap_bytes);
    if (!ptr || cap_bytes < VkDeviceSize(n) * sizeof(WorldVertex)) return 0u;
    dst = static_cast<WorldVertex*>(ptr);
    max_v = uint32_t(cap_bytes / sizeof(WorldVertex));
  } else {
    dst = static_cast<WorldVertex*>(spectator_buf_.data());
  }
  const double ox = world_origin_[0];
  const double oz = world_origin_[1];
  static_assert(sizeof(WorldVertex) == kPackedSpectatorVertBytes);
  static_assert(offsetof(WorldVertex, colour) + 3u == kPackedSpectatorAlphaByteOffset);
  const auto* pre = current_prepacked_spectator();
  if (pre && pre->world_verts && pre->vert_count == n &&
      spectator_prepack_origin_matches(pre->origin_x, pre->origin_z, ox, oz)) {
    out_solid = pre->solid_count;
    std::memcpy(dst, pre->world_verts, size_t(n) * sizeof(WorldVertex));
  } else {
    uint32_t solid_n = n;
    while (solid_n >= 3u && verts[solid_n - 1u].rgba[3] == 254u) solid_n -= 3u;
    out_solid = solid_n;
    world::pack_spectator_world_verts(verts.data(), dst, n, ox, oz);
    for (uint32_t i = solid_n; i < n; ++i) dst[i].colour[3] = 255u;
  }

  uint32_t shadow_verts = 0u;
  if (world_alpha_ && !shadow_discs.empty()) {
    const uint8_t alpha_scale = uint8_t(
        std::lround((spectator_has_shadow_tex_ ? 235.0f : 112.0f) * (1.0f - 0.58f * std::clamp(night_f, 0.0f, 1.0f))));
    constexpr float kInvGrid = 1.0f / float(world::SpectatorCatalog::kAtlasGrid);
    constexpr float kPad = 2.0f / float(world::SpectatorCatalog::kAtlasSize);
    const float su0 =
        float(world::SpectatorCatalog::kShadowSlot % world::SpectatorCatalog::kAtlasGrid) * kInvGrid + kPad;
    const float sv0 =
        float(world::SpectatorCatalog::kShadowSlot / world::SpectatorCatalog::kAtlasGrid) * kInvGrid + kPad;
    const float su1 = su0 + kInvGrid - 2.0f * kPad;
    const float sv1 = sv0 + kInvGrid - 2.0f * kPad;
    for (const auto& d : shadow_discs) {
      if (n + shadow_verts + 6u > max_v) break;
      const float cx = float(double(d[0]) - ox);
      const float cy = d[1];
      const float cz = float(double(d[2]) - oz);
      const float r = d[3] * 1.15f;
      WorldVertex q0{}, q1{}, q2{}, q3{};
      auto init_v = [&](WorldVertex& v, float x, float z, float u, float tv) {
        v.position[0] = x;
        v.position[1] = cy;
        v.position[2] = z;
        v.normal[1] = 127;
        v.uv0[0] = u;
        v.uv0[1] = tv;
        v.colour[0] = spectator_has_shadow_tex_ ? 255u : 0u;
        v.colour[1] = spectator_has_shadow_tex_ ? 255u : 0u;
        v.colour[2] = spectator_has_shadow_tex_ ? 255u : 0u;
        v.colour[3] = alpha_scale;
      };
      init_v(q0, cx - r, cz - r, su0, sv0);
      init_v(q1, cx + r, cz - r, su1, sv0);
      init_v(q2, cx + r, cz + r, su1, sv1);
      init_v(q3, cx - r, cz + r, su0, sv1);
      dst[n + shadow_verts + 0] = q0;
      dst[n + shadow_verts + 1] = q1;
      dst[n + shadow_verts + 2] = q2;
      dst[n + shadow_verts + 3] = q0;
      dst[n + shadow_verts + 4] = q2;
      dst[n + shadow_verts + 5] = q3;
      shadow_verts += 6u;
    }
  }
  out_shadow = shadow_verts;
  if (use_staged) {
    spectator_gpu_buffer::commit(this, VkDeviceSize(n + shadow_verts) * sizeof(WorldVertex));
  } else {
    ++spectator_buf_.ver;
  }
  return n;
}

void Showroom::set_external_spectator_mesh(std::span<const world::SpectatorVertex> verts,
                                           std::span<const std::array<float, 4>> shadow_discs) {
  external_spectators_active_ = true;
  const float night_f = std::clamp((frame_.sky_color[3] - 0.08f) / 0.28f, 0.0f, 1.0f);
  spectator_count_ =
      pack_spectator_buffer(verts, shadow_discs, night_f, spectator_solid_count_, spectator_shadow_count_);
}

}  // namespace carview
