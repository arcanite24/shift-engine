#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace carview::shadow_tree {

// Maximum eye travel squared before rebuilding ShadowTreeCache (16 m: avoids both 8 m thrash and 32 m snaps).
inline constexpr float kShadowTreeRebuildDistSq = 256.0f;

// Cutout flags matching shadow.frag retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD PS [6] 0.75 alpha test:
// kFlagTextured (1) | kFlagGrass (262144).
inline constexpr uint32_t kShadowTreeCutoutFlags = 1u | 262144u;

// Retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD[_NOANIM] PS uses 0.75 alpha cutoff (shadow.frag kFlagGrass=262144).
// Inject kFlagGrass strictly into the shadow-cutout push constant for foliage draws (world::kWmfFoliage = 1<<2)
// without tagging main-pass flags, preserving 3D-tree cutout grid classification and Near-cascade eligibility.
inline uint32_t resolve_cutout_shadow_flags(uint32_t draw_flags, uint32_t mat_shader_flags) {
  constexpr uint32_t kWmfFoliageBit = 1u << 2;
  constexpr uint32_t kFlagGrassBit = 262144u;
  return ((mat_shader_flags & kWmfFoliageBit) != 0u) ? (draw_flags | kFlagGrassBit) : draw_flags;
}

inline uint32_t shadow_tree_verts_per_tree(bool emit_crown_cap) {
  return emit_crown_cap ? 18u : 12u;
}

template <typename VertexT>
inline void append_tree_crown_cap(std::vector<VertexT>& out, const float base[3], const float u[3], float rx, float ry,
                                  float rz, float fx, float fy, float fz, float hw, float th, const float uv[4]) {
  static constexpr int kQuad[6] = {0, 1, 2, 0, 2, 3};
  const float crown_y = th * 0.58f;
  const float crown_r = hw * 0.84f;
  const float crown_v_bot = uv[1] + (uv[3] - uv[1]) * 0.64f;
  for (int qi = 0; qi < 6; ++qi) {
    const int corner = kQuad[qi];
    const float ox = (corner == 1 || corner == 2) ? crown_r : -crown_r;
    const float oz = (corner >= 2) ? crown_r : -crown_r;
    VertexT v{};
    v.position[0] = base[0] + u[0] * crown_y + rx * ox + fx * oz;
    v.position[1] = base[1] + u[1] * crown_y + ry * ox + fy * oz;
    v.position[2] = base[2] + u[2] * crown_y + rz * ox + fz * oz;
    v.uv0[0] = (corner == 1 || corner == 2) ? uv[2] : uv[0];
    v.uv0[1] = (corner >= 2) ? uv[1] : crown_v_bot;
    out.push_back(v);
  }
}

struct CrownCapRegistry {
  std::mutex mutex;
  std::unordered_map<const void*, bool> enabled_by_host;
};

inline CrownCapRegistry& crown_cap_registry() {
  static CrownCapRegistry reg;
  return reg;
}

inline void set_tree_crown_cap_enabled(const void* key, bool enabled) {
  if (!key) return;
  auto& reg = crown_cap_registry();
  std::lock_guard<std::mutex> lk(reg.mutex);
  reg.enabled_by_host[key] = enabled;
}

inline bool tree_crown_cap_enabled(const void* key) {
  if (!key) return true;
  auto& reg = crown_cap_registry();
  std::lock_guard<std::mutex> lk(reg.mutex);
  const auto it = reg.enabled_by_host.find(key);
  return (it == reg.enabled_by_host.end()) ? true : it->second;
}

inline void clear_tree_crown_cap_enabled(const void* key) {
  if (!key) return;
  auto& reg = crown_cap_registry();
  std::lock_guard<std::mutex> lk(reg.mutex);
  reg.enabled_by_host.erase(key);
}

// True for 3D tree/prop cutout shadow casters (includes TREE_*_NOANIM, excludes billboards & ground grass).
inline bool is_3d_tree_cutout_caster(uint32_t blend, uint32_t flags) {
  if (blend != 1u || (flags & 32u) != 0u) return false;
  return !((flags & 262144u) != 0u && (flags & 131072u) == 0u);
}

// Desktop Far-cascade cutout eligibility: cast tall 3D tree/prop shadows into Far cascade so Mid->Far has no gap.
inline bool allow_far_cutout_shadow(bool is_far, bool ultra_pcss, bool extended_shadows, float h_m, float w_m) {
  if (!is_far || ultra_pcss || extended_shadows) return true;
  return h_m >= 3.0f || w_m >= 3.0f;
}

// Distance-only candidate priority score so turning the camera never reshuffles cap_trees.
inline float shadow_tree_score(float dist_sq) {
  return dist_sq;
}

// Smooth rim taper across [0.78 * eff_max_r, eff_max_r] so outer shadows dissolve smoothly.
inline float shadow_tree_rim_scale(float dist, float eff_max_r) {
  if (eff_max_r <= 1.0f) return 1.0f;
  const float rim_start = eff_max_r * 0.78f;
  const float rim_span = std::max(eff_max_r - rim_start, 1.0f);
  const float rt = std::clamp((eff_max_r - dist) / rim_span, 0.0f, 1.0f);
  return rt * rt * (3.0f - 2.0f * rt);
}

struct TreeCutoutBox {
  float min_x = 0.0f, min_y = 0.0f, min_z = 0.0f;
  float max_x = 0.0f, max_y = 0.0f, max_z = 0.0f;
  bool is_lod_near = false;

  bool overlaps(float bx, float by, float bz, float pad_xz, float top_y, float min_ov_y) const {
    if (bx < min_x - pad_xz || bx > max_x + pad_xz) return false;
    if (bz < min_z - pad_xz || bz > max_z + pad_xz) return false;
    return (std::min(top_y, max_y) - std::max(by, min_y)) >= min_ov_y;
  }
};

// Returns true when an instanced billboard shadow card overlaps a resident 3D tree cutout caster.
inline bool tree_card_covered_by_3d_cutout(float bx, float by, float bz, float hw, float th,
                                           const std::vector<TreeCutoutBox>& boxes) {
  const float pad_xz = std::max(hw * 0.35f, 0.75f);
  const float top_y = by + th;
  const float min_ov_y = std::min(th * 0.35f, 2.0f);
  for (const auto& b : boxes) {
    if (b.overlaps(bx, by, bz, pad_xz, top_y, min_ov_y)) return true;
  }
  return false;
}

// Compact 2D CSR spatial grid built once per world_generation for O(1) 3D-tree-cutout overlap queries.
class TreeCutoutGrid {
 public:
  static constexpr int kGridN = 64;
  static constexpr size_t kCells = size_t(kGridN * kGridN);

  void clear() {
    boxes_.clear();
    indices_.clear();
    offsets_.fill(0u);
  }

  bool empty() const { return boxes_.empty(); }

  void build(std::vector<TreeCutoutBox> boxes) {
    boxes_ = std::move(boxes);
    indices_.clear();
    offsets_.fill(0u);
    if (boxes_.empty()) return;
    min_x_ = min_z_ = 1e30f;
    max_x_ = max_z_ = -1e30f;
    for (const auto& b : boxes_) {
      min_x_ = std::min(min_x_, b.min_x), max_x_ = std::max(max_x_, b.max_x);
      min_z_ = std::min(min_z_, b.min_z), max_z_ = std::max(max_z_, b.max_z);
    }
    inv_dx_ = float(kGridN) / std::max(max_x_ - min_x_, 1.0f);
    inv_dz_ = float(kGridN) / std::max(max_z_ - min_z_, 1.0f);
    std::array<uint32_t, kCells> counts{};
    auto span = [&](const TreeCutoutBox& b, int& x0, int& x1, int& z0, int& z1) {
      x0 = std::clamp(int(std::floor((b.min_x - min_x_) * inv_dx_)), 0, kGridN - 1);
      x1 = std::clamp(int(std::floor((b.max_x - min_x_) * inv_dx_)), 0, kGridN - 1);
      z0 = std::clamp(int(std::floor((b.min_z - min_z_) * inv_dz_)), 0, kGridN - 1);
      z1 = std::clamp(int(std::floor((b.max_z - min_z_) * inv_dz_)), 0, kGridN - 1);
    };
    int x0, x1, z0, z1;
    for (const auto& b : boxes_) {
      span(b, x0, x1, z0, z1);
      for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) ++counts[size_t(z * kGridN + x)];
    }
    uint32_t total = 0u;
    for (size_t c = 0u; c < kCells; ++c) {
      offsets_[c] = total;
      total += counts[c];
    }
    offsets_[kCells] = total;
    indices_.resize(total);
    std::array<uint32_t, kCells> cursor{};
    for (uint32_t bi = 0u; bi < uint32_t(boxes_.size()); ++bi) {
      span(boxes_[bi], x0, x1, z0, z1);
      for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
          const size_t c = size_t(z * kGridN + x);
          indices_[offsets_[c] + cursor[c]++] = bi;
        }
      }
    }
  }

  bool covered(float bx, float by, float bz, float hw, float th, float eye_dist = 0.0f,
               float lod_near_cutoff = 0.0f) const {
    if (boxes_.empty()) return false;
    const bool skip_lod_near = (lod_near_cutoff > 0.0f) && (eye_dist >= lod_near_cutoff);
    const float pad_xz = std::max(hw * 0.35f, 0.75f);
    if (bx + pad_xz < min_x_ || bx - pad_xz > max_x_ || bz + pad_xz < min_z_ || bz - pad_xz > max_z_) return false;
    const int x0 = std::clamp(int(std::floor((bx - pad_xz - min_x_) * inv_dx_)), 0, kGridN - 1);
    const int x1 = std::clamp(int(std::floor((bx + pad_xz - min_x_) * inv_dx_)), 0, kGridN - 1);
    const int z0 = std::clamp(int(std::floor((bz - pad_xz - min_z_) * inv_dz_)), 0, kGridN - 1);
    const int z1 = std::clamp(int(std::floor((bz + pad_xz - min_z_) * inv_dz_)), 0, kGridN - 1);
    const float top_y = by + th;
    const float min_ov_y = std::min(th * 0.35f, 2.0f);
    for (int z = z0; z <= z1; ++z) {
      for (int x = x0; x <= x1; ++x) {
        const size_t c = size_t(z * kGridN + x);
        for (uint32_t k = offsets_[c], e = offsets_[c + 1u]; k < e; ++k) {
          const auto& box = boxes_[indices_[k]];
          if (skip_lod_near && box.is_lod_near) continue;
          if (box.overlaps(bx, by, bz, pad_xz, top_y, min_ov_y)) return true;
        }
      }
    }
    return false;
  }

 private:
  std::vector<TreeCutoutBox> boxes_;
  std::vector<uint32_t> indices_;
  std::array<uint32_t, kCells + 1u> offsets_{};
  float min_x_ = 0.0f, min_z_ = 0.0f, max_x_ = 0.0f, max_z_ = 0.0f;
  float inv_dx_ = 1.0f, inv_dz_ = 1.0f;
};

inline float smoothstep_f(float e0, float e1, float x) {
  const float span = std::max(e1 - e0, 1e-4f);
  const float t = std::clamp((x - e0) / span, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

// Mirrors world_cull.comp::pvs_lod_crossfade() for deterministic structural verification.
// fade_mode: 0 = solid, 1 = fading out (discard door < t), 2 = fading in (discard door >= t).
struct PvsLodCrossfadeResult {
  bool visible = true;
  uint8_t fade_mode = 0u;
  uint8_t fade_q = 0u;
};

inline PvsLodCrossfadeResult evaluate_pvs_lod_crossfade(uint32_t pf, float d0_sq, float d1_sq, float d2_sq,
                                                        float dist_sq) {
  if ((pf & 1u) == 0u || (pf & 0x80000000u) != 0u || (pf & 0x3800u) == 0u) return {true, 0u, 0u};
  const float d0 = std::sqrt(std::max(d0_sq, 0.0f));
  const float d1 = std::sqrt(std::max(d1_sq, 0.0f));
  const float d2 = std::sqrt(std::max(d2_sq, 0.0f));
  const float d = std::sqrt(std::max(dist_sq, 0.0f));

  const bool v0 = (pf & 0x0800u) != 0u;
  const bool v1 = (pf & 0x1000u) != 0u;
  const bool v2 = (pf & 0x2000u) != 0u;
  const bool v3 = v2 && ((pf & 0x4000u) == 0u);

  const float raw_hw0 = (d0 > 1.0f) ? std::clamp(d0 * 0.12f, 4.0f, 28.0f) : 0.0f;
  const float raw_hw1 = (d1 > 1.0f) ? std::clamp(d1 * 0.12f, 4.0f, 28.0f) : 0.0f;
  const float raw_hw2 = (d2 > 1.0f) ? std::clamp(d2 * 0.12f, 4.0f, 28.0f) : 0.0f;

  const float hw0 = std::min({raw_hw0, d0 * 0.45f, (d1 > d0) ? (d1 - d0) * 0.45f : 0.0f});
  const float hw1 =
      std::min({raw_hw1, (d1 > d0) ? (d1 - d0) * 0.45f : d1 * 0.45f, (d2 > d1) ? (d2 - d1) * 0.45f : 0.0f});
  const float hw2 = std::min(raw_hw2, (d2 > d1) ? (d2 - d1) * 0.45f : d2 * 0.45f);

  auto eval_band = [&](float center, float hw, bool lo_vis, bool hi_vis, PvsLodCrossfadeResult& out) -> bool {
    if (hw <= 0.01f || d < center - hw || d >= center + hw) return false;
    if (lo_vis == hi_vis) {
      out = {lo_vis, 0u, 0u};
      return true;
    }
    const float t = smoothstep_f(center - hw, center + hw, d);
    const uint8_t q = uint8_t(std::clamp(std::lround(t * 255.0f), 0l, 255l));
    if (lo_vis) {
      out = (q >= 255u) ? PvsLodCrossfadeResult{false, 0u, 0u}
                        : ((q == 0u) ? PvsLodCrossfadeResult{true, 0u, 0u} : PvsLodCrossfadeResult{true, 1u, q});
    } else {
      out = (q == 0u) ? PvsLodCrossfadeResult{false, 0u, 0u}
                      : ((q >= 255u) ? PvsLodCrossfadeResult{true, 0u, 0u} : PvsLodCrossfadeResult{true, 2u, q});
    }
    return true;
  };
  PvsLodCrossfadeResult res{};
  if (eval_band(d0, hw0, v0, v1, res)) return res;
  if (eval_band(d1, hw1, (d1 > d0) ? v1 : v0, (d2 > d1) ? v2 : v3, res)) return res;
  if (eval_band(d2, hw2, v2, v3, res)) return res;
  if (dist_sq < d0_sq) return {v0, 0u, 0u};
  if (dist_sq < d1_sq) return {v1, 0u, 0u};
  if (dist_sq < d2_sq) return {v2, 0u, 0u};
  return {v3, 0u, 0u};
}

}  // namespace carview::shadow_tree
