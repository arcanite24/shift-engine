// Regression + structural contract tests (with negative controls) for preventing
// steady-driving 50-250 ms cross-queue WDDM fence-wait stalls on same-family Vulkan queues:
//   1. AsyncCarStreamer serializes GPU guest uploads via upload_mu_ while keeping CPU
//      .carbin baking parallel across worker threads.
//   2. Renderer::submit_once releases ScopedQueueLock before vkWaitForFences so the queue
//      mutex is never held while waiting on the GPU.
//   3. world_upload_scheduler::use_async_world_transfer defaults to false (single q=0 FIFO).
//   4. Negative controls verify defective versions are caught and named.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

std::string read_repo_text(const char* rel_path) {
  const std::string full = std::string(SHIFT_SOURCE_DIR) + "/" + rel_path;
  std::ifstream in(full, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

struct AuditResult {
  bool ok = true;
  std::string offending;
};

AuditResult audit_car_streamer_upload_serialization(const std::string& src) {
  if (src.find("std::mutex upload_mu_;") == std::string::npos) {
    return {false, "missing_upload_mu"};
  }
  const size_t lock_pos = src.find("std::lock_guard<std::mutex> ulk(upload_mu_);");
  const size_t bake_pos = src.find("build_car_bake_from_vfs(");
  const size_t upload_pos = src.find("gs->upload(uerr)");
  if (lock_pos == std::string::npos || bake_pos == std::string::npos || upload_pos == std::string::npos) {
    return {false, "missing_car_streamer_upload_guard"};
  }
  if (!(bake_pos < lock_pos && lock_pos < upload_pos)) {
    return {false, "upload_mu_must_guard_upload_not_cpu_bake"};
  }
  return {true, ""};
}

AuditResult audit_submit_once_lock_scope(const std::string& src) {
  const size_t fn = src.find("bool Renderer::submit_once(");
  if (fn == std::string::npos) return {false, "missing_submit_once"};
  const size_t lock_pos = src.find("ScopedQueueLock lock(", fn);
  const size_t submit_pos = src.find("vkQueueSubmit(target_queue,", fn);
  const size_t wait_pos = src.find("vkWaitForFences(device_,", fn);
  if (lock_pos == std::string::npos || submit_pos == std::string::npos || wait_pos == std::string::npos) {
    return {false, "missing_submit_once_sync_calls"};
  }
  const size_t close_brace = src.find('}', submit_pos);
  if (close_brace == std::string::npos ||
      !(lock_pos < submit_pos && submit_pos < close_brace && close_brace < wait_pos)) {
    return {false, "queue_lock_held_across_vkWaitForFences"};
  }
  return {true, ""};
}

AuditResult audit_world_transfer_policy(const std::string& src) {
  const size_t fn = src.find("use_async_world_transfer(");
  if (fn == std::string::npos) return {false, "missing_use_async_world_transfer"};
  const size_t end = src.find('}', fn);
  const std::string body = (end != std::string::npos) ? src.substr(fn, end - fn) : src.substr(fn, 256u);
  if (body.find("return e[0] != '0';") == std::string::npos || body.find("return true;") == std::string::npos) {
    return {false, "async_world_transfer_not_default_on_with_zero_override"};
  }
  if (src.find("2ull << 20") == std::string::npos || src.find("return 96u;") == std::string::npos) {
    return {false, "upload_slice_budget_not_tightened"};
  }
  const size_t bf = src.find("inline void arena_war_barrier(");
  const size_t be = (bf != std::string::npos) ? src.find("template <typename DrawList", bf) : 0u;
  if (bf == std::string::npos || be == std::string::npos ||
      src.substr(bf, be - bf).find("VK_WHOLE_SIZE") != std::string::npos) {
    return {false, "arena_war_barrier_not_bounded"};
  }
  return {true, ""};
}

AuditResult audit_kind4_hash_merge_and_fast_path(const std::string& src) {
  const size_t merge_fn = src.find("merge_kind4_entries(");
  if (merge_fn == std::string::npos) return {false, "missing_merge_kind4_entries"};
  const size_t merge_end = src.find("void allow_world_kind4_pgeo_scan(", merge_fn);
  const std::string merge_body =
      (merge_end != std::string::npos) ? src.substr(merge_fn, merge_end - merge_fn) : src.substr(merge_fn);
  if (merge_body.find("std::unordered_map<std::string, size_t> existing_by_name;") == std::string::npos) {
    return {false, "merge_kind4_entries_not_hash_indexed"};
  }
  if (merge_body.find("iequals_ascii(ex.name") != std::string::npos) {
    return {false, "merge_kind4_entries_quadratic_scan"};
  }
  const size_t load_fn = src.find("size_t load_world_kind4_pgeos(");
  if (load_fn == std::string::npos) return {false, "missing_load_world_kind4_pgeos"};
  const size_t cache_pos = src.find("t_done_world_dir == world_dir", load_fn);
  const size_t exists_pos = src.find("std::filesystem::exists(bin_zip", load_fn);
  if (cache_pos == std::string::npos || exists_pos == std::string::npos || !(cache_pos < exists_pos)) {
    return {false, "load_world_kind4_missing_fast_path_before_exists"};
  }
  return {true, ""};
}

AuditResult audit_hud_init_prewarms_scene_textures(const std::string& src) {
  const size_t fn = src.find("bool RetailHudAssetHost::init(");
  if (fn == std::string::npos) return {false, "missing_retail_hud_init"};
  const size_t end = src.find("carview::SceneScreen* RetailHudAssetHost::acquire_hud_screen(", fn);
  const std::string body = (end != std::string::npos) ? src.substr(fn, end - fn) : src.substr(fn);
  if (body.find("UiObjectKind::kTexture") == std::string::npos ||
      body.find("carview::ui_texture(obj.path") == std::string::npos ||
      body.find("sd.texture_key_of(i)") == std::string::npos ||
      body.find("\"CONTROLLER/X_BUTTON\"") == std::string::npos) {
    return {false, "retail_hud_init_missing_scene_texture_prewarm"};
  }
  return {true, ""};
}

AuditResult audit_ui4_vk_submit_lock_scope(const std::string& ui4_src, const std::string& ui_src) {
  const size_t fn = ui4_src.find("bool Ui4VkRenderer::upload_image_immediate(");
  if (fn == std::string::npos) return {false, "missing_ui4_upload_image_immediate"};
  const size_t lock_pos = ui4_src.find("ScopedQueueLock qlock(", fn);
  const size_t submit_pos = ui4_src.find("vkQueueSubmit(queue_,", fn);
  const size_t wait_pos = ui4_src.find("vkWaitForFences(device_,", fn);
  if (lock_pos == std::string::npos || submit_pos == std::string::npos || wait_pos == std::string::npos) {
    return {false, "ui4_vk_missing_scoped_queue_lock"};
  }
  const size_t close_brace = ui4_src.find('}', submit_pos);
  if (close_brace == std::string::npos ||
      !(lock_pos < submit_pos && submit_pos < close_brace && close_brace < wait_pos)) {
    return {false, "ui4_vk_queue_lock_held_across_vkWaitForFences"};
  }
  size_t init_calls = 0;
  size_t pos = 0;
  while ((pos = ui_src.find("b.vk_ui4->init(", pos)) != std::string::npos) {
    const size_t semi = ui_src.find(';', pos);
    const std::string call = (semi != std::string::npos) ? ui_src.substr(pos, semi - pos) : ui_src.substr(pos, 160u);
    if (call.find("&queue_mutex_") == std::string::npos || call.find("this") == std::string::npos) {
      return {false, "renderer_ui_missing_queue_mutex_arg"};
    }
    ++init_calls;
    pos += 15u;
  }
  if (init_calls < 2u) return {false, "renderer_ui_missing_vk_ui4_init_calls"};
  return {true, ""};
}

}  // namespace

int main() {
  const std::string streamer = read_repo_text("libs/forzatech_render/src/forzatech_car_streamer.h");
  const std::string resources = read_repo_text("apps/carview/renderer_resources.cpp");
  const std::string scheduler = read_repo_text("apps/carview/render/world_upload_scheduler.h");
  const std::string pgeo_anim = read_repo_text("libs/world/src/pgeo_anim_parser.cpp");
  const std::string hud_retail = read_repo_text("libs/forzatech_render/src/forzatech_hud_retail.cpp");
  const std::string ui4_vk = read_repo_text("apps/carview/render/ui4_vk_renderer.cpp");
  const std::string renderer_ui = read_repo_text("apps/carview/renderer_ui.cpp");

  check(!streamer.empty(), "read forzatech_car_streamer.h");
  check(!resources.empty(), "read renderer_resources.cpp");
  check(!scheduler.empty(), "read world_upload_scheduler.h");
  check(!pgeo_anim.empty(), "read pgeo_anim_parser.cpp");
  check(!hud_retail.empty(), "read forzatech_hud_retail.cpp");
  check(!ui4_vk.empty(), "read ui4_vk_renderer.cpp");
  check(!renderer_ui.empty(), "read renderer_ui.cpp");

  {
    const auto r = audit_car_streamer_upload_serialization(streamer);
    check(r.ok, "car streamer upload serialization contract passed");
    // Negative control: remove upload_mu_ guard and confirm defect is caught and named.
    std::string broken = streamer;
    const size_t p = broken.find("std::lock_guard<std::mutex> ulk(upload_mu_);");
    if (p != std::string::npos) broken.replace(p, 44u, "");
    const auto nr = audit_car_streamer_upload_serialization(broken);
    check(!nr.ok && nr.offending == "missing_car_streamer_upload_guard",
          "negative control caught unserialized car streamer upload");
  }
  {
    const auto r = audit_submit_once_lock_scope(resources);
    check(r.ok, "submit_once releases ScopedQueueLock before vkWaitForFences");
    // Negative control: move closing brace past vkWaitForFences.
    std::string broken = resources;
    const size_t fn = broken.find("bool Renderer::submit_once(");
    const size_t sp = broken.find("vkQueueSubmit(target_queue,", fn);
    const size_t cb = broken.find('}', sp);
    if (cb != std::string::npos) broken[cb] = ' ';
    const auto nr = audit_submit_once_lock_scope(broken);
    check(!nr.ok && nr.offending == "queue_lock_held_across_vkWaitForFences",
          "negative control caught ScopedQueueLock held across vkWaitForFences");
  }
  {
    const auto r = audit_world_transfer_policy(scheduler);
    check(r.ok, "world_upload_scheduler enables async transfer by default with =0 override and bounded barrier");
    // Negative control: reverting to opt-in =1 or VK_WHOLE_SIZE must fail.
    std::string broken = scheduler;
    const size_t op = broken.find("return e[0] != '0';");
    if (op != std::string::npos) broken.replace(op, 19u, "return e[0] == '1';");
    const auto nr = audit_world_transfer_policy(broken);
    check(!nr.ok && nr.offending == "async_world_transfer_not_default_on_with_zero_override",
          "negative control caught opt-in async world transfer");
    std::string broken2 = scheduler;
    const size_t bf = broken2.find("inline void arena_war_barrier(");
    const size_t hi = broken2.find("hi - lo", bf);
    if (hi != std::string::npos) broken2.replace(hi, 7u, "VK_WHOLE_SIZE");
    const auto nr2 = audit_world_transfer_policy(broken2);
    check(!nr2.ok && nr2.offending == "arena_war_barrier_not_bounded",
          "negative control caught VK_WHOLE_SIZE arena_war_barrier");
  }
  {
    const auto r = audit_kind4_hash_merge_and_fast_path(pgeo_anim);
    check(r.ok, "kind4 pgeo merge is hash-indexed and fast-paths before exists()");
    std::string broken = pgeo_anim;
    const size_t p = broken.find("std::unordered_map<std::string, size_t> existing_by_name;");
    if (p != std::string::npos) broken.replace(p, 57u, "");
    const auto nr = audit_kind4_hash_merge_and_fast_path(broken);
    check(!nr.ok && nr.offending == "merge_kind4_entries_not_hash_indexed",
          "negative control caught non-hash-indexed kind4 merge");
    std::string broken2 = pgeo_anim;
    const size_t p2 = broken2.find("t_done_world_dir == world_dir");
    if (p2 != std::string::npos) broken2.replace(p2, 29u, "false");
    const auto nr2 = audit_kind4_hash_merge_and_fast_path(broken2);
    check(!nr2.ok && nr2.offending == "load_world_kind4_missing_fast_path_before_exists",
          "negative control caught missing kind4 fast path before exists()");
  }
  {
    const auto r = audit_hud_init_prewarms_scene_textures(hud_retail);
    check(r.ok, "RetailHudAssetHost::init prewarms 947_HUD kTexture assets");
    std::string broken = hud_retail;
    const size_t p = broken.find("UiObjectKind::kTexture");
    if (p != std::string::npos) broken.replace(p, 22u, "UiObjectKind::kGroup");
    const auto nr = audit_hud_init_prewarms_scene_textures(broken);
    check(!nr.ok && nr.offending == "retail_hud_init_missing_scene_texture_prewarm",
          "negative control caught missing 947_HUD texture prewarm");
  }
  {
    const auto r = audit_ui4_vk_submit_lock_scope(ui4_vk, renderer_ui);
    check(r.ok, "Ui4VkRenderer wraps vkQueueSubmit with ScopedQueueLock and releases before vkWaitForFences");
    std::string broken = ui4_vk;
    const size_t p = broken.find("ScopedQueueLock qlock(");
    if (p != std::string::npos) broken.replace(p, 22u, "");
    const auto nr = audit_ui4_vk_submit_lock_scope(broken, renderer_ui);
    check(!nr.ok && nr.offending == "ui4_vk_missing_scoped_queue_lock",
          "negative control caught unguarded Ui4VkRenderer vkQueueSubmit");
    std::string broken2 = ui4_vk;
    const size_t fn = broken2.find("bool Ui4VkRenderer::upload_image_immediate(");
    const size_t sp = broken2.find("vkQueueSubmit(queue_,", fn);
    const size_t cb = broken2.find('}', sp);
    if (cb != std::string::npos) broken2[cb] = ' ';
    const auto nr2 = audit_ui4_vk_submit_lock_scope(broken2, renderer_ui);
    check(!nr2.ok && nr2.offending == "ui4_vk_queue_lock_held_across_vkWaitForFences",
          "negative control caught Ui4VkRenderer lock held across vkWaitForFences");
    std::string broken3 = renderer_ui;
    const size_t arg = broken3.find("&queue_mutex_");
    if (arg != std::string::npos) broken3.replace(arg, 13u, "nullptr");
    const auto nr3 = audit_ui4_vk_submit_lock_scope(ui4_vk, broken3);
    check(!nr3.ok && nr3.offending == "renderer_ui_missing_queue_mutex_arg",
          "negative control caught renderer_ui missing &queue_mutex_");
  }

  if (g_fail == 0) {
    std::printf("PASS: car_streamer_upload_policy_tests (all contracts + negative controls)\n");
  }
  return g_fail == 0 ? 0 : 1;
}
