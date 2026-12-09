#include "pgeo_anim_bridge.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "shift/core/string_utils.h"

namespace world {
namespace {

std::mutex g_streamed_extras_mu;
StreamedPgeoExtras g_streamed_extras{};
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

void collect_kind3_crowds(const fh1::PgeoTile& tile, StreamedPgeoExtras& out) {
  if (tile.crowd_chars.empty()) return;
  const std::string nlo = shift::core::lower_ascii(tile.name);
  const bool stage_lit = (nlo.find("fest") != std::string::npos || nlo.find("stage") != std::string::npos ||
                          nlo.find("hub") != std::string::npos || nlo.find("fairground") != std::string::npos);
  const bool name_sit = (nlo.find("sitting") != std::string::npos || nlo.find("_sit") != std::string::npos);

  // Split large crowd tiles into compact rows of up to 12 spectators anchored at real decoded positions.
  constexpr size_t kChunk = 12u;
  const size_t n = tile.crowd_chars.size();
  for (size_t base = 0u; base < n; base += kChunk) {
    const size_t end = std::min(n, base + kChunk);
    const size_t cnt = end - base;
    const auto& c0 = tile.crowd_chars[base];
    const auto& c1 = tile.crowd_chars[end - 1u];
    float dx = c1.position[0] - c0.position[0];
    float dz = c1.position[2] - c0.position[2];
    const float span = std::hypot(dx, dz);
    float fx = 0.0f;
    float fz = 0.0f;
    bool sitting = name_sit;
    for (size_t i = base; i < end; ++i) {
      fx += std::sin(tile.crowd_chars[i].yaw_rad);
      fz += std::cos(tile.crowd_chars[i].yaw_rad);
      if (tile.crowd_chars[i].flags == 2u) sitting = true;
    }
    const float flen = std::hypot(fx, fz);
    if (flen > 1e-4f) {
      fx /= flen;
      fz /= flen;
    } else {
      fx = 0.0f;
      fz = 1.0f;
    }
    if (span > 0.5f) {
      dx /= span;
      dz /= span;
    } else {
      dx = -fz;
      dz = fx;
    }
    StreamedCrowdSpot sp{};
    sp.origin = c0.position;
    sp.dir_x = dx;
    sp.dir_z = dz;
    sp.face_x = fx;
    sp.face_z = fz;
    sp.count = int(cnt);
    sp.spacing = (cnt > 1u && span > 0.5f) ? std::clamp(span / float(cnt - 1u), 0.75f, 2.2f) : 1.15f;
    sp.sitting = sitting;
    sp.stage_lit = stage_lit;
    out.crowd_spots.push_back(sp);
  }
}

void collect_kind5_anim(const fh1::PgeoTile& tile, const ResolvePgeoNameFn& resolve_pgeo_name,
                        StreamedPgeoExtras& out) {
  for (const auto& inst : tile.anim_instances) {
    const std::string target_name = resolve_pgeo_name ? resolve_pgeo_name(inst.pgeo_id) : std::string{};
    if (target_name.empty()) continue;
    const std::string tlo = shift::core::lower_ascii(target_name);
    if (tlo.find("constantglow") != std::string::npos) {
      StreamedLightGlow gl{};
      gl.pos = {inst.translation[0], inst.translation[1] + 4.5f, inst.translation[2]};
      gl.color = {1.0f, 0.18f, 0.80f};
      gl.radius = 4.5f;
      out.light_glows.push_back(gl);
      continue;
    }
    const bool is_stage_light =
        (tlo.find("lightstrobe") != std::string::npos || tlo.find("autoshow_lights") != std::string::npos ||
         tlo.find("substage_lights") != std::string::npos || tlo.find("mainstage_lights") != std::string::npos ||
         tlo.find("laser") != std::string::npos);
    if (is_stage_light || tlo.find("sparkcannon") != std::string::npos) {
      const bool is_spark = (tlo.find("sparkcannon") != std::string::npos);
      const bool is_floor = (tlo.find("smallfloor") != std::string::npos);
      StreamedLightGlow gl{};
      gl.pos = {inst.translation[0], inst.translation[1] + (is_floor ? 1.2f : 3.2f), inst.translation[2]};
      gl.color = is_spark ? std::array<float, 3>{1.0f, 0.78f, 0.28f} : std::array<float, 3>{0.42f, 0.84f, 1.0f};
      gl.radius = is_floor ? 1.5f : 2.4f;
      out.light_glows.push_back(gl);
    }
    const float rx = inst.rows[0][0];
    const float rz = inst.rows[0][2];
    const float scale = std::clamp(std::hypot(rx, rz), 0.25f, 3.0f);
    const float yaw = std::atan2(rz, rx);
    out.anim_props.push_back({target_name, inst.translation, yaw, scale});
  }
}

}  // namespace

void publish_streamed_pgeo_extras(StreamedPgeoExtras extras) {
  const uint64_t next_gen = g_streamed_extras_gen.fetch_add(1u, std::memory_order_acq_rel) + 1u;
  extras.generation = next_gen;
  std::lock_guard<std::mutex> lock(g_streamed_extras_mu);
  g_streamed_extras = std::move(extras);
}

uint64_t streamed_pgeo_extras_generation() {
  return g_streamed_extras_gen.load(std::memory_order_acquire);
}

StreamedPgeoExtras latest_streamed_pgeo_extras() {
  std::lock_guard<std::mutex> lock(g_streamed_extras_mu);
  return g_streamed_extras;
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
      out_extras.light_glows.push_back({g.position, g.color, g.radius});
    }
  }
}

bool sync_streamed_pgeo_to_anim_state(const void* state_key, const SpectatorCatalog& cat,
                                      std::vector<AnimatedWorldPlacement>& pgeo_placements,
                                      std::vector<CrowdCluster>& crowds) {
  const uint64_t cur_gen = streamed_pgeo_extras_generation();
  if (cur_gen == 0u || !state_key) return false;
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
    if (crowds.size() > tr.base_crowd_count) crowds.resize(tr.base_crowd_count);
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
    pl.phase = float(i) * 0.73f;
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

  bool crowds_changed = !extras.crowd_spots.empty();
  std::unordered_set<uint64_t> seen_crowd;
  for (const auto& c : crowds) {
    seen_crowd.insert(quantize_pos_key(c.origin[0], 0.0f, c.origin[2], 4.0f));
  }
  for (const auto& cs : extras.crowd_spots) {
    if (!seen_crowd.insert(quantize_pos_key(cs.origin[0], 0.0f, cs.origin[2], 4.0f)).second) continue;
    CrowdCluster cl{};
    cl.origin = cs.origin;
    cl.dir_x = cs.dir_x;
    cl.dir_z = cs.dir_z;
    cl.face_x = cs.face_x;
    cl.face_z = cs.face_z;
    cl.count = cs.count;
    cl.spacing = cs.spacing;
    cl.crowdclass = cs.sitting ? "Sit_Idle" : "GigCheer01";
    cl.stage_lit = cs.stage_lit;
    crowds.push_back(std::move(cl));
  }
  return crowds_changed;
}

}  // namespace world
