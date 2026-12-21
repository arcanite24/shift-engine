// Guest-authoritative animated `.pgeo` instance reconciliation (Vulkan-free).
#include "forzatech_pgeo_reconcile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <string>
#include <unordered_set>

#include "shift/core/string_utils.h"

namespace shift::forzatech_render {

namespace {

void compute_submesh_union_bounds(const world::AnimatedPgeoObject& obj, std::array<float, 3>& out_min,
                                  std::array<float, 3>& out_max) {
  out_min = {1e9f, 1e9f, 1e9f};
  out_max = {-1e9f, -1e9f, -1e9f};
  bool any = false;
  for (const auto& sm : obj.submeshes) {
    if (sm.vertices.empty()) continue;
    any = true;
    for (int a = 0; a < 3; ++a) {
      out_min[size_t(a)] = std::min(out_min[size_t(a)], sm.box_min[size_t(a)]);
      out_max[size_t(a)] = std::max(out_max[size_t(a)], sm.box_max[size_t(a)]);
    }
  }
  if (!any) {
    out_min = {0.0f, 0.0f, 0.0f};
    out_max = {0.0f, 1.0f, 0.0f};
  }
}

void emit_runtime_pgeo_quat(const world::AnimatedPgeoObject* obj, double px, double py, double pz,
                            const float quat_xyzw[4], float scale, const std::array<uint8_t, 3>& rgb, bool is_beam,
                            uint64_t vkey_base, float real_t, std::vector<world::AnimatedPgeoInstance>& out,
                            int32_t filter_mesh_group = -1, bool exact_xform = false,
                            const float* affine_basis_3x3 = nullptr, uint64_t instance_id = 0u) {
  if (!obj || obj->submeshes.empty()) return;
  float m00, m10, m20, m01, m11, m21, m02, m12, m22;
  if (affine_basis_3x3) {
    // Exact row-vector local X,Y,Z axes in world space (preserves det < 0 reflections & non-uniform scale).
    m00 = affine_basis_3x3[0];
    m10 = affine_basis_3x3[1];
    m20 = affine_basis_3x3[2];
    m01 = affine_basis_3x3[3];
    m11 = affine_basis_3x3[4];
    m21 = affine_basis_3x3[5];
    m02 = affine_basis_3x3[6];
    m12 = affine_basis_3x3[7];
    m22 = affine_basis_3x3[8];
  } else {
    float qx = quat_xyzw[0], qy = quat_xyzw[1], qz = quat_xyzw[2], qw = quat_xyzw[3];
    const float qlen2 = qx * qx + qy * qy + qz * qz + qw * qw;
    if (qlen2 > 1e-8f && std::isfinite(qlen2)) {
      const float inv = 1.0f / std::sqrt(qlen2);
      qx *= inv;
      qy *= inv;
      qz *= inv;
      qw *= inv;
    } else {
      qx = qy = qz = 0.0f;
      qw = 1.0f;
    }
    const float xx = qx * qx, yy = qy * qy, zz = qz * qz;
    const float xy = qx * qy, xz = qx * qz, yz = qy * qz;
    const float wx = qw * qx, wy = qw * qy, wz = qw * qz;
    m00 = (1.0f - 2.0f * (yy + zz)) * scale;
    m10 = (2.0f * (xy + wz)) * scale;
    m20 = (2.0f * (xz - wy)) * scale;
    m01 = (2.0f * (xy - wz)) * scale;
    m11 = (1.0f - 2.0f * (xx + zz)) * scale;
    m21 = (2.0f * (yz + wx)) * scale;
    m02 = (2.0f * (xz + wy)) * scale;
    m12 = (2.0f * (yz - wx)) * scale;
    m22 = (1.0f - 2.0f * (xx + yy)) * scale;
  }

  std::array<float, 3> vmin{}, vmax{};
  compute_submesh_union_bounds(*obj, vmin, vmax);
  const float vtx_cx = 0.5f * (vmin[0] + vmax[0]);
  const float vtx_cy = 0.5f * (vmin[1] + vmax[1]);
  const float vtx_cz = 0.5f * (vmin[2] + vmax[2]);
  const float vtx_c_len = std::sqrt(vtx_cx * vtx_cx + vtx_cy * vtx_cy + vtx_cz * vtx_cz);
  const float vtx_h = std::max(vmax[1] - vmin[1], 1.0f);

  double tx = px, ty = py, tz = pz;
  if (!is_beam && !exact_xform && vtx_c_len > 10.0f) {
    tx -= double(m00 * vtx_cx + m01 * vtx_cy + m02 * vtx_cz);
    ty -= double(m10 * vtx_cx + m11 * vtx_cy + m12 * vtx_cz);
    tz -= double(m20 * vtx_cx + m21 * vtx_cy + m22 * vtx_cz);
  }

  for (size_t si = 0; si < obj->submeshes.size(); ++si) {
    if (filter_mesh_group >= 0 && obj->submeshes[si].mesh_group != filter_mesh_group) continue;
    world::AnimatedPgeoInstance inst{};
    inst.obj = obj;
    inst.submesh_index = si;
    inst.model[0] = m00;
    inst.model[1] = m10;
    inst.model[2] = m20;
    inst.model[4] = m01;
    inst.model[5] = m11;
    inst.model[6] = m21;
    inst.model[8] = m02;
    inst.model[9] = m12;
    inst.model[10] = m22;
    inst.model[12] = float(tx);
    inst.model[13] = float(ty);
    inst.model[14] = float(tz);
    inst.model[15] = 1.0f;
    inst.primary_rgb = rgb;
    inst.secondary_rgb = rgb;
    inst.accent_rgb = rgb;
    inst.bounds_center = {0.0f, 0.0f, 0.0f};
    inst.bounds_height = vtx_h;
    inst.pulse = 0.88f + 0.12f * std::sin(real_t * 6.0f);
    inst.category = is_beam ? world::AnimatedPgeoCategory::kStageLight : obj->category;
    inst.is_stage_light_beam =
        is_beam || (obj->category == world::AnimatedPgeoCategory::kStageLight && obj->submeshes[si].alpha_blend);
    inst.variant_key = vkey_base ^ uint64_t(si);
    inst.instance_id = instance_id;
    out.push_back(inst);
  }
}

const world::AnimatedPgeoObject* find_pgeo_candidates(const world::SpectatorCatalog& cat,
                                                      std::initializer_list<const char*> cands) {
  for (const char* name : cands) {
    if (const auto* obj = cat.find_pgeo(name); obj && !obj->submeshes.empty()) return obj;
  }
  return nullptr;
}

uint64_t fnv1a_64(const std::string& s) {
  uint64_t h = 14695981039346656037ull;
  for (unsigned char c : s) {
    h ^= uint64_t(c);
    h *= 1099511628211ull;
  }
  return h;
}

}  // namespace

const world::AnimatedPgeoObject* resolve_animated_object_pgeo(const world::SpectatorCatalog& cat,
                                                              const ShiftAnimatedObjectState& ao) {
  // When an explicit pgeo_name is supplied by the guest, never silently substitute a
  // different asset via `ao.kind` if the requested `.pgeo` is missing.
  if (ao.pgeo_name[0] != '\0') {
    const void* nul = std::memchr(ao.pgeo_name, '\0', sizeof(ao.pgeo_name));
    const size_t n = nul ? size_t(static_cast<const char*>(nul) - ao.pgeo_name) : sizeof(ao.pgeo_name);
    std::string clean(ao.pgeo_name, n);
    if (shift::core::iends_with_ascii(clean, ".pgeo")) clean.resize(clean.size() - 5u);
    if (clean.empty()) return nullptr;
    const auto* obj = cat.find_pgeo(clean);
    return (obj && !obj->submeshes.empty()) ? obj : nullptr;
  }
  switch (ao.kind) {
    case 1u:
      return find_pgeo_candidates(cat, {"helicopter_race_2", "helicopter_race", "helicopter"});
    case 2u:
      return find_pgeo_candidates(cat, {"biplanestearmanhrzn", "biplane_race", "biplane"});
    case 3u:
      return find_pgeo_candidates(cat, {"timed_event_test_animation", "p51", "mustang"});
    case 4u:
      return find_pgeo_candidates(cat, {"balloon_race", "balloon"});
    default:
      return nullptr;
  }
}

void reconcile_runtime_pgeos(const world::SpectatorCatalog& cat, const ShiftFrameDesc& frame,
                             const drive::Ground* ground, std::vector<world::AnimatedPgeoInstance>& out) {
  const bool auth_guest = (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_ANIM_PGEO) != 0u;
  if (auth_guest) {
    out.clear();
  }
  if (frame.checkpoints && frame.checkpoint_count > 0u) {
    const auto* cp_obj = cat.find_pgeo("anim_gply_laser_checkpoint");
    const auto* fin_obj = cat.find_pgeo("anim_gply_final_laser");
    for (uint32_t i = 0; i < frame.checkpoint_count; ++i) {
      const ShiftCheckpointState& cp = frame.checkpoints[i];
      if (!cp.is_active) continue;
      const auto* obj = (cp.is_finish && fin_obj) ? fin_obj : cp_obj;
      const std::array<uint8_t, 3> rgb =
          cp.is_finish ? std::array<uint8_t, 3>{255, 64, 48} : std::array<uint8_t, 3>{255, 178, 36};
      const float cp_q[4] = {0.0f, std::sin(0.5f * cp.heading_rad), 0.0f, std::cos(0.5f * cp.heading_rad)};
      const uint32_t n_ind = (cp.indicator_count >= 2u) ? 2u : 1u;
      for (uint32_t b = 0; b < n_ind; ++b) {
        const float* pt = (b == 0u) ? cp.indicator_a : cp.indicator_b;
        double py = double(pt[1]);
        if (ground && std::fabs(py) < 0.01) {
          drive::Hit h{};
          if (ground->raycast({double(pt[0]), 2000.0, double(pt[2])}, {0.0, -1.0, 0.0}, 4000.0, h))
            py = 2000.0 - h.distance;
        }
        emit_runtime_pgeo_quat(obj, double(pt[0]), py, double(pt[2]), cp_q, 1.0f, rgb, true,
                               0xCA00000000000000ull + (cp.is_finish ? 256ull : 0ull), frame.real_time_sec, out);
      }
    }
  }
  if (frame.animated_objects && frame.animated_object_count > 0u) {
    if (!auth_guest) {
      // Non-authoritative fallback (standalone/unbridged): only replace exact object matches,
      // never wipe entire categories map-wide via `live_cat_mask`.
      std::unordered_set<const world::AnimatedPgeoObject*> live_objs;
      for (uint32_t i = 0; i < frame.animated_object_count; ++i) {
        const auto& ao = frame.animated_objects[i];
        if ((ao.flags & SHIFT_ANIM_OBJ_FLAG_EXACT_XFORM) == 0u) continue;
        if (const auto* obj = resolve_animated_object_pgeo(cat, ao)) live_objs.insert(obj);
      }
      if (!live_objs.empty()) {
        out.erase(std::remove_if(out.begin(), out.end(),
                                 [&](const world::AnimatedPgeoInstance& inst) {
                                   return inst.obj && live_objs.count(inst.obj) != 0u;
                                 }),
                  out.end());
      }
    }
    for (uint32_t i = 0; i < frame.animated_object_count; ++i) {
      const auto& ao = frame.animated_objects[i];
      const auto* obj = resolve_animated_object_pgeo(cat, ao);
      if (!obj) continue;
      const float sc = (ao.scale > 1e-3f && ao.scale < 50.0f) ? ao.scale : 1.0f;
      const int32_t filter_mg = (ao.flags & SHIFT_ANIM_OBJ_FLAG_MESH_GROUP) ? int32_t(ao.mesh_group) : -1;
      const bool exact_xf = (ao.flags & SHIFT_ANIM_OBJ_FLAG_EXACT_XFORM) != 0u;
      const float* affine_b = (ao.flags & SHIFT_ANIM_OBJ_FLAG_AFFINE_3X4) ? ao.basis_3x3 : nullptr;
      const uint64_t vkey_base = 0xCB00000000000000ull ^ ((fnv1a_64(obj->name) & 0xFFFFFFFFull) << 16);
      emit_runtime_pgeo_quat(obj, ao.pos[0], ao.pos[1], ao.pos[2], ao.quat, sc, {235, 235, 235}, false, vkey_base,
                             frame.real_time_sec, out, filter_mg, exact_xf, affine_b, ao.instance_id);
    }
  }
}

}  // namespace shift::forzatech_render
