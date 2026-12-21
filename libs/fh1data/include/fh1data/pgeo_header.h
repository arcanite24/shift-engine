#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace fh1 {

struct PgeoTile;

// Decodes the variable-length header (0x60 short, 0x98 FH1 long, or 0xAC FH2 long
// with 16-bit route IDs) of a .pgeo tile and extracts its route filter list.
bool parse_pgeo_header_layout(std::span<const uint8_t> d, uint32_t name_size, size_t& out_header_size,
                              bool& out_has_routes, std::vector<uint8_t>& out_routes, bool strict_routes,
                              std::vector<uint16_t>* out_routes_u16 = nullptr);

// Decodes procedural payloads for kind-2 (vegetation), kind-3 (crowds), kind-5 (animated
// placements), kind-6 (static world light glows), and kind-8 (world lightmap grid cells).
void decode_pgeo_extra_kind(std::span<const uint8_t> d, PgeoTile& out);

// Decodes kind-8 CProceduralLightMaps 56-byte grid cell records into `out.light_maps`.
void decode_kind8_light_maps(std::span<const uint8_t> d, size_t after, PgeoTile& out);

}  // namespace fh1
