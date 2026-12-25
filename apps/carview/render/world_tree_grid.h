// Pure-C++ 2D XZ spatial acceleration grid for GPU-instanced tree shadow queries.
// Cuts 50,000-tree full scans on every ShadowTreeCache recenter down to ~1,500-3,500 local trees
// while keeping overflow trees beyond +/-kHalfExtent exact (zero silent clipping).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace carview::world_tree_grid {

struct TreePos2D {
  float x = 0.0f;
  float z = 0.0f;
};

class FlatTreeGrid2D {
 public:
  static constexpr int kGridN = 64;
  static constexpr float kHalfExtent = 1024.0f;
  static constexpr float kInvCellSize = float(kGridN) / (2.0f * kHalfExtent);

  template <typename TreeT>
  void build(std::span<const TreeT> trees) {
    offsets_.fill(0u);
    indices_.clear();
    overflow_.clear();
    if (trees.empty()) return;

    std::array<uint32_t, size_t(kGridN * kGridN)> counts{};
    std::vector<int32_t> cell_of(trees.size(), -1);
    for (uint32_t i = 0u; i < uint32_t(trees.size()); ++i) {
      const float x = trees[i].base[0];
      const float z = trees[i].base[2];
      if (!std::isfinite(x) || !std::isfinite(z) || x < -kHalfExtent || x >= kHalfExtent || z < -kHalfExtent ||
          z >= kHalfExtent) {
        overflow_.push_back(i);
        continue;
      }
      const int cx = std::clamp(int(std::floor((x + kHalfExtent) * kInvCellSize)), 0, kGridN - 1);
      const int cz = std::clamp(int(std::floor((z + kHalfExtent) * kInvCellSize)), 0, kGridN - 1);
      const int32_t cell = cz * kGridN + cx;
      cell_of[i] = cell;
      ++counts[size_t(cell)];
    }

    uint32_t total = 0u;
    for (size_t c = 0u; c < counts.size(); ++c) {
      offsets_[c] = total;
      total += counts[c];
    }
    offsets_[counts.size()] = total;
    indices_.resize(total);
    std::array<uint32_t, size_t(kGridN * kGridN)> cursor{};
    for (uint32_t i = 0u; i < uint32_t(trees.size()); ++i) {
      const int32_t cell = cell_of[i];
      if (cell < 0) continue;
      const size_t uc = size_t(cell);
      indices_[offsets_[uc] + cursor[uc]++] = i;
    }
  }

  void query_radius(float eye_x, float eye_z, float radius, std::vector<uint32_t>& out) const {
    out.clear();
    const float min_x = eye_x - radius;
    const float max_x = eye_x + radius;
    const float min_z = eye_z - radius;
    const float max_z = eye_z + radius;
    if (max_x >= -kHalfExtent && min_x <= kHalfExtent && max_z >= -kHalfExtent && min_z <= kHalfExtent) {
      const int x0 = std::clamp(int(std::floor((min_x + kHalfExtent) * kInvCellSize)), 0, kGridN - 1);
      const int x1 = std::clamp(int(std::floor((max_x + kHalfExtent) * kInvCellSize)), 0, kGridN - 1);
      const int z0 = std::clamp(int(std::floor((min_z + kHalfExtent) * kInvCellSize)), 0, kGridN - 1);
      const int z1 = std::clamp(int(std::floor((max_z + kHalfExtent) * kInvCellSize)), 0, kGridN - 1);
      for (int z = z0; z <= z1; ++z) {
        const size_t row = size_t(z) * size_t(kGridN);
        for (int x = x0; x <= x1; ++x) {
          const size_t cell = row + size_t(x);
          const uint32_t b = offsets_[cell];
          const uint32_t e = offsets_[cell + 1u];
          if (e > b) out.insert(out.end(), indices_.begin() + ptrdiff_t(b), indices_.begin() + ptrdiff_t(e));
        }
      }
    }
    if (!overflow_.empty() &&
        (min_x < -kHalfExtent || max_x > kHalfExtent || min_z < -kHalfExtent || max_z > kHalfExtent)) {
      out.insert(out.end(), overflow_.begin(), overflow_.end());
    }
  }

  size_t overflow_count() const { return overflow_.size(); }

 private:
  std::array<uint32_t, size_t(kGridN* kGridN) + 1u> offsets_{};
  std::vector<uint32_t> indices_;
  std::vector<uint32_t> overflow_;
};

}  // namespace carview::world_tree_grid
