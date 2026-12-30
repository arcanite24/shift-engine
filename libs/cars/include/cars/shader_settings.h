// Paint Shop finishes, Shared/ShaderSettings/*.xml parser, List_SpecialColors
// (102 two-tone paints), HSV colour helpers, and per-region CarPaintSpec
// (body, hood, wing, mirrors, aftermarket non-chrome rims, calipers, window tint).
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "cars/physics.h"

namespace cars {

enum class PaintFinish : int {
  kNormal = 0,
  kMetallic = 1,
  kMatte = 2,
  kTwoTone = 3,
  kChrome = 4,
  kCarbon = 5,
  kWood = 6,
  kCamo = 7,
  kCount = 8,
};

const char* paint_finish_name(PaintFinish f);

struct ShaderFinishParams {
  float specular_cube_scalar = 1.0f;
  float paint_scale = 1.0f;
  float spec_amount2 = 3.0f;
  float spec_power2 = 12.0f;
  float spec_amount3 = 2.0f;
  float spec_power3 = 4.0f;
  // Extended retail paint & cockpit shader parameters (Normal/Metallic/Matte & per-car XMLs).
  float spec_amount = 0.0f;
  float spec_power = 75.0f;
  float fresnel_index = 1.55f;
  float fresnel_scalar = 0.90f;
  std::array<float, 3> metal_color{0.0f, 0.0f, 1.0f};
  float metal_power = 5.0f;
  float metal_bias = 0.0f;
  float metal_scale = 0.0f;
  float gauge_emissive_scale = 3.0f;
  float min_shadow_value = 0.0f;
  std::array<float, 3> two_tone_color{0.0f, 0.0f, 0.0f};
  float two_tone_power = 0.0f;
  float two_tone_bias = 0.0f;
  float two_tone_scale = 0.0f;
};

struct MiscShaderParams {
  static constexpr uint8_t kPaintScale = 1u << 0;
  static constexpr uint8_t kSpecularAmount = 1u << 1;
  static constexpr uint8_t kSpecularPower = 1u << 2;
  static constexpr uint8_t kFresnelIndex = 1u << 3;
  static constexpr uint8_t kFresnelScalar = 1u << 4;

  // Retail FH1/FH2 Shared.zip/ShaderSettings/Normal.xml <misc> defaults.
  float paint_scale = 0.25f;
  float specular_amount = 0.20f;
  float specular_power = 20.0f;
  float fresnel_index = 1.65f;
  float fresnel_scalar = 0.10f;
  uint8_t mask = 0u;
};

inline MiscShaderParams merge_misc_shader_params(const MiscShaderParams& base, const MiscShaderParams& ov) {
  MiscShaderParams out = base;
  if ((ov.mask & MiscShaderParams::kPaintScale) != 0u) out.paint_scale = ov.paint_scale;
  if ((ov.mask & MiscShaderParams::kSpecularAmount) != 0u) out.specular_amount = ov.specular_amount;
  if ((ov.mask & MiscShaderParams::kSpecularPower) != 0u) out.specular_power = ov.specular_power;
  if ((ov.mask & MiscShaderParams::kFresnelIndex) != 0u) out.fresnel_index = ov.fresnel_index;
  if ((ov.mask & MiscShaderParams::kFresnelScalar) != 0u) out.fresnel_scalar = ov.fresnel_scalar;
  out.mask = static_cast<uint8_t>(base.mask | ov.mask);
  return out;
}

struct ShaderSettingsSet {
  ShaderFinishParams normal;
  ShaderFinishParams metallic;
  ShaderFinishParams matte;
  bool loaded_from_xml = false;
  float gauge_emissive_scale = 3.0f;
  // Autoshow / UI showroom paint shader profile from ShaderSettings/ui.xml (appended for aggregate compatibility).
  ShaderFinishParams ui;
  bool has_ui = false;
  bool has_cockpit_metal_scale = false;
  float cockpit_metal_scale = 0.002f;
  std::array<float, 3> cockpit_headliner_color{0.24f, 0.24f, 0.24f};
  bool has_plastic2_paint_scale = false;
  float plastic2_paint_scale = 0.75f;
  bool is_v11_shader_profile = false;
  bool has_misc = false;
  MiscShaderParams misc;
};

struct RimShaderParams {
  float fresnel_index = 1.55f;
  float fresnel_scalar = 0.90f;
  float cube_scale = 1.0f;
  std::array<float, 3> tint_color{1.0f, 1.0f, 1.0f};
  bool has_override = false;
};

struct BrakeShaderParams {
  ShaderFinishParams params;
  bool has_override = false;
};

struct LampGlassParams {
  float glass_max_opacity = 0.85f;
  float paint_scale = 0.70f;
  bool has_override = false;
};

// Per-car shader overrides loaded from ColorShaderSettings1..17.xml,
// RimShaderSettings.xml, BrakeShaderSettings.xml, and ShaderSettings.xml.
struct CarShaderOverrides {
  std::map<int, ShaderFinishParams> color_overrides;  // keyed by color sequence (may be sparse, e.g. car 1131)
  RimShaderParams rim;
  BrakeShaderParams brake;
  bool has_gauge_emissive_override = false;
  float gauge_emissive_scale = 3.0f;
  bool has_gauge_needle_emissive_scale = false;
  float gauge_needle_emissive_scale = 1.0f;
  bool has_interior_final_scale = false;
  float interior_final_scale = 1.0f;
  bool has_matte_paint_scale = false;
  float matte_paint_scale = 1.0f;
  bool has_cockpit_leather_scale = false;
  float cockpit_leather_scale = 0.50f;
  bool has_cockpit_plastic_scale = false;
  float cockpit_plastic_scale = 0.50f;
  bool has_cockpit_bump_leather_scale = false;
  float cockpit_bump_leather_scale = 0.50f;
  bool has_cockpit_bump_plastic_scale = false;
  float cockpit_bump_plastic_scale = 0.30f;
  bool has_cockpit_metal_scale = false;
  float cockpit_metal_scale = 0.002f;
  bool has_cockpit_headliner_color = false;
  std::array<float, 3> cockpit_headliner_color{0.24f, 0.24f, 0.24f};
  float cockpit_bump_leather_normal_scale = 1.0f;
  float cockpit_bump_plastic_normal_scale = 1.0f;
  float cockpit_bump_stitching_normal_scale = 1.0f;
  float chrome_diffuse_scale = 1.0f;
  float chrome_cube_scale = 1.0f;
  float carbon_fiber_scale = 1.0f;
  float caliper_paint_scale = 1.0f;
  float glass_max_opacity = 0.85f;
  float glass_fresnel_index = 1.50f;
  std::array<float, 4> glass_color{0.08f, 0.09f, 0.10f, 0.25f};
  float windshield_reflection_scale = 1.0f;
  std::array<float, 4> lights_glass_color{1.0f, 1.0f, 1.0f, 0.25f};
  bool has_textured_reflector_scale = false;
  float textured_reflector_scale = 0.30f;
  bool has_plastic2_paint_scale = false;
  float plastic2_paint_scale = 0.75f;
  LampGlassParams lights_glass;
  LampGlassParams lights_gls_noemit;
  LampGlassParams lights_gls_taillight2s;
  LampGlassParams lights_gls_tail_light;
  LampGlassParams lights_gls_reverse_light;
  LampGlassParams lights_gls_indicator_left;
  LampGlassParams lights_gls_indicator_right;
  LampGlassParams lights_gls_oldhead;
  LampGlassParams lights_gls_taillightst;
  bool has_misc = false;
  MiscShaderParams misc;
  bool loaded_any = false;

  // Resolves a color override across sparse ColorShaderSettings<N>.xml sequences:
  // tries exact `sequence`, then `fallback_ordinal` (1-based index), then 0-based shift,
  // then ordinal / nearest-key fallback within the sparse map so gaps never fail lookup.
  const ShaderFinishParams* find_color_override(int sequence, int fallback_ordinal = -1) const;
};

struct SpecialColorRow {
  int64_t id = 0;
  std::string display_key;
  int finish = 1;  // 0=Normal, 1=Metallic/TwoTone, 2=Matte, etc.
  bool pri_valid = true;
  uint32_t pri_rgb = 0;
  bool sec_valid = false;
  uint32_t sec_rgb = 0;
  float two_tone_scale = 0.0f;
  float two_tone_bias = 0.0f;
  float two_tone_power = 0.0f;
};

struct PaintRegionSpec {
  uint32_t rgb = 0xCC2222;
  uint32_t sec_rgb = 0x2244CC;
  PaintFinish finish = PaintFinish::kNormal;
  float two_tone_scale = 0.25f;
  float two_tone_bias = 0.0f;
  float two_tone_power = 4.0f;
  bool active = false;
};

struct CarPaintSpec {
  PaintRegionSpec body;
  PaintRegionSpec hood;
  PaintRegionSpec wing;
  PaintRegionSpec mirrors;
  PaintRegionSpec rims;      // ignored on chrome rims (SPEC-AUTOSHOW-PAINT)
  PaintRegionSpec calipers;
  float window_tint = 0.0f;  // 0.0 = stock glass .. 1.0 = limo tint
};

// Parses a ShaderSettings/*.xml body block (and optional <gauge_emissive> block),
// overlaying any present tags onto `out` while preserving defaults for absent tags.
bool parse_shader_settings_xml(std::string_view xml, ShaderFinishParams& out);

// Parses a specific <technique>...</technique> block from a ShaderSettings XML.
bool parse_shader_settings_xml_technique(std::string_view xml, std::string_view technique, ShaderFinishParams& out);

// Parses RimShaderSettings.xml (<rim_V2>, <rim>, <outer_rim>, or root).
bool parse_rim_shader_settings_xml(std::string_view xml, RimShaderParams& out);

// Parses optional <interior><FinalScale r="..." g="..." b="..."/> (or value="...")
// from per-car ShaderSettings.xml.
bool parse_interior_final_scale_xml(std::string_view xml, float& out);

// Parses per-car ShaderSettings.xml technique overrides (gauge emissive, interior FinalScale,
// matte_colors, cockpit_* PaintScale / CockpitHeadlinerColor, and lights_gls_* params).
bool parse_car_shader_settings_xml(std::string_view xml, CarShaderOverrides& out);

// Parses cockpit defaults (<cockpit_metal>, <cockpit_headliner>) from Normal.xml into `out`.
bool parse_normal_cockpit_settings_xml(std::string_view xml, ShaderSettingsSet& out);

// Loads Normal.xml, Metallic.xml, and Matte.xml from media/cars/Shared.zip (or unpacked dir).
bool load_shader_settings(const std::filesystem::path& shared_zip, ShaderSettingsSet& out,
                          std::string* error = nullptr);

// Loads per-car ColorShaderSettings1..17.xml, RimShaderSettings.xml, BrakeShaderSettings.xml,
// and ShaderSettings.xml (GaugeEmissiveScale, <interior><FinalScale>) from a car archive (.zip)
// or unpacked directory. When `metallic_finish` and `metallic_by_seq` are provided, each
// ColorShaderSettings<N>.xml overlays Metallic.xml if Combo_Colors.Metallic != 0, else `base_finish`.
bool load_car_shader_overrides(const std::filesystem::path& car_archive_or_dir, CarShaderOverrides& out,
                               const ShaderFinishParams* base_finish = nullptr, std::string* error = nullptr,
                               const ShaderFinishParams* metallic_finish = nullptr,
                               const std::map<int, bool>* metallic_by_seq = nullptr);

// Queries all 102 List_SpecialColors rows from PartsDb.
bool query_special_colors(const PartsDb& db, std::vector<SpecialColorRow>& out, std::string* error = nullptr);

// Converts HSV (h in [0,1), s in [0,1], v in [0,1]) to packed sRGB 0xRRGGBB.
uint32_t hsv_to_rgb(float h, float s, float v);
void rgb_to_hsv(uint32_t rgb, float& h, float& s, float& v);

}  // namespace cars
