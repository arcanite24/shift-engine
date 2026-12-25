// P7 structural ownership & lifecycle tests for world streaming, active visibility,
// and 4-tier OBB PVS-LOD transitions (with mandatory negative controls).
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "fh1data/hex_pvs.h"
#include "fh1data/placements.h"
#include "render/shadow_tree_policy.h"
#include "world/hex_pvs_active_zone.h"
#include "world/open_world_async_streamer.h"
#include "world/streaming_policy.h"
#include "world/world_pvs.h"
#include "world_backend_lod.h"

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

fh1::PvsModelObb make_box_obb(float cx, float cy, float cz_file, float hx, float hy, float hz) {
  fh1::PvsModelObb o{};
  o.values = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, cx, cy, cz_file, hx, hy, hz};
  return o;
}

fh1data::PvszPlacement make_ws_placement(float d0, float d1, float d2) {
  fh1data::PvszPlacement pl{};
  pl.distances = {d0, d1, d2};
  pl.position = {0.0f, 0.0f, 0.0f};
  pl.rotation = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, -1.0f};
  return pl;
}

fh1data::PvszPlacement make_prop_placement(float gx, float gy, float gz, float d0, float d1, float d2) {
  fh1data::PvszPlacement pl{};
  pl.distances = {d0, d1, d2};
  pl.position = {gx, gy, gz};
  pl.rotation = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};
  return pl;
}

// Simulates the coupled CPU gather + GPU pvs_lod_visible + fragment world_fade pipeline
// to detect missing-building visibility gaps and name the offending object.
struct VisibilityAuditResult {
  bool ok = true;
  std::string missing_object;
};

VisibilityAuditResult audit_building_visibility(const fh1::PvsObjectTable& tbl, uint32_t lod0_oid, uint32_t lod1_oid,
                                                const fh1data::PvszPlacement& pl,
                                                const std::array<double, 3>& gather_focus_game,
                                                const std::array<float, 3>& real_eye_game, double travel_margin_m,
                                                float world_fade_lod0_m, float world_fade_band_m,
                                                uint32_t injected_extra_flags) {
  const bool cpu_lod0 = world::pvs_placement_visible_main(tbl, lod0_oid, pl, gather_focus_game, travel_margin_m);
  const bool cpu_lod1 = world::pvs_placement_visible_main(tbl, lod1_oid, pl, gather_focus_game, travel_margin_m);
  const world::PvsLodSpec spec0 = world::build_pvs_lod_spec(tbl, lod0_oid, pl);
  const world::PvsLodSpec spec1 = world::build_pvs_lod_spec(tbl, lod1_oid, pl);

  const bool gpu_lod0 = cpu_lod0 && (!spec0.valid() || world::evaluate_pvs_lod_spec(spec0, real_eye_game));
  const bool gpu_lod1 = cpu_lod1 && (!spec1.valid() || world::evaluate_pvs_lod_spec(spec1, real_eye_game));
  if (!gpu_lod0 && !gpu_lod1) {
    return {false, "nearby_building_lod0"};
  }

  // Check fragment shader competing heuristic world_fade IGN dither (world_frag.glsl:939-942).
  auto frag_discarded_by_world_fade = [&](uint8_t mat_fade, const world::PvsLodSpec& sp) -> bool {
    const uint32_t flags = world::resolve_world_draw_lod_flags(mat_fade, sp.valid()) | injected_extra_flags;
    const float dx = real_eye_game[0] - pl.position[0];
    const float dz = real_eye_game[2] - pl.position[2];
    const float dist = std::hypot(dx, dz);
    const float s = std::clamp((dist - world_fade_lod0_m) / std::max(world_fade_band_m, 1e-3f), 0.0f, 1.0f);
    constexpr uint32_t kLodNear = 128u;
    constexpr uint32_t kLodFar = 256u;
    if ((flags & kLodNear) != 0u && s >= 0.999f) return true;
    if ((flags & kLodFar) != 0u && s <= 0.001f) return true;
    return false;
  };

  const bool vis0 = gpu_lod0 && !frag_discarded_by_world_fade(1u, spec0);
  const bool vis1 = gpu_lod1 && !frag_discarded_by_world_fade(2u, spec1);
  if (!vis0 && !vis1) {
    return {false, "pvs_lod_dither_gap"};
  }
  return {true, {}};
}

void test_prefetch_preserves_nearby_building_lod0() {
  fh1::PvsObjectTable tbl{};
  tbl.model_lists_zero_based = false;
  tbl.model_obbs.push_back(make_box_obb(0.0f, 5.0f, 0.0f, 6.0f, 5.0f, 6.0f));  // mid 1 (LOD0)
  tbl.model_obbs.push_back(make_box_obb(0.0f, 5.0f, 0.0f, 6.0f, 5.0f, 6.0f));  // mid 2 (LOD1)

  fh1::PvsObject o0{};
  o0.member = 1u;
  o0.field_6 = static_cast<uint16_t>(world::pvs_flags::kLod0);
  fh1::PvsObject o1{};
  o1.member = 2u;
  o1.field_6 = static_cast<uint16_t>(world::pvs_flags::kLod1 | world::pvs_flags::kLod2);
  tbl.objects = {o0, o1};

  // Building at origin with d0=20m, d1=180m, d2=500m; gather center prefetched +140m ahead
  // while player drives +72m recenter envelope (worst-case 212m from gather center).
  const auto pl = make_prop_placement(0.0f, 0.0f, 0.0f, 20.0f, 180.0f, 500.0f);
  const world::StreamingPolicy pol = world::streaming_policy_for_tier(world::StreamingTier::kStandard, 16384u);
  const double margin = world::effective_pvs_travel_margin(pol);

  // At +140m prefetch lead, player is still at X=0 (dist=0m < d0=20m): LOD0 MUST stay resident.
  const auto r_prefetch =
      audit_building_visibility(tbl, 0u, 1u, pl, {140.0, 2.0, 0.0}, {0.0f, 2.0f, 0.0f}, margin, 420.0f, 80.0f, 0u);
  check(r_prefetch.ok, "nearby building LOD0 must remain visible under +140m prefetch lead");

  // Worst-case +212m (prefetch + recenter): LOD0 MUST still remain resident.
  const auto r_envelope =
      audit_building_visibility(tbl, 0u, 1u, pl, {212.0, 2.0, 0.0}, {0.0f, 2.0f, 0.0f}, margin, 420.0f, 80.0f, 0u);
  check(r_envelope.ok, "nearby building LOD0 must remain visible across prefetch+recenter travel");

  // NEGATIVE CONTROL 1: deliberately shrink travel margin to 50m -> audit MUST fail and name nearby_building_lod0.
  const auto neg1 =
      audit_building_visibility(tbl, 0u, 1u, pl, {140.0, 2.0, 0.0}, {0.0f, 2.0f, 0.0f}, 50.0, 420.0f, 80.0f, 0u);
  check(!neg1.ok && neg1.missing_object == "nearby_building_lod0",
        "negative control 1: undersized travel margin must fail and name nearby_building_lod0");
}

void test_pvs_lod_no_competing_world_fade_dither() {
  fh1::PvsObjectTable tbl{};
  tbl.model_lists_zero_based = false;
  tbl.model_obbs.push_back(make_box_obb(0.0f, 5.0f, 0.0f, 8.0f, 6.0f, 8.0f));
  tbl.model_obbs.push_back(make_box_obb(0.0f, 5.0f, 0.0f, 8.0f, 6.0f, 8.0f));

  fh1::PvsObject o0{};
  o0.member = 1u;
  o0.field_6 = static_cast<uint16_t>(world::pvs_flags::kLod0);
  fh1::PvsObject o1{};
  o1.member = 2u;
  o1.field_6 = static_cast<uint16_t>(world::pvs_flags::kLod1 | world::pvs_flags::kLod2);
  tbl.objects = {o0, o1};

  // Building with retail d0=120m, d1=350m, d2=800m viewed from 160m under Ultra world_fade=420m:
  // GPU selects LOD1 (120 <= 160 < 350). Competing kFlagLodFar would discard 100% of LOD1 pixels!
  const auto pl = make_prop_placement(0.0f, 0.0f, 0.0f, 120.0f, 350.0f, 800.0f);
  const auto r_mid =
      audit_building_visibility(tbl, 0u, 1u, pl, {160.0, 2.0, 0.0}, {160.0f, 2.0f, 0.0f}, 350.0, 420.0f, 80.0f, 0u);
  check(r_mid.ok, "PVS-LOD building at 160m (d0=120m, world_fade=420m) must not be discarded by heuristic world_fade");
  check(world::resolve_world_draw_lod_flags(2u, /*has_pvs_lod=*/true) == 0u,
        "PVS-LOD governed draw must clear competing kFlagLodNear/Far/One");
  check(world::resolve_world_draw_lod_flags(2u, /*has_pvs_lod=*/false) == 256u,
        "non-PVS fallback draw retains kFlagLodFar");

  // NEGATIVE CONTROL 2: deliberately inject kFlagLodFar (256) onto the PVS-LOD draw -> MUST fail & name gap.
  const auto neg2 =
      audit_building_visibility(tbl, 0u, 1u, pl, {160.0, 2.0, 0.0}, {160.0f, 2.0f, 0.0f}, 350.0, 420.0f, 80.0f, 256u);
  check(!neg2.ok && neg2.missing_object == "pvs_lod_dither_gap",
        "negative control 2: injected kFlagLodFar on PVS-LOD draw must fail and name pvs_lod_dither_gap");
}

void test_multi_oid_world_lod_spec_preservation() {
  world::PvszStreamWork work{};
  // Case A: Restricted LOD1 OID followed by an always-visible (_NoLOD / invalid spec) OID on mid=77.
  world::PvsLodSpec restricted{};
  restricted.obb_center_game = {0.0f, 0.0f, 0.0f};
  restricted.obb_axis0_game = {1.0f, 0.0f, 0.0f};
  restricted.obb_axis1_game = {0.0f, 1.0f, 0.0f};
  restricted.obb_half_ext = {10.0f, 10.0f, 10.0f};
  restricted.d0_sq = 100.0f * 100.0f;
  restricted.d1_sq = 300.0f * 300.0f;
  restricted.d2_sq = 600.0f * 600.0f;
  restricted.pvs_flags = world::pvs_flags::kLod1 | 1u;

  work.record_world_lod_spec(77u, restricted);
  work.record_world_lod_spec(77u, world::PvsLodSpec{});  // always-visible OID
  check(work.world_lod_specs.find(77u) == work.world_lod_specs.end(),
        "always-visible OID on world mid=77 must clear restricted PvsLodSpec");

  // Reverse order: always-visible first, restricted second -> must stay unguarded.
  work.record_world_lod_spec(78u, world::PvsLodSpec{});
  work.record_world_lod_spec(78u, restricted);
  check(work.world_lod_specs.find(78u) == work.world_lod_specs.end(),
        "restricted OID must not override prior always-visible OID on world mid=78");

  // Case B: Two spatially distinct OBBs (250m apart) sharing world mid=79 -> must promote to unguarded
  // so instance B is never culled by instance A's OBB.
  world::PvsLodSpec inst_b = restricted;
  inst_b.obb_center_game = {250.0f, 0.0f, 0.0f};
  work.record_world_lod_spec(79u, restricted);
  work.record_world_lod_spec(79u, inst_b);
  check(work.world_lod_specs.find(79u) == work.world_lod_specs.end(),
        "two distinct OBBs on same world mid=79 must not cull instance B using instance A's OBB");

  // Case C: Identical OBB center sharing world mid=80 with LOD0 + LOD1 -> safely unioned.
  world::PvsLodSpec same_lod0 = restricted;
  same_lod0.pvs_flags = world::pvs_flags::kLod0 | 1u;
  work.record_world_lod_spec(80u, same_lod0);
  work.record_world_lod_spec(80u, restricted);
  auto it80 = work.world_lod_specs.find(80u);
  check(it80 != work.world_lod_specs.end() &&
            (it80->second.pvs_flags & (world::pvs_flags::kLod0 | world::pvs_flags::kLod1)) ==
                (world::pvs_flags::kLod0 | world::pvs_flags::kLod1),
        "co-located LOD0+LOD1 OIDs on same world mid=80 union flags cleanly");

  // Case D: Active-zone (ring 0) LOD1 guard on mid=81 must NOT be erased by a ring > 0 neighbor
  // referencing mid=81 without LOD guard (prevents coarse plaza shell from drawing over LOD0 stripes).
  work.record_world_lod_spec(81u, restricted, /*from_active_zone=*/true);
  work.record_world_lod_spec(81u, world::PvsLodSpec{}, /*from_active_zone=*/false);
  auto it81 = work.world_lod_specs.find(81u);
  check(it81 != work.world_lod_specs.end() && (it81->second.pvs_flags & world::pvs_flags::kLod1) != 0u &&
            (it81->second.pvs_flags & world::pvs_flags::kLod0) == 0u,
        "ring>0 unguarded OID must not erase ring-0 active-zone LOD1 guard on world mid=81");
}

void test_route_lifecycle_filtering() {
  fh1data::PvszPlacement race42 = make_ws_placement(100.0f, 300.0f, 600.0f);
  race42.has_extra = true;
  race42.routes = {42u};
  fh1data::PvszPlacement freeroam_only = make_ws_placement(100.0f, 300.0f, 600.0f);
  freeroam_only.has_extra = true;
  freeroam_only.routes = {0u};

  // Race 42 entered: race42 barriers visible, freeroam-only props hidden.
  check(race42.shown_on_route(42), "race 42 barrier visible on route 42");
  check(!freeroam_only.shown_on_route(42), "freeroam-only prop hidden on route 42");
  // Race exited back to free roam (route 0): race42 barriers gone, freeroam props restored.
  check(!race42.shown_on_route(0), "race 42 barrier cleared on return to free roam (route 0)");
  check(freeroam_only.shown_on_route(0), "freeroam prop restored on route 0");
}

void test_asymmetric_far_margin_keeps_far_lod1_unloaded_at_origin() {
  // Festival_Road_001_LOD01 (d0=300m, kLod1|kLod2|kCullPastD2) must NOT be streamed at dist=0m
  // even when near-side travel margin is >= 332m to protect LOD0 behind prefetch lead.
  fh1::PvsObjectTable tbl;
  tbl.model_lists_zero_based = false;
  tbl.objects.resize(2u);
  tbl.objects[0].member = 1u;
  tbl.objects[0].field_6 = static_cast<uint16_t>(world::pvs_flags::kLod0 | world::pvs_flags::kCullPastD2 | 1u);
  tbl.objects[1].member = 2u;
  tbl.objects[1].field_6 =
      static_cast<uint16_t>(world::pvs_flags::kLod1 | world::pvs_flags::kLod2 | world::pvs_flags::kCullPastD2 | 1u);
  tbl.model_obbs.push_back(make_box_obb(0.0f, 0.0f, 0.0f, 100.0f, 5.0f, 60.0f));
  tbl.model_obbs.push_back(make_box_obb(0.0f, 0.0f, 0.0f, 100.0f, 5.0f, 60.0f));

  const fh1data::PvszPlacement pl = make_ws_placement(300.0f, 600.0f, 1200.0f);
  const world::StreamingPolicy pol = world::streaming_policy_for_tier(world::StreamingTier::kStandard, 16384u);
  const double travel_m = world::effective_pvs_travel_margin(pol);
  const std::array<double, 3> focus_at_plaza{0.0, 1.5, 0.0};
  check(world::pvs_placement_visible_main(tbl, 0u, pl, focus_at_plaza, travel_m),
        "Festival_Road LOD00 must stay visible at dist=0m");
  check(!world::pvs_placement_visible_main(tbl, 1u, pl, focus_at_plaza, travel_m),
        "Festival_Road LOD01 (d0=300m) must remain unloaded at dist=0m despite 332m near-side margin");
}

std::string read_repo_text(const char* rel_path) {
  const auto p = std::filesystem::path(__FILE__).parent_path().parent_path() / rel_path;
  std::ifstream ifs(p, std::ios::binary);
  if (!ifs) return {};
  std::ostringstream oss;
  oss << ifs.rdbuf();
  return oss.str();
}

struct ArenaAabbAuditResult {
  bool ok = true;
  std::string offending_object;
};

ArenaAabbAuditResult audit_world_arena_source(const std::string& src) {
  const size_t fn = src.find("Showroom::place_world_arena(");
  if (fn == std::string::npos) return {false, "place_world_arena_missing"};
  const size_t fn_end = src.find("void Showroom::install_world_prop_spans(", fn);
  const std::string body = (fn_end != std::string::npos) ? src.substr(fn, fn_end - fn) : src.substr(fn);
  if (body.find("d.box_min[k] += d.shift") != std::string::npos ||
      body.find("d.box_max[k] += d.shift") != std::string::npos) {
    return {false, "mid=11562_aabb_double_shift"};
  }
  const size_t omit_pos = body.find("if (!known && !can_copy_staged(d, staged_first[i]))");
  if (omit_pos != std::string::npos) {
    const std::string branch = body.substr(omit_pos, std::min<size_t>(260u, body.size() - omit_pos));
    if (branch.find("d.vertex_count = d.index_count = 0") != std::string::npos) {
      return {false, "omit_live_verts_silent_zero"};
    }
  }
  return {true, ""};
}

ArenaAabbAuditResult audit_world_stream_source(const std::string& src) {
  const size_t fn = src.find("Showroom::submit_pending_world_upload(");
  if (fn == std::string::npos) return {false, "submit_pending_world_upload_missing"};
  const size_t fn_end = src.find("bool Showroom::begin_world(", fn);
  const std::string body = (fn_end != std::string::npos) ? src.substr(fn, fn_end - fn) : src.substr(fn);
  if (body.find("d.box_min[k] -= d.shift") != std::string::npos ||
      body.find("d.box_max[k] -= d.shift") != std::string::npos) {
    return {false, "mid=11562_aabb_stale_undo_shift"};
  }
  return {true, ""};
}

void test_world_arena_aabb_no_double_shift() {
  const std::string src = read_repo_text("apps/carview/showroom_world_gpu.cpp");
  check(!src.empty(), "read apps/carview/showroom_world_gpu.cpp");
  const auto res = audit_world_arena_source(src);
  check(res.ok, ("place_world_arena must not double-shift box_min/max or silently zero omitted draws (offending: " +
                 res.offending_object + ")")
                    .c_str());

  const std::string stream_src = read_repo_text("apps/carview/showroom_world_stream.cpp");
  check(!stream_src.empty(), "read apps/carview/showroom_world_stream.cpp");
  const auto sres = audit_world_stream_source(stream_src);
  check(sres.ok, ("submit_pending_world_upload must not subtract d.shift from box_min/max (offending: " +
                  sres.offending_object + ")")
                     .c_str());

  // Negative control 1: inject double-shift on mid=11562 and confirm audit fails naming it.
  const std::string bad_src =
      "bool Showroom::place_world_arena() {\n"
      "  d.shift[0] = float(rd->origin_x - st.origin_x);\n"
      "  for (int k = 0; k < 3; k += 2) d.box_min[k] += d.shift[k / 2], d.box_max[k] += d.shift[k / 2];\n"
      "}\nvoid Showroom::install_world_prop_spans() {}\n";
  const auto neg = audit_world_arena_source(bad_src);
  check(!neg.ok && neg.offending_object == "mid=11562_aabb_double_shift",
        "negative control: double-shifting box_min/max must fail and name mid=11562_aabb_double_shift");

  // Negative control 2: inject stale -= d.shift undo in submit_pending_world_upload -> must fail naming it.
  const std::string bad_stream_src =
      "bool Showroom::submit_pending_world_upload() {\n"
      "  for (int k = 0; k < 3; k += 2) { d.box_min[k] -= d.shift[k / 2]; d.box_max[k] -= d.shift[k / 2]; }\n"
      "}\nbool Showroom::begin_world() {}\n";
  const auto neg_undo = audit_world_stream_source(bad_stream_src);
  check(!neg_undo.ok && neg_undo.offending_object == "mid=11562_aabb_stale_undo_shift",
        "negative control: stale -= d.shift undo must fail and name mid=11562_aabb_stale_undo_shift");

  // Verify StaticDrawMergeKey includes pvs_lod_hash so non-arena merging never conflates OBB LOD specs.
  const std::string cache_src = read_repo_text("apps/carview/render/world_chunk_cache.cpp");
  check(cache_src.find("pvs_lod_hash") != std::string::npos,
        "world_chunk_cache.cpp StaticDrawMergeKey must include pvs_lod_hash");
}

struct RoadSwapAuditResult {
  bool ok = true;
  std::string offending_object;
};

RoadSwapAuditResult audit_road_swap_fade_source(const std::string& src) {
  const size_t fn = src.find("Showroom::record_world_textured(");
  if (fn == std::string::npos) return {false, "record_world_textured_missing"};
  const std::string body = src.substr(fn);
  if (body.find("push.uv0[3] = swap;") != std::string::npos) {
    return {false, "road_line_swap_fade_flicker"};
  }
  if (body.find("push.uv0[3] = draw_swap;") == std::string::npos) {
    return {false, "road_line_missing_draw_swap"};
  }
  return {true, ""};
}

void test_blended_road_lines_no_swap_fade_flicker() {
  const std::string src = read_repo_text("apps/carview/showroom_draw.cpp");
  check(!src.empty(), "read apps/carview/showroom_draw.cpp");
  const auto res = audit_road_swap_fade_source(src);
  check(res.ok, ("record_world_textured must use per-draw draw_swap so resident road markings do not fade-flicker "
                 "(offending: " +
                 res.offending_object + ")")
                    .c_str());

  // Negative control: passing raw global swap onto push.uv0[3] must fail naming road_line_swap_fade_flicker.
  const std::string bad_src =
      "void Showroom::record_world_textured() {\n"
      "  push.uv0[3] = swap;\n"
      "}\n";
  const auto neg = audit_road_swap_fade_source(bad_src);
  check(!neg.ok && neg.offending_object == "road_line_swap_fade_flicker",
        "negative control: raw push.uv0[3] = swap must fail and name road_line_swap_fade_flicker");
}

struct OidVisibilityAudit {
  bool ok = true;
  std::string offending_object;
};

OidVisibilityAudit audit_freeroam_booth_visibility(const std::vector<uint32_t>* hidden_oids) {
  constexpr uint32_t kExhibitionFest001Oid = 6564u;
  constexpr uint32_t kVisibleRoadOid = 6565u;
  if (!world::OpenWorldStreamCache::is_oid_hidden(hidden_oids, kExhibitionFest001Oid)) {
    return {false, "oid=6564_EXHIBITION_FEST_001"};
  }
  if (world::OpenWorldStreamCache::is_oid_hidden(hidden_oids, kVisibleRoadOid)) {
    return {false, "oid=6565_false_positive"};
  }
  return {true, ""};
}

void test_guest_hidden_oids_filter_and_pending_world_cancel() {
  // 1. Authoritative TU4 hidden OID set suppresses oid=6564 (EXHIBITION_FEST_001, routes=[0]) in Free Roam.
  const std::vector<uint32_t> hidden = {1144u, 6564u, 9509u};
  const auto ok_res = audit_freeroam_booth_visibility(&hidden);
  check(ok_res.ok,
        ("TU4 hidden OID filter must suppress oid=6564 (offending: " + ok_res.offending_object + ")").c_str());

  // Negative control: empty hidden OID set leaks oid=6564_EXHIBITION_FEST_001.
  const std::vector<uint32_t> empty_hidden{};
  const auto neg_res = audit_freeroam_booth_visibility(&empty_hidden);
  check(!neg_res.ok && neg_res.offending_object == "oid=6564_EXHIBITION_FEST_001",
        "negative control: empty hidden OID set must fail naming oid=6564_EXHIBITION_FEST_001");

  // 2. Verify SceneHost::cancel_async_world_stream cancels Showroom::pending_world_ on route switch.
  const std::string async_src = read_repo_text("apps/carview/render/scene_host_async_world.cpp");
  const size_t fn = async_src.find("void SceneHost::cancel_async_world_stream()");
  const size_t fn_end = async_src.find("void SceneHost::shutdown_async_world_stream()", fn);
  const std::string body =
      (fn != std::string::npos && fn_end != std::string::npos) ? async_src.substr(fn, fn_end - fn) : std::string{};
  check(body.find("cancel_pending_world()") != std::string::npos,
        "cancel_async_world_stream must cancel Showroom::pending_world_ to prevent stale_race_pending_world swap");
}

struct GpuTableAbaAudit {
  bool ok = true;
  std::string offending_object;
};

GpuTableAbaAudit audit_world_gpu_aba_source(const std::string& world_gpu_src, const std::string& pvs_gpu_h) {
  const size_t fn = world_gpu_src.find("bool WorldGpu::set_table(");
  if (fn == std::string::npos) return {false, "world_gpu_set_table_missing"};
  const size_t fn_end = world_gpu_src.find("void WorldGpu::set_pvs_lods(", fn);
  const std::string body =
      (fn_end != std::string::npos) ? world_gpu_src.substr(fn, fn_end - fn) : world_gpu_src.substr(fn);
  if (body.find("bound_table_gen") == std::string::npos || body.find("table_buf_gen") == std::string::npos) {
    return {false, "world_gpu_table_aba_handle_reuse"};
  }
  if (pvs_gpu_h.find("buffer_generation()") == std::string::npos) {
    return {false, "world_pvs_lod_aba_handle_reuse"};
  }
  return {true, ""};
}

GpuTableAbaAudit audit_world_mat_ssbo_source(const std::string& mat_src) {
  if (mat_src.find("VkDescriptorBufferInfo mat_info{mat_buf, 0, VK_WHOLE_SIZE};") != std::string::npos) {
    return {false, "world_mat_ssbo_odd_frame_slot0_stale"};
  }
  if (mat_src.find("world_mat_buf_.cap *") == std::string::npos && mat_src.find("mat_off") == std::string::npos) {
    return {false, "world_mat_ssbo_missing_per_slot_offset"};
  }
  return {true, ""};
}

GpuTableAbaAudit audit_static_merge_key_source(const std::string& cache_src) {
  const size_t fn = cache_src.find("StaticDrawMergeKey make_static_merge_key(");
  if (fn == std::string::npos) return {false, "make_static_merge_key_missing"};
  const size_t fn_end = cache_src.find("struct MergeSourceRef", fn);
  const std::string body = (fn_end != std::string::npos) ? cache_src.substr(fn, fn_end - fn) : cache_src.substr(fn);
  if (body.find("mat_consts") == std::string::npos || body.find("cubemap") == std::string::npos) {
    return {false, "static_merge_key_material_collision"};
  }
  return {true, ""};
}

void test_world_gpu_aba_and_mat_ssbo_contracts() {
  const std::string wg_src = read_repo_text("apps/carview/world_gpu.cpp");
  const std::string pvs_h = read_repo_text("apps/carview/render/world_pvs_gpu.h");
  const std::string mat_src = read_repo_text("apps/carview/render/showroom_world_materials.cpp");
  const std::string cache_src = read_repo_text("apps/carview/render/world_chunk_cache.cpp");

  const auto r1 = audit_world_gpu_aba_source(wg_src, pvs_h);
  check(r1.ok, ("WorldGpu descriptor updates must use monotonic buffer generations against ABA VkBuffer reuse "
                "(offending: " +
                r1.offending_object + ")")
                   .c_str());
  const auto neg1 = audit_world_gpu_aba_source(
      "bool WorldGpu::set_table() { if (next.bound_table != next.table.buffer) {} }\nvoid WorldGpu::set_pvs_lods() "
      "{}\n",
      "class WorldPvsLodGpuBuffer { VkBuffer buffer() const; };");
  check(!neg1.ok && neg1.offending_object == "world_gpu_table_aba_handle_reuse",
        "negative control: raw VkBuffer handle comparison in WorldGpu::set_table must fail naming "
        "world_gpu_table_aba_handle_reuse");
  const auto neg1b = audit_world_gpu_aba_source(
      "bool WorldGpu::set_table() { next.table_buf_gen++; if (next.bound_table_gen != next.table_buf_gen) {} }\n"
      "void WorldGpu::set_pvs_lods() {}\n",
      "class WorldPvsLodGpuBuffer { VkBuffer buffer() const; };");
  check(!neg1b.ok && neg1b.offending_object == "world_pvs_lod_aba_handle_reuse",
        "negative control: missing buffer_generation() in WorldPvsLodGpuBuffer must fail naming "
        "world_pvs_lod_aba_handle_reuse");

  const auto r2 = audit_world_mat_ssbo_source(mat_src);
  check(r2.ok, ("WorldMaterialGpu SSBO must bind per-frame slot offset and sync both slots (offending: " +
                r2.offending_object + ")")
                   .c_str());
  const auto neg2 = audit_world_mat_ssbo_source(
      "void Showroom::write_world_mat_bindings() { VkDescriptorBufferInfo mat_info{mat_buf, 0, VK_WHOLE_SIZE}; }");
  check(!neg2.ok && neg2.offending_object == "world_mat_ssbo_odd_frame_slot0_stale",
        "negative control: slot-0-only binding must fail naming world_mat_ssbo_odd_frame_slot0_stale");

  const auto r3 = audit_static_merge_key_source(cache_src);
  check(r3.ok,
        ("StaticDrawMergeKey must include mat_consts and cubemap (offending: " + r3.offending_object + ")").c_str());
  const auto neg3 = audit_static_merge_key_source(
      "StaticDrawMergeKey make_static_merge_key() { k.blend = d.blend; return k; }\nstruct MergeSourceRef {};\n");
  check(!neg3.ok && neg3.offending_object == "static_merge_key_material_collision",
        "negative control: omitting mat_consts/cubemap from StaticDrawMergeKey must fail naming "
        "static_merge_key_material_collision");
}

GpuTableAbaAudit audit_collision_commit_source(const std::string& col_src, const std::string& async_src) {
  const size_t fn = col_src.find("OpenWorldBackend::commit_collision_snapshot");
  if (fn == std::string::npos) return {false, "commit_collision_snapshot_missing"};
  const size_t fn_end = col_src.find("\n}", fn);
  const std::string body = (fn_end != std::string::npos) ? col_src.substr(fn, fn_end - fn) : col_src.substr(fn);
  if (body.find("collision_.set_ground(") != std::string::npos ||
      body.find("collision_.swap_ground(") == std::string::npos) {
    return {false, "collision_commit_sync_bvh_destroy"};
  }
  const size_t poll = async_src.find("collision_in_flight && async_world_->collision_future.valid()");
  if (poll == std::string::npos) return {false, "poll_collision_commit_missing"};
  const size_t poll_end = async_src.find("async_world_->in_flight", poll);
  const std::string pbody =
      (poll_end != std::string::npos) ? async_src.substr(poll, poll_end - poll) : async_src.substr(poll);
  if (pbody.find("defer_dispose") == std::string::npos && pbody.find("dispose_collision") == std::string::npos) {
    return {false, "collision_commit_render_thread_drop"};
  }
  return {true, ""};
}

void test_collision_commit_offthread_bvh_disposal() {
  const std::string col_src = read_repo_text("libs/world/src/collision_residency.cpp");
  const std::string async_src = read_repo_text("apps/carview/render/scene_host_async_world.cpp");
  const auto r = audit_collision_commit_source(col_src, async_src);
  check(r.ok, ("commit_collision_snapshot must swap old MeshGround BVH and dispose off-thread (offending: " +
               r.offending_object + ")")
                  .c_str());
  const auto neg_sync = audit_collision_commit_source(
      "bool OpenWorldBackend::commit_collision_snapshot() { collision_.set_ground(std::move(s)); return true;\n}\n",
      "if (async_world_->collision_in_flight && async_world_->collision_future.valid()) { defer_dispose(); }\n"
      "if (async_world_->in_flight) {}\n");
  check(!neg_sync.ok && neg_sync.offending_object == "collision_commit_sync_bvh_destroy",
        "negative control: synchronous collision_.set_ground must fail naming collision_commit_sync_bvh_destroy");
  const auto neg_drop = audit_collision_commit_source(
      "bool OpenWorldBackend::commit_collision_snapshot() { s.ground = "
      "collision_.swap_ground(std::move(s.ground));\n}\n",
      "if (async_world_->collision_in_flight && async_world_->collision_future.valid()) { commit(); }\n"
      "if (async_world_->in_flight) {}\n");
  check(!neg_drop.ok && neg_drop.offending_object == "collision_commit_render_thread_drop",
        "negative control: missing defer_dispose on AsyncCollisionResult must fail naming "
        "collision_commit_render_thread_drop");
}

GpuTableAbaAudit audit_slice_b_contracts_source(const std::string& async_src, const std::string& upload_src,
                                                const std::string& render_src) {
  const size_t tp = async_src.find("if (demand.is_teleport)");
  if (tp == std::string::npos) return {false, "teleport_branch_missing"};
  const size_t tp_end = async_src.find("bool launched = false;", tp);
  const std::string tp_body = (tp_end != std::string::npos) ? async_src.substr(tp, tp_end - tp) : async_src.substr(tp);
  if (tp_body.find("in_flight = false") == std::string::npos ||
      tp_body.find("make_shared<std::atomic<bool>>(false)") == std::string::npos) {
    return {false, "teleport_blocked_by_cancelled_gather"};
  }
  if (async_src.find("kMaxRequiredTexWaitFrames") != std::string::npos ||
      (async_src.find("16u") != std::string::npos && async_src.find("max_wait = far_jump ?") != std::string::npos)) {
    return {false, "far_jump_untextured_swap_premature"};
  }
  const bool has_wall_wait =
      async_src.find("kMaxFarJumpTexWaitMs = 5000.0") != std::string::npos &&
      async_src.find("kMaxRequiredTexWaitMs = 4000.0") != std::string::npos &&
      async_src.find("should_defer_world_swap(") != std::string::npos &&
      async_src.find("far_jump ? kMaxFarJumpTexWaitMs : kMaxRequiredTexWaitMs") != std::string::npos;
  if (!has_wall_wait) return {false, "far_jump_wait_missing"};
  if (upload_src.find("kMaxTexturesPerFrame = 32") == std::string::npos) {
    return {false, "far_jump_untextured_swap_premature"};
  }
  if (render_src.find("parallel_for") == std::string::npos ||
      render_src.find("prefetch_parallel") == std::string::npos) {
    return {false, "prime_world_textures_single_threaded"};
  }
  return {true, ""};
}

void test_slice_b_startup_teleport_texture_contracts() {
  const std::string async_src = read_repo_text("apps/carview/render/scene_host_async_world.cpp");
  const std::string upload_src =
      read_repo_text("apps/carview/showroom_upload.cpp") + read_repo_text("apps/carview/render/pgeo_tex_async.h");
  const std::string render_src = read_repo_text("apps/carview/titles/shared/world_backend_render_source.cpp");
  const auto r = audit_slice_b_contracts_source(async_src, upload_src, render_src);
  check(r.ok, ("Slice B startup/teleport non-blocking & texture residency contracts must hold (offending: " +
               r.offending_object + ")")
                  .c_str());
  const std::string kWallWait =
      "constexpr double kMaxRequiredTexWaitMs = 4000.0; constexpr double kMaxFarJumpTexWaitMs = 5000.0;\n"
      "should_defer_world_swap(queued, 32u, pending, waited, far_jump ? kMaxFarJumpTexWaitMs : "
      "kMaxRequiredTexWaitMs);\n";
  const auto neg_tp = audit_slice_b_contracts_source(
      "if (demand.is_teleport) { cancel_flag->store(true); }\nbool launched = false;\n" + kWallWait,
      "constexpr uint32_t kMaxTexturesPerFrame = 32;\n", "prefetch_parallel parallel_for");
  check(!neg_tp.ok && neg_tp.offending_object == "teleport_blocked_by_cancelled_gather",
        "negative control: teleport without detaching cancelled gather must fail naming "
        "teleport_blocked_by_cancelled_gather");
  const auto neg_fj = audit_slice_b_contracts_source(
      "if (demand.is_teleport) { in_flight = false; std::make_shared<std::atomic<bool>>(false); }\nbool launched = "
      "false;\n"
      "const size_t max_wait = far_jump ? 16u : 24u;\n",
      "constexpr uint32_t kMaxTexturesPerFrame = 16;\n", "prefetch_parallel parallel_for");
  check(!neg_fj.ok && neg_fj.offending_object == "far_jump_untextured_swap_premature",
        "negative control: 16-frame far_jump wait / 16-tex pump must fail naming far_jump_untextured_swap_premature");
  const auto neg_fc = audit_slice_b_contracts_source(
      "if (demand.is_teleport) { in_flight = false; std::make_shared<std::atomic<bool>>(false); }\nbool launched = "
      "false;\n"
      "constexpr size_t kMaxRequiredTexWaitFrames = 60u;\n",
      "constexpr uint32_t kMaxTexturesPerFrame = 32;\n", "prefetch_parallel parallel_for");
  check(!neg_fc.ok && neg_fc.offending_object == "far_jump_untextured_swap_premature",
        "negative control: frame-count-only 60-frame wait must fail naming far_jump_untextured_swap_premature");
  const auto neg_st = audit_slice_b_contracts_source(
      "if (demand.is_teleport) { in_flight = false; std::make_shared<std::atomic<bool>>(false); }\nbool launched = "
      "false;\n" +
          kWallWait,
      "constexpr uint32_t kMaxTexturesPerFrame = 32;\n", "single threaded resolve");
  check(!neg_st.ok && neg_st.offending_object == "prime_world_textures_single_threaded",
        "negative control: single-threaded world texture decode must fail naming prime_world_textures_single_threaded");
}

GpuTableAbaAudit audit_slice_c_hitch_free_source(const std::string& sh_src, const std::string& car_src) {
  const size_t fn = sh_src.find("ForzaTechShScenarios::load_sh_probe_for");
  if (fn == std::string::npos) return {false, "sh_probe_loader_missing"};
  const size_t fn_end = sh_src.find("ForzaTechShScenarios::apply_frame", fn);
  const std::string body = (fn_end != std::string::npos) ? sh_src.substr(fn, fn_end - fn) : sh_src.substr(fn);
  if (body.find("bin_archive_->read(") != std::string::npos ||
      body.find("vfs_bin_zip_->read_member(") != std::string::npos) {
    return {false, "tod_lut_sync_sh_zip_read_on_render_thread"};
  }
  if (body.find("enqueue_sh_tile") == std::string::npos) {
    return {false, "tod_lut_missing_async_sh_worker"};
  }
  const size_t rc = car_src.find("Showroom::upload_reloaded_car_gpu");
  if (rc == std::string::npos) return {false, "reload_car_gpu_missing"};
  const size_t rc_end = car_src.find("std::vector<GpuTexture> new_gpu_textures", rc);
  const std::string rc_body = (rc_end != std::string::npos) ? car_src.substr(rc, rc_end - rc) : car_src.substr(rc);
  if (rc_body.find("r_.upload_buffer(vertices_") != std::string::npos &&
      rc_body.find("r_.upload_buffer(indices_") != std::string::npos) {
    return {false, "car_reload_dual_sync_vb_ib_upload"};
  }
  return {true, ""};
}

void test_slice_c_async_sh_and_batched_car_reload() {
  const std::string sh_src = read_repo_text("libs/forzatech_render/src/forzatech_sh_scenarios.cpp");
  const std::string car_src = read_repo_text("apps/carview/showroom_car_state.cpp");
  const auto r = audit_slice_c_hitch_free_source(sh_src, car_src);
  check(r.ok,
        ("Slice C render-thread hitch-free SH & car reload contracts must hold (offending: " + r.offending_object + ")")
            .c_str());
  const auto neg_sh = audit_slice_c_hitch_free_source(
      "bool ForzaTechShScenarios::load_sh_probe_for() { bin_archive_->read(m); }\n"
      "void ForzaTechShScenarios::apply_frame() {}\n",
      "bool Showroom::upload_reloaded_car_gpu() { submit_once(); }\nstd::vector<GpuTexture> new_gpu_textures;\n");
  check(!neg_sh.ok && neg_sh.offending_object == "tod_lut_sync_sh_zip_read_on_render_thread",
        "negative control: sync bin_archive_->read in load_sh_probe_for must fail naming "
        "tod_lut_sync_sh_zip_read_on_render_thread");
  const auto neg_car = audit_slice_c_hitch_free_source(
      "bool ForzaTechShScenarios::load_sh_probe_for() { enqueue_sh_tile(idx); }\n"
      "void ForzaTechShScenarios::apply_frame() {}\n",
      "bool Showroom::upload_reloaded_car_gpu() { r_.upload_buffer(vertices_); r_.upload_buffer(indices_); }\n"
      "std::vector<GpuTexture> new_gpu_textures;\n");
  check(!neg_car.ok && neg_car.offending_object == "car_reload_dual_sync_vb_ib_upload",
        "negative control: separate VB and IB r_.upload_buffer calls must fail naming "
        "car_reload_dual_sync_vb_ib_upload");
}

GpuTableAbaAudit audit_slice6b_source(const std::string& sh, const std::string& cull, const std::string& frag,
                                      const std::string& vert, const std::string& tvert) {
  if (sh.find("moved2 > 1024.0f") != std::string::npos) return {false, "shadow_tree_32m_snap"};
  if (sh.find("visible_or_corridor ? 0.35f") != std::string::npos) return {false, "shadow_tree_frustum_reshuffle"};
  if (sh.find("kShadowTreeCutoutFlags") == std::string::npos) return {false, "shadow_tree_missing_075_flag"};
  if (sh.find("cutout_grid.covered(") == std::string::npos) return {false, "shadow_tree_double_cast_or_onm"};
  if (cull.find("pvs_lod_crossfade(") == std::string::npos || cull.find("pvs_fade_mode << 28u") == std::string::npos)
    return {false, "pvs_lod_binary_cull_pop"};
  if (frag.find("has_pvs_dither") == std::string::npos ||
      frag.find("if (!is_proc_veg && (flags & kFlagBillboard) != 0u && frame.world_fade.y > 0.0)") != std::string::npos)
    return {false, "world_frag_gated_billboard_dither"};
  if (sh.find("u[1] * sun_sc[2]") != std::string::npos || sh.find("sun_dot < 0.99996f") != std::string::npos)
    return {false, "shadow_tree_sun_rotation_flicker"};
  if (vert.find("min(frame.world_fade.x, frame.world_fade.z)") != std::string::npos ||
      vert.find("packed_inst & 0xFFFFFu") == std::string::npos || vert.find("s >= 0.5") == std::string::npos)
    return {false, "world_vert_pvs_or_shadow_midpoint_missing"};
  if (tvert.find("v_fade = vec2(1.0, e);") != std::string::npos) return {false, "tree_billboard_snap_no_near_fade"};
  return {true, ""};
}

void test_slice6b_tree_shadow_and_lod_smooth_transitions() {
  namespace st = carview::shadow_tree;
  // 1. PVS-LOD cross-fade overlap band is symmetric and 100% complementary (zero gap, zero double-draw).
  constexpr uint32_t kL0 = 1u | 0x0800u, kL1 = 1u | 0x1000u, kL01 = 1u | 0x0800u | 0x1000u;
  for (float d = 88.5f; d < 111.5f; d += 2.0f) {
    const auto a = st::evaluate_pvs_lod_crossfade(kL0, 100.0f * 100.0f, 300.0f * 300.0f, 600.0f * 600.0f, d * d);
    const auto b = st::evaluate_pvs_lod_crossfade(kL1, 100.0f * 100.0f, 300.0f * 300.0f, 600.0f * 600.0f, d * d);
    const bool both_complement =
        (a.fade_mode == 1u && b.fade_mode == 2u && a.fade_q == b.fade_q && a.visible && b.visible);
    const bool edge_solid_a = (a.visible && a.fade_mode == 0u && !b.visible);
    const bool edge_solid_b = (!a.visible && b.visible && b.fade_mode == 0u);
    check(both_complement || edge_solid_a || edge_solid_b,
          "LOD0/LOD1 cross-fade must emit complementary fade_mode=1/2 with identical fade_q (or solid/culled at "
          "q=0/255)");
  }
  const auto toe = st::evaluate_pvs_lod_crossfade(kL0, 10000.0f, 90000.0f, 360000.0f, 88.5f * 88.5f);
  check(toe.visible && toe.fade_mode == 0u, "q=0 smoothstep toe keeps LOD0 solid with zero dither");
  const auto mid = st::evaluate_pvs_lod_crossfade(kL0, 10000.0f, 90000.0f, 360000.0f, 10000.0f);
  check(mid.visible && mid.fade_mode == 1u && mid.fade_q >= 126u && mid.fade_q <= 129u,
        "PVS cross-fade midpoint must sit at ~50%");
  const auto both = st::evaluate_pvs_lod_crossfade(kL01, 10000.0f, 90000.0f, 360000.0f, 10000.0f);
  check(both.visible && both.fade_mode == 0u, "shared adjacent LOD tiers stay solid (no dither)");
  check(!st::evaluate_pvs_lod_crossfade(kL0, 10000.0f, 90000.0f, 360000.0f, 115.0f * 115.0f).visible,
        "LOD0 culled past overlap band");

  // 2. ShadowTreeCache policy: <= 16 m rebuild, distance-only, smooth rim, O(1) 3D cutout grid.
  check(st::kShadowTreeRebuildDistSq <= 256.0f && st::kShadowTreeRebuildDistSq < 1024.0f,
        "ShadowTreeCache rebuild threshold must be <= 16 m (rejecting 32 m snap)");
  check(st::kShadowTreeCutoutFlags == (1u | 262144u), "tree shadow cards must carry kFlagTextured|kFlagGrass");
  check(st::shadow_tree_score(100.0f) < st::shadow_tree_score(200.0f), "distance-only score monotonic");
  check(st::shadow_tree_rim_scale(100.0f, 200.0f) == 1.0f && st::shadow_tree_rim_scale(200.0f, 200.0f) == 0.0f,
        "rim taper smoothly dissolves outer ring");
  const float rmid = st::shadow_tree_rim_scale(178.0f, 200.0f);
  check(rmid > 0.45f && rmid < 0.55f, "rim taper midpoint near 0.5");
  const std::vector<st::TreeCutoutBox> boxes{{10.0f, 0.0f, 20.0f, 18.0f, 12.0f, 28.0f, true}};
  st::TreeCutoutGrid grid;
  grid.build(boxes);
  check(grid.covered(14.0f, 0.0f, 24.0f, 3.0f, 10.0f, 30.0f, 60.0f),
        "O(1) cutout grid suppresses overlapping tree card inside lod_mid");
  check(!grid.covered(14.0f, 0.0f, 24.0f, 3.0f, 10.0f, 75.0f, 60.0f),
        "O(1) cutout grid releases billboard card past lod_mid");
  check(!grid.covered(50.0f, 0.0f, 50.0f, 3.0f, 10.0f), "O(1) cutout grid preserves distant tree card");
  st::TreeCutoutGrid empty_grid;
  check(!empty_grid.covered(14.0f, 0.0f, 24.0f, 3.0f, 10.0f), "neg: empty cutout grid never suppresses");

  // 3. Shader & source contracts + negative controls.
  const std::string sh = read_repo_text("apps/carview/showroom_shadows.cpp");
  const std::string shf = read_repo_text("apps/carview/shaders/shadow.frag");
  const std::string cull = read_repo_text("apps/carview/shaders/world_cull.comp");
  const std::string frag = read_repo_text("apps/carview/shaders/world_frag.glsl");
  const std::string vert = read_repo_text("apps/carview/shaders/world_vert.glsl");
  const std::string tvert = read_repo_text("apps/carview/shaders/world_tree_gpu.vert");
  const auto ok = audit_slice6b_source(sh, cull, frag, vert, tvert);
  check(ok.ok, ("Slice 6B contract failed: " + ok.offending_object).c_str());
  check(shf.find("shadow_dither_threshold") == std::string::npos, "shadow.frag must not use moving-texel IGN dither");
  check(audit_slice6b_source(sh + "u[1] * sun_sc[2]", cull, frag, vert, tvert).offending_object ==
            "shadow_tree_sun_rotation_flicker",
        "neg: sun-rotating tree shadow cards detected");

  check(
      audit_slice6b_source(sh + "moved2 > 1024.0f", cull, frag, vert, tvert).offending_object == "shadow_tree_32m_snap",
      "neg: 32m snap detected");
  check(audit_slice6b_source(sh + "visible_or_corridor ? 0.35f", cull, frag, vert, tvert).offending_object ==
            "shadow_tree_frustum_reshuffle",
        "neg: frustum reshuffle detected");
  check(audit_slice6b_source(sh, "pvs_lod_visible", frag, vert, tvert).offending_object == "pvs_lod_binary_cull_pop",
        "neg: binary PVS cull detected");
  check(audit_slice6b_source(
            sh, cull, "if (!is_proc_veg && (flags & kFlagBillboard) != 0u && frame.world_fade.y > 0.0)", vert, tvert)
                .offending_object == "world_frag_gated_billboard_dither",
        "neg: gated billboard dither detected");
  check(audit_slice6b_source(sh, cull, frag, vert, "v_fade = vec2(1.0, e);").offending_object ==
            "tree_billboard_snap_no_near_fade",
        "neg: snapping unauthored billboard detected");
}

}  // namespace

int main() {
  test_prefetch_preserves_nearby_building_lod0();
  test_pvs_lod_no_competing_world_fade_dither();
  test_multi_oid_world_lod_spec_preservation();
  test_route_lifecycle_filtering();
  test_asymmetric_far_margin_keeps_far_lod1_unloaded_at_origin();
  test_world_arena_aabb_no_double_shift();
  test_blended_road_lines_no_swap_fade_flicker();
  test_guest_hidden_oids_filter_and_pending_world_cancel();
  test_world_gpu_aba_and_mat_ssbo_contracts();
  test_collision_commit_offthread_bvh_disposal();
  test_slice_b_startup_teleport_texture_contracts();
  test_slice_c_async_sh_and_batched_car_reload();
  test_slice6b_tree_shadow_and_lod_smooth_transitions();
  if (g_fail != 0) {
    std::fprintf(stderr, "world_visibility_ownership_tests: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("world_visibility_ownership_tests: ALL PASS\n");
  return 0;
}
