#pragma once
// Regression checks & FH1/FH2 negative controls for FM3 UI4 COverlayRenderer parity (#653/#665)
// and Wave P2-3D SHIFT_UI4_OP_UPLOAD_RGBA_TEX wire opcode (#688).

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "render/ui4_ff_executor.h"
#include "ui4_ff_fm3_msaa_checks.h"

namespace ui4_test {

inline void fm3p_append(std::vector<uint8_t>& dst, const void* src, size_t n) {
  const auto* p = static_cast<const uint8_t*>(src);
  dst.insert(dst.end(), p, p + n);
}

inline void fm3p_id4(float m[16]) {
  std::memset(m, 0, sizeof(float) * 16u);
  m[0] = m[5] = m[10] = m[15] = 1.0f;
}

inline ShiftUi4CmdBeginPass fm3p_make_bp(uint32_t dim, uint8_t snap, uint32_t clear_argb = 0xFF000000u) {
  ShiftUi4CmdBeginPass bp{};
  bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
  bp.rt_width = bp.rt_height = dim;
  bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
  bp.clear_argb = clear_argb;
  bp.fm3_pixel_snap = snap;
  return bp;
}

inline std::vector<uint8_t> render_fm3_stream_rgba(carview::ShiftFixedFuncUiExecutor& exec,
                                                   const std::vector<uint8_t>& buf, uint32_t cmd_count, uint32_t dim,
                                                   uint64_t fid) {
  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_fm3_p653_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  ShiftUi4FixedFuncCommandStream st{
      SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), dim, dim, 0u, {}, cmd_count, buf.data(), uint32_t(buf.size())};
  std::string err;
  std::vector<uint8_t> img;
  if (exec.dump_stream_oracle_frame(dir, fid, st, false, false, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    img.assign((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
  }
  std::filesystem::remove_all(dir, ec);
  return img;
}

inline void fm3p_push_upload_rgba(std::vector<uint8_t>& dst, uint64_t id, uint16_t w, uint16_t h,
                                  const std::vector<uint8_t>& px) {
  ShiftUi4CmdUploadRgbaTex u{};
  u.hdr.opcode = SHIFT_UI4_OP_UPLOAD_RGBA_TEX;
  u.hdr.total_bytes = uint32_t((sizeof(u) + px.size() + 3u) & ~size_t(3u));
  u.stable_id = id;
  u.width = w;
  u.height = h;
  fm3p_append(dst, &u, sizeof(u));
  fm3p_append(dst, px.data(), px.size());
  while ((dst.size() & 3u) != 0u) dst.push_back(0u);
}

inline void fm3p_push_raw_tex_quad(std::vector<uint8_t>& dst, float x0, float x1, uint64_t id) {
  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  fm3p_id4(d.world);
  fm3p_id4(d.view);
  fm3p_id4(d.proj);
  d.material.diffuse[0] = d.material.diffuse[1] = d.material.diffuse[2] = d.material.diffuse[3] = 1.0f;
  d.material.ambient[3] = d.material.opacity = 1.0f;
  d.material.is_linear_input = 1u;
  d.rs.cull_mode = 1u;
  d.stage_count = 1u;
  d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u;
  d.vertex_stride = 32u;
  ShiftUi4TexStageState st{};
  fm3p_id4(st.uv_transform);
  st.color_stage[0] = st.color_stage[1] = st.alpha_stage[0] = st.alpha_stage[1] = st.saturation = 1.0f;
  st.addr_u = st.addr_v = 2u;
  st.tex.kind = 7u;
  st.tex.stable_id = id;
  const float v[6][8] = {{x0, -1, 0, 0, 0, 1, 0, 0}, {x1, -1, 0, 0, 0, 1, 1, 0}, {x1, 1, 0, 0, 0, 1, 1, 1},
                         {x0, -1, 0, 0, 0, 1, 0, 0}, {x1, 1, 0, 0, 0, 1, 1, 1},  {x0, 1, 0, 0, 0, 1, 0, 1}};
  std::vector<uint8_t> rec;
  fm3p_append(rec, &d, sizeof(d));
  fm3p_append(rec, &st, sizeof(st));
  const uint32_t plen = 0u;
  fm3p_append(rec, &plen, 4u);
  fm3p_append(rec, v, sizeof(v));
  const uint32_t tot = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &tot, 4u);
  fm3p_append(dst, rec.data(), rec.size());
}

template <typename CheckFn>
inline void verify_ui4_upload_rgba_tex_opcode(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  constexpr uint32_t kDim = 64u;
  static_assert(sizeof(ShiftUi4CmdUploadRgbaTex) == 24u, "ShiftUi4CmdUploadRgbaTex wire header must be 24B");

  // (a) Pre-pass 4x4 colored card + mid-pass 1x1 #000000FF unloaded card over green clear.
  {
    std::vector<uint8_t> card(4u * 4u * 4u);
    for (size_t i = 0; i < card.size(); i += 4u) {
      card[i] = 220u, card[i + 1u] = 40u, card[i + 2u] = 80u, card[i + 3u] = 255u;
    }
    const std::vector<uint8_t> blk{0u, 0u, 0u, 255u};
    std::vector<uint8_t> b;
    fm3p_push_upload_rgba(b, 0x688001ull, 4u, 4u, card);
    const ShiftUi4CmdBeginPass bp = fm3p_make_bp(kDim, 0u, 0xFF00FF00u);
    fm3p_append(b, &bp, sizeof(bp));
    fm3p_push_raw_tex_quad(b, -1.0f, 0.0f, 0x688001ull);
    fm3p_push_upload_rgba(b, 0x688002ull, 1u, 1u, blk);  // mid-pass upload tests suspend/resume
    fm3p_push_raw_tex_quad(b, 0.0f, 1.0f, 0x688002ull);
    const auto img = render_fm3_stream_rgba(exec, b, 5u, kDim, 6880u);
    const size_t il = (size_t(32u) * kDim + 16u) * 4u;
    const size_t ir = (size_t(32u) * kDim + 48u) * 4u;
    check(exec.last_stats().unresolved_textures == 0u && exec.last_stats().invalid_records == 0u &&
              il + 3u < img.size() && ir + 3u < img.size() && img[il] > 210u && img[il + 1u] < 50u &&
              img[il + 2u] > 70u && img[ir] < 5u && img[ir + 1u] < 5u && img[ir + 2u] < 5u,
          "P2-3D: UPLOAD_RGBA_TEX renders 4x4 colored card + mid-pass 1x1 #000000FF card (0 unresolved)");
  }

  // (b) Rapid 10-frame overwrite + resize (2x2 <-> 4x4) on same stable_id uses in-band ring uploads cleanly.
  {
    const uint64_t ib_before = exec.inband_rgba_upload_count();
    std::vector<uint8_t> last_img;
    for (uint32_t fi = 0u; fi < 10u; ++fi) {
      const uint16_t d = (fi & 1u) ? 4u : 2u;
      std::vector<uint8_t> px(size_t(d) * d * 4u);
      for (size_t i = 0; i < px.size(); i += 4u) {
        px[i] = (fi & 1u) ? 20u : 240u, px[i + 1u] = 30u, px[i + 2u] = (fi & 1u) ? 240u : 20u, px[i + 3u] = 255u;
      }
      std::vector<uint8_t> b;
      fm3p_push_upload_rgba(b, 0x688003ull, d, d, px);
      const ShiftUi4CmdBeginPass bp = fm3p_make_bp(kDim, 0u);
      fm3p_append(b, &bp, sizeof(bp));
      fm3p_push_raw_tex_quad(b, -1.0f, 1.0f, 0x688003ull);
      last_img = render_fm3_stream_rgba(exec, b, 3u, kDim, 6881u + fi);
    }
    const size_t ic = (size_t(32u) * kDim + 32u) * 4u;
    check(exec.inband_rgba_upload_count() == ib_before + 10u && exec.last_stats().unresolved_textures == 0u &&
              ic + 3u < last_img.size() && last_img[ic] < 35u && last_img[ic + 2u] > 230u,
          "P2-3D: rapid 10-frame UPLOAD_RGBA_TEX overwrite+resize uses 10/10 in-band uploads & fresh blue frame");
  }

  // (c) Negative controls: truncated payload, zero stable_id, and dim > SHIFT_UI4_MAX_UPLOAD_DIM rejected cleanly.
  {
    std::vector<uint8_t> b;
    const std::vector<uint8_t> short_px{1u, 2u, 3u, 4u};
    fm3p_push_upload_rgba(b, 0x688004ull, 4u, 4u, short_px);
    fm3p_push_upload_rgba(b, 0ull, 1u, 1u, short_px);
    fm3p_push_upload_rgba(b, 0x688005ull, 4096u, 1u, short_px);
    (void)render_fm3_stream_rgba(exec, b, 3u, kDim, 6899u);
    check(exec.last_stats().invalid_records == 3u,
          "P2-3D NC: truncated payload, zero stable_id, and >2048 dim rejected (invalid_records==3)");
  }
}

inline void fm3p_push_clear_depth(std::vector<uint8_t>& dst, float depth_val, uint8_t clear_stencil) {
  ShiftUi4CmdClearDepth cd{};
  cd.hdr = {SHIFT_UI4_CMD_CLEAR_DEPTH, sizeof(cd)};
  cd.depth_value = depth_val;
  cd.clear_stencil = clear_stencil;
  fm3p_append(dst, &cd, sizeof(cd));
}

inline void fm3p_push_revz_quad(std::vector<uint8_t>& dst, float x0, float x1, float wz, const float diff[4],
                                float opacity, uint8_t z_en, uint8_t z_wr, uint8_t z_fn) {
  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  fm3p_id4(d.world);
  fm3p_id4(d.view);
  fm3p_id4(d.proj);
  // Retail FM3 Pause orthographic depth projection (proj[10]=1e-5, proj[14]=-1e-4, view_z=+600 -> z_ndc~0.0057..0.0059).
  d.view[14] = 600.0f;
  d.world[14] = wz;
  d.proj[10] = 1e-5f;
  d.proj[14] = -1e-4f;
  std::memcpy(d.material.diffuse, diff, 16u);
  d.material.ambient[3] = 1.0f;
  d.material.opacity = opacity;
  d.material.is_linear_input = 1u;
  d.rs.alpha_blend_enable = 1u;
  d.rs.src_blend = 6u;
  d.rs.dst_blend = 7u;
  d.rs.blend_op = 1u;
  d.rs.cull_mode = 1u;
  d.rs.z_enable = z_en;
  d.rs.z_write_enable = z_wr;
  d.rs.z_func = z_fn;
  d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u;
  d.vertex_stride = 32u;
  const float v[6][8] = {{x0, -1, 0, 0, 0, 1, 0, 0}, {x1, -1, 0, 0, 0, 1, 1, 0}, {x1, 1, 0, 0, 0, 1, 1, 1},
                         {x0, -1, 0, 0, 0, 1, 0, 0}, {x1, 1, 0, 0, 0, 1, 1, 1},  {x0, 1, 0, 0, 0, 1, 0, 1}};
  std::vector<uint8_t> rec;
  fm3p_append(rec, &d, sizeof(d));
  fm3p_append(rec, v, sizeof(v));
  const uint32_t tot = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &tot, 4u);
  fm3p_append(dst, rec.data(), rec.size());
}

template <typename CheckFn>
inline void verify_fm3_ui4_cleardepth_and_revz(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  static_assert(sizeof(ShiftUi4CmdClearDepth) == 16u, "ShiftUi4CmdClearDepth wire struct must be 16B");
  constexpr uint32_t kDim = 64u;
  auto px = [&](const std::vector<uint8_t>& img, uint32_t x, uint32_t y) -> std::array<int, 3> {
    const size_t i = (size_t(y) * kDim + x) * 4u;
    return (i + 2u < img.size()) ? std::array<int, 3>{int(img[i]), int(img[i + 1u]), int(img[i + 2u])}
                                 : std::array<int, 3>{-1, -1, -1};
  };
  const float accent[4] = {180.0f / 255.0f, 180.0f / 255.0f, 180.0f / 255.0f, 1.0f};
  const float orange[4] = {241.0f / 255.0f, 66.0f / 255.0f, 35.0f / 255.0f, 1.0f};
  const float scrim[4] = {0.0f, 0.0f, 0.0f, 0.30f};
  const float strip[4] = {0.0f, 0.0f, 0.0f, 0.20f};
  const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  const float red[4] = {0.9f, 0.1f, 0.1f, 1.0f};
  const float blue[4] = {0.1f, 0.2f, 0.9f, 1.0f};

  // (a) FM3 Pause RESTART + Left Accent Bar + Backmost Scrim (wz=-20 opaque vs wz=0/-1 scrim vs wz=-22 foreground).
  {
    std::vector<uint8_t> b;
    const ShiftUi4CmdBeginPass bp = fm3p_make_bp(kDim, 1u);
    fm3p_append(b, &bp, sizeof(bp));
    fm3p_push_revz_quad(b, -1.0f, -0.5f, -20.0f, accent, 1.0f, 0u, 1u, 4u);  // idx=7 accent (x=0..15)
    fm3p_push_revz_quad(b, -0.5f, 0.5f, -20.0f, orange, 1.0f, 0u, 1u, 4u);   // idx=8 RESTART (x=16..47)
    fm3p_push_revz_quad(b, -1.0f, 1.0f, 0.0f, scrim, 0.30f, 0u, 0u, 4u);     // idx=9 backmost fullscreen scrim
    fm3p_push_revz_quad(b, -1.0f, -0.5f, -1.0f, strip, 0.20f, 0u, 0u, 4u);   // idx=15 backmost left vertical strip
    fm3p_push_revz_quad(b, 0.5f, 1.0f, -22.0f, white, 1.0f, 0u, 0u, 4u);     // idx=85 foreground white (x=48..63)
    const auto img = render_fm3_stream_rgba(exec, b, 6u, kDim, 7400u);
    const auto p_acc = px(img, 8u, 32u);
    const auto p_rst = px(img, 32u, 32u);
    const auto p_fg = px(img, 56u, 32u);
    check(std::abs(p_acc[0] - 180) <= 1 && std::abs(p_rst[0] - 241) <= 1 && std::abs(p_rst[1] - 66) <= 1 &&
              std::abs(p_rst[2] - 35) <= 1 && p_fg[0] > 250,
          "P2-5C: FM3 Reverse-Z culls backmost scrim/strip behind RESTART [241,66,35] & accent [180] while keeping fg");
  }

  // (b) Mid-pass SHIFT_UI4_CMD_CLEAR_DEPTH=10 clears Reverse-Z depth to 0.0f so Layer 2 wz=0 blue draws over wz=-20 red;
  //     NC without CLEAR_DEPTH culls Layer 2 wz=0 blue so pixel stays red.
  for (int with_clear : {1, 0}) {
    std::vector<uint8_t> b;
    const ShiftUi4CmdBeginPass bp = fm3p_make_bp(kDim, 1u);
    fm3p_append(b, &bp, sizeof(bp));
    fm3p_push_revz_quad(b, -1.0f, 1.0f, -20.0f, red, 1.0f, 1u, 1u, 7u);
    if (with_clear) fm3p_push_clear_depth(b, 0.0f, 1u);
    fm3p_push_revz_quad(b, -1.0f, 1.0f, 0.0f, blue, 1.0f, 1u, 1u, 7u);
    const auto img = render_fm3_stream_rgba(exec, b, with_clear ? 4u : 3u, kDim, 7401u + uint64_t(with_clear));
    const auto c = px(img, 32u, 32u);
    if (with_clear) {
      check(c[2] > 200 && c[0] < 50 && exec.last_stats().depth_clears == 1u && exec.last_stats().invalid_records == 0u,
            "P2-5C: SHIFT_UI4_CMD_CLEAR_DEPTH=10 resets Reverse-Z depth so Layer 2 wz=0 draws over Layer 1 wz=-20");
    } else {
      check(c[0] > 200 && c[2] < 50 && exec.last_stats().depth_clears == 0u,
            "P2-5C NC: without CLEAR_DEPTH, Layer 2 wz=0 is depth-culled behind Layer 1 wz=-20");
    }
  }

  // (c) Negative control: truncated 8B CLEAR_DEPTH record rejected cleanly (invalid_records==1).
  {
    std::vector<uint8_t> b;
    const ShiftUi4CmdBeginPass bp = fm3p_make_bp(kDim, 1u);
    fm3p_append(b, &bp, sizeof(bp));
    const ShiftUi4CmdHeader bad_cd{SHIFT_UI4_CMD_CLEAR_DEPTH, sizeof(ShiftUi4CmdHeader)};
    fm3p_append(b, &bad_cd, sizeof(bad_cd));
    (void)render_fm3_stream_rgba(exec, b, 2u, kDim, 7405u);
    check(exec.last_stats().invalid_records == 1u && exec.last_stats().depth_clears == 0u,
          "P2-5C NC: truncated CLEAR_DEPTH rejected (invalid_records==1)");
  }

  // (d) FH1/FH2 NC (fm3_pixel_snap==0) & un-hooked FM3 NC (no Z signals): never force-enable Reverse-Z culling.
  for (uint8_t snap : {uint8_t(0u), uint8_t(1u)}) {
    std::vector<uint8_t> b;
    const ShiftUi4CmdBeginPass bp = fm3p_make_bp(kDim, snap);
    fm3p_append(b, &bp, sizeof(bp));
    fm3p_push_revz_quad(b, -1.0f, 1.0f, -20.0f, red, 1.0f, 0u, 0u, 4u);
    fm3p_push_revz_quad(b, -1.0f, 1.0f, 0.0f, blue, 1.0f, 0u, 0u, 4u);
    const auto img = render_fm3_stream_rgba(exec, b, 3u, kDim, 7410u + snap);
    const auto c = px(img, 32u, 32u);
    check(c[2] > 200 && c[0] < 50, snap ? "P2-5C NC (un-hooked FM3): zero Z signals keeps Reverse-Z disabled"
                                        : "P2-5C NC (FH1/FH2): fm3_pixel_snap==0 never activates FM3 Reverse-Z");
  }
}

template <typename CheckFn>
inline void verify_fm3_ui4_parity_contracts(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  constexpr uint32_t kDim = 64u;
  auto px_r = [&](const std::vector<uint8_t>& img, uint32_t x, uint32_t y) -> int {
    const size_t i = (size_t(y) * kDim + x) * 4u;
    return (i + 3u < img.size()) ? int(img[i]) : -1;
  };

  // FM3 COverlayRenderer fades alpha linearly across |ndc| in [0.7, 1.0]; FH1/FH2 NC stays flat.
  for (uint8_t snap : {uint8_t(1u), uint8_t(0u)}) {
    std::vector<uint8_t> b;
    const ShiftUi4CmdBeginPass bp = fm3p_make_bp(kDim, snap);
    fm3p_append(b, &bp, sizeof(bp));
    ShiftUi4CmdDrawOverlay ov{};
    ov.hdr.opcode = SHIFT_UI4_CMD_DRAW_OVERLAY;
    ov.prim_type = 1u;
    ov.vertex_count = 6u;
    ov.vertex_stride = 16u;
    fm3p_id4(ov.transform);
    ov.uv_scale[0] = ov.uv_scale[1] = ov.global_alpha = 1.0f;
    ov.rs.alpha_blend_enable = 1u;
    ov.rs.src_blend = 6u;
    ov.rs.dst_blend = 7u;
    ov.rs.blend_op = 1u;
    ov.rs.cull_mode = 1u;
    struct V16 {
      float x, y, z;
      uint32_t argb;
    };
    const V16 vs[6] = {{-1, -1, 0, 0xFFFFFFFFu}, {1, -1, 0, 0xFFFFFFFFu}, {1, 1, 0, 0xFFFFFFFFu},
                       {-1, -1, 0, 0xFFFFFFFFu}, {1, 1, 0, 0xFFFFFFFFu},  {-1, 1, 0, 0xFFFFFFFFu}};
    std::vector<uint8_t> rec;
    fm3p_append(rec, &ov, sizeof(ov));
    fm3p_append(rec, vs, sizeof(vs));
    const uint32_t total = uint32_t(rec.size());
    std::memcpy(rec.data() + 4u, &total, 4u);
    fm3p_append(b, rec.data(), rec.size());
    const auto img = render_fm3_stream_rgba(exec, b, 2u, kDim, 6160u + snap);
    const int mid = px_r(img, 32u, 32u), fade = px_r(img, 59u, 32u), edge = px_r(img, 63u, 32u);
    if (snap) {
      check(mid > 250 && fade > 80 && fade < 160 && edge < 35, "FM3 overlay edge fade |ndc| in [0.7, 1.0]");
    } else {
      check(mid > 250 && fade > 245 && edge > 245, "FH1/FH2 NC: overlay stays un-faded across edges");
    }
  }
  verify_ui4_upload_rgba_tex_opcode(exec, check);
  verify_fm3_ui4_cleardepth_and_revz(exec, check);
  verify_fm3_ui4_msaa2_and_negative_controls(exec, check);

  // Wave P4 FM4 UI4 readiness: gamma2=1 + pixel_snap=1 + dual pass_mode=1 DigitalGauge RTTs (512x288 cockpit +
  // 1024x576 HUD) preserve cockpit RTT ID while both targets remain valid; NC proves 1024x576-only binds cleanly.
  {
    auto push_rtt_pass = [](std::vector<uint8_t>& out, uint64_t rtt_id, uint16_t rw, uint16_t rh) {
      ShiftUi4CmdBeginPass bp{};
      bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
      bp.pass_mode = 1u;
      bp.gamma2_encode = 1u;
      bp.fm3_pixel_snap = 1u;
      bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
      bp.rt_target_id = rtt_id;
      bp.rt_width = rw;
      bp.rt_height = rh;
      fm3p_append(out, &bp, sizeof(bp));
      ShiftUi4CmdEndPass ep{{SHIFT_UI4_CMD_END_PASS, sizeof(ep)}};
      fm3p_append(out, &ep, sizeof(ep));
    };
    std::vector<uint8_t> dual;
    push_rtt_pass(dual, 0xF4C0C001ull, 512u, 288u);
    push_rtt_pass(dual, 0xF4D0D002ull, 1024u, 576u);
    (void)render_fm3_stream_rgba(exec, dual, 4u, kDim, 7610u);
    const auto* r512 = exec.find_rtt_target(0xF4C0C001ull);
    const auto* r1024 = exec.find_rtt_target(0xF4D0D002ull);
    check(exec.last_digital_gauge_rtt_id() == 0xF4C0C001ull && r512 && r512->color_view && r1024 && r1024->color_view,
          "P4-FM4: dual 512x288 + 1024x576 pass_mode=1 RTTs keep cockpit 512x288 ID with both views valid");

    std::vector<uint8_t> hud_only;
    push_rtt_pass(hud_only, 0xF4D0D003ull, 1024u, 576u);
    (void)render_fm3_stream_rgba(exec, hud_only, 2u, kDim, 7611u);
    check(exec.last_digital_gauge_rtt_id() == 0xF4D0D003ull,
          "P4-FM4 NC: 1024x576-only pass_mode=1 stream binds 1024x576 digital gauge RTT ID");

    // Non-16:9 safe-frame projection_mode=1 viewport scaling checks (4K 16:9, 21:9 ultrawide, 16:10, 1:1 RTT).
    const auto vp4k = carview::ui4_scale_viewport_rect(0, 0, 1280, 720, 1280, 720, 3840, 2160, false);
    const auto vp21 = carview::ui4_scale_viewport_rect(0, 0, 1280, 720, 1280, 720, 2560, 1080, false);
    const auto vp16 = carview::ui4_scale_viewport_rect(0, 0, 1280, 720, 1280, 720, 1920, 1200, false);
    const auto vprtt = carview::ui4_scale_viewport_rect(0, 0, 512, 288, 512, 288, 512, 288, true);
    check(std::fabs(vp4k[2] - 3840.0f) < 0.5f && std::fabs(vp21[0] - 320.0f) < 0.5f &&
              std::fabs(vp21[2] - 1920.0f) < 0.5f && std::fabs(vp16[1] - 60.0f) < 0.5f &&
              std::fabs(vp16[3] - 1080.0f) < 0.5f && std::fabs(vprtt[2] - 512.0f) < 0.5f,
          "P4-FM4: safe-frame viewport scaling exact across 4K, 21:9 ultrawide, 16:10, and 1:1 RTT");
  }
}

}  // namespace ui4_test
