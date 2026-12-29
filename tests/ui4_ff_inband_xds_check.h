#pragma once
// Headless Vulkan 1.3 test proving newly seen VFS .xds UI4 textures pre-upload in-band
// with zero mid-frame submit_oneshot()/vkWaitForFences() stalls.

#include <volk.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "render/ui4_ff_executor.h"
#include "shift/vfs/vfs.h"
#include "ui4_ff_test_vk.h"

namespace ui4_test {

template <typename CheckFn>
inline void verify_inband_vfs_xds_preupload(HeadlessVk& vk, carview::ShiftFixedFuncUiExecutor& exec, VkImage img,
                                            VkImageView view, uint32_t dim, CheckFn&& check) {
  const auto tmp_root = std::filesystem::temp_directory_path() / "shift_ui4_inband_xds_test";
  std::error_code ec;
  std::filesystem::remove_all(tmp_root, ec);
  std::filesystem::create_directories(tmp_root / "media" / "ui", ec);
  {
    std::ofstream dummy(tmp_root / "media" / "ui" / "inband_cyan.xds", std::ios::binary);
    const uint8_t blob[16]{1, 2, 3, 4};
    dummy.write(reinterpret_cast<const char*>(blob), sizeof(blob));
  }
  shift::vfs::VirtualFileSystem vfs;
  auto dm = shift::vfs::DirectoryMount::open(tmp_root);
  check(dm != nullptr, "in-band VFS XDS DirectoryMount");
  if (!dm) return;
  vfs.mount(dm, shift::vfs::MountLayer::kBaseDisc);
  exec.set_vfs(&vfs);
  carview::Ui4AssetCodecs codecs{};
  codecs.decode_xds = [](std::span<const uint8_t>, uint32_t& ow, uint32_t& oh, std::vector<uint8_t>& out) {
    ow = oh = 4u;
    out.assign(16u * 4u, 0u);
    for (size_t i = 0; i < 16u; ++i) {
      out[i * 4u + 1u] = 220u;
      out[i * 4u + 2u] = 240u;
      out[i * 4u + 3u] = 255u;
    }
    return true;
  };
  exec.set_asset_codecs(std::move(codecs));

  std::vector<uint8_t> sbuf;
  ShiftUi4CmdBeginPass bp{};
  bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
  bp.rt_width = bp.rt_height = dim;
  bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
  bp.clear_argb = 0xFF000000u;
  append_bytes(sbuf, &bp, sizeof(bp));

  ShiftUi4CmdDrawOverlay ov{};
  ov.hdr.opcode = SHIFT_UI4_CMD_DRAW_OVERLAY;
  ov.prim_type = 1u;
  ov.vertex_count = 6u;
  ov.vertex_stride = 32u;
  set_id4(ov.transform);
  ov.uv_scale[0] = ov.uv_scale[1] = 1.0f;
  ov.texture_weight = 1.0f;
  ov.global_alpha = 1.0f;
  ov.rs.cull_mode = 1u;
  ov.tex.kind = 1u;
  const char* tname = "media/ui/inband_cyan.xds";
  ov.tex_path_bytes = uint32_t(std::strlen(tname));
  std::vector<uint8_t> rec;
  append_bytes(rec, &ov, sizeof(ov));
  append_bytes(rec, tname, ov.tex_path_bytes);
  pad4(rec);
  const float vs[6][8] = {{-1, -1, 0, 0, 0, 0, 0, 0}, {1, -1, 0, 0, 0, 0, 1, 0}, {1, 1, 0, 0, 0, 0, 1, 1},
                          {-1, -1, 0, 0, 0, 0, 0, 0}, {1, 1, 0, 0, 0, 0, 1, 1},  {-1, 1, 0, 0, 0, 0, 0, 1}};
  for (int vi = 0; vi < 6; ++vi) {
    const uint32_t white = 0xFFFFFFFFu;
    const uint32_t pad[2]{0u, 0u};
    append_bytes(rec, &vs[vi][0], 12u);
    append_bytes(rec, &white, 4u);
    append_bytes(rec, &vs[vi][6], 8u);
    append_bytes(rec, pad, 8u);
  }
  const uint32_t tb = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &tb, 4u);
  append_bytes(sbuf, rec.data(), rec.size());

  ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, 999u, dim, dim, 0u, {}, 2u, sbuf.data(),
                                    uint32_t(sbuf.size())};
  const uint64_t os0 = exec.oneshot_submit_count();
  const uint64_t ib0 = exec.inband_rgba_upload_count();
  VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cbai.commandPool = vk.pool;
  cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cbai.commandBufferCount = 1u;
  VkCommandBuffer c = VK_NULL_HANDLE;
  vkAllocateCommandBuffers(vk.dev, &cbai, &c);
  VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  vkBeginCommandBuffer(c, &cbi);
  VkImageLayout lay = VK_IMAGE_LAYOUT_UNDEFINED;
  VkPipelineStageFlags2 pst = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  VkAccessFlags2 acc = VK_ACCESS_2_NONE;
  std::string err;
  const bool ok =
      exec.execute_stream(c, img, view, VK_FORMAT_R8G8B8A8_UNORM, lay, pst, acc, dim, dim, 0u, st, false, false, &err);
  vkEndCommandBuffer(c);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &c;
  check(ok && vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE) == VK_SUCCESS, "in-band VFS XDS submit");
  vkQueueWaitIdle(vk.queue);
  vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &c);
  check(exec.oneshot_submit_count() == os0 && exec.inband_rgba_upload_count() == ib0 + 1u,
        "newly seen VFS .xds texture uploads in-band with 0 submit_oneshot stalls");
  std::vector<uint8_t> px;
  const size_t ctr = (size_t(dim / 2u) * dim + dim / 2u) * 4u;
  check(exec.readback_target_rgba(img, lay, dim, dim, px, &err) && px.size() > ctr + 2u && px[ctr] < 10u &&
            px[ctr + 1u] > 200u,
        "NC: in-band VFS .xds texture renders cyan instead of white fallback");
  exec.set_vfs(nullptr);
  std::filesystem::remove_all(tmp_root, ec);
}

}  // namespace ui4_test
