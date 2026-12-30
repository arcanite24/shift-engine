// Lock-free guest-authoritative crowd mesh builder (supports TU4's 500 3D
// skinned spectators + distant sprites.xds impostors without locking
// AnimatedWorldSystem's shared cache mutex).
#include "world/world_crowd_builder.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "crowd_anim_decoder.h"
#include "shift/core/string_utils.h"
#include "world_crowd_skinning.h"

namespace world {
namespace {

uint32_t hash_u32(uint32_t x) {
  x ^= x >> 16u;
  x *= 0x7feb352du;
  x ^= x >> 15u;
  x *= 0x846ca68bu;
  x ^= x >> 16u;
  return x;
}

struct SpectatorAssetPools {
  std::vector<size_t> all_stand;
  std::vector<size_t> male_stand;
  std::vector<size_t> all_sit;
  std::vector<size_t> male_sit;
};

void fill_modelset_pool(const SpectatorCatalog& cat, const std::vector<SpectatorAsset>& src, const char* ms_name,
                        bool fallback_male, std::vector<size_t>& dst) {
  dst.clear();
  dst.reserve(src.size());
  const auto it = cat.modelsets.find(ms_name);
  if (it != cat.modelsets.end() && !it->second.empty()) {
    for (const auto& mname : it->second) {
      const std::string mlo = shift::core::lower_ascii(mname);
      for (size_t a = 0u; a < src.size(); ++a) {
        if (shift::core::lower_ascii(src[a].name) == mlo) {
          dst.push_back(a);
          break;
        }
      }
    }
  }
  if (dst.empty()) {
    for (size_t a = 0u; a < src.size(); ++a) {
      if (!fallback_male || src[a].is_male) dst.push_back(a);
    }
  }
}

SpectatorAssetPools build_pools(const SpectatorCatalog& cat) {
  SpectatorAssetPools p{};
  fill_modelset_pool(cat, cat.assets, "Default", false, p.all_stand);
  fill_modelset_pool(cat, cat.assets, "MaleOnly", true, p.male_stand);
  if (p.male_stand.empty()) p.male_stand = p.all_stand;
  fill_modelset_pool(cat, cat.sit_assets, "Default", false, p.all_sit);
  fill_modelset_pool(cat, cat.sit_assets, "MaleOnly", true, p.male_sit);
  if (p.male_sit.empty()) p.male_sit = p.all_sit;
  return p;
}

bool frustum_sphere_visible(const SpectatorFrustum* frustum, double gx, float gy, double gz, float radius) {
  if (!frustum || !frustum->active) return true;
  const float sx = float(gx - frustum->origin_x);
  const float sz = float(gz - frustum->origin_z);
  for (const auto& pl : frustum->planes) {
    if (pl[0] * sx + pl[1] * gy + pl[2] * sz + pl[3] < -radius) return false;
  }
  return true;
}

std::array<float, 2> slot_uv_off(uint32_t slot, float inv_grid) {
  return {float(slot % SpectatorCatalog::kAtlasGrid) * inv_grid, float(slot / SpectatorCatalog::kAtlasGrid) * inv_grid};
}

uint32_t night_lm_slot_from_rgb(const std::array<uint8_t, 3>& rgb) {
  const uint8_t peak = std::max({rgb[0], rgb[1], rgb[2]});
  if (peak >= 160u) return SpectatorCatalog::kNightLitSlot;
  if (peak >= 24u) return SpectatorCatalog::kNightDimSlot;
  return SpectatorCatalog::kBlackSlot;
}

struct ResolvedCrowdClass {
  bool is_sit = false;
  bool is_male_only = false;
  bool random_size = true;
  float bb_off_y = 0.0f;
  float ox = 0.0f;
  float oy = 0.0f;
  float oz = 0.0f;
  std::vector<const SpectatorAnimClip*> cheer;
  std::vector<const SpectatorAnimClip*> idle;
};

std::vector<ResolvedCrowdClass> resolve_classes(const SpectatorCatalog& cat) {
  std::vector<ResolvedCrowdClass> out;
  out.resize(cat.crowdclasses.size());
  for (size_t i = 0u; i < cat.crowdclasses.size(); ++i) {
    const auto& cc = cat.crowdclasses[i];
    auto& dst = out[i];
    dst.is_sit = !cat.sit_assets.empty() && shift::core::iequals_ascii(cc.skeleton, "Sitting");
    dst.is_male_only = shift::core::iequals_ascii(cc.modelset, "MaleOnly") ||
                       shift::core::iequals_ascii(cc.skeleton, "StandingMaleOnly");
    dst.random_size = cc.random_size;
    dst.bb_off_y = cc.bb_offset_y;
    dst.ox = cc.offset_x;
    dst.oy = cc.offset_y;
    dst.oz = cc.offset_z;
    const size_t want_bones = dst.is_sit ? SpectatorCatalog::kSitBoneCount : SpectatorCatalog::kStandBoneCount;
    auto is_playable = [want_bones](const SpectatorAnimClip& cl) {
      return cl.tracks && cl.tracks->valid() && cl.tracks->num_frames > 1u && cl.tracks->num_bones == want_bones;
    };
    auto add_clips = [&](const std::vector<std::string>& names, std::vector<const SpectatorAnimClip*>& vec) {
      for (const auto& an : names) {
        const auto it = cat.anim_clips.find(shift::core::lower_ascii(an));
        if (it != cat.anim_clips.end() && is_playable(it->second)) vec.push_back(&it->second);
      }
    };
    add_clips(cc.cheer_anims, dst.cheer);
    add_clips(cc.idle_anims, dst.idle);
    if (dst.cheer.empty() && dst.idle.empty()) {
      for (const auto& [name, clip] : cat.anim_clips) {
        if (is_playable(clip)) {
          dst.idle.push_back(&clip);
          break;
        }
      }
    }
  }
  return out;
}

void append_impostor_quad(const SpectatorAsset& asset, bool is_sit, float px, float py, float pz, float bb_off_y,
                          float scale, float cyaw, float syaw, double dx, double dz, float dist,
                          const std::array<float, 2>& lm_off, float inv_grid,
                          std::vector<SpectatorVertex>& impostor_out) {
  const float to_ex = float(-dx) / std::max(dist, 1e-3f);
  const float to_ez = float(-dz) / std::max(dist, 1e-3f);
  const float fwd_dot = to_ex * syaw + to_ez * cyaw;
  const float left_dot = to_ex * cyaw - to_ez * syaw;
  const CrowdSpriteUv suv = select_spectator_sprite_uv(asset.xml_model_index, is_sit, std::atan2(left_dot, fwd_dot));

  const float right_x = -to_ez;
  const float right_z = to_ex;
  const float half_w = 0.44f * scale;
  const float height = 1.82f * scale;
  const std::array<float, 3> n_face{to_ex, 0.25f, to_ez};
  const std::array<uint8_t, 4> tint{255u, 255u, 255u, 254u};
  const float lm_u = lm_off[0] + 0.5f * inv_grid;
  const float lm_vt = lm_off[1] + 0.12f * inv_grid;
  const float lm_vb = lm_off[1] + 0.90f * inv_grid;
  const float ipy = py + bb_off_y;

  const SpectatorVertex bl{
      {px - right_x * half_w, ipy, pz - right_z * half_w}, n_face, {suv.u0, suv.v1}, tint, {lm_u, lm_vb}};
  const SpectatorVertex br{
      {px + right_x * half_w, ipy, pz + right_z * half_w}, n_face, {suv.u1, suv.v1}, tint, {lm_u, lm_vb}};
  const SpectatorVertex tr{
      {px + right_x * half_w, ipy + height, pz + right_z * half_w}, n_face, {suv.u1, suv.v0}, tint, {lm_u, lm_vt}};
  const SpectatorVertex tl{
      {px - right_x * half_w, ipy + height, pz - right_z * half_w}, n_face, {suv.u0, suv.v0}, tint, {lm_u, lm_vt}};
  impostor_out.push_back(bl);
  impostor_out.push_back(br);
  impostor_out.push_back(tr);
  impostor_out.push_back(bl);
  impostor_out.push_back(tr);
  impostor_out.push_back(tl);
}

struct ActiveCrowdRef {
  size_t idx;
  float px;
  float py;
  float pz;
  float cyaw;
  float syaw;
  double dx;
  double dz;
  double d2;
};

void collect_visible_spectators(std::span<const GuestCrowdSpectator> guests,
                                const std::vector<ResolvedCrowdClass>& classes, double eye_x, double eye_z,
                                double max_d2, const SpectatorFrustum* frustum, std::vector<ActiveCrowdRef>& out,
                                GuestCrowdBuildStats& stats) {
  out.reserve(std::min<size_t>(guests.size(), 1024u));
  for (size_t i = 0u; i < guests.size(); ++i) {
    const auto& g = guests[i];
    if (g.crowd_class >= classes.size()) {
      ++stats.unresolved_class_count;
      continue;
    }
    const auto& cc = classes[g.crowd_class];
    const float cyaw = std::cos(g.yaw_rad);
    const float syaw = std::sin(g.yaw_rad);
    const float px = g.pos[0] + cc.ox * cyaw + cc.oz * syaw;
    const float py = g.pos[1] + cc.oy;
    const float pz = g.pos[2] - cc.ox * syaw + cc.oz * cyaw;
    const double dx = double(px) - eye_x;
    const double dz = double(pz) - eye_z;
    const double d2 = dx * dx + dz * dz;
    if (d2 > max_d2 || !frustum_sphere_visible(frustum, double(px), py + 0.9f, double(pz), 2.4f)) {
      ++stats.culled_count;
      continue;
    }
    out.push_back({i, px, py, pz, cyaw, syaw, dx, dz, d2});
  }
  std::sort(out.begin(), out.end(), [](const ActiveCrowdRef& a, const ActiveCrowdRef& b) { return a.d2 < b.d2; });
}

const std::vector<uint16_t>& select_lod_indices(const SpectatorMeshLod& mesh, float dist, float lod0_end,
                                                float lod1_end, float lod2_end, size_t& out_lod_idx) {
  out_lod_idx = (dist < lod0_end) ? 0u : ((dist < lod1_end) ? 1u : 2u);
  if (mesh.all_lod_indices.size() >= 4u && dist >= lod2_end) out_lod_idx = 3u;
  if (out_lod_idx < mesh.all_lod_indices.size() && !mesh.all_lod_indices[out_lod_idx].empty()) {
    return mesh.all_lod_indices[out_lod_idx];
  }
  if (out_lod_idx < mesh.lod_indices.size() && !mesh.lod_indices[out_lod_idx].empty()) {
    return mesh.lod_indices[out_lod_idx];
  }
  return mesh.indices;
}

}  // namespace

void build_guest_crowd_mesh(const SpectatorCatalog& cat, const TrackPostConfig& post_cfg,
                            std::span<const GuestCrowdSpectator> guests, double eye_x, double eye_y, double eye_z,
                            float time_sec, const SpectatorFrustum* frustum, std::vector<SpectatorVertex>& out_verts,
                            std::vector<std::array<float, 4>>* out_shadows, GuestCrowdBuildStats* out_stats) {
  (void)eye_y;
  out_verts.clear();
  if (out_shadows) out_shadows->clear();
  GuestCrowdBuildStats stats{};
  if (!cat.has_3d_spectators() || guests.empty() || cat.crowdclasses.empty()) {
    if (out_stats) *out_stats = stats;
    return;
  }

  const auto pools = build_pools(cat);
  const auto classes = resolve_classes(cat);

#ifdef __ANDROID__
  const float sprite_dist = std::clamp(post_cfg.crowd_sprite_distance, 38.0f, 56.0f);
  const float max_crowd_dist = 240.0f;
  constexpr uint32_t kMaxSkinned3d = 48u;
  constexpr uint32_t kMaxImpostors = 512u;
#else
  const float sprite_dist = std::clamp(post_cfg.crowd_sprite_distance, 55.0f, 120.0f);
  const float max_crowd_dist = std::max(400.0f, sprite_dist + 280.0f);
  constexpr uint32_t kMaxSkinned3d = 500u;  // Matches TU4 retail 500-entry CCrowdRenderQueue.
  constexpr uint32_t kMaxImpostors = 2048u;
#endif
  std::vector<ActiveCrowdRef> visible;
  collect_visible_spectators(guests, classes, eye_x, eye_z, double(max_crowd_dist) * double(max_crowd_dist), frustum,
                             visible, stats);

  const float inv_grid = 1.0f / float(SpectatorCatalog::kAtlasGrid);
  const float uv_pad = 1.0f / float(SpectatorCatalog::kAtlasCell);
  const float lod0_end = std::clamp(sprite_dist * (5.0f / 60.0f), 5.0f, 12.0f);
  const float lod1_end = std::clamp(sprite_dist * (20.0f / 60.0f), 20.0f, 36.0f);
  const float lod2_end = std::clamp(sprite_dist * (50.0f / 60.0f), 50.0f, 90.0f);

  std::vector<SkinnedSpectatorTask> skin_tasks;
  skin_tasks.reserve(kMaxSkinned3d);
  std::vector<SpectatorVertex> impostors;
  impostors.reserve(512u);
  size_t planned_3d_verts = 0u;

  for (const auto& ref : visible) {
    const auto& g = guests[ref.idx];
    const auto& cc = classes[g.crowd_class];
    const auto& assets = cc.is_sit ? cat.sit_assets : cat.assets;
    const auto& pool = cc.is_sit ? (cc.is_male_only ? pools.male_sit : pools.all_sit)
                                 : (cc.is_male_only ? pools.male_stand : pools.all_stand);
    if (pool.empty()) continue;

    const uint32_t pos_seed = uint32_t(std::llround(g.pos[0] * 10.0f)) * 73856093u ^
                              uint32_t(std::llround(g.pos[1] * 10.0f)) * 19349663u ^
                              uint32_t(std::llround(g.pos[2] * 10.0f)) * 83492791u;
    const uint32_t h0 = hash_u32(pos_seed ^ (uint32_t(g.model_seed) * 4099u + 97u));
    const uint32_t h1 = hash_u32(h0 ^ 0x517cc1b7u);
    const uint32_t h2 = hash_u32(h1 ^ 0x9e3779b9u);
    const float r0 = float(h0 & 0xFFFFu) / 65535.0f;
    const float r1 = float(h1 & 0xFFFFu) / 65535.0f;

    const size_t slot_idx = (g.model_seed > 0u) ? (size_t(g.model_seed) % pool.size()) : (size_t(h0) % pool.size());
    const auto& asset = assets[pool[slot_idx]];
    const float dist = float(std::sqrt(ref.d2));
    const float scale = (g.has_scale && g.scale > 0.5f && g.scale < 1.6f)
                            ? g.scale
                            : (cc.random_size ? (asset.is_male ? (0.96f + 0.08f * r0) : (0.93f + 0.07f * r0)) : 1.0f);
    const auto diff_off = slot_uv_off(asset.atlas_slot, inv_grid);
    const auto lm_off = slot_uv_off(night_lm_slot_from_rgb(g.lm_rgb), inv_grid);

    const bool over_3d = stats.skinned_3d_count >= kMaxSkinned3d || planned_3d_verts > 1030000u;
    if ((dist >= sprite_dist || over_3d) && cat.has_impostor_sprites) {
      if (stats.impostor_count >= kMaxImpostors) continue;
      ++stats.impostor_count;
      append_impostor_quad(asset, cc.is_sit, ref.px, ref.py, ref.pz, cc.bb_off_y, scale, ref.cyaw, ref.syaw, ref.dx,
                           ref.dz, dist, lm_off, inv_grid, impostors);
      if (out_shadows) out_shadows->push_back({ref.px, ref.py + 0.03f, ref.pz, 0.42f * scale});
      continue;
    }
    if (over_3d) continue;

    size_t lod_idx = 0u;
    const auto& inds = select_lod_indices(asset.mesh, dist, lod0_end, lod1_end, lod2_end, lod_idx);
    if (inds.empty()) continue;

    const size_t max_rig_bones =
        asset.mesh.has_sit_skeleton ? SpectatorCatalog::kSitBoneCount : SpectatorCatalog::kStandBoneCount;
    const bool has_rig = asset.mesh.has_stand_skeleton || asset.mesh.has_sit_skeleton;
    const auto& active_clips = (dist < 45.0f && !cc.cheer.empty()) ? cc.cheer : (!cc.idle.empty() ? cc.idle : cc.cheer);
    const CrowdAnimTrackData* track = nullptr;
    float anim_t = time_sec;
    if (has_rig && !active_clips.empty()) {
      const auto* clip = active_clips[(h2 >> 8u) % active_clips.size()];
      if (clip && clip->tracks && clip->tracks->valid() && clip->tracks->num_bones == max_rig_bones) {
        track = clip->tracks.get();
        anim_t = time_sec + r1 * std::max(track->duration_sec, 0.1f);
      }
    }

    ++stats.skinned_3d_count;
    if (out_shadows) out_shadows->push_back({ref.px, ref.py + 0.03f, ref.pz, 0.42f * scale});
    skin_tasks.push_back({&asset.mesh, &inds, track, lod_idx, max_rig_bones, planned_3d_verts, ref.px, ref.py, ref.pz,
                          scale, ref.cyaw, ref.syaw, anim_t, diff_off, lm_off, has_rig});
    planned_3d_verts += inds.size();
  }

  if (!skin_tasks.empty()) {
    out_verts.resize(planned_3d_verts);
    const std::array<float, 3> white{255.0f, 255.0f, 255.0f};
    skin_spectator_batch_parallel(skin_tasks, inv_grid, uv_pad, white, white, out_verts.data());
  }
  if (!impostors.empty()) {
    out_verts.insert(out_verts.end(), impostors.begin(), impostors.end());
  }
  if (out_stats) *out_stats = stats;
}

}  // namespace world
