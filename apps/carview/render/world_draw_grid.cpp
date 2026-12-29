// Spatial 2D XZ acceleration grid over Showroom::world_draws_ for shadow cascades & env views.
#include "render/world_draw_grid.h"
#include "render/world_tree_grid.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>

namespace carview::world_draw_grid {
namespace {

constexpr int kGridN = 64;
constexpr float kGridHalfExtent = 640.0f;
constexpr float kCellSize = (2.0f * kGridHalfExtent) / float(kGridN);
constexpr float kInvCellSize = 1.0f / kCellSize;
constexpr int kMaxCellsPerDraw = 6;

struct FlatGrid2D {
  std::array<uint32_t, size_t(kGridN* kGridN) + 1u> offsets{};
  std::vector<uint32_t> indices;
  std::vector<uint32_t> large_near;
  std::vector<uint32_t> large_mid;
  std::vector<uint32_t> large_uber;
  std::vector<uint32_t> large_all;

  void build(std::span<const WorldGeometry::Draw> draws, bool for_shadow) {
    offsets.fill(0u);
    indices.clear();
    large_near.clear();
    large_mid.clear();
    large_uber.clear();
    large_all.clear();

    struct Entry {
      uint32_t di;
      int x0, x1, z0, z1;
    };
    std::vector<Entry> grid_entries;
    grid_entries.reserve(draws.size() / 2u + 16u);
    std::array<uint32_t, size_t(kGridN * kGridN)> counts{};

    for (uint32_t di = 0; di < uint32_t(draws.size()); ++di) {
      const auto& d = draws[di];
      if (!d.cull || d.index_count == 0u) continue;
      const uint32_t fl = d.flags_u32;
      if (for_shadow) {
        if (d.blend >= 2 || d.decal != 0 || (fl & (2u | 32u | 1024u | 32768u)) != 0u) continue;
      } else {
        if ((fl & 2u) != 0u) continue;
        const bool is_water = (fl & 32768u) != 0u;
        const bool is_mirror_road_decal = (d.blend == 2u) && (((fl & 1048576u) != 0u) || d.decal != 0u);
        if (!is_water && !is_mirror_road_decal && d.blend > 1) continue;
      }
      const float min_x = d.box_min[0], max_x = d.box_max[0];
      const float min_z = d.box_min[2], max_z = d.box_max[2];
      const bool in_bounds = (min_x >= -kGridHalfExtent && max_x <= kGridHalfExtent && min_z >= -kGridHalfExtent &&
                              max_z <= kGridHalfExtent);
      int x0 = int(std::floor((min_x + kGridHalfExtent) * kInvCellSize));
      int x1 = int(std::floor((max_x + kGridHalfExtent) * kInvCellSize));
      int z0 = int(std::floor((min_z + kGridHalfExtent) * kInvCellSize));
      int z1 = int(std::floor((max_z + kGridHalfExtent) * kInvCellSize));
      const bool too_wide = !in_bounds || (x1 - x0 + 1) > kMaxCellsPerDraw || (z1 - z0 + 1) > kMaxCellsPerDraw;
      if (too_wide || d.push.params[2] > 0.5f) {
        if (for_shadow) {
          if (d.push.params[2] > 1.5f)
            large_uber.push_back(di);
          else if (d.push.params[2] > 0.5f)
            large_mid.push_back(di);
          else
            large_near.push_back(di);
        } else {
          large_all.push_back(di);
        }
        continue;
      }
      x0 = std::clamp(x0, 0, kGridN - 1);
      x1 = std::clamp(x1, 0, kGridN - 1);
      z0 = std::clamp(z0, 0, kGridN - 1);
      z1 = std::clamp(z1, 0, kGridN - 1);
      grid_entries.push_back({di, x0, x1, z0, z1});
      for (int z = z0; z <= z1; ++z) {
        const size_t row = size_t(z) * size_t(kGridN);
        for (int x = x0; x <= x1; ++x) ++counts[row + size_t(x)];
      }
    }

    uint32_t total = 0u;
    for (size_t c = 0u; c < counts.size(); ++c) {
      offsets[c] = total;
      total += counts[c];
    }
    offsets[counts.size()] = total;
    indices.resize(total);
    std::array<uint32_t, size_t(kGridN * kGridN)> cursor{};
    for (const auto& e : grid_entries) {
      for (int z = e.z0; z <= e.z1; ++z) {
        const size_t row = size_t(z) * size_t(kGridN);
        for (int x = e.x0; x <= e.x1; ++x) {
          const size_t cell = row + size_t(x);
          indices[offsets[cell] + cursor[cell]++] = e.di;
        }
      }
    }
  }
};

struct HostDrawGrid {
  uint64_t shadow_world_gen = UINT64_MAX;
  size_t shadow_draw_count = 0u;
  FlatGrid2D shadow;
  uint64_t env_world_gen = UINT64_MAX;
  size_t env_draw_count = 0u;
  FlatGrid2D env;
  std::vector<uint32_t> seen_gen;
  uint32_t query_stamp = 0u;
  uint64_t tree_world_gen = UINT64_MAX;
  size_t tree_count = 0u;
  world_tree_grid::FlatTreeGrid2D trees;
};

std::mutex g_grid_mutex;
std::unordered_map<const void*, HostDrawGrid> g_grids;

HostDrawGrid& ensure_shadow_grid(const void* key, uint64_t world_gen, std::span<const WorldGeometry::Draw> draws) {
  auto& g = g_grids[key];
  if (g.shadow_world_gen != world_gen || g.shadow_draw_count != draws.size()) {
    g.shadow_world_gen = world_gen;
    g.shadow_draw_count = draws.size();
    g.shadow.build(draws, true);
    if (g.seen_gen.size() < draws.size()) g.seen_gen.assign(draws.size(), 0u);
    g.query_stamp = 0u;
  }
  return g;
}

HostDrawGrid& ensure_env_grid(const void* key, uint64_t world_gen, std::span<const WorldGeometry::Draw> draws) {
  auto& g = g_grids[key];
  if (g.env_world_gen != world_gen || g.env_draw_count != draws.size()) {
    g.env_world_gen = world_gen;
    g.env_draw_count = draws.size();
    g.env.build(draws, false);
    if (g.seen_gen.size() < draws.size()) g.seen_gen.assign(draws.size(), 0u);
    g.query_stamp = 0u;
  }
  return g;
}

uint32_t next_stamp(HostDrawGrid& g, size_t draw_count) {
  if (g.seen_gen.size() < draw_count) g.seen_gen.assign(draw_count, 0u);
  if (++g.query_stamp == 0u) {
    std::fill(g.seen_gen.begin(), g.seen_gen.end(), 0u);
    g.query_stamp = 1u;
  }
  return g.query_stamp;
}

bool compute_ortho_xz_bounds(const float m[16], float& out_min_x, float& out_max_x, float& out_min_z,
                             float& out_max_z) {
  // Invert 3x3 upper-left linear block of column-major affine ortho matrix `m`.
  const float a00 = m[0], a01 = m[4], a02 = m[8];
  const float a10 = m[1], a11 = m[5], a12 = m[9];
  const float a20 = m[2], a21 = m[6], a22 = m[10];
  const float c00 = a11 * a22 - a12 * a21;
  const float c01 = -(a10 * a22 - a12 * a20);
  const float c02 = a10 * a21 - a11 * a20;
  const float det = a00 * c00 + a01 * c01 + a02 * c02;
  if (!std::isfinite(det) || std::fabs(det) < 1e-12f) return false;
  const float inv_det = 1.0f / det;
  const float i00 = c00 * inv_det;
  const float i01 = -(a01 * a22 - a02 * a21) * inv_det;
  const float i02 = (a01 * a12 - a02 * a11) * inv_det;
  const float i20 = c02 * inv_det;
  const float i21 = -(a00 * a21 - a01 * a20) * inv_det;
  const float i22 = (a00 * a11 - a01 * a10) * inv_det;
  // Center in scenery space corresponds to clip = (0, 0, 0.5) => rhs = (-m12, -m13, 0.5 - m14).
  const float rx = -m[12], ry = -m[13], rz = 0.5f - m[14];
  const float cx = i00 * rx + i01 * ry + i02 * rz;
  const float cz = i20 * rx + i21 * ry + i22 * rz;
  const float hx = std::fabs(i00) + std::fabs(i01) + 0.5f * std::fabs(i02);
  const float hz = std::fabs(i20) + std::fabs(i21) + 0.5f * std::fabs(i22);
  if (!std::isfinite(cx) || !std::isfinite(cz) || !std::isfinite(hx) || !std::isfinite(hz)) return false;
  out_min_x = cx - hx;
  out_max_x = cx + hx;
  out_min_z = cz - hz;
  out_max_z = cz + hz;
  return true;
}

void emit_grid_rect(const FlatGrid2D& grid, float min_x, float max_x, float min_z, float max_z, uint32_t stamp,
                    std::vector<uint32_t>& seen_gen, std::vector<uint32_t>& out) {
  const int x0 = std::clamp(int(std::floor((min_x + kGridHalfExtent) * kInvCellSize)), 0, kGridN - 1);
  const int x1 = std::clamp(int(std::floor((max_x + kGridHalfExtent) * kInvCellSize)), 0, kGridN - 1);
  const int z0 = std::clamp(int(std::floor((min_z + kGridHalfExtent) * kInvCellSize)), 0, kGridN - 1);
  const int z1 = std::clamp(int(std::floor((max_z + kGridHalfExtent) * kInvCellSize)), 0, kGridN - 1);
  if (max_x < -kGridHalfExtent || min_x > kGridHalfExtent || max_z < -kGridHalfExtent || min_z > kGridHalfExtent) {
    return;
  }
  for (int z = z0; z <= z1; ++z) {
    const size_t row = size_t(z) * size_t(kGridN);
    for (int x = x0; x <= x1; ++x) {
      const size_t cell = row + size_t(x);
      const uint32_t b = grid.offsets[cell];
      const uint32_t e = grid.offsets[cell + 1u];
      for (uint32_t k = b; k < e; ++k) {
        const uint32_t di = grid.indices[k];
        if (seen_gen[di] != stamp) {
          seen_gen[di] = stamp;
          out.push_back(di);
        }
      }
    }
  }
}

}  // namespace

void query_shadow_cascade(const void* showroom_key, uint64_t world_generation,
                          std::span<const WorldGeometry::Draw> draws, const float clip[16], bool allow_middist,
                          bool allow_uberlod, std::vector<uint32_t>& out_indices) {
  out_indices.clear();
  if (draws.empty()) return;
  std::lock_guard<std::mutex> lk(g_grid_mutex);
  HostDrawGrid& g = ensure_shadow_grid(showroom_key, world_generation, draws);
  const uint32_t stamp = next_stamp(g, draws.size());

  float min_x = -kGridHalfExtent, max_x = kGridHalfExtent;
  float min_z = -kGridHalfExtent, max_z = kGridHalfExtent;
  if (compute_ortho_xz_bounds(clip, min_x, max_x, min_z, max_z)) {
    emit_grid_rect(g.shadow, min_x, max_x, min_z, max_z, stamp, g.seen_gen, out_indices);
  } else {
    emit_grid_rect(g.shadow, -kGridHalfExtent, kGridHalfExtent, -kGridHalfExtent, kGridHalfExtent, stamp, g.seen_gen,
                   out_indices);
  }
  auto append_vec = [&](const std::vector<uint32_t>& v) {
    for (uint32_t di : v) {
      if (g.seen_gen[di] != stamp) {
        g.seen_gen[di] = stamp;
        out_indices.push_back(di);
      }
    }
  };
  append_vec(g.shadow.large_near);
  if (allow_middist) append_vec(g.shadow.large_mid);
  if (allow_uberlod) append_vec(g.shadow.large_uber);
}

void query_env_radius(const void* showroom_key, uint64_t world_generation, std::span<const WorldGeometry::Draw> draws,
                      const std::array<float, 3>& eye_sc, float max_dist, std::vector<uint32_t>& out_indices) {
  out_indices.clear();
  if (draws.empty()) return;
  std::lock_guard<std::mutex> lk(g_grid_mutex);
  HostDrawGrid& g = ensure_env_grid(showroom_key, world_generation, draws);
  const uint32_t stamp = next_stamp(g, draws.size());
  emit_grid_rect(g.env, eye_sc[0] - max_dist, eye_sc[0] + max_dist, eye_sc[2] - max_dist, eye_sc[2] + max_dist, stamp,
                 g.seen_gen, out_indices);
  for (uint32_t di : g.env.large_all) {
    if (g.seen_gen[di] != stamp) {
      g.seen_gen[di] = stamp;
      out_indices.push_back(di);
    }
  }
}

void query_tree_radius(const void* showroom_key, uint64_t world_generation,
                       std::span<const Showroom::StagedWorld::TreeRaw> trees, const std::array<float, 3>& eye_sc,
                       float max_dist, std::vector<uint32_t>& out_indices) {
  out_indices.clear();
  if (trees.empty()) return;
  std::lock_guard<std::mutex> lk(g_grid_mutex);
  auto& g = g_grids[showroom_key];
  if (g.tree_world_gen != world_generation || g.tree_count != trees.size()) {
    g.tree_world_gen = world_generation;
    g.tree_count = trees.size();
    g.trees.build(trees);
  }
  g.trees.query_radius(eye_sc[0], eye_sc[2], max_dist, out_indices);
}

void erase(const void* showroom_key) {
  std::lock_guard<std::mutex> lk(g_grid_mutex);
  g_grids.erase(showroom_key);
}

}  // namespace carview::world_draw_grid
