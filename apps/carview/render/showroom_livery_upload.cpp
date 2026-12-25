// Zero-stall custom car livery upload & clear (rebuilds material descriptor pool and retires old GPU objects).
#include "showroom_internal.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace carview {

namespace {

bool rebuild_livery_material_sets(VkDevice device, VkDescriptorSetLayout layout, VkSampler sampler,
                                  const std::map<std::array<uint32_t, 5>, uint32_t>& desc_by_tex,
                                  const std::vector<VkImageView>& gpu_views, VkImageView flat_normal_view,
                                  const std::set<uint32_t>& paint_descs, VkImageView override_livery_view,
                                  VkDescriptorPool& out_pool, std::vector<VkDescriptorSet>& out_sets,
                                  std::string& error) {
  const uint32_t sets = uint32_t(desc_by_tex.size());
  const VkDescriptorPoolSize mat_sizes[1] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, std::max(1u, sets) * 5u}};
  VkDescriptorPoolCreateInfo pool_ci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_ci.maxSets = std::max(1u, sets);
  pool_ci.poolSizeCount = 1u;
  pool_ci.pPoolSizes = mat_sizes;
  if (vkCreateDescriptorPool(device, &pool_ci, nullptr, &out_pool) != VK_SUCCESS) {
    error = "livery material descriptor pool";
    return false;
  }
  out_sets.resize(sets);
  if (sets > 0u) {
    std::vector<VkDescriptorSetLayout> layouts(sets, layout);
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = out_pool;
    alloc.descriptorSetCount = sets;
    alloc.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(device, &alloc, out_sets.data()) != VK_SUCCESS) {
      vkDestroyDescriptorPool(device, out_pool, nullptr);
      out_pool = VK_NULL_HANDLE;
      out_sets.clear();
      error = "livery material descriptor sets";
      return false;
    }
  }
  for (const auto& [textures, index] : desc_by_tex) {
    VkDescriptorImageInfo images[5]{};
    VkWriteDescriptorSet writes[5]{};
    const bool use_custom = (override_livery_view != VK_NULL_HANDLE) && (paint_descs.count(index) > 0u);
    for (uint32_t b = 0u; b < 5u; ++b) {
      VkImageView view = VK_NULL_HANDLE;
      if (b == 2u && use_custom) {
        view = override_livery_view;
      } else if (b < 3u) {
        view = gpu_views[textures[b]];
      } else if (b == 3u) {
        view =
            (textures[3] != UINT32_MAX && textures[3] < gpu_views.size()) ? gpu_views[textures[3]] : flat_normal_view;
      } else {
        view = (textures[4] != UINT32_MAX && textures[4] < gpu_views.size()) ? gpu_views[textures[4]]
                                                                             : gpu_views[textures[0]];
      }
      images[b] = {sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      writes[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      writes[b].dstSet = out_sets[index];
      writes[b].dstBinding = b;
      writes[b].descriptorCount = 1u;
      writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      writes[b].pImageInfo = &images[b];
    }
    vkUpdateDescriptorSets(device, 5u, writes, 0u, nullptr);
  }
  return true;
}

}  // namespace

bool Showroom::set_custom_livery(const uint8_t* data, uint32_t width, uint32_t height, std::string& error,
                                 cars::bake::TextureFormat fmt, size_t byte_len) {
  using cars::bake::MaterialClass;
  using cars::bake::TextureFormat;
  if (!data || width == 0u || height == 0u || !r_.device_) {
    error = "invalid custom livery or renderer not initialized";
    return false;
  }
  const size_t blk = size_t((width + 3u) / 4u) * size_t((height + 3u) / 4u);
  const size_t expected = (fmt == TextureFormat::kBc1)   ? (blk * 8u)
                          : (fmt == TextureFormat::kBc3) ? (blk * 16u)
                                                         : (size_t(width) * height * 4u);
  const size_t nbytes = (byte_len >= expected || byte_len == 0u) ? expected : 0u;
  if (nbytes == 0u) {
    error = "truncated custom livery payload";
    return false;
  }

  cars::bake::Texture tex;
  tex.name = "@custom_livery";
  tex.format = fmt;
  tex.levels.push_back({width, height, std::vector<uint8_t>(data, data + nbytes)});
  GpuTexture new_livery{};
  if (!upload_texture(&tex, true, new_livery, error)) return false;

  std::set<uint32_t> paint_descs;
  for (const auto& d : draws_) {
    if (MaterialClass(uint32_t(d.push.params[0] + 0.5f)) == MaterialClass::kPaint) paint_descs.insert(d.descriptor);
  }
  std::vector<VkImageView> gpu_views;
  gpu_views.reserve(gpu_textures_.size());
  for (const auto& t : gpu_textures_) gpu_views.push_back(t.view);

  VkDescriptorPool new_pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> new_sets;
  if (!rebuild_livery_material_sets(r_.device_, material_layout_, sampler_, descriptor_by_textures_, gpu_views,
                                    flat_normal_tex_.view, paint_descs, new_livery.view, new_pool, new_sets, error)) {
    r_.destroy_image(new_livery);
    return false;
  }

  for (auto& d : draws_) {
    if (MaterialClass(uint32_t(d.push.params[0] + 0.5f)) == MaterialClass::kPaint) {
      d.push.params[1] = float(uint32_t(std::lround(d.push.params[1])) | kFlagLivery);
    }
  }
  VkDescriptorPool old_pool = material_pool_;
  GpuTexture old_livery = custom_livery_img_;
  material_pool_ = new_pool;
  material_sets_ = std::move(new_sets);
  custom_livery_img_ = new_livery;
  custom_livery_active_ = true;
  frame_.options[2] = 2.0f;
  retire([this, old_pool, old_livery]() mutable {
    if (old_pool) vkDestroyDescriptorPool(r_.device_, old_pool, nullptr);
    r_.destroy_image(old_livery);
  });
  return true;
}

void Showroom::clear_custom_livery() {
  using cars::bake::MaterialClass;
  if (!custom_livery_active_ && custom_livery_img_.image == VK_NULL_HANDLE) return;
  for (auto& d : draws_) {
    if (MaterialClass(uint32_t(d.push.params[0] + 0.5f)) != MaterialClass::kPaint) continue;
    const uint32_t flags = uint32_t(std::lround(d.push.params[1]));
    d.push.params[1] = float(d.has_stock_livery ? (flags | kFlagLivery) : (flags & ~kFlagLivery));
  }
  VkDescriptorPool old_pool = VK_NULL_HANDLE;
  if (r_.device_ && !descriptor_by_textures_.empty()) {
    std::vector<VkImageView> gpu_views;
    gpu_views.reserve(gpu_textures_.size());
    for (const auto& t : gpu_textures_) gpu_views.push_back(t.view);
    VkDescriptorPool new_pool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> new_sets;
    std::string err;
    const std::set<uint32_t> empty_paint;
    if (rebuild_livery_material_sets(r_.device_, material_layout_, sampler_, descriptor_by_textures_, gpu_views,
                                     flat_normal_tex_.view, empty_paint, VK_NULL_HANDLE, new_pool, new_sets, err)) {
      old_pool = material_pool_;
      material_pool_ = new_pool;
      material_sets_ = std::move(new_sets);
    }
  }
  GpuTexture old_livery = custom_livery_img_;
  custom_livery_img_ = {};
  custom_livery_active_ = false;
  frame_.options[2] = options_.livery_overlay ? 2.0f : 0.0f;
  if (r_.device_ && (old_pool != VK_NULL_HANDLE || old_livery.image != VK_NULL_HANDLE)) {
    retire([this, old_pool, old_livery]() mutable {
      if (old_pool) vkDestroyDescriptorPool(r_.device_, old_pool, nullptr);
      r_.destroy_image(old_livery);
    });
  }
}

}  // namespace carview
