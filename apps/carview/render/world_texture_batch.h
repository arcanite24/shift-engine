// Pure staging-chunk planner and Vulkan batched copy helper for world texture uploads.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace carview::world_texture_batch {

inline constexpr uint64_t kMaxChunkBytes = 64ull << 20;  // 64 MiB staging chunk ceiling
inline constexpr uint64_t kAlignBytes = 16ull;
inline constexpr size_t kSafeBindlessCount = 8064u;
inline constexpr double kAtomicFarJumpDistM = 250.0;

inline bool should_atomic_stage_textures(bool is_teleport, double dx, double dz, bool is_initial_expansion = false) {
  return is_teleport || is_initial_expansion || std::hypot(dx, dz) > kAtomicFarJumpDistM;
}

struct BatchChunkRange {
  size_t begin = 0u;
  size_t end = 0u;
  uint64_t bytes = 0u;
};

inline uint64_t align_size(uint64_t bytes) {
  return (bytes + kAlignBytes - 1ull) & ~(kAlignBytes - 1ull);
}

// Partitions contiguous texture upload sizes into staging chunks whose aligned total
// stays <= max_chunk_bytes. A single oversized texture gets its own 1-item chunk.
inline std::vector<BatchChunkRange> plan_chunks(std::span<const uint64_t> item_bytes,
                                                uint64_t max_chunk_bytes = kMaxChunkBytes) {
  std::vector<BatchChunkRange> chunks;
  if (item_bytes.empty()) return chunks;
  const uint64_t cap = max_chunk_bytes ? max_chunk_bytes : kMaxChunkBytes;
  size_t start = 0u;
  uint64_t acc = 0u;
  for (size_t i = 0u; i < item_bytes.size(); ++i) {
    const uint64_t need = align_size(item_bytes[i]);
    if (i > start && acc + need > cap) {
      chunks.push_back({start, i, acc});
      start = i;
      acc = 0u;
    }
    acc += need;
  }
  chunks.push_back({start, item_bytes.size(), acc});
  return chunks;
}

inline bool should_log_slow_batch(double elapsed_ms, size_t tex_count, size_t cube_count) {
  return elapsed_ms >= 10.0 && (tex_count > 0u || cube_count > 0u);
}

}  // namespace carview::world_texture_batch
