// Unit tests & negative controls for FH2 Xbox One (Durango ForzaTech) Next-Gen graphics tiers.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "render/nextgen_frame_sync.h"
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

// Note (Slice 0): Dead C++ shader-mirror tests (nextgen_pbr_math, nextgen_atmo_math,
// headlight_shadow_pass) were retired from this file because they did not execute real
// GPU SPIR-V shaders. Live SPIR-V GPU probes and negative controls (ST-4..ST-6, NC-S4..NC-S7)
// now live in tests/xb1_shader_probe_tests.cpp.

void test_phase2_weather_wetness_puddles_and_beading() {
  // 1. 4-channel state machine wetten/dry ordering & dynamic storm->clear rainbow trigger.
  //    (Shader-level road wetness, car beading, and windscreen wiper math are verified on live
  //     SPIR-V in tests/xb1_slice3_weather_probes.cpp; dead C++ mirrors retired in Slice 6.)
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

  // 2. Multi-car wet wheel spray emitter (player + AI) with valid mist texture handle + dry negative control.
  //    (Falling rain streaks migrated to GPU compute/render in xb1_rain_vfx_pass & verified in xb1_shader_probe_tests.)
  std::vector<world::ParticleSprite> parts;
  std::vector<std::string> tex_names = {"spark_additive.xds", "water_spray_mist.xds"};
  WeatherVfxContext vctx{};
  vctx.has_car = true;
  vctx.car_speed_mps = 35.0f;
  vctx.time_sec = 4.2f;
  vctx.car_count = 2u;
  vctx.cars[0] = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, 35.0f, true};
  vctx.cars[1] = {{4.0f, 0.0f, 15.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, 30.0f, false};
  carview::NextGenWeatherRuntime wet_rt{};
  wet_rt.wetness = 0.85f;
  wet_rt.wet_kickup_intensity = 0.90f;
  wet_rt.mist_opacity = 0.85f;
  wet_rt.rain_intensity = 0.90f;
  wet_rt.wind_intensity = 0.85f;
  append_nextgen_weather_particles(ng, wet_rt, vctx, parts, &tex_names);
  CHECK(parts.size() >= 16u);  // player + AI car rear-wheel spray puffs
  for (const auto& sp : parts) {
    CHECK(!sp.ext.untextured && sp.texture_slot == 1u);  // resolved water_spray_mist.xds, never uninitialized slot 0
  }
  parts.clear();
  carview::NextGenWeatherRuntime dry_rt{};
  append_nextgen_weather_particles(ng, dry_rt, vctx, parts, &tex_names);
  CHECK(parts.empty());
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

  // 4. Slice 0 P0 fix: NEXTGEN + apply_overrides=true preserves all unset Next-Gen tiers (no silent zeroing).
  NextGenGraphicsSettings partial_req{};
  partial_req.weather_preset = WeatherPreset::kRain;
  partial_req.wetness_override = 0.5f;
  const NextGenGraphicsSettings ng_ovr =
      resolve_nextgen_for_native_preset(SHIFT_RENDER_QUALITY_NEXTGEN, true, false, partial_req);
  CHECK(ng_ovr.feature_mask() == default_full_nextgen(false).feature_mask());
  CHECK(ng_ovr.weather_preset == WeatherPreset::kRain && near(ng_ovr.wetness_override, 0.5f));

  // 5. Bug 5a: CLI --preset next-gen helper populates all unset Next-Gen tiers while honoring explicit overrides.
  GraphicsPresetSpec cli_ng_spec{};
  CHECK(resolve_graphics_preset("next-gen", cli_ng_spec));
  NextGenGraphicsSettings cli_dst{};
  cli_dst.weather_preset = WeatherPreset::kStorm;
  cli_dst.wetness_override = 0.85f;
  cli_dst.atmosphere = AtmosphereQuality::kRayleighMie;
  apply_preset_nextgen_defaults(cli_dst, cli_ng_spec.nextgen);
  CHECK(cli_dst.weather == WeatherQuality::kFull && cli_dst.pbr_ibl == PbrIblQuality::kFull);
  CHECK(cli_dst.atmosphere == AtmosphereQuality::kRayleighMie);
  CHECK(cli_dst.weather_preset == WeatherPreset::kStorm && near(cli_dst.wetness_override, 0.85f));
  GraphicsPresetSpec cli_ret_spec{};
  CHECK(resolve_graphics_preset("retail", cli_ret_spec));
  NextGenGraphicsSettings cli_ret_dst{};
  apply_preset_nextgen_defaults(cli_ret_dst, cli_ret_spec.nextgen);
  CHECK(!cli_ret_dst.any_active());

  // 6. Bug 5b: Post-storm rainbow activates during drying wetness_override transition after storm.
  WeatherStateMachine rsm{};
  rsm.reset(WeatherPhase::kClear);
  NextGenGraphicsSettings w_ng = default_full_nextgen(false);
  w_ng.wetness_override = 1.0f;
  rsm.step(0.0f, w_ng, 0.30f);
  CHECK(near(rsm.rainbow_intensity, 0.0f));  // Active storm has no rainbow
  w_ng.wetness_override = 0.35f;             // Post-storm clearing/drying with lingering puddles
  for (int i = 0; i < 10; ++i) rsm.step(1.0f, w_ng, 0.30f);
  CHECK(rsm.rainbow_intensity > 0.05f);
  w_ng.wetness_override = 0.0f;
  for (int i = 0; i < 4; ++i) rsm.step(1.0f, w_ng, 0.30f);
  CHECK(near(rsm.rainbow_intensity, 0.0f));  // Completely dry clears rainbow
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

  // 1. Negative control: outdoor storm produces rear-tyre spray particles (falling rain runs on GPU).
  WeatherVfxContext ctx{};
  ctx.has_car = true;
  ctx.car_speed_mps = 35.0f;
  ctx.time_sec = 5.0f;
  std::vector<world::ParticleSprite> outdoor_parts;
  append_nextgen_weather_particles(storm_ng, storm_rt, ctx, outdoor_parts);
  CHECK(outdoor_parts.size() >= 10u);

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
  test_phase2_weather_wetness_puddles_and_beading();
  test_fh1_preset_override_and_retail_negative_control();
  test_phase2_indoor_showroom_and_tunnel_shelter();
  if (g_failures == 0) {
    std::printf("nextgen_xb1_graphics_tests: ALL PASSED\n");
    return 0;
  }
  std::printf("nextgen_xb1_graphics_tests: %d FAILURE(S)\n", g_failures);
  return 1;
}
