#include "pgeo_anim_bridge.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace world {
namespace {

std::mutex g_streamed_extras_mu;
std::shared_ptr<const StreamedPgeoExtras> g_streamed_extras = std::make_shared<StreamedPgeoExtras>();
std::atomic<uint64_t> g_streamed_extras_gen{0u};

struct SyncTrack {
  uint64_t gen = 0u;
  size_t base_pgeo_count = 0u;
  size_t base_crowd_count = 0u;
  bool initialized = false;
};

std::mutex g_sync_mu;
std::unordered_map<const void*, SyncTrack> g_sync_state;

uint64_t quantize_pos_key(float x, float y, float z, float step) {
  const int64_t qx = static_cast<int64_t>(std::llround(x / step));
  const int64_t qy = static_cast<int64_t>(std::llround(y / step));
  const int64_t qz = static_cast<int64_t>(std::llround(z / step));
  return (uint64_t(qx & 0x1FFFFF) << 42u) ^ (uint64_t(qy & 0x1FFFFF) << 21u) ^ uint64_t(qz & 0x1FFFFF);
}

const AnimatedPgeoObject* match_catalog_pgeo(const SpectatorCatalog& cat, const std::string& raw_name) {
  if (cat.pgeo_objects.empty() || raw_name.empty()) return nullptr;
  std::string key = shift::core::lower_ascii(raw_name);
  if (key.rfind("anim_", 0) == 0 && key.size() > 5u) key.erase(0u, 5u);

  // Strip trailing numeric instance suffixes (e.g. "fest_str_ferriswheel-anim4" -> "fest_str_ferriswheel-anim").
  std::string probe = key;
  for (int trim = 0; trim < 6 && !probe.empty(); ++trim) {
    for (const auto& obj : cat.pgeo_objects) {
      if (obj.submeshes.empty()) continue;
      if (shift::core::lower_ascii(obj.name) == probe) return &obj;
    }
    if (!std::isdigit(static_cast<unsigned char>(probe.back()))) break;
    probe.pop_back();
  }
  if (probe.size() >= 6u) {
    for (const auto& obj : cat.pgeo_objects) {
      if (obj.submeshes.empty()) continue;
      const std::string ol = shift::core::lower_ascii(obj.name);
      if (ol.find(probe) != std::string::npos || probe.find(ol) != std::string::npos) return &obj;
    }
  }
  auto find_kw = [&](const char* needle, const char* target) -> const AnimatedPgeoObject* {
    if (key.find(needle) == std::string::npos) return nullptr;
    for (const auto& obj : cat.pgeo_objects) {
      if (!obj.submeshes.empty() && shift::core::lower_ascii(obj.name).find(target) != std::string::npos) return &obj;
    }
    return cat.find_pgeo(target);
  };
  static constexpr std::pair<const char*, const char*> kFallbacks[] = {
      {"ferris", "ferris"},
      {"skymaster", "skymaster"},
      {"equinox", "equinox"},
      {"laser", "lasers"},
      {"autoshow_lights", "autoshow_lights"},
      {"mainstage_lights", "mainstage_lights"},
      {"substage_lights", "substage_lights"},
      {"smallfloorlightstrobe", "smallfloorlightstrobe"},
      {"lightstrobe", "lightstrobe"},
      {"constantglow", "constantglow"},
      {"sparkcannon", "sparkcannon"},
      {"firework", "firework"},
      {"balloon", "balloon"},
  };
  for (const auto& [needle, target] : kFallbacks) {
    if (const auto* hit = find_kw(needle, target)) return hit;
  }
  const bool is_stage_light_name =
      (key.find("lightstrobe") != std::string::npos || key.find("autoshow_lights") != std::string::npos ||
       key.find("substage_lights") != std::string::npos || key.find("mainstage_lights") != std::string::npos ||
       key.find("laser") != std::string::npos || key.find("smallfloorlightstrobe") != std::string::npos);
  if (is_stage_light_name) {
    for (const auto& obj : cat.pgeo_objects) {
      if (!obj.submeshes.empty() && obj.category == AnimatedPgeoCategory::kStageLight) return &obj;
    }
  }
  return nullptr;
}

bool is_sitting_crowd_flag(uint8_t f) {
  // Retail spectators.xml assigns Sitting skeleton only to 0=Sit and 4=LoopingSit.
  return f == 0u || f == 4u;
}

void collect_kind3_crowds(const fh1::PgeoTile& tile, StreamedPgeoExtras& out) {
  if (tile.crowd_chars.empty()) return;
  const std::string nlo = shift::core::lower_ascii(tile.name);
  const bool stage_lit = (nlo.find("fest") != std::string::npos || nlo.find("stage") != std::string::npos ||
                          nlo.find("hub") != std::string::npos || nlo.find("fairground") != std::string::npos);
  const bool name_sit = (nlo.find("sitting") != std::string::npos || nlo.find("_sit") != std::string::npos);

  // A zero-spacing cluster preserves the authored position, elevation, and facing of one spectator.
  StreamedCrowdSpot sp{};
  sp.count = 1;
  sp.spacing = 0.0f;
  sp.stage_lit = stage_lit;
  for (const auto& spectator : tile.crowd_chars) {
    if (spectator.extra_flag != 0u) continue;
    sp.origin = spectator.position;
    sp.face_x = std::sin(spectator.yaw_rad);
    sp.face_z = std::cos(spectator.yaw_rad);
    sp.crowd_flags = spectator.flags;
    sp.sitting = name_sit || is_sitting_crowd_flag(spectator.flags);
    out.crowd_spots.push_back(sp);
  }
}

void collect_kind5_anim(const fh1::PgeoTile& tile, const ResolvePgeoNameFn& resolve_pgeo_name,
                        StreamedPgeoExtras& out) {
  for (const auto& inst : tile.anim_instances) {
    const std::string target_name = resolve_pgeo_name ? resolve_pgeo_name(inst.pgeo_id) : std::string{};
    if (target_name.empty()) continue;
    const float sx = std::sqrt(inst.rows[0][0] * inst.rows[0][0] + inst.rows[0][1] * inst.rows[0][1] +
                               inst.rows[0][2] * inst.rows[0][2]);
    const float sy = std::sqrt(inst.rows[1][0] * inst.rows[1][0] + inst.rows[1][1] * inst.rows[1][1] +
                               inst.rows[1][2] * inst.rows[1][2]);
    const float sz = std::sqrt(inst.rows[2][0] * inst.rows[2][0] + inst.rows[2][1] * inst.rows[2][1] +
                               inst.rows[2][2] * inst.rows[2][2]);
    const float scale = std::clamp(std::cbrt(std::max(sx * sy * sz, 1e-6f)), 0.25f, 4.0f);
    const float yaw = std::atan2(inst.rows[0][2], inst.rows[0][0]);
    out.anim_props.push_back({target_name, inst.translation, yaw, scale, inst.rows, true});
  }
}

}  // namespace

void publish_streamed_pgeo_extras(StreamedPgeoExtras extras) {
  std::lock_guard<std::mutex> lock(g_streamed_extras_mu);
  extras.generation = g_streamed_extras_gen.load(std::memory_order_relaxed) + 1u;
  auto ptr = std::make_shared<StreamedPgeoExtras>(std::move(extras));
  const uint64_t gen = ptr->generation;
  g_streamed_extras = std::move(ptr);
  g_streamed_extras_gen.store(gen, std::memory_order_release);
}

uint64_t streamed_pgeo_extras_generation() {
  return g_streamed_extras_gen.load(std::memory_order_acquire);
}

std::shared_ptr<const StreamedPgeoExtras> latest_streamed_pgeo_extras_shared() {
  std::lock_guard<std::mutex> lock(g_streamed_extras_mu);
  return g_streamed_extras;
}

StreamedPgeoExtras latest_streamed_pgeo_extras() {
  auto ptr = latest_streamed_pgeo_extras_shared();
  return ptr ? *ptr : StreamedPgeoExtras{};
}

std::array<float, 3> sample_streamed_world_lightmap_rgb(double world_x, double world_z) {
  auto ptr = latest_streamed_pgeo_extras_shared();
  if (!ptr) return {0.0f, 0.0f, 0.0f};
  for (const auto& lm : ptr->light_maps) {
    if (!lm.tile || lm.tile->nodes.empty()) continue;
    const double ox = double(lm.origin_xz[0]);
    const double oz = double(lm.origin_xz[1]);
    const double span = double(lm.cell_size_m);
    if (world_x >= ox && world_x < ox + span && world_z >= oz && world_z < oz + span) {
      return fh1::sample_pgeo_lightmap_tile_rgb(*lm.tile, float(world_x), float(world_z));
    }
  }
  return {0.0f, 0.0f, 0.0f};
}

void collect_pgeo_extra_tile(const fh1::PgeoTile& tile, double focus_x, double focus_z, double prop_rad,
                             const ResolvePgeoNameFn& resolve_pgeo_name, StreamedPgeoExtras& out_extras) {
  const double min_x = std::min(double(tile.box_min[0]), double(tile.box_max[0]));
  const double max_x = std::max(double(tile.box_min[0]), double(tile.box_max[0]));
  const double min_z = std::min(double(tile.box_min[2]), double(tile.box_max[2]));
  const double max_z = std::max(double(tile.box_min[2]), double(tile.box_max[2]));
  const double dx = std::max({0.0, min_x - focus_x, focus_x - max_x});
  const double dz = std::max({0.0, min_z - focus_z, focus_z - max_z});
  const double limit = std::max(prop_rad, 650.0);
  if (dx * dx + dz * dz > limit * limit) return;

  if (tile.kind == 3u) {
    collect_kind3_crowds(tile, out_extras);
  } else if (tile.kind == 5u) {
    collect_kind5_anim(tile, resolve_pgeo_name, out_extras);
  } else if (tile.kind == 4u) {
    if (std::fabs(tile.box_min[0]) > 50.0f || std::fabs(tile.box_min[2]) > 50.0f) {
      const std::array<float, 3> ctr{0.5f * (tile.box_min[0] + tile.box_max[0]), tile.box_min[1],
                                     0.5f * (tile.box_min[2] + tile.box_max[2])};
      out_extras.anim_props.push_back({tile.name, ctr, 0.0f, 1.0f});
    }
  } else if (tile.kind == 6u) {
    for (const auto& g : tile.light_glows) {
      // Preserve Group B cylindrical stage shafts (outer_radius >= 4 m) without clamping to 4 m.
      const bool is_shaft = g.is_halo && g.outer_radius >= 4.0f;
      const float halo_r = is_shaft ? std::clamp(g.radius, 0.5f, 20.0f) : std::clamp(g.radius, 0.25f, 4.0f);
      const float pt_r = g.is_halo ? 0.0f : (g.radius > 4.0f ? g.radius : std::clamp(g.radius * 18.0f, 16.0f, 36.0f));
      const float pt_i = g.is_halo ? 0.0f : (g.radius > 4.0f ? 1.0f : (g.radius >= 1.4f ? 2.4f : 1.75f));
      const bool lamp = g.radius < 1.4f;
      out_extras.light_glows.push_back(
          {g.position, g.color, halo_r, pt_r, pt_i, lamp, g.direction, is_shaft ? g.outer_radius : 0.0f, is_shaft});
    }
  } else if (tile.kind == 8u) {
    for (const auto& lm : tile.light_maps) {
      auto sp = lm.nodes.empty() ? std::shared_ptr<const fh1::PgeoLightMapTile>{}
                                 : std::make_shared<fh1::PgeoLightMapTile>(lm);
      out_extras.light_maps.push_back(
          {lm.tile_origin_xz, float(lm.cell_size_m), lm.tile_ix, lm.tile_iz, lm.tex_ref, std::move(sp)});
    }
  }
}

void reset_streamed_pgeo_sync_state(const void* state_key) {
  if (!state_key) return;
  std::lock_guard<std::mutex> lk(g_sync_mu);
  g_sync_state.erase(state_key);
}

void publish_showroom_pgeo_extras_from_zip(const shift::vfs::StreamingZipArchive& bin_zip, double focus_x,
                                           double focus_z) {
  std::vector<fh1::PgeoTile> tiles;
  std::unordered_map<uint32_t, std::string> id_to_name;
  std::vector<uint8_t> bytes;
  for (const auto& m : bin_zip.list_members()) {
    const std::string low = shift::core::lower_ascii(m);
    if (!shift::core::iends_with_ascii(low, ".pgeo")) continue;
    if (!bin_zip.read_member(m, bytes, nullptr) || bytes.empty()) continue;
    fh1::PgeoTile tile{};
    if (!fh1::parse_pgeo_any(bytes, tile, nullptr)) continue;
    const size_t sl = low.find_last_of("/\\");
    const std::string_view leaf =
        (sl == std::string::npos) ? std::string_view(low) : std::string_view(low).substr(sl + 1u);
    if (leaf.size() >= 14u && leaf.rfind("__r00g", 0) == 0 && !tile.name.empty()) {
      uint32_t id = 0u;
      bool ok = true;
      for (size_t i = 6u; i < 11u; ++i) {
        if (leaf[i] < '0' || leaf[i] > '9') {
          ok = false;
          break;
        }
        id = id * 10u + uint32_t(leaf[i] - '0');
      }
      if (ok) id_to_name[id] = tile.name;
    }
    tiles.push_back(std::move(tile));
  }
  StreamedPgeoExtras extras;
  const ResolvePgeoNameFn resolve = [&](uint32_t pgeo_id) -> std::string {
    const auto it = id_to_name.find(pgeo_id);
    return (it != id_to_name.end()) ? it->second : std::string{};
  };
  for (const auto& tile : tiles) {
    if (tile.kind != 2u && tile.kind != 7u) {
      collect_pgeo_extra_tile(tile, focus_x, focus_z, 500.0, resolve, extras);
    }
  }
  publish_streamed_pgeo_extras(std::move(extras));
}

bool sync_streamed_pgeo_to_anim_state(const void* state_key, const SpectatorCatalog& cat,
                                      std::vector<AnimatedWorldPlacement>& pgeo_placements,
                                      std::vector<CrowdCluster>& crowds) {
  const uint64_t cur_gen = streamed_pgeo_extras_generation();
  if (cur_gen == 0u || !state_key) return false;
  bool removed_crowds = false;
  {
    std::lock_guard<std::mutex> lk(g_sync_mu);
    auto& tr = g_sync_state[state_key];
    if (tr.initialized && tr.gen == cur_gen) return false;
    if (!tr.initialized) {
      tr.base_pgeo_count = pgeo_placements.size();
      tr.base_crowd_count = crowds.size();
      tr.initialized = true;
    }
    tr.gen = cur_gen;
    if (pgeo_placements.size() > tr.base_pgeo_count) pgeo_placements.resize(tr.base_pgeo_count);
    removed_crowds = crowds.size() > tr.base_crowd_count;
    if (removed_crowds) crowds.resize(tr.base_crowd_count);
  }

  const StreamedPgeoExtras extras = latest_streamed_pgeo_extras();
  std::unordered_set<uint64_t> seen_anim;
  static constexpr std::array<std::array<uint8_t, 3>, 4> kStagePal{{
      {242, 48, 160},
      {42, 208, 250},
      {216, 164, 255},
      {254, 198, 48},
  }};
  for (size_t i = 0; i < extras.anim_props.size(); ++i) {
    const auto& ap = extras.anim_props[i];
    const AnimatedPgeoObject* obj = match_catalog_pgeo(cat, ap.pgeo_name);
    if (!obj || obj->submeshes.empty()) continue;
    const uint64_t dedup =
        quantize_pos_key(ap.pos[0], ap.pos[1], ap.pos[2], 1.5f) ^ (uint64_t(obj->category) * 0x9e3779b97f4a7c15ull);
    if (!seen_anim.insert(dedup).second) continue;
    AnimatedWorldPlacement pl{};
    pl.pgeo_name = obj->name;
    pl.category = obj->category;
    pl.base_pos = ap.pos;
    pl.yaw = ap.yaw;
    pl.scale = ap.scale;
    const uint64_t pos_h = quantize_pos_key(ap.pos[0], ap.pos[1], ap.pos[2], 0.5f);
    pl.phase = float(pos_h & 0xFFFFu) * (6.2831853f / 65536.0f);
    if (pl.category == AnimatedPgeoCategory::kStageLight) {
      pl.primary_rgb = kStagePal[i % kStagePal.size()];
      pl.secondary_rgb = kStagePal[(i + 1u) % kStagePal.size()];
      pl.accent_rgb = kStagePal[(i + 2u) % kStagePal.size()];
    } else if (pl.category == AnimatedPgeoCategory::kFerrisWheel) {
      pl.primary_rgb = {236, 46, 92};
      pl.secondary_rgb = {252, 212, 48};
      pl.accent_rgb = {38, 158, 224};
    }
    pgeo_placements.push_back(std::move(pl));
  }

  for (const auto& cs : extras.crowd_spots) {
    CrowdCluster cl{};
    cl.origin = cs.origin;
    cl.dir_x = cs.dir_x;
    cl.dir_z = cs.dir_z;
    cl.face_x = cs.face_x;
    cl.face_z = cs.face_z;
    cl.count = cs.count;
    cl.spacing = cs.spacing;
    cl.crowdclass = (cs.crowd_flags < cat.crowdclasses.size()) ? cat.crowdclasses[cs.crowd_flags].name
                                                               : (cs.sitting ? "Sit" : "GigCheer01");
    cl.require_offroad = false;
    cl.stage_lit = cs.stage_lit;
    crowds.push_back(std::move(cl));
  }
  return removed_crowds || !extras.crowd_spots.empty();
}

}  // namespace world
