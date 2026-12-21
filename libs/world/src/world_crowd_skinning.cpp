// Parallel multi-LOD AVX2/NEON spectator skeletal skinning with compact per-LOD SoA caches.
#include "world_crowd_skinning.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "crowd_anim_decoder.h"
#include "fh1data/cpu_features.h"
#include "fh1data/worker_pool.h"

#if defined(SHIFT_HAVE_X64_ASM) || defined(SHIFT_HAVE_ARM64_ASM)
namespace {
struct CrowdSkinParams {
  const float* bp_x;
  const float* bp_y;
  const float* bp_z;
  const float* nx;
  const float* ny;
  const float* nz;
  const float* u_clamp;
  const float* v_clamp;
  const float* h_base;
  const float* w0;
  const float* w1;
  const uint32_t* b0;
  const uint32_t* b1;
  const float* bone_soa;
  world::SpectatorVertex* out_verts;
  uint32_t count;
  float scale;
  float diff_u;
  float diff_v;
  float inv_grid;
  float lm_u;
  float lm_off_v;
  float dark_r;
  float dark_g;
  float dark_b;
  float dlt_r;
  float dlt_g;
  float dlt_b;
};
}  // namespace

extern "C" {
#if defined(SHIFT_HAVE_X64_ASM)
void shift_skin_spectator_verts_avx2(const CrowdSkinParams* params);
#elif defined(SHIFT_HAVE_ARM64_ASM)
void shift_skin_spectator_verts_neon(const CrowdSkinParams* params);
#endif
}
#endif

namespace world {
namespace {

struct CompactLodKey {
  const SpectatorMeshLod* mesh = nullptr;
  const uint16_t* inds_ptr = nullptr;
  size_t inds_size = 0;
  size_t bone_count = 0;
  bool operator==(const CompactLodKey& o) const {
    return mesh == o.mesh && inds_ptr == o.inds_ptr && inds_size == o.inds_size && bone_count == o.bone_count;
  }
};

struct CompactLodKeyHash {
  size_t operator()(const CompactLodKey& k) const {
    size_t h = std::hash<const void*>{}(k.mesh);
    h ^= std::hash<const void*>{}(k.inds_ptr) + 0x9e3779b9u + (h << 6) + (h >> 2);
    h ^= std::hash<size_t>{}(k.inds_size) + 0x9e3779b9u + (h << 6) + (h >> 2);
    h ^= std::hash<size_t>{}(k.bone_count) + 0x9e3779b9u + (h << 6) + (h >> 2);
    return h;
  }
};

struct CompactLodSoa {
  SpectatorSkinSoa soa;
  std::vector<uint16_t> remap_indices;
  uint32_t compact_verts = 0;
};

std::mutex g_compact_soa_mu;
std::unordered_map<CompactLodKey, std::shared_ptr<const CompactLodSoa>, CompactLodKeyHash> g_compact_soa_cache;

uint8_t clamp_u8(float v) {
  return uint8_t(std::clamp(int(std::lround(v)), 0, 255));
}

void resolve_2bone_weights(const SpectatorMeshLod::Vertex& v, size_t bone_count, uint32_t& ib0, uint32_t& ib1,
                           float& aw0, float& aw1) {
  ib0 = uint32_t(bone_count);
  ib1 = uint32_t(bone_count);
  aw0 = 1.0f;
  aw1 = 0.0f;
  if (v.bone0 >= bone_count) return;
  const float fw0 = float(v.weight0);
  const float fw1 = (v.bone1 < bone_count) ? float(v.weight1) : 0.0f;
  const float wsum = fw0 + fw1;
  if (wsum <= 1e-3f) return;
  const float inv_w = 1.0f / wsum;
  const float a0 = fw0 * inv_w;
  const float a1 = fw1 * inv_w;
  ib0 = uint32_t(v.bone0);
  if (a1 > 0.004f) {
    ib1 = uint32_t(v.bone1);
    aw0 = a0;
    aw1 = a1;
  } else {
    ib1 = uint32_t(v.bone0);
  }
}

std::shared_ptr<const CompactLodSoa> get_compact_lod_soa(const SpectatorMeshLod& mesh,
                                                         const std::vector<uint16_t>& inds, size_t bone_count,
                                                         float uv_pad) {
  const CompactLodKey key{&mesh, inds.data(), inds.size(), bone_count};
  {
    std::lock_guard<std::mutex> lock(g_compact_soa_mu);
    if (const auto it = g_compact_soa_cache.find(key); it != g_compact_soa_cache.end()) return it->second;
  }

  auto built = std::make_shared<CompactLodSoa>();
  const auto& verts = mesh.vertices;
  std::vector<int32_t> orig_to_compact(verts.size(), -1);
  std::vector<uint16_t> unique_orig;
  unique_orig.reserve(std::min(verts.size(), inds.size()));
  built->remap_indices.resize(inds.size());

  for (size_t i = 0; i < inds.size(); ++i) {
    const uint16_t oi = inds[i];
    if (oi >= verts.size()) {
      built->remap_indices[i] = 0u;
      continue;
    }
    int32_t ci = orig_to_compact[oi];
    if (ci < 0) {
      ci = int32_t(unique_orig.size());
      orig_to_compact[oi] = ci;
      unique_orig.push_back(oi);
    }
    built->remap_indices[i] = uint16_t(ci);
  }

  const size_t nv = unique_orig.size();
  built->compact_verts = uint32_t(nv);
  SpectatorSkinSoa& soa = built->soa;
#if defined(SHIFT_HAVE_ARM64_ASM)
  soa.arm64_aos.assign(nv * 12u, 0.0f);
#else
  const size_t cap8 = (nv + 7u) & ~size_t(7u);
  soa.bp_x.assign(cap8, 0.0f);
  soa.bp_y.assign(cap8, 0.0f);
  soa.bp_z.assign(cap8, 0.0f);
  soa.nx.assign(cap8, 0.0f);
  soa.ny.assign(cap8, 1.0f);
  soa.nz.assign(cap8, 0.0f);
  soa.u_clamp.assign(cap8, 0.0f);
  soa.v_clamp.assign(cap8, 0.0f);
  soa.h_base.assign(cap8, 0.5f);
  soa.w0.assign(cap8, 1.0f);
  soa.w1.assign(cap8, 0.0f);
  soa.b0.assign(cap8, uint32_t(bone_count));
  soa.b1.assign(cap8, uint32_t(bone_count));
#endif
  for (size_t ci = 0; ci < nv; ++ci) {
    const auto& v = verts[unique_orig[ci]];
    const float by = v.pos[1] - mesh.min_y;
    uint32_t ib0 = 0u, ib1 = 0u;
    float aw0 = 1.0f, aw1 = 0.0f;
    resolve_2bone_weights(v, bone_count, ib0, ib1, aw0, aw1);
    const float uc = std::clamp(v.uv[0], uv_pad, 1.0f - uv_pad);
    const float vc = std::clamp(v.uv[1], uv_pad, 1.0f - uv_pad);
#if defined(SHIFT_HAVE_ARM64_ASM)
    float* dst = &soa.arm64_aos[ci * 12u];
    dst[0] = v.pos[0], dst[1] = by, dst[2] = v.pos[2], dst[3] = 1.0f - by / 1.82f;
    dst[4] = v.normal[0], dst[5] = v.normal[1], dst[6] = v.normal[2];
    dst[7] = uc, dst[8] = vc, dst[9] = aw0, dst[10] = aw1;
    const uint32_t packed = ib0 | (ib1 << 16);
    std::memcpy(&dst[11], &packed, 4u);
#else
    soa.bp_x[ci] = v.pos[0], soa.bp_y[ci] = by, soa.bp_z[ci] = v.pos[2];
    soa.nx[ci] = v.normal[0], soa.ny[ci] = v.normal[1], soa.nz[ci] = v.normal[2];
    soa.u_clamp[ci] = uc, soa.v_clamp[ci] = vc, soa.h_base[ci] = 1.0f - by / 1.82f;
    soa.b0[ci] = ib0, soa.b1[ci] = ib1, soa.w0[ci] = aw0, soa.w1[ci] = aw1;
#endif
  }
  soa.built_count = uint32_t(nv);

  std::lock_guard<std::mutex> lock(g_compact_soa_mu);
  if (g_compact_soa_cache.size() > 512u) g_compact_soa_cache.clear();
  return g_compact_soa_cache.emplace(key, built).first->second;
}

void blend_4bone_vertex(const SpectatorMeshLod::Vertex& v, const SpectatorSkinBone* bones, size_t max_rig_bones,
                        float bpx, float bpy, float bpz, float posed_p[3], float posed_n[3]) {
  const uint8_t b_idx[4] = {v.bone0, v.bone1, v.bone2, v.bone3};
  const float b_w[4] = {
      (v.bone0 < max_rig_bones) ? float(v.weight0) : 0.0f,
      (v.bone1 < max_rig_bones) ? float(v.weight1) : 0.0f,
      (v.bone2 < max_rig_bones) ? float(v.weight2) : 0.0f,
      (v.bone3 < max_rig_bones) ? float(v.weight3) : 0.0f,
  };
  const float wsum = b_w[0] + b_w[1] + b_w[2] + b_w[3];
  if (wsum <= 1e-3f) return;
  const float inv_w = 1.0f / wsum;
  float acc_p[3] = {0.0f, 0.0f, 0.0f};
  float acc_n[3] = {0.0f, 0.0f, 0.0f};
  float a_sum = 0.0f;
  int blended = 0;
  for (int bi = 0; bi < 4; ++bi) {
    const float a = b_w[bi] * inv_w;
    if (a <= 0.004f) continue;
    const auto& bm = bones[b_idx[bi]];
    for (int k = 0; k < 3; ++k) {
      acc_p[k] += (bm.r[k][0] * bpx + bm.r[k][1] * bpy + bm.r[k][2] * bpz + bm.t[k]) * a;
      acc_n[k] += (bm.r[k][0] * v.normal[0] + bm.r[k][1] * v.normal[1] + bm.r[k][2] * v.normal[2]) * a;
    }
    a_sum += a;
    ++blended;
  }
  if (blended <= 0) return;
  const float renorm = (a_sum > 1e-4f && a_sum < 0.9999f) ? (1.0f / a_sum) : 1.0f;
  for (int k = 0; k < 3; ++k) posed_p[k] = acc_p[k] * renorm;
  const float nl = std::sqrt(acc_n[0] * acc_n[0] + acc_n[1] * acc_n[1] + acc_n[2] * acc_n[2]);
  const float inv_nl = (nl > 1e-6f) ? (1.0f / nl) : 0.0f;
  for (int k = 0; k < 3; ++k) posed_n[k] = (inv_nl > 0.0f) ? (acc_n[k] * inv_nl) : acc_n[k];
}

void skin_scalar_task(const SkinnedSpectatorTask& task, const SpectatorSkinBone* bones, float inv_grid, float uv_pad,
                      const std::array<float, 3>& tint_dark, const std::array<float, 3>& tint_light,
                      std::vector<SpectatorVertex>& posed, std::vector<uint32_t>& stamp, uint32_t& gen,
                      SpectatorVertex* dst_out) {
  const auto& mesh = *task.mesh;
  const auto& verts = mesh.vertices;
  const auto& inds = *task.indices;
  if (posed.size() < verts.size()) {
    posed.resize(verts.size());
    stamp.resize(verts.size(), 0u);
  }
  if (++gen == 0u) {
    std::fill(stamp.begin(), stamp.end(), 0u);
    gen = 1u;
  }
  const uint32_t cur_gen = gen;
  const float lm_u = task.lm_off[0] + 0.5f * inv_grid;

  for (size_t ii = 0; ii < inds.size(); ++ii) {
    const uint16_t idx = inds[ii];
    if (stamp[idx] != cur_gen) {
      stamp[idx] = cur_gen;
      const auto& v = verts[idx];
      const float bpx = v.pos[0];
      const float bpy = v.pos[1] - mesh.min_y;
      const float bpz = v.pos[2];
      float posed_p[3] = {bpx, bpy, bpz};
      float posed_n[3] = {v.normal[0], v.normal[1], v.normal[2]};
      if (task.has_rig) blend_4bone_vertex(v, bones, task.max_rig_bones, bpx, bpy, bpz, posed_p, posed_n);

      const float lx = posed_p[0] * task.scale;
      const float ly = posed_p[1] * task.scale;
      const float lz = posed_p[2] * task.scale;
      const float wx = task.px + lx * task.cyaw + lz * task.syaw;
      const float wy = task.py + ly;
      const float wz = task.pz - lx * task.syaw + lz * task.cyaw;
      const float nx = posed_n[0] * task.cyaw + posed_n[2] * task.syaw;
      const float ny = posed_n[1];
      const float nz = -posed_n[0] * task.syaw + posed_n[2] * task.cyaw;
      const float u = task.diff_off[0] + std::clamp(v.uv[0], uv_pad, 1.0f - uv_pad) * inv_grid;
      const float tv = task.diff_off[1] + std::clamp(v.uv[1], uv_pad, 1.0f - uv_pad) * inv_grid;
      const float h_norm = std::clamp(1.0f - bpy / 1.82f - posed_n[1] * 0.14f, 0.04f, 0.96f);
      const float lm_v = task.lm_off[1] + h_norm * inv_grid;
      const float up_f = std::clamp(0.5f + 0.5f * ny, 0.0f, 1.0f);
      const float dn_f = 1.0f - up_f;
      const std::array<uint8_t, 4> col{
          clamp_u8(tint_dark[0] * dn_f + tint_light[0] * up_f),
          clamp_u8(tint_dark[1] * dn_f + tint_light[1] * up_f),
          clamp_u8(tint_dark[2] * dn_f + tint_light[2] * up_f),
          255u,
      };
      posed[idx] = {{wx, wy, wz}, {nx, ny, nz}, {u, tv}, col, {lm_u, lm_v}};
    }
    dst_out[ii] = posed[idx];
  }
}

#if defined(SHIFT_HAVE_X64_ASM) || defined(SHIFT_HAVE_ARM64_ASM)
bool skin_compact_simd(const SkinnedSpectatorTask& task, const SpectatorSkinBone* skin_bones, float inv_grid,
                       float uv_pad, const std::array<float, 3>& tint_dark, const std::array<float, 3>& tint_light,
                       std::vector<SpectatorVertex>& posed, SpectatorVertex* dst_v) {
  const auto compact = get_compact_lod_soa(*task.mesh, *task.indices, task.max_rig_bones, uv_pad);
  if (!compact || compact->compact_verts == 0u) return false;
  if (posed.size() < compact->compact_verts) posed.resize(compact->compact_verts);
  const float lm_u = task.lm_off[0] + 0.5f * inv_grid;

  CrowdSkinParams sp{};
  sp.out_verts = posed.data();
  sp.count = compact->compact_verts;
  sp.scale = task.scale;
  sp.diff_u = task.diff_off[0];
  sp.diff_v = task.diff_off[1];
  sp.inv_grid = inv_grid;
  sp.lm_u = lm_u;
  sp.lm_off_v = task.lm_off[1];
  sp.dark_r = tint_dark[0];
  sp.dark_g = tint_dark[1];
  sp.dark_b = tint_dark[2];
  sp.dlt_r = tint_light[0] - tint_dark[0];
  sp.dlt_g = tint_light[1] - tint_dark[1];
  sp.dlt_b = tint_light[2] - tint_dark[2];

#if defined(SHIFT_HAVE_ARM64_ASM)
  alignas(64) float bone_aos[24][16]{};
  for (size_t b = 0; b < task.max_rig_bones; ++b) {
    const auto& m = skin_bones[b].r;
    const auto& t = skin_bones[b].t;
    float* d = bone_aos[b];
    d[0] = m[0][0] * task.cyaw + m[2][0] * task.syaw;
    d[1] = m[1][0];
    d[2] = -m[0][0] * task.syaw + m[2][0] * task.cyaw;
    d[4] = m[0][1] * task.cyaw + m[2][1] * task.syaw;
    d[5] = m[1][1];
    d[6] = -m[0][1] * task.syaw + m[2][1] * task.cyaw;
    d[8] = m[0][2] * task.cyaw + m[2][2] * task.syaw;
    d[9] = m[1][2];
    d[10] = -m[0][2] * task.syaw + m[2][2] * task.cyaw;
    d[12] = task.px + (t[0] * task.cyaw + t[2] * task.syaw) * task.scale;
    d[13] = task.py + t[1] * task.scale;
    d[14] = task.pz + (-t[0] * task.syaw + t[2] * task.cyaw) * task.scale;
  }
  bone_aos[task.max_rig_bones][0] = task.cyaw;
  bone_aos[task.max_rig_bones][2] = -task.syaw;
  bone_aos[task.max_rig_bones][5] = 1.0f;
  bone_aos[task.max_rig_bones][8] = task.syaw;
  bone_aos[task.max_rig_bones][10] = task.cyaw;
  bone_aos[task.max_rig_bones][12] = task.px;
  bone_aos[task.max_rig_bones][13] = task.py;
  bone_aos[task.max_rig_bones][14] = task.pz;
  sp.bp_x = compact->soa.arm64_aos.data();
  sp.bone_soa = &bone_aos[0][0];
  shift_skin_spectator_verts_neon(&sp);
#else
  alignas(32) float bone_soa[12][24]{};
  for (size_t b = 0; b < task.max_rig_bones; ++b) {
    const auto& m = skin_bones[b].r;
    const auto& t = skin_bones[b].t;
    bone_soa[0][b] = m[0][0] * task.cyaw + m[2][0] * task.syaw;
    bone_soa[1][b] = m[0][1] * task.cyaw + m[2][1] * task.syaw;
    bone_soa[2][b] = m[0][2] * task.cyaw + m[2][2] * task.syaw;
    bone_soa[3][b] = m[1][0];
    bone_soa[4][b] = m[1][1];
    bone_soa[5][b] = m[1][2];
    bone_soa[6][b] = -m[0][0] * task.syaw + m[2][0] * task.cyaw;
    bone_soa[7][b] = -m[0][1] * task.syaw + m[2][1] * task.cyaw;
    bone_soa[8][b] = -m[0][2] * task.syaw + m[2][2] * task.cyaw;
    bone_soa[9][b] = task.px + (t[0] * task.cyaw + t[2] * task.syaw) * task.scale;
    bone_soa[10][b] = task.py + t[1] * task.scale;
    bone_soa[11][b] = task.pz + (-t[0] * task.syaw + t[2] * task.cyaw) * task.scale;
  }
  bone_soa[0][task.max_rig_bones] = task.cyaw;
  bone_soa[2][task.max_rig_bones] = task.syaw;
  bone_soa[4][task.max_rig_bones] = 1.0f;
  bone_soa[6][task.max_rig_bones] = -task.syaw;
  bone_soa[8][task.max_rig_bones] = task.cyaw;
  bone_soa[9][task.max_rig_bones] = task.px;
  bone_soa[10][task.max_rig_bones] = task.py;
  bone_soa[11][task.max_rig_bones] = task.pz;
  sp.bp_x = compact->soa.bp_x.data();
  sp.bp_y = compact->soa.bp_y.data();
  sp.bp_z = compact->soa.bp_z.data();
  sp.nx = compact->soa.nx.data();
  sp.ny = compact->soa.ny.data();
  sp.nz = compact->soa.nz.data();
  sp.u_clamp = compact->soa.u_clamp.data();
  sp.v_clamp = compact->soa.v_clamp.data();
  sp.h_base = compact->soa.h_base.data();
  sp.w0 = compact->soa.w0.data();
  sp.w1 = compact->soa.w1.data();
  sp.b0 = compact->soa.b0.data();
  sp.b1 = compact->soa.b1.data();
  sp.bone_soa = &bone_soa[0][0];
  shift_skin_spectator_verts_avx2(&sp);
#endif
  const auto& remapped = compact->remap_indices;
  const SpectatorVertex* src_v = posed.data();
  for (size_t ii = 0; ii < remapped.size(); ++ii) dst_v[ii] = src_v[remapped[ii]];
  return true;
}
#endif

void skin_one_task(const SkinnedSpectatorTask& task, float inv_grid, float uv_pad,
                   const std::array<float, 3>& tint_dark, const std::array<float, 3>& tint_light,
                   std::vector<SpectatorVertex>& posed, std::vector<uint32_t>& stamp, uint32_t& gen,
                   SpectatorVertex* out_verts) {
  std::array<SpectatorSkinBone, SpectatorMeshLod::kMaxBones> skin_bones{};
  for (size_t b = 0; b < task.max_rig_bones; ++b) {
    skin_bones[b].r[0][0] = 1.0f;
    skin_bones[b].r[1][1] = 1.0f;
    skin_bones[b].r[2][2] = 1.0f;
  }
  if (task.has_rig && task.track && task.track->valid() && task.track->num_bones == task.max_rig_bones) {
    evaluate_spectator_clip_fk(*task.track, task.anim_time_sec, task.mesh->min_y, skin_bones.data(),
                               task.max_rig_bones);
  }
  SpectatorVertex* dst_v = out_verts + task.out_offset;
#if defined(SHIFT_HAVE_X64_ASM) || defined(SHIFT_HAVE_ARM64_ASM)
  if (fh1::use_asm_kernels() && task.has_rig && !task.mesh->has_4bone_weights && !task.indices->empty() &&
      task.max_rig_bones < 24u &&
      skin_compact_simd(task, skin_bones.data(), inv_grid, uv_pad, tint_dark, tint_light, posed, dst_v)) {
    return;
  }
#endif
  skin_scalar_task(task, skin_bones.data(), inv_grid, uv_pad, tint_dark, tint_light, posed, stamp, gen, dst_v);
}

}  // namespace

void skin_spectator_batch_parallel(const std::vector<SkinnedSpectatorTask>& tasks, float inv_grid, float uv_pad,
                                   const std::array<float, 3>& tint_dark, const std::array<float, 3>& tint_light,
                                   SpectatorVertex* out_verts) {
  if (tasks.empty() || !out_verts) return;
  constexpr size_t kChunk = 8u;
  const size_t num_chunks = (tasks.size() + kChunk - 1u) / kChunk;
  auto run_chunk = [&](size_t ci) {
    thread_local std::vector<SpectatorVertex> tl_posed;
    thread_local std::vector<uint32_t> tl_stamp;
    thread_local uint32_t tl_gen = 1u;
    const size_t start = ci * kChunk;
    const size_t end = std::min(start + kChunk, tasks.size());
    for (size_t ti = start; ti < end; ++ti) {
      skin_one_task(tasks[ti], inv_grid, uv_pad, tint_dark, tint_light, tl_posed, tl_stamp, tl_gen, out_verts);
    }
  };
  if (num_chunks <= 1u) {
    run_chunk(0u);
  } else {
    fh1::parallel_for(num_chunks, run_chunk);
  }
}

}  // namespace world
