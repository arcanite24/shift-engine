#include "world/hex_pvs_active_zone.h"
#include "world/world_pvs.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int g_fail = 0;

void check(bool cond, const char* msg) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_fail;
  }
}

fh1::PvsModelObb make_obb(float cx, float cy, float cz, float hx, float hy, float hz) {
  fh1::PvsModelObb raw{};
  raw.values = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, cx, cy, cz, hx, hy, hz};
  return raw;
}

void test_zero_based_model_obbs() {
  fh1::PvsObjectTable tbl{};
  tbl.model_lists_zero_based = true;
  fh1::PvsObject o0{};
  o0.member = 0u;  // valid in 0-based mode!
  o0.field_4 = uint16_t((world::pvs_flags::kLod0 | world::pvs_flags::kCullPastD2) >> 16);
  o0.field_6 = uint16_t((world::pvs_flags::kLod0 | world::pvs_flags::kCullPastD2) & 0xFFFFu);
  tbl.objects.push_back(o0);
  tbl.model_obbs.push_back(make_obb(10.0f, 0.0f, -20.0f, 2.0f, 2.0f, 2.0f));

  fh1data::PvszZone z{};
  z.raw_object_ids.push_back(0u);
  fh1data::PvszPlacement pl{};
  pl.distances = {50.0f, 100.0f, 200.0f};
  pl.rotation = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};
  z.placements.push_back(pl);

  const auto res_near = world::PvsEvaluator::filter_visible_models(z, tbl, {10.0, 0.0, 20.0});
  check(res_near.visible.size() == 1u, "0-based member 0 visible inside d0");
  const auto res_far = world::PvsEvaluator::filter_visible_models(z, tbl, {100.0, 0.0, 20.0});
  check(res_far.visible.empty(), "0-based member 0 culled past d0");
}

void test_pvs_lod_spec_parity() {
  fh1::PvsObjectTable tbl{};
  tbl.model_lists_zero_based = false;
  auto add_tier = [&](uint16_t member, uint32_t flags) {
    fh1::PvsObject o{};
    o.member = member;
    o.field_4 = uint16_t(flags >> 16);
    o.field_6 = uint16_t(flags & 0xFFFFu);
    tbl.objects.push_back(o);
    tbl.model_obbs.push_back(make_obb(0.0f, 0.0f, 0.0f, 5.0f, 3.0f, 4.0f));
  };
  add_tier(1u, world::pvs_flags::kLod0);
  add_tier(2u, world::pvs_flags::kLod1);
  add_tier(3u, world::pvs_flags::kLod2 | world::pvs_flags::kCullPastD2);

  // Placed at game (100, 10, 50), rotated 90 deg around Y.
  fh1data::PvszPlacement pl{};
  pl.distances = {40.0f, 120.0f, 260.0f};
  pl.position = {100.0f, 10.0f, 50.0f};
  pl.rotation = {0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f};

  const auto s0 = world::build_pvs_lod_spec(tbl, 0u, pl);
  const auto s1 = world::build_pvs_lod_spec(tbl, 1u, pl);
  const auto s2 = world::build_pvs_lod_spec(tbl, 2u, pl);
  check(s0.valid() && s1.valid() && s2.valid(), "all 3 tier specs are valid");

  // Sample eye distances along +X from game center (100, 10, 50); rotated OBB half-extent along X is 4.0.
  const float samples[] = {0.0f, 20.0f, 43.0f, 45.0f, 123.0f, 125.0f, 263.0f, 265.0f, 400.0f};
  for (float dx : samples) {
    const std::array<float, 3> eye_f{100.0f + dx, 10.0f, 50.0f};
    const std::array<double, 3> eye_d{double(eye_f[0]), double(eye_f[1]), double(eye_f[2])};
    const auto obb = world::PvsObb::from_model_obb(tbl.model_obbs[0]).transformed_by_placement(pl);
    const double d2 = obb.closest_distance_sq_game(eye_d);
    const bool r0 = world::PvsEvaluator::evaluate_lod_tiers(world::pvs_flags::kLod0, d2, pl.distances);
    const bool r1 = world::PvsEvaluator::evaluate_lod_tiers(world::pvs_flags::kLod1, d2, pl.distances);
    const bool r2 = world::PvsEvaluator::evaluate_lod_tiers(world::pvs_flags::kLod2 | world::pvs_flags::kCullPastD2, d2,
                                                            pl.distances);
    check(world::evaluate_pvs_lod_spec(s0, eye_f) == r0, "LOD0 GPU spec matches PvsEvaluator");
    check(world::evaluate_pvs_lod_spec(s1, eye_f) == r1, "LOD1 GPU spec matches PvsEvaluator");
    check(world::evaluate_pvs_lod_spec(s2, eye_f) == r2, "LOD2 GPU spec matches PvsEvaluator");
    const int active = int(r0) + int(r1) + int(r2);
    check(active == (dx > 264.0f ? 0 : 1), "mutually exclusive 4-tier LOD selection");
  }
}

}  // namespace

int main() {
  test_zero_based_model_obbs();
  test_pvs_lod_spec_parity();
  if (g_fail != 0) {
    std::fprintf(stderr, "world_pvs_lod_tests: %d failure(s)\n", g_fail);
    return 1;
  }
  std::printf("world_pvs_lod_tests: PASS\n");
  return 0;
}
