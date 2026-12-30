#include "render/world_mesh_parallel_build.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#include "render/world_material_residency.h"
#include "render/world_tangent_pack.h"

namespace carview {
namespace {

template <typename Fn>
void parallel_for_items(size_t count, Fn&& fn) {
  if (count == 0u) return;
  const size_t hw = std::thread::hardware_concurrency();
  const size_t threads = std::min(count, std::clamp<size_t>(hw ? hw : 4u, 1u, 16u));
  if (threads <= 1u) {
    for (size_t i = 0u; i < count; ++i) fn(i);
    return;
  }
  std::atomic<size_t> next{0u};
  std::vector<std::thread> workers;
  workers.reserve(threads - 1u);
  auto run = [&next, count, &fn]() {
    while (true) {
      const size_t i = next.fetch_add(1u, std::memory_order_relaxed);
      if (i >= count) break;
      fn(i);
    }
  };
  for (size_t t = 1u; t < threads; ++t) workers.emplace_back(run);
  run();
  for (auto& w : workers) w.join();
}

int8_t snorm8(float v) {
  return int8_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 127.0f));
}

size_t hash_world_vertex(const WorldVertex& v) {
  static_assert(sizeof(WorldVertex) % sizeof(uint64_t) == 0);
  uint64_t words[sizeof(WorldVertex) / sizeof(uint64_t)];
  std::memcpy(words, &v, sizeof(v));
  uint64_t hash = 0;
  for (uint64_t word : words) hash = (hash ^ word) * 0x9e3779b97f4a7c15ull;
  return size_t(hash ^ (hash >> 32));
}

void append_filtered_prop_spans(std::vector<gpuworld::PropSpan>& raw_prop_spans,
                                std::vector<gpuworld::PropSpan>& out_spans) {
  constexpr uint32_t kMaxSmashableSpanIndices = 3000u * 3u, kMaxOidSpanIndices = 32768u * 3u;
  out_spans.reserve(raw_prop_spans.size());
  for (auto& sp : raw_prop_spans) {
    const bool has_oid = (sp.world_oid != 0xFFFFFFFFu);
    const float ex = sp.bmax[0] - sp.bmin[0], ey = sp.bmax[1] - sp.bmin[1], ez = sp.bmax[2] - sp.bmin[2];
    if (sp.index_count == 0 || sp.index_count > (has_oid ? kMaxOidSpanIndices : kMaxSmashableSpanIndices) ||
        std::max(ex, ez) > (has_oid ? 160.0f : 14.0f) || ey > (has_oid ? 120.0f : 24.0f))
      continue;
    out_spans.push_back(std::move(sp));
  }
}

void append_sky_sphere_draw(WorldGeometry& out) {
  WorldGeometry::Draw d;
  d.first_index = 0;
  constexpr int kRings = 12, kSegments = 24;
  constexpr float kPi = 3.14159265358979f;
  auto dir = [](int ring, int seg) {
    const float a = kPi * float(ring) / kRings - kPi / 2, b = 2 * kPi * float(seg) / kSegments;
    return std::array<float, 3>{std::cos(a) * std::cos(b), std::sin(a), std::cos(a) * std::sin(b)};
  };
  auto vertex = [&out](const std::array<float, 3>& p) {
    WorldVertex v{};
    for (int i = 0; i < 3; ++i) v.position[i] = p[size_t(i)];
    out.indices.push_back(uint32_t(out.textured_vertices.size()));
    out.textured_vertices.push_back(v);
  };
  for (int r = 0; r < kRings; ++r) {
    for (int s = 0; s < kSegments; ++s) {
      const auto a = dir(r, s), b = dir(r + 1, s), c = dir(r + 1, s + 1), e = dir(r, s + 1);
      vertex(a), vertex(b), vertex(c), vertex(a), vertex(c), vertex(e);
    }
  }
  d.index_count = uint32_t(out.indices.size());
  d.texture = kNoWorldTexture;
  d.blend = 0;
  d.push.params[0] = 0;
  d.push.params[1] = 2;
  d.flags_u32 = 2u;
  out.draws.push_back(d);
}

void populate_draw_material_flags(const WorldTriangles::Material& mat, const std::array<float, 3>& tint,
                                  WorldGeometry::Draw& d) {
  d.texture = mat.texture;
  d.blend = mat.blend;
  d.decal = mat.decal;
  for (int k = 0; k < 3; ++k) d.push.tint[k] = tint[size_t(k)];
  d.push.tint[3] = 1;
  d.push.params[0] = float(mat.blend | (mat.decal ? 4u : 0u));
  uint32_t flags = mat.texture != kNoWorldTexture ? 1 : 0;
  if (flags && mat.layer_b != kNoWorldTexture) {
    if (mat.layers == 1) {
      flags |= 4;
      d.texture_b = mat.layer_b;
    } else if (mat.layers == 2 && mat.splat != kNoWorldTexture) {
      flags |= 8;
      d.texture_b = mat.layer_b;
      d.splat = mat.splat;
    }
  } else if (flags && mat.blend == 3 && mat.layers == 1) {
    flags |= 4;
  }
  if (flags && mat.layers == 3) {
    flags |= 16;
    if (mat.splat != kNoWorldTexture) d.splat = mat.splat, flags |= 2097152u;
  }
  if (flags && mat.layers == 4) flags |= 32;
  if (mat.is_emissive_map == 2) {
    if (mat.light_map != kNoWorldTexture) d.light_map = mat.light_map, flags |= 2048u;
    if (mat.layer_c != kNoWorldTexture) d.layer_c = mat.layer_c, flags |= 8388608u;
  } else if (mat.light_map != kNoWorldTexture) {
    d.light_map = mat.light_map;
    flags |= mat.is_emissive_map ? 8388608u : 2048u;
  }
  if (mat.normal_map != kNoWorldTexture) d.normal_map = mat.normal_map, flags |= 4096u;
  if (mat.ao_map != kNoWorldTexture) d.ao_map = mat.ao_map, flags |= 8192u;
  if (flags && mat.layer_c != kNoWorldTexture && mat.is_emissive_map != 2) d.layer_c = mat.layer_c, flags |= 16384u;
  if (mat.is_water) {
    flags |= 32768u;
    if (mat.layer_b != kNoWorldTexture) d.texture_b = mat.layer_b;
    if (mat.splat != kNoWorldTexture) d.splat = mat.splat, flags |= 2097152u;
  }
  if (mat.anim_flag == 1) {
    flags |= 131072u;
  } else if ((mat.anim_flag == 2 || mat.anim_flag == 3) && (flags & 1u) != 0u) {
    flags |= 1024u;
    if (mat.layer_b != kNoWorldTexture) d.texture_b = mat.layer_b, flags |= 4u;
  } else if (mat.anim_flag == 4) {
    flags |= (131072u | 262144u);
  } else if (mat.anim_flag == 5 && (flags & 1u) != 0u) {
    flags |= 1024u;
  } else if ((mat.anim_flag == 6 || mat.anim_flag == 8) && (flags & 1u) != 0u) {
    flags |= 65536u;
  }
  if (mat.is_grass && mat.anim_flag == 0) flags |= 262144u;
  const bool road_modulate = (mat.is_road & 4u) != 0u;
  if (mat.spec_map != kNoWorldTexture && !road_modulate) d.spec_map = mat.spec_map, flags |= 524288u;
  if (mat.is_road) {
    flags |= 1048576u;
    if ((mat.is_road & 2u) != 0u && mat.splat != kNoWorldTexture) d.splat = mat.splat, flags |= 2097152u;
    if (road_modulate && mat.spec_map != kNoWorldTexture) d.spec_map = mat.spec_map;
  }
  if (flags & 1u) std::memcpy(d.push.tint, mat.tiling.data(), sizeof d.push.tint);
  if (!d.pvs_lod.valid() && mat.fade >= 1 && mat.fade <= 3) flags |= 64u << mat.fade;
  d.push.params[1] = float(flags);
  d.flags_u32 = flags;
  d.push.params[2] = float(mat.far) + std::clamp(mat.emissive_force, 0.0f, 1.0f) * 0.45f;
  if (flags & 16384u) {
    d.push.params[3] = pack_half2x16_float(mat.tiling_c[0], mat.tiling_c[1]);
  } else if ((flags & 16u) || (flags & 1048576u) || (flags & 2048u) || ((flags & 8388608u) && mat.interior) ||
             (mat.decal_noise_c4[1] < -0.001f && !mat.is_road && !mat.is_water && mat.layers != 3 && mat.layers != 4)) {
    d.push.params[3] = pack_half2x16_float(mat.decal_noise_c4[0], mat.decal_noise_c4[1]);
  } else {
    d.push.params[3] = 1.0f;
  }
}

struct MaterialBuildConfig {
  float near_cell = 256.0f;
  float far_cell = 1536.0f;
  bool share = true;
  bool indexed = false;
};

struct MaterialChunkOut {
  std::vector<WorldVertex> verts;
  std::vector<uint32_t> indices;
  std::vector<WorldGeometry::Draw> draws;
  size_t triangles = 0;
  float max_prop_reach = Showroom::kPropReach;
};

void compute_tri_corners_and_flat_n(const WorldTriangles& world, const WorldTriangles::Material& mat, uint8_t grp,
                                    bool billboard, bool led_panel, bool normalize_ccw, size_t c0, size_t c1, size_t c2,
                                    size_t corners[3], float flat_n[3], bool& need_flat_n) {
  corners[0] = c0, corners[1] = c1, corners[2] = c2;
  if (led_panel) {
    corners[1] = c2, corners[2] = c1;
  } else if (normalize_ccw) {
    const auto &p0 = world.positions[c0], &p1 = world.positions[c1], &p2 = world.positions[c2];
    const float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
    const float e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
    const float gx = e1[1] * e2[2] - e1[2] * e2[1], gy = e1[2] * e2[0] - e1[0] * e2[2],
                gz = e1[0] * e2[1] - e1[1] * e2[0];
    const float nx = world.normals[c0][0] + world.normals[c1][0] + world.normals[c2][0];
    const float ny = world.normals[c0][1] + world.normals[c1][1] + world.normals[c2][1];
    const float nz = world.normals[c0][2] + world.normals[c1][2] + world.normals[c2][2];
    const bool have_n = (nx * nx + ny * ny + nz * nz) > 1e-4f;
    const bool is_ground =
        mat.far != 0 || grp == uint8_t(world::Surface::kTerrain) || grp == uint8_t(world::Surface::kRoad);
    if ((have_n && (gx * nx + gy * ny + gz * nz) < 0.0f) || (!have_n && is_ground && gy < -1e-4f)) {
      corners[1] = c2, corners[2] = c1;
    }
  }
  need_flat_n = false;
  if (billboard) return;
  auto nlen2 = [&world](size_t idx) {
    const auto& nn = world.normals[idx];
    return nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2];
  };
  if (nlen2(c0) <= 1e-4f || nlen2(c1) <= 1e-4f || nlen2(c2) <= 1e-4f) {
    const auto &p0 = world.positions[corners[0]], &p1 = world.positions[corners[1]], &p2 = world.positions[corners[2]];
    const float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
    const float e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
    const float gx = e1[1] * e2[2] - e1[2] * e2[1], gy = e1[2] * e2[0] - e1[0] * e2[2],
                gz = e1[0] * e2[1] - e1[1] * e2[0];
    const float gl = std::sqrt(gx * gx + gy * gy + gz * gz);
    if (gl > 1e-6f) {
      flat_n[0] = gx / gl, flat_n[1] = gy / gl, flat_n[2] = gz / gl;
      need_flat_n = true;
    }
  }
}

WorldVertex pack_world_vertex(const WorldTriangles& world, size_t c, uint32_t t, bool fade_class, bool need_flat_n,
                              const float flat_n[3], float& draw_prop_reach) {
  WorldVertex v{};
  for (int i = 0; i < 3; ++i) v.position[i] = world.positions[c][size_t(i)];
  const auto& wn_src = world.normals[c];
  const bool cz = need_flat_n && (wn_src[0] * wn_src[0] + wn_src[1] * wn_src[1] + wn_src[2] * wn_src[2]) <= 1e-4f;
  for (int i = 0; i < 3; ++i) v.normal[i] = snorm8(cz ? flat_n[i] : wn_src[size_t(i)]);
  if (c < world.tangents.size()) {
    v.centre[3] = pack_octahedral_tangent_s16(world.tangents[c][0], world.tangents[c][1], world.tangents[c][2]);
    v.normal[3] = pack_tangent_sign_s8(world.tangents[c]);
  }
  for (int i = 0; i < 2; ++i) v.uv0[i] = world.uv0[c][size_t(i)], v.uv1[i] = world.uv1[c][size_t(i)];
  v.uv2[0] = float_to_half(c < world.uv2.size() ? world.uv2[c][0] : world.uv1[c][0]);
  v.uv2[1] = float_to_half(c < world.uv2.size() ? world.uv2[c][1] : world.uv1[c][1]);
  for (int i = 0; i < 4; ++i) v.colour[i] = world.vertex_colours[c][size_t(i)];
  if (fade_class && t < world.instance.size()) {
    const float dx = world.instance[t][0] - v.position[0], dy = world.instance[t][1] - v.position[1],
                dz = world.instance[t][2] - v.position[2];
    v.centre[0] = int16_t(std::clamp(std::lround(dx * 10.0f), -32767L, 32767L));
    v.centre[1] = int16_t(std::clamp(std::lround(dy * 10.0f), -32767L, 32767L));
    v.centre[2] = int16_t(std::clamp(std::lround(dz * 10.0f), -32767L, 32767L));
    const float dc = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (std::isfinite(dc)) draw_prop_reach = std::max(draw_prop_reach, dc);
  }
  return v;
}

void track_prop_span_tri(const WorldTriangles& world, uint32_t t, uint32_t tri_rel_idx, uint32_t tri_oid,
                         std::vector<gpuworld::PropSpan>& raw_prop_spans, int64_t& cur_prop_qk, bool& have_cur_prop) {
  const float gx = float(double(world.instance[t][0]) + world.origin_x);
  const float gy = world.instance[t][1];
  const float gz = float(double(world.instance[t][2]) + world.origin_z);
  const int32_t tri_rmb = (t < world.tri_rmb_member.size()) ? world.tri_rmb_member[t] : -1;
  const int64_t qk = (int64_t(std::llround(double(gx) * 100.0)) * 73856093ll) ^
                     (int64_t(std::llround(double(gy) * 100.0)) * 19349663ll) ^
                     (int64_t(std::llround(double(gz) * 100.0)) * 83492791ll) ^ (int64_t(tri_rmb) * 2654435761ll) ^
                     (int64_t(tri_oid) * 40503ll);
  if (!have_cur_prop || qk != cur_prop_qk ||
      raw_prop_spans.back().rel_index_offset + raw_prop_spans.back().index_count != tri_rel_idx) {
    gpuworld::PropSpan sp{};
    sp.gx = gx, sp.gy = gy, sp.gz = gz, sp.rmb_member = tri_rmb, sp.world_oid = tri_oid;
    sp.bmin[0] = sp.bmin[1] = sp.bmin[2] = 1e30f;
    sp.bmax[0] = sp.bmax[1] = sp.bmax[2] = -1e30f;
    sp.rel_index_offset = tri_rel_idx;
    raw_prop_spans.push_back(std::move(sp));
    cur_prop_qk = qk, have_cur_prop = true;
  }
  raw_prop_spans.back().index_count += 3;
}

void build_single_cell_draw(const WorldTriangles& world, const WorldTriangles::Material& mat,
                            const MaterialBuildConfig& cfg, uint8_t grp, const std::array<float, 3>& tint,
                            const std::vector<std::pair<int64_t, uint32_t>>& cells, size_t first, size_t last,
                            std::vector<uint32_t>& slots, std::unordered_map<uint32_t, uint32_t>& local_packed,
                            MaterialChunkOut& out) {
  const bool billboard = (mat.layers == 4), fade_class = (mat.fade != 0);
  WorldGeometry::Draw d;
  if (const uint32_t lid0 =
          (cells[first].second < world.tri_pvs_lod.size()) ? world.tri_pvs_lod[cells[first].second] : 0u;
      lid0 > 0u && lid0 < world.pvs_lods.size())
    d.pvs_lod = world.pvs_lods[lid0];
  d.first_index = uint32_t(out.indices.size());
  d.cull = true;
  for (int i = 0; i < 3; ++i) d.box_min[i] = 1e30f, d.box_max[i] = -1e30f;
  float reach = 0.0f, draw_prop_reach = 0.0f;
  const uint32_t first_vertex = uint32_t(out.verts.size());
  if (cfg.share) {
    size_t cap = 64;
    while (cap < (last - first) * 6) cap <<= 1;
    slots.assign(cap, UINT32_MAX);
    local_packed.clear();
  }
  const bool normalize_ccw = (mat.blend == 0 && !mat.is_water && mat.anim_flag == 0 && !mat.is_grass && !billboard) ||
                             ((mat.mat_consts.shader_flags & world::kWmfBuntingWave) != 0u);
  const bool led_panel = (mat.blend == 0 && (mat.anim_flag == 2 || mat.anim_flag == 3));
  const bool track_prop_spans = (!billboard && !mat.is_water && mat.blend != 3);
  std::vector<gpuworld::PropSpan> raw_prop_spans;
  int64_t cur_prop_qk = 0;
  bool have_cur_prop = false;
  auto vertex_at = [&world, &cfg](size_t corner) {
    return cfg.indexed ? size_t(world.corner_indices[corner]) : corner;
  };

  for (size_t j = first; j < last; ++j) {
    const uint32_t t = cells[j].second;
    const uint32_t tri_rel_idx = uint32_t(out.indices.size()) - d.first_index;
    const uint32_t tri_oid = (t < world.tri_world_oid.size()) ? world.tri_world_oid[t] : 0xFFFFFFFFu;
    const bool is_prop_tri =
        track_prop_spans && t < world.instance.size() &&
        ((t < world.group.size() && world.group[t] == uint8_t(world::Surface::kProp)) || tri_oid != 0xFFFFFFFFu);
    if (is_prop_tri) {
      track_prop_span_tri(world, t, tri_rel_idx, tri_oid, raw_prop_spans, cur_prop_qk, have_cur_prop);
    } else {
      have_cur_prop = false;
    }
    const size_t base = size_t(t) * 3;
    size_t corners[3]{};
    float flat_n[3]{};
    bool need_flat_n = false;
    compute_tri_corners_and_flat_n(world, mat, grp, billboard, led_panel, normalize_ccw, vertex_at(base),
                                   vertex_at(base + 1), vertex_at(base + 2), corners, flat_n, need_flat_n);
    const bool reuse = cfg.indexed && cfg.share && !need_flat_n && !is_prop_tri && !(billboard && fade_class);
    for (size_t c : corners) {
      if (reuse) {
        if (auto pit = local_packed.find(uint32_t(c)); pit != local_packed.end()) {
          out.indices.push_back(pit->second);
          continue;
        }
      }
      const WorldVertex v = pack_world_vertex(world, c, t, fade_class, need_flat_n, flat_n, draw_prop_reach);
      if (is_prop_tri) {
        auto& sp = raw_prop_spans.back();
        const float wp[3] = {float(double(v.position[0]) + world.origin_x), v.position[1],
                             float(double(v.position[2]) + world.origin_z)};
        for (int i = 0; i < 3; ++i) sp.bmin[i] = std::min(sp.bmin[i], wp[i]), sp.bmax[i] = std::max(sp.bmax[i], wp[i]);
      }
      for (int i = 0; i < 3; ++i)
        d.box_min[i] = std::min(d.box_min[i], v.position[i]), d.box_max[i] = std::max(d.box_max[i], v.position[i]);
      if (billboard) reach = std::max(reach, std::fabs(v.uv1[0]) + std::fabs(v.uv1[1]));
      if (!cfg.share) {
        out.indices.push_back(uint32_t(out.verts.size()));
        out.verts.push_back(v);
        continue;
      }
      size_t slot = hash_world_vertex(v) & (slots.size() - 1);
      while (slots[slot] != UINT32_MAX && slots[slot] >= first_vertex &&
             std::memcmp(&out.verts[slots[slot]], &v, sizeof(v)) != 0)
        slot = (slot + 1) & (slots.size() - 1);
      if (slots[slot] == UINT32_MAX || slots[slot] < first_vertex) {
        slots[slot] = uint32_t(out.verts.size());
        out.verts.push_back(v);
      }
      if (reuse) local_packed[uint32_t(c)] = slots[slot];
      out.indices.push_back(slots[slot]);
    }
    ++out.triangles;
  }
  if (!raw_prop_spans.empty()) append_filtered_prop_spans(raw_prop_spans, d.prop_spans);
  for (int i = 0; i < 3; ++i) d.box_min[i] -= reach, d.box_max[i] += reach;
  d.index_count = uint32_t(out.indices.size()) - d.first_index;
  populate_draw_material_flags(mat, tint, d);
  const float bdx = d.box_max[0] - d.box_min[0], bdy = d.box_max[1] - d.box_min[1], bdz = d.box_max[2] - d.box_min[2];
  if (mat.anim_flag != 5 && mat.blend == 0 && !mat.far && mat.layers == 0 && bdy >= 200.0f &&
      (bdx < 0.5f || bdz < 0.5f)) {
    out.triangles -= (d.index_count / 3);
    out.indices.resize(d.first_index);
    return;
  }
  d.mat_consts = mat.mat_consts, d.cubemap = mat.cubemap, d.prop_reach = draw_prop_reach;
  if (!d.pvs_lod.valid() && (mat.fade == 1 || mat.fade == 2))
    out.max_prop_reach = std::max(out.max_prop_reach, draw_prop_reach);
  out.draws.push_back(std::move(d));
}

void build_material_chunk(const WorldTriangles& world, const std::vector<uint32_t>& tris, uint32_t mat_idx,
                          const MaterialBuildConfig& cfg, bool skip_billboard, MaterialChunkOut& out) {
  if (tris.empty() || skip_billboard) return;
  const auto& mat = world.materials[mat_idx];
  const bool billboard = (mat.layers == 4);
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
  constexpr float kFadePropCell = 96.0f, kFadeOneCell = 192.0f, kFadeCutoutCell = 96.0f;
  constexpr float kStaticCutoutCell = 160.0f, kBillboardCellNear = 128.0f, kBillboardCellFar = 384.0f;
  const bool is_cutout = !mat.far && !billboard && mat.blend == 1;
  const float cell =
      mat.far ? cfg.far_cell
              : (billboard
                     ? kBillboardCellNear
                     : (is_cutout ? (mat.fade != 0 ? kFadeCutoutCell : kStaticCutoutCell)
                                  : (mat.fade == 3 ? kFadeOneCell : (mat.fade != 0 ? kFadePropCell : cfg.near_cell))));
#else
  constexpr float kFadePropCell = 64.0f, kStaticCutoutCell = 128.0f;
  constexpr float kBillboardCellNear = 96.0f, kBillboardCellFar = 96.0f;
  const bool static_cutout = !mat.far && !billboard && mat.blend == 1;
  const float cell =
      mat.far ? cfg.far_cell
              : (billboard ? kBillboardCellNear
                           : (mat.fade != 0 ? kFadePropCell : (static_cutout ? kStaticCutoutCell : cfg.near_cell)));
#endif
  std::vector<std::pair<int64_t, uint32_t>> cells;
  cells.reserve(tris.size());
  for (uint32_t t : tris) {
    const size_t c0 = cfg.indexed ? size_t(world.corner_indices[size_t(t) * 3]) : size_t(t) * 3;
    const auto& p = world.positions[c0];
    float tri_cell = cell;
    int64_t tier_bit = 0;
    if (billboard && kBillboardCellFar > kBillboardCellNear && (p[0] * p[0] + p[2] * p[2]) > 180.0f * 180.0f) {
      tri_cell = kBillboardCellFar;
      tier_bit = int64_t(1) << 42;
    }
    const int64_t cx = int64_t(std::floor((double(p[0]) + world.origin_x) / double(tri_cell)));
    const int64_t cz = int64_t(std::floor((double(p[2]) + world.origin_z) / double(tri_cell)));
    const uint32_t lid = (t < world.tri_pvs_lod.size()) ? world.tri_pvs_lod[t] : 0u;
    const int64_t lod_bits = int64_t(lid & 0xFFFFFu) << 43;
    cells.emplace_back(lod_bits | tier_bit | ((cx + (int64_t(1) << 20)) << 21) | (cz + (int64_t(1) << 20)), t);
  }
  std::stable_sort(cells.begin(), cells.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  std::array<float, 3> tint{0.3f, 0.3f, 0.3f};
  const uint8_t grp = world.group[tris[0]];
  if (grp < world.colours.size()) tint = world.colours[grp];
  std::vector<uint32_t> slots;
  std::unordered_map<uint32_t, uint32_t> local_packed;
  for (size_t first = 0; first < cells.size();) {
    size_t last = first;
    while (last < cells.size() && cells[last].first == cells[first].first) ++last;
    build_single_cell_draw(world, mat, cfg, grp, tint, cells, first, last, slots, local_packed, out);
    first = last;
  }
}

}  // namespace

WorldGeometry build_textured_world_parallel(const WorldTriangles& world,
                                            std::unordered_map<uint32_t, bool>* cutout_cache,
                                            std::mutex* cutout_cache_mutex) {
  WorldGeometry out;
  out.textured = true;
  out.textures = world.textures;
  append_sky_sphere_draw(out);

  const size_t n = world.material.size();
  std::vector<std::vector<uint32_t>> by_material(world.materials.size());
  for (uint32_t t = 0; t < n; ++t) {
    if (world.material[t] < by_material.size()) by_material[world.material[t]].push_back(t);
  }
  std::vector<uint32_t> order(world.materials.size());
  for (uint32_t i = 0; i < order.size(); ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(),
                   [&world](uint32_t a, uint32_t b) { return world.materials[a].blend < world.materials[b].blend; });

  MaterialBuildConfig cfg{};
#ifdef __ANDROID__
  cfg.near_cell = 384.0f, cfg.far_cell = 2048.0f;
#else
  cfg.near_cell = 256.0f, cfg.far_cell = 1536.0f;
#endif
  if (const char* e = std::getenv("SHIFT_WORLD_CELL")) std::sscanf(e, "%f %f", &cfg.near_cell, &cfg.far_cell);
  cfg.near_cell = std::max(cfg.near_cell, 1.0f), cfg.far_cell = std::max(cfg.far_cell, 1.0f);
  const char* share_env = std::getenv("SHIFT_WORLD_SHARE");
  cfg.share = !(share_env && *share_env == '0');
  cfg.indexed = !world.corner_indices.empty();

  // Compute cutout-alpha flags in parallel before material build so workers read a frozen snapshot.
  std::vector<uint8_t> tex_cutout(world.textures.size(), 0u);
  if (world.textures.size() >= 8u) {
    parallel_for_items(world.textures.size(), [&world, &tex_cutout](size_t i) {
      const auto& wt = world.textures[i];
      if (!wt) return;
      const bool cut = (wt->cutout_alpha >= 0) ? (wt->cutout_alpha != 0)
                                               : world_material_residency::texture_has_cutout_alpha(wt->texture);
      tex_cutout[i] = cut ? 1u : 0u;
    });
  } else {
    for (size_t i = 0; i < world.textures.size(); ++i) {
      const auto& wt = world.textures[i];
      if (!wt) continue;
      const bool cut = (wt->cutout_alpha >= 0) ? (wt->cutout_alpha != 0)
                                               : world_material_residency::texture_has_cutout_alpha(wt->texture);
      tex_cutout[i] = cut ? 1u : 0u;
    }
  }
  std::unordered_map<uint32_t, bool> cutout_snapshot;
  {
    std::unique_lock<std::mutex> lock;
    if (cutout_cache_mutex) lock = std::unique_lock<std::mutex>(*cutout_cache_mutex);
    if (cutout_cache) {
      for (size_t i = 0; i < world.textures.size(); ++i) {
        if (world.textures[i]) (*cutout_cache)[world.textures[i]->record] = (tex_cutout[i] != 0u);
      }
      cutout_snapshot = *cutout_cache;
    } else {
      for (size_t i = 0; i < world.textures.size(); ++i) {
        if (world.textures[i]) cutout_snapshot[world.textures[i]->record] = (tex_cutout[i] != 0u);
      }
    }
  }

  std::vector<uint8_t> skip_billboard(order.size(), 0u);
  for (size_t oi = 0; oi < order.size(); ++oi) {
    const auto& mat = world.materials[order[oi]];
    if (mat.layers != 4) continue;
    if (mat.texture == kNoWorldTexture) {
      skip_billboard[oi] = 1u;
    } else if (auto it = cutout_snapshot.find(mat.texture); it != cutout_snapshot.end() && !it->second) {
      skip_billboard[oi] = 1u;
    }
  }

  std::vector<MaterialChunkOut> chunks(order.size());
  if (n >= 20000u && order.size() >= 2u) {
    parallel_for_items(order.size(), [&world, &by_material, &order, &cfg, &skip_billboard, &chunks](size_t oi) {
      const uint32_t m = order[oi];
      build_material_chunk(world, by_material[m], m, cfg, skip_billboard[oi] != 0u, chunks[oi]);
    });
  } else {
    for (size_t oi = 0; oi < order.size(); ++oi) {
      const uint32_t m = order[oi];
      build_material_chunk(world, by_material[m], m, cfg, skip_billboard[oi] != 0u, chunks[oi]);
    }
  }

  size_t add_verts = 0u, add_indices = 0u, add_draws = 0u;
  for (const auto& ch : chunks) {
    add_verts += ch.verts.size();
    add_indices += ch.indices.size();
    add_draws += ch.draws.size();
  }
  out.textured_vertices.reserve(out.textured_vertices.size() + add_verts);
  out.indices.reserve(out.indices.size() + add_indices);
  out.draws.reserve(out.draws.size() + add_draws);

  float max_prop_reach = Showroom::kPropReach;
  for (auto& ch : chunks) {
    if (ch.draws.empty()) continue;
    const uint32_t v_base = uint32_t(out.textured_vertices.size());
    const uint32_t i_base = uint32_t(out.indices.size());
    out.textured_vertices.insert(out.textured_vertices.end(), ch.verts.begin(), ch.verts.end());
    for (uint32_t idx : ch.indices) out.indices.push_back(idx + v_base);
    for (auto& d : ch.draws) {
      d.first_index += i_base;
      out.draws.push_back(std::move(d));
    }
    out.triangles += ch.triangles;
    max_prop_reach = std::max(max_prop_reach, ch.max_prop_reach);
  }
  out.near_prop_reach = max_prop_reach;
  return out;
}

namespace {
thread_local bool g_monolithic_world_stage_hint = false;
}  // namespace

void set_monolithic_world_stage_hint(bool on) {
  g_monolithic_world_stage_hint = on;
}
bool monolithic_world_stage_hint() {
  return g_monolithic_world_stage_hint;
}

uint64_t hash_world_draw_content(const WorldGeometry::Draw& d, const WorldGeometry& geometry, double origin_x,
                                 double origin_z) {
  uint64_t h = 0x9e3779b97f4a7c15ull;
  for (uint32_t t : {d.texture, d.texture_b, d.splat, d.light_map, d.normal_map, d.ao_map, d.layer_c, d.spec_map})
    h = gpuworld::hash_mix(h, t);
  h = gpuworld::hash_mix(h, uint64_t(d.blend) | uint64_t(d.decal) << 8 | uint64_t(d.cull) << 16);
  for (float f : d.push.params) {
    uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    h = gpuworld::hash_mix(h, bits);
  }
  for (float f : d.push.tint) {
    uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof(bits));
    h = gpuworld::hash_mix(h, bits);
  }
  h = gpuworld::hash_mix(h, uint64_t(d.index_count) << 32 | d.vertex_count);
  h = gpuworld::hash_bytes(h, &geometry.indices[d.first_index], size_t(d.index_count) * sizeof(uint32_t));
  const uint32_t hi = d.vertex_begin + d.vertex_count - 1u;
  for (uint32_t v = d.vertex_begin; v <= hi; ++v) {
    const WorldVertex& wv = geometry.textured_vertices[v];
    h = gpuworld::hash_mix(h, uint64_t(gpuworld::quantize_mm(double(wv.position[0]) + origin_x)));
    h = gpuworld::hash_mix(h, uint64_t(gpuworld::quantize_mm(double(wv.position[1]))));
    h = gpuworld::hash_mix(h, uint64_t(gpuworld::quantize_mm(double(wv.position[2]) + origin_z)));
    h = gpuworld::hash_bytes(h, reinterpret_cast<const unsigned char*>(&wv) + sizeof(wv.position),
                             sizeof(wv) - sizeof(wv.position));
  }
  return h;
}

void copy_staged_world_texels(const Showroom::StagedWorld& st, uint8_t* dst, VkDeviceSize texel_bytes) {
  auto copy_one = [&st, dst](size_t i) {
    if (!st.texel_ranges[i].second) return;
    size_t at = size_t(st.texel_ranges[i].first);
    for (uint32_t l = st.texel_skips[i]; l < st.texel_ranges[i].second; ++l) {
      const auto& data = st.textures[i]->texture.levels[l].data;
      if (!data.empty()) std::memcpy(dst + at, data.data(), data.size());
      at += data.size();
    }
  };
  if (st.textures.size() >= 16u && texel_bytes >= (4u << 20))
    parallel_for_items(st.textures.size(), copy_one);
  else
    for (size_t i = 0; i < st.textures.size(); ++i) copy_one(i);
}

}  // namespace carview
