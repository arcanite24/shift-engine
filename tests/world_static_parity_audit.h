// Zero-False-Pass Static Parity v2 world/track batch, .fxobj CTAB contract,
// and 8-sampler VFS texture auditor (zero blanket exemptions, zero silent skips).
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "forzatech360/world_texture.h"
#include "fxobj_ctab_audit.h"
#include "world/world_backend.h"

namespace shift::parity_audit {

struct WorldStaticAuditReport {
  size_t total_batches = 0;
  size_t unique_textures_tested = 0;
  size_t decoded_textures_ok = 0;
  size_t placeholder_white_draws = 0;
  size_t layer_fallback_draws = 0;
  size_t missing_ctab_samplers = 0;
  size_t unmapped_fxobj_effects = 0;
  size_t ctab_contracts_checked = 0;
  size_t vegetation_batches = 0;
  size_t billboard_batches = 0;
  size_t water_batches = 0;
  size_t road_batches = 0;
  size_t road_decal_batches = 0;
  size_t road_modulate_batches = 0;
  std::map<std::string, size_t> missing_sampler_by_effect;
  std::set<std::string> unmapped_effects_set;
  std::vector<std::string> failures;

  bool ok() const {
    return placeholder_white_draws == 0u && layer_fallback_draws == 0u && missing_ctab_samplers == 0u &&
           unmapped_fxobj_effects == 0u && failures.empty();
  }
};

struct TextureDecodeCache {
  std::unordered_map<std::string, bool> by_key;
  std::unordered_map<std::string, std::string> err_by_key;

  bool verify(const world::IWorldBackend& backend, uint32_t tex_id, std::string_view hint,
              std::string* out_err = nullptr) {
    if (tex_id == 0u && hint.empty()) return false;
    std::string key = std::to_string(tex_id) + "|" + std::string(hint);
    if (auto it = by_key.find(key); it != by_key.end()) {
      if (!it->second && out_err) *out_err = err_by_key[key];
      return it->second;
    }
    ft360::WorldTexture tex{};
    std::string err;
    const bool decoded = backend.read_world_texture(tex_id, hint, tex, &err) && tex.width > 0u && tex.height > 0u &&
                         (!tex.blocks.levels.empty() || !tex.faces[0].levels.empty());
    if (!decoded) {
      err_by_key[key] = err;
      if (out_err) *out_err = err;
    }
    by_key.emplace(std::move(key), decoded);
    return decoded;
  }
};

namespace detail {

struct BatchSlotView {
  const char* name;
  uint32_t id;
  const std::string* hint;
};

inline BatchSlotView select_batch_slot(const world::WorldVisualBatch& b, NativeBatchSlot role) {
  switch (role) {
    case NativeBatchSlot::kAlbedo:
      return {"albedo", b.tex_record_id, &b.tex_member_hint};
    case NativeBatchSlot::kLayerB:
      return {"layer_b", b.layer_b_tex_id, &b.layer_b_tex_hint};
    case NativeBatchSlot::kLayerC:
      return {"layer_c", b.layer_c_tex_id, &b.layer_c_tex_hint};
    case NativeBatchSlot::kSplat:
      return {"splat", b.splat_tex_id, &b.splat_tex_hint};
    case NativeBatchSlot::kNormal:
      return {"normal_map", b.normal_map_tex_id, &b.normal_map_tex_hint};
    case NativeBatchSlot::kSpec:
      return {"spec_map", b.spec_map_tex_id, &b.spec_map_tex_hint};
    case NativeBatchSlot::kAo:
      return {"ao_map", b.ao_map_tex_id, &b.ao_map_tex_hint};
    case NativeBatchSlot::kLightMap:
      return {"light_map", b.light_map_tex_id, &b.light_map_tex_hint};
    case NativeBatchSlot::kCubemap:
      return {"cubemap", b.cubemap_tex_id, &b.cubemap_tex_hint};
    case NativeBatchSlot::kAnyBound:
      break;
  }
  const BatchSlotView secondary[] = {
      {"splat", b.splat_tex_id, &b.splat_tex_hint},
      {"spec_map", b.spec_map_tex_id, &b.spec_map_tex_hint},
      {"layer_b", b.layer_b_tex_id, &b.layer_b_tex_hint},
      {"layer_c", b.layer_c_tex_id, &b.layer_c_tex_hint},
      {"normal_map", b.normal_map_tex_id, &b.normal_map_tex_hint},
      {"ao_map", b.ao_map_tex_id, &b.ao_map_tex_hint},
      {"light_map", b.light_map_tex_id, &b.light_map_tex_hint},
      {"cubemap", b.cubemap_tex_id, &b.cubemap_tex_hint},
  };
  for (const auto& s : secondary) {
    if (s.id != 0u || !s.hint->empty()) return s;
  }
  return {"secondary_mask", 0u, &b.splat_tex_hint};
}

inline void audit_ctab_samplers_for_batch(const world::IWorldBackend& backend, const world::WorldVisualBatch& b,
                                          size_t batch_idx, std::string_view scope_label, const FxobjContract& contract,
                                          TextureDecodeCache& cache, WorldStaticAuditReport& report) {
  auto record_fail = [&](const std::string& msg) {
    if (report.failures.size() < 64u) report.failures.push_back(msg);
  };
  ++report.ctab_contracts_checked;
  for (const auto& smp : contract.ps_material_samplers) {
    const NativeBatchSlot role = map_ctab_sampler_to_slot(smp.slot, smp.name, contract.effect_key);
    const BatchSlotView sv = select_batch_slot(b, role);
    if (sv.id == 0u && sv.hint->empty()) {
      ++report.missing_ctab_samplers;
      const std::string key = contract.effect_key + ":s" + std::to_string(smp.slot) + "(" + smp.name + ")";
      ++report.missing_sampler_by_effect[key];
      record_fail(std::string(scope_label) + " batch#" + std::to_string(batch_idx) +
                  " rmb=" + std::to_string(b.rmb_member) + " effect=" + b.effect_name + " MISSING CTAB sampler s" +
                  std::to_string(smp.slot) + " (" + smp.name + " -> " + sv.name + ")");
      continue;
    }
    std::string derr;
    if (!cache.verify(backend, sv.id, *sv.hint, &derr)) {
      if (smp.slot == 0u)
        ++report.placeholder_white_draws;
      else
        ++report.layer_fallback_draws;
      record_fail(std::string(scope_label) + " batch#" + std::to_string(batch_idx) +
                  " rmb=" + std::to_string(b.rmb_member) + " effect=" + b.effect_name + " decode-fail s" +
                  std::to_string(smp.slot) + " (" + smp.name + ") hint=" + *sv.hint + " id=" + std::to_string(sv.id) +
                  " err=" + derr);
    }
  }
}

}  // namespace detail

inline void audit_world_visual_batches(const world::IWorldBackend& backend,
                                       std::span<const world::WorldVisualBatch> batches, std::string_view scope_label,
                                       TextureDecodeCache& cache, WorldStaticAuditReport& report,
                                       const FxobjContractMap* contracts = nullptr, bool strict_v2 = true) {
  auto record_fail = [&](const std::string& msg) {
    if (report.failures.size() < 64u) report.failures.push_back(msg);
  };

  for (size_t i = 0; i < batches.size(); ++i) {
    const auto& b = batches[i];
    if (b.vertices.empty() || b.indices.empty()) continue;
    ++report.total_batches;

    const std::string eff_key = normalize_fxobj_key(b.effect_name);
    if (eff_key == "PROC_VEGETATION") ++report.vegetation_batches;
    if (eff_key == "TREE_BILLBOARD") ++report.billboard_batches;
    if ((b.material_flags & world::kMatWater) != 0u) ++report.water_batches;
    if ((b.material_flags & world::kMatRoad) != 0u || b.is_road != 0u) ++report.road_batches;
    if (eff_key.find("ROAD_DECAL") != std::string::npos || eff_key.find("RDLINE") != std::string::npos ||
        eff_key.find("H_VBLND_DECAL") != std::string::npos) {
      ++report.road_decal_batches;
    }
    if ((eff_key.rfind("H_VBLND3", 0) == 0 || eff_key.rfind("H_ROAD", 0) == 0) &&
        (eff_key.find("_MODULATE") != std::string::npos || eff_key.find("_MOD_") != std::string::npos)) {
      ++report.road_modulate_batches;
    }

    if (strict_v2 && !is_known_native_world_effect(eff_key)) {
      ++report.unmapped_fxobj_effects;
      report.unmapped_effects_set.insert(eff_key.empty() ? "<empty>" : eff_key);
      record_fail(std::string(scope_label) + " batch#" + std::to_string(i) + " rmb=" + std::to_string(b.rmb_member) +
                  " UNMAPPED effect=" + (b.effect_name.empty() ? "<empty>" : b.effect_name));
    }

    const FxobjContract* contract = nullptr;
    if (contracts) {
      if (auto it = contracts->find(eff_key); it != contracts->end() && it->second.parsed) contract = &it->second;
    }

    if (contract) {
      detail::audit_ctab_samplers_for_batch(backend, b, i, scope_label, *contract, cache, report);
    } else {
      // No .fxobj CTAB contract supplied: enforce primary albedo without blanket exemptions.
      if (!cache.verify(backend, b.tex_record_id, b.tex_member_hint)) {
        ++report.placeholder_white_draws;
        record_fail(std::string(scope_label) + " batch#" + std::to_string(i) + " rmb=" + std::to_string(b.rmb_member) +
                    " effect=" + b.effect_name + " slot=albedo hint=" + b.tex_member_hint +
                    " id=" + std::to_string(b.tex_record_id));
      }
    }

    // Verify every bound secondary texture decodes cleanly (zero silent fallback).
    const detail::BatchSlotView secondary_slots[8] = {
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
      std::string derr;
      if (!cache.verify(backend, sl.id, *sl.hint, &derr)) {
        ++report.layer_fallback_draws;
        record_fail(std::string(scope_label) + " batch#" + std::to_string(i) + " rmb=" + std::to_string(b.rmb_member) +
                    " effect=" + b.effect_name + " slot=" + sl.name + " hint=" + *sl.hint +
                    " id=" + std::to_string(sl.id) + " err=" + derr);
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
