// Cached tree-template / tree-instance packing for Showroom::build_gpu_table()
// so up to 131,072 hardware-instanced tree sprites are NOT rebuilt from scratch
// when world_trees_ and its template texture slots are unchanged.
#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "world_gpu_logic.h"

namespace carview::world_table_cache {

struct TreeSignature {
  const void* data_ptr = nullptr;
  size_t count = 0u;
  uint64_t content_hash = 0u;
  bool single_sample = false;

  bool operator==(const TreeSignature& o) const noexcept {
    return data_ptr == o.data_ptr && count == o.count && content_hash == o.content_hash &&
           single_sample == o.single_sample;
  }
};

template <typename TreeRaw>
inline uint64_t compute_tree_content_hash(const std::vector<TreeRaw>& trees) {
  if (trees.empty()) return 0u;
  auto mix = [](uint64_t h, uint64_t v) noexcept -> uint64_t {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h;
  };
  uint64_t h = uint64_t(trees.size());
  const size_t n = trees.size();
  const size_t idxs[3] = {0u, n / 2u, n - 1u};
  for (size_t i : idxs) {
    const auto& t = trees[i];
    h = mix(h, uint64_t(t.texture));
    h = mix(h, uint64_t(t.rgba8));
    h = mix(h, uint64_t(t.norm_mode));
    h = mix(h, uint64_t(t.near_far_f16));
  }
  return h;
}

struct TreeCache {
  bool valid = false;
  TreeSignature sig{};
  uint32_t row_base = 0u;
  std::vector<uint32_t> tmpl_records;
  std::vector<uint32_t> tmpl_slots;
  std::vector<gpuworld::DrawGpu> tmpl_rows;
  std::vector<gpuworld::TreeInstanceGpu> gpu_trees;

  void reset() {
    valid = false;
    sig = {};
    row_base = 0u;
    tmpl_records.clear();
    tmpl_slots.clear();
    tmpl_rows.clear();
    gpu_trees.clear();
  }

  template <typename TreeRaw, typename ResolveSlotFn>
  bool build_or_reuse(const std::vector<TreeRaw>& world_trees, uint32_t no_tex_record, uint32_t default_white,
                      uint32_t default_flat_normal, uint32_t default_black, size_t max_table_rows, bool single_sample,
                      std::vector<gpuworld::DrawGpu>& rows, ResolveSlotFn&& resolve_slot) {
    if (world_trees.empty()) {
      reset();
      return false;
    }
    const TreeSignature cur{world_trees.data(), world_trees.size(), compute_tree_content_hash(world_trees),
                            single_sample};
    const uint32_t cur_base = uint32_t(rows.size());
    bool can_reuse = valid && cur == sig && row_base == cur_base && (rows.size() + tmpl_rows.size() <= max_table_rows);
    if (can_reuse) {
      for (size_t i = 0u; i < tmpl_records.size(); ++i) {
        bool present = false;
        const uint32_t slot = resolve_slot(tmpl_records[i], present);
        if (!present || slot != tmpl_slots[i]) {
          can_reuse = false;
          break;
        }
      }
    }
    if (can_reuse) {
      rows.insert(rows.end(), tmpl_rows.begin(), tmpl_rows.end());
      return true;
    }
    valid = true;
    sig = cur;
    row_base = cur_base;
    tmpl_records.clear();
    tmpl_slots.clear();
    tmpl_rows.clear();
    gpu_trees.clear();
    if (gpu_trees.capacity() < world_trees.size()) gpu_trees.reserve(world_trees.size());

    struct TreeTmpl {
      uint32_t row_idx = 0u;
      uint32_t tex_slot = 0u;
      bool valid = false;
    };
    std::unordered_map<uint32_t, TreeTmpl> tmpl_by_tex;
    uint32_t last_tex = no_tex_record;
    TreeTmpl last_tmpl{};
    for (const auto& t : world_trees) {
      if (t.texture == no_tex_record) continue;
      if (t.texture != last_tex) {
        auto [it, added] = tmpl_by_tex.emplace(t.texture, TreeTmpl{});
        if (added) {
          bool present = false;
          const uint32_t tslot = resolve_slot(t.texture, present);
          if (present && (rows.size() + tmpl_rows.size()) < max_table_rows) {
            const uint32_t row_idx = uint32_t(rows.size() + tmpl_rows.size());
            it->second = {row_idx, tslot, true};
            gpuworld::DrawGpu row{};
            const uint32_t fl = 1u | 32u | 64u | 256u;
            (void)single_sample;
            row.tint[0] = row.tint[1] = row.tint[2] = row.tint[3] = 1.0f;
            row.params[0] = 1.0f;
            row.params[1] = float(fl);
            row.params[3] = 1.0f;
            row.tex0[0] = tslot;
            row.tex0[1] = row.tex0[2] = default_white;
            row.tex0[3] = default_black;
            row.tex1[0] = default_flat_normal;
            row.tex1[1] = row.tex1[2] = default_white;
            row.tex1[3] = default_white << 1u;
            row.draw[0] = 0u;
            row.draw[3] = gpuworld::kCutout;
            tmpl_records.push_back(t.texture);
            tmpl_slots.push_back(tslot);
            tmpl_rows.push_back(row);
          }
        }
        last_tex = t.texture;
        last_tmpl = it->second;
      }
      if (!last_tmpl.valid) continue;
      gpuworld::TreeInstanceGpu gt{};
      gt.base_hw[0] = t.base[0];
      gt.base_hw[1] = t.base[1];
      gt.base_hw[2] = t.base[2];
      gt.base_hw[3] = t.half_width;
      gt.up_h[0] = t.up[0];
      gt.up_h[1] = t.up[1];
      gt.up_h[2] = t.up[2];
      gt.up_h[3] = t.height;
      for (int k = 0; k < 4; ++k) gt.uv_rect[k] = t.uv[k];
      gt.col_tex[0] = t.rgba8;
      gt.col_tex[1] = t.near_far_f16;
      gt.col_tex[2] = last_tmpl.row_idx;
      gt.col_tex[3] = t.norm_mode;
      gpu_trees.push_back(gt);
    }
    rows.insert(rows.end(), tmpl_rows.begin(), tmpl_rows.end());
    return false;
  }
};

}  // namespace carview::world_table_cache
