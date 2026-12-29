#pragma once
// Regression tests + negative controls for UI4 mid-pass zero-oneshot stalls,
// dynamic-UBO descriptor caching, text-mesh caching, raw .xds lookup caching,
// and VkPipelineCache plumbing (#39 / #1A).

#include <volk.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "render/ui4_ff_exec_cache.h"
#include "render/ui4_ff_executor.h"
#include "ui4_ff_test_vk.h"

namespace ui4_test {

inline void ps_append(std::vector<uint8_t>& dst, const void* src, size_t n) {
  const auto* p = static_cast<const uint8_t*>(src);
  dst.insert(dst.end(), p, p + n);
}

inline void ps_pad4(std::vector<uint8_t>& dst) {
  while ((dst.size() & 3u) != 0u) dst.push_back(0u);
}

inline void ps_id4(float m[16]) {
  std::memset(m, 0, sizeof(float) * 16u);
  m[0] = m[5] = m[10] = m[15] = 1.0f;
}

inline void append_midpass_ff_quad(std::vector<uint8_t>& buf, uint32_t& count, uint32_t dim, uint64_t tex_id,
                                   uint8_t tex_kind, float x0, float x1) {
  const float verts[6][8] = {
      {x0, -0.5f, 0, 0, 0, 1, 0, 0}, {x1, -0.5f, 0, 0, 0, 1, 1, 0}, {x1, 0.5f, 0, 0, 0, 1, 1, 1},
      {x0, -0.5f, 0, 0, 0, 1, 0, 0}, {x1, 0.5f, 0, 0, 0, 1, 1, 1},  {x0, 0.5f, 0, 0, 0, 1, 0, 1},
  };
  ShiftUi4CmdDrawFfMesh dm{};
  dm.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  ps_id4(dm.world);
  ps_id4(dm.view);
  ps_id4(dm.proj);
  dm.material.emissive[0] = dm.material.emissive[1] = dm.material.emissive[2] = 1.0f;
  dm.material.diffuse[3] = dm.material.ambient[3] = dm.material.opacity = 1.0f;
  dm.material.is_linear_input = 1u;
  dm.rs.alpha_blend_enable = 1u;
  dm.rs.src_blend = 5u;
  dm.rs.dst_blend = 6u;
  dm.rs.cull_mode = 1u;
  dm.rs.viewport[2] = dm.rs.viewport[3] = float(dim);
  dm.rs.viewport[5] = 1.0f;
  dm.stage_count = (tex_kind != 0u) ? 1u : 0u;
  dm.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  dm.vertex_count = 6u;
  dm.vertex_stride = 32u;

  std::vector<uint8_t> rec;
  ps_append(rec, &dm, sizeof(dm));
  if (tex_kind != 0u) {
    ShiftUi4TexStageState st{};
    ps_id4(st.uv_transform);
    st.color_stage[0] = st.alpha_stage[0] = 4.0f;
    st.color_stage[1] = st.alpha_stage[1] = 2.0f;
    st.saturation = 1.0f;
    st.addr_u = st.addr_v = 2u;
    st.tex.kind = tex_kind;
    st.tex.stable_id = tex_id;
    const uint32_t plen = 0u;
    ps_append(rec, &st, sizeof(st));
    ps_append(rec, &plen, sizeof(plen));
    ps_pad4(rec);
  }
  ps_append(rec, verts, sizeof(verts));
  ps_pad4(rec);
  const uint32_t dtotal = static_cast<uint32_t>(rec.size());
  std::memcpy(rec.data() + 4u, &dtotal, 4u);
  ps_append(buf, rec.data(), rec.size());
  ++count;
}

inline void append_midpass_overlay_quad(std::vector<uint8_t>& buf, uint32_t& count, uint32_t dim, uint64_t tex_id,
                                        float qx) {
  struct OvVtx32 {
    float pos[3];
    uint32_t argb;
    float uv[2];
    uint32_t pad[2];
  };
  const OvVtx32 ov[6] = {
      {{qx, -0.5f, 0.0f}, 0xFFFFFFFFu, {0.0f, 0.0f}, {0u, 0u}},
      {{qx + 0.3f, -0.5f, 0.0f}, 0xFFFFFFFFu, {1.0f, 0.0f}, {0u, 0u}},
      {{qx + 0.3f, 0.0f, 0.0f}, 0xFFFFFFFFu, {1.0f, 1.0f}, {0u, 0u}},
      {{qx, -0.5f, 0.0f}, 0xFFFFFFFFu, {0.0f, 0.0f}, {0u, 0u}},
      {{qx + 0.3f, 0.0f, 0.0f}, 0xFFFFFFFFu, {1.0f, 1.0f}, {0u, 0u}},
      {{qx, 0.0f, 0.0f}, 0xFFFFFFFFu, {0.0f, 1.0f}, {0u, 0u}},
  };
  ShiftUi4CmdDrawOverlay cmd{};
  cmd.hdr = {SHIFT_UI4_CMD_DRAW_OVERLAY, static_cast<uint32_t>(sizeof(cmd) + sizeof(ov))};
  cmd.prim_type = 1u;
  cmd.vertex_count = 6u;
  cmd.vertex_stride = 32u;
  ps_id4(cmd.transform);
  cmd.uv_scale[0] = cmd.uv_scale[1] = 1.0f;
  cmd.diffuse_color[0] = cmd.diffuse_color[1] = cmd.diffuse_color[2] = cmd.diffuse_color[3] = 1.0f;
  cmd.texture_weight = 1.0f;
  cmd.global_alpha = 1.0f;
  cmd.tex.kind = 7u;
  cmd.tex.stable_id = tex_id;
  cmd.rs.alpha_blend_enable = 1u;
  cmd.rs.src_blend = 5u;
  cmd.rs.dst_blend = 6u;
  cmd.rs.cull_mode = 1u;
  cmd.rs.viewport[2] = cmd.rs.viewport[3] = float(dim);
  cmd.rs.viewport[5] = 1.0f;
  ps_append(buf, &cmd, sizeof(cmd));
  ps_append(buf, ov, sizeof(ov));
  ++count;
}

inline std::vector<uint8_t> build_midpass_stall_test_stream(uint32_t dim, uint64_t map_id, uint64_t movie_id,
                                                            uint64_t inline_tex_id, uint32_t& out_count) {
  std::vector<uint8_t> buf;
  out_count = 0u;

  ShiftUi4CmdBeginPass bp{};
  bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
  bp.rt_width = bp.rt_height = dim;
  bp.clear_flags = SHIFT_UI4_CLEAR_COLOR | SHIFT_UI4_CLEAR_DEPTH;
  bp.clear_argb = 0xFF000000u;
  bp.gamma2_encode = 1u;
  ps_append(buf, &bp, sizeof(bp));
  ++out_count;

  // 1. Open main render pass before mid-pass CUSTOM_MAP / CUSTOM_MOVIE / UPLOAD_RGBA_TEX.
  append_midpass_ff_quad(buf, out_count, dim, 0u, 0u, -0.8f, -0.4f);

  // 2. Mid-pass CUSTOM_MAP (previously fell back to submit_oneshot while in_render_pass_==true).
  ShiftUi4CmdCustomMap cm{};
  cm.hdr = {SHIFT_UI4_CMD_CUSTOM_MAP, sizeof(cm) + sizeof(ShiftUi4CustomMapExt)};
  cm.map_id = 1u;
  cm.viewport[2] = cm.viewport[3] = float(dim);
  cm.alpha = 1.0f;
  ShiftUi4CustomMapExt cme{};
  cme.rtt_stable_id = map_id;
  cme.viewport[2] = cme.viewport[3] = float(dim);
  ps_append(buf, &cm, sizeof(cm));
  ps_append(buf, &cme, sizeof(cme));
  ++out_count;

  // 3. Mid-pass CUSTOM_MOVIE (previously fell back to submit_oneshot while in_render_pass_==true).
  ShiftUi4CmdCustomMovie mv{};
  mv.hdr = {SHIFT_UI4_CMD_CUSTOM_MOVIE, sizeof(mv) + sizeof(ShiftUi4CustomMovieExt)};
  mv.movie_id = 1u;
  mv.rect[2] = mv.rect[3] = float(dim);
  mv.alpha = 1.0f;
  ShiftUi4CustomMovieExt mve{};
  mve.tex_stable_id = movie_id;
  ps_append(buf, &mv, sizeof(mv));
  ps_append(buf, &mve, sizeof(mve));
  ++out_count;

  // 4. Inline UPLOAD_RGBA_TEX (pre-uploaded in-band before BEGIN_PASS).
  std::vector<uint8_t> rgba(8u * 8u * 4u, 200u);
  ShiftUi4CmdUploadRgbaTex up{};
  up.hdr = {SHIFT_UI4_CMD_UPLOAD_RGBA_TEX, static_cast<uint32_t>(sizeof(up) + rgba.size())};
  up.stable_id = inline_tex_id;
  up.width = up.height = 8u;
  ps_append(buf, &up, sizeof(up));
  ps_append(buf, rgba.data(), rgba.size());
  ++out_count;

  // 5. Two FF draws sharing identical bindings so dynamic-UBO FF descriptor cache hits.
  append_midpass_ff_quad(buf, out_count, dim, inline_tex_id, 7u, -0.3f, 0.1f);
  append_midpass_ff_quad(buf, out_count, dim, inline_tex_id, 7u, 0.2f, 0.6f);

  // 6. Two Overlay quads sharing identical texture so dynamic-UBO Overlay descriptor cache hits.
  append_midpass_overlay_quad(buf, out_count, dim, inline_tex_id, -0.5f);
  append_midpass_overlay_quad(buf, out_count, dim, inline_tex_id, 0.1f);

  // 7. Dynamic CJK glyph DRAW_TEXT (pre-built & atlas-synced in-band before BEGIN_PASS, cached on frame 2).
  const std::string fname = "TestFont";
  const uint16_t txt[2] = {0x9B31u, 0x0041u};
  ShiftUi4CmdDrawText dt{};
  ps_id4(dt.world);
  ps_id4(dt.view);
  ps_id4(dt.proj);
  dt.color_argb = 0xFFFFFFFFu;
  dt.size_px = 24.0f;
  dt.box_w = static_cast<int32_t>(dim);
  dt.box_h = static_cast<int32_t>(dim);
  dt.font_name_bytes = static_cast<uint32_t>(fname.size());
  dt.utf16_chars = 2u;
  dt.rs.alpha_blend_enable = 1u;
  dt.rs.src_blend = 5u;
  dt.rs.dst_blend = 6u;
  dt.rs.cull_mode = 1u;
  dt.rs.viewport[2] = dt.rs.viewport[3] = float(dim);
  dt.rs.viewport[5] = 1.0f;
  const size_t t_start = buf.size();
  ps_append(buf, &dt, sizeof(dt));
  ps_append(buf, fname.data(), fname.size());
  ps_pad4(buf);
  ps_append(buf, txt, sizeof(txt));
  ps_pad4(buf);
  ShiftUi4CmdHeader thdr{SHIFT_UI4_CMD_DRAW_TEXT, static_cast<uint32_t>(buf.size() - t_start)};
  std::memcpy(buf.data() + t_start, &thdr, sizeof(thdr));
  ++out_count;

  ShiftUi4CmdEndPass ep{};
  ep.hdr = {SHIFT_UI4_CMD_END_PASS, sizeof(ep)};
  ps_append(buf, &ep, sizeof(ep));
  ++out_count;
  return buf;
}

template <typename CheckFn>
inline void verify_ui4_midpass_zero_stall_and_caches(HeadlessVk& vk, carview::ShiftFixedFuncUiExecutor& exec,
                                                     VkImage target_img, VkImageView target_view, uint32_t dim,
                                                     CheckFn&& check) {
  constexpr uint64_t kMapId = 0x88110001ULL;
  constexpr uint64_t kMovieId = 0x88110002ULL;
  constexpr uint64_t kInlineTexId = 0x88110003ULL;
  VkPipelineCache pcache = VK_NULL_HANDLE;
  VkPipelineCacheCreateInfo pci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
  check(vkCreatePipelineCache(vk.dev, &pci, nullptr, &pcache) == VK_SUCCESS && pcache != VK_NULL_HANDLE,
        "create VkPipelineCache for ShiftFixedFuncUiExecutor");
  exec.set_pipeline_cache(pcache);

  int map_cb_hits = 0;
  int movie_cb_hits = 0;
  std::vector<uint8_t> map_rgba(16u * 16u * 4u, 180u);
  std::vector<uint8_t> movie_sub_rgba(8u * 8u * 4u, 220u);
  carview::Ui4FfCustomCallbacks cbs{};
  cbs.on_map_ext = [&](VkCommandBuffer cmd, const ShiftUi4CmdCustomMap&, const ShiftUi4CustomMapExt* ext, uint32_t,
                       uint32_t) {
    ++map_cb_hits;
    VkImageView v = VK_NULL_HANDLE;
    const uint64_t id = ext ? ext->rtt_stable_id : kMapId;
    if (exec.upload_external_rgba_cmd(cmd, id, 16u, 16u, map_rgba, &v) && v) exec.set_active_custom_view(6u, v);
  };
  cbs.on_movie_ext = [&](VkCommandBuffer cmd, const ShiftUi4CmdCustomMovie&, const ShiftUi4CustomMovieExt* ext,
                         const ShiftUi4CustomMovieSyncExt*, uint32_t, uint32_t) {
    ++movie_cb_hits;
    VkImageView v = VK_NULL_HANDLE;
    const uint64_t id = ext ? ext->tex_stable_id : kMovieId;
    if (exec.upload_external_rgba_subrect_cmd(cmd, id, 16u, 16u, 0u, 0u, 8u, 8u, movie_sub_rgba, &v) && v) {
      exec.set_active_custom_view(4u, v);
    }
  };
  exec.set_custom_callbacks(std::move(cbs));

  uint32_t cmd_count = 0u;
  auto bytes = build_midpass_stall_test_stream(dim, kMapId, kMovieId, kInlineTexId, cmd_count);
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = vk.pool;
  cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cai.commandBufferCount = 1u;
  vkAllocateCommandBuffers(vk.dev, &cai, &cmd);

  const int val_before = vk.val_errors.load();
  const uint64_t oneshots_before = exec.oneshot_submit_count();
  const uint64_t inband_before = exec.inband_rgba_upload_count();
  const uint64_t desc_hits_before = carview::ui4_ff_exec_cache::desc_cache_hits(&exec);
  const uint64_t text_hits_before = carview::ui4_ff_exec_cache::text_cache_hits(&exec);

  VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkPipelineStageFlags2 stg = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  VkAccessFlags2 acc = VK_ACCESS_2_NONE;
  for (uint32_t f = 0u; f < 2u; ++f) {
    ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, 500u + f, dim, dim, 0u, {}, cmd_count, bytes.data(),
                                      uint32_t(bytes.size())};
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    std::string err;
    check(exec.execute_stream(cmd, target_img, target_view, VK_FORMAT_R8G8B8A8_UNORM, layout, stg, acc, dim, dim,
                              500u + f, st, true, false, &err),
          "midpass zero-stall stream executes cleanly");
    vkEndCommandBuffer(cmd);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1u;
    si.pCommandBuffers = &cmd;
    check(vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE) == VK_SUCCESS, "submit midpass zero-stall stream");
    vkQueueWaitIdle(vk.queue);
  }

  const uint64_t oneshots_delta = exec.oneshot_submit_count() - oneshots_before;
  const uint64_t inband_delta = exec.inband_rgba_upload_count() - inband_before;
  const uint64_t desc_hits_delta = carview::ui4_ff_exec_cache::desc_cache_hits(&exec) - desc_hits_before;
  const uint64_t text_hits_delta = carview::ui4_ff_exec_cache::text_cache_hits(&exec) - text_hits_before;
  check(map_cb_hits == 2 && movie_cb_hits == 2, "midpass CUSTOM_MAP and CUSTOM_MOVIE callbacks both fired");
  check(oneshots_delta == 0u,
        "Zero mid-pass submit_oneshot fence stalls across CUSTOM_MAP, CUSTOM_MOVIE, UPLOAD_RGBA_TEX, and CJK atlas");
  check(inband_delta >= 6u, "All mid-pass map/movie/inline RGBA uploads ran in-band");
  check(desc_hits_delta >= 4u, "Dynamic-UBO descriptor set cache reused FF/Overlay descriptors across draws");
  check(text_hits_delta >= 2u, "Bounded VFont text-mesh cache reused prebuilt and repeated frame text meshes");

  // Raw .xds zero-alloc lookup cache check + invalidation negative control.
  const uint64_t xds_hits_before = carview::ui4_ff_exec_cache::raw_xds_cache_hits(&exec);
  carview::ui4_ff_exec_cache::store_raw_xds(&exec, "media\\ui\\textures\\hud_tach.xds", target_view, true, false);
  carview::ui4_ff_exec_cache::RawXdsHit xhit{};
  check(carview::ui4_ff_exec_cache::find_raw_xds(&exec, "media\\ui\\textures\\hud_tach.xds", xhit) &&
            xhit.view == target_view && xhit.is_srgb && !xhit.missing &&
            carview::ui4_ff_exec_cache::raw_xds_cache_hits(&exec) == xds_hits_before + 1u,
        "Raw .xds lookup cache hits without normalization");
  carview::ui4_ff_exec_cache::clear_raw_xds(&exec);
  check(!carview::ui4_ff_exec_cache::find_raw_xds(&exec, "media\\ui\\textures\\hud_tach.xds", xhit),
        "NC: clear_raw_xds invalidates cached .xds entries");

  // MANDATORY NEGATIVE CONTROL (ui4_midpass_oneshot_stall):
  // Passing VK_NULL_HANDLE forces the oneshot fallback and must trip oneshot_submit_count() by +1.
  const uint64_t nc_before = exec.oneshot_submit_count();
  VkImageView nc_view = VK_NULL_HANDLE;
  check(exec.upload_external_rgba_cmd(VK_NULL_HANDLE, kMapId + 99u, 8u, 8u, movie_sub_rgba, &nc_view),
        "NC: VK_NULL_HANDLE upload_external_rgba_cmd fallback succeeds");
  check(exec.oneshot_submit_count() == nc_before + 1u,
        "NC [ui4_midpass_oneshot_stall]: fallback to submit_oneshot increments oneshot_submit_count");

  vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &cmd);
  exec.set_custom_callbacks({});
  exec.set_pipeline_cache(VK_NULL_HANDLE);
  vkDestroyPipelineCache(vk.dev, pcache, nullptr);
  check(vk.val_errors.load() == val_before, "Zero VK_LAYER_KHRONOS_validation errors in midpass zero-stall checks");
}

}  // namespace ui4_test
