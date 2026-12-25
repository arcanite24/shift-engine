// Shared 4-level static world/track batch, material, and 8-sampler VFS texture
// parity auditor (with zero-tolerance placeholder_white / layer_fallback checks).
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "forzatech360/world_texture.h"
#include "world/world_backend.h"

namespace shift::parity_audit {

struct WorldStaticAuditReport {
  size_t total_batches = 0;
  size_t unique_textures_tested = 0;
  size_t decoded_textures_ok = 0;
  size_t placeholder_white_draws = 0;
  size_t layer_fallback_draws = 0;
  size_t vegetation_batches = 0;
  size_t billboard_batches = 0;
  size_t water_batches = 0;
  size_t road_batches = 0;
  std::vector<std::string> failures;

  bool ok() const { return placeholder_white_draws == 0u && layer_fallback_draws == 0u && failures.empty(); }
};

struct TextureDecodeCache {
  std::unordered_map<std::string, bool> by_key;

  bool verify(const world::IWorldBackend& backend, uint32_t tex_id, std::string_view hint) {
    if (tex_id == 0u && hint.empty()) return false;
    std::string key = std::to_string(tex_id) + "|" + std::string(hint);
    if (auto it = by_key.find(key); it != by_key.end()) return it->second;
    ft360::WorldTexture tex{};
    std::string err;
    const bool decoded = backend.read_world_texture(tex_id, hint, tex, &err) && tex.width > 0u && tex.height > 0u &&
                         (!tex.blocks.levels.empty() || !tex.faces[0].levels.empty());
    by_key.emplace(std::move(key), decoded);
    return decoded;
  }
};

inline bool is_retail_zero_sampler_effect(std::string_view eff) {
  // Retail ForzaTech shaders verified to have 0 texture slots (vertex/constant-color only):
  // - FM3 *_0 shaders (`CLR_0`, `UI_VERT_GLOW_0`, `UI_VERT_OPAC_GLOW_0`, `VERT_GLOW_0`, etc.)
  // - Unassigned artist reference materials (`REFERENCE` with 0 RMB slots)
  return eff == "REFERENCE" || eff == "CLR_0" || eff == "UI_VERT_GLOW_0" || eff == "UI_VERT_OPAC_GLOW_0" ||
         eff == "VERT_GLOW_0" || eff == "VERT_OPAC_GLOW_0" ||
         (eff.size() >= 2u && eff.compare(eff.size() - 2u, 2u, "_0") == 0);
}

inline void audit_world_visual_batches(const world::IWorldBackend& backend,
                                       std::span<const world::WorldVisualBatch> batches, std::string_view scope_label,
                                       TextureDecodeCache& cache, WorldStaticAuditReport& report) {
  auto record_fail = [&](const std::string& msg) {
    if (report.failures.size() < 32u) report.failures.push_back(msg);
  };

  for (size_t i = 0; i < batches.size(); ++i) {
    const auto& b = batches[i];
    if (b.vertices.empty() || b.indices.empty()) continue;
    ++report.total_batches;

    if (b.effect_name == "PROC_VEGETATION") ++report.vegetation_batches;
    if (b.effect_name == "TREE_BILLBOARD") ++report.billboard_batches;
    if ((b.material_flags & world::kMatWater) != 0u) ++report.water_batches;
    if ((b.material_flags & world::kMatRoad) != 0u || b.is_road != 0u) ++report.road_batches;

    const bool is_water = (b.material_flags & world::kMatWater) != 0u;
    const bool is_sky = (b.material_flags & world::kMatSky) != 0u ||
                        (b.effect_name.size() >= 4u && b.effect_name.compare(0, 4, "SKY_") == 0);
    const bool is_zero_sampler =
        is_retail_zero_sampler_effect(b.effect_name) && b.tex_member_hint.empty() && b.tex_record_id == 0u;
    const bool needs_albedo =
        !is_water && !is_zero_sampler && (!is_sky || !b.tex_member_hint.empty() || b.tex_record_id != 0u);
    if (needs_albedo) {
      if (!cache.verify(backend, b.tex_record_id, b.tex_member_hint)) {
        ++report.placeholder_white_draws;
        record_fail(std::string(scope_label) + " batch#" + std::to_string(i) + " rmb=" + std::to_string(b.rmb_member) +
                    " effect=" + b.effect_name + " slot=albedo hint=" + b.tex_member_hint +
                    " id=" + std::to_string(b.tex_record_id));
      }
    }

    struct SlotRef {
      const char* name;
      uint32_t id;
      const std::string* hint;
    };
    const SlotRef secondary_slots[8] = {
        {"layer_b", b.layer_b_tex_id, &b.layer_b_tex_hint},
        {"layer_c", b.layer_c_tex_id, &b.layer_c_tex_hint},
        {"splat", b.splat_tex_id, &b.splat_tex_hint},
        {"light_map", b.light_map_tex_id, &b.light_map_tex_hint},
        {"normal_map", b.normal_map_tex_id, &b.normal_map_tex_hint},
        {"ao_map", b.ao_map_tex_id, &b.ao_map_tex_hint},
        {"spec_map", b.spec_map_tex_id, &b.spec_map_tex_hint},
        {"cubemap", b.cubemap_tex_id, &b.cubemap_tex_hint},
    };
    for (const auto& sl : secondary_slots) {
      if (sl.id == 0u && sl.hint->empty()) continue;
      if (!cache.verify(backend, sl.id, *sl.hint)) {
        ++report.layer_fallback_draws;
        record_fail(std::string(scope_label) + " batch#" + std::to_string(i) + " rmb=" + std::to_string(b.rmb_member) +
                    " effect=" + b.effect_name + " slot=" + sl.name + " hint=" + *sl.hint +
                    " id=" + std::to_string(sl.id));
      }
    }
  }
  report.unique_textures_tested = cache.by_key.size();
  report.decoded_textures_ok = 0u;
  for (const auto& [k, ok] : cache.by_key) {
    if (ok) ++report.decoded_textures_ok;
  }
}

}  // namespace shift::parity_audit
