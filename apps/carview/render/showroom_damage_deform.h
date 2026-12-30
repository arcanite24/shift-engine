// Exact retail 10x10x10 car-space damage voxel deformation (VS#0),
// 3D .carbin k_10_11_11 morph stream cache, and Shared.zip crack/dirt lookup.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "cars/bake_format.h"

namespace carview {

class Showroom;

struct CarVoxelDamagePayload {
  float body_dirt = 0.0f;
  float tyre_dirt = 0.0f;
  float overall_damage = 0.0f;
  uint32_t detached_mask = 0u;      // bits 0..7: bumperf, bumperr, mirrorl, mirrorr, wing, exhaust, exhaustl, exhaustr
  uint32_t glass_broken_mask = 0u;  // bits 0..4: front, rear, left, right, top
  std::array<float, 5> glass_damage{};
  bool has_voxel_grid = false;
  std::array<float, 3> bbox_min{};
  std::array<float, 3> bbox_max{};
  std::vector<float> voxel_grid;  // 8000 floats: 1000 cells x 8 corners
  uint64_t voxel_hash = 0u;
};

uint64_t hash_voxel_damage(const float* grid_8000, const std::array<float, 3>& bbox_min,
                           const std::array<float, 3>& bbox_max);

void clear_showroom_damage_morphs(const Showroom* owner);
void record_showroom_part_morphs(const Showroom* owner, size_t vertex_offset, std::span<const cars::bake::Vertex> verts,
                                 std::span<const cars::bake::DamageVertex> dmg_verts, float tex_scale);
void clone_showroom_vertex_morph(const Showroom* owner, uint32_t src_vertex, uint32_t dst_vertex);

// Evaluates exact retail VS#0 10x10x10 trilinear damage lookup and 3D morph displacement
// into `vertices`. Returns true when `vertices` was modified and needs GPU re-upload.
bool apply_showroom_voxel_damage(const Showroom* owner, const CarVoxelDamagePayload& payload,
                                 std::vector<cars::bake::Vertex>& vertices, bool& out_has_active_voxels);

bool showroom_has_active_voxel_damage(const Showroom* owner);
uint32_t showroom_glass_broken_mask(const Showroom* owner);
uint32_t showroom_extra_detached_mask(const Showroom* owner);
void set_showroom_damage_masks(const Showroom* owner, uint32_t detached_mask, uint32_t glass_broken_mask);

// Finds retail Shared.zip dirt_pattern.xds, dirt_mask.xds, and glass_texture.xds in `shared`.
void find_shared_damage_textures(const cars::bake::Bake& shared, const cars::bake::Texture*& out_dirt_pat,
                                 const cars::bake::Texture*& out_dirt_mask,
                                 const cars::bake::Texture*& out_glass_crack);

}  // namespace carview
