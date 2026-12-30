// FH2 Xbox One (Durango ForzaTech) clean-room Next-Gen graphics settings & parsers.
#include "render/nextgen_settings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "shift/core/string_utils.h"

namespace carview::modern {

namespace {
std::string fmt_float(float v) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%g", double(v));
  return buf;
}
}  // namespace

bool NextGenGraphicsSettings::any_active() const {
  return feature_mask() != 0u;
}

uint32_t NextGenGraphicsSettings::feature_mask() const {
  uint32_t m = 0u;
  if (weather >= WeatherQuality::kWetnessOnly) m |= kNextGenBitWeather;
  if (weather >= WeatherQuality::kDynamicPuddles) m |= kNextGenBitPuddles;
  if (weather >= WeatherQuality::kFull) m |= kNextGenBitRainVfx;
  if (atmosphere >= AtmosphereQuality::kRayleighMie) m |= kNextGenBitAtmosphere;
  if (atmosphere >= AtmosphereQuality::kFull) m |= kNextGenBitAtmoNightRainbow;
  if (cloud_shadows >= CloudShadowsQuality::kSingleLayer) m |= kNextGenBitCloudShadows;
  if (cloud_shadows >= CloudShadowsQuality::kDualLayer) m |= kNextGenBitCloudDual;
  if (pbr_ibl >= PbrIblQuality::kShadowClampFresnel) m |= kNextGenBitPbrClampFresnel;
  if (pbr_ibl >= PbrIblQuality::kFull) m |= kNextGenBitPbrDualClearcoat;
  if (foliage >= FoliageQuality::kBacklitSss) m |= kNextGenBitFoliageSss;
  if (foliage >= FoliageQuality::kSssAndWind) m |= kNextGenBitFoliageWind;
  if (hdr_aa == HdrAaMode::kTonemapMsaa) m |= kNextGenBitTonemapMsaa;
  if (bloom_grading >= BloomGradingMode::kDualBandHueCap) m |= kNextGenBitDualBandBloom;
  if (bloom_grading >= BloomGradingMode::kFull) m |= kNextGenBitWetGradingCockpit;
  if (headlight_shadows >= HeadlightShadowsQuality::kPlayerOnly) m |= kNextGenBitHeadlightShadows;
  if (water >= WaterQuality::kEnhanced) m |= kNextGenBitWaterEnhanced;
  return m;
}

NextGenGraphicsSettings default_retail_nextgen() {
  return NextGenGraphicsSettings{};
}

NextGenGraphicsSettings default_full_nextgen(bool mobile) {
  NextGenGraphicsSettings g{};
  g.weather = mobile ? WeatherQuality::kDynamicPuddles : WeatherQuality::kFull;
  g.weather_preset = WeatherPreset::kDynamic;
  g.wetness_override = -1.0f;
  g.atmosphere = AtmosphereQuality::kFull;
  g.cloud_shadows = mobile ? CloudShadowsQuality::kSingleLayer : CloudShadowsQuality::kDualLayer;
  g.pbr_ibl = PbrIblQuality::kFull;
  g.foliage = FoliageQuality::kSssAndWind;
  g.hdr_aa = HdrAaMode::kTonemapMsaa;
  g.bloom_grading = BloomGradingMode::kFull;
  g.headlight_shadows = mobile ? HeadlightShadowsQuality::kPlayerOnly : HeadlightShadowsQuality::kPlayerAndNearest;
  g.water = WaterQuality::kEnhanced;
  return g;
}

NextGenGraphicsSettings clamp_nextgen(NextGenGraphicsSettings s) {
  if (uint8_t(s.weather) > uint8_t(WeatherQuality::kFull)) s.weather = WeatherQuality::kFull;
  if (uint8_t(s.weather_preset) > uint8_t(WeatherPreset::kStorm)) s.weather_preset = WeatherPreset::kDynamic;
  if (!std::isfinite(s.wetness_override) || s.wetness_override < 0.0f) {
    s.wetness_override = -1.0f;
  } else {
    s.wetness_override = std::clamp(s.wetness_override, 0.0f, 1.0f);
  }
  if (uint8_t(s.atmosphere) > uint8_t(AtmosphereQuality::kFull)) s.atmosphere = AtmosphereQuality::kFull;
  if (uint8_t(s.cloud_shadows) > uint8_t(CloudShadowsQuality::kDualLayer)) {
    s.cloud_shadows = CloudShadowsQuality::kDualLayer;
  }
  if (uint8_t(s.pbr_ibl) > uint8_t(PbrIblQuality::kFull)) s.pbr_ibl = PbrIblQuality::kFull;
  if (uint8_t(s.foliage) > uint8_t(FoliageQuality::kSssAndWind)) s.foliage = FoliageQuality::kSssAndWind;
  if (uint8_t(s.hdr_aa) > uint8_t(HdrAaMode::kUpscalerNativeAa)) s.hdr_aa = HdrAaMode::kLinearMsaa;
  if (uint8_t(s.bloom_grading) > uint8_t(BloomGradingMode::kFull)) s.bloom_grading = BloomGradingMode::kFull;
  if (uint8_t(s.headlight_shadows) > uint8_t(HeadlightShadowsQuality::kPlayerAndNearest)) {
    s.headlight_shadows = HeadlightShadowsQuality::kPlayerAndNearest;
  }
  if (uint8_t(s.water) > uint8_t(WaterQuality::kEnhanced)) s.water = WaterQuality::kEnhanced;
  return s;
}

NextGenGraphicsSettings resolve_nextgen_for_native_preset(uint8_t quality_preset, bool apply_overrides, bool mobile,
                                                          const NextGenGraphicsSettings& requested) {
  // Quality preset 4 = SHIFT_RENDER_QUALITY_RETAIL: strictly zero Next-Gen overrides.
  if (quality_preset == 4u) return default_retail_nextgen();
  // Quality preset 6 = SHIFT_RENDER_QUALITY_NEXTGEN: resolve full Next-Gen baseline BEFORE
  // merging apply_overrides so overriding e.g. anisotropy/weather preserves all unset tiers.
  if (quality_preset == 6u) {
    NextGenGraphicsSettings ng = default_full_nextgen(mobile);
    if (apply_overrides) {
      if (requested.weather != WeatherQuality::kOff) ng.weather = requested.weather;
      if (requested.atmosphere != AtmosphereQuality::kRetail) ng.atmosphere = requested.atmosphere;
      if (requested.cloud_shadows != CloudShadowsQuality::kOff) ng.cloud_shadows = requested.cloud_shadows;
      if (requested.pbr_ibl != PbrIblQuality::kRetail) ng.pbr_ibl = requested.pbr_ibl;
      if (requested.foliage != FoliageQuality::kRetail) ng.foliage = requested.foliage;
      if (requested.hdr_aa != HdrAaMode::kLinearMsaa) ng.hdr_aa = requested.hdr_aa;
      if (requested.bloom_grading != BloomGradingMode::kRetail) ng.bloom_grading = requested.bloom_grading;
      if (requested.headlight_shadows != HeadlightShadowsQuality::kOff) {
        ng.headlight_shadows = requested.headlight_shadows;
      }
      if (requested.water != WaterQuality::kRetail) ng.water = requested.water;
    }
    ng.weather_preset = requested.weather_preset;
    ng.wetness_override = requested.wetness_override;
    return clamp_nextgen(ng);
  }
  // Quality preset 5 = SHIFT_RENDER_QUALITY_CUSTOM or explicit overrides on other non-Retail presets.
  if (quality_preset == 5u || apply_overrides) return clamp_nextgen(requested);
  return default_retail_nextgen();
}

void apply_preset_nextgen_defaults(NextGenGraphicsSettings& dst, const NextGenGraphicsSettings& preset_ng) {
  if (!preset_ng.any_active()) return;
  if (dst.weather == WeatherQuality::kOff) dst.weather = preset_ng.weather;
  if (dst.atmosphere == AtmosphereQuality::kRetail) dst.atmosphere = preset_ng.atmosphere;
  if (dst.cloud_shadows == CloudShadowsQuality::kOff) dst.cloud_shadows = preset_ng.cloud_shadows;
  if (dst.pbr_ibl == PbrIblQuality::kRetail) dst.pbr_ibl = preset_ng.pbr_ibl;
  if (dst.foliage == FoliageQuality::kRetail) dst.foliage = preset_ng.foliage;
  if (dst.hdr_aa == HdrAaMode::kLinearMsaa) dst.hdr_aa = preset_ng.hdr_aa;
  if (dst.bloom_grading == BloomGradingMode::kRetail) dst.bloom_grading = preset_ng.bloom_grading;
  if (dst.headlight_shadows == HeadlightShadowsQuality::kOff) dst.headlight_shadows = preset_ng.headlight_shadows;
  if (dst.water == WaterQuality::kRetail) dst.water = preset_ng.water;
  dst = clamp_nextgen(dst);
}

const char* weather_quality_name(WeatherQuality q) {
  switch (q) {
    case WeatherQuality::kWetnessOnly:
      return "wetness";
    case WeatherQuality::kDynamicPuddles:
      return "puddles";
    case WeatherQuality::kFull:
      return "full";
    default:
      return "off";
  }
}

WeatherQuality parse_weather_quality(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "wetness" || s == "1" || s == "low") return WeatherQuality::kWetnessOnly;
  if (s == "puddles" || s == "dynamic" || s == "2" || s == "medium") return WeatherQuality::kDynamicPuddles;
  if (s == "full" || s == "3" || s == "high" || s == "ultra" || s == "on") return WeatherQuality::kFull;
  return WeatherQuality::kOff;
}

const char* weather_preset_name(WeatherPreset p) {
  switch (p) {
    case WeatherPreset::kDry:
      return "dry";
    case WeatherPreset::kOvercast:
      return "overcast";
    case WeatherPreset::kRain:
      return "rain";
    case WeatherPreset::kStorm:
      return "storm";
    default:
      return "dynamic";
  }
}

WeatherPreset parse_weather_preset(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "dry" || s == "clear" || s == "0") return WeatherPreset::kDry;
  if (s == "overcast" || s == "cloudy" || s == "2") return WeatherPreset::kOvercast;
  if (s == "rain" || s == "wet" || s == "3") return WeatherPreset::kRain;
  if (s == "storm" || s == "heavy" || s == "4") return WeatherPreset::kStorm;
  return WeatherPreset::kDynamic;
}

const char* atmosphere_quality_name(AtmosphereQuality q) {
  return q == AtmosphereQuality::kRayleighMie ? "rayleigh" : q == AtmosphereQuality::kFull ? "full" : "retail";
}

AtmosphereQuality parse_atmosphere_quality(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "rayleigh" || s == "rayleigh-mie" || s == "1" || s == "high") return AtmosphereQuality::kRayleighMie;
  if (s == "full" || s == "2" || s == "ultra" || s == "on") return AtmosphereQuality::kFull;
  return AtmosphereQuality::kRetail;
}

const char* cloud_shadows_name(CloudShadowsQuality q) {
  return q == CloudShadowsQuality::kSingleLayer ? "single" : q == CloudShadowsQuality::kDualLayer ? "dual" : "off";
}

CloudShadowsQuality parse_cloud_shadows(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "single" || s == "1" || s == "low") return CloudShadowsQuality::kSingleLayer;
  if (s == "dual" || s == "2" || s == "high" || s == "ultra" || s == "on") return CloudShadowsQuality::kDualLayer;
  return CloudShadowsQuality::kOff;
}

const char* pbr_ibl_quality_name(PbrIblQuality q) {
  return q == PbrIblQuality::kShadowClampFresnel ? "clamp-fresnel" : q == PbrIblQuality::kFull ? "full" : "retail";
}

PbrIblQuality parse_pbr_ibl_quality(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "clamp-fresnel" || s == "clamp" || s == "1" || s == "high") return PbrIblQuality::kShadowClampFresnel;
  if (s == "full" || s == "2" || s == "ultra" || s == "on") return PbrIblQuality::kFull;
  return PbrIblQuality::kRetail;
}

const char* foliage_quality_name(FoliageQuality q) {
  return q == FoliageQuality::kBacklitSss ? "sss" : q == FoliageQuality::kSssAndWind ? "sss-wind" : "retail";
}

FoliageQuality parse_foliage_quality(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "sss" || s == "1" || s == "high") return FoliageQuality::kBacklitSss;
  if (s == "sss-wind" || s == "full" || s == "wind" || s == "2" || s == "ultra" || s == "on") {
    return FoliageQuality::kSssAndWind;
  }
  return FoliageQuality::kRetail;
}

const char* hdr_aa_mode_name(HdrAaMode m) {
  switch (m) {
    case HdrAaMode::kTonemapMsaa:
      return "tonemap-msaa";
    case HdrAaMode::kTaaNative:
      return "taa";
    case HdrAaMode::kUpscalerNativeAa:
      return "native-aa";
    default:
      return "linear";
  }
}

HdrAaMode parse_hdr_aa_mode(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "tonemap-msaa" || s == "tonemap" || s == "1") return HdrAaMode::kTonemapMsaa;
  if (s == "taa" || s == "2") return HdrAaMode::kTaaNative;
  if (s == "native-aa" || s == "fsr-aa" || s == "dlss-aa" || s == "3") return HdrAaMode::kUpscalerNativeAa;
  return HdrAaMode::kLinearMsaa;
}

const char* bloom_grading_name(BloomGradingMode m) {
  return m == BloomGradingMode::kDualBandHueCap ? "dual-band" : m == BloomGradingMode::kFull ? "full" : "retail";
}

BloomGradingMode parse_bloom_grading(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "dual-band" || s == "dual" || s == "1" || s == "high") return BloomGradingMode::kDualBandHueCap;
  if (s == "full" || s == "2" || s == "ultra" || s == "on") return BloomGradingMode::kFull;
  return BloomGradingMode::kRetail;
}

const char* headlight_shadows_name(HeadlightShadowsQuality q) {
  return q == HeadlightShadowsQuality::kPlayerOnly         ? "player"
         : q == HeadlightShadowsQuality::kPlayerAndNearest ? "multi"
                                                           : "off";
}

HeadlightShadowsQuality parse_headlight_shadows(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "player" || s == "1" || s == "low") return HeadlightShadowsQuality::kPlayerOnly;
  if (s == "multi" || s == "full" || s == "2" || s == "high" || s == "ultra" || s == "on") {
    return HeadlightShadowsQuality::kPlayerAndNearest;
  }
  return HeadlightShadowsQuality::kOff;
}

const char* water_quality_name(WaterQuality q) {
  return q == WaterQuality::kEnhanced ? "enhanced" : "retail";
}

WaterQuality parse_water_quality(std::string_view v) {
  const std::string s = shift::core::lower_ascii(v);
  if (s == "enhanced" || s == "full" || s == "1" || s == "high" || s == "ultra" || s == "on") {
    return WaterQuality::kEnhanced;
  }
  return WaterQuality::kRetail;
}

void append_nextgen_option_names(std::vector<std::string>& out) {
  static constexpr const char* kNames[] = {
      "--weather", "--weather-preset", "--wetness",       "--atmosphere",        "--cloud-shadows", "--pbr-ibl",
      "--foliage", "--hdr-aa",         "--bloom-grading", "--headlight-shadows", "--water-quality",
  };
  for (const char* n : kNames) out.emplace_back(n);
}

void append_nextgen_tokens(const NextGenGraphicsSettings& s, std::vector<std::string>& out) {
  const NextGenGraphicsSettings d;
  auto add = [&](const char* k, const std::string& v) {
    out.push_back(k);
    out.push_back(v);
  };
  if (s.weather != d.weather) add("--weather", weather_quality_name(s.weather));
  if (s.weather_preset != d.weather_preset) add("--weather-preset", weather_preset_name(s.weather_preset));
  if (s.wetness_override >= 0.0f) add("--wetness", fmt_float(s.wetness_override));
  if (s.atmosphere != d.atmosphere) add("--atmosphere", atmosphere_quality_name(s.atmosphere));
  if (s.cloud_shadows != d.cloud_shadows) add("--cloud-shadows", cloud_shadows_name(s.cloud_shadows));
  if (s.pbr_ibl != d.pbr_ibl) add("--pbr-ibl", pbr_ibl_quality_name(s.pbr_ibl));
  if (s.foliage != d.foliage) add("--foliage", foliage_quality_name(s.foliage));
  if (s.hdr_aa != d.hdr_aa) add("--hdr-aa", hdr_aa_mode_name(s.hdr_aa));
  if (s.bloom_grading != d.bloom_grading) add("--bloom-grading", bloom_grading_name(s.bloom_grading));
  if (s.headlight_shadows != d.headlight_shadows) {
    add("--headlight-shadows", headlight_shadows_name(s.headlight_shadows));
  }
  if (s.water != d.water) add("--water-quality", water_quality_name(s.water));
}

bool apply_nextgen_option(NextGenGraphicsSettings& s, const std::vector<std::string>& args, size_t& i) {
  const std::string& a = args[i];
  auto value = [&]() -> std::string { return i + 1 < args.size() ? args[++i] : std::string(); };
  if (a == "--weather") {
    s.weather = parse_weather_quality(value());
  } else if (a == "--weather-preset") {
    s.weather_preset = parse_weather_preset(value());
  } else if (a == "--wetness") {
    const std::string v = shift::core::lower_ascii(value());
    s.wetness_override =
        (v.empty() || v == "auto" || v == "off") ? -1.0f : std::clamp(float(std::atof(v.c_str())), 0.0f, 1.0f);
  } else if (a == "--atmosphere") {
    s.atmosphere = parse_atmosphere_quality(value());
  } else if (a == "--cloud-shadows") {
    s.cloud_shadows = parse_cloud_shadows(value());
  } else if (a == "--pbr-ibl") {
    s.pbr_ibl = parse_pbr_ibl_quality(value());
  } else if (a == "--foliage") {
    s.foliage = parse_foliage_quality(value());
  } else if (a == "--hdr-aa") {
    s.hdr_aa = parse_hdr_aa_mode(value());
  } else if (a == "--bloom-grading") {
    s.bloom_grading = parse_bloom_grading(value());
  } else if (a == "--headlight-shadows") {
    s.headlight_shadows = parse_headlight_shadows(value());
  } else if (a == "--water-quality") {
    s.water = parse_water_quality(value());
  } else {
    return false;
  }
  return true;
}

}  // namespace carview::modern
