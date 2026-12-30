#pragma once
// Regression checks & negative controls for Xbox 360 Xenos 4-segment PWL sRGB decode
// (CR1Font main text + TextureSign::kGamma .xds textures) and box_mode==0 horizontal centering (#518/#520).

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
#include "ui4_ff_map_vfont_checks.h"

namespace ui4_test {

inline uint8_t pwl_gamma2_byte(uint8_t srgb_u8) {
  const float lin = carview::ui4_xenos_pwl_to_linear(float(srgb_u8) / 255.0f);
  return static_cast<uint8_t>(std::lround(std::clamp(std::sqrt(lin), 0.0f, 1.0f) * 255.0f));
}

inline uint8_t iec_gamma2_byte(uint8_t srgb_u8) {
  const float lin = carview::ui4_srgb_to_linear(float(srgb_u8) / 255.0f);
  return static_cast<uint8_t>(std::lround(std::clamp(std::sqrt(lin), 0.0f, 1.0f) * 255.0f));
}

inline std::array<uint8_t, 4> render_pwl_solid_tex_quad(carview::ShiftFixedFuncUiExecutor& exec, uint64_t tex_id,
                                                        const std::array<uint8_t, 4>& rgba, bool is_srgb,
                                                        uint64_t fid) {
  constexpr uint32_t kDim = 32u;
  std::vector<uint8_t> pixels(4u * 4u * 4u, 0u);
  for (size_t i = 0; i < 16u; ++i) {
    pixels[i * 4u + 0u] = rgba[0];
    pixels[i * 4u + 1u] = rgba[1];
    pixels[i * 4u + 2u] = rgba[2];
    pixels[i * 4u + 3u] = rgba[3];
  }
  (void)exec.register_raw_rgba_texture(tex_id, 4u, 4u, pixels);

  std::vector<uint8_t> buf;
  ShiftUi4CmdBeginPass bp{};
  bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
  bp.rt_width = kDim;
  bp.rt_height = kDim;
  bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
  bp.clear_argb = 0xFF000000u;
  bp.gamma2_encode = 1u;
  fm3_append_bytes(buf, &bp, sizeof(bp));

  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  fm3_set_id4(d.world);
  fm3_set_id4(d.view);
  fm3_set_id4(d.proj);
  d.material.emissive[0] = d.material.emissive[1] = d.material.emissive[2] = 1.0f;
  d.material.diffuse[3] = d.material.ambient[3] = d.material.opacity = 1.0f;
  d.material.is_linear_input = 1u;
  d.rs.cull_mode = 1u;
  d.rs.viewport[2] = float(kDim);
  d.rs.viewport[3] = float(kDim);
  d.rs.viewport[5] = 1.0f;
  d.stage_count = 1u;
  d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u;
  d.vertex_stride = 32u;

  ShiftUi4TexStageState st{};
  st.tex.stable_id = tex_id;
  st.tex.kind = 7u;
  st.tex.is_srgb = is_srgb ? 1u : 0u;
  fm3_set_id4(st.uv_transform);
  const auto cmod = carview::ui4_color_stage_constants(4u);
  const auto amod = carview::ui4_alpha_stage_constants(4u);
  std::memcpy(st.color_stage, cmod.data(), 16u);
  std::memcpy(st.alpha_stage, amod.data(), 16u);
  st.saturation = 1.0f;
  st.addr_u = st.addr_v = 2u;

  const uint32_t path_len = 0u;
  const float verts[6][8] = {
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {1.0f, -1.0f, 0, 0, 0, 1, 1, 0}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},
      {-1.0f, -1.0f, 0, 0, 0, 1, 0, 0}, {1.0f, 1.0f, 0, 0, 0, 1, 1, 1},  {-1.0f, 1.0f, 0, 0, 0, 1, 0, 1},
  };
  std::vector<uint8_t> rec;
  fm3_append_bytes(rec, &d, sizeof(d));
  fm3_append_bytes(rec, &st, sizeof(st));
  fm3_append_bytes(rec, &path_len, sizeof(path_len));
  fm3_pad4(rec);
  fm3_append_bytes(rec, verts, sizeof(verts));
  const uint32_t total = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &total, 4u);
  fm3_append_bytes(buf, rec.data(), rec.size());

  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_ui4_pwl_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  ShiftUi4FixedFuncCommandStream stream{SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), kDim, kDim, 0u, {}, 2u, buf.data(),
                                        uint32_t(buf.size())};
  std::string err;
  std::array<uint8_t, 4> out{0u, 0u, 0u, 0u};
  if (exec.dump_stream_oracle_frame(dir, fid, stream, true, false, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    const size_t idx = (size_t(16u) * kDim + 16u) * 4u;
    if (idx + 3u < img.size()) out = {img[idx], img[idx + 1u], img[idx + 2u], img[idx + 3u]};
  }
  std::filesystem::remove_all(dir, ec);
  return out;
}

inline bool spv_has_coarse_only_derivatives(const std::vector<uint32_t>& words) {
  if (words.size() < 6u || words[0] != 0x07230203u) return false;
  bool has_dx_coarse = false;
  bool has_dy_coarse = false;
  for (size_t i = 5u; i < words.size();) {
    const uint32_t wc = words[i] >> 16u;
    const uint32_t op = words[i] & 0xFFFFu;
    if (wc == 0u || i + wc > words.size()) return false;
    if (op == 213u) has_dx_coarse = true;
    if (op == 214u) has_dy_coarse = true;
    if (op == 207u || op == 208u || op == 210u || op == 211u) return false;
    i += wc;
  }
  return has_dx_coarse && has_dy_coarse;
}

template <typename CheckFn>
inline void verify_ui4_vfont_tracking_and_coarse_grad(CheckFn&& check) {
  // 1. Centered '600' with negative tracking (-1.0f): retail CR1Font includes tracking on EVERY glyph (incl. last).
  carview::Ui4VFontGpuCache vf_cache;
  carview::Ui4VectorFont vf{};
  const auto make_digit = [](uint32_t cp) {
    carview::Ui4VectorGlyph g{};
    g.code_point = cp;
    g.advance = 0.606458f;
    g.vertices = {{0.0f, 0.0f, 0, 0, 1}, {0.5f, 0.0f, 0, 0, 1}, {0.5f, 0.8f, 0, 0, 1}, {0.0f, 0.8f, 0, 0, 1}};
    g.indices = {0u, 1u, 2u, 0u, 2u, 3u};
    return g;
  };
  vf.glyphs['6'] = make_digit('6');
  vf.glyphs['0'] = make_digit('0');
  vf_cache.register_vfont("d_track_test", std::move(vf));

  ShiftUi4CmdDrawText dt{};
  dt.color_argb = 0xFF2F2F2Fu;
  dt.size_px = 16.0f;
  dt.horz_align = 1u;
  dt.tracking = -1.0f;
  const std::array<uint16_t, 3> text600 = {'6', '0', '0'};
  carview::Ui4VFontMeshBuild mb_center{};
  check(
      vf_cache.build_text_mesh(dt, "d_track_test", text600, true, mb_center, true) && mb_center.vertices.size() == 12u,
      "UI4 VFont tracking: centered '600' mesh builds 3 glyphs");
  const float eff_scale = 16.0f * (4.0f / 3.0f);
  const float lw_retail = 3.0f * (0.606458f * eff_scale + dt.tracking);
  const float expect_center_x = -0.5f * lw_retail;
  const float broken_no_trail_x = -0.5f * (lw_retail - dt.tracking);
  check(std::fabs(mb_center.vertices[0].pos[0] - expect_center_x) < 1e-3f &&
            std::fabs(mb_center.vertices[0].pos[0] - broken_no_trail_x) > 0.49f,
        "UI4 VFont tracking: centered '600' includes trailing tracking (+0.50 local / +0.35 px at 0.7x vs NC)");

  dt.horz_align = 2u;
  carview::Ui4VFontMeshBuild mb_right{};
  check(vf_cache.build_text_mesh(dt, "d_track_test", text600, true, mb_right, true) &&
            std::fabs(mb_right.vertices[0].pos[0] - (-lw_retail)) < 1e-3f,
        "UI4 VFont tracking: right-aligned text includes trailing tracking (-lw)");

  // 2. Xenos getGradients 2x2 coarse-quad derivative contract on prebuilt SPIR-V (+ negative control).
  const std::filesystem::path spv_path =
      std::filesystem::path(__FILE__).parent_path().parent_path() / "apps/carview/shaders/prebuilt/ui4_vfont.frag.spv";
  std::ifstream sf(spv_path, std::ios::binary);
  std::vector<uint8_t> raw((std::istreambuf_iterator<char>(sf)), std::istreambuf_iterator<char>());
  std::vector<uint32_t> words(raw.size() / 4u, 0u);
  if (!words.empty()) std::memcpy(words.data(), raw.data(), words.size() * 4u);
  check(spv_has_coarse_only_derivatives(words),
        "UI4 VFont shader: prebuilt SPIR-V emits OpDPdxCoarse (213) + OpDPdyCoarse (214) with zero Fine/generic DPdx");

  std::vector<uint32_t> mutated = words;
  bool flipped = false;
  for (size_t i = 5u; i < mutated.size();) {
    const uint32_t wc = mutated[i] >> 16u;
    const uint32_t op = mutated[i] & 0xFFFFu;
    if (wc == 0u || i + wc > mutated.size()) break;
    if (op == 213u) {
      mutated[i] = (wc << 16u) | 207u;  // Inject generic OpDPdx defect
      flipped = true;
      break;
    }
    i += wc;
  }
  check(flipped && !spv_has_coarse_only_derivatives(mutated),
        "UI4 VFont shader negative control: injected OpDPdx defect is rejected");
}

template <typename CheckFn>
inline void verify_ui4_xenos_pwl_and_box_centering(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  // 1. Exact Xbox 360 Xenos hardware 4-segment PWL knots (64/255, 96/255, 192/255; + trunc(lin*scale); /1023).
  check(std::fabs(carview::ui4_xenos_pwl_to_linear(0.0f) - 0.0f) < 1e-6f &&
            std::fabs(carview::ui4_xenos_pwl_to_linear(64.0f / 255.0f) - (64.0f / 1023.0f)) < 1e-6f &&
            std::fabs(carview::ui4_xenos_pwl_to_linear(96.0f / 255.0f) - (128.0f / 1023.0f)) < 1e-6f &&
            std::fabs(carview::ui4_xenos_pwl_to_linear(192.0f / 255.0f) - (516.0f / 1023.0f)) < 1e-6f &&
            std::fabs(carview::ui4_xenos_pwl_to_linear(1.0f) - 1.0f) < 1e-6f,
        "UI4 PWL: exact hardware knots 0 / 64/255->64/1023 / 96/255->128/1023 / 192/255->516/1023 / 1.0");

  // 2. Root Cause A: CR1Font main text ('167,700 Cr' dark grey ~0x22) uses PWL while shadow keeps IEC 2.4.
  carview::Ui4VFontGpuCache vf_cache;
  carview::Ui4VectorFont vf{};
  carview::Ui4VectorGlyph g0{};
  g0.code_point = '6';
  g0.advance = 0.6f;
  g0.vertices = {{0.0f, 0.0f, 0, 0, 1}, {0.5f, 0.0f, 0, 0, 1}, {0.5f, 0.8f, 0, 0, 1}, {0.0f, 0.8f, 0, 0, 1}};
  g0.indices = {0u, 1u, 2u, 0u, 2u, 3u};
  vf.glyphs['6'] = g0;
  vf_cache.register_vfont("pwl_font", std::move(vf));

  ShiftUi4CmdDrawText dt{};
  dt.color_argb = 0xFF1F1F1Fu;  // dark grey '167,700 Cr' core: PWL sqrt -> ~44 vs IEC sqrt -> ~27
  dt.effects.shadow_enabled = 1u;
  dt.effects.shadow_argb = 0xFF1F1F1Fu;
  dt.effects.shadow_offset[0] = 2.0f;
  dt.effects.shadow_offset[1] = 2.0f;
  dt.size_px = 18.0f;
  dt.horz_align = 1u;
  dt.box_mode = 0u;
  dt.explicit_w = 40.0f;
  dt.xy_offset[0] = 240;  // Non-zero xy_offset must NOT shift Y-up Anark text (#529).
  const std::array<uint16_t, 1> text6 = {'6'};
  carview::Ui4VFontMeshBuild mb0{};
  check(vf_cache.build_text_mesh(dt, "pwl_font", text6, true, mb0, true) && mb0.vertices.size() == 8u,
        "UI4 PWL: VFont mesh builds shadow + main pass");
  const float shadow_r = mb0.vertices[0].color[0];
  const float main_r = mb0.vertices[4].color[0];
  const uint8_t main_g2 = static_cast<uint8_t>(std::lround(std::sqrt(main_r) * 255.0f));
  const uint8_t shadow_g2 = static_cast<uint8_t>(std::lround(std::sqrt(shadow_r) * 255.0f));
  check(std::fabs(main_r - carview::ui4_xenos_pwl_to_linear(31.0f / 255.0f)) < 1e-5f &&
            std::fabs(shadow_r - carview::ui4_srgb_to_linear(31.0f / 255.0f)) < 1e-5f && main_g2 >= shadow_g2 + 12u,
        "UI4 PWL A: CR1Font main text uses Xenos PWL (+12+ lift on dark grey) while drop-shadow stays IEC 2.4");

  // 3. Y-up centering (#469/#529): non-zero xy_offset[0]=240 & box_mode==0 stay at -scroll_h - 0.5*lw.
  const float lw = 0.6f * (18.0f * (4.0f / 3.0f));
  const float expect_x = -0.5f * lw;
  dt.box_mode = 1u;
  carview::Ui4VFontMeshBuild mb1{};
  check(vf_cache.build_text_mesh(dt, "pwl_font", text6, true, mb1, true) && mb1.vertices.size() == 8u,
        "UI4 PWL C: box_mode!=0 mesh builds");
  check(std::fabs(mb0.vertices[4].pos[0] - expect_x) < 1e-3f && std::fabs(mb1.vertices[4].pos[0] - expect_x) < 1e-3f,
        "UI4 PWL C: Y-up text centers at -scroll_h - 0.5*lw (ignores xy_offset[0]=240 and box_w)");

  // 4. Root Cause B: GPU ui4_ff.frag Xenos PWL on blue.xds & B-button red (sign inversion vs IEC 2.4 NC).
  const std::array<uint8_t, 4> blue_px = {10u, 152u, 244u, 255u};
  const auto got_blue = render_pwl_solid_tex_quad(exec, 0x9001u, blue_px, true, 6300u);
  const uint8_t pwl_blue_g = pwl_gamma2_byte(blue_px[1]);
  const uint8_t iec_blue_g = iec_gamma2_byte(blue_px[1]);
  check(std::abs(int(got_blue[1]) - int(pwl_blue_g)) <= 1 && int(pwl_blue_g) >= int(iec_blue_g) + 6,
        "UI4 PWL B (blue.xds): GPU output matches Xenos PWL within 1 LSB (+6+ G lift over IEC 2.4 NC)");

  const std::array<uint8_t, 4> bbtn_px = {203u, 36u, 30u, 255u};
  const auto got_bbtn = render_pwl_solid_tex_quad(exec, 0x9002u, bbtn_px, true, 6301u);
  const uint8_t pwl_r = pwl_gamma2_byte(bbtn_px[0]);
  const uint8_t iec_r = iec_gamma2_byte(bbtn_px[0]);
  const uint8_t pwl_g = pwl_gamma2_byte(bbtn_px[1]);
  const uint8_t iec_g = iec_gamma2_byte(bbtn_px[1]);
  check(std::abs(int(got_bbtn[0]) - int(pwl_r)) <= 1 && std::abs(int(got_bbtn[1]) - int(pwl_g)) <= 1 && pwl_r < iec_r &&
            int(pwl_g) >= int(iec_g) + 8,
        "UI4 PWL B (B-btn red): GPU matches Xenos PWL sign inversion (R darker, G/B +8+ brighter vs IEC 2.4 NC)");

  verify_ui4_vfont_tracking_and_coarse_grad(check);
  verify_ui4_map_fallback_and_vfont_fh2_parity(exec, check);
}

}  // namespace ui4_test
