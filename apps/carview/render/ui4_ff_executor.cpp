// Shared Vulkan 1.3 Fixed-Function UI4 Command Stream Executor lifecycle & pass dispatch (Wave P2-1).
#include "render/ui4_ff_executor.h"

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "render/ui4_ff_exec_cache.h"
#include "render/ui4_ff_math.h"
#include "shift/core/session_ledger.h"
#include "shift/vfs/vfs.h"

namespace carview {
namespace {

VkFormat choose_depth_stencil_format(VkPhysicalDevice phys) {
  const VkFormat cands[3] = {VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_S8_UINT};
  for (VkFormat f : cands) {
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(phys, f, &props);
    if ((props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0u) return f;
  }
  return VK_FORMAT_UNDEFINED;
}

void scan_stream_z_signals(const ShiftUi4FixedFuncCommandStream& stream, bool& has_clear_depth, bool& has_z_en,
                           bool& has_z_wr, bool& has_map_pass) {
  has_clear_depth = has_z_en = has_z_wr = has_map_pass = false;
  size_t cur = 0u;
  for (uint32_t i = 0; i < stream.command_count && cur + sizeof(ShiftUi4CmdHeader) <= stream.command_bytes_size; ++i) {
    ShiftUi4CmdHeader h{};
    std::memcpy(&h, stream.command_bytes + cur, sizeof(h));
    if (h.total_bytes < sizeof(h) || cur + h.total_bytes > stream.command_bytes_size) break;
    if (h.opcode == SHIFT_UI4_CMD_CLEAR_DEPTH && h.total_bytes >= sizeof(ShiftUi4CmdClearDepth)) {
      has_clear_depth = true;
    } else if (h.opcode == SHIFT_UI4_CMD_MAP_PASS_BEGIN) {
      has_map_pass = true;
    } else if (h.opcode == SHIFT_UI4_CMD_DRAW_FF_MESH && h.total_bytes >= sizeof(ShiftUi4CmdDrawFfMesh)) {
      ShiftUi4RenderState rs{};
      std::memcpy(&rs, stream.command_bytes + cur + offsetof(ShiftUi4CmdDrawFfMesh, rs), sizeof(rs));
      if (rs.z_enable != 0u) has_z_en = true;
      if (rs.z_write_enable != 0u) has_z_wr = true;
    }
    cur += h.total_bytes;
  }
}

}  // namespace

ShiftFixedFuncUiExecutor::ShiftFixedFuncUiExecutor() = default;
ShiftFixedFuncUiExecutor::~ShiftFixedFuncUiExecutor() {
  shutdown();
}

bool ShiftFixedFuncUiExecutor::init(VkDevice device, VkPhysicalDevice phys, VmaAllocator_T* allocator, VkQueue queue,
                                    uint32_t queue_family, VkFormat /*default_color_format*/, std::string& error,
                                    std::mutex* queue_mutex) {
  shutdown();
  if (!device || !phys || !allocator || !queue) {
    error = "ShiftFixedFuncUiExecutor::init null Vulkan handle";
    return false;
  }
  device_ = device;
  phys_ = phys;
  allocator_ = allocator;
  queue_ = queue;
  queue_family_ = queue_family;
  queue_mutex_ = queue_mutex;

  VkPhysicalDeviceProperties props{};
  vkGetPhysicalDeviceProperties(phys_, &props);
  ubo_align_ = std::max<VkDeviceSize>(props.limits.minUniformBufferOffsetAlignment, 16u);
  const VkSampleCountFlags sc2 = VK_SAMPLE_COUNT_2_BIT;
  msaa2_supported_ = ((props.limits.framebufferColorSampleCounts & sc2) != 0u &&
                      (props.limits.framebufferDepthSampleCounts & sc2) != 0u &&
                      (props.limits.framebufferStencilSampleCounts & sc2) != 0u);
  VkPhysicalDeviceFeatures feats{};
  vkGetPhysicalDeviceFeatures(phys_, &feats);
  bc_supported_ = (feats.textureCompressionBC == VK_TRUE);
  ds_format_ = choose_depth_stencil_format(phys_);

  VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  cpci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  cpci.queueFamilyIndex = queue_family_;
  if (vkCreateCommandPool(device_, &cpci, nullptr, &upload_pool_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor upload command pool failed";
    return false;
  }

  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.magFilter = VK_FILTER_LINEAR;
  sci.minFilter = VK_FILTER_LINEAR;
  sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
  sci.maxLod = VK_LOD_CLAMP_NONE;
  sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  if (vkCreateSampler(device_, &sci, nullptr, &sampler_linear_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor sampler failed";
    shutdown();
    return false;
  }
  sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
  if (vkCreateSampler(device_, &sci, nullptr, &sampler_repeat_) != VK_SUCCESS) {
    error = "ShiftFixedFuncUiExecutor repeat sampler failed";
    shutdown();
    return false;
  }

  if (!init_layouts_and_shaders(error) || !init_map_pass(error)) {
    shutdown();
    return false;
  }

  const VkDescriptorPoolSize pool_sizes[2] = {
      {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 2048u},
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6144u},
  };
  VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpci.maxSets = 2048u;
  dpci.poolSizeCount = 2u;
  dpci.pPoolSizes = pool_sizes;
  for (uint32_t i = 0; i < kTotalSlots; ++i) {
    if (vkCreateDescriptorPool(device_, &dpci, nullptr, &desc_pools_[i]) != VK_SUCCESS) {
      error = "ShiftFixedFuncUiExecutor descriptor pool failed";
      shutdown();
      return false;
    }
  }

  const uint8_t white_px[4] = {255u, 255u, 255u, 255u};
  const uint8_t zero_px[4] = {0u, 0u, 0u, 0u};
  if (!upload_rgba_image(1u, 1u, white_px, VK_FORMAT_R8G8B8A8_UNORM, white_tex_) ||
      !upload_rgba_image(1u, 1u, zero_px, VK_FORMAT_R8G8B8A8_UNORM, transparent_tex_) ||
      !upload_rgba_image(1u, 1u, std::span<const uint8_t>(zero_px, 1u), VK_FORMAT_R8_UNORM, cjk_tex_)) {
    error = "ShiftFixedFuncUiExecutor fallback texture upload failed";
    shutdown();
    return false;
  }

  rtt_.init(device_, allocator_, ds_format_);
  initialized_ = true;
  return true;
}

void ShiftFixedFuncUiExecutor::shutdown() {
  if (device_) {
    if (queue_mutex_) queue_mutex_->lock();
    if (queue_hooks_.lock) queue_hooks_.lock(queue_hooks_.user, 0u);
    vkDeviceWaitIdle(device_);
    if (queue_hooks_.unlock) queue_hooks_.unlock(queue_hooks_.user, 0u);
    if (queue_mutex_) queue_mutex_->unlock();
  }
  rtt_.shutdown();
  for (auto& [k, p] : pipelines_) {
    if (p && device_) vkDestroyPipeline(device_, p, nullptr);
  }
  pipelines_.clear();
  for (auto& [id, t] : cached_textures_) destroy_tex(t);
  cached_textures_.clear();
  for (auto& [id, ring] : dynamic_textures_) {
    for (auto& t : ring.slots) destroy_tex(t);
  }
  dynamic_textures_.clear();
  for (auto& [p, t] : vfs_textures_) destroy_tex(t);
  vfs_textures_.clear();
  missing_vfs_textures_.clear();
  ui_tex_zips_.clear();
  ui_tex_zips_checked_ = false;
  external_textures_.clear();
  active_custom_views_.fill(VK_NULL_HANDLE);
  persistent_custom_views_.fill(VK_NULL_HANDLE);
  last_digital_gauge_rtt_id_ = 0u;
  rtt_group_map_.clear();
  destroy_tex(white_tex_), destroy_tex(transparent_tex_), destroy_tex(cjk_tex_), destroy_tex(oracle_tex_);
  for (uint32_t i = 0; i < kTotalSlots; ++i) {
    destroy_depth_stencil(i);
    destroy_msaa_slot(i);
  }
  for (uint32_t i = 0; i < kTotalSlots; ++i) {
    destroy_buf(vbs_[i]);
    destroy_buf(ibs_[i]);
    destroy_buf(ubos_[i]);
    destroy_buf(staging_[i]);
    for (auto& rb : retired_bufs_[i]) destroy_buf(rb);
    retired_bufs_[i].clear();
    for (auto& rt : retired_texs_[i]) destroy_tex(rt);
    retired_texs_[i].clear();
    if (desc_pools_[i] && device_) vkDestroyDescriptorPool(device_, desc_pools_[i], nullptr);
    desc_pools_[i] = VK_NULL_HANDLE;
  }
  active_slot_ = 0u;
  exec_slot_ = kTotalSlots;
  in_render_pass_ = false;
  oneshot_submits_ = 0u;
  inband_rgba_uploads_ = 0u;
  auto kill_pl = [&](VkPipelineLayout& l) {
    if (l && device_) vkDestroyPipelineLayout(device_, l, nullptr);
    l = VK_NULL_HANDLE;
  };
  auto kill_dsl = [&](VkDescriptorSetLayout& d) {
    if (d && device_) vkDestroyDescriptorSetLayout(device_, d, nullptr);
    d = VK_NULL_HANDLE;
  };
  auto kill_sm = [&](VkShaderModule& m) {
    if (m && device_) vkDestroyShaderModule(device_, m, nullptr);
    m = VK_NULL_HANDLE;
  };
  destroy_map_pass();
  kill_pl(ff_layout_), kill_pl(ov_layout_), kill_pl(vf_layout_);
  kill_dsl(ff_dsl_), kill_dsl(ov_dsl_), kill_dsl(vf_dsl_);
  kill_sm(ff_vert_), kill_sm(ff_frag_), kill_sm(ov_vert_), kill_sm(ov_frag_), kill_sm(vf_vert_), kill_sm(vf_frag_);
  if (sampler_linear_ && device_) vkDestroySampler(device_, sampler_linear_, nullptr);
  if (sampler_repeat_ && device_) vkDestroySampler(device_, sampler_repeat_, nullptr);
  if (upload_pool_ && device_) vkDestroyCommandPool(device_, upload_pool_, nullptr);
  sampler_linear_ = VK_NULL_HANDLE;
  sampler_repeat_ = VK_NULL_HANDLE;
  upload_pool_ = VK_NULL_HANDLE;
  vfont_cache_.clear();
  ui4_ff_exec_cache::erase_owner(this);
  device_ = VK_NULL_HANDLE;
  phys_ = VK_NULL_HANDLE;
  allocator_ = nullptr;
  queue_ = VK_NULL_HANDLE;
  initialized_ = false;
}

void ShiftFixedFuncUiExecutor::set_vfs(const shift::vfs::VirtualFileSystem* vfs) {
  if (vfs_ != vfs) {
    vfs_ = vfs;
    ui_tex_zips_.clear(), ui_tex_zips_checked_ = false, missing_vfs_textures_.clear();
    ui4_ff_exec_cache::clear_raw_xds(this), ui4_ff_exec_cache::clear_text_meshes(this);
    ui4_ff_exec_cache::sync_async_xds_source(this, vfs_, asset_codecs_, bc_supported_);
  }
  vfont_cache_.set_vfs(vfs);
}
void ShiftFixedFuncUiExecutor::set_asset_codecs(Ui4AssetCodecs codecs) {
  asset_codecs_ = codecs;
  ui4_ff_exec_cache::clear_raw_xds(this), ui4_ff_exec_cache::clear_text_meshes(this);
  ui4_ff_exec_cache::sync_async_xds_source(this, vfs_, asset_codecs_, bc_supported_);
  vfont_cache_.set_codecs(std::move(codecs));
}
void ShiftFixedFuncUiExecutor::set_pipeline_cache(VkPipelineCache cache) {
  ui4_ff_exec_cache::set_pipeline_cache(this, cache);
}
void ShiftFixedFuncUiExecutor::register_external_texture(uint64_t stable_id, VkImageView view) {
  if (stable_id != 0u && view) external_textures_[stable_id] = view;
}
void ShiftFixedFuncUiExecutor::unregister_external_texture(uint64_t stable_id) {
  external_textures_.erase(stable_id);
}
bool ShiftFixedFuncUiExecutor::register_raw_rgba_texture(uint64_t stable_id, uint32_t width, uint32_t height,
                                                         std::span<const uint8_t> rgba) {
  if (!initialized_ || stable_id == 0u) return false;
  GpuTex tex{};
  if (!upload_rgba_image(width, height, rgba, VK_FORMAT_R8G8B8A8_UNORM, tex)) return false;
  if (auto it = cached_textures_.find(stable_id); it != cached_textures_.end()) {
    retire_tex((exec_slot_ < kTotalSlots) ? exec_slot_ : active_slot_, it->second);
  }
  cached_textures_[stable_id] = tex;
  return true;
}
bool ShiftFixedFuncUiExecutor::upload_external_rgba(uint64_t stable_id, uint32_t width, uint32_t height,
                                                    std::span<const uint8_t> rgba, VkImageView* out_view) {
  if (!register_raw_rgba_texture(stable_id, width, height, rgba)) return false;
  const VkImageView view = cached_textures_[stable_id].view;
  external_textures_[stable_id] = view;
  if (out_view) *out_view = view;
  return true;
}
void ShiftFixedFuncUiExecutor::set_active_custom_view(uint8_t kind, VkImageView view) {
  if (kind < active_custom_views_.size()) active_custom_views_[kind] = view;
}
void ShiftFixedFuncUiExecutor::set_persistent_custom_view(uint8_t kind, VkImageView view) {
  if (kind < persistent_custom_views_.size()) persistent_custom_views_[kind] = view;
}

Ui4RttTarget* ShiftFixedFuncUiExecutor::acquire_rtt_target(uint64_t stable_id, uint32_t width, uint32_t height,
                                                           std::string* error) {
  if (!initialized_ || stable_id == 0u || width == 0u || height == 0u) return nullptr;
  auto [it, ins] = rtt_group_map_.emplace(stable_id, next_rtt_group_id_);
  if (ins) ++next_rtt_group_id_;
  return rtt_.acquire(it->second, width, height, error, (exec_slot_ < kTotalSlots) ? exec_slot_ : active_slot_);
}

void ShiftFixedFuncUiExecutor::begin_rtt_target(VkCommandBuffer cmd, Ui4RttTarget& target, bool clear_color) {
  rtt_.begin_target(cmd, target, clear_color);
}

void ShiftFixedFuncUiExecutor::end_rtt_target(VkCommandBuffer cmd, Ui4RttTarget& target) {
  rtt_.end_target(cmd, target);
}

const Ui4RttTarget* ShiftFixedFuncUiExecutor::find_rtt_target(uint64_t rt_target_id) const {
  const auto it = rtt_group_map_.find(rt_target_id);
  return (it != rtt_group_map_.end()) ? rtt_.find(it->second) : nullptr;
}

bool ShiftFixedFuncUiExecutor::apply_dynamic_viewport_scissor(VkCommandBuffer cmd, const ShiftUi4RenderState& rs,
                                                              const PassState& ps) const {
  if (ps.width == 0u || ps.height == 0u) return false;
  // Vulkan 1.1+ negative-height viewport maps D3D9 Y-up NDC (+1=top, -1=bottom) onto Vulkan framebuffer Y-down.
  // For main passes, scale guest canvas-space viewport & scissor (e.g. 1280x720) into target (e.g. 3840x2160 4K)
  // with aspect-preserving centering; offscreen RTTs (e.g. 512x288 DigitalGaugeTexture) stay 1:1 unscaled.
  const uint32_t cw = ps.canvas_w ? ps.canvas_w : ps.width;
  const uint32_t ch = ps.canvas_h ? ps.canvas_h : ps.height;
  const float tw = float(ps.width);
  const float th = float(ps.height);
  const bool vp_finite = std::isfinite(rs.viewport[0]) && std::isfinite(rs.viewport[1]) &&
                         std::isfinite(rs.viewport[2]) && std::isfinite(rs.viewport[3]);
  const bool has_vp = vp_finite && (rs.viewport[2] > 0.5f && rs.viewport[3] > 0.5f);
  auto svp = has_vp ? ui4_scale_viewport_rect(rs.viewport[0], rs.viewport[1], rs.viewport[2], rs.viewport[3], cw, ch,
                                              ps.width, ps.height, ps.is_rtt)
                    : ui4_scale_viewport_rect(0.0f, 0.0f, 0.0f, 0.0f, cw, ch, ps.width, ps.height, ps.is_rtt);
  if (!std::isfinite(svp[0]) || !std::isfinite(svp[1]) || !std::isfinite(svp[2]) || !std::isfinite(svp[3]) ||
      svp[2] <= 0.0f || svp[3] <= 0.0f) {
    svp = {0.0f, 0.0f, tw, th};
  }
  float min_d = (has_vp && std::isfinite(rs.viewport[4])) ? std::clamp(rs.viewport[4], 0.0f, 1.0f) : 0.0f;
  float max_d = (has_vp && std::isfinite(rs.viewport[5])) ? std::clamp(rs.viewport[5], 0.0f, 1.0f) : 1.0f;
  if (max_d < min_d) {
    min_d = 0.0f;
    max_d = 1.0f;
  }

  VkRect2D sc{{0, 0}, {ps.width, ps.height}};
  if (rs.scissor_enable != 0u) {
    if (rs.scissor_rect[2] <= 0 || rs.scissor_rect[3] <= 0) return false;
    const float fcw = float(cw);
    const float fch = float(ch);
    const float scale = (ps.is_rtt || fcw <= 0.5f || fch <= 0.5f) ? 1.0f : std::min(tw / fcw, th / fch);
    const float ox = ps.is_rtt ? 0.0f : 0.5f * (tw - fcw * scale);
    const float oy = ps.is_rtt ? 0.0f : 0.5f * (th - fch * scale);
    const double sx0 = double(ox) + double(rs.scissor_rect[0]) * double(scale);
    const double sy0 = double(oy) + double(rs.scissor_rect[1]) * double(scale);
    const double sx1 = sx0 + double(rs.scissor_rect[2]) * double(scale);
    const double sy1 = sy0 + double(rs.scissor_rect[3]) * double(scale);
    const int32_t x0 = int32_t(std::clamp(std::floor(sx0), 0.0, double(ps.width)));
    const int32_t y0 = int32_t(std::clamp(std::floor(sy0), 0.0, double(ps.height)));
    const int32_t x1 = int32_t(std::clamp(std::ceil(sx1), double(x0), double(ps.width)));
    const int32_t y1 = int32_t(std::clamp(std::ceil(sy1), double(y0), double(ps.height)));
    if (x1 <= x0 || y1 <= y0) return false;
    sc = {{x0, y0}, {uint32_t(x1 - x0), uint32_t(y1 - y0)}};
  }

  const VkViewport vp{svp[0], svp[1] + svp[3], svp[2], -svp[3], min_d, max_d};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdSetScissor(cmd, 0u, 1u, &sc);
  vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, rs.stencil_ref);
  return true;
}

void ShiftFixedFuncUiExecutor::end_active_pass(VkCommandBuffer cmd, PassState& ps) {
  if (!ps.active) return;
  if (ps.is_rtt && ps.rtt) {
    rtt_.end_target(cmd, *ps.rtt);
  } else {
    vkCmdEndRendering(cmd);
  }
  ps.active = false;
  ps.is_rtt = false;
  ps.rtt = nullptr;
  in_render_pass_ = false;
}

namespace {
void push_ui4_img_barrier(VkImageMemoryBarrier2* bars, uint32_t& nbar, VkImage img, VkImageAspectFlags aspect,
                          VkImageLayout old_lay, VkImageLayout new_lay, VkPipelineStageFlags2 src_s,
                          VkAccessFlags2 src_a, VkPipelineStageFlags2 dst_s, VkAccessFlags2 dst_a) {
  auto& b = bars[nbar++];
  b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = src_s, b.srcAccessMask = src_a, b.dstStageMask = dst_s, b.dstAccessMask = dst_a;
  b.oldLayout = old_lay, b.newLayout = new_lay, b.image = img, b.subresourceRange = {aspect, 0u, 1u, 0u, 1u};
}
}  // namespace

void ShiftFixedFuncUiExecutor::begin_main_pass(VkCommandBuffer cmd, uint32_t ds_idx, VkImage main_image,
                                               VkImageView main_view, VkFormat main_format, VkImageLayout& main_layout,
                                               VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access,
                                               uint32_t target_w, uint32_t target_h, uint32_t canvas_w,
                                               uint32_t canvas_h, uint32_t clear_flags, uint32_t clear_argb,
                                               uint8_t proj_mode, bool gamma2, bool fm3_snap, bool fm3_revz,
                                               bool has_z_en, bool has_z_wr, bool preserve_depth, PassState& ps) {
  end_active_pass(cmd, ps);
  // Retail FM3 UI4 renders into Xenos RB_SURFACE_INFO msaa=2x (#781); FH1/FH2 stay 1x MSAA.
  const bool use_msaa2 = fm3_snap && msaa2_supported_ && ensure_msaa_color(ds_idx, target_w, target_h, main_format);
  const bool clear_col = ((clear_flags & SHIFT_UI4_CLEAR_COLOR) != 0u);
  const bool need_bg_copy =
      use_msaa2 && !clear_col && !preserve_depth && ensure_msaa_bg(ds_idx, target_w, target_h, main_format);
  if (need_bg_copy) {
    prepare_msaa_bg_copy(cmd, ds_idx, main_image, main_layout, last_stage, last_access, target_w, target_h);
  }
  const bool has_ds =
      ensure_depth_stencil(ds_idx, target_w, target_h, use_msaa2 ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT);
  auto& ds_tex = ds_[ds_idx];
  const bool has_depth = (ds_format_ == VK_FORMAT_D24_UNORM_S8_UINT || ds_format_ == VK_FORMAT_D32_SFLOAT_S8_UINT);

  VkImageMemoryBarrier2 bars[3]{};
  uint32_t nbar = 0u;
  constexpr auto kColStg = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
  constexpr auto kColAcc = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  if (main_layout != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
    push_ui4_img_barrier(bars, nbar, main_image, VK_IMAGE_ASPECT_COLOR_BIT, main_layout,
                         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, last_stage, last_access, kColStg, kColAcc);
    main_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    last_stage = kColStg, last_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
  }
  if (use_msaa2 && msaa_color_[ds_idx].layout != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
    push_ui4_img_barrier(bars, nbar, msaa_color_[ds_idx].image, VK_IMAGE_ASPECT_COLOR_BIT, msaa_color_[ds_idx].layout,
                         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0, kColStg,
                         kColAcc);
    msaa_color_[ds_idx].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  }
  if (has_ds && ds_tex.layout != VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) {
    const auto ds_asp = has_depth ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)
                                  : VkImageAspectFlags(VK_IMAGE_ASPECT_STENCIL_BIT);
    push_ui4_img_barrier(
        bars, nbar, ds_tex.image, ds_asp, ds_tex.layout, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    ds_tex.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  }
  if (nbar > 0u) {
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = nbar;
    dep.pImageMemoryBarriers = bars;
    vkCmdPipelineBarrier2(cmd, &dep);
  }

  const auto clr = ui4_unpack_argb(clear_argb);
  VkRenderingAttachmentInfo col{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  col.imageView = use_msaa2 ? msaa_color_[ds_idx].view : main_view;
  col.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  col.loadOp = clear_col
                   ? VK_ATTACHMENT_LOAD_OP_CLEAR
                   : ((use_msaa2 && !preserve_depth) ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_LOAD);
  col.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  col.clearValue.color = {{clr[0], clr[1], clr[2], clr[3]}};
  if (use_msaa2) {
    col.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
    col.resolveImageView = main_view;
    col.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  }

  VkRenderingAttachmentInfo dep_att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  dep_att.imageView = ds_tex.view;
  dep_att.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  dep_att.loadOp = preserve_depth ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
  dep_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  dep_att.clearValue.depthStencil = {fm3_revz ? 0.0f : 1.0f, 0u};

  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea = {{0, 0}, {target_w, target_h}};
  ri.layerCount = 1u;
  ri.colorAttachmentCount = 1u;
  ri.pColorAttachments = &col;
  if (has_ds && has_depth) ri.pDepthAttachment = &dep_att;
  if (has_ds) ri.pStencilAttachment = &dep_att;
  vkCmdBeginRendering(cmd, &ri);

  ps = {true,
        false,
        0u,
        nullptr,
        main_format,
        has_ds ? ds_format_ : VK_FORMAT_UNDEFINED,
        target_w,
        target_h,
        canvas_w,
        canvas_h,
        proj_mode,
        gamma2,
        fm3_snap,
        fm3_revz,
        has_z_en,
        has_z_wr,
        uint8_t(use_msaa2 ? 2u : 1u)};
  in_render_pass_ = true;
  if (need_bg_copy) blit_msaa_bg_quad(cmd, ds_idx, ps, msaa_bg_[ds_idx].view);
  ++stats_.passes_executed;
}

bool ShiftFixedFuncUiExecutor::execute_stream(VkCommandBuffer cmd, VkImage main_image, VkImageView main_view,
                                              VkFormat main_format, VkImageLayout& main_layout,
                                              VkPipelineStageFlags2& last_stage, VkAccessFlags2& last_access,
                                              uint32_t target_w, uint32_t target_h, uint64_t frame_index,
                                              const ShiftUi4FixedFuncCommandStream& stream, bool default_gamma2,
                                              bool default_fm3_snap, std::string* error) {
  return execute_stream_slot(cmd, static_cast<uint32_t>(frame_index % kFrameSlots), main_image, main_view, main_format,
                             main_layout, last_stage, last_access, target_w, target_h, stream, default_gamma2,
                             default_fm3_snap, error);
}

bool ShiftFixedFuncUiExecutor::execute_stream_slot(VkCommandBuffer cmd, uint32_t slot, VkImage main_image,
                                                   VkImageView main_view, VkFormat main_format,
                                                   VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage,
                                                   VkAccessFlags2& last_access, uint32_t target_w, uint32_t target_h,
                                                   const ShiftUi4FixedFuncCommandStream& stream, bool default_gamma2,
                                                   bool default_fm3_snap, std::string* error) {
  if (!initialized_ || !cmd || !main_image || !main_view || target_w == 0u || target_h == 0u || slot >= kTotalSlots) {
    if (error) *error = "ShiftFixedFuncUiExecutor::execute_stream invalid target";
    return false;
  }
  stats_ = {}, active_custom_views_.fill(VK_NULL_HANDLE), last_digital_gauge_rtt_id_ = 0u;
  if (stream.command_count == 0u || !stream.command_bytes || stream.command_bytes_size == 0u) return true;
  vkResetDescriptorPool(device_, desc_pools_[slot], 0u);
  ui4_ff_exec_cache::reset_slot_descriptors(this, slot);
  for (auto& rb : retired_bufs_[slot]) destroy_buf(rb);
  for (auto& rt : retired_texs_[slot]) destroy_tex(rt);
  retired_bufs_[slot].clear(), retired_texs_[slot].clear(), rtt_.drain_retired(slot);
  vbs_[slot].used = ibs_[slot].used = ubos_[slot].used = staging_[slot].used = 0u;
  if (slot < kFrameSlots) active_slot_ = slot;
  exec_slot_ = slot, in_render_pass_ = false;
  using UiClock = std::chrono::steady_clock;
  const auto t_prep0 = UiClock::now();
  preupload_stream_textures(cmd, stream);
  const auto t_prep1 = UiClock::now();
  stats_.prep_ms = std::chrono::duration<float, std::milli>(t_prep1 - t_prep0).count();
  const uint32_t ds_idx = slot;
  const uint32_t stream_cw = (stream.canvas_width != 0u) ? stream.canvas_width : target_w;
  const uint32_t stream_ch = (stream.canvas_height != 0u) ? stream.canvas_height : target_h;
  bool has_clear_depth = false, has_z_en = false, has_z_wr = false, has_map_pass = false;
  scan_stream_z_signals(stream, has_clear_depth, has_z_en, has_z_wr, has_map_pass);
  stream_has_map_pass_ = has_map_pass;
  const bool stream_has_z = has_clear_depth || has_z_en || has_z_wr;
  PassState ps{};
  bool main_pass_opened = false;
  auto ensure_pass = [&]() {
    if (!ps.active) {
      begin_main_pass(cmd, ds_idx, main_image, main_view, main_format, main_layout, last_stage, last_access, target_w,
                      target_h, stream_cw, stream_ch, 0u, 0u, stream.projection_mode, default_gamma2, default_fm3_snap,
                      default_fm3_snap && stream_has_z, has_z_en, has_z_wr, main_pass_opened, ps);
      main_pass_opened = true;
    }
  };
  size_t cursor = 0u;
  for (uint32_t ci = 0; ci < stream.command_count && cursor + sizeof(ShiftUi4CmdHeader) <= stream.command_bytes_size;
       ++ci) {
    ShiftUi4CmdHeader hdr{};
    std::memcpy(&hdr, stream.command_bytes + cursor, sizeof(hdr));
    if (hdr.total_bytes < sizeof(ShiftUi4CmdHeader) || cursor + hdr.total_bytes > stream.command_bytes_size) {
      ++stats_.invalid_records;
      break;
    }
    const uint8_t* rec = stream.command_bytes + cursor;
    cursor += hdr.total_bytes;
    if (hdr.opcode == SHIFT_UI4_CMD_BEGIN_PASS && hdr.total_bytes >= sizeof(ShiftUi4CmdBeginPass)) {
      exec_begin_pass_cmd(cmd, slot, ds_idx, main_image, main_view, main_format, main_layout, last_stage, last_access,
                          target_w, target_h, stream_cw, stream_ch, stream_has_z, has_z_en, has_z_wr, rec, ps, error);
      if (ps.active && !ps.is_rtt) main_pass_opened = true;
    } else if (hdr.opcode == SHIFT_UI4_CMD_END_PASS) {
      end_active_pass(cmd, ps);
    } else if (hdr.opcode == SHIFT_UI4_CMD_DRAW_FF_MESH) {
      ensure_pass(), exec_draw_ff_mesh(cmd, slot, ps, stream, rec, hdr.total_bytes);
    } else if (hdr.opcode == SHIFT_UI4_CMD_DRAW_OVERLAY) {
      ensure_pass(), exec_draw_overlay(cmd, slot, ps, rec, hdr.total_bytes);
    } else if (hdr.opcode == SHIFT_UI4_CMD_DRAW_TEXT) {
      ensure_pass(), exec_draw_text(cmd, slot, ps, rec, hdr.total_bytes);
    } else if (hdr.opcode == SHIFT_UI4_CMD_CUSTOM_MAP || hdr.opcode == SHIFT_UI4_CMD_CUSTOM_MOVIE ||
               hdr.opcode == SHIFT_UI4_CMD_CUSTOM_PRESENT) {
      const PassState saved_pre = ps;
      inline_custom_map_view_ = VK_NULL_HANDLE;
      const auto tm0 = UiClock::now();
      exec_custom_cmd(cmd, ps, stream_cw, stream_ch, hdr.opcode, rec, hdr.total_bytes, error);
      if (hdr.opcode == SHIFT_UI4_CMD_CUSTOM_MAP)
        stats_.map_ms += std::chrono::duration<float, std::milli>(UiClock::now() - tm0).count();
      if (hdr.opcode == SHIFT_UI4_CMD_CUSTOM_MAP && inline_custom_map_view_ && !saved_pre.is_rtt) {
        composite_inline_custom_map(cmd, slot, ds_idx, main_image, main_view, main_format, main_layout, last_stage,
                                    last_access, target_w, target_h, stream_cw, stream_ch, saved_pre, default_gamma2,
                                    default_fm3_snap, stream_has_z, has_z_en, has_z_wr, main_pass_opened, ps);
        main_pass_opened = true;
      }
    } else if (hdr.opcode == SHIFT_UI4_CMD_UPLOAD_RGBA_TEX) {
      if (!ui4_ff_exec_cache::is_preuploaded_upload(this, ci))
        exec_upload_rgba_cmd(cmd, ds_idx, main_image, main_view, main_format, main_layout, last_stage, last_access,
                             target_w, target_h, rec, hdr.total_bytes, ps);
    } else if (hdr.opcode == SHIFT_UI4_CMD_CLEAR_DEPTH) {
      exec_clear_depth(cmd, ps, rec, hdr.total_bytes);
    } else if (hdr.opcode == SHIFT_UI4_CMD_MAP_PASS_BEGIN) {
      exec_map_pass_begin(cmd, slot, ds_idx, main_image, main_view, main_format, main_layout, last_stage, last_access,
                          target_w, target_h, stream_cw, stream_ch, ps, rec, hdr.total_bytes, error);
      if (ps.active && !ps.is_rtt) main_pass_opened = true;
    } else if (hdr.opcode == SHIFT_UI4_CMD_MAP_DRAW) {
      const auto tm0 = UiClock::now();
      exec_map_draw(cmd, slot, ps, rec, hdr.total_bytes);
      stats_.map_ms += std::chrono::duration<float, std::milli>(UiClock::now() - tm0).count();
    } else if (hdr.opcode == SHIFT_UI4_CMD_MAP_PASS_END) {
      exec_map_pass_end(cmd, ps, rec, hdr.total_bytes);
    } else {
      ++stats_.invalid_records;
      if (auto& ledger = shift::core::render_session_ledger(); ledger.enabled())
        ledger.record_in_context(7u, "ui4:opcode_" + std::to_string(hdr.opcode), "unhandled");
    }
  }
  end_active_pass(cmd, ps);
  stats_.draw_ms = std::chrono::duration<float, std::milli>(UiClock::now() - t_prep1).count();
  stream_has_map_pass_ = false, exec_slot_ = kTotalSlots, in_render_pass_ = false;
  return true;
}

void ShiftFixedFuncUiExecutor::exec_begin_pass_cmd(VkCommandBuffer cmd, uint32_t slot, uint32_t ds_idx,
                                                   VkImage main_image, VkImageView main_view, VkFormat main_format,
                                                   VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage,
                                                   VkAccessFlags2& last_access, uint32_t target_w, uint32_t target_h,
                                                   uint32_t stream_cw, uint32_t stream_ch, bool stream_has_z,
                                                   bool has_z_en, bool has_z_wr, const uint8_t* rec, PassState& ps,
                                                   std::string* error) {
  ShiftUi4CmdBeginPass bp{};
  std::memcpy(&bp, rec, sizeof(bp));
  if (bp.rt_target_id != 0u) {
    end_active_pass(cmd, ps);
    auto [it, ins] = rtt_group_map_.emplace(bp.rt_target_id, next_rtt_group_id_);
    if (ins) ++next_rtt_group_id_;
    const uint32_t rw = bp.rt_width ? bp.rt_width : 512u;
    const uint32_t rh = bp.rt_height ? bp.rt_height : 288u;
    if (Ui4RttTarget* rt = rtt_.acquire(it->second, rw, rh, error, slot)) {
      rtt_.begin_target(cmd, *rt, (bp.clear_flags & SHIFT_UI4_CLEAR_COLOR) != 0u);
      if (bp.pass_mode == 1u && (last_digital_gauge_rtt_id_ == 0u || rw <= 512u)) {
        last_digital_gauge_rtt_id_ = bp.rt_target_id;
      }
      ps = {};
      ps.active = ps.is_rtt = true, ps.rt_target_id = bp.rt_target_id, ps.rtt = rt;
      ps.color_format = rt->color_format, ps.ds_format = rt->stencil_format;
      ps.width = ps.canvas_w = rw, ps.height = ps.canvas_h = rh;
      ps.projection_mode = bp.ortho_half_pixel_mode, ps.gamma2_encode = bp.gamma2_encode != 0u;
      ps.fm3_pixel_snap = bp.fm3_pixel_snap != 0u, ps.sample_count = 1u;
      in_render_pass_ = true, ++stats_.passes_executed, ++stats_.rtt_passes;
    }
    return;
  }
  const bool snap = bp.fm3_pixel_snap != 0u;
  begin_main_pass(cmd, ds_idx, main_image, main_view, main_format, main_layout, last_stage, last_access, target_w,
                  target_h, stream_cw, stream_ch, bp.clear_flags, bp.clear_argb, bp.ortho_half_pixel_mode,
                  bp.gamma2_encode != 0u, snap, snap && stream_has_z, has_z_en, has_z_wr, false, ps);
}

void ShiftFixedFuncUiExecutor::exec_upload_rgba_cmd(VkCommandBuffer cmd, uint32_t ds_idx, VkImage main_image,
                                                    VkImageView main_view, VkFormat main_format,
                                                    VkImageLayout& main_layout, VkPipelineStageFlags2& last_stage,
                                                    VkAccessFlags2& last_access, uint32_t target_w, uint32_t target_h,
                                                    const uint8_t* rec, uint32_t rec_bytes, PassState& ps) {
  const bool was_active = ps.active;
  const PassState saved = ps;
  end_active_pass(cmd, ps);
  exec_upload_rgba_tex(cmd, rec, rec_bytes);
  if (was_active && !saved.is_rtt) {
    begin_main_pass(cmd, ds_idx, main_image, main_view, main_format, main_layout, last_stage, last_access, target_w,
                    target_h, saved.canvas_w, saved.canvas_h, 0u, 0u, saved.projection_mode, saved.gamma2_encode,
                    saved.fm3_pixel_snap, saved.fm3_revz, saved.stream_has_z_enable, saved.stream_has_z_write, true,
                    ps);
  } else if (was_active && saved.is_rtt && saved.rtt) {
    rtt_.begin_target(cmd, *saved.rtt, false);
    ps = saved;
    ps.active = true;
    in_render_pass_ = true;
  }
}

void ShiftFixedFuncUiExecutor::exec_custom_cmd(VkCommandBuffer cmd, PassState& ps, uint32_t target_w, uint32_t target_h,
                                               uint32_t opcode, const uint8_t* rec, uint32_t rec_bytes,
                                               std::string* error) {
  // Always report logical UI4 canvas dimensions (not scaled physical swapchain/RTT pixels)
  // so custom map/movie renderers stay locked to guest 1280x720 UV coordinates across frames.
  const uint32_t pw = ps.canvas_w ? ps.canvas_w : target_w;
  const uint32_t ph = ps.canvas_h ? ps.canvas_h : target_h;
  if (opcode == SHIFT_UI4_CMD_CUSTOM_MAP && rec_bytes >= sizeof(ShiftUi4CmdCustomMap)) {
    const PassState saved = ps;
    end_active_pass(cmd, ps);
    ShiftUi4CmdCustomMap cm{};
    std::memcpy(&cm, rec, sizeof(cm));
    ShiftUi4CustomMapExt ext{};
    const bool has_ext = (rec_bytes >= sizeof(cm) + sizeof(ext));
    if (has_ext) std::memcpy(&ext, rec + sizeof(cm), sizeof(ext));
    if (custom_cbs_.on_map_ext)
      custom_cbs_.on_map_ext(cmd, cm, has_ext ? &ext : nullptr, pw, ph);
    else if (custom_cbs_.on_map)
      custom_cbs_.on_map(cmd, cm, pw, ph);
    if (saved.active && saved.is_rtt && saved.rtt)
      rtt_.begin_target(cmd, *saved.rtt, false), ps = saved, in_render_pass_ = true;
    ++stats_.custom_map_draws;
  } else if (opcode == SHIFT_UI4_CMD_CUSTOM_MOVIE && rec_bytes >= sizeof(ShiftUi4CmdCustomMovie)) {
    const PassState saved = ps;
    end_active_pass(cmd, ps);
    ShiftUi4CmdCustomMovie cm{};
    std::memcpy(&cm, rec, sizeof(cm));
    ShiftUi4CustomMovieExt ext{};
    const bool has_ext = (rec_bytes >= sizeof(cm) + sizeof(ext));
    if (has_ext) std::memcpy(&ext, rec + sizeof(cm), sizeof(ext));
    ShiftUi4CustomMovieSyncExt sync_ext{};
    const bool has_sync = has_ext && (rec_bytes >= sizeof(cm) + sizeof(ext) + sizeof(sync_ext));
    if (has_sync) std::memcpy(&sync_ext, rec + sizeof(cm) + sizeof(ext), sizeof(sync_ext));
    if (custom_cbs_.on_movie_ext)
      custom_cbs_.on_movie_ext(cmd, cm, has_ext ? &ext : nullptr, has_sync ? &sync_ext : nullptr, pw, ph);
    else if (custom_cbs_.on_movie)
      custom_cbs_.on_movie(cmd, cm, pw, ph);
    if (saved.active && saved.is_rtt && saved.rtt)
      rtt_.begin_target(cmd, *saved.rtt, false), ps = saved, in_render_pass_ = true;
    ++stats_.custom_movie_draws;
  } else if (opcode == SHIFT_UI4_CMD_CUSTOM_PRESENT && rec_bytes >= sizeof(ShiftUi4CmdCustomPresent)) {
    ShiftUi4CmdCustomPresent cp{};
    std::memcpy(&cp, rec, sizeof(cp));
    ShiftUi4CustomPresentExt ext{};
    const bool has_ext = (rec_bytes >= sizeof(cp) + sizeof(ext));
    if (has_ext) std::memcpy(&ext, rec + sizeof(cp), sizeof(ext));
    if (custom_cbs_.on_present_ext) {
      end_active_pass(cmd, ps);
      custom_cbs_.on_present_ext(cmd, cp, has_ext ? &ext : nullptr, pw, ph);
    } else if (custom_cbs_.on_present) {
      custom_cbs_.on_present(cmd, cp, pw, ph);
    } else if (has_ext && ext.is_rtt != 0u && ext.target_rtt_id != 0u) {
      const uint32_t rw = ext.target_w ? ext.target_w : (ext.viewport[2] > 1.0f ? uint32_t(ext.viewport[2]) : 288u);
      const uint32_t rh = ext.target_h ? ext.target_h : (ext.viewport[3] > 1.0f ? uint32_t(ext.viewport[3]) : 160u);
      if (Ui4RttTarget* rt = acquire_rtt_target(ext.target_rtt_id, rw, rh, error)) {
        end_active_pass(cmd, ps);
        begin_rtt_target(cmd, *rt, true);
        end_rtt_target(cmd, *rt);
        set_active_custom_view(2u, rt->color_view);
      }
    }
    ++stats_.custom_present_draws;
  } else {
    ++stats_.invalid_records;
  }
}

void ShiftFixedFuncUiExecutor::exec_upload_rgba_tex(VkCommandBuffer cmd, const uint8_t* rec, uint32_t rec_bytes) {
  if (rec_bytes < sizeof(ShiftUi4CmdUploadRgbaTex)) return void(++stats_.invalid_records);
  ShiftUi4CmdUploadRgbaTex u{};
  std::memcpy(&u, rec, sizeof(u));
  if (u.stable_id == 0u || u.width == 0u || u.height == 0u || u.width > SHIFT_UI4_MAX_UPLOAD_DIM ||
      u.height > SHIFT_UI4_MAX_UPLOAD_DIM)
    return void(++stats_.invalid_records);
  const size_t px_bytes = size_t(u.width) * size_t(u.height) * 4u;
  if (px_bytes > size_t(rec_bytes) - sizeof(u)) return void(++stats_.invalid_records);
  const std::span<const uint8_t> rgba(rec + sizeof(u), px_bytes);
  if (!upload_external_rgba_cmd(cmd, u.stable_id, u.width, u.height, rgba, nullptr, u.is_srgb != 0u))
    ++stats_.invalid_records;
}

}  // namespace carview
