// Slice U2A GPU unit test + negative control for inline World Map (MAP_PASS_BEGIN use_rtt == 0).
#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "render/ui4_ff_executor.h"
#include "ui4_ff_test_vk.h"

namespace ui4_test {

inline void build_inline_map_stream(std::vector<uint8_t>& out, uint32_t& out_count, bool include_draw,
                                    uint8_t use_rtt = 0u, uint8_t shader_mode = 2u, float chunk_alpha = 1.0f,
                                    uint64_t tex_id = 0u, float uv_const = -1.0f, uint32_t color = 0xFF00C0FFu) {
  out.clear();
  out_count = 0u;
  constexpr uint32_t kCw = 1280u;
  constexpr uint32_t kCh = 720u;

  ShiftUi4CmdMapPassBegin mp{};
  mp.hdr.opcode = static_cast<uint32_t>(SHIFT_UI4_CMD_MAP_PASS_BEGIN);
  mp.hdr.total_bytes = static_cast<uint32_t>(sizeof(mp));
  mp.rtt_stable_id = 0u;
  mp.width = 0u;
  mp.height = 0u;
  mp.use_rtt = use_rtt;
  mp.viewport[0] = 0.0f;
  mp.viewport[1] = 0.0f;
  mp.viewport[2] = float(kCw);
  mp.viewport[3] = float(kCh);
  mp.viewport[4] = 0.0f;
  mp.viewport[5] = 1.0f;
  // Identity clip-space matrix.
  mp.view_proj[0] = mp.view_proj[5] = mp.view_proj[10] = mp.view_proj[15] = 1.0f;
  append_bytes(out, &mp, sizeof(mp));
  ++out_count;

  if (include_draw) {
    const float u0 = (uv_const >= 0.0f) ? uv_const : 0.0f;
    const float v0 = (uv_const >= 0.0f) ? uv_const : 0.0f;
    const float u1 = (uv_const >= 0.0f) ? uv_const : 1.0f;
    const float v1 = (uv_const >= 0.0f) ? uv_const : 1.0f;
    const ShiftUi4MapVertex verts[4] = {
        {{-0.5f, -0.5f, 0.0f}, {u0, v0}, color},
        {{0.5f, -0.5f, 0.0f}, {u1, v0}, color},
        {{0.5f, 0.5f, 0.0f}, {u1, v1}, color},
        {{-0.5f, 0.5f, 0.0f}, {u0, v1}, color},
    };
    const uint16_t indices[6] = {0u, 1u, 2u, 0u, 2u, 3u};
    ShiftUi4CmdMapDraw md{};
    md.hdr.opcode = static_cast<uint32_t>(SHIFT_UI4_CMD_MAP_DRAW);
    md.hdr.total_bytes = static_cast<uint32_t>(sizeof(md) + sizeof(verts) + sizeof(indices));
    md.shader_mode = shader_mode;
    md.blend_mode = 0u;
    md.chunk_alpha = chunk_alpha;
    md.vertex_count = 4u;
    md.index_count = 6u;
    md.tex_path_bytes = 0u;
    if (tex_id != 0u) {
      md.tex.stable_id = tex_id;
      md.tex.kind = 7u;  // raw_rgba
      md.tex.is_srgb = 0u;
      md.tex.width = 2u;
      md.tex.height = 2u;
    }
    append_bytes(out, &md, sizeof(md));
    append_bytes(out, verts, sizeof(verts));
    append_bytes(out, indices, sizeof(indices));
    ++out_count;
  }

  ShiftUi4CmdMapPassEnd me{};
  me.hdr.opcode = static_cast<uint32_t>(SHIFT_UI4_CMD_MAP_PASS_END);
  me.hdr.total_bytes = static_cast<uint32_t>(sizeof(me));
  me.rtt_stable_id = 0u;
  append_bytes(out, &me, sizeof(me));
  ++out_count;
}

inline void run_inline_map_case(carview::ShiftFixedFuncUiExecutor& exec, uint64_t fid, bool include_draw,
                                uint8_t use_rtt, uint8_t shader_mode, float chunk_alpha, uint64_t tex_id,
                                float uv_const, uint32_t color, uint32_t& out_nza, uint32_t& out_draws,
                                uint8_t& out_center_r, uint8_t& out_center_a) {
  out_nza = 0u;
  out_draws = 0u;
  out_center_r = 0u;
  out_center_a = 0u;
  std::vector<uint8_t> bytes;
  uint32_t count = 0u;
  build_inline_map_stream(bytes, count, include_draw, use_rtt, shader_mode, chunk_alpha, tex_id, uv_const, color);
  ShiftUi4FixedFuncCommandStream st{
      SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), 1280u, 720u, 0u, {}, count, bytes.data(), uint32_t(bytes.size())};
  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_u2_inline_map_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  std::string err;
  const bool ok = exec.dump_stream_oracle_frame(dir, fid, st, true, false, &err);
  out_draws = exec.last_stats().custom_map_draws;
  if (ok) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    for (size_t i = 0; i + 3 < img.size(); i += 4) {
      if (img[i + 3] > 128u && (img[i] > 100u || img[i + 1] > 100u || img[i + 2] > 100u)) {
        ++out_nza;
      }
    }
    const size_t center = (size_t(360u) * 1280u + 640u) * 4u;
    if (center + 3u < img.size()) {
      out_center_r = img[center];
      out_center_a = img[center + 3u];
    }
  }
  std::filesystem::remove_all(dir, ec);
}

template <typename CheckFn>
inline void verify_inline_world_map_and_negative_control(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  uint32_t nza_inline = 0u, draws_inline = 0u;
  uint8_t cr = 0u, ca = 0u;
  run_inline_map_case(exec, 9201u, true, 0u, 2u, 1.0f, 0u, -1.0f, 0xFF00C0FFu, nza_inline, draws_inline, cr, ca);
  check(draws_inline == 1u && nza_inline > 100000u,
        "U2A: inline World Map (use_rtt=0) renders non-zero pixels onto main_view");

  uint32_t nza_nc_drop = 0u, draws_nc_drop = 0u;
  run_inline_map_case(exec, 9202u, false, 0u, 2u, 1.0f, 0u, -1.0f, 0xFF00C0FFu, nza_nc_drop, draws_nc_drop, cr, ca);
  check(draws_nc_drop == 0u && nza_nc_drop == 0u, "NC-U2A: dropping inline map draw leaves main_view blank");

  // Upload 2x2 black/white checkerboard (0,0=black, 1,0=white, 0,1=white, 1,1=black).
  constexpr uint64_t kCheckerTexId = 0x5549344D41503034ull;
  const uint8_t checker_rgba[16] = {
      0u, 0u, 0u, 255u, 255u, 255u, 255u, 255u, 255u, 255u, 255u, 255u, 0u, 0u, 0u, 255u,
  };
  const bool uploaded = exec.register_raw_rgba_texture(kCheckerTexId, 2u, 2u, checker_rgba);
  check(uploaded, "U2A: upload 2x2 checkerboard texture for shader_mode 4 test");

  uint32_t nza_m2 = 0u, draws_m2 = 0u, nza_m4 = 0u, draws_m4 = 0u;
  uint8_t r_m2 = 0u, a_m2 = 0u, r_m4 = 0u, a_m4 = 0u;
  run_inline_map_case(exec, 9203u, true, 0u, 2u, 1.0f, kCheckerTexId, 0.25f, 0xFFFFFFFFu, nza_m2, draws_m2, r_m2, a_m2);
  run_inline_map_case(exec, 9204u, true, 0u, 4u, 1.0f, kCheckerTexId, 0.25f, 0xFFFFFFFFu, nza_m4, draws_m4, r_m4, a_m4);
  check(draws_m2 == 1u && draws_m4 == 1u && a_m2 == 255u && a_m4 == 255u && r_m2 <= 2u && r_m4 >= 100u && r_m4 <= 140u,
        "U2A: shader_mode 4 applies 4-tap +/-0.25/dim box filter distinct from single-tap mode 2");

  uint32_t nza_nc_alpha = 0u, draws_nc_alpha = 0u;
  uint8_t r_nc = 0u, a_nc = 0u;
  run_inline_map_case(exec, 9205u, true, 0u, 4u, 0.0f, kCheckerTexId, 0.25f, 0xFFFFFFFFu, nza_nc_alpha, draws_nc_alpha,
                      r_nc, a_nc);
  check(draws_nc_alpha == 1u && nza_nc_alpha == 0u && a_nc == 0u && r_nc == 0u,
        "NC-U2A-alpha: chunk_alpha=0.0 is discarded leaving destination untouched");
}

}  // namespace ui4_test
