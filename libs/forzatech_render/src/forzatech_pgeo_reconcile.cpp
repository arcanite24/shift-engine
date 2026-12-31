// Guest-authoritative animated `.pgeo` instance reconciliation (Vulkan-free).
#include "forzatech_pgeo_reconcile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "shift/core/string_utils.h"

namespace shift::forzatech_render {

namespace {

struct CachedPgeoMeta {
  std::string name;
  size_t submesh_count = 0u;
  float cx = 0.0f, cy = 0.0f, cz = 0.0f;
  float c_len = 0.0f;
  float height = 1.0f;
  uint64_t name_hash = 0u;
};

const CachedPgeoMeta& cached_pgeo_meta(const world::AnimatedPgeoObject& obj) {
  thread_local std::unordered_map<const world::AnimatedPgeoObject*, CachedPgeoMeta> meta_cache;
  if (const auto it = meta_cache.find(&obj);
      it != meta_cache.end() && it->second.name == obj.name && it->second.submesh_count == obj.submeshes.size()) {
    return it->second;
  }
  std::array<float, 3> vmin{1e9f, 1e9f, 1e9f};
  std::array<float, 3> vmax{-1e9f, -1e9f, -1e9f};
  bool any = false;
  for (const auto& sm : obj.submeshes) {
    if (sm.vertices.empty()) continue;
    any = true;
    for (int a = 0; a < 3; ++a) {
      vmin[size_t(a)] = std::min(vmin[size_t(a)], sm.box_min[size_t(a)]);
      vmax[size_t(a)] = std::max(vmax[size_t(a)], sm.box_max[size_t(a)]);
    }
  }
  if (!any) {
    vmin = {0.0f, 0.0f, 0.0f};
    vmax = {0.0f, 1.0f, 0.0f};
  }
  CachedPgeoMeta m{};
  m.name = obj.name;
  m.submesh_count = obj.submeshes.size();
  m.cx = 0.5f * (vmin[0] + vmax[0]);
  m.cy = 0.5f * (vmin[1] + vmax[1]);
  m.cz = 0.5f * (vmin[2] + vmax[2]);
  m.c_len = std::sqrt(m.cx * m.cx + m.cy * m.cy + m.cz * m.cz);
  m.height = std::max(vmax[1] - vmin[1], 1.0f);
  uint64_t h = 14695981039346656037ull;
  for (unsigned char c : obj.name) {
    h ^= uint64_t(c);
    h *= 1099511628211ull;
  }
  m.name_hash = h;
  if (meta_cache.size() > 1024u) meta_cache.clear();
  auto [it, _] = meta_cache.insert_or_assign(&obj, std::move(m));
  return it->second;
}

bool is_gameplay_checkpoint_laser_name(std::string_view name) {
  return shift::core::icontains_ascii(name, "gply_laser_checkpoint") ||
         shift::core::icontains_ascii(name, "gply_final_laser");
}

void emit_runtime_pgeo_quat(const world::AnimatedPgeoObject* obj, double px, double py, double pz,
                            const float quat_xyzw[4], float scale, const std::array<uint8_t, 3>& rgb, bool is_beam,
                            uint64_t vkey_base, float real_t, std::vector<world::AnimatedPgeoInstance>& out,
                            int32_t filter_mesh_group = -1, bool exact_xform = false,
                            const float* affine_basis_3x3 = nullptr, uint64_t instance_id = 0u,
                            const void* skin_bones = nullptr, uint16_t skin_bone_count = 0u) {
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

  const CachedPgeoMeta& meta = cached_pgeo_meta(*obj);
  const float vtx_cx = meta.cx, vtx_cy = meta.cy, vtx_cz = meta.cz;
  const float vtx_c_len = meta.c_len;
  const float vtx_h = meta.height;
  const float pulse_val = 0.88f + 0.12f * std::sin(real_t * 6.0f);

  double tx = px, ty = py, tz = pz;
  if (!is_beam && !exact_xform && vtx_c_len > 10.0f) {
    tx -= double(m00 * vtx_cx + m01 * vtx_cy + m02 * vtx_cz);
    ty -= double(m10 * vtx_cx + m11 * vtx_cy + m12 * vtx_cz);
    tz -= double(m20 * vtx_cx + m21 * vtx_cy + m22 * vtx_cz);
  }

  const bool is_gameplay_laser = is_beam || is_gameplay_checkpoint_laser_name(obj->name);
  bool has_explicit_beam_submesh = false;
  for (const auto& sm : obj->submeshes) {
    if (sm.additive_beam) {
      has_explicit_beam_submesh = true;
      break;
    }
  }
  for (size_t si = 0; si < obj->submeshes.size(); ++si) {
    if (filter_mesh_group >= 0 && obj->submeshes[si].mesh_group != filter_mesh_group) continue;
    const bool sub_is_beam = obj->submeshes[si].additive_beam || (is_beam && !has_explicit_beam_submesh);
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
    inst.pulse = pulse_val;
    inst.category = sub_is_beam ? world::AnimatedPgeoCategory::kStageLight : obj->category;
    inst.is_stage_light_beam = sub_is_beam;
    inst.is_daytime_beam = sub_is_beam && is_gameplay_laser;
    inst.variant_key = vkey_base ^ uint64_t(si);
    inst.instance_id = instance_id;
    if (obj->submeshes[si].is_skinned && skin_bones && skin_bone_count > 0u) {
      inst.skin_bones = skin_bones;
      inst.skin_bone_count = skin_bone_count;
    }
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

struct SvHash {
  using is_transparent = void;
  size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
  size_t operator()(const std::string& s) const noexcept { return std::hash<std::string_view>{}(s); }
};
struct SvEq {
  using is_transparent = void;
  bool operator()(std::string_view a, std::string_view b) const noexcept { return a == b; }
};

struct PgeoLookupCache {
  const world::AnimatedPgeoObject* data_ptr = nullptr;
  size_t count = 0u;
  std::unordered_map<std::string, const world::AnimatedPgeoObject*, SvHash, SvEq> exact;
  std::unordered_map<std::string, const world::AnimatedPgeoObject*, SvHash, SvEq> query_memo;

  void sync(const world::SpectatorCatalog& cat) {
    const auto* ptr = cat.pgeo_objects.data();
    const size_t n = cat.pgeo_objects.size();
    if (ptr == data_ptr && n == count) return;
    data_ptr = ptr;
    count = n;
    exact.clear();
    query_memo.clear();
    exact.reserve(n * 2u + 8u);
    auto add_key = [&](const std::string& raw, const world::AnimatedPgeoObject* obj) {
      if (raw.empty() || obj->submeshes.empty()) return;
      std::string lo = raw;
      for (char& c : lo) c = (c >= 'A' && c <= 'Z') ? char(c + ('a' - 'A')) : c;
      exact.emplace(std::move(lo), obj);
    };
    for (const auto& obj : cat.pgeo_objects) {
      add_key(obj.name, &obj);
      add_key(obj.file_stem, &obj);
    }
  }

  const world::AnimatedPgeoObject* resolve(const world::SpectatorCatalog& cat, std::string_view clean) {
    sync(cat);
    char stack_buf[128];
    std::string heap_buf;
    std::string_view lo;
    if (clean.size() <= sizeof(stack_buf)) {
      for (size_t i = 0; i < clean.size(); ++i) {
        const char c = clean[i];
        stack_buf[i] = (c >= 'A' && c <= 'Z') ? char(c + ('a' - 'A')) : c;
      }
      lo = std::string_view(stack_buf, clean.size());
    } else {
      heap_buf.assign(clean);
      for (char& c : heap_buf) c = (c >= 'A' && c <= 'Z') ? char(c + ('a' - 'A')) : c;
      lo = heap_buf;
    }
    if (const auto it = exact.find(lo); it != exact.end()) return it->second;
    if (lo.size() > 5u && lo.substr(0u, 5u) == "anim_") {
      std::string_view stripped = lo.substr(5u);
      if (const auto it = exact.find(stripped); it != exact.end()) return it->second;
      while (!stripped.empty() && stripped.back() >= '0' && stripped.back() <= '9') {
        stripped.remove_suffix(1u);
        if (const auto it = exact.find(stripped); it != exact.end()) return it->second;
      }
    }
    if (const auto it = query_memo.find(lo); it != query_memo.end()) return it->second;
    const std::string key(lo);
    const auto* obj = cat.find_pgeo(key);
    const auto* valid = (obj && !obj->submeshes.empty()) ? obj : nullptr;
    query_memo.emplace(key, valid);
    return valid;
  }
};

struct CheckpointHeightCache {
  const drive::Ground* ground = nullptr;
  std::unordered_map<uint64_t, double> heights;

  double resolve(const drive::Ground* g, double x, double z) {
    if (!g) return 0.0;
    if (g != ground) {
      ground = g;
      heights.clear();
    }
    const uint64_t kx = static_cast<uint64_t>(static_cast<int64_t>(std::llround(x * 4.0)));
    const uint64_t kz = static_cast<uint64_t>(static_cast<int64_t>(std::llround(z * 4.0)));
    const uint64_t key = (kx << 32) ^ (kz & 0xFFFFFFFFull);
    if (const auto it = heights.find(key); it != heights.end()) return it->second;
    double py = 0.0;
    drive::Hit h{};
    if (g->raycast({x, 2000.0, z}, {0.0, -1.0, 0.0}, 4000.0, h)) py = 2000.0 - h.distance;
    if (heights.size() > 512u) heights.clear();
    heights.emplace(key, py);
    return py;
  }
};

}  // namespace

const world::AnimatedPgeoObject* resolve_animated_object_pgeo(const world::SpectatorCatalog& cat,
                                                              const ShiftAnimatedObjectState& ao) {
  // When an explicit pgeo_name is supplied by the guest, never silently substitute a
  // different asset via `ao.kind` if the requested `.pgeo` is missing.
  if (ao.pgeo_name[0] != '\0') {
    const void* nul = std::memchr(ao.pgeo_name, '\0', sizeof(ao.pgeo_name));
    const size_t n = nul ? size_t(static_cast<const char*>(nul) - ao.pgeo_name) : sizeof(ao.pgeo_name);
    std::string_view clean(ao.pgeo_name, n);
    if (shift::core::iends_with_ascii(clean, ".pgeo")) clean.remove_suffix(5u);
    if (clean.empty()) return nullptr;
    thread_local PgeoLookupCache cache;
    return cache.resolve(cat, clean);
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
  bool has_guest_checkpoint_laser = false;
  if (frame.animated_objects && frame.animated_object_count > 0u) {
    for (uint32_t i = 0; i < frame.animated_object_count; ++i) {
      const auto& ao = frame.animated_objects[i];
      if (ao.pgeo_name[0] != '\0' && is_gameplay_checkpoint_laser_name(ao.pgeo_name)) {
        has_guest_checkpoint_laser = true;
        break;
      }
    }
  }
  if (!has_guest_checkpoint_laser && frame.checkpoints && frame.checkpoint_count > 0u) {
    thread_local PgeoLookupCache cp_cache;
    thread_local CheckpointHeightCache cp_heights;
    const auto* cp_obj = cp_cache.resolve(cat, "anim_gply_laser_checkpoint");
    const auto* fin_obj = cp_cache.resolve(cat, "anim_gply_final_laser");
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
        if (ground && std::fabs(py) < 0.01) py = cp_heights.resolve(ground, double(pt[0]), double(pt[2]));
        emit_runtime_pgeo_quat(obj, double(pt[0]), py, double(pt[2]), cp_q, 1.0f, rgb, true,
                               0xCA00000000000000ull + (cp.is_finish ? 256ull : 0ull), frame.real_time_sec, out);
      }
    }
  }
  if (frame.animated_objects && frame.animated_object_count > 0u) {
    if (!auth_guest) {
      // Non-authoritative fallback (standalone/unbridged): only replace exact object matches,
      // never wipe entire categories map-wide via `live_cat_mask`.
      thread_local std::unordered_set<const world::AnimatedPgeoObject*> live_objs;
      live_objs.clear();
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
      const bool is_skinned_ao = (ao.flags & SHIFT_ANIM_OBJ_FLAG_SKINNED) != 0u && frame.anim_bones != nullptr &&
                                 ao.bone_count > 0u &&
                                 uint64_t(ao.bone_offset) + uint64_t(ao.bone_count) <= uint64_t(frame.anim_bone_count);
      const void* skin_bones = is_skinned_ao ? static_cast<const void*>(frame.anim_bones + ao.bone_offset) : nullptr;
      const uint16_t skin_bc = is_skinned_ao ? ao.bone_count : 0u;
      // Share static geometry/texture GPU entries by `(obj, submesh_index)` for both rigid and
      // skinned `.pgeo` assets; dynamic skinned VBs are keyed separately by `(instance_id, submesh)`.
      const uint64_t vkey_base = 0xCB00000000000000ull ^ ((cached_pgeo_meta(*obj).name_hash & 0xFFFFFFFFull) << 16);
      emit_runtime_pgeo_quat(obj, ao.pos[0], ao.pos[1], ao.pos[2], ao.quat, sc, {235, 235, 235}, false, vkey_base,
                             frame.real_time_sec, out, filter_mg, exact_xf, affine_b, ao.instance_id, skin_bones,
                             skin_bc);
    }
  }
}

}  // namespace shift::forzatech_render
