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
#include "render/ui4_ff_math.h"
#include "ui4_ff_async_xds_checks.h"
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

inline uint8_t run_fm4_alpha_sq_case(carview::ShiftFixedFuncUiExecutor& exec, uint64_t fid, bool fm4_sq) {
  std::vector<uint8_t> bytes;
  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  set_id4(d.world);
  set_id4(d.view);
  set_id4(d.proj);
  d.material.diffuse[0] = d.material.diffuse[1] = d.material.diffuse[2] = 1.0f;
  d.material.diffuse[3] = 0.5f;
  d.material.ambient[3] = 1.0f;
  d.material.opacity = 1.0f;
  d.material.is_linear_input = 1u;
  d.rs.cull_mode = 1u;
  d.rs.alpha_blend_enable = 1u;
  d.rs.src_blend = 6u;
  d.rs.dst_blend = 7u;
  d.rs.blend_op = 1u;
  d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u;
  d.vertex_stride = 32u;
  const float vtx[6][8] = {
      {-0.5f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}, {0.5f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f},
      {0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},   {-0.5f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f},
      {0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},   {-0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f},
  };
  std::vector<uint8_t> rec;
  append_bytes(rec, &d, sizeof(d));
  pad4(rec);
  append_bytes(rec, vtx, sizeof(vtx));
  pad4(rec);
  const uint32_t tb = uint32_t(rec.size());
  std::memcpy(rec.data() + offsetof(ShiftUi4CmdHeader, total_bytes), &tb, sizeof(tb));
  append_bytes(bytes, rec.data(), rec.size());
  exec.set_fm4_alpha_sq(fm4_sq);
  ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), 1280u, 720u, 0u, {}, 1u, bytes.data(),
                                    uint32_t(bytes.size())};
  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_p42_asq_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  std::string err;
  uint8_t out_r = 0u;
  if (exec.dump_stream_oracle_frame(dir, fid, st, true, false, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    const size_t c = (size_t(360u) * 1280u + 640u) * 4u;
    if (c + 3u < img.size()) out_r = img[c];
  }
  std::filesystem::remove_all(dir, ec);
  exec.set_fm4_alpha_sq(false);
  return out_r;
}

inline void run_fm4_custom_map_inline_case(carview::ShiftFixedFuncUiExecutor& exec, uint64_t fid, bool emit_inline_quad,
                                           uint8_t& out_in_r, uint8_t& out_outside_r) {
  out_in_r = out_outside_r = 0u;
  std::vector<uint8_t> bytes;
  ShiftUi4CmdCustomMap cm{};
  cm.hdr.opcode = SHIFT_UI4_CMD_CUSTOM_MAP;
  cm.viewport[2] = 193.0f;
  cm.viewport[3] = 186.0f;
  cm.map_id = 1u;
  cm.alpha = 1.0f;
  ShiftUi4CustomMapExt ext{};
  ext.use_material_vp = 0u;
  cm.hdr.total_bytes = uint32_t(sizeof(cm) + sizeof(ext));
  append_bytes(bytes, &cm, sizeof(cm));
  append_bytes(bytes, &ext, sizeof(ext));

  std::vector<uint8_t> solid(16u * 16u * 4u, 220u);
  for (size_t i = 3u; i < solid.size(); i += 4u) solid[i] = 255u;
  carview::Ui4FfCustomCallbacks cbs{};
  cbs.on_map_ext = [&exec, &solid, emit_inline_quad](VkCommandBuffer cmd, const ShiftUi4CmdCustomMap&,
                                                     const ShiftUi4CustomMapExt*, uint32_t, uint32_t) {
    VkImageView v = VK_NULL_HANDLE;
    if (exec.upload_external_rgba_cmd(cmd, 0x464D344D41500001ull, 16u, 16u, solid, &v, false) && v &&
        emit_inline_quad) {
      exec.set_inline_custom_map_quad(v, 65.0f, 500.0f, 193.0f, 186.0f, 1.0f);
    }
  };
  exec.set_custom_callbacks(std::move(cbs));
  ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), 1280u, 720u, 0u, {}, 1u, bytes.data(),
                                    uint32_t(bytes.size())};
  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_p42_cmap_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  std::string err;
  if (exec.dump_stream_oracle_frame(dir, fid, st, true, true, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    const size_t pin = (size_t(593u) * 1280u + 161u) * 4u;
    const size_t pout = (size_t(360u) * 1280u + 640u) * 4u;
    if (pin + 3u < img.size()) out_in_r = img[pin];
    if (pout + 3u < img.size()) out_outside_r = img[pout];
  }
  exec.set_custom_callbacks({});
  std::filesystem::remove_all(dir, ec);
}

inline void run_inline_map_followed_by_ff_draw(carview::ShiftFixedFuncUiExecutor& exec, uint64_t fid,
                                               uint8_t& out_map_center_b, uint8_t& out_ff_corner_r) {
  out_map_center_b = out_ff_corner_r = 0u;
  std::vector<uint8_t> bytes;
  uint32_t count = 0u;
  build_inline_map_stream(bytes, count, true, 0u, 2u, 1.0f, 0u, -1.0f, 0xFFFFC000u);

  // Follow inline MAP_PASS_END with DRAW_FF_MESH without an intervening BEGIN_PASS (exact SELECT World Map order).
  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  set_id4(d.world);
  set_id4(d.view);
  set_id4(d.proj);
  d.material.diffuse[0] = 1.0f;
  d.material.diffuse[3] = 1.0f;
  d.material.ambient[3] = 1.0f;
  d.material.opacity = 1.0f;
  d.material.is_linear_input = 1u;
  d.rs.cull_mode = 1u;
  d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u;
  d.vertex_stride = 32u;
  d.flags = SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES;
  const float vs[6][8] = {
      {-0.95f, -0.95f, 0, 0, 0, 1, 0, 0}, {-0.80f, -0.95f, 0, 0, 0, 1, 1, 0}, {-0.80f, -0.80f, 0, 0, 0, 1, 1, 1},
      {-0.95f, -0.95f, 0, 0, 0, 1, 0, 0}, {-0.80f, -0.80f, 0, 0, 0, 1, 1, 1}, {-0.95f, -0.80f, 0, 0, 0, 1, 0, 1},
  };
  std::vector<uint8_t> rec;
  append_bytes(rec, &d, sizeof(d));
  append_bytes(rec, vs, sizeof(vs));
  pad4(rec);
  const uint32_t tb = uint32_t(rec.size());
  std::memcpy(rec.data() + offsetof(ShiftUi4CmdHeader, total_bytes), &tb, sizeof(tb));
  append_bytes(bytes, rec.data(), rec.size());
  ++count;

  ShiftUi4FixedFuncCommandStream st{
      SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), 1280u, 720u, 0u, {}, count, bytes.data(), uint32_t(bytes.size())};
  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_itemd_map_ff_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  std::string err;
  if (exec.dump_stream_oracle_frame(dir, fid, st, true, false, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    const size_t ctr = (size_t(360u) * 1280u + 640u) * 4u;
    const size_t crn = (size_t(675u) * 1280u + 80u) * 4u;
    if (ctr + 3u < img.size()) out_map_center_b = img[ctr + 2u];
    if (crn + 3u < img.size()) out_ff_corner_r = img[crn];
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

  // Wave P4.2 Gap 1: FM4 RenderScene squared alpha (oC0.w = r1.w * r1.w) + FH1/FH2 negative control.
  const uint8_t r_fm4_sq = run_fm4_alpha_sq_case(exec, 9210u, true);
  const uint8_t r_fh1_lin = run_fm4_alpha_sq_case(exec, 9211u, false);
  check(r_fm4_sq >= 58u && r_fm4_sq <= 70u,
        "P4.2-G1: FM4 RenderScene alpha_sq squares alpha (0.5^2 = 0.25 -> ~64/255)");
  check(r_fh1_lin >= 120u && r_fh1_lin <= 136u,
        "NC-P4.2-G1: FH1/FH2 keeps linear alpha when fm4_alpha_sq=false (0.5 -> ~128/255)");

  // Wave P4.2 Gap 2: FM4 inline CUSTOM_MAP quad composite + RTT-only negative control.
  uint8_t cm_in = 0u, cm_out = 0u, nc_in = 0u, nc_out = 0u;
  run_fm4_custom_map_inline_case(exec, 9212u, true, cm_in, cm_out);
  run_fm4_custom_map_inline_case(exec, 9213u, false, nc_in, nc_out);
  check(cm_in >= 200u && cm_out == 0u,
        "P4.2-G2: FM4 inline CUSTOM_MAP composites minimap into [65..258, 500..686] leaving outside untouched");
  check(nc_in == 0u && nc_out == 0u,
        "NC-P4.2-G2: RTT-only CUSTOM_MAP without set_inline_custom_map_quad leaves main_view untouched");

  // Item D (#210): inline MAP_PASS_BEGIN followed by DRAW_FF_MESH without BEGIN_PASS must preserve map pixels
  // (main_pass_opened = true avoids LOAD_OP_CLEAR wiping the fullscreen SELECT World Map).
  uint8_t map_b = 0u, ff_r = 0u;
  run_inline_map_followed_by_ff_draw(exec, 9214u, map_b, ff_r);
  check(map_b > 200u && ff_r > 200u,
        "ItemD: inline MAP_PASS_BEGIN sets main_pass_opened so subsequent DRAW_FF_MESH preserves map pixels");
  // Item D (#210): 20:9 mobile (2400x1080) maps 1280x720 inline viewport uniformly centered [240..2160], not stretched.
  const auto vp209 = carview::ui4_scale_viewport_rect(0.0f, 0.0f, 1280.0f, 720.0f, 1280u, 720u, 2400u, 1080u, false);
  check(std::abs(vp209[0] - 240.0f) < 0.5f && std::abs(vp209[1]) < 0.5f && std::abs(vp209[2] - 1920.0f) < 0.5f &&
            std::abs(vp209[3] - 1080.0f) < 0.5f,
        "ItemD: 20:9 inline map viewport centers uniform 16:9 rect [240,0,1920,1080] instead of stretching");
  // Item B (#211): prewarm_common_pipelines compiles cleanly with zero validation errors and leaves pso_ms clean.
  exec.prewarm_common_pipelines(VK_FORMAT_R8G8B8A8_UNORM);
  check(exec.last_stats().pso_ms == 0.0f, "ItemB: prewarm_common_pipelines succeeds and keeps last_stats().pso_ms==0");
  // Wave 4c (#225): async UI4 .xds background decoder eliminates prep spikes + synchronous negative control.
  verify_async_xds_decode_and_negative_control(exec, check);
}

}  // namespace ui4_test
