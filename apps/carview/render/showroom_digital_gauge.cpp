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
};

std::mutex& gauge_mutex() {
  static std::mutex mu;
  return mu;
}

std::unordered_map<const Showroom*, DigitalGaugeSlot>& gauge_slots() {
  static std::unordered_map<const Showroom*, DigitalGaugeSlot> slots;
  return slots;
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

  size_t slot_idx = SIZE_MAX;
  {
    std::lock_guard<std::mutex> lk(gauge_mutex());
    auto it = gauge_slots().find(this);
    if (it != gauge_slots().end()) slot_idx = it->second.tex_idx;
  }
  if (car_draws_ > 0u || slot_idx < gpu_textures_.size()) r_.wait_idle();

  bake::Texture tex;
  tex.name = "@digital_gauge";
  tex.format = fmt;
  tex.levels.push_back({width, height, std::vector<uint8_t>(data, data + nbytes)});
  GpuTexture uploaded{};
  if (!upload_texture(&tex, true, uploaded, error)) return false;

  if (slot_idx < gpu_textures_.size()) {
    if (gpu_textures_[slot_idx].image != VK_NULL_HANDLE) r_.destroy_image(gpu_textures_[slot_idx]);
    gpu_textures_[slot_idx] = uploaded;
  } else {
    slot_idx = gpu_textures_.size();
    gpu_textures_.push_back(uploaded);
  }

  std::set<uint32_t> updated_sets;
  for (auto& d : draws_) {
    const uint32_t submat = uint32_t(std::max(d.push.params[2], 0.0f) + 0.5f);
    if (submat != 16u) continue;
    d.push.params[1] = float(uint32_t(std::lround(d.push.params[1])) | kFlagSlot1);
    if (d.descriptor < material_sets_.size() && updated_sets.insert(d.descriptor).second) {
      VkDescriptorImageInfo info{sampler_, uploaded.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      w.dstSet = material_sets_[d.descriptor];
      w.dstBinding = 1;
      w.descriptorCount = 1;
      w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      w.pImageInfo = &info;
      vkUpdateDescriptorSets(r_.device_, 1, &w, 0, nullptr);
    }
  }

  std::lock_guard<std::mutex> lk(gauge_mutex());
  gauge_slots()[this] = {slot_idx, VK_NULL_HANDLE, true};
  return true;
}

bool Showroom::set_digital_gauge_external_view(VkImageView view) {
  if (!view || !r_.device_ || !sampler_) return false;
  size_t slot_idx = SIZE_MAX;
  {
    std::lock_guard<std::mutex> lk(gauge_mutex());
    auto it = gauge_slots().find(this);
    if (it != gauge_slots().end()) {
      if (it->second.active && it->second.external_view == view) return true;
      slot_idx = it->second.tex_idx;
    }
  }
  if (car_draws_ > 0u) r_.wait_idle();
  std::set<uint32_t> updated_sets;
  uint32_t bound_count = 0u;
  for (auto& d : draws_) {
    const uint32_t submat = uint32_t(std::max(d.push.params[2], 0.0f) + 0.5f);
    if (submat != 16u) continue;
    d.push.params[1] = float(uint32_t(std::lround(d.push.params[1])) | kFlagSlot1);
    ++bound_count;
    if (d.descriptor < material_sets_.size() && updated_sets.insert(d.descriptor).second) {
      VkDescriptorImageInfo info{sampler_, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      w.dstSet = material_sets_[d.descriptor];
      w.dstBinding = 1;
      w.descriptorCount = 1;
      w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      w.pImageInfo = &info;
      vkUpdateDescriptorSets(r_.device_, 1, &w, 0, nullptr);
    }
  }
  std::lock_guard<std::mutex> lk(gauge_mutex());
  gauge_slots()[this] = {slot_idx, view, true};
  return bound_count > 0u;
}

void Showroom::clear_digital_gauge_texture() {
  size_t slot_idx = SIZE_MAX;
  bool was_active = false;
  {
    std::lock_guard<std::mutex> lk(gauge_mutex());
    auto it = gauge_slots().find(this);
    if (it != gauge_slots().end()) {
      slot_idx = it->second.tex_idx;
      was_active = it->second.active;
      gauge_slots().erase(it);
    }
  }
  if (!was_active) return;
  if (r_.device_) r_.wait_idle();
  std::set<uint32_t> updated_sets;
  for (auto& d : draws_) {
    const uint32_t submat = uint32_t(std::max(d.push.params[2], 0.0f) + 0.5f);
    if (submat != 16u) continue;
    const bool has_stock_t1 =
        (d.textures[1] < gpu_textures_.size() && gpu_textures_[d.textures[1]].view != VK_NULL_HANDLE);
    uint32_t flags = uint32_t(std::lround(d.push.params[1]));
    d.push.params[1] = float(has_stock_t1 ? (flags | kFlagSlot1) : (flags & ~kFlagSlot1));
    if (r_.device_ && d.descriptor < material_sets_.size() && updated_sets.insert(d.descriptor).second &&
        has_stock_t1) {
      VkDescriptorImageInfo info{sampler_, gpu_textures_[d.textures[1]].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      w.dstSet = material_sets_[d.descriptor];
      w.dstBinding = 1;
      w.descriptorCount = 1;
      w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      w.pImageInfo = &info;
      vkUpdateDescriptorSets(r_.device_, 1, &w, 0, nullptr);
    }
  }
  if (slot_idx < gpu_textures_.size() && gpu_textures_[slot_idx].image != VK_NULL_HANDLE && r_.device_) {
    r_.destroy_image(gpu_textures_[slot_idx]);
    gpu_textures_[slot_idx] = {};
  }
}

}  // namespace carview
