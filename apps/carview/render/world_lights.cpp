#include "render/world_lights.h"

#include "world/world_decoded_batch_cache.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "shift/core/io_utils.h"
#include "shift/core/string_utils.h"
#include "world/open_world_async_streamer.h"
#include "world/tod.h"

namespace carview {
namespace {

struct WorldLightFixture {
  float pos[3]{};
  float color[3]{1.0f, 0.78f, 0.44f};
  float glow_radius_m = 0.85f;
  float point_radius_m = 28.0f;
  float point_intensity = 14.0f;
  bool emit_halo = true;
  bool is_streetlamp = false;
};

struct HubSearchlightSeed {
  std::array<float, 3> pos{};
  bool is_main = false;
};

struct HostLightBank {
  std::vector<WorldLightFixture> batch_lights;
  std::vector<WorldLightFixture> prop_lights;
  std::vector<EventBalloonGpuPose> event_balloons;
  std::vector<HubSearchlightSeed> hub_seeds;
  std::filesystem::path game_root;
};

std::mutex& fixture_store_mutex() {
  static std::mutex mtx;
  return mtx;
}

std::unordered_map<const void*, HostLightBank>& fixture_store() {
  static std::unordered_map<const void*, HostLightBank> store;
  return store;
}

std::filesystem::path& last_game_root_store() {
  static std::filesystem::path last_root;
  return last_root;
}

std::filesystem::path infer_game_root_from_world_dir(const std::filesystem::path& world_dir) {
  if (world_dir.empty()) return {};
  std::error_code ec;
  std::filesystem::path cur = world_dir;
  for (int depth = 0; depth < 5 && !cur.empty(); ++depth) {
    if (std::filesystem::exists(cur / "media" / "animatedobjects.zip", ec) ||
        std::filesystem::exists(cur / "Media" / "animatedobjects.zip", ec) ||
        std::filesystem::exists(cur / "media" / "tracks", ec) ||
        std::filesystem::exists(cur / "Media" / "Tracks", ec)) {
      return cur;
    }
    const auto parent = cur.parent_path();
    if (parent == cur) break;
    cur = parent;
  }
  const auto p3 = world_dir.parent_path().parent_path().parent_path();
  return (!p3.empty() && std::filesystem::is_directory(p3, ec)) ? p3 : std::filesystem::path{};
}

uint64_t quantize_cell_key(float x, float y, float z, float cell_m) {
  const int64_t qx = static_cast<int64_t>(std::llround(x / cell_m));
  const int64_t qy = static_cast<int64_t>(std::llround(y / cell_m));
  const int64_t qz = static_cast<int64_t>(std::llround(z / cell_m));
  return (uint64_t(qx & 0x1FFFFF) << 42u) ^ (uint64_t(qy & 0x1FFFFF) << 21u) ^ uint64_t(qz & 0x1FFFFF);
}

bool parse_xml_attr_float(std::string_view tag, std::string_view attr, float& out) {
  const size_t p = tag.find(attr);
  if (p == std::string_view::npos) return false;
  const size_t q0 = tag.find('"', p + attr.size());
  if (q0 == std::string_view::npos) return false;
  const size_t q1 = tag.find('"', q0 + 1u);
  if (q1 == std::string_view::npos || q1 <= q0 + 1u) return false;
  char buf[48];
  const size_t n = std::min(sizeof(buf) - 1u, q1 - q0 - 1u);
  std::memcpy(buf, tag.data() + q0 + 1u, n);
  buf[n] = '\0';
  char* endp = nullptr;
  const float v = std::strtof(buf, &endp);
  if (endp == buf || !std::isfinite(v)) return false;
  out = v;
  return true;
}

bool classify_emissive_batch(const world::WorldVisualBatch& b, WorldLightFixture& out) {
  if (b.material_flags & (world::kMatSky | world::kMatWater | world::kMatFoliage)) return false;
  const bool is_em = ((b.material_flags & world::kMatEmissive) != 0u) || (b.is_emissive_map > 0u) ||
                     (b.emissive_force > 0.12f) || (b.blend_mode == 3u);
  if (!is_em) return false;

  const float sx = std::max(0.0f, b.aabb_max[0] - b.aabb_min[0]);
  const float sy = std::max(0.0f, b.aabb_max[1] - b.aabb_min[1]);
  const float sz = std::max(0.0f, b.aabb_max[2] - b.aabb_min[2]);
  const float max_ext = std::max({sx, sy, sz});
  if (max_ext < 0.08f || max_ext > 48.0f) return false;

  const std::string hint = shift::core::lower_ascii(b.tex_member_hint);
  const bool is_fest = (hint.find("fest") != std::string::npos || hint.find("tent") != std::string::npos ||
                        hint.find("ferris") != std::string::npos || hint.find("neon") != std::string::npos ||
                        hint.find("circus") != std::string::npos || hint.find("marquee") != std::string::npos ||
                        hint.find("stage") != std::string::npos || hint.find("bose") != std::string::npos ||
                        hint.find("flipbook") != std::string::npos || hint.find("marketplace") != std::string::npos ||
                        hint.find("autoshow") != std::string::npos);
  const bool is_lamp =
      (hint.find("lamp") != std::string::npos || hint.find("light") != std::string::npos ||
       hint.find("glow") != std::string::npos || hint.find("bulb") != std::string::npos || max_ext <= 3.2f);

  out.pos[0] = 0.5f * (b.aabb_min[0] + b.aabb_max[0]);
  out.pos[1] = (sy > 2.5f && is_lamp) ? (b.aabb_max[1] - 0.35f) : (0.5f * (b.aabb_min[1] + b.aabb_max[1]));
  out.pos[2] = 0.5f * (b.aabb_min[2] + b.aabb_max[2]);

  if (is_fest) {
    out.color[0] = 0.98f;
    out.color[1] = 0.90f;
    out.color[2] = 0.95f;
    out.glow_radius_m = std::clamp(0.45f * max_ext, 1.6f, 4.5f);
    out.point_radius_m = 56.0f;
    out.point_intensity = 5.5f;
    out.emit_halo = (max_ext <= 22.0f);
    return true;
  }
  if (is_lamp && max_ext <= 4.5f) {
    out.color[0] = 1.0f;
    out.color[1] = 0.84f;
    out.color[2] = 0.56f;
    out.glow_radius_m = std::clamp(0.55f + 0.20f * max_ext, 0.70f, 1.55f);
    out.point_radius_m = 26.0f;
    out.point_intensity = 5.2f;
    out.emit_halo = true;
    out.is_streetlamp = true;
    return true;
  }
  if (max_ext <= 28.0f) {
    out.color[0] = 1.0f;
    out.color[1] = 0.78f;
    out.color[2] = 0.48f;
    out.glow_radius_m = 0.65f;
    out.point_radius_m = 32.0f;
    out.point_intensity = 2.4f;
    out.emit_halo = false;
    return true;
  }
  return false;
}

void append_glow_list(const std::vector<WorldLightFixture>& list, const std::array<float, 3>& eye_xyz, float fade,
                      float hdr_scale, WorldGlowSpritePod* out_sprites, uint32_t& count, uint32_t max_sprites) {
  constexpr float kMaxDist = 360.0f;
  constexpr float kMaxDist2 = kMaxDist * kMaxDist;
  for (const auto& fx : list) {
    if (count >= max_sprites) break;
    if (!fx.emit_halo) continue;
    const float dx = fx.pos[0] - eye_xyz[0];
    const float dy = fx.pos[1] - eye_xyz[1];
    const float dz = fx.pos[2] - eye_xyz[2];
    const float d2 = dx * dx + dy * dy + dz * dz;
    if (d2 > kMaxDist2 || d2 < 2.25f) continue;
    const float dist = std::sqrt(d2);
    const float atten = fade * std::clamp(1.0f - (dist - 180.0f) / 180.0f, 0.0f, 1.0f);
    const float gain = (fx.is_streetlamp ? 1.05f : 1.25f) * atten * hdr_scale;

    WorldGlowSpritePod s{};
    s.pos_radius[0] = fx.pos[0];
    s.pos_radius[1] = fx.pos[1];
    s.pos_radius[2] = fx.pos[2];
    s.pos_radius[3] = fx.glow_radius_m;
    s.dir_inner[3] = 1.0f;
    s.color_outer[0] = fx.color[0] * gain;
    s.color_outer[1] = fx.color[1] * gain;
    s.color_outer[2] = fx.color[2] * gain;
    s.extra[1] = 0.25f;
    s.extra[2] = kMaxDist;
    s.extra[3] = 1.0f;
    out_sprites[count++] = s;
  }
}

void parse_game_obj_hub_lights_and_balloons(std::string_view gv, std::vector<WorldLightFixture>& out_lights,
                                            std::vector<EventBalloonGpuPose>& out_balloons,
                                            std::vector<HubSearchlightSeed>& out_hubs) {
  out_balloons.clear();
  out_hubs.clear();
  if (gv.empty()) return;
  std::unordered_set<uint64_t> seen_balloons;
  std::unordered_set<uint64_t> seen_hubs;
  size_t gp = 0u;
  size_t bidx = 0u;
  while ((gp = gv.find("GameplayID=\"", gp)) != std::string_view::npos) {
    const size_t g0 = gp + 12u;
    const size_t g1 = gv.find('"', g0);
    if (g1 == std::string_view::npos) break;
    gp = g1 + 1u;
    const std::string gid = shift::core::lower_ascii(gv.substr(g0, g1 - g0));
    const bool is_main_festival = (gid.rfind("festival_", 0) == 0);
    const bool is_regional_hub = !is_main_festival && (gid.find("destination_hub") != std::string::npos);
    const bool is_race_event = (gid.size() >= 2u && gid[0] == 'e' && std::isdigit(static_cast<unsigned char>(gid[1])) &&
                                gid.rfind("e3", 0) != 0);
    const bool is_bucket_list =
        (gid.size() >= 3u && gid[0] == 'b' && gid[1] == 'l' && std::isdigit(static_cast<unsigned char>(gid[2])));
    if (!is_main_festival && !is_regional_hub && !is_race_event && !is_bucket_list) continue;
    const size_t ptag = gv.find("<Pos ", gp);
    if (ptag == std::string_view::npos || ptag - gp > 256u) continue;
    const size_t pend = gv.find('>', ptag);
    if (pend == std::string_view::npos) break;
    const std::string_view tag = gv.substr(ptag, pend - ptag + 1u);
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!parse_xml_attr_float(tag, "x=", x) || !parse_xml_attr_float(tag, "y=", y) ||
        !parse_xml_attr_float(tag, "z=", z)) {
      continue;
    }
    if (std::fabs(x) < 1.0f && std::fabs(z) < 1.0f) continue;
    if (is_main_festival || is_regional_hub) {
      if (seen_hubs.insert(quantize_cell_key(x, 0.0f, z, 18.0f)).second) {
        out_hubs.push_back({{x, y, z}, is_main_festival});
      }
      WorldLightFixture fx{};
      fx.pos[0] = x;
      fx.pos[1] = y + (is_main_festival ? 9.5f : 8.5f);
      fx.pos[2] = z;
      if (is_main_festival) {
        fx.color[0] = 1.00f;
        fx.color[1] = 0.96f;
        fx.color[2] = 0.92f;
        fx.glow_radius_m = 2.4f;
        fx.point_radius_m = 64.0f;
        fx.point_intensity = 7.5f;
        fx.emit_halo = true;
      } else {
        // Regional festival outposts use warm metal-halide floodlights (never artificial magenta/purple orbs).
        fx.color[0] = 0.96f;
        fx.color[1] = 0.90f;
        fx.color[2] = 0.80f;
        fx.glow_radius_m = 1.4f;
        fx.point_radius_m = 32.0f;
        fx.point_intensity = 4.5f;
        fx.emit_halo = true;
      }
      fx.is_streetlamp = false;
      out_lights.push_back(fx);
      if (seen_balloons.insert(quantize_cell_key(x, 0.0f, z, 28.0f)).second) {
        EventBalloonGpuPose bp{};
        bp.base_pos = {x, y, z};
        bp.color_rgb = {0.94f, 0.18f, 0.54f};
        bp.tether_height_m = 23.0f;
        bp.radius_m = 3.4f;
        bp.phase = float(bidx++) * 0.85f;
        out_balloons.push_back(bp);
      }
    } else if (seen_balloons.insert(quantize_cell_key(x, 0.0f, z, 28.0f)).second) {
      EventBalloonGpuPose bp{};
      bp.base_pos = {x, y, z};
      bp.color_rgb =
          is_bucket_list ? std::array<float, 3>{0.26f, 0.78f, 0.24f} : std::array<float, 3>{0.14f, 0.54f, 0.94f};
      bp.tether_height_m = 42.0f + float(bidx % 3u) * 4.0f;
      bp.radius_m = 4.4f;
      bp.phase = float(bidx++) * 0.85f;
      out_balloons.push_back(bp);
    }
  }
}

}  // namespace

std::array<float, 3> transform_render_direction(const float m[16], const std::array<float, 3>& d) {
  const float x = m[0] * d[0] + m[4] * d[1] + m[8] * d[2];
  const float y = m[1] * d[0] + m[5] * d[1] + m[9] * d[2];
  const float z = m[2] * d[0] + m[6] * d[1] + m[10] * d[2];
  const float len = std::sqrt(x * x + y * y + z * z);
  if (len <= 1e-6f) return {0.0f, 1.0f, 0.0f};
  return {x / len, y / len, z / len};
}

std::array<float, 3> shadow_direction_in_model_space(const world::TodState& tod, const float transform[16],
                                                     const std::array<float, 3>& sun_model) {
  if (tod.shadow_light_dir == std::array<float, 3>{}) return sun_model;
  return transform_render_direction(transform, tod.shadow_light_dir);
}

void compute_night_reflect_tint(float night_amt, float out_rgba[4], bool live_cube) {
  const float n = live_cube ? 0.0f : std::clamp(night_amt, 0.0f, 1.0f);
  const float s = 1.0f - 0.88f * n;
  out_rgba[0] = s * (1.0f - 0.14f * n);
  out_rgba[1] = s * (1.0f - 0.06f * n);
  out_rgba[2] = s * (1.0f + 0.35f * n);
  out_rgba[3] = 1.0f;
}

float compute_car_lamp_night_scale(uint8_t lamp_channel, float night_amt, bool hdr_post) {
  if (!hdr_post) return 0.65f;
  const bool rear_em = (lamp_channel == 1u || lamp_channel == 2u || lamp_channel == 3u || lamp_channel == 5u);
  return rear_em ? (1.0f + 0.65f * std::clamp(night_amt, 0.0f, 1.0f)) : 1.0f;
}

void adjust_rear_lamp_glow(float local_z, uint8_t channel_mask, float night_factor, float& inner_cos, float& outer_cos,
                           float& gscale, float& radius_m, float& view_bias_m) {
  if (local_z >= -0.5f || (channel_mask & 0x06u) == 0u) return;
  inner_cos = std::min(inner_cos, 0.65f);
  outer_cos = std::min(outer_cos, 0.20f);
  gscale *= (1.0f + 0.75f * std::clamp(night_factor, 0.0f, 1.0f));
  radius_m = std::max(radius_m, 0.28f);
  view_bias_m = std::max(view_bias_m, 0.24f);
}

struct WorldLightFixtureBatch {
  std::vector<WorldLightFixture> lights;
};

std::shared_ptr<WorldLightFixtureBatch> build_world_light_fixtures_async(
    std::span<const std::shared_ptr<const world::CachedBatchGroup>> groups,
    std::span<const world::WorldVisualBatch> extra_batches) {
  auto res = std::make_shared<WorldLightFixtureBatch>();
  auto& out = res->lights;
  std::unordered_set<uint64_t> seen;
  seen.reserve(512u);
  auto ingest = [&](const world::WorldVisualBatch& b) {
    if (out.size() >= 1024u) return;
    WorldLightFixture fx{};
    if (!classify_emissive_batch(b, fx)) return;
    const float cell = fx.emit_halo ? 3.5f : 10.0f;
    if (!seen.insert(quantize_cell_key(fx.pos[0], fx.pos[1], fx.pos[2], cell)).second) return;
    out.push_back(fx);
  };
  for (const auto& g : groups) {
    if (!g) continue;
    for (const auto& b : g->batches) ingest(b);
  }
  for (const auto& b : extra_batches) ingest(b);
  return res;
}

void install_world_light_fixtures(const void* host_key, std::shared_ptr<WorldLightFixtureBatch> batch) {
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  auto& out = fixture_store()[host_key].batch_lights;
  if (batch) {
    out.swap(batch->lights);
  } else {
    out.clear();
  }
}

void extract_world_light_fixtures(const void* host_key, std::span<const world::WorldVisualBatch> batches) {
  install_world_light_fixtures(host_key, build_world_light_fixtures_async({}, batches));
}

void extract_world_light_fixtures_from_groups(const void* host_key,
                                              std::span<const std::shared_ptr<const world::CachedBatchGroup>> groups,
                                              std::span<const world::WorldVisualBatch> extra_batches) {
  install_world_light_fixtures(host_key, build_world_light_fixtures_async(groups, extra_batches));
}

void ingest_world_coll_obj_lights_text(const void* host_key, std::string_view sv, std::string_view game_objs_xml) {
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  auto& bank = fixture_store()[host_key];
  auto& out = bank.prop_lights;
  out.clear();
  if (!sv.empty()) {
    std::unordered_set<uint64_t> seen;
    seen.reserve(2048u);
    size_t pos = 0u;
    while ((pos = sv.find("PhysicsType=\"", pos)) != std::string_view::npos) {
      const size_t t0 = pos + 13u;
      const size_t t1 = sv.find('"', t0);
      if (t1 == std::string_view::npos) break;
      pos = t1 + 1u;
      const std::string_view type_sv = sv.substr(t0, t1 - t0);
      auto has_ci = [](std::string_view hay, std::string_view needle) {
        if (needle.size() > hay.size()) return false;
        for (size_t i = 0u; i + needle.size() <= hay.size(); ++i) {
          bool ok = true;
          for (size_t j = 0u; j < needle.size(); ++j) {
            if (std::tolower(static_cast<unsigned char>(hay[i + j])) != static_cast<unsigned char>(needle[j])) {
              ok = false;
              break;
            }
          }
          if (ok) return true;
        }
        return false;
      };
      if (!has_ci(type_sv, "streetlight") && !has_ci(type_sv, "lamppost")) continue;
      const std::string type_lo = shift::core::lower_ascii(type_sv);

      const size_t pos_tag = sv.find("<Pos ", pos);
      if (pos_tag == std::string_view::npos || pos_tag - pos > 256u) continue;
      const size_t tag_end = sv.find('>', pos_tag);
      if (tag_end == std::string_view::npos) break;
      const std::string_view tag = sv.substr(pos_tag, tag_end - pos_tag + 1u);
      float x = 0.0f, y = 0.0f, z = 0.0f;
      if (!parse_xml_attr_float(tag, "x=", x) || !parse_xml_attr_float(tag, "y=", y) ||
          !parse_xml_attr_float(tag, "z=", z)) {
        continue;
      }
      const bool is_low = type_lo.find("_low") != std::string::npos;
      const bool is_ornate = type_lo.find("ornate") != std::string::npos ||
                             type_lo.find("swirl") != std::string::npos || type_lo.find("bubble") != std::string::npos;
      const float lamp_h = is_low ? 4.2f : (is_ornate ? 6.2f : 9.4f);
      if (!seen.insert(quantize_cell_key(x, y, z, 4.0f)).second) continue;

      WorldLightFixture fx{};
      fx.pos[0] = x;
      fx.pos[1] = y + lamp_h;
      fx.pos[2] = z;
      fx.color[0] = 1.0f;
      fx.color[1] = is_ornate ? 0.80f : 0.86f;
      fx.color[2] = is_ornate ? 0.52f : 0.68f;
      fx.glow_radius_m = is_low ? 0.36f : 0.44f;
      fx.point_radius_m = 28.0f;
      fx.point_intensity = is_low ? 5.0f : 6.5f;
      fx.emit_halo = true;
      fx.is_streetlamp = true;
      out.push_back(fx);
    }
  }
  parse_game_obj_hub_lights_and_balloons(game_objs_xml, out, bank.event_balloons, bank.hub_seeds);
}

void ingest_world_coll_obj_lights(const void* host_key, const std::filesystem::path& world_dir) {
  const auto inferred_root = infer_game_root_from_world_dir(world_dir);
  if (!inferred_root.empty()) {
    std::lock_guard<std::mutex> lock(fixture_store_mutex());
    fixture_store()[host_key].game_root = inferred_root;
    last_game_root_store() = inferred_root;
  }
  std::string coll_text, gobj_text;
  shift::core::read_text_file(world_dir / "Ribbon_00" / "CollObjs.xml", coll_text);
  shift::core::read_text_file(world_dir / "Ribbon_00" / "GameObjs.xml", gobj_text);
  ingest_world_coll_obj_lights_text(host_key, coll_text, gobj_text);
}

void set_world_game_root(const void* host_key, const std::filesystem::path& game_root) {
  if (game_root.empty()) return;
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  if (host_key != nullptr) fixture_store()[host_key].game_root = game_root;
  last_game_root_store() = game_root;
}

std::filesystem::path resolve_world_game_root(const void* host_key) {
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  if (host_key != nullptr) {
    if (auto it = fixture_store().find(host_key); it != fixture_store().end() && !it->second.game_root.empty()) {
      return it->second.game_root;
    }
  }
  if (!last_game_root_store().empty()) return last_game_root_store();
  if (const char* env_root = std::getenv("SHIFT_GAME_ROOT"); env_root && *env_root) {
    return std::filesystem::path(env_root);
  }
  return {};
}

std::vector<std::array<float, 4>> collect_world_hub_searchlight_anchors(const void* host_key) {
  std::vector<std::array<float, 4>> out;
  auto push_bank = [&](const HostLightBank& bank) {
    for (const auto& h : bank.hub_seeds) out.push_back({h.pos[0], h.pos[1], h.pos[2], h.is_main ? 1.0f : 0.0f});
  };
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  if (host_key != nullptr) {
    if (auto it = fixture_store().find(host_key); it != fixture_store().end()) push_bank(it->second);
    return out;
  }
  for (const auto& [_, bank] : fixture_store()) push_bank(bank);
  return out;
}

std::vector<EventBalloonGpuPose> collect_world_event_balloons(const void* host_key) {
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  auto it = fixture_store().find(host_key);
  if (it == fixture_store().end()) return {};
  return it->second.event_balloons;
}

void clear_world_light_fixtures(const void* host_key) {
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  fixture_store().erase(host_key);
}

namespace {
std::vector<world::WorldGlow> collect_glows_locked(const std::vector<WorldLightFixture>& prop_lights,
                                                   const std::vector<WorldLightFixture>& batch_lights, double origin_x,
                                                   double origin_z) {
  std::vector<world::WorldGlow> glows;
  thread_local std::unordered_set<uint64_t> seen;
  seen.clear();
  const auto extras_ptr = world::latest_streamed_pgeo_extras_shared();
  static const world::StreamedPgeoExtras kEmptyExtras{};
  const auto& extras = extras_ptr ? *extras_ptr : kEmptyExtras;
  glows.reserve(extras.light_glows.size() + prop_lights.size() + batch_lights.size());
  seen.reserve(extras.light_glows.size() + prop_lights.size() + batch_lights.size() + 16u);
  auto push_streamed = [&](const world::StreamedLightGlow& sg) {
    const uint64_t key =
        quantize_cell_key(sg.pos[0], sg.pos[1], sg.pos[2], 1.5f) ^ (sg.is_shaft ? 0x5A5A5A5A5A5A5A5Aull : 0ull);
    if (!seen.insert(key).second) return;
    world::WorldGlow g{};
    g.position = {float(double(sg.pos[0]) - origin_x), sg.pos[1], float(double(sg.pos[2]) - origin_z)};
    g.color = sg.color, g.radius = sg.radius, g.threshold = 0.25f;
    g.point = {sg.color, sg.point_radius, sg.point_intensity, sg.is_streetlamp};
    g.direction = sg.direction, g.shaft_length = sg.shaft_length, g.is_shaft = sg.is_shaft;
    glows.push_back(g);
  };
  for (const auto& sg : extras.light_glows)
    if (sg.point_radius > 0.0f) push_streamed(sg);
  auto push_list = [&](const std::vector<WorldLightFixture>& list) {
    for (const auto& fx : list) {
      const bool fest_point_only = (!fx.emit_halo && !fx.is_streetlamp && fx.point_radius_m >= 24.0f);
      if (!fx.emit_halo && !fest_point_only) continue;
      if (!seen.insert(quantize_cell_key(fx.pos[0], fx.pos[1], fx.pos[2], 1.5f)).second) continue;
      const float gain = fx.is_streetlamp ? 1.05f : 1.25f;
      world::WorldGlow g{};
      g.position = {float(double(fx.pos[0]) - origin_x), fx.pos[1], float(double(fx.pos[2]) - origin_z)};
      g.color = {fx.color[0] * gain, fx.color[1] * gain, fx.color[2] * gain};
      g.radius = fx.emit_halo ? fx.glow_radius_m : 0.0f, g.threshold = 0.25f;
      g.point = {{fx.color[0], fx.color[1], fx.color[2]}, fx.point_radius_m, fx.point_intensity, fx.is_streetlamp};
      glows.push_back(g);
    }
  };
  if (extras.light_glows.empty()) {
    push_list(prop_lights);
    push_list(batch_lights);
  }
  for (const auto& sg : extras.light_glows)
    if (!(sg.point_radius > 0.0f)) push_streamed(sg);
  return glows;
}
}  // namespace

std::vector<world::WorldGlow> collect_world_light_glows(const void* host_key, double origin_x, double origin_z) {
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  static const std::vector<WorldLightFixture> kEmpty;
  auto it = fixture_store().find(host_key);
  return collect_glows_locked(it != fixture_store().end() ? it->second.prop_lights : kEmpty,
                              it != fixture_store().end() ? it->second.batch_lights : kEmpty, origin_x, origin_z);
}

std::vector<world::WorldGlow> build_world_light_glows_async(const void* host_key,
                                                            const WorldLightFixtureBatch* incoming_batch,
                                                            double origin_x, double origin_z) {
  std::vector<WorldLightFixture> prop_copy;
  {
    std::lock_guard<std::mutex> lock(fixture_store_mutex());
    if (auto it = fixture_store().find(host_key); it != fixture_store().end()) prop_copy = it->second.prop_lights;
  }
  static const std::vector<WorldLightFixture> kEmpty;
  return collect_glows_locked(prop_copy, incoming_batch ? incoming_batch->lights : kEmpty, origin_x, origin_z);
}

void fill_showroom_world_point_lights(std::span<const world::WorldGlow> world_glows, const float world_xform[16],
                                      const float eye_render[3], float night_factor, float tunnel_blend,
                                      float dyn_pos[6][4], float dyn_col[6][4], int& dyn_count) {
  const float active = std::max(night_factor, tunnel_blend);
  if (dyn_count >= 6 || active < 0.12f || world_glows.empty()) return;

  struct Cand {
    float rx;
    float ry;
    float rz;
    float d2;
    float score;
    const world::WorldGlow* g;
    bool festival;
  };
  thread_local std::vector<Cand> fest_cands;
  thread_local std::vector<Cand> lamp_cands;
  fest_cands.clear();
  lamp_cands.clear();
  constexpr float kLampMaxDist2 = 64.0f * 64.0f;
  constexpr float kFestMaxDist2 = 185.0f * 185.0f;
  const bool car_space = (std::fabs(eye_render[0]) < 1e-3f && std::fabs(eye_render[2]) < 1e-3f);
  for (const auto& g : world_glows) {
    const float rx = world_xform[0] * g.position[0] + world_xform[4] * g.position[1] + world_xform[8] * g.position[2] +
                     world_xform[12];
    const float ry = world_xform[1] * g.position[0] + world_xform[5] * g.position[1] + world_xform[9] * g.position[2] +
                     world_xform[13];
    const float rz = world_xform[2] * g.position[0] + world_xform[6] * g.position[1] + world_xform[10] * g.position[2] +
                     world_xform[14];
    const float dx = rx - eye_render[0];
    const float dy = ry - eye_render[1];
    const float dz = rz - eye_render[2];
    const float d2 = dx * dx + dy * dy + dz * dz;
    if (!std::isfinite(d2)) continue;
    const bool festival = g.point.radius > 0.0f ? !g.point.streetlamp : g.radius >= 1.4f;
    if (festival) {
      if (d2 <= kFestMaxDist2) {
        const float score = (car_space && rz > -6.0f) ? (d2 * 0.45f) : d2;
        fest_cands.push_back({rx, ry, rz, d2, score, &g, true});
      }
    } else if (d2 <= kLampMaxDist2) {
      lamp_cands.push_back({rx, ry, rz, d2, d2, &g, false});
    }
  }
  if (fest_cands.empty() && lamp_cands.empty()) return;

  std::sort(fest_cands.begin(), fest_cands.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
  const size_t slots = size_t(6 - dyn_count);
  const size_t lamp_sort_n = std::min(slots, lamp_cands.size());
  if (lamp_sort_n > 0u) {
    std::partial_sort(lamp_cands.begin(), lamp_cands.begin() + static_cast<std::ptrdiff_t>(lamp_sort_n),
                      lamp_cands.end(), [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });
  }

  // Reserve up to 2 slots for distinct nearby festival stage washes ahead of the camera so
  // roadside streetlamps do not crowd out a festival tent ~100 m ahead.
  thread_local std::vector<const Cand*> chosen;
  chosen.clear();
  constexpr float kMinFestSep2 = 10.0f * 10.0f;
  const size_t fest_cap = lamp_cands.empty() ? slots : std::min(slots, size_t(2u));
  for (const auto& fc : fest_cands) {
    if (chosen.size() >= fest_cap) break;
    bool too_close = false;
    for (const Cand* prev : chosen) {
      const float sx = fc.rx - prev->rx;
      const float sy = fc.ry - prev->ry;
      const float sz = fc.rz - prev->rz;
      if (sx * sx + sy * sy + sz * sz < kMinFestSep2) {
        too_close = true;
        break;
      }
    }
    if (!too_close) chosen.push_back(&fc);
  }
  for (size_t i = 0; i < lamp_sort_n && chosen.size() < slots; ++i) {
    chosen.push_back(&lamp_cands[i]);
  }
  for (const auto& fc : fest_cands) {
    if (chosen.size() >= slots) break;
    if (std::find(chosen.begin(), chosen.end(), &fc) == chosen.end()) chosen.push_back(&fc);
  }

  const float fade = std::clamp((active - 0.12f) / 0.36f, 0.0f, 1.0f);
  for (const Cand* cp : chosen) {
    if (dyn_count >= 6) break;
    const auto& c = *cp;
    const auto& point = c.g->point;
    const bool authored = point.radius > 0.0f;
    const float fallback_radius = c.festival ? 42.0f : std::clamp(c.g->radius * 36.0f, 18.0f, 34.0f);
    // Fade through the fixture's influence radius before the candidate is culled.
    const float radius = authored ? point.radius : fallback_radius;
    const float limit = std::sqrt(c.festival ? kFestMaxDist2 : kLampMaxDist2);
    const float remaining = (limit - std::sqrt(c.d2)) / std::min(radius, limit);
    const float gain = (authored     ? point.intensity
                        : c.festival ? 3.2f
                                     : 2.2f) *
                       fade * std::clamp(remaining, 0.0f, 1.0f);
    const auto& color = authored ? point.color : c.g->color;
    dyn_pos[dyn_count][0] = c.rx;
    dyn_pos[dyn_count][1] = c.ry;
    dyn_pos[dyn_count][2] = c.rz;
    dyn_pos[dyn_count][3] = radius;
    dyn_col[dyn_count][0] = color[0] * gain;
    dyn_col[dyn_count][1] = color[1] * gain;
    dyn_col[dyn_count][2] = color[2] * gain;
    dyn_col[dyn_count][3] = 0.85f;
    ++dyn_count;
  }
}

void fill_world_dyn_lights(const void* host_key, const float focus_xyz[3], float night_amt, float dyn_pos[6][4],
                           float dyn_col[6][4], int& dyn_count) {
  if (dyn_count >= 6 || night_amt < 0.12f) return;
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  auto it = fixture_store().find(host_key);
  if (it == fixture_store().end()) return;

  struct Cand {
    const WorldLightFixture* fx;
    float d2;
  };
  thread_local std::vector<Cand> cands;
  cands.clear();
  constexpr float kMaxDist2 = 85.0f * 85.0f;
  auto scan = [&](const std::vector<WorldLightFixture>& list) {
    for (const auto& fx : list) {
      const float dx = fx.pos[0] - focus_xyz[0];
      const float dy = fx.pos[1] - focus_xyz[1];
      const float dz = fx.pos[2] - focus_xyz[2];
      const float d2 = dx * dx + dy * dy + dz * dz;
      if (d2 <= kMaxDist2) cands.push_back({&fx, d2});
    }
  };
  scan(it->second.prop_lights);
  scan(it->second.batch_lights);
  if (cands.empty()) return;

  const size_t slots = size_t(6 - dyn_count);
  const size_t take = std::min(slots, cands.size());
  std::partial_sort(cands.begin(), cands.begin() + static_cast<std::ptrdiff_t>(take), cands.end(),
                    [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });

  const float fade = std::clamp((night_amt - 0.10f) / 0.45f, 0.0f, 1.0f);
  for (size_t k = 0; k < take && dyn_count < 6; ++k) {
    const auto& fx = *cands[k].fx;
    const float inten = fx.point_intensity * fade;
    dyn_pos[dyn_count][0] = fx.pos[0];
    dyn_pos[dyn_count][1] = fx.pos[1];
    dyn_pos[dyn_count][2] = fx.pos[2];
    dyn_pos[dyn_count][3] = fx.point_radius_m;
    dyn_col[dyn_count][0] = fx.color[0] * inten;
    dyn_col[dyn_count][1] = fx.color[1] * inten;
    dyn_col[dyn_count][2] = fx.color[2] * inten;
    dyn_col[dyn_count][3] = 0.65f;
    ++dyn_count;
  }
}

void append_world_glow_sprites(const void* host_key, const std::array<float, 3>& eye_xyz, float night_factor,
                               float hdr_scale, WorldGlowSpritePod* out_sprites, uint32_t& count,
                               uint32_t max_sprites) {
  if (!out_sprites || count >= max_sprites || night_factor < 0.12f) return;
  std::lock_guard<std::mutex> lock(fixture_store_mutex());
  auto it = fixture_store().find(host_key);
  if (it == fixture_store().end()) return;
  const float fade = std::clamp((night_factor - 0.10f) / 0.45f, 0.0f, 1.0f);
  append_glow_list(it->second.prop_lights, eye_xyz, fade, hdr_scale, out_sprites, count, max_sprites);
  append_glow_list(it->second.batch_lights, eye_xyz, fade, hdr_scale, out_sprites, count, max_sprites);
}

}  // namespace carview
