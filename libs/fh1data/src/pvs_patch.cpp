// FM4 TU v4 `.pvspatch` binary parser & applier onto FPVS 0x1B PvsObjectTable.
#include "fh1data/pvs_patch.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "fh1data/bytes.h"

namespace fh1 {
namespace {

bool read_u16_vec(BeReader& r, std::vector<uint16_t>& out, size_t max_count) {
  const uint32_t n = r.u32();
  if (n > max_count || r.remaining() < size_t(n) * 2u) return false;
  out.resize(n);
  for (uint32_t i = 0; i < n; ++i) out[i] = r.u16();
  return true;
}

bool read_u32_vec(BeReader& r, std::vector<uint32_t>& out, size_t max_count) {
  const uint32_t n = r.u32();
  if (n > max_count || r.remaining() < size_t(n) * 4u) return false;
  out.resize(n);
  for (uint32_t i = 0; i < n; ++i) out[i] = r.u32();
  return true;
}

PvsInstancePlacement decode_fm4_instance_68(const uint8_t* q) {
  PvsInstancePlacement inst{};
  inst.member = load_be16(q + 0u);
  inst.flags = load_be16(q + 2u);
  inst.lightmap_tex_idx = load_be32(q + 6u);
  inst.position = {load_bef32(q + 38u), load_bef32(q + 42u), load_bef32(q + 46u)};
  for (size_t k = 0; k < 9u; ++k) inst.linear_col[k] = half_to_float(load_be16(q + 50u + k * 2u));
  const float p_sum = std::fabs(inst.position[0]) + std::fabs(inst.position[1]) + std::fabs(inst.position[2]);
  const float diag = std::fabs(inst.linear_col[0] - 1.0f) + std::fabs(inst.linear_col[4] - 1.0f) +
                     std::fabs(inst.linear_col[8] - 1.0f);
  inst.is_world_origin = (p_sum < 1e-3f && diag < 0.05f);
  return inst;
}

}  // namespace

bool parse_pvs_patch(std::span<const uint8_t> data, PvsPatch& out, std::string* error) {
  out = {};
  auto fail = [&](const std::string& msg) {
    if (error) *error = msg;
    return false;
  };
  if (data.size() < 44u) return fail("pvspatch shorter than header");
  try {
    BeReader r(data, 0u);
    out.version = r.u32();
    if (out.version != 1u) return fail("unsupported pvspatch version " + std::to_string(out.version));

    if (!read_u16_vec(r, out.removed_models, 65536u)) return fail("truncated removed_models");
    if (!read_u16_vec(r, out.added_models, 65536u)) return fail("truncated added_models");
    if (!read_u32_vec(r, out.removed_textures, 65536u)) return fail("truncated removed_textures");
    if (!read_u32_vec(r, out.added_texture_indices, 65536u)) return fail("truncated added_texture_indices");

    const uint32_t remap_cnt = r.u32();
    if (remap_cnt > 65536u || r.remaining() < size_t(remap_cnt) * 8u) return fail("truncated texture_remaps");
    out.texture_remaps.resize(remap_cnt);
    for (uint32_t i = 0; i < remap_cnt; ++i) {
      const uint32_t a = r.u32();
      const uint32_t b = r.u32();
      out.texture_remaps[i] = {a, b};
    }

    if (!read_u16_vec(r, out.removed_instances, 65536u)) return fail("truncated removed_instances");
    if (!read_u16_vec(r, out.added_instance_indices, 65536u)) return fail("truncated added_instance_indices");

    const uint32_t tex_cnt = r.u32();
    if (tex_cnt > 65536u || r.remaining() < size_t(tex_cnt) * 28u) return fail("truncated added_textures");
    out.added_textures.resize(tex_cnt);
    for (uint32_t i = 0; i < tex_cnt; ++i) {
      auto rec = r.raw(28u);
      auto& dst = out.added_textures[i];
      dst.id = load_be32(rec.data() + 0u);
      dst.base_index = load_be32(rec.data() + 4u);
      dst.uv_rect = {load_bef32(rec.data() + 8u), load_bef32(rec.data() + 12u), load_bef32(rec.data() + 16u),
                     load_bef32(rec.data() + 20u)};
      dst.flag = rec[26];
      dst.type = rec[27];
      dst.is_atlas_sub =
          (dst.uv_rect[0] != 1.0f || dst.uv_rect[1] != 1.0f || dst.uv_rect[2] != 0.0f || dst.uv_rect[3] != 0.0f);
    }

    const uint32_t mdl_cnt = r.u32();
    if (mdl_cnt > 65536u) return fail("excessive added_model_entries");
    out.added_model_entries.resize(mdl_cnt);
    for (uint32_t i = 0; i < mdl_cnt; ++i) {
      auto& m = out.added_model_entries[i];
      if (!read_u32_vec(r, m.textures, 4096u)) return fail("truncated model textures");
      if (!read_u32_vec(r, m.effects, 4096u)) return fail("truncated model effects");
      if (r.remaining() < 80u) return fail("truncated model 80-byte bounds");
      for (float& fv : m.bounds_20f) fv = r.f32();
    }

    const uint32_t inst_cnt = r.u32();
    if (inst_cnt > 65536u || r.remaining() < size_t(inst_cnt) * 68u) return fail("truncated added_instances");
    out.added_instances.resize(inst_cnt);
    for (uint32_t i = 0; i < inst_cnt; ++i) {
      auto rec = r.raw(68u);
      out.added_instances[i] = decode_fm4_instance_68(rec.data());
    }

    out.zone_tail_offset = r.at();
    out.zone_tail_bytes = r.remaining();
    return true;
  } catch (const FormatError& e) {
    return fail(e.what());
  }
}

bool apply_pvs_patch(PvsObjectTable& table, const PvsPatch& patch, std::string* error) {
  if (patch.version != 1u) {
    if (error) *error = "invalid pvspatch version";
    return false;
  }

  // 1. Merge added/patched texture records at their target indices (namespaced to patch_bin/).
  for (size_t i = 0; i < patch.added_textures.size(); ++i) {
    const uint32_t target =
        (i < patch.added_texture_indices.size()) ? patch.added_texture_indices[i] : uint32_t(table.textures.size());
    if (target >= table.textures.size()) table.textures.resize(size_t(target) + 1u);
    PvsTexture rec = patch.added_textures[i];
    if (rec.id != 0u && (rec.id & 0xC0000000u) == 0u) rec.id |= kPvsPatchTexIdBit;
    table.textures[target] = rec;
  }
  for (const auto& [old_idx, new_idx] : patch.texture_remaps) {
    if (old_idx < table.textures.size() && new_idx < table.textures.size()) {
      table.textures[old_idx] = table.textures[new_idx];
    }
  }
  table.record_count = static_cast<uint32_t>(table.textures.size());

  // 2. Merge added model texture/effect/OBB lists at their target member indices (0-based in FPVS 0x1B).
  const size_t n_mdl = std::min(patch.added_models.size(), patch.added_model_entries.size());
  for (size_t i = 0; i < n_mdl; ++i) {
    const size_t target = patch.added_models[i];
    if (target >= table.model_textures.size()) {
      table.model_textures.resize(target + 1u);
      table.model_effects.resize(target + 1u);
      table.model_obbs.resize(target + 1u);
    }
    table.model_textures[target] = patch.added_model_entries[i].textures;
    table.model_effects[target] = patch.added_model_entries[i].effects;
    for (size_t k = 0; k < 15u; ++k) table.model_obbs[target].values[k] = patch.added_model_entries[i].bounds_20f[k];
  }

  // 3. Tombstone removed base placements IN PLACE (TU4 never compacts base_count slots;
  //    every surviving base instance preserves its exact original world_oid == inst_idx)
  //    and install added 68-byte placements at their exact added_instance_indices[i].
  std::unordered_set<uint16_t> removed_inst(patch.removed_instances.begin(), patch.removed_instances.end());
  std::unordered_set<uint16_t> removed_mdl(patch.removed_models.begin(), patch.removed_models.end());
  if (!removed_inst.empty() || !removed_mdl.empty()) {
    for (size_t idx = 0; idx < table.fm3_instances.size(); ++idx) {
      if ((idx < 65536u && removed_inst.count(static_cast<uint16_t>(idx)) > 0u) ||
          removed_mdl.count(table.fm3_instances[idx].member) > 0u) {
        table.fm3_instances[idx].member = 0xFFFFu;
      }
    }
  }
  PvsInstancePlacement tombstone{};
  tombstone.member = 0xFFFFu;
  for (size_t i = 0; i < patch.added_instances.size(); ++i) {
    const size_t target = (i < patch.added_instance_indices.size()) ? size_t(patch.added_instance_indices[i])
                                                                    : table.fm3_instances.size();
    if (target >= table.fm3_instances.size()) table.fm3_instances.resize(target + 1u, tombstone);
    table.fm3_instances[target] = patch.added_instances[i];
  }
  return true;
}

}  // namespace fh1
