// Native WMV9 / WMA Pro FMV playback + Vulkan staging/blit onto borrowed target.
#include "forzatech_fmv_bridge.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include <vk_mem_alloc.h>

#include "forzatech_context_internal.h"
#include "shift/vfs/vfs.h"

namespace carview {

namespace {

void transition_img(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l, VkAccessFlags src_a,
                    VkAccessFlags dst_a, VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = src_a;
  b.dstAccessMask = dst_a;
  b.oldLayout = old_l;
  b.newLayout = new_l;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdPipelineBarrier(cmd, src_s, dst_s, 0, 0, nullptr, 0, nullptr, 1, &b);
}

}  // namespace

bool BorrowedVulkanBridge::ensure_fmv_resources(Renderer& r, FmvBlitState& st, uint32_t w, uint32_t h,
                                                std::string& error) {
  if (st.src_image != VK_NULL_HANDLE && st.width == w && st.height == h) return true;
  if (st.src_image != VK_NULL_HANDLE) {
    r.wait_idle();
    BorrowedVulkanBridge::shutdown_fmv_blit(r, st);
  }
  const VkDeviceSize bytes = VkDeviceSize(w) * VkDeviceSize(h) * 4u;
  for (uint32_t i = 0; i < Renderer::kFramesInFlight; ++i) {
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = bytes;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo ainfo{};
    if (vmaCreateBuffer(r.allocator_, &bci, &aci, &st.staging[i].buffer, &st.staging[i].allocation, &ainfo) !=
        VK_SUCCESS) {
      error = "failed to create FMV staging buffer";
      BorrowedVulkanBridge::shutdown_fmv_blit(r, st);
      return false;
    }
    st.staging[i].size = bytes;
    st.mapped[i] = ainfo.pMappedData;
  }
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = VK_FORMAT_R8G8B8A8_UNORM;
  ici.extent = {w, h, 1};
  ici.mipLevels = 1;
  ici.arrayLayers = 1;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VmaAllocationCreateInfo iaci{};
  iaci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  if (vmaCreateImage(r.allocator_, &ici, &iaci, &st.src_image, &st.src_alloc, nullptr) != VK_SUCCESS) {
    error = "failed to create FMV transfer image";
    BorrowedVulkanBridge::shutdown_fmv_blit(r, st);
    return false;
  }
  st.width = w;
  st.height = h;
  st.src_initialized = false;
  return true;
}

bool BorrowedVulkanBridge::blit_rgba_to_target(Renderer& r, FmvBlitState& st, const uint8_t* rgba, uint32_t src_w,
                                               uint32_t src_h, const ShiftRenderTargetDesc& target,
                                               std::string& error) {
  if (!r.allocator_ || !target.cmd || !target.color_image || target.width == 0u || target.height == 0u) {
    error = "invalid FMV render target";
    return false;
  }
  auto cmd = reinterpret_cast<VkCommandBuffer>(target.cmd);
  auto dst_img = reinterpret_cast<VkImage>(target.color_image);
  const auto final_layout = static_cast<VkImageLayout>(target.color_final_layout);
  transition_img(cmd, dst_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                 VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  const VkClearColorValue black{{0.0f, 0.0f, 0.0f, 1.0f}};
  const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdClearColorImage(cmd, dst_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);

  if (rgba && src_w > 0u && src_h > 0u && ensure_fmv_resources(r, st, src_w, src_h, error)) {
    const uint32_t idx = st.slot++ % Renderer::kFramesInFlight;
    const size_t bytes = size_t(src_w) * size_t(src_h) * 4u;
    if (st.mapped[idx]) {
      std::memcpy(st.mapped[idx], rgba, bytes);
      vmaFlushAllocation(r.allocator_, st.staging[idx].allocation, 0, bytes);
    }
    transition_img(cmd, st.src_image,
                   st.src_initialized ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, st.src_initialized ? VK_ACCESS_TRANSFER_READ_BIT : 0,
                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {src_w, src_h, 1};
    vkCmdCopyBufferToImage(cmd, st.staging[idx].buffer, st.src_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    transition_img(cmd, st.src_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_TRANSFER_BIT);
    st.src_initialized = true;

    const float src_aspect = float(src_w) / float(src_h);
    const float dst_aspect = float(target.width) / float(target.height);
    int32_t dx0 = 0, dy0 = 0, dx1 = int32_t(target.width), dy1 = int32_t(target.height);
    if (src_aspect > dst_aspect + 0.005f) {
      const int32_t h_fit = std::max(1, int32_t(float(target.width) / src_aspect));
      dy0 = (int32_t(target.height) - h_fit) / 2;
      dy1 = dy0 + h_fit;
    } else if (src_aspect + 0.005f < dst_aspect) {
      const int32_t w_fit = std::max(1, int32_t(float(target.height) * src_aspect));
      dx0 = (int32_t(target.width) - w_fit) / 2;
      dx1 = dx0 + w_fit;
    }
    VkImageBlit blit{};
    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {int32_t(src_w), int32_t(src_h), 1};
    blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.dstOffsets[0] = {dx0, dy0, 0};
    blit.dstOffsets[1] = {dx1, dy1, 1};
    vkCmdBlitImage(cmd, st.src_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst_img,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
  }

  transition_img(cmd, dst_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, final_layout, VK_ACCESS_TRANSFER_WRITE_BIT,
                 VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  return true;
}

void BorrowedVulkanBridge::shutdown_fmv_blit(Renderer& r, FmvBlitState& st) {
  if (!r.allocator_) return;
  for (uint32_t i = 0; i < Renderer::kFramesInFlight; ++i) {
    if (st.staging[i].buffer != VK_NULL_HANDLE) {
      vmaDestroyBuffer(r.allocator_, st.staging[i].buffer, st.staging[i].allocation);
      st.staging[i] = {};
      st.mapped[i] = nullptr;
    }
  }
  if (st.src_image != VK_NULL_HANDLE) {
    vmaDestroyImage(r.allocator_, st.src_image, st.src_alloc);
    st.src_image = VK_NULL_HANDLE;
    st.src_alloc = VK_NULL_HANDLE;
  }
  st.width = st.height = 0;
  st.src_initialized = false;
}

}  // namespace carview

namespace shift::forzatech_render {

void ForzaTechFmvBridge::cleanup_temp_file_locked() {
  if (temp_vfs_file_.empty()) return;
  std::error_code ec;
  std::filesystem::remove(temp_vfs_file_, ec);
  temp_vfs_file_.clear();
}

bool ForzaTechFmvBridge::open_file(const char* path_utf8, const char* language, uint32_t target_w, uint32_t target_h,
                                   bool loop, std::string& error) {
  std::lock_guard<std::mutex> lock(mu_);
  player_.close();
  cleanup_temp_file_locked();
  open_ = false;
  if (!path_utf8 || !path_utf8[0]) {
    error = "empty FMV path";
    return false;
  }
  const std::filesystem::path p = std::filesystem::u8path(path_utf8);
  const std::string lang = (language && language[0]) ? std::string(language) : std::string("EN");
  const int w = (target_w >= 64u && target_w <= 3840u) ? int(target_w) : 1280;
  const int h = (target_h >= 64u && target_h <= 2160u) ? int(target_h) : 720;
  if (!player_.open(p, lang, w, h, &error, loop)) return false;
  open_ = true;
  return true;
}

bool ForzaTechFmvBridge::open_vfs(const shift::vfs::VirtualFileSystem& vfs, const char* vpath_utf8,
                                  const char* language, uint32_t target_w, uint32_t target_h, bool loop,
                                  std::string& error) {
  std::lock_guard<std::mutex> lock(mu_);
  player_.close();
  cleanup_temp_file_locked();
  open_ = false;
  if (!vpath_utf8 || !vpath_utf8[0]) {
    error = "empty VFS FMV path";
    return false;
  }
  const std::string lang = (language && language[0]) ? std::string(language) : std::string("EN");
  const int w = (target_w >= 64u && target_w <= 3840u) ? int(target_w) : 1280;
  const int h = (target_h >= 64u && target_h <= 2160u) ? int(target_h) : 720;
  if (auto host_p = vfs.resolve_host_path(vpath_utf8)) {
    if (!player_.open(*host_p, lang, w, h, &error, loop)) return false;
    open_ = true;
    return true;
  }
  std::vector<uint8_t> bytes;
  if (!vfs.read_file(vpath_utf8, bytes, &error) || bytes.empty()) {
    if (error.empty()) error = std::string("VFS FMV not found: ") + vpath_utf8;
    return false;
  }
  static std::atomic<uint64_t> g_seq{0u};
  std::error_code ec;
  const auto ext = std::filesystem::path(vpath_utf8).extension();
  const auto tmp = std::filesystem::temp_directory_path(ec) /
                   ("shift_fmv_" + std::to_string(++g_seq) + (ext.empty() ? ".wmv" : ext.string()));
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out || !out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()))) {
      error = "failed to stage VFS FMV payload";
      return false;
    }
  }
  temp_vfs_file_ = tmp;
  if (!player_.open(tmp, lang, w, h, &error, loop)) {
    cleanup_temp_file_locked();
    return false;
  }
  open_ = true;
  return true;
}

void ForzaTechFmvBridge::close() {
  std::lock_guard<std::mutex> lock(mu_);
  player_.close();
  cleanup_temp_file_locked();
  open_ = false;
}

bool ForzaTechFmvBridge::update(double dt_sec, bool audio_synced, bool& out_finished) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!open_) {
    out_finished = true;
    return false;
  }
  const bool still_active = player_.update(dt_sec, audio_synced);
  out_finished = player_.finished() || !still_active;
  return still_active;
}

int32_t ForzaTechFmvBridge::read_audio_stereo(float* out_interleaved_lr, int32_t frames) {
  if (!out_interleaved_lr || frames <= 0) return 0;
  // FmvPlayer::read_audio is lock-free SPSC; safe to call from the audio worker without mu_.
  if (!player_.active()) return 0;
  return player_.read_audio(out_interleaved_lr, frames);
}

bool ForzaTechFmvBridge::record_frame(carview::Renderer& r, const ShiftRenderTargetDesc& target, std::string& error) {
  std::lock_guard<std::mutex> lock(mu_);
  const auto& frame = player_.current_frame();
  const uint32_t w = (player_.width() > 0) ? uint32_t(player_.width()) : 0u;
  const uint32_t h = (player_.height() > 0) ? uint32_t(player_.height()) : 0u;
  const uint8_t* ptr = (!frame.empty() && frame.size() >= size_t(w) * size_t(h) * 4u) ? frame.data() : nullptr;
  return carview::BorrowedVulkanBridge::blit_rgba_to_target(r, blit_, ptr, w, h, target, error);
}

void ForzaTechFmvBridge::shutdown_gpu(carview::Renderer& r) {
  std::lock_guard<std::mutex> lock(mu_);
  player_.close();
  cleanup_temp_file_locked();
  open_ = false;
  carview::BorrowedVulkanBridge::shutdown_fmv_blit(r, blit_);
}

}  // namespace shift::forzatech_render

extern "C" {

SHIFT_RENDER_API int32_t shift_fmv_open_file(ShiftRenderContext* ctx, const char* path_utf8, const char* language,
                                             uint32_t target_w, uint32_t target_h, uint8_t loop, char* err_buf,
                                             size_t err_cap) {
  if (!ctx || !ctx->fmv || !path_utf8 || !path_utf8[0]) return -1;
  std::string err;
  if (!ctx->fmv->open_file(path_utf8, language, target_w, target_h, loop != 0u, err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

SHIFT_RENDER_API int32_t shift_fmv_open_vfs(ShiftRenderContext* ctx, const char* vpath_utf8, const char* language,
                                            uint32_t target_w, uint32_t target_h, uint8_t loop, char* err_buf,
                                            size_t err_cap) {
  if (!ctx || !ctx->fmv || !vpath_utf8 || !vpath_utf8[0]) return -1;
  std::string err;
  if (!ctx->fmv->open_vfs(ctx->vfs, vpath_utf8, language, target_w, target_h, loop != 0u, err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

SHIFT_RENDER_API void shift_fmv_close(ShiftRenderContext* ctx) {
  if (ctx && ctx->fmv) ctx->fmv->close();
}

SHIFT_RENDER_API int32_t shift_fmv_update(ShiftRenderContext* ctx, double dt_sec, uint8_t audio_synced,
                                          uint8_t* out_finished) {
  if (!ctx || !ctx->fmv) return -1;
  bool fin = true;
  const bool active = ctx->fmv->update(dt_sec, audio_synced != 0u, fin);
  if (out_finished) *out_finished = fin ? 1u : 0u;
  return active ? 1 : 0;
}

SHIFT_RENDER_API int32_t shift_fmv_read_audio_stereo(ShiftRenderContext* ctx, float* out_interleaved_lr,
                                                     int32_t frames) {
  if (!ctx || !ctx->fmv) return 0;
  return ctx->fmv->read_audio_stereo(out_interleaved_lr, frames);
}

SHIFT_RENDER_API int32_t shift_fmv_record_frame(ShiftRenderContext* ctx, const ShiftRenderTargetDesc* target,
                                                char* err_buf, size_t err_cap) {
  if (!ctx || !ctx->fmv || !target) return -1;
  std::string err;
  if (!ctx->fmv->record_frame(ctx->renderer, *target, err)) {
    shift::forzatech_render::copy_error_str(err, err_buf, err_cap);
    return -2;
  }
  return 0;
}

}  // extern "C"
