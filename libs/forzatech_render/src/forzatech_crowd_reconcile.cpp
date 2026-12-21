// Guest-authoritative crowd spectator reconciliation & frustum helpers (Vulkan-free).
#include "forzatech_crowd_reconcile.h"

#include <algorithm>
#include <cmath>

namespace shift::forzatech_render {
namespace {

std::array<float, 4> normalize_plane(double a, double b, double c, double d) {
  const double len = std::sqrt(a * a + b * b + c * c);
  if (len <= 1e-12) return {0.0f, 0.0f, 0.0f, 0.0f};
  const double inv = 1.0 / len;
  return {float(a * inv), float(b * inv), float(c * inv), float(d * inv)};
}

}  // namespace

void reconcile_guest_crowds(const world::SpectatorCatalog& cat, const ShiftFrameDesc& frame, bool allow_extra,
                            std::vector<world::GuestCrowdSpectator>& out, CrowdReconcileDiag* out_diag) {
  CrowdReconcileDiag diag{};
  if ((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_CROWDS) != 0u) {
    out.clear();
  }
  if (!frame.crowd_spectators || frame.crowd_spectator_count == 0u) {
    if (out_diag) *out_diag = diag;
    return;
  }

  diag.input_count = frame.crowd_spectator_count;
  out.reserve(frame.crowd_spectator_count);
  const size_t n_classes = cat.crowdclasses.size();

  for (uint32_t i = 0u; i < frame.crowd_spectator_count; ++i) {
    const ShiftCrowdSpectatorState& src = frame.crowd_spectators[i];
    if (!std::isfinite(src.pos[0]) || !std::isfinite(src.pos[1]) || !std::isfinite(src.pos[2]) ||
        !std::isfinite(src.yaw_rad)) {
      continue;
    }
    if ((src.flags & SHIFT_CROWD_FLAG_EXTRA) != 0u && !allow_extra) {
      ++diag.extra_skipped_count;
      continue;
    }
    if (n_classes > 0u && size_t(src.crowd_class) >= n_classes) {
      ++diag.unresolved_class_count;
      continue;
    }
    world::GuestCrowdSpectator dst{};
    dst.pos = {src.pos[0], src.pos[1], src.pos[2]};
    dst.yaw_rad = src.yaw_rad;
    dst.has_scale = (src.flags & SHIFT_CROWD_FLAG_HAS_SCALE) != 0u && std::isfinite(src.scale) && src.scale > 0.25f;
    dst.scale = dst.has_scale ? src.scale : 1.0f;
    dst.crowd_class = src.crowd_class;
    dst.model_seed = src.model_seed;
    dst.is_walker = (src.flags & SHIFT_CROWD_FLAG_WALKER) != 0u;
    dst.lm_rgb = {src.lm_rgb[0], src.lm_rgb[1], src.lm_rgb[2]};
    if (dst.is_walker) ++diag.walker_count;
    out.push_back(dst);
    ++diag.accepted_count;
  }
  if (out_diag) *out_diag = diag;
}

world::SpectatorFrustum build_crowd_frustum_from_frame(const ShiftFrameDesc& frame, bool reverse_z,
                                                       float extra_margin_m) {
  world::SpectatorFrustum f{};
  const double* m = frame.view_proj_d;
  bool any_nz = false;
  for (int i = 0; i < 16; ++i) {
    if (!std::isfinite(m[i])) return f;
    if (m[i] != 0.0) any_nz = true;
  }
  if (!any_nz) return f;

  // Shift world-space column-major clip matrix to (origin_x, 0, origin_z) in double precision
  // so float plane evaluation has zero precision loss across Colorado's +/-5000 m coordinates.
  const double ox = frame.eye_d[0];
  const double oz = frame.eye_d[2];
  auto row_val = [&](int r, int c) -> double { return m[c * 4 + r]; };
  auto row_d = [&](int r) -> double { return row_val(r, 0) * ox + row_val(r, 2) * oz + row_val(r, 3); };

  const double r0x = row_val(0, 0), r0y = row_val(0, 1), r0z = row_val(0, 2), r0w = row_d(0);
  const double r1x = row_val(1, 0), r1y = row_val(1, 1), r1z = row_val(1, 2), r1w = row_d(1);
  const double r2x = row_val(2, 0), r2y = row_val(2, 1), r2z = row_val(2, 2), r2w = row_d(2);
  const double r3x = row_val(3, 0), r3y = row_val(3, 1), r3z = row_val(3, 2), r3w = row_d(3);

  f.planes[0] = normalize_plane(r3x + r0x, r3y + r0y, r3z + r0z, r3w + r0w);  // left
  f.planes[1] = normalize_plane(r3x - r0x, r3y - r0y, r3z - r0z, r3w - r0w);  // right
  f.planes[2] = normalize_plane(r3x + r1x, r3y + r1y, r3z + r1z, r3w + r1w);  // bottom
  f.planes[3] = normalize_plane(r3x - r1x, r3y - r1y, r3z - r1z, r3w - r1w);  // top
  // In-front plane for Vulkan clip depth [0, 1]: reverse_z uses far (z >= 0) or near (w - z >= 0).
  f.planes[4] =
      reverse_z ? normalize_plane(r3x - r2x, r3y - r2y, r3z - r2z, r3w - r2w) : normalize_plane(r2x, r2y, r2z, r2w);
  const float pad = std::max(0.0f, extra_margin_m);
  for (size_t i = 0u; i < 4u; ++i) f.planes[i][3] += pad;
  f.planes[4][3] += 4.0f;
  f.origin_x = ox;
  f.origin_z = oz;
  f.active = true;
  return f;
}

}  // namespace shift::forzatech_render
