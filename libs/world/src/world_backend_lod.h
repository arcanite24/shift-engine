// PVS main-view flag/LOD filtering, cross-chunk world LOD suppression,
// placed-prop LOD deduplication, and safe .bix mip-chain decoding for
// world_backend.cpp.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "fh1data/hex_pvs.h"
#include "fh1data/placements.h"
#include "fh1data/rmb.h"
#include "fh1data/world_texture.h"
#include "world/hex_pvs_active_zone.h"
#include "world/streaming_policy.h"

namespace world {

// Decodes a .bix texture safely. When `_b.bix` (`base_bytes`) is absent:
// - single-region (packed-tail) or embedded-base .bix files decode at mip 0;
// - separate-base .bix files decode mip 1..N at (w >> 1, h >> 1) when the
//   region layout matches, instead of misinterpreting mip-1 bytes at mip-0 size.
bool decode_bix_safe(std::span<const uint8_t> bix_bytes, std::span<const uint8_t> base_bytes, fh1::WorldTexture& out,
                     std::string* error);

// Extracts the canonical lower-case LOD family and numeric tier by matching the
// last "lodNN" token not preceded by "uber" (e.g. "UberLOD23_LOD00" -> lod 0).
// Sets out_lod = -1 when no non-uber LOD token is present.
std::string extract_lod_family(std::string_view name, int& out_lod);

// Computes an RMB object's file-frame AABB, falling back to the model header box.
void compute_rmb_object_bounds(const fh1::RmbObject& obj, const fh1::RenderModel& model, std::array<float, 3>& out_min,
                               std::array<float, 3>& out_max);

// Returns true when a file-frame RenderModel's header box comes within `limit_m`
// of game-frame `(focus_x, focus_z)`.
bool rmb_within_radius(const fh1::RenderModel& model, double focus_x, double focus_z, double limit_m);

// Computes the finest (lowest) LOD tier per LOD family inside a single RenderModel.
std::unordered_map<std::string, int> compute_rmb_min_lod_by_family(const fh1::RenderModel& rmb, bool is_sky_model,
                                                                   bool is_showroom,
                                                                   bool (*skip_fn)(std::string_view, bool));

// Rejects kShadowOnly (bit 23) and kCubemapOnly (bit 24) PVS objects.
bool pvs_object_allows_main_view(const fh1::PvsObject& obj);

// Returns true for authoring/reset-marker gameplay placements hidden in retail.
bool is_hidden_gameplay_placement(const fh1data::PvszPlacement& pl);

// Returns true for authoring/helper RMB object names hidden in retail open worlds.
bool is_skipped_world_visual_object(std::string_view name, bool is_showroom);

// Returns far-terrain hierarchy tier for an RMB object name:
// 0 = near world geometry, 1 = MIDDIST hillside, 2 = UberLOD horizon mountain.
uint8_t far_terrain_tier(std::string_view name);

// Returns true for H_BLND1_SPEC terrain proxy sheets (non-near cliff/road/wall).
bool is_uberlod_terrain_proxy(std::string_view obj_name, std::string_view eff_name);

// Evaluates main-view PVS flags and 4-tier OBB/placement LOD distance thresholds.
bool pvs_placement_visible_main(const fh1::PvsObjectTable& pvs_table, uint32_t obj_id, const fh1data::PvszPlacement& pl,
                                const std::array<double, 3>& focus_game, double travel_m = 0.0);

// Returns the safe CPU PVS travel margin covering prefetch lead + recenter travel so
// nearby LOD0 buildings/props behind a prefetched gather center are never dropped.
double effective_pvs_travel_margin(const StreamingPolicy& policy);

// Resolves heuristic world_fade LOD flags (kFlagLodNear/Far/One) for a draw.
// Draws governed by retail 4-tier OBB PVS-LOD must not also carry competing heuristic fade flags.
uint32_t resolve_world_draw_lod_flags(uint8_t mat_fade, bool has_pvs_lod);

// Legacy fh1::PvszRecord overload (resolves negative distance sentinels).
bool pvs_legacy_record_visible_main(const fh1::PvsObjectTable& pvs_table, uint32_t obj_id, const fh1::PvszRecord& rec,
                                    const std::array<double, 3>& focus_game);

// Follows PvsObject::field_2 signed sibling deltas to the canonical LOD-chain root OID.
uint32_t pvs_lod_chain_root(const fh1::PvsObjectTable& pvs_table, uint32_t obj_id);

// Maps PVS object flags to an ordering rank: LOD0=0, LOD1=1, LOD2=2, untiered=3.
uint8_t pvs_lod_tier_rank(uint32_t flags);

inline uint64_t pvs_lod_spec_hash(const PvsLodSpec& pl) {
  return uint64_t(pl.pvs_flags) ^ (uint64_t(std::lround(pl.d0_sq)) << 21u) ^ (uint64_t(std::lround(pl.d1_sq)) << 35u) ^
         (uint64_t(std::lround(pl.d2_sq)) << 49u);
}

// Identifies model IDs whose PVS object entries are exclusively non-main-view
// (shadow-only or cubemap-only).
class PvsMainViewModelMask {
 public:
  void build(const fh1::PvsObjectTable& pvs_table);
  bool is_non_main_only(uint32_t model_id) const;

 private:
  std::unordered_set<uint32_t> non_main_only_;
};

struct LodAabb {
  int lod = -1;
  std::array<float, 3> box_min{};
  std::array<float, 3> box_max{};
};

// Cross-chunk spatial LOD filter for world-space .rmb.bin chunks:
// collects fine LOD00 AABBs from primary chunks first, then suppresses coarser
// same-family LOD01/LOD02 objects and overlapping coarser / ring>=3 secondary
// chunks so duplicate LOD tiers are never rendered concurrently.
class WorldBackendLodFilter {
 public:
  static constexpr float kDefaultColocateGap = 25.0f;

  void clear();
  void register_model(const fh1::RenderModel& rmb, bool is_primary, bool is_showroom,
                      bool (*skip_fn)(std::string_view, bool));

  bool is_object_suppressed(const std::string& family, int lod, const std::array<float, 3>& box_min,
                            const std::array<float, 3>& box_max, bool is_secondary_chunk,
                            float max_gap = kDefaultColocateGap, uint8_t far_tier = 0u) const;

  bool is_secondary_chunk_suppressed(const fh1::RenderModel& rmb) const;

 private:
  bool overlaps_fine_lod0(const std::array<float, 3>& box_min, const std::array<float, 3>& box_max) const;
  bool overlaps_middist(const std::array<float, 3>& box_min, const std::array<float, 3>& box_max) const;

  std::unordered_map<std::string, std::vector<LodAabb>> by_family_;
  std::vector<LodAabb> lod0_boxes_;
  std::vector<LodAabb> middist_boxes_;
  std::vector<LodAabb> lod0_chunk_boxes_;
};

struct PlacedPropWork {
  uint32_t mid = 0;
  uint32_t oid = 0xFFFFFFFFu;
  uint8_t lod_rank = 3u;
  int64_t qx = 0;
  int64_t qz = 0;
  double dist2 = 0.0;
  fh1::Placement placement{};
  PvsLodSpec pvs_lod{};
};

// Deduplicates placed prop instances across adjacent hex zones and prevents
// emitting concurrent LOD tiers at identical (gx, gz) coordinates.
class PlacedLodDeduplicator {
 public:
  bool try_add(const fh1::PvsObjectTable& pvs_table, uint32_t mid, uint32_t oid, double gx, double gy, double gz,
               double focus_x, double focus_z, double prop_rad, const fh1::Placement& pl,
               std::vector<PlacedPropWork>& items, const PvsLodSpec& pvs_lod = {});

  bool accept_emitted_rmb(int64_t qx, int64_t qz, const fh1::RenderModel& rmb, bool is_showroom,
                          bool (*skip_fn)(std::string_view, bool));

 private:
  std::unordered_set<uint64_t> seen_mid_pos_;
  std::unordered_map<uint64_t, size_t> lod_root_pos_to_index_;
  std::unordered_map<uint64_t, int> emitted_family_pos_lod_;
};

// Converts a game-frame PvszPlacement into a file-frame fh1::Placement.
fh1::Placement pvsz_placement_to_file_placement(const fh1data::PvszPlacement& pl_rec);

// Collects main-view world chunk IDs and LOD-filtered placed prop items across
// hex-grid PVS zones.
struct PvszStreamWork {
  PvsMainViewModelMask main_mask;
  std::vector<uint32_t> primary_world_ids;
  std::vector<uint32_t> secondary_world_ids;
  std::vector<uint32_t> zone_primary_mids;
  std::vector<uint32_t> zone_secondary_mids;
  std::unordered_set<uint32_t> seen_primary;
  std::unordered_set<uint32_t> seen_zone_primary;
  std::unordered_set<uint32_t> seen_zone_secondary;
  std::unordered_set<uint32_t> pvs_accepted;
  std::unordered_set<uint32_t> pvs_rejected;
  std::unordered_map<uint32_t, PvsLodSpec> world_lod_specs;
  std::unordered_set<uint32_t> active_zone_lod_mids;
  std::unordered_set<uint32_t> unguarded_world_mids;
  std::vector<PlacedPropWork> placed_items;
  PlacedLodDeduplicator placed_dedup;

  void init(const fh1::PvsObjectTable& pvs_table);
  void add_primary(uint32_t mid);
  void record_world_lod_spec(uint32_t mid, const PvsLodSpec& lod_spec, bool from_active_zone = true);
  void finalize_world_lists();
};

}  // namespace world
