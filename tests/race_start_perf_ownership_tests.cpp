// Slice D structural & behavioral tests + negative controls for:
//   - fast prime_spawn radius honoring (no 920 m / 16 km clamp on 180 m spawn prime)
//   - non-blocking inline world cubemap upload (no submit_once stall during StreamPoll)
//   - WorldLife 7-car race start CPU budget (O(1) pgeo lookup, 60 Hz crowd throttle, all-category pgeo prewarm,
//     zero per-frame particle map heap alloc)
//   - VkRecord 7-car race start CPU budget (desktop player shadow_body_count_ fast path, contact shadow frustum/dist
//     culling, cached per-frame instance batches without per-group fade_alphas heap allocs, cubemap car cap)
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "forzatech_pgeo_reconcile.h"
#include "shift/forzatech_render_api.h"
#include "world/world_anim.h"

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

AuditResult audit_prime_spawn_radius(const std::string& wb_src) {
  const size_t fn = wb_src.find("OpenWorldBackend::stream_visual_batches_into");
  if (fn == std::string::npos) return {false, "stream_visual_batches_into_missing"};
  const size_t end = wb_src.find("auto load_rmb =", fn);
  const std::string head = (end != std::string::npos) ? wb_src.substr(fn, end - fn) : wb_src.substr(fn, 1200u);
  if (head.find("radius_m < 420.0") == std::string::npos) {
    return {false, "prime_prop_rad_ignores_small_radius"};
  }
  return {true, ""};
}

AuditResult audit_cubemap_inline_upload(const std::string& mat_src, const std::string& gpu_src,
                                        const std::string& stream_src) {
  const size_t bg = gpu_src.find("Showroom::begin_world_texture");
  if (bg == std::string::npos) return {false, "begin_world_texture_missing"};
  const std::string bg_head = gpu_src.substr(bg, 400u);
  if (bg_head.find("upload_world_cubemap_if_needed(t, cmd)") == std::string::npos) {
    return {false, "stream_poll_sync_cubemap_submit_once"};
  }
  if (mat_src.find("record_cubemap_upload(") == std::string::npos) {
    return {false, "stream_poll_sync_cubemap_submit_once"};
  }
  const size_t bw = stream_src.find("Showroom::begin_world(");
  if (bw == std::string::npos) return {false, "begin_world_missing"};
  const std::string bw_head = stream_src.substr(bw, 900u);
  if (bw_head.find("queue_deferred_world_texture") == std::string::npos) {
    return {false, "begin_world_sync_cubemap_apart"};
  }
  return {true, ""};
}

AuditResult audit_world_life_contracts(const std::string& wl_src, const std::string& worker_src,
                                       const std::string& part_src, const std::string& pgeo_src) {
  const size_t spec_pos = wl_src.find("kSpecRebuildInterval");
  if (spec_pos == std::string::npos) return {false, "world_life_spec_interval_missing"};
  const std::string spec_snip = wl_src.substr(spec_pos, 180u);
  if (spec_snip.find("kSpecRebuildInterval = 0.0f") != std::string::npos) {
    return {false, "world_life_144hz_crowd_rebuild"};
  }
  const size_t pw = worker_src.find("void prewarm_pgeo_textures(");
  if (pw == std::string::npos) return {false, "prewarm_pgeo_textures_missing"};
  const std::string pw_body = worker_src.substr(pw, 600u);
  if (pw_body.find("obj.category != world::AnimatedPgeoCategory::kBalloon") != std::string::npos) {
    return {false, "world_life_pgeo_prewarm_skips_race_props"};
  }
  const size_t rp = part_src.find("void reconcile_guest_particles(");
  if (rp == std::string::npos) return {false, "reconcile_guest_particles_missing"};
  const std::string rp_body = part_src.substr(rp);
  if (rp_body.find("thread_local std::unordered_map<std::string, uint16_t> tex_slots") == std::string::npos) {
    return {false, "world_life_per_frame_particle_map_alloc"};
  }
  if (pgeo_src.find("thread_local") == std::string::npos) {
    return {false, "world_life_linear_pgeo_lookup_every_frame"};
  }
  return {true, ""};
}

AuditResult audit_vk_record_contracts(const std::string& shadows_src, const std::string& draw_src,
                                      const std::string& env_src) {
  const size_t rsc = shadows_src.find("Showroom::record_shadow_car(");
  if (rsc == std::string::npos) return {false, "record_shadow_car_missing"};
  const size_t rsc_end = shadows_src.find("bool Showroom::render_mask(", rsc);
  const std::string rsc_body =
      (rsc_end != std::string::npos) ? shadows_src.substr(rsc, rsc_end - rsc) : shadows_src.substr(rsc);
  if (rsc_body.find("#ifdef __ANDROID__\n  const auto& shadow_src") != std::string::npos) {
    return {false, "vk_record_player_shadow_unbatched_desktop"};
  }
  const size_t rcs = draw_src.find("Showroom::record_contact_shadows(");
  if (rcs == std::string::npos) return {false, "record_contact_shadows_missing"};
  const size_t rcs_end = draw_src.find("Showroom::record_z_prepass(", rcs);
  const std::string rcs_body =
      (rcs_end != std::string::npos) ? draw_src.substr(rcs, rcs_end - rcs) : draw_src.substr(rcs);
  if (rcs_body.find("85.0f * 85.0f") == std::string::npos) {
    return {false, "vk_record_contact_shadow_unbounded_bvh_raycast"};
  }
  const size_t rai = draw_src.find("Showroom::record_all_instances(");
  if (rai == std::string::npos) return {false, "record_all_instances_missing"};
  const size_t rai_end = draw_src.find("Showroom::record_instance(", rai);
  const std::string rai_body =
      (rai_end != std::string::npos) ? draw_src.substr(rai, rai_end - rai) : draw_src.substr(rai);
  if (rai_body.find("std::vector<float> fade_alphas;") != std::string::npos) {
    return {false, "vk_record_instances_heap_fade_alphas_per_pass"};
  }
  if (rai_body.find("cached_world_frame") == std::string::npos) {
    return {false, "vk_record_instances_rebuilds_batches_3x_per_frame"};
  }
  const size_t env_mc = env_src.find("const size_t max_cars =");
  if (env_mc == std::string::npos) return {false, "env_max_cars_missing"};
  const std::string env_snip = env_src.substr(env_mc, 260u);
  if (env_snip.find("low_memory_mode_ ? 2u : 4u") != std::string::npos) {
    return {false, "vk_record_env_cubemap_4_cars"};
  }
  return {true, ""};
}

void test_prime_spawn_radius_contract() {
  const std::string wb = read_repo_text("libs/world/src/world_backend.cpp");
  const auto r = audit_prime_spawn_radius(wb);
  check(r.ok, ("D1 prime_spawn radius contract failed: " + r.offending).c_str());

  const auto neg = audit_prime_spawn_radius(
      "bool OpenWorldBackend::stream_visual_batches_into() {\n"
      "  const double prop_rad = std::min(std::max(radius_m, 920.0), 1400.0);\n"
      "  auto load_rmb = ...;\n}");
  check(!neg.ok && neg.offending == "prime_prop_rad_ignores_small_radius",
        "negative control: clamping 180m prime to 920m must fail naming prime_prop_rad_ignores_small_radius");
}

void test_cubemap_inline_upload_contract() {
  const std::string mat = read_repo_text("apps/carview/render/showroom_world_materials.cpp");
  const std::string gpu = read_repo_text("apps/carview/showroom_world_gpu.cpp");
  const std::string stream = read_repo_text("apps/carview/showroom_world_stream.cpp");
  const auto r = audit_cubemap_inline_upload(mat, gpu, stream);
  check(r.ok, ("D2 inline cubemap upload contract failed: " + r.offending).c_str());

  const auto neg = audit_cubemap_inline_upload(
      "upload_cubemap(submit_once);",
      "bool Showroom::begin_world_texture() { if (t.is_cubemap) return upload_world_cubemap_if_needed(t); }",
      "bool Showroom::begin_world() { upload_world_textures(apart); }");
  check(!neg.ok && neg.offending == "stream_poll_sync_cubemap_submit_once",
        "negative control: sync submit_once cubemap upload must fail naming stream_poll_sync_cubemap_submit_once");
}

void test_world_life_contracts_and_pgeo_cache_behavior() {
  const std::string wl = read_repo_text("libs/forzatech_render/src/forzatech_world_life.cpp");
  const std::string worker = read_repo_text("libs/forzatech_render/src/forzatech_world_anim_worker.cpp");
  const std::string part = read_repo_text("libs/forzatech_render/src/forzatech_particle_reconcile.cpp");
  const std::string pgeo = read_repo_text("libs/forzatech_render/src/forzatech_pgeo_reconcile.cpp");
  const auto r = audit_world_life_contracts(wl, worker, part, pgeo);
  check(r.ok, ("D3 WorldLife contract failed: " + r.offending).c_str());

  const auto neg_crowd = audit_world_life_contracts(
      "constexpr float kSpecRebuildInterval = 0.0f;", "void prewarm_pgeo_textures() {}",
      "void reconcile_guest_particles() { thread_local std::unordered_map<std::string, uint16_t> tex_slots; }",
      "thread_local cache;");
  check(!neg_crowd.ok && neg_crowd.offending == "world_life_144hz_crowd_rebuild",
        "negative control: 0.0f spectator interval must fail naming world_life_144hz_crowd_rebuild");

  const auto neg_prewarm = audit_world_life_contracts(
      "constexpr float kSpecRebuildInterval = 1.0f / 60.0f;",
      "void prewarm_pgeo_textures() { if (obj.category != world::AnimatedPgeoCategory::kBalloon) continue; }",
      "void reconcile_guest_particles() { thread_local std::unordered_map<std::string, uint16_t> tex_slots; }",
      "thread_local cache;");
  check(!neg_prewarm.ok && neg_prewarm.offending == "world_life_pgeo_prewarm_skips_race_props",
        "negative control: 4-category prewarm filter must fail naming world_life_pgeo_prewarm_skips_race_props");

  // Behavioral test: O(1) cached pgeo resolution returns exact matches and invalidates across catalog swaps.
  world::SpectatorCatalog cat1;
  cat1.pgeo_objects.resize(256u);
  for (size_t i = 0; i < cat1.pgeo_objects.size(); ++i) {
    cat1.pgeo_objects[i].name = "prop_banner_" + std::to_string(i);
    cat1.pgeo_objects[i].file_stem = cat1.pgeo_objects[i].name;
    cat1.pgeo_objects[i].submeshes.resize(1u);
  }
  ShiftAnimatedObjectState ao{};
  std::snprintf(ao.pgeo_name, sizeof(ao.pgeo_name), "%s", "PROP_BANNER_199.pgeo");
  const auto* hit1 = shift::forzatech_render::resolve_animated_object_pgeo(cat1, ao);
  check(hit1 == &cat1.pgeo_objects[199], "behavioral: pgeo lookup must resolve case-insensitive .pgeo stem");

  world::SpectatorCatalog cat2;
  cat2.pgeo_objects.resize(4u);
  cat2.pgeo_objects[2].name = "prop_banner_199";
  cat2.pgeo_objects[2].file_stem = "prop_banner_199";
  cat2.pgeo_objects[2].submeshes.resize(1u);
  const auto* hit2 = shift::forzatech_render::resolve_animated_object_pgeo(cat2, ao);
  check(hit2 == &cat2.pgeo_objects[2], "behavioral: pgeo lookup cache must invalidate across catalog instances");
}

void test_vk_record_contracts() {
  const std::string sh = read_repo_text("apps/carview/showroom_shadows.cpp");
  const std::string dr = read_repo_text("apps/carview/showroom_draw.cpp");
  const std::string env = read_repo_text("apps/carview/showroom_env.cpp");
  const auto r = audit_vk_record_contracts(sh, dr, env);
  check(r.ok, ("D4 VkRecord 7-car start contract failed: " + r.offending).c_str());

  const auto neg_sh = audit_vk_record_contracts(
      "void Showroom::record_shadow_car() {\n#ifdef __ANDROID__\n  const auto& shadow_src = far_draws_;\n#endif\n}\n"
      "bool Showroom::render_mask()",
      "void Showroom::record_contact_shadows() { 85.0f * 85.0f; } void Showroom::record_z_prepass()\n"
      "void Showroom::record_all_instances() { cached_world_frame; } void Showroom::record_instance()",
      "const size_t max_cars = low_memory_mode_ ? 1u : 2u;");
  check(!neg_sh.ok && neg_sh.offending == "vk_record_player_shadow_unbatched_desktop",
        "negative control: Android-only shadow_body_count_ must fail naming vk_record_player_shadow_unbatched_desktop");

  const auto neg_inst = audit_vk_record_contracts(
      "void Showroom::record_shadow_car() { shadow_body_count_; } bool Showroom::render_mask()",
      "void Showroom::record_contact_shadows() { 85.0f * 85.0f; } void Showroom::record_z_prepass()\n"
      "void Showroom::record_all_instances() { std::vector<float> fade_alphas; } void Showroom::record_instance()",
      "const size_t max_cars = low_memory_mode_ ? 1u : 2u;");
  check(!neg_inst.ok && neg_inst.offending == "vk_record_instances_heap_fade_alphas_per_pass",
        "negative control: per-group heap fade_alphas must fail naming vk_record_instances_heap_fade_alphas_per_pass");
}

AuditResult audit_android_stream_and_prewarm(const std::string& wb_src, const std::string& async_src,
                                             const std::string& ctx_src) {
  const size_t fn = wb_src.find("OpenWorldBackend::needs_stream_recenter(");
  if (fn == std::string::npos) return {false, "needs_stream_recenter_missing"};
  const size_t end = wb_src.find("\n}\n", fn);
  const std::string body = wb_src.substr(fn, end == std::string::npos ? 400 : (end - fn));
  if (body.find("stream_radius_m_ < 420.0") != std::string::npos || body.find("desired_radius_m") == std::string::npos)
    return {false, "android_infinite_stream_recenter"};
  if (async_src.find("needs_stream_recenter(focus_x, focus_z, radius_m)") == std::string::npos)
    return {false, "async_stream_missing_radius_arg"};
  const size_t pw = ctx_src.find("int32_t shift_render_prewarm_ex(");
  if (pw == std::string::npos) return {false, "prewarm_ex_missing"};
  const size_t pw_end = ctx_src.find("return 0;", pw);
  const std::string pw_body = ctx_src.substr(pw, pw_end == std::string::npos ? 1024 : (pw_end - pw));
  const size_t off_pos = pw_body.find("prewarm_offscreen_pipelines()");
  const size_t save_pos = pw_body.find("save_pipeline_cache(");
  if (off_pos == std::string::npos || save_pos == std::string::npos || off_pos > save_pos)
    return {false, "frame0_lazy_offscreen_pipeline_compile"};
  return {true, ""};
}

void test_android_stream_recenter_and_prewarm_contracts() {
  const std::string wb = read_repo_text("libs/world/src/world_backend.cpp");
  const std::string async_src = read_repo_text("apps/carview/render/scene_host_async_world.cpp");
  const std::string ctx = read_repo_text("libs/forzatech_render/src/forzatech_render_context.cpp");
  const auto r = audit_android_stream_and_prewarm(wb, async_src, ctx);
  check(r.ok, ("Android stream recenter / prewarm contract failed: " + r.offending).c_str());

  const auto neg_stream = audit_android_stream_and_prewarm(
      "bool OpenWorldBackend::needs_stream_recenter(double x, double z) const {\n"
      "  if (!has_stream_focus_ || stream_radius_m_ < 420.0) return true;\n}\n",
      "if (!backend->needs_stream_recenter(focus_x, focus_z, radius_m)) return launched;",
      "int32_t shift_render_prewarm_ex() {\n  sr->prewarm_offscreen_pipelines();\n  save_pipeline_cache(false);\n}\n");
  check(!neg_stream.ok && neg_stream.offending == "android_infinite_stream_recenter",
        "negative control: hardcoded < 420.0 radius must fail naming android_infinite_stream_recenter");

  const auto neg_prewarm = audit_android_stream_and_prewarm(
      "bool OpenWorldBackend::needs_stream_recenter(double x, double z, double desired_radius_m) const {\n"
      "  return desired_radius_m > 0.0;\n}\n",
      "if (!backend->needs_stream_recenter(focus_x, focus_z, radius_m)) return launched;",
      "int32_t shift_render_prewarm_ex() {\n  save_pipeline_cache(false);\n}\n");
  check(!neg_prewarm.ok && neg_prewarm.offending == "frame0_lazy_offscreen_pipeline_compile",
        "negative control: missing prewarm_offscreen_pipelines() must fail naming "
        "frame0_lazy_offscreen_pipeline_compile");
}

}  // namespace

int main() {
  test_prime_spawn_radius_contract();
  test_cubemap_inline_upload_contract();
  test_world_life_contracts_and_pgeo_cache_behavior();
  test_vk_record_contracts();
  test_android_stream_recenter_and_prewarm_contracts();
  if (g_fail != 0) {
    std::fprintf(stderr, "race_start_perf_ownership_tests: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("race_start_perf_ownership_tests: ALL PASS\n");
  return 0;
}
