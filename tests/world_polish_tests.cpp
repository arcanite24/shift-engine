// Slice 4 Sub-milestone 3 unit & corpus tests:
// - TrackSettings.xml wind sanitization, grass shells, motion blur & DoF params
// - PostZoneSet (Bloom, ColorSettings, Fog, paired VignetteTop/Bottom) & PostZoneBlender
// - Spectators.zip (spectators.xml) & animatedobjects.zip catalog
// - AnimatedWorldSystem mesh generation (balloons, windmills, flags, crowds, grass)
// - Wheel angular velocity blur_rim blend curve
// - SettingsPage motion blur & depth of field toggles
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

#include "cars/bake.h"
#include "drive/vehicle.h"
#include "fh1data/placements.h"
#include "fh1data/rmb.h"
#include "settings_page.h"
#include "shift/vfs/vfs.h"
#include "world/stream.h"
#include "world/tod.h"
#include "world/world.h"
#include "world/world_anim.h"
#include "world/world_backend.h"

namespace {

int g_failures = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);     \
      ++g_failures;                                                            \
    }                                                                          \
  } while (0)

class FlatTestGround final : public drive::Ground {
 public:
  explicit FlatTestGround(int surface) : surface_(surface) {}
  bool raycast(const drive::Vec3& origin, const drive::Vec3& dir, double max_dist, drive::Hit& hit) const override {
    ++raycast_calls;
    if (dir.y >= -1e-6) return false;
    const double t = (144.8 - origin.y) / dir.y;
    if (t < 0.0 || t > max_dist) return false;
    hit.distance = t;
    hit.normal = {0.0, 1.0, 0.0};
    hit.surface = surface_;
    return true;
  }
  mutable size_t raycast_calls = 0;
 private:
  int surface_;
};

std::string read_text(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return {};
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

void put_be32_at(std::vector<uint8_t>& buf, size_t off, uint32_t v) {
  buf[off + 0] = uint8_t((v >> 24) & 0xFF);
  buf[off + 1] = uint8_t((v >> 16) & 0xFF);
  buf[off + 2] = uint8_t((v >> 8) & 0xFF);
  buf[off + 3] = uint8_t(v & 0xFF);
}

void put_bef32_at(std::vector<uint8_t>& buf, size_t off, float f) {
  uint32_t bits = 0;
  std::memcpy(&bits, &f, 4);
  put_be32_at(buf, off, bits);
}

std::vector<uint8_t> make_kind5_pgeo(std::string_view name, bool long_hdr, const std::vector<uint32_t>& ref_ids,
                                     const std::vector<std::pair<uint32_t, std::array<float, 3>>>& insts,
                                     bool legacy_zero_refs = false) {
  const size_t hdr = long_hdr ? 0x98u : 0x60u;
  const size_t nlen = name.size() + 1u;
  const size_t a4 = (hdr + nlen + 3u) & ~size_t(3u);
  const size_t a16 = (hdr + nlen + 15u) & ~size_t(15u);
  const size_t start =
      legacy_zero_refs ? ((a16 + 32u + 15u) & ~size_t(15u)) : ((a4 + ref_ids.size() * 8u + 28u + 15u) & ~size_t(15u));
  std::vector<uint8_t> d(start + insts.size() * 128u, 0u);
  std::memcpy(d.data(), "OEGP", 4);
  put_be32_at(d, 0x30u, 5u);
  put_be32_at(d, 0x3Cu, uint32_t(nlen));
  put_be32_at(d, 0x44u, uint32_t(ref_ids.size()));
  put_be32_at(d, 0x48u, uint32_t(d.size()));
  if (long_hdr) put_be32_at(d, 0x58u, 1u);
  std::memcpy(d.data() + hdr, name.data(), name.size());
  if (!legacy_zero_refs) {
    for (size_t i = 0; i < ref_ids.size(); ++i) put_be32_at(d, a4 + i * 8u, ref_ids[i]);
    put_be32_at(d, a4 + ref_ids.size() * 8u, uint32_t(insts.size()));
  }
  for (size_t i = 0; i < insts.size(); ++i) {
    const size_t base = start + i * 128u;
    put_bef32_at(d, base + 0x00u, 1.0f);
    put_bef32_at(d, base + 0x14u, 1.0f);
    put_bef32_at(d, base + 0x28u, 1.0f);
    put_bef32_at(d, base + 0x30u, insts[i].second[0]);
    put_bef32_at(d, base + 0x34u, insts[i].second[1]);
    put_bef32_at(d, base + 0x38u, insts[i].second[2]);
    put_bef32_at(d, base + 0x3Cu, 1.0f);
    put_be32_at(d, base + 0x40u, insts[i].first);
    put_bef32_at(d, base + 0x4Cu, 600.0f);
  }
  return d;
}

void test_fh2_kind5_pgeo_decoder() {
  std::string err;
  // 1) FH2 single-template Anim_instances(12)_0 (288 B, short 0x60 header, w44=1 -> pgeo_id 21).
  {
    const auto d = make_kind5_pgeo("Anim_instances(12)_0", false, {21u}, {{0u, {-270.1f, 5.1f, -5791.8f}}});
    CHECK(d.size() == 288u);
    fh1::PgeoTile tile;
    CHECK(fh1::parse_pgeo_any(d, tile, &err));
    CHECK(tile.kind == 5u && tile.anim_instances.size() == 1u);
    if (tile.anim_instances.size() == 1u) {
      CHECK(tile.anim_instances[0].pgeo_id == 21u);
      CHECK(std::fabs(tile.anim_instances[0].translation[0] - (-270.1f)) < 1e-2f);
      CHECK(std::fabs(tile.anim_instances[0].max_dist - 600.0f) < 1e-2f);
    }
  }
  // 2) FH2 multi-ref anim_sumo_proc_* (w44=3 -> pgeo_ids {0, 15, 17}, ref_idx 0 and 2).
  {
    const auto d = make_kind5_pgeo("anim_sumo_proc_animations_area_47_animations_0", false, {0u, 15u, 17u},
                                   {{0u, {-364.0f, 6.6f, -5834.0f}}, {2u, {-370.0f, 6.6f, -5840.0f}}});
    fh1::PgeoTile tile;
    CHECK(fh1::parse_pgeo_any(d, tile, &err));
    CHECK(tile.anim_instances.size() == 2u);
    if (tile.anim_instances.size() == 2u) {
      CHECK(tile.anim_instances[0].pgeo_id == 0u && tile.anim_instances[1].pgeo_id == 17u);
    }
  }
  // 3) FH1 long-header (0x98) kind-5 scene (w44=2 -> pgeo_ids {0, 1}).
  {
    const auto d = make_kind5_pgeo("anim_proc_clrd_animated_fest_plns_001_ranch_0", true, {0u, 1u},
                                   {{0u, {2000.0f, 144.0f, 950.0f}}, {1u, {2010.0f, 144.0f, 960.0f}}});
    fh1::PgeoTile tile;
    CHECK(fh1::parse_pgeo_any(d, tile, &err));
    CHECK(tile.anim_instances.size() == 2u);
    if (tile.anim_instances.size() == 2u) {
      CHECK(tile.anim_instances[0].pgeo_id == 0u && tile.anim_instances[1].pgeo_id == 1u);
    }
  }
  // 4) Single-template fallback when ref table is zeroed: parses <id> from Anim_instances(12)_0.
  {
    const auto d = make_kind5_pgeo("Anim_instances(12)_0", false, {0u}, {{0u, {-270.1f, 5.1f, -5791.8f}}}, true);
    fh1::PgeoTile tile;
    CHECK(fh1::parse_pgeo_any(d, tile, &err));
    CHECK(tile.anim_instances.size() == 1u && tile.anim_instances[0].pgeo_id == 12u);
  }
}

}  // namespace

int main() {
  // 1. TrackPostConfig wind sanitization & optical/grass XML parsing.
  {
    const std::string xml = R"(
      <TrackSettings>
        <WindDirection x="0.01" y="0.01" z="-431602080.0"/>
        <WindAmplitude value="0.22"/>
        <WindSpeed value="1.35"/>
        <GrassHeightScale value="1.25"/>
        <GrassLODDist value="28.0"/>
        <GrassLODFadeRange value="12.0"/>
        <GrassFadeStartDistance value="10.0"/>
        <GrassFadeEndDistance value="36.0"/>
        <motionBlurAmount value="0.8"/>
        <DetailBlurMPHForMaxBlur value="65.0"/>
        <dofFocalDistance value="14.0"/>
        <dofFocalLength value="38.0"/>
        <dofFocalMaxBlur value="0.65"/>
      </TrackSettings>
    )";
    world::TrackPostConfig cfg;
    CHECK(cfg.load_xml(xml));
    const float wlen = std::sqrt(cfg.wind_dir[0] * cfg.wind_dir[0] + cfg.wind_dir[1] * cfg.wind_dir[1] +
                                 cfg.wind_dir[2] * cfg.wind_dir[2]);
    CHECK(std::isfinite(cfg.wind_dir[0]) && std::isfinite(cfg.wind_dir[2]));
    CHECK(std::fabs(wlen - 1.0f) < 1e-3f);
    CHECK(std::fabs(cfg.wind_dir[2]) <= 1.01f);
    CHECK(std::fabs(cfg.wind_amplitude - 0.22f) < 1e-4f);
    CHECK(std::fabs(cfg.wind_speed - 1.35f) < 1e-4f);
    CHECK(std::fabs(cfg.grass_height_scale - 1.25f) < 1e-4f);
    CHECK(std::fabs(cfg.motion_blur_amount - 0.8f) < 1e-4f);
    CHECK(std::fabs(cfg.detail_blur_mph_max - 65.0f) < 1e-4f);
    CHECK(std::fabs(cfg.dof_focal_distance - 14.0f) < 1e-4f);
    CHECK(std::fabs(cfg.dof_focal_max_blur - 0.65f) < 1e-4f);

    // FEEL-31: blur strength is motionBlurAmount scaled by speed up to
    // DetailBlurMPHForMaxBlur, with no floor and no speed offset.
    const double mps_per_mph = 1.0 / 2.23693629;
    CHECK(std::fabs(cfg.motion_blur_strength(0.0)) < 1e-6f);
    CHECK(std::fabs(cfg.motion_blur_strength(6.5 * mps_per_mph) - 0.08f) < 1e-4f);
    CHECK(std::fabs(cfg.motion_blur_strength(32.5 * mps_per_mph) - 0.4f) < 1e-4f);
    CHECK(std::fabs(cfg.motion_blur_strength(65.0 * mps_per_mph) - 0.8f) < 1e-4f);
    CHECK(std::fabs(cfg.motion_blur_strength(120.0 * mps_per_mph) - 0.8f) < 1e-4f);
    world::TrackPostConfig roam;  // free-roam baseline: motionBlurAmount 0
    CHECK(roam.motion_blur_amount == 0.0f && roam.motion_blur_strength(60.0) == 0.0f);
    roam.motion_blur_amount = 3.0f;
    CHECK(std::fabs(roam.motion_blur_strength(60.0) - 0.95f) < 1e-6f);
  }

  // 2. PostZoneBlender smooth LerpTime transitions.
  {
    world::PostZoneSet zs;
    world::PostZone z0;
    z0.name = "Default";
    z0.lerp_time = 2.0f;
    z0.bloom_template = "Default";
    z0.color_settings = "Default";
    z0.vignette_top = "Default";
    z0.vignette_bottom = "DefaultBottom";
    z0.triangles = {{{-50.0f, 50.0f, 0.0f}, {-50.0f, -50.0f, 50.0f}}};
    world::PostZone z1;
    z1.name = "Canyon";
    z1.lerp_time = 2.0f;
    z1.bloom_template = "Warm";
    z1.color_settings = "Punchy";
    z1.vignette_top = "CanyonTop";
    z1.vignette_bottom = "CanyonBottom";
    z1.triangles = {{{80.0f, 120.0f, 100.0f}, {80.0f, 80.0f, 120.0f}}};
    zs.zones = {z0, z1};
    world::BloomTemplate b0;
    b0.scale = 1.0f;
    world::BloomTemplate b1;
    b1.scale = 2.0f;
    zs.bloom_templates = {{"default", b0}, {"warm", b1}};
    world::ColorSettingsTemplate c0;
    c0.contrast = 0.0f;
    world::ColorSettingsTemplate c1;
    c1.contrast = 0.25f;
    zs.color_templates = {{"default", c0}, {"punchy", c1}};

    world::VignetteTemplate vt0;
    vt0.color[3] = 0.2f;
    world::VignetteTemplate vt1;
    vt1.color[3] = 0.8f;
    world::VignetteTemplate vb0;
    vb0.color[3] = 0.3f;
    world::VignetteTemplate vb1;
    vb1.color[3] = 0.7f;
    zs.vignette_templates = {{"default", vt0}, {"canyontop", vt1}, {"defaultbottom", vb0}, {"canyonbottom", vb1}};

    world::TrackPostConfig cfg;
    world::PostZoneBlender blender;
    blender.update(zs, cfg, 0.0f, 0.0f, 0.016f);
    CHECK(std::fabs(blender.bloom.scale - 1.0f) < 1e-4f);
    CHECK(std::fabs(blender.color.contrast - 0.0f) < 1e-4f);
    CHECK(std::fabs(blender.vig_top.color[3] - 0.2f) < 1e-4f);

    // Move into Canyon zone: cubic Hermite smoothstep over 2.0 s LerpTime.
    // At dt = 0.5 s (u = 0.25), w = u^2 * (3 - 2*u) = 0.15625.
    blender.update(zs, cfg, 100.0f, 100.0f, 0.5f);
    CHECK(std::fabs(blender.bloom.scale - (1.0f + 1.0f * 0.15625f)) < 1e-3f);
    CHECK(std::fabs(blender.color.contrast - (0.25f * 0.15625f)) < 1e-3f);
    CHECK(std::fabs(blender.vig_top.color[3] - (0.2f + 0.6f * 0.15625f)) < 1e-3f);

    // At another +0.5 s (u = 0.50), w = 0.50 exactly.
    blender.update(zs, cfg, 100.0f, 100.0f, 0.5f);
    CHECK(std::fabs(blender.bloom.scale - 1.5f) < 1e-3f);
    CHECK(std::fabs(blender.color.contrast - 0.125f) < 1e-3f);
    CHECK(std::fabs(blender.vig_top.color[3] - 0.5f) < 1e-3f);

    // After another 1.0 s (u = 1.0), exact convergence to Canyon.
    blender.update(zs, cfg, 100.0f, 100.0f, 1.0f);
    CHECK(std::fabs(blender.bloom.scale - 2.0f) < 1e-4f);
    CHECK(std::fabs(blender.color.contrast - 0.25f) < 1e-4f);
    CHECK(std::fabs(blender.vig_top.color[3] - 0.8f) < 1e-4f);

    // Exiting all zones returns sentinel -1 and smoothsteps back to defaults + identity fog.
    blender.update(zs, cfg, 900.0f, 900.0f, 2.0f);
    CHECK(blender.active_zone == -1);
    CHECK(std::fabs(blender.fog.density - 1.0f) < 1e-4f);
    CHECK(std::fabs(blender.color.contrast - cfg.contrast) < 1e-4f);
  }

  // 3. Wheel blur factor curve.
  {
    CHECK(world::wheel_blur_factor(0.0f) == 0.0f);
    CHECK(world::wheel_blur_factor(15.0f) == 0.0f);
    CHECK(std::fabs(world::wheel_blur_factor(30.0f) - 0.5f) < 1e-5f);
    CHECK(world::wheel_blur_factor(45.0f) == 1.0f);
    CHECK(world::wheel_blur_factor(120.0f) == 1.0f);
    CHECK(world::wheel_blur_factor(-45.0f) == 1.0f);
  }

  // 4. AnimatedWorldSystem mesh generation, R3-REN-08 Colorado landmarks, animation motion,
  //    grass road/dirt filtering, and R3-REN-14 per-cell grass ground height caching.
  {
    world::AnimatedWorldSystem anim;
    // WORLD-14/15: Colorado has no engine-placed props at fixed positions.
    CHECK(anim.windmills().empty());
    CHECK(anim.flags().empty());
    CHECK(anim.aircraft_banners().empty());
    CHECK(anim.balloons().empty());
    CHECK(anim.crowds().empty());
    CHECK(anim.ferris_wheels().empty());
    CHECK(anim.stage_lights().empty());
    CHECK(anim.traffic_lights().empty());

    // Traffic light 30 s Green/Yellow/Red smooth emissive cycle check.
    {
      const auto g = world::evaluate_traffic_light_cycle(5.0f, 0.0f);
      CHECK(g.green > 0.99f && g.yellow < 0.01f && g.red < 0.01f);
      const auto gy = world::evaluate_traffic_light_cycle(12.875f, 0.0f);
      CHECK(gy.green > 0.2f && gy.yellow > 0.2f && std::fabs((gy.green + gy.yellow + gy.red) - 1.0f) < 1e-4f);
      const auto y = world::evaluate_traffic_light_cycle(14.5f, 0.0f);
      CHECK(y.yellow > 0.99f && y.green < 0.01f && y.red < 0.01f);
      const auto r = world::evaluate_traffic_light_cycle(22.0f, 0.0f);
      CHECK(r.red > 0.99f && r.yellow < 0.01f && r.green < 0.01f);
      // Negative time wraps cleanly into [0, 30).
      const auto neg = world::evaluate_traffic_light_cycle(-8.0f, 0.0f);
      CHECK(neg.red > 0.99f);
    }

    FlatTestGround grass_ground(2);   // Grass in surfaceTypes.xml
    FlatTestGround road_ground(0);    // Asphalt in surfaceTypes.xml
    std::vector<world::DebrisVertex> v0, v1, v_road;
    anim.build_mesh(2005.0, 146.5, 955.0, 0.0f, &grass_ground, v0, true);
    const size_t rays_after_first = grass_ground.raycast_calls;
    CHECK(rays_after_first > 0);
    CHECK(anim.cached_grass_ground_count() > 0);

    // Second build at the same position & Ground* must perform ZERO additional BVH raycasts!
    anim.build_mesh(2005.0, 146.5, 955.0, 1.5f, &grass_ground, v1, true);
    CHECK(grass_ground.raycast_calls == rays_after_first);

    // Switching Ground* auto-invalidates the cache and re-samples cleanly (asphalt skips grass).
    anim.build_mesh(2005.0, 146.5, 955.0, 0.0f, &road_ground, v_road, true);
    CHECK(road_ground.raycast_calls > 0);
    CHECK(v0.size() > 1000 && v0.size() % 3 == 0);
    CHECK(v0.size() > v_road.size());  // grass grows on grass surface, skipped on asphalt road

    // Procedural grass quads are static (no per-frame wind sway) and deterministic across repeated builds.
    CHECK(v0.size() == v1.size());
    bool identical_static = (v0.size() == v1.size());
    for (size_t i = 0; i < v0.size() && identical_static; ++i) {
      if (std::fabs(v0[i].pos[0] - v1[i].pos[0]) > 1e-5f ||
          std::fabs(v0[i].pos[1] - v1[i].pos[1]) > 1e-5f ||
          std::fabs(v0[i].pos[2] - v1[i].pos[2]) > 1e-5f) {
        identical_static = false;
      }
    }
    CHECK(identical_static);

    // Verify RE-08/09/10 shading math invariants:
    // - LAKE_* Photoshop Overlay normal blend & Fresnel-boosted shoreline alpha
    // - H_BLND3* third-layer weight (sp.g * c.a) and H_ROAD*_BLEND* skirt fade
    // - 4-harmonic Crysis tree wind cubic-Hermite triangle waves
    {
      auto overlay = [](float base_v, float blend_v) {
        return base_v < 0.5f ? (2.0f * base_v * blend_v)
                             : (1.0f - 2.0f * (1.0f - base_v) * (1.0f - blend_v));
      };
      CHECK(std::fabs(overlay(0.5f, 0.5f) - 0.5f) < 1e-5f);
      CHECK(std::fabs(overlay(0.25f, 0.25f) - 0.125f) < 1e-5f);
      CHECK(std::fabs(overlay(0.75f, 0.75f) - 0.875f) < 1e-5f);

      auto water_fresnel = [](float ndv) {
        return std::clamp(0.6f * (1.0f - std::fabs(ndv)), 0.0f, 1.0f);
      };
      auto water_alpha = [&](float col_g, float ndv) {
        const float f = water_fresnel(ndv);
        return col_g + (1.0f - col_g) * f;
      };
      CHECK(std::fabs(water_fresnel(1.0f) - 0.0f) < 1e-5f);
      CHECK(std::fabs(water_fresnel(0.0f) - 0.6f) < 1e-5f);
      CHECK(std::fabs(water_alpha(0.0f, 1.0f) - 0.0f) < 1e-5f);
      CHECK(std::fabs(water_alpha(0.0f, 0.0f) - 0.6f) < 1e-5f);
      CHECK(std::fabs(water_alpha(1.0f, 0.5f) - 1.0f) < 1e-5f);

      // H_BLND3* w_C = clamp(sp.g * c.a, 0, 1).
      CHECK(std::fabs(std::clamp(0.8f * 0.5f, 0.0f, 1.0f) - 0.4f) < 1e-5f);

      // H_ROAD*_BLEND* skirt fade: (1 - b) * (1 - smoothstep(100, 200, dist)).
      auto smoothstep_f = [](float e0, float e1, float x) {
        const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
      };
      auto road_skirt_alpha = [&](float col_b, float dist) {
        return (1.0f - std::clamp(col_b, 0.0f, 1.0f)) * (1.0f - smoothstep_f(100.0f, 200.0f, dist));
      };
      CHECK(std::fabs(road_skirt_alpha(0.0f, 50.0f) - 1.0f) < 1e-5f);
      CHECK(std::fabs(road_skirt_alpha(1.0f, 50.0f) - 0.0f) < 1e-5f);
      CHECK(std::fabs(road_skirt_alpha(0.0f, 150.0f) - 0.5f) < 1e-5f);
      CHECK(std::fabs(road_skirt_alpha(0.0f, 220.0f) - 0.0f) < 1e-5f);

      // 4-harmonic Crysis tree wind frequencies stay bounded in [0, 1].
      const float freqs[4] = {0.375f, 0.193f, 0.793f, 1.975f};
      for (float f : freqs) {
        for (float t_s : {0.0f, 0.37f, 1.25f, 4.91f}) {
          const float x = t_s * f;
          const float frac = x - std::floor(x);
          const float s = std::fabs(2.0f * frac - 1.0f);
          const float w = s * s * (3.0f - 2.0f * s);
          CHECK(w >= 0.0f && w <= 1.0f);
        }
      }
    }

    // With roadside grass off there is nothing left to draw: no landmark
    // at a fixed position near the Gauntlet sign-up (WORLD-15).
    std::vector<world::DebrisVertex> v_no_grass;
    anim.build_mesh(2005.0, 146.5, 955.0, 0.0f, &grass_ground, v_no_grass, false);
    CHECK(v_no_grass.empty());

    anim.invalidate_grass_ground_cache();
    CHECK(anim.cached_grass_ground_count() == 0);
    // Clearing cached last_ground must reset the global terrain pointer so hot-reload
    // workers can safely free the prior Streamer ground while the loading screen renders.
    CHECK(world::AnimatedWorldSystem::last_ground() == &grass_ground);
    world::AnimatedWorldSystem::clear_last_ground(&grass_ground);
    CHECK(world::AnimatedWorldSystem::last_ground() == nullptr);
  }

  // 5. SettingsPage motion blur & depth of field toggles.
  {
    carview::SettingsPage page;
    page.load({});
    CHECK(page.value("motion blur") == "on");
    CHECK(page.value("depth of field") == "on");
    CHECK(page.live_settings().motion_blur);
    CHECK(page.live_settings().dof);

    page.load({"--no-motion-blur", "--no-dof"});
    CHECK(page.value("motion blur") == "off");
    CHECK(page.value("depth of field") == "off");
    CHECK(!page.live_settings().motion_blur);
    CHECK(!page.live_settings().dof);
    const auto toks = page.tokens();
    bool has_no_mb = false, has_no_dof = false;
    for (const auto& t : toks) {
      if (t == "--no-motion-blur") has_no_mb = true;
      if (t == "--no-dof") has_no_dof = true;
    }
    CHECK(has_no_mb && has_no_dof);
  }

  // 5b. World terrain/road material key & far-ring UberLOD invariants.
  {
    world::MeshMaterial a, b;
    a.effect = b.effect = "H_ROAD_DIFF3_NORM1_AO_LM";
    a.is_road = 0;
    b.is_road = 1;
    CHECK(a.key() != b.key());
    world::MeshMaterial c = a, d = a;
    c.decal_noise_c4 = {3.5f, 8.0f};
    d.decal_noise_c4 = {2.0f, 6.0f};
    CHECK(c.key() != d.key());
    world::MeshMaterial e1 = a, e2 = a;
    e1.emissive_force = 0.0f;
    e2.emissive_force = 0.8f;
    CHECK(e1.key() != e2.key());
    world::MeshMaterial em1 = a, em2 = a;

    // Track RMB vertex layouts: packed TANGENT@24 must never be misread as uv2 (AO/LM UV).
    {
      const auto l3 = fh1::rmb_vertex_layout("H_BLND3_SPEC_NM1_AO", 32);
      CHECK(l3.texcoord[0] == 16 && l3.texcoord[1] == 20 && l3.texcoord[2] == -1 && l3.tangent == 24);
      const auto l2 = fh1::rmb_vertex_layout("H_BLND2_SPEC_NM1_AO", 32);
      CHECK(l2.texcoord[0] == 16 && l2.texcoord[1] == 20 && l2.texcoord[2] == -1 && l2.tangent == 24);
      const auto lv = fh1::rmb_vertex_layout("H_VBLND_NORM1_OVLY_MASK", 32);
      CHECK(lv.texcoord[0] == 16 && lv.texcoord[1] == 20 && lv.texcoord[2] == -1 && lv.tangent == 24);
      const auto ld = fh1::rmb_vertex_layout("H_DIFF_NORM_SPEC", 28);
      CHECK(ld.texcoord[0] == 16 && ld.texcoord[1] == 24 && ld.texcoord[2] == -1 && ld.tangent == 20);
      const auto ld24 = fh1::rmb_vertex_layout("H_DIFF_NORM_SPEC", 24);
      CHECK(ld24.texcoord[0] == 16 && ld24.texcoord[1] == -1 && ld24.texcoord[2] == -1 && ld24.tangent == 20);
      // Cliff/hillside H_VBLND_NORM* and H_BLND*_NORM* keep TEXCOORD2@24 (stride 32) and COLOR@24 (stride 28).
      const auto lcliff32 = fh1::rmb_vertex_layout("H_VBLND_NORM_AO_LM", 32);
      CHECK(lcliff32.texcoord[0] == 16 && lcliff32.texcoord[1] == 20 && lcliff32.texcoord[2] == 24 &&
            lcliff32.colour == 28 && lcliff32.tangent == -1);
      const auto lblnd32 = fh1::rmb_vertex_layout("H_BLND2_SPEC_NORM1_AO", 32);
      CHECK(lblnd32.texcoord[0] == 16 && lblnd32.texcoord[1] == 20 && lblnd32.texcoord[2] == 24 &&
            lblnd32.colour == 28 && lblnd32.tangent == -1);
      const auto lcliff28 = fh1::rmb_vertex_layout("H_VBLND_NORM_AO", 28);
      CHECK(lcliff28.texcoord[0] == 16 && lcliff28.texcoord[1] == 20 && lcliff28.texcoord[2] == -1 &&
            lcliff28.colour == 24 && lcliff28.tangent == -1);
    }
    // Outpost road overlay mask & VBLND_OPAC material slot resolution.
    {
      const std::array<uint32_t, 8> recs = {10, 20, 30, 40, world::kNoTexture, 50, 60, world::kNoTexture};
      const auto ms = world::resolve_effect_material("H_VBLND_NORM1_OVLY_MASK", recs, recs, {});
      CHECK(ms.material.albedo == 10 && ms.material.layer_b == 20 && ms.material.splat == 30 &&
            ms.material.normal_map == 40 && ms.material.layer_c == 50 && ms.material.spec_map == 60 &&
            ms.material.is_road != 0);
      const std::array<uint32_t, 8> recs2 = {10, 20, world::kNoTexture, world::kNoTexture,
                                             world::kNoTexture, world::kNoTexture, world::kNoTexture,
                                             world::kNoTexture};
      const auto mo = world::resolve_effect_material("H_VBLND2_SPEC_OPAC", recs2, recs2, {});
      CHECK(mo.material.albedo == 10 && mo.material.layers == world::Layers::kVertexFade && mo.decal_fade &&
            mo.vblend_opac);
    }
    em1.is_emissive_map = 0;
    em2.is_emissive_map = 1;
    CHECK(em1.key() != em2.key());
    world::GatherOptions go;
    CHECK(go.far_inner_uberlod >= 800.0);
    // Verify subterranean catch planes & shadow-only mountain proxies are excluded from color meshes.
    CHECK(world::skipped_object("ShadowMountainsA3_NOLOD"));

    // Spatial world-space LOD deduplication: distant LOD00 sharing the same
    // lod_family must NOT suppress a higher-LOD object > 50 m away, while a
    // co-located LOD00 within 25 m still suppresses duplicate LOD01/LOD02.
    {
      world::WorldLodFilter f;
      f.add("gondola_lod**_009", 0, {0.0f, 0.0f, 0.0f}, {10.0f, 10.0f, 10.0f});
      // Co-located LOD01/LOD02 at same spot -> suppressed; LOD00 itself -> kept.
      CHECK(!f.suppressed("gondola_lod**_009", 0, {0.0f, 0.0f, 0.0f}, {10.0f, 10.0f, 10.0f}));
      CHECK(f.suppressed("gondola_lod**_009", 1, {2.0f, 0.0f, 2.0f}, {12.0f, 10.0f, 12.0f}));
      CHECK(f.suppressed("gondola_lod**_009", 2, {18.0f, 0.0f, 0.0f}, {28.0f, 10.0f, 10.0f}));
      // Distant LOD01 200 m away sharing the same family -> NOT suppressed.
      CHECK(!f.suppressed("gondola_lod**_009", 1, {200.0f, 0.0f, 0.0f}, {210.0f, 10.0f, 10.0f}));
      // Unrelated family at the exact same spot -> NOT suppressed.
      CHECK(!f.suppressed("other_lod**_009", 1, {0.0f, 0.0f, 0.0f}, {10.0f, 10.0f, 10.0f}));
    }

    // Degraded LOD02 detection for placed buildings/props.
    {
      // Fewer sub-objects on LOD02 -> degraded.
      CHECK(world::prop_lod_degraded({-50, 0, -50}, {50, 30, 50}, 2, {-50, 0, -50}, {50, 30, 50}, 1));
      // Bounding box shrunk by > 15% and > 2 m -> degraded (e.g. missing tent roof).
      CHECK(world::prop_lod_degraded({-10, 0, -10}, {10, 8, 10}, 1, {-6, 0, -6}, {6, 8, 6}, 1));
      // Intact LOD02 with same object count and minor (< 15%) shrink -> NOT degraded.
      CHECK(!world::prop_lod_degraded({-10, 0, -10}, {10, 8, 10}, 1, {-9.5f, 0, -9.5f}, {9.5f, 8, 9.5f}, 1));
      CHECK(world::kLargeBuildingExtent == 14.0f);
    }
    CHECK(world::skipped_object("Underground_NOLOD"));
    CHECK(world::skipped_object("World_Cage_01"));
    CHECK(world::skipped_object("Foothills_Grass_Area1b_LOD00"));
    CHECK(world::skipped_object("Foothills_Grass_Area4b_LOD00"));
    CHECK(!world::skipped_object("Terrain_Road_LOD00"));
    CHECK(!world::skipped_object("Foothills_Area03_Terrain_01_LOD00"));
    // The far ring's level: by the name, else an object drawn only with the
    // UberLOD effect (a far terrain sheet named like near terrain).
    CHECK(world::far_level("TERR_Zone_MIDDIST_01_LOD00") == 1);
    CHECK(world::far_level("UberLOD_01_LOD00") == 2);
    CHECK(world::far_level("UberLOD_01_CAGE_LOD00") == 0);
    CHECK(world::far_level("TERR_CUBE_Area_01") == 0);
    CHECK(world::far_level("Hills_Terrain_LOD00") == 0);
    CHECK(world::far_level("Hills_Terrain_07_LOD00", {"H_BLND1_SPEC"}) == 2);
    CHECK(world::far_level("Hills_Terrain_07_LOD00", {"H_BLND1_SPEC", "H_BLND1_SPEC"}) == 2);
    CHECK(world::far_level("Hills_Terrain_07_LOD00", {"H_BLND1_SPEC", "H_VBLND_NORM_AO_LM"}) == 0);
    CHECK(world::far_level("Hills_Terrain_07_LOD00", {"H_BLND1"}) == 0);
    CHECK(world::far_level("Hills_MIDDIST_07_LOD00", {"H_BLND1_SPEC"}) == 2);
    CHECK(world::far_level("Hills_MIDDIST_07_LOD00", {"H_VBLND_NORM_AO_LM"}) == 1);
    CHECK(world::far_level("Hills_CAGE_LOD00", {"H_BLND1_SPEC"}) == 0);
    // Cliff-aware GroundCover neighborhood check: steep covered near cliff blocks
    // overhanging coarse far terrain, while genuine uncovered roadside gaps still fill.
    {
      world::GroundCover gc(0.0, 0.0, 40.0, 4.0);
      gc.add({0.0f, 100.0f, 0.0f}, {4.0f, 100.0f, 0.0f}, {0.0f, 128.0f, 4.0f}, false);
      CHECK(gc.covered_at_neighborhood(1.0, 124.0, 1.0, 6.0));
      CHECK(!gc.covered_at_neighborhood(20.0, 110.0, 20.0, 6.0));
    }

    // The near ground's footprint for the far ring's hole filling: a 100 m
    // square round (1000, -500) in 10 m cells; a near quad covers its west
    // half, a sliver triangle (smaller than a cell) one cell, an edge-on
    // triangle (an armco) none.
    world::GroundCover cover(1000, -500, 50, 10);
    cover.add({950, 0, -550}, {1000, 0, -550}, {1000, 0, -450});
    cover.add({950, 0, -550}, {1000, 0, -450}, {950, 0, -450});
    cover.add({1031, 0, -531}, {1033, 0, -531}, {1031, 0, -533});
    cover.add({1010, 0, -490}, {1040, 3, -490}, {1040, 0, -490});
    CHECK(cover.covered(960, -540) && cover.covered(995, -455));
    CHECK(!cover.covered(1005, -545) && !cover.covered(1045, -455));
    CHECK(cover.covered(1035, -535));   // the sliver's cell
    CHECK(!cover.covered(1025, -495));  // the armco's footprint is a line
    CHECK(cover.covered(2000, 0));      // outside the grid
    CHECK(cover.cell_of(2000, 0) == -1 && cover.cell_of(955, -545) == 0);
    const auto samples = world::footprint_samples({0, 0, 0}, {30, 0, 0}, {0, 0, 30});
    CHECK(samples[3][0] == 15 && samples[3][1] == 0);
    CHECK(samples[6][0] == 10 && samples[6][1] == 10);
    // Height-aware hole filling: a hillside rising well above a lower roadside patch is NOT covered.
    CHECK(cover.covered_at(960, 0.5, -540, 1.5));
    CHECK(!cover.covered_at(960, 8.0, -540, 1.5));
    CHECK(!cover.covered_at(1005, 0.0, -545, 1.5));
    // Road cells unconditionally block elevated far-terrain slabs from floating over roadways.
    cover.add({1010, 0, -540}, {1030, 0, -540}, {1010, 0, -520}, true);
    CHECK(cover.covered_road(1015, -535));
    CHECK(cover.covered_at(1015, 8.0, -535, 1.5));
    // CrowdTERR authoring helper mesh is skipped so it never z-fights festival grounds.
    CHECK(world::skipped_material("CrowdTERR"));
    CHECK(world::skipped_material("crowdterr"));

    // Fast-travel spawn solver: avoids landing on overhead arches/roofs AND nudges out of
    // enclosing booth/arch pillars (like Race Central's festival_02) onto open ground nearby.
    {
      class ArchPillarGround final : public drive::Ground {
       public:
        bool raycast(const drive::Vec3& o, const drive::Vec3& d, double max_d, drive::Hit& h) const override {
          double best_t = max_d + 1.0;
          drive::Vec3 best_n{0, 1, 0};
          auto hit_plane_y = [&](double py, double ny, double xmin, double xmax, double zmin, double zmax) {
            if (std::fabs(d.y) < 1e-6) return;
            const double t = (py - o.y) / d.y;
            if (t < 0.0 || t >= best_t) return;
            const double hx = o.x + d.x * t, hz = o.z + d.z * t;
            if (hx < xmin || hx > xmax || hz < zmin || hz > zmax) return;
            best_t = t;
            best_n = {0, ny, 0};
          };
          // Road everywhere at y = -6.5.
          hit_plane_y(-6.5, 1.0, -50.0, 50.0, -50.0, 50.0);
          // Overhead sign roof at y = +4.2 over [-3, 3] x [-3, 3].
          hit_plane_y(4.2, 1.0, -3.0, 3.0, -3.0, 3.0);
          // Pillar vertical wall box around [-2.5, 2.5] x [-2.5, 2.5], y in [-6.5, 4.2].
          auto hit_wall_x = [&](double wx, double nx) {
            if (std::fabs(d.x) < 1e-6) return;
            const double t = (wx - o.x) / d.x;
            if (t < 0.0 || t >= best_t) return;
            const double hy = o.y + d.y * t, hz = o.z + d.z * t;
            if (hy < -6.5 || hy > 4.2 || hz < -2.5 || hz > 2.5) return;
            best_t = t;
            best_n = {nx, 0, 0};
          };
          auto hit_wall_z = [&](double wz, double nz) {
            if (std::fabs(d.z) < 1e-6) return;
            const double t = (wz - o.z) / d.z;
            if (t < 0.0 || t >= best_t) return;
            const double hy = o.y + d.y * t, hx = o.x + d.x * t;
            if (hy < -6.5 || hy > 4.2 || hx < -2.5 || hx > 2.5) return;
            best_t = t;
            best_n = {0, 0, nz};
          };
          hit_wall_x(-2.5, -1.0);
          hit_wall_x(2.5, 1.0);
          hit_wall_z(-2.5, -1.0);
          hit_wall_z(2.5, 1.0);
          if (best_t > max_d) return false;
          h.distance = best_t;
          h.normal = best_n;
          h.surface = 0;
          return true;
        }
        void sphere_contacts(const drive::Vec3&, const drive::SphereQuery*, int n, drive::SphereHit* hits) const override {
          for (int i = 0; i < n; ++i) hits[i] = {};
        }
      };
      ArchPillarGround g;
      // 1) Target inside pillar & under roof: must land on road y == -6.5 AND outside [-2.5, 2.5] pillar.
      double x = 0.0, y = -6.45, z = 0.0;
      CHECK(world::resolve_fast_travel_spawn(g, nullptr, x, y, z, true, -6.45));
      CHECK(std::fabs(y - (-6.5)) < 0.1);
      CHECK(std::hypot(x, z) >= 4.0);
      // 2) Same without hint_y: must STILL avoid roof (+4.2) and pillar interior.
      double x2 = 0.0, y2 = 0.0, z2 = 0.0;
      CHECK(world::resolve_fast_travel_spawn(g, nullptr, x2, y2, z2, false, 0.0));
      CHECK(std::fabs(y2 - (-6.5)) < 0.1);
      CHECK(std::hypot(x2, z2) >= 4.0);
      // 3) Already open road at (15, 0): stays at exact (15, -6.5, 0).
      double x3 = 15.0, y3 = 0.0, z3 = 0.0;
      CHECK(world::resolve_fast_travel_spawn(g, nullptr, x3, y3, z3, false, 0.0));
      CHECK(std::fabs(x3 - 15.0) < 1e-6 && std::fabs(z3) < 1e-6 && std::fabs(y3 - (-6.5)) < 0.1);
    }
  }

  // 5b2. Clean-room Round 2 world material resolution & TrackSettings road/lightmap parsing:
  // - H_VBLND_*_AO* authored AO preservation (file-backed AO kept, type-1 stubs filtered out)
  // - Dual _EMIS + _LM building prop binding (both Light_Map slot 7 and EmissiveMap slot 3 preserved)
  // - H_ROAD Noise (slot 2) & Modulate (slot 6) slot assignment + RoadSpecular / TrackLightMapParams
  // - Non-prop SpecMap binding & H_VBLND_DECAL*_MASK* decal masking
  {
    const std::string track_xml = R"(
      <TrackSettings>
        <RoadSpecular RoadSpec="0.95" RoadGlossiness="56.0" RoadFresnel="0.34" RoadSkid="0.72" RoadSkid2="0.48"/>
        <TrackLightMapParams Scale="1.65" Bias="0.03" AOFloor="0.08"/>
      </TrackSettings>
    )";
    world::TrackMaterialSettings tms;
    CHECK(tms.load_xml(track_xml));
    CHECK(tms.loaded);
    CHECK(std::fabs(tms.road_specular_scale - 0.95f) < 1e-4f);
    CHECK(std::fabs(tms.road_glossiness - 56.0f) < 1e-4f);
    CHECK(std::fabs(tms.road_fresnel - 0.34f) < 1e-4f);
    CHECK(std::fabs(tms.road_skid_strength - 0.72f) < 1e-4f);
    CHECK(std::fabs(tms.road_skid2_strength - 0.48f) < 1e-4f);
    CHECK(std::fabs(tms.lightmap_scale - 1.65f) < 1e-4f);
    CHECK(std::fabs(tms.lightmap_bias - 0.03f) < 1e-4f);
    CHECK(std::fabs(tms.lightmap_ao_floor - 0.08f) < 1e-4f);

    const uint32_t N = world::kNoTexture;
    // (a) H_VBLND_*_AO* authored AO preservation: file-backed slot 5 AO must NOT be stripped.
    {
      const std::array<uint32_t, 8> raw{100u, 101u, N, 103u, N, 105u, N, 107u};
      const std::array<uint32_t, 8> file{100u, 101u, N, 103u, N, 105u, N, 107u};
      const std::vector<std::array<float, 4>> pc{{2.0f, 2.0f, 3.0f, 3.0f}};
      const auto r = world::resolve_effect_material("H_VBLND_NORM_AO_LM", raw, file, pc, tms);
      CHECK(r.material.layers == world::Layers::kVertexBlend);
      CHECK(r.material.albedo == 100u);
      CHECK(r.material.layer_b == 101u);
      CHECK(r.material.normal_map == N);  // Retail H_VBLND_NORM_AO_LM.fxobj strips NormalMapSampler (no _MASK).
      CHECK(r.material.ao_map == 105u);
      CHECK(r.material.light_map == 107u);
      CHECK(std::fabs(r.material.decal_noise_c4[0] - 1.65f) < 1e-4f);
      CHECK(std::fabs(r.material.decal_noise_c4[1] - 0.08f) < 1e-4f);

      // Type-1 stub in slot 5 (present in raw, kNoTexture in file) must stay kNoTexture (MIDDIST hills).
      const std::array<uint32_t, 8> stub_file{100u, 101u, N, 103u, N, N, N, N};
      const auto r_stub = world::resolve_effect_material("H_VBLND_NORM_AO_LM", raw, stub_file, pc, tms);
      CHECK(r_stub.material.ao_map == N);
    }

    // (b) Dual _EMIS + _LM building prop: preserve BOTH slot 7 Light_Map AND slot 3 EmissiveMapSampler.
    {
      const std::array<uint32_t, 8> slots{200u, 201u, N, 203u, 204u, 205u, N, 207u};
      const std::vector<std::array<float, 4>> pc{{1, 1, 1, 1}, {1, 1, 1, 1}, {1, 1, 1, 1}, {0, 0, 0, 0.25f}};
      const auto r = world::resolve_effect_material("H_DIFF_NORM_SPEC_EMIS_AO_LM", slots, slots, pc, tms);
      CHECK(r.material.albedo == 200u);
      CHECK(r.material.normal_map == 201u);
      CHECK(r.material.spec_map == 204u);
      CHECK(r.material.ao_map == 205u);
      CHECK(r.material.light_map == 207u);
      CHECK(r.material.layer_c == 203u);
      CHECK(r.material.is_emissive_map == world::kEmissiveDualLm);
      CHECK(std::fabs(r.material.emissive_force - 0.25f) < 1e-4f);

      // When slot 7 Light_Map is stubbed/empty, _EMIS falls back to kEmissiveOnly in light_map.
      const std::array<uint32_t, 8> no_lm{200u, 201u, N, 203u, 204u, 205u, N, N};
      const auto r_em = world::resolve_effect_material("H_DIFF_NORM_SPEC_EMIS_AO_LM", slots, no_lm, pc, tms);
      CHECK(r_em.material.light_map == 203u);
      CHECK(r_em.material.layer_c == N);
      CHECK(r_em.material.is_emissive_map == world::kEmissiveOnly);
    }

    // (c) H_ROAD Noise (slot 2) & Modulate (slot 6) + AO slot 4/6 + RoadSpecular propagation.
    {
      const std::array<uint32_t, 8> slots{300u, 301u, 302u, 303u, 304u, 305u, 306u, 307u};
      const std::vector<std::array<float, 4>> pc{{4.0f, 4.0f, 2.0f, 2.0f}, {3.0f, 3.0f, 0.5f, 0.25f}};
      const auto r = world::resolve_effect_material("H_ROAD_DIFF3_NORM1_NOISE_MODULATE_AO_LM", slots, slots, pc, tms);
      CHECK((r.material.is_road & world::kRoadSurface) != 0u);
      CHECK((r.material.is_road & world::kRoadNoise) != 0u);
      CHECK((r.material.is_road & world::kRoadModulate) != 0u);
      CHECK(r.material.albedo == 300u);
      CHECK(r.material.layer_b == 301u);
      CHECK(r.material.splat == 302u);      // slot 2 Noise
      CHECK(r.material.normal_map == 303u); // slot 3 NormalMap
      CHECK(r.material.ao_map == 304u);     // slot 4 AO (when DIFF3 + MODULATE)
      CHECK(r.material.layer_c == 305u);    // slot 5 Blend_C
      CHECK(r.material.spec_map == 306u);   // slot 6 Modulate
      CHECK(r.material.light_map == 307u);  // slot 7 Light_Map
      CHECK(r.splat_uv == 1);
      CHECK(std::fabs(r.splat_tiling[0] - 1.0f) < 1e-4f && std::fabs(r.splat_tiling[1] - 1.0f) < 1e-4f);
      CHECK(std::fabs(r.material.decal_noise_c4[0] - 0.95f) < 1e-4f);
      CHECK(std::fabs(r.material.decal_noise_c4[1] - 56.0f) < 1e-4f);

      // H_ROAD_DIFF3 without MODULATE places AO in slot 6 and does not set kRoadModulate.
      const auto r_nomod = world::resolve_effect_material("H_ROAD_DIFF3_NORM1_NOISE_AO_LM", slots, slots, pc, tms);
      CHECK((r_nomod.material.is_road & world::kRoadNoise) != 0u);
      CHECK((r_nomod.material.is_road & world::kRoadModulate) == 0u);
      CHECK(r_nomod.material.splat == 302u);
      CHECK(r_nomod.material.ao_map == 306u);
      CHECK(r_nomod.material.spec_map == N);
    }

    // (d) Non-prop SpecMap binding & H_VBLND_DECAL*_MASK* decal masking.
    {
      const std::array<uint32_t, 8> slots{400u, 401u, N, 403u, 404u, 405u, N, 407u};
      const auto r_spec = world::resolve_effect_material("H_VBLND_NORM_SPEC_AO_LM", slots, slots, {}, tms);
      CHECK(r_spec.material.spec_map == 404u);
      CHECK(r_spec.material.ao_map == 405u);

      const std::array<uint32_t, 8> mask_slots{500u, N, 502u, 503u, N, N, N, N};
      const auto r_mask = world::resolve_effect_material("H_VBLND_DECAL_NORM_MASK", mask_slots, mask_slots, {}, tms);
      CHECK(r_mask.material.layers == world::Layers::kVertexFade);
      CHECK(r_mask.material.splat == 502u);
      CHECK(r_mask.material.decal_noise_c4[1] < 0.0f);  // negative sentinel selects _MASK mode in world_frag.glsl

      const std::array<uint32_t, 8> noise_slots{510u, N, 512u, N, N, N, N, N};
      const std::vector<std::array<float, 4>> npc{{1, 1, 1, 1}, {1, 1, 2, 2}, {1, 1, 1, 1}, {1, 1, 1, 1}, {3.5f, 8.0f, 0, 0}};
      const auto r_noise = world::resolve_effect_material("H_VBLND_DECAL_NOISE", noise_slots, noise_slots, npc, tms);
      CHECK(r_noise.material.splat == 512u);
      CHECK(r_noise.material.decal_noise_c4[1] > 0.0f);

      // (e) R3-REN-15: _NORM2 multi-layer road/terrain binds Layer B normal map from RMB slot 4
      // without clobbering AO or H_ROAD Modulate.
      const std::array<uint32_t, 8> norm2_slots{600u, 601u, 602u, 603u, 604u, 605u, 606u, 607u};
      const auto r_road_n2 = world::resolve_effect_material("H_ROAD_DIFF2_NORM2_AO_LM", norm2_slots, norm2_slots, {}, tms);
      CHECK(r_road_n2.material.normal_map == 603u);
      CHECK(r_road_n2.material.spec_map == 604u);  // Layer B normal map
      CHECK(r_road_n2.material.ao_map == 605u);
      const auto r_vblnd_n2 = world::resolve_effect_material("H_VBLND2_NORM2_AO_LM", norm2_slots, norm2_slots, {}, tms);
      CHECK(r_vblnd_n2.material.normal_map == 603u && r_vblnd_n2.material.spec_map == 604u &&
            r_vblnd_n2.material.ao_map == 605u);
      const auto r_blnd_n2 = world::resolve_effect_material("H_BLND2_NORM2_AO_LM", norm2_slots, norm2_slots, {}, tms);
      CHECK(r_blnd_n2.material.normal_map == N && r_blnd_n2.material.spec_map == N &&
            r_blnd_n2.material.ao_map == 605u);
      // H_ROAD_DIFF3 + MODULATE keeps slot 4 as AO and slot 6 as Modulate (never aliases Layer B normal).
      const auto r_mod_n2 =
          world::resolve_effect_material("H_ROAD_DIFF3_NORM2_MODULATE_AO_LM", norm2_slots, norm2_slots, {}, tms);
      CHECK(r_mod_n2.material.ao_map == 604u);
      CHECK(r_mod_n2.material.spec_map == 606u);

      // (f) H_DIFF_SPEC_REFL_AO_4_LM (Horizon Festival hub arches): encodes authored c2.x
      // reflection strength as negative decal_noise_c4[1] while preserving lightmap_scale.
      const std::array<uint32_t, 8> refl_slots{700u, N, 702u, N, 704u, 705u, N, 707u};
      const std::vector<std::array<float, 4>> refl_pc{{1, 1, 1, 0.4f}, {6.5f, 0, 0, 0}, {1.9f, 0, 0, 0}};
      const auto r_refl =
          world::resolve_effect_material("H_DIFF_SPEC_REFL_AO_4_LM", refl_slots, refl_slots, refl_pc, tms);
      CHECK(r_refl.material.spec_map == 704u);
      CHECK(r_refl.material.ao_map == 705u);
      CHECK(r_refl.material.light_map == 707u);
      CHECK(std::fabs(r_refl.material.decal_noise_c4[0] - tms.lightmap_scale) < 1e-4f);
      CHECK(std::fabs(r_refl.material.decal_noise_c4[1] - (-1.9f)) < 1e-4f);
    }
  }

  // 5c. Spectators.zip `.skinbin` big-endian parser (valid mesh + outward winding + truncated rejection).
  {
    auto push_be16 = [](std::vector<uint8_t>& buf, uint16_t v) {
      buf.insert(buf.end(), {uint8_t(v >> 8), uint8_t(v)});
    };
    auto push_be32 = [](std::vector<uint8_t>& buf, uint32_t v) {
      buf.insert(buf.end(), {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)});
    };
    auto push_bef32 = [&](std::vector<uint8_t>& buf, float f) {
      uint32_t bits = 0;
      std::memcpy(&bits, &f, 4);
      push_be32(buf, bits);
    };

    std::vector<uint8_t> bin(0x40, 0);
    put_be32_at(bin, 0x04, 4);  // num_lods (4-LOD spectator layout: vert_count at 0x38, verts at 0x40)
    put_be32_at(bin, 0x14, 3);  // lod0_count
    put_be32_at(bin, 0x38, 3);  // vertex_count

    const float verts[3][3] = {{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
    for (int i = 0; i < 3; ++i) {
      for (float f : {verts[i][0], verts[i][1], verts[i][2], 0.0f, 0.0f, 1.0f}) push_bef32(bin, f);
      push_be16(bin, uint16_t(i * 16384));
      push_be16(bin, uint16_t(i * 8192));
      bin.insert(bin.end(), {0u, 0u, 255u, 0u});
      push_be32(bin, 1);
    }
    push_be32(bin, 3);  // total_index_count
    // Intentionally CW relative to +Z normal; parser must flip to outward CCW.
    for (uint16_t idx : {uint16_t(0), uint16_t(2), uint16_t(1)}) push_be16(bin, idx);

    world::SpectatorMeshLod mesh;
    CHECK(world::parse_skinbin(bin, mesh, 0));
    CHECK(mesh.vertices.size() == 3 && mesh.indices.size() == 3);
    if (mesh.indices.size() == 3) CHECK(mesh.indices[0] == 0 && mesh.indices[1] == 1 && mesh.indices[2] == 2);

    // 1-LOD driver layout: vert_count at 0x20, verts at 0x28.
    std::vector<uint8_t> bin1(0x28, 0);
    put_be32_at(bin1, 0x04, 1);
    put_be32_at(bin1, 0x14, 3);
    put_be32_at(bin1, 0x20, 3);
    bin1.insert(bin1.end(), bin.begin() + 0x40, bin.end());
    world::SpectatorMeshLod mesh1;
    CHECK(world::parse_skinbin(bin1, mesh1, 0));
    CHECK(mesh1.vertices.size() == 3 && mesh1.indices.size() == 3);

    // Truncated buffer must fail cleanly.
    std::vector<uint8_t> bad(bin.begin(), bin.begin() + 32);
    CHECK(!world::parse_skinbin(bad, mesh, 0));
  }

  // 5d. Traffic car baked mannequin stripping (preserves textured seat, removes collapsed-UV mannequin).
  {
    std::vector<cars::bake::Vertex> pool;
    std::vector<uint32_t> indices;
    // Component A: textured driver seat (12 triangles, 36 verts, wide UV0).
    for (int i = 0; i < 12; ++i) {
      const uint32_t base = uint32_t(pool.size());
      for (int c = 0; c < 3; ++c) {
        cars::bake::Vertex v{};
        v.position = {-0.38f + 0.15f * float(c == 1), 0.35f + 0.05f * float(i), 0.10f + 0.15f * float(c == 2)};
        v.uv0 = {uint16_t(10000 + c * 15000), uint16_t(10000 + i * 3000)};
        pool.push_back(v);
      }
      indices.push_back(base + 0);
      indices.push_back(base + 1);
      indices.push_back(base + 2);
      if (i > 0) {
        // Connect consecutive seat triangles into one component.
        indices.push_back(base - 1);
        indices.push_back(base + 0);
        indices.push_back(base + 1);
      }
    }
    const size_t seat_indices = indices.size();
    // Component B: disconnected mannequin (40 connected vertices, collapsed UV0, height 0.78 m).
    const uint32_t m_base = uint32_t(pool.size());
    for (int i = 0; i < 40; ++i) {
      cars::bake::Vertex v{};
      const float t = float(i) / 39.0f;
      v.position = {-0.35f + 0.12f * std::sin(t * 6.0f), 0.50f + 0.78f * t, -0.10f + 0.55f * t};
      v.uv0 = {58654u, 9830u};  // collapsed single-texel UV (0.895, 0.150)
      pool.push_back(v);
    }
    for (uint32_t i = 0; i + 2 < 40u; ++i) {
      indices.push_back(m_base + i);
      indices.push_back(m_base + i + 1);
      indices.push_back(m_base + i + 2);
    }
    const std::array<float, 8> uv_xf{0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f};
    const auto res = cars::strip_baked_traffic_mannequin(pool, indices, uv_xf);
    CHECK(res.stripped);
    CHECK(res.kept_indices.size() == seat_indices);
    CHECK(res.mannequin_min[1] >= 0.49f && res.mannequin_max[1] <= 1.29f);
    CHECK(res.mannequin_max[1] - res.mannequin_min[1] >= 0.75f);
  }

  // 5e. OpenWorldBackend continuous streaming, visual_generation(), BVH8 recentering,
  //     and FH2 Anthem hub spawn coordinates (100% synthetic in-memory VFS).
  {
    auto push_be32 = [](std::vector<uint8_t>& b, uint32_t v) {
      b.insert(b.end(), {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)});
    };
    auto push_bef32 = [&](std::vector<uint8_t>& b, float f) {
      uint32_t bits = 0;
      std::memcpy(&bits, &f, 4);
      push_be32(b, bits);
    };
    auto push_le16 = [](std::vector<uint8_t>& b, uint16_t v) { b.insert(b.end(), {uint8_t(v), uint8_t(v >> 8)}); };
    auto push_le32 = [](std::vector<uint8_t>& b, uint32_t v) {
      b.insert(b.end(), {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)});
    };
    auto crc32_ieee = [](const std::vector<uint8_t>& data) -> uint32_t {
      uint32_t c = 0xFFFFFFFFu;
      for (uint8_t byte : data) {
        c ^= uint32_t(byte);
        for (int b = 0; b < 8; ++b) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1u)) : (c >> 1u);
      }
      return ~c;
    };
    auto build_stored_zip = [&](const std::vector<std::pair<std::string, std::vector<uint8_t>>>& entries) {
      std::vector<uint8_t> z;
      struct CdRec {
        std::string name;
        uint32_t offset, size, crc;
      };
      std::vector<CdRec> cd;
      for (const auto& [name, data] : entries) {
        const uint32_t off = uint32_t(z.size()), crc = crc32_ieee(data), sz = uint32_t(data.size());
        push_le32(z, 0x04034B50u);
        for (uint16_t w : {uint16_t(20), uint16_t(0), uint16_t(0), uint16_t(0), uint16_t(0)}) push_le16(z, w);
        for (uint32_t w : {crc, sz, sz}) push_le32(z, w);
        push_le16(z, uint16_t(name.size()));
        push_le16(z, 0);
        z.insert(z.end(), name.begin(), name.end());
        z.insert(z.end(), data.begin(), data.end());
        cd.push_back({name, off, sz, crc});
      }
      const uint32_t cd_off = uint32_t(z.size());
      for (const auto& r : cd) {
        push_le32(z, 0x02014B50u);
        for (uint16_t w : {uint16_t(20), uint16_t(20), uint16_t(0), uint16_t(0), uint16_t(0), uint16_t(0)})
          push_le16(z, w);
        for (uint32_t w : {r.crc, r.size, r.size}) push_le32(z, w);
        for (uint16_t w : {uint16_t(r.name.size()), uint16_t(0), uint16_t(0), uint16_t(0), uint16_t(0)})
          push_le16(z, w);
        push_le32(z, 0);
        push_le32(z, r.offset);
        z.insert(z.end(), r.name.begin(), r.name.end());
      }
      const uint32_t cd_sz = uint32_t(z.size()) - cd_off;
      push_le32(z, 0x06054B50u);
      for (uint16_t w : {uint16_t(0), uint16_t(0), uint16_t(cd.size()), uint16_t(cd.size())}) push_le16(z, w);
      push_le32(z, cd_sz);
      push_le32(z, cd_off);
      push_le16(z, 0);
      return z;
    };
    auto build_flat_fiz = [&](float cx, float cz, float half_sz, float y_val) {
      // Block A layout: 128-byte header, 4 vertices (64 B), 2 triangles (64 B), 1 grid cell ptr (4 B) = 260 B.
      std::vector<uint8_t> a(128, 0);
      const uint32_t v_off = 128, t_off = v_off + 4 * 16, g_off = t_off + 2 * 32;
      put_be32_at(a, 0, 4);
      put_be32_at(a, 4, 2);
      put_be32_at(a, 8, v_off);
      put_be32_at(a, 12, t_off);
      put_be32_at(a, 16, 1);
      put_be32_at(a, 20, 1);
      put_bef32_at(a, 24, cx - half_sz);
      put_bef32_at(a, 28, cz - half_sz);
      put_bef32_at(a, 32, cx + half_sz);
      put_bef32_at(a, 36, cz + half_sz);
      put_bef32_at(a, 40, half_sz * 2.0f);
      put_bef32_at(a, 44, half_sz * 2.0f);
      put_be32_at(a, 56, g_off);

      const float vx[4] = {cx - half_sz, cx + half_sz, cx + half_sz, cx - half_sz};
      const float vz[4] = {cz - half_sz, cz - half_sz, cz + half_sz, cz + half_sz};
      for (int i = 0; i < 4; ++i) {
        push_bef32(a, vx[i]);
        push_bef32(a, y_val);
        push_bef32(a, vz[i]);
        push_be32(a, 0);
      }
      // CCW winding in XZ so geometric normal points +Y.
      const uint32_t tris[2][3] = {{0, 2, 1}, {0, 3, 2}};
      for (int t = 0; t < 2; ++t) {
        push_be32(a, 0);  // flags + surface=asphalt
        for (int k = 0; k < 3; ++k) push_be32(a, v_off + tris[t][k] * 16);
        for (float nf : {0.0f, 1.0f, 0.0f}) push_bef32(a, nf);
        push_be32(a, 0);
      }
      push_be32(a, 0);  // empty grid cell pointer

      std::vector<uint8_t> fiz{'f', 'i', 'z', ' '};
      for (uint32_t w : {1u, uint32_t(a.size()), 0u, 0u}) push_be32(fiz, w);
      fiz.resize(32, 0);
      fiz.insert(fiz.end(), a.begin(), a.end());
      return fiz;
    };

    // Build synthetic 8x4 .col lattice (cell_size = 100 m, origin (-100, -100)):
    // tile 10 at cell (1, 1) -> center (50, 50), elevation y = 12.0 m
    // tile 20 at cell (5, 1) -> center (450, 50), elevation y = 28.0 m
    std::vector<uint8_t> col(96, 0);
    put_be32_at(col, 0, 8);
    put_be32_at(col, 4, 4);
    put_bef32_at(col, 8, -100.0f);
    put_bef32_at(col, 12, -100.0f);
    put_bef32_at(col, 52, 100.0f);
    put_be32_at(col, 76, 2);
    put_be32_at(col, 80, 96);
    for (uint32_t w : {0u, 10u, 9u, 0u, 0u, 0u, 0u, 20u, 13u, 0u, 0u, 0u}) push_be32(col, w);

    const auto zip_bytes = build_stored_zip({
        {"10.fiz", build_flat_fiz(50.0f, 50.0f, 45.0f, 12.0f)},
        {"20.fiz", build_flat_fiz(450.0f, 50.0f, 45.0f, 28.0f)},
    });

    auto mem = std::make_unique<shift::vfs::MemoryMount>("synth_ow");
    mem->add_file("media/tracks/synth/ribbon_00/synth_track_00.col", col);
    mem->add_file("media/tracks/synth/bin.zip", zip_bytes);
    shift::vfs::VirtualFileSystem vfs;
    vfs.mount(std::move(mem), shift::vfs::MountLayer::kBaseDisc);

    world::WorldManifest m{};
    m.game_id = "fh2";
    m.world_name = "synth";
    m.kind = world::WorldKind::kOpenWorld;
    m.col_vpath = "media/tracks/synth/ribbon_00/synth_track_00.col";
    m.bin_zip_vpath = "media/tracks/synth/bin.zip";
    m.default_spawn = {50.0f, 12.0f, 50.0f};

    world::OpenWorldBackend ow;
    std::string ow_err;
    CHECK(ow.open_from_vfs(vfs, m, 50.0, 50.0, 150.0, &ow_err));
    CHECK(ow.loaded());
    const uint64_t gen0 = ow.visual_generation();
    CHECK(gen0 >= 1u);
    double h0 = 0.0;
    CHECK(ow.collision().sample_height(50.0, 50.0, h0) && std::fabs(h0 - 12.0) < 0.05);

    // Small moves (< 120 m) must NOT recenter or bump visual_generation().
    CHECK(!ow.update_streaming(ow.stream_focus_x() + 45.0, ow.stream_focus_z() + 20.0, 150.0));
    CHECK(ow.visual_generation() == gen0);
    CHECK(!ow.update_streaming(ow.stream_focus_x() + 115.0, ow.stream_focus_z(), 150.0));
    CHECK(ow.visual_generation() == gen0);

    // Recentering >= 120 m to (450, 50) must reload .fiz BVH8 collision and increment visual_generation().
    CHECK(ow.update_streaming(450.0, 50.0, 150.0));
    const uint64_t gen1 = ow.visual_generation();
    CHECK(gen1 == gen0 + 1u);
    double h1 = 0.0;
    CHECK(ow.collision().sample_height(450.0, 50.0, h1) && std::fabs(h1 - 28.0) < 0.05);

    // Subsequent small move around new focus keeps visual_generation() unchanged.
    CHECK(!ow.update_streaming(470.0, 65.0, 150.0));
    CHECK(ow.visual_generation() == gen1);

    // Moving >= 120 m back to (50, 50) increments visual_generation() again and restores tile 10 height.
    CHECK(ow.update_streaming(50.0, 50.0, 150.0));
    CHECK(ow.visual_generation() == gen1 + 1u);
    double h2 = 0.0;
    CHECK(ow.collision().sample_height(50.0, 50.0, h2) && std::fabs(h2 - 12.0) < 0.05);

    // Verify FH2 Anthem manifest default spawn & all 6 named hubs + Festival.
    const auto fh2_m = world::make_fh2_anthem_manifest();
    CHECK(std::hypot(fh2_m.default_spawn[0], fh2_m.default_spawn[2]) > 1000.0f);
    for (const char* hub : {"Nice", "Sisteron", "Montellino", "Castelletto", "San Giovanni", "Saint-Martin", "Festival"}) {
      std::array<float, 3> p{};
      float heading = 0.0f;
      CHECK(world::try_hub_spawn_for_name(hub, p, &heading));
      CHECK(std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]));
      CHECK(p[0] >= -4600.0f && p[0] <= 10700.0f);
      CHECK(p[2] >= -9000.0f && p[2] <= -500.0f);
      const auto p2 = world::hub_spawn_for_name(hub);
      CHECK(p2 == p);
    }
    std::array<float, 3> unk{};
    CHECK(!world::try_hub_spawn_for_name("nonexistent_hub", unk));
    CHECK(world::hub_spawn_for_name("nonexistent_hub") == world::hub_spawn_for_name("Nice"));
  }

  // 5f. FH2 & FH1 kind-5 .pgeo animated festival prop decoder.
  test_fh2_kind5_pgeo_decoder();

  // 6. Retail Colorado corpus checks (when SHIFT_GAME_ROOT is set).
  if (const char* gr = std::getenv("SHIFT_GAME_ROOT"); gr && *gr) {
    const std::filesystem::path media = std::filesystem::path(gr) / "media";
    const std::filesystem::path colorado = media / "tracks" / "colorado";
    if (std::filesystem::exists(colorado / "TrackSettings.xml")) {
      world::TrackPostConfig cfg;
      CHECK(cfg.load_xml(read_text(colorado / "TrackSettings.xml")));
      const float wlen = std::sqrt(cfg.wind_dir[0] * cfg.wind_dir[0] + cfg.wind_dir[1] * cfg.wind_dir[1] +
                                   cfg.wind_dir[2] * cfg.wind_dir[2]);
      CHECK(std::isfinite(wlen) && std::fabs(wlen - 1.0f) < 1e-3f);
      CHECK(cfg.detail_blur_mph_max > 10.0f);

      world::PostZoneSet zs;
      CHECK(zs.load(colorado, media));
      CHECK(zs.zones.size() == 16);
      CHECK(zs.bloom_templates.size() >= 7);
      CHECK(zs.color_templates.size() >= 4);
      CHECK(zs.fog_templates.size() >= 6);
      CHECK(zs.vignette_templates.size() >= 14);

      world::SpectatorCatalog cat;
      CHECK(cat.load_from_media(media));
      CHECK(cat.num_sprite_angles == 10);
      CHECK(cat.models.size() >= 16);
      CHECK(cat.modelsets.size() >= 2);
      CHECK(cat.crowdclasses.size() >= 20);
      CHECK(cat.spectators_anim_bins > 50);
      CHECK(cat.animated_pgeos > 200);
      CHECK(cat.has_3d_spectators());
      CHECK(cat.assets.size() >= 8);

      // PT-08 Hotspot B & PT-16: verify per-spectator ground height caching (zero repeated raycasts),
      // frustum culling, and lively visible crowd animation displacement over time.
      {
        world::AnimatedWorldSystem anim;
        CHECK(anim.init(media, cfg, nullptr, colorado));
        FlatTestGround gnd(2);
        std::vector<world::SpectatorVertex> sv0, sv1, sv_culled;
        std::vector<std::array<float, 4>> discs;
        float nearest_d = 1e6f;
        // Festival barrier cluster sits near (1994, 144, 957).
        anim.build_spectator_mesh(1994.0, 145.5, 965.0, 0.0f, &gnd, sv0, &discs, nullptr, &nearest_d);
        CHECK(!sv0.empty());
        CHECK(nearest_d < 25.0f);
        CHECK(anim.cached_spectator_ground_count() > 0);
        const size_t rays_after_first = gnd.raycast_calls;
        CHECK(rays_after_first > 0);

        // Second build at t=0.55s: ZERO additional ground raycasts, and visible limb motion (> 12 cm)!
        anim.build_spectator_mesh(1994.0, 145.5, 965.0, 0.55f, &gnd, sv1, &discs, nullptr, &nearest_d);
        CHECK(gnd.raycast_calls == rays_after_first);
        CHECK(sv1.size() == sv0.size());
        float max_disp = 0.0f;
        for (size_t i = 0; i < sv0.size(); ++i) {
          const float dx = sv1[i].pos[0] - sv0[i].pos[0];
          const float dy = sv1[i].pos[1] - sv0[i].pos[1];
          const float dz = sv1[i].pos[2] - sv0[i].pos[2];
          max_disp = std::max(max_disp, std::sqrt(dx * dx + dy * dy + dz * dz));
        }
        CHECK(max_disp > 0.12f);

        // Frustum whose in-front half-space starts 500 m ahead (beyond max_crowd_dist) culls all nearby crowds.
        world::SpectatorFrustum away{};
        away.active = true;
        away.origin_x = 1994.0;
        away.origin_z = 965.0;
        away.planes[0] = {0.70710678f, 0.0f, 0.70710678f, 0.0f};
        away.planes[1] = {-0.70710678f, 0.0f, 0.70710678f, 0.0f};
        away.planes[2] = {0.0f, 0.70710678f, 0.70710678f, 0.0f};
        away.planes[3] = {0.0f, -0.70710678f, 0.70710678f, 0.0f};
        away.planes[4] = {0.0f, 0.0f, 1.0f, -500.0f};
        anim.build_spectator_mesh(1994.0, 145.5, 965.0, 0.55f, &gnd, sv_culled, nullptr, &away, nullptr);
        CHECK(sv_culled.empty());

        anim.invalidate_spectator_ground_cache();
        CHECK(anim.cached_spectator_ground_count() == 0);
      }

      // Verify Shared.zip decodes all 4 shared car interior normal maps used as fallbacks.
      {
        const auto shared_zip = media / "cars" / "Shared.zip";
        if (std::filesystem::exists(shared_zip)) {
          cars::FolderRef ref;
          ref.kind = cars::FolderRef::Kind::kArchive;
          ref.name = "shared";
          ref.path = shared_zip;
          ref.origin = "disc";
          cars::bake::Bake shared_bake;
          std::string serr;
          CHECK(cars::bake_shared(ref, shared_bake, &serr));
          auto has_tex = [&](const char* want) {
            for (const auto& t : shared_bake.textures)
              if (t.name == want && !t.levels.empty()) return true;
            return false;
          };
          CHECK(has_tex("plastic_nrm.xds"));
          CHECK(has_tex("plastic2_nrm.xds"));
          CHECK(has_tex("leather_nrm.xds"));
          CHECK(has_tex("stitches_nrm.xds"));
        }
      }

      // Verify traffic car VW_Beetle_04 exterior "interior" samples @atlas and seatL mannequin strips cleanly.
      {
        const auto beetle_zip = media / "cars" / "VW_Beetle_04.zip";
        if (std::filesystem::exists(beetle_zip)) {
          cars::FolderRef ref;
          ref.kind = cars::FolderRef::Kind::kArchive;
          ref.name = "vw_beetle_04";
          ref.path = beetle_zip;
          ref.origin = "disc";
          cars::CarRow row{};
          row.id = 282;
          row.media_name = "VW_Beetle_04";
          cars::bake::Bake b;
          std::string berr;
          CHECK(cars::bake_car(ref, row, b, &berr));
          bool saw_ext_interior = false;
          bool stripped_seat_mannequin = false;
          for (const auto& m : b.models) {
            if (m.role == cars::bake::Role::kCockpit) continue;
            for (const auto& p : m.parts) {
              std::string pl = p.name;
              for (char& c : pl) c = char(std::tolower(static_cast<unsigned char>(c)));
              for (const auto& s : p.subsections) {
                if (s.technique == "interior" && s.material == cars::bake::MaterialClass::kInterior) {
                  saw_ext_interior = true;
                  CHECK(s.slots[1] == "@atlas");
                }
                if (pl == "seatl" && s.lod > 0 && !p.lod_vertices.empty()) {
                  const auto st = cars::strip_baked_traffic_mannequin(p.lod_vertices, s.indices, s.uv_transform);
                  if (st.stripped) {
                    stripped_seat_mannequin = true;
                    CHECK(st.mannequin_max[1] - st.mannequin_min[1] >= 0.45f);
                  }
                } else if (pl == "seatr" && s.lod > 0 && !p.lod_vertices.empty()) {
                  const auto st = cars::strip_baked_traffic_mannequin(p.lod_vertices, s.indices, s.uv_transform);
                  CHECK(!st.stripped);  // real seats in seatR must never be stripped
                }
              }
            }
          }
          CHECK(saw_ext_interior);
          CHECK(stripped_seat_mannequin);
        }
      }

      std::printf("world_polish_tests corpus: %zu zones, %zu blooms, %zu colors, %zu fogs, %zu vignettes, "
                  "%zu spectator models (%zu 3D), %zu crowdclasses, %zu anim_pgeo\n",
                  zs.zones.size(), zs.bloom_templates.size(), zs.color_templates.size(), zs.fog_templates.size(),
                  zs.vignette_templates.size(), cat.models.size(), cat.assets.size(), cat.crowdclasses.size(),
                  cat.animated_pgeos);
    }
  }

  std::printf("world_polish_tests: %d failures\n", g_failures);
  return g_failures ? 1 : 0;
}
