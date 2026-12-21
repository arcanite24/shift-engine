// P7 structural ownership & lifecycle tests for world streaming, active visibility,
// and 4-tier OBB PVS-LOD transitions (with mandatory negative controls).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "fh1data/hex_pvs.h"
#include "fh1data/placements.h"
#include "world/hex_pvs_active_zone.h"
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

}  // namespace

int main() {
  test_prefetch_preserves_nearby_building_lod0();
  test_pvs_lod_no_competing_world_fade_dither();
  test_multi_oid_world_lod_spec_preservation();
  test_route_lifecycle_filtering();
  test_asymmetric_far_margin_keeps_far_lod1_unloaded_at_origin();
  if (g_fail != 0) {
    std::fprintf(stderr, "world_visibility_ownership_tests: %d FAILED\n", g_fail);
    return 1;
  }
  std::printf("world_visibility_ownership_tests: ALL PASS\n");
  return 0;
}
