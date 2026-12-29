// Offscreen 1-sample HDR Vulkan pipelines for cockpit rearview mirrors and dynamic cubemaps.
#pragma once

#include <volk.h>

namespace carview {

struct MirrorExtraPipes {
  VkPipeline car_glass = VK_NULL_HANDLE;
  VkPipeline particle_alpha = VK_NULL_HANDLE;
  VkPipeline particle_add = VK_NULL_HANDLE;
  VkPipeline world_water = VK_NULL_HANDLE;
  VkPipeline world_dither = VK_NULL_HANDLE;
  VkPipeline world_alpha = VK_NULL_HANDLE;
};

MirrorExtraPipes create_mirror_extra_pipes(VkDevice device, VkPipelineCache cache, VkPipelineLayout car_layout,
                                           VkPipelineLayout particle_layout, VkPipelineLayout world_layout,
                                           VkFormat hdr_fmt, VkFormat depth_format, bool reverse_z);

void destroy_mirror_extra_pipes(VkDevice device, MirrorExtraPipes& pipes);

}  // namespace carview
