#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace world::world_bundle {

struct StxBundleEntry {
  uint32_t record_index = 0;  // 0-based symbol index (matches FM3 PVS record index 0..N-1)
  uint32_t hex_id = 0;        // parsed from "_0xXXXXXXXX_..." source path when present
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t levels = 1;
  uint32_t format_word = 0;
  std::vector<uint8_t> payload;
};

// Parses an FM3 CAFF21.11.05.0034 streaming texture bundle (`*.stx.bin`) into entries.
// Returns true if the header matched and at least one texture entry was extracted.
bool parse_fm3_stx_bundle(std::span<const uint8_t> data, std::vector<StxBundleEntry>& out);

}  // namespace world::world_bundle
