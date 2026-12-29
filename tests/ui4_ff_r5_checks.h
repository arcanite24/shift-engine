// Wave P2-2 Round 5 real-archive XDS, double-sided cull, CUSTOM_MAP sub-viewport, and X360 D3DTADDRESS GPU checks.
#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "fh1data/xds.h"
#include "render/ui4_ff_executor.h"
#include "render/ui4_ff_math.h"
#include "shift/vfs/vfs.h"
#include "ui4_ff_test_vk.h"

namespace ui4_test {

inline void place_map_in_canvas_rgba(const std::vector<uint8_t>& map_rgba, uint32_t dim, uint32_t vx, uint32_t vy,
                                     uint32_t cw, uint32_t ch, std::vector<uint8_t>& out) {
  out.assign(size_t(cw) * size_t(ch) * 4u, 0u);
  const uint32_t copy_w = std::min(dim, cw - vx);
  const uint32_t copy_h = std::min(dim, ch - vy);
  for (uint32_t y = 0u; y < copy_h; ++y) {
    std::memcpy(out.data() + (size_t(vy + y) * cw + vx) * 4u, map_rgba.data() + size_t(y) * dim * 4u,
                size_t(copy_w) * 4u);
  }
}

inline void run_single_rec_oracle(carview::ShiftFixedFuncUiExecutor& exec, const std::vector<uint8_t>& rec,
                                  uint64_t fid, uint32_t& out_mb, uint32_t& out_nza) {
  out_mb = out_nza = 0u;
  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_r5_cull_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), 1280u, 720u, 0u, {}, 1u, rec.data(),
                                    uint32_t(rec.size())};
  std::string err;
  if (exec.dump_stream_oracle_frame(dir, fid, st, true, false, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    for (size_t i = 0; i + 3 < img.size(); i += 4) {
      if (img[i + 3] > 30u) {
        ++out_nza;
        out_mb = std::max<uint32_t>(out_mb, img[i + 2]);
      }
    }
  }
  std::filesystem::remove_all(dir, ec);
}

template <typename CheckFn>
inline void verify_r5_xds_real_archive(shift::vfs::VirtualFileSystem& vfs, CheckFn&& check) {
  shift::vfs::StreamingZipArchive hz;
  check(hz.open(vfs, "media/ui/textures/horizon.zip", nullptr), "R5: open retail Horizon.zip");

  auto check_xds = [&](const char* member, bool expect_gamma, uint32_t min_r, uint32_t min_g, uint32_t min_b) {
    std::vector<uint8_t> raw;
    check(hz.read_member(member, raw) && !raw.empty(), (std::string("R5 XDS read: ") + member).c_str());
    const auto xr = fh1::decode_xds(raw, false);
    check(!xr.levels.empty() && !xr.levels[0].rgba.empty(), (std::string("R5 XDS decode: ") + member).c_str());
    check(xr.header.gamma == expect_gamma, (std::string("R5 XDS gamma header flag: ") + member).c_str());
    uint32_t mr = 0, mg = 0, mb = 0, ma = 0;
    for (size_t i = 0; i + 3 < xr.levels[0].rgba.size(); i += 4) {
      if (xr.levels[0].rgba[i + 3] > 128u) {
        mr = std::max<uint32_t>(mr, xr.levels[0].rgba[i]);
        mg = std::max<uint32_t>(mg, xr.levels[0].rgba[i + 1]);
        mb = std::max<uint32_t>(mb, xr.levels[0].rgba[i + 2]);
        ma = std::max<uint32_t>(ma, xr.levels[0].rgba[i + 3]);
      }
    }
    check(mr >= min_r && mg >= min_g && mb >= min_b && ma >= 200u,
          (std::string("R5 XDS non-zero bright RGB: ") + member).c_str());
  };
  check_xds("controller/x_button.xds", true, 150u, 180u, 220u);
  check_xds("controller/a_button.xds", true, 180u, 220u, 120u);
  check_xds("wristbands/blue.xds", true, 180u, 200u, 220u);
  check_xds("piclass/class_a.xds", true, 220u, 200u, 200u);
  check_xds("dirtmasks/hud/satnavarea.xds", false, 250u, 250u, 250u);
}

template <typename CheckFn>
inline void verify_r5_xds_and_cull_real_archive(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  const std::filesystem::path fh1_base = R"(C:\Users\neri\code\horizon1-recomp\.local\game\base)";
  std::error_code ec;
  if (!std::filesystem::is_regular_file(fh1_base / "media" / "ui" / "textures" / "Horizon.zip", ec)) return;

  shift::vfs::VirtualFileSystem vfs;
  auto dm = shift::vfs::DirectoryMount::open(fh1_base);
  if (!dm) return;
  vfs.mount(dm, shift::vfs::MountLayer::kBaseDisc);
  verify_r5_xds_real_archive(vfs, check);

  const std::filesystem::path bin_path =
      R"(C:\Users\neri\code\horizon1-recomp\.local\parity-work\p2_2_fh1_ui4_r2\sample_f1700_hud.bin)";
  if (!std::filesystem::is_regular_file(bin_path, ec)) return;
  std::ifstream ifs(bin_path, std::ios::binary);
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  std::vector<uint8_t> rec13, rec50;
  size_t off = 0u;
  uint32_t ri = 0u;
  while (off + 8u <= bytes.size()) {
    ShiftUi4CmdHeader h{};
    std::memcpy(&h, bytes.data() + off, sizeof(h));
    if (h.total_bytes < 8u || off + h.total_bytes > bytes.size()) break;
    if (ri == 13u) rec13.assign(bytes.data() + off, bytes.data() + off + h.total_bytes);
    if (ri == 50u) rec50.assign(bytes.data() + off, bytes.data() + off + h.total_bytes);
    off += h.total_bytes;
    ++ri;
  }
  if (rec50.size() < sizeof(ShiftUi4CmdDrawFfMesh)) return;

  carview::Ui4AssetCodecs codecs{};
  codecs.decode_xds = [](std::span<const uint8_t> raw, uint32_t& ow, uint32_t& oh, std::vector<uint8_t>& out) -> bool {
    fh1::XdsResult d = fh1::decode_xds(raw, false);
    if (d.levels.empty() || d.levels[0].rgba.empty()) return false;
    ow = d.levels[0].width;
    oh = d.levels[0].height;
    out = std::move(d.levels[0].rgba);
    return true;
  };
  codecs.is_xds_srgb = [](std::span<const uint8_t> raw) -> bool {
    fh1::XdsHeader h{};
    return fh1::parse_xds_header(raw, h, nullptr) && h.gamma;
  };
  exec.set_vfs(&vfs);
  exec.set_asset_codecs(codecs);

  uint32_t lit_mb = 0u, lit_nza = 0u;
  run_single_rec_oracle(exec, rec50, 5001u, lit_mb, lit_nza);
  check(lit_nza > 200u && lit_mb >= 170u,
        "R5 GPU: CW back-face cull + sRGB fetch restores bright blue X_Button.xds (not black back-face)");

  std::vector<uint8_t> rec50_nc = rec50;
  ShiftUi4CmdDrawFfMesh nc_hdr{};
  std::memcpy(&nc_hdr, rec50_nc.data(), sizeof(nc_hdr));
  nc_hdr.rs.cull_mode = 1u;
  std::memcpy(rec50_nc.data(), &nc_hdr, sizeof(nc_hdr));
  uint32_t nc_mb = 0u, nc_nza = 0u;
  run_single_rec_oracle(exec, rec50_nc, 5002u, nc_mb, nc_nza);
  check(nc_nza > 200u && nc_mb < 80u,
        "R5 NC: disabling back-face culling on 18v/48i Anark pane reproduces black back-face overwrite");

  if (rec13.size() >= sizeof(ShiftUi4CmdDrawFfMesh)) {
    std::vector<uint8_t> map256(256u * 256u * 4u, 0u);
    for (uint32_t y = 80u; y < 176u; ++y) {
      for (uint32_t x = 80u; x < 176u; ++x) {
        const size_t i = (size_t(y) * 256u + x) * 4u;
        map256[i] = 240u, map256[i + 1] = 240u, map256[i + 2] = 240u, map256[i + 3] = 255u;
      }
    }
    std::vector<uint8_t> map_canvas;
    place_map_in_canvas_rgba(map256, 256u, 0u, 0u, 1280u, 720u, map_canvas);
    VkImageView mv_ok = VK_NULL_HANDLE;
    check(exec.upload_external_rgba(772387776ull, 1280u, 720u, map_canvas, &mv_ok) && mv_ok,
          "R5: upload 256x256 map embedded in 1280x720 RTT");
    uint32_t map_mb = 0u, map_nza = 0u;
    run_single_rec_oracle(exec, rec13, 5003u, map_mb, map_nza);
    check(map_nza > 2000u && map_mb >= 200u,
          "R5 GPU: HUD cmd[13] uv_transform (0.2, 0.3556) + satnavarea.xds renders visible minimap pixels");

    VkImageView mv_nc = VK_NULL_HANDLE;
    check(exec.upload_external_rgba(772387776ull, 256u, 256u, map256, &mv_nc) && mv_nc,
          "R5 NC: upload unembedded 256x256 map");
    uint32_t map_nc_mb = 0u, map_nc_nza = 0u;
    run_single_rec_oracle(exec, rec13, 5004u, map_nc_mb, map_nc_nza);
    check(map_nc_nza < 200u, "R5 NC: unembedded 256x256 map misses HUD cmd[13] sub-viewport uv_transform");
    exec.unregister_external_texture(772387776ull);

    // R6: persistent kind=6 view eliminates Frame-1 cold-start unresolved texture when no CUSTOM_MAP precedes draw.
    VkImageView mv_pre = VK_NULL_HANDLE;
    check(exec.upload_external_rgba(0x52364D4150ull, 1280u, 720u, map_canvas, &mv_pre) && mv_pre,
          "R6: upload prewarm 1280x720 map under distinct stable_id");
    exec.set_persistent_custom_view(6u, mv_pre);
    uint32_t cold_mb = 0u, cold_nza = 0u;
    run_single_rec_oracle(exec, rec13, 5005u, cold_mb, cold_nza);
    check(exec.last_stats().unresolved_textures == 0u && cold_nza > 2000u && cold_mb >= 200u,
          "R6 GPU: persistent kind=6 view prevents Frame-1 cold-start L2 miss & renders minimap");
    exec.set_persistent_custom_view(6u, VK_NULL_HANDLE);
    uint32_t cold_nc_mb = 0u, cold_nc_nza = 0u;
    run_single_rec_oracle(exec, rec13, 5006u, cold_nc_mb, cold_nc_nza);
    check(exec.last_stats().unresolved_textures == 1u,
          "R6 NC: clearing persistent kind=6 view reproduces Frame-1 unresolved_textures==1");
    exec.unregister_external_texture(0x52364D4150ull);
  }

  // R6: D3D9 (-1/W, +1/H) -> Vulkan (0.5, 0.5) half-pixel compensation (+ negative control).
  const auto d3d_ortho =
      carview::ui4_build_ortho_projection(-640.0f, 640.0f, -360.0f, 360.0f, 0.0f, 1.0f, 0u, 1280u, 720u, 1280u, 720u);
  const auto vk_ortho = carview::ui4_apply_d3d9_half_pixel_to_vulkan(d3d_ortho.data(), 1280.0f, 720.0f);
  check(near_f(d3d_ortho[12], -1.0f / 1280.0f, 1e-6f) && near_f(d3d_ortho[13], 1.0f / 720.0f, 1e-6f),
        "R6 NC: raw D3D9 ortho carries (-1/1280, +1/720) half-pixel shift");
  check(near_f(vk_ortho[12], 0.0f, 1e-6f) && near_f(vk_ortho[13], 0.0f, 1e-6f),
        "R6: ui4_apply_d3d9_half_pixel_to_vulkan cancels (-1/W, +1/H) to exact (0, 0)");
}

inline void run_addr_mode_probe(carview::ShiftFixedFuncUiExecutor& exec, uint64_t tex_id, uint8_t addr_mode,
                                uint64_t fid, std::array<uint8_t, 4>& out_px) {
  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  set_id4(d.world);
  set_id4(d.view);
  set_id4(d.proj);
  d.material.diffuse[0] = d.material.diffuse[1] = d.material.diffuse[2] = d.material.diffuse[3] = 1.0f;
  d.material.ambient[3] = 1.0f, d.material.opacity = 1.0f, d.material.is_linear_input = 1u;
  d.rs.cull_mode = 1u, d.stage_count = 1u, d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u, d.vertex_stride = 32u;
  d.flags = SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES;

  ShiftUi4TexStageState st{};
  st.tex.kind = 7u;
  st.tex.stable_id = tex_id;
  set_id4(st.uv_transform);
  const auto cs = carview::ui4_color_stage_constants(4u);
  const auto as = carview::ui4_alpha_stage_constants(4u);
  std::memcpy(st.color_stage, cs.data(), 16u);
  std::memcpy(st.alpha_stage, as.data(), 16u);
  st.saturation = 1.0f;
  st.addr_u = addr_mode;
  st.addr_v = addr_mode;

  const float verts[6][8] = {
      {-1, -1, 0, 0, 0, 1, 1.25f, 0.5f}, {1, -1, 0, 0, 0, 1, 1.25f, 0.5f}, {1, 1, 0, 0, 0, 1, 1.25f, 0.5f},
      {-1, -1, 0, 0, 0, 1, 1.25f, 0.5f}, {1, 1, 0, 0, 0, 1, 1.25f, 0.5f},  {-1, 1, 0, 0, 0, 1, 1.25f, 0.5f},
  };
  std::vector<uint8_t> rec;
  append_bytes(rec, &d, sizeof(d));
  append_bytes(rec, &st, sizeof(st));
  const uint32_t plen = 0u;
  append_bytes(rec, &plen, 4u);
  append_bytes(rec, verts, sizeof(verts));
  pad4(rec);
  const uint32_t total = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &total, 4u);

  std::error_code ec;
  const auto dir = std::filesystem::temp_directory_path() / ("shift_r5_addr_" + std::to_string(fid));
  std::filesystem::remove_all(dir, ec);
  ShiftUi4FixedFuncCommandStream stream{SHIFT_UI4_STREAM_ABI_VERSION, uint32_t(fid), 16u, 16u, 0u, {}, 1u, rec.data(),
                                        uint32_t(rec.size())};
  std::string err;
  if (exec.dump_stream_oracle_frame(dir, fid, stream, false, false, &err)) {
    std::ifstream rf(dir / ("native_ui4_frame_" + std::to_string(fid) + ".rgba"), std::ios::binary);
    std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
    const size_t mid = (8u * 16u + 8u) * 4u;
    if (mid + 3 < img.size()) out_px = {img[mid], img[mid + 1], img[mid + 2], img[mid + 3]};
  }
  std::filesystem::remove_all(dir, ec);
}

template <typename CheckFn>
inline void verify_r5_x360_d3dtaddress_wrap_vs_clamp(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  const std::array<uint8_t, 8> tex_rb{255u, 0u, 0u, 255u, 0u, 0u, 255u, 255u};
  constexpr uint64_t kTexId = 0x523541444452ull;
  check(exec.register_raw_rgba_texture(kTexId, 2u, 1u, tex_rb), "R5 addr: register 2x1 red/blue texture");
  std::array<uint8_t, 4> px_wrap{}, px_clamp{};
  run_addr_mode_probe(exec, kTexId, 0u, 5010u, px_wrap);
  run_addr_mode_probe(exec, kTexId, 2u, 5011u, px_clamp);
  check(px_wrap[0] > 240u && px_wrap[2] < 15u, "R5 X360 D3DTADDRESS=0 (WRAP/REPEAT) wraps u=1.25 to RED");
  check(px_clamp[2] > 240u && px_clamp[0] < 15u, "R5 X360 D3DTADDRESS=2 (CLAMP_TO_EDGE) clamps u=1.25 to BLUE");

  // Wave P2-4: 4K (3840x2160) & ultrawide (3440x1440) viewport scaling + 512x288 RTT non-stretch (+ NC).
  const auto vp_4k = carview::ui4_scale_viewport_rect(0, 0, 1280, 720, 1280, 720, 3840, 2160, false);
  const auto vp_uw = carview::ui4_scale_viewport_rect(0, 0, 1280, 720, 1280, 720, 3440, 1440, false);
  const auto vp_rtt = carview::ui4_scale_viewport_rect(0, 0, 512, 288, 512, 288, 3840, 2160, true);
  check(near_f(vp_4k[0], 0.0f) && near_f(vp_4k[1], 0.0f) && near_f(vp_4k[2], 3840.0f) && near_f(vp_4k[3], 2160.0f),
        "P2-4: guest 1280x720 viewport scales 3.0x to full 3840x2160 4K target");
  check(near_f(vp_uw[0], 440.0f) && near_f(vp_uw[1], 0.0f) && near_f(vp_uw[2], 2560.0f) && near_f(vp_uw[3], 1440.0f),
        "P2-4: guest 1280x720 viewport centers aspect-preserving on 3440x1440 ultrawide");
  check(near_f(vp_rtt[0], 0.0f) && near_f(vp_rtt[2], 512.0f) && near_f(vp_rtt[3], 288.0f),
        "P2-4 NC: offscreen 512x288 DigitalGaugeTexture RTT is NOT stretched to 4K");
}

inline uint8_t run_p24_4k_quad(HeadlessVk& vk, carview::ShiftFixedFuncUiExecutor& exec, VkImage img, VkImageView view,
                               uint32_t vp_w, uint32_t vp_h, uint32_t canvas_w, uint32_t canvas_h, uint32_t target_w,
                               uint32_t target_h) {
  std::vector<uint8_t> buf;
  ShiftUi4CmdBeginPass bp{};
  bp.hdr = {SHIFT_UI4_CMD_BEGIN_PASS, sizeof(bp)};
  bp.clear_flags = SHIFT_UI4_CLEAR_COLOR;
  bp.clear_argb = 0xFF000000u;
  append_bytes(buf, &bp, sizeof(bp));

  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  set_id4(d.world);
  set_id4(d.view);
  set_id4(d.proj);
  d.material.emissive[1] = 1.0f;
  d.material.diffuse[1] = d.material.diffuse[3] = 1.0f;
  d.material.ambient[3] = d.material.opacity = 1.0f;
  d.material.is_linear_input = 1u;
  d.rs.cull_mode = 1u;
  d.rs.viewport[2] = float(vp_w);
  d.rs.viewport[3] = float(vp_h);
  d.rs.viewport[5] = 1.0f;
  d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u;
  d.vertex_stride = 32u;
  d.flags = SHIFT_UI4_FF_FLAG_OVERRIDE_PASS_MODES;
  const float verts[6][8] = {
      {-1, -1, 0, 0, 0, 1, 0, 0}, {1, -1, 0, 0, 0, 1, 1, 0}, {1, 1, 0, 0, 0, 1, 1, 1},
      {-1, -1, 0, 0, 0, 1, 0, 0}, {1, 1, 0, 0, 0, 1, 1, 1},  {-1, 1, 0, 0, 0, 1, 0, 1},
  };
  std::vector<uint8_t> rec;
  append_bytes(rec, &d, sizeof(d));
  append_bytes(rec, verts, sizeof(verts));
  pad4(rec);
  const uint32_t total = uint32_t(rec.size());
  std::memcpy(rec.data() + 4u, &total, 4u);
  append_bytes(buf, rec.data(), rec.size());

  ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, 1u, canvas_w, canvas_h, 1u, {}, 2u, buf.data(),
                                    uint32_t(buf.size())};
  VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cbai.commandPool = vk.pool;
  cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cbai.commandBufferCount = 1u;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  vkAllocateCommandBuffers(vk.dev, &cbai, &cmd);
  VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  vkBeginCommandBuffer(cmd, &cbi);
  VkImageLayout lay = VK_IMAGE_LAYOUT_UNDEFINED;
  VkPipelineStageFlags2 ps = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
  VkAccessFlags2 acc = VK_ACCESS_2_NONE;
  std::string err;
  exec.execute_stream(cmd, img, view, VK_FORMAT_R8G8B8A8_UNORM, lay, ps, acc, target_w, target_h, 2u, st, false, false,
                      &err);
  vkEndCommandBuffer(cmd);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1u;
  si.pCommandBuffers = &cmd;
  vkQueueSubmit(vk.queue, 1u, &si, VK_NULL_HANDLE);
  vkQueueWaitIdle(vk.queue);
  vkFreeCommandBuffers(vk.dev, vk.pool, 1u, &cmd);
  std::vector<uint8_t> px;
  if (exec.readback_target_rgba(img, lay, target_w, target_h, px, &err) &&
      px.size() == size_t(target_w) * target_h * 4u) {
    return px[(180u * target_w + 320u) * 4u + 1u];
  }
  return 0u;
}

template <typename CheckFn>
inline void verify_p24_4k_viewport_gpu_fill(HeadlessVk& vk, carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  // Render a guest 128x72-canvas full-screen quad with explicit rs.viewport={0,0,128,72} into a 3x (384x216) target
  // (exact 3.0x ratio of 3840x2160 / 1280x720) and verify bottom-right pixel (320, 180) is filled!
  constexpr uint32_t kCw = 128u, kCh = 72u, kTw = 384u, kTh = 216u;
  VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = VK_FORMAT_R8G8B8A8_UNORM;
  ici.extent = {kTw, kTh, 1u};
  ici.mipLevels = ici.arrayLayers = 1u;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  VmaAllocationCreateInfo aci{};
  aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
  VkImage img = VK_NULL_HANDLE;
  VmaAllocation alloc = nullptr;
  if (vmaCreateImage(vk.alloc, &ici, &aci, &img, &alloc, nullptr) != VK_SUCCESS) return;
  VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vci.image = img;
  vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vci.format = VK_FORMAT_R8G8B8A8_UNORM;
  vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
  VkImageView view = VK_NULL_HANDLE;
  vkCreateImageView(vk.dev, &vci, nullptr, &view);

  const uint8_t scaled_g = run_p24_4k_quad(vk, exec, img, view, kCw, kCh, kCw, kCh, kTw, kTh);
  const uint8_t unscaled_g = run_p24_4k_quad(vk, exec, img, view, kCw, kCh, kTw, kTh, kTw, kTh);
  check(scaled_g > 240u, "P2-4 GPU: 3x scaled 128x72->384x216 viewport fills bottom-right pixel (320,180)");
  check(unscaled_g < 10u, "P2-4 NC: unscaled canvas==target leaves bottom-right quadrant (320,180) empty");
  vkDestroyImageView(vk.dev, view, nullptr);
  vmaDestroyImage(vk.alloc, img, alloc);
}

}  // namespace ui4_test
