#include "fm3_stx_bundle.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "fh1data/bytes.h"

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

  out.reserve(n_sym);
  for (uint32_t k = 0; k < n_sym; ++k) {
    if (!desc_chunks[k].valid || !gpu_chunks[k].valid) continue;
    const size_t doff = size_t(data_off) + size_t(desc_chunks[k].offset);
    if (doff + 0x34u > gpu_off) continue;
    const uint32_t fmt_word = fh1::load_be32(&data[doff + 0x18u]);
    const uint32_t width = fh1::load_be16(&data[doff + 0x24u]);
    const uint32_t height = fh1::load_be16(&data[doff + 0x26u]);
    const uint32_t levels = std::max<uint32_t>(1u, data[doff + 0x30u]);
    if (width == 0u || height == 0u || width > 4096u || height > 4096u || levels > 13u) continue;

    const size_t goff = gpu_off + size_t(gpu_chunks[k].offset);
    const size_t gsz = size_t(gpu_chunks[k].size);
    if (gsz == 0u || goff + gsz > data.size()) continue;

    uint32_t hex_id = 0u;
    const uint32_t soff = fh1::load_be32(&data[str_offs_at + size_t(k) * 4u]);
    if (soff < str_bytes) {
      const char* s = reinterpret_cast<const char*>(&data[str_data_at + soff]);
      const size_t max_len = size_t(str_bytes - soff);
      size_t len = 0u;
      while (len < max_len && s[len] != '\0') ++len;
      hex_id = parse_hex_id_from_path(std::string_view(s, len));
    }

    StxBundleEntry entry{};
    entry.record_index = k;
    entry.hex_id = hex_id;
    entry.width = width;
    entry.height = height;
    entry.levels = levels;
    entry.format_word = fmt_word;
    entry.payload.assign(data.data() + goff, data.data() + goff + gsz);
    out.push_back(std::move(entry));
  }
  return !out.empty();
}

}  // namespace world::world_bundle
