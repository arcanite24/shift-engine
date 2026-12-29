// FM4 TU v4 `.pvspatch` delta parser & applier onto FPVS 0x1B PvsObjectTable.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "fh1data/placements.h"

namespace fh1 {

// Namespace bit separating TU `.pvspatch` / `patch_bin.zip` texture IDs from base `bin.zip` IDs
// (TU4 `patch_bin.zip` reuses low hex IDs such as 0x000001DB for distinct textures).
constexpr uint32_t kPvsPatchTexIdBit = 0x40000000u;

struct PvsPatchModelEntry {
  std::vector<uint32_t> textures;
  std::vector<uint32_t> effects;
  std::array<float, 20> bounds_20f{};  // 16-float matrix/box + 4-float center/radius
};

struct PvsPatch {
  uint32_t version = 0;
  std::vector<uint16_t> removed_models;
  std::vector<uint16_t> added_models;
  std::vector<uint32_t> removed_textures;
  std::vector<uint32_t> added_texture_indices;
  std::vector<std::pair<uint32_t, uint32_t>> texture_remaps;
  std::vector<uint16_t> removed_instances;
  std::vector<uint16_t> added_instance_indices;
  std::vector<PvsTexture> added_textures;
  std::vector<PvsPatchModelEntry> added_model_entries;
  std::vector<PvsInstancePlacement> added_instances;
  size_t zone_tail_offset = 0;
  size_t zone_tail_bytes = 0;
};

// Parses a big-endian FM4 TU `.pvspatch` binary blob (version == 1).
bool parse_pvs_patch(std::span<const uint8_t> data, PvsPatch& out, std::string* error = nullptr);

// Applies parsed `.pvspatch` texture, model, and instance deltas onto an FPVS 0x1B `PvsObjectTable`.
bool apply_pvs_patch(PvsObjectTable& table, const PvsPatch& patch, std::string* error = nullptr);

}  // namespace fh1
