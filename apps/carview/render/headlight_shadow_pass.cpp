#include "render/headlight_shadow_pass.h"

#include <algorithm>
#include <cmath>

namespace carview::modern {
namespace {

std::array<float, 3> norm3(std::array<float, 3> v) {
  const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  return (l > 1e-6f) ? std::array<float, 3>{v[0] / l, v[1] / l, v[2] / l} : std::array<float, 3>{0.0f, 0.0f, 1.0f};
}

std::array<float, 3> cross3(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

float dot3(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

void mul4x4(const float a[16], const float b[16], float out[16]) {
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      float sum = 0.0f;
      for (int k = 0; k < 4; ++k) sum += a[k * 4 + row] * b[col * 4 + k];
      out[col * 4 + row] = sum;
    }
  }
}

}  // namespace

uint32_t max_headlight_shadow_casters(HeadlightShadowsQuality q) {
  switch (q) {
    case HeadlightShadowsQuality::kPlayerOnly:
      return 2u;
    case HeadlightShadowsQuality::kPlayerAndNearest:
      return 4u;
    case HeadlightShadowsQuality::kOff:
    default:
      return 0u;
  }
}

void build_headlight_spot_frustum_asym(const std::array<float, 3>& origin, const std::array<float, 3>& dir,
                                       const std::array<float, 3>& up_hint, float near_m, float far_m, float tan_x,
                                       float tan_y, float out_vp[16]) {
  const std::array<float, 3> fwd = norm3(dir);
  std::array<float, 3> up_ref = norm3(up_hint);
  if (std::fabs(dot3(fwd, up_ref)) > 0.96f) {
    up_ref =
        (std::fabs(fwd[1]) < 0.96f) ? std::array<float, 3>{0.0f, 1.0f, 0.0f} : std::array<float, 3>{1.0f, 0.0f, 0.0f};
  }
  const std::array<float, 3> right = norm3(cross3(up_ref, fwd));
  const std::array<float, 3> up = cross3(fwd, right);

  // Left-handed look-at view matrix (+Z forward along beam direction, NDC xy in [-1,1], z in [0,1]).
  float view[16]{};
  view[0] = right[0];
  view[4] = right[1];
  view[8] = right[2];
  view[12] = -dot3(right, origin);
  view[1] = up[0];
  view[5] = up[1];
  view[9] = up[2];
  view[13] = -dot3(up, origin);
  view[2] = fwd[0];
  view[6] = fwd[1];
  view[10] = fwd[2];
  view[14] = -dot3(fwd, origin);
  view[3] = 0.0f;
  view[7] = 0.0f;
  view[11] = 0.0f;
  view[15] = 1.0f;

  const float zn = std::clamp(near_m, 0.1f, 3.0f);
  const float zf = std::max(far_m, zn + 5.0f);
  const float tx = std::clamp(tan_x, 0.12f, 4.0f);
  const float ty = std::clamp(tan_y, 0.12f, 4.0f);
  float proj[16]{};
  proj[0] = 1.0f / tx;
  proj[5] = 1.0f / ty;
  proj[10] = zf / (zf - zn);
  proj[11] = 1.0f;
  proj[14] = (-zn * zf) / (zf - zn);

  mul4x4(proj, view, out_vp);
}

void build_headlight_spot_frustum(const HeadlightBeamDesc& beam, float near_m, float out_vp[16]) {
  const float fov = std::clamp(beam.fov_rad, 0.25f, 2.2f);
  const float t = std::tan(fov * 0.5f);
  build_headlight_spot_frustum_asym(beam.origin, beam.dir, {0.0f, 1.0f, 0.0f}, near_m, beam.range_m, t, t, out_vp);
}

std::vector<HeadlightSpotShadowTile> select_headlight_shadow_tiles(HeadlightShadowsQuality q,
                                                                   std::span<const HeadlightBeamDesc> beams,
                                                                   const std::array<float, 3>& eye_pos) {
  std::vector<HeadlightSpotShadowTile> out;
  const uint32_t cap = max_headlight_shadow_casters(q);
  if (cap == 0u || beams.empty()) return out;

  struct Candidate {
    uint32_t idx;
    bool is_player;
    float dist2;
  };
  std::vector<Candidate> cands;
  cands.reserve(beams.size());
  for (uint32_t i = 0; i < uint32_t(beams.size()); ++i) {
    if (beams[i].power <= 0.01f || beams[i].range_m <= 1.0f) continue;
    if (q == HeadlightShadowsQuality::kPlayerOnly && !beams[i].is_player) continue;
    const float dx = beams[i].origin[0] - eye_pos[0];
    const float dy = beams[i].origin[1] - eye_pos[1];
    const float dz = beams[i].origin[2] - eye_pos[2];
    cands.push_back({i, beams[i].is_player, dx * dx + dy * dy + dz * dz});
  }
  std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) {
    if (a.is_player != b.is_player) return a.is_player;
    return a.dist2 < b.dist2;
  });

  const uint32_t n = std::min<uint32_t>(cap, uint32_t(cands.size()));
  out.reserve(n);
  for (uint32_t slot = 0; slot < n; ++slot) {
    const uint32_t bi = cands[slot].idx;
    HeadlightSpotShadowTile tile{};
    tile.beam_index = bi;
    tile.tile_x = slot & 1u;
    tile.tile_y = (slot >> 1u) & 1u;
    tile.near_m = 0.35f;
    tile.far_m = std::max(beams[bi].range_m, 5.0f);
    build_headlight_spot_frustum(beams[bi], tile.near_m, tile.view_proj);
    out.push_back(tile);
  }
  return out;
}

float eval_headlight_spot_shadow_pcf(const HeadlightSpotShadowTile& tile, const std::array<float, 3>& world_pos,
                                     std::span<const float> tile_depth, uint32_t tile_res, float bias) {
  if (tile_res == 0u || tile_depth.size() < size_t(tile_res) * size_t(tile_res)) return 1.0f;
  const float* m = tile.view_proj;
  const float cx = m[0] * world_pos[0] + m[4] * world_pos[1] + m[8] * world_pos[2] + m[12];
  const float cy = m[1] * world_pos[0] + m[5] * world_pos[1] + m[9] * world_pos[2] + m[13];
  const float cz = m[2] * world_pos[0] + m[6] * world_pos[1] + m[10] * world_pos[2] + m[14];
  const float cw = m[3] * world_pos[0] + m[7] * world_pos[1] + m[11] * world_pos[2] + m[15];
  if (cw <= 1e-4f) return 1.0f;

  const float u = (cx / cw) * 0.5f + 0.5f;
  const float v = (cy / cw) * 0.5f + 0.5f;
  const float z = cz / cw;
  if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f || z <= 0.0f || z >= 1.0f) return 1.0f;

  const float fx = u * float(tile_res - 1u);
  const float fy = v * float(tile_res - 1u);
  const int x0 = std::clamp(int(std::floor(fx)), 0, int(tile_res - 1u));
  const int y0 = std::clamp(int(std::floor(fy)), 0, int(tile_res - 1u));
  const int x1 = std::min(x0 + 1, int(tile_res - 1u));
  const int y1 = std::min(y0 + 1, int(tile_res - 1u));
  const float ref_z = z - std::max(bias, 0.0f);

  float vis = 0.0f;
  vis += (ref_z <= tile_depth[size_t(y0) * tile_res + size_t(x0)]) ? 0.25f : 0.0f;
  vis += (ref_z <= tile_depth[size_t(y0) * tile_res + size_t(x1)]) ? 0.25f : 0.0f;
  vis += (ref_z <= tile_depth[size_t(y1) * tile_res + size_t(x0)]) ? 0.25f : 0.0f;
  vis += (ref_z <= tile_depth[size_t(y1) * tile_res + size_t(x1)]) ? 0.25f : 0.0f;
  return vis;
}

}  // namespace carview::modern
