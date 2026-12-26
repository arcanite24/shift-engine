#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "world/world_material_constants.h"

namespace carview {

// std430 SSBO entry bound at set=0, binding=12 for both CPU and GPU-driven world shaders.
// Index 0 is always the neutral identity material.
struct WorldMaterialGpu {
  float c0[4]{1.0f, 1.0f, 1.0f, 1.0f};
  float c1[4]{1.0f, 1.0f, 1.0f, 1.0f};
  float c2[4]{1.0f, 1.0f, 0.0f, 0.0f};
  float c3[4]{1.0f, 0.0f, 1.0f, 0.0f};
  float c4[4]{1.0f, 0.0f, 1.0f, 0.0f};
  float c5[4]{1.0f, 1.0f, 1.0f, 0.0f};
  float aux[4]{0.05f, 1.0f, 1.40f, 0.05f};  // wave_amp, wave_speed, lm_scale, ao_floor
  uint32_t meta[4]{0u, 0u, 0u, 0u};         // shader_flags, cubemap_slot, shader_flags_hi, effect_family_id
};
static_assert(sizeof(WorldMaterialGpu) == 128);

class WorldMaterialTable {
 public:
  static constexpr uint32_t kMaxMaterials = 4096u;
  static constexpr uint32_t kMaxWorldCubemaps = 4u;  // slot 0 = dynamic env fallback, 1..3 = CAFF lake cubemaps

  WorldMaterialTable();

  void reset();
  uint32_t intern(const world::WorldMaterialConstants& mc, float lm_scale, float ao_floor, uint32_t cubemap_slot);
  void update_cubemap_slot(uint32_t mat_id, uint32_t cubemap_slot);
  const std::vector<WorldMaterialGpu>& entries() const { return entries_; }
  bool dirty() const { return dirty_; }
  void clear_dirty() { dirty_ = false; }

 private:
  std::vector<WorldMaterialGpu> entries_;
  std::unordered_map<uint64_t, uint32_t> hash_to_id_;
  bool dirty_ = true;
};

}  // namespace carview
