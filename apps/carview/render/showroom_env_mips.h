// Helper for dynamic environment cubemap raw-mip generation (split across frames on Android TBDR).
#pragma once

#include <volk.h>

#include <algorithm>
#include <cstdint>

namespace carview::env_mips {

inline void build_raw_cube_face_mips(VkCommandBuffer cmd, VkImage dyn_env_image, VkImage raw_cube_image,
                                     uint32_t env_sz, uint32_t env_mips, uint32_t face, bool from_color_attachment) {
  VkImageMemoryBarrier2 cp_pre[2]{};
  cp_pre[0] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  cp_pre[0].srcStageMask =
      from_color_attachment ? VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  cp_pre[0].srcAccessMask =
      from_color_attachment ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  cp_pre[0].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  cp_pre[0].dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  cp_pre[0].oldLayout =
      from_color_attachment ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  cp_pre[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  cp_pre[0].srcQueueFamilyIndex = cp_pre[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  cp_pre[0].image = dyn_env_image;
  cp_pre[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, face, 1u};

  cp_pre[1] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  cp_pre[1].srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  cp_pre[1].srcAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  cp_pre[1].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  cp_pre[1].dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  cp_pre[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  cp_pre[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  cp_pre[1].srcQueueFamilyIndex = cp_pre[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  cp_pre[1].image = raw_cube_image;
  cp_pre[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, face, 1u};

  VkDependencyInfo cp_dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  cp_dep.imageMemoryBarrierCount = 2;
  cp_dep.pImageMemoryBarriers = cp_pre;
  vkCmdPipelineBarrier2(cmd, &cp_dep);

  VkImageCopy ic{};
  ic.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, face, 1u};
  ic.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, face, 1u};
  ic.extent = {env_sz, env_sz, 1u};
  vkCmdCopyImage(cmd, dyn_env_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, raw_cube_image,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ic);

  VkImageMemoryBarrier2 back{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  back.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
  back.srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  back.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  back.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  back.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  back.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  back.srcQueueFamilyIndex = back.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  back.image = dyn_env_image;
  back.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, face, 1u};
  VkDependencyInfo bdep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  bdep.imageMemoryBarrierCount = 1;
  bdep.pImageMemoryBarriers = &back;
  vkCmdPipelineBarrier2(cmd, &bdep);

  uint32_t src_w = env_sz;
  for (uint32_t m = 1; m < env_mips; ++m) {
    const uint32_t dst_w = std::max(1u, src_w / 2u);
    VkImageMemoryBarrier2 mb[2]{};
    mb[0] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    mb[0].srcStageMask = (m == 1u) ? VK_PIPELINE_STAGE_2_COPY_BIT : VK_PIPELINE_STAGE_2_BLIT_BIT;
    mb[0].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb[0].dstStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
    mb[0].dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    mb[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    mb[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    mb[0].srcQueueFamilyIndex = mb[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    mb[0].image = raw_cube_image;
    mb[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1u, 1u, face, 1u};

    mb[1] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    mb[1].srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    mb[1].srcAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    mb[1].dstStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
    mb[1].dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    mb[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    mb[1].srcQueueFamilyIndex = mb[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    mb[1].image = raw_cube_image;
    mb[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, m, 1u, face, 1u};

    VkDependencyInfo mdep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    mdep.imageMemoryBarrierCount = 2;
    mdep.pImageMemoryBarriers = mb;
    vkCmdPipelineBarrier2(cmd, &mdep);

    VkImageBlit blit{};
    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1u, face, 1u};
    blit.srcOffsets[1] = {int32_t(src_w), int32_t(src_w), 1};
    blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, face, 1u};
    blit.dstOffsets[1] = {int32_t(dst_w), int32_t(dst_w), 1};
    vkCmdBlitImage(cmd, raw_cube_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, raw_cube_image,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
    src_w = dst_w;
  }

  VkImageMemoryBarrier2 fin[2]{};
  fin[0] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  fin[0].srcStageMask = VK_PIPELINE_STAGE_2_BLIT_BIT;
  fin[0].srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  fin[0].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  fin[0].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  fin[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  fin[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  fin[0].srcQueueFamilyIndex = fin[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  fin[0].image = raw_cube_image;
  fin[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, env_mips - 1u, face, 1u};

  fin[1] = fin[0];
  fin[1].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  fin[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  fin[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, env_mips - 1u, 1u, face, 1u};

  VkDependencyInfo fdep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  fdep.imageMemoryBarrierCount = 2;
  fdep.pImageMemoryBarriers = fin;
  vkCmdPipelineBarrier2(cmd, &fdep);
}

}  // namespace carview::env_mips
