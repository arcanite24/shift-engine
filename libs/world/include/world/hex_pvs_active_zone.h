#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "fh1data/placements.h"
#include "forzatech360/hex_pvs.h"

namespace world {

// Per-placement / per-chunk retail 4-tier OBB LOD descriptor extracted from
// Colorado_00.pvs + active .pvsz placements and evaluated per-frame on GPU
// (world_cull.comp) and CPU (unit tests).
struct PvsLodSpec {
  std::array<float, 3> obb_center_game{0.0f, 0.0f, 0.0f};
  std::array<float, 3> obb_axis0_game{1.0f, 0.0f, 0.0f};
  std::array<float, 3> obb_axis1_game{0.0f, 1.0f, 0.0f};
  std::array<float, 3> obb_half_ext{0.0f, 0.0f, 0.0f};
  float d0_sq = 0.0f;
  float d1_sq = 0.0f;
  float d2_sq = 0.0f;
  // Bit 0: spec valid; bits 11..13: kLod0/1/2; bit 14: kCullPastD2; bit 31: kBypassLod.
  uint32_t pvs_flags = 0u;

  bool valid() const { return (pvs_flags & 1u) != 0u; }
  bool operator==(const PvsLodSpec&) const = default;
};

struct ActiveZoneRing {
  int32_t zid = -1;
  uint8_t ring = 0u;  // 0 = exact active hex zone (visibility authority), 1 = immediate neighbor (border safety)
};

// Builds a game-frame (+Z) PvsLodSpec for a .pvsz object placement.
// Returns an invalid spec (valid() == false) when the object has no finite LOD distances or flags.
PvsLodSpec build_pvs_lod_spec(const fh1::PvsObjectTable& pvs_table, uint32_t obj_id, const fh1data::PvszPlacement& pl);

// Exact CPU mirror of world_cull.comp::pvs_lod_visible() for deterministic verification.
// `dist_sq_mul` scales squared OBB distance (1.0 = exact retail PVS distances; < 1.0 extends LOD range).
bool evaluate_pvs_lod_spec(const PvsLodSpec& spec, const std::array<float, 3>& eye_game, float dist_sq_mul = 1.0f);

// Selects the exact active hex zone (ring 0) via HexGrid::lookup_zone() plus its immediate
// 1-ring border neighbors (ring 1) for seamless streaming transitions, retiring 7-ring unions.
void build_active_pvs_zones(const fh1data::HexGrid& hex_grid, double focus_x, double focus_z,
                            std::vector<ActiveZoneRing>& out);

}  // namespace world
