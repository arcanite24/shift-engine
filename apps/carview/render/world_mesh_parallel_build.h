// Parallel textured world mesh & cell-draw builder for Showroom (extracts & parallelizes build_textured_world).
#pragma once

#include <cstdint>
#include <mutex>
#include <unordered_map>

#include "showroom_internal.h"

namespace carview {

WorldGeometry build_textured_world_parallel(const WorldTriangles& world,
                                            std::unordered_map<uint32_t, bool>* cutout_cache = nullptr,
                                            std::mutex* cutout_cache_mutex = nullptr);

// Thread-local hint telling Showroom::stage_world() that the incoming WorldGeometry is a
// monolithic full-world replacement (e.g. FM4 circuit) so it skips 100+ MB arena vertex hashing.
void set_monolithic_world_stage_hint(bool on);
bool monolithic_world_stage_hint();

// Computes the deterministic arena content key for a relocalized draw.
uint64_t hash_world_draw_content(const WorldGeometry::Draw& d, const WorldGeometry& geometry, double origin_x,
                                 double origin_z);

// Copies packed mip levels for all staged textures into a mapped staging buffer (in parallel when >= 4 MiB).
void copy_staged_world_texels(const Showroom::StagedWorld& st, uint8_t* dst, VkDeviceSize texel_bytes);

}  // namespace carview
