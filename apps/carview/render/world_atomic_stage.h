// Worker-thread atomic texture packing for teleport / far-jump swaps so geometry
// and all missing 2D textures upload in one fenced st.texels command buffer before swap.
#pragma once

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "render/world_material_residency.h"
#include "render/world_texture_batch.h"
#include "showroom.h"

namespace carview::world_atomic_stage {

inline void pack_atomic_textures(Showroom* primary, std::vector<std::shared_ptr<const WorldTextureData>>& decoded,
                                 WorldGeometry& out_geom,
                                 std::vector<std::shared_ptr<const WorldTextureData>>& out_cubemaps) {
  if (!primary || decoded.empty()) return;
  std::unordered_set<uint32_t> seen;
  seen.reserve(decoded.size() * 2u + 8u);
  const size_t resident_now = primary->world_texture_count();
  size_t added = 0u;
  out_geom.textures.reserve(out_geom.textures.size() + decoded.size());
  for (auto& t : decoded) {
    if (!t || !seen.insert(t->record).second) continue;
    if (t->is_cubemap) {
      out_cubemaps.push_back(std::move(t));
      continue;
    }
    if (primary->has_world_texture(t->record)) continue;
    if (world_material_residency::get_state(primary, t->record) == TextureResidencyState::kDescriptorExhausted)
      continue;
    if (resident_now + added >= world_texture_batch::kSafeBindlessCount) continue;
    out_geom.textures.push_back(std::move(t));
    ++added;
  }
}

inline void split_legacy_textures(Showroom* primary, WorldGeometry& geom, bool atomic_stage,
                                  std::vector<std::shared_ptr<const WorldTextureData>>& out_cubemaps) {
  if (!primary) return;
  if (!atomic_stage) {
    for (auto& tex : geom.textures) {
      if (tex) primary->queue_deferred_world_texture(std::move(tex));
    }
    geom.textures.clear();
    return;
  }
  std::vector<std::shared_ptr<const WorldTextureData>> decoded = std::move(geom.textures);
  geom.textures.clear();
  pack_atomic_textures(primary, decoded, geom, out_cubemaps);
}

inline void upload_atomic_cubemaps(Showroom* primary, std::vector<std::shared_ptr<const WorldTextureData>>& cubemaps) {
  if (!primary || cubemaps.empty()) return;
  if (primary->world_triangle_count() > 0u) {
    for (auto& c : cubemaps) {
      if (c) primary->queue_deferred_world_texture(std::move(c));
    }
    cubemaps.clear();
    return;
  }
  std::string err;
  (void)primary->upload_world_textures(cubemaps, err);
  cubemaps.clear();
}

}  // namespace carview::world_atomic_stage
