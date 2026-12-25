#include "render/world_cubemap_upload.h"
#include "render/world_material_ssbo.h"
#include "showroom.h"

#include <cstring>

namespace carview {

bool Showroom::init_world_materials_gpu(std::string& error) {
  world_mat_table_ = std::make_unique<WorldMaterialTable>();
  world_cubemaps_ = std::make_unique<WorldCubemapBank>();
  if (guest_) return true;
  if (!create_dyn_buffer(world_mat_buf_, WorldMaterialTable::kMaxMaterials * sizeof(WorldMaterialGpu), error,
                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)) {
    return false;
  }
  sync_world_materials_ssbo();
  return true;
}

void Showroom::destroy_world_materials_gpu() {
  destroy_dyn_buffer(world_mat_buf_);
  if (world_cubemaps_) world_cubemaps_->destroy(r_.device_, r_.allocator_);
  world_cubemaps_.reset();
  world_mat_table_.reset();
}

uint32_t Showroom::intern_world_material(const world::WorldMaterialConstants& mc, uint32_t cubemap_rec, float lm_scale,
                                         float ao_floor) {
  if (!world_mat_table_) world_mat_table_ = std::make_unique<WorldMaterialTable>();
  const uint32_t cube_slot = world_cubemaps_ ? world_cubemaps_->slot_for_record(cubemap_rec) : 0u;
  return world_mat_table_->intern(mc, lm_scale, ao_floor, cube_slot);
}

bool Showroom::upload_world_cubemap_if_needed(const WorldTextureData& t, VkCommandBuffer cmd) {
  if (!t.is_cubemap) return false;
  if (!world_cubemaps_) world_cubemaps_ = std::make_unique<WorldCubemapBank>();
  std::string why;
  const uint32_t slot =
      cmd ? world_cubemaps_->record_cubemap_upload(
                r_.device_, r_.allocator_, cmd, [this](std::function<void()> fn) { retire(std::move(fn)); }, t, why)
          : world_cubemaps_->upload_cubemap(
                r_.device_, r_.allocator_,
                [this](const std::function<void(VkCommandBuffer)>& fn) { return r_.submit_once(fn); }, t, why);
  if (slot > 0u) {
    if (world_mat_table_) {
      for (const auto& d : world_draws_) {
        if (d.cubemap == t.record && d.mat_id != 0u) {
          world_mat_table_->update_cubemap_slot(d.mat_id, slot);
        }
      }
    }
    if (world_cubemaps_->descriptors_dirty) {
      refresh_world_cubemap_descriptors();
      world_cubemaps_->descriptors_dirty = false;
    }
  }
  return true;
}

void Showroom::sync_world_materials_ssbo() {
  if (guest_ || !world_mat_table_ || !world_mat_buf_.ready()) return;
  const auto& entries = world_mat_table_->entries();
  if (entries.empty()) return;
  const VkDeviceSize bytes = VkDeviceSize(entries.size()) * sizeof(WorldMaterialGpu);
  if (bytes > world_mat_buf_.cap) return;
  if (world_mat_table_->dirty()) {
    std::memcpy(world_mat_buf_.data(), entries.data(), size_t(bytes));
    ++world_mat_buf_.ver;
    world_mat_table_->clear_dirty();
  }
  dyn_sync(world_mat_buf_, bytes);
}

void Showroom::write_world_mat_bindings(VkDescriptorSet dst, VkImageView fallback_cube, uint32_t slot) const {
  if (!dst || !r_.device_) return;
  const bool has_mat = !guest_ && world_mat_buf_.ready();
  const VkBuffer mat_buf = has_mat ? world_mat_buf_.buf.buffer : empty_inst_ssbo_.buffer;
  const VkDeviceSize mat_off = has_mat ? (world_mat_buf_.cap * (slot % Renderer::kFramesInFlight)) : 0u;
  const VkDeviceSize mat_rng = has_mat ? world_mat_buf_.cap : VK_WHOLE_SIZE;
  VkDescriptorBufferInfo mat_info{mat_buf, mat_off, mat_rng};
  std::array<VkDescriptorImageInfo, WorldMaterialTable::kMaxWorldCubemaps> cube_infos{};
  const VkImageView fb = fallback_cube ? fallback_cube : environment_.view;
  if (world_cubemaps_) {
    world_cubemaps_->fill_image_infos(sampler_, fb, cube_infos);
  } else {
    for (auto& ci : cube_infos) ci = {sampler_, fb, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  }
  VkWriteDescriptorSet w[2]{};
  w[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w[0].dstSet = dst;
  w[0].dstBinding = 12u;
  w[0].descriptorCount = 1u;
  w[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  w[0].pBufferInfo = &mat_info;
  w[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w[1].dstSet = dst;
  w[1].dstBinding = 13u;
  w[1].descriptorCount = WorldMaterialTable::kMaxWorldCubemaps;
  w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  w[1].pImageInfo = cube_infos.data();
  vkUpdateDescriptorSets(r_.device_, 2u, w, 0u, nullptr);
}

void Showroom::refresh_world_cubemap_descriptors() {
  if (!r_.device_ || !sampler_ || !world_cubemaps_) return;
  const VkImageView fb = (dyn_env_ready_ && dyn_env_.view) ? dyn_env_.view : environment_.view;
  std::array<VkDescriptorImageInfo, WorldMaterialTable::kMaxWorldCubemaps> cube_infos{};
  world_cubemaps_->fill_image_infos(sampler_, fb, cube_infos);
  auto upd = [&](VkDescriptorSet ds) {
    if (!ds) return;
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = ds;
    w.dstBinding = 13u;
    w.descriptorCount = WorldMaterialTable::kMaxWorldCubemaps;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = cube_infos.data();
    vkUpdateDescriptorSets(r_.device_, 1u, &w, 0u, nullptr);
  };
  for (uint32_t s = 0; s < Renderer::kFramesInFlight; ++s) {
    upd(frame_sets_dip_[s]);
    upd(frame_sets_fullbeam_[s]);
    for (uint32_t v = 0; v < kMaxEnvViews; ++v) upd(env_frame_sets_[s][v]);
  }
}

}  // namespace carview
