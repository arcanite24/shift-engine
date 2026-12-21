// Decoder for FH1 kind-8 CProceduralLightMaps .pgeo tiles (128m x 128m world lightmap grid cells).
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

#include "fh1data/bytes.h"
#include "fh1data/pgeo_header.h"
#include "fh1data/placements.h"

namespace fh1 {

void decode_kind8_light_maps(std::span<const uint8_t> d, size_t after, PgeoTile& out) {
  // Retail kind-8 payload (56 bytes after 16-byte-aligned tile name):
  //   +0x00: f32 grid_origin_x, f32 grid_origin_z, f32 scale (1.0)
  //   +0x0C: u32 grid_nx, u32 grid_nz, u32 cell_size_m (128)
  //   +0x18: f32 tile_origin_x, f32 tile_origin_z
  //   +0x20: u32 tile_ix, u32 tile_iz
  //   +0x28: u32 runtime_ptr_or_flags, u32 entry_count
  //   +0x30: u32 packed_ref (high16=0xFFFF or index, low16=tex_ref), u32 pad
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
  out.light_maps.push_back(lm);
}

}  // namespace fh1
