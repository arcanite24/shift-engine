// Clean-room 32-bit big-endian Granny2 v7 metadata and track-header parser
// for uncompressed Kind-4 animated `.pgeo` payloads.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace world {

struct Gr2TransformTrackInfo {
  std::string bone_name;
  uint32_t flags = 0;
  uint8_t orientation_format = 0;
  uint8_t position_format = 0;
  uint8_t scale_format = 0;
};

struct Gr2AnimationSummary {
  bool valid = false;
  uint32_t version = 0;
  uint32_t section_count = 0;
  std::string animation_name;
  float duration_sec = 0.0f;
  float time_step_sec = 0.0f;
  uint32_t track_group_count = 0;
  std::vector<Gr2TransformTrackInfo> transform_tracks;
};

bool parse_gr2_v7_summary(std::span<const uint8_t> data, Gr2AnimationSummary& out);

}  // namespace world
