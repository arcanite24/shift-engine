#include "world_gpu_logic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace carview::gpuworld {

void ArenaAllocator::reset(uint32_t capacity) {
  capacity_ = capacity;
  used_ = 0;
  free_.clear();
  if (capacity) free_[0] = capacity;
}

uint32_t ArenaAllocator::allocate(uint32_t units) {
  if (units == 0) return 0;
  for (auto it = free_.begin(); it != free_.end(); ++it) {
    if (it->second < units) continue;
    const uint32_t offset = it->first;
    const uint32_t left = it->second - units;
    free_.erase(it);
    if (left) free_[offset + units] = left;
    used_ += units;
    return offset;
  }
  return kNoSpace;
}

void ArenaAllocator::free(uint32_t offset, uint32_t units) {
  if (units == 0) return;
  used_ -= std::min(used_, units);
  auto next = free_.lower_bound(offset);
  if (next != free_.end() && offset + units == next->first) {  // merge with the range after
    units += next->second;
    next = free_.erase(next);
  }
  if (next != free_.begin()) {
    auto prev = std::prev(next);
    if (prev->first + prev->second == offset) {  // and the one before
      prev->second += units;
      return;
    }
  }
  free_[offset] = units;
}

uint32_t ArenaAllocator::largest_free() const {
  uint32_t m = 0;
  for (const auto& [o, n] : free_) m = std::max(m, n);
  return m;
}

void ResidentSet::reset(uint32_t vertex_capacity, uint32_t index_capacity) {
  map_.clear();
  vertices_.reset(vertex_capacity);
  indices_.reset(index_capacity);
  evictions_ = 0;
}

ResidentDraw* ResidentSet::acquire(uint64_t key, uint64_t generation) {
  auto it = map_.find(key);
  if (it == map_.end()) return nullptr;
  if (!it->second.valid && it->second.refs == 0) {  // a placement whose copy never ran
    vertices_.free(it->second.vertex_base, it->second.vertex_count);
    indices_.free(it->second.index_base, it->second.index_count);
    map_.erase(it);
    return nullptr;
  }
  ++it->second.refs;
  it->second.last_used = generation;
  return &it->second;
}

void ResidentSet::mark_valid(uint64_t key) {
  auto it = map_.find(key);
  if (it != map_.end()) it->second.valid = true;
}

const ResidentDraw* ResidentSet::find(uint64_t key) const {
  auto it = map_.find(key);
  return it == map_.end() ? nullptr : &it->second;
}

bool ResidentSet::evict_oldest(uint64_t frames_done, std::vector<uint64_t>* evicted) {
  auto best = map_.end();
  for (auto it = map_.begin(); it != map_.end(); ++it) {
    if (it->second.refs != 0 || it->second.free_tag > frames_done) continue;
    if (best == map_.end() || it->second.last_used < best->second.last_used) best = it;
  }
  if (best == map_.end()) return false;
  vertices_.free(best->second.vertex_base, best->second.vertex_count);
  indices_.free(best->second.index_base, best->second.index_count);
  if (evicted) evicted->push_back(best->first);
  map_.erase(best);
  ++evictions_;
  return true;
}

ResidentDraw* ResidentSet::place(uint64_t key, uint32_t vertex_count, uint32_t index_count, double origin_x,
                                 double origin_z, uint64_t generation, uint64_t frames_done,
                                 std::vector<uint64_t>* evicted) {
  if (ResidentDraw* have = acquire(key, generation)) return have;  // already here (same key twice in a world)
  uint32_t v = vertices_.allocate(vertex_count);
  uint32_t i = indices_.allocate(index_count);
  while ((v == kNoSpace || i == kNoSpace) && evict_oldest(frames_done, evicted)) {
    if (v == kNoSpace) v = vertices_.allocate(vertex_count);
    if (i == kNoSpace) i = indices_.allocate(index_count);
  }
  if (v == kNoSpace || i == kNoSpace) {
    if (v != kNoSpace) vertices_.free(v, vertex_count);
    if (i != kNoSpace) indices_.free(i, index_count);
    return nullptr;
  }
  ResidentDraw d;
  d.vertex_base = v, d.vertex_count = vertex_count, d.index_base = i, d.index_count = index_count;
  d.origin_x = origin_x, d.origin_z = origin_z, d.refs = 1, d.last_used = generation;
  return &(map_[key] = d);
}

void ResidentSet::release(uint64_t key, uint64_t tag) {
  auto it = map_.find(key);
  if (it == map_.end() || it->second.refs == 0) return;
  --it->second.refs;
  it->second.free_tag = std::max(it->second.free_tag, tag);
}

size_t ResidentSet::referenced() const {
  size_t n = 0;
  for (const auto& [k, d] : map_) n += d.refs != 0;
  return n;
}

void ResidentSet::evict_unreferenced(uint64_t frames_done, std::vector<uint64_t>* evicted) {
  while (evict_oldest(frames_done, evicted)) {}
}

uint64_t hash_mix(uint64_t h, uint64_t v) {
  h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  h *= 0xff51afd7ed558ccdull;
  h ^= h >> 33;
  return h;
}

uint64_t hash_bytes(uint64_t h, const void* data, size_t bytes) {
  const auto* p = static_cast<const unsigned char*>(data);
  size_t i = 0;
  for (; i + 8 <= bytes; i += 8) {
    uint64_t w;
    std::memcpy(&w, p + i, 8);
    h = hash_mix(h, w);
  }
  uint64_t tail = 0;
  for (size_t k = 0; i + k < bytes; ++k) tail |= uint64_t(p[i + k]) << (8 * k);
  return hash_mix(h, tail ^ uint64_t(bytes));
}

bool draw_visible(const DrawGpu& d, const CullView& view) {
  if (view.frustum) {
    for (const auto& pl : view.planes) {
      // The box's corner furthest along the plane's normal.
      const float x = pl[0] >= 0 ? d.box_max[0] : d.box_min[0];
      const float y = pl[1] >= 0 ? d.box_max[1] : d.box_min[1];
      const float z = pl[2] >= 0 ? d.box_max[2] : d.box_min[2];
      if (pl[0] * x + pl[1] * y + pl[2] * z + pl[3] < 0) return false;
    }
  }
  const uint32_t flags = uint32_t(std::lround(d.params[1]));
  if (view.lod_reach > 0.0f && (flags & kFlagLodNear) != 0) {
    float d2 = 0;
    for (int i = 0; i < 3; ++i) {
      const float v = std::max({d.box_min[i] - view.eye[i], 0.0f, view.eye[i] - d.box_max[i]});
      d2 += v * v;
    }
    if (d2 > view.lod_reach * view.lod_reach) return false;
  }
  return true;
}

IndirectBatches build_indirect(const std::vector<DrawGpu>& table, const CullView& view, uint32_t max_per_batch) {
  IndirectBatches out;
  for (uint32_t i = 0; i < table.size(); ++i) {
    const DrawGpu& d = table[i];
    if (!draw_visible(d, view)) continue;
    auto& list = out.commands[std::min(d.draw[3], uint32_t(kBatchCount - 1))];
    if (list.size() >= max_per_batch) continue;  // the shader drops what does not fit
    int32_t vo;
    std::memcpy(&vo, &d.draw[2], sizeof vo);
    list.push_back({d.draw[0], 1u, d.draw[1], vo, i});
  }
  return out;
}

float stable_emissive_thresh(const float box_min[3], const float box_max[3], double origin_x, double origin_z) {
  const double wx = 0.5 * (double(box_min[0]) + double(box_max[0])) + origin_x;
  const double wy = 0.5 * (double(box_min[1]) + double(box_max[1]));
  const double wz = 0.5 * (double(box_min[2]) + double(box_max[2])) + origin_z;
  const double gx = std::floor(wx * 0.0625 + 0.5);
  const double gy = std::floor(wy * 0.0625 + 0.5);
  const double gz = std::floor(wz * 0.0625 + 0.5);
  const double s = std::sin(gx * 12.9898 + gy * 78.233 + gz * 37.719) * 43758.5453;
  const double f = s - std::floor(s);
  return float(0.06 + 0.88 * std::clamp(f, 0.0, 1.0));
}

HizBox hiz_project_box(const float prev_vp[16], const float box_min[3], const float box_max[3], uint32_t hiz_w,
                       uint32_t hiz_h, bool reverse_z) {
  HizBox out{};
  if (!hiz_w || !hiz_h) return out;
  float u0 = 1.0f, v0 = 1.0f, u1 = 0.0f, v1 = 0.0f;
  float z_near = reverse_z ? 0.0f : 1.0f;
  for (int c = 0; c < 8; ++c) {
    const float x = (c & 1) ? box_max[0] : box_min[0];
    const float y = (c & 2) ? box_max[1] : box_min[1];
    const float z = (c & 4) ? box_max[2] : box_min[2];
    const float cx = prev_vp[0] * x + prev_vp[4] * y + prev_vp[8] * z + prev_vp[12];
    const float cy = prev_vp[1] * x + prev_vp[5] * y + prev_vp[9] * z + prev_vp[13];
    const float cz = prev_vp[2] * x + prev_vp[6] * y + prev_vp[10] * z + prev_vp[14];
    const float cw = prev_vp[3] * x + prev_vp[7] * y + prev_vp[11] * z + prev_vp[15];
    if (cw <= 0.05f) return out;
    const float u = (cx / cw) * 0.5f + 0.5f;
    const float v = (cy / cw) * 0.5f + 0.5f;
    const float ndc_z = std::clamp(cz / cw, 0.0f, 1.0f);
    u0 = std::min(u0, u);
    v0 = std::min(v0, v);
    u1 = std::max(u1, u);
    v1 = std::max(v1, v);
    z_near = reverse_z ? std::max(z_near, ndc_z) : std::min(z_near, ndc_z);
  }
  if (u1 <= 0.0f || v1 <= 0.0f || u0 >= 1.0f || v0 >= 1.0f) return out;
  u0 = std::clamp(u0, 0.0f, 1.0f);
  v0 = std::clamp(v0, 0.0f, 1.0f);
  u1 = std::clamp(u1, 0.0f, 1.0f);
  v1 = std::clamp(v1, 0.0f, 1.0f);
  const float span = std::max((u1 - u0) * float(hiz_w), (v1 - v0) * float(hiz_h));
  out.valid = true;
  out.uv_min[0] = u0, out.uv_min[1] = v0;
  out.uv_max[0] = u1, out.uv_max[1] = v1;
  out.z_near = z_near;
  out.lod = span > 1.0f ? std::ceil(std::log2(span)) : 0.0f;
  return out;
}

bool hiz_is_occluded(float z_near, float hiz_sample, bool reverse_z) {
  return reverse_z ? (z_near + 1e-4f < hiz_sample) : (z_near - 1e-4f > hiz_sample);
}

float hiz_reduce(float a, float b, float c, float d, bool reverse_z) {
  return reverse_z ? std::min({a, b, c, d}) : std::max({a, b, c, d});
}

bool prop_span_matches_origin(const PropSpan& sp, const std::array<float, 3>& game_pos, float radius_m,
                              bool wide_origin) {
  const float r = wide_origin ? std::min(radius_m, 3.5f) : std::min(radius_m, 0.48f);
  const float dx = sp.gx - game_pos[0], dy = sp.gy - game_pos[1], dz = sp.gz - game_pos[2];
  return (dx * dx + dz * dz <= r * r) && (std::fabs(dy) <= (wide_origin ? (r + 1.5f) : 1.25f));
}

bool prop_span_matches_aabb_fallback(const PropSpan& sp, const std::array<float, 3>& game_pos, float pad_m) {
  const float ex = sp.bmax[0] - sp.bmin[0], ey = sp.bmax[1] - sp.bmin[1], ez = sp.bmax[2] - sp.bmin[2];
  if (std::max(ex, ez) > 14.0f || ey > 24.0f) return false;
  const float dx = game_pos[0] - std::clamp(game_pos[0], sp.bmin[0], sp.bmax[0]);
  const float dy = game_pos[1] - std::clamp(game_pos[1], sp.bmin[1], sp.bmax[1]);
  const float dz = game_pos[2] - std::clamp(game_pos[2], sp.bmin[2], sp.bmax[2]);
  return (dx * dx + dz * dz <= pad_m * pad_m) && (std::fabs(dy) <= pad_m + 1.5f);
}

bool prop_span_matches_same_instance(const PropSpan& sp, const std::array<float, 3>& origin) {
  const float dx = sp.gx - origin[0], dy = sp.gy - origin[1], dz = sp.gz - origin[2];
  return (dx * dx + dz * dz <= 0.35f * 0.35f) && (std::fabs(dy) <= 0.35f);
}

bool prop_span_matches_colocated_compact(const PropSpan& sp, const std::array<float, 3>& game_pos) {
  const float ex = sp.bmax[0] - sp.bmin[0], ey = sp.bmax[1] - sp.bmin[1], ez = sp.bmax[2] - sp.bmin[2];
  const float max_h = std::max(ex, ez);
  if (max_h > 3.5f || ey > ((max_h <= 2.2f) ? 24.0f : 10.0f)) return false;
  const float odx = sp.gx - game_pos[0], ody = sp.gy - game_pos[1], odz = sp.gz - game_pos[2];
  const float od2 = odx * odx + odz * odz;
  if (ody < -1.5f || ody > 5.0f) return false;
  const float ax = game_pos[0] - std::clamp(game_pos[0], sp.bmin[0], sp.bmax[0]);
  const float az = game_pos[2] - std::clamp(game_pos[2], sp.bmin[2], sp.bmax[2]);
  if (sp.bmin[1] > game_pos[1] + 5.0f || sp.bmax[1] < game_pos[1] - 1.5f) return false;
  if (max_h <= 2.2f && od2 <= 0.95f * 0.95f) return (ax * ax + az * az) <= 0.25f * 0.25f;
  return (od2 <= 0.45f * 0.45f) && ((ax * ax + az * az) <= 0.20f * 0.20f);
}

namespace {

std::array<float, 6> compute_spans_bounds(const std::vector<PropSpan>& spans) {
  std::array<float, 6> b{1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f};
  for (const auto& sp : spans) {
    b[0] = std::min({b[0], sp.bmin[0], sp.gx});
    b[1] = std::min({b[1], sp.bmin[1], sp.gy});
    b[2] = std::min({b[2], sp.bmin[2], sp.gz});
    b[3] = std::max({b[3], sp.bmax[0], sp.gx});
    b[4] = std::max({b[4], sp.bmax[1], sp.gy});
    b[5] = std::max({b[5], sp.bmax[2], sp.gz});
  }
  return b;
}

bool draw_bounds_overlaps(const std::unordered_map<uint64_t, std::array<float, 6>>& bounds, uint64_t key,
                          const std::array<float, 3>& pos, float pad_xz, float pad_y_lo, float pad_y_hi) {
  auto bit = bounds.find(key);
  if (bit == bounds.end()) return true;  // conservative fallback if caller populated by_draw_key directly
  const auto& b = bit->second;
  if (b[3] < pos[0] - pad_xz || b[0] > pos[0] + pad_xz) return false;
  if (b[5] < pos[2] - pad_xz || b[2] > pos[2] + pad_xz) return false;
  if (b[4] < pos[1] - pad_y_lo || b[1] > pos[1] + pad_y_hi) return false;
  return true;
}

bool span_matches_any_origin(const PropSpan& sp, const std::vector<std::array<float, 3>>& origins) {
  for (const auto& mo : origins) {
    if (prop_span_matches_same_instance(sp, mo)) return true;
  }
  return false;
}

template <typename Fn>
void visit_overlapping_draws(const std::unordered_map<uint64_t, std::array<float, 6>>& bounds,
                             std::unordered_map<uint64_t, std::vector<PropSpan>>& by_draw_key,
                             const std::vector<uint64_t>& keys, const std::array<float, 3>& pos, float pad_xz,
                             float pad_y_lo, float pad_y_hi,
                             const std::function<bool(uint64_t, uint32_t&)>& lookup_index_base, Fn&& fn) {
  for (uint64_t key : keys) {
    if (pad_xz >= 0.0f && !draw_bounds_overlaps(bounds, key, pos, pad_xz, pad_y_lo, pad_y_hi)) continue;
    auto it = by_draw_key.find(key);
    if (it == by_draw_key.end()) continue;
    uint32_t idx_base = 0;
    if (!lookup_index_base(key, idx_base)) continue;
    fn(it->second, idx_base);
  }
}

size_t apply_hide_sphere(HiddenSphereRec& hs, const std::vector<uint64_t>& keys,
                         const std::unordered_map<uint64_t, std::array<float, 6>>& draw_bounds,
                         std::unordered_map<uint64_t, std::vector<PropSpan>>& by_draw_key,
                         const std::function<bool(uint64_t, uint32_t&)>& lookup_index_base,
                         const std::function<void(uint32_t, uint32_t)>& queue_zero, bool allow_preexisting_match) {
  const float pad_xz = std::max(hs.radius, 4.0f) + 1.5f;
  const float pad_y_lo = std::max(hs.radius + 3.0f, 5.0f);
  const float pad_y_hi = std::max(hs.radius + 6.0f, 26.0f);
  auto member_matches = [](int32_t filter, int32_t member) -> bool {
    if (filter == -1) return true;
    if (filter == -2) {
      // Retail Colorado barn-find derelict car .rmb.bin members (9 cars).
      return member == 6380 || member == 6381 || member == 6382 || member == 6383 || member == 6384 || member == 6431 ||
             member == 6473 || member == 6640 || member == 6647;
    }
    return member == filter;
  };
  size_t hidden = 0;
  std::vector<std::array<float, 3>> matched_origins;
  bool origin_hit = false;

  auto spatial_ok = [](const PropSpan& sp) -> bool {
    const float ex = sp.bmax[0] - sp.bmin[0], ey = sp.bmax[1] - sp.bmin[1], ez = sp.bmax[2] - sp.bmin[2];
    return sp.index_count <= 9000u && std::max(ex, ez) <= 14.0f && ey <= 24.0f;
  };
  visit_overlapping_draws(draw_bounds, by_draw_key, keys, hs.pos, pad_xz, pad_y_lo, pad_y_hi, lookup_index_base,
                          [&](std::vector<PropSpan>& spans, uint32_t idx_base) {
                            for (auto& sp : spans) {
                              if (!spatial_ok(sp) || !member_matches(hs.rmb_member_filter, sp.rmb_member)) continue;
                              if (!prop_span_matches_origin(sp, hs.pos, hs.radius, hs.wide_origin || hs.persistent))
                                continue;
                              origin_hit = true;
                              matched_origins.push_back({sp.gx, sp.gy, sp.gz});
                              if (!sp.hidden) {
                                sp.hidden = true;
                                queue_zero(idx_base + sp.rel_index_offset, sp.index_count);
                                ++hidden;
                              }
                            }
                          });

  if (origin_hit || (allow_preexisting_match && hs.origin_matched)) {
    if (origin_hit) hs.origin_matched = true;
    visit_overlapping_draws(
        draw_bounds, by_draw_key, keys, hs.pos, pad_xz + 2.0f, pad_y_lo, pad_y_hi, lookup_index_base,
        [&](std::vector<PropSpan>& spans, uint32_t idx_base) {
          for (auto& sp : spans) {
            if (sp.hidden || !spatial_ok(sp)) continue;
            if (!member_matches(hs.rmb_member_filter, sp.rmb_member)) continue;
            if (!prop_span_matches_colocated_compact(sp, hs.pos) && !span_matches_any_origin(sp, matched_origins))
              continue;
            sp.hidden = true;
            queue_zero(idx_base + sp.rel_index_offset, sp.index_count);
            ++hidden;
          }
        });
  }

  const bool run_fallback =
      allow_preexisting_match ? (hs.used_aabb_fallback || (!hs.origin_matched && !origin_hit)) : !origin_hit;
  if (!run_fallback) return hidden;

  std::vector<std::array<float, 3>> fb_origins;
  visit_overlapping_draws(draw_bounds, by_draw_key, keys, hs.pos, pad_xz, pad_y_lo, pad_y_hi, lookup_index_base,
                          [&](std::vector<PropSpan>& spans, uint32_t idx_base) {
                            for (auto& sp : spans) {
                              if (!spatial_ok(sp) || !member_matches(hs.rmb_member_filter, sp.rmb_member)) continue;
                              if (sp.hidden || !prop_span_matches_aabb_fallback(sp, hs.pos, 0.85f)) continue;
                              sp.hidden = true;
                              hs.used_aabb_fallback = true;
                              fb_origins.push_back({sp.gx, sp.gy, sp.gz});
                              queue_zero(idx_base + sp.rel_index_offset, sp.index_count);
                              ++hidden;
                            }
                          });
  if (fb_origins.empty()) return hidden;

  const float prop_pad_xz = allow_preexisting_match ? (pad_xz + 15.0f) : -1.0f;
  visit_overlapping_draws(draw_bounds, by_draw_key, keys, hs.pos, prop_pad_xz, pad_y_lo + 10.0f, pad_y_hi,
                          lookup_index_base, [&](std::vector<PropSpan>& spans, uint32_t idx_base) {
                            for (auto& sp : spans) {
                              if (!spatial_ok(sp) || !member_matches(hs.rmb_member_filter, sp.rmb_member)) continue;
                              if (sp.hidden || !span_matches_any_origin(sp, fb_origins)) continue;
                              sp.hidden = true;
                              queue_zero(idx_base + sp.rel_index_offset, sp.index_count);
                              ++hidden;
                            }
                          });
  return hidden;
}

}  // namespace

void SmashHideTracker::prune_non_resident(const std::function<bool(uint64_t)>& is_resident,
                                          std::vector<std::vector<PropSpan>>* pruned_out) {
  if (!is_resident) return;
  for (auto it = by_draw_key.begin(); it != by_draw_key.end();) {
    if (!is_resident(it->first)) {
      draw_bounds.erase(it->first);
      if (pruned_out && !it->second.empty()) pruned_out->push_back(std::move(it->second));
      it = by_draw_key.erase(it);
    } else {
      ++it;
    }
  }
}

void SmashHideTracker::install_spans(std::vector<std::pair<uint64_t, std::vector<PropSpan>>>& prop_spans,
                                     const std::unordered_set<uint64_t>& uploaded_keys,
                                     const std::function<bool(uint64_t)>& is_resident,
                                     const std::function<bool(uint64_t, uint32_t&)>& lookup_index_base,
                                     const std::function<void(uint32_t, uint32_t)>& queue_zero,
                                     std::vector<std::vector<PropSpan>>* pruned_out) {
  prune_non_resident(is_resident, pruned_out);

  std::vector<uint64_t> touched_keys;
  touched_keys.reserve(prop_spans.size());
  std::unordered_set<uint64_t> touched_seen;
  touched_seen.reserve(prop_spans.size() * 2 + 8);

  for (auto& [key, spans] : prop_spans) {
    if (spans.empty()) continue;
    const bool freshly_uploaded = uploaded_keys.count(key) != 0;
    auto it = by_draw_key.find(key);
    if (freshly_uploaded || it == by_draw_key.end()) {
      for (auto& sp : spans) sp.hidden = false;
      draw_bounds[key] = compute_spans_bounds(spans);
      if (it != by_draw_key.end() && pruned_out && !it->second.empty()) {
        pruned_out->push_back(std::move(it->second));
      }
      by_draw_key[key] = std::move(spans);
      if (touched_seen.insert(key).second) touched_keys.push_back(key);
    } else if (pruned_out) {
      // Hand unconsumed duplicate prop spans to the background reaper so saved_indices
      // allocations are never freed synchronously on the render thread.
      pruned_out->push_back(std::move(spans));
    }
  }
  prop_spans.clear();

  if ((!active_spheres.empty() || !active_hidden_oids.empty()) && !touched_keys.empty()) {
    struct TouchedDraw {
      uint64_t key;
      std::array<float, 6> b;
      std::vector<PropSpan>* spans;
      uint32_t idx_base;
    };
    std::vector<TouchedDraw> touched;
    touched.reserve(touched_keys.size());
    float tmin_x = 1e30f, tmin_y = 1e30f, tmin_z = 1e30f, tmax_x = -1e30f, tmax_y = -1e30f, tmax_z = -1e30f;
    for (uint64_t key : touched_keys) {
      auto it = by_draw_key.find(key);
      uint32_t idx_base = 0;
      if (it == by_draw_key.end() || !lookup_index_base(key, idx_base)) continue;
      auto bit = draw_bounds.find(key);
      const std::array<float, 6> b = (bit != draw_bounds.end()) ? bit->second : compute_spans_bounds(it->second);
      tmin_x = std::min(tmin_x, b[0]), tmin_y = std::min(tmin_y, b[1]), tmin_z = std::min(tmin_z, b[2]);
      tmax_x = std::max(tmax_x, b[3]), tmax_y = std::max(tmax_y, b[4]), tmax_z = std::max(tmax_z, b[5]);
      touched.push_back({key, b, &it->second, idx_base});
    }
    std::vector<uint64_t> near_keys;
    for (auto& hs : active_spheres) {
      const float pad_xz = std::max(hs.radius, 4.0f) + 18.5f;
      const float pad_lo = std::max(hs.radius + 3.0f, 5.0f) + 10.0f;
      const float pad_hi = std::max(hs.radius + 6.0f, 26.0f);
      if (tmax_x < hs.pos[0] - pad_xz || tmin_x > hs.pos[0] + pad_xz || tmax_z < hs.pos[2] - pad_xz ||
          tmin_z > hs.pos[2] + pad_xz || tmax_y < hs.pos[1] - pad_lo || tmin_y > hs.pos[1] + pad_hi)
        continue;
      near_keys.clear();
      for (const auto& td : touched) {
        if (td.b[3] < hs.pos[0] - pad_xz || td.b[0] > hs.pos[0] + pad_xz || td.b[5] < hs.pos[2] - pad_xz ||
            td.b[2] > hs.pos[2] + pad_xz || td.b[4] < hs.pos[1] - pad_lo || td.b[1] > hs.pos[1] + pad_hi)
          continue;
        near_keys.push_back(td.key);
      }
      if (!near_keys.empty())
        apply_hide_sphere(hs, near_keys, draw_bounds, by_draw_key, lookup_index_base, queue_zero, true);
    }
    if (!active_hidden_oids.empty()) {
      for (const auto& td : touched) {
        for (auto& sp : *td.spans) {
          if (sp.hidden || sp.world_oid == 0xFFFFFFFFu) continue;
          if (!std::binary_search(active_hidden_oids.begin(), active_hidden_oids.end(), sp.world_oid)) continue;
          sp.hidden = true;
          queue_zero(td.idx_base + sp.rel_index_offset, sp.index_count);
          hidden_oid_origins.push_back({sp.gx, sp.gy, sp.gz});
        }
      }
    }
  }
}

size_t SmashHideTracker::sync_hidden_oids(
    const std::vector<uint32_t>& sorted_oids, const std::vector<uint64_t>& resident_draw_keys,
    const std::function<bool(uint64_t, uint32_t&)>& lookup_index_base,
    const std::function<void(uint32_t, uint32_t)>& queue_zero,
    const std::function<void(uint32_t, const std::vector<uint32_t>&)>& queue_restore) {
  active_hidden_oids = sorted_oids;
  hidden_oid_origins.clear();
  if (resident_draw_keys.empty()) return 0;
  std::unordered_set<uint64_t> visited;
  visited.reserve(resident_draw_keys.size() * 2 + 8);
  size_t changed = 0;
  for (uint64_t key : resident_draw_keys) {
    if (!visited.insert(key).second) continue;
    auto it = by_draw_key.find(key);
    uint32_t idx_base = 0;
    if (it == by_draw_key.end() || !lookup_index_base(key, idx_base)) continue;
    for (auto& sp : it->second) {
      if (sp.world_oid == 0xFFFFFFFFu) continue;
      const bool want_hidden = !active_hidden_oids.empty() &&
                               std::binary_search(active_hidden_oids.begin(), active_hidden_oids.end(), sp.world_oid);
      if (want_hidden) hidden_oid_origins.push_back({sp.gx, sp.gy, sp.gz});
      if (want_hidden && !sp.hidden) {
        sp.hidden = true;
        queue_zero(idx_base + sp.rel_index_offset, sp.index_count);
        ++changed;
      } else if (!want_hidden && sp.hidden) {
        sp.hidden = false;
        if (!sp.saved_indices.empty()) queue_restore(idx_base + sp.rel_index_offset, sp.saved_indices);
        ++changed;
      }
    }
  }
  return changed;
}

size_t SmashHideTracker::hide_near(const std::array<float, 3>& game_pos, float radius_m, bool persistent,
                                   const std::vector<uint64_t>& resident_draw_keys,
                                   const std::function<bool(uint64_t, uint32_t&)>& lookup_index_base,
                                   const std::function<void(uint32_t, uint32_t)>& queue_zero, bool wide_origin,
                                   int32_t rmb_member_filter) {
  if (radius_m <= 0.0f) return 0;
  const float r = std::max(0.5f, radius_m);
  const bool eff_wide = wide_origin || persistent;
  size_t sphere_idx = active_spheres.size();
  for (size_t i = 0; i < active_spheres.size(); ++i) {
    auto& ex = active_spheres[i];
    if (ex.rmb_member_filter != rmb_member_filter) continue;
    const float dx = ex.pos[0] - game_pos[0], dy = ex.pos[1] - game_pos[1], dz = ex.pos[2] - game_pos[2];
    if (dx * dx + dz * dz <= 0.25f * 0.25f && std::fabs(dy) <= 0.5f) {
      ex.radius = std::max(ex.radius, r);
      ex.persistent = ex.persistent || persistent;
      ex.wide_origin = ex.wide_origin || eff_wide;
      sphere_idx = i;
      break;
    }
  }
  if (sphere_idx == active_spheres.size()) {
    active_spheres.push_back({game_pos, r, persistent, eff_wide, false, false, rmb_member_filter});
  }
  if (active_spheres.size() > 2048) {
    // Only prune oldest non-persistent spheres so broken discount signs are never evicted.
    size_t to_remove = 512;
    active_spheres.erase(std::remove_if(active_spheres.begin(), active_spheres.end(),
                                        [&](const HiddenSphereRec& hs) {
                                          if (hs.persistent || to_remove == 0) return false;
                                          --to_remove;
                                          return true;
                                        }),
                         active_spheres.end());
    sphere_idx = active_spheres.size() - 1;
  }
  if (resident_draw_keys.empty()) return 0;

  const float pad_xz = std::max(r, 4.0f) + 1.5f;
  const float pad_y_lo = std::max(r + 3.0f, 5.0f);
  const float pad_y_hi = std::max(r + 6.0f, 26.0f);

  std::vector<uint64_t> unique_keys;
  unique_keys.reserve(std::min<size_t>(resident_draw_keys.size(), 64));
  std::unordered_set<uint64_t> visited;
  visited.reserve(resident_draw_keys.size() * 2 + 8);
  for (uint64_t key : resident_draw_keys) {
    if (!visited.insert(key).second) continue;
    if (!draw_bounds_overlaps(draw_bounds, key, game_pos, pad_xz + 15.0f, pad_y_lo + 10.0f, pad_y_hi)) continue;
    unique_keys.push_back(key);
  }
  if (unique_keys.empty()) return 0;
  return apply_hide_sphere(active_spheres[sphere_idx], unique_keys, draw_bounds, by_draw_key, lookup_index_base,
                           queue_zero, false);
}

size_t SmashHideTracker::unhide_near(const std::array<float, 3>& game_pos, float radius_m,
                                     const std::vector<uint64_t>& resident_draw_keys,
                                     const std::function<bool(uint64_t, uint32_t&)>& lookup_index_base,
                                     const std::function<void(uint32_t, const std::vector<uint32_t>&)>& queue_restore,
                                     bool include_persistent, int32_t rmb_member_filter) {
  if (radius_m <= 0.0f) return 0;
  const float r = std::max(0.5f, radius_m);

  // Protect persistent spheres (smashed discount signs) unless explicitly requested (e.g. Rewind).
  active_spheres.erase(std::remove_if(active_spheres.begin(), active_spheres.end(),
                                      [&](const HiddenSphereRec& hs) {
                                        if (hs.persistent && !include_persistent) return false;
                                        if (rmb_member_filter != -1 && hs.rmb_member_filter != rmb_member_filter)
                                          return false;
                                        const float dx = hs.pos[0] - game_pos[0];
                                        const float dy = hs.pos[1] - game_pos[1];
                                        const float dz = hs.pos[2] - game_pos[2];
                                        return (dx * dx + dz * dz <= r * r) && (std::fabs(dy) <= r + 1.6f);
                                      }),
                       active_spheres.end());

  if (resident_draw_keys.empty()) return 0;
  const float pad_xz = std::max(r, 4.0f) + 1.5f, pad_y_lo = std::max(r + 3.0f, 5.0f),
              pad_y_hi = std::max(r + 6.0f, 26.0f);
  std::unordered_set<uint64_t> visited;
  visited.reserve(resident_draw_keys.size() * 2 + 8);
  size_t restored_spans = 0;
  for (uint64_t key : resident_draw_keys) {
    if (!visited.insert(key).second || !draw_bounds_overlaps(draw_bounds, key, game_pos, pad_xz, pad_y_lo, pad_y_hi))
      continue;
    auto it = by_draw_key.find(key);
    uint32_t idx_base = 0;
    if (it == by_draw_key.end() || !lookup_index_base(key, idx_base)) continue;
    for (auto& sp : it->second) {
      if (!sp.hidden || (!prop_span_matches_origin(sp, game_pos, r, include_persistent) &&
                         !prop_span_matches_aabb_fallback(sp, game_pos, r)))
        continue;
      bool still_hidden = false;
      for (const auto& hs : active_spheres) {
        if (hs.rmb_member_filter >= 0 && sp.rmb_member != hs.rmb_member_filter) continue;
        if (hs.rmb_member_filter == -2 && !(sp.rmb_member == 6380 || sp.rmb_member == 6381 || sp.rmb_member == 6382 ||
                                            sp.rmb_member == 6383 || sp.rmb_member == 6384 || sp.rmb_member == 6431 ||
                                            sp.rmb_member == 6473 || sp.rmb_member == 6640 || sp.rmb_member == 6647))
          continue;
        if (prop_span_matches_origin(sp, hs.pos, hs.radius, hs.wide_origin || hs.persistent) ||
            (hs.origin_matched && prop_span_matches_colocated_compact(sp, hs.pos)) ||
            ((hs.used_aabb_fallback || hs.persistent || hs.wide_origin) &&
             prop_span_matches_aabb_fallback(sp, hs.pos, 0.85f))) {
          still_hidden = true;
          break;
        }
      }
      if (still_hidden) continue;
      sp.hidden = false;
      queue_restore(idx_base + sp.rel_index_offset, sp.saved_indices);
      ++restored_spans;
    }
  }
  return restored_spans;
}

bool SmashHideTracker::box_overlaps_persistent_sphere(const float box_min[3], const float box_max[3], double origin_x,
                                                      double origin_z) const {
  for (const auto& hs : active_spheres) {
    if (!hs.persistent) continue;
    const float sx = float(double(hs.pos[0]) - origin_x);
    const float sy = hs.pos[1];
    const float sz = float(double(hs.pos[2]) - origin_z);
    const float cx = std::clamp(sx, box_min[0], box_max[0]);
    const float cy = std::clamp(sy, box_min[1], box_max[1]);
    const float cz = std::clamp(sz, box_min[2], box_max[2]);
    const float dx = sx - cx, dy = sy - cy, dz = sz - cz;
    if (dx * dx + dz * dz <= hs.radius * hs.radius && std::fabs(dy) <= hs.radius + 1.5f) return true;
  }
  return false;
}

bool SmashHideTracker::point_hidden_xz(float gx, float gy, float gz, float pad_m) const {
  if (active_spheres.empty() && hidden_oid_origins.empty()) return false;
  const float r = std::max(0.5f, pad_m);
  const float r2 = r * r;
  auto hits = [&](const std::array<float, 3>& p) {
    const float dx = gx - p[0], dy = gy - p[1], dz = gz - p[2];
    return (dx * dx + dz * dz <= r2) && dy >= -1.5f && dy <= 26.0f;
  };
  for (const auto& hs : active_spheres)
    if (hits(hs.pos)) return true;
  for (const auto& p : hidden_oid_origins)
    if (hits(p)) return true;
  return false;
}

void sort_draw_table(std::vector<DrawGpu>& rows) {
  if (rows.size() <= 1u) return;
  constexpr uint32_t kBuckets = kBatchCount * 4u;
  struct RowKey {
    uint32_t bt, tex, idx;
    float flags;
  };
  thread_local std::vector<RowKey> raw, keys;
  thread_local std::vector<DrawGpu> tmp;
  std::array<uint32_t, kBuckets> counts{}, offsets{};
  raw.resize(rows.size()), keys.resize(rows.size());
  for (uint32_t i = 0u; i < uint32_t(rows.size()); ++i) {
    const auto& r = rows[i];
    const uint32_t t = (r.params[2] < 0.5f) ? 0u : ((r.params[2] < 1.5f) ? 1u : 2u);
    const uint32_t bt = std::min<uint32_t>((r.draw[3] << 2u) | t, kBuckets - 1u);
    raw[i] = {bt, r.tex0[0], i, r.params[1]};
    ++counts[bt];
  }
  uint32_t running = 0u;
  for (uint32_t b = 0u; b < kBuckets; ++b) offsets[b] = running, running += counts[b];
  auto write_pos = offsets;
  for (const RowKey& rk : raw) keys[write_pos[rk.bt]++] = rk;
  auto cmp = [](const RowKey& a, const RowKey& b) {
    return (a.flags != b.flags) ? (a.flags < b.flags) : (a.tex < b.tex);
  };
  for (uint32_t b = 0u; b < kBuckets; ++b) {
    if (counts[b] > 1u) std::sort(keys.begin() + offsets[b], keys.begin() + offsets[b] + counts[b], cmp);
  }
  tmp.resize(rows.size());
  for (size_t i = 0u; i < keys.size(); ++i) tmp[i] = rows[keys[i].idx];
  rows.swap(tmp);
}

}  // namespace carview::gpuworld
