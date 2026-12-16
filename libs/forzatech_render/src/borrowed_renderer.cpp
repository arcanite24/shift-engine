#define VMA_IMPLEMENTATION
#include "borrowed_renderer.h"
#include "renderer_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>

namespace carview {
namespace {

VkFormat select_depth_format(VkPhysicalDevice phys) {
  VkFormatProperties fp{};
  vkGetPhysicalDeviceFormatProperties(phys, VK_FORMAT_D32_SFLOAT, &fp);
  if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) return VK_FORMAT_D32_SFLOAT;
  return VK_FORMAT_D24_UNORM_S8_UINT;
}

void populate_device_info(Renderer::DeviceInfo& info, const VkPhysicalDeviceProperties& props) {
  info.device_name = props.deviceName;
  info.vendor_id = props.vendorID;
  info.device_id = props.deviceID;
  info.api_version = props.apiVersion;
  info.driver_version = props.driverVersion;
  info.is_moltenvk = (props.vendorID == 0x106Bu) || (std::strstr(props.deviceName, "Apple") != nullptr);
  info.is_turnip = std::strstr(props.deviceName, "Turnip") != nullptr;
  info.has_timestamps = props.limits.timestampComputeAndGraphics == VK_TRUE;
  switch (props.deviceType) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
      info.device_type = "discrete";
      break;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
      info.device_type = "integrated";
      break;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:
      info.device_type = "cpu";
      break;
    default:
      info.device_type = "other";
      break;
  }
}

float read_lum_slot(const BorrowedVulkanBridge::LumReadbackState& lum, uint32_t slot) {
  if (!lum.ready || !lum.mapped[slot]) return lum.last_luminance;
  float val = 0.0f;
  if (lum.format_bpp == 4u) {
    uint16_t h = 0;
    std::memcpy(&h, lum.mapped[slot], sizeof(h));
    val = motion_math::half_to_float(h);
  } else {
    std::memcpy(&val, lum.mapped[slot], sizeof(val));
  }
  if (!std::isfinite(val) || val <= 1e-5f || val > 1000.0f) return lum.last_luminance;
  return val;
}

}  // namespace

void BorrowedVulkanBridge::init_lum_readback(Renderer& r, LumReadbackState& lum) {
  VkFormatProperties fp{};
  vkGetPhysicalDeviceFormatProperties(r.physical_, VK_FORMAT_R16G16_SFLOAT, &fp);
  const VkFormatFeatureFlags need =
      VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
  lum.format_bpp = ((fp.optimalTilingFeatures & need) == need) ? 4u : 8u;
  lum.ready = true;
  for (uint32_t i = 0; i < Renderer::kFramesInFlight; ++i) {
    if (!r.create_buffer(16u, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, lum.buf[i])) {
      lum.ready = false;
      return;
    }
    if (vmaMapMemory(r.allocator_, lum.buf[i].allocation, &lum.mapped[i]) != VK_SUCCESS) {
      lum.ready = false;
      return;
    }
    std::memset(lum.mapped[i], 0, 16u);
  }
}

void BorrowedVulkanBridge::apply_quality_preset(modern::GraphicsSettings& g, uint8_t preset, uint8_t rt_mode,
                                                uint32_t /*msaa*/) {
  g = modern::GraphicsSettings{};
  g.scale = 0;
  g.aa = modern::AaMode::kOff;
  g.frame_gen = modern::FrameGen::kOff;
  g.hdr = false;
  g.vrs = true;
  if (preset == SHIFT_RENDER_QUALITY_LOW) {
    g.ssao = modern::SsaoQuality::kOff;
    g.contact_shadows = modern::ContactShadows::kOff;
    g.ssr = modern::SsrQuality::kOff;
    g.volumetric_fog = modern::VolumetricFog::kOff;
    g.velocity_blur = modern::VelocityBlur::kOff;
  } else if (preset == SHIFT_RENDER_QUALITY_MEDIUM) {
    g.ssao = modern::SsaoQuality::kLow;
    g.contact_shadows = modern::ContactShadows::kOff;
    g.ssr = modern::SsrQuality::kOff;
    g.volumetric_fog = modern::VolumetricFog::kOff;
    g.velocity_blur = modern::VelocityBlur::kOff;
  } else if (preset == SHIFT_RENDER_QUALITY_HIGH) {
    g.ssao = modern::SsaoQuality::kHigh;
    g.contact_shadows = modern::ContactShadows::kLow;
    g.ssr = modern::SsrQuality::kHalf;
    g.volumetric_fog = modern::VolumetricFog::kQuarter;
    g.velocity_blur = modern::VelocityBlur::kOff;
  } else {
    g.ssao = modern::SsaoQuality::kHigh;
    g.contact_shadows = modern::ContactShadows::kHigh;
    g.ssr = modern::SsrQuality::kFull;
    g.volumetric_fog = modern::VolumetricFog::kHalf;
    g.velocity_blur = modern::VelocityBlur::kOff;
  }
  if (rt_mode == SHIFT_RENDER_RT_HYBRID) {
    g.rt_mode = rt::RtMode::kHybrid;
  } else if (rt_mode == SHIFT_RENDER_RT_PATHTRACE) {
    g.rt_mode = rt::RtMode::kPathTraced;
  } else {
    g.rt_mode = rt::RtMode::kOff;
  }
}

bool BorrowedVulkanBridge::init_borrowed(Renderer& r, const ShiftBorrowedVulkanDesc& desc, LumReadbackState& lum,
                                         std::string& error) {
  if (!desc.instance || !desc.physical_device || !desc.device || !desc.graphics_queue || !desc.get_instance_proc_addr) {
    error = "BorrowedVulkanDesc missing required Vulkan handle or vkGetInstanceProcAddr";
    return false;
  }
  r.render_thread_ = std::this_thread::get_id();
  volkInitializeCustom(reinterpret_cast<PFN_vkGetInstanceProcAddr>(desc.get_instance_proc_addr));
  r.instance_ = reinterpret_cast<VkInstance>(desc.instance);
  r.physical_ = reinterpret_cast<VkPhysicalDevice>(desc.physical_device);
  r.device_ = reinterpret_cast<VkDevice>(desc.device);
  volkLoadInstanceOnly(r.instance_);
  volkLoadDevice(r.device_);

  r.queue_family_ = desc.graphics_queue_family;
  r.queue_ = reinterpret_cast<VkQueue>(desc.graphics_queue);
  r.transfer_queue_ = reinterpret_cast<VkQueue>(desc.transfer_queue);

  if (desc.lock_queue || desc.unlock_queue) {
    BorrowedQueueHooks hooks{desc.queue_lock_user, desc.lock_queue, desc.unlock_queue};
    set_borrowed_queue_hooks(&r, &hooks);
  }

  VkPhysicalDeviceProperties props{};
  vkGetPhysicalDeviceProperties(r.physical_, &props);
  populate_device_info(r.device_info_, props);
  r.device_name_ = props.deviceName;
  r.device_vendor_id_ = props.vendorID;
  r.device_max_anisotropy_ = std::max(1.0f, props.limits.maxSamplerAnisotropy);
  r.device_sample_counts_ = props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts;
  r.depth_format_ = select_depth_format(r.physical_);
  vkGetPhysicalDeviceMemoryProperties(r.physical_, &r.memory_properties_);
  for (uint32_t i = 0; i < r.memory_properties_.memoryTypeCount; ++i) {
    if (r.memory_properties_.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT) {
      r.lazy_memory_supported_ = true;
    }
  }

  VkPhysicalDeviceDepthStencilResolveProperties ds_props{
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_STENCIL_RESOLVE_PROPERTIES};
  VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
  p2.pNext = &ds_props;
  vkGetPhysicalDeviceProperties2(r.physical_, &p2);
  r.depth_resolve_supported_ = (ds_props.supportedDepthResolveModes & VK_RESOLVE_MODE_SAMPLE_ZERO_BIT) != 0;

  VkFormatProperties b10_fp{};
  vkGetPhysicalDeviceFormatProperties(r.physical_, VK_FORMAT_B10G11R11_UFLOAT_PACK32, &b10_fp);
  const VkFormatFeatureFlags b10_need = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
                                        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
                                        VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
  r.b10g11r11_supported_ = (b10_fp.optimalTilingFeatures & b10_need) == b10_need;

  const uint32_t feat = desc.enabled_features;
  r.bc_compression_supported_ = (feat & SHIFT_VK_FEAT_BC_COMPRESSION) != 0u;
  r.depth_clamp_supported_ = (feat & SHIFT_VK_FEAT_DEPTH_CLAMP) != 0u;
  r.gpu_driven_ = (feat & SHIFT_VK_FEAT_GPU_DRIVEN) != 0u;
  r.draw_indirect_count_ = r.gpu_driven_ && ((feat & SHIFT_VK_FEAT_DRAW_INDIRECT_COUNT) != 0u);
  r.vrs_supported_ = (feat & SHIFT_VK_FEAT_VRS) != 0u;
  r.anisotropy_ = (feat & SHIFT_VK_FEAT_SAMPLER_ANISOTROPY)
                      ? std::clamp(desc.anisotropy > 0.0f ? desc.anisotropy : 8.0f, 1.0f, r.device_max_anisotropy_)
                      : 1.0f;

  r.options_ = Renderer::Options{};
  r.options_.msaa = modern::clamp_msaa(desc.msaa ? desc.msaa : 4u);
  r.options_.anisotropy = r.anisotropy_;
  r.options_.reverse_z = desc.reverse_z != 0u;
  r.options_.backface_cull = true;
  r.options_.frames_in_flight = Renderer::kFramesInFlight;
  r.options_.post.enabled = true;
  r.options_.post.bloom = true;
  r.options_.post.auto_exposure = true;
  r.options_.post.lut_enabled = true;
  r.options_.shadow.size = desc.shadow_size ? desc.shadow_size : 2048u;
  r.options_.shadow.cascades = (desc.shadow_cascades == 3u) ? 3u : 2u;
  r.options_.shadow.taps = 4u;
  r.options_.shadow.radius = 60.0f;
  if (desc.pipeline_cache_path && *desc.pipeline_cache_path) {
    r.options_.pipeline_cache_path = desc.pipeline_cache_path;
  }
  apply_quality_preset(r.options_.graphics, desc.quality_preset, desc.rt_mode, r.options_.msaa);
  r.graphics_ = modern::clamp_graphics(r.options_.graphics);
  r.frames_in_flight_ = Renderer::kFramesInFlight;
  r.samples_ = VK_SAMPLE_COUNT_1_BIT;
  for (uint32_t s : {4u, 2u}) {
    if (s <= r.options_.msaa && (r.device_sample_counts_ & s)) {
      r.samples_ = VkSampleCountFlagBits(s);
      break;
    }
  }
  r.color_format_ = VK_FORMAT_A2B10G10R10_UNORM_PACK32;

  VkPipelineCacheCreateInfo pci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
  (void)vkCreatePipelineCache(r.device_, &pci, nullptr, &r.pipeline_cache_);

  VmaVulkanFunctions funcs{};
  funcs.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
  funcs.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
  VmaAllocatorCreateInfo ai{};
  ai.flags = ((feat & SHIFT_VK_FEAT_RAY_QUERY) != 0u) ? VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT : 0u;
  ai.physicalDevice = r.physical_;
  ai.device = r.device_;
  ai.pVulkanFunctions = &funcs;
  ai.instance = r.instance_;
  ai.vulkanApiVersion = VK_API_VERSION_1_3;
  VK_TRY(vmaCreateAllocator(&ai, &r.allocator_), "vmaCreateAllocator(borrowed)");

  VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pool.queueFamilyIndex = r.queue_family_;
  VK_TRY(vkCreateCommandPool(r.device_, &pool, nullptr, &r.pool_), "vkCreateCommandPool(borrowed)");

  if (!r.create_pipeline(r.scene_format(), error)) return false;
  if (!r.create_post(error)) return false;
  if (!r.create_modern_passes(error)) return false;
  if (!r.ensure_shadow_map(error)) return false;
  init_lum_readback(r, lum);
  return true;
}

void BorrowedVulkanBridge::shutdown_lum_readback(Renderer& r, LumReadbackState& lum) {
  for (uint32_t i = 0; i < Renderer::kFramesInFlight; ++i) {
    if (lum.mapped[i] && lum.buf[i].allocation && r.allocator_) {
      vmaUnmapMemory(r.allocator_, lum.buf[i].allocation);
      lum.mapped[i] = nullptr;
    }
    r.destroy_buffer(lum.buf[i]);
  }
  lum.ready = false;
}

bool BorrowedVulkanBridge::ensure_target_format_and_size(Renderer& r, uint32_t width, uint32_t height, VkFormat format,
                                                         std::string& error) {
  if (width == 0u || height == 0u) {
    error = "invalid borrowed render target extent";
    return false;
  }
  if (format != VK_FORMAT_UNDEFINED && format != r.color_format_) {
    r.wait_idle();
    r.color_format_ = format;
    if (!r.rebuild_post_final_pipeline(error)) return false;
    if (r.ui_ready_ && !r.create_ui(error)) return false;
  }
  if (r.target_width_ != width || r.target_height_ != height || r.targets_dirty_ || !r.hdr_.view) {
    r.wait_idle();
    if (!r.create_targets(width, height, error)) return false;
    r.targets_dirty_ = false;
  }
  return true;
}

bool BorrowedVulkanBridge::record_borrowed_frame(Renderer& r, LumReadbackState& lum,
                                                 const ShiftRenderTargetDesc& target, const FrameConstants& fc,
                                                 bool want_motion_vectors, ShiftRenderFrameOutput& out,
                                                 std::string& error) {
  const VkFormat fmt = target.color_format ? static_cast<VkFormat>(target.color_format) : r.color_format_;
  if (want_motion_vectors && r.graphics_.velocity_blur == modern::VelocityBlur::kOff && !r.motion_vec_.view) {
    r.graphics_.velocity_blur = modern::VelocityBlur::kLow;
    r.options_.post.motion_blur = false;
    r.targets_dirty_ = true;
  }
  if (!ensure_target_format_and_size(r, target.width, target.height, fmt, error)) return false;

  r.slot_ = static_cast<uint32_t>(r.frames_submitted_ % r.frames_in_flight_);
  const uint32_t cur_slot = r.slot_;
  lum.last_luminance = read_lum_slot(lum, cur_slot);

  auto cmd = reinterpret_cast<VkCommandBuffer>(target.cmd);
  auto img = reinterpret_cast<VkImage>(target.color_image);
  auto view = reinterpret_cast<VkImageView>(target.color_view);
  const auto final_layout = static_cast<VkImageLayout>(target.color_final_layout);
  r.record_scene(cmd, img, view, final_layout, fc, VK_NULL_HANDLE, false, fmt, VK_NULL_HANDLE);

  if (lum.ready && r.lum_adapt_[1].image && lum.buf[cur_slot].buffer) {
    image_barrier(cmd, r.lum_adapt_[1].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {1, 1, 1};
    vkCmdCopyImageToBuffer(cmd, r.lum_adapt_[1].image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, lum.buf[cur_slot].buffer,
                           1, &region);
    image_barrier(cmd, r.lum_adapt_[1].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
  }

  ++r.frames_submitted_;
  r.frames_done_ = (r.frames_submitted_ > r.frames_in_flight_) ? (r.frames_submitted_ - r.frames_in_flight_) : 0u;

  const VkImage depth_img = r.depth_resolved_.image ? r.depth_resolved_.image : r.depth_.image;
  const VkImageView depth_view = r.depth_resolved_view();
  out.depth_image = reinterpret_cast<ShiftVkObject>(depth_img);
  out.depth_view = reinterpret_cast<ShiftVkObject>(depth_view);
  out.depth_width = r.render_width();
  out.depth_height = r.render_height();
  out.motion_image = reinterpret_cast<ShiftVkObject>(r.motion_vec_.image);
  out.motion_view = reinterpret_cast<ShiftVkObject>(r.motion_vec_.view);
  out.motion_width = r.motion_vec_.image ? r.render_width() : 0u;
  out.motion_height = r.motion_vec_.image ? r.render_height() : 0u;
  out.adapted_luminance = lum.last_luminance;
  out.output_is_pre_gamma_sqrt = 1u;
  return true;
}

// Borrowed-device Renderer lifecycle and lightweight no-op stubs (zero SDL3/UI4/swapchain).
Renderer::~Renderer() {
  set_borrowed_queue_hooks(this, nullptr);
  if (!device_) return;
  wait_idle();
  destroy_targets();
  destroy_buffer(vertex_buffer_);
  destroy_buffer(index_buffer_);
  destroy_image(texture_);
  destroy_modern_passes();
  auto kill_pipe = [&](VkPipeline& p) {
    if (p) vkDestroyPipeline(device_, p, nullptr);
    p = VK_NULL_HANDLE;
  };
  kill_pipe(post_quarter_);
  kill_pipe(post_bloom_down_);
  kill_pipe(post_bloom_up_);
  kill_pipe(post_final_);
  kill_pipe(post_final_sdr_);
  kill_pipe(post_final_fast_);
  kill_pipe(post_final_sdr_fast_drs_);
  kill_pipe(post_final_sdr_fast_);
  for (auto& sl : slots_) {
    if (sl.ui_instances_mapped && sl.ui_instances.allocation) vmaUnmapMemory(allocator_, sl.ui_instances.allocation);
    if (sl.ui_staging_mapped && sl.ui_staging.allocation) vmaUnmapMemory(allocator_, sl.ui_staging.allocation);
    sl.ui_instances_mapped = sl.ui_staging_mapped = nullptr;
    destroy_buffer(sl.ui_instances);
    destroy_buffer(sl.ui_staging);
  }
  if (ui_fast_pipeline_sdr_ && ui_fast_pipeline_sdr_ != ui_fast_pipeline_)
    vkDestroyPipeline(device_, ui_fast_pipeline_sdr_, nullptr);
  kill_pipe(ui_fast_pipeline_);
  if (ui_pipeline_sdr_ && ui_pipeline_sdr_ != ui_pipeline_) vkDestroyPipeline(device_, ui_pipeline_sdr_, nullptr);
  kill_pipe(ui_pipeline_);
  if (ui_layout_) vkDestroyPipelineLayout(device_, ui_layout_, nullptr);
  if (ui_set_layout_) vkDestroyDescriptorSetLayout(device_, ui_set_layout_, nullptr);
  if (ui_pool_) vkDestroyDescriptorPool(device_, ui_pool_, nullptr);
  if (ui_sampler_) vkDestroySampler(device_, ui_sampler_, nullptr);
  destroy_image(ui_stroke_sdf_);
  destroy_image(ui_atlas_);
  ui::atlas_reset();
  if (post_layout_) vkDestroyPipelineLayout(device_, post_layout_, nullptr);
  if (post_set_layout_) vkDestroyDescriptorSetLayout(device_, post_set_layout_, nullptr);
  if (post_pool_) vkDestroyDescriptorPool(device_, post_pool_, nullptr);
  if (post_sampler_) vkDestroySampler(device_, post_sampler_, nullptr);
  if (post_depth_sampler_) vkDestroySampler(device_, post_depth_sampler_, nullptr);
  if (post_optical_mapped_ && post_optical_buf_.allocation) {
    vmaUnmapMemory(allocator_, post_optical_buf_.allocation);
    post_optical_mapped_ = nullptr;
  }
  destroy_buffer(post_optical_buf_);
  destroy_image(lut3d_);
  destroy_image(lum_16_);
  destroy_image(lum_adapt_[0]);
  destroy_image(lum_adapt_[1]);
  for (VkImageView& cv : shadow_cascade_views_) {
    if (cv) vkDestroyImageView(device_, cv, nullptr);
    cv = VK_NULL_HANDLE;
  }
  destroy_image(shadow_map_);
  if (shadow_sampler_) vkDestroySampler(device_, shadow_sampler_, nullptr);
  if (shadow_raw_sampler_) vkDestroySampler(device_, shadow_raw_sampler_, nullptr);
  if (sampler_) vkDestroySampler(device_, sampler_, nullptr);
  if (descriptor_pool_) vkDestroyDescriptorPool(device_, descriptor_pool_, nullptr);
  if (pipeline_) vkDestroyPipeline(device_, pipeline_, nullptr);
  if (pipeline_layout_) vkDestroyPipelineLayout(device_, pipeline_layout_, nullptr);
  if (set_layout_) vkDestroyDescriptorSetLayout(device_, set_layout_, nullptr);
  if (pool_) vkDestroyCommandPool(device_, pool_, nullptr);
  for (VkCommandPool p : all_pools_) vkDestroyCommandPool(device_, p, nullptr);
  if (pipeline_cache_) vkDestroyPipelineCache(device_, pipeline_cache_, nullptr);
  if (allocator_) {
    vmaDestroyAllocator(allocator_);
    allocator_ = VK_NULL_HANDLE;
  }
  // Never destroy borrowed device_ or instance_!
  device_ = VK_NULL_HANDLE;
  instance_ = VK_NULL_HANDLE;
}

void Renderer::preload_sdl_vulkan_library() {}
bool Renderer::init(const Options&, std::string& error) {
  error = "use shift_render_create for borrowed Vulkan initialization";
  return false;
}
void Renderer::wait_idle() {
  if (!device_) return;
  ScopedQueueLock q0(this, false, queue_mutex_);
  if (queue_) vkQueueWaitIdle(queue_);
  if (transfer_queue_ && transfer_queue_ != queue_) {
    ScopedQueueLock q1(this, true, transfer_queue_mutex_);
    vkQueueWaitIdle(transfer_queue_);
  }
  frames_done_ = frames_submitted_;
}
void Renderer::save_pipeline_cache(bool) const {}
bool Renderer::compile_pipelines_parallel(const std::vector<std::function<VkResult(VkPipelineCache)>>& tasks,
                                          std::string& error) {
  for (const auto& fn : tasks) {
    const VkResult vr = fn(pipeline_cache_);
    if (vr != VK_SUCCESS) {
      error = "borrowed pipeline compile failed (VkResult " + std::to_string(int(vr)) + ")";
      return false;
    }
  }
  return true;
}
bool Renderer::prewarm_targets(uint32_t width, uint32_t height, std::string& error) {
  return BorrowedVulkanBridge::ensure_target_format_and_size(*this, width, height, color_format_, error);
}
VkDeviceSize Renderer::device_local_bytes() const {
  return vram_stats(false).allocation_bytes;
}
Renderer::VramStats Renderer::vram_stats(bool) const {
  VramStats s{};
  if (!allocator_) return s;
  VmaBudget budgets[VK_MAX_MEMORY_HEAPS]{};
  vmaGetHeapBudgets(allocator_, budgets);
  for (uint32_t i = 0; i < memory_properties_.memoryHeapCount; ++i) {
    s.block_count += budgets[i].statistics.blockCount;
    s.allocation_count += budgets[i].statistics.allocationCount;
    s.block_bytes += budgets[i].statistics.blockBytes;
    s.allocation_bytes += budgets[i].statistics.allocationBytes;
    if (memory_properties_.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
      s.device_local_usage += budgets[i].usage;
      s.device_local_budget += budgets[i].budget;
    }
  }
  return s;
}
Renderer::VramStats Renderer::vram_detailed_stats() const {
  return vram_stats(true);
}
void Renderer::mark(VkCommandBuffer, const char*) {}
bool Renderer::render_offscreen(const FrameConstants&, uint32_t, uint32_t, std::vector<uint8_t>&, std::string& e,
                                std::vector<float>*) {
  e = "render_offscreen unused in borrowed mode";
  return false;
}
bool Renderer::render_timed(const FrameConstants&, uint32_t, uint32_t, double&, double&, std::string& e) {
  e = "render_timed unused in borrowed mode";
  return false;
}
bool Renderer::draw_frame(const FrameConstants&, std::string& e) {
  e = "draw_frame unused in borrowed mode";
  return false;
}
void Renderer::destroy_swapchain(bool) {}
bool Renderer::recreate_surface(std::string&) {
  return false;
}
void Renderer::suspend_surface() {}
void Renderer::resume_surface() {}
void Renderer::request_capture(bool) {}
bool Renderer::take_captured_frame(std::vector<uint8_t>&, uint32_t&, uint32_t&) {
  return false;
}
void Renderer::collect_slot_timing(FrameSlot&) {}
void Renderer::set_overlay(std::vector<uint8_t>, uint32_t, uint32_t, int32_t, int32_t, int) {}
void Renderer::set_overlay_scaled(std::vector<uint8_t>, uint32_t, uint32_t, int32_t, int32_t, uint32_t, uint32_t, int) {
}
bool Renderer::stage_overlay(VkFormat, bool) {
  return false;
}
bool ui4_pending(const Renderer*) {
  return false;
}
void ui4_vk_shutdown_for(const Renderer*, VkDevice, VkDescriptorPool, VkSampler) {}

}  // namespace carview
