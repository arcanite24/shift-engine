#include "render/world_chunk_cache.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>

#include "render/world_material_residency.h"
#include "shift/vfs/range_read_probe.h"
#include "titles/shared/world_backend_render_source.h"
#include "world/material_profile.h"
#include "world/streaming_policy.h"
#include "world/world_decoded_batch_cache.h"
#include "world_gpu_logic.h"

namespace carview {
namespace {

uint64_t compute_arena_draw_key(const WorldGeometry::Draw& d, const std::vector<WorldVertex>& verts,
                                const std::vector<uint32_t>& idxs, double origin_x, double origin_z) {
  uint64_t h = 0x9e3779b97f4a7c15ull;
  for (uint32_t t : {d.texture, d.texture_b, d.splat, d.light_map, d.normal_map, d.ao_map, d.layer_c, d.spec_map})
    h = gpuworld::hash_mix(h, t);
  h = gpuworld::hash_mix(h, uint64_t(d.blend) | uint64_t(d.decal) << 8 | uint64_t(d.cull) << 16);
  for (float f : d.push.params) {
    uint32_t bits;
    std::memcpy(&bits, &f, sizeof bits);
    h = gpuworld::hash_mix(h, bits);
  }
  for (float f : d.push.tint) {
    uint32_t bits;
    std::memcpy(&bits, &f, sizeof bits);
    h = gpuworld::hash_mix(h, bits);
  }
  h = gpuworld::hash_mix(h, (uint64_t(d.index_count) << 32) | d.vertex_count);
  h = gpuworld::hash_bytes(h, &idxs[d.first_index], size_t(d.index_count) * sizeof(uint32_t));
  for (uint32_t v = d.vertex_begin; v < d.vertex_begin + d.vertex_count; ++v) {
    const WorldVertex& wv = verts[v];
    h = gpuworld::hash_mix(h, uint64_t(gpuworld::quantize_mm(double(wv.position[0]) + origin_x)));
    h = gpuworld::hash_mix(h, uint64_t(gpuworld::quantize_mm(double(wv.position[1]))));
    h = gpuworld::hash_mix(h, uint64_t(gpuworld::quantize_mm(double(wv.position[2]) + origin_z)));
    h = gpuworld::hash_bytes(h, reinterpret_cast<const unsigned char*>(&wv) + sizeof wv.position,
                             sizeof wv - sizeof wv.position);
  }
  return h == 0 ? 1ull : h;
}

bool all_unit_textures_resident(const CachedRenderUnit& unit, const Showroom* primary) {
  if (!primary) return true;
  for (uint32_t rec : unit.all_textures) {
    if (!primary->has_world_texture(rec)) return false;
  }
  return true;
}

bool all_unit_textures_resident_or_queued(const CachedRenderUnit& unit, const Showroom* primary) {
  if (!primary) return true;
  for (uint32_t rec : unit.all_textures) {
    if (!primary->has_or_queued_world_texture(rec)) return false;
  }
  return true;
}

std::shared_ptr<const CachedRenderUnit> build_single_unit(
    uint64_t unit_key, double unit_ox, double unit_oz, const world::IWorldBackend& backend,
    std::span<const world::WorldVisualBatch> batches, const world::MaterialProfile& mat, Showroom* primary,
    size_t& out_new_textures, std::string& out_error,
    std::vector<std::shared_ptr<const WorldTextureData>>* out_textures = nullptr, bool is_placed_prop = false) {
  WorldTriangles wt{};
  size_t tris = 0;
  if (!build_world_triangles_from_batches(backend, batches, mat, /*lights_host_key=*/nullptr, unit_ox, unit_oz, wt,
                                          tris, out_new_textures, out_error, primary)) {
    return nullptr;
  }
  auto unit = std::make_shared<CachedRenderUnit>();
  unit->unit_key = unit_key;
  unit->origin_x = unit_ox;
  unit->origin_z = unit_oz;
  unit->material_count = wt.materials.size();
  std::unordered_set<uint32_t> all_tex, req_tex;
  auto add_all = [&](uint32_t r) {
    if (r != kNoWorldTexture) all_tex.insert(r);
  };
  for (const auto& m : wt.materials) {
    add_all(m.texture), add_all(m.layer_b), add_all(m.splat), add_all(m.light_map);
    add_all(m.normal_map), add_all(m.ao_map), add_all(m.layer_c), add_all(m.spec_map);
    if (m.texture != kNoWorldTexture &&
        (!is_placed_prop ? (m.is_road != 0u || m.layers == 4u || m.blend == 0u || m.blend == 1u || m.blend >= 2u)
                         : (m.is_road != 0u))) {
      req_tex.insert(m.texture);
      if (m.layers == 1u || m.layers == 2u) {
        if (m.layer_b != kNoWorldTexture) req_tex.insert(m.layer_b);
        if (m.splat != kNoWorldTexture) req_tex.insert(m.splat);
        if (m.layer_c != kNoWorldTexture) req_tex.insert(m.layer_c);
      }
    }
  }
  for (const auto& t : wt.textures)
    if (t) add_all(t->record);
  unit->all_textures.assign(all_tex.begin(), all_tex.end());
  unit->required_base_textures.assign(req_tex.begin(), req_tex.end());

  WorldGeometry geom = primary->build_world(wt);
  for (auto& tex : geom.textures) {
    if (!tex) continue;
    if (out_textures) {
      out_textures->push_back(std::move(tex));
    } else {
      primary->queue_deferred_world_texture(std::move(tex));
    }
  }
  geom.textures.clear();

  unit->triangles = geom.triangles;
  unit->near_prop_reach = geom.near_prop_reach;
  unit->vertices = std::move(geom.textured_vertices);
  unit->indices = std::move(geom.indices);
  unit->draws = std::move(geom.draws);

  for (const auto& d : unit->draws) {
    const uint32_t fl = uint32_t(std::lround(d.push.params[1]));
    if ((fl & 32u) == 0u || (fl & 262144u) != 0u || d.index_count < 6u || (d.index_count % 6u) != 0u) continue;
    for (uint32_t k = 0; k + 5u < d.index_count; k += 6u) {
      const WorldVertex& v0 = unit->vertices[unit->indices[size_t(d.first_index) + k + 0u]];
      const WorldVertex& v1 = unit->vertices[unit->indices[size_t(d.first_index) + k + 1u]];
      const WorldVertex& v2 = unit->vertices[unit->indices[size_t(d.first_index) + k + 2u]];
      const WorldVertex& v3 = unit->vertices[unit->indices[size_t(d.first_index) + k + 5u]];
      if (v0.position[0] != v1.position[0] || v0.position[2] != v1.position[2]) continue;
      Showroom::StagedWorld::TreeRaw tr{};
      for (int i = 0; i < 3; ++i) tr.base[i] = v0.position[i], tr.up[i] = float(v0.normal[i]) / 127.0f;
      tr.half_width = std::max(std::fabs(v0.uv1[0]), std::fabs(v1.uv1[0]));
      tr.height = std::max(v2.uv1[1], v3.uv1[1]);
      tr.uv[0] = v0.uv0[0], tr.uv[1] = v2.uv0[1], tr.uv[2] = v2.uv0[0], tr.uv[3] = v0.uv0[1];
      tr.rgba8 = uint32_t(v0.colour[0]) | (uint32_t(v0.colour[1]) << 8) | (uint32_t(v0.colour[2]) << 16) |
                 (uint32_t(v0.colour[3]) << 24);
      tr.near_far_f16 = uint32_t(v0.uv2[0]) | (uint32_t(v0.uv2[1]) << 16u);
      const uint32_t mode_bits = (v1.uv2[0] == 0x3C00u) ? 1u : ((v1.uv2[0] == 0x4000u) ? 2u : 0u);
      tr.norm_mode = uint32_t(uint16_t(v0.centre[3])) | ((v0.normal[3] != 0 ? 1u : 0u) << 18u) | (mode_bits << 16u);
      tr.texture = d.texture;
      unit->trees.push_back(tr);
    }
  }
  std::unordered_set<uint64_t> seen_prop_keys;
  for (auto& d : unit->draws) {
    if (d.index_count == 0u) continue;
    uint32_t lo = ~0u, hi = 0u;
    for (uint32_t k = 0; k < d.index_count; ++k) {
      const uint32_t v = unit->indices[size_t(d.first_index) + k];
      lo = std::min(lo, v), hi = std::max(hi, v);
    }
    d.vertex_begin = lo;
    d.vertex_count = hi - lo + 1u;
    for (uint32_t k = 0; k < d.index_count; ++k) unit->indices[size_t(d.first_index) + k] -= lo;
    d.key = compute_arena_draw_key(d, unit->vertices, unit->indices, unit_ox, unit_oz);
    if (!d.prop_spans.empty() && d.index_count >= 3u && seen_prop_keys.insert(d.key).second) {
      for (auto& sp : d.prop_spans) {
        sp.saved_indices.assign(unit->indices.data() + size_t(d.first_index) + sp.rel_index_offset,
                                unit->indices.data() + size_t(d.first_index) + sp.rel_index_offset + sp.index_count);
      }
      unit->prop_spans.emplace_back(d.key, std::move(d.prop_spans));
    }
    d.prop_spans.clear();
  }
  size_t prop_span_bytes = 0u;
  for (const auto& [k, spans] : unit->prop_spans) {
    prop_span_bytes += spans.capacity() * sizeof(gpuworld::PropSpan);
    for (const auto& sp : spans) prop_span_bytes += sp.saved_indices.capacity() * sizeof(uint32_t);
  }
  unit->approx_bytes = sizeof(CachedRenderUnit) + unit->vertices.capacity() * sizeof(WorldVertex) +
                       unit->indices.capacity() * sizeof(uint32_t) +
                       unit->draws.capacity() * sizeof(WorldGeometry::Draw) +
                       unit->trees.capacity() * sizeof(Showroom::StagedWorld::TreeRaw) + prop_span_bytes;
  return unit;
}

struct UnitWorkItem {
  uint64_t unit_key = 0;
  double ox = 0.0;
  double oz = 0.0;
  const world::CachedBatchGroup* single_group = nullptr;
  std::vector<const world::CachedBatchGroup*> prop_groups;
  std::vector<const world::WorldVisualBatch*> extra_ptrs;
};

int64_t cell_key_2d(double x, double z, double cell_m, int64_t& out_cx, int64_t& out_cz) {
  out_cx = int64_t(std::floor(x / cell_m));
  out_cz = int64_t(std::floor(z / cell_m));
  return ((out_cx + (int64_t(1) << 20)) << 21) | (out_cz + (int64_t(1) << 20));
}

struct StaticDrawMergeKey {
  int64_t cell = 0;
  uint32_t tex[8] = {};
  uint32_t params[4] = {};
  uint32_t tint[4] = {};
  uint64_t pvs_lod_hash = 0;
  uint64_t mat_consts_hash = 0;
  uint32_t cubemap = 0;
  uint32_t flags_u32 = 0;
  uint8_t blend = 0;
  uint8_t decal = 0;

  bool operator==(const StaticDrawMergeKey&) const = default;
};

struct StaticDrawMergeKeyHash {
  size_t operator()(const StaticDrawMergeKey& k) const noexcept {
    uint64_t h = 0x517cc1b727220a95ull;
    h = gpuworld::hash_mix(h, uint64_t(k.cell));
    for (uint32_t t : k.tex) h = gpuworld::hash_mix(h, t);
    for (uint32_t p : k.params) h = gpuworld::hash_mix(h, p);
    for (uint32_t c : k.tint) h = gpuworld::hash_mix(h, c);
    h = gpuworld::hash_mix(h, k.pvs_lod_hash);
    h = gpuworld::hash_mix(h, k.mat_consts_hash);
    h = gpuworld::hash_mix(h, k.cubemap);
    h = gpuworld::hash_mix(h, uint64_t(k.flags_u32) | (uint64_t(k.blend) << 32) | (uint64_t(k.decal) << 40));
    return size_t(h ^ (h >> 32));
  }
};

double merge_cell_size_m(const WorldGeometry::Draw& d) {
  const bool is_far = d.push.params[2] > 0.5f;
  const uint32_t fl = d.flags_u32;
  const bool is_bb = (fl & 32u) != 0u;
  const bool is_lod02 = (fl & (128u | 256u)) != 0u;
  const bool is_lod_one = (fl & 512u) != 0u;
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
  if (is_far) return 1024.0;
  if (is_bb) return 192.0;
  if (is_lod02) return 96.0;
  if (is_lod_one) return 128.0;
  if (d.blend == 1u) return 160.0;
  return 256.0;
#else
  if (is_far) return 768.0;
  if (is_bb) return 128.0;
  if (is_lod02) return 64.0;
  if (is_lod_one) return 96.0;
  if (d.blend == 1u) return 128.0;
  return 192.0;
#endif
}

StaticDrawMergeKey make_static_merge_key(const WorldGeometry::Draw& d, double world_cx, double world_cz) {
  StaticDrawMergeKey k{};
  int64_t cx = 0, cz = 0;
  k.cell = cell_key_2d(world_cx, world_cz, merge_cell_size_m(d), cx, cz);
  k.tex[0] = d.texture;
  k.tex[1] = d.texture_b;
  k.tex[2] = d.splat;
  k.tex[3] = d.light_map;
  k.tex[4] = d.normal_map;
  k.tex[5] = d.ao_map;
  k.tex[6] = d.layer_c;
  k.tex[7] = d.spec_map;
  std::memcpy(k.params, d.push.params, sizeof(k.params));
  std::memcpy(k.tint, d.push.tint, sizeof(k.tint));
  if (d.pvs_lod.valid()) {
    uint64_t ph = gpuworld::hash_mix(0x517cc1b727220a95ull, d.pvs_lod.pvs_flags);
    ph = gpuworld::hash_bytes(ph, d.pvs_lod.obb_center_game.data(), sizeof(d.pvs_lod.obb_center_game));
    ph = gpuworld::hash_bytes(ph, d.pvs_lod.obb_axis0_game.data(), sizeof(d.pvs_lod.obb_axis0_game));
    ph = gpuworld::hash_bytes(ph, d.pvs_lod.obb_axis1_game.data(), sizeof(d.pvs_lod.obb_axis1_game));
    ph = gpuworld::hash_bytes(ph, d.pvs_lod.obb_half_ext.data(), sizeof(d.pvs_lod.obb_half_ext));
    const float dists[3] = {d.pvs_lod.d0_sq, d.pvs_lod.d1_sq, d.pvs_lod.d2_sq};
    k.pvs_lod_hash = gpuworld::hash_bytes(ph, dists, sizeof(dists));
  }
  k.mat_consts_hash = gpuworld::hash_bytes(0x9e3779b97f4a7c15ull, &d.mat_consts, sizeof(d.mat_consts));
  k.cubemap = d.cubemap;
  k.flags_u32 = d.flags_u32;
  k.blend = d.blend;
  k.decal = d.decal;
  return k;
}

struct MergeSourceRef {
  const CachedRenderUnit* unit = nullptr;
  const WorldGeometry::Draw* draw = nullptr;
  float dx = 0.0f;
  float dz = 0.0f;
};

void emit_merged_static_draws(std::span<const std::shared_ptr<const CachedRenderUnit>> units,
                              const std::unordered_set<uint64_t>& prop_span_keys, double target_ox, double target_oz,
                              WorldGeometry& out_geom) {
  std::vector<std::vector<MergeSourceRef>> groups;
  std::unordered_map<StaticDrawMergeKey, size_t, StaticDrawMergeKeyHash> group_by_key;
  groups.reserve(512u);
  group_by_key.reserve(512u);
  bool emitted_sky = false;

  for (const auto& u : units) {
    if (!u) continue;
    const float dx = float(u->origin_x - target_ox);
    const float dz = float(u->origin_z - target_oz);
    for (const auto& src_d : u->draws) {
      if (src_d.index_count == 0u) continue;
      if (src_d.flags_u32 == 2u && !src_d.cull) {
        if (emitted_sky) continue;
        emitted_sky = true;
      }
      const bool can_merge = src_d.cull && (src_d.flags_u32 != 2u) && (prop_span_keys.count(src_d.key) == 0u);
      if (!can_merge) {
        groups.push_back({MergeSourceRef{u.get(), &src_d, dx, dz}});
        continue;
      }
      const double wcx = 0.5 * (double(src_d.box_min[0]) + double(src_d.box_max[0])) + u->origin_x;
      const double wcz = 0.5 * (double(src_d.box_min[2]) + double(src_d.box_max[2])) + u->origin_z;
      const StaticDrawMergeKey mk = make_static_merge_key(src_d, wcx, wcz);
      auto [it, inserted] = group_by_key.emplace(mk, groups.size());
      if (inserted) groups.emplace_back();
      groups[it->second].push_back(MergeSourceRef{u.get(), &src_d, dx, dz});
    }
  }

  out_geom.draws.reserve(groups.size());
  for (const auto& refs : groups) {
    WorldGeometry::Draw d = *refs.front().draw;
    const uint32_t dst_vb = uint32_t(out_geom.textured_vertices.size());
    const uint32_t dst_fi = uint32_t(out_geom.indices.size());
    uint32_t local_v = 0u;
    uint32_t total_idx = 0u;
    float bmin[3] = {refs.front().draw->box_min[0] + refs.front().dx, refs.front().draw->box_min[1],
                     refs.front().draw->box_min[2] + refs.front().dz};
    float bmax[3] = {refs.front().draw->box_max[0] + refs.front().dx, refs.front().draw->box_max[1],
                     refs.front().draw->box_max[2] + refs.front().dz};
    float max_reach = refs.front().draw->prop_reach;
    uint64_t merged_key = refs.size() == 1u ? refs.front().draw->key : 0x9e3779b97f4a7c15ull;

    for (const auto& ref : refs) {
      const auto& sd = *ref.draw;
      const size_t base_v = out_geom.textured_vertices.size();
      out_geom.textured_vertices.resize(base_v + sd.vertex_count);
      for (uint32_t v = 0; v < sd.vertex_count; ++v) {
        WorldVertex wv = ref.unit->vertices[size_t(sd.vertex_begin) + v];
        wv.position[0] += ref.dx;
        wv.position[2] += ref.dz;
        out_geom.textured_vertices[base_v + v] = wv;
      }
      const uint32_t* src_idx = ref.unit->indices.data() + sd.first_index;
      const size_t base_i = out_geom.indices.size();
      out_geom.indices.resize(base_i + sd.index_count);
      for (uint32_t k = 0; k < sd.index_count; ++k) out_geom.indices[base_i + k] = local_v + src_idx[k];
      local_v += sd.vertex_count;
      total_idx += sd.index_count;
      bmin[0] = std::min(bmin[0], sd.box_min[0] + ref.dx);
      bmin[1] = std::min(bmin[1], sd.box_min[1]);
      bmin[2] = std::min(bmin[2], sd.box_min[2] + ref.dz);
      bmax[0] = std::max(bmax[0], sd.box_max[0] + ref.dx);
      bmax[1] = std::max(bmax[1], sd.box_max[1]);
      bmax[2] = std::max(bmax[2], sd.box_max[2] + ref.dz);
      max_reach = std::max(max_reach, sd.prop_reach);
      if (refs.size() > 1u) merged_key = gpuworld::hash_mix(merged_key, sd.key);
    }

    for (int k = 0; k < 3; ++k) d.box_min[k] = bmin[k], d.box_max[k] = bmax[k];
    d.prop_reach = max_reach;
    d.vertex_begin = dst_vb;
    d.vertex_count = local_v;
    d.first_index = dst_fi;
    d.index_count = total_idx;
    d.vertex_offset = int32_t(dst_vb);
    d.key = (merged_key == 0u) ? 1ull : merged_key;
    out_geom.draws.push_back(std::move(d));
  }
}

void emit_unmerged_draws(std::span<const std::shared_ptr<const CachedRenderUnit>> units,
                         const std::unordered_set<uint64_t>& live_keys, bool omit_live_verts, double target_ox,
                         double target_oz, size_t total_draws, WorldGeometry& out_geom) {
  out_geom.draws.reserve(total_draws);
  bool emitted_sky = false;
  for (const auto& u : units) {
    if (!u) continue;
    const float dx = float(u->origin_x - target_ox);
    const float dz = float(u->origin_z - target_oz);
    for (const auto& src_d : u->draws) {
      if (src_d.index_count == 0u) continue;
      if (src_d.flags_u32 == 2u && !src_d.cull) {
        if (emitted_sky) continue;
        emitted_sky = true;
      }
      WorldGeometry::Draw d = src_d;
      d.box_min[0] += dx, d.box_max[0] += dx;
      d.box_min[2] += dz, d.box_max[2] += dz;
      if (omit_live_verts && (live_keys.count(d.key) != 0u)) {
        // Explicit sentinel so place_world_arena() can never mistake an omitted draw for staging offset 0.
        d.vertex_begin = UINT32_MAX;
        d.first_index = UINT32_MAX;
        d.vertex_offset = 0;
      } else {
        const uint32_t dst_vb = uint32_t(out_geom.textured_vertices.size());
        const uint32_t dst_fi = uint32_t(out_geom.indices.size());
        out_geom.textured_vertices.resize(size_t(dst_vb) + d.vertex_count);
        for (uint32_t v = 0; v < d.vertex_count; ++v) {
          WorldVertex wv = u->vertices[size_t(src_d.vertex_begin) + v];
          wv.position[0] += dx;
          wv.position[2] += dz;
          out_geom.textured_vertices[size_t(dst_vb) + v] = wv;
        }
        out_geom.indices.insert(out_geom.indices.end(), u->indices.data() + src_d.first_index,
                                u->indices.data() + size_t(src_d.first_index) + d.index_count);
        d.vertex_begin = dst_vb;
        d.first_index = dst_fi;
        // CachedRenderUnit indices are relocalized to [0, d.vertex_count); non-arena CPU direct
        // draws (Android, macOS MoltenVK, WebGPU, SHIFT_GPU_WORLD=0) pass d.vertex_offset directly
        // to vkCmdDrawIndexed while GPU-arena draws overwrite it in place_world_arena().
        d.vertex_offset = int32_t(dst_vb);
      }
      out_geom.draws.push_back(std::move(d));
    }
  }
}

void append_unique_textures(std::mutex& tex_mutex, std::unordered_set<uint32_t>& seen_tex,
                            std::unordered_set<uint32_t>& seen_cube,
                            std::vector<std::shared_ptr<const WorldTextureData>>& local_tex,
                            std::vector<std::shared_ptr<const WorldTextureData>>* out_textures) {
  if (!out_textures || local_tex.empty()) return;
  std::lock_guard<std::mutex> lock(tex_mutex);
  for (auto& t : local_tex) {
    if (!t) continue;
    if (t->is_cubemap) {
      if (t->record == kNoWorldTexture || seen_cube.insert(t->record).second) out_textures->push_back(std::move(t));
    } else if (seen_tex.insert(t->record).second) {
      out_textures->push_back(std::move(t));
    }
  }
}

struct UnitBuildContext {
  const std::vector<UnitWorkItem>& work;
  WorldRenderChunkCache& cache;
  const world::IWorldBackend& backend;
  const world::MaterialProfile& mat;
  Showroom* primary = nullptr;
  const std::atomic<bool>* cancel_flag = nullptr;
  shift::vfs::RangeReadAccumulator* io_accum = nullptr;
  std::vector<std::shared_ptr<const CachedRenderUnit>>& out_units;
  std::vector<std::shared_ptr<const WorldTextureData>>* out_textures = nullptr;
  std::atomic<size_t> new_tex_total{0};
  std::atomic<bool> failed{false};
  std::mutex err_mutex;
  std::mutex tex_mutex;
  std::unordered_set<uint32_t> seen_tex;
  std::unordered_set<uint32_t> seen_cube;
  std::string& out_error;

  void run(size_t wi) {
    if (failed.load(std::memory_order_relaxed)) return;
    if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) return;
    shift::vfs::RangeReadProbe worker_probe(io_accum);
    const auto& item = work[wi];
    // Atomic stages (out_textures != nullptr) must never hit a cached unit whose textures are
    // merely queued in the slow deferred FIFO; otherwise geometry swaps in before textures upload.
    if (auto hit = cache.find(item.unit_key);
        hit && (out_textures ? all_unit_textures_resident(*hit, primary)
                             : all_unit_textures_resident_or_queued(*hit, primary))) {
      out_units[wi] = std::move(hit);
      return;
    }
    std::vector<world::WorldVisualBatch> merged;
    std::span<const world::WorldVisualBatch> span_batches;
    if (item.single_group) {
      span_batches = item.single_group->batches;
    } else {
      size_t count = item.extra_ptrs.size();
      for (const auto* g : item.prop_groups) count += g->batches.size();
      merged.reserve(count);
      for (const auto* g : item.prop_groups) merged.insert(merged.end(), g->batches.begin(), g->batches.end());
      for (const auto* b : item.extra_ptrs) merged.push_back(*b);
      span_batches = merged;
    }
    size_t local_tex = 0;
    std::string local_err;
    std::vector<std::shared_ptr<const WorldTextureData>> local_decoded;
    auto* tex_sink = out_textures ? &local_decoded : nullptr;
    auto built = build_single_unit(item.unit_key, item.ox, item.oz, backend, span_batches, mat, primary, local_tex,
                                   local_err, tex_sink, /*is_placed_prop=*/!item.prop_groups.empty());
    if (!built) {
      failed.store(true, std::memory_order_relaxed);
      std::lock_guard<std::mutex> lock(err_mutex);
      if (out_error.empty()) out_error = std::move(local_err);
      return;
    }
    append_unique_textures(tex_mutex, seen_tex, seen_cube, local_decoded, out_textures);
    new_tex_total.fetch_add(local_tex, std::memory_order_relaxed);
    cache.insert(built);
    out_units[wi] = std::move(built);
  }
};

}  // namespace

WorldRenderChunkCache::WorldRenderChunkCache(size_t max_bytes) : max_bytes_(max_bytes) {}

size_t WorldRenderChunkCache::default_budget_bytes() {
  size_t bytes = world::detect_streaming_policy().render_cache_bytes;
  if (const char* e = std::getenv("SHIFT_WORLD_RENDER_CACHE_MB"); e && *e) {
    const long v = std::atol(e);
    if (v >= 64) bytes = size_t(v) << 20;
  }
  return bytes;
}

std::shared_ptr<const CachedRenderUnit> WorldRenderChunkCache::find(uint64_t key) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = map_.find(key);
  if (it == map_.end()) {
    ++misses_;
    return nullptr;
  }
  ++hits_;
  lru_.splice(lru_.begin(), lru_, it->second.lru_it);
  return it->second.value;
}

void WorldRenderChunkCache::insert(std::shared_ptr<const CachedRenderUnit> unit) {
  if (!unit || unit->unit_key == 0) return;
  std::lock_guard<std::mutex> lock(mutex_);
  const uint64_t key = unit->unit_key;
  if (auto it = map_.find(key); it != map_.end()) {
    lru_.splice(lru_.begin(), lru_, it->second.lru_it);
    return;
  }
  const size_t sz = std::max<size_t>(unit->approx_bytes, sizeof(CachedRenderUnit));
  lru_.push_front(key);
  map_.emplace(key, Entry{std::move(unit), sz, lru_.begin()});
  bytes_ += sz;
  while (bytes_ > max_bytes_ && lru_.size() > 1u) {
    const uint64_t victim = lru_.back();
    lru_.pop_back();
    if (auto vit = map_.find(victim); vit != map_.end()) {
      bytes_ -= std::min(bytes_, vit->second.bytes);
      map_.erase(vit);
    }
  }
}

void WorldRenderChunkCache::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  map_.clear();
  lru_.clear();
  bytes_ = 0;
}

size_t WorldRenderChunkCache::bytes() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return bytes_;
}

uint64_t WorldRenderChunkCache::hits() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return hits_;
}

uint64_t WorldRenderChunkCache::misses() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return misses_;
}

namespace world_chunk_cache {

bool build_units_for_snapshot(WorldRenderChunkCache& cache, const world::IWorldBackend& backend,
                              std::span<const std::shared_ptr<const world::CachedBatchGroup>> batch_groups,
                              std::span<const world::WorldVisualBatch> extra_batches, const world::MaterialProfile& mat,
                              Showroom* primary, const std::atomic<bool>* cancel_flag,
                              shift::vfs::RangeReadAccumulator* io_accum,
                              std::vector<std::shared_ptr<const CachedRenderUnit>>& out_units, size_t& out_new_textures,
                              std::string& out_error,
                              std::vector<std::shared_ptr<const WorldTextureData>>* out_textures) {
  out_units.clear();
  out_new_textures = 0;
  if (out_textures) out_textures->clear();
  std::vector<UnitWorkItem> work;
  work.reserve(batch_groups.size() / 2u + 64u);

  std::map<int64_t, std::pair<std::pair<int64_t, int64_t>, std::vector<const world::CachedBatchGroup*>>> prop_cells;
  for (const auto& g : batch_groups) {
    if (!g || g->batches.empty()) continue;
    const double cx = 0.5 * (double(g->aabb_min[0]) + double(g->aabb_max[0]));
    const double cz = 0.5 * (double(g->aabb_min[2]) + double(g->aabb_max[2]));
    if (!g->is_placed_prop) {
      UnitWorkItem item{};
      item.unit_key = g->unit_key;
      item.ox = std::floor(cx / 64.0) * 64.0;
      item.oz = std::floor(cz / 64.0) * 64.0;
      item.single_group = g.get();
      work.push_back(std::move(item));
    } else {
      int64_t gx = 0, gz = 0;
      const int64_t ck = cell_key_2d(cx, cz, 64.0, gx, gz);
      auto& slot = prop_cells[ck];
      slot.first = {gx, gz};
      slot.second.push_back(g.get());
    }
  }
  for (auto& [ck, slot] : prop_cells) {
    auto& vec = slot.second;
    std::sort(vec.begin(), vec.end(), [](const world::CachedBatchGroup* a, const world::CachedBatchGroup* b) {
      return a->unit_key < b->unit_key;
    });
    uint64_t h = world::batch_hash_mix(0x243f6a8885a308d3ull, uint64_t(ck));
    for (const auto* g : vec) h = world::batch_hash_mix(h, g->unit_key);
    UnitWorkItem item{};
    item.unit_key = (h == 0 ? 3ull : h);
    item.ox = double(slot.first.first) * 64.0;
    item.oz = double(slot.first.second) * 64.0;
    item.prop_groups = std::move(vec);
    work.push_back(std::move(item));
  }

  std::map<int64_t, std::pair<std::pair<int64_t, int64_t>, std::vector<const world::WorldVisualBatch*>>> extra_cells;
  for (const auto& b : extra_batches) {
    if (b.vertices.empty() || b.indices.size() < 3u) continue;
    const double cx = 0.5 * (double(b.aabb_min[0]) + double(b.aabb_max[0]));
    const double cz = 0.5 * (double(b.aabb_min[2]) + double(b.aabb_max[2]));
    int64_t gx = 0, gz = 0;
    const int64_t ck = cell_key_2d(cx, cz, 96.0, gx, gz);
    auto& slot = extra_cells[ck];
    slot.first = {gx, gz};
    slot.second.push_back(&b);
  }
  for (auto& [ck, slot] : extra_cells) {
    uint64_t h = world::batch_hash_mix(0x13198a2e03707344ull, uint64_t(ck));
    for (const auto* b : slot.second) {
      h = world::batch_hash_mix(h, uint64_t(b->tex_record_id));
      h = world::batch_hash_mix(h, uint64_t(b->indices.size()));
      h = world::batch_hash_mix(h, uint64_t(std::llround(double(b->aabb_min[0]) * 100.0)));
      h = world::batch_hash_mix(h, uint64_t(std::llround(double(b->aabb_min[2]) * 100.0)));
    }
    UnitWorkItem item{};
    item.unit_key = (h == 0 ? 4ull : h);
    item.ox = double(slot.first.first) * 96.0;
    item.oz = double(slot.first.second) * 96.0;
    item.extra_ptrs = std::move(slot.second);
    work.push_back(std::move(item));
  }

  out_units.resize(work.size());
  UnitBuildContext ctx{.work = work,
                       .cache = cache,
                       .backend = backend,
                       .mat = mat,
                       .primary = primary,
                       .cancel_flag = cancel_flag,
                       .io_accum = io_accum,
                       .out_units = out_units,
                       .out_textures = out_textures,
                       .out_error = out_error};
  world::world_batch_cache::parallel_for_background(work.size(), [&ctx](size_t wi) { ctx.run(wi); });
  out_new_textures = ctx.new_tex_total.load(std::memory_order_relaxed);
  return !ctx.failed.load(std::memory_order_relaxed);
}

void assemble_delta_geometry(std::span<const std::shared_ptr<const CachedRenderUnit>> units,
                             const std::unordered_set<uint64_t>& live_keys, bool omit_live_verts, double target_ox,
                             double target_oz, WorldGeometry& out_geom,
                             std::vector<Showroom::StagedWorld::TreeRaw>& out_trees,
                             std::vector<std::pair<uint64_t, std::vector<gpuworld::PropSpan>>>& out_prop_spans,
                             std::vector<uint32_t>& out_pins, std::vector<uint32_t>& out_required_base,
                             size_t& out_chunk_count, bool merge_static_draws) {
  out_geom = WorldGeometry{};
  out_geom.textured = true;
  out_trees.clear();
  out_prop_spans.clear();
  std::unordered_set<uint32_t> pin_set, req_set;
  size_t delta_verts = 0, delta_idxs = 0, total_draws = 0, total_trees = 0;
  bool counted_sky = false;
  for (const auto& u : units) {
    if (!u) continue;
    out_geom.triangles += u->triangles;
    out_geom.near_prop_reach = std::max(out_geom.near_prop_reach, u->near_prop_reach);
    out_chunk_count += u->material_count;
    total_trees += u->trees.size();
    for (uint32_t r : u->all_textures) pin_set.insert(r);
    for (uint32_t r : u->required_base_textures) req_set.insert(r);
    for (const auto& d : u->draws) {
      if (d.index_count == 0u) continue;
      if (d.flags_u32 == 2u && !d.cull) {
        if (counted_sky) continue;
        counted_sky = true;
      }
      ++total_draws;
      if (!omit_live_verts || !live_keys.count(d.key)) {
        delta_verts += d.vertex_count;
        delta_idxs += d.index_count;
      }
    }
  }
  out_pins.assign(pin_set.begin(), pin_set.end());
  out_required_base.assign(req_set.begin(), req_set.end());
  out_geom.textured_vertices.reserve(std::max<size_t>(delta_verts, 1u));
  out_geom.indices.reserve(std::max<size_t>(delta_idxs, 3u));
  out_trees.reserve(total_trees);
  std::unordered_set<uint64_t> seen_prop_keys;
  for (const auto& u : units) {
    if (!u) continue;
    const float dx = float(u->origin_x - target_ox);
    const float dz = float(u->origin_z - target_oz);
    for (const auto& t : u->trees) {
      Showroom::StagedWorld::TreeRaw tr = t;
      tr.base[0] += dx;
      tr.base[2] += dz;
      out_trees.push_back(tr);
    }
    for (const auto& ps : u->prop_spans) {
      if (seen_prop_keys.insert(ps.first).second) out_prop_spans.push_back(ps);
    }
  }
  if (!omit_live_verts && merge_static_draws) {
    emit_merged_static_draws(units, seen_prop_keys, target_ox, target_oz, out_geom);
  } else {
    emit_unmerged_draws(units, live_keys, omit_live_verts, target_ox, target_oz, total_draws, out_geom);
  }
  if (!out_geom.draws.empty() && out_geom.indices.empty()) {
    out_geom.textured_vertices.push_back(WorldVertex{});
    out_geom.indices.insert(out_geom.indices.end(), {0u, 0u, 0u});
  }
}

}  // namespace world_chunk_cache
}  // namespace carview
