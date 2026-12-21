#include "world_backend_lod.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <functional>

#include "shift/core/string_utils.h"
#include "world/world_pvs.h"

namespace world {
namespace {

uint64_t hash_mix64(uint64_t x) {
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30u)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27u)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31u);
}

uint64_t pack_id_pos3_key(uint64_t id, int64_t qx, int64_t qy, int64_t qz) {
  const uint64_t h = hash_mix64(id) ^ hash_mix64(static_cast<uint64_t>(qx) + 0x9e3779b97f4a7c15ull) ^
                     hash_mix64(static_cast<uint64_t>(qy) + 0xbf58476d1ce4e5b9ull);
  return hash_mix64(h ^ static_cast<uint64_t>(qz));
}

uint64_t submesh_group_signature(const fh1::RmbObject& obj) {
  uint64_t sig = 0x517cc1b727220a95ull;
  for (const auto& sub : obj.submeshes) {
    if (sub.material.empty()) continue;
    int unused_lod = -1;
    const std::string mat_fam = extract_lod_family(sub.material, unused_lod);
    sig ^= hash_mix64(static_cast<uint64_t>(std::hash<std::string>{}(mat_fam)));
  }
  return sig;
}

bool aabb_substantially_covers(const std::array<float, 3>& coarse_min, const std::array<float, 3>& coarse_max,
                               const std::array<float, 3>& fine_min, const std::array<float, 3>& fine_max) {
  const float ox = std::min(coarse_max[0], fine_max[0]) - std::max(coarse_min[0], fine_min[0]);
  const float oy = std::min(coarse_max[1], fine_max[1]) - std::max(coarse_min[1], fine_min[1]);
  const float oz = std::min(coarse_max[2], fine_max[2]) - std::max(coarse_min[2], fine_min[2]);
  if (ox <= 2.0f || oz <= 2.0f || oy <= -1.5f) return false;
  const float coarse_h = std::max(coarse_max[1] - coarse_min[1], 0.0f);
  if (coarse_h > 15.0f && oy < 0.65f * coarse_h) return false;
  const float coarse_area =
      std::max(coarse_max[0] - coarse_min[0], 0.0f) * std::max(coarse_max[2] - coarse_min[2], 0.0f);
  const float fine_area = std::max(fine_max[0] - fine_min[0], 0.0f) * std::max(fine_max[2] - fine_min[2], 0.0f);
  const float overlap_area = ox * oz;
  return coarse_area > 1e-3f && fine_area > 1e-3f && overlap_area >= 0.70f * coarse_area &&
         overlap_area >= 0.35f * fine_area;
}

bool is_non_terrain_lod0_object(std::string_view name) {
  using shift::core::icontains_ascii;
  return icontains_ascii(name, "Road") || icontains_ascii(name, "Barrier") || icontains_ascii(name, "Infieldblend") ||
         icontains_ascii(name, "Fence") || icontains_ascii(name, "Sign") || icontains_ascii(name, "Rail") ||
         icontains_ascii(name, "Curb");
}

bool overlaps_box_grid(const std::vector<LodAabb>& boxes, const std::array<float, 3>& box_min,
                       const std::array<float, 3>& box_max) {
  const float dx = box_max[0] - box_min[0];
  const float dz = box_max[2] - box_min[2];
  const float coarse_h = std::max(box_max[1] - box_min[1], 0.0f);
  if (dx <= 1e-3f || dz <= 1e-3f || dx * dz <= 1e-3f) return false;
  const float inv_dx = 8.0f / dx;
  const float inv_dz = 8.0f / dz;
  uint64_t occupied = 0ull;
  for (const auto& fine : boxes) {
    if (aabb_substantially_covers(box_min, box_max, fine.box_min, fine.box_max)) return true;
    const float x0 = std::max(box_min[0], fine.box_min[0]);
    const float x1 = std::min(box_max[0], fine.box_max[0]);
    const float oy = std::min(box_max[1], fine.box_max[1]) - std::max(box_min[1], fine.box_min[1]);
    const float z0 = std::max(box_min[2], fine.box_min[2]);
    const float z1 = std::min(box_max[2], fine.box_max[2]);
    if (x1 - x0 <= 2.0f || z1 - z0 <= 2.0f || oy <= -1.5f) continue;
    // Preserve tall canyon cliffs/mountains when only flat road-level LOD0 sits below them.
    if (coarse_h > 15.0f && oy < 0.65f * coarse_h) continue;
    const int gx0 = std::clamp(int(std::ceil((x0 - box_min[0]) * inv_dx - 0.5f)), 0, 8);
    const int gx1 = std::clamp(int(std::floor((x1 - box_min[0]) * inv_dx - 0.5f)), -1, 7);
    const int gz0 = std::clamp(int(std::ceil((z0 - box_min[2]) * inv_dz - 0.5f)), 0, 8);
    const int gz1 = std::clamp(int(std::floor((z1 - box_min[2]) * inv_dz - 0.5f)), -1, 7);
    if (gx0 > gx1 || gz0 > gz1) continue;
    const uint64_t row_mask = ((1ull << (gx1 - gx0 + 1)) - 1ull) << gx0;
    for (int gz = gz0; gz <= gz1; ++gz) occupied |= (row_mask << (gz * 8));
    if (std::popcount(occupied) >= 46) return true;  // >= 46/64 (~72%) unique 2D cell coverage
  }
  return false;
}

bool placement_matrix_valid(const fh1::Placement& pl) {
  const auto& L = pl.linear;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c)
      if (!std::isfinite(L[size_t(r)][size_t(c)])) return false;
  const double det = L[0][0] * (L[1][1] * L[2][2] - L[1][2] * L[2][1]) -
                     L[0][1] * (L[1][0] * L[2][2] - L[1][2] * L[2][0]) +
                     L[0][2] * (L[1][0] * L[2][1] - L[1][1] * L[2][0]);
  return std::isfinite(det) && std::fabs(det) >= 1e-4 && std::fabs(det) <= 1e4;
}

bool decode_bix_regions(const fh1::XdsHeader& hdr, std::span<const uint8_t> payload, const std::vector<size_t>& sizes,
                        uint32_t format_word, fh1::WorldTexture& out, std::string* error) {
  if (sizes.empty() || payload.size() < sizes[0]) return false;
  std::vector<std::span<const uint8_t>> regions;
  regions.reserve(sizes.size());
  size_t at = 0;
  for (size_t sz : sizes) {
    if (at + sz > payload.size()) break;
    regions.push_back(payload.subspan(at, sz));
    at += sz;
  }
  if (regions.empty()) return false;
  out.format = fh1::world_texture_format(format_word);
  out.width = hdr.width;
  out.height = hdr.height;
  out.levels = hdr.levels;
  return fh1::extract_region_blocks(hdr, regions, out.blocks, error);
}

}  // namespace

bool decode_bix_safe(std::span<const uint8_t> bix_bytes, std::span<const uint8_t> base_bytes, fh1::WorldTexture& out,
                     std::string* error) {
  if (!base_bytes.empty()) return fh1::decode_bix(bix_bytes, base_bytes, out, error);
  out = fh1::WorldTexture{};
  fh1::BixHeader bh{};
  if (!fh1::parse_bix_header(bix_bytes, bh, error)) return false;
  const auto chain = bix_bytes.subspan(28u);
  if (chain.empty()) {
    if (error) *error = ".bix missing base payload";
    return false;
  }
  const fh1::XdsHeader full_h = fh1::world_xds_header(bh.width, bh.height, bh.levels, bh.format_word);
  const std::vector<size_t> full_sizes = fh1::xds_trimmed_regions(full_h);
  if (full_sizes.empty()) return false;
  // Single-region (packed-tail) or embedded-base .bix: payload starts at mip 0.
  if (bh.base_bytes == 0u || full_sizes.size() == 1u) {
    return decode_bix_regions(full_h, chain, full_sizes, bh.format_word, out, error);
  }
  // Separate _b.bix is absent: chain starts at mip 1 (w >> 1, h >> 1), never mip 0.
  const bool pow2 = (bh.width >= 2u) && ((bh.width & (bh.width - 1u)) == 0u) && (bh.height >= 2u) &&
                    ((bh.height & (bh.height - 1u)) == 0u);
  if (!pow2 || bh.levels <= 1u) {
    if (error) *error = ".bix missing _b.bix base level";
    return false;
  }
  const fh1::XdsHeader mip1_h = fh1::world_xds_header(bh.width >> 1u, bh.height >> 1u, bh.levels - 1u, bh.format_word);
  const std::vector<size_t> mip1_sizes = fh1::xds_trimmed_regions(mip1_h);
  if (mip1_sizes.empty() || mip1_sizes.size() + 1u != full_sizes.size()) return false;
  if (!std::equal(mip1_sizes.begin(), mip1_sizes.end(), full_sizes.begin() + 1)) return false;
  return decode_bix_regions(mip1_h, chain, mip1_sizes, bh.format_word, out, error);
}

std::string extract_lod_family(std::string_view name, int& out_lod) {
  std::string n = shift::core::lower_ascii(name);
  size_t best_at = std::string::npos;
  int best_lod = -1;
  for (size_t at = n.find("lod"); at != std::string::npos; at = n.find("lod", at + 1u)) {
    if (at >= 4u && n.compare(at - 4u, 4u, "uber") == 0) continue;
    if (at + 4u < n.size() && std::isdigit(static_cast<unsigned char>(n[at + 3u])) &&
        std::isdigit(static_cast<unsigned char>(n[at + 4u]))) {
      best_lod = (n[at + 3u] - '0') * 10 + (n[at + 4u] - '0');
      best_at = at;
    }
  }
  if (best_at != std::string::npos) {
    out_lod = best_lod;
    n[best_at + 3u] = '*';
    n[best_at + 4u] = '*';
    return n;
  }
  out_lod = -1;
  return n;
}

void compute_rmb_object_bounds(const fh1::RmbObject& obj, const fh1::RenderModel& model, std::array<float, 3>& out_min,
                               std::array<float, 3>& out_max) {
  const bool valid_he =
      std::isfinite(obj.centre[0]) && std::isfinite(obj.centre[1]) && std::isfinite(obj.centre[2]) &&
      std::isfinite(obj.half_extent[0]) && std::isfinite(obj.half_extent[1]) && std::isfinite(obj.half_extent[2]) &&
      (std::fabs(obj.half_extent[0]) + std::fabs(obj.half_extent[1]) + std::fabs(obj.half_extent[2])) > 1e-4f;
  if (valid_he) {
    for (int i = 0; i < 3; ++i) {
      const float he = std::fabs(obj.half_extent[size_t(i)]);
      out_min[size_t(i)] = obj.centre[size_t(i)] - he;
      out_max[size_t(i)] = obj.centre[size_t(i)] + he;
    }
    return;
  }
  for (int i = 0; i < 3; ++i) {
    out_min[size_t(i)] = std::min(model.box_min[size_t(i)], model.box_max[size_t(i)]);
    out_max[size_t(i)] = std::max(model.box_min[size_t(i)], model.box_max[size_t(i)]);
  }
}

bool rmb_within_radius(const fh1::RenderModel& model, double focus_x, double focus_z, double limit_m) {
  // File-frame Z is negated relative to game-frame Z.
  const double min_x = std::min(model.box_min[0], model.box_max[0]);
  const double max_x = std::max(model.box_min[0], model.box_max[0]);
  const double min_z = std::min(-model.box_min[2], -model.box_max[2]);
  const double max_z = std::max(-model.box_min[2], -model.box_max[2]);
  const double dx = std::max({0.0, min_x - focus_x, focus_x - max_x});
  const double dz = std::max({0.0, min_z - focus_z, focus_z - max_z});
  return (dx * dx + dz * dz) <= (limit_m * limit_m);
}

std::unordered_map<std::string, int> compute_rmb_min_lod_by_family(const fh1::RenderModel& rmb, bool is_sky_model,
                                                                   bool is_showroom,
                                                                   bool (*skip_fn)(std::string_view, bool)) {
  std::unordered_map<std::string, int> min_lod_by_family;
  for (const auto& obj : rmb.objects) {
    if (obj.vertex_count == 0u || obj.stride < 12u) continue;
    if (!is_sky_model && skip_fn && skip_fn(obj.name, is_showroom)) continue;
    int lvl = -1;
    const std::string fam = extract_lod_family(obj.name, lvl);
    if (lvl >= 0) {
      auto it = min_lod_by_family.find(fam);
      if (it == min_lod_by_family.end() || lvl < it->second) {
        min_lod_by_family[fam] = lvl;
      }
    }
  }
  return min_lod_by_family;
}

bool pvs_object_allows_main_view(const fh1::PvsObject& obj) {
  return PvsEvaluator::view_allows_flags(pvs_object_flags(obj), PvsViewKind::kMain);
}

bool is_hidden_gameplay_placement(const fh1data::PvszPlacement& pl) {
  if (!pl.has_extra || pl.gameplay_id.empty()) return false;
  return shift::core::istarts_with_ascii(pl.gameplay_id, "e3_reset_") ||
         shift::core::icontains_ascii(pl.gameplay_id, "_resetpos");
}

bool is_skipped_world_visual_object(std::string_view name, bool is_showroom) {
  const std::string lo = shift::core::lower_ascii(name);
  auto has_any = [&lo](std::initializer_list<const char*> toks) {
    return std::any_of(toks.begin(), toks.end(), [&](const char* t) { return lo.find(t) != std::string::npos; });
  };
  if (has_any({"occluder", "shadowproxy", "shadowcaster", "shadow_caster", "shadow_lod", "shdw_", "_cage",
               "underground", "terr_cube", "terrcube"}))
    return true;
  if (is_showroom) return false;
  if (lo.find("area_") != std::string::npos && lo.find("_cubemap") != std::string::npos) return true;
  return has_any({"shadowmountain", "shadowbox", "shadow_terrain", "terrainshadow", "foothills_grass", "collision",
                  "sumo_marker", "marker_states", "temp_arrow_pointer", "glow_01", "light_pollution",
                  "lightpollution"});
}

uint8_t far_terrain_tier(std::string_view name) {
  const std::string lo = shift::core::lower_ascii(name);
  if (lo.find("uberlod") != std::string::npos) return 2u;
  if (lo.find("middist") != std::string::npos) return 1u;
  return 0u;
}

bool is_uberlod_terrain_proxy(std::string_view obj_name, std::string_view eff_name) {
  if (eff_name != "H_BLND1_SPEC") return false;
  const std::string o = shift::core::lower_ascii(obj_name);
  if (o.find("terr_area") != std::string::npos) return false;
  if (o.find("middist") != std::string::npos) return false;
  for (const char* t : {"cliff", "rock", "canyon", "road", "wall"}) {
    if (o.find(t) != std::string::npos) return false;
  }
  return true;
}

bool pvs_interval_visible(uint32_t flags, double lo, double hi, const std::array<float, 3>& d) {
  if ((flags & pvs_flags::kLodMask) == 0u || (flags & pvs_flags::kBypassLod) != 0u) return true;
  const double d0 = static_cast<double>(d[0]);
  const double d1 = static_cast<double>(d[1]);
  const double d2 = static_cast<double>(d[2]);
  if ((flags & pvs_flags::kLod0) != 0u && lo < d0) return true;
  if ((flags & pvs_flags::kLod1) != 0u && lo < d1 && hi >= d0) return true;
  if ((flags & pvs_flags::kLod2) != 0u && lo < d2 && hi >= d1) return true;
  if ((flags & pvs_flags::kLod2) != 0u && (flags & pvs_flags::kCullPastD2) == 0u && hi >= d2) return true;
  return false;
}

bool pvs_placement_visible_main(const fh1::PvsObjectTable& pvs_table, uint32_t obj_id, const fh1data::PvszPlacement& pl,
                                const std::array<double, 3>& focus_game, double travel_m) {
  if (obj_id >= pvs_table.objects.size()) return false;
  const fh1::PvsObject& obj = pvs_table.objects[obj_id];
  if (obj.member == 0u) return false;

  const uint32_t flags = pvs_object_flags(obj);
  if (!PvsEvaluator::view_allows_flags(flags, PvsViewKind::kMain)) return false;
  const auto& d = pl.distances;
  if (!std::isfinite(d[0]) || !std::isfinite(d[1]) || !std::isfinite(d[2]) ||
      (d[0] <= 0.0f && d[1] <= 0.0f && d[2] <= 0.0f)) {
    return true;
  }

  const size_t obb_idx = pvs_table.model_lists_zero_based ? size_t(obj.member) : size_t(obj.member - 1u);
  if (obb_idx < pvs_table.model_obbs.size() &&
      std::all_of(
          pvs_table.model_obbs[obb_idx].values.begin(), pvs_table.model_obbs[obb_idx].values.end(),
          [](float v) { return std::isfinite(v); })) {
    const PvsObb obb = PvsObb::from_model_obb(pvs_table.model_obbs[obb_idx]).transformed_by_placement(pl);
    const double distance_sq = obb.closest_distance_sq_game(focus_game);
    if (PvsEvaluator::evaluate_lod_tiers(flags, distance_sq, d)) return true;
    // A streamed snapshot outlives its focus point across prefetch lead + recenter travel;
    // test exact [lo, hi] interval overlap for both world-space chunks and placed buildings.
    if (travel_m <= 0.0) return false;
    const double dist = std::sqrt(distance_sq);
    const double hi_m = std::min(travel_m, 120.0);
    return pvs_interval_visible(flags, std::max(0.0, dist - travel_m), dist + hi_m, d);
  }
  if (!pl.is_world_space()) {
    const double dx = focus_game[0] - static_cast<double>(pl.position[0]);
    const double dy = focus_game[1] - static_cast<double>(pl.position[1]);
    const double dz = focus_game[2] - static_cast<double>(pl.position[2]);
    const double dist_sq = dx * dx + dy * dy + dz * dz;
    if (PvsEvaluator::evaluate_lod_tiers(flags, dist_sq, d, PvsViewKind::kMain)) return true;
    if (travel_m <= 0.0) return false;
    const double dist = std::sqrt(dist_sq);
    const double hi_m = std::min(travel_m, 120.0);
    return pvs_interval_visible(flags, std::max(0.0, dist - travel_m), dist + hi_m, d);
  }
  return true;
}

bool pvs_legacy_record_visible_main(const fh1::PvsObjectTable& pvs_table, uint32_t obj_id, const fh1::PvszRecord& rec,
                                    const std::array<double, 3>& focus_game) {
  fh1data::PvszPlacement pl{};
  pl.distances = fh1data::resolve_pvsz_distances(rec.distances[0], rec.distances[1], rec.distances[2]);
  pl.position = rec.position;
  pl.rotation = rec.rotation;
  return pvs_placement_visible_main(pvs_table, obj_id, pl, focus_game);
}

uint32_t pvs_lod_chain_root(const fh1::PvsObjectTable& pvs_table, uint32_t obj_id) {
  if (obj_id >= pvs_table.objects.size()) return obj_id;
  const uint32_t start_flags = pvs_object_flags(pvs_table.objects[obj_id]);
  if ((start_flags & pvs_flags::kLodMask) == 0u) return obj_id;
  uint32_t cur = obj_id;
  uint8_t cur_rank = pvs_lod_tier_rank(start_flags);
  for (int hop = 0; hop < 4; ++hop) {
    const auto& obj = pvs_table.objects[cur];
    if (obj.field_2 == 0) break;
    const int64_t next = static_cast<int64_t>(cur) + static_cast<int64_t>(obj.field_2);
    if (next < 0 || static_cast<size_t>(next) >= pvs_table.objects.size()) break;
    const uint32_t next_id = static_cast<uint32_t>(next);
    if (next_id == cur) break;
    const auto& next_obj = pvs_table.objects[next_id];
    const uint32_t next_flags = pvs_object_flags(next_obj);
    if (next_obj.member == 0u || (next_flags & pvs_flags::kLodMask) == 0u) break;
    const uint8_t next_rank = pvs_lod_tier_rank(next_flags);
    // Same-rank siblings are distinct sub-objects (e.g. trunk + canopy), not a coarser LOD tier.
    if (next_rank == cur_rank) break;
    cur = next_id;
    cur_rank = next_rank;
  }
  return cur;
}

uint8_t pvs_lod_tier_rank(uint32_t flags) {
  if ((flags & pvs_flags::kLod0) != 0u) return 0u;
  if ((flags & pvs_flags::kLod1) != 0u) return 1u;
  if ((flags & pvs_flags::kLod2) != 0u) return 2u;
  return 3u;
}

void PvsMainViewModelMask::build(const fh1::PvsObjectTable& pvs_table) {
  non_main_only_.clear();
  if (pvs_table.objects.empty()) return;
  std::unordered_set<uint32_t> has_main;
  has_main.reserve(pvs_table.objects.size() / 2u + 16u);
  for (const auto& obj : pvs_table.objects) {
    if (obj.member == 0u) continue;
    if (pvs_object_allows_main_view(obj))
      has_main.insert(obj.member);
    else
      non_main_only_.insert(obj.member);
  }
  for (uint32_t mid : has_main) non_main_only_.erase(mid);
}

bool PvsMainViewModelMask::is_non_main_only(uint32_t model_id) const {
  return non_main_only_.find(model_id) != non_main_only_.end();
}

void WorldBackendLodFilter::clear() {
  by_family_.clear();
  lod0_boxes_.clear();
  middist_boxes_.clear();
  lod0_chunk_boxes_.clear();
}

void WorldBackendLodFilter::register_model(const fh1::RenderModel& rmb, bool is_primary, bool is_showroom,
                                           bool (*skip_fn)(std::string_view, bool)) {
  bool has_lod0_obj = false;
  std::array<float, 3> chunk_min{1e30f, 1e30f, 1e30f};
  std::array<float, 3> chunk_max{-1e30f, -1e30f, -1e30f};
  for (const auto& obj : rmb.objects) {
    if (obj.vertex_count == 0u || obj.stride < 12u) continue;
    if (skip_fn && skip_fn(obj.name, is_showroom)) continue;
    const uint8_t tier = is_showroom ? 0u : far_terrain_tier(obj.name);
    int lod = -1;
    const std::string fam = extract_lod_family(obj.name, lod);
    std::array<float, 3> bmin{}, bmax{};
    compute_rmb_object_bounds(obj, rmb, bmin, bmax);
    if (lod >= 0) {
      by_family_[fam].push_back({lod, bmin, bmax});
    }
    if (is_primary && tier == 1u) {
      middist_boxes_.push_back({std::max(lod, 0), bmin, bmax});
    }
    if (is_primary && tier == 0u && lod == 0) {
      if (!is_non_terrain_lod0_object(obj.name)) {
        lod0_boxes_.push_back({0, bmin, bmax});
      }
      has_lod0_obj = true;
      for (int k = 0; k < 3; ++k) {
        chunk_min[size_t(k)] = std::min(chunk_min[size_t(k)], bmin[size_t(k)]);
        chunk_max[size_t(k)] = std::max(chunk_max[size_t(k)], bmax[size_t(k)]);
      }
    }
  }
  if (has_lod0_obj) {
    lod0_chunk_boxes_.push_back({0, chunk_min, chunk_max});
  }
}

bool WorldBackendLodFilter::overlaps_fine_lod0(const std::array<float, 3>& box_min,
                                               const std::array<float, 3>& box_max) const {
  return overlaps_box_grid(lod0_boxes_, box_min, box_max);
}

bool WorldBackendLodFilter::overlaps_middist(const std::array<float, 3>& box_min,
                                             const std::array<float, 3>& box_max) const {
  return overlaps_box_grid(middist_boxes_, box_min, box_max);
}

bool WorldBackendLodFilter::is_object_suppressed(const std::string& family, int lod,
                                                 const std::array<float, 3>& box_min,
                                                 const std::array<float, 3>& box_max, bool is_secondary_chunk,
                                                 float max_gap, uint8_t far_tier) const {
  if (lod >= 0) {
    const auto it = by_family_.find(family);
    if (it != by_family_.end()) {
      const float gap2 = max_gap * max_gap;
      for (const auto& e : it->second) {
        if (e.lod >= lod) continue;
        float d2 = 0.0f;
        for (int i = 0; i < 3; ++i) {
          const float g =
              std::max({0.0f, box_min[size_t(i)] - e.box_max[size_t(i)], e.box_min[size_t(i)] - box_max[size_t(i)]});
          d2 += g * g;
        }
        if (d2 <= gap2) return true;
      }
    }
  }
  // Suppress coarse secondary non-MIDDIST shells and UberLOD proxies (far_tier >= 2) whenever
  // fine LOD0 covers their 2D footprint; MIDDIST (far_tier == 1) is complementary valley ground.
  if (((is_secondary_chunk && far_tier != 1u) || far_tier >= 2u) && overlaps_fine_lod0(box_min, box_max)) return true;
  if (far_tier >= 2u && overlaps_middist(box_min, box_max)) return true;
  return false;
}

bool WorldBackendLodFilter::is_secondary_chunk_suppressed(const fh1::RenderModel& rmb) const {
  if (lod0_chunk_boxes_.empty() || rmb.objects.empty()) return false;
  std::array<float, 3> bmin{1e30f, 1e30f, 1e30f};
  std::array<float, 3> bmax{-1e30f, -1e30f, -1e30f};
  bool valid = false;
  for (const auto& obj : rmb.objects) {
    if (obj.vertex_count == 0u || obj.stride < 12u) continue;
    std::array<float, 3> obmin{}, obmax{};
    compute_rmb_object_bounds(obj, rmb, obmin, obmax);
    if (obmin[0] > obmax[0]) continue;
    valid = true;
    for (int k = 0; k < 3; ++k) {
      bmin[size_t(k)] = std::min(bmin[size_t(k)], obmin[size_t(k)]);
      bmax[size_t(k)] = std::max(bmax[size_t(k)], obmax[size_t(k)]);
    }
  }
  if (!valid) return false;
  for (const auto& fine : lod0_chunk_boxes_) {
    if (aabb_substantially_covers(bmin, bmax, fine.box_min, fine.box_max)) return true;
  }
  return false;
}

bool PlacedLodDeduplicator::try_add(const fh1::PvsObjectTable& pvs_table, uint32_t mid, uint32_t oid, double gx,
                                    double gy, double gz, double focus_x, double focus_z, double prop_rad,
                                    const fh1::Placement& pl, std::vector<PlacedPropWork>& items,
                                    const PvsLodSpec& pvs_lod) {
  if (mid == 0u || !std::isfinite(gx) || !std::isfinite(gy) || !std::isfinite(gz)) return false;
  const double dx = gx - focus_x;
  const double dz = gz - focus_z;
  const double d2 = dx * dx + dz * dz;
  if (d2 > prop_rad * prop_rad || !placement_matrix_valid(pl)) return false;

  const int64_t qx = static_cast<int64_t>(std::llround(gx * 2.0));
  const int64_t qy = static_cast<int64_t>(std::llround(gy * 2.0));
  const int64_t qz = static_cast<int64_t>(std::llround(gz * 2.0));
  const uint64_t mid_key = pack_id_pos3_key(mid, qx, qy, qz);
  if (!seen_mid_pos_.insert(mid_key).second) return false;

  uint8_t rank = 3u;
  if (oid < pvs_table.objects.size()) {
    const uint32_t flags = pvs_object_flags(pvs_table.objects[oid]);
    rank = pvs_lod_tier_rank(flags);
    // When GPU per-placement 4-tier OBB PVS-LOD is active, allow distinct LOD siblings to coexist
    // so world_cull.comp switches smoothly at exact d0/d1/d2 without CPU popping.
    if (!pvs_lod.valid() && (flags & pvs_flags::kLodMask) != 0u) {
      const uint32_t root_oid = pvs_lod_chain_root(pvs_table, oid);
      const uint64_t root_key = pack_id_pos3_key(root_oid, qx, qy, qz);
      auto it = lod_root_pos_to_index_.find(root_key);
      if (it != lod_root_pos_to_index_.end()) {
        auto& prev = items[it->second];
        if (rank < prev.lod_rank) {
          prev = PlacedPropWork{mid, oid, rank, qx, qz, d2, pl, pvs_lod};
          return false;
        }
        // Keep distinct sub-object meshes sharing the same LOD tier & position (e.g. trunk + canopy).
        if (rank > prev.lod_rank || mid == prev.mid) return false;
      } else {
        lod_root_pos_to_index_.emplace(root_key, items.size());
      }
    }
  }

  items.push_back(PlacedPropWork{mid, oid, rank, qx, qz, d2, pl, pvs_lod});
  return true;
}

bool PlacedLodDeduplicator::accept_emitted_rmb(int64_t qx, int64_t qz, const fh1::RenderModel& rmb, bool is_showroom,
                                               bool (*skip_fn)(std::string_view, bool)) {
  bool any_untiered = false;
  bool any_tiered = false;
  bool any_tiered_accepted = false;
  std::vector<std::pair<uint64_t, int>> to_record;

  for (const auto& obj : rmb.objects) {
    if (obj.vertex_count == 0u || obj.stride < 12u) continue;
    if (skip_fn && skip_fn(obj.name, is_showroom)) continue;
    int lvl = -1;
    const std::string fam = extract_lod_family(obj.name, lvl);
    if (lvl < 0) {
      any_untiered = true;
      continue;
    }
    any_tiered = true;
    const uint64_t fam_hash = static_cast<uint64_t>(std::hash<std::string>{}(fam)) ^ submesh_group_signature(obj);
    const uint64_t key = pack_id_pos3_key(fam_hash, qx, 0, qz);
    auto it = emitted_family_pos_lod_.find(key);
    if (it == emitted_family_pos_lod_.end() || lvl < it->second) {
      any_tiered_accepted = true;
      to_record.emplace_back(key, lvl);
    }
  }

  if (any_tiered && !any_tiered_accepted && !any_untiered) return false;
  for (const auto& [k, lvl] : to_record) {
    auto it = emitted_family_pos_lod_.find(k);
    if (it == emitted_family_pos_lod_.end() || lvl < it->second) emitted_family_pos_lod_[k] = lvl;
  }
  return true;
}

fh1::Placement pvsz_placement_to_file_placement(const fh1data::PvszPlacement& pl_rec) {
  constexpr double kF[3] = {1.0, 1.0, -1.0};
  fh1::Placement pl{};
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < 3; ++c) pl.linear[size_t(r)][size_t(c)] = double(pl_rec.rotation[size_t(3 * c + r)]) * kF[r];
    pl.offset[size_t(r)] = kF[r] * double(pl_rec.position[size_t(r)]);
  }
  return pl;
}

double effective_pvs_travel_margin(const StreamingPolicy& policy) {
  return std::max(policy.pvs_coverage_safety_m, policy.prefetch_max_lead_m + policy.visual_recenter_m + 120.0);
}

uint32_t resolve_world_draw_lod_flags(uint8_t mat_fade, bool has_pvs_lod) {
  if (has_pvs_lod) return 0u;
  return (mat_fade >= 1u && mat_fade <= 3u) ? (64u << mat_fade) : 0u;
}

void PvszStreamWork::init(const fh1::PvsObjectTable& pvs_table) {
  main_mask.build(pvs_table);
}

void PvszStreamWork::add_primary(uint32_t mid) {
  if (mid > 0u && seen_primary.insert(mid).second) primary_world_ids.push_back(mid);
}

void PvszStreamWork::record_world_lod_spec(uint32_t mid, const PvsLodSpec& lod_spec, bool from_active_zone) {
  // Active hex zone (ring 0) is authoritative for world chunk PVS-LOD; never let
  // neighboring rings (ring > 0) erase or widen an active-zone LOD guard.
  if (!from_active_zone && active_zone_lod_mids.count(mid) != 0u) return;
  if (!lod_spec.valid()) {
    unguarded_world_mids.insert(mid);
    world_lod_specs.erase(mid);
    if (from_active_zone) active_zone_lod_mids.insert(mid);
    return;
  }
  if (unguarded_world_mids.count(mid) != 0u) return;
  if (from_active_zone) active_zone_lod_mids.insert(mid);
  auto [it, inserted] = world_lod_specs.emplace(mid, lod_spec);
  if (inserted) return;
  const float dx = it->second.obb_center_game[0] - lod_spec.obb_center_game[0];
  const float dy = it->second.obb_center_game[1] - lod_spec.obb_center_game[1];
  const float dz = it->second.obb_center_game[2] - lod_spec.obb_center_game[2];
  if (dx * dx + dy * dy + dz * dz > 1.0f) {
    unguarded_world_mids.insert(mid);
    world_lod_specs.erase(it);
    return;
  }
  it->second.pvs_flags |= (lod_spec.pvs_flags & 0x3800u);
  if ((lod_spec.pvs_flags & 0x4000u) == 0u) it->second.pvs_flags &= ~0x4000u;
  it->second.d0_sq = std::max(it->second.d0_sq, lod_spec.d0_sq);
  it->second.d1_sq = std::max(it->second.d1_sq, lod_spec.d1_sq);
  it->second.d2_sq = std::max(it->second.d2_sq, lod_spec.d2_sq);
}

void PvszStreamWork::finalize_world_lists() {
  for (uint32_t mid : zone_primary_mids) {
    if (!main_mask.is_non_main_only(mid) && (!pvs_rejected.count(mid) || pvs_accepted.count(mid))) add_primary(mid);
  }
  secondary_world_ids.clear();
  for (uint32_t mid : zone_secondary_mids) {
    if (!seen_primary.count(mid) && !main_mask.is_non_main_only(mid) &&
        (!pvs_rejected.count(mid) || pvs_accepted.count(mid))) {
      secondary_world_ids.push_back(mid);
    }
  }
}

}  // namespace world
