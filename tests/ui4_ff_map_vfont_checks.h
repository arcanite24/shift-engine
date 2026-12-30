#pragma once
// Regression checks + negative controls for Wave 3 FH2 UI4 minimap & VFont parity:
// 1. Minimap RTT fallback (`active_views[6]`) applies Xenos PWL decode when composited in gamma2 mode (no double-sqrt).
// 2. CR1Font drop-shadow offset scales by eff_scale / design_size (CAFF m+24 = 14.0).
// 3. FH2 VectorFont straight-edge (u == 0) coarse gradient clamp [-1, 1] vs FH1 unclamped negative control.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "render/ui4_ff_executor.h"
#include "render/ui4_ff_math.h"
#include "render/ui4_ff_vfont_gpu.h"
#include "ui4_ff_fm3_vfont_checks.h"

namespace ui4_test {

inline void append_map_rtt_pass(std::vector<uint8_t>& buf, uint32_t& cmd_count, uint32_t dim, uint32_t color_argb,
                                uint64_t rtt_stable_id = 0u) {
  ShiftUi4CmdMapPassBegin mp{};
  mp.hdr.opcode = static_cast<uint32_t>(SHIFT_UI4_CMD_MAP_PASS_BEGIN);
  mp.hdr.total_bytes = static_cast<uint32_t>(sizeof(mp));
  mp.rtt_stable_id = rtt_stable_id;
  mp.width = dim;
  mp.height = dim;
  mp.use_rtt = 1u;
  mp.viewport[2] = float(dim);
  mp.viewport[3] = float(dim);
  mp.viewport[5] = 1.0f;
  mp.view_proj[0] = mp.view_proj[5] = mp.view_proj[10] = mp.view_proj[15] = 1.0f;
  append_bytes(buf, &mp, sizeof(mp));
  ++cmd_count;

  const ShiftUi4MapVertex mv[4] = {
      {{-1.0f, -1.0f, 0.0f}, {0.0f, 0.0f}, color_argb},
      {{1.0f, -1.0f, 0.0f}, {1.0f, 0.0f}, color_argb},
      {{1.0f, 1.0f, 0.0f}, {1.0f, 1.0f}, color_argb},
      {{-1.0f, 1.0f, 0.0f}, {0.0f, 1.0f}, color_argb},
  };
  const uint16_t mi[6] = {0u, 1u, 2u, 0u, 2u, 3u};
  ShiftUi4CmdMapDraw md{};
  md.hdr.opcode = static_cast<uint32_t>(SHIFT_UI4_CMD_MAP_DRAW);
  md.hdr.total_bytes = static_cast<uint32_t>(sizeof(md) + sizeof(mv) + sizeof(mi));
  md.shader_mode = 2u;
  md.blend_mode = 0u;
  md.chunk_alpha = 1.0f;
  md.vertex_count = 4u;
  md.index_count = 6u;
  append_bytes(buf, &md, sizeof(md));
  append_bytes(buf, mv, sizeof(mv));
  append_bytes(buf, mi, sizeof(mi));
  ++cmd_count;

  ShiftUi4CmdMapPassEnd me{};
  me.hdr.opcode = static_cast<uint32_t>(SHIFT_UI4_CMD_MAP_PASS_END);
  me.hdr.total_bytes = static_cast<uint32_t>(sizeof(me));
  me.rtt_stable_id = rtt_stable_id;
  append_bytes(buf, &me, sizeof(me));
  ++cmd_count;
}

inline std::array<uint8_t, 4> render_map_rtt_composite_px(carview::ShiftFixedFuncUiExecutor& exec, uint32_t color_argb,
                                                          bool gamma2_encode, uint64_t fid,
                                                          uint64_t sample_stable_id = 0x2E001234ull,
                                                          uint64_t map_rtt_id = 0u, bool emit_map_pass = true) {
  constexpr uint32_t kDim = 64u;
  std::vector<uint8_t> buf;
  uint32_t cmd_count = 0u;
  if (emit_map_pass) {
    append_map_rtt_pass(buf, cmd_count, kDim, color_argb, map_rtt_id);
  }

  ShiftUi4CmdBeginPass bp{};
  bp.hdr.opcode = SHIFT_UI4_CMD_BEGIN_PASS;
  bp.hdr.total_bytes = sizeof(bp);
  bp.rt_width = kDim;
  bp.rt_height = kDim;
  bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
  bp.clear_argb = 0xFF000000u;
  bp.gamma2_encode = gamma2_encode ? 1u : 0u;
  append_bytes(buf, &bp, sizeof(bp));
  ++cmd_count;

  ShiftUi4CmdDrawFfMesh dm{};
  dm.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  dm.world[0] = dm.world[5] = dm.world[10] = dm.world[15] = 1.0f;
  dm.view[0] = dm.view[5] = dm.view[10] = dm.view[15] = 1.0f;
  dm.proj[0] = dm.proj[5] = dm.proj[10] = dm.proj[15] = 1.0f;
  dm.material.emissive[0] = dm.material.emissive[1] = dm.material.emissive[2] = 1.0f;
  dm.material.diffuse[3] = dm.material.ambient[3] = dm.material.opacity = 1.0f;
  dm.material.is_linear_input = 1u;
  dm.rs.cull_mode = 1u;
  dm.rs.viewport[2] = float(kDim);
  dm.rs.viewport[3] = float(kDim);
  dm.rs.viewport[5] = 1.0f;
  dm.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  dm.vertex_stride = 32u;
  dm.vertex_count = 6u;
  dm.index_count = 0u;
  dm.stage_count = 1u;

  ShiftUi4TexStageState st{};
  st.tex.stable_id = sample_stable_id;
  st.tex.kind = 6u;  // map render texture
  st.tex.is_srgb = 0u;
  st.tex.width = kDim;
  st.tex.height = kDim;
  st.uv_transform[0] = st.uv_transform[5] = st.uv_transform[10] = st.uv_transform[15] = 1.0f;
  const auto cmod = carview::ui4_color_stage_constants(4u);
  const auto amod = carview::ui4_alpha_stage_constants(4u);
  std::memcpy(st.color_stage, cmod.data(), 16u);
  std::memcpy(st.alpha_stage, amod.data(), 16u);
  st.saturation = 1.0f;
  st.addr_u = st.addr_v = 2u;

  const uint32_t plen = 0u;
  const float verts[6][8] = {
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {1.0f, -1.0f, 0, 0, 0, 1, 1, 0}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},  {-1.0f, 1.0f, 0, 0, 0, 1, 0, 1},
  };
  std::vector<uint8_t> rec;
  append_bytes(rec, &dm, sizeof(dm));
  append_bytes(rec, &st, sizeof(st));
  append_bytes(rec, &plen, 4u);
  append_bytes(rec, verts, sizeof(verts));
  const uint32_t rsz = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &rsz, 4u);
  append_bytes(buf, rec.data(), rec.size());
  ++cmd_count;

  ShiftUi4CmdEndPass ep{{SHIFT_UI4_CMD_END_PASS, sizeof(ShiftUi4CmdEndPass)}, 0u};
  append_bytes(buf, &ep, sizeof(ep));
  ++cmd_count;

  ShiftUi4FixedFuncCommandStream stream{
      SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), kDim, kDim, 0u, {}, cmd_count, buf.data(), uint32_t(buf.size())};
  const auto dir = std::filesystem::temp_directory_path() / ("shift_ui4_map_pwl_" + std::to_string(fid));
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::string err;
  std::array<uint8_t, 4> px{};
  if (exec.dump_stream_oracle_frame(dir, fid, stream, gamma2_encode, false, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    const size_t off = (size_t(kDim / 2u) * kDim + (kDim / 2u)) * 4u;
    if (off + 3u < img.size()) std::memcpy(px.data(), img.data() + off, 4u);
  }
  std::filesystem::remove_all(dir, ec);
  return px;
}

template <typename CheckFn>
inline void verify_ui4_map_fallback_and_vfont_fh2_parity(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  // 1. Minimap RTT fallback PWL decode: ui4_map.frag writes sqrt(color) into UNORM RTT;
  //    active_views[6] MUST decode via Xenos PWL in gamma2 mode so ui4_ff.frag does not double-sqrt.
  //    RGBA8 vertex color 0xFF2E0DFF (R=255, G=13, B=46): G=13/255=0.051 -> sqrt=0.226 (58);
  //    omitting PWL decode double-sqrts G to ~121 (+63).
  const auto g2_px = render_map_rtt_composite_px(exec, 0xFF2E0DFFu, true, 6400u);
  const auto lin_px = render_map_rtt_composite_px(exec, 0xFF2E0DFFu, false, 6401u);
  check(g2_px[0] >= 250u && g2_px[1] >= 48u && g2_px[1] <= 70u && g2_px[2] >= 95u && g2_px[2] <= 122u,
        "UI4 Map RTT fallback (kind=6): active_views[6] applies PWL decode (no double-sqrt washout on pink pin)");
  // Negative control: non-gamma2 composite reads raw sqrt RTT value directly without PWL decode or second sqrt.
  check(lin_px[0] >= 250u && std::abs(int(lin_px[1]) - int(g2_px[1])) <= 12,
        "UI4 Map RTT fallback NC: non-gamma2 composite matches single-sqrt RTT channel without double-sqrt washout");

  // 1b. Guest-authoritative MAP_PASS_* overrides stale external synthetic map texture under matching stable_id.
  constexpr uint64_t kGuestMapRtId = 0x2E009999ull;
  std::vector<uint8_t> stale_green(4u * 4u * 4u, 0u);
  for (size_t i = 0u; i < 16u; ++i) {
    stale_green[i * 4u + 1u] = 255u;
    stale_green[i * 4u + 3u] = 255u;
  }
  check(exec.upload_external_rgba(kGuestMapRtId, 4u, 4u, stale_green),
        "UI4 Map guest RTT override setup: upload synthetic green fallback");
  // Negative control: omitting MAP_PASS_* samples the stale external green texture.
  const auto nc_ext_px =
      render_map_rtt_composite_px(exec, 0xFF0000FFu, true, 6402u, kGuestMapRtId, kGuestMapRtId, false);
  check(nc_ext_px[1] >= 240u && nc_ext_px[0] <= 15u,
        "UI4 Map guest RTT override NC: without MAP_PASS_*, UI4 samples stale synthetic external texture");
  // Positive parity: guest MAP_PASS_* (red 0xFF0000FF) supersedes and clears stale external texture.
  const auto guest_px = render_map_rtt_composite_px(exec, 0xFF0000FFu, true, 6403u, kGuestMapRtId, kGuestMapRtId, true);
  check(guest_px[0] >= 240u && guest_px[1] <= 15u,
        "UI4 Map guest RTT override: guest MAP_PASS_* supersedes stale synthetic external texture");
  exec.unregister_external_texture(kGuestMapRtId);

  // 2. CR1Font drop-shadow offset scales by eff_scale / design_size (m+24 = 14.0).
  carview::Ui4VFontGpuCache vf_cache;
  carview::Ui4VectorFont vf{};
  vf.design_size = 14.0f;
  carview::Ui4VectorGlyph g0{};
  g0.code_point = 'P';
  g0.advance = 0.6f;
  g0.vertices = {{0.0f, 0.0f, 0, 1, 1}, {0.5f, 0.0f, 0, 1, 1}, {0.5f, 0.8f, 0, 1, 1}, {0.0f, 0.8f, 0, 1, 1}};
  g0.indices = {0u, 1u, 2u, 0u, 2u, 3u};
  vf.glyphs['P'] = g0;
  vf_cache.register_vfont("fh2_shadow_font", std::move(vf));

  ShiftUi4CmdDrawText dt{};
  dt.color_argb = 0xFFFFFFFFu;
  dt.size_px = 16.0f;
  dt.effects.shadow_enabled = 1u;
  dt.effects.shadow_argb = 0x7F000000u;
  dt.effects.shadow_offset[0] = 0.8f;
  dt.effects.shadow_offset[1] = 0.8f;
  const std::array<uint16_t, 1> text_p = {'P'};
  carview::Ui4VFontMeshBuild mb{};
  check(vf_cache.build_text_mesh(dt, "fh2_shadow_font", text_p, true, mb, true) && mb.vertices.size() == 8u,
        "UI4 VFont shadow scale: builds shadow + main passes");
  const float expected_ox = 0.8f * ((16.0f * (4.0f / 3.0f)) / 14.0f);
  const float got_ox = mb.vertices[0].pos[0] - mb.vertices[4].pos[0];
  const float got_oy = mb.vertices[4].pos[1] - mb.vertices[0].pos[1];  // y_up negates oy
  check(std::fabs(got_ox - expected_ox) < 1e-4f && std::fabs(got_oy - expected_ox) < 1e-4f,
        "UI4 VFont shadow scale: Y-up shadow offset equals shadow_offset * (eff_scale / design_size)");
  // Negative control: unscaled 0.8f differs by > 0.4 guest px.
  check(std::fabs(got_ox - 0.8f) > 0.4f, "UI4 VFont shadow scale NC: scaled offset rejects unscaled 0.8 guest px");

  // 3. FH2 straight-edge (u == 0) gradient clamp [-1, 1] toggle state & shader path.
  const bool prev_clamp = exec.vfont_straight_grad_clamp();
  exec.set_vfont_straight_grad_clamp(true);
  check(exec.vfont_straight_grad_clamp(), "UI4 VFont FH2 straight-edge gradient clamp setter enables clamp");
  exec.set_vfont_straight_grad_clamp(false);
  check(!exec.vfont_straight_grad_clamp(), "UI4 VFont FH2 straight-edge gradient clamp NC: disables cleanly for FH1");
  exec.set_vfont_straight_grad_clamp(prev_clamp);
}

}  // namespace ui4_test
