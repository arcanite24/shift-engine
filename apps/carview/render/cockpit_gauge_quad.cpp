// 3D in-cockpit DigitalGauge LCD quad uploader and renderer.
#include "render/cockpit_gauge_quad.h"

#include <cstring>

#include <vk_mem_alloc.h>

#include "car_model.h"

namespace carview {

CockpitGaugeQuad::CockpitGaugeQuad(Renderer& renderer) : r_(renderer) {
  motion_math::mat4_identity(view_proj_);
}

CockpitGaugeQuad::~CockpitGaugeQuad() {
  shutdown();
}

void CockpitGaugeQuad::set_frame_camera(const float view_proj[16], const std::array<float, 3>& eye) {
  std::memcpy(view_proj_, view_proj, sizeof(view_proj_));
  eye_ = eye;
}

void CockpitGaugeQuad::clear() {
  visible_ = false;
  dirty_ = false;
}

void CockpitGaugeQuad::destroy_image_and_staging() {
  if (!r_.device_) return;
  for (uint32_t i = 0; i < Renderer::kFramesInFlight; ++i) {
    if (staging_mapped_[i]) {
      vmaUnmapMemory(r_.allocator_, staging_[i].allocation);
      staging_mapped_[i] = nullptr;
    }
    r_.destroy_buffer(staging_[i]);
  }
  if (vb_mapped_) {
    vmaUnmapMemory(r_.allocator_, vb_.allocation);
    vb_mapped_ = nullptr;
  }
  r_.destroy_buffer(vb_);
  r_.destroy_buffer(ib_);
  r_.destroy_image(tex_);
  width_ = height_ = 0;
  tex_initialized_ = false;
}

void CockpitGaugeQuad::shutdown() {
  if (!r_.device_) return;
  if (tex_.image) r_.wait_idle();
  destroy_image_and_staging();
  if (sampler_) {
    vkDestroySampler(r_.device_, sampler_, nullptr);
    sampler_ = VK_NULL_HANDLE;
  }
  if (pool_) {
    vkDestroyDescriptorPool(r_.device_, pool_, nullptr);
    pool_ = VK_NULL_HANDLE;
  }
  dset_ = VK_NULL_HANDLE;
  visible_ = false;
  dirty_ = false;
}

bool CockpitGaugeQuad::ensure_resources(uint32_t w, uint32_t h) {
  if (!r_.device_ || !r_.set_layout_) return false;
  if (!sampler_) {
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = VK_FILTER_LINEAR;
    si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(r_.device_, &si, nullptr, &sampler_) != VK_SUCCESS) return false;
  }
  if (!pool_) {
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = 2;
    pci.poolSizeCount = 1;
    pci.pPoolSizes = &ps;
    if (vkCreateDescriptorPool(r_.device_, &pci, nullptr, &pool_) != VK_SUCCESS) return false;
  }
  if (tex_.image && width_ == w && height_ == h) return true;

  if (tex_.image) r_.wait_idle();
  destroy_image_and_staging();

  const VkDeviceSize vb_bytes = 4u * sizeof(Vertex);
  const VkDeviceSize ib_bytes = 6u * sizeof(uint32_t);
  const VkDeviceSize img_bytes = VkDeviceSize(w) * VkDeviceSize(h) * 4u;
  if (!r_.create_buffer(vb_bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, vb_) ||
      vmaMapMemory(r_.allocator_, vb_.allocation, &vb_mapped_) != VK_SUCCESS) {
    return false;
  }
  if (!r_.create_buffer(ib_bytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, ib_)) {
    return false;
  }
  void* im = nullptr;
  if (vmaMapMemory(r_.allocator_, ib_.allocation, &im) != VK_SUCCESS) return false;
  const uint32_t indices[6] = {0u, 1u, 2u, 0u, 2u, 3u};
  std::memcpy(im, indices, sizeof(indices));
  vmaUnmapMemory(r_.allocator_, ib_.allocation);

  for (uint32_t i = 0; i < Renderer::kFramesInFlight; ++i) {
    if (!r_.create_buffer(img_bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging_[i]) ||
        vmaMapMemory(r_.allocator_, staging_[i].allocation, &staging_mapped_[i]) != VK_SUCCESS) {
      return false;
    }
  }

  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = VK_FORMAT_R8G8B8A8_SRGB;
  ii.extent = {w, h, 1};
  ii.mipLevels = 1;
  ii.arrayLayers = 1;
  ii.samples = VK_SAMPLE_COUNT_1_BIT;
  ii.tiling = VK_IMAGE_TILING_OPTIMAL;
  ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  VmaAllocationCreateInfo ai{};
  ai.usage = VMA_MEMORY_USAGE_AUTO;
  if (vmaCreateImage(r_.allocator_, &ii, &ai, &tex_.image, &tex_.allocation, nullptr) != VK_SUCCESS) return false;

  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = tex_.image;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = VK_FORMAT_R8G8B8A8_SRGB;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (vkCreateImageView(r_.device_, &vi, nullptr, &tex_.view) != VK_SUCCESS) {
    r_.destroy_image(tex_);
    return false;
  }

  if (!dset_) {
    VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dsai.descriptorPool = pool_;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts = &r_.set_layout_;
    if (vkAllocateDescriptorSets(r_.device_, &dsai, &dset_) != VK_SUCCESS) return false;
  }
  VkDescriptorImageInfo di{sampler_, tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, dset_,   0,      0, 1,
                          VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &di,     nullptr, nullptr};
  vkUpdateDescriptorSets(r_.device_, 1, &wr, 0, nullptr);
  width_ = w;
  height_ = h;
  tex_initialized_ = false;
  return true;
}

bool CockpitGaugeQuad::update(const CockpitGaugeQuadPose& quad, std::span<const uint8_t> rgba, uint32_t w, uint32_t h) {
  if (w == 0 || h == 0 || rgba.size() < size_t(w) * size_t(h) * 4u) {
    clear();
    return true;
  }
  if (!ensure_resources(w, h)) {
    clear();
    return false;
  }

  const std::array<std::array<float, 3>, 4> pts = {quad.bl, quad.br, quad.tr, quad.tl};
  const std::array<std::array<float, 2>, 4> uvs = {{{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}}};
  Vertex verts[4]{};
  for (size_t i = 0; i < 4; ++i) {
    verts[i] = Vertex{{pts[i][0], pts[i][1], pts[i][2]},
                      {quad.normal[0], quad.normal[1], quad.normal[2]},
                      {uvs[i][0], uvs[i][1]},
                      1.0f,
                      float(MaterialKind::kTextured)};
  }
  std::memcpy(vb_mapped_, verts, sizeof(verts));

  const uint32_t slot = r_.frame_slot() % Renderer::kFramesInFlight;
  std::memcpy(staging_mapped_[slot], rgba.data(), size_t(w) * size_t(h) * 4u);
  staging_slot_ = slot;
  dirty_ = true;
  visible_ = true;
  return true;
}

void CockpitGaugeQuad::record_before(VkCommandBuffer cmd) {
  if (!dirty_ || !tex_.image || width_ == 0 || height_ == 0) return;
  const uint32_t slot = staging_slot_ % Renderer::kFramesInFlight;
  if (!staging_[slot].buffer) return;

  VkImageMemoryBarrier2 pre{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  pre.srcStageMask = tex_initialized_ ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_2_NONE;
  pre.srcAccessMask = tex_initialized_ ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE;
  pre.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  pre.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  pre.oldLayout = tex_initialized_ ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
  pre.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  pre.image = tex_.image;
  pre.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  dep.imageMemoryBarrierCount = 1;
  dep.pImageMemoryBarriers = &pre;
  vkCmdPipelineBarrier2(cmd, &dep);

  VkBufferImageCopy copy{};
  copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
  copy.imageExtent = {width_, height_, 1};
  vkCmdCopyBufferToImage(cmd, staging_[slot].buffer, tex_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

  VkImageMemoryBarrier2 post{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  post.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  post.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  post.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  post.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  post.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  post.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  post.image = tex_.image;
  post.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  dep.pImageMemoryBarriers = &post;
  vkCmdPipelineBarrier2(cmd, &dep);

  tex_initialized_ = true;
  dirty_ = false;
}

void CockpitGaugeQuad::record_draw(VkCommandBuffer cmd) {
  if (!visible_ || !tex_initialized_ || !dset_ || !r_.pipeline_ || !r_.pipeline_layout_) return;
  FrameConstants fc{};
  std::memcpy(fc.view_projection, view_proj_, sizeof(fc.view_projection));
  fc.eye[0] = eye_[0];
  fc.eye[1] = eye_[1];
  fc.eye[2] = eye_[2];
  fc.eye[3] = 1.0f;
  fc.light_direction[1] = 1.0f;
  fc.light_direction[3] = 1.0f;
  fc.paint[0] = fc.paint[1] = fc.paint[2] = fc.paint[3] = 1.0f;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r_.pipeline_);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r_.pipeline_layout_, 0, 1, &dset_, 0, nullptr);
  vkCmdPushConstants(cmd, r_.pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fc),
                     &fc);
  const VkDeviceSize zero = 0;
  vkCmdBindVertexBuffers(cmd, 0, 1, &vb_.buffer, &zero);
  vkCmdBindIndexBuffer(cmd, ib_.buffer, 0, VK_INDEX_TYPE_UINT32);
  vkCmdDrawIndexed(cmd, 6, 1, 0, 0, 0);
}

}  // namespace carview
