#include "world/world_pvs.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace world {
namespace {

bool is_all_zero_rotation(const std::array<float, 9>& h) {
  for (float v : h) {
    if (v != 0.0f) return false;
  }
  return true;
}

bool is_world_space_identity_rotation(const std::array<float, 9>& h) {
  constexpr std::array<float, 9> kDiagNegZ{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, -1.0f};
  for (size_t i = 0; i < 9; ++i) {
    if (std::fabs(h[i] - kDiagNegZ[i]) > 1e-4f) return false;
  }
  return true;
}

std::array<float, 3> mat3_mul_vec3(const std::array<std::array<double, 3>, 3>& R, const std::array<float, 3>& v) {
  return {
      static_cast<float>(R[0][0] * v[0] + R[0][1] * v[1] + R[0][2] * v[2]),
      static_cast<float>(R[1][0] * v[0] + R[1][1] * v[1] + R[1][2] * v[2]),
      static_cast<float>(R[2][0] * v[0] + R[2][1] * v[1] + R[2][2] * v[2]),
  };
}

}  // namespace

// --- PvsObb ------------------------------------------------------------------

PvsObb PvsObb::from_model_obb(const fh1::PvsModelObb& raw) {
  PvsObb out;
  out.axes[0] = {raw.values[0], raw.values[1], raw.values[2]};
  out.axes[1] = {raw.values[3], raw.values[4], raw.values[5]};
  out.axes[2] = {raw.values[6], raw.values[7], raw.values[8]};
  out.center = {raw.values[9], raw.values[10], raw.values[11]};
  out.half_extents = {raw.values[12], raw.values[13], raw.values[14]};
  return out;
}

PvsObb PvsObb::transformed_by_placement(const fh1data::PvszPlacement& placement) const {
  const bool zero_rot = is_all_zero_rotation(placement.rotation);
  if (placement.is_world_space() && (zero_rot || is_world_space_identity_rotation(placement.rotation))) {
    return *this;
  }

  // File-frame rigid placement: R[r][c] = h[3*c + r] * F[r], F = diag(1, 1, -1),
  // offset = (pos.x, pos.y, -pos.z).
  std::array<std::array<double, 3>, 3> R{{{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}};
  if (!zero_rot) {
    constexpr double kF[3] = {1.0, 1.0, -1.0};
    for (int r = 0; r < 3; ++r) {
      for (int c = 0; c < 3; ++c) {
        R[static_cast<size_t>(r)][static_cast<size_t>(c)] =
            static_cast<double>(placement.rotation[static_cast<size_t>(3 * c + r)]) * kF[r];
      }
    }
  }

  PvsObb out;
  for (int i = 0; i < 3; ++i) {
    out.axes[static_cast<size_t>(i)] = mat3_mul_vec3(R, axes[static_cast<size_t>(i)]);
  }
  const std::array<float, 3> rot_center = mat3_mul_vec3(R, center);
  out.center = {
      rot_center[0] + placement.position[0],
      rot_center[1] + placement.position[1],
      rot_center[2] - placement.position[2],
  };
  out.half_extents = half_extents;
  return out;
}

double PvsObb::closest_distance_sq_file(const std::array<double, 3>& point_file) const {
  const double dx = point_file[0] - static_cast<double>(center[0]);
  const double dy = point_file[1] - static_cast<double>(center[1]);
  const double dz = point_file[2] - static_cast<double>(center[2]);
  double dist_sq = 0.0;
  for (int i = 0; i < 3; ++i) {
    const auto& axis = axes[static_cast<size_t>(i)];
    const double proj = dx * static_cast<double>(axis[0]) + dy * static_cast<double>(axis[1]) +
                        dz * static_cast<double>(axis[2]);
    const double extent = std::max(0.0, static_cast<double>(half_extents[static_cast<size_t>(i)]));
    const double excess = std::fabs(proj) - extent;
    if (excess > 0.0) {
      dist_sq += excess * excess;
    }
  }
  return dist_sq;
}

double PvsObb::closest_distance_sq_game(const std::array<double, 3>& point_game) const {
  return closest_distance_sq_file({point_game[0], point_game[1], -point_game[2]});
}

// --- PvsFilterResult ---------------------------------------------------------

bool PvsFilterResult::contains_world_model(uint16_t render_model_index) const {
  return std::binary_search(visible_world_models.begin(), visible_world_models.end(), render_model_index);
}

bool PvsFilterResult::contains_local_model(uint16_t render_model_index) const {
  return std::binary_search(visible_local_models.begin(), visible_local_models.end(), render_model_index);
}

// --- PvsEvaluator ------------------------------------------------------------

bool PvsEvaluator::view_allows_flags(uint32_t flags, PvsViewKind view) {
  switch (view) {
    case PvsViewKind::kMain:
    case PvsViewKind::kReflection:
      return (flags & pvs_flags::kNonMainMask) == 0u;
    case PvsViewKind::kCubemap:
      return (flags & pvs_flags::kShadowOnly) == 0u;
    case PvsViewKind::kShadow:
      return (flags & pvs_flags::kCubemapOnly) == 0u;
  }
  return false;
}

bool PvsEvaluator::evaluate_lod_tiers(uint32_t flags, double dist_sq, const std::array<float, 3>& distances,
                                      PvsViewKind view) {
  if (!view_allows_flags(flags, view)) return false;

  const double d0_sq = static_cast<double>(distances[0]) * static_cast<double>(distances[0]);
  const double d1_sq = static_cast<double>(distances[1]) * static_cast<double>(distances[1]);
  const double d2_sq = static_cast<double>(distances[2]) * static_cast<double>(distances[2]);

  // Cubemap (views 0..5) and reflection (views 6..8) clamp dist_sq >= d1^2.
  if (view == PvsViewKind::kCubemap || view == PvsViewKind::kReflection) {
    if (dist_sq < d1_sq) dist_sq = d1_sq;
  }

  // No LOD bits set or bypass bit (bit 31) set -> always draw.
  if ((flags & pvs_flags::kLodMask) == 0u || (flags & pvs_flags::kBypassLod) != 0u) {
    return true;
  }

  // Exact 4-tier selector:
  //   tier 3 (dist >= d2): LOD2 set AND bit 14 (cull past d2) clear
  //   tier 2 (d1 <= dist < d2): LOD2 set
  //   tier 0 (dist < d0): LOD0 set
  //   tier 1 (d0 <= dist < d1): LOD1 set
  if (dist_sq >= d2_sq) {
    return ((flags & pvs_flags::kLod2) != 0u) && ((flags & pvs_flags::kCullPastD2) == 0u);
  }
  if (dist_sq >= d1_sq) {
    return (flags & pvs_flags::kLod2) != 0u;
  }
  if (dist_sq < d0_sq) {
    return (flags & pvs_flags::kLod0) != 0u;
  }
  return (flags & pvs_flags::kLod1) != 0u;
}

bool PvsEvaluator::evaluate_object_lod(uint32_t flags, const PvsObb& obb_file,
                                       const std::array<double, 3>& camera_game,
                                       const std::array<float, 3>& distances, PvsViewKind view, double* out_dist_sq) {
  const double dist_sq = obb_file.closest_distance_sq_game(camera_game);
  if (out_dist_sq) *out_dist_sq = dist_sq;
  return evaluate_lod_tiers(flags, dist_sq, distances, view);
}

PvsFilterResult PvsEvaluator::filter_visible_models(const fh1data::PvszZone& zone,
                                                    const fh1::PvsObjectTable& object_table,
                                                    const std::array<double, 3>& camera_game,
                                                    const PvsFilterOptions& options, int32_t zone_id) {
  PvsFilterResult result;
  result.active_zone_id = zone_id;

  const size_t count = std::min(zone.raw_object_ids.size(), zone.placements.size());
  result.visible.reserve(count);

  for (size_t i = 0; i < count; ++i) {
    const uint32_t raw_id = zone.raw_object_ids[i];
    const uint32_t obj_id = fh1data::PvszZone::object_id(raw_id);
    if (obj_id >= object_table.objects.size()) continue;

    const fh1::PvsObject& obj = object_table.objects[obj_id];
    const uint16_t member = obj.member;
    if (member == 0 && !object_table.model_lists_zero_based) continue;

    const fh1data::PvszPlacement& placement = zone.placements[i];
    const bool is_ws = placement.is_world_space();
    if (is_ws && !options.include_world_space) continue;
    if (!is_ws && !options.include_local_space) continue;

    ++result.evaluated;

    const uint32_t flags = pvs_object_flags(obj);
    if (!view_allows_flags(flags, options.view)) {
      ++result.culled_view_flags;
      continue;
    }

    if (options.view == PvsViewKind::kReflection) {
      if (i >= zone.reflection_visible.size() || zone.reflection_visible[i] == 0u) {
        ++result.culled_reflection;
        continue;
      }
    }

    if (!placement.shown_on_route(options.route)) {
      ++result.culled_route;
      continue;
    }

    double dist_sq = 0.0;
    const size_t obb_idx =
        object_table.model_lists_zero_based ? static_cast<size_t>(member) : static_cast<size_t>(member - 1u);
    if (obb_idx < object_table.model_obbs.size()) {
      const PvsObb obb = PvsObb::from_model_obb(object_table.model_obbs[obb_idx]).transformed_by_placement(placement);
      dist_sq = obb.closest_distance_sq_game(camera_game);
    } else if (options.require_valid_obb) {
      ++result.culled_lod;
      continue;
    } else {
      const double dx = camera_game[0] - static_cast<double>(placement.position[0]);
      const double dy = camera_game[1] - static_cast<double>(placement.position[1]);
      const double dz = camera_game[2] - static_cast<double>(placement.position[2]);
      dist_sq = dx * dx + dy * dy + dz * dz;
    }

    if (!evaluate_lod_tiers(flags, dist_sq, placement.distances, options.view)) {
      ++result.culled_lod;
      continue;
    }

    PvsVisibleEntry entry;
    entry.zone_entry_index = static_cast<uint32_t>(i);
    entry.object_id = obj_id;
    entry.render_model_index = member;
    entry.lod_sibling_delta = obj.field_2;
    entry.flags = flags;
    entry.distance_sq = dist_sq;
    entry.world_space = is_ws;
    entry.visibility_flag = fh1data::PvszZone::object_flag_bit31(raw_id);
    result.visible.push_back(entry);

    if (is_ws) {
      result.visible_world_models.push_back(member);
    } else {
      result.visible_local_models.push_back(member);
    }
  }

  std::sort(result.visible_world_models.begin(), result.visible_world_models.end());
  result.visible_world_models.erase(std::unique(result.visible_world_models.begin(), result.visible_world_models.end()),
                                    result.visible_world_models.end());
  std::sort(result.visible_local_models.begin(), result.visible_local_models.end());
  result.visible_local_models.erase(std::unique(result.visible_local_models.begin(), result.visible_local_models.end()),
                                    result.visible_local_models.end());
  return result;
}

bool PvsEvaluator::load_hex_grid(const std::filesystem::path& hex_path, std::string* error) {
  return fh1data::HexGrid::load_file(hex_path, hex_grid_, error);
}

bool PvsEvaluator::load_lookup(const std::filesystem::path& lookup_path,
                               const std::filesystem::path& filename_map_path, std::string* error) {
  fh1data::PvszLookup lk;
  if (!fh1data::PvszLookup::load_file(lookup_path, lk, error)) return false;
  fh1data::FilenameMap fm;
  if (!fh1data::FilenameMap::load_file(filename_map_path, fm, error)) return false;
  lookup_ = std::move(lk);
  filenames_ = std::move(fm);
  return true;
}

void PvsEvaluator::set_hex_grid(fh1data::HexGrid grid) { hex_grid_ = std::move(grid); }

void PvsEvaluator::set_lookup(fh1data::PvszLookup lookup, fh1data::FilenameMap filenames) {
  lookup_ = std::move(lookup);
  filenames_ = std::move(filenames);
}

int32_t PvsEvaluator::lookup_zone(double game_x, double game_z, int max_bfs_rings) const {
  return hex_grid_.lookup_zone(game_x, game_z, max_bfs_rings);
}

std::vector<int32_t> PvsEvaluator::active_zone_ring(double game_x, double game_z, int max_bfs_rings) const {
  return hex_grid_.active_zone_ring(game_x, game_z, max_bfs_rings);
}

std::string PvsEvaluator::zone_filename(int32_t zone_id) const {
  if (zone_id < 0) return {};
  return lookup_.zone_filename(static_cast<uint32_t>(zone_id), filenames_);
}

PvsFilterResult PvsEvaluator::filter_visible_models(const fh1data::PvszZone& zone,
                                                    const std::array<double, 3>& camera_game,
                                                    const PvsFilterOptions& options) const {
  if (!object_table_) return PvsFilterResult{};
  const int32_t active_zone = hex_grid_.empty() ? -1 : hex_grid_.lookup_zone(camera_game[0], camera_game[2]);
  return filter_visible_models(zone, *object_table_, camera_game, options, active_zone);
}

}  // namespace world
