#include "render/headlight_shadow_gpu.h"
#include "render/player_motion_pass.h"
#include "render/world_cubemap_upload.h"
#include "render/world_material_ssbo.h"
#include "render/xb1_forward_plus.h"
#include "render/xb1_shadow_pass.h"
#include "showroom.h"

#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace carview {
namespace {

std::mutex g_world_mat_gen_mutex;
std::unordered_map<const Showroom*, uint64_t> g_world_mat_synced_gen;

}  // namespace

bool Showroom::init_world_materials_gpu(std::string& error) {
  world_mat_table_ = std::make_unique<WorldMaterialTable>();
  world_cubemaps_ = std::make_unique<WorldCubemapBank>();
  if (guest_) return true;
  if (!create_dyn_buffer(world_mat_buf_, WorldMaterialTable::kMaxMaterials * sizeof(WorldMaterialGpu), error,
                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)) {
    return false;
  }
  sync_world_materials_ssbo();
  if (!HeadlightShadowGpu::init(*this, error)) return false;
  if (!Xb1ForwardPlus::init(*this, error)) return false;
  PlayerMotionPass::register_showroom(*this);
  return true;
}

void Showroom::destroy_world_materials_gpu() {
  PlayerMotionPass::unregister_showroom(*this);
  Xb1ShadowPass::destroy(*this);
  Xb1ForwardPlus::destroy(*this);
  HeadlightShadowGpu::destroy(*this);
  {
    std::lock_guard<std::mutex> lock(g_world_mat_gen_mutex);
    g_world_mat_synced_gen.erase(this);
  }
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
  bool need_intern = false;
  {
    std::lock_guard<std::mutex> lock(g_world_mat_gen_mutex);
    auto it = g_world_mat_synced_gen.find(this);
    if (it == g_world_mat_synced_gen.end() || it->second != world_generation_) {
      g_world_mat_synced_gen[this] = world_generation_;
      need_intern = true;
    }
  }
  if (need_intern) {
    auto pack_draw_mat = [&](std::vector<WorldGeometry::Draw>& draws) {
      for (auto& d : draws) {
        if (d.mat_id == 0u) d.mat_id = intern_world_material(d.mat_consts, d.cubemap, 1.40f, 0.05f);
        if (d.mat_id != 0u) {
          const uint32_t p0 = (uint32_t(d.blend) & 3u) | (d.decal ? 4u : 0u) | ((d.mat_id & 0xFFFu) << 3u);
          d.push.params[0] = float(p0);
          if ((d.flags_u32 & 32768u) != 0u) std::memcpy(&d.push.tint[3], &d.mat_id, sizeof(uint32_t));
        }
      }
    };
    pack_draw_mat(world_draws_);
    if (fading_on_) pack_draw_mat(fading_.draws);
  }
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
  VkSampler hl_samp = r_.shadow_sampler_ ? r_.shadow_sampler_ : sampler_;
  VkImageView hl_view = VK_NULL_HANDLE;
  if (!HeadlightShadowGpu::descriptor_for(this, hl_samp, hl_view)) {
    HeadlightShadowGpu::descriptor_for_renderer(&r_, hl_samp, hl_view);
  }
  VkDescriptorImageInfo hl_info{hl_samp, hl_view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
  const VkImageView ssr_view = gpu_textures_.size() > 1 ? gpu_textures_[1].view : VK_NULL_HANDLE;
  VkDescriptorImageInfo ssr_info{sampler_, ssr_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkBuffer fp_buf = empty_inst_ssbo_.buffer;
  VkDeviceSize fp_off = 0u, fp_rng = VK_WHOLE_SIZE;
  if (!Xb1ForwardPlus::descriptor_for(this, slot, fp_buf, fp_off, fp_rng)) {
    Xb1ForwardPlus::descriptor_for_renderer(&r_, slot, fp_buf, fp_off, fp_rng);
  }
  VkDescriptorBufferInfo fp_info{fp_buf, fp_off, fp_rng};
  VkSampler xb1_cmp = VK_NULL_HANDLE, xb1_raw = VK_NULL_HANDLE;
  VkImageView xb1_sh_v = VK_NULL_HANDLE;
  const bool use_xb1_sh = Xb1ShadowPass::descriptor_for(this, xb1_cmp, xb1_raw, xb1_sh_v);
  VkDescriptorImageInfo xb1_sh_cmp{xb1_cmp, xb1_sh_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
  VkDescriptorImageInfo xb1_sh_raw{xb1_raw, xb1_sh_v, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet w[8]{};
  uint32_t wn = 0u;
  w[wn] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w[wn].dstSet = dst, w[wn].dstBinding = 12u, w[wn].descriptorCount = 1u;
  w[wn].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[wn].pBufferInfo = &mat_info;
  ++wn;
  w[wn] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w[wn].dstSet = dst, w[wn].dstBinding = 13u, w[wn].descriptorCount = WorldMaterialTable::kMaxWorldCubemaps;
  w[wn].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[wn].pImageInfo = cube_infos.data();
  ++wn;
  if (hl_view) {
    w[wn] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[wn].dstSet = dst, w[wn].dstBinding = 14u, w[wn].descriptorCount = 1u;
    w[wn].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[wn].pImageInfo = &hl_info;
    ++wn;
  }
  if (ssr_view) {
    w[wn] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[wn].dstSet = dst, w[wn].dstBinding = 15u, w[wn].descriptorCount = 1u;
    w[wn].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[wn].pImageInfo = &ssr_info;
    ++wn;
    w[wn] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[wn].dstSet = dst, w[wn].dstBinding = 17u, w[wn].descriptorCount = 1u;
    w[wn].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[wn].pImageInfo = &ssr_info;
    ++wn;
  }
  if (fp_buf) {
    w[wn] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[wn].dstSet = dst, w[wn].dstBinding = 16u, w[wn].descriptorCount = 1u;
    w[wn].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[wn].pBufferInfo = &fp_info;
    ++wn;
  }
  if (use_xb1_sh) {
    w[wn] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[wn].dstSet = dst, w[wn].dstBinding = 2u, w[wn].descriptorCount = 1u;
    w[wn].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[wn].pImageInfo = &xb1_sh_cmp;
    ++wn;
    w[wn] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w[wn].dstSet = dst, w[wn].dstBinding = 11u, w[wn].descriptorCount = 1u;
    w[wn].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[wn].pImageInfo = &xb1_sh_raw;
    ++wn;
  }
  vkUpdateDescriptorSets(r_.device_, wn, w, 0u, nullptr);
}

void Showroom::refresh_world_cubemap_descriptors() {
  if (!r_.device_ || !sampler_ || !world_cubemaps_) return;
  const VkImageView fb = (dyn_env_bound_ && dyn_env_.view) ? dyn_env_.view : environment_.view;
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
