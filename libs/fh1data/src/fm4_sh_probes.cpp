// FM4 per-ribbon L1 Spherical Harmonics probe grid (`<Track>_ribbon<NN>.sh`) parser & evaluator.
#include "fh1data/fm4_sh_probes.h"

#include <algorithm>
#include <cmath>

#include "fh1data/bytes.h"

namespace fh1 {
namespace {

ShL1Rgb sample_group_lateral(const Fm4RibbonShGroup& g, float lateral_key) {
  ShL1Rgb out{};
  if (g.probes.empty()) return out;
  out.valid = true;
  if (g.probes.size() == 1u || lateral_key <= g.probes.front().lateral_key) {
    out.c = g.probes.front().c;
    return out;
  }
  if (lateral_key >= g.probes.back().lateral_key) {
    out.c = g.probes.back().c;
    return out;
  }
  size_t hi = 1u;
  while (hi + 1u < g.probes.size() && g.probes[hi].lateral_key < lateral_key) ++hi;
  const auto& a = g.probes[hi - 1u];
  const auto& b = g.probes[hi];
  const float span = std::max(b.lateral_key - a.lateral_key, 1e-5f);
  const float t = std::clamp((lateral_key - a.lateral_key) / span, 0.0f, 1.0f);
  for (int ch = 0; ch < 3; ++ch) {
    for (int k = 0; k < 4; ++k) {
      out.c[ch][k] = a.c[ch][k] * (1.0f - t) + b.c[ch][k] * t;
    }
  }
  return out;
}

}  // namespace

bool parse_fm4_ribbon_sh(std::span<const uint8_t> data, Fm4RibbonShGrid& out, std::string* error) {
  out = {};
  auto fail = [&](const std::string& msg) {
    if (error) *error = msg;
    return false;
  };
  if (data.size() < 12u) return fail("fm4 ribbon sh truncated header");
  try {
    BeReader r(data, 0u);
    out.version = r.u32();
    const uint32_t raw_bands = r.u32();
    const uint32_t group_count = r.u32();
    if ((out.version != 2u && out.version != 4u) || raw_bands == 0u || raw_bands > 16u || group_count > 65536u) {
      return fail("fm4 ribbon sh header values out of range");
    }
    out.num_bands = std::min<uint32_t>(raw_bands, 4u);
    out.groups.resize(group_count);
    for (uint32_t g = 0; g < group_count; ++g) {
      auto& grp = out.groups[g];
      if (out.version == 2u) {
        grp.spline_dist_m = static_cast<uint16_t>(std::min<uint32_t>(r.u32(), 65535u));
        grp.slice_index = 0u;
      } else {
        grp.spline_dist_m = r.u16();
        grp.slice_index = r.u16();
      }
      const uint32_t probe_cnt = r.u32();
      const size_t probe_bytes = 4u + size_t(raw_bands) * 12u;
      if (probe_cnt > 4096u || r.remaining() < size_t(probe_cnt) * probe_bytes) {
        return fail("fm4 ribbon sh truncated group " + std::to_string(g));
      }
      grp.probes.resize(probe_cnt);
      for (uint32_t p = 0; p < probe_cnt; ++p) {
        auto& pr = grp.probes[p];
        pr.lateral_key = r.f32();
        for (int ch = 0; ch < 3; ++ch) {
          for (uint32_t b = 0; b < raw_bands; ++b) {
            const float val = r.f32();
            if (b < 4u) pr.c[ch][b] = std::isfinite(val) ? val : 0.0f;
          }
        }
      }
    }
    return !out.groups.empty();
  } catch (const FormatError& e) {
    return fail(e.what());
  }
}

bool sample_fm4_ribbon_sh(const Fm4RibbonShGrid& grid, float dist_m, float lateral_key, ShL1Rgb& out) {
  out = {};
  if (grid.groups.empty()) return false;
  if (grid.groups.size() == 1u || dist_m <= static_cast<float>(grid.groups.front().spline_dist_m)) {
    out = sample_group_lateral(grid.groups.front(), lateral_key);
    return out.valid;
  }
  if (dist_m >= static_cast<float>(grid.groups.back().spline_dist_m)) {
    out = sample_group_lateral(grid.groups.back(), lateral_key);
    return out.valid;
  }
  size_t hi = 1u;
  while (hi + 1u < grid.groups.size() && static_cast<float>(grid.groups[hi].spline_dist_m) < dist_m) ++hi;
  const auto& g0 = grid.groups[hi - 1u];
  const auto& g1 = grid.groups[hi];
  const ShL1Rgb s0 = sample_group_lateral(g0, lateral_key);
  const ShL1Rgb s1 = sample_group_lateral(g1, lateral_key);
  if (!s0.valid && !s1.valid) return false;
  if (!s0.valid) {
    out = s1;
    return true;
  }
  if (!s1.valid) {
    out = s0;
    return true;
  }
  const float d0 = static_cast<float>(g0.spline_dist_m);
  const float d1 = static_cast<float>(g1.spline_dist_m);
  const float t = std::clamp((dist_m - d0) / std::max(d1 - d0, 1e-4f), 0.0f, 1.0f);
  for (int ch = 0; ch < 3; ++ch) {
    for (int k = 0; k < 4; ++k) {
      out.c[ch][k] = s0.c[ch][k] * (1.0f - t) + s1.c[ch][k] * t;
    }
  }
  out.valid = true;
  return true;
}

}  // namespace fh1
