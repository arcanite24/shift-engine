#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "showroom.h"
#include "titles/shared/world_backend_render_source.h"
#include "world/hex_pvs_active_zone.h"
#include "world/world_pvs.h"
#include "world_gpu_logic.h"

namespace test_pvs_lod_order0 {

inline world::WorldVisualBatch make_road_batch(const std::array<float, 3>& origin, int quads, uint32_t tex_id,
                                               const world::PvsLodSpec& spec) {
  world::WorldVisualBatch b{};
  b.tex_record_id = tex_id;
  b.effect_name = "H_VBLND3_112_AO_LM_SUMO";
  b.material_flags = world::kMatTextured;
  b.blend_mode = 0u;
  b.layers = 1u;
  b.pvs_lod = spec;
  for (int q = 0; q < quads; ++q) {
    const uint32_t base = uint32_t(b.vertices.size());
    const float x = origin[0] + float(q) * 4.0f;
    world::WorldVisualVertex v0{}, v1{}, v2{}, v3{};
    v0.pos = {x, origin[1], origin[2]};
    v1.pos = {x + 4.0f, origin[1], origin[2]};
    v2.pos = {x + 4.0f, origin[1], origin[2] + 4.0f};
    v3.pos = {x, origin[1], origin[2] + 4.0f};
    b.vertices.insert(b.vertices.end(), {v0, v1, v2, v3});
    b.indices.insert(b.indices.end(), {base, base + 1u, base + 2u, base, base + 2u, base + 3u});
  }
  b.aabb_min = origin;
  b.aabb_max = {origin[0] + float(quads) * 4.0f, origin[1] + 0.5f, origin[2] + 4.0f};
  return b;
}

template <typename CheckFn>
inline void run_checks(const world::IWorldBackend& backend, CheckFn&& check_fn) {
  world::PvsLodSpec lod1{};
  lod1.obb_center_game = {0.0f, 0.0f, 0.0f};
  lod1.obb_half_ext = {10.0f, 2.0f, 10.0f};
  lod1.d0_sq = 100.0f * 100.0f;
  lod1.d1_sq = 1000.0f * 1000.0f;
  lod1.d2_sq = 5000.0f * 5000.0f;
  lod1.pvs_flags = world::pvs_flags::kLod1 | world::pvs_flags::kCullPastD2 | 1u;

  // Multi-batch LOD1 chunk where the largest submesh (verge/asphalt, sorted into order[0])
  // previously lost its PvsLodSpec because out.tri_pvs_lod stayed empty on batch 0.
  const std::vector<world::WorldVisualBatch> multi_batches{
      make_road_batch({0.0f, 75.0f, 0.0f}, 2, 101u, lod1),
      make_road_batch({0.0f, 75.0f, 0.0f}, 6, 102u, lod1),  // largest -> sorted to order[0]
  };
  carview::WorldTriangles wt{};
  size_t tris = 0, tex = 0;
  std::string err;
  check_fn(
      carview::build_world_triangles_from_batches(backend, multi_batches, {}, nullptr, 0.0, 0.0, wt, tris, tex, err),
      "build multi-batch LOD1 chunk");
  check_fn(wt.tri_pvs_lod.size() == wt.material.size() && wt.material.size() == 16u,
           "tri_pvs_lod covers all triangles including order[0]");
  for (uint32_t lid : wt.tri_pvs_lod) {
    check_fn(lid > 0u && lid < wt.pvs_lods.size() && wt.pvs_lods[lid] == lod1,
             "every triangle including order[0] carries LOD1 PvsLodSpec");
  }
  const carview::WorldGeometry geom = carview::build_world(wt);
  const std::array<float, 3> eye_10m{10.0f, 76.0f, 0.0f};
  size_t lod1_draws = 0u;
  for (const auto& d : geom.draws) {
    if (!d.cull || d.index_count == 0u) continue;
    ++lod1_draws;
    check_fn(d.pvs_lod.valid() && d.pvs_lod == lod1, "built draw preserves LOD1 PvsLodSpec");
    check_fn(!world::evaluate_pvs_lod_spec(d.pvs_lod, eye_10m), "LOD1 road/verge culled at 10m");
  }
  check_fn(lod1_draws == 2u, "both LOD1 submesh draws preserved and culled at 10m");

  // Single-batch LOD1 chunk must also retain its PvsLodSpec (previously tri_pvs_lod stayed empty).
  const std::vector<world::WorldVisualBatch> single_batch{make_road_batch({0.0f, 75.0f, 0.0f}, 3, 103u, lod1)};
  carview::WorldTriangles wt1{};
  check_fn(
      carview::build_world_triangles_from_batches(backend, single_batch, {}, nullptr, 0.0, 0.0, wt1, tris, tex, err),
      "build single-batch LOD1 chunk");
  check_fn(wt1.tri_pvs_lod.size() == 6u && wt1.tri_pvs_lod[0] > 0u, "single-batch LOD1 retains tri_pvs_lod");

  // Negative control: dropping PvsLodSpec to invalid causes LOD1 to leak visible at 10m (Z-fighting LOD0).
  const world::PvsLodSpec dropped{};
  check_fn(world::evaluate_pvs_lod_spec(dropped, eye_10m), "negative control: invalid PvsLodSpec leaks at 10m");

  // Retail TU4 PVS OBB 4-tier LOD invariant: .pvsz zones only bake siblings reachable at 1.0x,
  // so pvs_lod_dist_sq_mul MUST be locked to 1.0f across all tiers (Desktop & Mobile).
  for (uint8_t tier = 0u; tier <= 3u; ++tier) {
    check_fn(carview::gpuworld::pvs_lod_dist_sq_mul(tier, false, false) == 1.0f, "desktop PVS LOD mul locked 1.0f");
    check_fn(carview::gpuworld::pvs_lod_dist_sq_mul(tier, true, false) == 1.0f, "desktop max_lod PVS mul locked 1.0f");
    check_fn(carview::gpuworld::pvs_lod_dist_sq_mul(tier, false, true) == 1.0f, "mobile PVS LOD mul locked 1.0f");
    check_fn(carview::gpuworld::pvs_lod_dist_sq_mul(tier, true, true) == 1.0f, "mobile max_lod PVS mul locked 1.0f");
  }
}

}  // namespace test_pvs_lod_order0
