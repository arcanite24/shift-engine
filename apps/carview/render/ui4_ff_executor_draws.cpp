// Draw record execution (FF Mesh, COverlayRenderer, GPU Loop-Blinn VFont) for ShiftFixedFuncUiExecutor (Wave P2-1).
#include "render/ui4_ff_exec_cache.h"
#include "render/ui4_ff_executor.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "render/ui4_ff_math.h"

namespace carview {
namespace {

struct alignas(16) Ui4FfUniformBlock {
  float world[16];
  float world_view[16];
  float world_view_proj[16];
  float viewport_size[4];
  float mat_ambient[4];
  float mat_diffuse[4];
  float mat_emissive[4];
  float mat_specular[4];
  float mat_params[4];
  float flags_vec[4];
  float alpha_test_vec[4];
  float lights[56][4];
  float tex_xform[3][16];
  float color_stage[3][4];
  float alpha_stage[3][4];
  float tex_sat_addr[3][4];
  float border_color[3][4];
};

struct alignas(16) Ui4OverlayUniformBlock {
  float transform[16];
  float uv_scale_offset[4];
  float diffuse_color[4];
  float ambient_color[4];
  float weights[4];
  float global_params[4];
};

struct Ui4OverlayGpuVertex {
  float pos[3];
  float color[4];
  float uv[2];
};

struct Ui4VFontPushBlock {
  float mvp[16];
  float params[4];
};

size_t align4(size_t n) {
  return (n + 3u) & ~size_t(3u);
}

void set_identity_mat4(float m[16]) {
  std::memset(m, 0, sizeof(float) * 16u);
  m[0] = m[5] = m[10] = m[15] = 1.0f;
}

Ui4FfPipelineKey make_draw_pipe_key(uint32_t kind, VkFormat color_fmt, VkFormat ds_fmt, bool has_depth_att,
                                    const ShiftUi4RenderState& rs, uint8_t topology, uint8_t sample_count) {
  Ui4FfPipelineKey k{};
  k.kind = kind;
  k.color_format = color_fmt;
  k.ds_format = ds_fmt;
  k.has_depth_att = has_depth_att ? 1u : 0u;
  k.sample_count = (sample_count == 2u) ? 2u : 1u;
  k.blend_enable = rs.alpha_blend_enable ? 1u : 0u;
  // On Xbox 360 D3D9, 0 is D3DBLEND_ZERO (valid!) and 6/7 are SRCALPHA/INVSRCALPHA.
  k.src_blend = rs.alpha_blend_enable ? rs.src_blend : 6u;
  k.dst_blend = rs.alpha_blend_enable ? rs.dst_blend : 7u;
  k.blend_op = rs.blend_op ? rs.blend_op : 1u;
  // Live Xenos UI4 FF meshes (kind==0) default to PA_SU_SC_MODE_CNTL=0x2 (cull CW back faces of double-sided
  // 18v/48i Anark panes); VFont text & overlays (kind!=0) default to cull=none (1u).
  k.cull_mode = rs.cull_mode ? rs.cull_mode : ((kind == 0u) ? 2u : 1u);
  k.z_enable = rs.z_enable ? 1u : 0u;
  k.z_write = rs.z_write_enable ? 1u : 0u;
  k.z_func = rs.z_func ? rs.z_func : 4u;
  k.stencil_enable = rs.stencil_enable ? 1u : 0u;
  k.stencil_func = rs.stencil_func ? rs.stencil_func : 8u;
  k.stencil_pass = rs.stencil_pass ? rs.stencil_pass : 1u;
  k.topology = topology;
  return k;
}

ShiftUi4RenderState normalize_fm3_revz_state(ShiftUi4RenderState rs, bool fm3_revz, bool has_z_en, bool has_z_wr) {
  if (!fm3_revz) return rs;
  if (!has_z_en) rs.z_enable = 1u;
  if (!has_z_wr) rs.z_write_enable = 1u;
  const uint8_t f = rs.z_func;
  // Retail FM3 Xenos D24FS8 Reverse-Z (z_vk = 1 - z_ndc, clear=0.0): map D3D9/X360 LEQUAL/GEQUAL/default -> GEQUAL (7),
  // LESS/GREATER -> GREATER (5).
  if (f == 0u || f == 3u || f == 4u || f == 6u || f == 7u) {
    rs.z_func = 7u;
  } else if (f == 1u || f == 2u || f == 5u) {
    rs.z_func = 5u;
  }
  return rs;
}

void fill_ff_ubo_base(const ShiftUi4CmdDrawFfMesh& d, const ShiftUi4FixedFuncLight* lights_ptr, uint32_t nl,
                      uint32_t pass_w, uint32_t pass_h, bool gamma2, bool fm3_snap, bool fm3_revz, bool fm4_alpha_sq,
                      Ui4FfUniformBlock& ub) {
  std::memcpy(ub.world, d.world, sizeof(ub.world));
  const float vp_w = (d.rs.viewport[2] > 0.5f) ? d.rs.viewport[2] : float(pass_w);
  const float vp_h = (d.rs.viewport[3] > 0.5f) ? d.rs.viewport[3] : float(pass_h);
  const auto proj_vk =
      fm3_snap ? std::array<float, 16>{d.proj[0],  d.proj[1],  d.proj[2],  d.proj[3], d.proj[4],  d.proj[5],
                                       d.proj[6],  d.proj[7],  d.proj[8],  d.proj[9], d.proj[10], d.proj[11],
                                       d.proj[12], d.proj[13], d.proj[14], d.proj[15]}
               : ui4_apply_d3d9_half_pixel_to_vulkan(d.proj, vp_w, vp_h);
  const auto wv = ui4_mul_mat4(d.view, d.world);
  const auto wvp = ui4_mul_mat4(proj_vk.data(), wv.data());
  std::memcpy(ub.world_view, wv.data(), sizeof(ub.world_view));
  std::memcpy(ub.world_view_proj, wvp.data(), sizeof(ub.world_view_proj));
  ub.viewport_size[0] = 0.5f * vp_w;
  ub.viewport_size[1] = 0.5f * vp_h;
  ub.viewport_size[2] = 2.0f / std::max(vp_w, 1.0f);
  ub.viewport_size[3] = 2.0f / std::max(vp_h, 1.0f);

  const ShiftUi4FixedFuncMaterial mat = ui4_prepare_material(d.material, gamma2);
  std::memcpy(ub.mat_ambient, mat.ambient, 16u);
  std::memcpy(ub.mat_diffuse, mat.diffuse, 16u);
  std::memcpy(ub.mat_emissive, mat.emissive, 16u);
  std::memcpy(ub.mat_specular, mat.specular, 16u);
  ub.mat_params[0] = mat.specular_power;
  ub.mat_params[1] = (mat.opacity > 0.0f) ? mat.opacity : 1.0f;
  ub.mat_params[2] = mat.blur_step[0];
  ub.mat_params[3] = mat.blur_step[1];
  ub.flags_vec[0] = float(nl);
  ub.flags_vec[1] = mat.specular_enabled ? 1.0f : 0.0f;
  ub.flags_vec[2] = gamma2 ? (fm4_alpha_sq ? 2.0f : 1.0f) : 0.0f;
  ub.flags_vec[3] = fm3_revz ? 2.0f : (fm3_snap ? 1.0f : 0.0f);
  ub.alpha_test_vec[0] = d.rs.alpha_test_enable ? 1.0f : 0.0f;
  // When alpha_test_enable==1 and alpha_func==0 (unset by host, alpha_ref>0), default to GREATER (5) per #478.
  ub.alpha_test_vec[1] = float(d.rs.alpha_func ? d.rs.alpha_func : (d.rs.alpha_ref > 0u ? 5u : 8u));
  ub.alpha_test_vec[2] = float(d.rs.alpha_ref) / 255.0f;

  for (uint32_t i = 0; i < nl; ++i) {
    ShiftUi4FixedFuncLight l{};
    std::memcpy(&l, &lights_ptr[i], sizeof(l));
    if (gamma2 && mat.is_linear_input == 0u) {
      for (int c = 0; c < 3; ++c) {
        l.ambient[c] = ui4_srgb_to_linear(l.ambient[c]);
        l.diffuse[c] = ui4_srgb_to_linear(l.diffuse[c]);
        l.specular[c] = ui4_srgb_to_linear(l.specular[c]);
      }
    }
    std::memcpy(ub.lights[i * 7u + 0u], l.position, 16u);
    std::memcpy(ub.lights[i * 7u + 1u], l.neg_dir_is_dir, 16u);
    std::memcpy(ub.lights[i * 7u + 2u], l.ambient, 16u);
    std::memcpy(ub.lights[i * 7u + 3u], l.diffuse, 16u);
    std::memcpy(ub.lights[i * 7u + 4u], l.specular, 16u);
    std::memcpy(ub.lights[i * 7u + 5u], l.attenuation, 16u);
    std::memcpy(ub.lights[i * 7u + 6u], l.spot_flags, 16u);
  }
}

struct ParsedFfDrawPayload {
  ShiftUi4CmdDrawFfMesh d{};
  uint32_t nl = 0;
  uint32_t ns = 0;
  uint32_t vstride = 32u;
  size_t idx_elem = 2u;
  const ShiftUi4FixedFuncLight* lights = nullptr;
  const ShiftUi4TexStageState* stages = nullptr;
  std::array<std::string_view, 3> stage_paths{};
  const uint8_t* vb_src = nullptr;
  const uint8_t* ib_src = nullptr;
  size_t vb_bytes = 0;
  size_t ib_bytes = 0;
};

bool parse_ff_draw_payload(const uint8_t* rec, uint32_t rec_bytes, ParsedFfDrawPayload& out) {
  if (rec_bytes < sizeof(ShiftUi4CmdDrawFfMesh)) return false;
  std::memcpy(&out.d, rec, sizeof(out.d));
  out.nl = std::min(out.d.light_count, SHIFT_UI4_MAX_LIGHTS);
  out.ns = std::min(out.d.stage_count, SHIFT_UI4_MAX_STAGES);
  out.vstride = (out.d.vertex_stride >= 32u) ? out.d.vertex_stride : 32u;
  out.idx_elem = ((out.d.flags & SHIFT_UI4_FF_FLAG_INDEX32) != 0u) ? 4u : 2u;
  size_t off = sizeof(ShiftUi4CmdDrawFfMesh);
  const size_t lb = size_t(out.nl) * sizeof(ShiftUi4FixedFuncLight);
  const size_t sb = size_t(out.ns) * sizeof(ShiftUi4TexStageState);
  const size_t pb = size_t(out.ns) * sizeof(uint32_t);
  if (off + lb + sb + pb > rec_bytes) return false;
  out.lights = reinterpret_cast<const ShiftUi4FixedFuncLight*>(rec + off);
  off += lb;
  out.stages = reinterpret_cast<const ShiftUi4TexStageState*>(rec + off);
  off += sb;
  const auto* path_lens = reinterpret_cast<const uint32_t*>(rec + off);
  off += pb;
  for (uint32_t s = 0; s < out.ns; ++s) {
    const uint32_t plen = path_lens[s];
    if (off + plen > rec_bytes) return false;
    if (s < 3u && plen > 0u) out.stage_paths[s] = std::string_view(reinterpret_cast<const char*>(rec + off), plen);
    off += plen;
  }
  off = align4(off);
  out.vb_bytes = size_t(out.d.vertex_count) * out.vstride;
  out.ib_bytes = size_t(out.d.index_count) * out.idx_elem;
  if (out.d.vertex_count == 0u || off + out.vb_bytes + out.ib_bytes > rec_bytes) return false;
  out.vb_src = rec + off;
  out.ib_src = rec + off + out.vb_bytes;
  return true;
}

}  // namespace

void ShiftFixedFuncUiExecutor::exec_draw_ff_mesh(VkCommandBuffer cmd, uint32_t slot, const PassState& ps,
                                                 const ShiftUi4FixedFuncCommandStream& /*stream*/, const uint8_t* rec,
                                                 uint32_t rec_bytes) {
  ParsedFfDrawPayload p{};
  if (!parse_ff_draw_payload(rec, rec_bytes, p)) {
    ++stats_.invalid_records;
    return;
  }
  const bool gamma2 = ((p.d.flags & SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES) != 0u)
                          ? ((p.d.flags & SHIFT_UI4_FF_FLAG_GAMMA2_ENCODE) != 0u)
                          : ps.gamma2_encode;
  const bool fm3_snap = ((p.d.flags & SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES) != 0u)
                            ? ((p.d.flags & SHIFT_UI4_FF_FLAG_FM3_PIXEL_SNAP) != 0u)
                            : ps.fm3_pixel_snap;

  Ui4FfUniformBlock ub{};
  const uint32_t ref_w = ps.canvas_w ? ps.canvas_w : ps.width;
  const uint32_t ref_h = ps.canvas_h ? ps.canvas_h : ps.height;
  const bool fm3_revz = fm3_snap && ps.fm3_revz && !ps.is_rtt;
  fill_ff_ubo_base(p.d, p.lights, p.nl, ref_w, ref_h, gamma2, fm3_snap, fm3_revz, fm4_alpha_sq_, ub);
  std::array<VkImageView, 3> views{white_tex_.view, white_tex_.view, white_tex_.view};
  std::array<bool, 3> repeat{false, false, false};
  uint32_t stage_mask = 0u;
  for (uint32_t s = 0; s < 3u; ++s) {
    set_identity_mat4(ub.tex_xform[s]);
    ub.tex_sat_addr[s][0] = 1.0f;
    ub.tex_sat_addr[s][1] = ub.tex_sat_addr[s][2] = 2.0f;
    if (s >= p.ns) continue;
    ShiftUi4TexStageState st{};
    std::memcpy(&st, &p.stages[s], sizeof(st));
    std::memcpy(ub.tex_xform[s], st.uv_transform, 64u);
    std::memcpy(ub.color_stage[s], st.color_stage, 16u);
    std::memcpy(ub.alpha_stage[s], st.alpha_stage, 16u);
    ub.tex_sat_addr[s][0] = st.saturation;
    ub.tex_sat_addr[s][1] = float(st.addr_u);
    ub.tex_sat_addr[s][2] = float(st.addr_v);
    ub.tex_sat_addr[s][3] = 0.0f;
    repeat[s] = (st.addr_u == 0u && st.addr_v == 0u);
    const auto bc = ui4_unpack_argb(st.border_argb);
    std::memcpy(ub.border_color[s], bc.data(), 16u);
    if (st.tex.kind != 0u) {
      bool stage_pwl_srgb = false;
      views[s] = resolve_texture_view(st.tex, p.stage_paths[s], gamma2, &stage_pwl_srgb);
      ub.tex_sat_addr[s][3] = stage_pwl_srgb ? 1.0f : 0.0f;
      stage_mask |= (1u << s);
    }
  }
  ub.alpha_test_vec[3] = float(stage_mask);

  size_t ubo_off = 0, vb_off = 0, ib_off = 0;
  if (!ensure_buf_space(slot, ubos_[slot], sizeof(ub), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_align_, ubo_off) ||
      !ensure_buf_space(slot, vbs_[slot], size_t(p.d.vertex_count) * 32u, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 16u,
                        vb_off)) {
    return;
  }
  std::memcpy(static_cast<uint8_t*>(ubos_[slot].mapped) + ubo_off, &ub, sizeof(ub));
  auto* dst_v = static_cast<uint8_t*>(vbs_[slot].mapped) + vb_off;
  if ((p.d.flags & SHIFT_UI4_FF_FLAG_BIG_PANE01) != 0u || p.vstride != 32u) {
    for (uint32_t vi = 0; vi < p.d.vertex_count; ++vi) {
      float vtx[8]{};
      std::memcpy(vtx, p.vb_src + size_t(vi) * p.vstride, 32u);
      if ((p.d.flags & SHIFT_UI4_FF_FLAG_BIG_PANE01) != 0u) ui4_apply_big_pane01_crop(p.d.big_pane_u0, vtx[0], vtx[6]);
      std::memcpy(dst_v + size_t(vi) * 32u, vtx, 32u);
    }
  } else {
    std::memcpy(dst_v, p.vb_src, p.vb_bytes);
  }

  const uint8_t topo = static_cast<uint8_t>(p.d.prim_type ? p.d.prim_type : 4u);
  const ShiftUi4RenderState eff_rs =
      normalize_fm3_revz_state(p.d.rs, fm3_revz, ps.stream_has_z_enable, ps.stream_has_z_write);
  VkPipeline pipe = get_or_create_pipeline(
      make_draw_pipe_key(0u, ps.color_format, ps.ds_format, !ps.is_rtt, eff_rs, topo, ps.sample_count));
  VkDescriptorSet dset = alloc_ff_desc_set(slot, ubos_[slot].buffer, ubo_off, sizeof(ub), views, repeat);
  if (!pipe || !dset) return;

  if (!apply_dynamic_viewport_scissor(cmd, p.d.rs, ps)) return;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
  const uint32_t dyn_off = static_cast<uint32_t>(ubo_off);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ff_layout_, 0u, 1u, &dset, 1u, &dyn_off);
  const VkDeviceSize vbo = vb_off;
  vkCmdBindVertexBuffers(cmd, 0u, 1u, &vbs_[slot].buffer, &vbo);
  if (p.d.index_count > 0u) {
    if (!ensure_buf_space(slot, ibs_[slot], p.ib_bytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, 16u, ib_off)) return;
    std::memcpy(static_cast<uint8_t*>(ibs_[slot].mapped) + ib_off, p.ib_src, p.ib_bytes);
    vkCmdBindIndexBuffer(cmd, ibs_[slot].buffer, ib_off,
                         ((p.d.flags & SHIFT_UI4_FF_FLAG_INDEX32) != 0u) ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(cmd, p.d.index_count, 1u, p.d.start_index, p.d.base_vertex, 0u);
  } else {
    vkCmdDraw(cmd, p.d.vertex_count, 1u, 0u, 0u);
  }
  ++stats_.ff_mesh_draws;
}

void ShiftFixedFuncUiExecutor::exec_draw_overlay(VkCommandBuffer cmd, uint32_t slot, const PassState& ps,
                                                 const uint8_t* rec, uint32_t rec_bytes) {
  if (rec_bytes < sizeof(ShiftUi4CmdDrawOverlay)) {
    ++stats_.invalid_records;
    return;
  }
  ShiftUi4CmdDrawOverlay d{};
  std::memcpy(&d, rec, sizeof(d));
  size_t off = sizeof(ShiftUi4CmdDrawOverlay);
  if (off + d.tex_path_bytes > rec_bytes) {
    ++stats_.invalid_records;
    return;
  }
  std::string_view tpath;
  if (d.tex_path_bytes > 0u) tpath = std::string_view(reinterpret_cast<const char*>(rec + off), d.tex_path_bytes);
  off = align4(off + d.tex_path_bytes);
  const uint32_t stride = (d.vertex_stride == 16u || d.vertex_stride == 32u) ? d.vertex_stride : 32u;
  if (d.vertex_count == 0u || off + size_t(d.vertex_count) * stride > rec_bytes) {
    ++stats_.invalid_records;
    return;
  }

  size_t vb_off = 0, ubo_off = 0;
  if (!ensure_buf_space(slot, vbs_[slot], size_t(d.vertex_count) * sizeof(Ui4OverlayGpuVertex),
                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 16u, vb_off)) {
    return;
  }
  auto* dst = reinterpret_cast<Ui4OverlayGpuVertex*>(static_cast<uint8_t*>(vbs_[slot].mapped) + vb_off);
  const uint8_t* src = rec + off;
  for (uint32_t i = 0; i < d.vertex_count; ++i) {
    const uint8_t* vp = src + size_t(i) * stride;
    Ui4OverlayGpuVertex ov{};
    std::memcpy(ov.pos, vp, 12u);
    uint32_t argb = 0xFFFFFFFFu;
    std::memcpy(&argb, vp + 12u, 4u);
    const auto rgba = ui4_unpack_argb(argb);
    std::memcpy(ov.color, rgba.data(), 16u);
    if (stride == 32u) std::memcpy(ov.uv, vp + 16u, 8u);
    dst[i] = ov;
  }

  Ui4OverlayUniformBlock ub{};
  std::memcpy(ub.transform, d.transform, 64u);
  ub.uv_scale_offset[0] = d.uv_scale[0];
  ub.uv_scale_offset[1] = d.uv_scale[1];
  ub.uv_scale_offset[2] = d.uv_offset[0];
  ub.uv_scale_offset[3] = d.uv_offset[1];
  std::memcpy(ub.diffuse_color, d.diffuse_color, 16u);
  std::memcpy(ub.ambient_color, d.ambient_color, 16u);
  ub.weights[0] = d.diffuse_color_weight;
  ub.weights[1] = d.texture_weight;
  ub.weights[2] = d.override_tex_alpha;
  ub.weights[3] = d.override_tex_alpha_weight;
  const float ov_vp_w = (d.rs.viewport[2] > 0.5f) ? d.rs.viewport[2] : float(ps.canvas_w ? ps.canvas_w : ps.width);
  const float ov_vp_h = (d.rs.viewport[3] > 0.5f) ? d.rs.viewport[3] : float(ps.canvas_h ? ps.canvas_h : ps.height);
  ub.global_params[0] = d.global_alpha;
  ub.global_params[1] = (d.tex.kind != 0u) ? 1.0f : 0.0f;
  ub.global_params[2] = ps.fm3_pixel_snap ? (1.0f / std::max(ov_vp_w, 1.0f)) : 0.0f;
  ub.global_params[3] = ps.fm3_pixel_snap ? (-1.0f / std::max(ov_vp_h, 1.0f)) : 0.0f;

  if (!ensure_buf_space(slot, ubos_[slot], sizeof(ub), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_align_, ubo_off)) return;
  std::memcpy(static_cast<uint8_t*>(ubos_[slot].mapped) + ubo_off, &ub, sizeof(ub));

  const uint8_t topo = (d.prim_type == 0u)   ? uint8_t(SHIFT_UI4_PRIM_LINELIST)
                       : (d.prim_type == 4u) ? uint8_t(SHIFT_UI4_PRIM_LINESTRIP)
                                             : uint8_t(SHIFT_UI4_PRIM_TRIANGLELIST);
  VkPipeline pipe = get_or_create_pipeline(
      make_draw_pipe_key(1u, ps.color_format, ps.ds_format, !ps.is_rtt, d.rs, topo, ps.sample_count));
  VkDescriptorSet dset =
      alloc_overlay_desc_set(slot, ubos_[slot].buffer, ubo_off, sizeof(ub), resolve_texture_view(d.tex, tpath));
  if (!pipe || !dset) return;

  if (!apply_dynamic_viewport_scissor(cmd, d.rs, ps)) return;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
  const uint32_t dyn_off = static_cast<uint32_t>(ubo_off);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ov_layout_, 0u, 1u, &dset, 1u, &dyn_off);
  const VkDeviceSize vbo = vb_off;
  vkCmdBindVertexBuffers(cmd, 0u, 1u, &vbs_[slot].buffer, &vbo);
  vkCmdDraw(cmd, d.vertex_count, 1u, 0u, 0u);
  ++stats_.overlay_draws;
}

void ShiftFixedFuncUiExecutor::exec_draw_text(VkCommandBuffer cmd, uint32_t slot, const PassState& ps,
                                              const uint8_t* rec, uint32_t rec_bytes) {
  if (rec_bytes < sizeof(ShiftUi4CmdDrawText)) {
    ++stats_.invalid_records;
    return;
  }
  ShiftUi4CmdDrawText d{};
  std::memcpy(&d, rec, sizeof(d));
  size_t off = sizeof(ShiftUi4CmdDrawText);
  if (off + d.font_name_bytes > rec_bytes) {
    ++stats_.invalid_records;
    return;
  }
  std::string_view fname(reinterpret_cast<const char*>(rec + off), d.font_name_bytes);
  off = align4(off + d.font_name_bytes);
  const size_t utf16_bytes = size_t(d.utf16_chars) * 2u;
  if (off + utf16_bytes > rec_bytes) {
    ++stats_.invalid_records;
    return;
  }
  std::span<const uint16_t> utf16_span(reinterpret_cast<const uint16_t*>(rec + off), d.utf16_chars);
  const bool y_up = (d.proj[5] > 0.0f);
  const Ui4VFontMeshBuild* cached_mesh =
      ui4_ff_exec_cache::get_or_build_text_mesh(this, vfont_cache_, vfont_cache_.font_generation(), d, fname,
                                                utf16_span, ps.gamma2_encode, y_up, ps.fm3_pixel_snap);
  if (!cached_mesh) {
    ++stats_.unresolved_fonts;
    return;
  }
  const Ui4VFontMeshBuild& mesh = *cached_mesh;
  if (mesh.vertices.empty() || mesh.indices.empty()) return;
  if (mesh.used_cjk_atlas && vfont_cache_.cjk_atlas_dirty()) sync_cjk_atlas_gpu();

  size_t vb_off = 0, ib_off = 0;
  const size_t vb_bytes = mesh.vertices.size() * sizeof(Ui4VFontGpuVertex);
  const size_t ib_bytes = mesh.indices.size() * sizeof(uint32_t);
  if (!ensure_buf_space(slot, vbs_[slot], vb_bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 16u, vb_off) ||
      !ensure_buf_space(slot, ibs_[slot], ib_bytes, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, 16u, ib_off)) {
    return;
  }
  std::memcpy(static_cast<uint8_t*>(vbs_[slot].mapped) + vb_off, mesh.vertices.data(), vb_bytes);
  std::memcpy(static_cast<uint8_t*>(ibs_[slot].mapped) + ib_off, mesh.indices.data(), ib_bytes);

  ShiftUi4RenderState trs = d.rs;
  // Retail CR1Font::DrawText always renders double-sided (D3DCULL_NONE): .dt Loop-Blinn glyph
  // triangulations contain mixed CW/CCW 2D triangles (e.g. FM3 straight strokes '!', ':', '.', '-', '/', 'l', 'i', 'I').
  trs.cull_mode = 1u;
  if (trs.alpha_blend_enable == 0u) {
    trs.alpha_blend_enable = 1u;
    trs.src_blend = 6u;  // X360 D3DBLEND_SRCALPHA
    trs.dst_blend = 7u;  // X360 D3DBLEND_INVSRCALPHA
    trs.blend_op = 1u;
  } else if (trs.blend_op == 0u) {
    trs.blend_op = 1u;
  }
  const bool text_revz = ps.fm3_revz && !ps.is_rtt;
  trs = normalize_fm3_revz_state(trs, text_revz, ps.stream_has_z_enable, ps.stream_has_z_write);
  VkPipeline pipe = get_or_create_pipeline(
      make_draw_pipe_key(2u, ps.color_format, ps.ds_format, !ps.is_rtt, trs, 4u, ps.sample_count));
  VkDescriptorSet dset = alloc_vfont_desc_set(slot, cjk_tex_.view);
  if (!pipe || !dset) return;

  const float tvp_w = (trs.viewport[2] > 0.5f) ? trs.viewport[2] : float(ps.canvas_w ? ps.canvas_w : ps.width);
  const float tvp_h = (trs.viewport[3] > 0.5f) ? trs.viewport[3] : float(ps.canvas_h ? ps.canvas_h : ps.height);
  const auto proj_vk = ui4_apply_d3d9_half_pixel_to_vulkan(d.proj, tvp_w, tvp_h);
  const auto wv = ui4_mul_mat4(d.view, d.world);
  const auto mvp = ui4_mul_mat4(proj_vk.data(), wv.data());
  Ui4VFontPushBlock pc{};
  std::memcpy(pc.mvp, mvp.data(), 64u);
  pc.params[0] = ps.gamma2_encode ? 1.0f : 0.0f;
  pc.params[1] = 1.0f / 512.0f;
  pc.params[2] = text_revz ? 1.0f : 0.0f;
  pc.params[3] = vfont_straight_grad_clamp_ ? 1.0f : 0.0f;

  if (!apply_dynamic_viewport_scissor(cmd, trs, ps)) return;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vf_layout_, 0u, 1u, &dset, 0u, nullptr);
  vkCmdPushConstants(cmd, vf_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0u, sizeof(pc), &pc);
  const VkDeviceSize vbo = vb_off;
  vkCmdBindVertexBuffers(cmd, 0u, 1u, &vbs_[slot].buffer, &vbo);
  vkCmdBindIndexBuffer(cmd, ibs_[slot].buffer, ib_off, VK_INDEX_TYPE_UINT32);
  vkCmdDrawIndexed(cmd, static_cast<uint32_t>(mesh.indices.size()), 1u, 0u, 0, 0u);
  ++stats_.text_draws;
}

VkDescriptorSet ShiftFixedFuncUiExecutor::alloc_ff_desc_set(uint32_t slot, VkBuffer ubo, VkDeviceSize /*ubo_off*/,
                                                            VkDeviceSize ubo_sz,
                                                            const std::array<VkImageView, 3>& stage_views,
                                                            const std::array<bool, 3>& stage_repeat) {
  const std::array<VkImageView, 3> norm_views{stage_views[0] ? stage_views[0] : white_tex_.view,
                                              stage_views[1] ? stage_views[1] : white_tex_.view,
                                              stage_views[2] ? stage_views[2] : white_tex_.view};
  const uint8_t rmask =
      uint8_t((stage_repeat[0] ? 1u : 0u) | (stage_repeat[1] ? 2u : 0u) | (stage_repeat[2] ? 4u : 0u));
  if (VkDescriptorSet cached = ui4_ff_exec_cache::find_ff_desc(this, slot, ubo, norm_views, rmask)) return cached;
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = desc_pools_[slot];
  ai.descriptorSetCount = 1u;
  ai.pSetLayouts = &ff_dsl_;
  VkDescriptorSet set = VK_NULL_HANDLE;
  if (vkAllocateDescriptorSets(device_, &ai, &set) != VK_SUCCESS) return VK_NULL_HANDLE;
  VkDescriptorBufferInfo bi{ubo, 0u, ubo_sz};
  VkDescriptorImageInfo ii[3]{};
  VkWriteDescriptorSet ws[4]{};
  ws[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, set, 0u,     0u, 1u,
           VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, nullptr, &bi, nullptr};
  for (uint32_t s = 0; s < 3u; ++s) {
    ii[s] = {stage_repeat[s] ? sampler_repeat_ : sampler_linear_, norm_views[s],
             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    ws[s + 1u] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, set,     s + 1u, 0u, 1u,
                  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii[s],  nullptr, nullptr};
  }
  vkUpdateDescriptorSets(device_, 4u, ws, 0u, nullptr);
  ui4_ff_exec_cache::store_ff_desc(this, slot, ubo, norm_views, rmask, set);
  return set;
}

VkDescriptorSet ShiftFixedFuncUiExecutor::alloc_overlay_desc_set(uint32_t slot, VkBuffer ubo, VkDeviceSize /*ubo_off*/,
                                                                 VkDeviceSize ubo_sz, VkImageView tex_view) {
  VkImageView norm_v = tex_view ? tex_view : white_tex_.view;
  if (VkDescriptorSet cached = ui4_ff_exec_cache::find_ov_desc(this, slot, ubo, norm_v)) return cached;
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = desc_pools_[slot];
  ai.descriptorSetCount = 1u;
  ai.pSetLayouts = &ov_dsl_;
  VkDescriptorSet set = VK_NULL_HANDLE;
  if (vkAllocateDescriptorSets(device_, &ai, &set) != VK_SUCCESS) return VK_NULL_HANDLE;
  VkDescriptorBufferInfo bi{ubo, 0u, ubo_sz};
  VkDescriptorImageInfo ii{sampler_linear_, norm_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  const VkWriteDescriptorSet ws[2] = {
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0u, 0u, 1u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
       nullptr, &bi, nullptr},
      {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 1u, 0u, 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii,
       nullptr, nullptr},
  };
  vkUpdateDescriptorSets(device_, 2u, ws, 0u, nullptr);
  ui4_ff_exec_cache::store_ov_desc(this, slot, ubo, norm_v, set);
  return set;
}

VkDescriptorSet ShiftFixedFuncUiExecutor::alloc_vfont_desc_set(uint32_t slot, VkImageView cjk_view) {
  VkImageView norm_v = cjk_view ? cjk_view : cjk_tex_.view;
  if (VkDescriptorSet cached = ui4_ff_exec_cache::find_samp_desc(this, slot, sampler_linear_, norm_v)) return cached;
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = desc_pools_[slot];
  ai.descriptorSetCount = 1u;
  ai.pSetLayouts = &vf_dsl_;
  VkDescriptorSet set = VK_NULL_HANDLE;
  if (vkAllocateDescriptorSets(device_, &ai, &set) != VK_SUCCESS) return VK_NULL_HANDLE;
  VkDescriptorImageInfo ii{sampler_linear_, norm_v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  const VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,    nullptr, set,     0u,     0u, 1u,
                               VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii,     nullptr, nullptr};
  vkUpdateDescriptorSets(device_, 1u, &w, 0u, nullptr);
  ui4_ff_exec_cache::store_samp_desc(this, slot, sampler_linear_, norm_v, set);
  return set;
}

void ShiftFixedFuncUiExecutor::blit_msaa_bg_quad(VkCommandBuffer cmd, uint32_t slot, const PassState& ps,
                                                 VkImageView bg_view) {
  if (!bg_view || ps.width == 0u || ps.height == 0u) return;
  size_t vb_off = 0u, ubo_off = 0u;
  const Ui4OverlayGpuVertex verts[6] = {
      {{-1.0f, 1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
      {{1.0f, 1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}},
      {{1.0f, -1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},
      {{-1.0f, 1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
      {{1.0f, -1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},
      {{-1.0f, -1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}},
  };
  Ui4OverlayUniformBlock ub{};
  set_identity_mat4(ub.transform);
  ub.uv_scale_offset[0] = ub.uv_scale_offset[1] = 1.0f;
  ub.weights[1] = 1.0f;        // pure texture copy into both 2x MSAA samples
  ub.global_params[0] = 1.0f;  // global_alpha = 1
  ub.global_params[1] = 1.0f;  // has_texture = 1; .zw = (0,0) disables FM3 edge fade/shift
  if (!ensure_buf_space(slot, vbs_[slot], sizeof(verts), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 16u, vb_off) ||
      !ensure_buf_space(slot, ubos_[slot], sizeof(ub), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ubo_align_, ubo_off)) {
    return;
  }
  std::memcpy(static_cast<uint8_t*>(vbs_[slot].mapped) + vb_off, verts, sizeof(verts));
  std::memcpy(static_cast<uint8_t*>(ubos_[slot].mapped) + ubo_off, &ub, sizeof(ub));
  ShiftUi4RenderState rs{};
  rs.cull_mode = 1u;
  VkPipeline pipe = get_or_create_pipeline(make_draw_pipe_key(1u, ps.color_format, ps.ds_format, !ps.is_rtt, rs,
                                                              SHIFT_UI4_PRIM_TRIANGLELIST, ps.sample_count));
  VkDescriptorSet dset = alloc_overlay_desc_set(slot, ubos_[slot].buffer, ubo_off, sizeof(ub), bg_view);
  if (!pipe || !dset) return;
  const VkViewport vp{0.0f, float(ps.height), float(ps.width), -float(ps.height), 0.0f, 1.0f};
  const VkRect2D sc{{0, 0}, {ps.width, ps.height}};
  vkCmdSetViewport(cmd, 0u, 1u, &vp);
  vkCmdSetScissor(cmd, 0u, 1u, &sc);
  vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, 0u);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
  const uint32_t dyn_off = static_cast<uint32_t>(ubo_off);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ov_layout_, 0u, 1u, &dset, 1u, &dyn_off);
  const VkDeviceSize vbo = vb_off;
  vkCmdBindVertexBuffers(cmd, 0u, 1u, &vbs_[slot].buffer, &vbo);
  vkCmdDraw(cmd, 6u, 1u, 0u, 0u);
}

void ShiftFixedFuncUiExecutor::exec_clear_depth(VkCommandBuffer cmd, const PassState& ps, const uint8_t* rec,
                                                uint32_t rec_bytes) {
  if (rec_bytes < sizeof(ShiftUi4CmdClearDepth)) {
    ++stats_.invalid_records;
    return;
  }
  ShiftUi4CmdClearDepth cd{};
  std::memcpy(&cd, rec, sizeof(cd));
  const bool has_depth = (ps.ds_format == VK_FORMAT_D24_UNORM_S8_UINT || ps.ds_format == VK_FORMAT_D32_SFLOAT_S8_UINT);
  if (ps.active && !ps.is_rtt && has_depth && ps.width > 0u && ps.height > 0u) {
    VkClearAttachment att{};
    att.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | (cd.clear_stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0u);
    att.clearValue.depthStencil = {std::clamp(cd.depth_value, 0.0f, 1.0f), cd.stencil_value};
    const VkClearRect rect{{{0, 0}, {ps.width, ps.height}}, 0u, 1u};
    vkCmdClearAttachments(cmd, 1u, &att, 1u, &rect);
  }
  ++stats_.depth_clears;
}

}  // namespace carview
