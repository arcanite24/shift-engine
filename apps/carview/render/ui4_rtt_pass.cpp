#include "render/ui4_rtt_pass.h"

#include "renderer_internal.h"

namespace carview {
namespace {

VkImageAspectFlags stencil_aspect_of(VkFormat fmt) {
  if (fmt == VK_FORMAT_S8_UINT) return VK_IMAGE_ASPECT_STENCIL_BIT;
  if (fmt == VK_FORMAT_D24_UNORM_S8_UINT || fmt == VK_FORMAT_D32_SFLOAT_S8_UINT) {
    return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
  }
  return VK_IMAGE_ASPECT_STENCIL_BIT;
}

bool alloc_image(VkDevice device, VmaAllocator allocator, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage,
                 VkImageAspectFlags view_aspect, VkImage& img, VkImageView& view, VmaAllocation& alloc) {
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType = VK_IMAGE_TYPE_2D;
  ci.format = fmt;
  ci.extent = {w, h, 1u};
  ci.mipLevels = 1u;
  ci.arrayLayers = 1u;
  ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.tiling = VK_IMAGE_TILING_OPTIMAL;
  ci.usage = usage;
  ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(allocator, &ci, &aci, &img, &alloc, nullptr) != VK_SUCCESS) return false;

  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = img;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = fmt;
  vci.subresourceRange = {view_aspect, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(device, &vci, nullptr, &view) != VK_SUCCESS) {
    vmaDestroyImage(allocator, img, alloc);
    img = VK_NULL_HANDLE;
    alloc = nullptr;
    return false;
  }
  return true;
}

}  // namespace

Ui4RttPass::~Ui4RttPass() {
  shutdown();
}

void Ui4RttPass::init(VkDevice device, VmaAllocator_T* allocator, VkFormat stencil_format) {
  shutdown();
  device_ = device;
  allocator_ = allocator;
  stencil_format_ = stencil_format;
}

void Ui4RttPass::destroy_target(Ui4RttTarget& t) {
  if (device_ && t.color_view) vkDestroyImageView(device_, t.color_view, nullptr);
  if (allocator_ && t.color_image) vmaDestroyImage(allocator_, t.color_image, t.color_alloc);
  if (device_ && t.stencil_view) vkDestroyImageView(device_, t.stencil_view, nullptr);
  if (allocator_ && t.stencil_image) vmaDestroyImage(allocator_, t.stencil_image, t.stencil_alloc);
  t.color_view = VK_NULL_HANDLE;
  t.color_image = VK_NULL_HANDLE;
  t.color_alloc = nullptr;
  t.stencil_view = VK_NULL_HANDLE;
  t.stencil_image = VK_NULL_HANDLE;
  t.stencil_alloc = nullptr;
  t.color_layout = VK_IMAGE_LAYOUT_UNDEFINED;
  t.stencil_layout = VK_IMAGE_LAYOUT_UNDEFINED;
}

void Ui4RttPass::drain_retired(uint32_t slot) {
  auto& q = retired_[slot % kRetireSlots];
  for (auto& t : q) destroy_target(t);
  q.clear();
}

void Ui4RttPass::shutdown() {
  for (auto& t : targets_) destroy_target(t);
  targets_.clear();
  for (auto& q : retired_) {
    for (auto& t : q) destroy_target(t);
    q.clear();
  }
  device_ = VK_NULL_HANDLE;
  allocator_ = nullptr;
}

const Ui4RttTarget* Ui4RttPass::find(uint32_t group_id) const {
  for (const auto& t : targets_) {
    if (t.group_id == group_id) return &t;
  }
  return nullptr;
}

Ui4RttTarget* Ui4RttPass::acquire(uint32_t group_id, uint32_t width, uint32_t height, std::string* error,
                                  uint32_t retire_slot) {
  if (!device_ || !allocator_ || width == 0u || height == 0u) {
    if (error) *error = "Ui4RttPass not initialized or zero extent";
    return nullptr;
  }
  for (auto& t : targets_) {
    if (t.group_id == group_id) {
      if (t.width == width && t.height == height && t.color_image != VK_NULL_HANDLE) return &t;
      if (t.color_image || t.color_view || t.stencil_image || t.stencil_view) {
        retired_[retire_slot % kRetireSlots].push_back(t);
        t.color_image = VK_NULL_HANDLE;
        t.color_view = VK_NULL_HANDLE;
        t.color_alloc = nullptr;
        t.color_layout = VK_IMAGE_LAYOUT_UNDEFINED;
        t.stencil_image = VK_NULL_HANDLE;
        t.stencil_view = VK_NULL_HANDLE;
        t.stencil_alloc = nullptr;
        t.stencil_layout = VK_IMAGE_LAYOUT_UNDEFINED;
      }
      t.width = width;
      t.height = height;
      t.color_format = VK_FORMAT_R8G8B8A8_UNORM;
      t.stencil_format = stencil_format_;
      const VkImageUsageFlags cusage =
          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
      if (!alloc_image(device_, allocator_, width, height, t.color_format, cusage, VK_IMAGE_ASPECT_COLOR_BIT,
                       t.color_image, t.color_view, t.color_alloc)) {
        if (error) *error = "Ui4RttPass failed to resize color image";
        return nullptr;
      }
      if (stencil_format_ != VK_FORMAT_UNDEFINED) {
        if (!alloc_image(device_, allocator_, width, height, stencil_format_,
                         VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_STENCIL_BIT, t.stencil_image,
                         t.stencil_view, t.stencil_alloc)) {
          destroy_target(t);
          if (error) *error = "Ui4RttPass failed to resize stencil image";
          return nullptr;
        }
      }
      return &t;
    }
  }

  Ui4RttTarget t{};
  t.group_id = group_id;
  t.width = width;
  t.height = height;
  t.color_format = VK_FORMAT_R8G8B8A8_UNORM;
  t.stencil_format = stencil_format_;
  const VkImageUsageFlags cusage =
      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  if (!alloc_image(device_, allocator_, width, height, t.color_format, cusage, VK_IMAGE_ASPECT_COLOR_BIT, t.color_image,
                   t.color_view, t.color_alloc)) {
    if (error) *error = "Ui4RttPass failed to allocate color image";
    return nullptr;
  }
  if (stencil_format_ != VK_FORMAT_UNDEFINED) {
    if (!alloc_image(device_, allocator_, width, height, stencil_format_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                     VK_IMAGE_ASPECT_STENCIL_BIT, t.stencil_image, t.stencil_view, t.stencil_alloc)) {
      destroy_target(t);
      if (error) *error = "Ui4RttPass failed to allocate stencil image";
      return nullptr;
    }
  }
  targets_.push_back(t);
  return &targets_.back();
}

void Ui4RttPass::begin_target(VkCommandBuffer cmd, Ui4RttTarget& target, bool clear_color) {
  const VkPipelineStageFlags2 src_stage = (target.color_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
                                              ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
                                              : VK_PIPELINE_STAGE_2_NONE;
  const VkAccessFlags2 src_access = (target.color_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
                                        ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT
                                        : VK_ACCESS_2_NONE;
  image_barrier(cmd, target.color_image, VK_IMAGE_ASPECT_COLOR_BIT, target.color_layout,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, src_stage, src_access,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
  target.color_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

  if (target.stencil_image != VK_NULL_HANDLE) {
    const VkImageAspectFlags s_aspect = stencil_aspect_of(target.stencil_format);
    const VkImageLayout s_target_layout = (target.stencil_format == VK_FORMAT_S8_UINT)
                                              ? VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL
                                              : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const bool first_use = (target.stencil_layout == VK_IMAGE_LAYOUT_UNDEFINED);
    image_barrier(cmd, target.stencil_image, s_aspect, target.stencil_layout, s_target_layout,
                  first_use
                      ? VK_PIPELINE_STAGE_2_NONE
                      : (VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT),
                  first_use ? VK_ACCESS_2_NONE : VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    target.stencil_layout = s_target_layout;
  }

  VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  color.imageView = target.color_view;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = clear_color ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  color.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};

  VkRenderingAttachmentInfo stencil{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  stencil.imageView = target.stencil_view;
  stencil.imageLayout = target.stencil_layout;
  stencil.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  stencil.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  stencil.clearValue.depthStencil = {1.0f, 0u};

  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {target.width, target.height}};
  ri.layerCount = 1u;
  ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &color;
  if (target.stencil_view != VK_NULL_HANDLE) ri.pStencilAttachment = &stencil;
  vkCmdBeginRendering(cmd, &ri);
}

void Ui4RttPass::end_target(VkCommandBuffer cmd, Ui4RttTarget& target) {
  vkCmdEndRendering(cmd);
  image_barrier(cmd, target.color_image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
  target.color_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}

}  // namespace carview
