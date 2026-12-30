#include "world/hex_pvs_active_zone.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "world/world_pvs.h"

namespace world {
namespace {

bool all_finite(const std::array<float, 15>& vals) {
  for (float v : vals) {
    if (!std::isfinite(v)) return false;
  }
  return true;
}

std::array<float, 3> normalize3(const std::array<float, 3>& v, const std::array<float, 3>& fallback) {
  const float len2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  if (!(len2 > 1e-10f) || !std::isfinite(len2)) return fallback;
  const float inv = 1.0f / std::sqrt(len2);
  return {v[0] * inv, v[1] * inv, v[2] * inv};
}

}  // namespace

PvsLodSpec build_pvs_lod_spec(const fh1::PvsObjectTable& pvs_table, uint32_t obj_id, const fh1data::PvszPlacement& pl) {
  PvsLodSpec out{};
  if (obj_id >= pvs_table.objects.size()) return out;
  const fh1::PvsObject& obj = pvs_table.objects[obj_id];
  if (obj.member == 0u && !pvs_table.model_lists_zero_based) return out;

  const uint32_t flags = pvs_object_flags(obj);
  const uint32_t lod_bits = flags & (pvs_flags::kLodMask | pvs_flags::kCullPastD2 | pvs_flags::kBypassLod);
  if ((flags & pvs_flags::kBypassLod) != 0u || (flags & pvs_flags::kLodMask) == 0u) return out;
  // _NoLOD objects with all 3 tiers enabled and no cull-past-d2 are always visible; skip GPU test overhead.
  if ((flags & pvs_flags::kLodMask) == pvs_flags::kLodMask && (flags & pvs_flags::kCullPastD2) == 0u) return out;

  const auto& d = pl.distances;
  if (!std::isfinite(d[0]) || !std::isfinite(d[1]) || !std::isfinite(d[2])) return out;
  if (d[0] <= 0.0f && d[1] <= 0.0f && d[2] <= 0.0f) return out;

  const size_t obb_idx =
      pvs_table.model_lists_zero_based ? static_cast<size_t>(obj.member) : static_cast<size_t>(obj.member - 1u);
  if (obb_idx < pvs_table.model_obbs.size() && all_finite(pvs_table.model_obbs[obb_idx].values)) {
    const PvsObb obb = PvsObb::from_model_obb(pvs_table.model_obbs[obb_idx]).transformed_by_placement(pl);
    // File frame (-Z) -> game frame (+Z): negate Z on center and axes; orthogonal reflection preserves OBB distances.
    out.obb_center_game = {obb.center[0], obb.center[1], -obb.center[2]};
    out.obb_axis0_game = normalize3({obb.axes[0][0], obb.axes[0][1], -obb.axes[0][2]}, {1.0f, 0.0f, 0.0f});
    out.obb_axis1_game = normalize3({obb.axes[1][0], obb.axes[1][1], -obb.axes[1][2]}, {0.0f, 1.0f, 0.0f});
    out.obb_half_ext = {std::max(obb.half_extents[0], 0.0f), std::max(obb.half_extents[1], 0.0f),
                        std::max(obb.half_extents[2], 0.0f)};
  } else if (!pl.is_world_space()) {
    out.obb_center_game = {pl.position[0], pl.position[1], pl.position[2]};
    out.obb_axis0_game = {1.0f, 0.0f, 0.0f};
    out.obb_axis1_game = {0.0f, 1.0f, 0.0f};
    out.obb_half_ext = {0.0f, 0.0f, 0.0f};
  } else {
    return out;
  }

  out.d0_sq = std::max(0.0f, d[0]) * std::max(0.0f, d[0]);
  out.d1_sq = std::max(0.0f, d[1]) * std::max(0.0f, d[1]);
  out.d2_sq = std::max(0.0f, d[2]) * std::max(0.0f, d[2]);
  out.pvs_flags = lod_bits | 1u;
  return out;
}

bool evaluate_pvs_lod_spec(const PvsLodSpec& spec, const std::array<float, 3>& eye_game, float dist_sq_mul) {
  const uint32_t pf = spec.pvs_flags;
  if ((pf & 1u) == 0u || (pf & pvs_flags::kBypassLod) != 0u) return true;
  if ((pf & pvs_flags::kLodMask) == 0u) return true;

  const float dx = eye_game[0] - spec.obb_center_game[0];
  const float dy = eye_game[1] - spec.obb_center_game[1];
  const float dz = eye_game[2] - spec.obb_center_game[2];
  const auto& a0 = spec.obb_axis0_game;
  const auto& a1 = spec.obb_axis1_game;
  const std::array<float, 3> a2{
      a0[1] * a1[2] - a0[2] * a1[1],
      a0[2] * a1[0] - a0[0] * a1[2],
      a0[0] * a1[1] - a0[1] * a1[0],
  };

  const float e0 = std::max(std::fabs(dx * a0[0] + dy * a0[1] + dz * a0[2]) - spec.obb_half_ext[0], 0.0f);
  const float e1 = std::max(std::fabs(dx * a1[0] + dy * a1[1] + dz * a1[2]) - spec.obb_half_ext[1], 0.0f);
  const float e2 = std::max(std::fabs(dx * a2[0] + dy * a2[1] + dz * a2[2]) - spec.obb_half_ext[2], 0.0f);
  const float mul = (dist_sq_mul > 0.01f) ? dist_sq_mul : 1.0f;
  const float dist_sq = (e0 * e0 + e1 * e1 + e2 * e2) * mul;

  if (dist_sq < spec.d0_sq) return (pf & pvs_flags::kLod0) != 0u;
  if (dist_sq < spec.d1_sq) return (pf & pvs_flags::kLod1) != 0u;
  if (dist_sq < spec.d2_sq) return (pf & pvs_flags::kLod2) != 0u;
  return (pf & pvs_flags::kCullPastD2) == 0u && (pf & pvs_flags::kLod2) != 0u;
}

void build_active_pvs_zones(const fh1data::HexGrid& hex_grid, double focus_x, double focus_z,
                            std::vector<ActiveZoneRing>& out) {
  out.clear();
  if (hex_grid.empty()) return;
  std::unordered_set<int32_t> seen;
  std::vector<int32_t> cur, next;
  auto push = [&](int32_t zid, uint8_t ring, std::vector<int32_t>* bucket) {
    if (zid >= 0 && seen.insert(zid).second) {
      out.push_back({zid, ring});
      if (bucket) bucket->push_back(zid);
    }
  };
  const int32_t active_zid = hex_grid.lookup_zone(focus_x, focus_z);
  if (active_zid >= 0) {
    push(active_zid, 0u, &cur);
  } else {
    for (int32_t zid : hex_grid.active_zone_ring(focus_x, focus_z)) push(zid, 1u, &cur);
  }
  // Ring 0 = active-zone PVS visibility authority; ring 1 = border safety for world chunks;
  // rings 2..5 = hillside .pgeo tree/grass tiles and road-ahead placed props only.
#ifdef __ANDROID__
  constexpr uint8_t kMaxStreamRing = 4u;
#else
  constexpr uint8_t kMaxStreamRing = 5u;
#endif
  for (uint8_t ring = (active_zid >= 0 ? 1u : 2u); ring <= kMaxStreamRing && !cur.empty(); ++ring) {
    next.clear();
    for (int32_t zid : cur) {
      for (int32_t nb : hex_grid.zone_neighbors(zid)) {
        push(nb, ring, ring < kMaxStreamRing ? &next : nullptr);
      }
    }
    cur.swap(next);
  }
}

}  // namespace world
