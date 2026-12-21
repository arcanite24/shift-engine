// FH1 Spherical Harmonics light-probe tile (.sh) parser & bilinear TOD evaluator.
// Format (big-endian):
//   Header (32 B): u32 grid_spacing_m, u32 tod_key_count, f32 origin[4], u32 grid_nx, u32 probe_count
//   Probes (probe_count * 160 B): f32 pos[4], f16 sh[6][3][4] (D3DX/Sloan L1 basis: 1, -ny, nz, -nx)
//   Grid cells: u32 cell_count, i16 corners[cell_count][4] (SW, SE, NE, NW probe indices; -1 = empty)
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fh1 {

inline constexpr uint32_t kMaxShTodKeys = 12u;
inline constexpr float kShBasisL0 = 1.1807f;
inline constexpr float kShBasisL1 = 2.0449f;

struct ShProbeSample {
  std::array<float, 3> world_pos{};
  // Up to 12 TOD keys (0..24h evenly spaced) x 3 RGB x 4 L1 SH coefficients.
  std::array<std::array<std::array<float, 4>, 3>, kMaxShTodKeys> sh{};
};

struct ShProbeTile {
  uint32_t grid_spacing_m = 8u;
  uint32_t tod_key_count = 6u;
  std::array<float, 4> origin{};
  uint32_t grid_nx = 0u;
  uint32_t grid_nz = 0u;
  std::vector<ShProbeSample> probes;
  std::vector<std::array<int16_t, 4>> cells;  // SW, SE, NE, NW
};

struct ShL1Rgb {
  std::array<std::array<float, 4>, 3> c{};  // [R,G,B][L0, L1y, L1z, L1x]
  bool valid = false;
};

// Parses a big-endian FH1 `.sh` light probe tile.
bool parse_sh_probe_tile(std::span<const uint8_t> data, ShProbeTile& out, std::string* error = nullptr);

// Bilinearly samples L1 SH coefficients at world (x, z) and `tod_hours` (0..24).
bool sample_sh_probe_tile(const ShProbeTile& tile, float x, float z, float tod_hours, ShL1Rgb& out);

// Evaluates L1 SH irradiance for unit surface normal `n` in D3DX/Sloan basis (1, -ny, nz, -nx).
std::array<float, 3> evaluate_sh_irradiance(const ShL1Rgb& sh, const std::array<float, 3>& normal);

// Parses retail Colorado hex-grid world-coordinate `.sh` filenames (e.g.
// `Colorado__shdata__n2550x_n1645z.sh`) and integer grid names (`..._x12_z-5.sh`).
bool parse_sh_tile_world_xz(std::string_view name, int32_t& out_x, int32_t& out_z, bool& is_world_meters);

}  // namespace fh1
