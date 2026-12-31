// Guest-authoritative cockpit digital gauge texture binding directly into interior .carbin submat == 16u.
#include "showroom_internal.h"

#include <cmath>
#include <mutex>
#include <set>
#include <unordered_map>

namespace carview {
namespace {

struct DigitalGaugeSlot {
  size_t tex_idx = SIZE_MAX;
  VkImageView external_view = VK_NULL_HANDLE;
  bool active = false;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::unordered_map<uint64_t, uint32_t> view_desc_cache;
  std::unordered_map<uint32_t, uint32_t> orig_desc_by_draw;
};

std::mutex& gauge_mutex() {
  static std::mutex mu;
  return mu;
}

std::unordered_map<const Showroom*, DigitalGaugeSlot>& gauge_slots() {
  static std::unordered_map<const Showroom*, DigitalGaugeSlot> slots;
  return slots;
}

uint32_t get_or_alloc_gauge_desc(VkDevice dev, VkDescriptorSetLayout layout, VkSampler sampler,
                                 const std::array<VkImageView, 5>& views, uint32_t base_desc, VkImageView gauge_view,
                                 std::vector<VkDescriptorSet>& material_sets, DigitalGaugeSlot& slot) {
  const uint64_t key = (uint64_t(base_desc) << 40u) ^ uint64_t(uintptr_t(gauge_view));
  if (const auto it = slot.view_desc_cache.find(key); it != slot.view_desc_cache.end()) return it->second;
  if (!slot.pool) {
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 64u * 5u};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = 64u;
    pci.poolSizeCount = 1u;
    pci.pPoolSizes = &ps;
    if (vkCreateDescriptorPool(dev, &pci, nullptr, &slot.pool) != VK_SUCCESS) return base_desc;
  }
  if (slot.view_desc_cache.size() >= 60u) return base_desc;
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = slot.pool;
  ai.descriptorSetCount = 1u;
  ai.pSetLayouts = &layout;
  VkDescriptorSet dset = VK_NULL_HANDLE;
  if (vkAllocateDescriptorSets(dev, &ai, &dset) != VK_SUCCESS) return base_desc;
  VkDescriptorImageInfo infos[5] = {
      {sampler, views[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {sampler, gauge_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {sampler, views[2], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {sampler, views[3], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {sampler, views[4], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
  };
  VkWriteDescriptorSet writes[5]{};
  for (uint32_t b = 0u; b < 5u; ++b) {
    writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[b].dstSet = dset;
    writes[b].dstBinding = b;
    writes[b].descriptorCount = 1u;
    writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[b].pImageInfo = &infos[b];
  }
  vkUpdateDescriptorSets(dev, 5u, writes, 0u, nullptr);
  const uint32_t new_idx = static_cast<uint32_t>(material_sets.size());
  material_sets.push_back(dset);
  slot.view_desc_cache.emplace(key, new_idx);
  return new_idx;
}

}  // namespace

bool Showroom::set_digital_gauge_texture(const uint8_t* data, uint32_t width, uint32_t height, std::string& error,
                                         cars::bake::TextureFormat fmt, size_t byte_len) {
  if (!data || width == 0u || height == 0u || !r_.device_) {
    error = "invalid digital gauge texture or renderer not initialized";
    return false;
  }
  const size_t blk = size_t((width + 3u) / 4u) * size_t((height + 3u) / 4u);
  const size_t expected = (fmt == bake::TextureFormat::kBc1)   ? (blk * 8u)
                          : (fmt == bake::TextureFormat::kBc3) ? (blk * 16u)
                                                               : (size_t(width) * height * 4u);
  const size_t nbytes = (byte_len >= expected || byte_len == 0u) ? expected : 0u;
  if (nbytes == 0u) {
    error = "truncated digital gauge payload";
    return false;
  }

  bake::Texture tex;
  tex.name = "@digital_gauge";
  tex.format = fmt;
  tex.levels.push_back({width, height, std::vector<uint8_t>(data, data + nbytes)});
  GpuTexture uploaded{};
  if (!upload_texture(&tex, true, uploaded, error)) return false;

  std::lock_guard<std::mutex> lk(gauge_mutex());
  DigitalGaugeSlot& slot = gauge_slots()[this];
  if (slot.tex_idx < gpu_textures_.size()) {
    GpuTexture old_tex = gpu_textures_[slot.tex_idx];
    gpu_textures_[slot.tex_idx] = uploaded;
    if (old_tex.image != VK_NULL_HANDLE) retire([this, old_tex]() mutable { r_.destroy_image(old_tex); });
  } else {
    slot.tex_idx = gpu_textures_.size();
    gpu_textures_.push_back(uploaded);
  }
  for (uint32_t di = 0u; di < static_cast<uint32_t>(draws_.size()); ++di) {
    auto& d = draws_[di];
    const uint32_t submat = uint32_t(std::max(d.push.params[2], 0.0f) + 0.5f);
    if (submat != 16u) continue;
    d.push.params[1] = float(uint32_t(std::lround(d.push.params[1])) | kFlagSlot1);
    const uint32_t orig_desc = slot.orig_desc_by_draw.emplace(di, d.descriptor).first->second;
    const VkImageView fb = (!gpu_textures_.empty() && gpu_textures_[0].view) ? gpu_textures_[0].view : uploaded.view;
    std::array<VkImageView, 5> views{};
    for (size_t k = 0u; k < 5u; ++k) {
      views[k] = (d.textures[k] < gpu_textures_.size() && gpu_textures_[d.textures[k]].view)
                     ? gpu_textures_[d.textures[k]].view
                     : fb;
    }
    d.descriptor = get_or_alloc_gauge_desc(r_.device_, material_layout_, sampler_, views, orig_desc, uploaded.view,
                                           material_sets_, slot);
  }
  slot.external_view = VK_NULL_HANDLE;
  slot.active = true;
  return true;
}

bool Showroom::set_digital_gauge_external_view(VkImageView view) {
  if (!view || !r_.device_ || !sampler_) return false;
  std::lock_guard<std::mutex> lk(gauge_mutex());
  DigitalGaugeSlot& slot = gauge_slots()[this];
  if (slot.active && slot.external_view == view) return true;
  uint32_t bound_count = 0u;
  for (uint32_t di = 0u; di < static_cast<uint32_t>(draws_.size()); ++di) {
    auto& d = draws_[di];
    const uint32_t submat = uint32_t(std::max(d.push.params[2], 0.0f) + 0.5f);
    if (submat != 16u) continue;
    d.push.params[1] = float(uint32_t(std::lround(d.push.params[1])) | kFlagSlot1);
    ++bound_count;
    const uint32_t orig_desc = slot.orig_desc_by_draw.emplace(di, d.descriptor).first->second;
    const VkImageView fb = (!gpu_textures_.empty() && gpu_textures_[0].view) ? gpu_textures_[0].view : view;
    std::array<VkImageView, 5> views{};
    for (size_t k = 0u; k < 5u; ++k) {
      views[k] = (d.textures[k] < gpu_textures_.size() && gpu_textures_[d.textures[k]].view)
                     ? gpu_textures_[d.textures[k]].view
                     : fb;
    }
    d.descriptor =
        get_or_alloc_gauge_desc(r_.device_, material_layout_, sampler_, views, orig_desc, view, material_sets_, slot);
  }
  slot.external_view = view;
  slot.active = true;
  return bound_count > 0u;
}

void Showroom::clear_digital_gauge_texture() {
  DigitalGaugeSlot old_slot{};
  {
    std::lock_guard<std::mutex> lk(gauge_mutex());
    auto it = gauge_slots().find(this);
    if (it == gauge_slots().end()) return;
    old_slot = std::move(it->second);
    gauge_slots().erase(it);
  }
  if (!old_slot.active && !old_slot.pool) return;
  for (uint32_t di = 0u; di < static_cast<uint32_t>(draws_.size()); ++di) {
    auto& d = draws_[di];
    const uint32_t submat = uint32_t(std::max(d.push.params[2], 0.0f) + 0.5f);
    if (submat != 16u) continue;
    const bool has_stock_t1 =
        (d.textures[1] < gpu_textures_.size() && gpu_textures_[d.textures[1]].view != VK_NULL_HANDLE);
    uint32_t flags = uint32_t(std::lround(d.push.params[1]));
    d.push.params[1] = float(has_stock_t1 ? (flags | kFlagSlot1) : (flags & ~kFlagSlot1));
    if (const auto oit = old_slot.orig_desc_by_draw.find(di); oit != old_slot.orig_desc_by_draw.end()) {
      d.descriptor = oit->second;
    }
  }
  if (old_slot.pool && r_.device_) {
    VkDevice dev = r_.device_;
    VkDescriptorPool pool = old_slot.pool;
    retire([dev, pool]() { vkDestroyDescriptorPool(dev, pool, nullptr); });
  }
  if (old_slot.tex_idx < gpu_textures_.size() && gpu_textures_[old_slot.tex_idx].image != VK_NULL_HANDLE &&
      r_.device_) {
    GpuTexture old_tex = gpu_textures_[old_slot.tex_idx];
    gpu_textures_[old_slot.tex_idx] = {};
    retire([this, old_tex]() mutable { r_.destroy_image(old_tex); });
  }
}

}  // namespace carview
