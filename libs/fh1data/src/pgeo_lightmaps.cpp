// Decoder and quadtree sampler for FH1 kind-8 CProceduralLightMaps .pgeo tiles (128m x 128m).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

#include "fh1data/bytes.h"
#include "fh1data/pgeo_header.h"
#include "fh1data/placements.h"

namespace fh1 {
namespace {

std::array<uint16_t, 3> lookup_quadtree_leaf(const PgeoLightMapTile& tile, float world_x, float world_z) {
  if (tile.nodes.empty() || tile.cell_size_m == 0u) return {0u, 0u, 0u};
  const float inv = 1.0f / float(tile.cell_size_m);
  float lx = std::clamp((world_x - tile.tile_origin_xz[0]) * inv, 0.0f, 0.9999f);
  float lz = std::clamp((world_z - tile.tile_origin_xz[1]) * inv, 0.0f, 0.9999f);
  uint32_t idx = 0u;
  for (int depth = 0; depth < 12 && idx < tile.nodes.size(); ++depth) {
    const auto& n = tile.nodes[idx];
    if (n[0] == 0xFFFFu) return {n[1], n[2], n[3]};
    // Verified child order x + 2*(1-z) against Bose LightMap_39_47 vs live FH1FRM01 c113.
    const uint32_t q = (lx >= 0.5f ? 1u : 0u) + (lz < 0.5f ? 2u : 0u);
    lx = std::fmod(lx * 2.0f, 1.0f);
    lz = std::fmod(lz * 2.0f, 1.0f);
    idx = n[q];
  }
  return {0u, 0u, 0u};
}

}  // namespace

void decode_kind8_light_maps(std::span<const uint8_t> d, size_t after, PgeoTile& out) {
  // Retail kind-8 payload (48B header + entry_count * 8B quadtree nodes after aligned name):
  //   +0x00: f32 grid_origin_x, f32 grid_origin_z, f32 scale (1.0)
  //   +0x0C: u32 grid_nx, u32 grid_nz, u32 cell_size_m (128)
  //   +0x18: f32 tile_origin_x, f32 tile_origin_z
  //   +0x20: u32 tile_ix, u32 tile_iz
  //   +0x28: u32 hash_or_flags, u32 node_count
  //   +0x30: node_count * 8B big-endian u16[4] quadtree (c[0]==0xFFFF => leaf RGB in c[1..3])
  const uint32_t refs = (d.size() >= 0x44u) ? load_be32(&d[0x40u]) : 0u;
  const size_t off = after + size_t(refs) * 8u;
  if (off + 56u > d.size()) return;

  const float gx = load_bef32(&d[off + 0x00u]);
  const float gz = load_bef32(&d[off + 0x04u]);
  const uint32_t nx = load_be32(&d[off + 0x0Cu]);
  const uint32_t nz = load_be32(&d[off + 0x10u]);
  const uint32_t cell_m = load_be32(&d[off + 0x14u]);
  const float tx = load_bef32(&d[off + 0x18u]);
  const float tz = load_bef32(&d[off + 0x1Cu]);
  const uint32_t ix = load_be32(&d[off + 0x20u]);
  const uint32_t iz = load_be32(&d[off + 0x24u]);
  const uint32_t count = load_be32(&d[off + 0x2Cu]);
  const uint32_t packed_ref = load_be32(&d[off + 0x30u]);

  if (!std::isfinite(gx) || !std::isfinite(gz) || !std::isfinite(tx) || !std::isfinite(tz)) return;
  if (cell_m == 0u || cell_m > 2048u || nx == 0u || nz == 0u || nx > 1024u || nz > 1024u) return;

  PgeoLightMapTile lm{};
  lm.grid_origin_xz = {gx, gz};
  lm.grid_nx = nx;
  lm.grid_nz = nz;
  lm.cell_size_m = cell_m;
  lm.tile_origin_xz = {tx, tz};
  lm.tile_ix = ix;
  lm.tile_iz = iz;
  lm.entry_count = count;
  lm.tex_ref = packed_ref & 0xFFFFu;

  const size_t nodes_off = off + 0x30u;
  if (count > 0u && count <= 65536u && nodes_off + size_t(count) * 8u == d.size()) {
    lm.nodes.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
      const size_t p = nodes_off + size_t(i) * 8u;
      for (int c = 0; c < 4; ++c) {
        lm.nodes[i][c] = uint16_t((uint16_t(d[p + size_t(c) * 2u]) << 8u) | uint16_t(d[p + size_t(c) * 2u + 1u]));
      }
    }
  }
  out.light_maps.push_back(std::move(lm));
}

std::array<float, 3> sample_pgeo_lightmap_tile_rgb(const PgeoLightMapTile& tile, float world_x, float world_z) {
  if (tile.nodes.empty() || tile.cell_size_m == 0u) return {0.0f, 0.0f, 0.0f};
  const float step = float(tile.cell_size_m) / 64.0f;
  const float fx = (world_x - tile.tile_origin_xz[0]) / step - 0.5f;
  const float fz = (world_z - tile.tile_origin_xz[1]) / step - 0.5f;
  const float ix = std::floor(fx);
  const float iz = std::floor(fz);
  const float ux = std::clamp(fx - ix, 0.0f, 1.0f);
  const float uz = std::clamp(fz - iz, 0.0f, 1.0f);

  const auto c00 = lookup_quadtree_leaf(tile, tile.tile_origin_xz[0] + (ix + 0.5f) * step,
                                        tile.tile_origin_xz[1] + (iz + 0.5f) * step);
  const auto c10 = lookup_quadtree_leaf(tile, tile.tile_origin_xz[0] + (ix + 1.5f) * step,
                                        tile.tile_origin_xz[1] + (iz + 0.5f) * step);
  const auto c01 = lookup_quadtree_leaf(tile, tile.tile_origin_xz[0] + (ix + 0.5f) * step,
                                        tile.tile_origin_xz[1] + (iz + 1.5f) * step);
  const auto c11 = lookup_quadtree_leaf(tile, tile.tile_origin_xz[0] + (ix + 1.5f) * step,
                                        tile.tile_origin_xz[1] + (iz + 1.5f) * step);

  std::array<float, 3> rgb{};
  constexpr float kInv255 = 1.0f / 255.0f;
  auto lin = [](uint16_t v) {
    const float f = std::clamp(float(v) * kInv255, 0.0f, 1.0f);
    return f * f;
  };
  for (int ch = 0; ch < 3; ++ch) {
    const float a = lin(c00[ch]) * (1.0f - ux) + lin(c10[ch]) * ux;
    const float b = lin(c01[ch]) * (1.0f - ux) + lin(c11[ch]) * ux;
    rgb[ch] = a * (1.0f - uz) + b * uz;
  }
  return rgb;
}

}  // namespace fh1
