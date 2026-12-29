// Wave P2-1/P2-4 Tests: SlideClock, RE-verified FF/Overlay/Loop-Blinn math, and headless Vulkan 1.3
// ShiftFixedFuncUiExecutor + RTT + in-flight hazard stress with zero validation errors.
#include <volk.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "render/ui4_ff_executor.h"
#include "render/ui4_ff_math.h"
#include "shift/ui/anark_evaluator.h"
#include "shift/vfs/vfs.h"
#include "titles/shared/ui4_ff_forzatech_codecs.h"
#include "ui4_ff_fm3_vfont_checks.h"
#include "ui4_ff_inflight_hazard_checks.h"
#include "ui4_ff_inline_map_checks.h"
#include "ui4_ff_pwl_checks.h"
#include "ui4_ff_r5_checks.h"
#include "ui4_ff_test_vk.h"
namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

using ui4_test::append_bytes;
using ui4_test::near_f;
using ui4_test::pad4;
using ui4_test::set_id4;

void test_slide_clock_bitfield_and_negative_controls() {
  using shift::ui::v4::SlideClock;

  // 1. flags=0: infinite forward loop (bits 0..1 == 0).
  SlideClock inf{0.0f, 1000.0f, 0x00u};
  check(!inf.advance(600.0f) && near_f(inf.time_ms, 600.0f), "SlideClock flags=0 advances forward");
  check(!inf.advance(700.0f) && near_f(inf.time_ms, 300.0f) && !inf.completed,
        "SlideClock flags=0 wraps infinitely without completing");

  // 2. flags=4 (bit 2 paused): must not advance.
  SlideClock p{100.0f, 1000.0f, 0x04u};
  check(!p.advance(500.0f) && near_f(p.time_ms, 100.0f), "SlideClock bit 2 (0x04) pauses clock");

  // 3. flags=8 (loop=0, bit 3 ping_pong): odd cycles reverse, never completes.
  SlideClock pp_inf{0.0f, 1000.0f, 0x08u};
  check(!pp_inf.advance(1250.0f) && pp_inf.reversed && near_f(pp_inf.time_ms, 750.0f),
        "SlideClock flags=8 reverses on odd cycle");
  check(!pp_inf.advance(1000.0f) && !pp_inf.reversed && near_f(pp_inf.time_ms, 250.0f),
        "SlideClock flags=8 returns forward on even cycle");

  // 4. flags=9 (loop=1 | ping_pong=0x08): plays once 0->duration, holds at duration, suppresses completed=1!
  SlideClock hold{0.0f, 1000.0f, 0x09u};
  check(!hold.advance(500.0f) && near_f(hold.time_ms, 500.0f), "SlideClock flags=9 plays forward");
  check(!hold.advance(600.0f) && near_f(hold.time_ms, 1000.0f) && hold.completed,
        "SlideClock flags=9 holds at duration and suppresses completed=1 return");
  check(!hold.advance(500.0f) && near_f(hold.time_ms, 1000.0f), "SlideClock flags=9 stays held");

  // 5. flags=10 (loop=2 | ping_pong=0x08): forward then reverse to 0, holds, suppresses completed=1.
  SlideClock pp2{0.0f, 1000.0f, 0x0Au};
  check(!pp2.advance(1500.0f) && pp2.reversed && near_f(pp2.time_ms, 500.0f), "SlideClock flags=10 reverses cycle 1");
  check(!pp2.advance(600.0f) && near_f(pp2.time_ms, 0.0f) && pp2.completed,
        "SlideClock flags=10 ends at 0 after 2 cycles and suppresses completed=1");

  // 6. flags=17 (loop=1 | play_through=0x10): finishes and signals COMMAND_GOTONEXTSLIDE.
  SlideClock pt{0.0f, 1000.0f, 0x11u};
  check(pt.should_play_through() && pt.advance(1100.0f) && near_f(pt.time_ms, 1000.0f),
        "SlideClock flags=17 finishes finite cycle and requests play_through");
  check(!pt.advance(500.0f), "NC: completed SlideClock does not re-fire completion on subsequent ticks");

  // 7. flags=25 (loop=1 | ping_pong=0x08 | play_through=0x10): play_through overrides ping_pong suppression.
  SlideClock pt_pp{0.0f, 1000.0f, 0x19u};
  check(pt_pp.advance(1050.0f) && pt_pp.should_play_through(),
        "SlideClock flags=25 (ping_pong + play_through) fires play_through completion");

  // Negative control: flags=1 (finite 1 cycle, no play_through) returns completed=true with should_play_through()==false.
  SlideClock fin1{0.0f, 1000.0f, 0x01u};
  check(!fin1.should_play_through() && fin1.advance(1000.0f) && near_f(fin1.time_ms, 1000.0f),
        "NC: SlideClock flags=1 completes without play_through");
}

void test_ff_overlay_vfont_math_contracts() {
  // IEC 61966-2-1 sRGB -> linear decode vs FM3 bypass.
  check(near_f(carview::ui4_srgb_to_linear(0.5f), 0.214041f, 1e-4f), "IEC 61966-2-1 sRGB->linear(0.5)");
  check(near_f(carview::ui4_srgb_to_linear(0.04045f), 0.04045f / 12.92f, 1e-5f), "IEC 61966-2-1 linear toe");

  ShiftUi4FixedFuncMaterial m{};
  m.diffuse[0] = 0.5f;
  m.diffuse[3] = 0.8f;
  const auto m_fh1 = carview::ui4_prepare_material(m, /*gamma2_encode=*/true);
  const auto m_fm3 = carview::ui4_prepare_material(m, /*gamma2_encode=*/false);
  check(near_f(m_fh1.diffuse[0], 0.214041f, 1e-4f) && near_f(m_fh1.diffuse[3], 0.8f),
        "FH1/FH2 linearizes material RGB while preserving linear alpha");
  check(near_f(m_fm3.diffuse[0], 0.5f), "FM3 NC: skips sRGB->linear decode when gamma2_encode=false");

  // Combiner tables (#354): MOD, MOD2X, ADD, ADDSIGN, SUB, alpha arg2==3.
  const auto c_mod2 = carview::ui4_color_stage_constants(5u);
  const auto c_sub = carview::ui4_color_stage_constants(10u);
  const auto a_arg3 = carview::ui4_alpha_stage_constants(4u, 3u);
  check(near_f(c_mod2[0], 1.0f) && near_f(c_mod2[1], 2.0f) && near_f(c_sub[2], -1.0f) && near_f(a_arg3[2], 1.0f),
        "D3D9 color/alpha stage combiner tables match verified TU4/FM3 .data");

  // FH1 gamma2 sqrt encode vs FM3 linear passthrough.
  const auto px_fh1 = carview::ui4_eval_ff_pixel_ref({0.25f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {1, 1, 1, 1}, 1.0f,
                                                     {1, 1, 0, 0}, {1, 1, 0, 0}, 1.0f, true);
  const auto px_fm3 = carview::ui4_eval_ff_pixel_ref({0.25f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {1, 1, 1, 1}, 1.0f,
                                                     {1, 1, 0, 0}, {1, 1, 0, 0}, 1.0f, false);
  check(near_f(px_fh1[0], 0.5f) && near_f(px_fm3[0], 0.25f),
        "FF PS gamma2_encode toggle: FH1=sqrt(0.25)=0.5, FM3=0.25");

  // BigPane01 crop + D3D9 half-pixel ortho + FM3 VS pixel snap.
  float bx = 100.0f, bu = 0.4f;
  carview::ui4_apply_big_pane01_crop(0.2f, bx, bu);
  check(near_f(bx, 70.0f) && near_f(bu, 0.52f), "BigPane01 crop applies scale (1-|u0|) and shift -50*u0");

  const auto p_ora = carview::ui4_build_ortho_projection(0, 1280, 0, 720, 0, 1, 0, 1280, 720, 1280, 720);
  const auto p_uw = carview::ui4_build_ortho_projection(0, 1280, 0, 720, 0, 1, 1, 1280, 720, 2560, 720);
  check(near_f(p_ora[12], -1281.0f / 1280.0f, 1e-4f) && near_f(p_ora[5], -2.0f / 720.0f, 1e-5f) &&
            near_f(p_ora[13], 721.0f / 720.0f, 1e-4f) && p_uw[0] < p_ora[0] * 0.6f,
        "Dual projection mode: D3D9 Y-up oracle half-pixel offset vs native ultrawide aspect scaling");

  const auto snap = carview::ui4_fm3_pixel_snap_ndc(0.0f, 0.0f, 1.0f, 1280.0f, 720.0f);
  check(near_f(snap[0], 0.0f, 1e-4f) && near_f(snap[1], -2.0f / 720.0f, 1e-4f),
        "FM3 VS viewportSize pixel-snap converts Xenos D3D9 (-0.5,-0.5) to Vulkan (0,-1) pixel edge");

  // Loop-Blinn AA coverage + zero-gradient guard (#363).
  check(near_f(carview::ui4_loop_blinn_coverage(0.5f, 0.25f, 0.1f, 0.0f, 0.0f, 0.1f, 1.0f), 0.5f),
        "Loop-Blinn curve boundary u^2==v yields 0.5 coverage");
  check(near_f(carview::ui4_loop_blinn_coverage(0.2f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f), 1.0f) &&
            near_f(carview::ui4_loop_blinn_coverage(0.9f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f), 0.0f),
        "Loop-Blinn zero-gradient select guard avoids NaN/Inf and classifies inside=1 / outside=0");

  // COverlayRenderer linear lerp (NO sqrt).
  const auto ov = carview::ui4_eval_overlay_pixel_ref({0.25f, 0, 0, 1}, {1, 1, 1, 1}, {0, 0, 0, 0}, 0.0f, 0.0f,
                                                      {0, 0, 0, 0}, 1.0f, 0.0f, 0.5f);
  check(near_f(ov[0], 0.25f) && near_f(ov[3], 0.5f), "COverlayRenderer preserves linear RGB without sqrt encode");
}

using ui4_test::HeadlessVk;

void pack_ff_quad(std::vector<uint8_t>& buf, float x0, float y0, float x1, float y1, float r, float g, float b,
                  bool gamma2, bool override_modes, const ShiftUi4TextureRef* tex_ref = nullptr,
                  std::string_view tex_path = {}) {
  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  set_id4(d.world);
  set_id4(d.view);
  set_id4(d.proj);
  d.material.diffuse[0] = r, d.material.diffuse[1] = g, d.material.diffuse[2] = b, d.material.diffuse[3] = 1.0f;
  d.material.ambient[3] = 1.0f, d.material.opacity = 1.0f, d.material.is_linear_input = 1u;
  d.rs.cull_mode = 1u, d.stage_count = tex_ref ? 1u : 0u, d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u, d.vertex_stride = 32u;
  if (override_modes) {
    d.flags = SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES | (gamma2 ? SHIFT_UI4_FF_FLAG_GAMMA2_ENCODE : 0u);
  }

  std::vector<uint8_t> rec;
  append_bytes(rec, &d, sizeof(d));
  if (tex_ref) {
    ShiftUi4TexStageState st{};
    st.tex = *tex_ref;
    set_id4(st.uv_transform);
    const auto cs = carview::ui4_color_stage_constants(4u);
    const auto as = carview::ui4_alpha_stage_constants(4u);
    std::memcpy(st.color_stage, cs.data(), 16u);
    std::memcpy(st.alpha_stage, as.data(), 16u);
    st.saturation = 1.0f;
    st.addr_u = st.addr_v = 2u;
    append_bytes(rec, &st, sizeof(st));
    const uint32_t plen = uint32_t(tex_path.size());
    append_bytes(rec, &plen, 4u);
    if (plen > 0u) append_bytes(rec, tex_path.data(), plen);
    pad4(rec);
  }
  const float verts[6][8] = {
      {x0, y0, 0, 0, 0, 1, 0, 0}, {x1, y0, 0, 0, 0, 1, 1, 0}, {x1, y1, 0, 0, 0, 1, 1, 1},
      {x0, y0, 0, 0, 0, 1, 0, 0}, {x1, y1, 0, 0, 0, 1, 1, 1}, {x0, y1, 0, 0, 0, 1, 0, 1},
  };
  append_bytes(rec, verts, sizeof(verts));
  pad4(rec);
  const uint32_t total = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &total, 4u);
  append_bytes(buf, rec.data(), rec.size());
}

void pack_overlay_16b_quad(std::vector<uint8_t>& buf, float x0, float y0, float x1, float y1, uint32_t argb) {
  ShiftUi4CmdDrawOverlay d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_OVERLAY;
  d.prim_type = 1u;
  d.vertex_count = 6u;
  d.vertex_stride = 16u;  // FM3 16-byte POS3+ARGB format
  set_id4(d.transform);
  d.uv_scale[0] = d.uv_scale[1] = 1.0f;
  d.global_alpha = 1.0f;
  d.rs.cull_mode = 1u;

  std::vector<uint8_t> rec;
  append_bytes(rec, &d, sizeof(d));
  struct V16 {
    float x, y, z;
    uint32_t argb;
  };
  const V16 vs[6] = {
      {x0, y0, 0, argb}, {x1, y0, 0, argb}, {x1, y1, 0, argb}, {x0, y0, 0, argb}, {x1, y1, 0, argb}, {x0, y1, 0, argb},
  };
  append_bytes(rec, vs, sizeof(vs));
  pad4(rec);
  const uint32_t total = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &total, 4u);
  append_bytes(buf, rec.data(), rec.size());
}

void pack_draw_text_cmd(std::vector<uint8_t>& buf, std::string_view font, const std::vector<uint16_t>& utf16,
                        uint32_t w, uint32_t h) {
  ShiftUi4CmdDrawText d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_TEXT;
  set_id4(d.world);
  set_id4(d.view);
  const auto ortho = carview::ui4_build_ortho_projection(0, float(w), 0, float(h), 0, 1, 0, w, h, w, h);
  std::memcpy(d.proj, ortho.data(), 64u);
  d.rs.cull_mode = 1u;
  d.size_px = 32.0f;
  d.color_argb = 0xFFFFFFFFu;
  d.xy_offset[0] = 8;
  d.xy_offset[1] = 8;
  d.effects.shadow_enabled = 1u;
  d.effects.shadow_argb = 0xFF202020u;
  d.effects.shadow_offset[0] = 2.0f;
  d.effects.shadow_offset[1] = 2.0f;
  d.effects.outline_enabled = 1u;
  d.effects.outline_argb = 0xFF104080u;
  d.effects.outline_thickness = 1.0f;
  d.font_name_bytes = uint32_t(font.size());
  d.utf16_chars = uint32_t(utf16.size());

  std::vector<uint8_t> rec;
  append_bytes(rec, &d, sizeof(d));
  append_bytes(rec, font.data(), font.size());
  pad4(rec);
  append_bytes(rec, utf16.data(), utf16.size() * 2u);
  pad4(rec);
  const uint32_t total = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &total, 4u);
  append_bytes(buf, rec.data(), rec.size());
}

void build_test_ui4_stream(std::vector<uint8_t>& cmd_bytes, uint32_t& cmd_count, uint64_t gauge_rtt_id, uint32_t kW,
                           uint32_t kH) {
  cmd_bytes.clear();
  cmd_count = 0u;
  {
    ShiftUi4CmdBeginPass bp{};
    bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
    bp.rt_target_id = gauge_rtt_id;
    bp.rt_width = 512u;
    bp.rt_height = 288u;
    bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
    bp.clear_argb = 0xFF0000FFu;
    bp.gamma2_encode = 0u;
    bp.pass_mode = 1u;
    append_bytes(cmd_bytes, &bp, sizeof(bp));
    ++cmd_count;
  }
  pack_ff_quad(cmd_bytes, -0.5f, -0.5f, 0.5f, 0.5f, 1.0f, 1.0f, 0.0f, false, false);
  ++cmd_count;
  {
    ShiftUi4CmdEndPass ep{{SHIFT_UI4_CMD_END_PASS, sizeof(ep)}, gauge_rtt_id};
    append_bytes(cmd_bytes, &ep, sizeof(ep));
    ++cmd_count;
  }
  {
    ShiftUi4CmdBeginPass bp{};
    bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
    bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
    bp.clear_argb = 0xFF000000u;
    bp.gamma2_encode = 1u;
    append_bytes(cmd_bytes, &bp, sizeof(bp));
    ++cmd_count;
  }
  pack_ff_quad(cmd_bytes, -1.0f, -1.0f, -0.35f, 1.0f, 0.25f, 0.0f, 0.0f, true, true);
  ++cmd_count;
  pack_ff_quad(cmd_bytes, -0.30f, -1.0f, 0.30f, 1.0f, 0.25f, 0.0f, 0.0f, false, true);
  ++cmd_count;
  {
    ShiftUi4TextureRef missing{};
    missing.kind = 1u;
    pack_ff_quad(cmd_bytes, 0.90f, 0.90f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, false, true, &missing, "missing/nope.xds");
    ++cmd_count;
  }
  pack_overlay_16b_quad(cmd_bytes, 0.35f, -1.0f, 0.85f, 1.0f, 0xFF00CC44u);
  ++cmd_count;
  pack_draw_text_cmd(cmd_bytes, "TestFont", {uint16_t('A'), 0x65E5u}, kW, kH);
  ++cmd_count;
  {
    ShiftUi4CmdCustomMap cm{};
    cm.hdr = {SHIFT_UI4_CMD_CUSTOM_MAP, sizeof(cm)};
    append_bytes(cmd_bytes, &cm, sizeof(cm));
    ++cmd_count;
    ShiftUi4CmdCustomMovie mv{};
    mv.hdr = {SHIFT_UI4_CMD_CUSTOM_MOVIE, sizeof(mv)};
    append_bytes(cmd_bytes, &mv, sizeof(mv));
    ++cmd_count;
    ShiftUi4CmdCustomPresent pr{};
    pr.hdr = {SHIFT_UI4_CMD_CUSTOM_PRESENT, sizeof(pr)};
    append_bytes(cmd_bytes, &pr, sizeof(pr));
    ++cmd_count;
  }
  {
    ShiftUi4CmdEndPass ep{{SHIFT_UI4_CMD_END_PASS, sizeof(ep)}, 0u};
    append_bytes(cmd_bytes, &ep, sizeof(ep));
    ++cmd_count;
  }
}

void verify_gpu_executor_readbacks(carview::ShiftFixedFuncUiExecutor& exec, VkImage tgt_img, VkImageLayout layout,
                                   uint32_t kW, uint32_t kH, uint64_t kGaugeRttId) {
  std::string err;
  std::vector<uint8_t> rgba;
  check(exec.readback_target_rgba(tgt_img, layout, kW, kH, rgba, &err), "readback_target_rgba succeeds");
  auto px = [&](uint32_t x, uint32_t y) -> const uint8_t* { return rgba.data() + (size_t(y) * kW + x) * 4u; };
  check(std::abs(int(px(16, 56)[0]) - 128) <= 3 && px(16, 56)[1] <= 2,
        "GPU FF FH1 gamma2_encode=true produces sqrt(0.25) ~ 128");
  check(std::abs(int(px(64, 56)[0]) - 64) <= 3 && px(64, 56)[1] <= 2,
        "GPU FF FM3 gamma2_encode=false produces linear 0.25 ~ 64");
  check(px(96, 56)[0] <= 2 && std::abs(int(px(96, 56)[1]) - 204) <= 3 && std::abs(int(px(96, 56)[2]) - 68) <= 3,
        "GPU COverlayRenderer 16B FM3 vertex renders exact linear (0, 204, 68)");
  int bright_text_px = 0;
  for (uint32_t y = 8u; y < 44u; ++y) {
    for (uint32_t x = 8u; x < 64u; ++x) {
      if (px(x, y)[0] > 200u && px(x, y)[1] > 200u && px(x, y)[2] > 200u) ++bright_text_px;
    }
  }
  check(bright_text_px >= 50, "GPU Loop-Blinn vfont + CJK bitmap fallback rendered crisp bright glyphs");

  const auto* rtt = exec.find_rtt_target(kGaugeRttId);
  check(rtt != nullptr && rtt->width == 512u && rtt->height == 288u,
        "FM3 passMode==1 512x288 DigitalGaugeTexture RTT allocated and resident");
  if (rtt) {
    std::vector<uint8_t> rtt_rgba;
    check(exec.readback_target_rgba(rtt->color_image, rtt->color_layout, 512u, 288u, rtt_rgba, &err),
          "FM3 512x288 RTT readback succeeds");
    const uint8_t* ctr = rtt_rgba.data() + (size_t(144u) * 512u + 256u) * 4u;
    check(ctr[0] > 240u && ctr[1] > 240u && ctr[2] < 10u, "FM3 512x288 RTT rendered yellow gauge quad");
  }

  const auto tmp_dir = std::filesystem::temp_directory_path() / "shift_p2_1_oracle_dump";
  std::error_code ec;
  std::filesystem::create_directories(tmp_dir, ec);
  const auto rgba_path = tmp_dir / "frame.rgba";
  const auto ppm_path = tmp_dir / "frame.ppm";
  check(exec.dump_ui4_oracle_rgba(rgba_path, tgt_img, layout, kW, kH, &err) &&
            std::filesystem::file_size(rgba_path, ec) == size_t(kW) * kH * 4u,
        "dump_ui4_oracle_rgba writes exact RGBA8 oracle dump");
  check(exec.dump_ui4_oracle_rgba(ppm_path, tgt_img, layout, kW, kH, &err) &&
            std::filesystem::file_size(ppm_path, ec) > size_t(kW) * kH * 3u,
        "dump_ui4_oracle_rgba writes valid PPM visual dump");
  std::filesystem::remove_all(tmp_dir, ec);
}

void test_fontmap_xml_and_negative_controls() {
  carview::Ui4VFontGpuCache cache;
  cache.set_codecs(carview::make_forzatech_ui4_asset_codecs());
  constexpr std::string_view kXml =
      "<fontmap>"
      "<mapping fontname=\"Horizon_E\" target=\"E\"/>"
      "<mapping fontname=\"E\" target=\"E\"/>"
      "<mapping fontname=\"DG1_arial\" target=\"DG1\"/>"
      "</fontmap>";
  cache.load_fontmap_xml(kXml);
  check(cache.map_font_key("Horizon_E") == "e" && cache.map_font_key("DG1_arial") == "dg1" &&
            cache.map_font_key("A") == "a",
        "FontMap.xml maps style keys case-insensitively");

  carview::Ui4VectorFont vf{};
  vf.glyphs['H'] = {'H', 0.7f, {{0, 0, 0, 0, 0}}, {0, 0, 0}};
  cache.register_vfont("E", vf);
  cache.register_vfont("DG1", vf);
  check(cache.resolve_vfont("Horizon_E") != nullptr && cache.resolve_vfont("e") != nullptr &&
            cache.resolve_vfont("DG1_arial") != nullptr && cache.unresolved_font_count() == 0u,
        "FontMap.xml style keys resolve to target vector fonts with 0 unresolved");

  // Negative control: unknown font key must fail loudly and increment unresolved_font_count on every lookup.
  check(cache.resolve_vfont("ZZZ_MISSING") == nullptr && cache.unresolved_font_count() == 1u,
        "NC: unknown font key fails loudly on first lookup");
  check(cache.resolve_vfont("ZZZ_MISSING") == nullptr && cache.unresolved_font_count() == 2u,
        "NC: repeat lookup of unknown font key still reports unresolved");

  // Live retail FH1 Fonts.zip smoke test when mounted base media is present on disk.
  const std::filesystem::path fh1_base = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base)";
  std::error_code ec;
  if (std::filesystem::is_regular_file(fh1_base / "media" / "ui" / "Fonts.zip", ec)) {
    shift::vfs::VirtualFileSystem vfs;
    if (auto dm = shift::vfs::DirectoryMount::open(fh1_base)) {
      vfs.mount(dm, shift::vfs::MountLayer::kBaseDisc);
      carview::Ui4VFontGpuCache live_cache;
      live_cache.set_codecs(carview::make_forzatech_ui4_asset_codecs());
      live_cache.set_vfs(&vfs);
      const auto* fe = live_cache.resolve_vfont("E");
      const auto* fa = live_cache.resolve_vfont("A");
      const auto* fhe = live_cache.resolve_vfont("Horizon_E");
      check(fe != nullptr && fe->glyphs.size() > 60u && fa != nullptr && fhe == fe && fe->ascent_em > 0.5f &&
                fe->line_height_em > fe->ascent_em && live_cache.unresolved_font_count() == 0u,
            "Retail FH1 Fonts.zip + FontMap.xml resolves E/A/Horizon_E + CAFF m+56/m+60 metrics");
    }
  }
  // Exact TU4 CR1Font equations (#469): 4/3 DPI scale, RIGHT alignment (-lw), vert_align=1 (+0.5*explicit_h),
  // and {...} inline markup stripping {0} + applying {colour='255,0,0'}.
  carview::Ui4VectorFont mf{};
  mf.ascent_em = 0.8f;
  mf.line_height_em = 1.2f;
  mf.glyphs['K'] = {'K', 0.5f, {{0, 0, 0, 0, 0}, {0.5f, 0, 1, 0, 0}, {0.5f, 0.8f, 1, 1, 0}}, {0, 1, 2}};
  cache.register_vfont("MFont", mf);
  ShiftUi4CmdDrawText dt{};
  dt.size_px = 30.0f;
  dt.explicit_h = 60.0f;
  dt.horz_align = 2u;
  dt.vert_align = 1u;
  dt.color_argb = 0xFFFFFFFFu;
  const std::vector<uint16_t> u16 = {'{',  '0', '}', '{', 'c', 'o', 'l', 'o', 'u',  'r', '=',
                                     '\'', '2', '5', '5', ',', '0', ',', '0', '\'', '}', 'K'};
  carview::Ui4VFontMeshBuild mb{};
  check(cache.build_text_mesh(dt, "MFont", u16, false, mb, /*y_up=*/true) && mb.vertices.size() == 3u &&
            near_f(mb.vertices[0].pos[0], -20.0f, 1e-2f) && near_f(mb.vertices[0].pos[1], -2.0f, 1e-2f) &&
            mb.vertices[0].color[0] > 0.99f && mb.vertices[0].color[1] < 0.01f,
        "CR1Font #469: {0} stripped, {colour} applied, eff_scale=40px, RIGHT=-20, vert_align1=30-32=-2");
}

void pack_d3d9_world_quad(std::vector<uint8_t>& buf, float wx, float wy, float hw, float hh, float r, float g, float b,
                          uint8_t cull_mode, bool cw_front) {
  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  set_id4(d.world);
  d.world[12] = wx;
  d.world[13] = wy;
  set_id4(d.view);
  std::memset(d.proj, 0, 64u);
  d.proj[0] = 2.0f / 1280.0f;
  d.proj[5] = 2.0f / 720.0f;  // Live Xenos D3D9 Y-up ortho projection
  d.proj[10] = 1e-5f;
  d.proj[12] = -1.0f / 1280.0f;
  d.proj[13] = 1.0f / 720.0f;
  d.proj[15] = 1.0f;
  d.material.diffuse[0] = r, d.material.diffuse[1] = g, d.material.diffuse[2] = b, d.material.diffuse[3] = 1.0f;
  d.material.ambient[3] = 1.0f, d.material.opacity = 1.0f, d.material.is_linear_input = 1u;
  d.rs.cull_mode = cull_mode, d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST, d.vertex_count = 6u, d.vertex_stride = 32u;
  d.flags = SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES;

  // In D3D9 Y-up space, CW screen winding is top-left (-hw,+hh) -> top-right (+hw,+hh) -> bottom-right (+hw,-hh).
  const float cw[6][8] = {
      {-hw, +hh, 0, 0, 0, 1, 0, 0}, {+hw, +hh, 0, 0, 0, 1, 1, 0}, {+hw, -hh, 0, 0, 0, 1, 1, 1},
      {-hw, +hh, 0, 0, 0, 1, 0, 0}, {+hw, -hh, 0, 0, 0, 1, 1, 1}, {-hw, -hh, 0, 0, 0, 1, 0, 1},
  };
  const float ccw[6][8] = {
      {-hw, +hh, 0, 0, 0, 1, 0, 0}, {+hw, -hh, 0, 0, 0, 1, 1, 1}, {+hw, +hh, 0, 0, 0, 1, 1, 0},
      {-hw, +hh, 0, 0, 0, 1, 0, 0}, {-hw, -hh, 0, 0, 0, 1, 0, 1}, {+hw, -hh, 0, 0, 0, 1, 1, 1},
  };
  std::vector<uint8_t> rec;
  append_bytes(rec, &d, sizeof(d));
  append_bytes(rec, cw_front ? cw : ccw, sizeof(cw));
  pad4(rec);
  const uint32_t total = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &total, 4u);
  append_bytes(buf, rec.data(), rec.size());
}

void verify_d3d9_yflip_winding_and_oracle_dump(carview::ShiftFixedFuncUiExecutor& exec) {
  std::vector<uint8_t> cmd_bytes;
  // 1. Live FH1 loadspinner position (531, -295) CW front-face with D3DCULL_CCW (3) -> must land BOTTOM-RIGHT.
  pack_d3d9_world_quad(cmd_bytes, 531.0f, -295.0f, 32.0f, 32.0f, 0.0f, 1.0f, 0.0f, 3u, true);
  // 2. Negative control: CCW back-facing red quad at center (0, 0) with D3DCULL_CCW (3) -> MUST be culled!
  pack_d3d9_world_quad(cmd_bytes, 0.0f, 0.0f, 64.0f, 64.0f, 1.0f, 0.0f, 0.0f, 3u, false);

  ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, 1400u, 1280u, 720u, 0u, {}, 2u, cmd_bytes.data(),
                                    uint32_t(cmd_bytes.size())};
  const auto tmp_dir = std::filesystem::temp_directory_path() / "shift_p2_2_r2_oracle_test";
  std::error_code ec;
  std::filesystem::remove_all(tmp_dir, ec);
  std::string err;
  check(exec.dump_stream_oracle_frame(tmp_dir, 1400u, st, false, false, &err),
        "dump_stream_oracle_frame renders 1280x720 RGBA + stats JSONL");

  const auto rgba_path = tmp_dir / "native_ui4_frame_1400.rgba";
  const auto stats_path = tmp_dir / "native_ui4_stats.jsonl";
  check(std::filesystem::file_size(rgba_path, ec) == 1280u * 720u * 4u,
        "native_ui4_frame_1400.rgba has exact 1280x720x4 size");

  std::ifstream rf(rgba_path, std::ios::binary);
  std::vector<uint8_t> buf(1280u * 720u * 4u, 0u);
  rf.read(reinterpret_cast<char*>(buf.data()), std::streamsize(buf.size()));
  auto px = [&](uint32_t x, uint32_t y) -> const uint8_t* { return buf.data() + (size_t(y) * 1280u + x) * 4u; };
  // D3D9 world (531, -295) -> screen x = 640 + 531 = 1171, y = 360 - (-295) = 655 (BOTTOM-RIGHT).
  check(px(1171, 655)[1] > 240u && px(1171, 655)[0] < 10u,
        "D3D9 Y-up proj[5]=+2/720 maps world.y=-295 to bottom-right y=655");
  check(px(1171, 65)[1] < 10u && px(1171, 65)[3] < 10u,
        "NC: mirrored top-right y=65 is empty (no vertical Y-flip regression)");
  check(px(640, 360)[0] < 10u && px(640, 360)[3] < 10u,
        "NC: CCW back-facing quad under D3DCULL_CCW (3) is culled with negative-height viewport");

  std::ifstream sf(stats_path);
  std::string line;
  std::getline(sf, line);
  check(line.find("\"frame\":1400") != std::string::npos && line.find("\"ff_mesh_draws\":2") != std::string::npos &&
            line.find("\"unresolved_textures\":0") != std::string::npos &&
            line.find("\"unresolved_fonts\":0") != std::string::npos,
        "native_ui4_stats.jsonl records frame, draw counts, and zero unresolved counts");
  std::filesystem::remove_all(tmp_dir, ec);

  // Live Round 2 capture replay against mounted FH1 VFS (Horizon.zip + Textures.zip + Fonts.zip): 0 unresolved!
  const std::filesystem::path fh1_base = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base)";
  const std::array<const char*, 2> caps = {
      R"(C:\Users\neri\code\horizon1-recomp\.local\parity-work\p2_2_fh1_ui4_r2\sample_f1700_hud.bin)",
      R"(C:\Users\neri\code\horizon1-recomp\.local\parity-work\p2_2_fh1_ui4_r2\sample_f1785_pause.bin)",
  };
  if (std::filesystem::is_regular_file(fh1_base / "media" / "ui" / "textures" / "Horizon.zip", ec)) {
    shift::vfs::VirtualFileSystem vfs;
    if (auto dm = shift::vfs::DirectoryMount::open(fh1_base)) {
      vfs.mount(dm, shift::vfs::MountLayer::kBaseDisc);
      exec.set_vfs(&vfs);
      for (const char* cp : caps) {
        if (!std::filesystem::is_regular_file(cp, ec)) continue;
        std::ifstream cf(cp, std::ios::binary);
        std::vector<uint8_t> raw((std::istreambuf_iterator<char>(cf)), std::istreambuf_iterator<char>());
        uint32_t cnt = 0u;
        for (size_t off = 0u; off + 8u <= raw.size();) {
          uint32_t tb = 0u;
          std::memcpy(&tb, raw.data() + off + 4u, 4u);
          if (tb < 8u || off + tb > raw.size()) break;
          off += tb;
          ++cnt;
        }
        ShiftUi4FixedFuncCommandStream ls{SHIFT_UI4_STREAM_ABI_VERSION, 1700u, 1280u, 720u, 0u, {}, cnt, raw.data(),
                                          uint32_t(raw.size())};
        const auto replay_dir = std::filesystem::temp_directory_path() / "shift_p2_2_r3_replay_test";
        // Negative control before registering external kind=6 map render texture (0x2e09b3c0): exactly 1 unresolved.
        exec.unregister_external_texture(0x2e09b3c0ull);
        check(exec.dump_stream_oracle_frame(replay_dir, 1700u, ls, true, false, &err) &&
                  exec.last_stats().unresolved_textures == 1u,
              "NC: unregistered kind=6 map render texture reports exactly 1 unresolved (all .xds resolved 100%)");
        // Register external map RT -> full live stream hits 0 invalid, 0 unresolved_textures, 0 unresolved_fonts!
        exec.register_external_texture(0x2e09b3c0ull, exec.find_rtt_target(0xD1617A1u)->color_view);
        check(exec.dump_stream_oracle_frame(replay_dir, 1700u, ls, true, false, &err), "R3 live replay succeeds");
        const auto st2 = exec.last_stats();
        check(st2.invalid_records == 0u && st2.unresolved_textures == 0u && st2.unresolved_fonts == 0u &&
                  st2.ff_mesh_draws > 10u && st2.text_draws > 5u,
              "R3 live FH1 replay: 0 invalid, 0 unresolved_textures (Horizon.zip/Textures.zip + map RT), 0 "
              "unresolved_fonts");
        exec.unregister_external_texture(0x2e09b3c0ull);
        std::filesystem::remove_all(replay_dir, ec);
      }
      // Also verify FM3-style .tga -> .xds path normalization against mounted Horizon.zip + missing NC.
      std::vector<uint8_t> tga_bytes;
      ShiftUi4TextureRef tga_ref{};
      tga_ref.kind = 1u;
      pack_ff_quad(tga_bytes, -0.5f, -0.5f, 0.5f, 0.5f, 1.0f, 1.0f, 1.0f, false, true, &tga_ref,
                   R"(game:\media\ui\textures\horizon\hud\dials\mainbackring.tga)");
      ShiftUi4FixedFuncCommandStream ts{SHIFT_UI4_STREAM_ABI_VERSION, 1701u, 1280u, 720u, 0u, {}, 1u, tga_bytes.data(),
                                        uint32_t(tga_bytes.size())};
      const auto tga_dir = std::filesystem::temp_directory_path() / "shift_p2_2_r3_tga_test";
      check(exec.dump_stream_oracle_frame(tga_dir, 1701u, ts, false, false, &err) &&
                exec.last_stats().unresolved_textures == 0u,
            "FM3 .tga->.xds normalization resolves inside mounted UI zip with 0 unresolved");
      std::filesystem::remove_all(tga_dir, ec);
      exec.set_vfs(nullptr);
    }
  }
}

void verify_wave_p23_custom_rtts_and_x360_blend(carview::ShiftFixedFuncUiExecutor& exec) {
  std::string err;
  std::error_code ec;
  // Wave P2-3 + X360 D3DBLEND(6=SRCALPHA, 7=INVSRCALPHA) verification + negative control:
  // 1) X360 src=6/dst=7 blends a 50%-alpha red quad over green background -> ~(128, 128, 0), NOT inverted!
  // 2) CUSTOM_MAP + CUSTOM_MOVIE + CUSTOM_PRESENT(UIThumbnail 288x160) RTTs bind with 0 unresolved!
  std::vector<uint8_t> p23_bytes;
  {
    ShiftUi4CmdBeginPass bp{};
    bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
    bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
    bp.clear_argb = 0xFF00FF00u;  // opaque green background
    append_bytes(p23_bytes, &bp, sizeof(bp));
  }
  {
    ShiftUi4CmdCustomMap cm{};
    cm.hdr = {SHIFT_UI4_CMD_CUSTOM_MAP, sizeof(cm) + sizeof(ShiftUi4CustomMapExt)};
    cm.viewport[2] = cm.viewport[3] = 256.0f;
    ShiftUi4CustomMapExt me{};
    me.rtt_stable_id = 0x2e09b3c0ull;
    me.use_material_vp = 1u;
    me.viewport[2] = me.viewport[3] = 256.0f;
    append_bytes(p23_bytes, &cm, sizeof(cm));
    append_bytes(p23_bytes, &me, sizeof(me));
  }
  {
    ShiftUi4CmdCustomPresent cp{};
    cp.hdr = {SHIFT_UI4_CMD_CUSTOM_PRESENT, sizeof(cp) + sizeof(ShiftUi4CustomPresentExt)};
    cp.view_id = 302u;
    ShiftUi4CustomPresentExt pe{};
    pe.target_rtt_id = 0x302302ull;
    pe.target_w = 288u;
    pe.target_h = 160u;
    pe.is_rtt = 1u;
    append_bytes(p23_bytes, &cp, sizeof(cp));
    append_bytes(p23_bytes, &pe, sizeof(pe));
  }
  {
    ShiftUi4CmdDrawFfMesh d{};
    d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
    set_id4(d.world);
    set_id4(d.view);
    set_id4(d.proj);
    d.material.diffuse[0] = 1.0f, d.material.diffuse[3] = 0.5f, d.material.ambient[3] = 1.0f;
    d.material.opacity = 1.0f, d.material.is_linear_input = 1u;
    d.rs.alpha_blend_enable = 1u, d.rs.src_blend = 6u, d.rs.dst_blend = 7u, d.rs.blend_op = 1u, d.rs.cull_mode = 1u;
    d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST, d.vertex_count = 6u, d.vertex_stride = 32u;
    d.flags = SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES;
    const float vs[6][8] = {{-1, 1, 0, 0, 0, 1, 0, 0}, {1, 1, 0, 0, 0, 1, 1, 0},  {1, -1, 0, 0, 0, 1, 1, 1},
                            {-1, 1, 0, 0, 0, 1, 0, 0}, {1, -1, 0, 0, 0, 1, 1, 1}, {-1, -1, 0, 0, 0, 1, 0, 1}};
    std::vector<uint8_t> rec;
    append_bytes(rec, &d, sizeof(d));
    append_bytes(rec, vs, sizeof(vs));
    const uint32_t tb = uint32_t(rec.size());
    std::memcpy(rec.data() + 4u, &tb, 4u);
    append_bytes(p23_bytes, rec.data(), rec.size());
  }
  {
    ShiftUi4TextureRef map_ref{};
    map_ref.kind = 6u;
    map_ref.stable_id = 0x2e09b3c0ull;
    pack_ff_quad(p23_bytes, -0.9f, -0.9f, -0.5f, -0.5f, 1.0f, 1.0f, 1.0f, false, true, &map_ref);
    ShiftUi4TextureRef pres_ref{};
    pres_ref.kind = 2u;
    pres_ref.stable_id = 0x302302ull;
    pack_ff_quad(p23_bytes, 0.5f, 0.5f, 0.9f, 0.9f, 1.0f, 1.0f, 1.0f, false, true, &pres_ref);
  }
  const std::vector<uint8_t> blue_map(64u * 64u * 4u, 200u);
  int map_ext_hits = 0;
  exec.set_custom_callbacks(
      {{},
       {},
       {},
       [&](VkCommandBuffer, const ShiftUi4CmdCustomMap&, const ShiftUi4CustomMapExt* me, uint32_t, uint32_t) {
         ++map_ext_hits;
         VkImageView mv = VK_NULL_HANDLE;
         if (me && exec.upload_external_rgba(me->rtt_stable_id, 64u, 64u, blue_map, &mv)) {
           exec.set_active_custom_view(6u, mv);
         }
       },
       {},
       {}});
  ShiftUi4FixedFuncCommandStream p23_st{SHIFT_UI4_STREAM_ABI_VERSION, 2300u, 128u, 128u, 0u, {}, 6u, p23_bytes.data(),
                                        uint32_t(p23_bytes.size())};
  const auto p23_dir = std::filesystem::temp_directory_path() / "shift_p2_3_blend_rtt_test";
  check(exec.dump_stream_oracle_frame(p23_dir, 2300u, p23_st, false, false, &err) && map_ext_hits == 1 &&
            exec.last_stats().unresolved_textures == 0u && exec.find_rtt_target(0x302302ull) != nullptr &&
            exec.find_rtt_target(0x302302ull)->width == 288u && exec.find_rtt_target(0x302302ull)->height == 160u,
        "Wave P2-3: CUSTOM_MAP(kind=6) + CUSTOM_PRESENT(288x160 RTT) resolve with 0 unresolved");
  std::ifstream bf(p23_dir / "native_ui4_frame_2300.rgba", std::ios::binary);
  std::vector<uint8_t> bpx(128u * 128u * 4u, 0u);
  bf.read(reinterpret_cast<char*>(bpx.data()), std::streamsize(bpx.size()));
  const uint8_t* ctr = bpx.data() + (size_t(64u) * 128u + 64u) * 4u;
  check(std::abs(int(ctr[0]) - 128) <= 6 && std::abs(int(ctr[1]) - 128) <= 6 && ctr[2] < 10u,
        "X360 D3DBLEND(6=SRCALPHA, 7=INVSRCALPHA): 50% red over green blends to (128, 128, 0), NOT inverted");
  std::filesystem::remove_all(p23_dir, ec);
}

void test_headless_vulkan_executor() {
  HeadlessVk vk;
  if (!vk.init()) {
    std::printf("ui4_ff_executor_tests: Vulkan 1.3 headless unavailable, skipping GPU subtest\n");
    return;
  }

  carview::ShiftFixedFuncUiExecutor exec;
  std::string err;
  check(exec.init(vk.dev, vk.phys, vk.alloc, vk.queue, vk.qfam, VK_FORMAT_R8G8B8A8_UNORM, err),
        "ShiftFixedFuncUiExecutor::init succeeds on Vulkan 1.3");
  exec.set_asset_codecs(carview::make_forzatech_ui4_asset_codecs());

  carview::Ui4VectorFont vf{};
  vf.space_width = 0.25f;
  carview::Ui4VectorGlyph gA{};
  gA.code_point = 'A';
  gA.advance = 0.8f;
  gA.vertices = {
      {0.0f, 0.0f, 0.0f, 0.0f, 0.0f},
      {0.7f, 0.0f, 1.0f, 0.0f, 0.0f},
      {0.7f, 0.8f, 1.0f, 1.0f, 0.0f},
      {0.0f, 0.8f, 0.0f, 1.0f, 0.0f},
  };
  gA.indices = {0u, 1u, 2u, 0u, 2u, 3u};
  vf.glyphs['A'] = std::move(gA);
  exec.vfont_cache().register_vfont("TestFont", std::move(vf));
  exec.vfont_cache().register_cjk_glyph(0x65E5u, {16, 16, 0.75f, 0.65f, std::vector<uint8_t>(16u * 16u, 255u)});

  constexpr uint32_t kW = 128u, kH = 64u;
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = VK_FORMAT_R8G8B8A8_UNORM;
  ici.extent = {kW, kH, 1u};
  ici.mipLevels = ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  VkImage tgt_img = VK_NULL_HANDLE;
  VmaAllocation tgt_alloc = nullptr;
  check(vmaCreateImage(vk.alloc, &ici, &aci, &tgt_img, &tgt_alloc, nullptr) == VK_SUCCESS, "create main target");
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = tgt_img;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = VK_FORMAT_R8G8B8A8_UNORM;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkImageView tgt_view = VK_NULL_HANDLE;
  check(vkCreateImageView(vk.dev, &vci, nullptr, &tgt_view) == VK_SUCCESS, "create main view");

  int map_cb = 0, movie_cb = 0, pres_cb = 0;
  exec.set_custom_callbacks({
      [&](VkCommandBuffer, const ShiftUi4CmdCustomMap&, uint32_t, uint32_t) { ++map_cb; },
      [&](VkCommandBuffer, const ShiftUi4CmdCustomMovie&, uint32_t, uint32_t) { ++movie_cb; },
      [&](VkCommandBuffer, const ShiftUi4CmdCustomPresent&, uint32_t, uint32_t) { ++pres_cb; },
  });

  constexpr uint64_t kGaugeRttId = 0xD1617A1u;
  std::vector<uint8_t> cmd_bytes;
  uint32_t cmd_count = 0u;
  build_test_ui4_stream(cmd_bytes, cmd_count, kGaugeRttId, kW, kH);

  ShiftUi4FixedFuncCommandStream stream{SHIFT_UI4_STREAM_ABI_VERSION, 1u, kW, kH, 0u, {}, cmd_count, cmd_bytes.data(),
                                        uint32_t(cmd_bytes.size())};
  VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cbai.commandPool = vk.pool;
  cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cbai.commandBufferCount = 1u;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  vkAllocateCommandBuffers(vk.dev, &cbai, &cmd);
  VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  vkBeginCommandBuffer(cmd, &cbi);
  VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
  VkPipelineStageFlags2 stg = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  VkAccessFlags2 acc = VK_ACCESS_2_NONE;
  check(exec.execute_stream(cmd, tgt_img, tgt_view, VK_FORMAT_R8G8B8A8_UNORM, layout, stg, acc, kW, kH, 1u, stream,
                            true, false, &err),
        "execute_stream records all FF, Overlay, VFont, RTT, and Custom opcodes");
  vkEndCommandBuffer(cmd);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  check(vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE) == VK_SUCCESS, "vkQueueSubmit UI4 stream");
  vkQueueWaitIdle(vk.queue);

  const auto stats = exec.last_stats();
  check(stats.rtt_passes == 1u && stats.ff_mesh_draws == 4u && stats.overlay_draws == 1u && stats.text_draws == 1u &&
            stats.unresolved_textures == 1u && map_cb == 1 && movie_cb == 1 && pres_cb == 1,
        "executor stats, unresolved_textures NC, and custom callbacks verified");
  verify_gpu_executor_readbacks(exec, tgt_img, layout, kW, kH, kGaugeRttId);
  verify_d3d9_yflip_winding_and_oracle_dump(exec);
  verify_wave_p23_custom_rtts_and_x360_blend(exec);
  ui4_test::verify_r5_xds_and_cull_real_archive(exec, check);
  ui4_test::verify_r5_x360_d3dtaddress_wrap_vs_clamp(exec, check);
  ui4_test::verify_p24_4k_viewport_gpu_fill(vk, exec, check);
  ui4_test::verify_fm3_vfont_straight_glyphs(exec, check);
  ui4_test::verify_ui4_xenos_pwl_and_box_centering(exec, check);
  ui4_test::verify_ui4_inflight_hazard_stress(vk, exec, check);
  ui4_test::verify_inline_world_map_and_negative_control(exec, check);
  check(exec.last_digital_gauge_rtt_id() == 0u, "NC: non-gauge stream clears last_digital_gauge_rtt_id");

  exec.shutdown();
  vkDestroyImageView(vk.dev, tgt_view, nullptr);
  vmaDestroyImage(vk.alloc, tgt_img, tgt_alloc);
  check(vk.val_errors.load() == 0, "Zero VK_LAYER_KHRONOS_validation errors across full UI4 executor pass");
  vk.shutdown();
}
}  // namespace
int main() {
  test_slide_clock_bitfield_and_negative_controls();
  test_ff_overlay_vfont_math_contracts();
  test_fontmap_xml_and_negative_controls();
  test_headless_vulkan_executor();
  std::printf("ui4_ff_executor_tests: %s\n", g_fail == 0 ? "ALL PASSED" : "FAILED");
  return g_fail == 0 ? 0 : 1;
}
