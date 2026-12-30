#include "showroom_car_material.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>

#include "showroom_internal.h"

namespace carview {
namespace {

bool starts_with_sv(std::string_view s, std::string_view prefix) {
  return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
}

bool ends_with_sv(std::string_view s, std::string_view suffix) {
  return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

cars::LampGlassParams resolve_lights_gls_params(std::string_view technique, const cars::CarShaderOverrides& overrides) {
  cars::LampGlassParams p{};
  if (technique == "lights_glass" || technique == "light_glass") {
    p.glass_max_opacity = 0.86f;
    if (overrides.lights_glass.has_override) p = overrides.lights_glass;
  } else if (technique == "lights_gls_taillight2s") {
    p.glass_max_opacity = 0.90f;
    if (overrides.lights_gls_taillight2s.has_override) p = overrides.lights_gls_taillight2s;
  } else if (technique == "lights_gls_tail_light") {
    p.glass_max_opacity = 0.88f;
    if (overrides.lights_gls_tail_light.has_override) p = overrides.lights_gls_tail_light;
  } else if (technique == "lights_gls_reverse_light") {
    p.glass_max_opacity = 0.82f;
    if (overrides.lights_gls_reverse_light.has_override) p = overrides.lights_gls_reverse_light;
  } else if (technique == "lights_gls_indicator_left") {
    p.glass_max_opacity = 0.84f;
    if (overrides.lights_gls_indicator_left.has_override) p = overrides.lights_gls_indicator_left;
  } else if (technique == "lights_gls_indicator_right") {
    p.glass_max_opacity = 0.84f;
    if (overrides.lights_gls_indicator_right.has_override) p = overrides.lights_gls_indicator_right;
  } else {
    p.glass_max_opacity = 0.85f;
    if (overrides.lights_gls_noemit.has_override) p = overrides.lights_gls_noemit;
  }
  return p;
}

bool is_lamp_glass_part_name(std::string_view pname_l) {
  return pname_l == "glasslhl" || pname_l == "glassrhl" || pname_l == "glassltl" || pname_l == "glassrtl" ||
         pname_l == "lexanlhl" || pname_l == "lexanrhl" || pname_l == "lexanltl" || pname_l == "lexanrtl" ||
         starts_with_sv(pname_l, "headlight") || starts_with_sv(pname_l, "taillight") ||
         starts_with_sv(pname_l, "lens") || starts_with_sv(pname_l, "foglight") ||
         starts_with_sv(pname_l, "indicator") || starts_with_sv(pname_l, "sidemarker");
}

}  // namespace

bool is_lamp_glass_slot1_technique(std::string_view technique) {
  return starts_with_sv(technique, "detail_glass_") || starts_with_sv(technique, "lights_gls_") ||
         technique == "lights_glass" || technique == "light_glass";
}

void configure_lamp_cover_draw(std::string_view technique, std::string_view part_name_l,
                               const cars::CarShaderOverrides& overrides, uint32_t& flags, bool& is_cover,
                               ShowroomPush& push) {
  const bool is_detail_glass = starts_with_sv(technique, "detail_glass_");
  const bool is_lights_gls =
      starts_with_sv(technique, "lights_gls_") || technique == "lights_glass" || technique == "light_glass";
  const bool is_lamp_glass = is_detail_glass || is_lights_gls || is_lamp_glass_part_name(part_name_l) ||
                             technique == "lights_glass" || technique == "light_glass" || technique == "red_glass";
  if (!is_lamp_glass) return;

  float c[3] = {0.55f, 0.58f, 0.60f};
  if (is_detail_glass) {
    const std::string_view hue = technique.substr(13);
    if (starts_with_sv(hue, "red")) {
      c[0] = 0.22f;
      c[1] = 0.006f;
      c[2] = 0.005f;
    } else if (starts_with_sv(hue, "amber")) {
      c[0] = 0.60f;
      c[1] = 0.22f;
      c[2] = 0.01f;
    }
  } else if (technique == "red_glass") {
    c[0] = 0.22f;
    c[1] = 0.006f;
    c[2] = 0.005f;
  }

  flags |= kFlagCover;
  is_cover = true;
  std::memcpy(push.tint, c, sizeof c);
  if (is_lights_gls || is_detail_glass) {
    const cars::LampGlassParams lg = resolve_lights_gls_params(technique, overrides);
    push.params[3] = std::clamp(lg.glass_max_opacity, 0.80f, 0.94f);
    push.tint[3] = std::clamp(lg.paint_scale, 0.10f, 1.50f);
  }
}

bool is_flat_interior_technique(std::string_view technique, bool is_v11_profile) {
  std::string base_name(technique);
  if (starts_with_sv(base_name, "cockpit_")) base_name.erase(0, 8);
  while (!base_name.empty() && std::isdigit(static_cast<unsigned char>(base_name.back()))) base_name.pop_back();
  // Retail shaders_v16 [348] PS & shaders_v11 [73] PS both sample CockpitInteriorHiSampler
  // (interior_lod0.xds) for cockpit_solid/solid; only FM3 v11 headliner is flat-colored.
  return is_v11_profile && (base_name == "headliner" || base_name == "suede_headliner");
}

void configure_interior_draw(std::string_view technique, const cars::CarShaderOverrides& overrides, float& submat_id,
                             ShowroomPush& push, const cars::ShaderSettingsSet* settings) {
  std::string base_name(technique);
  if (starts_with_sv(base_name, "cockpit_")) base_name.erase(0, 8);
  else if (starts_with_sv(base_name, "engine_"))
    base_name.erase(0, 7);
  while (!base_name.empty() && std::isdigit(static_cast<unsigned char>(base_name.back()))) base_name.pop_back();

  const bool is_v11 = (settings && settings->is_v11_shader_profile);
  if (base_name == "metal" || base_name == "smooth_metal" || base_name == "brushed_metal" ||
      base_name == "bump_metal") {
    submat_id = 5.0f;
  } else if (base_name == "wood") {
    submat_id = 19.0f;
  } else if (base_name == "leather" || base_name == "bump_leather") {
    submat_id = 21.0f;
  } else if (base_name == "stitching" || base_name == "bump_stitching") {
    submat_id = 22.0f;
  } else if (base_name == "reflector" || technique == "reflector") {
    // Retail Shared.zip/ShaderSettings/Normal.xml <cockpit_reflector>:
    // FresnelIndex = 3.50, FresnelScalar = 0.20, PaintScale = 0.50 (sky-blue cubemap reflection).
    submat_id = 31.0f;
  } else if (base_name == "cloth" || base_name == "tiling_cloth" || base_name == "suede" || base_name == "headliner" ||
             base_name == "suede_headliner" || base_name == "solid" || base_name == "mottled" ||
             base_name == "rubber") {
    submat_id = 23.0f;
    if (!is_v11 && (base_name == "headliner" || base_name == "suede_headliner")) {
      // Retail FM4 cockpit_headliner (live Xenos Draw #412): flat linear sRGB_to_linear(CockpitHeadlinerColor)
      // passed via unused kInterior push.params[3] (submat stays 23 so FH1/FH2/FM3 stay untouched).
      std::array<float, 3> col =
          settings ? settings->cockpit_headliner_color : std::array<float, 3>{0.24f, 0.24f, 0.24f};
      if (overrides.has_cockpit_headliner_color) col = overrides.cockpit_headliner_color;
      auto srgb_to_lin = [](float v) {
        v = std::clamp(v, 0.0f, 1.0f);
        return (v <= 0.04045f) ? (v / 12.92f) : std::pow((v + 0.055f) / 1.055f, 2.4f);
      };
      const float lin_avg = (srgb_to_lin(col[0]) + srgb_to_lin(col[1]) + srgb_to_lin(col[2])) / 3.0f;
      push.params[3] = std::clamp(lin_avg, 0.005f, 1.0f);
    }
  } else if (is_v11 && base_name == "plastic") {
    // Retail FM3 Normal.xml <cockpit_plastic>: MinShadowValue = 1.50 (disables VSM self-shadowing).
    submat_id = 33.0f;
  }

  // Flat-colour retail techniques (only FM3 v11 headliner omits interior_lod0.xds).
  if (settings && settings->is_v11_shader_profile && (base_name == "headliner" || base_name == "suede_headliner")) {
    std::array<float, 3> col = settings->cockpit_headliner_color;
    if (overrides.has_cockpit_headliner_color) col = overrides.cockpit_headliner_color;
    push.tint[0] = std::clamp(col[0], 0.01f, 1.0f);
    push.tint[1] = std::clamp(col[1], 0.01f, 1.0f);
    push.tint[2] = std::clamp(col[2], 0.01f, 1.0f);
    push.tint[3] = 0.50f;
    return;
  }

  // Retail Shared.zip/ShaderSettings/Normal.xml exact PaintScale / CockpitPaintScale defaults:
  // FM3 shaders_v11 cockpit_bump_plastic / cockpit_leather / cockpit_plastic sample interior_lod0 at 1.0x;
  // FH1/FH2 shaders_v16 default to 0.50x (0.30x bump_plastic).
  float k = is_v11 ? 1.00f : 0.50f;
  bool has_tech_scale = false;
  if (base_name == "bump_leather" && overrides.has_cockpit_bump_leather_scale) {
    k = std::clamp(overrides.cockpit_bump_leather_scale, 0.02f, 1.35f);
    has_tech_scale = true;
  } else if (base_name == "bump_plastic" && overrides.has_cockpit_bump_plastic_scale) {
    k = std::clamp(overrides.cockpit_bump_plastic_scale, 0.02f, 1.35f);
    has_tech_scale = true;
  } else if (base_name == "leather" && overrides.has_cockpit_leather_scale) {
    k = std::clamp(overrides.cockpit_leather_scale, 0.02f, 1.35f);
    has_tech_scale = true;
  } else if (base_name == "plastic" && overrides.has_cockpit_plastic_scale) {
    k = std::clamp(overrides.cockpit_plastic_scale, 0.02f, 1.35f);
    has_tech_scale = true;
  } else if (base_name == "mottled") {
    k = 0.35f;
  } else if (base_name == "bump_plastic") {
    k = is_v11 ? 1.00f : 0.30f;
  } else if (base_name == "wood") {
    k = 0.25f;
  } else if (base_name == "metal") {
    if (overrides.has_cockpit_metal_scale) {
      k = std::clamp(overrides.cockpit_metal_scale, 0.001f, 1.50f);
      has_tech_scale = true;
    } else if (settings && settings->has_cockpit_metal_scale) {
      k = std::clamp(settings->cockpit_metal_scale, 0.001f, 1.50f);
    } else {
      // Retail FH1/FH2 Shared.zip/ShaderSettings/Normal.xml <cockpit_metal>: PaintScale = 0.00200.
      k = 0.002f;
    }
  } else if (base_name == "smooth_metal" || base_name == "brushed_metal" || base_name == "anodized_aluminum") {
    k = 1.00f;
  } else if (technique == "badge") {
    k = 0.72f;
  } else if (technique == "reflector" || base_name == "reflector") {
    // Retail Shared.zip/ShaderSettings/Normal.xml <cockpit_reflector>: PaintScale = 0.50000.
    k = 0.50f;
  }

  if (!has_tech_scale && overrides.has_interior_final_scale) {
    k *= std::clamp(overrides.interior_final_scale, 0.12f, 1.35f);
  }
  push.tint[0] = push.tint[1] = push.tint[2] = k;
  float nm_scale = 0.50f;
  if (base_name == "bump_leather")
    nm_scale = overrides.cockpit_bump_leather_normal_scale;
  else if (base_name == "bump_plastic")
    nm_scale = overrides.cockpit_bump_plastic_normal_scale;
  else if (base_name == "bump_stitching" || base_name == "stitching")
    nm_scale = overrides.cockpit_bump_stitching_normal_scale;
  else if (base_name == "leather" || base_name == "plastic")
    nm_scale = 0.50f;
  push.tint[3] = std::clamp(nm_scale, 0.10f, 4.0f);
}

void configure_opaque_draw(std::string_view technique, std::string_view part_name_l,
                           const cars::CarShaderOverrides& overrides, uint32_t& flags, float& submat_id,
                           ShowroomPush& push, const cars::ShaderSettingsSet* settings) {
  if (technique == "badge" || technique == "liverybadge" || ends_with_sv(technique, "_alpha")) {
    flags |= kFlagCutout;
  }
  if (technique == "race_kit_red" || technique == "racekit_red") {
    submat_id = 29.0f;
  } else if (technique == "emblem" || starts_with_sv(technique, "emblem")) {
    flags |= kFlagCutout;
    submat_id = 26.0f;
  } else if (technique == "misc" || technique == "misc2" || technique == "misc_no_env") {
    submat_id = 27.0f;
    cars::MiscShaderParams m = (settings && settings->has_misc) ? settings->misc : cars::MiscShaderParams{};
    if (overrides.has_misc) m = cars::merge_misc_shader_params(m, overrides.misc);
    push.tint[0] = std::clamp(m.paint_scale, 0.02f, 2.0f);
    push.tint[1] = std::clamp(m.specular_amount, 0.0f, 4.0f);
    push.tint[2] = std::clamp(m.specular_power, 1.0f, 128.0f);
    push.tint[3] = (technique == "misc_no_env") ? 0.0f : std::clamp(m.fresnel_scalar, 0.0f, 1.0f);
    push.params[3] = std::clamp(m.fresnel_index, 1.01f, 3.0f);
  } else if (technique == "matte_colors" || technique == "matt_colors" || technique == "matte" ||
             technique == "dullplastic" || technique == "dull_plastic" || technique == "matte_plastic" ||
             technique == "plastic2") {
    submat_id = 28.0f;
    if (technique == "matte_colors" && overrides.has_matte_paint_scale) {
      const float ms = std::clamp(overrides.matte_paint_scale, 0.02f, 1.50f);
      push.tint[0] = push.tint[1] = push.tint[2] = ms;
    } else if (technique == "plastic2") {
      if (overrides.has_plastic2_paint_scale) {
        const float ps = std::clamp(overrides.plastic2_paint_scale, 0.02f, 1.50f);
        push.tint[0] = push.tint[1] = push.tint[2] = ps;
      } else if (settings && settings->has_plastic2_paint_scale) {
        const float ps = std::clamp(settings->plastic2_paint_scale, 0.02f, 1.50f);
        push.tint[0] = push.tint[1] = push.tint[2] = ps;
      }
    }
  } else if (technique == "black_glass") {
    submat_id = 30.0f;
  } else if (settings && settings->is_v11_shader_profile && technique == "weatherstrip") {
    // Retail FM3 Normal.xml <weatherstrip> + shaders_v11::weatherstrip/p0 ([55] PS):
    // PaintColor=(0.20), PaintScale=1.0, SpecularAmount=0.60, SpecularColor=(0.70), SpecularPower=7.51.
    submat_id = 33.0f;
    push.tint[0] = push.tint[1] = push.tint[2] = 0.20f;
    push.tint[3] = 0.42f;
    push.params[3] = 7.51f;
  } else if (settings && settings->is_v11_shader_profile &&
             (technique == "rubber_trim" || technique == "rubber_trim_2")) {
    // Retail FM3 Normal.xml <rubber_trim> + shaders_v11::rubber_trim/p0 ([56] PS):
    // PaintColor=(0.15), PaintScale=0.75 -> 0.1125, SpecularAmount=1.0, SpecularColor=(0.50), SpecularPower=10.0.
    submat_id = 34.0f;
    push.tint[0] = push.tint[1] = push.tint[2] = 0.1125f;
    push.tint[3] = 0.50f;
    push.params[3] = 10.0f;
  } else if (technique == "undercarriage" || technique == "underbody" || technique == "bottom" ||
             technique == "bottom_2" || technique == "chassis" || technique == "frame" || technique == "black" ||
             technique == "black_noocclude" || technique == "black_no_env" || technique == "rubber_trim" ||
             technique == "rubber_trim_2" || technique == "weatherstrip" ||
             part_name_l.find("undercarriage") != std::string_view::npos ||
             part_name_l.find("underbody") != std::string_view::npos ||
             part_name_l.find("bumper_frame") != std::string_view::npos ||
             part_name_l.find("radiator") != std::string_view::npos ||
             part_name_l.find("chassis") != std::string_view::npos ||
             part_name_l.find("engine_bay") != std::string_view::npos) {
    submat_id = 18.0f;
  }
}

void configure_lamp_draw(std::string_view technique, const cars::CarShaderOverrides& overrides, float& submat_id,
                         ShowroomPush& push) {
  if (technique == "head_light") {
    submat_id = 32.0f;
  } else if (technique == "textured_reflector") {
    // Retail shaders_v16 [369] + Shared Normal.xml <textured_reflector>: PaintScale=0.30, CubeScale=0.90.
    submat_id = 34.0f;
    push.params[3] =
        std::clamp(overrides.has_textured_reflector_scale ? overrides.textured_reflector_scale : 0.30f, 0.05f, 1.50f);
  } else if (starts_with_sv(technique, "drl")) {
    // Retail shaders_v16 [392] <drlwhite> et al.: LightsSampler.a masks LED emission; LightsSampler.rgb tints env.
    submat_id = 35.0f;
    push.params[3] = 0.30f;
  }
}

void apply_lamp_emission(drive::LampChannel channel, const drive::LampShaderVectors& vectors,
                         const drive::LampColorTable& colors, ShowroomPush& push) {
  if (channel == drive::LampChannel::kNone) return;
  const auto rgb = drive::evaluate_lamp_emission(channel, vectors, colors);
  if (rgb[0] > 1e-4f || rgb[1] > 1e-4f || rgb[2] > 1e-4f) {
    push.tint[0] = rgb[0];
    push.tint[1] = rgb[1];
    push.tint[2] = rgb[2];
    push.params[1] = float(uint32_t(std::lround(push.params[1])) | kFlagLampEmissive);
  }
}

}  // namespace carview
