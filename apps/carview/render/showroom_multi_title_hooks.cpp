// Multi-title Showroom hooks: in-memory car hot-swap, dynamic cubemap upload,
// external spectator atlas/mesh binding, and extra scene render hooks.
#include "showroom_internal.h"

#include <algorithm>
#include <array>
#include <vector>

namespace carview {

bool Showroom::reload_car(const std::filesystem::path& bake_dir, const std::string& car, const ShowroomOptions& options,
                          std::string& error) {
  if (!r_.device_ || !sampler_ || !material_layout_) {
    error = "showroom not uploaded";
    return false;
  }
  if (!load(bake_dir, car, options, error)) return false;
  return upload_reloaded_car_gpu(error);
}

bool Showroom::reload_car_from_bakes(cars::bake::Bake car, cars::bake::Bake wheel, cars::bake::Bake tyre,
                                     cars::bake::Bake tyre_textures, cars::bake::Bake shared,
                                     const ShowroomOptions& options, std::string& error) {
  if (!r_.device_ || !sampler_ || !material_layout_) {
    error = "showroom not uploaded";
    return false;
  }
  if (!load_from_bakes(std::move(car), std::move(wheel), std::move(tyre), std::move(tyre_textures), std::move(shared),
                       options, error)) {
    return false;
  }
  return upload_reloaded_car_gpu(error);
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
  if (!upload_texture(&bt, true, spectator_atlas_, error)) return false;

  if (!spectator_set_ && !allocate_world_set(spectator_set_, error)) return false;
  if (!spectator_buf_.ready()) {
    if (!create_dyn_buffer(spectator_buf_, VkDeviceSize(kMaxSpectatorVerts) * sizeof(WorldVertex), error)) {
      return false;
    }
  }

  const VkImageView white = gpu_textures_[0].view;
  const VkImageView views[8] = {spectator_atlas_.view, white, white, spectator_atlas_.view, white, white, white, white};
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
  external_spectators_active_ = true;
  return true;
}

void Showroom::set_external_spectator_mesh(std::span<const world::SpectatorVertex> verts) {
  external_spectators_active_ = true;
  if (!spectator_buf_.ready() || verts.empty()) {
    spectator_count_ = 0;
    return;
  }
  const size_t max_v = size_t(spectator_buf_.cap / sizeof(WorldVertex));
  spectator_count_ = uint32_t(std::min(verts.size(), max_v) / 3u * 3u);
  world::pack_spectator_world_verts(verts.data(), spectator_buf_.data(), spectator_count_, world_origin_[0],
                                    world_origin_[1]);
  ++spectator_buf_.ver;
}

}  // namespace carview
