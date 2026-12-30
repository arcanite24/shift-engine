#define VMA_IMPLEMENTATION
#include "borrowed_renderer.h"

#include "borrowed_gpu_timing.h"
#include "render/ui4_ff_executor.h"
#include "renderer_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>
#include <vector>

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
  info.device_type = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? "discrete"
                     : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "integrated"
                     : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU            ? "cpu"
                                                                                  : "other";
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
  if (!std::isfinite(val) || val < 0.005f || val > 16.0f) return lum.last_luminance;
  return val;
}

}  // namespace

void BorrowedVulkanBridge::init_lum_readback(Renderer& r, LumReadbackState& lum) {
  // Mirror Renderer::create_post() candidate order exactly so FP32 R32G32_SFLOAT is
  // never misread as FP16 R16G16_SFLOAT.
  const VkFormatFeatureFlags need =
      VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
  VkFormatProperties fp32{};
  vkGetPhysicalDeviceFormatProperties(r.physical_, VK_FORMAT_R32G32_SFLOAT, &fp32);
  if ((fp32.optimalTilingFeatures & need) == need) {
    lum.format_bpp = 8u;
  } else {
    VkFormatProperties fp16{};
    vkGetPhysicalDeviceFormatProperties(r.physical_, VK_FORMAT_R16G16_SFLOAT, &fp16);
    lum.format_bpp = ((fp16.optimalTilingFeatures & need) == need) ? 4u : 8u;
  }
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
                                                uint32_t msaa) {
  g = modern::GraphicsSettings{};
  g.scale = 0, g.aa = modern::AaMode::kOff, g.frame_gen = modern::FrameGen::kOff, g.hdr = false;
  g.texture_cap = modern::TextureCap::kFull;
  g.nextgen = modern::default_retail_nextgen();
#ifdef __ANDROID__
  constexpr bool kMobile = true;
#else
  constexpr bool kMobile = false;
#endif
  const bool is_ultra = (preset == SHIFT_RENDER_QUALITY_ULTRA || preset == SHIFT_RENDER_QUALITY_NEXTGEN);
  g.velocity_blur = (preset == SHIFT_RENDER_QUALITY_RETAIL) ? modern::VelocityBlur::kRetail
                    : (preset == SHIFT_RENDER_QUALITY_HIGH)
                        ? (kMobile ? modern::VelocityBlur::kOff : modern::VelocityBlur::kLow)
                    : is_ultra ? (kMobile ? modern::VelocityBlur::kRetail : modern::VelocityBlur::kHigh)
                               : modern::VelocityBlur::kOff;
  g.vrs = kMobile ? (!is_ultra) : (preset != SHIFT_RENDER_QUALITY_RETAIL && !is_ultra);
  if (preset == SHIFT_RENDER_QUALITY_LOW || preset == SHIFT_RENDER_QUALITY_RETAIL) {
    g.ssao = modern::SsaoQuality::kOff, g.contact_shadows = modern::ContactShadows::kOff;
    g.ssr = modern::SsrQuality::kOff, g.volumetric_fog = modern::VolumetricFog::kOff;
    g.shadow_pcss = modern::ShadowPcss::kOff, g.hex_tiling = false;
    g.tonemapper = modern::Tonemapper::kHable;
  } else if (preset == SHIFT_RENDER_QUALITY_MEDIUM) {
    g.ssao = kMobile ? modern::SsaoQuality::kOff : modern::SsaoQuality::kLow;
    g.contact_shadows = kMobile ? modern::ContactShadows::kOff : modern::ContactShadows::kLow;
    g.shadow_pcss = kMobile ? modern::ShadowPcss::kOff : modern::ShadowPcss::kLow;
    g.ssr = modern::SsrQuality::kOff, g.volumetric_fog = modern::VolumetricFog::kOff, g.hex_tiling = false;
  } else if (kMobile) {
    // Keep SSR off across mobile presets so B10G11R11_UFLOAT_PACK32 HDR stays active (half GMEM
    // bandwidth and zero full-scene pipeline recompilations when switching quality presets).
    // Keep SSAO off on Mobile High as well so retail-faithful High stays on the fast GMEM/post
    // path without forcing full-res depth resolve + 3-pass GTAO on passively cooled phones.
    g.ssr = modern::SsrQuality::kOff;
    g.ssao = (preset == SHIFT_RENDER_QUALITY_HIGH) ? modern::SsaoQuality::kOff : modern::SsaoQuality::kHigh;
    g.contact_shadows =
        (preset == SHIFT_RENDER_QUALITY_HIGH) ? modern::ContactShadows::kOff : modern::ContactShadows::kLow;
    g.volumetric_fog =
        (preset == SHIFT_RENDER_QUALITY_HIGH) ? modern::VolumetricFog::kOff : modern::VolumetricFog::kQuarter;
  } else if (is_ultra) {
    // Align Desktop Ultra & Next-Gen with modern_settings.cpp SOTA Ultra preset.
    g.ssao = modern::SsaoQuality::kUltra, g.contact_shadows = modern::ContactShadows::kUltra;
    g.hex_tiling = true, g.shadow_pcss = modern::ShadowPcss::kUltra;
    g.ssr = modern::SsrQuality::kFull, g.volumetric_fog = modern::VolumetricFog::kHalf;
  } else {
    g.ssao = modern::SsaoQuality::kHigh, g.contact_shadows = modern::ContactShadows::kHigh;
    g.hex_tiling = true, g.shadow_pcss = modern::ShadowPcss::kHigh;
    g.ssr = modern::SsrQuality::kHalf, g.volumetric_fog = modern::VolumetricFog::kQuarter;
  }
  if (is_ultra) {
    g.anisotropy = 16.0f, g.model_lod = g.draw_distance = modern::LodQuality::kUltra, g.car_detail = g.max_lod = true;
  } else if (preset == SHIFT_RENDER_QUALITY_RETAIL && !kMobile) {
    g.anisotropy = 8.0f, g.model_lod = g.draw_distance = modern::LodQuality::kHigh;
    g.car_detail = false, g.max_lod = false;
  } else if (preset == SHIFT_RENDER_QUALITY_HIGH) {
    g.anisotropy = kMobile ? 8.0f : 16.0f, g.model_lod = g.draw_distance = modern::LodQuality::kHigh;
    g.car_detail = !kMobile, g.max_lod = false;
  } else {
    const bool med = (preset == SHIFT_RENDER_QUALITY_MEDIUM || preset == SHIFT_RENDER_QUALITY_RETAIL);
    g.anisotropy = (med && !kMobile) ? 8.0f : 4.0f;
    g.model_lod = g.draw_distance = med ? modern::LodQuality::kMedium : modern::LodQuality::kLow;
    g.car_detail = g.max_lod = false;
  }
  if (preset == SHIFT_RENDER_QUALITY_NEXTGEN) {
    g.nextgen = modern::default_full_nextgen(kMobile);
  }
  if (msaa > 0u) {
    g.msaa = modern::clamp_msaa(msaa);
  } else if (preset == SHIFT_RENDER_QUALITY_NEXTGEN && !kMobile) {
    g.msaa = 4u;
  } else if (preset == SHIFT_RENDER_QUALITY_RETAIL) {
    g.msaa = 2u;
  }
  if (g.nextgen.hdr_aa == modern::HdrAaMode::kTaaNative) {
    g.aa = modern::AaMode::kTaa;
  } else if (g.nextgen.hdr_aa == modern::HdrAaMode::kUpscalerNativeAa) {
    const bool temporal_up =
        (g.upscaler == modern::Upscaler::kFsr2 || g.upscaler == modern::Upscaler::kFsr3 ||
         g.upscaler == modern::Upscaler::kDlss || g.upscaler == modern::Upscaler::kMetalFxTemporal);
    if (!temporal_up) g.upscaler = modern::Upscaler::kFsr2;
    g.scale = 0;
  }
  g.rt_mode = (rt_mode == SHIFT_RENDER_RT_HYBRID)      ? rt::RtMode::kHybrid
              : (rt_mode == SHIFT_RENDER_RT_PATHTRACE) ? rt::RtMode::kPathTraced
                                                       : rt::RtMode::kOff;
}

static VkResult create_borrowed_vma_allocator(VkInstance instance, VkPhysicalDevice physical, VkDevice device,
                                              uint64_t feat, VmaAllocator* out_allocator) {
  VmaVulkanFunctions funcs{};
  funcs.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
  funcs.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
  VmaAllocatorCreateInfo ai{};
  ai.flags = ((feat & SHIFT_VK_FEAT_RAY_QUERY) != 0u) ? VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT : 0u;
  ai.physicalDevice = physical;
  ai.device = device;
  ai.pVulkanFunctions = &funcs;
  ai.instance = instance;
  ai.vulkanApiVersion = VK_API_VERSION_1_3;
#ifdef __ANDROID__
  // Bound VMA slab size on unified-RAM mobile devices so small growth does not pin 256 MiB blocks.
  ai.preferredLargeHeapBlockSize = 32ULL << 20;
#endif
  return vmaCreateAllocator(&ai, out_allocator);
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
                      ? std::clamp(desc.anisotropy > 0.0f ? desc.anisotropy : 16.0f, 1.0f, r.device_max_anisotropy_)
                      : 1.0f;
  r.options_ = Renderer::Options{};
  r.options_.ui_atlas_size = 4096u;
#ifdef __ANDROID__
  const uint32_t default_msaa = 2u;
#else
  const uint32_t default_msaa = (desc.quality_preset == SHIFT_RENDER_QUALITY_NEXTGEN) ? 4u : 2u;
#endif
  r.options_.msaa = modern::clamp_msaa(desc.msaa ? desc.msaa : default_msaa);
  r.options_.anisotropy = r.anisotropy_;
  r.options_.reverse_z = desc.reverse_z != 0u;
  r.options_.backface_cull = true;
  r.options_.frames_in_flight = Renderer::kFramesInFlight;
  r.options_.post.enabled = r.options_.post.bloom = r.options_.post.auto_exposure = r.options_.post.lut_enabled = true;
  r.options_.shadow.size = desc.shadow_size ? desc.shadow_size : 2048u;
  r.options_.shadow.cascades = (desc.shadow_cascades == 3u) ? 3u : 2u;
#ifdef __ANDROID__
  r.options_.shadow.taps = 1u;
#else
  r.options_.shadow.taps = 4u;
#endif
  r.options_.shadow.radius = 60.0f;
#ifndef __ANDROID__
  r.options_.z_prepass = true;
#endif
  if (const char* zp = std::getenv("SHIFT_4K_Z_PREPASS"); zp && (zp[0] == '0' || zp[0] == '1'))
    r.options_.z_prepass = (zp[0] == '1');
  if (desc.pipeline_cache_path && *desc.pipeline_cache_path) r.options_.pipeline_cache_path = desc.pipeline_cache_path;
  apply_quality_preset(r.options_.graphics, desc.quality_preset, desc.rt_mode, r.options_.msaa);
  r.graphics_ = modern::clamp_graphics(r.options_.graphics);
  r.update_compact_hdr_scene();
  r.frames_in_flight_ = Renderer::kFramesInFlight;
  r.samples_ = VK_SAMPLE_COUNT_1_BIT;
  for (uint32_t s : {4u, 2u}) {
    if (s <= r.options_.msaa && (r.device_sample_counts_ & s)) {
      r.samples_ = VkSampleCountFlagBits(s);
      break;
    }
  }
  r.color_format_ = VK_FORMAT_A2B10G10R10_UNORM_PACK32;
  const size_t loaded_cache_bytes =
      borrowed_timing::create_pipeline_cache_from_disk(r.device_, r.options_.pipeline_cache_path, r.pipeline_cache_);
  r.pipeline_cache_loaded_ = loaded_cache_bytes > 0u;
  r.pipeline_cache_loaded_bytes_ = loaded_cache_bytes;
  VK_TRY(create_borrowed_vma_allocator(r.instance_, r.physical_, r.device_, feat, &r.allocator_),
         "vmaCreateAllocator(borrowed)");
  VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pool.queueFamilyIndex = r.queue_family_;
  VK_TRY(vkCreateCommandPool(r.device_, &pool, nullptr, &r.pool_), "vkCreateCommandPool(borrowed)");
  if (!r.create_pipeline(r.scene_format(), error)) return false;
  if (!r.create_post(error)) return false;
  if (!r.create_modern_passes(error)) return false;
  if (!r.ensure_shadow_map(error)) return false;
  VkQueryPool slot_pools[Renderer::kFramesInFlight]{};
  borrowed_timing::init_query_pools(r.physical_, r.device_, r.queue_family_, props, r.device_info_.has_timestamps,
                                    r.timestamp_ns_, slot_pools, Renderer::kFramesInFlight, Renderer::kTimestamps);
  for (uint32_t i = 0u; i < Renderer::kFramesInFlight; ++i) r.slots_[i].timestamps = slot_pools[i];
  r.gpu_timing_ = r.gpu_frame_timing_ = r.device_info_.has_timestamps;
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
    if (r.ui_ready_) std::fprintf(stderr, "ft: fmt change %d->%d\n", int(r.color_format_), int(format));
    r.wait_idle(), r.color_format_ = format;
    if (!r.rebuild_post_final_pipeline(error) || (r.ui_ready_ && !r.create_ui(error))) return false;
  }
  if (r.target_width_ != width || r.target_height_ != height || r.targets_dirty_ || !r.hdr_.view) {
    const auto t0 = std::chrono::steady_clock::now();
    if (r.ui_ready_) std::fprintf(stderr, "ft: tgt %ux%u->%ux%u\n", r.target_width_, r.target_height_, width, height);
    r.wait_idle();
    if (!r.create_targets(width, height, error)) return false;
    r.targets_dirty_ = false;
    borrowed_timing::maybe_log_slow_borrowed_frame(borrowed_timing::elapsed_ms_since(t0), 0.0, width, height, format);
  }
  return true;
}

bool BorrowedVulkanBridge::prewarm_targets_ex(Renderer& r, uint32_t width, uint32_t height, VkFormat format,
                                              bool want_motion_vectors, std::string& error) {
  // Always pre-allocate motion_vec_ and mblur_neighbor_ during target creation so toggling
  // motion blur mid-gameplay never triggers targets_dirty_ + wait_idle() reallocation hitches.
  const auto saved_vb = r.graphics_.velocity_blur;
  const bool saved_mb = r.options_.post.motion_blur;
  if (saved_vb == modern::VelocityBlur::kOff || saved_vb == modern::VelocityBlur::kRetail) {
    r.graphics_.velocity_blur = modern::VelocityBlur::kLow;
    r.targets_dirty_ = true;
  }
  r.options_.post.motion_blur = true;
  const bool ok = ensure_target_format_and_size(r, width, height, format, error);
  if (ok && !r.ui_ready_) {
    std::string ui_err;
    r.ui_ready_ = r.create_ui(ui_err);
    if (!r.ui_ready_) std::fprintf(stderr, "ft: prewarm create_ui failed: %s\n", ui_err.c_str());
  }
  // Always restore the preset's velocity_blur mode (e.g. kRetail) after target pre-allocation;
  // only keep kLow when the preset was kOff and a temporal upscaler explicitly requested motion vectors.
  if (!want_motion_vectors || saved_vb != modern::VelocityBlur::kOff) {
    r.graphics_.velocity_blur = saved_vb;
  }
  r.options_.post.motion_blur = saved_mb;
  return ok;
}

void BorrowedVulkanBridge::reset_auto_exposure(Renderer& r) {
  r.lum_reset_ = true;
}

void BorrowedVulkanBridge::bind_render_thread(Renderer& r) {
  r.render_thread_ = std::this_thread::get_id();
}

uint64_t BorrowedVulkanBridge::shadow_view_handle(const Renderer& r) {
  return reinterpret_cast<uint64_t>(r.shadow_map_.view);
}

void BorrowedVulkanBridge::reset_motion_history(Renderer& r) {
  r.prev_cam_vp_valid_ = false;
  r.post_prev_vp_valid_ = false;
  r.prev_motion_scene_valid_ = false;
  r.temporal_reset_ = true;
  r.fg_reset_ = true;
}

void BorrowedVulkanBridge::sync_stepped_motion_history(Renderer& r, bool stepped, float saved_prev_vp[16],
                                                       Renderer::MotionSceneState& saved_prev_scene, bool& saved_valid,
                                                       float saved_post_prev_vp[16], bool& saved_post_valid) {
  if (stepped) {
    saved_valid = r.prev_cam_vp_valid_ && r.prev_motion_scene_valid_;
    if (r.prev_cam_vp_valid_) {
      std::memcpy(saved_prev_vp, r.prev_cam_vp_, sizeof(r.prev_cam_vp_));
      saved_prev_scene = r.prev_motion_scene_;
    }
    saved_post_valid = r.post_prev_vp_valid_;
    if (saved_post_valid) std::memcpy(saved_post_prev_vp, r.post_prev_vp_, sizeof(r.post_prev_vp_));
  } else {
    if (saved_valid) {
      std::memcpy(r.prev_cam_vp_, saved_prev_vp, sizeof(r.prev_cam_vp_));
      r.prev_cam_vp_valid_ = true;
      r.prev_motion_scene_ = saved_prev_scene;
      r.prev_motion_scene_valid_ = true;
    }
    if (saved_post_valid) {
      std::memcpy(r.post_prev_vp_, saved_post_prev_vp, sizeof(r.post_prev_vp_));
      r.post_prev_vp_valid_ = true;
    }
  }
}

void BorrowedVulkanBridge::sync_motion_targets(Renderer& r, bool want_motion_vectors, bool hud_only_diff) {
  const bool want_sota_tiles = r.graphics_.velocity_blur == modern::VelocityBlur::kLow ||
                               r.graphics_.velocity_blur == modern::VelocityBlur::kHigh;
  const bool need_mv =
      !hud_only_diff &&
      (want_motion_vectors || (r.options_.post.motion_blur && r.graphics_.velocity_blur != modern::VelocityBlur::kOff));
  if (want_motion_vectors && !hud_only_diff && r.graphics_.velocity_blur == modern::VelocityBlur::kOff) {
    r.graphics_.velocity_blur = modern::VelocityBlur::kLow;
    if (!r.motion_vec_.view) r.targets_dirty_ = true;
  } else if (need_mv &&
             (!r.motion_vec_.view || (r.options_.post.motion_blur && want_sota_tiles && !r.mblur_neighbor_.view))) {
    r.targets_dirty_ = true;
  }
}

bool BorrowedVulkanBridge::record_borrowed_frame(Renderer& r, LumReadbackState& lum,
                                                 const ShiftRenderTargetDesc& target, const FrameConstants& fc,
                                                 bool want_motion_vectors, bool hud_only_diff,
                                                 ShiftRenderFrameOutput& out, std::string& error) {
  r.render_thread_ = std::this_thread::get_id();
  const VkFormat fmt = target.color_format ? static_cast<VkFormat>(target.color_format) : r.color_format_;
  sync_motion_targets(r, want_motion_vectors, hud_only_diff);
  if (!ensure_target_format_and_size(r, target.width, target.height, fmt, error)) return false;

  r.slot_ = static_cast<uint32_t>(r.frames_submitted_ % r.frames_in_flight_);
  const uint32_t cur_slot = r.slot_;
  auto& fs = r.slots_[cur_slot];
  const bool slot_ready_for_timing = borrowed_timing::try_collect_slot(
      r.device_, fs.timestamps, fs.mark_end, fs.labels, r.timestamp_ns_, fs.timed, r.gpu_frame_ms_, r.slot_stages_);
  lum.last_luminance = read_lum_slot(lum, cur_slot);

  auto cmd = reinterpret_cast<VkCommandBuffer>(target.cmd);
  auto img = reinterpret_cast<VkImage>(target.color_image);
  auto view = reinterpret_cast<VkImageView>(target.color_view);
  const auto final_layout = static_cast<VkImageLayout>(target.color_final_layout);
  if (hud_only_diff) {
    VkPipeline ui_pipe = VK_NULL_HANDLE;
    float xform[4]{};
    const bool has_ui = r.prepare_ui_draw(cmd, ui_pipe, target.width, target.height, xform);
    image_barrier(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE,
                  VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {target.width, target.height}};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vp{0, 0, float(target.width), float(target.height), 0.0f, 1.0f};
    VkRect2D sc{{0, 0}, {target.width, target.height}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    if (has_ui) r.draw_ui_in_pass(cmd, ui_pipe, xform);
    vkCmdEndRendering(cmd);
    image_barrier(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, final_layout,
                  VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    ++r.frames_submitted_;
    r.frames_done_ =
        (r.frames_submitted_ > r.frames_in_flight_ + 1u) ? (r.frames_submitted_ - r.frames_in_flight_ - 1u) : 0u;
    out.adapted_luminance = lum.last_luminance;
    out.output_is_pre_gamma_sqrt = 1u;
    return true;
  }
  r.mark_labels_.clear();
  r.ts_pool_ = (slot_ready_for_timing && fs.timestamps != VK_NULL_HANDLE) ? fs.timestamps : VK_NULL_HANDLE;
  r.timing_ = r.gpu_timing_ && r.ts_pool_ != VK_NULL_HANDLE;
  r.frame_timing_ = (r.gpu_timing_ || r.gpu_frame_timing_) && r.ts_pool_ != VK_NULL_HANDLE;
  if (r.frame_timing_) {
    vkCmdResetQueryPool(cmd, fs.timestamps, 0u, Renderer::kTimestamps);
    vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, fs.timestamps, 0u);
  }
  const auto t_rec0 = std::chrono::steady_clock::now();
  r.record_scene(cmd, img, view, final_layout, fc, VK_NULL_HANDLE, false, fmt, VK_NULL_HANDLE);
  borrowed_timing::log_rec_if_slow(t_rec0, target.width, target.height, fmt);
  if (r.frame_timing_) {
    fs.labels = r.mark_labels_;
    fs.mark_end = uint32_t(fs.labels.size()) + 1u;
    vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, fs.timestamps, fs.mark_end);
    fs.timed = true;
    r.timing_ = false;
    r.frame_timing_ = false;
    r.ts_pool_ = VK_NULL_HANDLE;
  }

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
  r.frames_done_ =
      (r.frames_submitted_ > r.frames_in_flight_ + 1u) ? (r.frames_submitted_ - r.frames_in_flight_ - 1u) : 0u;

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
  out.gpu_frame_ms = (r.gpu_frame_ms_ >= 0.0) ? static_cast<float>(r.gpu_frame_ms_) : 0.0f;
  borrowed_timing::copy_passes_to_abi(r.slot_stages_, out.gpu_passes, out.gpu_pass_count);
  return true;
}

bool BorrowedVulkanBridge::init_ui4_ff_executor(Renderer& r, ShiftFixedFuncUiExecutor& exec, std::string& error) {
  if (exec.is_initialized()) return true;
  if (!r.device_ || !r.physical_ || !r.allocator_ || !r.queue_) {
    error = "BorrowedVulkanBridge::init_ui4_ff_executor renderer not initialized";
    return false;
  }
  if (!exec.init(r.device_, r.physical_, r.allocator_, r.queue_, r.queue_family_, r.color_format_, error,
                 &r.queue_mutex_)) {
    return false;
  }
  const auto hooks = get_borrowed_queue_hooks(&r);
  exec.set_queue_lock_hooks({hooks.user, hooks.lock, hooks.unlock});
  exec.set_pipeline_cache(r.pipeline_cache_);
  return true;
}

bool BorrowedVulkanBridge::record_ui4_ff_stream(Renderer& r, ShiftFixedFuncUiExecutor& exec,
                                                const ShiftRenderTargetDesc& target,
                                                const ShiftUi4FixedFuncCommandStream& stream, uint64_t frame_index,
                                                bool default_gamma2, bool default_fm3_snap, std::string& error) {
  if (!init_ui4_ff_executor(r, exec, error)) return false;
  auto cmd = reinterpret_cast<VkCommandBuffer>(target.cmd);
  auto img = reinterpret_cast<VkImage>(target.color_image);
  auto view = reinterpret_cast<VkImageView>(target.color_view);
  const VkFormat fmt = target.color_format ? static_cast<VkFormat>(target.color_format) : r.color_format_;
  const auto final_layout = static_cast<VkImageLayout>(target.color_final_layout);

  VkImageLayout layout = final_layout;
  VkPipelineStageFlags2 stage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  VkAccessFlags2 access = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  if (!exec.execute_stream(cmd, img, view, fmt, layout, stage, access, target.width, target.height, frame_index, stream,
                           default_gamma2, default_fm3_snap, &error)) {
    return false;
  }
  if (layout != final_layout) {
    image_barrier(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, layout, final_layout, stage, access,
                  VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
  }
  if (const char* dump_dir = std::getenv("SHIFT_UI4_ORACLE_DUMP_DIR"); dump_dir && dump_dir[0] != '\0') {
    const uint64_t oracle_frame = (stream.frame_index != 0u) ? stream.frame_index : frame_index;
    std::string oracle_err;
    if (!exec.dump_stream_oracle_frame(std::filesystem::path(dump_dir), oracle_frame, stream, default_gamma2,
                                       default_fm3_snap, &oracle_err)) {
      std::fprintf(stderr, "[ui4-oracle] dump_stream_oracle_frame failed: %s\n", oracle_err.c_str());
    }
  }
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
    if (sl.timestamps) {
      vkDestroyQueryPool(device_, sl.timestamps, nullptr);
      sl.timestamps = VK_NULL_HANDLE;
    }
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
  detail::destroy_post_luminance(this);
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
  save_pipeline_cache(false);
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
bool Renderer::prewarm_targets(uint32_t width, uint32_t height, std::string& error) {
  return BorrowedVulkanBridge::prewarm_targets_ex(*this, width, height, color_format_, true, error);
}
bool Renderer::render_offscreen(const FrameConstants&, uint32_t, uint32_t, std::vector<uint8_t>&, std::string& e,
                                std::vector<float>*) {
  e = "unused";
  return false;
}
bool Renderer::render_timed(const FrameConstants&, uint32_t, uint32_t, double&, double&, std::string& e) {
  e = "unused";
  return false;
}
bool Renderer::draw_frame(const FrameConstants&, std::string& e) {
  e = "unused";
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
