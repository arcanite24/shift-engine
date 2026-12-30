// Guest-authoritative skidmark quad reconciliation (Vulkan-free).
#include "forzatech_skid_reconcile.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace shift::forzatech_render {
namespace {

constexpr float kMaxSkidEdgeM = 10.0f;
constexpr float kMaxSkidEdgeSq = kMaxSkidEdgeM * kMaxSkidEdgeM;

bool is_finite_quad(const ShiftSkidQuadState& q) {
  for (int i = 0; i < 4; ++i) {
    const auto& v = q.v[i];
    if (!std::isfinite(v.pos[0]) || !std::isfinite(v.pos[1]) || !std::isfinite(v.pos[2]) || !std::isfinite(v.u) ||
        !std::isfinite(v.v)) {
      return false;
    }
  }
  return true;
}

float dist_sq(const float a[3], const float b[3]) {
  const float dx = b[0] - a[0];
  const float dy = b[1] - a[1];
  const float dz = b[2] - a[2];
  return dx * dx + dy * dy + dz * dz;
}

bool edges_within_limit(const ShiftSkidQuadState& q) {
  return dist_sq(q.v[0].pos, q.v[1].pos) <= kMaxSkidEdgeSq && dist_sq(q.v[1].pos, q.v[2].pos) <= kMaxSkidEdgeSq &&
         dist_sq(q.v[2].pos, q.v[3].pos) <= kMaxSkidEdgeSq && dist_sq(q.v[3].pos, q.v[0].pos) <= kMaxSkidEdgeSq &&
         dist_sq(q.v[0].pos, q.v[2].pos) <= kMaxSkidEdgeSq;
}

std::array<float, 3> compute_upward_normal(const ShiftSkidQuadState& q) {
  const float e1[3] = {q.v[2].pos[0] - q.v[0].pos[0], q.v[2].pos[1] - q.v[0].pos[1], q.v[2].pos[2] - q.v[0].pos[2]};
  const float e2[3] = {q.v[1].pos[0] - q.v[0].pos[0], q.v[1].pos[1] - q.v[0].pos[1], q.v[1].pos[2] - q.v[0].pos[2]};
  float nx = e1[1] * e2[2] - e1[2] * e2[1];
  float ny = e1[2] * e2[0] - e1[0] * e2[2];
  float nz = e1[0] * e2[1] - e1[1] * e2[0];
  const float len2 = nx * nx + ny * ny + nz * nz;
  if (len2 <= 1e-10f) return {0.0f, 1.0f, 0.0f};
  const float inv = 1.0f / std::sqrt(len2);
  nx *= inv;
  ny *= inv;
  nz *= inv;
  if (ny < 0.0f) {
    nx = -nx;
    ny = -ny;
    nz = -nz;
  }
  return {nx, ny, nz};
}

world::SkidVertex make_vertex(const ShiftSkidVertexState& src, const std::array<float, 3>& n, int col) {
  world::SkidVertex dst{};
  // Preserve exact guest-computed world position (already ground-projected and lifted).
  dst.pos = {src.pos[0], src.pos[1], src.pos[2]};
  dst.normal = n;
  const float u_local = std::clamp(src.u * 4.0f - static_cast<float>(col), 0.0f, 1.0f);
  dst.uv = {u_local, src.v};
  // Unpack D3DCOLOR ARGB (0xAARRGGBB) -> RGBA8.
  dst.rgba = {
      static_cast<uint8_t>((src.argb >> 16u) & 0xFFu),
      static_cast<uint8_t>((src.argb >> 8u) & 0xFFu),
      static_cast<uint8_t>(src.argb & 0xFFu),
      static_cast<uint8_t>((src.argb >> 24u) & 0xFFu),
  };
  return dst;
}

}  // namespace

void reconcile_guest_skidmarks(const ShiftFrameDesc& frame, std::vector<world::SkidVertex>& out_asphalt_tris,
                               std::vector<world::SkidVertex>& out_rut_tris, SkidReconcileDiag* out_diag) {
  SkidReconcileDiag diag{};
  if ((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_SKIDMARKS) == 0u) {
    if (out_diag) *out_diag = diag;
    return;
  }
  out_asphalt_tris.clear();
  out_rut_tris.clear();
  if (!frame.skid_quads || frame.skid_quad_count == 0u) {
    if (out_diag) *out_diag = diag;
    return;
  }

  diag.input_quad_count = frame.skid_quad_count;
  const size_t want_asphalt = static_cast<size_t>(frame.skid_quad_count) * 6u;
  if (out_asphalt_tris.capacity() < want_asphalt) out_asphalt_tris.reserve(want_asphalt);
  const size_t want_rut = std::min<size_t>(frame.skid_quad_count, 256u) * 6u;
  if (out_rut_tris.capacity() < want_rut) out_rut_tris.reserve(want_rut);
  for (uint32_t i = 0u; i < frame.skid_quad_count; ++i) {
    const ShiftSkidQuadState& q = frame.skid_quads[i];
    if (!is_finite_quad(q) || !edges_within_limit(q)) {
      ++diag.rejected_quad_count;
      continue;
    }
    const std::array<float, 3> n = compute_upward_normal(q);
    const float avg_u = 0.25f * (q.v[0].u + q.v[1].u + q.v[2].u + q.v[3].u);
    const int col = std::clamp(static_cast<int>(std::floor(avg_u * 4.0f)), 0, 3);
    const world::SkidVertex sv0 = make_vertex(q.v[0], n, col);
    const world::SkidVertex sv1 = make_vertex(q.v[1], n, col);
    const world::SkidVertex sv2 = make_vertex(q.v[2], n, col);
    const world::SkidVertex sv3 = make_vertex(q.v[3], n, col);
    std::vector<world::SkidVertex>& dst = (col == 0) ? out_asphalt_tris : out_rut_tris;
    const size_t base = dst.size();
    dst.resize(base + 6u);
    world::SkidVertex* out = dst.data() + base;
    out[0] = sv0;
    out[1] = sv1;
    out[2] = sv2;
    out[3] = sv0;
    out[4] = sv2;
    out[5] = sv3;
    if (col == 0) {
      ++diag.asphalt_quad_count;
    } else {
      ++diag.rut_quad_count;
    }
  }
  if (out_diag) *out_diag = diag;
}

}  // namespace shift::forzatech_render
