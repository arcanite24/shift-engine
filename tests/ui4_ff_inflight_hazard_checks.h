#pragma once
// Headless Vulkan 1.3 multi-frame in-flight resource hazard stress test (#645 / #640):
// Models unlocked 4K driving (2-3 frames simultaneously in-flight on GPU with rapid
// CUSTOM_MAP external RGBA updates, CJK atlas re-uploads, and RTT resizes).

#include <volk.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "render/ui4_ff_executor.h"
#include "ui4_ff_inband_xds_check.h"
#include "ui4_ff_perf_stall_checks.h"
#include "ui4_ff_test_vk.h"

namespace ui4_test {

inline void ih_append(std::vector<uint8_t>& dst, const void* src, size_t n) {
  const auto* p = static_cast<const uint8_t*>(src);
  dst.insert(dst.end(), p, p + n);
}

inline void ih_pad4(std::vector<uint8_t>& dst) {
  while ((dst.size() & 3u) != 0u) dst.push_back(0u);
}

inline void ih_id4(float m[16]) {
  std::memset(m, 0, sizeof(float) * 16u);
  m[0] = m[5] = m[10] = m[15] = 1.0f;
}

inline std::vector<uint8_t> build_inflight_stress_stream(uint32_t frame_i, uint32_t dim, uint64_t map_id,
                                                         uint64_t rtt_id, uint32_t& out_count) {
  std::vector<uint8_t> buf;
  out_count = 0u;

  // 1. CUSTOM_MAP emitted before BEGIN_PASS (matches retail FH1/FH2 driving HUD).
  ShiftUi4CmdCustomMap cm{};
  cm.hdr = {SHIFT_UI4_CMD_CUSTOM_MAP, sizeof(cm) + sizeof(ShiftUi4CustomMapExt)};
  cm.map_id = 1u;
  cm.viewport[2] = cm.viewport[3] = float(dim);
  cm.alpha = 1.0f;
  ShiftUi4CustomMapExt cme{};
  cme.rtt_stable_id = map_id;
  cme.viewport[2] = cme.viewport[3] = float(dim);
  cme.use_material_vp = 1u;
  ih_append(buf, &cm, sizeof(cm));
  ih_append(buf, &cme, sizeof(cme));
  ++out_count;

  // 2. Offscreen RTT pass that resizes on frame 5 and frame 13 to catch immediate destroy_target hazards.
  ShiftUi4CmdBeginPass rbp{};
  rbp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(rbp)};
  rbp.rt_target_id = rtt_id;
  rbp.rt_width = (frame_i >= 5u && frame_i < 13u) ? 48u : 32u;
  rbp.rt_height = 32u;
  rbp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
  rbp.clear_argb = 0xFF102030u;
  ih_append(buf, &rbp, sizeof(rbp));
  ++out_count;

  ShiftUi4CmdEndPass ep{};
  ep.hdr = {SHIFT_UI4_CMD_END_PASS, sizeof(ep)};
  ih_append(buf, &ep, sizeof(ep));
  ++out_count;

  // 3. Main pass sampling CUSTOM_MAP (kind=6) + rendering dynamic CJK glyph text.
  ShiftUi4CmdBeginPass mbp{};
  mbp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(mbp)};
  mbp.rt_width = mbp.rt_height = dim;
  mbp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
  mbp.clear_argb = 0xFF000000u;
  ih_append(buf, &mbp, sizeof(mbp));
  ++out_count;

  ShiftUi4CmdDrawFfMesh dm{};
  dm.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  ih_id4(dm.world);
  ih_id4(dm.view);
  ih_id4(dm.proj);
  dm.material.emissive[0] = dm.material.emissive[1] = dm.material.emissive[2] = 1.0f;
  dm.material.diffuse[3] = dm.material.ambient[3] = dm.material.opacity = 1.0f;
  dm.material.is_linear_input = 1u;
  dm.rs.cull_mode = 1u;
  dm.rs.viewport[2] = dm.rs.viewport[3] = float(dim);
  dm.rs.viewport[5] = 1.0f;
  dm.stage_count = 1u;
  dm.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  dm.vertex_count = 6u;
  dm.vertex_stride = 32u;
  ShiftUi4TexStageState st{};
  ih_id4(st.uv_transform);
  st.color_stage[0] = st.alpha_stage[0] = 4.0f;
  st.color_stage[1] = st.alpha_stage[1] = 2.0f;
  st.saturation = 1.0f;
  st.addr_u = st.addr_v = 2u;
  st.tex.kind = 6u;
  st.tex.stable_id = map_id;
  const uint32_t plen = 0u;
  const float verts[6][8] = {
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {1.0f, -1.0f, 0, 0, 0, 1, 1, 0}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},  {-1.0f, 1.0f, 0, 0, 0, 1, 0, 1},
  };
  std::vector<uint8_t> rec;
  ih_append(rec, &dm, sizeof(dm));
  ih_append(rec, &st, sizeof(st));
  ih_append(rec, &plen, sizeof(plen));
  ih_pad4(rec);
  ih_append(rec, verts, sizeof(verts));
  ih_pad4(rec);
  const uint32_t dtotal = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &dtotal, 4u);
  ih_append(buf, rec.data(), rec.size());
  ++out_count;

  // 4. CJK draw that adds a new glyph every 4 frames -> triggers sync_cjk_atlas_gpu() while prior frames are in-flight.
  ShiftUi4CmdDrawText dt{};
  dt.hdr.opcode = SHIFT_UI4_CMD_DRAW_TEXT;
  ih_id4(dt.world);
  ih_id4(dt.view);
  ih_id4(dt.proj);
  dt.rs.cull_mode = 1u;
  dt.rs.viewport[2] = dt.rs.viewport[3] = float(dim);
  dt.rs.viewport[5] = 1.0f;
  dt.color_argb = 0xFFFFFFFFu;
  dt.size_px = 16.0f;
  const char fname[] = "TestFont";
  dt.font_name_bytes = 8u;
  dt.utf16_chars = 1u;
  const uint16_t cp = static_cast<uint16_t>(0x6600u + (frame_i / 4u));
  std::vector<uint8_t> trec;
  ih_append(trec, &dt, sizeof(dt));
  ih_append(trec, fname, 8u);
  ih_pad4(trec);
  ih_append(trec, &cp, sizeof(cp));
  ih_pad4(trec);
  const uint32_t ttotal = uint32_t(trec.size());
  std::memcpy(trec.data() + 4u, &ttotal, 4u);
  ih_append(buf, trec.data(), trec.size());
  ++out_count;

  ih_append(buf, &ep, sizeof(ep));
  ++out_count;
  return buf;
}

struct InflightRingResources {
  static constexpr uint32_t kDim = 64u;
  static constexpr uint32_t kInFlight = 3u;
  std::array<VkImage, kInFlight> imgs{};
  std::array<VkImageView, kInFlight> views{};
  std::array<VmaAllocation, kInFlight> allocs{};
  std::array<VkImageLayout, kInFlight> layouts{};
  std::array<VkCommandBuffer, kInFlight> cmds{};
  std::array<VkFence, kInFlight> fences{};

  template <typename CheckFn>
  void init(HeadlessVk& vk, CheckFn&& check) {
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8B8A8_UNORM;
    ici.extent = {kDim, kDim, 1u};
    ici.mipLevels = ici.arrayLayers = 1u;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    for (uint32_t i = 0u; i < kInFlight; ++i) {
      layouts[i] = VK_IMAGE_LAYOUT_UNDEFINED;
      check(vmaCreateImage(vk.alloc, &ici, &aci, &imgs[i], &allocs[i], nullptr) == VK_SUCCESS,
            "inflight stress create target image");
      VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      vci.image = imgs[i];
      vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
      vci.format = VK_FORMAT_R8G8B8A8_UNORM;
      vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
      check(vkCreateImageView(vk.dev, &vci, nullptr, &views[i]) == VK_SUCCESS, "inflight stress create target view");
      VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
      cbai.commandPool = vk.pool;
      cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
      cbai.commandBufferCount = 1u;
      check(vkAllocateCommandBuffers(vk.dev, &cbai, &cmds[i]) == VK_SUCCESS, "inflight stress alloc cmd");
      VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
      fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
      check(vkCreateFence(vk.dev, &fci, nullptr, &fences[i]) == VK_SUCCESS, "inflight stress create fence");
    }
  }

  void shutdown(HeadlessVk& vk) {
    for (uint32_t i = 0u; i < kInFlight; ++i) {
      vkDestroyFence(vk.dev, fences[i], nullptr);
      vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &cmds[i]);
      vkDestroyImageView(vk.dev, views[i], nullptr);
      vmaDestroyImage(vk.alloc, imgs[i], allocs[i]);
    }
  }
};

struct MockUi4QueueLock {
  int locks = 0;
  int unlocks = 0;
  int depth = 0;
  int max_depth = 0;
  static void lock_fn(void* u, uint32_t) {
    auto* s = static_cast<MockUi4QueueLock*>(u);
    ++s->locks;
    if (++s->depth > s->max_depth) s->max_depth = s->depth;
  }
  static void unlock_fn(void* u, uint32_t) {
    auto* s = static_cast<MockUi4QueueLock*>(u);
    ++s->unlocks;
    --s->depth;
  }
};

template <typename CheckFn>
inline void run_inflight_batch_phase(HeadlessVk& vk, carview::ShiftFixedFuncUiExecutor& exec,
                                     InflightRingResources& ring, uint32_t frames, uint32_t seq_offset, uint64_t map_id,
                                     uint64_t rtt_id, uint32_t& cur_frame, size_t& peak_retired, CheckFn&& check) {
  for (uint32_t base = 0u; base < frames; base += InflightRingResources::kInFlight) {
    for (uint32_t bi = 0u; bi < InflightRingResources::kInFlight && (base + bi) < frames; ++bi) {
      const uint32_t f = base + bi;
      cur_frame = f;
      vkWaitForFences(vk.dev, 1u, &ring.fences[bi], VK_TRUE, UINT64_MAX);
      vkResetFences(vk.dev, 1u, &ring.fences[bi]);
      vkResetCommandBuffer(ring.cmds[bi], 0u);
      uint32_t cmd_count = 0u;
      const auto stream_bytes = build_inflight_stress_stream(f, InflightRingResources::kDim, map_id, rtt_id, cmd_count);
      ShiftUi4FixedFuncCommandStream stream{SHIFT_UI4_STREAM_ABI_VERSION,
                                            f + seq_offset,
                                            InflightRingResources::kDim,
                                            InflightRingResources::kDim,
                                            0u,
                                            {},
                                            cmd_count,
                                            stream_bytes.data(),
                                            uint32_t(stream_bytes.size())};
      VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
      vkBeginCommandBuffer(ring.cmds[bi], &cbi);
      VkPipelineStageFlags2 stg = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
      VkAccessFlags2 acc = VK_ACCESS_2_NONE;
      std::string err;
      const bool ok =
          exec.execute_stream(ring.cmds[bi], ring.imgs[bi], ring.views[bi], VK_FORMAT_R8G8B8A8_UNORM, ring.layouts[bi],
                              stg, acc, InflightRingResources::kDim, InflightRingResources::kDim,
                              uint64_t(seq_offset) + f, stream, true, false, &err);
      check(ok, "inflight stress execute_stream succeeds");
      peak_retired = std::max(peak_retired, exec.retired_texture_count());
      vkEndCommandBuffer(ring.cmds[bi]);
    }
    for (uint32_t bi = 0u; bi < InflightRingResources::kInFlight && (base + bi) < frames; ++bi) {
      VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
      si.commandBufferCount = 1u;
      si.pCommandBuffers = &ring.cmds[bi];
      check(vkQueueSubmit(vk.queue, 1u, &si, ring.fences[bi]) == VK_SUCCESS, "inflight stress vkQueueSubmit succeeds");
    }
  }
}

template <typename CheckFn>
inline void verify_inflight_wiring_contracts(CheckFn&& check) {
  auto read_src = [](const char* rel) {
    std::ifstream in(std::string(SHIFT_SOURCE_DIR) + "/" + rel, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  };
  check(read_src("libs/forzatech_render/src/forzatech_ui4_custom_bridge.cpp")
                .find("if (cached_map_exec_ == &exec && cached_map_view_ != VK_NULL_HANDLE) return;") !=
            std::string::npos,
        "ForzaTechUi4CustomBridge::prewarm_map is single-shot (zero per-frame cache thrash)");
  check(read_src("libs/forzatech_render/src/borrowed_renderer.cpp").find("set_queue_lock_hooks(") != std::string::npos,
        "BorrowedVulkanBridge::init_ui4_ff_executor wires host BorrowedQueueHooks into ShiftFixedFuncUiExecutor");
  check(read_src("libs/forzatech_render/src/forzatech_parity_dump.cpp").find("ScopedQueueLock qlock") !=
            std::string::npos,
        "forzatech_parity_dump depth readback uses ScopedQueueLock for host VkQueue safety");
}

template <typename CheckFn>
inline void verify_ui4_inflight_hazard_stress(HeadlessVk& vk, carview::ShiftFixedFuncUiExecutor& exec,
                                              CheckFn&& check) {
  constexpr uint32_t kDim = InflightRingResources::kDim;
  constexpr uint32_t kFrames = 24u;
  constexpr uint64_t kMapId = 0x4D41505354524553ull;
  constexpr uint64_t kRttId = 0x5254545354524553ull;

  for (uint32_t g = 0u; g < 8u; ++g) {
    exec.vfont_cache().register_cjk_glyph(0x6600u + g, {16, 16, 0.75f, 0.65f, std::vector<uint8_t>(16u * 16u, 200u)});
  }
  InflightRingResources ring{};
  ring.init(vk, check);
  MockUi4QueueLock qlock{};
  exec.set_queue_lock_hooks({&qlock, &MockUi4QueueLock::lock_fn, &MockUi4QueueLock::unlock_fn});

  std::vector<uint8_t> map_rgba(size_t(kDim) * kDim * 4u, 0u);
  uint32_t cur_frame = 0u;
  bool use_inband_ring = false;
  carview::Ui4FfCustomCallbacks cbs{};
  cbs.on_map_ext = [&exec, &map_rgba, &cur_frame, &use_inband_ring](VkCommandBuffer cmd, const ShiftUi4CmdCustomMap&,
                                                                    const ShiftUi4CustomMapExt* ext, uint32_t,
                                                                    uint32_t) {
    const uint8_t shade = static_cast<uint8_t>(40u + (cur_frame * 9u) % 200u);
    for (size_t p = 0; p < size_t(kDim) * kDim; ++p) {
      map_rgba[p * 4u + 0u] = shade;
      map_rgba[p * 4u + 1u] = 120u;
      map_rgba[p * 4u + 2u] = 220u;
      map_rgba[p * 4u + 3u] = 255u;
    }
    VkImageView v = VK_NULL_HANDLE;
    const uint64_t mid = ext ? ext->rtt_stable_id : kMapId;
    const bool ok = use_inband_ring ? exec.upload_external_rgba_cmd(cmd, mid, kDim, kDim, map_rgba, &v)
                                    : exec.upload_external_rgba(mid, kDim, kDim, map_rgba, &v);
    if (ok && v) {
      exec.set_active_custom_view(6u, v);
      exec.set_persistent_custom_view(6u, v);
    }
  };
  exec.set_custom_callbacks(std::move(cbs));

  const int val_before = vk.val_errors.load();
  size_t peak_retired = 0u;
  use_inband_ring = false;
  run_inflight_batch_phase(vk, exec, ring, kFrames, 100u, kMapId, kRttId, cur_frame, peak_retired, check);
  const uint64_t oneshots_before_inband = exec.oneshot_submit_count();
  const uint64_t inband_before = exec.inband_rgba_upload_count();
  use_inband_ring = true;
  run_inflight_batch_phase(vk, exec, ring, kFrames, 200u, kMapId, kRttId, cur_frame, peak_retired, check);
  const uint64_t oneshots_during_inband = exec.oneshot_submit_count() - oneshots_before_inband;
  const uint64_t inband_delta = exec.inband_rgba_upload_count() - inband_before;

  vkQueueWaitIdle(vk.queue);
  exec.set_custom_callbacks({});
  exec.set_queue_lock_hooks({});
  check(vk.val_errors.load() == val_before,
        "Zero VK_LAYER_KHRONOS_validation errors across 48-frame 3-in-flight CUSTOM_MAP/CJK/RTT stress");
  check(qlock.locks > 0 && qlock.locks == qlock.unlocks && qlock.max_depth == 1,
        "Ui4QueueLockHooks: balanced host VkQueue lock/unlock around every submit_oneshot");
  check(peak_retired > 0u, "NC: deferred texture retirement holds replaced images alive across in-flight slots");
  check(inband_delta == kFrames && oneshots_during_inband == 0u,
        "In-band CUSTOM_MAP ring performs 24/24 uploads with 0 mid-frame submit_oneshot stalls");
  verify_inflight_wiring_contracts(check);
  verify_inband_vfs_xds_preupload(vk, exec, ring.imgs[0], ring.views[0], kDim, check);
  verify_ui4_midpass_zero_stall_and_caches(vk, exec, ring.imgs[0], ring.views[0], kDim, check);
  ring.shutdown(vk);
}

}  // namespace ui4_test
