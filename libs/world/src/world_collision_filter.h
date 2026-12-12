// FH1/FH2 .fiz collision triangle filtering, 8m tile-apron centroid deduplication,
// and VFS surfaceTypes.xml -> drive::SurfaceTyre / FrictionScale resolution.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "drive/mesh_ground.h"
#include "fh1data/collision.h"
#include "fh1data/xml_surface_physics.h"
#include "shift/vfs/vfs.h"
#include "world/world_backend.h"

namespace world {

inline constexpr uint8_t kCameraCollisionSurface = 49u;
inline constexpr uint8_t kCarCollisionFlagMask = 0x08u;
inline constexpr uint16_t kAlwaysActiveRouteMask = 0x8000u;

// Half-open [x0, x1) x [z0, z1) core cell bounds for a .col lattice tile.
struct TileCellRect {
  double x0 = 0.0;
  double z0 = 0.0;
  double x1 = 0.0;
  double z1 = 0.0;
  bool valid = false;
};

struct FilteredFizTile {
  const fh1::FizTile* tile = nullptr;
  uint32_t cell = 0;
  bool has_cell = false;
  int64_t tile_id = -1;
};

struct CollisionFilterStats {
  size_t input_triangles = 0;
  size_t kept_triangles = 0;
  size_t dropped_camera_collision = 0;
  size_t dropped_non_car_flags = 0;
  size_t dropped_route_mask = 0;
  size_t dropped_apron_overlap = 0;
};

// Parsed surfaceTypes.xml physics table providing per-surface FrictionScale and
// drive::SurfaceTyre parameters for MeshGround.
class CollisionSurfaceTable {
 public:
  void clear();
  bool load_from_vfs(const shift::vfs::VirtualFileSystem& vfs);
  bool parse_xml(std::string_view xml);
  bool overlay_xml(std::string_view xml);

  bool empty() const { return surfaces_.empty(); }
  size_t size() const { return surfaces_.size(); }
  float grip(int surface) const;
  drive::SurfaceTyre surface_tyre(int surface) const;
  std::vector<drive::SurfaceTyre> build_surface_tyres() const;

 private:
  std::vector<fh1::SurfaceType> surfaces_;
  fh1::SurfacePhysicsTable physics_table_;
};

// Builds a tile's 16-bit route mask: 0x8000 (always active) plus (1 << e) for
// each route entry e < min(tile.routes.size(), 15) matching `active_route`.
uint16_t compute_fiz_route_mask(const fh1::FizTile& tile, int active_route);

// Returns true iff a .fiz triangle collides with vehicles on `route_mask`:
// excludes CameraCollision (surface 49), non-car triangles ((flags & 0x08) == 0),
// and inactive event-route geometry ((word & route_mask) == 0).
bool fiz_triangle_collides_with_car(const fh1::FizTriangle& tri, uint16_t route_mask);

// Computes the half-open [x0, x1) x [z0, z1) core lattice cell rect for `cell`.
TileCellRect col_record_cell_rect(const fh1::ColIndex& col_index, uint32_t cell);

// Returns true iff a triangle belongs to this tile's 100x100m core cell (dropping
// 8m apron duplicates owned by neighboring lattice cells). When `cell.valid` is
// false, gracefully keeps all triangles.
bool fiz_triangle_in_core_cell(const std::array<float, 3>& a, const std::array<float, 3>& b,
                               const std::array<float, 3>& c, const TileCellRect& cell,
                               const fh1::ColIndex* col_index = nullptr,
                               const std::unordered_set<uint32_t>* occupied_cells = nullptr);

// Builds a filtered BVH8 drive::MeshGround from parsed .fiz tiles, applying car
// collision flags, route masks, 8m apron deduplication, and SurfaceTyre/grip.
std::shared_ptr<drive::MeshGround> build_filtered_fiz_mesh_ground(
    std::span<const FilteredFizTile> tiles, int active_route, const fh1::ColIndex* col_index = nullptr,
    const std::unordered_set<uint32_t>* occupied_cells = nullptr, const CollisionSurfaceTable* surfaces = nullptr,
    CollisionFilterStats* out_stats = nullptr, bool allow_untagged_fallback = false, uint64_t trace_id = 0);

// Appends filtered non-vertical .fiz triangles as fallback debug scenery.
void append_filtered_fiz_scenery(std::span<const FilteredFizTile> tiles, int active_route,
                                 const fh1::ColIndex* col_index, const std::unordered_set<uint32_t>* occupied_cells,
                                 std::vector<WorldTriangle>& out_scenery, bool allow_untagged_fallback = false);

}  // namespace world
