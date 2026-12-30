// FH2 Xbox One (Durango ForzaTech) clean-room Next-Gen graphics settings and granular user tiers.
// Pure C++ (zero Vulkan/SDL). All features default to Off/Retail so Retail parity is untouched.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace carview::modern {

enum class WeatherQuality : uint8_t {
  kOff = 0,
  kWetnessOnly = 1,
  kDynamicPuddles = 2,
  kFull = 3,
};

enum class WeatherPreset : uint8_t {
  kDry = 0,
  kDynamic = 1,
  kOvercast = 2,
  kRain = 3,
  kStorm = 4,
};

enum class AtmosphereQuality : uint8_t {
  kRetail = 0,
  kRayleighMie = 1,
  kFull = 2,  // + Night Airglow, Moon Mie Halo, Post-Storm Rainbow
};

enum class CloudShadowsQuality : uint8_t {
  kOff = 0,
  kSingleLayer = 1,
  kDualLayer = 2,
};

enum class PbrIblQuality : uint8_t {
  kRetail = 0,
  kShadowClampFresnel = 1,  // MaxCubemapInShadow + Lagarde Fresnel + Specular AA
  kFull = 2,                // + Energy-conserving dual-lobe clearcoat/flake + lamp radiosity
};

enum class FoliageQuality : uint8_t {
  kRetail = 0,
  kBacklitSss = 1,
  kSssAndWind = 2,  // + Length-preserving 4-harmonic wind sway & leaf flutter
};

enum class HdrAaMode : uint8_t {
  kLinearMsaa = 0,
  kTonemapMsaa = 1,  // Hable perceptual MSAA resolve + analytical quadratic inverse
  kTaaNative = 2,
  kUpscalerNativeAa = 3,  // FSR / DLSS Native AA
};

enum class BloomGradingMode : uint8_t {
  kRetail = 0,
  kDualBandHueCap = 1,  // SmallCap=1.0, LargeCap=4.0, Cutoff=0.9, LargeCutoff=4.0
  kFull = 2,            // + DryWetBlend grading shift + cockpit exposure curve
};

enum class HeadlightShadowsQuality : uint8_t {
  kOff = 0,
  kPlayerOnly = 1,        // 2x512 spot shadow maps
  kPlayerAndNearest = 2,  // 4x512 spot shadow atlas
};

enum class WaterQuality : uint8_t {
  kRetail = 0,
  kEnhanced = 1,  // 4-octave scrolling normals + 1D depth absorption + SSR
};

// Bitmask flags packed into ShowroomFrame::nextgen_flags[0] (exact float32 integer up to 2^24).
inline constexpr uint32_t kNextGenBitWeather = 1u << 0;
inline constexpr uint32_t kNextGenBitPuddles = 1u << 1;
inline constexpr uint32_t kNextGenBitRainVfx = 1u << 2;
inline constexpr uint32_t kNextGenBitAtmosphere = 1u << 3;
inline constexpr uint32_t kNextGenBitAtmoNightRainbow = 1u << 4;
inline constexpr uint32_t kNextGenBitCloudShadows = 1u << 5;
inline constexpr uint32_t kNextGenBitCloudDual = 1u << 6;
inline constexpr uint32_t kNextGenBitPbrClampFresnel = 1u << 7;
inline constexpr uint32_t kNextGenBitPbrDualClearcoat = 1u << 8;
inline constexpr uint32_t kNextGenBitFoliageSss = 1u << 9;
inline constexpr uint32_t kNextGenBitFoliageWind = 1u << 10;
inline constexpr uint32_t kNextGenBitTonemapMsaa = 1u << 11;
inline constexpr uint32_t kNextGenBitDualBandBloom = 1u << 12;
inline constexpr uint32_t kNextGenBitWetGradingCockpit = 1u << 13;
inline constexpr uint32_t kNextGenBitHeadlightShadows = 1u << 14;
inline constexpr uint32_t kNextGenBitWaterEnhanced = 1u << 15;

struct NextGenGraphicsSettings {
  WeatherQuality weather = WeatherQuality::kOff;
  WeatherPreset weather_preset = WeatherPreset::kDynamic;
  float wetness_override = -1.0f;  // <0 = weather-driven; 0..1 = manual wetness override
  AtmosphereQuality atmosphere = AtmosphereQuality::kRetail;
  CloudShadowsQuality cloud_shadows = CloudShadowsQuality::kOff;
  PbrIblQuality pbr_ibl = PbrIblQuality::kRetail;
  FoliageQuality foliage = FoliageQuality::kRetail;
  HdrAaMode hdr_aa = HdrAaMode::kLinearMsaa;
  BloomGradingMode bloom_grading = BloomGradingMode::kRetail;
  HeadlightShadowsQuality headlight_shadows = HeadlightShadowsQuality::kOff;
  WaterQuality water = WaterQuality::kRetail;

  bool any_active() const;
  uint32_t feature_mask() const;
  bool operator==(const NextGenGraphicsSettings&) const = default;
};

NextGenGraphicsSettings default_retail_nextgen();
NextGenGraphicsSettings default_full_nextgen(bool mobile = false);
NextGenGraphicsSettings clamp_nextgen(NextGenGraphicsSettings s);
// Resolves effective Next-Gen settings for ShiftNativeGraphicsDesc quality_preset (0..6):
// Retail (4) unconditionally returns default_retail_nextgen(); Next-Gen (6) starts from
// default_full_nextgen(mobile) before merging any non-zero apply_overrides (so partial
// overrides such as anisotropy or weather never silently wipe unset Next-Gen tiers) and
// applies live weather_preset & wetness_override; Custom (5) or apply_overrides on other
// non-Retail presets applies all requested granular tiers verbatim.
NextGenGraphicsSettings resolve_nextgen_for_native_preset(uint8_t quality_preset, bool apply_overrides, bool mobile,
                                                          const NextGenGraphicsSettings& requested);
// Populates unset Next-Gen tiers in `dst` from a resolved CLI preset (`pspec.nextgen`) while
// preserving any explicit CLI overrides (--weather, --weather-preset, --wetness, --atmosphere, etc.).
void apply_preset_nextgen_defaults(NextGenGraphicsSettings& dst, const NextGenGraphicsSettings& preset_ng);

const char* weather_quality_name(WeatherQuality q);
WeatherQuality parse_weather_quality(std::string_view v);
const char* weather_preset_name(WeatherPreset p);
WeatherPreset parse_weather_preset(std::string_view v);
const char* atmosphere_quality_name(AtmosphereQuality q);
AtmosphereQuality parse_atmosphere_quality(std::string_view v);
const char* cloud_shadows_name(CloudShadowsQuality q);
CloudShadowsQuality parse_cloud_shadows(std::string_view v);
const char* pbr_ibl_quality_name(PbrIblQuality q);
PbrIblQuality parse_pbr_ibl_quality(std::string_view v);
const char* foliage_quality_name(FoliageQuality q);
FoliageQuality parse_foliage_quality(std::string_view v);
const char* hdr_aa_mode_name(HdrAaMode m);
HdrAaMode parse_hdr_aa_mode(std::string_view v);
const char* bloom_grading_name(BloomGradingMode m);
BloomGradingMode parse_bloom_grading(std::string_view v);
const char* headlight_shadows_name(HeadlightShadowsQuality q);
HeadlightShadowsQuality parse_headlight_shadows(std::string_view v);
const char* water_quality_name(WaterQuality q);
WaterQuality parse_water_quality(std::string_view v);

void append_nextgen_option_names(std::vector<std::string>& out);
void append_nextgen_tokens(const NextGenGraphicsSettings& s, std::vector<std::string>& out);
bool apply_nextgen_option(NextGenGraphicsSettings& s, const std::vector<std::string>& args, size_t& i);

}  // namespace carview::modern
