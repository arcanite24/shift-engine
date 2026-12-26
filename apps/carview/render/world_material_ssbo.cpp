#include "render/world_material_ssbo.h"

#include <cstring>

namespace carview {
namespace {

uint64_t fnv1a_bytes(const void* data, size_t len) {
  const auto* w = static_cast<const uint64_t*>(data);
  const size_t n = len / sizeof(uint64_t);
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < n; ++i) {
    h ^= w[i];
    h *= 1099511628211ull;
  }
  return h;
}

}  // namespace

WorldMaterialTable::WorldMaterialTable() {
  reset();
}

void WorldMaterialTable::reset() {
  entries_.clear();
  hash_to_id_.clear();
  entries_.push_back(WorldMaterialGpu{});  // slot 0: neutral identity default
  dirty_ = true;
}

uint32_t WorldMaterialTable::intern(const world::WorldMaterialConstants& mc, float lm_scale, float ao_floor,
                                    uint32_t cubemap_slot) {
  if (mc.shader_flags == 0u && mc.shader_flags_hi == 0u && mc.effect_family_id == 0u && cubemap_slot == 0u &&
      lm_scale == 1.40f && ao_floor == 0.05f) {
    return 0u;
  }
  WorldMaterialGpu g{};
  for (int i = 0; i < 4; ++i) {
    g.c0[i] = mc.c0[size_t(i)];
    g.c1[i] = mc.c1[size_t(i)];
    g.c2[i] = mc.c2[size_t(i)];
    g.c3[i] = mc.c3[size_t(i)];
    g.c4[i] = mc.c4[size_t(i)];
    g.c5[i] = mc.c5[size_t(i)];
  }
  g.aux[0] = mc.wave_vs[0];
  g.aux[1] = mc.wave_vs[1];
  g.aux[2] = lm_scale;
  g.aux[3] = ao_floor;
  g.meta[0] = mc.shader_flags;
  g.meta[1] = cubemap_slot < kMaxWorldCubemaps ? cubemap_slot : 0u;
  g.meta[2] = mc.shader_flags_hi;
  g.meta[3] = mc.effect_family_id;

  const uint64_t key = fnv1a_bytes(&g, sizeof g);
  if (const auto it = hash_to_id_.find(key); it != hash_to_id_.end()) {
    if (std::memcmp(&entries_[it->second], &g, sizeof g) == 0) return it->second;
  }
  if (entries_.size() >= kMaxMaterials) return 0u;
  const uint32_t id = uint32_t(entries_.size());
  entries_.push_back(g);
  hash_to_id_.emplace(key, id);
  dirty_ = true;
  return id;
}

void WorldMaterialTable::update_cubemap_slot(uint32_t mat_id, uint32_t cubemap_slot) {
  if (mat_id == 0u || mat_id >= entries_.size()) return;
  const uint32_t clamped = cubemap_slot < kMaxWorldCubemaps ? cubemap_slot : 0u;
  if (entries_[mat_id].meta[1] == clamped) return;
  entries_[mat_id].meta[1] = clamped;
  dirty_ = true;
}

}  // namespace carview
