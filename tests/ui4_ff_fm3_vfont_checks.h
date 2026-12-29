#pragma once
// Regression checks for FM3 straight-stroke .dt vector font glyphs under D3DCULL_CW bank state
// and Vulkan spec guards for off-screen / negative scissors & viewport depth bounds (#502/#506).

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "render/ui4_ff_executor.h"
#include "shift/vfs/vfs.h"
#include "titles/shared/ui4_ff_forzatech_codecs.h"
#include "ui4_ff_fm3_parity_checks.h"

namespace ui4_test {

inline void fm3_append_bytes(std::vector<uint8_t>& dst, const void* src, size_t n) {
  const auto* p = static_cast<const uint8_t*>(src);
  dst.insert(dst.end(), p, p + n);
}

inline void fm3_pad4(std::vector<uint8_t>& dst) {
  while ((dst.size() & 3u) != 0u) dst.push_back(0u);
}

inline void fm3_set_id4(float m[16]) {
  std::memset(m, 0, sizeof(float) * 16u);
  m[0] = m[5] = m[10] = m[15] = 1.0f;
}

inline uint32_t render_vfont_char_lit_pixels(carview::ShiftFixedFuncUiExecutor& exec, const std::string& font_name,
                                             uint16_t ch, uint8_t cull_mode, uint64_t fid) {
  constexpr uint32_t kDim = 64u;
  std::vector<uint8_t> buf;
  ShiftUi4CmdBeginPass bp{};
  bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
  bp.rt_width = kDim;
  bp.rt_height = kDim;
  bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
  bp.clear_argb = 0xFF000000u;
  bp.gamma2_encode = 0u;
  fm3_append_bytes(buf, &bp, sizeof(bp));

  ShiftUi4CmdDrawText dt{};
  dt.hdr.opcode = SHIFT_UI4_CMD_DRAW_TEXT;
  fm3_set_id4(dt.world);
  dt.world[12] = -14.0f;
  dt.world[13] = 20.0f;
  fm3_set_id4(dt.view);
  std::memset(dt.proj, 0, sizeof(dt.proj));
  dt.proj[0] = 2.0f / float(kDim);
  dt.proj[5] = 2.0f / float(kDim);
  dt.proj[10] = 1.0f;
  dt.proj[15] = 1.0f;
  dt.rs.alpha_blend_enable = 1u;
  dt.rs.src_blend = 6u;
  dt.rs.dst_blend = 7u;
  dt.rs.blend_op = 1u;
  dt.rs.cull_mode = cull_mode;
  dt.rs.viewport[2] = float(kDim);
  dt.rs.viewport[3] = float(kDim);
  dt.rs.viewport[5] = 1.0f;
  dt.color_argb = 0xFFFFFFFFu;
  dt.size_px = 36.0f;
  dt.font_name_bytes = uint32_t(font_name.size());
  dt.utf16_chars = 1u;

  std::vector<uint8_t> rec;
  fm3_append_bytes(rec, &dt, sizeof(dt));
  fm3_append_bytes(rec, font_name.data(), font_name.size());
  fm3_pad4(rec);
  fm3_append_bytes(rec, &ch, sizeof(ch));
  fm3_pad4(rec);
  const uint32_t total = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &total, 4u);
  fm3_append_bytes(buf, rec.data(), rec.size());

  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_fm3_vf_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), kDim, kDim, 0u, {}, 2u, buf.data(),
                                    uint32_t(buf.size())};
  std::string err;
  uint32_t lit = 0u;
  if (exec.dump_stream_oracle_frame(dir, fid, st, false, false, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    for (size_t i = 0; i + 3u < img.size(); i += 4u) {
      if (img[i] > 180u && img[i + 1u] > 180u && img[i + 2u] > 180u) ++lit;
    }
  }
  std::filesystem::remove_all(dir, ec);
  return lit;
}

inline uint32_t render_ff_quad_with_rs(carview::ShiftFixedFuncUiExecutor& exec, const ShiftUi4RenderState& rs,
                                       bool cw_winding, uint64_t fid) {
  constexpr uint32_t kDim = 32u;
  std::vector<uint8_t> buf;
  ShiftUi4CmdBeginPass bp{};
  bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
  bp.rt_width = kDim;
  bp.rt_height = kDim;
  bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
  bp.clear_argb = 0xFF000000u;
  fm3_append_bytes(buf, &bp, sizeof(bp));

  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  fm3_set_id4(d.world);
  fm3_set_id4(d.view);
  fm3_set_id4(d.proj);
  d.material.emissive[0] = d.material.emissive[1] = d.material.emissive[2] = 1.0f;
  d.material.diffuse[3] = d.material.ambient[3] = d.material.opacity = 1.0f;
  d.material.is_linear_input = 1u;
  d.rs = rs;
  d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u;
  d.vertex_stride = 32u;
  d.flags = SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES;
  const float verts_cw[6][8] = {
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},  {1.0f, -1.0f, 0, 0, 0, 1, 1, 0},
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {-1.0f, 1.0f, 0, 0, 0, 1, 0, 1}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},
  };
  const float verts_ccw[6][8] = {
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {1.0f, -1.0f, 0, 0, 0, 1, 1, 0}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},  {-1.0f, 1.0f, 0, 0, 0, 1, 0, 1},
  };
  std::vector<uint8_t> rec;
  fm3_append_bytes(rec, &d, sizeof(d));
  fm3_append_bytes(rec, cw_winding ? verts_cw : verts_ccw, sizeof(verts_cw));
  fm3_pad4(rec);
  const uint32_t total = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &total, 4u);
  fm3_append_bytes(buf, rec.data(), rec.size());

  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_fm3_ffrs_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), kDim, kDim, 0u, {}, 2u, buf.data(),
                                    uint32_t(buf.size())};
  std::string err;
  uint32_t lit = 0u;
  if (exec.dump_stream_oracle_frame(dir, fid, st, false, false, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    for (size_t i = 0; i + 3u < img.size(); i += 4u) {
      if (img[i] > 180u && img[i + 1u] > 180u && img[i + 2u] > 180u) ++lit;
    }
  }
  std::filesystem::remove_all(dir, ec);
  return lit;
}

template <typename CheckFn>
inline void verify_fm3_vfont_straight_glyphs(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  // 1. Synthetic CW-wound straight glyph ('!') + CCW-wound glyph ('A') under FM3 BankState cull_mode=2 (D3DCULL_CW).
  carview::Ui4VectorFont synth{};
  synth.ascent_em = 0.8f;
  synth.line_height_em = 1.1f;
  carview::Ui4VectorGlyph g_cw{};
  g_cw.code_point = uint32_t('!');
  g_cw.advance = 0.4f;
  g_cw.vertices = {
      {0.1f, 0.0f, 0.0f, 0.0f, 1.0f},
      {0.35f, 0.0f, 0.0f, 0.0f, 1.0f},
      {0.35f, 0.8f, 0.0f, 0.0f, 1.0f},
      {0.1f, 0.8f, 0.0f, 0.0f, 1.0f},
  };
  g_cw.indices = {0u, 2u, 1u, 0u, 3u, 2u};
  carview::Ui4VectorGlyph g_ccw = g_cw;
  g_ccw.code_point = uint32_t('A');
  g_ccw.indices = {0u, 1u, 2u, 0u, 2u, 3u};
  synth.glyphs[g_cw.code_point] = g_cw;
  synth.glyphs[g_ccw.code_point] = g_ccw;
  exec.vfont_cache().register_vfont("fm3_synth_winding", std::move(synth));

  const uint32_t cw_lit = render_vfont_char_lit_pixels(exec, "fm3_synth_winding", uint16_t('!'), 2u, 6100u);
  const uint32_t ccw_lit = render_vfont_char_lit_pixels(exec, "fm3_synth_winding", uint16_t('A'), 2u, 6101u);
  check(cw_lit > 20u && ccw_lit > 20u,
        "FM3 vfont: both CW-wound and CCW-wound straight glyphs render under BankState cull_mode=2");

  // Negative control: FF mesh CW back-face is STILL culled under cull_mode=2 while cull_mode=1 renders.
  ShiftUi4RenderState rs_cw{};
  rs_cw.viewport[2] = 32.0f;
  rs_cw.viewport[3] = 32.0f;
  rs_cw.viewport[5] = 1.0f;
  rs_cw.cull_mode = 2u;
  const uint32_t ff_culled = render_ff_quad_with_rs(exec, rs_cw, true, 6102u);
  rs_cw.cull_mode = 1u;
  const uint32_t ff_nocull = render_ff_quad_with_rs(exec, rs_cw, true, 6103u);
  check(ff_culled == 0u && ff_nocull > 20u,
        "FM3 vfont NC: FF CW back-face still culled under cull_mode=2 while cull_mode=1 renders");

  // 2. Vulkan spec guards (#506): off-screen negative scissor, empty scissor, out-of-range viewport depth, partial clip.
  ShiftUi4RenderState rs_off = rs_cw;
  rs_off.scissor_enable = 1u;
  rs_off.scissor_rect[0] = -300;
  rs_off.scissor_rect[1] = 8;
  rs_off.scissor_rect[2] = 200;
  rs_off.scissor_rect[3] = 16;
  rs_off.viewport[4] = -5.0f;
  rs_off.viewport[5] = 9.0f;
  const uint32_t off_lit = render_ff_quad_with_rs(exec, rs_off, false, 6104u);
  rs_off.scissor_rect[0] = 0;
  rs_off.scissor_rect[2] = 0;
  const uint32_t empty_lit = render_ff_quad_with_rs(exec, rs_off, false, 6105u);
  rs_off.scissor_rect[0] = -16;
  rs_off.scissor_rect[1] = 0;
  rs_off.scissor_rect[2] = 32;
  rs_off.scissor_rect[3] = 32;
  const uint32_t half_lit = render_ff_quad_with_rs(exec, rs_off, false, 6106u);
  check(off_lit == 0u && empty_lit == 0u && half_lit > 200u && half_lit < 600u,
        "P2-4 guard (#506): off-screen/empty scissors skip cleanly; partial negative scissor & depth clamp render");

  // 2b. FM3 CR1Font ComputeTextOrigin vertical baseline & xy_offset[1] clamp vs FH1 negative control.
  {
    carview::Ui4VectorFont fm3_f{};
    fm3_f.ascent_em = 1874.0f / 2048.0f;
    fm3_f.line_height_em = (1874.0f - (-504.0f)) / 2048.0f;  // 1.161133 (retail d_vector_aa.dt)
    fm3_f.glyphs['P'] = {'P', 0.6f, {{0, 0, 0, 0, 0}, {0.6f, 0, 1, 0, 0}, {0.6f, 0.7f, 1, 1, 0}}, {0, 1, 2}};
    exec.vfont_cache().register_vfont("fm3_origin_d", fm3_f);
    ShiftUi4CmdDrawText dt{};
    dt.size_px = 32.0f;
    dt.explicit_h = 32.0f * (4.0f / 3.0f);
    dt.vert_align = 1u;
    dt.xy_offset[1] = 180;
    dt.color_argb = 0xFFFFFFFFu;
    const std::array<uint16_t, 1> u16{'P'};
    carview::Ui4VFontMeshBuild mb_fm3{}, mb_fh1{}, mb_clamped{};
    check(exec.vfont_cache().build_text_mesh(dt, "fm3_origin_d", u16, false, mb_fm3, true, true) &&
              exec.vfont_cache().build_text_mesh(dt, "fm3_origin_d", u16, true, mb_fh1, true, false),
          "FM3 & FH1 ComputeTextOrigin meshes built cleanly");
    const float dy_up = mb_fm3.vertices[0].pos[1] - mb_fh1.vertices[0].pos[1];
    check(std::fabs(dy_up - 0.5f * (fm3_f.line_height_em - 1.0f) * dt.explicit_h) < 0.02f && dy_up > 3.3f,
          "FM3 ComputeTextOrigin lifts 32pt vert_align=1 text by +3.44px (matches Xenos PAUSE MENU)");
    dt.xy_offset[1] = 30;
    check(exec.vfont_cache().build_text_mesh(dt, "fm3_origin_d", u16, false, mb_clamped, true, true) &&
              std::fabs(mb_clamped.vertices[0].pos[1] - (15.0f - fm3_f.ascent_em * dt.explicit_h)) < 0.02f,
          "FM3 ComputeTextOrigin clamps vert_align=1 height by xy_offset[1]");
    std::ifstream vf_in(std::string(SHIFT_SOURCE_DIR) + "/apps/carview/shaders/ui4_ff.vert", std::ios::binary);
    const std::string vf_src((std::istreambuf_iterator<char>(vf_in)), std::istreambuf_iterator<char>());
    check(vf_src.find("+ vec2(0.0, -1.0)") != std::string::npos,
          "ui4_ff.vert FM3 pixel-snap uses Vulkan (0.0, -1.0) D3D9 half-pixel conversion");
  }

  // 2c. FM3 UI4 parity contracts (#653).
  verify_fm3_ui4_parity_contracts(exec, check);
  const auto fonts_zip_path =
      std::filesystem::path(SHIFT_SOURCE_DIR).parent_path() / "cobalt-shift/.local/game/disc/Media/UI/Fonts.zip";
  if (!std::filesystem::exists(fonts_zip_path)) return;
  auto zip = shift::vfs::ZipArchiveMount::open(fonts_zip_path);
  if (!zip) return;
  const auto codecs = carview::make_forzatech_ui4_asset_codecs();
  const std::array<const char*, 2> dt_files = {"a_vector_aa.dt", "b_vector_aa.dt"};
  const std::array<char, 8> straight_chars = {'!', ':', '.', 'l', 'i', 'I', '-', '/'};
  uint64_t fid = 6200u;
  for (const char* dt_name : dt_files) {
    std::vector<uint8_t> raw;
    if (!zip->read_file(dt_name, raw) || raw.empty()) continue;
    carview::Ui4VectorFont parsed;
    check(codecs.decode_vfont(raw, parsed) && !parsed.glyphs.empty(), "FM3 retail .dt decode succeeded");
    const std::string key = std::string("fm3_retail_") + dt_name;
    exec.vfont_cache().register_vfont(key, std::move(parsed));
    for (char ch : straight_chars) {
      const uint32_t lit = render_vfont_char_lit_pixels(exec, key, uint16_t(ch), 2u, fid++);
      const std::string msg = std::string("FM3 retail ") + dt_name + " glyph '" + ch + "' renders under cull_mode=2";
      if (lit == 0u) std::fprintf(stderr, "[FM3-VFONT] ZERO PIXELS for %s '%c'\n", dt_name, ch);
      check(lit > 0u, msg.c_str());
    }
  }
}

}  // namespace ui4_test
