// Guest-authoritative Havok smashable sync, surface-aware collision/scrape VFX, and world VFX triggers.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <future>
#include <mutex>
#include <vector>

#include "fh1data/world_texture.h"
#include "fh1data/xds.h"
#include "forzatech_context_internal.h"
#include "forzatech_world_life.h"
#include "render/scene_host.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"
#include "showroom.h"
#include "world/airwalker_anim.h"
#include "world/smashables_external.h"

namespace shift::forzatech_render {

namespace {
bool hidden_obj_matches(const ShiftHiddenWorldObject& a, const ShiftHiddenWorldObject& b) {
  if (a.rmb_member_filter != b.rmb_member_filter || a.persistent != b.persistent) return false;
  const float dx = a.pos[0] - b.pos[0], dy = a.pos[1] - b.pos[1], dz = a.pos[2] - b.pos[2];
  return (dx * dx + dz * dz <= 0.25f * 0.25f) && (std::fabs(dy) <= 0.5f);
}
struct AirwalkerDecodeState {
  std::mutex mu;
  std::future<std::shared_ptr<carview::WorldTextureData>> future;
  bool in_flight = false;
  bool done = false;
  const shift::vfs::VirtualFileSystem* last_vfs = nullptr;
};

AirwalkerDecodeState& airwalker_decode_state() {
  static AirwalkerDecodeState s;
  return s;
}

std::shared_ptr<carview::WorldTextureData> decode_airwalker_texture_async(const shift::vfs::VirtualFileSystem* vfs) {
  if (!vfs) return nullptr;
  shift::vfs::StreamingZipArchive sz;
  if (!sz.open(*vfs, "media/animatedobjects.zip", nullptr)) return nullptr;
  std::vector<uint8_t> raw;
  for (const auto& m : sz.list_members_with_suffix(".xds")) {
    const std::string lo = shift::core::lower_ascii(m);
    if (lo == "obj_fest_airdancer.xds" || lo.ends_with("/obj_fest_airdancer.xds") ||
        lo.ends_with("\\obj_fest_airdancer.xds")) {
      if (sz.read_member(m, raw) && !raw.empty()) break;
    }
  }
  auto xr = !raw.empty() ? fh1::decode_xds(raw, false) : fh1::XdsResult{};
  if (xr.levels.empty() || xr.levels[0].width == 0 || xr.levels[0].height == 0 ||
      xr.levels[0].rgba.size() != size_t(xr.levels[0].width) * xr.levels[0].height * 4u) {
    return nullptr;
  }
  auto d = std::make_shared<carview::WorldTextureData>();
  d->record = world::kAirwalkerTexRecord;
  d->srgb = true;
  d->cutout_alpha = 0;
  d->texture.format = cars::bake::TextureFormat::kRgba8;
  d->texture.levels.push_back({xr.levels[0].width, xr.levels[0].height, std::move(xr.levels[0].rgba)});
  return d;
}
}  // namespace

void ForzaTechWorldLife::ensure_airwalker_texture(carview::SceneHost& scene) {
  if (airwalker_tex_failed_ || !vfs_) return;
  auto* sr = scene.showroom();
  if (!sr || sr->has_or_queued_world_texture(world::kAirwalkerTexRecord)) return;
  auto& st = airwalker_decode_state();
  std::lock_guard<std::mutex> lk(st.mu);
  if (st.last_vfs != vfs_) {
    st.last_vfs = vfs_;
    st.done = false;
    if (!st.in_flight) st.future = {};
  }
  if (!st.in_flight && !st.done) {
    st.in_flight = true;
    st.future = std::async(std::launch::async, decode_airwalker_texture_async, vfs_);
    return;
  }
  if (!st.in_flight || !st.future.valid()) return;
  if (st.future.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
  auto tex = st.future.get();
  st.in_flight = false;
  st.done = true;
  if (!tex) {
    airwalker_tex_failed_ = true;
    return;
  }
  sr->queue_deferred_world_texture(std::move(tex));
}

void ForzaTechWorldLife::sync_hidden_world_objects(const ShiftFrameDesc& frame, carview::SceneHost& scene) {
  if (showroom_mode_) return;
  // Under SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS, TU4 CPVSManager / CTrackScene OIDs govern
  // barn doors, derelict cars, discount signs, and smashed props directly — retire spatial hide-spheres.
  if ((frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS) != 0u) {
    applied_hidden_objs_.clear();
    return;
  }
  auto* sr = scene.showroom();
  if (!sr) return;
  const uint32_t n = (frame.hidden_world_objects && frame.hidden_world_object_count > 0u)
                         ? std::min<uint32_t>(frame.hidden_world_object_count, 256u)
                         : 0u;
  bool changed = (n != applied_hidden_objs_.size());
  if (!changed) {
    for (uint32_t i = 0; i < n; ++i) {
      if (!hidden_obj_matches(frame.hidden_world_objects[i], applied_hidden_objs_[i])) {
        changed = true;
        break;
      }
    }
  }
  if (!changed) return;

  // Unhide any previously hidden guest object no longer in the hidden set (e.g. barn doors opening).
  for (const auto& prev : applied_hidden_objs_) {
    bool still_present = false;
    for (uint32_t i = 0; i < n; ++i) {
      if (hidden_obj_matches(prev, frame.hidden_world_objects[i])) {
        still_present = true;
        break;
      }
    }
    if (!still_present) {
      const std::array<float, 3> p{prev.pos[0], prev.pos[1], prev.pos[2]};
      const float max_r = (prev.rmb_member_filter != -1) ? 16.0f : 6.0f;
      const float r = std::clamp(prev.radius_m > 0.1f ? prev.radius_m : 2.5f, 0.5f, max_r);
      (void)sr->unhide_world_props_near(p, r, /*include_persistent=*/true, prev.rmb_member_filter);
      if (smash_loaded_ && prev.rmb_member_filter == -1) smash_world_.unhide_persistent_near(p, r);
    }
  }

  // Hide every newly added guest hidden object (already-smashed discount signs on save load,
  // closed/open barn find doors, unspawned derelict barn find cars).
  applied_hidden_objs_.clear();
  applied_hidden_objs_.reserve(n);
  for (uint32_t i = 0; i < n; ++i) {
    const auto& cur = frame.hidden_world_objects[i];
    if (!std::isfinite(cur.pos[0]) || !std::isfinite(cur.pos[1]) || !std::isfinite(cur.pos[2])) continue;
    const std::array<float, 3> p{cur.pos[0], cur.pos[1], cur.pos[2]};
    const float max_r = (cur.rmb_member_filter != -1) ? 16.0f : 6.0f;
    const float r = std::clamp(cur.radius_m > 0.1f ? cur.radius_m : 2.5f, 0.5f, max_r);
    const bool persist = (cur.persistent != 0u);
    (void)sr->hide_world_props_near(p, r, persist, persist && cur.rmb_member_filter == -1, cur.rmb_member_filter);
    if (smash_loaded_ && persist && cur.rmb_member_filter == -1) smash_world_.record_hidden_prop(p, r);
    applied_hidden_objs_.push_back(cur);
  }
}

void ForzaTechWorldLife::step_guest_smashables(const ShiftFrameDesc& frame, carview::SceneHost& scene) {
  if (!smash_loaded_ || showroom_mode_) return;
  smash_events_.clear();
  ext_smash_scratch_.clear();
  if (frame.smashable_bodies && frame.smashable_body_count > 0u) {
    const uint32_t n = std::min<uint32_t>(frame.smashable_body_count, 384u);
    if (ext_smash_scratch_.capacity() < n) ext_smash_scratch_.reserve(n);
    for (uint32_t i = 0; i < n; ++i) {
      const auto& sb = frame.smashable_bodies[i];
      world::ExternalSmashBody b{};
      b.slot_id = sb.slot_id;
      b.global_index = sb.global_index;
      b.child_index = sb.child_index;
      b.render_model_member = sb.render_model_member;
      b.pos = {sb.pos[0], sb.pos[1], sb.pos[2]};
      b.rot = {sb.quat[0], sb.quat[1], sb.quat[2], sb.quat[3]};
      b.origin_pos = {sb.origin_pos[0], sb.origin_pos[1], sb.origin_pos[2]};
      b.hide_radius = sb.hide_radius > 0.1f ? sb.hide_radius : 1.6f;
      b.surface_type_index = sb.surface_type_index;
      b.newly_broken = (sb.newly_broken != 0u);
      b.is_persistent = (sb.is_persistent != 0u);
      ext_smash_scratch_.push_back(b);
    }
  }
  smash_world_.sync_external_bodies(ext_smash_scratch_, smash_events_);
  if (auto* sr = scene.showroom()) {
    const bool auth_oids = (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_WORLD_OIDS) != 0u;
    const bool auth_particles = (frame.frame_flags & SHIFT_FRAME_FLAG_AUTH_PARTICLES) != 0u;
    std::vector<std::array<float, 3>> burst_origins;
    for (const auto& ev : smash_events_) {
      if (!auth_oids) {
        const float hr = std::clamp(ev.hide_radius, 0.8f, 4.5f);
        const bool persist = (ev.object_type_index == 1);
        sr->hide_world_props_near(ev.pos, hr, persist, persist);
      }
      if (auth_particles) continue;
      bool dup = false;
      for (const auto& bo : burst_origins) {
        const float dx = ev.pos[0] - bo[0], dy = ev.pos[1] - bo[1], dz = ev.pos[2] - bo[2];
        if (dx * dx + dy * dy + dz * dz < 2.25f) {
          dup = true;
          break;
        }
      }
      if (!dup) {
        burst_origins.push_back(ev.pos);
        particle_sys_.spawn_smashable_burst(ev.prop_stem, ev.impact_pos, ev.impulse_vel, ev.surface_type_index,
                                            ev.closing_speed_mps);
      }
    }
  }
}

namespace {
std::shared_ptr<carview::WorldTextureData> build_smash_world_texture(uint32_t raw_rec, fh1::WorldTexture& wt) {
  constexpr uint32_t kSmashTexBase = 0xC0000000u;
  auto d = std::make_shared<carview::WorldTextureData>();
  d->record = kSmashTexBase | raw_rec;
  d->srgb = wt.format.gamma;
  d->cutout_alpha = fh1::world_texture_has_cutout(wt) ? 1 : 0;
  d->texture.format = cars::bake::TextureFormat(uint32_t(wt.blocks.format));
  d->texture.swizzle = wt.blocks.swizzle;
  d->texture.levels.reserve(wt.blocks.levels.size());
  for (auto& lvl : wt.blocks.levels) {
    d->texture.levels.push_back({lvl.width, lvl.height, std::move(lvl.blocks)});
  }
  return d;
}
}  // namespace

void ForzaTechWorldLife::resolve_smash_debris_textures(carview::Showroom* sr, std::vector<world::DebrisVertex>& tris) {
  constexpr uint32_t kSmashTexBase = 0xC0000000u;
  constexpr uint32_t kMaxSyncDecodes = 4u;
  uint32_t sync_decoded = 0u;
  uint32_t cached_raw = carview::kNoWorldTexture;
  uint32_t cached_mapped = carview::kNoWorldTexture;
  for (auto& v : tris) {
    const uint32_t raw_rec = v.texture_record;
    if (raw_rec == carview::kNoWorldTexture) continue;
    if (raw_rec != cached_raw) {
      cached_raw = raw_rec;
      cached_mapped = carview::kNoWorldTexture;
      if (smash_tex_uploaded_.count(raw_rec) != 0u && sr && sr->has_or_queued_world_texture(kSmashTexBase | raw_rec)) {
        cached_mapped = kSmashTexBase | raw_rec;
      } else if (sr && smash_tex_failed_.count(raw_rec) == 0u && sync_decoded < kMaxSyncDecodes) {
        ++sync_decoded;
        fh1::WorldTexture wt;
        if (smash_world_.read_texture(raw_rec, wt, nullptr) && !wt.blocks.levels.empty()) {
          sr->queue_deferred_world_texture(build_smash_world_texture(raw_rec, wt));
          smash_tex_uploaded_.insert(raw_rec);
          smash_tex_requested_.erase(raw_rec);
          cached_mapped = kSmashTexBase | raw_rec;
        } else {
          smash_tex_failed_.insert(raw_rec);
          smash_tex_requested_.erase(raw_rec);
        }
      } else if (sr && smash_tex_failed_.count(raw_rec) == 0u && smash_tex_requested_.insert(raw_rec).second) {
        anim_worker_.request_smash_texture(raw_rec);
      }
    }
    v.texture_record = cached_mapped;
    if (cached_mapped == carview::kNoWorldTexture) {
      // Never flash pure-white untextured debris slabs over kNoWorldTexture (white 1x1 sampler).
      v.rgba[0] = 72u;
      v.rgba[1] = 66u;
      v.rgba[2] = 60u;
    }
  }
}

void ForzaTechWorldLife::trigger_collision_vfx_ex(const double pos[3], const float normal[3], const float vel[3],
                                                  float rel_speed_mps, int32_t surface_index, bool is_scrape,
                                                  bool glass_shatter) {
  if (showroom_mode_ || auth_particles_active_ || !pos || !normal || !vel) return;
  const std::array<float, 3> p{float(pos[0]), float(pos[1]), float(pos[2])};
  const std::array<float, 3> n{normal[0], normal[1], normal[2]};
  const std::array<float, 3> v{vel[0], vel[1], vel[2]};
  const bool spark = fh1_surfaces_.should_spark(surface_index);
  if (is_scrape) {
    if (spark && rel_speed_mps > 2.0f) {
      const float inten = std::clamp(rel_speed_mps / 25.0f, 0.25f, 1.5f);
      particle_sys_.spawn_burst("sparks1", p, n, v, 4, inten);
    }
    return;
  }
  particle_sys_.spawn_collision_impact(p, n, v, rel_speed_mps, spark);
  if (glass_shatter) {
    particle_sys_.spawn_glass_shatter(p, v, n);
  }
}

void ForzaTechWorldLife::trigger_world_vfx(uint32_t kind, const double pos[3], const float dir[3], float intensity) {
  if (showroom_mode_ || !pos) return;
  const std::array<float, 3> p{float(pos[0]), float(pos[1]), float(pos[2])};
  const std::array<float, 3> d =
      dir ? std::array<float, 3>{dir[0], dir[1], dir[2]} : std::array<float, 3>{0.0f, 1.0f, 0.0f};
  const float inten = std::clamp(intensity, 0.1f, 2.5f);
  if (kind == 0u) {
    particle_sys_.trigger_speed_camera_flash(p);
  } else if (kind == 1u) {
    particle_sys_.spawn_confetti_cannon(p, d, inten);
  } else if (kind == 2u) {
    particle_sys_.spawn_spark_cannon(p, d, inten);
  } else if (kind == 3u) {
    const std::array<float, 3> v{d[0] * 28.0f * inten, std::max(d[1], 0.7f) * 32.0f * inten, d[2] * 28.0f * inten};
    particle_sys_.spawn_firework_rocket(p, v, 1.1f);
  }
}

}  // namespace shift::forzatech_render

extern "C" {

SHIFT_RENDER_API void shift_render_trigger_collision_vfx_ex(ShiftRenderContext* ctx, const double pos[3],
                                                            const float normal[3], const float vel[3],
                                                            float rel_speed_mps, int32_t surface_index,
                                                            uint8_t is_scrape, uint8_t glass_shatter) {
  if (!ctx) return;
  ctx->world_life.trigger_collision_vfx_ex(pos, normal, vel, rel_speed_mps, surface_index, is_scrape != 0u,
                                           glass_shatter != 0u);
}

SHIFT_RENDER_API void shift_render_trigger_world_vfx(ShiftRenderContext* ctx, uint32_t kind, const double pos[3],
                                                     const float dir[3], float intensity) {
  if (!ctx) return;
  ctx->world_life.trigger_world_vfx(kind, pos, dir, intensity);
}

}  // extern "C"
