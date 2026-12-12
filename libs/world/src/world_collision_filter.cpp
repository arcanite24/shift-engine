#include "world_collision_filter.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "world/collision_trace.h"

namespace world {
namespace {

std::array<float, 3> fiz_surface_debug_color(uint8_t surface) {
  switch (surface) {
    case 0:
    case 1:
      return {0.26f, 0.27f, 0.29f};  // asphalt
    case 2:
    case 3:
      return {0.65f, 0.18f, 0.16f};  // curb / rumble
    case 4:
    case 5:
      return {0.24f, 0.42f, 0.20f};  // grass
    case 6:
    case 7:
      return {0.58f, 0.50f, 0.36f};  // gravel / sand
    default:
      return {0.36f, 0.40f, 0.34f};
  }
}

bool read_surface_xml_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string& out_xml) {
  out_xml.clear();
  std::vector<uint8_t> bytes;
  static constexpr std::array<const char*, 3> kLoosePaths = {
      "media/physics/surfacetypes.xml",
      "media/surfacetypes.xml",
      "physics/surfacetypes.xml",
  };
  for (const char* path : kLoosePaths) {
    if (vfs.read_file(path, bytes, nullptr) && !bytes.empty()) {
      out_xml.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
      return true;
    }
  }
  static constexpr std::array<const char*, 2> kZipMembers = {
      "surfacetypes.xml",
      "physics/surfacetypes.xml",
  };
  for (const char* member : kZipMembers) {
    if (vfs.read_nested_member("media/physics.zip", member, bytes, nullptr) && !bytes.empty()) {
      out_xml.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
      return true;
    }
  }
  return false;
}

bool read_surface_overlay_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string& out_xml) {
  out_xml.clear();
  std::vector<uint8_t> bytes;
  static constexpr std::array<const char*, 2> kOverlayMembers = {
      "physics/surfacetypes.xml",
      "surfacetypes.xml",
  };
  for (const char* member : kOverlayMembers) {
    if (vfs.read_nested_member("title-update-v4/media.zip", member, bytes, nullptr) && !bytes.empty()) {
      out_xml.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
      return true;
    }
  }
  return false;
}

bool tiles_all_untagged(std::span<const FilteredFizTile> tiles) {
  for (const auto& entry : tiles) {
    if (!entry.tile) continue;
    const auto& tile = *entry.tile;
    if (!tile.routes.empty()) return false;
    for (const auto& tri : tile.triangles) {
      if (tri.flags != 0u || tri.word != 0u || tri.surface == kCameraCollisionSurface) return false;
    }
  }
  return true;
}

bool centroid_owned_elsewhere(const fh1::ColIndex& col_index, const std::unordered_set<uint32_t>& occupied_cells,
                              double cx, double cz) {
  const double s = double(col_index.cell_size);
  if (s <= 0.0 || col_index.width == 0u || col_index.height == 0u) return false;
  if (cx < double(col_index.x0) || cz < double(col_index.z0)) return false;
  const int ci = int(std::floor((cx - double(col_index.x0)) / s));
  const int cj = int(std::floor((cz - double(col_index.z0)) / s));
  if (ci < 0 || cj < 0 || uint32_t(ci) >= col_index.width || uint32_t(cj) >= col_index.height) return false;
  const uint32_t cidx = uint32_t(cj) * col_index.width + uint32_t(ci);
  return occupied_cells.find(cidx) != occupied_cells.end();
}

TileCellRect resolve_tile_cell(const FilteredFizTile& entry, const fh1::ColIndex* col_index) {
  if (!entry.has_cell || !col_index) return {};
  return col_record_cell_rect(*col_index, entry.cell);
}

bool accept_filtered_triangle(const fh1::FizTile& tile, const fh1::FizTriangle& tri, uint16_t route_mask,
                              const TileCellRect& cell_rect, const fh1::ColIndex* col_index,
                              const std::unordered_set<uint32_t>* occupied_cells, bool ignore_flags_and_word,
                              CollisionFilterStats* stats) {
  if (tri.v[0] >= tile.vertices.size() || tri.v[1] >= tile.vertices.size() || tri.v[2] >= tile.vertices.size()) {
    return false;
  }
  if (stats) ++stats->input_triangles;
  if (tri.surface == kCameraCollisionSurface) {
    if (stats) ++stats->dropped_camera_collision;
    return false;
  }
  if (!ignore_flags_and_word) {
    if ((tri.flags & kCarCollisionFlagMask) == 0u) {
      if (stats) ++stats->dropped_non_car_flags;
      return false;
    }
    if ((tri.word & route_mask) == 0u) {
      if (stats) ++stats->dropped_route_mask;
      return false;
    }
  }
  const auto& a = tile.vertices[tri.v[0]];
  const auto& b = tile.vertices[tri.v[1]];
  const auto& c = tile.vertices[tri.v[2]];
  if (!fiz_triangle_in_core_cell(a, b, c, cell_rect, col_index, occupied_cells)) {
    if (stats) ++stats->dropped_apron_overlap;
    return false;
  }
  if (stats) ++stats->kept_triangles;
  return true;
}

}  // namespace

void CollisionSurfaceTable::clear() {
  surfaces_.clear();
  physics_table_ = fh1::SurfacePhysicsTable{};
}

bool CollisionSurfaceTable::parse_xml(std::string_view xml) {
  clear();
  if (!fh1::parse_surface_types(xml, surfaces_, nullptr) || surfaces_.empty()) {
    clear();
    return false;
  }
  (void)fh1::parse_surface_physics_table(xml, physics_table_);
  return true;
}

bool CollisionSurfaceTable::overlay_xml(std::string_view xml) {
  if (surfaces_.empty()) return parse_xml(xml);
  if (!fh1::overlay_surface_types(xml, surfaces_, nullptr)) return false;
  fh1::SurfacePhysicsTable extra_tbl;
  if (fh1::parse_surface_physics_table(xml, extra_tbl)) {
    if (!extra_tbl.category_pairs.empty()) physics_table_.category_pairs = std::move(extra_tbl.category_pairs);
    for (size_t i = 0; i < extra_tbl.surfaces.size(); ++i) {
      if (i >= physics_table_.surfaces.size()) {
        physics_table_.surfaces.push_back(extra_tbl.surfaces[i]);
      } else if (extra_tbl.surfaces[i].defined) {
        physics_table_.surfaces[i] = extra_tbl.surfaces[i];
      }
    }
  }
  return true;
}

bool CollisionSurfaceTable::load_from_vfs(const shift::vfs::VirtualFileSystem& vfs) {
  clear();
  std::string xml;
  if (!read_surface_xml_from_vfs(vfs, xml) || !parse_xml(xml)) return false;
  std::string overlay;
  if (read_surface_overlay_from_vfs(vfs, overlay)) (void)overlay_xml(overlay);
  return !surfaces_.empty();
}

float CollisionSurfaceTable::grip(int surface) const {
  if (surface >= 0 && size_t(surface) < surfaces_.size()) return surfaces_[size_t(surface)].friction_scale;
  return surfaces_.empty() ? 1.0f : surfaces_[0].friction_scale;
}

drive::SurfaceTyre CollisionSurfaceTable::surface_tyre(int surface) const {
  drive::SurfaceTyre t{};
  if (surface >= 0 && size_t(surface) < surfaces_.size()) {
    const auto& s = surfaces_[size_t(surface)];
    t.rear_grip = s.rear_grip;
    t.off_roadness = s.off_roadness;
    t.off_road_peak_sa = s.off_road_peak_sa;
    t.handbrake_grip = s.handbrake_grip;
    t.tcs_speed_scale = s.tcs_speed_scale;
    t.max_steering_lock_cap = s.max_steering_lock_cap;
    t.steering_rate_mult = s.steering_rate_mult;
    t.aero_drag_scale = s.aero_drag_scale;
    t.linear_drag = s.linear_drag;
    t.angular_drag = s.angular_drag;
    t.steer_torque_scale = s.friction_torque_scale;
    t.vel_peak0 = s.vel_peak0;
    t.vel_peak = s.vel_peak;
    t.vel_long0 = s.vel_long0;
    t.vel_long = s.vel_long;
    t.vel_lat0 = s.vel_lat0;
    t.vel_lat = s.vel_lat;
    t.bump_noise_type = s.bump_noise_type;
    t.bump_frequency = s.bump_frequency;
    t.bump_clamp_min = s.bump_clamp_min;
    t.bump_clamp_max = s.bump_clamp_max;
    t.bump_scale = s.bump_scale;
    t.bump_offset = s.bump_offset;
    t.bump_rumble = s.bump_rumble;
    t.is_springy = s.is_springy;
    t.spring_k = s.spring_k;
    t.spring_comp_d = s.spring_comp_d;
    t.spring_reb_d = s.spring_reb_d;
    t.spring_norm_y_cutoff = s.spring_norm_y_cutoff;
    t.spring_speed_cutoff = s.spring_speed_cutoff;
    t.is_penalty_surface = s.is_penalty_surface;
    t.is_hand_of_god = s.is_hand_of_god;
  }
  if (surface >= 0 && size_t(surface) < physics_table_.surfaces.size()) {
    const auto& det = physics_table_.surfaces[size_t(surface)];
    t.chase_cam_spring_mult = det.chase_cam_spring_multiplier;
    const std::string& cat =
        !det.category.empty()
            ? det.category
            : (surface >= 0 && size_t(surface) < surfaces_.size() ? surfaces_[size_t(surface)].category : det.category);
    const fh1::SurfaceCategoryPair* cp =
        cat.empty() ? nullptr : fh1::find_surface_category_pair(physics_table_, "Car", cat);
    if (!cp) cp = fh1::find_surface_category_pair(physics_table_, "Default", "Default");
    if (cp) {
      t.coll_elasticity = cp->elasticity;
      t.coll_friction = cp->friction_coefficient;
      t.coll_low_speed_friction = cp->has_low_speed_friction ? double(cp->low_speed_friction_coefficient) : -1.0;
      t.coll_noise_freq = cp->friction_noise_freq_scale;
      t.coll_noise_in0 = cp->friction_noise_input0;
      t.coll_noise_in1 = cp->friction_noise_input1;
      t.coll_noise_add0 = cp->friction_noise_output_add0;
      t.coll_noise_add1 = cp->friction_noise_output_add1;
    }
  }
  return t;
}

std::vector<drive::SurfaceTyre> CollisionSurfaceTable::build_surface_tyres() const {
  std::vector<drive::SurfaceTyre> tyres;
  tyres.reserve(surfaces_.size());
  for (size_t i = 0; i < surfaces_.size(); ++i) tyres.push_back(surface_tyre(int(i)));
  return tyres;
}

uint16_t compute_fiz_route_mask(const fh1::FizTile& tile, int active_route) {
  uint16_t mask = kAlwaysActiveRouteMask;
  const size_t n = std::min<size_t>(tile.routes.size(), 15u);
  for (size_t e = 0; e < n; ++e) {
    if (int(tile.routes[e]) == active_route) mask |= uint16_t(1u << e);
  }
  return mask;
}

bool fiz_triangle_collides_with_car(const fh1::FizTriangle& tri, uint16_t route_mask) {
  return tri.surface != kCameraCollisionSurface && (tri.flags & kCarCollisionFlagMask) != 0u &&
         (tri.word & route_mask) != 0u;
}

TileCellRect col_record_cell_rect(const fh1::ColIndex& col_index, uint32_t cell) {
  TileCellRect r{};
  if (col_index.width == 0u || col_index.cell_size <= 0.0f) return r;
  const uint32_t i = cell % col_index.width;
  const uint32_t j = cell / col_index.width;
  const double s = double(col_index.cell_size);
  r.x0 = double(col_index.x0) + double(i) * s;
  r.z0 = double(col_index.z0) + double(j) * s;
  r.x1 = r.x0 + s;
  r.z1 = r.z0 + s;
  r.valid = true;
  return r;
}

bool fiz_triangle_in_core_cell(const std::array<float, 3>& a, const std::array<float, 3>& b,
                               const std::array<float, 3>& c, const TileCellRect& cell, const fh1::ColIndex* col_index,
                               const std::unordered_set<uint32_t>* occupied_cells) {
  if (!cell.valid) return true;
  const double cx = (double(a[0]) + double(b[0]) + double(c[0])) / 3.0;
  const double cz = (double(a[2]) + double(b[2]) + double(c[2])) / 3.0;
  if (cx >= cell.x0 && cx < cell.x1 && cz >= cell.z0 && cz < cell.z1) return true;
  if (!col_index || !occupied_cells) return false;
  // Mirror FH1 collision.cpp: drop apron triangles owned by an occupied neighbor,
  // but retain world-edge triangles overhanging an empty cell if they intersect this cell.
  if (centroid_owned_elsewhere(*col_index, *occupied_cells, cx, cz)) return false;
  const double min_x = std::min({double(a[0]), double(b[0]), double(c[0])});
  const double max_x = std::max({double(a[0]), double(b[0]), double(c[0])});
  const double min_z = std::min({double(a[2]), double(b[2]), double(c[2])});
  const double max_z = std::max({double(a[2]), double(b[2]), double(c[2])});
  return !(max_x < cell.x0 || min_x > cell.x1 || max_z < cell.z0 || min_z > cell.z1);
}

std::shared_ptr<drive::MeshGround> build_filtered_fiz_mesh_ground(std::span<const FilteredFizTile> tiles,
                                                                  int active_route, const fh1::ColIndex* col_index,
                                                                  const std::unordered_set<uint32_t>* occupied_cells,
                                                                  const CollisionSurfaceTable* surfaces,
                                                                  CollisionFilterStats* out_stats,
                                                                  bool allow_untagged_fallback, uint64_t trace_id) {
  if (out_stats) *out_stats = CollisionFilterStats{};
  const bool ignore_tags = allow_untagged_fallback && tiles_all_untagged(tiles);

  size_t total_tris = 0;
  for (const auto& entry : tiles) {
    if (entry.tile) total_tris += entry.tile->triangles.size();
  }
  std::vector<std::array<float, 3>> positions;
  std::vector<float> grip;
  std::vector<uint8_t> surface;
  positions.reserve(total_tris * 3u);
  grip.reserve(total_tris);
  surface.reserve(total_tris);

  std::vector<collision_trace::TileRange> ranges;
  for (const auto& entry : tiles) {
    if (!entry.tile) continue;
    const size_t first = surface.size();
    const auto& tile = *entry.tile;
    const uint16_t mask = compute_fiz_route_mask(tile, active_route);
    const TileCellRect rect = resolve_tile_cell(entry, col_index);
    for (const auto& tri : tile.triangles) {
      if (!accept_filtered_triangle(tile, tri, mask, rect, col_index, occupied_cells, ignore_tags, out_stats)) continue;
      positions.push_back(tile.vertices[tri.v[0]]);
      positions.push_back(tile.vertices[tri.v[1]]);
      positions.push_back(tile.vertices[tri.v[2]]);
      grip.push_back(surfaces ? surfaces->grip(int(tri.surface)) : 1.0f);
      surface.push_back(tri.surface);
    }
    if (trace_id) ranges.push_back({entry.tile_id, entry.cell, first, surface.size()});
  }
  if (positions.empty()) return nullptr;

  auto mesh = std::make_shared<drive::MeshGround>(std::move(positions), std::move(grip), std::move(surface));
  if (surfaces && !surfaces->empty()) mesh->set_surface_tyres(surfaces->build_surface_tyres());
  if (trace_id) collision_trace::prepared(mesh, trace_id, std::move(ranges));
  return mesh;
}

void append_filtered_fiz_scenery(std::span<const FilteredFizTile> tiles, int active_route,
                                 const fh1::ColIndex* col_index, const std::unordered_set<uint32_t>* occupied_cells,
                                 std::vector<WorldTriangle>& out_scenery, bool allow_untagged_fallback) {
  const bool ignore_tags = allow_untagged_fallback && tiles_all_untagged(tiles);
  for (const auto& entry : tiles) {
    if (!entry.tile) continue;
    const auto& tile = *entry.tile;
    const uint16_t mask = compute_fiz_route_mask(tile, active_route);
    const TileCellRect rect = resolve_tile_cell(entry, col_index);
    for (const auto& tri : tile.triangles) {
      if (std::fabs(tri.normal[1]) < 0.25f) continue;
      if (!accept_filtered_triangle(tile, tri, mask, rect, col_index, occupied_cells, ignore_tags, nullptr)) continue;
      WorldTriangle wt{};
      wt.a = tile.vertices[tri.v[0]];
      wt.b = tile.vertices[tri.v[1]];
      wt.c = tile.vertices[tri.v[2]];
      wt.normal = tri.normal;
      wt.color = fiz_surface_debug_color(tri.surface);
      wt.surface = tri.surface;
      out_scenery.push_back(wt);
    }
  }
}

}  // namespace world
