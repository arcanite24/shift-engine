// Spatial 2D XZ acceleration grid over Showroom::world_draws_ for shadow cascades
// and offscreen cubemap/mirror queries (cuts 24k linear AABB scans per pass to ~300-1500).
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "showroom.h"

namespace carview::world_draw_grid {

// Queries all shadow-casting draw indices whose XZ AABB overlaps the ortho cascade clip matrix.
// Rebuilds the grid automatically whenever `world_generation` or draw count changes.
void query_shadow_cascade(const void* showroom_key, uint64_t world_generation,
                          std::span<const WorldGeometry::Draw> draws, const float clip[16], bool allow_middist,
                          bool allow_uberlod, std::vector<uint32_t>& out_indices);

// Queries all env/mirror-eligible draw indices whose XZ AABB overlaps [eye_xz +/- max_dist].
void query_env_radius(const void* showroom_key, uint64_t world_generation, std::span<const WorldGeometry::Draw> draws,
                      const std::array<float, 3>& eye_sc, float max_dist, std::vector<uint32_t>& out_indices);

// Queries all GPU-instanced tree indices within [eye_xz +/- max_dist].
void query_tree_radius(const void* showroom_key, uint64_t world_generation,
                       std::span<const Showroom::StagedWorld::TreeRaw> trees, const std::array<float, 3>& eye_sc,
                       float max_dist, std::vector<uint32_t>& out_indices);

// Removes cached grid state for a destroyed Showroom instance.
void erase(const void* showroom_key);

}  // namespace carview::world_draw_grid
