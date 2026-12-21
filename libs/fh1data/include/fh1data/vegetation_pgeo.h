// Clean-room parser and deterministic scatter generator for FH1 kind-2
// CProceduralVegetation `.pgeo` tiles (ground grass, weeds, and low shrubs).
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace fh1 {

struct PgeoTile;

struct PgeoVegQuad {
  std::array<float, 3> pos{};     // world/game-frame anchor point
  std::array<float, 3> normal{};  // surface normal
  float ao = 1.0f;                // per-quad brightness/AO tint in [0, 1]
  float half_width = 0.25f;
  float height = 0.35f;
  float u0 = 0.0f;
  float v0 = 0.0f;
  float u1 = 1.0f;
  float v1 = 1.0f;
};

struct PgeoVegBatchLod {
  uint32_t expected_count = 0;
  std::vector<PgeoVegQuad> quads;
};

struct PgeoVegBatch {
  uint32_t veg_type = 0;     // 0 = screen-facing billboard
  uint32_t tex_ref_idx = 0;  // index into PgeoTile::references
  std::array<PgeoVegBatchLod, 3> lods{};
};

struct PgeoVegTile {
  std::array<float, 3> box_min{};
  std::array<float, 3> box_max{};
  std::array<float, 3> lod_dists{26.0f, 75.0f, 150.0f};
  float fade_band = 20.0f;
  uint32_t total_expected_quads = 0;
  std::vector<PgeoVegBatch> batches;
  bool parsed_exact_eof = false;
};

// Classic POSIX LCG matching retail vegetation scatter determinism.
inline uint32_t veg_lcg_next(uint32_t& state) {
  state = state * 1103515245u + 12345u;
  return (state >> 16u) & 0x7FFFu;
}

inline float veg_lcg_unit(uint32_t& state) {
  return static_cast<float>(veg_lcg_next(state)) * (1.0f / 32767.0f);
}

// Parses a big-endian kind-2 `.pgeo` payload (starting after header + name),
// populates `tile.references` when empty, and deterministically scatters all
// 3 LOD quad buffers into `out`.
bool parse_and_scatter_pgeo_vegetation(std::span<const uint8_t> d, size_t name_end, PgeoTile& tile, PgeoVegTile& out);

}  // namespace fh1
