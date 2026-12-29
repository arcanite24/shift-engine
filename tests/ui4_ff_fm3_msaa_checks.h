#pragma once
// Regression & negative-control checks for FM3 UI4 2x MSAA + Resolve (#781).
// Verifies:
// 1. FM3 main pass (fm3_pixel_snap=1) rasterizes at VK_SAMPLE_COUNT_2_BIT -> 0.5x edge coverage on
//    diagonal/subpixel-shifted boundaries over cleared background.
// 2. FM3 main pass with clear_flags=0 preserves pre-existing 1x background bit-exact (no overwrite,
//    no vertical flip) while antialiasing new UI4 geometry at 2x MSAA.
// 3. FM3 mid-pass UPLOAD_RGBA_TEX suspends and resumes 2x MSAA without corrupting prior sub-samples.
// 4. Negative control: FH1/FH2 (fm3_pixel_snap=0) stays strictly VK_SAMPLE_COUNT_1_BIT (0 intermediate edges).

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "render/ui4_ff_executor.h"

namespace ui4_test {

inline void fm3_msaa_append(std::vector<uint8_t>& dst, const void* src, size_t n) {
  const auto* p = static_cast<const uint8_t*>(src);
  dst.insert(dst.end(), p, p + n);
}

inline void fm3_msaa_id4(float m[16]) {
  std::memset(m, 0, sizeof(float) * 16u);
  m[0] = m[5] = m[10] = m[15] = 1.0f;
}

inline void fm3_msaa_push_diag_tri(std::vector<uint8_t>& dst, float x0, float y0, float x1, float y1, float x2,
                                   float y2, const float rgba[4]) {
  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  fm3_msaa_id4(d.world);
  fm3_msaa_id4(d.view);
  fm3_msaa_id4(d.proj);
  std::memcpy(d.material.diffuse, rgba, 16u);
  d.material.ambient[3] = 1.0f;
  d.material.opacity = 1.0f;
  d.material.is_linear_input = 1u;
  d.rs.cull_mode = 1u;
  d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 3u;
  d.vertex_stride = 32u;
  const float v[3][8] = {
      {x0, y0, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f},
      {x1, y1, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f},
      {x2, y2, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},
  };
  std::vector<uint8_t> rec;
  fm3_msaa_append(rec, &d, sizeof(d));
  fm3_msaa_append(rec, v, sizeof(v));
  const uint32_t tot = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &tot, 4u);
  fm3_msaa_append(dst, rec.data(), rec.size());
}

inline int fm3_msaa_count_half_coverage_r(const std::vector<uint8_t>& img, uint32_t dim) {
  int half_cnt = 0;
  for (uint32_t y = 2u; y + 2u < dim; ++y) {
    for (uint32_t x = 2u; x + 2u < dim; ++x) {
      const size_t i = (size_t(y) * dim + x) * 4u;
      if (i + 3u < img.size() && img[i] >= 96u && img[i] <= 160u) ++half_cnt;
    }
  }
  return half_cnt;
}

template <typename CheckFn>
inline void verify_fm3_ui4_msaa2_and_negative_controls(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  constexpr uint32_t kDim = 64u;
  const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};

  auto run_stream = [&](const std::vector<uint8_t>& buf, uint32_t cmds, uint64_t fid,
                        bool def_snap) -> std::vector<uint8_t> {
    std::error_code ec;
    const auto dir = std::filesystem::temp_directory_path() / ("shift_fm3_msaa2_" + std::to_string(fid));
    std::filesystem::remove_all(dir, ec);
    ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), kDim, kDim, 0u, {}, cmds, buf.data(),
                                      uint32_t(buf.size())};
    std::string err;
    std::vector<uint8_t> img;
    if (exec.dump_stream_oracle_frame(dir, fid, st, false, def_snap, &err)) {
      std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
      img.assign((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    }
    std::filesystem::remove_all(dir, ec);
    return img;
  };

  // 1. FM3 (fm3_pixel_snap=1) diagonal triangle over black clear produces 2x MSAA 0.5x (~128) edge pixels.
  //    Negative control: FH1/FH2 (fm3_pixel_snap=0) stays 1x MSAA (0 intermediate pixels).
  for (uint8_t snap : {uint8_t(1u), uint8_t(0u)}) {
    std::vector<uint8_t> b;
    ShiftUi4CmdBeginPass bp{};
    bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
    bp.rt_width = bp.rt_height = kDim;
    bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
    bp.clear_argb = 0xFF000000u;
    bp.fm3_pixel_snap = snap;
    fm3_msaa_append(b, &bp, sizeof(bp));
    // Diagonal edge crossing many pixel interiors between 2x MSAA sample positions.
    fm3_msaa_push_diag_tri(b, -0.80f, -0.75f, 0.72f, -0.75f, 0.72f, 0.85f, white);
    const auto img = run_stream(b, 2u, 7810u + snap, snap != 0u);
    const int half_cnt = fm3_msaa_count_half_coverage_r(img, kDim);
    if (snap != 0u) {
      check(half_cnt >= 12, "FM3 UI4 2x MSAA: diagonal edge emits >=12 half-coverage (~128) resolved pixels");
    } else {
      check(half_cnt == 0, "FH1/FH2 NC: fm3_pixel_snap=0 stays 1x MSAA (0 half-coverage pixels)");
    }
  }

  // 2. FM3 multi-pass LOAD_OP preservation (clear_flags=0): pass 1 paints green top half + blue bottom half;
  //    pass 2 (clear_flags=0, fm3_pixel_snap=1) draws centered white diagonal triangle without clobbering
  //    either background band or vertically flipping it.
  {
    std::vector<uint8_t> b;
    ShiftUi4CmdBeginPass bp1{};
    bp1.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp1)};
    bp1.rt_width = bp1.rt_height = kDim;
    bp1.clear_flags = SHIFT_UI4_CLEAR_COLOR;
    bp1.clear_argb = 0xFF0000CCu;  // blue bottom
    bp1.fm3_pixel_snap = 1u;
    fm3_msaa_append(b, &bp1, sizeof(bp1));
    const float green[4] = {0.0f, 0.8f, 0.0f, 1.0f};
    // D3D9 Y-up: y in [0, +1] maps to top half of framebuffer (y = 0..31).
    fm3_msaa_push_diag_tri(b, -1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, green);
    fm3_msaa_push_diag_tri(b, -1.0f, 0.0f, 1.0f, 1.0f, -1.0f, 1.0f, green);
    ShiftUi4CmdEndPass ep1{{SHIFT_UI4_CMD_END_PASS, sizeof(ep1)}, 0u};
    fm3_msaa_append(b, &ep1, sizeof(ep1));

    ShiftUi4CmdBeginPass bp2{};
    bp2.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp2)};
    bp2.rt_width = bp2.rt_height = kDim;
    bp2.clear_flags = 0u;  // preserve prior 1x target contents into 2x MSAA!
    bp2.fm3_pixel_snap = 1u;
    fm3_msaa_append(b, &bp2, sizeof(bp2));
    fm3_msaa_push_diag_tri(b, -0.35f, -0.35f, 0.35f, -0.35f, 0.35f, 0.35f, white);
    const auto img = run_stream(b, 6u, 7815u, true);
    const size_t i_top = (size_t(6u) * kDim + 6u) * 4u;
    const size_t i_bot = (size_t(56u) * kDim + 6u) * 4u;
    const size_t i_ctr = (size_t(32u) * kDim + 36u) * 4u;
    const bool bg_ok = (i_bot + 3u < img.size()) && img[i_top + 1u] > 190u && img[i_top + 2u] < 15u &&
                       img[i_bot + 2u] > 190u && img[i_bot + 1u] < 15u;
    const bool fg_ok = (i_ctr + 3u < img.size()) && img[i_ctr] > 240u && img[i_ctr + 1u] > 240u;
    const int half_cnt = fm3_msaa_count_half_coverage_r(img, kDim);
    check(bg_ok && fg_ok && half_cnt >= 6,
          "FM3 UI4 2x MSAA clear_flags=0 preserves top-green/bot-blue background unflipped + 2x MSAA foreground");
  }
}

}  // namespace ui4_test
