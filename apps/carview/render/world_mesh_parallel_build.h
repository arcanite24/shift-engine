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

}  // namespace carview
