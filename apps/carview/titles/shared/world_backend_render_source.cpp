#include "titles/shared/world_backend_render_source.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "fh1data/worker_pool.h"
#include "render/texture_swizzle.h"
#include "render/world_lights.h"
#include "runtime/asset_audit.h"
#include "shift/core/string_utils.h"

namespace carview {
namespace {

struct SlotKey {
  uint32_t id = 0;
  std::string world;
  std::string hint;
  bool srgb = true;
  bool operator==(const SlotKey& o) const { return id == o.id && srgb == o.srgb && world == o.world && hint == o.hint; }
};

struct SlotKeyHash {
  size_t operator()(const SlotKey& k) const {
    size_t h = std::hash<uint32_t>{}(k.id);
    h ^= (std::hash<std::string>{}(k.world) + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2));
    h ^= (std::hash<std::string>{}(k.hint) + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2));
    h ^= k.srgb ? 0x517cc1b7ull : 0u;
    return h;
  }
};

cars::bake::Texture convert_world_texture_to_bake(const ft360::WorldTexture& wtex, const std::string& name, bool srgb) {
  cars::bake::Texture bt;
  bt.name = name;
  bt.format = cars::bake::TextureFormat(uint32_t(wtex.blocks.format));
  bt.swizzle = wtex.blocks.swizzle;
  bt.srgb = srgb;
  bt.levels.reserve(wtex.blocks.levels.size());
  for (const auto& lvl : wtex.blocks.levels) {
    bt.levels.push_back({lvl.width, lvl.height, lvl.blocks});
  }
  return bt;
}

std::mutex& world_texture_record_mutex() {
  static std::mutex mu;
  return mu;
}

std::unordered_map<SlotKey, uint32_t, SlotKeyHash>& world_texture_record_map() {
  static std::unordered_map<SlotKey, uint32_t, SlotKeyHash> global_records;
  return global_records;
}

uint32_t find_world_texture_record(const SlotKey& key) {
  std::lock_guard<std::mutex> lock(world_texture_record_mutex());
  const auto& map = world_texture_record_map();
  if (auto it = map.find(key); it != map.end()) return it->second;
  return kNoWorldTexture;
}

uint32_t stable_world_texture_record(const SlotKey& key) {
  static uint32_t next_rec = 1u;
  std::lock_guard<std::mutex> lock(world_texture_record_mutex());
  auto& map = world_texture_record_map();
  if (auto it = map.find(key); it != map.end()) return it->second;
  const uint32_t rec = next_rec++;
  map.emplace(key, rec);
  return rec;
}

class WorldTextureCollector {
 public:
  WorldTextureCollector(const world::IWorldBackend& backend, WorldTriangles& out, size_t& out_used,
                        const Showroom* resident_check)
      : backend_(backend),
        world_key_(shift::core::lower_ascii(backend.manifest().world_name)),
        out_(out),
        out_used_(out_used),
        resident_check_(resident_check) {}

  void prefetch_parallel(std::span<const world::WorldVisualBatch> batches, std::span<const size_t> order) {
    struct Req {
      SlotKey key;
      uint32_t id = 0;
      std::string hint;
      bool srgb = true;
      bool use_header_gamma = false;
    };
    std::vector<Req> reqs;
    std::unordered_map<SlotKey, size_t, SlotKeyHash> seen;
    auto add = [&](uint32_t id, const std::string& hint, bool srgb, bool use_header_gamma = false) {
      if (id == 0u && hint.empty()) return;
      const SlotKey key{id, world_key_, shift::core::lower_ascii(hint), srgb};
      if (cache_.count(key) || seen.count(key)) return;
      if (resident_check_) {
        const uint32_t existing = find_world_texture_record(key);
        if (existing != kNoWorldTexture && resident_check_->has_or_queued_world_texture(existing)) {
          cache_[key] = existing;
          return;
        }
      }
      seen.emplace(key, reqs.size());
      reqs.push_back({key, id, hint, srgb, use_header_gamma});
    };
    const std::string gid_lo = shift::core::lower_ascii(backend_.manifest().game_id);
    const bool fm3_header_gamma =
        (backend_.kind() == world::WorldKind::kCircuit && (gid_lo == "fm3" || gid_lo == "fm4"));
    for (size_t idx : order) {
      const auto& b = batches[idx];
      const bool is_water = (b.material_flags & world::kMatWater) != 0u;
      const bool is_logluv_hdri = (b.mat_consts.shader_flags_hi & world::kWmfHiFm4HdriLogLuv) != 0u;
      add(b.tex_record_id, b.tex_member_hint, !is_logluv_hdri && !fm3_header_gamma,
          !is_logluv_hdri && fm3_header_gamma);
      add(b.layer_b_tex_id, b.layer_b_tex_hint, !fm3_header_gamma && !(is_water || b.has_water_normal_b),
          fm3_header_gamma);
      add(b.splat_tex_id, b.splat_tex_hint, false);
      add(b.light_map_tex_id, b.light_map_tex_hint, !fm3_header_gamma, fm3_header_gamma);
      add(b.normal_map_tex_id, b.normal_map_tex_hint, false);
      add(b.ao_map_tex_id, b.ao_map_tex_hint, false);
      add(b.layer_c_tex_id, b.layer_c_tex_hint, !fm3_header_gamma, fm3_header_gamma);
      add(b.spec_map_tex_id, b.spec_map_tex_hint, false, true);
      add(b.cubemap_tex_id, b.cubemap_tex_hint, !fm3_header_gamma, fm3_header_gamma);
    }
    if (reqs.size() < 2u) return;
    std::vector<std::pair<uint32_t, std::string_view>> batch_reqs;
    batch_reqs.reserve(reqs.size());
    for (const auto& rq : reqs) batch_reqs.emplace_back(rq.id, std::string_view(rq.hint));
    std::vector<ft360::WorldTexture> raw_textures;
    std::vector<uint8_t> raw_ok;
    backend_.read_world_textures_batched(batch_reqs, raw_textures, raw_ok);
    std::vector<std::shared_ptr<WorldTextureData>> decoded(reqs.size());
    fh1::parallel_for(reqs.size(), [&](size_t i) {
      if (i >= raw_ok.size() || !raw_ok[i] || raw_textures[i].blocks.levels.empty()) return;
      const auto& rq = reqs[i];
      const ft360::WorldTexture& wtex = raw_textures[i];
      auto td = std::make_shared<WorldTextureData>();
      td->srgb = rq.use_header_gamma ? (wtex.format.gamma != 0) : rq.srgb;
      td->cutout_alpha = int8_t(-1);
      const std::string tname = !rq.key.hint.empty() ? rq.key.hint : ("wtex_" + std::to_string(rq.id));
      td->texture = convert_world_texture_to_bake(wtex, tname, td->srgb);
      if (wtex.is_cubemap) {
        td->is_cubemap = true;
        for (size_t f = 0; f < 6u; ++f)
          for (const auto& lvl : wtex.faces[f].levels) td->cube_faces[f].push_back({lvl.width, lvl.height, lvl.blocks});
      }
      decoded[i] = std::move(td);
    });
    constexpr size_t kMaxCollectorTextures = kMultiGameMaxWorldTextures;
    for (size_t i = 0; i < reqs.size(); ++i) {
      if (!decoded[i]) {
        cache_[reqs[i].key] = kNoWorldTexture;
        continue;
      }
      if (out_.textures.size() >= kMaxCollectorTextures) {
        ++dropped_by_cap_;
        cache_[reqs[i].key] = kNoWorldTexture;
        continue;
      }
      const uint32_t rec = stable_world_texture_record(reqs[i].key);
      decoded[i]->record = rec;
      out_.textures.push_back(std::move(decoded[i]));
      ++out_used_;
      ++loaded_;
      cache_[reqs[i].key] = rec;
    }
  }

  uint32_t resolve(uint32_t id, const std::string& hint, bool srgb, bool use_header_gamma = false) {
    if (id == 0u && hint.empty()) return kNoWorldTexture;
    const SlotKey key{id, world_key_, shift::core::lower_ascii(hint), srgb};
    if (auto it = cache_.find(key); it != cache_.end()) return it->second;

    if (resident_check_) {
      const uint32_t existing = find_world_texture_record(key);
      if (existing != kNoWorldTexture && resident_check_->has_or_queued_world_texture(existing)) {
        cache_[key] = existing;
        return existing;
      }
    }

    constexpr size_t kMaxCollectorTextures = kMultiGameMaxWorldTextures;
    if (out_.textures.size() >= kMaxCollectorTextures) {
      ++dropped_by_cap_;
      cache_[key] = kNoWorldTexture;
      return kNoWorldTexture;
    }

    ft360::WorldTexture wtex;
    if (!backend_.read_world_texture(id, hint, wtex, nullptr) || wtex.blocks.levels.empty()) {
      cache_[key] = kNoWorldTexture;
      return kNoWorldTexture;
    }

    const uint32_t rec = stable_world_texture_record(key);
    auto td = std::make_shared<WorldTextureData>();
    td->record = rec;
    td->srgb = use_header_gamma ? (wtex.format.gamma != 0) : srgb;
    // Leave cutout_alpha unknown (-1) so texture_has_cutout_alpha() inspects real alpha channels
    // rather than forcing opaque bark/trunks into black cutout cards.
    td->cutout_alpha = int8_t(-1);
    const std::string tname = !key.hint.empty() ? key.hint : ("wtex_" + std::to_string(id));
    td->texture = convert_world_texture_to_bake(wtex, tname, td->srgb);
    if (wtex.is_cubemap) {
      td->is_cubemap = true;
      for (size_t f = 0; f < 6u; ++f) {
        for (const auto& lvl : wtex.faces[f].levels) {
          td->cube_faces[f].push_back({lvl.width, lvl.height, lvl.blocks});
        }
      }
    }
    out_.textures.push_back(std::move(td));
    ++out_used_;
    ++loaded_;
    cache_[key] = rec;
    return rec;
  }

  bool use_fm3_header_gamma() const {
    const std::string gid_lo = shift::core::lower_ascii(backend_.manifest().game_id);
    return backend_.kind() == world::WorldKind::kCircuit && (gid_lo == "fm3" || gid_lo == "fm4");
  }

  uint32_t loaded_count() const { return loaded_; }
  uint32_t dropped_count() const { return dropped_by_cap_; }

 private:
  const world::IWorldBackend& backend_;
  std::string world_key_;
  WorldTriangles& out_;
  size_t& out_used_;
  const Showroom* resident_check_ = nullptr;
  uint32_t loaded_ = 0u;
  uint32_t dropped_by_cap_ = 0u;
  std::unordered_map<SlotKey, uint32_t, SlotKeyHash> cache_;
};

std::array<float, 3> compute_batch_anchor(const world::WorldVisualBatch& b, double origin_x, double origin_z) {
  std::array<float, 3> bmin = b.aabb_min;
  std::array<float, 3> bmax = b.aabb_max;
  const bool valid_aabb = std::isfinite(bmin[0]) && std::isfinite(bmin[1]) && std::isfinite(bmin[2]) &&
                          std::isfinite(bmax[0]) && std::isfinite(bmax[1]) && std::isfinite(bmax[2]) &&
                          (bmax[0] > bmin[0] || bmax[1] > bmin[1] || bmax[2] > bmin[2]);
  if (!valid_aabb && !b.vertices.empty()) {
    bmin = b.vertices[0].pos;
    bmax = b.vertices[0].pos;
    for (const auto& v : b.vertices) {
      for (int k = 0; k < 3; ++k) {
        bmin[size_t(k)] = std::min(bmin[size_t(k)], v.pos[size_t(k)]);
        bmax[size_t(k)] = std::max(bmax[size_t(k)], v.pos[size_t(k)]);
      }
    }
  }
  const double cx = 0.5 * (double(bmin[0]) + double(bmax[0])) - origin_x;
  const double cz = 0.5 * (double(bmin[2]) + double(bmax[2])) - origin_z;
  return {float(cx), bmin[1], float(cz)};
}

WorldTriangles::Material build_batch_material(const world::WorldVisualBatch& b, WorldTextureCollector& tex) {
  WorldTriangles::Material m{};
  const bool is_water = (b.material_flags & world::kMatWater) != 0u;
  const bool is_billboard = (b.layers == 4u);
  const bool is_decal = ((b.material_flags & world::kMatDecal) != 0u) || (b.blend_mode == 2u && !is_water);
  const bool is_cutout =
      (b.blend_mode == 1u) || (b.blend_mode == 0u && (b.material_flags & world::kMatCutout) != 0u && !is_decal);
  const std::string eff_up = shift::core::upper_ascii(b.effect_name);
  const bool fm3_hg = tex.use_fm3_header_gamma();
  const bool is_logluv_hdri = (b.mat_consts.shader_flags_hi & world::kWmfHiFm4HdriLogLuv) != 0u;
  m.texture =
      tex.resolve(b.tex_record_id, b.tex_member_hint, /*srgb=*/!is_logluv_hdri && !fm3_hg, !is_logluv_hdri && fm3_hg);
  m.layer_b = tex.resolve(b.layer_b_tex_id, b.layer_b_tex_hint, /*srgb=*/!fm3_hg && !(is_water || b.has_water_normal_b),
                          fm3_hg);
  m.splat = tex.resolve(b.splat_tex_id, b.splat_tex_hint, /*srgb=*/false);
  m.light_map = tex.resolve(b.light_map_tex_id, b.light_map_tex_hint, /*srgb=*/!fm3_hg, fm3_hg);
  m.normal_map = tex.resolve(b.normal_map_tex_id, b.normal_map_tex_hint, /*srgb=*/false);
  m.ao_map = tex.resolve(b.ao_map_tex_id, b.ao_map_tex_hint, /*srgb=*/false);
  m.layer_c = tex.resolve(b.layer_c_tex_id, b.layer_c_tex_hint, /*srgb=*/!fm3_hg, fm3_hg);
  m.spec_map = tex.resolve(b.spec_map_tex_id, b.spec_map_tex_hint, /*srgb=*/false, /*use_header_gamma=*/true);
  m.cubemap = tex.resolve(b.cubemap_tex_id, b.cubemap_tex_hint, /*srgb=*/!fm3_hg, fm3_hg);
  m.mat_consts = b.mat_consts;
  m.is_water = is_water ? 1u : 0u;
  m.blend = (is_water || b.blend_mode == 2u) ? 2u : (b.blend_mode == 3u ? 3u : (is_cutout ? 1u : (is_decal ? 2u : 0u)));
  m.decal = (is_decal && !is_water) ? 1u : 0u;
  m.layers = b.layers;
  m.tiling = {b.tiling[0], b.tiling[1], b.tiling[2], b.tiling[3]};
  m.tiling_c = {b.tiling_c[0], b.tiling_c[1]};
  m.emissive_force = b.emissive_force;
  m.interior = b.is_interior ? 1u : 0u;
  // Preserve explicit slot-3 emissive; only infer kEmissiveDualLm when EMIS has both light_map and layer_c.
  m.is_emissive_map = b.is_emissive_map;
  if (m.is_emissive_map == world::kEmissiveNone && (b.material_flags & world::kMatEmissive) != 0u &&
      m.layer_c != kNoWorldTexture && m.light_map != kNoWorldTexture && eff_up.find("EMIS") != std::string::npos) {
    m.is_emissive_map = world::kEmissiveDualLm;
  }

  // Road surface, noise (bit 1), and modulate (bit 2) flags.
  m.is_road = b.is_road;
  if (m.is_road == 0u && (b.material_flags & world::kMatRoad) != 0u && !is_decal && !is_water)
    m.is_road = world::kRoadSurface;
  if (m.is_road != 0u) {
    if (m.splat != kNoWorldTexture &&
        (eff_up.find("_NOISE") != std::string::npos || (b.is_road & world::kRoadNoise) != 0u))
      m.is_road |= world::kRoadNoise;
    if (m.spec_map != kNoWorldTexture &&
        (eff_up.find("_MODULATE") != std::string::npos || eff_up.find("_MOD_") != std::string::npos ||
         (b.is_road & world::kRoadModulate) != 0u))
      m.is_road |= world::kRoadModulate;
  }

  // Pack decal_noise_c4 for interior (c0.z, c2.x), road specular/glossiness, reflective props, or lightmap params.
  const bool keep_decal_c4 = b.is_decal_noise || m.layers == 3;
  if (b.is_interior || (!keep_decal_c4 && m.is_road == 0u && b.has_lm_params &&
                        !(b.refl_strength > 0.01f && !is_water && !is_billboard))) {
    m.decal_noise_c4 = {b.lm_scale, b.ao_floor};
  } else if (m.is_road != 0u && !keep_decal_c4) {
    m.decal_noise_c4 = {b.road_spec_scale, b.road_glossiness};
  } else if (!keep_decal_c4 && b.refl_strength > 0.01f && !is_water && !is_billboard) {
    m.decal_noise_c4 = {b.has_lm_params ? b.lm_scale : 0.0f, -std::clamp(b.refl_strength, 0.01f, 4.5f)};
  } else {
    m.decal_noise_c4 = {b.decal_noise_c4[0], b.decal_noise_c4[1]};
  }

  // Reserve anim_flag=1 strictly for cloth flags/banners; use anim_flag=4 for 3D tree canopies.
  const bool is_cloth_flag =
      (eff_up.find("ANIM_FLAG") != std::string::npos || eff_up.find("FLAG") != std::string::npos ||
       eff_up.find("BUNTING") != std::string::npos) &&
      eff_up.find("FLAGPOLE") == std::string::npos;
  const bool is_noanim = eff_up.find("NOANIM") != std::string::npos;
  if (eff_up.find("COUNTDOWN") != std::string::npos) {
    m.anim_flag = world::kAnimCountdownLed;
    m.blend = 0u;
    m.tiling = {1.0f, 1.0f, (m.tiling[2] > 1.0f ? m.tiling[2] : 24.0f), 1.0f};
  } else if (eff_up.find("FLIPBOOK") != std::string::npos) {
    m.anim_flag = world::kAnimFlipbookLed;
    m.blend = 0u;
    m.tiling = {1.0f, 1.0f, (m.tiling[2] > 1.0f ? m.tiling[2] : 20.0f), 2.0f};
  } else if (is_cloth_flag) {
    m.anim_flag = world::kAnimFlagCloth;
  } else if (!is_billboard && !is_water && !is_noanim && !b.is_grass &&
             !(fm3_hg && (b.mat_consts.shader_flags & (world::kWmfTreeTrunkBend | world::kWmfTreeLeafFlutter)) == 0u) &&
             (((b.material_flags & world::kMatFoliage) != 0u) || eff_up.rfind("DIFF_TREEBEND", 0) == 0)) {
    m.anim_flag = world::kAnimTreeSway;
  }
  m.is_grass = b.is_grass ? 1u : 0u;
  if (b.pvs_lod.valid()) {
    m.fade = 0u;  // Retail 4-tier OBB PVS-LOD in world_cull.comp replaces global world_fade/IGN dither.
  } else if (is_billboard && b.lod_tier >= 2u) {
    m.fade = 2u;
  } else if (!is_billboard && !is_water && (b.material_flags & world::kMatProp) != 0u &&
             std::max({b.aabb_max[0] - b.aabb_min[0], b.aabb_max[1] - b.aabb_min[1], b.aabb_max[2] - b.aabb_min[2]}) <
                 25.0f) {
    m.fade = 3u;
  }
  if (eff_up.find("UBERLOD") != std::string::npos || eff_up == "H_BLND1_SPEC") {
    m.far = 2u;
  } else if (!b.pvs_lod.valid()) {
    const float span_xz = std::max(b.aabb_max[0] - b.aabb_min[0], b.aabb_max[2] - b.aabb_min[2]);
    if (eff_up.find("MIDDIST") != std::string::npos ||
        (!is_billboard && !is_water && !is_decal && m.is_road == 0u && (b.material_flags & world::kMatFoliage) == 0u &&
         b.lod_tier >= 2u && span_xz >= 80.0f)) {
      m.far = 1u;
    }
  }
  if (b.anim_flag == 5u) {
    m.anim_flag = 5u;
    m.blend = 0u;
    m.far = 0u;
    m.fade = 0u;
    return m;
  }
  if (b.anim_flag == 6u || b.anim_flag == 8u) m.anim_flag = b.anim_flag;
  return m;
}

void append_batch_triangles(const world::WorldVisualBatch& b, uint32_t mat_idx, double origin_x, double origin_z,
                            WorldTriangles& out, size_t& out_tris, std::vector<uint32_t>& remap) {
  if (b.vertices.empty() || b.indices.size() < 3u) return;
  const size_t tri_count = b.indices.size() / 3u;
  const uint8_t grp = ((b.material_flags & world::kMatProp) != 0u)
                          ? uint8_t(world::Surface::kProp)
                          : (((b.material_flags & world::kMatRoad) != 0u) ? 0u : 1u);
  const bool is_billboard = (b.layers == 4u);
  const std::string eff_up = shift::core::upper_ascii(b.effect_name);
  const bool is_led_panel =
      (eff_up.find("COUNTDOWN") != std::string::npos || eff_up.find("FLIPBOOK") != std::string::npos);
  const std::array<float, 3> batch_anchor =
      b.has_placement_origin
          ? std::array<float, 3>{float(double(b.placement_origin[0]) - origin_x), b.placement_origin[1],
                                 float(double(b.placement_origin[2]) - origin_z)}
          : compute_batch_anchor(b, origin_x, origin_z);

  uint32_t pvs_lod_idx = 0u;
  if (b.pvs_lod.valid()) {
    if (out.pvs_lods.empty()) out.pvs_lods.push_back(world::PvsLodSpec{});
    if (out.pvs_lods.back() == b.pvs_lod) {
      pvs_lod_idx = uint32_t(out.pvs_lods.size() - 1u);
    } else {
      pvs_lod_idx = uint32_t(out.pvs_lods.size());
      out.pvs_lods.push_back(b.pvs_lod);
    }
    if (out.tri_pvs_lod.size() < out.material.size()) out.tri_pvs_lod.resize(out.material.size(), 0u);
  }
  const bool track_pvs_lod = (pvs_lod_idx != 0u) || !out.tri_pvs_lod.empty();
  remap.assign(b.vertices.size(), UINT32_MAX);
  for (size_t t = 0; t < tri_count; ++t) {
    const uint32_t i0 = b.indices[t * 3u + 0u];
    const uint32_t i1 = b.indices[t * 3u + 1u];
    const uint32_t i2 = b.indices[t * 3u + 2u];
    if (i0 >= b.vertices.size() || i1 >= b.vertices.size() || i2 >= b.vertices.size()) continue;
    const uint32_t idxs[3] = {i0, i1, i2};
    uint32_t out_idxs[3] = {0u, 0u, 0u};
    for (int k = 0; k < 3; ++k) {
      auto& index = remap[idxs[k]];
      if (index != UINT32_MAX) {
        out.corner_indices.push_back(index);
        out_idxs[k] = index;
        continue;
      }
      index = uint32_t(out.positions.size());
      out.corner_indices.push_back(index);
      out_idxs[k] = index;
      const auto& v = b.vertices[idxs[k]];
      const bool is_world_hdri = (b.mat_consts.shader_flags_hi & world::kWmfHiFm4HdriLogLuv) != 0u;
      if (b.anim_flag == 5u && !is_world_hdri) {
        out.positions.push_back({v.pos[0], v.pos[1], v.pos[2]});
      } else {
        out.positions.push_back({float(double(v.pos[0]) - origin_x), v.pos[1], float(double(v.pos[2]) - origin_z)});
      }
      out.normals.push_back(v.normal);
      out.tangents.push_back(v.tangent);
      out.uv0.push_back({v.uv0[0] * b.uv_scale_offset[0] + b.uv_scale_offset[2],
                         v.uv0[1] * b.uv_scale_offset[1] + b.uv_scale_offset[3]});
      out.uv1.push_back(v.uv1);
      out.uv2.push_back({v.uv2[0], v.uv2[1]});
      const bool raw_tint = (b.anim_flag == 6u);
      const float r = (raw_tint ? 255.0f : float(v.rgba & 0xFFu)) * b.tint_rgba[0];
      const float g = (raw_tint ? 255.0f : float((v.rgba >> 8u) & 0xFFu)) * b.tint_rgba[1];
      const float bl = (raw_tint ? 255.0f : float((v.rgba >> 16u) & 0xFFu)) * b.tint_rgba[2];
      const float a = (raw_tint ? 255.0f : float((v.rgba >> 24u) & 0xFFu)) * b.tint_rgba[3];
      out.vertex_colours.push_back(
          {uint8_t(std::clamp(int(std::lround(r)), 0, 255)), uint8_t(std::clamp(int(std::lround(g)), 0, 255)),
           uint8_t(std::clamp(int(std::lround(bl)), 0, 255)), uint8_t(std::clamp(int(std::lround(a)), 0, 255))});
    }
    const std::array<float, 3> inst_pos =
        is_billboard ? std::array<float, 3>{float(double(b.vertices[i0].pos[0]) - origin_x), b.vertices[i0].pos[1],
                                            float(double(b.vertices[i0].pos[2]) - origin_z)}
                     : batch_anchor;
    out.group.push_back(grp);
    out.material.push_back(mat_idx);
    out.instance.push_back(inst_pos);
    out.tri_rmb_member.push_back(b.rmb_member);
    out.tri_world_oid.push_back(b.world_oid);
    if (track_pvs_lod) out.tri_pvs_lod.push_back(pvs_lod_idx);
    ++out_tris;
    if (is_led_panel || b.anim_flag == 5u) {
      // Emit both windings for unlit emissive LED displays (START gantry & Bose mainstage)
      // so winding flips in the world loader vs GPU builder never backface-cull the screen.
      out.corner_indices.push_back(out_idxs[0]);
      out.corner_indices.push_back(out_idxs[2]);
      out.corner_indices.push_back(out_idxs[1]);
      out.group.push_back(grp);
      out.material.push_back(mat_idx);
      out.instance.push_back(inst_pos);
      out.tri_rmb_member.push_back(b.rmb_member);
      out.tri_world_oid.push_back(b.world_oid);
      if (track_pvs_lod) out.tri_pvs_lod.push_back(pvs_lod_idx);
      ++out_tris;
    }
  }
}

void build_fallback_collision_world(const world::IWorldBackend& backend, const world::MaterialProfile& mat,
                                    const race::MlpCircuitData* mlp, double origin_x, double origin_z,
                                    WorldTriangles& out, size_t& out_tris) {
  out.colours = {
      {mat.asphalt_albedo[0], mat.asphalt_albedo[1], mat.asphalt_albedo[2]},
      {mat.grass_albedo[0], mat.grass_albedo[1], mat.grass_albedo[2]},
      {0.78f, 0.22f, 0.18f},
      {0.55f, 0.52f, 0.45f},
  };
  const auto render_tris = backend.scenery_triangles();
  if (!render_tris.empty()) {
    out.positions.reserve(render_tris.size() * 3u);
    out.group.reserve(render_tris.size());
    for (const auto& tri : render_tris) {
      out.positions.push_back({float(double(tri.a[0]) - origin_x), tri.a[1], float(double(tri.a[2]) - origin_z)});
      out.positions.push_back({float(double(tri.b[0]) - origin_x), tri.b[1], float(double(tri.b[2]) - origin_z)});
      out.positions.push_back({float(double(tri.c[0]) - origin_x), tri.c[1], float(double(tri.c[2]) - origin_z)});
      out.group.push_back(tri.surface < out.colours.size() ? tri.surface : 1u);
      ++out_tris;
    }
    return;
  }
  if (!mlp || mlp->line.points.size() < 2u) return;
  const size_t n = mlp->line.points.size();
  for (size_t i = 0; i < n; ++i) {
    const auto& p0 = mlp->line.points[i];
    const auto& p1 = mlp->line.points[(i + 1u) % n];
    const float dx = p1.x - p0.x;
    const float dz = p1.z - p0.z;
    const float len = std::max(1e-3f, std::hypot(dx, dz));
    const float nx = -dz / len;
    const float nz = dx / len;
    const float hw = 6.5f;
    const std::array<float, 3> a{float(double(p0.x - nx * hw) - origin_x), p0.y,
                                 float(double(p0.z - nz * hw) - origin_z)};
    const std::array<float, 3> b{float(double(p0.x + nx * hw) - origin_x), p0.y,
                                 float(double(p0.z + nz * hw) - origin_z)};
    const std::array<float, 3> c{float(double(p1.x + nx * hw) - origin_x), p1.y,
                                 float(double(p1.z + nz * hw) - origin_z)};
    const std::array<float, 3> d{float(double(p1.x - nx * hw) - origin_x), p1.y,
                                 float(double(p1.z - nz * hw) - origin_z)};
    out.positions.push_back(a);
    out.positions.push_back(b);
    out.positions.push_back(c);
    out.group.push_back(0u);
    out.positions.push_back(a);
    out.positions.push_back(c);
    out.positions.push_back(d);
    out.group.push_back(0u);
    out_tris += 2u;
  }
}

uint32_t float_bits(float v) {
  if (v == 0.0f) v = 0.0f;
  uint32_t bits = 0;
  std::memcpy(&bits, &v, sizeof(bits));
  return bits;
}

struct MaterialKey {
  std::array<uint32_t, 9> tex{};
  std::array<uint8_t, 11> flags{};
  std::array<uint32_t, 39> fbits{};
  bool operator==(const MaterialKey&) const = default;
};

MaterialKey make_material_key(const WorldTriangles::Material& m) {
  MaterialKey k{};
  k.tex = {m.texture, m.layer_b, m.splat, m.light_map, m.normal_map, m.ao_map, m.layer_c, m.spec_map, m.cubemap};
  k.flags = {m.blend,     m.far,      m.decal,   m.layers, m.is_emissive_map, m.is_water,
             m.anim_flag, m.is_grass, m.is_road, m.fade,   m.interior};
  const auto& mc = m.mat_consts;
  k.fbits = {
      float_bits(m.tiling[0]),
      float_bits(m.tiling[1]),
      float_bits(m.tiling[2]),
      float_bits(m.tiling[3]),
      float_bits(m.tiling_c[0]),
      float_bits(m.tiling_c[1]),
      float_bits(m.decal_noise_c4[0]),
      float_bits(m.decal_noise_c4[1]),
      float_bits(m.emissive_force),
      float_bits(mc.c0[0]),
      float_bits(mc.c0[1]),
      float_bits(mc.c0[2]),
      float_bits(mc.c0[3]),
      float_bits(mc.c1[0]),
      float_bits(mc.c1[1]),
      float_bits(mc.c1[2]),
      float_bits(mc.c1[3]),
      float_bits(mc.c2[0]),
      float_bits(mc.c2[1]),
      float_bits(mc.c2[2]),
      float_bits(mc.c2[3]),
      float_bits(mc.c3[0]),
      float_bits(mc.c3[1]),
      float_bits(mc.c3[2]),
      float_bits(mc.c3[3]),
      float_bits(mc.c4[0]),
      float_bits(mc.c4[1]),
      float_bits(mc.c4[2]),
      float_bits(mc.c4[3]),
      float_bits(mc.c5[0]),
      float_bits(mc.c5[1]),
      float_bits(mc.c5[2]),
      float_bits(mc.c5[3]),
      float_bits(mc.wave_vs[0]),
      float_bits(mc.wave_vs[1]),
      mc.shader_flags,
      mc.shader_flags_hi,
      mc.effect_family_id,
      mc.cubemap_tex_record,
  };
  return k;
}

struct MaterialKeyHash {
  size_t operator()(const MaterialKey& k) const {
    uint64_t h = 0x9e3779b97f4a7c15ull;
    auto mix = [&](uint64_t v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); };
    for (uint32_t v : k.tex) mix(v);
    uint64_t packed = 0;
    for (size_t i = 0; i < k.flags.size(); ++i) {
      packed ^= uint64_t(k.flags[i]) << ((i & 7u) * 8u);
    }
    mix(packed);
    for (uint32_t v : k.fbits) mix(v);
    return static_cast<size_t>(h);
  }
};

}  // namespace

bool build_world_triangles_from_batches(const world::IWorldBackend& backend,
                                        std::span<const world::WorldVisualBatch> batches,
                                        const world::MaterialProfile& mat, const void* lights_host_key, double origin_x,
                                        double origin_z, WorldTriangles& out_triangles, size_t& out_world_tris,
                                        size_t& out_xds_textures_used, std::string& error,
                                        const Showroom* resident_check) {
  (void)error;
  out_triangles = WorldTriangles{};
  out_triangles.origin_x = origin_x;
  out_triangles.origin_z = origin_z;
  out_world_tris = 0;
  out_xds_textures_used = 0;
  if (batches.empty()) return true;

  if (lights_host_key) extract_world_light_fixtures(lights_host_key, batches);

  // Prioritize largest surfaces first so texture budget always favors roads, terrain, and buildings.
  std::vector<size_t> order;
  order.reserve(batches.size());
  size_t est_tris = 0, est_vertices = 0;
  for (size_t i = 0; i < batches.size(); ++i) {
    if ((batches[i].material_flags & world::kMatSky) != 0u && (batches[i].material_flags & world::kMatTextured) == 0u)
      continue;
    if (batches[i].vertices.empty() || batches[i].indices.size() < 3u) continue;
    order.push_back(i);
    est_tris += batches[i].indices.size() / 3u;
    est_vertices += std::min(batches[i].vertices.size(), batches[i].indices.size());
  }
  std::sort(order.begin(), order.end(),
            [&](size_t a, size_t b) { return batches[a].indices.size() > batches[b].indices.size(); });

  out_triangles.colours = {
      {mat.asphalt_albedo[0], mat.asphalt_albedo[1], mat.asphalt_albedo[2]},
      {mat.grass_albedo[0], mat.grass_albedo[1], mat.grass_albedo[2]},
      {0.26f, 0.22f, 0.16f},
      {0.06f, 0.12f, 0.16f},
      {0.22f, 0.21f, 0.20f},
      {0.18f, 0.24f, 0.34f},
  };
  out_triangles.positions.reserve(est_vertices);
  out_triangles.normals.reserve(est_vertices);
  out_triangles.uv0.reserve(est_vertices);
  out_triangles.uv1.reserve(est_vertices);
  out_triangles.uv2.reserve(est_vertices);
  out_triangles.vertex_colours.reserve(est_vertices);
  out_triangles.corner_indices.reserve(est_tris * 3u);
  out_triangles.group.reserve(est_tris);
  out_triangles.material.reserve(est_tris);
  out_triangles.instance.reserve(est_tris);
  out_triangles.tri_rmb_member.reserve(est_tris);
  out_triangles.tri_world_oid.reserve(est_tris);
  out_triangles.materials.reserve(std::min<size_t>(order.size(), 2048u));

  WorldTextureCollector tex_collector(backend, out_triangles, out_xds_textures_used, resident_check);
  if (!resident_check && order.size() >= 8u) tex_collector.prefetch_parallel(batches, order);
  std::unordered_map<MaterialKey, uint32_t, MaterialKeyHash> material_map;
  material_map.reserve(std::min<size_t>(order.size(), 2048u));
  std::vector<uint32_t> remap;
  for (size_t idx : order) {
    const auto& b = batches[idx];
    WorldTriangles::Material bm = build_batch_material(b, tex_collector);
    const MaterialKey mk = make_material_key(bm);
    uint32_t mat_idx = 0;
    if (auto it = material_map.find(mk); it != material_map.end()) {
      mat_idx = it->second;
    } else {
      mat_idx = uint32_t(out_triangles.materials.size());
      material_map.emplace(mk, mat_idx);
      out_triangles.materials.push_back(std::move(bm));
    }
    append_batch_triangles(b, mat_idx, origin_x, origin_z, out_triangles, out_world_tris, remap);
  }
  active_multi_game_asset_audit().world_textures_loaded += tex_collector.loaded_count();
  active_multi_game_asset_audit().world_textures_dropped_by_cap += tex_collector.dropped_count();
  return true;
}

bool build_world_triangles_from_backend(const world::IWorldBackend& backend, const world::MaterialProfile& mat,
                                        const race::MlpCircuitData* mlp, const void* lights_host_key, double origin_x,
                                        double origin_z, WorldTriangles& out_triangles, size_t& out_world_tris,
                                        size_t& out_xds_textures_used, std::string& error,
                                        const Showroom* resident_check) {
  const auto batches = backend.visual_batches();
  if (batches.empty()) {
    out_triangles = WorldTriangles{};
    out_triangles.origin_x = origin_x;
    out_triangles.origin_z = origin_z;
    out_world_tris = 0;
    out_xds_textures_used = 0;
    build_fallback_collision_world(backend, mat, mlp, origin_x, origin_z, out_triangles, out_world_tris);
    return true;
  }
  return build_world_triangles_from_batches(backend, batches, mat, lights_host_key, origin_x, origin_z, out_triangles,
                                            out_world_tris, out_xds_textures_used, error, resident_check);
}

}  // namespace carview
