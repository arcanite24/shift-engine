// Native GPU BC1..BC5 multi-mip upload with exact fetch-constant swizzle for UI4 .xds textures.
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
#include <array>
#include <cstring>
#include <unordered_set>
#include <vector>

#include "shift/core/session_ledger.h"
#include "shift/vfs/vfs.h"

namespace carview {
namespace {

VkFormat map_xds_bc_format(uint32_t bc_format) {
  switch (bc_format) {
    case 1u:
      return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case 2u:
      return VK_FORMAT_BC2_UNORM_BLOCK;
    case 3u:
      return VK_FORMAT_BC3_UNORM_BLOCK;
    case 4u:
      return VK_FORMAT_BC4_UNORM_BLOCK;
    case 5u:
      return VK_FORMAT_BC5_UNORM_BLOCK;
    default:
      return VK_FORMAT_UNDEFINED;
  }
}

VkComponentSwizzle map_swizzle(uint8_t sel) {
  switch (sel) {
    case 0u:
      return VK_COMPONENT_SWIZZLE_R;
    case 1u:
      return VK_COMPONENT_SWIZZLE_G;
    case 2u:
      return VK_COMPONENT_SWIZZLE_B;
    case 3u:
      return VK_COMPONENT_SWIZZLE_A;
    case 4u:
      return VK_COMPONENT_SWIZZLE_ZERO;
    case 5u:
      return VK_COMPONENT_SWIZZLE_ONE;
    default:
      return VK_COMPONENT_SWIZZLE_IDENTITY;
  }
}

void record_image_upload_barriers_and_copies(VkCommandBuffer cmd, VkBuffer staging, VkImage img,
                                             const VkBufferImageCopy* copies, uint32_t copy_count, uint32_t mip_count) {
  VkImageMemoryBarrier2 b0{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b0.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  b0.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b0.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b0.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  b0.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b0.image = img;
  b0.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, mip_count, 0u, 1u};
  VkDependencyInfo d0{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d0.imageMemoryBarrierCount = 1u;
  d0.pImageMemoryBarriers = &b0;
  vkCmdPipelineBarrier2(cmd, &d0);

  vkCmdCopyBufferToImage(cmd, staging, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, copy_count, copies);

  VkImageMemoryBarrier2 b1{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b1.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b1.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b1.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  b1.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  b1.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b1.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b1.image = img;
  b1.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, mip_count, 0u, 1u};
  VkDependencyInfo d1{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d1.imageMemoryBarrierCount = 1u;
  d1.pImageMemoryBarriers = &b1;
  vkCmdPipelineBarrier2(cmd, &d1);
}

bool submit_block_upload(VkDevice dev, VkCommandPool pool, VkQueue q, std::mutex* q_mu,
                         const Ui4QueueLockHooks& q_hooks, uint64_t& submit_counter, VkBuffer staging, VkImage img,
                         const std::vector<VkBufferImageCopy>& copies, uint32_t mip_count) {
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
  record_image_upload_barriers_and_copies(cmd, staging, img, copies.data(), static_cast<uint32_t>(copies.size()),
                                          mip_count);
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
  if (q_mu) q_mu->lock();
  if (q_hooks.lock) q_hooks.lock(q_hooks.user, 0u);
  const VkResult sr = vkQueueSubmit(q, 1u, &si, fence);
  if (q_hooks.unlock) q_hooks.unlock(q_hooks.user, 0u);
  if (q_mu) q_mu->unlock();
  ++submit_counter;
  if (sr == VK_SUCCESS) vkWaitForFences(dev, 1u, &fence, VK_TRUE, UINT64_MAX);
  vkDestroyFence(dev, fence, nullptr);
  vkFreeCommandBuffers(dev, pool, 1u, &cmd);
  return sr == VK_SUCCESS;
}

}  // namespace

bool ShiftFixedFuncUiExecutor::upload_xds_blocks_tex(const Ui4XdsBlocks& blocks, GpuTex& out) {
  if (!bc_supported_ || blocks.levels.empty()) return false;
  const VkFormat fmt = map_xds_bc_format(blocks.bc_format);
  if (fmt == VK_FORMAT_UNDEFINED) return false;

  const uint32_t base_w = blocks.levels[0].width;
  const uint32_t base_h = blocks.levels[0].height;
  // Match Vulkan BC block-alignment portability & Xenos unaligned DXT->RGBA8 decompression.
  if (base_w == 0u || base_h == 0u || (base_w & 3u) != 0u || (base_h & 3u) != 0u) return false;

  const uint32_t mip_count = static_cast<uint32_t>(blocks.levels.size());
  size_t total_bytes = 0u;
  std::vector<VkBufferImageCopy> copies;
  copies.reserve(mip_count);
  for (uint32_t m = 0u; m < mip_count; ++m) {
    const auto& lv = blocks.levels[m];
    if (lv.width == 0u || lv.height == 0u || lv.blocks.empty()) return false;
    const size_t aligned_off = (total_bytes + 15u) & ~size_t(15u);
    VkBufferImageCopy c{};
    c.bufferOffset = aligned_off;
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0u, 1u};
    c.imageExtent = {lv.width, lv.height, 1u};
    copies.push_back(c);
    total_bytes = aligned_off + lv.blocks.size();
  }

  const bool use_inband = (preupload_cmd_ != VK_NULL_HANDLE && !in_render_pass_ && exec_slot_ < kTotalSlots);
  VkBuffer staging = VK_NULL_HANDLE;
  VmaAllocation st_alloc = nullptr;
  size_t st_off = 0u;
  uint8_t* dst = nullptr;
  if (use_inband) {
    if (!ensure_buf_space(exec_slot_, staging_[exec_slot_], total_bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 16u,
                          st_off)) {
      return false;
    }
    staging = staging_[exec_slot_].buffer;
    st_alloc = staging_[exec_slot_].alloc;
    dst = static_cast<uint8_t*>(staging_[exec_slot_].mapped) + st_off;
    for (auto& c : copies) c.bufferOffset += st_off;
  } else {
    VkBufferCreateInfo sbci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    sbci.size = total_bytes;
    sbci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo saci{};
    saci.usage = VMA_MEMORY_USAGE_AUTO;
    saci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo st_info{};
    if (vmaCreateBuffer(allocator_, &sbci, &saci, &staging, &st_alloc, &st_info) != VK_SUCCESS) return false;
    dst = static_cast<uint8_t*>(st_info.pMappedData);
  }
  for (uint32_t m = 0u; m < mip_count; ++m) {
    const size_t rel_off = use_inband ? (copies[m].bufferOffset - st_off) : copies[m].bufferOffset;
    std::memcpy(dst + rel_off, blocks.levels[m].blocks.data(), blocks.levels[m].blocks.size());
  }
  vmaFlushAllocation(allocator_, st_alloc, st_off, total_bytes);

  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = fmt;
  ici.extent = {base_w, base_h, 1u};
  ici.mipLevels = mip_count;
  ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VmaAllocationCreateInfo iaci{};
  iaci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

  GpuTex tex{};
  tex.width = base_w;
  tex.height = base_h;
  tex.is_srgb = blocks.is_srgb;
  if (vmaCreateImage(allocator_, &ici, &iaci, &tex.image, &tex.alloc, nullptr) != VK_SUCCESS) {
    if (!use_inband) vmaDestroyBuffer(allocator_, staging, st_alloc);
    return false;
  }

  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = tex.image;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = fmt;
  vci.components = {map_swizzle(blocks.swizzle[0]), map_swizzle(blocks.swizzle[1]), map_swizzle(blocks.swizzle[2]),
                    map_swizzle(blocks.swizzle[3])};
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, mip_count, 0u, 1u};
  if (vkCreateImageView(device_, &vci, nullptr, &tex.view) != VK_SUCCESS) {
    destroy_tex(tex);
    if (!use_inband) vmaDestroyBuffer(allocator_, staging, st_alloc);
    return false;
  }

  if (use_inband) {
    record_image_upload_barriers_and_copies(preupload_cmd_, staging, tex.image, copies.data(),
                                            static_cast<uint32_t>(copies.size()), mip_count);
    ++inband_rgba_uploads_;
    out = tex;
    return true;
  }
  const bool ok = submit_block_upload(device_, upload_pool_, queue_, queue_mutex_, queue_hooks_, oneshot_submits_,
                                      staging, tex.image, copies, mip_count);
  vmaDestroyBuffer(allocator_, staging, st_alloc);
  if (!ok) {
    destroy_tex(tex);
    return false;
  }
  out = tex;
  return true;
}

bool ShiftFixedFuncUiExecutor::upload_rgba_image_inband(VkCommandBuffer cmd, uint32_t w, uint32_t h,
                                                        std::span<const uint8_t> pixels, VkFormat fmt, GpuTex& out) {
  const uint32_t bpp = (fmt == VK_FORMAT_R8_UNORM) ? 1u : 4u;
  const size_t bytes = size_t(w) * size_t(h) * bpp;
  if (!cmd || in_render_pass_ || exec_slot_ >= kTotalSlots || w == 0u || h == 0u || pixels.size() < bytes) {
    return false;
  }
  size_t st_off = 0u;
  if (!ensure_buf_space(exec_slot_, staging_[exec_slot_], bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 16u, st_off)) {
    return false;
  }
  std::memcpy(static_cast<uint8_t*>(staging_[exec_slot_].mapped) + st_off, pixels.data(), bytes);
  vmaFlushAllocation(allocator_, staging_[exec_slot_].alloc, st_off, bytes);
  GpuTex tex{};
  if (!create_sampled_image(w, h, fmt, tex)) return false;
  VkBufferImageCopy reg{};
  reg.bufferOffset = st_off;
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.imageExtent = {w, h, 1u};
  record_image_upload_barriers_and_copies(cmd, staging_[exec_slot_].buffer, tex.image, &reg, 1u, 1u);
  if (out.image || out.view) retire_tex(exec_slot_, out);
  out = tex;
  ++inband_rgba_uploads_;
  return true;
}

void ShiftFixedFuncUiExecutor::set_async_xds_decode(bool enable) {
  ui4_ff_exec_cache::set_async_xds_enabled(this, enable, vfs_, asset_codecs_, bc_supported_);
}

void ShiftFixedFuncUiExecutor::drain_async_xds_uploads() {
  if (!ui4_ff_exec_cache::is_async_xds_enabled(this)) return;
#ifdef __ANDROID__
  constexpr size_t kMaxUploadsPerFrame = 2u;
  constexpr size_t kMaxUploadBytesPerFrame = 512u * 1024u;
#else
  constexpr size_t kMaxUploadsPerFrame = 12u;
  constexpr size_t kMaxUploadBytesPerFrame = 4u * 1024u * 1024u;
#endif
  std::vector<Ui4DecodedXdsResult> ready;
  ui4_ff_exec_cache::drain_async_xds(this, kMaxUploadsPerFrame, kMaxUploadBytesPerFrame, ready);
  for (const auto& res : ready) {
    if (vfs_textures_.find(res.norm_path) != vfs_textures_.end()) continue;
    if (!res.ok) {
      missing_vfs_textures_[res.norm_path] = true;
      for (const auto& rp : res.raw_aliases) {
        ui4_ff_exec_cache::store_raw_xds(this, rp, VK_NULL_HANDLE, false, true);
      }
      shift::core::render_session_ledger().record_in_context(6u, res.norm_path, "missing_vfs_xds");
      continue;
    }
    GpuTex tex{};
    bool uploaded = false;
    if (res.has_blocks) {
      uploaded = upload_xds_blocks_tex(res.blocks, tex);
    } else if (res.width > 0u && res.height > 0u && !res.rgba.empty()) {
      uploaded = upload_rgba_image(res.width, res.height, res.rgba, VK_FORMAT_R8G8B8A8_UNORM, tex);
    }
    if (!uploaded || !tex.view) {
      ++stats_.unresolved_textures;
      continue;
    }
    tex.is_srgb = res.is_srgb;
    const VkImageView view = tex.view;
    vfs_textures_.emplace(res.norm_path, tex);
    for (const auto& rp : res.raw_aliases) {
      ui4_ff_exec_cache::store_raw_xds(this, rp, view, res.is_srgb, false);
    }
  }
}

VkImageView ShiftFixedFuncUiExecutor::resolve_vfs_xds_miss(std::string_view raw_path, const std::string& norm,
                                                           bool pass_gamma2, bool* out_is_pwl_srgb) {
  if (ui4_ff_exec_cache::is_async_xds_enabled(this) && vfs_) {
    ui4_ff_exec_cache::enqueue_async_xds(this, norm, raw_path);
    if (out_is_pwl_srgb) *out_is_pwl_srgb = false;
    return transparent_tex_.view ? transparent_tex_.view : white_tex_.view;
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
  if (out_is_pwl_srgb) *out_is_pwl_srgb = pass_gamma2 && xds_srgb;
  const VkImageView view = tex.view;
  vfs_textures_.emplace(norm, tex);
  ui4_ff_exec_cache::store_raw_xds(this, raw_path, view, xds_srgb, false);
  return view;
}

void ShiftFixedFuncUiExecutor::preupload_stream_textures(VkCommandBuffer cmd,
                                                         const ShiftUi4FixedFuncCommandStream& stream) {
  ui4_ff_exec_cache::clear_preuploaded_uploads(this);
  if (!cmd || !stream.command_bytes || stream.command_bytes_size == 0u) return;
  preupload_cmd_ = cmd;
  drain_async_xds_uploads();
  if (vfont_cache_.cjk_atlas_dirty()) sync_cjk_atlas_gpu();

  // Count per-stable_id inline RGBA uploads so single-occurrence uploads run in-band BEFORE
  // any render pass starts (zero mid-pass vkCmdEndRendering / LOAD_OP_LOAD breaks).
  std::unordered_map<uint64_t, uint32_t> rgba_id_counts;
  {
    size_t scan = 0u;
    for (uint32_t ci = 0u; ci < stream.command_count && scan + sizeof(ShiftUi4CmdHeader) <= stream.command_bytes_size;
         ++ci) {
      ShiftUi4CmdHeader hdr{};
      std::memcpy(&hdr, stream.command_bytes + scan, sizeof(hdr));
      if (hdr.total_bytes < sizeof(ShiftUi4CmdHeader) || scan + hdr.total_bytes > stream.command_bytes_size) break;
      if (hdr.opcode == SHIFT_UI4_CMD_UPLOAD_RGBA_TEX && hdr.total_bytes >= sizeof(ShiftUi4CmdUploadRgbaTex)) {
        uint64_t sid = 0u;
        std::memcpy(&sid, stream.command_bytes + scan + offsetof(ShiftUi4CmdUploadRgbaTex, stable_id), sizeof(sid));
        if (sid != 0u) ++rgba_id_counts[sid];
      }
      scan += hdr.total_bytes;
    }
  }

  bool cur_gamma2 = true;
  bool cur_fm3_snap = false;
  thread_local std::unordered_set<std::string_view> seen_paths;
  seen_paths.clear();
  size_t cursor = 0u;
  for (uint32_t ci = 0u; ci < stream.command_count && cursor + sizeof(ShiftUi4CmdHeader) <= stream.command_bytes_size;
       ++ci) {
    ShiftUi4CmdHeader hdr{};
    std::memcpy(&hdr, stream.command_bytes + cursor, sizeof(hdr));
    if (hdr.total_bytes < sizeof(ShiftUi4CmdHeader) || cursor + hdr.total_bytes > stream.command_bytes_size) break;
    const uint8_t* rec = stream.command_bytes + cursor;
    cursor += hdr.total_bytes;
    if (hdr.opcode == SHIFT_UI4_CMD_BEGIN_PASS && hdr.total_bytes >= sizeof(ShiftUi4CmdBeginPass)) {
      ShiftUi4CmdBeginPass bp{};
      std::memcpy(&bp, rec, sizeof(bp));
      cur_gamma2 = bp.gamma2_encode != 0u;
      cur_fm3_snap = bp.fm3_pixel_snap != 0u;
    } else if (hdr.opcode == SHIFT_UI4_CMD_UPLOAD_RGBA_TEX && hdr.total_bytes >= sizeof(ShiftUi4CmdUploadRgbaTex)) {
      ShiftUi4CmdUploadRgbaTex u{};
      std::memcpy(&u, rec, sizeof(u));
      const size_t px_bytes = size_t(u.width) * size_t(u.height) * 4u;
      const bool valid = u.stable_id != 0u && u.width > 0u && u.height > 0u && u.width <= SHIFT_UI4_MAX_UPLOAD_DIM &&
                         u.height <= SHIFT_UI4_MAX_UPLOAD_DIM && sizeof(u) + px_bytes <= hdr.total_bytes;
      if (valid && rgba_id_counts[u.stable_id] == 1u) {
        exec_upload_rgba_tex(cmd, rec, hdr.total_bytes);
        ui4_ff_exec_cache::mark_preuploaded_upload(this, ci);
      }
    } else if (hdr.opcode == SHIFT_UI4_CMD_DRAW_TEXT && hdr.total_bytes >= sizeof(ShiftUi4CmdDrawText)) {
      ShiftUi4CmdDrawText d{};
      std::memcpy(&d, rec, sizeof(d));
      size_t off = sizeof(ShiftUi4CmdDrawText);
      if (off + d.font_name_bytes <= hdr.total_bytes) {
        const std::string_view fname(reinterpret_cast<const char*>(rec + off), d.font_name_bytes);
        off = (off + d.font_name_bytes + 3u) & ~size_t(3u);
        if (off + size_t(d.utf16_chars) * 2u <= hdr.total_bytes) {
          std::span<const uint16_t> u16(reinterpret_cast<const uint16_t*>(rec + off), d.utf16_chars);
          (void)ui4_ff_exec_cache::get_or_build_text_mesh(this, vfont_cache_, vfont_cache_.font_generation(), d, fname,
                                                          u16, cur_gamma2, d.proj[5] > 0.0f, cur_fm3_snap);
        }
      }
    } else if (hdr.opcode == SHIFT_UI4_CMD_DRAW_FF_MESH && hdr.total_bytes >= sizeof(ShiftUi4CmdDrawFfMesh)) {
      ShiftUi4CmdDrawFfMesh d{};
      std::memcpy(&d, rec, sizeof(d));
      const uint32_t nl = std::min(d.light_count, SHIFT_UI4_MAX_LIGHTS);
      const uint32_t ns = std::min(d.stage_count, SHIFT_UI4_MAX_STAGES);
      size_t off = sizeof(ShiftUi4CmdDrawFfMesh) + size_t(nl) * sizeof(ShiftUi4FixedFuncLight);
      const size_t sb = size_t(ns) * sizeof(ShiftUi4TexStageState);
      const size_t pb = size_t(ns) * sizeof(uint32_t);
      if (off + sb + pb > hdr.total_bytes) continue;
      const auto* stages = reinterpret_cast<const ShiftUi4TexStageState*>(rec + off);
      const auto* lens = reinterpret_cast<const uint32_t*>(rec + off + sb);
      size_t poff = off + sb + pb;
      for (uint32_t s = 0u; s < ns; ++s) {
        if (poff + lens[s] > hdr.total_bytes) break;
        const std::string_view sp(reinterpret_cast<const char*>(rec + poff), lens[s]);
        poff += lens[s];
        ShiftUi4TexStageState st{};
        std::memcpy(&st, &stages[s], sizeof(st));
        if (st.tex.kind == 1u && (sp.empty() || seen_paths.insert(sp).second))
          (void)resolve_texture_view(st.tex, sp, false, nullptr);
      }
    } else if (hdr.opcode == SHIFT_UI4_CMD_DRAW_OVERLAY && hdr.total_bytes >= sizeof(ShiftUi4CmdDrawOverlay)) {
      ShiftUi4CmdDrawOverlay d{};
      std::memcpy(&d, rec, sizeof(d));
      if (sizeof(d) + d.tex_path_bytes <= hdr.total_bytes && d.tex.kind == 1u) {
        const std::string_view sp(reinterpret_cast<const char*>(rec + sizeof(d)), d.tex_path_bytes);
        if (sp.empty() || seen_paths.insert(sp).second) (void)resolve_texture_view(d.tex, sp, false, nullptr);
      }
    } else if (hdr.opcode == SHIFT_UI4_CMD_MAP_DRAW && hdr.total_bytes >= sizeof(ShiftUi4CmdMapDraw)) {
      ShiftUi4CmdMapDraw md{};
      std::memcpy(&md, rec, sizeof(md));
      if (sizeof(md) + md.tex_path_bytes <= hdr.total_bytes && md.tex.kind == 1u) {
        const std::string_view sp(reinterpret_cast<const char*>(rec + sizeof(md)), md.tex_path_bytes);
        if (sp.empty() || seen_paths.insert(sp).second) (void)resolve_texture_view(md.tex, sp, true, nullptr);
      }
    }
  }
  if (vfont_cache_.cjk_atlas_dirty()) sync_cjk_atlas_gpu();
  preupload_cmd_ = VK_NULL_HANDLE;
  stats_ = {};
}

bool ShiftFixedFuncUiExecutor::upload_external_rgba_cmd(VkCommandBuffer cmd, uint64_t stable_id, uint32_t width,
                                                        uint32_t height, std::span<const uint8_t> rgba,
                                                        VkImageView* out_view, bool is_srgb) {
  if (!initialized_ || stable_id == 0u || width == 0u || height == 0u) return false;
  const size_t bytes = size_t(width) * size_t(height) * 4u;
  if (rgba.size() < bytes) return false;
  if (cmd == VK_NULL_HANDLE || in_render_pass_ || exec_slot_ >= kTotalSlots) {
    return upload_external_rgba(stable_id, width, height, rgba, out_view);
  }
  if (auto cit = cached_textures_.find(stable_id); cit != cached_textures_.end()) {
    retire_tex(exec_slot_, cit->second);
    cached_textures_.erase(cit);
  }
  auto& ring = dynamic_textures_[stable_id];
  const uint32_t idx = ring.cursor;
  ring.cursor = (ring.cursor + 1u) % kFrameSlots;
  auto& gt = ring.slots[idx];
  if (!gt.image || !gt.view || gt.width != width || gt.height != height) {
    if (gt.image || gt.view) retire_tex(exec_slot_, gt);
    if (!create_sampled_image(width, height, VK_FORMAT_R8G8B8A8_UNORM, gt)) return false;
    ring.layouts[idx] = VK_IMAGE_LAYOUT_UNDEFINED;
  }
  gt.is_srgb = is_srgb;
  ring.is_srgb = is_srgb;
  size_t st_off = 0u;
  if (!ensure_buf_space(exec_slot_, staging_[exec_slot_], bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 16u, st_off)) {
    return false;
  }
  std::memcpy(static_cast<uint8_t*>(staging_[exec_slot_].mapped) + st_off, rgba.data(), bytes);
  vmaFlushAllocation(allocator_, staging_[exec_slot_].alloc, st_off, bytes);

  const VkImageLayout old_layout = ring.layouts[idx];
  const bool was_sampled = (old_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  VkImageMemoryBarrier2 b0{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b0.srcStageMask = was_sampled ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  b0.srcAccessMask = was_sampled ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE;
  b0.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b0.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b0.oldLayout = old_layout;
  b0.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b0.image = gt.image;
  b0.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo d0{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d0.imageMemoryBarrierCount = 1u;
  d0.pImageMemoryBarriers = &b0;
  vkCmdPipelineBarrier2(cmd, &d0);

  VkBufferImageCopy reg{};
  reg.bufferOffset = st_off;
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.imageExtent = {width, height, 1u};
  vkCmdCopyBufferToImage(cmd, staging_[exec_slot_].buffer, gt.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &reg);

  VkImageMemoryBarrier2 b1{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b1.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b1.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b1.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  b1.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  b1.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b1.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b1.image = gt.image;
  b1.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo d1{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d1.imageMemoryBarrierCount = 1u;
  d1.pImageMemoryBarriers = &b1;
  vkCmdPipelineBarrier2(cmd, &d1);

  ring.layouts[idx] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  external_textures_[stable_id] = gt.view;
  if (out_view) *out_view = gt.view;
  ++inband_rgba_uploads_;
  return true;
}

bool ShiftFixedFuncUiExecutor::upload_external_rgba_subrect_cmd(VkCommandBuffer cmd, uint64_t stable_id,
                                                                uint32_t canvas_w, uint32_t canvas_h, uint32_t dst_x,
                                                                uint32_t dst_y, uint32_t sub_w, uint32_t sub_h,
                                                                std::span<const uint8_t> sub_rgba,
                                                                VkImageView* out_view, bool is_srgb) {
  if (!initialized_ || stable_id == 0u || canvas_w == 0u || canvas_h == 0u || sub_w == 0u || sub_h == 0u ||
      dst_x + sub_w > canvas_w || dst_y + sub_h > canvas_h) {
    return false;
  }
  const size_t bytes = size_t(sub_w) * size_t(sub_h) * 4u;
  if (sub_rgba.size() < bytes) return false;
  if (cmd == VK_NULL_HANDLE || in_render_pass_ || exec_slot_ >= kTotalSlots) {
    std::vector<uint8_t> full(size_t(canvas_w) * size_t(canvas_h) * 4u, 0u);
    for (uint32_t y = 0u; y < sub_h; ++y) {
      std::memcpy(full.data() + (size_t(dst_y + y) * canvas_w + dst_x) * 4u, sub_rgba.data() + size_t(y) * sub_w * 4u,
                  size_t(sub_w) * 4u);
    }
    return upload_external_rgba(stable_id, canvas_w, canvas_h, full, out_view);
  }
  if (auto cit = cached_textures_.find(stable_id); cit != cached_textures_.end()) {
    retire_tex(exec_slot_, cit->second);
    cached_textures_.erase(cit);
  }
  auto& ring = dynamic_textures_[stable_id];
  const uint32_t idx = ring.cursor;
  ring.cursor = (ring.cursor + 1u) % kFrameSlots;
  auto& gt = ring.slots[idx];
  const std::array<uint32_t, 4> want_rect{dst_x, dst_y, sub_w, sub_h};
  bool need_clear = false;
  if (!gt.image || !gt.view || gt.width != canvas_w || gt.height != canvas_h) {
    if (gt.image || gt.view) retire_tex(exec_slot_, gt);
    if (!create_sampled_image(canvas_w, canvas_h, VK_FORMAT_R8G8B8A8_UNORM, gt)) return false;
    ring.layouts[idx] = VK_IMAGE_LAYOUT_UNDEFINED;
    need_clear = true;
  } else if (ring.subrects[idx] != want_rect) {
    need_clear = true;
  }
  gt.is_srgb = is_srgb;
  ring.is_srgb = is_srgb;
  ring.subrects[idx] = want_rect;

  size_t st_off = 0u;
  if (!ensure_buf_space(exec_slot_, staging_[exec_slot_], bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 16u, st_off)) {
    return false;
  }
  std::memcpy(static_cast<uint8_t*>(staging_[exec_slot_].mapped) + st_off, sub_rgba.data(), bytes);
  vmaFlushAllocation(allocator_, staging_[exec_slot_].alloc, st_off, bytes);

  const VkImageLayout old_layout = ring.layouts[idx];
  const bool was_sampled = (old_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  VkImageMemoryBarrier2 b0{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b0.srcStageMask = was_sampled ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  b0.srcAccessMask = was_sampled ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE;
  b0.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b0.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b0.oldLayout = old_layout;
  b0.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b0.image = gt.image;
  b0.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo d0{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d0.imageMemoryBarrierCount = 1u;
  d0.pImageMemoryBarriers = &b0;
  vkCmdPipelineBarrier2(cmd, &d0);

  if (need_clear) {
    const VkClearColorValue zero{{0.0f, 0.0f, 0.0f, 0.0f}};
    const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vkCmdClearColorImage(cmd, gt.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1u, &rng);
    VkImageMemoryBarrier2 bc{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    bc.srcStageMask = VK_PIPELINE_STAGE_2_CLEAR_BIT;
    bc.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    bc.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    bc.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    bc.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    bc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    bc.image = gt.image;
    bc.subresourceRange = rng;
    VkDependencyInfo dc{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dc.imageMemoryBarrierCount = 1u;
    dc.pImageMemoryBarriers = &bc;
    vkCmdPipelineBarrier2(cmd, &dc);
  }

  VkBufferImageCopy reg{};
  reg.bufferOffset = st_off;
  reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 0u, 1u};
  reg.imageOffset = {int32_t(dst_x), int32_t(dst_y), 0};
  reg.imageExtent = {sub_w, sub_h, 1u};
  vkCmdCopyBufferToImage(cmd, staging_[exec_slot_].buffer, gt.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &reg);

  VkImageMemoryBarrier2 b1{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b1.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
  b1.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
  b1.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  b1.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
  b1.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b1.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b1.image = gt.image;
  b1.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkDependencyInfo d1{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d1.imageMemoryBarrierCount = 1u;
  d1.pImageMemoryBarriers = &b1;
  vkCmdPipelineBarrier2(cmd, &d1);

  ring.layouts[idx] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  external_textures_[stable_id] = gt.view;
  if (out_view) *out_view = gt.view;
  ++inband_rgba_uploads_;
  return true;
}

}  // namespace carview
