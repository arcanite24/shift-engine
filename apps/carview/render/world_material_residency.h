// Explicit 7-state world texture dependency readiness tracker & Vulkan allocation
// error classification (Phase 1 — zero silent descriptor overflow or OOM collapse).
#pragma once

#include <cstdint>
#include <mutex>
#include <span>
#include <unordered_map>
#include <vector>

#include <volk.h>

#include "cars/bake.h"

namespace carview {

enum class TextureResidencyState : uint8_t {
  kUnrequested = 0,
  kRequested,
  kDecoded,
  kAllocationReserved,
  kUploadSubmitted,
  kSampleable,
  kRetiring,
  kMissingSource,
  kDecodeError,
  kAllocFailed,
  kDescriptorExhausted,
};

struct MaterialResidencyCounters {
  uint64_t descriptor_exhausted = 0;
  uint64_t alloc_oom = 0;
  uint64_t device_lost = 0;
  uint64_t alloc_other_fail = 0;
  uint64_t arena_saturated_retained = 0;
};

namespace world_material_residency {

struct HostResidency {
  std::unordered_map<uint32_t, TextureResidencyState> states;
  MaterialResidencyCounters counters;
};

struct Registry {
  std::mutex mutex;
  std::unordered_map<const void*, HostResidency> hosts;
};

inline Registry& registry() {
  static Registry reg;
  return reg;
}

inline thread_local VkResult g_last_alloc_vk_result = VK_SUCCESS;

inline void set_last_alloc_vk_result(VkResult r) {
  g_last_alloc_vk_result = r;
}

inline VkResult last_alloc_vk_result() {
  return g_last_alloc_vk_result;
}

inline void record_alloc_failure(const void* key, VkResult r) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  auto& c = reg.hosts[key].counters;
  if (r == VK_ERROR_OUT_OF_DEVICE_MEMORY || r == VK_ERROR_OUT_OF_HOST_MEMORY)
    ++c.alloc_oom;
  else if (r == VK_ERROR_DEVICE_LOST)
    ++c.device_lost;
  else
    ++c.alloc_other_fail;
}

inline void record_descriptor_exhausted(const void* key, uint32_t record) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  auto& h = reg.hosts[key];
  h.states[record] = TextureResidencyState::kDescriptorExhausted;
  ++h.counters.descriptor_exhausted;
}

inline void record_arena_saturated_retained(const void* key) {
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  ++reg.hosts[key].counters.arena_saturated_retained;
}

inline void set_state(const void* key, uint32_t record, TextureResidencyState st) {
  if (!key) return;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  reg.hosts[key].states[record] = st;
}

inline TextureResidencyState get_state(const void* key, uint32_t record) {
  if (!key) return TextureResidencyState::kUnrequested;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  if (it == reg.hosts.end()) return TextureResidencyState::kUnrequested;
  const auto sit = it->second.states.find(record);
  return sit == it->second.states.end() ? TextureResidencyState::kUnrequested : sit->second;
}

inline size_t count_pending_required(const void* key, std::span<const uint32_t> required_records) {
  if (!key || required_records.empty()) return 0u;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  if (it == reg.hosts.end()) return 0u;
  size_t pending = 0u;
  const auto& states = it->second.states;
  for (uint32_t rec : required_records) {
    const auto sit = states.find(rec);
    if (sit == states.end()) continue;
    const auto st = sit->second;
    if (st == TextureResidencyState::kRequested || st == TextureResidencyState::kDecoded ||
        st == TextureResidencyState::kAllocationReserved || st == TextureResidencyState::kUploadSubmitted) {
      ++pending;
    }
  }
  return pending;
}

inline bool is_terminal_texture_state(TextureResidencyState st) {
  return st == TextureResidencyState::kSampleable || st == TextureResidencyState::kMissingSource ||
         st == TextureResidencyState::kDecodeError || st == TextureResidencyState::kAllocFailed ||
         st == TextureResidencyState::kDescriptorExhausted;
}

inline bool should_defer_world_swap(size_t queued, size_t max_queued, size_t pending_req, double waited_ms,
                                    double max_wait_ms) {
  return (queued > max_queued || pending_req > 0u) && waited_ms < max_wait_ms;
}

// Counts required textures not yet in a terminal state (missing / kUnrequested entries count as pending).
inline size_t count_missing_or_pending_required(const void* key, std::span<const uint32_t> required_records) {
  if (!key || required_records.empty()) return 0u;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  if (it == reg.hosts.end()) return required_records.size();
  size_t pending = 0u;
  const auto& states = it->second.states;
  for (uint32_t rec : required_records) {
    const auto sit = states.find(rec);
    if (sit == states.end() || !is_terminal_texture_state(sit->second)) ++pending;
  }
  return pending;
}

// Lock-order-safe overload: checks `is_resident(rec)` before taking the residency registry mutex,
// so textures uploaded synchronously (without updating residency states) are never falsely blocked.
template <typename IsResidentFn>
inline size_t count_missing_or_pending_required(const void* key, std::span<const uint32_t> required_records,
                                                IsResidentFn&& is_resident) {
  if (!key || required_records.empty()) return 0u;
  std::vector<uint32_t> not_resident;
  for (uint32_t rec : required_records) {
    if (!is_resident(rec)) not_resident.push_back(rec);
  }
  return not_resident.empty() ? 0u : count_missing_or_pending_required(key, not_resident);
}

inline MaterialResidencyCounters counters(const void* key) {
  if (!key) return {};
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  const auto it = reg.hosts.find(key);
  return it == reg.hosts.end() ? MaterialResidencyCounters{} : it->second.counters;
}

inline void erase_host(const void* key) {
  if (!key) return;
  auto& reg = registry();
  std::lock_guard<std::mutex> lock(reg.mutex);
  reg.hosts.erase(key);
}

// Returns true if the top mip of `tex` contains any transparent texels (alpha < 0.5).
inline bool texture_has_cutout_alpha(const cars::bake::Texture& tex) {
  if (tex.levels.empty()) return false;
  const auto& lvl = tex.levels[0];
  const uint8_t* p = lvl.data.data();
  const size_t n = lvl.data.size();
  switch (tex.format) {
    case cars::bake::TextureFormat::kRgba8:
      for (size_t i = 3; i < n; i += 4)
        if (p[i] < 128u) return true;
      return false;
    case cars::bake::TextureFormat::kBc1:
      for (size_t i = 0; i + 8 <= n; i += 8) {
        const uint16_t c0 = uint16_t(p[i]) | (uint16_t(p[i + 1]) << 8);
        const uint16_t c1 = uint16_t(p[i + 2]) | (uint16_t(p[i + 3]) << 8);
        if (c0 > c1) continue;
        uint32_t idx =
            uint32_t(p[i + 4]) | (uint32_t(p[i + 5]) << 8) | (uint32_t(p[i + 6]) << 16) | (uint32_t(p[i + 7]) << 24);
        for (int k = 0; k < 16; ++k, idx >>= 2)
          if ((idx & 3u) == 3u) return true;
      }
      return false;
    case cars::bake::TextureFormat::kBc2:
      for (size_t i = 0; i + 16 <= n; i += 16)
        for (size_t b = 0; b < 8; ++b)
          if ((p[i + b] & 0x0Fu) < 8u || (p[i + b] >> 4) < 8u) return true;
      return false;
    case cars::bake::TextureFormat::kBc3:
      for (size_t i = 0; i + 16 <= n; i += 16) {
        if (p[i] < 128u || p[i + 1] < 128u) return true;
        if (p[i] <= p[i + 1]) {
          uint64_t bits = 0;
          for (int b = 0; b < 6; ++b) bits |= uint64_t(p[i + 2 + b]) << (8 * b);
          for (int k = 0; k < 16; ++k, bits >>= 3)
            if ((bits & 7u) == 6u) return true;
        }
      }
      return false;
    case cars::bake::TextureFormat::kBc4:
    case cars::bake::TextureFormat::kBc5:
    case cars::bake::TextureFormat::kR8:
      return false;
  }
  return false;
}

}  // namespace world_material_residency
}  // namespace carview
