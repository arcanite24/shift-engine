// Pure, Vulkan-free helpers to eliminate start/finish CPU spikes in Showroom::record_shadow().
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <unordered_map>
#include <vector>

namespace carview::shadow_perf {

// Keeps Far cascade locked on initial load, sun change, or missing inverse; defers it by exactly
// one frame when a streaming world_generation_ swap fires so Far never stacks onto build_gpu_table().
struct FarCascadeState {
  bool deferred_from_swap = false;
  uint64_t last_seen_world_gen = 0u;
  uint64_t last_far_world_gen = 0u;
};

inline bool should_update_far_cascade(bool atlas_valid, bool have_inv_world, bool sun_moved, bool gen_changed,
                                      bool scene_frozen, uint64_t world_frame, bool& deferred_from_swap) {
  if (!atlas_valid || !have_inv_world || sun_moved) {
    deferred_from_swap = false;
    return true;
  }
  if (scene_frozen) return false;
  if (gen_changed) {
    deferred_from_swap = true;
    return false;
  }
  if (deferred_from_swap) {
    deferred_from_swap = false;
    return true;
  }
  (void)world_frame;
  return true;
}

inline bool should_update_far_for_host(FarCascadeState& st, bool atlas_valid, bool have_inv_world, bool sun_moved,
                                       uint64_t world_gen, bool scene_frozen, uint64_t world_frame) {
  const bool gen_changed = atlas_valid && (world_gen != st.last_seen_world_gen);
  st.last_seen_world_gen = world_gen;
  const bool update = should_update_far_cascade(atlas_valid, have_inv_world, sun_moved, gen_changed, scene_frozen,
                                                world_frame, st.deferred_from_swap);
  if (update) st.last_far_world_gen = world_gen;
  return update;
}

// Per-host generation-keyed descriptor-set cache for cutout shadow draws and tree shadow batches.
// Eliminates per-draw world_textures_mutex_ locks and hash lookups on GPU-driven worlds where
// world_draws_[i].cached_set is never populated by the main pass.
template <typename SetT>
class ShadowTexSetCache {
 public:
  void sync(const void* owner, uint64_t sets_gen, uint64_t upload_gen) {
    if (owner != owner_ || sets_gen != sets_gen_) {
      owner_ = owner;
      sets_gen_ = sets_gen;
      upload_gen_ = upload_gen;
      hits_.clear();
      misses_.clear();
    } else if (upload_gen != upload_gen_) {
      upload_gen_ = upload_gen;
      misses_.clear();
    }
  }

  template <typename LookupFn>
  SetT resolve(uint32_t record, SetT null_val, LookupFn&& lookup) {
    if (auto it = hits_.find(record); it != hits_.end()) return it->second;
    if (auto mit = misses_.find(record); mit != misses_.end()) return null_val;
    SetT resolved = lookup(record);
    if (resolved != null_val) {
      if (hits_.size() > 4096u) hits_.clear();
      hits_.emplace(record, resolved);
    } else {
      if (misses_.size() > 2048u) misses_.clear();
      misses_.emplace(record, uint8_t{1});
    }
    return resolved;
  }

  void clear() {
    hits_.clear();
    misses_.clear();
    owner_ = nullptr;
    sets_gen_ = UINT64_MAX;
    upload_gen_ = UINT64_MAX;
  }

 private:
  const void* owner_ = nullptr;
  uint64_t sets_gen_ = UINT64_MAX;
  uint64_t upload_gen_ = UINT64_MAX;
  std::unordered_map<uint32_t, SetT> hits_;
  std::unordered_map<uint32_t, uint8_t> misses_;
};

// O(N) pre-grouped car instance batch metadata shared across all shadow cascades in a frame.
template <typename CarPtr>
struct ShadowCarGroup {
  CarPtr car = nullptr;
  uint32_t offset = 0u;
  uint32_t solid_count = 0u;
  uint32_t fade_count = 0u;
  uint32_t first_member = 0u;
  uint32_t member_count = 0u;
};

template <typename InstanceT, typename CarPtr>
inline void build_shadow_car_groups(const std::vector<InstanceT>& instances, uint32_t max_car_instances,
                                    std::vector<ShadowCarGroup<CarPtr>>& out_groups,
                                    std::vector<uint32_t>& out_members) {
  out_groups.clear();
  out_members.clear();
  if (instances.empty()) return;
  thread_local std::unordered_map<CarPtr, uint32_t> group_idx;
  thread_local std::vector<std::vector<uint32_t>> scratch;
  group_idx.clear();
  for (uint32_t i = 0u; i < uint32_t(instances.size()); ++i) {
    CarPtr c = instances[i].car;
    if (!c) continue;
    auto [it, ins] = group_idx.emplace(c, uint32_t(out_groups.size()));
    if (ins) {
      out_groups.push_back({c, 0u, 0u, 0u, 0u, 0u});
      if (scratch.size() < out_groups.size()) scratch.resize(out_groups.size());
      scratch[it->second].clear();
    }
    scratch[it->second].push_back(i);
  }
  out_members.reserve(instances.size());
  uint32_t offset = 0u;
  for (size_t gi = 0u; gi < out_groups.size(); ++gi) {
    auto& g = out_groups[gi];
    const auto& list = scratch[gi];
    g.offset = offset;
    g.first_member = uint32_t(out_members.size());
    g.member_count = uint32_t(list.size());
    for (uint32_t ii : list) {
      out_members.push_back(ii);
      if (instances[ii].fade_alpha >= 0.99f && offset + g.solid_count < max_car_instances) ++g.solid_count;
    }
    for (uint32_t ii : list) {
      if (instances[ii].fade_alpha < 0.99f && offset + g.solid_count + g.fade_count < max_car_instances) ++g.fade_count;
    }
    offset += g.solid_count + g.fade_count;
  }
}

// Groups cutout shadow draw indices by texture record to eliminate redundant descriptor binds.
template <typename DrawsT>
inline void sort_cutout_draws_by_texture(std::vector<uint32_t>& cutout_indices, const DrawsT& draws) {
  if (cutout_indices.size() <= 1u) return;
  std::sort(cutout_indices.begin(), cutout_indices.end(), [&](uint32_t a, uint32_t b) {
    const uint32_t ta = draws[a].texture;
    const uint32_t tb = draws[b].texture;
    return (ta != tb) ? (ta < tb) : (a < b);
  });
}

struct OpaqueShadowPcCache {
  bool valid = false;
  float sx = 0.0f;
  float sz = 0.0f;
  uint32_t fl = 0u;
  bool neg_tw = false;

  bool needs_push(float shift_x, float shift_z, uint32_t flags_u32, float tint_w) {
    constexpr uint32_t kMask = 32u | 128u | 256u | 512u | 1024u;
    const uint32_t sh_fl = flags_u32 & kMask;
    const bool ntw = tint_w < 0.0f;
    if (valid && shift_x == sx && shift_z == sz && sh_fl == fl && ntw == neg_tw) return false;
    valid = true, sx = shift_x, sz = shift_z, fl = sh_fl, neg_tw = ntw;
    return true;
  }
};

struct ShadowPerfTimer {
  using Clock = std::chrono::steady_clock;
  Clock::time_point enter = Clock::now();
  double tree_ms = 0.0;
  double near_ms = 0.0;
  double mid_ms = 0.0;
  double far_ms = 0.0;

  static double ms_since(Clock::time_point a) {
    return std::chrono::duration<double, std::milli>(Clock::now() - a).count();
  }

  void maybe_log(size_t draws, size_t cars, double thresh_ms = 2.5) const {
    const double total = ms_since(enter);
    if (total < thresh_ms) return;
    std::fprintf(stderr,
                 "carview: slow record_shadow %.2fms [tree=%.2f near=%.2f mid=%.2f far=%.2f draws=%zu cars=%zu]\n",
                 total, tree_ms, near_ms, mid_ms, far_ms, draws, cars);
  }
};

}  // namespace carview::shadow_perf
