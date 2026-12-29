// Pure unchanged-frame reconciliation cache predicates for ForzaTechWorldLife (Vulkan-free).
#pragma once

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "shift/forzatech_render_api.h"

namespace shift::forzatech_render {

struct GuestCrowdCacheKey {
  bool valid = false;
  uint64_t hash = 0u;
  uint32_t count = 0u;
};

// Returns true when guest crowd spectators must be reconciled into a new snapshot.
inline bool should_reconcile_guest_crowds(const GuestCrowdCacheKey& prev, uint64_t hash, uint32_t count) {
  return !prev.valid || prev.hash != hash || prev.count != count;
}

// Forces an immediate out-of-cadence crowd mesh rebuild only on structural changes
// (initial populate, spectator count changes, or empty transitions) so steady-state
// walker coordinate updates stay paced at 60 Hz instead of thrashing 7+ MiB at 300+ Hz.
inline bool should_force_crowd_rebuild(const GuestCrowdCacheKey& prev, uint32_t new_count) {
  return !prev.valid || prev.count != new_count || prev.count == 0u;
}

// 2-slot ping-pong snapshot pool so crowd layout updates reuse backing capacity
// without allocating a fresh vector while the worker holds the prior snapshot.
template <typename T>
class CrowdSnapshotPool {
 public:
  std::shared_ptr<std::vector<T>> acquire() {
    for (auto& slot : slots_) {
      if (!slot) {
        slot = std::make_shared<std::vector<T>>();
        return slot;
      }
      if (slot.use_count() == 1) return slot;
    }
    return std::make_shared<std::vector<T>>();
  }
  void reset() {
    slots_[0].reset();
    slots_[1].reset();
  }

 private:
  std::array<std::shared_ptr<std::vector<T>>, 2> slots_{};
};

// Avoids redundant empty->empty GPU spectator buffer pack calls.
inline bool should_upload_spectator_mesh(bool had_specs, size_t vert_count) {
  return vert_count > 0u || had_specs;
}

// Zero-allocation sub-phase timer logged only when update_and_push exceeds 3.0 ms.
struct WorldLifeTiming {
  using Clock = std::chrono::steady_clock;
  Clock::time_point enter = Clock::now();
  double k4 = 0.0, sm = 0.0, cr = 0.0, sk = 0.0, pt = 0.0, sp = 0.0, pg = 0.0, db = 0.0;
  size_t nv = 0u, ni = 0u;
  static double ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
  }
  void format(char* buf, size_t cap, double total) const {
    if (!buf || cap == 0u) return;
    std::snprintf(buf, cap, "wl=%.2f[k4=%.2f sm=%.2f cr=%.2f sk=%.2f pt=%.2f sp=%.2f pg=%.2f db=%.2f nv=%zu ni=%zu]",
                  total, k4, sm, cr, sk, pt, sp, pg, db, nv, ni);
  }
  void maybe_log(double thresh_ms = 3.0) const {
    const double total = ms(enter, Clock::now());
    if (total < thresh_ms) return;
    char msg[192]{};
    format(msg, sizeof(msg), total);
    std::fprintf(stderr, "forzatech_world_life: slow update_and_push %s\n", msg);
  }
};

struct GuestSkidCacheKey {
  bool dirty = true;
  uint64_t hash = 0u;
  uint32_t count = 0u;
};

// Returns true when guest skidmark quads must be rebuilt and uploaded to the GPU buffer.
inline bool should_reconcile_guest_skids(const GuestSkidCacheKey& prev, uint64_t hash, uint32_t count) {
  return prev.dirty || prev.hash != hash || prev.count != count;
}

struct GuestParticleCacheKey {
  bool dirty = true;
  bool had_particles = false;
  bool cockpit = false;
  uint64_t hash = 0u;
  uint32_t particle_count = 0u;
  uint32_t emitter_count = 0u;
  float near_plane = 0.0f;
  std::array<float, 3> eye{0.0f, 0.0f, 0.0f};
};

// Returns true when guest particles must be reconciled, alpha-sorted, and uploaded.
// Skips redundant CPU rebuilds + mapped-buffer rewrites when guest layout hash,
// counts, near/cockpit flags, and camera eye position are unchanged.
inline bool should_reconcile_guest_particles(const GuestParticleCacheKey& prev, uint64_t hash, uint32_t particle_count,
                                             uint32_t emitter_count, float near_plane, bool cockpit,
                                             const std::array<float, 3>& eye, float eye_move_thresh_m = 0.05f) {
  if (particle_count == 0u) return prev.dirty || prev.had_particles;
  if (prev.dirty || !prev.had_particles || hash == 0u || prev.hash != hash || prev.particle_count != particle_count ||
      prev.emitter_count != emitter_count || prev.near_plane != near_plane || prev.cockpit != cockpit) {
    return true;
  }
  const float dx = eye[0] - prev.eye[0];
  const float dy = eye[1] - prev.eye[1];
  const float dz = eye[2] - prev.eye[2];
  return (dx * dx + dy * dy + dz * dz) > (eye_move_thresh_m * eye_move_thresh_m);
}

inline GuestParticleCacheKey make_guest_particle_cache_key(bool any_particles, uint64_t hash, uint32_t particle_count,
                                                           uint32_t emitter_count, float near_plane, bool cockpit,
                                                           const std::array<float, 3>& eye) {
  return {false, any_particles, cockpit, hash, particle_count, emitter_count, near_plane, eye};
}

// Hashes only fields consumed by reconcile_runtime_pgeos() — intentionally omits unused
// ao.anim_time_s so static-pose animated props do not force 144 Hz set_pgeo_instances() rebuilds.
inline uint64_t hash_runtime_pgeo_state(const ShiftFrameDesc& frame) {
  uint64_t h = (uint64_t(frame.checkpoint_count) << 32) ^ uint64_t(frame.animated_object_count);
  auto mix = [&](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
  auto bits_f = [](float f) {
    uint32_t u = 0u;
    std::memcpy(&u, &f, 4);
    return u;
  };
  for (uint32_t i = 0u; frame.checkpoints && i < frame.checkpoint_count; ++i) {
    const auto& cp = frame.checkpoints[i];
    if (!cp.is_active) continue;
    mix(uint64_t(cp.is_finish) ^ (uint64_t(cp.indicator_count) << 8) ^ (uint64_t(bits_f(cp.heading_rad)) << 16));
    mix(uint64_t(std::llround(double(cp.indicator_a[0]) * 4.0)) ^
        (uint64_t(std::llround(double(cp.indicator_a[2]) * 4.0)) << 21));
    if (cp.indicator_count >= 2u) {
      mix(uint64_t(std::llround(double(cp.indicator_b[0]) * 4.0)) ^
          (uint64_t(std::llround(double(cp.indicator_b[2]) * 4.0)) << 21));
    }
  }
  for (uint32_t i = 0u; frame.animated_objects && i < frame.animated_object_count; ++i) {
    const auto& ao = frame.animated_objects[i];
    mix(ao.instance_id ^ (uint64_t(ao.flags) << 32) ^ (uint64_t(ao.mesh_group) << 40));
    mix(uint64_t(std::llround(ao.pos[0] * 16.0)) ^ (uint64_t(std::llround(ao.pos[1] * 16.0)) << 21) ^
        (uint64_t(std::llround(ao.pos[2] * 16.0)) << 42));
    mix(uint64_t(bits_f(ao.quat[0])) ^ (uint64_t(bits_f(ao.quat[1])) << 32));
    mix(uint64_t(bits_f(ao.quat[2])) ^ (uint64_t(bits_f(ao.quat[3])) << 32));
    mix(uint64_t(bits_f(ao.scale)) ^ (uint64_t(ao.kind) << 32));
    if ((ao.flags & SHIFT_ANIM_OBJ_FLAG_AFFINE_3X4) != 0u) {
      for (int k = 0; k < 9; ++k) mix(uint64_t(bits_f(ao.basis_3x3[k])) ^ uint64_t(k));
    }
    if ((ao.flags & SHIFT_ANIM_OBJ_FLAG_SKINNED) != 0u) {
      mix(uint64_t(ao.bone_offset) ^ (uint64_t(ao.bone_count) << 32));
    }
  }
  if (frame.anim_bones && frame.anim_bone_count > 0u) {
    mix(uint64_t(frame.anim_bone_count) ^ 0x51C1B0E5ull);
    const uint32_t step = (frame.anim_bone_count > 64u) ? (frame.anim_bone_count / 64u) : 1u;
    for (uint32_t bi = 0u; bi < frame.anim_bone_count; bi += step) {
      const auto& b = frame.anim_bones[bi];
      mix(uint64_t(bits_f(b.trans[0])) ^ (uint64_t(bits_f(b.trans[1])) << 32));
      mix(uint64_t(bits_f(b.trans[2])) ^ (uint64_t(b.rot_f16[0]) << 32) ^ (uint64_t(b.rot_f16[4]) << 48));
    }
  }
  return h;
}

// Refresh at 30 Hz only when checkpoints or non-exact-xform pulsing props (balloons/stage lights) exist.
inline bool should_refresh_pgeo_pulse(const ShiftFrameDesc& frame, float pulse_accum_s, bool rt_changed) {
  if (rt_changed) return true;
  if (pulse_accum_s < (1.0f / 30.0f)) return false;
  if (frame.checkpoints && frame.checkpoint_count > 0u) return true;
  for (uint32_t i = 0u; frame.animated_objects && i < frame.animated_object_count; ++i) {
    if ((frame.animated_objects[i].flags & SHIFT_ANIM_OBJ_FLAG_EXACT_XFORM) == 0u) return true;
  }
  return false;
}

}  // namespace shift::forzatech_render
