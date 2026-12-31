// Android / mobile monolithic-circuit memory budgeting implementation.
#include "render/mobile_circuit_budget.h"

#include <algorithm>
#include <cmath>

namespace carview::modern {

MobileCircuitBudgetPlan plan_mobile_circuit_budget(uint64_t device_local_bytes, bool low_memory_mode,
                                                   bool monolithic_circuit) noexcept {
  constexpr uint64_t kMiB = 1ULL << 20;
  constexpr uint64_t k4GiB = 4ULL << 30;
  constexpr uint64_t k6GiB = 6ULL << 30;

  MobileCircuitBudgetPlan p{};
  p.max_cached_slod_car_keys = kAndroidMaxCachedSlodCarKeys;
  p.dyn_env_size = low_memory_mode ? 64u : 128u;
  p.dyn_env_mips = low_memory_mode ? 7u : 8u;

  if (!monolithic_circuit) {
    // Open-world Colorado (e.g. z=1308 Red Rock / Finley Dam @ r=500m) needs ~118 MiB vertices
    // plus ~1.5-2x LRU overlap headroom during zone swaps (~180-224 MiB) so distant mountainsides
    // are never skipped by the tight-arena fallback while tree billboards keep rendering.
    if (device_local_bytes >= k6GiB) {
      p.vertex_arena_bytes = low_memory_mode ? (144ULL * kMiB) : (224ULL * kMiB);
    } else if (device_local_bytes >= k4GiB) {
      p.vertex_arena_bytes = low_memory_mode ? (112ULL * kMiB) : (160ULL * kMiB);
    } else {
      p.vertex_arena_bytes = low_memory_mode ? (80ULL * kMiB) : (112ULL * kMiB);
    }
    p.texture_lru_bytes = low_memory_mode ? (96ULL * kMiB) : (160ULL * kMiB);
    p.texture_lru_count = low_memory_mode ? 1024u : 1536u;
    p.texture_cap = low_memory_mode ? TextureCap::k512 : TextureCap::k1024;
    return p;
  }

  // Monolithic FM4 circuits (PhysicsTrack = 1,782 .bix textures; Bernese Alps / Le Mans)
  // exceed 1,536-texture open-world caps and 96 MiB vertex arenas. Pair mip-capped textures
  // (k1024 on >=6 GiB, k512 on <6 GiB or low-memory mode) with safe bindless LRU ceilings.
  if (device_local_bytes >= k6GiB) {
    p.vertex_arena_bytes = low_memory_mode ? (144ULL * kMiB) : (192ULL * kMiB);
    p.texture_lru_bytes = low_memory_mode ? (160ULL * kMiB) : (224ULL * kMiB);
    p.texture_lru_count = low_memory_mode ? 2048u : 2560u;
    p.texture_cap = low_memory_mode ? TextureCap::k512 : TextureCap::k1024;
    p.fpvs_distance_cull_m = 0.0f;
  } else if (device_local_bytes >= k4GiB) {
    p.vertex_arena_bytes = low_memory_mode ? (112ULL * kMiB) : (144ULL * kMiB);
    p.texture_lru_bytes = low_memory_mode ? (128ULL * kMiB) : (176ULL * kMiB);
    p.texture_lru_count = low_memory_mode ? 1920u : 2048u;
    p.texture_cap = TextureCap::k512;
    p.fpvs_distance_cull_m = low_memory_mode ? 550.0f : 0.0f;
  } else {
    p.vertex_arena_bytes = 112ULL * kMiB;
    p.texture_lru_bytes = 128ULL * kMiB;
    p.texture_lru_count = 1856u;
    p.texture_cap = TextureCap::k512;
    p.fpvs_distance_cull_m = 450.0f;
  }
  p.texture_lru_count = std::min<size_t>(p.texture_lru_count, size_t(kAndroidBindlessSafeCeiling));
  return p;
}

void apply_android_world_memory_budget(WorldMemoryBudget& budget, uint64_t device_local_bytes, bool low_memory_mode,
                                       bool monolithic_circuit) noexcept {
  const MobileCircuitBudgetPlan plan =
      plan_mobile_circuit_budget(device_local_bytes, low_memory_mode, monolithic_circuit);
  if (monolithic_circuit) {
    budget.vertex_arena_bytes =
        std::min<uint64_t>(std::max<uint64_t>(budget.vertex_arena_bytes, plan.vertex_arena_bytes), 256ULL << 20);
    budget.texture_lru_bytes =
        std::min<uint64_t>(std::max<uint64_t>(budget.texture_lru_bytes, plan.texture_lru_bytes), 256ULL << 20);
    budget.texture_lru_count = std::min<size_t>(std::max<size_t>(budget.texture_lru_count, plan.texture_lru_count),
                                                size_t(kAndroidBindlessSafeCeiling));
  } else {
    budget.vertex_arena_bytes = std::min<uint64_t>(budget.vertex_arena_bytes, plan.vertex_arena_bytes);
    budget.texture_lru_bytes = std::min<uint64_t>(budget.texture_lru_bytes, plan.texture_lru_bytes);
    budget.texture_lru_count = std::min<size_t>(budget.texture_lru_count, plan.texture_lru_count);
  }
  budget.dyn_env_size = plan.dyn_env_size;
  budget.dyn_env_mips = plan.dyn_env_mips;
}

CircuitBudgetFitReport evaluate_mobile_circuit_fit(const MobileCircuitBudgetPlan& plan,
                                                   const CircuitMemoryDemand& demand) noexcept {
  CircuitBudgetFitReport r{};
  r.bindless_overflow = (plan.texture_lru_count > size_t(kAndroidBindlessSafeCeiling)) ||
                        (demand.unique_textures > size_t(kAndroidBindlessSafeCeiling));
  r.lru_thrash_risk = (plan.texture_lru_count == 0u) || (demand.unique_textures > plan.texture_lru_count);
  r.texture_bytes_overflow =
      (plan.texture_lru_bytes == 0u) || (demand.mip_capped_texture_bytes > plan.texture_lru_bytes);
  r.vertex_arena_overflow = (plan.vertex_arena_bytes == 0u) || (demand.vertex_bytes > plan.vertex_arena_bytes);
  r.slod_overflow = (demand.resident_slod_cars > plan.max_cached_slod_car_keys);
  if (r.vertex_arena_overflow && demand.vertex_bytes > 0u) {
    const double over_frac = double(demand.vertex_bytes - plan.vertex_arena_bytes) / double(demand.vertex_bytes);
    const uint32_t base_batches = std::max<uint32_t>(1u, demand.batch_count);
    r.estimated_skipped_draws = std::max<uint32_t>(1u, uint32_t(std::ceil(double(base_batches) * over_frac)));
  }
  r.fits = !r.bindless_overflow && !r.lru_thrash_risk && !r.texture_bytes_overflow && !r.vertex_arena_overflow &&
           !r.slod_overflow && (r.estimated_skipped_draws == 0u);
  return r;
}

}  // namespace carview::modern
