// FM4 per-ribbon L1 Spherical Harmonics probe grid (`<Track>_ribbon<NN>.sh`) parser & evaluator.
// Verified across all 76 retail Disc 1 `.sh` files and TU4 `CTrackPresentation` loader:
//   Header: u32 version (4), u32 num_bands (4), u32 group_count
//   Groups: u16 spline_dist_m, u16 slice_index, u32 probe_count
//   Probes: f32 lateral_key, f32 sh[3][num_bands] (48 bytes for L1 = 4 bands x RGB)
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "fh1data/sh_probes.h"

namespace fh1 {

struct Fm4RibbonShProbe {
  float lateral_key = 0.0f;                 // normalized lateral coordinate across ribbon [-1..+1]
  std::array<std::array<float, 4>, 3> c{};  // [R,G,B][L0, L1y, L1z, L1x]
};

struct Fm4RibbonShGroup {
  uint16_t spline_dist_m = 0u;
  uint16_t slice_index = 0u;
  std::vector<Fm4RibbonShProbe> probes;
};

struct Fm4RibbonShGrid {
  uint32_t version = 0u;
  uint32_t num_bands = 0u;  // clamped to max 4 (L1) per retail loader
  std::vector<Fm4RibbonShGroup> groups;
};

// Parses a big-endian FM4 per-ribbon `*.sh` probe grid.
bool parse_fm4_ribbon_sh(std::span<const uint8_t> data, Fm4RibbonShGrid& out, std::string* error = nullptr);

// Bilinearly samples L1 SH irradiance along ribbon distance `dist_m` and `lateral_key` [-1..+1].
bool sample_fm4_ribbon_sh(const Fm4RibbonShGrid& grid, float dist_m, float lateral_key, ShL1Rgb& out);

}  // namespace fh1
