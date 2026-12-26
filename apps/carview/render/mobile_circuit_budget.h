// Android / mobile monolithic-circuit memory budgeting (texture LRU count/bytes,
// vertex arena sizing, mip-cap selection, and SLOD car LRU bounds).
#pragma once

#include <cstddef>
#include <cstdint>

#include "render_modern.h"

namespace carview::modern {

inline constexpr uint32_t kAndroidBindlessMaxTextures = 4096u;
inline constexpr uint32_t kAndroidBindlessSafeCeiling = kAndroidBindlessMaxTextures - 128u;  // 3968
inline constexpr size_t kAndroidMaxCachedSlodCarKeys = 2u;

struct MobileCircuitBudgetPlan {
  uint64_t vertex_arena_bytes = 0u;
  uint64_t texture_lru_bytes = 0u;
  size_t texture_lru_count = 0u;
  uint32_t dyn_env_size = 128u;
  uint32_t dyn_env_mips = 8u;
  TextureCap texture_cap = TextureCap::k1024;
  size_t max_cached_slod_car_keys = kAndroidMaxCachedSlodCarKeys;
  float fpvs_distance_cull_m = 0.0f;  // 0 = full circuit resident; >0 = low-RAM distance window
};

struct CircuitMemoryDemand {
  size_t unique_textures = 0u;
  uint64_t mip_capped_texture_bytes = 0u;
  uint64_t vertex_bytes = 0u;
  uint32_t batch_count = 0u;
  size_t resident_slod_cars = 0u;
};

struct CircuitBudgetFitReport {
  bool fits = false;
  uint32_t estimated_skipped_draws = 0u;
  bool lru_thrash_risk = false;
  bool bindless_overflow = false;
  bool texture_bytes_overflow = false;
  bool vertex_arena_overflow = false;
  bool slod_overflow = false;
};

// Computes safe mobile Vulkan residency limits. Monolithic circuits (e.g. FM4 PhysicsTrack
// 1,782 textures, Bernese Alps, Le Mans) require higher texture LRU counts & vertex arena
// capacity than streamed open-world chunks while staying below Android LMK and 4096 bindless.
MobileCircuitBudgetPlan plan_mobile_circuit_budget(uint64_t device_local_bytes, bool low_memory_mode,
                                                   bool monolithic_circuit = true) noexcept;

// Applies the Android memory budget clamp onto a WorldMemoryBudget struct.
void apply_android_world_memory_budget(WorldMemoryBudget& budget, uint64_t device_local_bytes, bool low_memory_mode,
                                       bool monolithic_circuit = true) noexcept;

// Estimates whether a circuit track fits inside a MobileCircuitBudgetPlan without skipped
// draws, LRU texture thrashing, bindless slot overflow, or SLOD cache overflow.
CircuitBudgetFitReport evaluate_mobile_circuit_fit(const MobileCircuitBudgetPlan& plan,
                                                   const CircuitMemoryDemand& demand) noexcept;

}  // namespace carview::modern
