// Live Vulkan 1.3 GPU test + negative control for Ui4XdsAsyncDecoder / set_async_xds_decode.
// Proves async mode eliminates synchronous 25 ms .xds decode stalls on SUBMISSION_WORKER,
// avoids white-box flashes / unresolved_textures inflation while pending, and renders exact
// decoded pixels on the subsequent frame once drained in-band.
#pragma once

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "render/ui4_ff_exec_cache.h"
#include "render/ui4_ff_executor.h"
#include "render/ui4_ff_math.h"
#include "shift/vfs/vfs.h"

namespace ui4_test {

inline void build_ff_xds_stream(std::vector<uint8_t>& out, uint32_t& count, const std::string& vfs_path) {
  out.clear();
  ShiftUi4CmdDrawFfMesh d{};
  d.hdr.opcode = SHIFT_UI4_CMD_DRAW_FF_MESH;
  d.world[0] = d.world[5] = d.world[10] = d.world[15] = 1.0f;
  d.view[0] = d.view[5] = d.view[10] = d.view[15] = 1.0f;
  d.proj[0] = d.proj[5] = d.proj[10] = d.proj[15] = 1.0f;
  d.material.diffuse[0] = d.material.diffuse[1] = d.material.diffuse[2] = d.material.diffuse[3] = 1.0f;
  d.material.ambient[3] = 1.0f;
  d.material.opacity = 1.0f;
  d.material.is_linear_input = 1u;
  d.rs.cull_mode = 1u;
  d.rs.alpha_blend_enable = 1u;
  d.rs.src_blend = 6u;
  d.rs.dst_blend = 7u;
  d.rs.blend_op = 1u;
  d.stage_count = 1u;
  d.prim_type = SHIFT_UI4_PRIM_TRIANGLELIST;
  d.vertex_count = 6u;
  d.vertex_stride = 32u;
  ShiftUi4TexStageState st{};
  st.tex.kind = 1u;
  st.uv_transform[0] = st.uv_transform[5] = st.uv_transform[10] = st.uv_transform[15] = 1.0f;
  const auto cmod = carview::ui4_color_stage_constants(4u);
  const auto amod = carview::ui4_alpha_stage_constants(4u);
  std::memcpy(st.color_stage, cmod.data(), 16u);
  std::memcpy(st.alpha_stage, amod.data(), 16u);
  st.saturation = 1.0f;
  const uint32_t path_len = uint32_t(vfs_path.size());
  const float vtx[6][8] = {
      {-1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f}, {1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f},
      {1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},   {-1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f},
      {1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},   {-1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f},
  };
  auto push = [](std::vector<uint8_t>& b, const void* p, size_t n) {
    const auto* u = static_cast<const uint8_t*>(p);
    b.insert(b.end(), u, u + n);
  };
  std::vector<uint8_t> rec;
  push(rec, &d, sizeof(d));
  push(rec, &st, sizeof(st));
  push(rec, &path_len, sizeof(path_len));
  push(rec, vfs_path.data(), vfs_path.size());
  while ((rec.size() & 3u) != 0u) rec.push_back(0u);
  push(rec, vtx, sizeof(vtx));
  while ((rec.size() & 3u) != 0u) rec.push_back(0u);
  const uint32_t tb = uint32_t(rec.size());
  std::memcpy(rec.data() + offsetof(ShiftUi4CmdHeader, total_bytes), &tb, sizeof(tb));
  out = std::move(rec);
  count = 1u;
}

inline void read_center_ga(const std::filesystem::path& path, uint8_t& out_g, uint8_t& out_a) {
  std::ifstream rf(path, std::ios::binary);
  std::vector<uint8_t> img((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
  const size_t ctr = (size_t(360u) * 1280u + 640u) * 4u;
  if (ctr + 3u < img.size()) {
    out_g = img[ctr + 1u];
    out_a = img[ctr + 3u];
  }
}

template <typename CheckFn>
inline void verify_async_xds_decode_and_negative_control(carview::ShiftFixedFuncUiExecutor& exec, CheckFn&& check) {
  const auto tmp_root = std::filesystem::temp_directory_path() / "shift_ui4_async_xds_test_vfs";
  const auto out_dir = std::filesystem::temp_directory_path() / "shift_ui4_async_xds_out";
  std::error_code ec;
  std::filesystem::remove_all(tmp_root, ec);
  std::filesystem::remove_all(out_dir, ec);
  std::filesystem::create_directories(tmp_root / "media" / "ui" / "textures", ec);
  for (const char* name : {"slow_badge.xds", "sync_badge.xds"}) {
    std::ofstream f(tmp_root / "media" / "ui" / "textures" / name, std::ios::binary | std::ios::trunc);
    const uint8_t dummy[16] = {'X', 'D', 'S', '1', 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    f.write(reinterpret_cast<const char*>(dummy), sizeof(dummy));
  }
  shift::vfs::VirtualFileSystem vfs;
  auto dm = shift::vfs::DirectoryMount::open(tmp_root);
  check(dm != nullptr, "Wave4c: open temp DirectoryMount for async XDS test");
  if (!dm) return void(std::filesystem::remove_all(tmp_root, ec));
  vfs.mount(std::move(dm), shift::vfs::MountLayer::kBaseDisc, 0);

  carview::Ui4AssetCodecs slow_codecs{};
  slow_codecs.decode_xds = [](std::span<const uint8_t> raw, uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba) {
    if (raw.size() < 4u) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    w = h = 4u;
    rgba.resize(4u * 4u * 4u);
    for (size_t i = 0; i < rgba.size(); i += 4u) {
      rgba[i + 0u] = 20u, rgba[i + 1u] = 220u, rgba[i + 2u] = 40u, rgba[i + 3u] = 255u;
    }
    return true;
  };
  exec.set_vfs(&vfs);
  exec.set_asset_codecs(slow_codecs);
  exec.set_async_xds_decode(true);

  std::vector<uint8_t> bytes;
  uint32_t count = 0u;
  build_ff_xds_stream(bytes, count, "slow_badge.xds");
  ShiftUi4FixedFuncCommandStream st{SHIFT_UI4_STREAM_ABI_VERSION, 9301u, 1280u, 720u, 0u, {}, count, bytes.data(),
                                    uint32_t(bytes.size())};
  std::string err;
  const bool ok0 = exec.dump_stream_oracle_frame(out_dir, 9301u, st, false, false, &err);
  const float prep0 = exec.last_stats().prep_ms;
  const uint32_t unres0 = exec.last_stats().unresolved_textures;
  uint8_t f0_g = 255u, f0_a = 255u;
  if (ok0) read_center_ga(out_dir / "native_ui4_frame_9301.rgba", f0_g, f0_a);
  check(ok0 && prep0 < 10.0f && unres0 == 0u && f0_g == 0u && f0_a == 0u &&
            carview::ui4_ff_exec_cache::async_xds_enqueued_count(&exec) >= 1u,
        "Wave4c: async XDS decode avoids 25 ms prep stall and draws transparent placeholder without white flash");

  for (int i = 0; i < 40 && carview::ui4_ff_exec_cache::is_async_xds_pending(&exec, "slow_badge.xds"); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  st.frame_index = 9302u;
  const bool ok1 = exec.dump_stream_oracle_frame(out_dir, 9302u, st, false, false, &err);
  const float prep1 = exec.last_stats().prep_ms;
  uint8_t f1_g = 0u, f1_a = 0u;
  if (ok1) read_center_ga(out_dir / "native_ui4_frame_9302.rgba", f1_g, f1_a);
  check(ok1 && prep1 < 10.0f && f1_g >= 200u && f1_a == 255u &&
            carview::ui4_ff_exec_cache::async_xds_drained_count(&exec) >= 1u,
        "Wave4c: async XDS drains in-band on next frame (<10 ms) and renders exact decoded green texture");

  // Negative control: synchronous XDS decode blocks >=20 ms on prep_ms and renders on Frame 0.
  exec.set_async_xds_decode(false);
  build_ff_xds_stream(bytes, count, "sync_badge.xds");
  ShiftUi4FixedFuncCommandStream st_nc{SHIFT_UI4_STREAM_ABI_VERSION, 9303u, 1280u, 720u, 0u, {}, count, bytes.data(),
                                       uint32_t(bytes.size())};
  const bool ok_nc = exec.dump_stream_oracle_frame(out_dir, 9303u, st_nc, false, false, &err);
  const float prep_nc = exec.last_stats().prep_ms;
  uint8_t nc_g = 0u, nc_a = 0u;
  if (ok_nc) read_center_ga(out_dir / "native_ui4_frame_9303.rgba", nc_g, nc_a);
  check(ok_nc && prep_nc >= 20.0f && nc_g >= 200u && nc_a == 255u,
        "NC-Wave4c: synchronous XDS decode blocks >=20 ms on prep_ms and renders immediately on Frame 0");

  exec.set_vfs(nullptr);
  exec.set_asset_codecs({});
  std::filesystem::remove_all(out_dir, ec);
  std::filesystem::remove_all(tmp_root, ec);
}

}  // namespace ui4_test
