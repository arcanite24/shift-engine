// Unit & structural contract tests (+ negative controls) for off-thread .pgeo
// texture decoding and in-band VkCommandBuffer uploads (eliminates synchronous
// submit_once()/vkWaitForFences() stalls inside VkRecord).
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "minimap_parity_audit.h"
#include "render/pgeo_tex_async.h"
#include "render/world_table_cache.h"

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

AuditResult audit_set_pgeo_no_sync_upload(const std::string& vfx_src) {
  const size_t fn = vfx_src.find("void Showroom::set_pgeo_instances(");
  if (fn == std::string::npos) return {false, "set_pgeo_instances_missing"};
  const size_t end = vfx_src.find("void Showroom::prepare_spectators()", fn);
  const std::string body = (end != std::string::npos) ? vfx_src.substr(fn, end - fn) : vfx_src.substr(fn, 6000u);
  if (body.find("upload_texture(") != std::string::npos) return {false, "set_pgeo_calls_sync_upload_texture"};
  if (body.find("submit_once(") != std::string::npos) return {false, "set_pgeo_calls_submit_once"};
  if (body.find("vkWaitForFences(") != std::string::npos) return {false, "set_pgeo_calls_vkWaitForFences"};
  if (body.find("pgeo_tex_async::request(") == std::string::npos) return {false, "set_pgeo_missing_async_request"};
  return {true, ""};
}

AuditResult audit_pump_deferred_in_band(const std::string& upload_src) {
  const size_t fn = upload_src.find("void Showroom::pump_deferred_uploads(");
  if (fn == std::string::npos) return {false, "pump_deferred_uploads_missing"};
  const size_t end = upload_src.find("bool Showroom::rebuild_sampler(", fn);
  const std::string body = (end != std::string::npos) ? upload_src.substr(fn, end - fn) : upload_src.substr(fn, 8000u);
  if (body.find("submit_once(") != std::string::npos) return {false, "pump_deferred_calls_submit_once"};
  if (body.find("vkWaitForFences(") != std::string::npos) return {false, "pump_deferred_calls_vkWaitForFences"};
  if (body.find("pgeo_tex_async::flush_in_band(") == std::string::npos) {
    return {false, "pump_deferred_missing_pgeo_flush_in_band"};
  }
  if (body.find("retire([this, stg]") == std::string::npos) return {false, "pgeo_staging_not_retired"};
  if (body.find("retire([this, old = ring.staging]") == std::string::npos) {
    return {false, "ring_staging_destroyed_without_retire"};
  }
  if (body.find("gpu_table_refresh_pending_ && (world_frame_ & 3ull) != 0ull") == std::string::npos) {
    return {false, "pump_deferred_unthrottled_table_refresh"};
  }
  return {true, ""};
}

AuditResult audit_world_gpu_batch_and_no_shrink(const std::string& wg_src, const std::string& swg_src) {
  if (wg_src.find("void WorldGpu::begin_texture_batch()") == std::string::npos ||
      wg_src.find("void WorldGpu::flush_texture_batch()") == std::string::npos) {
    return {false, "world_gpu_missing_batched_descriptor_updates"};
  }
  if (wg_src.find("need_shrink") != std::string::npos) {
    return {false, "world_gpu_still_has_shrink_churn"};
  }
  if (wg_src.find("retired_table_bufs_") == std::string::npos) {
    return {false, "world_gpu_missing_retired_table_buffers"};
  }
  if (swg_src.find("begin_texture_batch()") == std::string::npos ||
      swg_src.find("flush_texture_batch()") == std::string::npos) {
    return {false, "build_gpu_table_not_batching_descriptors"};
  }
  if (swg_src.find("build_or_reuse(") == std::string::npos) {
    return {false, "build_gpu_table_not_using_tree_cache"};
  }
  return {true, ""};
}

AuditResult audit_hud_and_airwalker_no_sync_io(const std::string& hud_src, const std::string& smash_src) {
  const size_t hfn = hud_src.find("draw_minimap(");
  size_t hend = (hfn != std::string::npos) ? hud_src.find("void ForzaTechHud::draw_race_and_skill(", hfn) : 0u;
  if (hfn != std::string::npos && hend == std::string::npos)
    hend = hud_src.find("void ForzaTechHud::build_and_push(", hfn);
  if (hfn == std::string::npos || hend == std::string::npos) return {false, "draw_minimap_missing"};
  const std::string hbody = hud_src.substr(hfn, hend - hfn);
  if (hbody.find("raster_driving_minimap(") != std::string::npos) {
    return {false, "draw_minimap_sync_frame0_raster"};
  }
  const size_t afn = smash_src.find("void ForzaTechWorldLife::ensure_airwalker_texture(");
  const size_t aend =
      (afn != std::string::npos) ? smash_src.find("void ForzaTechWorldLife::sync_hidden_world_objects(", afn) : 0u;
  if (afn == std::string::npos || aend == std::string::npos) return {false, "ensure_airwalker_missing"};
  const std::string abody = smash_src.substr(afn, aend - afn);
  if (abody.find("Archive::open_shared(") != std::string::npos || abody.find("decode_xds(") != std::string::npos) {
    return {false, "ensure_airwalker_sync_archive_decode"};
  }
  return {true, ""};
}

AuditResult audit_round5_prewarm_and_stream_optimizations(const std::string& br_src, const std::string& async_src,
                                                          const std::string& swg_src) {
  const size_t pw = br_src.find("bool Renderer::prewarm_targets(");
  const size_t pwe = br_src.find("bool BorrowedVulkanBridge::prewarm_targets_ex(");
  const std::string pw_body = (pw != std::string::npos) ? br_src.substr(pw, 260u) : std::string{};
  const std::string pwe_body = (pwe != std::string::npos) ? br_src.substr(pwe, 900u) : std::string{};
  if (pw_body.find("prewarm_targets_ex(") == std::string::npos && pw_body.find("create_ui(") == std::string::npos) {
    return {false, "prewarm_targets_missing_create_ui"};
  }
  if (pwe_body.find("create_ui(") == std::string::npos) return {false, "prewarm_targets_ex_missing_create_ui"};
  const size_t pf = async_src.find("bool SceneHost::poll_async_world_stream(");
  const size_t pe = (pf != std::string::npos) ? async_src.find("void SceneHost::note_frame_presented(", pf) : 0u;
  if (pf == std::string::npos || pe == std::string::npos) return {false, "poll_async_world_stream_missing"};
  const std::string pbody = async_src.substr(pf, pe - pf);
  if (pbody.find("extract_world_light_fixtures") != std::string::npos) {
    return {false, "sync_extract_world_light_fixtures_in_poll"};
  }
  if (pbody.find("PollTiming") == std::string::npos ||
      async_src.find("slow poll_async_world_stream") == std::string::npos ||
      async_src.find("glows=") == std::string::npos) {
    return {false, "missing_poll_subphase_timing"};
  }
  const size_t bf = swg_src.find("bool Showroom::build_gpu_table(");
  const size_t be = (bf != std::string::npos) ? swg_src.find("void Showroom::record_world_cull(", bf) : 0u;
  if (bf == std::string::npos || be == std::string::npos) return {false, "build_gpu_table_missing"};
  const std::string bbody = swg_src.substr(bf, be - bf);
  if (bbody.find("if (d.mat_id == 0u)") == std::string::npos) return {false, "build_gpu_table_reinterns_mat_id"};
  if (bbody.find("thread_local std::vector<DrawPvsLodGpu> pvs_lods") == std::string::npos) {
    return {false, "build_gpu_table_allocs_pvs_lods"};
  }
  return {true, ""};
}

AuditResult audit_round6_upload_scheduler_and_table(const std::string& sched_src, const std::string& wg_src,
                                                    const std::string& swg_src) {
  if (sched_src.find("return e[0] != '0';") == std::string::npos) {
    return {false, "use_async_world_transfer_not_default_on"};
  }
  if (sched_src.find("2ull << 20") == std::string::npos || sched_src.find("return 96u;") == std::string::npos) {
    return {false, "upload_slice_budget_not_tightened"};
  }
  const size_t bf = sched_src.find("inline void arena_war_barrier(");
  const size_t be = (bf != std::string::npos) ? sched_src.find("template <typename DrawList", bf) : 0u;
  if (bf == std::string::npos || be == std::string::npos) return {false, "arena_war_barrier_missing"};
  if (sched_src.substr(bf, be - bf).find("VK_WHOLE_SIZE") != std::string::npos) {
    return {false, "arena_war_barrier_uses_whole_size"};
  }
  if (wg_src.find("table_gens_[size_t(chosen)].batch_rows[") == std::string::npos) {
    return {false, "set_table_not_fused_batch_rows"};
  }
  if (swg_src.find("last_res_rec") == std::string::npos || swg_src.find("add_note(nb)") == std::string::npos) {
    return {false, "build_gpu_table_missing_slot_fast_path_or_note"};
  }
  return {true, ""};
}

AuditResult audit_round7_festival_hub_opts(const std::string& vfx_src, const std::string& sh_src,
                                           const std::string& dr_src, const std::string& wg_src) {
  if (vfx_src.find("if (new_pgeo_uploads >= 1) continue;") == std::string::npos) {
    return {false, "pgeo_upload_cap_not_1"};
  }
  if (vfx_src.find("particle_gpu_pool_->append_run(is_additive, false, run_start, run_count") == std::string::npos) {
    return {false, "particles_not_batched"};
  }
  if (vfx_src.find("if (ad.mesh != bound_mesh)") == std::string::npos) return {false, "pgeo_binds_not_deduped"};
  if (sh_src.find("kShadowTreeRebuildDistSq") == std::string::npos &&
      sh_src.find("moved2 > 1024.0f") == std::string::npos) {
    return {false, "shadow_tree_cache_hysteresis_too_small"};
  }
  if (dr_src.find("group_insts[gi]") == std::string::npos) return {false, "record_all_instances_still_quadratic"};
  if (wg_src.find("g.trees_content_gen == trees_content_gen && g.trees_count == tn && g.rows <= n") ==
      std::string::npos) {
    return {false, "set_table_always_scans_131k_trees"};
  }
  return {true, ""};
}

AuditResult audit_unlocked_4k_opt_r1c(const std::string& wc_src, const std::string& rp_src, const std::string& rf_src,
                                      const std::string& env_src) {
  const size_t pf = wc_src.find("float sample_cascade_pcss(");
  const size_t pe = (pf != std::string::npos) ? wc_src.find("bool select_sun_cascade(", pf) : 0u;
  if (pf == std::string::npos || pe == std::string::npos) return {false, "sample_cascade_pcss_missing"};
  const std::string pbody = wc_src.substr(pf, pe - pf);
  if (wc_src.find("kVogel8[8]") == std::string::npos || wc_src.find("kVogel12[12]") == std::string::npos ||
      wc_src.find("kVogel16[16]") == std::string::npos) {
    return {false, "pcss_missing_vogel_lut"};
  }
  for (size_t lp = pbody.find("for (int i = 0; i < "); lp != std::string::npos;
       lp = pbody.find("for (int i = 0; i < ", lp + 1u)) {
    const size_t lb = pbody.find('{', lp);
    if (lb == std::string::npos) continue;
    int depth = 1;
    size_t le = lb + 1u;
    for (; le < pbody.size() && depth > 0; ++le) depth += (pbody[le] == '{') - (pbody[le] == '}');
    const std::string lbody = pbody.substr(lb, le - lb);
    if (lbody.find("sqrt(") != std::string::npos || lbody.find("cos(") != std::string::npos ||
        lbody.find("sin(") != std::string::npos) {
      return {false, "pcss_loop_has_transcendentals"};
    }
  }
  if (pbody.find("blockers == 9 && penumbra <= search_r") == std::string::npos) {
    return {false, "pcss_missing_uniform_shadow_early_exit"};
  }
  const size_t rpf = rp_src.find("void Renderer::record_post(");
  if (rpf == std::string::npos) return {false, "record_post_missing"};
  const std::string rpbody = rp_src.substr(rpf, 3000u);
  if (rpbody.find("g_vmirror_mutex") != std::string::npos) return {false, "record_post_locks_vmirror_mutex"};
  if (rp_src.find("g_vmirror_active_fast") == std::string::npos) return {false, "record_post_missing_atomic_vmirror"};
  if (rf_src.find("transition_idle_once(cmd, motion_vec_.image") == std::string::npos ||
      rf_src.find("transition_idle_once(cmd, mblur_neighbor_.image") == std::string::npos) {
    return {false, "renderer_frame_ungated_idle_barriers"};
  }
  if (env_src.find("(tod_real_time_ - s_env_last_t) >= (1.0f / 60.0f)") == std::string::npos) {
    return {false, "env_cube_missing_60fps_cadence_gate"};
  }
  return {true, ""};
}

AuditResult audit_minimap_refresh_rate(const std::string& hud_h, const std::string& hud_cpp) {
  if (hud_h.find("inline bool should_dispatch_minimap_update(") == std::string::npos) {
    return {false, "minimap_missing_should_dispatch_helper"};
  }
  if (hud_h.find("double min_pos_m = 0.15") == std::string::npos ||
      hud_h.find("float min_hdg_rad = 0.004f") == std::string::npos ||
      hud_h.find("double min_range_m = 0.25") == std::string::npos) {
    return {false, "minimap_deadzone_too_coarse"};
  }
  if (hud_h.find("drange > min_range_m") == std::string::npos) return {false, "minimap_missing_range_trigger"};
  const size_t fn = hud_cpp.find("void ForzaTechHud::draw_minimap(");
  size_t end = (fn != std::string::npos) ? hud_cpp.find("void ForzaTechHud::draw_race_and_skill(", fn) : 0u;
  if (fn != std::string::npos && end == std::string::npos) end = hud_cpp.find("void ForzaTechHud::build_and_push(", fn);
  if (fn == std::string::npos || end == std::string::npos) return {false, "draw_minimap_missing"};
  const std::string body = hud_cpp.substr(fn, end - fn);
  if (body.find("1.0f / 20.0f") != std::string::npos || body.find("map_dt >=") != std::string::npos) {
    return {false, "minimap_hardcoded_20hz_cap_present"};
  }
  if (body.find("should_dispatch_minimap_update(") == std::string::npos) {
    return {false, "draw_minimap_not_using_helper"};
  }
  if (body.find("!minimap_job_pending_ && !minimap_job_running_") != std::string::npos) {
    return {false, "minimap_drops_jobs_while_running"};
  }
  if (body.find("active_proj.project(active_proj.x(), active_proj.z())") == std::string::npos) {
    return {false, "minimap_chevron_desynced_from_active_proj"};
  }
  const size_t pfn = hud_cpp.find("bool ForzaTechHud::poll_async_minimap(");
  const std::string pbody = (pfn != std::string::npos && pfn < fn) ? hud_cpp.substr(pfn, fn - pfn) : std::string{};
  if (pbody.find("last_map_time_sec_ = real_time_sec;") == std::string::npos) {
    return {false, "minimap_records_dispatch_time_instead_of_completion"};
  }
  return {true, ""};
}

void test_minimap_refresh_and_coalescing() {
  struct State {
    bool uploaded = false;
    uint64_t route_sig = 0u;
    double x = 1e9, z = 1e9, range_m = 220.0;
    float heading_rad = 1e9f;
  };
  auto eval_rule = [](const State& prev, double x, double z, double range_m, float hdg, uint64_t sig, double min_pos,
                      float min_hdg, double min_rng, bool use_rng, float cap_hz, float dt_since) {
    if (!prev.uploaded || sig != prev.route_sig) return true;
    const double dpos = std::hypot(x - prev.x, z - prev.z);
    float dhdg = std::fabs(hdg - prev.heading_rad);
    if (dhdg > 3.14159265f) dhdg = 6.28318531f - dhdg;
    const double drng = use_rng ? std::fabs(range_m - prev.range_m) : 0.0;
    const bool moved = dpos > min_pos || dhdg > min_hdg || drng > min_rng;
    return moved && (cap_hz <= 0.0f || dt_since >= (1.0f / cap_hz));
  };
  auto count_dispatches = [&](int hz, double speed_mps, float turn_rads, float cap_hz, double min_pos, float min_hdg) {
    State st{true, 7u, 0.0, 0.0, 180.0, 0.0f};
    const float dt = 1.0f / float(hz);
    float since = 0.0f;
    int count = 0;
    for (int f = 1; f <= hz; ++f) {
      since += dt;
      const double x = double(f) * speed_mps * double(dt);
      const float h = float(f) * turn_rads * dt;
      if (eval_rule(st, x, 0.0, 180.0, h, 7u, min_pos, min_hdg, 0.25, true, cap_hz, since)) {
        st.x = x;
        st.heading_rad = h;
        since = 0.0f;
        ++count;
      }
    }
    return count;
  };
  check(count_dispatches(144, 25.0, 0.8f, 0.0f, 0.15, 0.004f) == 144, "144 Hz moving minimap must update 144/144");
  check(count_dispatches(60, 25.0, 0.8f, 0.0f, 0.15, 0.004f) == 60, "60 Hz moving minimap must update 60/60");
  check(count_dispatches(144, 0.0, 0.0f, 0.0f, 0.15, 0.004f) == 0, "stationary minimap must dispatch 0 updates");
  const State zoom_st{true, 7u, 10.0, 20.0, 180.0, 0.5f};
  check(eval_rule(zoom_st, 10.0, 20.0, 180.5, 0.5f, 7u, 0.15, 0.004f, 0.25, true, 0.0f, 0.0f),
        "zoom-only change > 0.25 m must dispatch");
  // Negative controls: old 20 Hz gate, coarse 0.8 m deadzone, and missing range_m trigger must fail.
  check(count_dispatches(144, 25.0, 0.8f, 20.0f, 0.15, 0.004f) < 144,
        "negative control: 20 Hz cap must fail 144/144 check");
  check(count_dispatches(144, 25.0, 0.0f, 0.0f, 0.8, 0.020f) < 144,
        "negative control: 0.8 m deadzone must fail cruising check");
  check(!eval_rule(zoom_st, 10.0, 20.0, 180.5, 0.5f, 7u, 0.15, 0.004f, 0.25, false, 0.0f, 0.0f),
        "negative control: omitting drange must fail zoom-only check");

  // 1-slot latest-pose coalescing: queue A (guaranteed in-flight), then B and C -> worker delivers A then C.
  std::mutex mtx;
  std::condition_variable cv, cv_started, cv_done;
  std::atomic<bool> gate_open{false};
  bool stop = false, pending = false, a_started = false;
  int pending_id = 0;
  std::vector<int> executed;
  std::thread worker([&]() {
    for (;;) {
      int id = 0;
      {
        std::unique_lock<std::mutex> lk(mtx);
        cv.wait(lk, [&]() { return stop || pending; });
        if (stop) return;
        id = pending_id;
        pending = false;
        if (id == 1) a_started = true;
      }
      if (id == 1) {
        cv_started.notify_one();
        while (!gate_open.load()) std::this_thread::yield();
      }
      {
        std::lock_guard<std::mutex> lk(mtx);
        executed.push_back(id);
      }
      cv_done.notify_one();
    }
  });
  auto submit = [&](int id) {
    {
      std::lock_guard<std::mutex> lk(mtx);
      pending_id = id;
      pending = true;
    }
    cv.notify_one();
  };
  submit(1);
  {
    std::unique_lock<std::mutex> lk(mtx);
    cv_started.wait(lk, [&]() { return a_started; });
  }
  submit(2);
  submit(3);
  gate_open.store(true);
  {
    std::unique_lock<std::mutex> lk(mtx);
    cv_done.wait(lk, [&]() { return executed.size() >= 2u && !pending; });
    stop = true;
  }
  cv.notify_one();
  worker.join();
  check(executed.size() == 2u && executed[0] == 1 && executed[1] == 3,
        "1-slot coalescing must deliver A then latest C (skipping stale B)");
}

void test_tree_table_cache_reuse_and_invalidation() {
  struct FakeTreeRaw {
    float base[3]{};
    float up[3]{0.0f, 1.0f, 0.0f};
    float half_width = 1.0f;
    float height = 4.0f;
    float uv[4]{0.0f, 0.0f, 1.0f, 1.0f};
    uint32_t rgba8 = 0xFFFFFFFFu;
    uint32_t texture = 10u;
    uint32_t near_far_f16 = 0u;
    uint32_t norm_mode = 0u;
  };
  std::vector<FakeTreeRaw> trees(2u);
  trees[0].texture = 10u;
  trees[1].texture = 20u;
  uint32_t slot_10 = 100u;
  uint32_t slot_20 = 200u;
  auto resolve = [&](uint32_t rec, bool& present) -> uint32_t {
    present = true;
    return rec == 10u ? slot_10 : slot_20;
  };
  carview::world_table_cache::TreeCache cache;
  std::vector<carview::gpuworld::DrawGpu> rows(3u);
  check(!cache.build_or_reuse(trees, 0u, 0u, 2u, 1u, 1024u, true, rows, resolve), "first tree build must miss cache");
  check(cache.gpu_trees.size() == 2u && rows.size() == 5u, "expected 2 trees and 2 template rows");
  rows.resize(3u);
  check(cache.build_or_reuse(trees, 0u, 0u, 2u, 1u, 1024u, true, rows, resolve), "identical trees must hit cache");
  // Negative control: mutating a tree texture slot must invalidate and rebuild.
  slot_20 = 205u;
  rows.resize(3u);
  check(!cache.build_or_reuse(trees, 0u, 0u, 2u, 1u, 1024u, true, rows, resolve), "mutated slot must invalidate cache");
  // Negative control: mutating tree content must invalidate and rebuild.
  trees[1].rgba8 = 0xFF00FF00u;
  rows.resize(3u);
  check(!cache.build_or_reuse(trees, 0u, 0u, 2u, 1u, 1024u, true, rows, resolve), "mutated tree must invalidate cache");
}

AuditResult audit_showroom_dtor_clears_owner(const std::string& core_src) {
  const size_t fn = core_src.find("Showroom::~Showroom()");
  if (fn == std::string::npos) return {false, "showroom_dtor_missing"};
  const size_t end = core_src.find("VkDevice d = r_.device_;", fn);
  const std::string body = (end != std::string::npos) ? core_src.substr(fn, end - fn) : core_src.substr(fn, 400u);
  if (body.find("pgeo_tex_async::clear_owner(this);") == std::string::npos) {
    return {false, "showroom_dtor_missing_pgeo_clear_owner"};
  }
  return {true, ""};
}

void test_async_decode_dedup_and_waiters() {
  int owner_tag = 0;
  std::atomic<int> decode_calls{0};
  auto decode_ok = [&](const std::string&, cars::bake::Texture& out) {
    ++decode_calls;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    out.format = cars::bake::TextureFormat::kRgba8;
    out.levels.push_back({2u, 2u, std::vector<uint8_t>(16u, 200u)});
    return true;
  };
  carview::pgeo_tex_async::request(&owner_tag, "balloon_a", 101u, decode_ok);
  carview::pgeo_tex_async::request(&owner_tag, "balloon_a", 102u, decode_ok);
  carview::pgeo_tex_async::add_waiter(&owner_tag, "balloon_a", 103u);

  std::vector<carview::pgeo_tex_async::ReadyTexture> got;
  for (int i = 0; i < 200 && got.empty(); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    got = carview::pgeo_tex_async::pop_ready(&owner_tag, 4u);
  }
  check(got.size() == 1u, "expected 1 decoded pgeo texture");
  check(decode_calls.load() == 1, "expected duplicate requests to decode only once");
  if (!got.empty()) {
    check(got[0].waiter_keys.size() == 3u, "expected all 3 waiter variant keys merged");
  }
  // Negative control: failed decode must not enqueue ready texture or stall.
  carview::pgeo_tex_async::request(&owner_tag, "missing_tex", 201u,
                                   [](const std::string&, cars::bake::Texture&) { return false; });
  for (int i = 0; i < 50 && carview::pgeo_tex_async::pending_count(&owner_tag) > 0u; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  check(carview::pgeo_tex_async::pop_ready(&owner_tag, 4u).empty(), "failed decode must not emit ready texture");
  carview::pgeo_tex_async::clear_owner(&owner_tag);
  check(carview::pgeo_tex_async::pending_count(&owner_tag) == 0u, "clear_owner must leave 0 pending items");
}

void test_unlocked_4k_opt_r1c() {
  const std::string wc_src = read_repo_text("apps/carview/shaders/world_families/world_common.glsl");
  const std::string rp_src = read_repo_text("apps/carview/renderer_post.cpp");
  const std::string rf_src = read_repo_text("apps/carview/renderer_frame.cpp");
  const std::string env_src = read_repo_text("apps/carview/showroom_env.cpp");
  const auto r10 = audit_unlocked_4k_opt_r1c(wc_src, rp_src, rf_src, env_src);
  check(r10.ok, r10.offending.c_str());
  check(!audit_unlocked_4k_opt_r1c(
             "kVogel8[8] kVogel12[12] kVogel16[16] float sample_cascade_pcss( for (int i = 0; i < 8; ++i) { sqrt(x); } "
             "blockers == 9 && penumbra <= search_r bool select_sun_cascade(",
             rp_src, rf_src, env_src)
             .ok,
        "negative control: sqrt inside PCSS loop must fail");
  check(!audit_unlocked_4k_opt_r1c(wc_src, "void Renderer::record_post( g_vmirror_mutex", rf_src, env_src).ok,
        "negative control: g_vmirror_mutex in record_post must fail");
  check(!audit_unlocked_4k_opt_r1c(wc_src, rp_src, "", env_src).ok,
        "negative control: ungated idle motion_vec barrier must fail");
  check(!audit_unlocked_4k_opt_r1c(wc_src, rp_src, rf_src, "").ok,
        "negative control: missing 60 faces/s env-cube gate must fail");
}

AuditResult audit_unlocked_4k_opt_r2c(const std::string& tr_src, const std::string& wf_src, const std::string& post_src,
                                      const std::string& br_src) {
  if (tr_src.find("!is_bb_shadow && shadow_scale > 0.001 && ndl > 0.0") == std::string::npos) {
    return {false, "terrain_missing_ndl_shadow_skip"};
  }
  if (tr_src.find("if (has_real_spec && need_spec_mask)") == std::string::npos ||
      tr_src.find("? texture(spec_map, sp_uv)") == std::string::npos) {
    return {false, "terrain_spec_map_ungated_or_forced_grad"};
  }
  if (wf_src.find("kFlagUnlitVertexColor)) == 0u") == std::string::npos) {
    return {false, "world_frag_unlit_spec_aa_not_skipped"};
  }
  const size_t nd = post_src.find("bool need_depth_pix =");
  const size_t nde = (nd != std::string::npos) ? post_src.find(';', nd) : std::string::npos;
  if (nd == std::string::npos || nde == std::string::npos) return {false, "post_need_depth_pix_missing"};
  if (post_src.substr(nd, nde - nd).find("(oflags & 8u)") != std::string::npos) {
    return {false, "post_flare_eagerly_fetches_4k_depth"};
  }
  if (post_src.find("need_depth_pix ? pix_dist : linear_depth_m(v_uv, rev_z)") == std::string::npos) {
    return {false, "post_flare_missing_lazy_depth"};
  }
  if (br_src.find("SHIFT_4K_Z_PREPASS") == std::string::npos) return {false, "missing_z_prepass_ab_env"};
  return {true, ""};
}

void test_unlocked_4k_opt_r2c() {
  const std::string tr_src = read_repo_text("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  const std::string wf_src = read_repo_text("apps/carview/shaders/world_frag.glsl");
  const std::string post_src = read_repo_text("apps/carview/shaders/post.frag");
  const std::string br_src = read_repo_text("libs/forzatech_render/src/borrowed_renderer.cpp");
  const auto r = audit_unlocked_4k_opt_r2c(tr_src, wf_src, post_src, br_src);
  check(r.ok, r.offending.c_str());
  check(!audit_unlocked_4k_opt_r2c("", wf_src, post_src, br_src).ok,
        "negative control: missing ndl shadow skip must fail");
  check(!audit_unlocked_4k_opt_r2c("!is_bb_shadow && shadow_scale > 0.001 && ndl > 0.0", wf_src, post_src, br_src).ok,
        "negative control: ungated spec_map / forced textureGrad must fail");
  check(!audit_unlocked_4k_opt_r2c(tr_src, wf_src,
                                   "bool need_depth_pix = ((oflags & 8u) != 0u); "
                                   "need_depth_pix ? pix_dist : linear_depth_m(v_uv, rev_z)",
                                   br_src)
             .ok,
        "negative control: eager 4K flare depth fetch must fail");
  check(!audit_unlocked_4k_opt_r2c(tr_src, wf_src, post_src, "").ok,
        "negative control: missing SHIFT_4K_Z_PREPASS env must fail");
}

AuditResult audit_unlocked_4k_opt_r3b(const std::string& br_src, const std::string& wo_src, const std::string& wgo_src,
                                      const std::string& so_src) {
  const size_t zp = br_src.find("#ifndef __ANDROID__");
  const size_t zpe = (zp != std::string::npos) ? br_src.find("#endif", zp) : std::string::npos;
  if (zp == std::string::npos || zpe == std::string::npos ||
      br_src.substr(zp, zpe - zp).find("r.options_.z_prepass = true;") == std::string::npos) {
    return {false, "desktop_z_prepass_not_default_on"};
  }
  if (br_src.find("SHIFT_4K_Z_PREPASS") == std::string::npos || br_src.find("zp[0] == '0'") == std::string::npos) {
    return {false, "z_prepass_missing_opt_out_env"};
  }
  if (wo_src.find("layout(early_fragment_tests) in;") == std::string::npos ||
      wgo_src.find("layout(early_fragment_tests) in;") == std::string::npos ||
      so_src.find("layout(early_fragment_tests) in;") == std::string::npos) {
    return {false, "opaque_frag_missing_early_fragment_tests"};
  }
  return {true, ""};
}

void test_unlocked_4k_opt_r3b() {
  const std::string br_src = read_repo_text("libs/forzatech_render/src/borrowed_renderer.cpp");
  const std::string wo_src = read_repo_text("apps/carview/shaders/world_opaque.frag");
  const std::string wgo_src = read_repo_text("apps/carview/shaders/world_gpu_opaque.frag");
  const std::string so_src = read_repo_text("apps/carview/shaders/car_families/car_common.glsl");
  const auto r = audit_unlocked_4k_opt_r3b(br_src, wo_src, wgo_src, so_src);
  check(r.ok, r.offending.c_str());
  check(!audit_unlocked_4k_opt_r3b("SHIFT_4K_Z_PREPASS zp[0] == '0'", wo_src, wgo_src, so_src).ok,
        "negative control: z_prepass not default on desktop must fail");
  check(
      !audit_unlocked_4k_opt_r3b("#ifndef __ANDROID__\n r.options_.z_prepass = true;\n#endif", wo_src, wgo_src, so_src)
           .ok,
      "negative control: missing SHIFT_4K_Z_PREPASS=0 opt-out must fail");
  check(!audit_unlocked_4k_opt_r3b(br_src, "", wgo_src, so_src).ok,
        "negative control: missing early_fragment_tests in world_opaque.frag must fail");
}

AuditResult audit_unlocked_4k_opt_r4d(const std::string& fol_src, const std::string& tim_src) {
  if (fol_src.find("pv_eye_dist <") == std::string::npos ||
      fol_src.find("dot(pv_n, pv_sun) > 0.0") == std::string::npos) {
    return {false, "proc_veg_missing_backface_shadow_skip"};
  }
  if (tim_src.find("SHIFT_GPU_STAGE_LOG") == std::string::npos ||
      tim_src.find("maybe_log_gpu_stages(") == std::string::npos) {
    return {false, "missing_opt_in_gpu_stage_log"};
  }
  return {true, ""};
}

void test_unlocked_4k_opt_r4d() {
  const std::string fol_src = read_repo_text("apps/carview/shaders/world_families/world_foliage_family.glsl");
  const std::string tim_src = read_repo_text("libs/forzatech_render/src/borrowed_gpu_timing.h");
  const auto r = audit_unlocked_4k_opt_r4d(fol_src, tim_src);
  check(r.ok, r.offending.c_str());
  check(!audit_unlocked_4k_opt_r4d("", tim_src).ok,
        "negative control: missing proc_veg backface shadow skip must fail");
  check(!audit_unlocked_4k_opt_r4d(fol_src, "").ok, "negative control: missing SHIFT_GPU_STAGE_LOG must fail");
}

AuditResult audit_tree_fixes_issue1(const std::string& wv_src, const std::string& wtg_src, const std::string& tr_src,
                                    const std::string& wtc_src, const std::string& ss_src, const std::string& stp_src) {
  if (wv_src.find("v_tree_rel = -(normal_matrix * (vec3(in_centre.xyz) * 0.1));") == std::string::npos ||
      wtg_src.find("v_tree_rel = bb_off;") == std::string::npos) {
    return {false, "tree_missing_per_tree_origin_varying"};
  }
  if (tr_src.find("v_position - draw.model[3].xyz") != std::string::npos ||
      tr_src.find("highp vec3 tree_rel = v_tree_rel;") == std::string::npos) {
    return {false, "tree_still_uses_chunk_origin_model3"};
  }
  if (tr_src.find("sample_albedo_clamp(") == std::string::npos ||
      tr_src.find("v_position - v_tree_rel") == std::string::npos) {
    return {false, "billboard_missing_clamp_or_base_shadow"};
  }
  if (wtc_src.find("1u | 32u | 64u | 256u") == std::string::npos) {
    return {false, "tree_billboard_missing_alpha_test_msaa"};
  }
  if (stp_src.find("is_3d_tree_cutout_caster(") == std::string::npos ||
      stp_src.find("allow_far_cutout_shadow(") == std::string::npos ||
      ss_src.find("is_3d_tree_cutout_caster(") == std::string::npos ||
      ss_src.find("allow_far_cutout_shadow(") == std::string::npos) {
    return {false, "shadow_missing_far_cutout_or_noanim_grid"};
  }
  return {true, ""};
}

void test_tree_fixes_issue1() {
  const std::string wv_src = read_repo_text("apps/carview/shaders/world_vert.glsl");
  const std::string wtg_src = read_repo_text("apps/carview/shaders/world_tree_gpu.vert");
  const std::string tr_src = read_repo_text("apps/carview/shaders/world_families/world_terrain_road_family.glsl");
  const std::string wtc_src = read_repo_text("apps/carview/render/world_table_cache.h");
  const std::string ss_src = read_repo_text("apps/carview/showroom_shadows.cpp");
  const std::string stp_src = read_repo_text("apps/carview/render/shadow_tree_policy.h");
  const auto r = audit_tree_fixes_issue1(wv_src, wtg_src, tr_src, wtc_src, ss_src, stp_src);
  check(r.ok, r.offending.c_str());
  // Negative controls:
  check(!audit_tree_fixes_issue1(wv_src, wtg_src, "v_position - draw.model[3].xyz", wtc_src, ss_src, stp_src).ok,
        "negative control: draw.model[3].xyz tree origin must fail");
  check(!audit_tree_fixes_issue1(wv_src, wtg_src, tr_src, "1u | 32u | 256u", ss_src, stp_src).ok,
        "negative control: missing kFlagAlphaTest on billboards must fail");
  check(!audit_tree_fixes_issue1(wv_src, wtg_src, tr_src, wtc_src, "", stp_src).ok,
        "negative control: dropping Far cutouts without grid/fallback must fail");
}

}  // namespace

AuditResult audit_festival_hub_perf_and_stream_hitches(const std::string& skin_src, const std::string& vfx_src,
                                                       const std::string& wl_src, const std::string& sws_src,
                                                       const std::string& atomic_src) {
  if (skin_src.find("VMA_ALLOCATION_CREATE_MAPPED_BIT") == std::string::npos)
    return {false, "skinned_pgeo_missing_persistent_map"};
  if (skin_src.find("vmaMapMemory(") != std::string::npos) return {false, "skinned_pgeo_still_maps_per_frame"};
  if (skin_src.find("last_bones_hash") == std::string::npos) return {false, "skinned_pgeo_missing_bone_hash_cache"};
  if (vfx_src.find("showroom_skinned_pgeo::resolve_vb(") != std::string::npos)
    return {false, "record_pgeo_locks_mutex_per_draw"};
  if (wl_src.find("should_force_crowd_rebuild(") == std::string::npos)
    return {false, "world_life_forces_anim_dirty_on_walker_motion"};
  if (sws_src.find("(p->staged.texels != nullptr)") != std::string::npos)
    return {false, "begin_world_texels_bypass_slice_scheduler"};
  if (atomic_src.find("queue_deferred_world_texture(") == std::string::npos)
    return {false, "upload_atomic_cubemaps_sync_submit_mid_drive"};
  return {true, ""};
}

void test_festival_hub_perf_and_stream_hitches(const std::string& vfx_src) {
  const std::string skin_src = read_repo_text("apps/carview/render/showroom_skinned_pgeo.cpp");
  const std::string wl_src = read_repo_text("libs/forzatech_render/src/forzatech_world_life.cpp");
  const std::string sws_src = read_repo_text("apps/carview/showroom_world_stream.cpp");
  const std::string atomic_src = read_repo_text("apps/carview/render/world_atomic_stage.h");
  const auto hub_r = audit_festival_hub_perf_and_stream_hitches(skin_src, vfx_src, wl_src, sws_src, atomic_src);
  check(hub_r.ok, hub_r.offending.c_str());
  check(!audit_festival_hub_perf_and_stream_hitches("vmaMapMemory(a,b,&p);", vfx_src, wl_src, sws_src, atomic_src).ok,
        "negative control: per-frame vmaMapMemory in skinned pgeo must fail");
  check(!audit_festival_hub_perf_and_stream_hitches(skin_src, "showroom_skinned_pgeo::resolve_vb(", wl_src, sws_src,
                                                    atomic_src)
             .ok,
        "negative control: per-draw resolve_vb mutex lock must fail");
  check(!audit_festival_hub_perf_and_stream_hitches(skin_src, vfx_src, wl_src, "(p->staged.texels != nullptr)",
                                                    atomic_src)
             .ok,
        "negative control: staged.texels bypassing slice scheduler must fail");
  check(!audit_festival_hub_perf_and_stream_hitches(skin_src, vfx_src, wl_src, sws_src, "upload_world_textures(").ok,
        "negative control: sync cubemap upload without deferred queue must fail");
  const std::string pgeo_src = read_repo_text("apps/carview/titles/shared/pgeo_tex_resolve.cpp");
  check(pgeo_src.find("bool has_vfs()") != std::string::npos &&
            pgeo_src.find("g_has_vfs.load(std::memory_order_acquire);") != std::string::npos &&
            pgeo_src.find("if (need_load)") != std::string::npos,
        "pgeo_tex_resolve::has_vfs must be lock-free and decode VFS archives off g_pvs_mu");
}

int main() {
  test_async_decode_dedup_and_waiters();
  test_tree_table_cache_reuse_and_invalidation();
  test_minimap_refresh_and_coalescing();
  test_unlocked_4k_opt_r1c();
  test_unlocked_4k_opt_r2c();
  test_unlocked_4k_opt_r3b();
  test_unlocked_4k_opt_r4d();
  test_tree_fixes_issue1();
  const std::string vfx_src = read_repo_text("apps/carview/showroom_vfx.cpp");
  const std::string upload_src = read_repo_text("apps/carview/showroom_upload.cpp");
  const std::string core_src = read_repo_text("apps/carview/render/showroom_core.cpp");
  const std::string wg_src = read_repo_text("apps/carview/world_gpu.cpp");
  const std::string swg_src = read_repo_text("apps/carview/showroom_world_gpu.cpp");
  const std::string hud_h_src = read_repo_text("libs/forzatech_render/src/forzatech_hud.h");
  const std::string hud_src = read_repo_text("libs/forzatech_render/src/forzatech_hud.cpp");
  const std::string smash_src = read_repo_text("libs/forzatech_render/src/forzatech_guest_smashables.cpp");
  const auto r1 = audit_set_pgeo_no_sync_upload(vfx_src);
  check(r1.ok, r1.offending.c_str());
  const auto r2 = audit_pump_deferred_in_band(upload_src);
  check(r2.ok, r2.offending.c_str());
  const auto r3 = audit_showroom_dtor_clears_owner(core_src);
  check(r3.ok, r3.offending.c_str());
  const auto r4 = audit_world_gpu_batch_and_no_shrink(wg_src, swg_src);
  check(r4.ok, r4.offending.c_str());
  const std::string br_src = read_repo_text("libs/forzatech_render/src/borrowed_renderer.cpp");
  const std::string async_src = read_repo_text("apps/carview/render/scene_host_async_world.cpp");
  const std::string sched_src = read_repo_text("apps/carview/render/world_upload_scheduler.h");
  const std::string sh_src = read_repo_text("apps/carview/showroom_shadows.cpp");
  const std::string dr_src = read_repo_text("apps/carview/showroom_draw.cpp");
  const auto r5 = audit_hud_and_airwalker_no_sync_io(hud_src, smash_src);
  check(r5.ok, r5.offending.c_str());
  const auto r6 = audit_round5_prewarm_and_stream_optimizations(br_src, async_src, swg_src);
  check(r6.ok, r6.offending.c_str());
  const auto r7 = audit_round6_upload_scheduler_and_table(sched_src, wg_src, swg_src);
  check(r7.ok, r7.offending.c_str());
  const auto r8 = audit_round7_festival_hub_opts(vfx_src, sh_src, dr_src, wg_src);
  check(r8.ok, r8.offending.c_str());
  const auto r9 = audit_minimap_refresh_rate(hud_h_src, hud_src);
  check(r9.ok, r9.offending.c_str());
  const std::string hud_all_src = hud_src + "\n" + read_repo_text("libs/forzatech_render/src/forzatech_hud_fh1.cpp");
  minimap_parity_audit::audit_minimap_sources(
      read_repo_text("apps/carview/screens/map/driving_minimap.h"),
      read_repo_text("apps/carview/screens/map/driving_minimap.cpp"), hud_all_src,
      [](bool ok, const char* msg) { return AuditResult{ok, msg}; }, check);

  // Negative controls: deliberately inject defects and prove the audit catches them.
  const std::string bad_vfx =
      "void Showroom::set_pgeo_instances(const std::vector<int>&) { upload_texture(&bt, true, gt, err); }\n"
      "void Showroom::prepare_spectators() {}";
  check(!audit_set_pgeo_no_sync_upload(bad_vfx).ok, "negative control: sync upload_texture must fail");

  const std::string bad_upload =
      "void Showroom::pump_deferred_uploads(VkCommandBuffer cmd) { submit_once(fn); }\n"
      "bool Showroom::rebuild_sampler(std::string&) {}";
  check(!audit_pump_deferred_in_band(bad_upload).ok, "negative control: submit_once in pump must fail");

  const std::string bad_dtor = "Showroom::~Showroom() { clear_smash_hide_state(); VkDevice d = r_.device_; }";
  check(!audit_showroom_dtor_clears_owner(bad_dtor).ok, "negative control: missing clear_owner must fail");

  check(!audit_world_gpu_batch_and_no_shrink("need_shrink", swg_src).ok,
        "negative control: shrink churn / missing batch must fail");
  check(!audit_hud_and_airwalker_no_sync_io(
             "draw_minimap( raster_driving_minimap( void ForzaTechHud::draw_race_and_skill(",
             "void ForzaTechWorldLife::ensure_airwalker_texture( Archive::open_shared( void "
             "ForzaTechWorldLife::sync_hidden_world_objects(")
             .ok,
        "negative control: sync minimap / airwalker must fail");
  check(!audit_round5_prewarm_and_stream_optimizations("bool Renderer::prewarm_targets( ensure_target_format_and_size ",
                                                       async_src, swg_src)
             .ok,
        "negative control: missing create_ui in prewarm_targets must fail");
  check(!audit_round5_prewarm_and_stream_optimizations(
             br_src,
             "bool SceneHost::poll_async_world_stream( extract_world_light_fixtures void "
             "SceneHost::note_frame_presented(",
             swg_src)
             .ok,
        "negative control: sync fixture extraction in poll must fail");
  check(
      !audit_round5_prewarm_and_stream_optimizations(
           br_src, async_src, "bool Showroom::build_gpu_table( intern_world_material void Showroom::record_world_cull(")
           .ok,
      "negative control: unconditional intern_world_material must fail");
  check(!audit_round6_upload_scheduler_and_table("return e[0] == '1';", wg_src, swg_src).ok,
        "negative control: opt-in async world transfer must fail");
  check(
      !audit_round6_upload_scheduler_and_table(
           "return e[0] != '0'; 2ull << 20 return 96u; inline void arena_war_barrier( VK_WHOLE_SIZE template <typename "
           "DrawList",
           wg_src, swg_src)
           .ok,
      "negative control: VK_WHOLE_SIZE arena_war_barrier must fail");
  check(!audit_round6_upload_scheduler_and_table(sched_src, "", swg_src).ok,
        "negative control: unfused set_table pass must fail");
  check(!audit_round7_festival_hub_opts("if (new_pgeo_uploads >= 8) continue;", sh_src, dr_src, wg_src).ok,
        "negative control: pgeo upload cap > 1 must fail");
  check(!audit_round7_festival_hub_opts(vfx_src, "moved2 > 256.0f", dr_src, wg_src).ok,
        "negative control: small shadow tree hysteresis must fail");
  check(!audit_round7_festival_hub_opts(vfx_src, sh_src, "", wg_src).ok,
        "negative control: quadratic record_all_instances must fail");
  check(!audit_minimap_refresh_rate(hud_h_src,
                                    "void ForzaTechHud::draw_minimap( map_dt >= (1.0f / 20.0f) void "
                                    "ForzaTechHud::draw_race_and_skill(")
             .ok,
        "negative control: hardcoded 20 Hz minimap cap must fail");
  check(!audit_minimap_refresh_rate("inline bool should_dispatch_minimap_update( double min_pos_m = 0.8", hud_src).ok,
        "negative control: coarse minimap deadzone must fail");
  check(!audit_minimap_refresh_rate(
             "inline bool should_dispatch_minimap_update( double min_pos_m = 0.15 float min_hdg_rad = 0.004f "
             "double min_range_m = 0.25",
             hud_src)
             .ok,
        "negative control: missing drange trigger must fail");

  test_festival_hub_perf_and_stream_hitches(vfx_src);
  if (g_fail != 0) return 1;
  std::printf("vk_record_pgeo_async_tests: PASS\n");
  return 0;
}
