// Structural performance & zero-stall ownership tests for Main Horizon Festival Hub:
//  1. Zero per-tick WorldAnimResult heap alloc/free (persistent member anim_result_scratch_).
//  2. Staged HOST_CACHED ring + DEVICE_LOCAL VB for external spectators (zero WC BAR double-copy).
//  3. Zero-copy span forwarding for skidmark vertices (SceneHost -> Showroom).
// Includes mandatory negative controls proving injected regressions fail loudly.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "shift/core/io_utils.h"

namespace {

struct AuditResult {
  bool ok = true;
  std::string reason;
};

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    std::exit(1);
  }
}

std::string read_text(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

AuditResult audit_world_anim_scratch_reuse(const std::string& wl_h, const std::string& wl_cpp) {
  if (wl_h.find("WorldAnimResult anim_result_scratch_") == std::string::npos) {
    return {false, "world_life_missing_persistent_anim_result_scratch"};
  }
  const size_t fn = wl_cpp.find("void ForzaTechWorldLife::push_world_anim(");
  const size_t end = (fn != std::string::npos) ? wl_cpp.find("void ForzaTechWorldLife::update_and_push(", fn) : 0u;
  if (fn == std::string::npos || end == std::string::npos) return {false, "push_world_anim_missing"};
  const std::string body = wl_cpp.substr(fn, end - fn);
  if (body.find("WorldAnimResult done") != std::string::npos) {
    return {false, "push_world_anim_allocates_stack_WorldAnimResult"};
  }
  if (body.find("anim_worker_.try_take_result(anim_result_scratch_)") == std::string::npos) {
    return {false, "push_world_anim_not_reusing_anim_result_scratch"};
  }
  return {true, ""};
}

AuditResult audit_spectator_staged_device_vb(const std::string& buf_h, const std::string& hooks_cpp,
                                             const std::string& upload_cpp, const std::string& vfx_cpp,
                                             const std::string& shadows_cpp) {
  if (buf_h.empty()) return {false, "spectator_gpu_buffer_header_missing"};
  if (buf_h.find("VMA_MEMORY_USAGE_AUTO_PREFER_HOST") == std::string::npos ||
      buf_h.find("VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT") == std::string::npos) {
    return {false, "spectator_staging_not_host_cached"};
  }
  if (buf_h.find("VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE") == std::string::npos ||
      buf_h.find("VK_BUFFER_USAGE_TRANSFER_DST_BIT") == std::string::npos) {
    return {false, "spectator_vb_not_device_local"};
  }
  if (buf_h.find("vkCmdCopyBuffer(") == std::string::npos ||
      buf_h.find("vkCmdPipelineBarrier2(") == std::string::npos) {
    return {false, "spectator_missing_dma_copy_and_barrier"};
  }
  if (hooks_cpp.find("spectator_gpu_buffer::acquire_write_ptr(") == std::string::npos ||
      hooks_cpp.find("spectator_gpu_buffer::commit(") == std::string::npos) {
    return {false, "pack_spectator_buffer_not_direct_staging"};
  }
  if (upload_cpp.find("spectator_gpu_buffer::flush_copy(this, cmd)") == std::string::npos) {
    return {false, "hooks_before_missing_spectator_flush_copy"};
  }
  if (vfx_cpp.find("spectator_gpu_buffer::device_buffer(this)") == std::string::npos ||
      shadows_cpp.find("spectator_gpu_buffer::device_buffer(this)") == std::string::npos) {
    return {false, "spectator_draw_not_binding_device_vb"};
  }
  return {true, ""};
}

AuditResult audit_skidmark_zero_copy_span(const std::string& host_cpp, const std::string& vfx_cpp) {
  const size_t fn = host_cpp.find("void SceneHost::set_skidmarks(");
  const size_t end = (fn != std::string::npos) ? host_cpp.find("void SceneHost::set_particles(", fn) : 0u;
  if (fn == std::string::npos || end == std::string::npos) return {false, "scene_host_set_skidmarks_missing"};
  const std::string body = host_cpp.substr(fn, end - fn);
  if (body.find("skid_asphalt_scratch_.assign") != std::string::npos ||
      body.find("skid_rut_scratch_.assign") != std::string::npos) {
    return {false, "scene_host_set_skidmarks_redundant_vector_copy"};
  }
  if (vfx_cpp.find("void Showroom::set_skidmarks(std::span<const world::SkidVertex>") == std::string::npos) {
    return {false, "showroom_set_skidmarks_not_taking_span"};
  }
  return {true, ""};
}

}  // namespace

int main() {
  const std::filesystem::path root(SHIFT_SOURCE_DIR);
  const std::string wl_h = read_text(root / "libs/forzatech_render/src/forzatech_world_life.h");
  const std::string wl_cpp = read_text(root / "libs/forzatech_render/src/forzatech_world_life.cpp");
  const std::string buf_h = read_text(root / "apps/carview/render/spectator_gpu_buffer.h");
  const std::string hooks_cpp = read_text(root / "apps/carview/render/showroom_multi_title_hooks.cpp");
  const std::string upload_cpp = read_text(root / "apps/carview/showroom_upload.cpp");
  const std::string vfx_cpp = read_text(root / "apps/carview/showroom_vfx.cpp");
  const std::string shadows_cpp = read_text(root / "apps/carview/showroom_shadows.cpp");
  const std::string host_cpp = read_text(root / "apps/carview/render/scene_host.cpp");

  const auto r1 = audit_world_anim_scratch_reuse(wl_h, wl_cpp);
  if (!r1.ok) {
    std::fprintf(stderr, "FAIL: %s\n", r1.reason.c_str());
    return 1;
  }
  const auto r2 = audit_spectator_staged_device_vb(buf_h, hooks_cpp, upload_cpp, vfx_cpp, shadows_cpp);
  if (!r2.ok) {
    std::fprintf(stderr, "FAIL: %s\n", r2.reason.c_str());
    return 1;
  }
  const auto r3 = audit_skidmark_zero_copy_span(host_cpp, vfx_cpp);
  if (!r3.ok) {
    std::fprintf(stderr, "FAIL: %s\n", r3.reason.c_str());
    return 1;
  }

  // Mandatory negative controls: each injected defect MUST fail with its exact diagnostic.
  {
    std::string bad_wl = wl_cpp;
    const size_t p = bad_wl.find("anim_worker_.try_take_result(anim_result_scratch_)");
    check(p != std::string::npos, "neg_ctrl_setup_wl");
    bad_wl.replace(p, 50, "WorldAnimResult done{}; anim_worker_.try_take_result(done)");
    const auto neg = audit_world_anim_scratch_reuse(wl_h, bad_wl);
    check(!neg.ok && neg.reason == "push_world_anim_allocates_stack_WorldAnimResult",
          "neg_ctrl_stack_world_anim_result");
  }
  {
    std::string bad_buf = buf_h;
    const size_t p = bad_buf.find("vkCmdCopyBuffer(");
    check(p != std::string::npos, "neg_ctrl_setup_buf");
    bad_buf.replace(p, 16, "/*removed*/(");
    const auto neg = audit_spectator_staged_device_vb(bad_buf, hooks_cpp, upload_cpp, vfx_cpp, shadows_cpp);
    check(!neg.ok && neg.reason == "spectator_missing_dma_copy_and_barrier", "neg_ctrl_missing_dma_copy");
  }
  {
    std::string bad_host = host_cpp;
    const size_t p = bad_host.find("void SceneHost::set_skidmarks(");
    check(p != std::string::npos, "neg_ctrl_setup_host");
    bad_host.insert(p + 120u, "\n  skid_asphalt_scratch_.assign(asphalt_skids.begin(), asphalt_skids.end());\n");
    const auto neg = audit_skidmark_zero_copy_span(bad_host, vfx_cpp);
    check(!neg.ok && neg.reason == "scene_host_set_skidmarks_redundant_vector_copy", "neg_ctrl_skid_copy");
  }

  std::printf("festival_hub_perf_tests: PASS\n");
  return 0;
}
