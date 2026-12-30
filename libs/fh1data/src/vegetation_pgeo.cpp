#include "fh1data/vegetation_pgeo.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

#include "fh1data/bytes.h"
#include "fh1data/placements.h"

namespace fh1 {
namespace {

constexpr float kInvU16 = 1.0f / 65535.0f;

size_t align_up(size_t at, size_t to) {
  return (at + to - 1u) / to * to;
}

struct VegVertex {
  std::array<float, 3> pos{};
  uint16_t weight = 0;
  int16_t list_idx = -1;
  float ao = 1.0f;
};

struct VegSpecies {
  float min_w = 0.25f;
  float max_w = 0.50f;
  float min_h = 0.25f;
  float max_h = 0.50f;
  float u0 = 0.0f;
  float v0 = 0.0f;
  float u1 = 1.0f;
  float v1 = 1.0f;
  uint32_t batch_idx = 0;
};

struct VegRule {
  uint32_t species_count = 0;
  uint32_t weight_u32 = 0x7FFFu;
  std::array<int32_t, 3> lod_weights_fp16{};
  int32_t density_fp16 = 0;
  int32_t slope_min_fp16 = 0;
  int32_t slope_max_fp16 = 65536;
  std::vector<uint32_t> species_indices;
};

struct VegLodBatchMeta {
  uint32_t instance_count = 0;
  std::vector<uint32_t> skip_indices;
};

struct ParsedSurface {
  std::array<float, 3> aabb_min{};
  std::array<float, 3> aabb_max{};
  std::vector<VegVertex> verts;
  std::vector<uint16_t> indices;
  std::vector<uint16_t> tri_flags;
  std::vector<std::array<int32_t, 2>> tri_extra;  // (area_fp16, slope_fp16)
};

struct ParsedVegData {
  std::array<float, 3> lod_dists{26.0f, 75.0f, 150.0f};
  float fade_band = 20.0f;
  std::vector<std::vector<uint32_t>> lists;
  std::vector<VegSpecies> species;
  std::vector<VegRule> rules;
  std::vector<std::pair<uint32_t, uint32_t>> batch_descs;  // (veg_type, tex_ref_idx)
  std::array<std::vector<VegLodBatchMeta>, 3> lod_meta;
};

bool parse_surface(std::span<const uint8_t> d, size_t& cur, ParsedSurface& surf) {
  cur = align_up(cur, 16u);
  if (cur + 64u > d.size()) return false;
  for (size_t k = 0; k < 3u; ++k) {
    surf.aabb_min[k] = load_bef32(&d[cur + k * 4u]);
    surf.aabb_max[k] = load_bef32(&d[cur + 16u + k * 4u]);
  }
  const uint32_t num_verts = load_be32(&d[cur + 0x20u]);
  const uint32_t num_indices = load_be32(&d[cur + 0x24u]);
  cur += 64u;
  if (num_verts > 262144u || num_indices > 1048576u || (num_indices % 3u) != 0u) return false;
  const size_t ntris = num_indices / 3u;
  if (cur + size_t(num_verts) * 12u > d.size()) return false;

  const std::array<float, 3> span{surf.aabb_max[0] - surf.aabb_min[0], surf.aabb_max[1] - surf.aabb_min[1],
                                  surf.aabb_max[2] - surf.aabb_min[2]};
  surf.verts.resize(num_verts);
  for (uint32_t i = 0; i < num_verts; ++i, cur += 12u) {
    auto& v = surf.verts[i];
    const uint16_t px = load_be16(&d[cur + 0u]);
    const uint16_t py = load_be16(&d[cur + 2u]);
    const uint16_t pz = load_be16(&d[cur + 4u]);
    v.pos = {surf.aabb_min[0] + float(px) * kInvU16 * span[0], surf.aabb_min[1] + float(py) * kInvU16 * span[1],
             surf.aabb_min[2] + float(pz) * kInvU16 * span[2]};
    v.weight = load_be16(&d[cur + 6u]);
    v.list_idx = static_cast<int16_t>(load_be16(&d[cur + 8u]));
    const uint16_t rgb565 = load_be16(&d[cur + 10u]);
    v.ao = float(rgb565 & 0x1Fu) * (1.0f / 31.0f);
  }

  cur = align_up(cur, 2u);
  if (cur + size_t(num_indices) * 2u > d.size()) return false;
  surf.indices.resize(num_indices);
  for (uint32_t i = 0; i < num_indices; ++i, cur += 2u) {
    surf.indices[i] = load_be16(&d[cur]);
    if (surf.indices[i] >= num_verts) return false;
  }

  cur = align_up(cur, 2u);
  if (cur + ntris * 2u > d.size()) return false;
  surf.tri_flags.resize(ntris);
  for (size_t i = 0; i < ntris; ++i, cur += 2u) surf.tri_flags[i] = load_be16(&d[cur]);

  cur = align_up(cur, 4u);
  if (cur + ntris * 8u > d.size()) return false;
  surf.tri_extra.resize(ntris);
  for (size_t i = 0; i < ntris; ++i, cur += 8u) {
    surf.tri_extra[i][0] = static_cast<int32_t>(load_be32(&d[cur]));
    surf.tri_extra[i][1] = static_cast<int32_t>(load_be32(&d[cur + 4u]));
  }
  return true;
}

bool parse_veg_tables(std::span<const uint8_t> d, size_t& cur, ParsedVegData& vg) {
  cur = align_up(cur, 4u);
  if (cur + 60u > d.size()) return false;
  const uint32_t cnt_species = load_be32(&d[cur + 0x04u]);
  const uint32_t cnt_rules = load_be32(&d[cur + 0x0Cu]);
  const uint32_t cnt_lists = load_be32(&d[cur + 0x14u]);
  const uint32_t cnt_batches = load_be32(&d[cur + 0x18u]);
  for (size_t k = 0; k < 3u; ++k) vg.lod_dists[k] = load_bef32(&d[cur + 0x2Cu + k * 4u]);
  vg.fade_band = load_bef32(&d[cur + 0x38u]);
  cur += 60u;
  if (cnt_species > 4096u || cnt_rules > 4096u || cnt_lists > 4096u || cnt_batches > 256u) return false;

  // Rule index lists: cnt_lists 8-byte (ptr, count) headers, then each list's u32[].
  cur = align_up(cur, 4u);
  if (cur + size_t(cnt_lists) * 8u > d.size()) return false;
  std::vector<uint32_t> list_counts(cnt_lists);
  for (uint32_t i = 0; i < cnt_lists; ++i, cur += 8u) list_counts[i] = load_be32(&d[cur + 4u]);
  vg.lists.resize(cnt_lists);
  for (uint32_t i = 0; i < cnt_lists; ++i) {
    cur = align_up(cur, 4u);
    if (list_counts[i] > 4096u || cur + size_t(list_counts[i]) * 4u > d.size()) return false;
    vg.lists[i].resize(list_counts[i]);
    for (uint32_t j = 0; j < list_counts[i]; ++j, cur += 4u) vg.lists[i][j] = load_be32(&d[cur]);
  }

  // Species table: cnt_species * 44 bytes.
  cur = align_up(cur, 4u);
  if (cur + size_t(cnt_species) * 44u > d.size()) return false;
  vg.species.resize(cnt_species);
  for (uint32_t i = 0; i < cnt_species; ++i, cur += 44u) {
    auto& sp = vg.species[i];
    sp.min_w = load_bef32(&d[cur + 0x00u]);
    sp.max_w = load_bef32(&d[cur + 0x04u]);
    sp.min_h = load_bef32(&d[cur + 0x08u]);
    sp.max_h = load_bef32(&d[cur + 0x0Cu]);
    // Retail 44-byte VegSpecies UV rect is stored as (u0, u1, v1, v0), matching kind-7 atlas_rect.
    sp.u0 = load_bef32(&d[cur + 0x10u]);
    sp.u1 = load_bef32(&d[cur + 0x14u]);
    sp.v1 = load_bef32(&d[cur + 0x18u]);
    sp.v0 = load_bef32(&d[cur + 0x1Cu]);
    sp.batch_idx = load_be32(&d[cur + 0x28u]);
  }

  // Scatter rules: cnt_rules * 64-byte headers, then each rule's species_count u32[].
  cur = align_up(cur, 4u);
  if (cur + size_t(cnt_rules) * 64u > d.size()) return false;
  vg.rules.resize(cnt_rules);
  for (uint32_t i = 0; i < cnt_rules; ++i, cur += 64u) {
    auto& r = vg.rules[i];
    r.species_count = load_be32(&d[cur + 0x20u]);
    r.weight_u32 = load_be32(&d[cur + 0x24u]);
    r.lod_weights_fp16[0] = static_cast<int32_t>(load_be32(&d[cur + 0x28u]));
    r.lod_weights_fp16[1] = static_cast<int32_t>(load_be32(&d[cur + 0x2Cu]));
    r.lod_weights_fp16[2] = static_cast<int32_t>(load_be32(&d[cur + 0x30u]));
    r.density_fp16 = static_cast<int32_t>(load_be32(&d[cur + 0x34u]));
    r.slope_min_fp16 = static_cast<int32_t>(load_be32(&d[cur + 0x38u]));
    r.slope_max_fp16 = static_cast<int32_t>(load_be32(&d[cur + 0x3Cu]));
  }
  for (uint32_t i = 0; i < cnt_rules; ++i) {
    cur = align_up(cur, 4u);
    auto& r = vg.rules[i];
    if (r.species_count > 1024u || cur + size_t(r.species_count) * 4u > d.size()) return false;
    r.species_indices.resize(r.species_count);
    for (uint32_t j = 0; j < r.species_count; ++j, cur += 4u) r.species_indices[j] = load_be32(&d[cur]);
  }

  // Batch descriptors: cnt_batches * 8 bytes (veg_type, tex_ref_idx).
  cur = align_up(cur, 4u);
  if (cur + size_t(cnt_batches) * 8u > d.size()) return false;
  vg.batch_descs.resize(cnt_batches);
  for (uint32_t i = 0; i < cnt_batches; ++i, cur += 8u) {
    vg.batch_descs[i] = {load_be32(&d[cur]), load_be32(&d[cur + 4u])};
  }

  // 3 LOD tables: each has cnt_batches * 12 bytes (instance_count, skip_count, ptr), then skip lists.
  for (size_t lod = 0; lod < 3u; ++lod) {
    cur = align_up(cur, 4u);
    if (cur + size_t(cnt_batches) * 12u > d.size()) return false;
    auto& lm = vg.lod_meta[lod];
    lm.resize(cnt_batches);
    std::vector<uint32_t> skip_counts(cnt_batches);
    for (uint32_t b = 0; b < cnt_batches; ++b, cur += 12u) {
      lm[b].instance_count = load_be32(&d[cur + 0u]);
      skip_counts[b] = load_be32(&d[cur + 4u]);
    }
    for (uint32_t b = 0; b < cnt_batches; ++b) {
      cur = align_up(cur, 4u);
      if (skip_counts[b] > 262144u || cur + size_t(skip_counts[b]) * 4u > d.size()) return false;
      lm[b].skip_indices.resize(skip_counts[b]);
      for (uint32_t j = 0; j < skip_counts[b]; ++j, cur += 4u) lm[b].skip_indices[j] = load_be32(&d[cur]);
    }
  }
  return true;
}

int32_t compute_rule_lod_quads(const VegRule& rule, int32_t area_fp16, int32_t slope_fp16, int32_t avg_weight_fp16,
                               uint32_t lod, uint32_t& rng_rule) {
  const int64_t denom = int64_t(rule.slope_max_fp16) - int64_t(rule.slope_min_fp16);
  int64_t t_fp16 = 0;
  if (denom != 0) {
    t_fp16 = ((int64_t(slope_fp16) - int64_t(rule.slope_min_fp16)) << 16) / denom;
  }
  t_fp16 = std::clamp<int64_t>(t_fp16, 0, 65536);
  const int64_t slope_w = 65536 - t_fp16;

  int64_t v = (int64_t(rule.density_fp16) * int64_t(area_fp16)) >> 16;
  v = (v * slope_w) >> 16;
  v = (v * int64_t(avg_weight_fp16)) >> 16;

  int32_t n = static_cast<int32_t>(v >> 16);
  const int32_t frac = static_cast<int32_t>(v - (int64_t(n) << 16));
  const int32_t rfrac = static_cast<int32_t>((uint64_t(veg_lcg_next(rng_rule)) * 65536u) / 32768u);
  if (rfrac < frac) ++n;
  if (n <= 0) return 0;

  if (rule.weight_u32 < 0x7FFFu) {
    int32_t kept = 0;
    for (int32_t i = 0; i < n; ++i) {
      if (veg_lcg_next(rng_rule) <= rule.weight_u32) ++kept;
    }
    n = kept;
  }
  if (n <= 0) return 0;

  // Largest-remainder split across the 3 LODs using fixed-16.16 lod_weights.
  std::array<int32_t, 3> counts{};
  std::array<int32_t, 3> rem{};
  int32_t sum = 0;
  const int64_t n_fp16 = int64_t(n) << 16;
  for (size_t k = 0; k < 3u; ++k) {
    const int64_t prod = (int64_t(rule.lod_weights_fp16[k]) * n_fp16) >> 16;
    counts[k] = static_cast<int32_t>(prod >> 16);
    rem[k] = static_cast<int32_t>(prod - (int64_t(counts[k]) << 16));
    sum += counts[k];
  }
  while (sum < n) {
    size_t best = 0;
    for (size_t k = 1; k < 3u; ++k) {
      if (rem[k] > rem[best]) best = k;
    }
    ++counts[best];
    rem[best] = -1;
    ++sum;
  }
  return counts[lod];
}

std::array<float, 3> compute_tri_normal(const std::array<float, 3>& a, const std::array<float, 3>& b,
                                        const std::array<float, 3>& c) {
  const float e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2];
  const float e2x = c[0] - a[0], e2y = c[1] - a[1], e2z = c[2] - a[2];
  float nx = e1y * e2z - e1z * e2y;
  float ny = e1z * e2x - e1x * e2z;
  float nz = e1x * e2y - e1y * e2x;
  const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
  if (len > 1e-6f) {
    nx /= len, ny /= len, nz /= len;
    if (ny < 0.0f) nx = -nx, ny = -ny, nz = -nz;
    return {nx, ny, nz};
  }
  return {0.0f, 1.0f, 0.0f};
}

void scatter_lod(const ParsedSurface& surf, const ParsedVegData& vg, uint32_t lod, PgeoVegTile& out) {
  const size_t nbatches = vg.batch_descs.size();
  const size_t ntris = surf.tri_flags.size();
  std::vector<uint32_t> batch_seen(nbatches, 0u);
  std::vector<size_t> batch_skip_cur(nbatches, 0u);
  for (size_t b = 0; b < nbatches; ++b) {
    const uint32_t cap = vg.lod_meta[lod][b].instance_count;
    out.batches[b].lods[lod].expected_count = cap;
    out.batches[b].lods[lod].quads.reserve(cap);
  }

  for (size_t t = 0; t < ntris; ++t) {
    const VegVertex& v0 = surf.verts[surf.indices[t * 3u + 0u]];
    const VegVertex& v1 = surf.verts[surf.indices[t * 3u + 1u]];
    const VegVertex& v2 = surf.verts[surf.indices[t * 3u + 2u]];
    const int32_t avg_w_fp16 =
        static_cast<int32_t>((int64_t(v0.weight) + int64_t(v1.weight) + int64_t(v2.weight)) * 65536 / 196608);

    std::array<int16_t, 3> uniq_lists{};
    std::array<uint32_t, 3> uniq_counts{};
    size_t n_uniq = 0;
    for (int16_t lid : {v0.list_idx, v1.list_idx, v2.list_idx}) {
      if (lid < 0 || size_t(lid) >= vg.lists.size()) continue;
      bool found = false;
      for (size_t u = 0; u < n_uniq; ++u) {
        if (uniq_lists[u] == lid) {
          ++uniq_counts[u];
          found = true;
          break;
        }
      }
      if (!found) {
        uniq_lists[n_uniq] = lid;
        uniq_counts[n_uniq] = 1u;
        ++n_uniq;
      }
    }
    if (n_uniq == 0u) continue;

    const std::array<float, 3> tri_n = compute_tri_normal(v0.pos, v1.pos, v2.pos);
    const uint32_t tri_seed = (uint32_t(surf.tri_flags[t]) * (lod + 1u)) & 0xFFFFu;
    uint32_t rng_rule = tri_seed;
    uint32_t rng_size = tri_seed;
    uint32_t rng_bary = tri_seed;

    for (size_t u = 0; u < n_uniq; ++u) {
      const auto& rule_list = vg.lists[size_t(uniq_lists[u])];
      const uint32_t vcnt = uniq_counts[u];
      for (uint32_t rule_idx : rule_list) {
        if (rule_idx >= vg.rules.size()) continue;
        const VegRule& rule = vg.rules[rule_idx];
        if (rule.species_indices.empty()) continue;
        const int32_t base_q =
            compute_rule_lod_quads(rule, surf.tri_extra[t][0], surf.tri_extra[t][1], avg_w_fp16, lod, rng_rule);
        const int32_t n_quads = static_cast<int32_t>((int64_t(base_q) * int64_t(vcnt)) / 3);
        if (n_quads <= 0) continue;

        for (int32_t q = 0; q < n_quads; ++q) {
          const float r1 = veg_lcg_unit(rng_bary);
          const float r2 = veg_lcg_unit(rng_bary);
          const float sq = std::sqrt(std::max(0.0f, r2));
          const float b0 = 1.0f - sq;
          const float b1 = sq * (1.0f - r1);
          const float b2 = sq * r1;

          const uint32_t sp_pick = veg_lcg_next(rng_rule) % static_cast<uint32_t>(rule.species_indices.size());
          const uint32_t sp_idx = rule.species_indices[sp_pick];
          if (sp_idx >= vg.species.size()) continue;
          const VegSpecies& sp = vg.species[sp_idx];
          if (sp.batch_idx >= nbatches || vg.batch_descs[sp.batch_idx].first != 0u) continue;

          const float sz_u = veg_lcg_unit(rng_size);
          const float width = sp.min_w + sz_u * (sp.max_w - sp.min_w);
          const float height = sp.min_h + sz_u * (sp.max_h - sp.min_h);

          const auto& lm = vg.lod_meta[lod][sp.batch_idx];
          size_t& sk = batch_skip_cur[sp.batch_idx];
          const uint32_t seen_idx = batch_seen[sp.batch_idx]++;
          if (sk < lm.skip_indices.size() && lm.skip_indices[sk] == seen_idx) {
            ++sk;
            continue;
          }
          auto& dst = out.batches[sp.batch_idx].lods[lod].quads;
          if (lm.instance_count > 0u && dst.size() >= lm.instance_count) continue;

          PgeoVegQuad quad{};
          for (size_t k = 0; k < 3u; ++k) {
            quad.pos[k] = b0 * v0.pos[k] + b1 * v1.pos[k] + b2 * v2.pos[k];
          }
          quad.normal = tri_n;
          quad.ao = std::clamp(b0 * v0.ao + b1 * v1.ao + b2 * v2.ao, 0.15f, 1.0f);
          quad.half_width = width * 0.5f;
          quad.height = height;
          quad.u0 = sp.u0;
          quad.v0 = sp.v0;
          quad.u1 = sp.u1;
          quad.v1 = sp.v1;
          dst.push_back(quad);
        }
      }
    }
  }
}

}  // namespace

bool parse_and_scatter_pgeo_vegetation(std::span<const uint8_t> d, size_t name_end, PgeoTile& tile, PgeoVegTile& out) {
  out = PgeoVegTile{};
  if (d.size() < 0x60u || name_end > d.size()) return false;
  const uint32_t nrefs = load_be32(&d[0x40u]);
  const uint32_t nstr = load_be32(&d[0x44u]);
  size_t cur = align_up(name_end, 4u);
  if (nrefs > 1024u || nstr > 1024u || cur + size_t(nrefs + nstr) * 8u > d.size()) return false;

  if (tile.references.empty() && nrefs > 0u) {
    tile.references.resize(nrefs);
    for (uint32_t i = 0; i < nrefs; ++i) {
      tile.references[i] = {load_be32(&d[cur + size_t(i) * 8u]), load_be32(&d[cur + size_t(i) * 8u + 4u])};
    }
  }
  cur += size_t(nrefs + nstr) * 8u;

  ParsedSurface surf{};
  if (!parse_surface(d, cur, surf)) return false;

  ParsedVegData vg{};
  if (!parse_veg_tables(d, cur, vg)) return false;

  out.parsed_exact_eof = (cur == d.size());
  out.box_min = surf.aabb_min;
  out.box_max = surf.aabb_max;
  out.lod_dists = vg.lod_dists;
  out.fade_band = vg.fade_band;
  out.batches.resize(vg.batch_descs.size());
  for (size_t b = 0; b < vg.batch_descs.size(); ++b) {
    out.batches[b].veg_type = vg.batch_descs[b].first;
    out.batches[b].tex_ref_idx = vg.batch_descs[b].second;
    for (size_t lod = 0; lod < 3u; ++lod) out.total_expected_quads += vg.lod_meta[lod][b].instance_count;
  }

  for (uint32_t lod = 0; lod < 3u; ++lod) {
    scatter_lod(surf, vg, lod, out);
  }
  return true;
}

}  // namespace fh1
