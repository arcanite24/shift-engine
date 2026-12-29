// Unit tests & negative controls for FH2 Xbox One (Durango ForzaTech) Next-Gen graphics tiers.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "render/headlight_shadow_pass.h"
#include "render/nextgen_atmo_math.h"
#include "render/nextgen_frame_sync.h"
#include "render/nextgen_pbr_math.h"
#include "render/nextgen_settings.h"
#include "render/showroom_frame_ubo.h"
#include "render/weather_state.h"
#include "render/weather_vfx.h"
#include "render_modern.h"
#include "shift/forzatech_render_api.h"

using namespace carview;
using namespace carview::modern;

namespace {

int g_failures = 0;

#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

bool near(float a, float b, float eps = 1e-4f) {
  return std::fabs(a - b) <= eps;
}

void test_retail_parity_isolation_and_negative_control() {
  GraphicsPresetSpec retail{};
  CHECK(resolve_graphics_preset("retail", retail));
  CHECK(!retail.nextgen.any_active());
  CHECK(retail.nextgen.feature_mask() == 0u);

  ShowroomFrame f{};
  f.nextgen_flags[0] = 999.0f;
  f.nextgen_weather[0] = 0.8f;
  f.nextgen_ibl_params[0] = 0.5f;
  pack_nextgen_frame_uniforms(f, retail.nextgen);
  CHECK(f.nextgen_flags[0] == 0.0f && f.nextgen_flags[1] == 0.0f);
  CHECK(f.nextgen_flags[2] == 0.0f && f.nextgen_flags[3] == 0.0f);
  CHECK(f.nextgen_weather[0] == 0.0f && f.nextgen_weather[1] == 0.0f);
  CHECK(f.nextgen_weather[2] == 0.0f && f.nextgen_weather[3] == 0.0f);
  CHECK(f.nextgen_ibl_params[0] == 0.0f && f.nextgen_ibl_params[1] == 0.0f);
  CHECK(f.nextgen_ibl_params[2] == 0.0f && f.nextgen_ibl_params[3] == 0.0f);

  // Negative control: injecting a single Next-Gen feature must fail the retail zero-flag check.
  NextGenGraphicsSettings defective_retail = retail.nextgen;
  defective_retail.pbr_ibl = PbrIblQuality::kShadowClampFresnel;
  CHECK(defective_retail.any_active());
  CHECK((defective_retail.feature_mask() & kNextGenBitPbrClampFresnel) != 0u);
  pack_nextgen_frame_uniforms(f, defective_retail);
  CHECK(f.nextgen_flags[0] > 0.0f);
  CHECK(near(f.nextgen_ibl_params[0], 0.22f));
}

void test_ultra_and_nextgen_presets() {
  GraphicsPresetSpec ultra{};
  CHECK(resolve_graphics_preset("ultra", ultra));
  CHECK(ultra.gtao == SsaoQuality::kUltra);
  CHECK(ultra.contact_shadows == ContactShadows::kUltra);
  CHECK(ultra.hex_tiling);
  CHECK(ultra.velocity_blur == VelocityBlur::kHigh);
  CHECK(ultra.shadow_pcss == ShadowPcss::kUltra);
  CHECK(ultra.ssr == SsrQuality::kFull);
  CHECK(ultra.volumetric_fog == VolumetricFog::kHalf);
  CHECK(!ultra.nextgen.any_active());

  GraphicsPresetSpec ng{};
  CHECK(resolve_graphics_preset("next-gen", ng));
  CHECK(ng.name == "next-gen");
  CHECK(ng.gtao == SsaoQuality::kUltra);
  CHECK(ng.ssr == SsrQuality::kFull);
  CHECK(ng.volumetric_fog == VolumetricFog::kHalf);
  CHECK(ng.nextgen.any_active());
  CHECK(ng.nextgen.atmosphere == AtmosphereQuality::kFull);
  CHECK(ng.nextgen.pbr_ibl == PbrIblQuality::kFull);
  CHECK(ng.nextgen.foliage == FoliageQuality::kSssAndWind);
  CHECK(ng.nextgen.hdr_aa == HdrAaMode::kTonemapMsaa);
  CHECK(ng.nextgen.bloom_grading == BloomGradingMode::kFull);
  CHECK(ng.nextgen.water == WaterQuality::kEnhanced);

  GraphicsPresetSpec alias{};
  CHECK(resolve_graphics_preset("xb1", alias) && alias.name == "next-gen");
  CHECK(resolve_graphics_preset("nextgen", alias) && alias.name == "next-gen");
  CHECK(resolve_graphics_preset("enhanced", alias) && alias.name == "next-gen");
}

void test_individual_granular_tiers_roundtrip() {
  GraphicsSettings s{};
  s.nextgen.weather = WeatherQuality::kDynamicPuddles;
  s.nextgen.weather_preset = WeatherPreset::kStorm;
  s.nextgen.wetness_override = 0.65f;
  s.nextgen.atmosphere = AtmosphereQuality::kRayleighMie;
  s.nextgen.cloud_shadows = CloudShadowsQuality::kSingleLayer;
  s.nextgen.pbr_ibl = PbrIblQuality::kShadowClampFresnel;
  s.nextgen.foliage = FoliageQuality::kBacklitSss;
  s.nextgen.hdr_aa = HdrAaMode::kTonemapMsaa;
  s.nextgen.bloom_grading = BloomGradingMode::kDualBandHueCap;
  s.nextgen.headlight_shadows = HeadlightShadowsQuality::kPlayerOnly;
  s.nextgen.water = WaterQuality::kEnhanced;

  const auto toks = graphics_tokens(s);
  GraphicsSettings parsed{};
  for (size_t i = 0; i < toks.size(); ++i) {
    CHECK(apply_graphics_option(parsed, toks, i));
  }
  CHECK(parsed.nextgen == s.nextgen);

  // Verify UBO packing reflects individual tiers accurately.
  ShowroomFrame f{};
  pack_nextgen_frame_uniforms(f, parsed.nextgen);
  const uint32_t mask = uint32_t(f.nextgen_flags[0] + 0.5f);
  CHECK((mask & kNextGenBitWeather) != 0u);
  CHECK((mask & kNextGenBitPuddles) != 0u);
  CHECK((mask & kNextGenBitRainVfx) == 0u);
  CHECK((mask & kNextGenBitAtmosphere) != 0u);
  CHECK((mask & kNextGenBitAtmoNightRainbow) == 0u);
  CHECK((mask & kNextGenBitCloudShadows) != 0u);
  CHECK((mask & kNextGenBitPbrClampFresnel) != 0u);
  CHECK((mask & kNextGenBitFoliageSss) != 0u);
  CHECK((mask & kNextGenBitFoliageWind) == 0u);
  CHECK((mask & kNextGenBitWaterEnhanced) != 0u);
  CHECK(near(f.nextgen_weather[1], 0.65f));
  CHECK(near(f.nextgen_ibl_params[0], 0.22f));
  CHECK(near(f.nextgen_ibl_params[1], 0.20f));
}

void test_c_abi_v30_layout() {
  CHECK(SHIFT_FORZATECH_RENDER_ABI_VERSION == 30u);
  CHECK(SHIFT_RENDER_QUALITY_NEXTGEN == 6);
  ShiftNativeGraphicsDesc desc{};
  desc.struct_size = sizeof(ShiftNativeGraphicsDesc);
  desc.quality_preset = SHIFT_RENDER_QUALITY_NEXTGEN;
  desc.wetness_override = -1.0f;
  CHECK(desc.struct_size >= 56u && (desc.struct_size % 4u) == 0u);
}

void test_phase1_tonemap_msaa_bloom_and_pbr() {
  // 1. Analytical quadratic inverse Hable round-trip accuracy < 1e-4 across HDR range.
  const HableParams hp{};
  const float test_vals[] = {0.0f, 0.01f, 0.18f, 0.5f, 1.0f, 2.5f, 6.0f, 10.5f};
  for (float x : test_vals) {
    const float y = hable_norm(x, hp);
    const float x_rec = hable_inverse_analytical(y, hp);
    CHECK(std::fabs(x_rec - x) < 1e-4f);
  }

  // 2. Perceptual Tonemap-Aware MSAA suppresses specular fireflies vs naive linear MSAA.
  const float firefly_samples[4][3] = {
      {0.05f, 0.05f, 0.05f},
      {0.05f, 0.05f, 0.05f},
      {0.05f, 0.05f, 0.05f},
      {40.0f, 40.0f, 40.0f},
  };
  float linear_avg = (0.05f * 3.0f + 40.0f) * 0.25f;
  float tm_resolved[3]{};
  resolve_tonemap_msaa_4x(firefly_samples, hp, 1.0f, tm_resolved);
  CHECK(tm_resolved[0] > 0.05f && tm_resolved[0] < 1.0f);
  CHECK(tm_resolved[0] < linear_avg * 0.15f);

  // 3. Hue-preserving luminance-capped dual-band bloom preserves chromaticity ratios on bright colored lamps.
  const Xb1BloomParams bp{};
  const float red_lamp[3] = {20.0f, 2.0f, 1.0f};
  float bloom_out[3]{};
  eval_xb1_dual_band_bloom_extract(red_lamp, 1.0f, bp, bloom_out);
  CHECK(bloom_out[0] > bloom_out[1] * 4.0f);
  CHECK(bloom_out[0] <= bp.small_cap * bp.small_scale + bp.large_cap * bp.large_scale * 0.25f + 1e-3f);
  // Negative control: dim pixels below SmallCutoff=0.9 emit zero bloom.
  const float dim_px[3] = {0.85f, 0.70f, 0.50f};
  float dim_bloom[3]{};
  eval_xb1_dual_band_bloom_extract(dim_px, 1.0f, bp, dim_bloom);
  CHECK(dim_bloom[0] == 0.0f && dim_bloom[1] == 0.0f && dim_bloom[2] == 0.0f);

  // 4. Shadowed specular IBL clamp + negative control (preserves Rec.709 hue, clamps shadowed glow to <= 0.22).
  const float bright_sky_ibl[3] = {1.5f, 2.5f, 4.0f};
  float sunlit_ibl[3]{};
  float shadowed_ibl[3]{};
  clamp_shadowed_ibl_luma(bright_sky_ibl, 1.0f, 0.22f, sunlit_ibl);
  clamp_shadowed_ibl_luma(bright_sky_ibl, 0.0f, 0.22f, shadowed_ibl);
  CHECK(near(sunlit_ibl[0], bright_sky_ibl[0]) && near(sunlit_ibl[2], bright_sky_ibl[2]));
  const float sh_luma = shadowed_ibl[0] * 0.2125f + shadowed_ibl[1] * 0.7154f + shadowed_ibl[2] * 0.0721f;
  CHECK(sh_luma <= 0.2205f);
  // Negative control: verify chromaticity ratio B/R is preserved under clamp.
  CHECK(near(shadowed_ibl[2] / shadowed_ibl[0], bright_sky_ibl[2] / bright_sky_ibl[0], 1e-3f));

  // 5. Lagarde roughness-attenuated IBL Fresnel + Specular AA + clearcoat transmission energy conservation.
  const float f_rough_graze = eval_lagarde_ibl_fresnel(0.04f, 0.10f, 0.0f);
  const float f_gloss_graze = eval_lagarde_ibl_fresnel(0.04f, 0.90f, 0.0f);
  CHECK(f_rough_graze < 0.10f && f_gloss_graze > 0.65f);
  CHECK(eval_grad_specular_aa(0.8f, 0.5f, 1.0f) < 0.45f);
  CHECK(near(eval_clearcoat_transmission(1.0f, 0.25f), 0.75f));
}

void test_phase2_weather_wetness_puddles_and_beading() {
  // 1. Negative control: wetness == 0 is bit-identical to dry asphalt (albedo_scale=1.0, surf_gloss unchanged).
  const RoadWetnessEval dry = eval_xb1_road_wetness(0.5f, 0.8f, 1.0f, 0.12f, 0.0f, 0.0f, 0.0f, true);
  CHECK(dry.m_damp == 0.0f && dry.m_wet == 0.0f && dry.m_puddle == 0.0f);
  CHECK(near(dry.albedo_scale, 1.0f) && near(dry.surf_gloss_ssr, 0.12f));

  // 2. Standing puddle in rain: 80% max porosity darkening, water IOR 1.333 F0=0.02037, gloss->1.0, SSR gloss>=0.90.
  const RoadWetnessEval puddle = eval_xb1_road_wetness(1.0f, 1.0f, 1.0f, 0.12f, 1.0f, 1.0f, 1.0f, true);
  CHECK(near(puddle.m_damp, 1.0f));
  CHECK(near(puddle.albedo_scale, 0.20f, 1e-3f));
  CHECK(near(puddle.f0, 0.02037f, 2e-3f));
  CHECK(puddle.gloss >= 0.88f);
  CHECK(puddle.surf_gloss_ssr >= 0.90f);

  // 3. Negative control: vertical wall (geom_ny = 0) never accumulates standing puddles.
  const RoadWetnessEval wall = eval_xb1_road_wetness(1.0f, 1.0f, 0.0f, 0.12f, 1.0f, 1.0f, 1.0f, true);
  CHECK(wall.m_puddle == 0.0f);
  CHECK(wall.surf_gloss_ssr < 0.50f);

  // 4. 4-channel state machine wetten/dry ordering & dynamic storm->clear rainbow trigger.
  WeatherStateMachine sm{};
  sm.reset(WeatherPhase::kClear);
  NextGenGraphicsSettings ng = default_full_nextgen(false);
  ng.weather_preset = WeatherPreset::kStorm;
  for (int i = 0; i < 20; ++i) sm.step(0.5f, ng, 0.30f);  // 10s into storm
  CHECK(sm.dampness >= sm.wetness && sm.wetness >= sm.puddles);
  for (int i = 0; i < 120; ++i) sm.step(0.5f, ng, 0.30f);  // saturate storm
  CHECK(sm.puddles > 0.85f && sm.rain_intensity > 0.95f);

  // Switch to dry: rain stops faster than puddles drain (puddles linger!).
  ng.weather_preset = WeatherPreset::kDry;
  for (int i = 0; i < 20; ++i) sm.step(0.5f, ng, 0.30f);  // 10s of drying
  CHECK(sm.rain_intensity < 0.05f);
  CHECK(sm.puddles > 0.70f);

  // 5. Car beading slope mask (hood ny=1 -> 1.0, underside ny=-0.95 -> 0.0) & wiper sweep arc.
  CHECK(near(eval_xb1_car_beading_slope(1.0f), 1.0f));
  CHECK(eval_xb1_car_beading_slope(-0.95f) == 0.0f);
  CHECK(eval_xb1_wiper_clear_mask(0.5f, 0.5f, 0.30f, 0.8f) > 0.5f);
  CHECK(eval_xb1_wiper_clear_mask(0.5f, 0.5f, 1.50f, 0.8f) == 0.0f);  // in SweepDelay window

  // 6. GPU rain streaks & wet wheel spray emitter + dry negative control.
  std::vector<world::ParticleSprite> parts;
  WeatherVfxContext vctx{};
  vctx.has_car = true;
  vctx.car_speed_mps = 35.0f;
  vctx.time_sec = 4.2f;
  carview::NextGenWeatherRuntime wet_rt{};
  wet_rt.wetness = 0.85f;
  wet_rt.rain_intensity = 0.90f;
  wet_rt.wind_intensity = 0.85f;
  append_nextgen_weather_particles(ng, wet_rt, vctx, parts);
  CHECK(parts.size() > 100u);
  parts.clear();
  carview::NextGenWeatherRuntime dry_rt{};
  append_nextgen_weather_particles(ng, dry_rt, vctx, parts);
  CHECK(parts.empty());
}

void test_phase3_sky_cloud_shadows_water_and_rainbow() {
  const Xb1AtmosphereParams ap{};
  const float view_up[3] = {0.0f, 0.7071f, 0.7071f};
  const float sun_noon[3] = {0.0f, 0.866f, 0.5f};
  const float sun_dawn[3] = {0.0f, 0.08f, 0.9968f};
  const float sun_night[3] = {0.0f, -0.45f, 0.893f};

  // 1. Dawn / Noon / Night Rayleigh+Mie sky energy & finite bounds.
  float noon_rgb[3]{}, dawn_rgb[3]{}, night_rgb[3]{};
  eval_xb1_rayleigh_mie_sky(view_up, sun_noon, ap, 2, false, 0.8f, noon_rgb);
  eval_xb1_rayleigh_mie_sky(view_up, sun_dawn, ap, 2, false, 0.4f, dawn_rgb);
  eval_xb1_rayleigh_mie_sky(view_up, sun_night, ap, 2, false, 0.05f, night_rgb);
  // Noon zenith sky is blue-dominant (B > R) and brighter than night airglow.
  CHECK(noon_rgb[2] > noon_rgb[0] * 1.4f);
  CHECK(noon_rgb[2] > night_rgb[2] * 3.0f);
  CHECK(night_rgb[2] > night_rgb[0] && night_rgb[2] > 0.01f);
  CHECK(dawn_rgb[0] > 0.0f && std::isfinite(dawn_rgb[2]));

  // 2. Cubemap glow clamp caps intense forward solar Mie spikes.
  float raw_sun[3]{}, cube_sun[3]{};
  eval_xb1_rayleigh_mie_sky(sun_noon, sun_noon, ap, 2, false, 0.8f, raw_sun);
  eval_xb1_rayleigh_mie_sky(sun_noon, sun_noon, ap, 2, true, 0.8f, cube_sun);
  CHECK(cube_sun[0] < raw_sun[0] && cube_sun[0] < 4.0f);

  // 3. Post-storm rainbow peaks at ~41.3 deg anti-solar angle and is zero at solar/distant angles.
  const float sun_low[3] = {0.0f, 0.2588f, 0.9659f};  // 15 deg elev
  // Anti-solar direction is (0, -0.2588, -0.9659); offset +41.3 deg upward -> elev +26.3 deg, z=-cos(26.3)
  const float view_bow[3] = {0.0f, 0.4431f, -0.8965f};
  float bow_rgb[3]{}, miss_rgb[3]{};
  eval_xb1_post_storm_rainbow(view_bow, sun_low, 1.0f, bow_rgb);
  eval_xb1_post_storm_rainbow(sun_low, sun_low, 1.0f, miss_rgb);
  CHECK((bow_rgb[0] + bow_rgb[1] + bow_rgb[2]) > 0.10f);
  CHECK(miss_rgb[0] == 0.0f && miss_rgb[1] == 0.0f && miss_rgb[2] == 0.0f);

  // 4. Projected cloud shadows + negative control (cloud_intensity == 0 returns exact 1.0 everywhere).
  CHECK(near(eval_xb1_cloud_shadow(120.0f, -45.0f, 80.0f, 12.0f, 0.8f, 0.6f, 0.0f, true), 1.0f));
  float min_vis = 1.0f;
  for (int i = 0; i < 64; ++i) {
    const float v = eval_xb1_cloud_shadow(float(i) * 45.0f, float(i) * 29.0f, 150.0f, 5.0f, 0.8f, 0.6f, 0.65f, true);
    CHECK(v >= 0.25f && v <= 1.0f);
    if (v < min_vis) min_vis = v;
  }
  CHECK(min_vis < 0.85f);  // Proves cloud patches actually cast visible shadows across world XZ.

  // 5. Water 1D depth absorption absorbs red fastest (deep water has B > G > R).
  float deep_abs[3]{};
  eval_xb1_water_depth_absorption(1.0f, deep_abs);
  CHECK(deep_abs[2] > deep_abs[1] && deep_abs[1] > deep_abs[0]);
}

void test_phase4_foliage_sss_and_wind() {
  // 1. Root invariance negative control: y == 0 produces EXACT zero displacement at max storm wind.
  const float root_pos[3] = {0.25f, 0.0f, -0.15f};
  const float wind_dir[3] = {0.8f, 0.0f, 0.6f};
  float root_out[3]{};
  eval_xb1_wind_trunk_bend(root_pos, wind_dir, 4.3f, 0.7f, 1.0f, 0.08f, root_out);
  CHECK(root_out[0] == root_pos[0] && root_out[1] == root_pos[1] && root_out[2] == root_pos[2]);

  // 2. Length preservation: bent canopy vertex preserves exact radial length |out| == |orig| with real sway.
  const float canopy_pos[3] = {0.5f, 8.0f, 0.3f};
  float canopy_out[3]{};
  eval_xb1_wind_trunk_bend(canopy_pos, wind_dir, 2.7f, 0.4f, 1.0f, 0.08f, canopy_out);
  const float orig_len =
      std::sqrt(canopy_pos[0] * canopy_pos[0] + canopy_pos[1] * canopy_pos[1] + canopy_pos[2] * canopy_pos[2]);
  const float bent_len =
      std::sqrt(canopy_out[0] * canopy_out[0] + canopy_out[1] * canopy_out[1] + canopy_out[2] * canopy_out[2]);
  CHECK(near(bent_len, orig_len, 1e-4f));
  const float move = std::fabs(canopy_out[0] - canopy_pos[0]) + std::fabs(canopy_out[2] - canopy_pos[2]);
  CHECK(move > 0.01f);

  // 3. Backlit SSS translucency + negative control (s_trans == 0 -> exact zero; green leaf backlit glows green).
  const float leaf_alb[3] = {0.14f, 0.45f, 0.09f};
  const float n_away[3] = {0.0f, 0.0f, -1.0f};
  const float sun_fwd[3] = {0.0f, 0.0f, 1.0f};  // dot(-N, L) = +1.0 (pure backlight)
  const float sun_col[3] = {2.0f, 1.9f, 1.7f};
  float sss_on[3]{}, sss_off[3]{};
  eval_xb1_foliage_backlit_sss(leaf_alb, n_away, sun_fwd, sun_col, 1.0f, 0.20f, sss_on);
  eval_xb1_foliage_backlit_sss(leaf_alb, n_away, sun_fwd, sun_col, 1.0f, 0.0f, sss_off);
  CHECK(sss_off[0] == 0.0f && sss_off[1] == 0.0f && sss_off[2] == 0.0f);
  CHECK(sss_on[1] > sss_on[0] * 1.5f && sss_on[1] > sss_on[2] * 2.0f && sss_on[1] > 0.05f);
}

void test_phase5_headlight_spot_shadow_atlas() {
  std::vector<HeadlightBeamDesc> beams(6);
  for (uint32_t i = 0; i < 6; ++i) {
    beams[i].origin = {float(i) * 4.0f, 0.7f, 0.0f};
    beams[i].dir = {0.0f, -0.05f, 1.0f};
    beams[i].range_m = 60.0f;
    beams[i].fov_rad = 0.90f;
    beams[i].power = 1.0f;
    beams[i].is_player = (i < 2u);
  }
  const std::array<float, 3> eye{0.0f, 1.5f, -4.0f};
  // 1. Quality tier caster selection caps: Off=0, PlayerOnly=2, PlayerAndNearest=4.
  CHECK(select_headlight_shadow_tiles(HeadlightShadowsQuality::kOff, beams, eye).empty());
  const auto p_tiles = select_headlight_shadow_tiles(HeadlightShadowsQuality::kPlayerOnly, beams, eye);
  CHECK(p_tiles.size() == 2u && p_tiles[0].beam_index == 0u && p_tiles[1].beam_index == 1u);
  const auto all_tiles = select_headlight_shadow_tiles(HeadlightShadowsQuality::kPlayerAndNearest, beams, eye);
  CHECK(all_tiles.size() == 4u && all_tiles[3].tile_x == 1u && all_tiles[3].tile_y == 1u);

  // 2. Spot-shadow PCF visibility + occluder negative control.
  constexpr uint32_t kRes = 16u;
  std::vector<float> clear_depth(kRes * kRes, 1.0f);
  std::vector<float> blocked_depth(kRes * kRes, 0.40f);  // occluder wall closer than target point
  const std::array<float, 3> road_pt{0.0f, 0.2f, 20.0f};
  const float vis_clear = eval_headlight_spot_shadow_pcf(p_tiles[0], road_pt, clear_depth, kRes);
  const float vis_blocked = eval_headlight_spot_shadow_pcf(p_tiles[0], road_pt, blocked_depth, kRes);
  CHECK(near(vis_clear, 1.0f));
  CHECK(vis_blocked < 0.1f);

  // 3. Asymmetric retail cookie frustum (tan_x=2.2, tan_y=0.48, near=1.45m, far=60m) + occluder negative control.
  HeadlightSpotShadowTile asym{};
  asym.near_m = 1.45f;
  asym.far_m = 60.0f;
  build_headlight_spot_frustum_asym({0.0f, 0.7f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, asym.near_m, asym.far_m,
                                    2.2f, 0.48f, asym.view_proj);
  // Project an occluder car at 10m and a road target at 20m: occluder depth must be strictly smaller than target.
  auto proj_z = [&](float z_m) {
    const float* m = asym.view_proj;
    const float cz = m[2] * 0.0f + m[6] * 0.7f + m[10] * z_m + m[14];
    const float cw = m[3] * 0.0f + m[7] * 0.7f + m[11] * z_m + m[15];
    return cz / cw;
  };
  CHECK(near(proj_z(1.45f), 0.0f, 1e-3f));
  CHECK(near(proj_z(60.0f), 1.0f, 1e-3f));
  const float z_occ = proj_z(10.0f);
  const float z_road = proj_z(20.0f);
  CHECK(z_occ > 0.0f && z_occ < z_road && z_road < 1.0f);
  std::vector<float> occ_depth(kRes * kRes, z_occ);
  CHECK(near(eval_headlight_spot_shadow_pcf(asym, {0.0f, 0.7f, 20.0f}, clear_depth, kRes), 1.0f));
  CHECK(eval_headlight_spot_shadow_pcf(asym, {0.0f, 0.7f, 20.0f}, occ_depth, kRes) < 0.05f);
}

void test_fh1_preset_override_and_retail_negative_control() {
  NextGenGraphicsSettings storm_req{};
  storm_req.weather = WeatherQuality::kFull;
  storm_req.weather_preset = WeatherPreset::kStorm;
  storm_req.wetness_override = 1.0f;
  storm_req.atmosphere = AtmosphereQuality::kFull;
  storm_req.pbr_ibl = PbrIblQuality::kFull;

  // 1. NEXT-GEN preset (6) allows live weather_preset & wetness_override without CUSTOM.
  const NextGenGraphicsSettings ng_live =
      resolve_nextgen_for_native_preset(SHIFT_RENDER_QUALITY_NEXTGEN, false, false, storm_req);
  CHECK(ng_live.any_active());
  CHECK(ng_live.weather == WeatherQuality::kFull);
  CHECK(ng_live.weather_preset == WeatherPreset::kStorm);
  CHECK(near(ng_live.wetness_override, 1.0f));
  CHECK(ng_live.atmosphere == AtmosphereQuality::kFull);

  // 2. Mobile NEXT-GEN preset respects mobile tier budgets (puddles, single-layer clouds, player headlights).
  const NextGenGraphicsSettings ng_mobile =
      resolve_nextgen_for_native_preset(SHIFT_RENDER_QUALITY_NEXTGEN, false, true, storm_req);
  CHECK(ng_mobile.weather == WeatherQuality::kDynamicPuddles);
  CHECK(ng_mobile.cloud_shadows == CloudShadowsQuality::kSingleLayer);
  CHECK(ng_mobile.headlight_shadows == HeadlightShadowsQuality::kPlayerOnly);
  CHECK(ng_mobile.weather_preset == WeatherPreset::kStorm);

  // 3. Negative control: switching to Retail Pure (4) IMMEDIATELY forces all Next-Gen GPU flags
  //    and wetness to 0/-1 even when Storm + wetness_override=1.0 + apply_overrides=true are set.
  const NextGenGraphicsSettings retail_forced =
      resolve_nextgen_for_native_preset(SHIFT_RENDER_QUALITY_RETAIL, true, false, storm_req);
  CHECK(!retail_forced.any_active());
  CHECK(retail_forced.feature_mask() == 0u);
  CHECK(retail_forced.wetness_override < 0.0f);
  ShowroomFrame f{};
  pack_nextgen_frame_uniforms(f, retail_forced);
  CHECK(f.nextgen_flags[0] == 0.0f && f.nextgen_weather[1] == 0.0f && f.nextgen_weather[2] == 0.0f);
}

void test_phase2_indoor_showroom_and_tunnel_shelter() {
  NextGenGraphicsSettings storm_ng = default_full_nextgen(false);
  storm_ng.weather_preset = WeatherPreset::kStorm;
  storm_ng.wetness_override = 1.0f;

  NextGenWeatherRuntime storm_rt{};
  storm_rt.dampness = 1.0f;
  storm_rt.wetness = 1.0f;
  storm_rt.puddles = 1.0f;
  storm_rt.rain_intensity = 1.0f;
  storm_rt.raindrop_thresh = 0.0f;
  storm_rt.car_beading = 1.0f;
  storm_rt.cloud_shadow_intensity = 0.65f;
  storm_rt.wind_intensity = 1.0f;
  storm_rt.rt_reflection = 1.0f;
  storm_rt.dry_wet_blend = 1.0f;
  storm_rt.rainbow_intensity = 0.70f;

  // 1. Negative control: outdoor storm produces > 100 rain + spray particles.
  WeatherVfxContext ctx{};
  ctx.has_car = true;
  ctx.car_speed_mps = 35.0f;
  ctx.time_sec = 5.0f;
  std::vector<world::ParticleSprite> outdoor_parts;
  append_nextgen_weather_particles(storm_ng, storm_rt, ctx, outdoor_parts);
  CHECK(outdoor_parts.size() > 100u);

  // 2. Indoor Showroom / Dak's Garage shelter: 100% dry, zero puddles, zero rain streaks, zero spray.
  NextGenWeatherRuntime showroom_rt = storm_rt;
  apply_weather_shelter(showroom_rt, /*indoor_showroom=*/true, /*tunnel_blend=*/0.0f);
  CHECK(showroom_rt.dampness == 0.0f && showroom_rt.wetness == 0.0f && showroom_rt.puddles == 0.0f);
  CHECK(showroom_rt.rain_intensity == 0.0f && near(showroom_rt.raindrop_thresh, 1.0f));
  CHECK(showroom_rt.car_beading == 0.0f && showroom_rt.cloud_shadow_intensity == 0.0f);
  CHECK(showroom_rt.dry_wet_blend == 0.0f && showroom_rt.rainbow_intensity == 0.0f);
  ctx.indoor_showroom = true;
  std::vector<world::ParticleSprite> showroom_parts;
  append_nextgen_weather_particles(storm_ng, showroom_rt, ctx, showroom_parts);
  CHECK(showroom_parts.empty());

  // 3. Colorado Tunnel shelter (tunnel_blend=0.85): zero falling rain streaks & zero puddle ripples,
  //    rapid puddle drainage, while keeping smooth damp road/portal continuity & subtle wheel mist.
  NextGenWeatherRuntime tunnel_rt = storm_rt;
  apply_weather_shelter(tunnel_rt, /*indoor_showroom=*/false, /*tunnel_blend=*/0.85f);
  CHECK(tunnel_rt.rain_intensity == 0.0f && near(tunnel_rt.raindrop_thresh, 1.0f));
  CHECK(tunnel_rt.puddles < 0.05f);
  CHECK(tunnel_rt.wetness > 0.20f && tunnel_rt.dampness > 0.35f);
  CHECK(tunnel_rt.cloud_shadow_intensity < 0.15f && tunnel_rt.rainbow_intensity < 0.15f);
  ctx.indoor_showroom = false;
  ctx.tunnel_blend = 0.85f;
  std::vector<world::ParticleSprite> tunnel_parts;
  append_nextgen_weather_particles(storm_ng, tunnel_rt, ctx, tunnel_parts);
  // Zero falling rain streaks (velocity_aligned=true), while wheel spray puffs remain possible near portal.
  uint32_t rain_streaks = 0u;
  for (const auto& sp : tunnel_parts) {
    if (sp.velocity_aligned) ++rain_streaks;
  }
  CHECK(rain_streaks == 0u);
  CHECK(!tunnel_parts.empty());
}

}  // namespace

int main() {
  test_retail_parity_isolation_and_negative_control();
  test_ultra_and_nextgen_presets();
  test_individual_granular_tiers_roundtrip();
  test_c_abi_v30_layout();
  test_phase1_tonemap_msaa_bloom_and_pbr();
  test_phase2_weather_wetness_puddles_and_beading();
  test_phase3_sky_cloud_shadows_water_and_rainbow();
  test_phase4_foliage_sss_and_wind();
  test_phase5_headlight_spot_shadow_atlas();
  test_fh1_preset_override_and_retail_negative_control();
  test_phase2_indoor_showroom_and_tunnel_shelter();
  if (g_failures == 0) {
    std::printf("nextgen_xb1_graphics_tests: ALL PASSED\n");
    return 0;
  }
  std::printf("nextgen_xb1_graphics_tests: %d FAILURE(S)\n", g_failures);
  return 1;
}
