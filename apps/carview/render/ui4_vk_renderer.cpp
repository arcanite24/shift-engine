#include "render/ui4_vk_renderer.h"

#include <algorithm>
#include <cstring>

#include "renderer_internal.h"

namespace carview {
namespace {

VkFormat choose_stencil_format(VkPhysicalDevice phys) {
  const VkFormat candidates[3] = {VK_FORMAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT};
  for (VkFormat fmt : candidates) {
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(phys, fmt, &props);
    if ((props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0u) return fmt;
  }
  return VK_FORMAT_UNDEFINED;
}

VkImageAspectFlags stencil_aspect_mask(VkFormat fmt) {
  if (fmt == VK_FORMAT_S8_UINT) return VK_IMAGE_ASPECT_STENCIL_BIT;
  return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
}

}  // namespace

Ui4VkRenderer::~Ui4VkRenderer() {
  shutdown();
}

bool Ui4VkRenderer::init(VkDevice device, VkPhysicalDevice phys, VmaAllocator_T* allocator, VkQueue queue,
                         uint32_t queue_family, VkFormat color_format, std::string& error, std::mutex* queue_mutex,
                         const Renderer* renderer_key) {
  shutdown();
  device_ = device;
  phys_ = phys;
  allocator_ = allocator;
  queue_ = queue;
  queue_family_ = queue_family;
  queue_mutex_ = queue_mutex;
  renderer_key_ = renderer_key;
  color_format_ = color_format;
  stencil_format_ = choose_stencil_format(phys_);

  VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  cpci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  cpci.queueFamilyIndex = queue_family_;
  VK_TRY(vkCreateCommandPool(device_, &cpci, nullptr, &upload_pool_), "Ui4VkRenderer upload pool");

  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.magFilter = VK_FILTER_LINEAR;
  sci.minFilter = VK_FILTER_LINEAR;
  sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VK_TRY(vkCreateSampler(device_, &sci, nullptr, &sampler_), "Ui4VkRenderer sampler");

  const VkDescriptorSetLayoutBinding bindings[3] = {
      {0u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
  };
  VkDescriptorSetLayoutCreateInfo dsl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dsl.bindingCount = 3u;
  dsl.pBindings = bindings;
  VK_TRY(vkCreateDescriptorSetLayout(device_, &dsl, nullptr, &desc_layout_), "Ui4VkRenderer desc layout");

  VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(Ui4PushConstants)};
  VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  plci.setLayoutCount = 1u;
  plci.pSetLayouts = &desc_layout_;
  plci.pushConstantRangeCount = 1u;
  plci.pPushConstantRanges = &push;
  VK_TRY(vkCreatePipelineLayout(device_, &plci, nullptr, &pipe_layout_), "Ui4VkRenderer pipeline layout");

  const uint32_t max_slots = pool_core_.capacity();
  constexpr uint32_t kMaxComboDescs = 64u;
  VkDescriptorPoolSize dps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, (max_slots + kMaxComboDescs) * 3u};
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = max_slots + kMaxComboDescs;
  dpci.poolSizeCount = 1u;
  dpci.pPoolSizes = &dps;
  VK_TRY(vkCreateDescriptorPool(device_, &dpci, nullptr, &desc_pool_), "Ui4VkRenderer desc pool");

  if (!create_pipelines(color_format_, error)) return false;

  gpu_textures_.resize(max_slots);
  std::vector<VkDescriptorSetLayout> layouts(max_slots + kMaxComboDescs, desc_layout_);
  std::vector<VkDescriptorSet> sets(max_slots + kMaxComboDescs, VK_NULL_HANDLE);
  VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  dsai.descriptorPool = desc_pool_;
  dsai.descriptorSetCount = max_slots + kMaxComboDescs;
  dsai.pSetLayouts = layouts.data();
  VK_TRY(vkAllocateDescriptorSets(device_, &dsai, sets.data()), "Ui4VkRenderer desc sets");
  for (uint32_t i = 0; i < max_slots; ++i) gpu_textures_[i].desc_set = sets[i];
  combo_descs_.resize(kMaxComboDescs);
  for (uint32_t i = 0; i < kMaxComboDescs; ++i) {
    combo_descs_[i] = ComboDesc{};
    combo_descs_[i].set = sets[max_slots + i];
  }
  for (auto& pu : pending_uploads_) destroy_buffer(pu.staging);
  pending_uploads_.clear();
  vb_used_.fill(0u);
  ib_used_.fill(0u);
  slot_frame_idx_.fill(UINT64_MAX);

  // Upload 1x1 opaque white fallback in slot 0 so every unbound texture slot is valid.
  const uint8_t white_px[4] = {255u, 255u, 255u, 255u};
  if (!upload_image_immediate(1u, 1u, white_px, gpu_textures_[0].image, gpu_textures_[0].view,
                              gpu_textures_[0].alloc)) {
    error = "Ui4VkRenderer white texture upload failed";
    return false;
  }
  for (uint32_t i = 0; i < max_slots; ++i) update_slot_descriptor(i);

  rtt_.init(device_, allocator_, stencil_format_);
  std::string blur_err;
  (void)backdrop_blur_.init(device_, allocator_, color_format_, blur_err);
  initialized_ = true;
  return true;
}

void Ui4VkRenderer::destroy_buffer(GpuBuffer& b) {
  if (allocator_ && b.buffer) {
    // Buffers are persistently mapped via VMA_ALLOCATION_CREATE_MAPPED_BIT;
    // vmaDestroyBuffer handles unmapping automatically.
    vmaDestroyBuffer(allocator_, b.buffer, b.alloc);
  }
  b = GpuBuffer{};
}

void Ui4VkRenderer::shutdown() {
  if (!device_) return;
  backdrop_blur_.shutdown();
  rtt_.shutdown();
  for (auto& b : vbs_) destroy_buffer(b);
  for (auto& b : ibs_) destroy_buffer(b);
  for (auto& rb : retired_bufs_) destroy_buffer(rb.buf);
  retired_bufs_.clear();
  for (auto& rt : retired_texs_) {
    if (rt.view) vkDestroyImageView(device_, rt.view, nullptr);
    if (allocator_ && rt.image) vmaDestroyImage(allocator_, rt.image, rt.alloc);
  }
  retired_texs_.clear();
  for (auto& gt : gpu_textures_) {
    if (gt.view) vkDestroyImageView(device_, gt.view, nullptr);
    if (allocator_ && gt.image) vmaDestroyImage(allocator_, gt.image, gt.alloc);
  }
  gpu_textures_.clear();
  combo_descs_.clear();
  for (auto& pu : pending_uploads_) destroy_buffer(pu.staging);
  pending_uploads_.clear();
  vb_used_.fill(0u);
  ib_used_.fill(0u);
  slot_frame_idx_.fill(UINT64_MAX);
  if (stencil_view_) vkDestroyImageView(device_, stencil_view_, nullptr);
  if (allocator_ && stencil_image_) vmaDestroyImage(allocator_, stencil_image_, stencil_alloc_);
  stencil_view_ = VK_NULL_HANDLE;
  stencil_image_ = VK_NULL_HANDLE;
  stencil_alloc_ = nullptr;
  stencil_w_ = stencil_h_ = 0u;

  for (auto& p : blend_pipes_) {
    if (p) vkDestroyPipeline(device_, p, nullptr);
    p = VK_NULL_HANDLE;
  }
  for (auto& p : blend_stencil_pipes_) {
    if (p) vkDestroyPipeline(device_, p, nullptr);
    p = VK_NULL_HANDLE;
  }
  if (stencil_push_pipe_) vkDestroyPipeline(device_, stencil_push_pipe_, nullptr);
  if (stencil_pop_pipe_) vkDestroyPipeline(device_, stencil_pop_pipe_, nullptr);
  stencil_push_pipe_ = stencil_pop_pipe_ = VK_NULL_HANDLE;
  if (pipe_layout_) vkDestroyPipelineLayout(device_, pipe_layout_, nullptr);
  if (desc_pool_) vkDestroyDescriptorPool(device_, desc_pool_, nullptr);
  if (desc_layout_) vkDestroyDescriptorSetLayout(device_, desc_layout_, nullptr);
  if (sampler_) vkDestroySampler(device_, sampler_, nullptr);
  if (upload_pool_) vkDestroyCommandPool(device_, upload_pool_, nullptr);
  pipe_layout_ = VK_NULL_HANDLE;
  desc_pool_ = VK_NULL_HANDLE;
  desc_layout_ = VK_NULL_HANDLE;
  sampler_ = VK_NULL_HANDLE;
  upload_pool_ = VK_NULL_HANDLE;
  pool_core_.reset();
  device_ = VK_NULL_HANDLE;
  allocator_ = nullptr;
  queue_mutex_ = nullptr;
  renderer_key_ = nullptr;
  initialized_ = false;
}

void Ui4VkRenderer::begin_frame(uint64_t frame_index) {
  if (!initialized_) return;
  rtt_.drain_retired(static_cast<uint32_t>(frame_index % kFrameSlots));
  backdrop_blur_.begin_frame(frame_index);
  std::vector<uint32_t> reclaimed;
  pool_core_.begin_frame(frame_index, &reclaimed);
  for (uint32_t s : reclaimed) {
    if (s == 0u || s >= gpu_textures_.size()) continue;
    auto& gt = gpu_textures_[s];
    if (gt.view) vkDestroyImageView(device_, gt.view, nullptr);
    if (gt.image) vmaDestroyImage(allocator_, gt.image, gt.alloc);
    gt.view = VK_NULL_HANDLE;
    gt.image = VK_NULL_HANDLE;
    gt.alloc = nullptr;
    update_slot_descriptor(s);
    for (auto& cd : combo_descs_) {
      if (cd.slots[0] == s || cd.slots[1] == s || cd.slots[2] == s) {
        cd.slots[0] = cd.slots[1] = cd.slots[2] = UINT32_MAX;
      }
    }
  }
  while (!retired_bufs_.empty() && retired_bufs_.front().retire_frame <= frame_index) {
    destroy_buffer(retired_bufs_.front().buf);
    retired_bufs_.pop_front();
  }
  while (!retired_texs_.empty() && retired_texs_.front().retire_frame <= frame_index) {
    auto& rt = retired_texs_.front();
    if (rt.view) vkDestroyImageView(device_, rt.view, nullptr);
    if (rt.image) vmaDestroyImage(allocator_, rt.image, rt.alloc);
    retired_texs_.pop_front();
  }
}

void Ui4VkRenderer::update_slot_descriptor(uint32_t slot) {
  if (slot >= gpu_textures_.size()) return;
  const VkImageView view = gpu_textures_[slot].view ? gpu_textures_[slot].view : gpu_textures_[0].view;
  const VkImageView white = gpu_textures_[0].view;
  VkDescriptorImageInfo infos[3] = {
      {sampler_, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {sampler_, white, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {sampler_, white, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
  };
  VkWriteDescriptorSet writes[3]{};
  for (uint32_t b = 0; b < 3u; ++b) {
    writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[b].dstSet = gpu_textures_[slot].desc_set;
    writes[b].dstBinding = b;
    writes[b].descriptorCount = 1u;
    writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[b].pImageInfo = &infos[b];
  }
  vkUpdateDescriptorSets(device_, 3u, writes, 0u, nullptr);
}

bool Ui4VkRenderer::upload_image_immediate(uint32_t width, uint32_t height, std::span<const uint8_t> rgba,
                                           VkImage& out_img, VkImageView& out_view, VmaAllocation_T*& out_alloc) {
  const size_t bytes = size_t(width) * size_t(height) * 4u;
  if (width == 0u || height == 0u || rgba.size() < bytes) return false;

  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = bytes;
  bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo baci{};
  baci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
  baci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VkBuffer stage = VK_NULL_HANDLE;
  VmaAllocation stage_alloc = nullptr;
  VmaAllocationInfo stage_info{};
  if (vmaCreateBuffer(allocator_, &bci, &baci, &stage, &stage_alloc, &stage_info) != VK_SUCCESS) return false;
  std::memcpy(stage_info.pMappedData, rgba.data(), bytes);

  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = VK_FORMAT_R8G8B8A8_UNORM;
  ici.extent = {width, height, 1u};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  VmaAllocationCreateInfo iaci{};
  iaci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(allocator_, &ici, &iaci, &out_img, &out_alloc, nullptr) != VK_SUCCESS) {
    vmaDestroyBuffer(allocator_, stage, stage_alloc);
    return false;
  }

  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cbai.commandPool = upload_pool_;
  cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cbai.commandBufferCount = 1u;
  vkAllocateCommandBuffers(device_, &cbai, &cmd);
  VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(cmd, &cbi);
  image_barrier(cmd, out_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.imageExtent = {width, height, 1u};
  vkCmdCopyBufferToImage(cmd, stage, out_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &reg);
  image_barrier(cmd, out_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  vkEndCommandBuffer(cmd);

  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence fence = VK_NULL_HANDLE;
  vkCreateFence(device_, &fci, nullptr, &fence);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  {
    std::mutex fallback_mu;
    ScopedQueueLock qlock(renderer_key_, /*is_transfer=*/false, queue_mutex_ ? *queue_mutex_ : fallback_mu);
    vkQueueSubmit(queue_, 1u, &si, fence);
  }
  vkWaitForFences(device_, 1u, &fence, VK_TRUE, UINT64_MAX);
  vkDestroyFence(device_, fence, nullptr);
  vkFreeCommandBuffers(device_, upload_pool_, 1u, &cmd);
  vmaDestroyBuffer(allocator_, stage, stage_alloc);

  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = out_img;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = VK_FORMAT_R8G8B8A8_UNORM;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(device_, &vci, nullptr, &out_view) != VK_SUCCESS) {
    vmaDestroyImage(allocator_, out_img, out_alloc);
    out_img = VK_NULL_HANDLE;
    out_alloc = nullptr;
    return false;
  }
  return true;
}

bool Ui4VkRenderer::stage_image_upload_inband(uint32_t width, uint32_t height, std::span<const uint8_t> rgba,
                                              VkImage& out_img, VkImageView& out_view, VmaAllocation_T*& out_alloc) {
  const size_t bytes = size_t(width) * size_t(height) * 4u;
  if (width == 0u || height == 0u || rgba.size() < bytes) return false;
  VkBufferCreateInfo sbci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  sbci.size = bytes;
  sbci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo saci{};
  saci.usage = VMA_MEMORY_USAGE_AUTO;
  saci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  GpuBuffer stage{};
  VmaAllocationInfo sinfo{};
  if (vmaCreateBuffer(allocator_, &sbci, &saci, &stage.buffer, &stage.alloc, &sinfo) != VK_SUCCESS) return false;
  stage.mapped = sinfo.pMappedData;
  stage.capacity = bytes;
  std::memcpy(stage.mapped, rgba.data(), bytes);
  vmaFlushAllocation(allocator_, stage.alloc, 0u, bytes);

  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = VK_FORMAT_R8G8B8A8_UNORM;
  ici.extent = {width, height, 1u};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VmaAllocationCreateInfo iaci{};
  iaci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(allocator_, &ici, &iaci, &out_img, &out_alloc, nullptr) != VK_SUCCESS) {
    destroy_buffer(stage);
    return false;
  }
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = out_img;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = VK_FORMAT_R8G8B8A8_UNORM;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(device_, &vci, nullptr, &out_view) != VK_SUCCESS) {
    vmaDestroyImage(allocator_, out_img, out_alloc);
    out_img = VK_NULL_HANDLE;
    out_alloc = nullptr;
    destroy_buffer(stage);
    return false;
  }
  pending_uploads_.push_back({stage, out_img, width, height});
  return true;
}

void Ui4VkRenderer::flush_pending_uploads(VkCommandBuffer cmd, uint64_t frame_index) {
  if (pending_uploads_.empty()) return;
  for (auto& pu : pending_uploads_) {
    image_barrier(cmd, pu.dst_image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                  VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy reg{};
    reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
    reg.imageExtent = {pu.width, pu.height, 1u};
    vkCmdCopyBufferToImage(cmd, pu.staging.buffer, pu.dst_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &reg);
    image_barrier(cmd, pu.dst_image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                  VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    retired_bufs_.push_back({pu.staging, frame_index + kFrameSlots});
  }
  pending_uploads_.clear();
}

uint32_t Ui4VkRenderer::upload_texture(std::string_view key, uint32_t width, uint32_t height,
                                       std::span<const uint8_t> rgba, uint64_t frame_index) {
  if (!initialized_) return 0u;
  bool newly_alloc = false;
  const uint32_t slot = pool_core_.allocate(key, width, height, frame_index, &newly_alloc);
  if (slot == 0u || !newly_alloc) return slot;

  auto& gt = gpu_textures_[slot];
  if (gt.image) {
    retired_texs_.push_back({gt.image, gt.view, gt.alloc, frame_index + Ui4TexturePoolCore::kRetireFrames});
    gt.image = VK_NULL_HANDLE;
    gt.view = VK_NULL_HANDLE;
    gt.alloc = nullptr;
  }
  if (!stage_image_upload_inband(width, height, rgba, gt.image, gt.view, gt.alloc)) {
    pool_core_.release(key, frame_index);
    return 0u;
  }
  update_slot_descriptor(slot);
  return slot;
}

void Ui4VkRenderer::release_texture(std::string_view key, uint64_t frame_index) {
  pool_core_.release(key, frame_index);
}

bool Ui4VkRenderer::ensure_stencil_attachment(uint32_t width, uint32_t height, uint64_t frame_index) {
  if (stencil_format_ == VK_FORMAT_UNDEFINED) return true;
  if (stencil_image_ && stencil_w_ == width && stencil_h_ == height) return true;
  if (stencil_image_) {
    retired_texs_.push_back({stencil_image_, stencil_view_, stencil_alloc_, frame_index + kFrameSlots});
    stencil_image_ = VK_NULL_HANDLE;
    stencil_view_ = VK_NULL_HANDLE;
    stencil_alloc_ = nullptr;
  }
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D;
  ci.format = stencil_format_;
  ci.extent = {width, height, 1u};
  ci.mipLevels = 1u;
  ci.arrayLayers = 1u;
  ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.tiling = VK_IMAGE_TILING_OPTIMAL;
  ci.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(allocator_, &ci, &aci, &stencil_image_, &stencil_alloc_, nullptr) != VK_SUCCESS) return false;

  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = stencil_image_;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = stencil_format_;
  vci.subresourceRange = {VK_IMAGE_ASPECT_STENCIL_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(device_, &vci, nullptr, &stencil_view_) != VK_SUCCESS) {
    vmaDestroyImage(allocator_, stencil_image_, stencil_alloc_);
    stencil_image_ = VK_NULL_HANDLE;
    stencil_alloc_ = nullptr;
    return false;
  }
  stencil_w_ = width;
  stencil_h_ = height;
  stencil_layout_ = VK_IMAGE_LAYOUT_UNDEFINED;
  return true;
}

bool Ui4VkRenderer::append_frame_geometry(uint32_t slot, uint64_t frame_index, const CompiledUi4Frame& frame,
                                          VkDeviceSize& out_vb_off, VkDeviceSize& out_ib_off) {
  if (slot_frame_idx_[slot] != frame_index) {
    slot_frame_idx_[slot] = frame_index;
    vb_used_[slot] = 0u;
    ib_used_[slot] = 0u;
  }
  const size_t vb_bytes = frame.vertices.size() * sizeof(shift::ui::v4::Ui4Vertex);
  const size_t ib_bytes = frame.indices.size() * sizeof(uint16_t);
  auto alloc_region = [&](GpuBuffer& buf, size_t& used, size_t need, VkBufferUsageFlags usage,
                          VkDeviceSize& out_off) -> bool {
    const size_t aligned_used = (used + 15u) & ~size_t(15u);
    if (buf.buffer && aligned_used + need <= buf.capacity) {
      out_off = static_cast<VkDeviceSize>(aligned_used);
      used = aligned_used + need;
      return true;
    }
    if (buf.buffer) {
      retired_bufs_.push_back({buf, frame_index + kFrameSlots});
      buf = GpuBuffer{};
    }
    const size_t alloc_sz = std::max<size_t>(need * 2u, std::max<size_t>(buf.capacity * 2u, 131072u));
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = alloc_sz;
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    if (vmaCreateBuffer(allocator_, &bci, &aci, &buf.buffer, &buf.alloc, &info) != VK_SUCCESS) return false;
    buf.mapped = info.pMappedData;
    buf.capacity = alloc_sz;
    out_off = 0u;
    used = need;
    return true;
  };
  if (!alloc_region(vbs_[slot], vb_used_[slot], vb_bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, out_vb_off)) return false;
  if (!alloc_region(ibs_[slot], ib_used_[slot], ib_bytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, out_ib_off)) return false;
  std::memcpy(static_cast<uint8_t*>(vbs_[slot].mapped) + out_vb_off, frame.vertices.data(), vb_bytes);
  std::memcpy(static_cast<uint8_t*>(ibs_[slot].mapped) + out_ib_off, frame.indices.data(), ib_bytes);
  return true;
}

VkDescriptorSet Ui4VkRenderer::resolve_batch_descriptor(const std::array<uint32_t, 3>& slots, uint64_t frame_index) {
  const uint32_t s0 = (slots[0] < gpu_textures_.size()) ? slots[0] : 0u;
  const uint32_t s1 = (slots[1] < gpu_textures_.size()) ? slots[1] : 0u;
  const uint32_t s2 = (slots[2] < gpu_textures_.size()) ? slots[2] : 0u;
  if (s1 == 0u && s2 == 0u) return gpu_textures_[s0].desc_set;
  ComboDesc* victim = nullptr;
  for (auto& cd : combo_descs_) {
    if (cd.slots[0] == s0 && cd.slots[1] == s1 && cd.slots[2] == s2) {
      cd.last_use = frame_index;
      return cd.set;
    }
    if (!victim || cd.last_use < victim->last_use) victim = &cd;
  }
  if (!victim) return gpu_textures_[s0].desc_set;
  victim->slots[0] = s0;
  victim->slots[1] = s1;
  victim->slots[2] = s2;
  victim->last_use = frame_index;
  auto view_of = [&](uint32_t s) -> VkImageView {
    return gpu_textures_[s].view ? gpu_textures_[s].view : gpu_textures_[0].view;
  };
  VkDescriptorImageInfo infos[3] = {
      {sampler_, view_of(s0), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {sampler_, view_of(s1), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {sampler_, view_of(s2), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
  };
  VkWriteDescriptorSet writes[3]{};
  for (uint32_t b = 0; b < 3u; ++b) {
    writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[b].dstSet = victim->set;
    writes[b].dstBinding = b;
    writes[b].descriptorCount = 1u;
    writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[b].pImageInfo = &infos[b];
  }
  vkUpdateDescriptorSets(device_, 3u, writes, 0u, nullptr);
  return victim->set;
}

void Ui4VkRenderer::record_batches_in_pass(VkCommandBuffer cmd, uint32_t frame_slot, uint32_t width, uint32_t height,
                                           uint64_t frame_index, const CompiledUi4Frame& frame, VkDeviceSize vb_off,
                                           VkDeviceSize ib_off, size_t start_batch, size_t end_batch,
                                           bool skip_rtt_blocks) {
  VkViewport vp{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdBindVertexBuffers(cmd, 0u, 1u, &vbs_[frame_slot].buffer, &vb_off);
  vkCmdBindIndexBuffer(cmd, ibs_[frame_slot].buffer, ib_off, VK_INDEX_TYPE_UINT16);

  VkPipeline bound_pipe = VK_NULL_HANDLE;
  VkDescriptorSet bound_ds = VK_NULL_HANDLE;
  uint32_t rtt_depth = 0u;
  const size_t limit = std::min(end_batch, frame.batches.size());
  for (size_t bi = start_batch; bi < limit; ++bi) {
    const auto& b = frame.batches[bi];
    if (b.pass_kind == Ui4BatchPassKind::kRttBegin) {
      ++rtt_depth;
      continue;
    }
    if (b.pass_kind == Ui4BatchPassKind::kRttEnd) {
      if (rtt_depth > 0u) --rtt_depth;
      continue;
    }
    if (skip_rtt_blocks && rtt_depth > 0u) continue;
    if (b.index_count == 0u || b.scissor.width == 0u || b.scissor.height == 0u) continue;

    VkPipeline want = VK_NULL_HANDLE;
    if (b.pass_kind == Ui4BatchPassKind::kStencilPush) {
      want = stencil_push_pipe_;
    } else if (b.pass_kind == Ui4BatchPassKind::kStencilPop) {
      want = stencil_pop_pipe_;
    } else {
      const size_t idx = std::min<size_t>(static_cast<size_t>(b.blend_mode), kBlendPipelineCount - 1u);
      want = b.stencil_test ? blend_stencil_pipes_[idx] : blend_pipes_[idx];
    }
    if (want != bound_pipe) {
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, want);
      bound_pipe = want;
    }

    const VkDescriptorSet ds = resolve_batch_descriptor(b.texture_slots, frame_index);
    if (ds != bound_ds) {
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe_layout_, 0u, 1u, &ds, 0u, nullptr);
      bound_ds = ds;
    }

    VkRect2D sc{{b.scissor.x, b.scissor.y}, {b.scissor.width, b.scissor.height}};
    vkCmdSetScissor(cmd, 0u, 1u, &sc);
    vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, b.stencil_ref);
    vkCmdPushConstants(cmd, pipe_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u,
                       sizeof(Ui4PushConstants), &b.push);
    vkCmdDrawIndexed(cmd, b.index_count, 1u, b.first_index, static_cast<int32_t>(b.first_vertex), 0u);
  }
}

bool Ui4VkRenderer::record_pass(VkCommandBuffer cmd, VkImage color_image, VkImageView color_view,
                                VkImageLayout& color_layout, VkPipelineStageFlags2& last_stage,
                                VkAccessFlags2& last_access, uint32_t width, uint32_t height, uint64_t frame_index,
                                const CompiledUi4Frame& frame, bool clear_color) {
  if (!initialized_ || frame.vertices.empty() || frame.indices.empty() || frame.batches.empty()) return false;
  if (!ensure_stencil_attachment(width, height, frame_index)) return false;
  flush_pending_uploads(cmd, frame_index);

  const uint32_t fslot = static_cast<uint32_t>(frame_index % kFrameSlots);
  VkDeviceSize vb_off = 0u, ib_off = 0u;
  if (!append_frame_geometry(fslot, frame_index, frame, vb_off, ib_off)) return false;

  // Pre-execute any nested kRttBegin..kRttEnd spans into pooled offscreen RTT targets before main dynamic rendering.
  if (frame.rtt_pass_count > 0u) {
    for (size_t i = 0; i < frame.batches.size(); ++i) {
      if (frame.batches[i].pass_kind != Ui4BatchPassKind::kRttBegin) continue;
      size_t end = i + 1u;
      uint32_t depth = 1u;
      while (end < frame.batches.size() && depth > 0u) {
        if (frame.batches[end].pass_kind == Ui4BatchPassKind::kRttBegin)
          ++depth;
        else if (frame.batches[end].pass_kind == Ui4BatchPassKind::kRttEnd)
          --depth;
        if (depth > 0u) ++end;
      }
      const uint32_t rw = frame.batches[i].scissor.width > 0u ? frame.batches[i].scissor.width : width;
      const uint32_t rh = frame.batches[i].scissor.height > 0u ? frame.batches[i].scissor.height : height;
      if (Ui4RttTarget* rtt_t = rtt_.acquire(frame.batches[i].rtt_group_id, rw, rh, nullptr, fslot)) {
        rtt_.begin_target(cmd, *rtt_t, /*clear_color=*/true);
        record_batches_in_pass(cmd, fslot, rw, rh, frame_index, frame, vb_off, ib_off, i + 1u, end, false);
        rtt_.end_target(cmd, *rtt_t);
      }
      i = end;
    }
  }

  image_barrier(cmd, color_image, VK_IMAGE_ASPECT_COLOR_BIT, color_layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                last_stage, last_access, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  color_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

  if (stencil_image_) {
    const VkImageLayout target_sl = (stencil_format_ == VK_FORMAT_S8_UINT)
                                        ? VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL
                                        : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const bool first_use = (stencil_layout_ == VK_IMAGE_LAYOUT_UNDEFINED);
    image_barrier(cmd, stencil_image_, stencil_aspect_mask(stencil_format_), stencil_layout_, target_sl,
                  first_use
                      ? VK_PIPELINE_STAGE_2_NONE
                      : (VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT),
                  first_use ? VK_ACCESS_2_NONE : VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    stencil_layout_ = target_sl;
  }

  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = color_view;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = clear_color ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  color.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};

  VkRenderingAttachmentInfo stencil{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  stencil.imageView = stencil_view_;
  stencil.imageLayout = stencil_layout_;
  stencil.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  stencil.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  stencil.clearValue.depthStencil = {1.0f, 0u};

  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {width, height}};
  ri.layerCount = 1u;
  ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &color;
  if (stencil_view_) ri.pStencilAttachment = &stencil;

  vkCmdBeginRendering(cmd, &ri);
  record_batches_in_pass(cmd, fslot, width, height, frame_index, frame, vb_off, ib_off, 0u, frame.batches.size(), true);
  vkCmdEndRendering(cmd);

  last_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  last_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  return true;
}

Ui4RttTarget* Ui4VkRenderer::record_rtt_pass(VkCommandBuffer cmd, uint32_t group_id, uint32_t width, uint32_t height,
                                             uint64_t frame_index, const CompiledUi4Frame& frame, std::string* error) {
  if (!initialized_ || frame.vertices.empty() || frame.indices.empty()) return nullptr;
  flush_pending_uploads(cmd, frame_index);
  const uint32_t fslot = static_cast<uint32_t>(frame_index % kFrameSlots);
  Ui4RttTarget* target = rtt_.acquire(group_id, width, height, error, fslot);
  if (!target) return nullptr;

  VkDeviceSize vb_off = 0u, ib_off = 0u;
  if (!append_frame_geometry(fslot, frame_index, frame, vb_off, ib_off)) return nullptr;

  rtt_.begin_target(cmd, *target, /*clear_color=*/true);
  record_batches_in_pass(cmd, fslot, width, height, frame_index, frame, vb_off, ib_off, 0u, frame.batches.size(),
                         false);
  rtt_.end_target(cmd, *target);
  return target;
}

bool Ui4VkRenderer::record_backdrop_blur(VkCommandBuffer cmd, VkImage color_image, VkImageView color_view,
                                         VkFormat color_format, VkImageLayout& color_layout,
                                         VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access, uint32_t width,
                                         uint32_t height, uint64_t frame_index, const Ui4BackdropBlurRequest& req) {
  if (!initialized_ || !backdrop_blur_.is_initialized()) return false;
  return backdrop_blur_.record(cmd, color_image, color_view, color_format, color_layout, last_stage, last_access, width,
                               height, frame_index, req);
}

}  // namespace carview
