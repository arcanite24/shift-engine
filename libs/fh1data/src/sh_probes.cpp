// FH1 Spherical Harmonics light-probe tile (.sh) parser & bilinear TOD evaluator.
#include "fh1data/sh_probes.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "fh1data/bytes.h"

namespace fh1 {
namespace {

float load_be_f32(const uint8_t* p) {
  const uint32_t u = load_be32(p);
  float f = 0.0f;
  std::memcpy(&f, &u, sizeof(f));
  return f;
}

float half_to_float(uint16_t h) {
  const uint32_t sign = uint32_t(h & 0x8000u) << 16;
  const uint32_t exp = (h >> 10) & 0x1Fu;
  const uint32_t mant = h & 0x03FFu;
  uint32_t bits = 0u;
  if (exp == 0u) {
    if (mant == 0u) {
      bits = sign;
    } else {
      uint32_t m = mant;
      int32_t e = -14;
      while ((m & 0x0400u) == 0u) {
        m <<= 1;
        --e;
      }
      m &= 0x03FFu;
      bits = sign | (uint32_t(e + 127) << 23) | (m << 13);
    }
  } else if (exp == 31u) {
    bits = sign | 0x7F800000u | (mant << 13);
  } else {
    bits = sign | ((exp + 112u) << 23) | (mant << 13);
  }
  float f = 0.0f;
  std::memcpy(&f, &bits, sizeof(f));
  return std::isfinite(f) ? f : 0.0f;
}

void accum_probe_tod(const ShProbeSample& p, int k0, int k1, float frac, float w, ShL1Rgb& dst) {
  const float w0 = w * (1.0f - frac);
  const float w1 = w * frac;
  for (int ch = 0; ch < 3; ++ch) {
    for (int b = 0; b < 4; ++b) {
      dst.c[ch][b] += p.sh[size_t(k0)][ch][b] * w0 + p.sh[size_t(k1)][ch][b] * w1;
    }
  }
}

}  // namespace

bool parse_sh_probe_tile(std::span<const uint8_t> data, ShProbeTile& out, std::string* error) {
  out = {};
  if (data.size() < 32u) {
    if (error) *error = "sh tile truncated header";
    return false;
  }
  const uint32_t spacing = load_be32(data.data() + 0u);
  const uint32_t tod_cnt = load_be32(data.data() + 4u);
  for (size_t i = 0; i < 4u; ++i) out.origin[i] = load_be_f32(data.data() + 8u + i * 4u);
  const uint32_t grid_nx = load_be32(data.data() + 24u);
  const uint32_t probe_cnt = load_be32(data.data() + 28u);
  if (spacing == 0u || spacing > 512u || tod_cnt == 0u || tod_cnt > 12u || probe_cnt > 65536u) {
    if (error) *error = "sh tile header values out of range";
    return false;
  }
  const size_t probe_stride = 16u + size_t(tod_cnt) * 3u * 4u * 2u;
  const size_t probes_bytes = size_t(probe_cnt) * probe_stride;
  if (32u + probes_bytes > data.size()) {
    if (error) *error = "sh tile truncated probe payload";
    return false;
  }
  out.grid_spacing_m = spacing;
  out.tod_key_count = std::min<uint32_t>(tod_cnt, kMaxShTodKeys);
  out.grid_nx = grid_nx;
  out.probes.resize(probe_cnt);
  for (uint32_t i = 0; i < probe_cnt; ++i) {
    const uint8_t* ptr = data.data() + 32u + size_t(i) * probe_stride;
    auto& pr = out.probes[i];
    pr.world_pos = {load_be_f32(ptr + 0u), load_be_f32(ptr + 4u), load_be_f32(ptr + 8u)};
    const uint8_t* hp = ptr + 16u;
    for (uint32_t tk = 0; tk < tod_cnt; ++tk) {
      for (int ch = 0; ch < 3; ++ch) {
        for (int b = 0; b < 4; ++b) {
          const float v = half_to_float(load_be16(hp));
          hp += 2u;
          if (tk < kMaxShTodKeys) pr.sh[tk][ch][b] = v;
        }
      }
    }
  }
  const size_t cell_off = 32u + probes_bytes;
  if (cell_off + 4u <= data.size()) {
    const uint32_t cell_cnt = load_be32(data.data() + cell_off);
    if (cell_cnt <= 65536u && cell_off + 4u + size_t(cell_cnt) * 8u <= data.size()) {
      out.cells.resize(cell_cnt);
      const uint8_t* cp = data.data() + cell_off + 4u;
      for (uint32_t c = 0; c < cell_cnt; ++c) {
        for (int k = 0; k < 4; ++k) {
          out.cells[c][k] = int16_t(load_be16(cp));
          cp += 2u;
        }
      }
      if (out.grid_nx > 0u) out.grid_nz = (cell_cnt + out.grid_nx - 1u) / out.grid_nx;
    }
  }
  return !out.probes.empty();
}

bool sample_sh_probe_tile(const ShProbeTile& tile, float x, float z, float tod_hours, ShL1Rgb& out) {
  out = {};
  if (tile.probes.empty() || tile.grid_spacing_m == 0u || tile.tod_key_count == 0u) return false;
  const float wrapped_h = std::fmod(std::fmod(tod_hours, 24.0f) + 24.0f, 24.0f);
  int k0 = 0;
  int k1 = 0;
  float tf = 0.0f;
  if (tile.tod_key_count == 6u) {
    // Retail FH1 6-key SH probe timestamps (hours): 07:30, 09:00, 11:00, 16:00, 18:00, 20:00
    // with cyclic wrap key[5] (20:00) -> key[0] (07:30 next day, 11.5h span).
    static constexpr float kShKeyHours[6] = {7.5f, 9.0f, 11.0f, 16.0f, 18.0f, 20.0f};
    k0 = 5;
    k1 = 0;
    for (int i = 0; i < 6; ++i) {
      if (wrapped_h > kShKeyHours[i]) {
        k0 = i;
        k1 = (i + 1) % 6;
      }
    }
    const float t0 = kShKeyHours[k0];
    float t1 = kShKeyHours[k1];
    float tm = wrapped_h;
    if (t1 < t0) {
      if (tm < t1) tm += 24.0f;
      t1 += 24.0f;
    }
    tf = std::clamp((tm - t0) / std::max(t1 - t0, 1e-4f), 0.0f, 1.0f);
  } else {
    const float scaled = (wrapped_h / 24.0f) * float(tile.tod_key_count);
    k0 = int(std::floor(scaled)) % int(tile.tod_key_count);
    k1 = (k0 + 1) % int(tile.tod_key_count);
    tf = scaled - std::floor(scaled);
  }

  if (tile.grid_nx > 0u && !tile.cells.empty()) {
    const float sp = float(tile.grid_spacing_m);
    const float gx = (x - tile.origin[0]) / sp;
    const float gz = (z - tile.origin[2]) / sp;
    const int ix = int(std::floor(gx));
    const int iz = int(std::floor(gz));
    if (ix >= 0 && iz >= 0 && uint32_t(ix) < tile.grid_nx) {
      const size_t ci = size_t(iz) * size_t(tile.grid_nx) + size_t(ix);
      if (ci < tile.cells.size()) {
        const float fx = std::clamp(gx - float(ix), 0.0f, 1.0f);
        const float fz = std::clamp(gz - float(iz), 0.0f, 1.0f);
        const std::array<float, 4> ws = {(1.0f - fx) * (1.0f - fz), fx * (1.0f - fz), fx * fz, (1.0f - fx) * fz};
        float wsum = 0.0f;
        for (int k = 0; k < 4; ++k) {
          const int16_t idx = tile.cells[ci][k];
          if (idx < 0 || size_t(idx) >= tile.probes.size()) continue;
          accum_probe_tod(tile.probes[size_t(idx)], k0, k1, tf, ws[k], out);
          wsum += ws[k];
        }
        if (wsum > 1e-4f) {
          const float inv = 1.0f / wsum;
          for (int ch = 0; ch < 3; ++ch)
            for (int b = 0; b < 4; ++b) out.c[ch][b] *= inv;
          out.valid = true;
          return true;
        }
      }
    }
  }
  // Fallback: nearest probe within 64 m.
  size_t best = SIZE_MAX;
  float best_d2 = 64.0f * 64.0f;
  for (size_t i = 0; i < tile.probes.size(); ++i) {
    const float dx = tile.probes[i].world_pos[0] - x;
    const float dz = tile.probes[i].world_pos[2] - z;
    const float d2 = dx * dx + dz * dz;
    if (d2 < best_d2) {
      best_d2 = d2;
      best = i;
    }
  }
  if (best == SIZE_MAX) return false;
  accum_probe_tod(tile.probes[best], k0, k1, tf, 1.0f, out);
  out.valid = true;
  return true;
}

std::array<float, 3> evaluate_sh_irradiance(const ShL1Rgb& sh, const std::array<float, 3>& n) {
  if (!sh.valid) return {0.0f, 0.0f, 0.0f};
  const float basis[4] = {kShBasisL0, -kShBasisL1 * n[1], kShBasisL1 * n[2], -kShBasisL1 * n[0]};
  std::array<float, 3> rgb{};
  for (int ch = 0; ch < 3; ++ch) {
    float v = 0.0f;
    for (int b = 0; b < 4; ++b) v += sh.c[ch][b] * basis[b];
    rgb[ch] = std::max(0.0f, v);
  }
  return rgb;
}

bool parse_sh_tile_world_xz(std::string_view name, int32_t& out_x, int32_t& out_z, bool& is_world_meters) {
  auto parse_int = [](std::string_view tok, int32_t& out) -> bool {
    if (tok.empty()) return false;
    char* end = nullptr;
    const std::string s(tok);
    const long v = std::strtol(s.c_str(), &end, 10);
    if (end != s.c_str() + s.size()) return false;
    out = int32_t(v);
    return true;
  };
  auto parse_axis = [&](std::string_view tok, char axis, int32_t& out) -> bool {
    if (tok.size() < 2u) return false;
    if (char(std::tolower(static_cast<unsigned char>(tok.back()))) != axis) return false;
    tok.remove_suffix(1u);
    int32_t sign = 1;
    if (!tok.empty() && (tok.front() == 'n' || tok.front() == 'N')) {
      sign = -1;
      tok.remove_prefix(1u);
    } else if (!tok.empty() && (tok.front() == 'p' || tok.front() == 'P')) {
      tok.remove_prefix(1u);
    }
    int32_t mag = 0;
    if (!parse_int(tok, mag)) return false;
    out = sign * mag;
    return true;
  };
  const size_t slash = name.find_last_of("/\\");
  const std::string_view base = (slash == std::string_view::npos) ? name : name.substr(slash + 1u);
  const size_t dot = base.rfind('.');
  const std::string_view stem = (dot == std::string_view::npos) ? base : base.substr(0, dot);
  const size_t us2 = stem.rfind('_');
  if (us2 == std::string_view::npos || us2 == 0u) return false;
  const size_t us1 = stem.rfind('_', us2 - 1u);
  if (us1 == std::string_view::npos) return false;
  const std::string_view tx_tok = stem.substr(us1 + 1u, us2 - us1 - 1u);
  const std::string_view tz_tok = stem.substr(us2 + 1u);
  if (parse_axis(tx_tok, 'x', out_x) && parse_axis(tz_tok, 'z', out_z)) {
    is_world_meters = true;
    return true;
  }
  auto parse_grid = [&](std::string_view tok, char axis, int32_t& out) -> bool {
    if (!tok.empty() && char(std::tolower(static_cast<unsigned char>(tok.front()))) == axis) tok.remove_prefix(1u);
    return parse_int(tok, out);
  };
  if (parse_grid(tx_tok, 'x', out_x) && parse_grid(tz_tok, 'z', out_z)) {
    is_world_meters = false;
    return true;
  }
  return false;
}

}  // namespace fh1
