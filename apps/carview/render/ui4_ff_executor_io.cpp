// GPU buffer/texture upload, VFS .xds texture resolution, depth-stencil management,
// and 1280x720 RGBA8 oracle readback/dump for ShiftFixedFuncUiExecutor (Wave P2-1).
#include "render/ui4_ff_exec_cache.h"
#include "render/ui4_ff_executor.h"

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>

#include "shift/core/session_ledger.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace carview {
namespace {

template <typename RingMap>
bool lookup_dynamic_tex_srgb(const RingMap& dyn_map, uint64_t stable_id, bool from_id, VkImageView resolved,
                             bool& out_srgb) {
  if (from_id) {
    if (const auto dit = dyn_map.find(stable_id); dit != dyn_map.end()) {
      out_srgb = dit->second.is_srgb;
      return true;
    }
  }
  for (const auto& [k, dt] : dyn_map) {
    (void)k;
    for (const auto& s : dt.slots) {
      if (s.view != resolved) continue;
      out_srgb = dt.is_srgb;
      return true;
    }
  }
  return false;
}

template <typename RingMap, typename RttLookupFn>
VkImageView resolve_custom_view_ref(const ShiftUi4TextureRef& ref, bool pass_gamma2,
                                    const std::unordered_map<uint64_t, VkImageView>& ext_map,
                                    const std::array<VkImageView, 8>& active_views,
                                    const std::array<VkImageView, 8>& persist_views, const RingMap& dyn_map,
                                    RttLookupFn&& find_rtt, bool* out_is_pwl_srgb) {
  if (const auto* rtt_t = find_rtt(ref.stable_id); rtt_t && rtt_t->color_view) {
    if (out_is_pwl_srgb) {
      *out_is_pwl_srgb = (ref.is_srgb != 0u) || (pass_gamma2 && (ref.kind == 5u || ref.kind == 6u));
    }
    return rtt_t->color_view;
  }
  VkImageView resolved = VK_NULL_HANDLE;
  bool from_id = false;
  if (auto it = ext_map.find(ref.stable_id); it != ext_map.end() && it->second) {
    resolved = it->second;
    from_id = true;
  } else if (ref.kind < active_views.size() && active_views[ref.kind] != VK_NULL_HANDLE) {
    resolved = active_views[ref.kind];
  } else if (ref.kind < persist_views.size() && persist_views[ref.kind] != VK_NULL_HANDLE) {
    resolved = persist_views[ref.kind];
  }
  if (resolved == VK_NULL_HANDLE) return VK_NULL_HANDLE;
  bool dyn_srgb = false;
  const bool has_dyn = lookup_dynamic_tex_srgb(dyn_map, ref.stable_id, from_id, resolved, dyn_srgb);
  if (out_is_pwl_srgb) {
    const bool eff_srgb = has_dyn ? dyn_srgb : (ref.kind == 5u);
    *out_is_pwl_srgb = (ref.is_srgb != 0u) || (pass_gamma2 && eff_srgb);
  }
  return resolved;
}

void lock_q(std::mutex* m) {
  if (m) m->lock();
}

void unlock_q(std::mutex* m) {
  if (m) m->unlock();
}

bool submit_oneshot(VkDevice dev, VkCommandPool pool, VkQueue q, std::mutex* q_mu, const Ui4QueueLockHooks& q_hooks,
                    uint64_t& submit_counter, const std::function<void(VkCommandBuffer)>& fn) {
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = pool;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = 1u;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  if (vkAllocateCommandBuffers(dev, &ai, &cmd) != VK_SUCCESS) return false;

  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  if (vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS) {
    vkFreeCommandBuffers(dev, pool, 1u, &cmd);
    return false;
  }
  fn(cmd);
  vkEndCommandBuffer(cmd);

  VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence fence = VK_NULL_HANDLE;
  if (vkCreateFence(dev, &fci, nullptr, &fence) != VK_SUCCESS) {
    vkFreeCommandBuffers(dev, pool, 1u, &cmd);
    return false;
  }
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  lock_q(q_mu);
  if (q_hooks.lock) q_hooks.lock(q_hooks.user, 0u);
  const VkResult sr = vkQueueSubmit(q, 1u, &si, fence);
  if (q_hooks.unlock) q_hooks.unlock(q_hooks.user, 0u);
  unlock_q(q_mu);
  ++submit_counter;
  if (sr == VK_SUCCESS) vkWaitForFences(dev, 1u, &fence, VK_TRUE, UINT64_MAX);
  vkDestroyFence(dev, fence, nullptr);
  vkFreeCommandBuffers(dev, pool, 1u, &cmd);
  return sr == VK_SUCCESS;
}

void record_upload_image_cmds(VkCommandBuffer cmd, VkBuffer staging, VkDeviceSize staging_off, VkImage img,
                              VkImageLayout old_layout, uint32_t w, uint32_t h) {
  const bool was_sampled = (old_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  VkImageMemoryBarrier2 b0{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b0.srcStageMask = was_sampled ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  b0.srcAccessMask = was_sampled ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE;
  b0.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b0.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b0.oldLayout = old_layout;
  b0.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b0.image = img;
  b0.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo d0{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d0.imageMemoryBarrierCount = 1u;
  d0.pImageMemoryBarriers = &b0;
  vkCmdPipelineBarrier2(cmd, &d0);

  VkBufferImageCopy reg{};
  reg.bufferOffset = staging_off;
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.imageExtent = {w, h, 1u};
  vkCmdCopyBufferToImage(cmd, staging, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &reg);

  VkImageMemoryBarrier2 b1{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b1.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b1.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b1.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  b1.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  b1.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b1.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b1.image = img;
  b1.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo d1{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d1.imageMemoryBarrierCount = 1u;
  d1.pImageMemoryBarriers = &b1;
  vkCmdPipelineBarrier2(cmd, &d1);
}

void record_readback_image_cmds(VkCommandBuffer cmd, VkImage src_image, VkImageLayout src_layout, VkBuffer dst_buf,
                                uint32_t w, uint32_t h) {
  VkImageMemoryBarrier2 b0{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b0.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  b0.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
  b0.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b0.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  b0.oldLayout = src_layout;
  b0.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  b0.image = src_image;
  b0.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo d0{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d0.imageMemoryBarrierCount = 1u;
  d0.pImageMemoryBarriers = &b0;
  vkCmdPipelineBarrier2(cmd, &d0);

  VkBufferImageCopy reg{};
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.imageExtent = {w, h, 1u};
  vkCmdCopyImageToBuffer(cmd, src_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst_buf, 1u, &reg);

  VkImageMemoryBarrier2 b1{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b1.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b1.srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
  b1.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  b1.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  b1.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  b1.newLayout = src_layout;
  b1.image = src_image;
  b1.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo d1{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d1.imageMemoryBarrierCount = 1u;
  d1.pImageMemoryBarriers = &b1;
  vkCmdPipelineBarrier2(cmd, &d1);
}

std::string normalize_ui_xds_path(std::string_view raw) {
  std::string s = shift::core::lower_ascii(raw);
  std::replace(s.begin(), s.end(), '\\', '/');
  if (s.rfind("game:", 0) == 0)
    s = s.substr(5);
  else if (s.rfind("t:", 0) == 0)
    s = s.substr(2);
  while (!s.empty() && s.front() == '/') s.erase(s.begin());
  if (!s.empty()) {
    // Retail FM3 UI4 paths reference .tga/.dds/.png/.bmp names packed as .xds inside media/ui/*.zip (#471).
    for (std::string_view ext : {".tga", ".dds", ".png", ".bmp"}) {
      if (s.size() > ext.size() && s.compare(s.size() - ext.size(), ext.size(), ext) == 0) {
        s.replace(s.size() - ext.size(), ext.size(), ".xds");
        break;
      }
    }
    if (s.find(".xds") == std::string::npos) s += ".xds";
  }
  return s;
}

}  // namespace

void ShiftFixedFuncUiExecutor::destroy_buf(GpuBuf& b) {
  if (b.buffer && allocator_) vmaDestroyBuffer(allocator_, b.buffer, b.alloc);
  b = {};
}

void ShiftFixedFuncUiExecutor::destroy_tex(GpuTex& t) {
  if (t.view && device_) vkDestroyImageView(device_, t.view, nullptr);
  if (t.image && allocator_) vmaDestroyImage(allocator_, t.image, t.alloc);
  t = {};
}

void ShiftFixedFuncUiExecutor::retire_tex(uint32_t slot, GpuTex& t) {
  if (!t.image && !t.view) return;
  if (slot < kTotalSlots) {
    retired_texs_[slot].push_back(t);
  } else {
    destroy_tex(t);
  }
  t = {};
}

size_t ShiftFixedFuncUiExecutor::retired_texture_count() const {
  size_t total = 0u;
  for (const auto& q : retired_texs_) total += q.size();
  return total;
}

bool ShiftFixedFuncUiExecutor::create_sampled_image(uint32_t w, uint32_t h, VkFormat fmt, GpuTex& out) {
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = fmt;
  ici.extent = {w, h, 1u};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VmaAllocationCreateInfo iaci{};
  iaci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

  GpuTex tex{};
  tex.width = w;
  tex.height = h;
  if (vmaCreateImage(allocator_, &ici, &iaci, &tex.image, &tex.alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = tex.image;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = fmt;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(device_, &vci, nullptr, &tex.view) != VK_SUCCESS) {
    destroy_tex(tex);
    return false;
  }
  out = tex;
  return true;
}

bool ShiftFixedFuncUiExecutor::ensure_buf_space(uint32_t slot, GpuBuf& b, size_t add_bytes, VkBufferUsageFlags usage,
                                                size_t align, size_t& out_offset) {
  const size_t a = std::max<size_t>(align, 16u);
  const size_t aligned_off = (b.used + a - 1u) & ~(a - 1u);
  const size_t needed = aligned_off + add_bytes;
  if (needed > b.capacity) {
    // Never destroy a VkBuffer already referenced by earlier draws in the same open VkCommandBuffer:
    // retire the old buffer into retired_bufs_[slot] and start a fresh buffer from offset 0.
    if (b.buffer) {
      retired_bufs_[slot].push_back(b);
      b = {};
    }
    const size_t new_cap = std::max(add_bytes * 2u, size_t(2u * 1024u * 1024u));
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = new_cap;
    bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VkBuffer nb = VK_NULL_HANDLE;
    VmaAllocation na = nullptr;
    VmaAllocationInfo info{};
    if (vmaCreateBuffer(allocator_, &bci, &aci, &nb, &na, &info) != VK_SUCCESS) return false;
    b.buffer = nb;
    b.alloc = na;
    b.mapped = info.pMappedData;
    b.capacity = new_cap;
    b.used = add_bytes;
    out_offset = 0u;
    return true;
  }
  out_offset = aligned_off;
  b.used = needed;
  return true;
}

bool ShiftFixedFuncUiExecutor::upload_rgba_image(uint32_t w, uint32_t h, std::span<const uint8_t> pixels, VkFormat fmt,
                                                 GpuTex& out) {
  if (preupload_cmd_ != VK_NULL_HANDLE && !in_render_pass_ && exec_slot_ < kTotalSlots) {
    return upload_rgba_image_inband(preupload_cmd_, w, h, pixels, fmt, out);
  }
  const uint32_t bpp = (fmt == VK_FORMAT_R8_UNORM) ? 1u : 4u;
  const size_t bytes = size_t(w) * size_t(h) * bpp;
  if (w == 0u || h == 0u || pixels.size() < bytes) return false;

  VkBufferCreateInfo sbci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  sbci.size = bytes;
  sbci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo saci{};
  saci.usage = VMA_MEMORY_USAGE_AUTO;
  saci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VkBuffer staging = VK_NULL_HANDLE;
  VmaAllocation st_alloc = nullptr;
  VmaAllocationInfo st_info{};
  if (vmaCreateBuffer(allocator_, &sbci, &saci, &staging, &st_alloc, &st_info) != VK_SUCCESS) return false;
  std::memcpy(st_info.pMappedData, pixels.data(), bytes);
  vmaFlushAllocation(allocator_, st_alloc, 0u, bytes);

  GpuTex tex{};
  if (!create_sampled_image(w, h, fmt, tex)) {
    vmaDestroyBuffer(allocator_, staging, st_alloc);
    return false;
  }

  const bool ok = submit_oneshot(device_, upload_pool_, queue_, queue_mutex_, queue_hooks_, oneshot_submits_,
                                 [staging, img = tex.image, w, h](VkCommandBuffer cmd) {
                                   record_upload_image_cmds(cmd, staging, 0u, img, VK_IMAGE_LAYOUT_UNDEFINED, w, h);
                                 });
  vmaDestroyBuffer(allocator_, staging, st_alloc);
  if (!ok) {
    destroy_tex(tex);
    return false;
  }
  if (out.image || out.view) retire_tex((exec_slot_ < kTotalSlots) ? exec_slot_ : active_slot_, out);
  out = tex;
  return true;
}

void ShiftFixedFuncUiExecutor::destroy_depth_stencil(uint32_t ds_idx) {
  if (ds_idx >= ds_.size()) return;
  auto& d = ds_[ds_idx];
  if (d.view && device_) vkDestroyImageView(device_, d.view, nullptr);
  if (d.image && allocator_) vmaDestroyImage(allocator_, d.image, d.alloc);
  d = {};
}

bool ShiftFixedFuncUiExecutor::ensure_depth_stencil(uint32_t ds_idx, uint32_t w, uint32_t h,
                                                    VkSampleCountFlagBits samples) {
  if (ds_idx >= ds_.size() || ds_format_ == VK_FORMAT_UNDEFINED || w == 0u || h == 0u) return false;
  auto& d = ds_[ds_idx];
  if (d.image && d.width == w && d.height == h && d.samples == samples) return true;
  if (d.image || d.view) {
    GpuTex old_ds{d.image, d.view, d.alloc, d.width, d.height, false};
    retire_tex(ds_idx, old_ds);
    d = {};
  }

  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = ds_format_;
  ici.extent = {w, h, 1u};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = samples;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(allocator_, &ici, &aci, &d.image, &d.alloc, nullptr) != VK_SUCCESS) return false;

  const bool has_depth = (ds_format_ == VK_FORMAT_D24_UNORM_S8_UINT || ds_format_ == VK_FORMAT_D32_SFLOAT_S8_UINT);
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = d.image;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = ds_format_;
  vci.subresourceRange.aspectMask =
      has_depth ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT) : VK_IMAGE_ASPECT_STENCIL_BIT;
  vci.subresourceRange.levelCount = 1u;
  vci.subresourceRange.layerCount = 1u;
  if (vkCreateImageView(device_, &vci, nullptr, &d.view) != VK_SUCCESS) {
    vmaDestroyImage(allocator_, d.image, d.alloc);
    d = {};
    return false;
  }
  d.samples = samples;
  d.width = w;
  d.height = h;
  return true;
}

void ShiftFixedFuncUiExecutor::sync_cjk_atlas_gpu() {
  if (!vfont_cache_.cjk_atlas_dirty()) return;
  const uint32_t dim = vfont_cache_.cjk_atlas_dim();
  const auto& r8 = vfont_cache_.cjk_atlas_r8();
  if (r8.size() == size_t(dim) * dim) {
    (void)upload_rgba_image(dim, dim, r8, VK_FORMAT_R8_UNORM, cjk_tex_);
  }
  vfont_cache_.clear_cjk_atlas_dirty();
}

void ShiftFixedFuncUiExecutor::ensure_ui_tex_zips_loaded() {
  if (ui_tex_zips_checked_ || !vfs_) return;
  ui_tex_zips_checked_ = true;
  std::unordered_map<std::string, bool> opened;
  auto try_open = [&](std::string_view zip_vpath, std::string_view prefix) {
    const std::string key = shift::core::lower_ascii(zip_vpath);
    if (opened.count(key) != 0u) return;
    opened[key] = true;
    auto zip = std::make_unique<shift::vfs::StreamingZipArchive>();
    if (zip->open(*vfs_, key, nullptr) && zip->is_open()) {
      ui_tex_zips_.push_back({std::string(prefix), std::move(zip)});
    }
  };
  // Retail UI texture archives across FH1/FH2 (Horizon.zip, Textures.zip) and FM3 (Textures.zip, UI.zip).
  try_open("media/ui/textures/horizon.zip", "media/ui/textures/horizon/");
  try_open("media/ui/textures.zip", "media/ui/textures/");
  try_open("media/ui/ui.zip", "media/ui/");
  for (const auto& vp : vfs_->list_files("media/ui/")) {
    const std::string lo = shift::core::lower_ascii(vp);
    if (lo.size() <= 4u || lo.compare(lo.size() - 4u, 4u, ".zip") != 0) continue;
    if (lo.find("fonts.zip") != std::string::npos) continue;
    try_open(lo, lo.substr(0u, lo.size() - 4u) + "/");
  }
}

bool ShiftFixedFuncUiExecutor::read_ui_tex_from_zips(std::string_view norm, std::vector<uint8_t>& out) {
  ensure_ui_tex_zips_loaded();
  if (ui_tex_zips_.empty()) return false;
  auto try_zip = [&](const UiTexZipMount& m, std::string_view rel) -> bool {
    if (rel.empty() || !m.zip->has_member(rel)) return false;
    out.clear();
    return m.zip->read_member(rel, out) && !out.empty();
  };
  for (const auto& m : ui_tex_zips_) {
    if (!m.mount_prefix.empty() && norm.rfind(m.mount_prefix, 0) == 0 &&
        try_zip(m, norm.substr(m.mount_prefix.size()))) {
      return true;
    }
  }
  for (const auto& m : ui_tex_zips_) {
    if (try_zip(m, norm)) return true;
    constexpr std::string_view kTexPref = "media/ui/textures/";
    if (norm.rfind(kTexPref, 0) == 0 && try_zip(m, norm.substr(kTexPref.size()))) return true;
    constexpr std::string_view kUiPref = "media/ui/";
    if (norm.rfind(kUiPref, 0) == 0 && try_zip(m, norm.substr(kUiPref.size()))) return true;
  }
  return false;
}

VkImageView ShiftFixedFuncUiExecutor::resolve_texture_view(const ShiftUi4TextureRef& ref, std::string_view inline_path,
                                                           bool pass_gamma2, bool* out_is_pwl_srgb) {
  if (out_is_pwl_srgb) *out_is_pwl_srgb = false;
  if (ref.kind == 0u) return white_tex_.view;

  // Kind 2..6: offscreen RTT target, registered external handle, or active/persistent custom renderer view.
  if (ref.kind >= 2u && ref.kind <= 6u) {
    auto rtt_fn = [this](uint64_t id) { return find_rtt_target(id); };
    if (VkImageView v = resolve_custom_view_ref(ref, pass_gamma2, external_textures_, active_custom_views_,
                                                persistent_custom_views_, dynamic_textures_, rtt_fn, out_is_pwl_srgb)) {
      return v;
    }
    if (out_is_pwl_srgb) *out_is_pwl_srgb = false;
    ++stats_.unresolved_textures;
    if (shift::core::render_session_ledger().enabled()) {
      shift::core::render_session_ledger().record_in_context(
          6u, "ui4:custom_kind_" + std::to_string(ref.kind) + "_" + std::to_string(ref.stable_id),
          "unresolved_custom_view");
    }
    return white_tex_.view;
  }

  // Kind 7: registered raw RGBA8 texture (or in-band ring external texture).
  if (ref.kind == 7u) {
    if (auto it = cached_textures_.find(ref.stable_id); it != cached_textures_.end() && it->second.view) {
      if (out_is_pwl_srgb) *out_is_pwl_srgb = (ref.is_srgb != 0u) || (pass_gamma2 && it->second.is_srgb);
      return it->second.view;
    }
    if (auto it = external_textures_.find(ref.stable_id); it != external_textures_.end() && it->second) {
      const auto dit = dynamic_textures_.find(ref.stable_id);
      if (out_is_pwl_srgb) {
        *out_is_pwl_srgb =
            (ref.is_srgb != 0u) || (pass_gamma2 && dit != dynamic_textures_.end() && dit->second.is_srgb);
      }
      return it->second;
    }
    ++stats_.unresolved_textures;
    return white_tex_.view;
  }

  // Kind 1: .xds texture resolved via VFS (zero-alloc raw path cache before normalization).
  const std::string_view raw_path =
      !inline_path.empty() ? inline_path : (ref.vfs_path ? std::string_view(ref.vfs_path) : std::string_view{});
  ui4_ff_exec_cache::RawXdsHit raw_hit{};
  if (ui4_ff_exec_cache::find_raw_xds(this, raw_path, raw_hit)) {
    if (raw_hit.missing || !raw_hit.view) return ++stats_.unresolved_textures, white_tex_.view;
    if (out_is_pwl_srgb) *out_is_pwl_srgb = (ref.is_srgb != 0u) || (pass_gamma2 && raw_hit.is_srgb);
    return raw_hit.view;
  }
  const std::string norm = normalize_ui_xds_path(raw_path);
  if (norm.empty()) return ++stats_.unresolved_textures, white_tex_.view;
  if (auto it = vfs_textures_.find(norm); it != vfs_textures_.end() && it->second.view) {
    ui4_ff_exec_cache::store_raw_xds(this, raw_path, it->second.view, it->second.is_srgb, false);
    if (out_is_pwl_srgb) *out_is_pwl_srgb = (ref.is_srgb != 0u) || (pass_gamma2 && it->second.is_srgb);
    return it->second.view;
  }
  if (missing_vfs_textures_.count(norm) != 0u || !vfs_) {
    if (vfs_) ui4_ff_exec_cache::store_raw_xds(this, raw_path, VK_NULL_HANDLE, false, true);
    return ++stats_.unresolved_textures, white_tex_.view;
  }

  const std::array<std::string, 4> probes = {
      norm,
      "media/ui/textures/" + norm,
      "media/ui/textures/horizon/" + norm,
      "media/ui/" + norm,
  };
  std::vector<uint8_t> raw_bytes;
  for (const auto& p : probes) {
    if (vfs_->read_file(p, raw_bytes, nullptr) && !raw_bytes.empty()) break;
    raw_bytes.clear();
  }
  if (raw_bytes.empty()) (void)read_ui_tex_from_zips(norm, raw_bytes);
  if (raw_bytes.empty()) {
    missing_vfs_textures_[norm] = true;
    ++stats_.unresolved_textures;
    shift::core::render_session_ledger().record_in_context(6u, norm, "missing_vfs_xds");
    return white_tex_.view;
  }

  // Upload native GPU BC1..BC5 (+ full mip chain + exact swizzle) when supported so block interpolation
  // matches Xenos/hardware BC decompression bit-for-bit; otherwise CPU-decode to R8G8B8A8_UNORM.
  GpuTex tex{};
  bool xds_srgb = false;
  bool uploaded = false;
  if (bc_supported_ && asset_codecs_.decode_xds_blocks) {
    Ui4XdsBlocks blocks{};
    if (asset_codecs_.decode_xds_blocks(raw_bytes, blocks) && blocks.bc_format >= 1u && blocks.bc_format <= 5u &&
        upload_xds_blocks_tex(blocks, tex)) {
      xds_srgb = blocks.is_srgb;
      uploaded = true;
    }
  }
  if (!uploaded) {
    uint32_t dec_w = 0u, dec_h = 0u;
    std::vector<uint8_t> dec_rgba;
    if (!asset_codecs_.decode_xds || !asset_codecs_.decode_xds(raw_bytes, dec_w, dec_h, dec_rgba) || dec_rgba.empty()) {
      missing_vfs_textures_[norm] = true;
      ++stats_.unresolved_textures;
      shift::core::render_session_ledger().record_in_context(6u, norm, "xds_decode_failed");
      return white_tex_.view;
    }
    xds_srgb = (asset_codecs_.is_xds_srgb && asset_codecs_.is_xds_srgb(raw_bytes));
    if (!upload_rgba_image(dec_w, dec_h, dec_rgba, VK_FORMAT_R8G8B8A8_UNORM, tex)) {
      ++stats_.unresolved_textures;
      return white_tex_.view;
    }
  }
  tex.is_srgb = xds_srgb;
  if (out_is_pwl_srgb) *out_is_pwl_srgb = (ref.is_srgb != 0u) || (pass_gamma2 && xds_srgb);
  const VkImageView view = tex.view;
  vfs_textures_.emplace(norm, tex);
  ui4_ff_exec_cache::store_raw_xds(this, raw_path, view, xds_srgb, false);
  return view;
}

bool ShiftFixedFuncUiExecutor::readback_target_rgba(VkImage src_image, VkImageLayout src_layout, uint32_t width,
                                                    uint32_t height, std::vector<uint8_t>& out_rgba,
                                                    std::string* error) {
  if (!initialized_ || !src_image || width == 0u || height == 0u) {
    if (error) *error = "readback_target_rgba: invalid target";
    return false;
  }
  const size_t bytes = size_t(width) * size_t(height) * 4u;
  VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bci.size = bytes;
  bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO;
  aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
  VkBuffer rb = VK_NULL_HANDLE;
  VmaAllocation ra = nullptr;
  VmaAllocationInfo rinfo{};
  if (vmaCreateBuffer(allocator_, &bci, &aci, &rb, &ra, &rinfo) != VK_SUCCESS) {
    if (error) *error = "readback_target_rgba: staging alloc failed";
    return false;
  }

  const bool ok = submit_oneshot(device_, upload_pool_, queue_, queue_mutex_, queue_hooks_, oneshot_submits_,
                                 [src_image, src_layout, rb, width, height](VkCommandBuffer cmd) {
                                   record_readback_image_cmds(cmd, src_image, src_layout, rb, width, height);
                                 });

  if (ok) {
    vmaInvalidateAllocation(allocator_, ra, 0u, bytes);
    out_rgba.resize(bytes);
    std::memcpy(out_rgba.data(), rinfo.pMappedData, bytes);
  } else if (error) {
    *error = "readback_target_rgba: GPU copy failed";
  }
  vmaDestroyBuffer(allocator_, rb, ra);
  return ok;
}

bool ShiftFixedFuncUiExecutor::dump_ui4_oracle_rgba(const std::filesystem::path& path, VkImage src_image,
                                                    VkImageLayout src_layout, uint32_t width, uint32_t height,
                                                    std::string* error) {
  std::vector<uint8_t> rgba;
  if (!readback_target_rgba(src_image, src_layout, width, height, rgba, error)) return false;

  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    if (error) *error = "dump_ui4_oracle_rgba: failed to open output path";
    return false;
  }
  const std::string ext = shift::core::lower_ascii(path.extension().string());
  if (ext == ".ppm") {
    char hdr[64];
    std::snprintf(hdr, sizeof(hdr), "P6\n%u %u\n255\n", width, height);
    out.write(hdr, std::streamsize(std::strlen(hdr)));
    std::vector<uint8_t> rgb(size_t(width) * size_t(height) * 3u);
    for (size_t i = 0; i < size_t(width) * size_t(height); ++i) {
      rgb[i * 3u + 0u] = rgba[i * 4u + 0u];
      rgb[i * 3u + 1u] = rgba[i * 4u + 1u];
      rgb[i * 3u + 2u] = rgba[i * 4u + 2u];
    }
    out.write(reinterpret_cast<const char*>(rgb.data()), std::streamsize(rgb.size()));
  } else {
    // Raw RGBA8 headerless or width/height-matched dump consumed directly by verify-ui4-multiframe.py.
    out.write(reinterpret_cast<const char*>(rgba.data()), std::streamsize(rgba.size()));
  }
  return out.good();
}

bool ShiftFixedFuncUiExecutor::ensure_oracle_target(uint32_t w, uint32_t h) {
  if (w == 0u || h == 0u) return false;
  if (oracle_tex_.image && oracle_tex_.view && oracle_tex_.width == w && oracle_tex_.height == h) return true;
  destroy_tex(oracle_tex_);
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = VK_FORMAT_R8G8B8A8_UNORM;
  ici.extent = {w, h, 1u};
  ici.mipLevels = 1u;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  GpuTex tex{};
  tex.width = w;
  tex.height = h;
  if (vmaCreateImage(allocator_, &ici, &aci, &tex.image, &tex.alloc, nullptr) != VK_SUCCESS) return false;
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = tex.image;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = VK_FORMAT_R8G8B8A8_UNORM;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  if (vkCreateImageView(device_, &vci, nullptr, &tex.view) != VK_SUCCESS) {
    destroy_tex(tex);
    return false;
  }
  oracle_tex_ = tex;
  return true;
}

bool ShiftFixedFuncUiExecutor::dump_stream_oracle_frame(const std::filesystem::path& out_dir, uint64_t frame_index,
                                                        const ShiftUi4FixedFuncCommandStream& stream,
                                                        bool default_gamma2, bool default_fm3_snap,
                                                        std::string* error) {
  if (!initialized_ || out_dir.empty()) {
    if (error) *error = "dump_stream_oracle_frame: executor uninitialized or empty out_dir";
    return false;
  }
  const uint32_t ow = (stream.canvas_width != 0u) ? stream.canvas_width : 1280u;
  const uint32_t oh = (stream.canvas_height != 0u) ? stream.canvas_height : 720u;
  if (!ensure_oracle_target(ow, oh)) {
    if (error) *error = "dump_stream_oracle_frame: oracle target allocation failed";
    return false;
  }

  VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkPipelineStageFlags2 stage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  VkAccessFlags2 access = VK_ACCESS_2_NONE;
  bool exec_ok = false;
  const bool sub_ok = submit_oneshot(
      device_, upload_pool_, queue_, queue_mutex_, queue_hooks_, oneshot_submits_, [&](VkCommandBuffer cmd) {
        VkImageMemoryBarrier2 clr_b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        clr_b.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        clr_b.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        clr_b.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        clr_b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        clr_b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        clr_b.image = oracle_tex_.image;
        clr_b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
        VkDependencyInfo clr_dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        clr_dep.imageMemoryBarrierCount = 1u;
        clr_dep.pImageMemoryBarriers = &clr_b;
        vkCmdPipelineBarrier2(cmd, &clr_dep);
        const VkClearColorValue zero_col{{0.0f, 0.0f, 0.0f, 0.0f}};
        const VkImageSubresourceRange sub{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
        vkCmdClearColorImage(cmd, oracle_tex_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero_col, 1u, &sub);
        layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        stage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        exec_ok = execute_stream_slot(cmd, kOracleSlot, oracle_tex_.image, oracle_tex_.view, VK_FORMAT_R8G8B8A8_UNORM,
                                      layout, stage, access, ow, oh, stream, default_gamma2, default_fm3_snap, error);
      });
  if (!sub_ok || !exec_ok) return false;

  std::error_code ec;
  std::filesystem::create_directories(out_dir, ec);
  char fname[64];
  std::snprintf(fname, sizeof(fname), "native_ui4_frame_%04llu.rgba", static_cast<unsigned long long>(frame_index));
  if (!dump_ui4_oracle_rgba(out_dir / fname, oracle_tex_.image, layout, ow, oh, error)) return false;

  std::ofstream js(out_dir / "native_ui4_stats.jsonl", std::ios::app);
  if (!js) {
    if (error) *error = "dump_stream_oracle_frame: failed to open native_ui4_stats.jsonl";
    return false;
  }
  char line[512];
  std::snprintf(line, sizeof(line),
                "{\"frame\":%llu,\"width\":%u,\"height\":%u,\"ff_mesh_draws\":%u,\"text_draws\":%u,"
                "\"overlay_draws\":%u,\"invalid_records\":%u,\"unresolved_textures\":%u,\"unresolved_fonts\":%u}\n",
                static_cast<unsigned long long>(frame_index), ow, oh, stats_.ff_mesh_draws, stats_.text_draws,
                stats_.overlay_draws, stats_.invalid_records, stats_.unresolved_textures, stats_.unresolved_fonts);
  js << line;
  return js.good();
}

}  // namespace carview
