#include "fm3_stx_bundle.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <string_view>

#include "fh1data/bytes.h"
#include "fh1data/world_texture.h"
#include "fh1data/xds.h"
#include "shift/core/string_utils.h"

namespace world::world_bundle {
namespace {

uint32_t parse_hex_id_from_path(std::string_view path) {
  const size_t pos = path.find("_0x");
  if (pos == std::string_view::npos || pos + 11u > path.size()) return 0u;
  uint32_t val = 0u;
  for (size_t i = 0; i < 8u; ++i) {
    const unsigned char c = static_cast<unsigned char>(path[pos + 3u + i]);
    if (!std::isxdigit(c)) return 0u;
    uint32_t d = 0u;
    if (c >= '0' && c <= '9')
      d = uint32_t(c - '0');
    else if (c >= 'a' && c <= 'f')
      d = 10u + uint32_t(c - 'a');
    else
      d = 10u + uint32_t(c - 'A');
    val = (val << 4u) | d;
  }
  return val;
}

struct ChunkSpan {
  uint32_t offset = 0;
  uint32_t size = 0;
  bool valid = false;
};

bool extract_paired_stx_payload(std::span<const uint8_t> data, size_t pair_gpu_off, size_t pair_gpu_sz,
                                uint32_t base_rel, uint32_t mip_rel, uint32_t width, uint32_t height, uint32_t levels,
                                uint32_t fmt_word, std::vector<uint8_t>& out) {
  if (pair_gpu_sz == 0u || base_rel >= pair_gpu_sz) return false;
  const fh1::XdsHeader xh = fh1::world_xds_header(width, height, levels, fmt_word);
  const std::vector<size_t> reg_sizes = fh1::xds_trimmed_regions(xh);
  const size_t layout_sz = fh1::xds_layout_bytes(xh);
  if (reg_sizes.empty() || layout_sz == 0u) return false;
  if (reg_sizes.size() == 1u) {
    const size_t want = std::min<size_t>(std::max<size_t>(layout_sz, 0x1000u), pair_gpu_sz - size_t(base_rel));
    out.assign(data.data() + pair_gpu_off + base_rel, data.data() + pair_gpu_off + base_rel + want);
    return !out.empty();
  }
  const size_t base_need = std::min<size_t>(reg_sizes[0], pair_gpu_sz - size_t(base_rel));
  out.insert(out.end(), data.data() + pair_gpu_off + base_rel, data.data() + pair_gpu_off + base_rel + base_need);
  if (mip_rel != 0xFFFFFFFFu && mip_rel < pair_gpu_sz) {
    const size_t mip_need = std::min<size_t>(std::accumulate(reg_sizes.begin() + 1, reg_sizes.end(), size_t(0)),
                                             pair_gpu_sz - size_t(mip_rel));
    out.insert(out.end(), data.data() + pair_gpu_off + mip_rel, data.data() + pair_gpu_off + mip_rel + mip_need);
  }
  return !out.empty();
}

}  // namespace

bool parse_fm3_stx_bundle(std::span<const uint8_t> data, std::vector<StxBundleEntry>& out) {
  out.clear();
  if (data.size() < 0xA0u || std::memcmp(data.data(), "CAFF", 4) != 0) return false;

  const uint32_t n_sym = fh1::load_be32(&data[0x18]);
  const uint32_t n_chk = fh1::load_be32(&data[0x1C]);
  const uint32_t str_rel = fh1::load_be32(&data[0x44]);
  const uint32_t data_off = fh1::load_be32(&data[0x48]);
  const uint32_t data_sz = fh1::load_be32(&data[0x60]);
  const uint32_t gpu_sz = fh1::load_be32(&data[0x88]);

  if (n_sym == 0u || n_sym > 32768u || n_chk < n_sym || n_chk > n_sym * 4u) return false;
  const size_t gpu_off = size_t(data_off) + size_t(data_sz);
  if (data_off < 0xA0u || gpu_off > data.size() || gpu_off + size_t(gpu_sz) > data.size()) return false;

  const size_t str_tbl = size_t(data_off) + size_t(str_rel);
  if (str_tbl + 4u + size_t(n_sym) * 4u > gpu_off) return false;
  const uint32_t str_bytes = fh1::load_be32(&data[str_tbl]);
  const size_t str_offs_at = str_tbl + 4u;
  const size_t str_data_at = str_offs_at + size_t(n_sym) * 4u;
  if (str_data_at + size_t(str_bytes) + 4u > gpu_off) return false;

  const size_t chk_at = str_data_at + size_t(str_bytes) + 4u;
  constexpr size_t kChunkStride = 14u;
  if (chk_at + size_t(n_chk) * kChunkStride > gpu_off) return false;

  std::vector<ChunkSpan> desc_chunks(n_sym);
  std::vector<ChunkSpan> gpu_chunks(n_sym);
  for (uint32_t i = 0; i < n_chk; ++i) {
    const uint8_t* p = &data[chk_at + size_t(i) * kChunkStride];
    const uint32_t sym_id = fh1::load_be32(p);
    if (sym_id == 0u || sym_id > n_sym) continue;
    const uint32_t off = fh1::load_be32(p + 4);
    const uint32_t sz = fh1::load_be32(p + 8);
    const uint8_t sec = p[12];
    const size_t idx = size_t(sym_id - 1u);
    if (sec == 1u) {
      desc_chunks[idx] = {off, sz, true};
    } else if (sec == 2u) {
      gpu_chunks[idx] = {off, sz, true};
    }
  }

  auto read_symbol_name = [&](uint32_t k) -> std::string_view {
    const uint32_t soff = fh1::load_be32(&data[str_offs_at + size_t(k) * 4u]);
    if (soff >= str_bytes) return {};
    const char* s = reinterpret_cast<const char*>(&data[str_data_at + soff]);
    const size_t max_len = size_t(str_bytes - soff);
    size_t len = 0u;
    while (len < max_len && s[len] != '\0') ++len;
    return std::string_view(s, len);
  };

  // Locate shared Xbox 360 D3D9 "texture pairs" GPU pool (stores packed 4x4/16x16
  // small textures that omit an individual sec=2 chunk and address into this pool
  // via descriptor +0x28 base_offset / +0x2C mip_offset).
  size_t pair_gpu_off = 0u;
  size_t pair_gpu_sz = 0u;
  for (uint32_t k = 0; k < n_sym; ++k) {
    if (gpu_chunks[k].valid && shift::core::iequals_ascii(read_symbol_name(k), "texture pairs")) {
      const size_t cand_off = gpu_off + size_t(gpu_chunks[k].offset);
      const size_t cand_sz = size_t(gpu_chunks[k].size);
      if (cand_sz > 0u && cand_off + cand_sz <= data.size()) {
        pair_gpu_off = cand_off;
        pair_gpu_sz = cand_sz;
      }
      break;
    }
  }

  out.reserve(n_sym);
  for (uint32_t k = 0; k < n_sym; ++k) {
    if (!desc_chunks[k].valid) continue;
    const size_t doff = size_t(data_off) + size_t(desc_chunks[k].offset);
    if (doff + 0x34u > gpu_off) continue;
    if (std::memcmp(&data[doff], "texture\0", 8) != 0) continue;
    const uint32_t fmt_word = fh1::load_be32(&data[doff + 0x18u]);
    const uint32_t resource_kind = fh1::load_be32(&data[doff + 0x1Cu]);
    const uint32_t width = fh1::load_be16(&data[doff + 0x24u]);
    const uint32_t height = fh1::load_be16(&data[doff + 0x26u]);
    const uint32_t levels = std::max<uint32_t>(1u, data[doff + 0x30u]);
    if (width == 0u || height == 0u || width > 4096u || height > 4096u || levels > 13u) continue;
    if (resource_kind == 2u && !gpu_chunks[k].valid) continue;  // cubemaps use standalone CAFF .bin

    std::vector<uint8_t> payload;
    if (gpu_chunks[k].valid) {
      const size_t goff = gpu_off + size_t(gpu_chunks[k].offset);
      const size_t gsz = size_t(gpu_chunks[k].size);
      if (gsz == 0u || goff + gsz > data.size()) continue;
      payload.assign(data.data() + goff, data.data() + goff + gsz);
    } else if (!extract_paired_stx_payload(data, pair_gpu_off, pair_gpu_sz, fh1::load_be32(&data[doff + 0x28u]),
                                           fh1::load_be32(&data[doff + 0x2Cu]), width, height, levels, fmt_word,
                                           payload)) {
      continue;
    }

    const uint32_t hex_id = parse_hex_id_from_path(read_symbol_name(k));

    StxBundleEntry entry{};
    entry.record_index = k;
    entry.hex_id = hex_id;
    entry.width = width;
    entry.height = height;
    entry.levels = levels;
    entry.format_word = fmt_word;
    entry.payload = std::move(payload);
    out.push_back(std::move(entry));
  }
  return !out.empty();
}

}  // namespace world::world_bundle
