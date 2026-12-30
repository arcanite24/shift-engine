// Slice 4 structural ownership & negative-control tests for guest-authoritative
// OID / prop-instance visibility and retirement of 12 m spatial hide-spheres.
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "world_gpu_logic.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

std::string read_repo_text(const char* rel_path) {
  const auto p = std::filesystem::path(SHIFT_SOURCE_DIR) / rel_path;
  std::ifstream ifs(p, std::ios::binary);
  if (!ifs) return {};
  std::ostringstream oss;
  oss << ifs.rdbuf();
  return oss.str();
}

struct AuditResult {
  bool ok = true;
  std::string offending_object;
};

AuditResult audit_pvsz_nonextra_oid_filtering(const std::string& src) {
  const size_t fn = src.find("void process_pvsz_modern_objects(");
  if (fn == std::string::npos) return {false, "process_pvsz_modern_objects_missing"};
  const size_t fn_end = src.find("void process_pvsz_legacy_objects(", fn);
  const std::string body = (fn_end != std::string::npos) ? src.substr(fn, fn_end - fn) : src.substr(fn);
  if (body.find("pl_rec.has_extra && OpenWorldStreamCache::is_oid_hidden") != std::string::npos) {
    return {false, "non_extra_smashed_prop_leaked"};
  }
  if (body.find("OpenWorldStreamCache::is_oid_hidden(hidden_oids, oid)") == std::string::npos) {
    return {false, "oid_hidden_check_missing"};
  }
  return {true, {}};
}

AuditResult audit_guest_smashables_retires_hide_spheres(const std::string& src) {
  const size_t fn = src.find("void ForzaTechWorldLife::sync_hidden_world_objects(");
  if (fn == std::string::npos) return {false, "sync_hidden_world_objects_missing"};
  const size_t fn_end = src.find("void ForzaTechWorldLife::trigger_collision_vfx_ex(", fn);
  const std::string body = (fn_end != std::string::npos) ? src.substr(fn, fn_end - fn) : src.substr(fn);
  if (body.find("SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS") == std::string::npos) {
    return {false, "competing_spatial_hide_sphere"};
  }
  return {true, {}};
}

AuditResult audit_race_helpers_instant_gpu_oid_sync(const std::string& src) {
  const size_t fn = src.find("ShiftRenderContext::poll_frame_world_stream(");
  if (fn == std::string::npos) return {false, "poll_frame_world_stream_missing"};
  const size_t fn_end = src.find("build_driving_line_ribbon(", fn);
  const std::string body = (fn_end != std::string::npos) ? src.substr(fn, fn_end - fn) : src.substr(fn);
  if (body.find("set_guest_hidden_world_oids") == std::string::npos) {
    return {false, "missing_instant_gpu_oid_sync"};
  }
  return {true, {}};
}

AuditResult audit_prop_span_oid_propagation(const std::string& stream_src, const std::string& world_src) {
  if (stream_src.find("world_oid") == std::string::npos) {
    return {false, "prop_span_missing_world_oid"};
  }
  if (world_src.find("item.oid") == std::string::npos) {
    return {false, "streamed_placed_prop_drops_oid"};
  }
  return {true, {}};
}

carview::gpuworld::PropSpan make_span(uint32_t oid, int32_t rmb, float gx, float gy, float gz, float ex, float ey,
                                      float ez, uint32_t off) {
  carview::gpuworld::PropSpan sp{};
  sp.gx = gx;
  sp.gy = gy;
  sp.gz = gz;
  sp.bmin[0] = gx - ex * 0.5f;
  sp.bmin[1] = gy;
  sp.bmin[2] = gz - ez * 0.5f;
  sp.bmax[0] = gx + ex * 0.5f;
  sp.bmax[1] = gy + ey;
  sp.bmax[2] = gz + ez * 0.5f;
  sp.rel_index_offset = off;
  sp.index_count = 6u;
  sp.rmb_member = rmb;
  sp.world_oid = oid;
  sp.saved_indices = {off, off + 1u, off + 2u, off + 3u, off + 4u, off + 5u};
  return sp;
}

void test_structural_contracts_and_negative_controls() {
  const std::string async_src = read_repo_text("libs/world/src/open_world_async_streamer.cpp");
  check(!async_src.empty(), "read open_world_async_streamer.cpp");
  const auto r1 = audit_pvsz_nonextra_oid_filtering(async_src);
  check(r1.ok,
        ("non-has_extra smashed props must be filtered by guest hidden OIDs (offending: " + r1.offending_object + ")")
            .c_str());

  // Negative control 1: gating is_oid_hidden on pl_rec.has_extra must fail naming non_extra_smashed_prop_leaked.
  const std::string bad_async =
      "void process_pvsz_modern_objects() {\n"
      "  if (pl_rec.has_extra && OpenWorldStreamCache::is_oid_hidden(hidden_oids, oid)) continue;\n"
      "}\nvoid process_pvsz_legacy_objects() {}\n";
  const auto neg1 = audit_pvsz_nonextra_oid_filtering(bad_async);
  check(!neg1.ok && neg1.offending_object == "non_extra_smashed_prop_leaked",
        "negative control 1: has_extra gate must fail naming non_extra_smashed_prop_leaked");

  const std::string smash_src = read_repo_text("libs/forzatech_render/src/forzatech_guest_smashables.cpp");
  check(!smash_src.empty(), "read forzatech_guest_smashables.cpp");
  const auto r2 = audit_guest_smashables_retires_hide_spheres(smash_src);
  check(r2.ok, ("forzatech_guest_smashables.cpp must retire spatial hide-spheres under AUTH_WORLD_OIDS (offending: " +
                r2.offending_object + ")")
                   .c_str());

  // Negative control 2: unguarded hide_world_props_near must fail naming competing_spatial_hide_sphere.
  const std::string bad_smash =
      "void ForzaTechWorldLife::sync_hidden_world_objects() {\n"
      "  sr->hide_world_props_near(p, 12.0f, true, false, 1144);\n"
      "}\nvoid ForzaTechWorldLife::trigger_collision_vfx_ex() {}\n";
  const auto neg2 = audit_guest_smashables_retires_hide_spheres(bad_smash);
  check(!neg2.ok && neg2.offending_object == "competing_spatial_hide_sphere",
        "negative control 2: unguarded spatial hide-sphere must fail naming competing_spatial_hide_sphere");

  const std::string race_src = read_repo_text("libs/forzatech_render/src/forzatech_race_helpers.cpp");
  check(!race_src.empty(), "read forzatech_race_helpers.cpp");
  const auto r3 = audit_race_helpers_instant_gpu_oid_sync(race_src);
  check(r3.ok, ("poll_frame_world_stream must sync guest hidden OIDs to GPU immediately (offending: " +
                r3.offending_object + ")")
                   .c_str());

  // Negative control 3: omitting GPU OID sync must fail naming missing_instant_gpu_oid_sync.
  const std::string bad_race =
      "const drive::Ground* ShiftRenderContext::poll_frame_world_stream() {\n"
      "  backend->set_guest_hidden_oids(std::move(hidden));\n"
      "}\nvoid build_driving_line_ribbon() {}\n";
  const auto neg3 = audit_race_helpers_instant_gpu_oid_sync(bad_race);
  check(!neg3.ok && neg3.offending_object == "missing_instant_gpu_oid_sync",
        "negative control 3: missing GPU OID sync must fail naming missing_instant_gpu_oid_sync");

  const std::string stream_src = read_repo_text("apps/carview/showroom_world_stream.cpp") + "\n" +
                                 read_repo_text("apps/carview/render/world_mesh_parallel_build.cpp");
  check(!stream_src.empty(), "read showroom_world_stream.cpp");
  const auto r4 = audit_prop_span_oid_propagation(stream_src, async_src);
  check(r4.ok,
        ("world_oid must propagate from StreamedPlacedProp into PropSpan (offending: " + r4.offending_object + ")")
            .c_str());
}

void test_exact_oid_hiding_no_neighbor_clipping_and_large_props() {
  // Discount sign (oid=3637) sits 0.4 m from intact roadside post (oid=9001);
  // Barn closed door (oid=12304), open door (oid=12313), derelict car (oid=43809),
  // and oversized 20m x 28m x 8m prop (oid=55555) all sit within 5 m.
  carview::gpuworld::SmashHideTracker tracker;
  std::vector<carview::gpuworld::PropSpan> list = {
      make_span(3637u, 673, 100.0f, 10.0f, 200.0f, 1.0f, 2.0f, 1.0f, 0u),
      make_span(9001u, 900, 100.4f, 10.0f, 200.0f, 0.5f, 3.0f, 0.5f, 6u),
      make_span(12304u, 1144, 102.0f, 10.0f, 200.0f, 4.0f, 4.0f, 1.0f, 12u),
      make_span(12313u, 1145, 102.0f, 10.0f, 200.0f, 4.0f, 4.0f, 1.0f, 18u),
      make_span(43809u, 6380, 104.0f, 10.0f, 200.0f, 4.5f, 1.5f, 2.0f, 24u),
      make_span(55555u, 7777, 105.0f, 10.0f, 200.0f, 20.0f, 28.0f, 8.0f, 30u),
  };
  std::vector<std::pair<uint64_t, std::vector<carview::gpuworld::PropSpan>>> spans;
  spans.push_back({1ull, list});
  std::unordered_set<uint64_t> uploaded{1ull};
  auto lookup = [](uint64_t, uint32_t& base) {
    base = 100u;
    return true;
  };
  tracker.install_spans(spans, uploaded, [](uint64_t) { return true; }, lookup, [](uint32_t, uint32_t) {});

  std::vector<uint32_t> zeroed_offsets;
  std::vector<uint32_t> restored_offsets;
  const size_t c1 = tracker.sync_hidden_oids(
      {3637u, 12304u, 55555u}, {1ull}, lookup, [&](uint32_t first, uint32_t) { zeroed_offsets.push_back(first); },
      [&](uint32_t first, const std::vector<uint32_t>&) { restored_offsets.push_back(first); });

  const auto& s = tracker.by_draw_key[1ull];
  check(c1 == 3u && zeroed_offsets.size() == 3u && restored_offsets.empty(),
        "sync_hidden_oids must zero exactly the 3 requested OIDs");
  check(s[0].hidden, "destroyed discount sign oid=3637 must be hidden");
  check(!s[1].hidden, "intact neighbor oid=9001 at 0.4 m must NOT be clipped");
  check(s[2].hidden && !s[3].hidden && !s[4].hidden,
        "barn open state hides closed door oid=12304 while keeping open door oid=12313 & car oid=43809 visible");
  check(s[5].hidden, "large >6mx6mx16m prop oid=55555 must hide cleanly by exact OID");
  check(tracker.point_hidden_xz(100.0f, 12.0f, 200.0f, 1.0f),
        "hidden OID origin must extinguish streetlamp/fixture glow above smashed pole");

  // Barn closes + Rewind restores oid=55555 -> lossless index restore on 12304 & 55555, hide 12313 & 43809.
  zeroed_offsets.clear();
  restored_offsets.clear();
  const size_t c2 = tracker.sync_hidden_oids(
      {3637u, 12313u, 43809u}, {1ull}, lookup, [&](uint32_t first, uint32_t) { zeroed_offsets.push_back(first); },
      [&](uint32_t first, const std::vector<uint32_t>&) { restored_offsets.push_back(first); });
  check(c2 == 4u && zeroed_offsets.size() == 2u && restored_offsets.size() == 2u,
        "barn close + Rewind must hide 2 OIDs and losslessly restore 2 OIDs");
  check(s[0].hidden && !s[1].hidden && !s[2].hidden && s[3].hidden && s[4].hidden && !s[5].hidden,
        "post-transition visibility matches exact guest OID set");

  // Newly streamed draw (save reload / traversal) automatically applies active_hidden_oids in install_spans.
  std::vector<std::pair<uint64_t, std::vector<carview::gpuworld::PropSpan>>> reload_spans;
  reload_spans.push_back({2ull,
                          {make_span(3637u, 673, 100.0f, 10.0f, 200.0f, 1.0f, 2.0f, 1.0f, 0u),
                           make_span(9001u, 900, 100.4f, 10.0f, 200.0f, 0.5f, 3.0f, 0.5f, 6u)}});
  std::unordered_set<uint64_t> uploaded2{2ull};
  size_t reload_zeroed = 0;
  tracker.install_spans(
      reload_spans, uploaded2, [](uint64_t) { return true; }, lookup, [&](uint32_t, uint32_t) { ++reload_zeroed; });
  check(reload_zeroed == 1u && tracker.by_draw_key[2ull][0].hidden && !tracker.by_draw_key[2ull][1].hidden,
        "streamed draw on save reload must auto-hide oid=3637 without clipping oid=9001");
}

void test_legacy_spatial_sphere_clips_neighbor_negative_control() {
  carview::gpuworld::SmashHideTracker tracker;
  std::vector<std::pair<uint64_t, std::vector<carview::gpuworld::PropSpan>>> spans;
  spans.push_back({1ull,
                   {make_span(3637u, 673, 100.0f, 10.0f, 200.0f, 1.0f, 2.0f, 1.0f, 0u),
                    make_span(9001u, 900, 100.4f, 10.0f, 200.0f, 0.5f, 3.0f, 0.5f, 6u)}});
  std::unordered_set<uint64_t> uploaded{1ull};
  auto lookup = [](uint64_t, uint32_t& base) {
    base = 0u;
    return true;
  };
  tracker.install_spans(spans, uploaded, [](uint64_t) { return true; }, lookup, [](uint32_t, uint32_t) {});

  size_t zeroed_calls = 0;
  tracker.hide_near(
      {100.0f, 10.0f, 200.0f}, 2.5f, true, {1ull}, lookup, [&](uint32_t, uint32_t) { ++zeroed_calls; }, true, -1);
  check(zeroed_calls == 2u && tracker.by_draw_key[1ull][1].hidden,
        "negative control 4: legacy spatial sphere collaterally clips neighbor oid=9001");
}

AuditResult audit_incremental_oid_no_stream_cancel_storm(const std::string& race_src, const std::string& async_src) {
  const size_t fn = race_src.find("ShiftRenderContext::poll_frame_world_stream(");
  if (fn == std::string::npos) return {false, "poll_frame_world_stream_missing"};
  const size_t fn_end = race_src.find("build_driving_line_ribbon(", fn);
  const std::string body = (fn_end != std::string::npos) ? race_src.substr(fn, fn_end - fn) : race_src.substr(fn);
  if (body.find("pending_hidden_oid_resync") != std::string::npos ||
      body.find("cancel_async_world_stream()") != std::string::npos) {
    return {false, "oid_hash_stream_cancel_hitch_storm"};
  }
  const size_t sfn = async_src.find("void OpenWorldBackend::set_guest_hidden_oids(");
  if (sfn != std::string::npos) {
    const size_t send = async_src.find("void OpenWorldStreamCache::set_floor_y(", sfn);
    const std::string sbody = (send != std::string::npos) ? async_src.substr(sfn, send - sfn) : async_src.substr(sfn);
    if (sbody.find("has_stream_focus_ = false") != std::string::npos) {
      return {false, "oid_hash_stream_recenter_storm"};
    }
  }
  return {true, {}};
}

AuditResult audit_bounded_prop_spans_and_cache_accounting(const std::string& stream_src, const std::string& cache_src) {
  const size_t fn = stream_src.find("void append_filtered_prop_spans(");
  if (fn == std::string::npos) return {false, "append_filtered_prop_spans_missing"};
  const size_t fn_end = stream_src.find("WorldGeometry build_textured_world", fn);
  const std::string body = (fn_end != std::string::npos) ? stream_src.substr(fn, fn_end - fn) : stream_src.substr(fn);
  if (body.find("kMaxOidSpanIndices") == std::string::npos) {
    return {false, "unbounded_prop_span_memory_leak"};
  }
  const size_t bfn = cache_src.find("unit->approx_bytes =");
  if (bfn == std::string::npos || cache_src.find("prop_spans", bfn) == std::string::npos) {
    return {false, "prop_spans_uncounted_in_render_cache_lru"};
  }
  return {true, {}};
}

void test_oid_hitch_free_and_bounded_memory_contracts() {
  const std::string race_src = read_repo_text("libs/forzatech_render/src/forzatech_race_helpers.cpp");
  const std::string async_src = read_repo_text("libs/world/src/open_world_async_streamer.cpp");
  const std::string stream_src = read_repo_text("apps/carview/showroom_world_stream.cpp") + "\n" +
                                 read_repo_text("apps/carview/render/world_mesh_parallel_build.cpp");
  const std::string cache_src = read_repo_text("apps/carview/render/world_chunk_cache.cpp");

  const auto r1 = audit_incremental_oid_no_stream_cancel_storm(race_src, async_src);
  check(r1.ok, ("incremental OID updates must NOT cancel async world stream or force full recenter (offending: " +
                r1.offending_object + ")")
                   .c_str());
  const auto neg1 = audit_incremental_oid_no_stream_cancel_storm(
      "const drive::Ground* ShiftRenderContext::poll_frame_world_stream() { pending_hidden_oid_resync = true; "
      "scene->cancel_async_world_stream(); }\nvoid build_driving_line_ribbon() {}\n",
      async_src);
  check(!neg1.ok && neg1.offending_object == "oid_hash_stream_cancel_hitch_storm",
        "negative control 5: cancelling world stream on OID hash change must fail naming "
        "oid_hash_stream_cancel_hitch_storm");

  const auto r2 = audit_bounded_prop_spans_and_cache_accounting(stream_src, cache_src);
  check(r2.ok,
        ("PropSpan capture must bound index/extent caps and count saved_indices in render cache LRU (offending: " +
         r2.offending_object + ")")
            .c_str());
  const auto neg2 = audit_bounded_prop_spans_and_cache_accounting(
      "void append_filtered_prop_spans() { if (!has_oid && sp.index_count > 9000u) continue; }\n"
      "WorldGeometry build_textured_world() {}\n",
      "unit->approx_bytes = sizeof(CachedRenderUnit);");
  check(!neg2.ok && neg2.offending_object == "unbounded_prop_span_memory_leak",
        "negative control 6: uncapped has_oid PropSpan must fail naming unbounded_prop_span_memory_leak");
}

}  // namespace

int main() {
  test_structural_contracts_and_negative_controls();
  test_exact_oid_hiding_no_neighbor_clipping_and_large_props();
  test_legacy_spatial_sphere_clips_neighbor_negative_control();
  test_oid_hitch_free_and_bounded_memory_contracts();
  if (g_fail != 0) {
    std::fprintf(stderr, "oid_visibility_ownership_tests: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("oid_visibility_ownership_tests: ALL PASS\n");
  return 0;
}
