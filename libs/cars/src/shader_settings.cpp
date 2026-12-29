#include "cars/shader_settings.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>

#include "cars/util.h"
#include "fh1data/archive.h"
#include "shift/core/string_utils.h"

namespace cars {
namespace {

bool is_tag_delim(char c) {
  return c == '>' || c == '/' || std::isspace(static_cast<unsigned char>(c));
}

// Extracts `<technique>...</technique>` (case-insensitive) from `xml`, returning
// empty string_view when absent.
std::string_view find_technique_block(std::string_view xml, std::string_view xml_low, std::string_view technique) {
  const std::string tech_l = shift::core::lower_ascii(technique);
  const std::string open_prefix = "<" + tech_l;
  const std::string close_tag = "</" + tech_l + ">";
  size_t pos = 0;
  while ((pos = xml_low.find(open_prefix, pos)) != std::string_view::npos) {
    const size_t after = pos + open_prefix.size();
    if (after < xml_low.size() && is_tag_delim(xml_low[after])) {
      const size_t open_end = xml_low.find('>', after);
      if (open_end == std::string_view::npos) return {};
      if (open_end > after && xml_low[open_end - 1] == '/') {
        pos = open_end + 1;
        continue;
      }
      const size_t close_pos = xml_low.find(close_tag, open_end + 1);
      if (close_pos == std::string_view::npos) return {};
      return xml.substr(open_end + 1, close_pos - (open_end + 1));
    }
    pos = after;
  }
  return {};
}

// Finds `<Tag ...>` (exact tag name match, case-insensitive) inside `block` and
// returns the attribute slice between `<Tag` and `>`.
std::string_view find_tag_attrs(std::string_view block, std::string_view block_low, std::string_view tag) {
  const std::string open_prefix = "<" + shift::core::lower_ascii(tag);
  size_t pos = 0;
  while ((pos = block_low.find(open_prefix, pos)) != std::string_view::npos) {
    const size_t after = pos + open_prefix.size();
    if (after < block_low.size() && is_tag_delim(block_low[after])) {
      const size_t end = block_low.find('>', after);
      if (end == std::string_view::npos) return {};
      return block.substr(after, end - after);
    }
    pos = after;
  }
  return {};
}

bool read_float_attr(std::string_view attrs, std::string_view attr_name, float& out) {
  const std::string attrs_low = shift::core::lower_ascii(attrs);
  const std::string key = shift::core::lower_ascii(attr_name) + "=\"";
  size_t pos = 0;
  while ((pos = attrs_low.find(key, pos)) != std::string::npos) {
    if (pos == 0 || std::isspace(static_cast<unsigned char>(attrs_low[pos - 1]))) {
      const size_t vs = pos + key.size();
      const size_t ve = attrs.find('"', vs);
      if (ve == std::string_view::npos) return false;
      std::string num(attrs.substr(vs, ve - vs));
      char* stop = nullptr;
      const float parsed = std::strtof(num.c_str(), &stop);
      if (stop != num.c_str()) {
        out = parsed;
        return true;
      }
      return false;
    }
    pos += 1;
  }
  return false;
}

bool find_tag_value(std::string_view block, std::string_view block_low, std::string_view tag, float& out) {
  const std::string_view attrs = find_tag_attrs(block, block_low, tag);
  if (attrs.empty()) return false;
  return read_float_attr(attrs, "value", out);
}

bool find_tag_rgb(std::string_view block, std::string_view block_low, std::string_view tag,
                  std::array<float, 3>& out) {
  const std::string_view attrs = find_tag_attrs(block, block_low, tag);
  if (attrs.empty()) return false;
  float r = out[0], g = out[1], b = out[2];
  bool ok = false;
  if (read_float_attr(attrs, "r", r) && read_float_attr(attrs, "g", g) && read_float_attr(attrs, "b", b)) {
    out = {r, g, b};
    ok = true;
  } else if (read_float_attr(attrs, "x", r) && read_float_attr(attrs, "y", g) && read_float_attr(attrs, "z", b)) {
    out = {r, g, b};
    ok = true;
  }
  return ok;
}

bool find_tag_scalar(std::string_view block, std::string_view block_low, std::string_view tag, float& out) {
  if (find_tag_value(block, block_low, tag, out)) return std::isfinite(out);
  std::array<float, 3> rgb{out, out, out};
  if (find_tag_rgb(block, block_low, tag, rgb)) {
    const float avg = (rgb[0] + rgb[1] + rgb[2]) / 3.0f;
    if (std::isfinite(avg)) {
      out = avg;
      return true;
    }
  }
  return false;
}

bool parse_technique_scalar(std::string_view xml, std::string_view xml_low, std::string_view technique,
                            std::initializer_list<std::string_view> tags, float& out) {
  const std::string_view blk = find_technique_block(xml, xml_low, technique);
  if (blk.empty()) return false;
  const std::string blk_low = shift::core::lower_ascii(blk);
  for (std::string_view tag : tags) {
    float val = out;
    if (find_tag_scalar(blk, blk_low, tag, val) && std::isfinite(val) && val > 0.0f) {
      out = val;
      return true;
    }
  }
  return false;
}

bool parse_lamp_glass_block(std::string_view xml, std::string_view xml_low, std::string_view technique,
                            LampGlassParams& out) {
  const std::string_view blk = find_technique_block(xml, xml_low, technique);
  if (blk.empty()) return false;
  const std::string blk_low = shift::core::lower_ascii(blk);
  bool any = false;
  float val = 0.0f;
  if (find_tag_scalar(blk, blk_low, "GlassMaxOpacity", val) && std::isfinite(val) && val > 0.0f) {
    out.glass_max_opacity = val;
    any = true;
  }
  if (find_tag_scalar(blk, blk_low, "PaintScale", val) && std::isfinite(val) && val > 0.0f) {
    out.paint_scale = val;
    any = true;
  }
  if (any) out.has_override = true;
  return any;
}

bool parse_finish_block(std::string_view scope, ShaderFinishParams& out) {
  const std::string scope_low = shift::core::lower_ascii(scope);
  bool any = false;
  any |= find_tag_value(scope, scope_low, "SpecularCubeScalar", out.specular_cube_scalar);
  any |= find_tag_value(scope, scope_low, "PaintScale", out.paint_scale);
  any |= find_tag_value(scope, scope_low, "SpecularAmount", out.spec_amount);
  any |= find_tag_value(scope, scope_low, "SpecularPower", out.spec_power);
  any |= find_tag_value(scope, scope_low, "SpecularAmount2", out.spec_amount2);
  any |= find_tag_value(scope, scope_low, "SpecularPower2", out.spec_power2);
  any |= find_tag_value(scope, scope_low, "SpecularAmount3", out.spec_amount3);
  any |= find_tag_value(scope, scope_low, "SpecularPower3", out.spec_power3);
  any |= find_tag_value(scope, scope_low, "FresnelIndex", out.fresnel_index);
  any |= find_tag_value(scope, scope_low, "FresnelScalar", out.fresnel_scalar);
  any |= find_tag_rgb(scope, scope_low, "MetalColor", out.metal_color);
  any |= find_tag_value(scope, scope_low, "MetalPower", out.metal_power);
  any |= find_tag_value(scope, scope_low, "MetalBias", out.metal_bias);
  any |= find_tag_value(scope, scope_low, "MetalScale", out.metal_scale);
  any |= find_tag_value(scope, scope_low, "GaugeEmissiveScale", out.gauge_emissive_scale);
  any |= find_tag_value(scope, scope_low, "MinShadowValue", out.min_shadow_value);
  any |= find_tag_rgb(scope, scope_low, "TwoToneColor", out.two_tone_color);
  any |= find_tag_value(scope, scope_low, "TwoTonePower", out.two_tone_power);
  any |= find_tag_value(scope, scope_low, "TwoToneBias", out.two_tone_bias);
  any |= find_tag_value(scope, scope_low, "TwoToneScale", out.two_tone_scale);
  return any;
}

bool parse_gauge_emissive_scale(std::string_view xml, float& out) {
  const std::string xml_low = shift::core::lower_ascii(xml);
  for (std::string_view tech : {"gauge_emissive", "cockpit_gauge_emissive", "cockpit_gauge_needle", "gauge_needle"}) {
    const std::string_view blk = find_technique_block(xml, xml_low, tech);
    if (!blk.empty()) {
      const std::string blk_low = shift::core::lower_ascii(blk);
      if (find_tag_value(blk, blk_low, "GaugeEmissiveScale", out)) return true;
    }
  }
  return find_tag_value(xml, xml_low, "GaugeEmissiveScale", out);
}

bool read_text_file(const std::filesystem::path& path, std::string& out) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) return false;
  const std::streamoff len = in.tellg();
  if (len <= 0) return false;
  in.seekg(0);
  out.resize(static_cast<size_t>(len));
  return bool(in.read(out.data(), len));
}

bool parse_misc_shader_block(std::string_view xml, std::string_view xml_low, MiscShaderParams& out) {
  const std::string_view blk = find_technique_block(xml, xml_low, "misc");
  if (blk.empty()) return false;
  const std::string blk_low = shift::core::lower_ascii(blk);
  bool any = false;
  float v = 0.0f;
  if (find_tag_scalar(blk, blk_low, "PaintScale", v) && std::isfinite(v) && v >= 0.0f) {
    out.paint_scale = v, out.mask |= MiscShaderParams::kPaintScale, any = true;
  }
  if (find_tag_scalar(blk, blk_low, "SpecularAmount", v) && std::isfinite(v) && v >= 0.0f) {
    out.specular_amount = v, out.mask |= MiscShaderParams::kSpecularAmount, any = true;
  }
  if (find_tag_scalar(blk, blk_low, "SpecularPower", v) && std::isfinite(v) && v > 0.0f) {
    out.specular_power = v, out.mask |= MiscShaderParams::kSpecularPower, any = true;
  }
  if (find_tag_scalar(blk, blk_low, "FresnelIndex", v) && std::isfinite(v) && v > 1.0f) {
    out.fresnel_index = v, out.mask |= MiscShaderParams::kFresnelIndex, any = true;
  }
  if (find_tag_scalar(blk, blk_low, "FresnelScalar", v) && std::isfinite(v) && v >= 0.0f) {
    out.fresnel_scalar = v, out.mask |= MiscShaderParams::kFresnelScalar, any = true;
  }
  return any;
}

}  // namespace

const char* paint_finish_name(PaintFinish f) {
  switch (f) {
    case PaintFinish::kNormal: return "NORMAL GLOSS";
    case PaintFinish::kMetallic: return "METALLIC FLAKE";
    case PaintFinish::kMatte: return "MATTE";
    case PaintFinish::kTwoTone: return "TWO-TONE PEARL";
    case PaintFinish::kChrome: return "CHROME";
    case PaintFinish::kCarbon: return "CARBON FIBER";
    case PaintFinish::kWood: return "WOOD GRAIN";
    case PaintFinish::kCamo: return "CAMOUFLAGE";
    default: return "NORMAL";
  }
}

bool parse_shader_settings_xml_technique(std::string_view xml, std::string_view technique, ShaderFinishParams& out) {
  const std::string xml_low = shift::core::lower_ascii(xml);
  const std::string_view blk = find_technique_block(xml, xml_low, technique);
  if (blk.empty()) return false;
  return parse_finish_block(blk, out);
}

bool parse_shader_settings_xml(std::string_view xml, ShaderFinishParams& out) {
  const std::string xml_low = shift::core::lower_ascii(xml);
  const std::string_view body_blk = find_technique_block(xml, xml_low, "body");
  const std::string_view scope = body_blk.empty() ? xml : body_blk;
  bool any = parse_finish_block(scope, out);
  float gauge_scale = out.gauge_emissive_scale;
  if (parse_gauge_emissive_scale(xml, gauge_scale)) {
    out.gauge_emissive_scale = gauge_scale;
    any = true;
  }
  return any;
}

bool parse_rim_shader_settings_xml(std::string_view xml, RimShaderParams& out) {
  const std::string xml_low = shift::core::lower_ascii(xml);
  std::string_view scope;
  for (std::string_view tech : {"rim_v2", "rim", "outer_rim"}) {
    scope = find_technique_block(xml, xml_low, tech);
    if (!scope.empty()) break;
  }
  if (scope.empty()) scope = xml;
  const std::string scope_low = shift::core::lower_ascii(scope);
  bool any = false;
  any |= find_tag_value(scope, scope_low, "FresnelIndex", out.fresnel_index);
  any |= find_tag_value(scope, scope_low, "FresnelScalar", out.fresnel_scalar);
  any |= find_tag_value(scope, scope_low, "CubeScale", out.cube_scale);
  any |= find_tag_value(scope, scope_low, "SpecularCubeScalar", out.cube_scale);
  any |= find_tag_rgb(scope, scope_low, "TintColor", out.tint_color);
  if (any) out.has_override = true;
  return any;
}

bool parse_interior_final_scale_xml(std::string_view xml, float& out) {
  const std::string xml_low = shift::core::lower_ascii(xml);
  const std::string_view blk = find_technique_block(xml, xml_low, "interior");
  if (blk.empty()) return false;
  const std::string blk_low = shift::core::lower_ascii(blk);
  float val = out;
  std::array<float, 3> rgb{out, out, out};
  if (find_tag_rgb(blk, blk_low, "FinalScale", rgb)) {
    val = (rgb[0] + rgb[1] + rgb[2]) / 3.0f;
  } else if (!find_tag_value(blk, blk_low, "FinalScale", val)) {
    return false;
  }
  if (!std::isfinite(val) || val <= 0.0f) return false;
  out = val;
  return true;
}

bool parse_car_shader_settings_xml(std::string_view xml, CarShaderOverrides& out) {
  const std::string xml_low = shift::core::lower_ascii(xml);
  bool any = false;
  float val = out.gauge_emissive_scale;
  if (parse_gauge_emissive_scale(xml, val)) {
    out.gauge_emissive_scale = val;
    out.has_gauge_emissive_override = true;
    any = true;
  }
  if (parse_technique_scalar(xml, xml_low, "cockpit_gauge_needle", {"GaugeEmissiveScale"},
                             out.gauge_needle_emissive_scale) ||
      parse_technique_scalar(xml, xml_low, "gauge_needle", {"GaugeEmissiveScale"}, out.gauge_needle_emissive_scale)) {
    out.has_gauge_needle_emissive_scale = true;
    any = true;
  }
  val = out.interior_final_scale;
  if (parse_interior_final_scale_xml(xml, val)) {
    out.interior_final_scale = val;
    out.has_interior_final_scale = true;
    any = true;
  }
  if (parse_technique_scalar(xml, xml_low, "matte_colors", {"PaintScale"}, out.matte_paint_scale)) {
    out.has_matte_paint_scale = true;
    any = true;
  }
  if (parse_technique_scalar(xml, xml_low, "cockpit_leather", {"PaintScale", "CockpitPaintScale"},
                             out.cockpit_leather_scale)) {
    out.has_cockpit_leather_scale = true;
    any = true;
  }
  if (parse_technique_scalar(xml, xml_low, "cockpit_plastic",
                             {"CockpitPlasticPaintScale", "PaintScale", "CockpitPaintScale"},
                             out.cockpit_plastic_scale)) {
    out.has_cockpit_plastic_scale = true;
    any = true;
  }
  if (parse_technique_scalar(xml, xml_low, "cockpit_bump_leather", {"CockpitPaintScale", "PaintScale"},
                             out.cockpit_bump_leather_scale)) {
    out.has_cockpit_bump_leather_scale = true;
    any = true;
  }
  if (parse_technique_scalar(xml, xml_low, "cockpit_bump_plastic",
                             {"CockpitPaintScale", "CockpitPlasticPaintScale", "PaintScale"},
                             out.cockpit_bump_plastic_scale) ||
      parse_technique_scalar(xml, xml_low, "cockpit_bump_plastic2",
                             {"CockpitPaintScale", "CockpitPlasticPaintScale", "PaintScale"},
                             out.cockpit_bump_plastic_scale)) {
    out.has_cockpit_bump_plastic_scale = true;
    any = true;
  }
  if (parse_technique_scalar(xml, xml_low, "cockpit_metal", {"PaintScale", "CockpitPaintScale"},
                             out.cockpit_metal_scale)) {
    out.has_cockpit_metal_scale = true;
    any = true;
  }
  if (const std::string_view hblk = find_technique_block(xml, xml_low, "cockpit_headliner"); !hblk.empty()) {
    const std::string h_low = shift::core::lower_ascii(hblk);
    std::array<float, 3> rgb = out.cockpit_headliner_color;
    if (find_tag_rgb(hblk, h_low, "CockpitHeadlinerColor", rgb)) {
      out.cockpit_headliner_color = rgb;
      out.has_cockpit_headliner_color = true;
      any = true;
    }
  }
  any |= parse_technique_scalar(xml, xml_low, "cockpit_bump_leather", {"CockpitBumpScale"},
                                out.cockpit_bump_leather_normal_scale);
  any |= parse_technique_scalar(xml, xml_low, "cockpit_bump_leather2", {"CockpitBumpScale"},
                                out.cockpit_bump_leather_normal_scale);
  any |= parse_technique_scalar(xml, xml_low, "cockpit_bump_plastic", {"CockpitBumpScale"},
                                out.cockpit_bump_plastic_normal_scale);
  any |= parse_technique_scalar(xml, xml_low, "cockpit_bump_plastic2", {"CockpitBumpScale"},
                                out.cockpit_bump_plastic_normal_scale);
  any |= parse_technique_scalar(xml, xml_low, "cockpit_bump_stitching", {"CockpitBumpScale"},
                                out.cockpit_bump_stitching_normal_scale);
  any |= parse_technique_scalar(xml, xml_low, "chrome", {"ChromeDiffuseScale"}, out.chrome_diffuse_scale);
  any |= parse_technique_scalar(xml, xml_low, "chrome", {"CubeScale", "SpecularCubeScalar"}, out.chrome_cube_scale);
  any |= parse_technique_scalar(xml, xml_low, "carbon_fiber", {"CarbonFiberScale"}, out.carbon_fiber_scale);
  any |= parse_technique_scalar(xml, xml_low, "caliper", {"PaintScale"}, out.caliper_paint_scale);
  any |= parse_technique_scalar(xml, xml_low, "frontwindow", {"GlassMaxOpacity"}, out.glass_max_opacity);
  any |= parse_technique_scalar(xml, xml_low, "window", {"GlassMaxOpacity"}, out.glass_max_opacity);
  any |= parse_technique_scalar(xml, xml_low, "glass", {"GlassMaxOpacity"}, out.glass_max_opacity);
  any |= parse_technique_scalar(xml, xml_low, "frontwindow", {"FresnelIndex"}, out.glass_fresnel_index);
  any |= parse_technique_scalar(xml, xml_low, "glass", {"FresnelIndex"}, out.glass_fresnel_index);
  any |= parse_technique_scalar(xml, xml_low, "frontwindow", {"WindshieldReflectionScale"},
                                out.windshield_reflection_scale);
  any |= parse_technique_scalar(xml, xml_low, "textured_reflector", {"PaintScale", "ReflectionScale"},
                                out.textured_reflector_scale);
  if (const std::string_view gblk = find_technique_block(xml, xml_low, "glass"); !gblk.empty()) {
    const std::string g_low = shift::core::lower_ascii(gblk);
    std::array<float, 3> rgb{out.glass_color[0], out.glass_color[1], out.glass_color[2]};
    if (find_tag_rgb(gblk, g_low, "GlassColor", rgb)) {
      out.glass_color[0] = rgb[0];
      out.glass_color[1] = rgb[1];
      out.glass_color[2] = rgb[2];
      any = true;
    }
  }
  if (const std::string_view lgblk = find_technique_block(xml, xml_low, "lights_glass"); !lgblk.empty()) {
    const std::string lg_low = shift::core::lower_ascii(lgblk);
    std::array<float, 3> rgb{out.lights_glass_color[0], out.lights_glass_color[1], out.lights_glass_color[2]};
    if (find_tag_rgb(lgblk, lg_low, "GlassColor", rgb)) {
      out.lights_glass_color[0] = rgb[0];
      out.lights_glass_color[1] = rgb[1];
      out.lights_glass_color[2] = rgb[2];
      any = true;
    }
  }
  any |= parse_lamp_glass_block(xml, xml_low, "lights_glass", out.lights_glass);
  any |= parse_lamp_glass_block(xml, xml_low, "lights_gls_noemit", out.lights_gls_noemit);
  any |= parse_lamp_glass_block(xml, xml_low, "lights_gls_taillight2S", out.lights_gls_taillight2s);
  any |= parse_lamp_glass_block(xml, xml_low, "lights_gls_tail_light", out.lights_gls_tail_light);
  any |= parse_lamp_glass_block(xml, xml_low, "lights_gls_reverse_light", out.lights_gls_reverse_light);
  any |= parse_lamp_glass_block(xml, xml_low, "lights_gls_indicator_left", out.lights_gls_indicator_left);
  any |= parse_lamp_glass_block(xml, xml_low, "lights_gls_indicator_right", out.lights_gls_indicator_right);
  any |= parse_lamp_glass_block(xml, xml_low, "lights_gls_oldhead", out.lights_gls_oldhead);
  any |= parse_lamp_glass_block(xml, xml_low, "lights_gls_taillightst", out.lights_gls_taillightst);
  if (parse_misc_shader_block(xml, xml_low, out.misc)) out.has_misc = true, any = true;
  if (any) out.loaded_any = true;
  return any;
}

bool parse_normal_cockpit_settings_xml(std::string_view xml, ShaderSettingsSet& out) {
  if (xml.empty()) return false;
  const std::string xml_low = shift::core::lower_ascii(xml);
  bool any = false;
  if (const std::string_view mblk = find_technique_block(xml, xml_low, "cockpit_metal"); !mblk.empty()) {
    const std::string m_low = shift::core::lower_ascii(mblk);
    float val = 1.0f;
    if (find_tag_scalar(mblk, m_low, "PaintScale", val) && std::isfinite(val) && val > 0.0f) {
      out.cockpit_metal_scale = val;
    } else {
      // Retail v11 (FM3) Normal.xml defines <cockpit_metal> without PaintScale (implicit 1.0).
      out.cockpit_metal_scale = 1.0f;
      out.is_v11_shader_profile = true;
    }
    out.has_cockpit_metal_scale = true;
    any = true;
  }
  if (const std::string_view hblk = find_technique_block(xml, xml_low, "cockpit_headliner"); !hblk.empty()) {
    const std::string h_low = shift::core::lower_ascii(hblk);
    std::array<float, 3> rgb = out.cockpit_headliner_color;
    if (find_tag_rgb(hblk, h_low, "CockpitHeadlinerColor", rgb)) {
      out.cockpit_headliner_color = rgb;
      any = true;
    }
  }
  if (const std::string_view pblk = find_technique_block(xml, xml_low, "plastic2"); !pblk.empty()) {
    const std::string p_low = shift::core::lower_ascii(pblk);
    float val = out.plastic2_paint_scale;
    if (find_tag_scalar(pblk, p_low, "PaintScale", val) && std::isfinite(val) && val > 0.0f) {
      out.plastic2_paint_scale = val;
      out.has_plastic2_paint_scale = true;
      any = true;
    }
  }
  if (parse_misc_shader_block(xml, xml_low, out.misc)) out.has_misc = true, any = true;
  return any;
}

bool load_shader_settings(const std::filesystem::path& shared_zip, ShaderSettingsSet& out, std::string* error) {
  out = ShaderSettingsSet{};
  // Sensible defaults matching FH1 Normal/Metallic/Matte profiles when XMLs are absent.
  out.normal.specular_cube_scalar = 1.0f;
  out.normal.paint_scale = 1.0f;
  out.normal.spec_amount2 = 3.0f;
  out.normal.spec_power2 = 12.0f;
  out.normal.spec_amount3 = 2.0f;
  out.normal.spec_power3 = 4.0f;
  out.normal.fresnel_index = 1.55f;
  out.normal.fresnel_scalar = 0.90f;
  out.normal.gauge_emissive_scale = 3.0f;

  out.metallic = out.normal;
  out.metallic.paint_scale = 0.5f;
  out.metallic.spec_amount2 = 7.0f;
  out.metallic.spec_power2 = 6.0f;
  out.metallic.spec_amount3 = 6.0f;
  out.metallic.spec_power3 = 4.0f;

  out.matte = out.normal;
  out.matte.specular_cube_scalar = 0.15f;
  out.matte.paint_scale = 0.85f;
  out.matte.spec_amount2 = 0.6f;
  out.matte.spec_power2 = 2.0f;
  out.matte.spec_amount3 = 0.3f;
  out.matte.spec_power3 = 1.5f;
  out.matte.fresnel_index = 1.0f;
  out.matte.fresnel_scalar = 0.0f;
  out.matte.metal_color = {1.0f, 1.0f, 1.0f};
  out.matte.metal_power = 0.7f;
  out.matte.metal_bias = 0.0f;
  out.matte.metal_scale = 0.06f;
  out.ui = out.normal;
  out.has_ui = false;

  namespace fs = std::filesystem;
  std::error_code ec;
  const bool is_dir = fs::is_directory(shared_zip, ec);
  std::unique_ptr<fh1::Archive> arch;
  if (!is_dir) {
    arch = fh1::Archive::open(shared_zip, error);
    if (!arch) return false;
  }

  auto read_member = [&](const char* rel, std::string& text) -> bool {
    if (is_dir) {
      return read_text_file(shared_zip / rel, text);
    }
    auto r = arch->read(rel);
    if (!r.ok()) return false;
    text.assign(reinterpret_cast<const char*>(r.data.data()), r.data.size());
    return true;
  };

  bool any = false;
  std::string xml;
  if (read_member("ShaderSettings/Normal.xml", xml)) {
    if (parse_shader_settings_xml(xml, out.normal)) {
      any = true;
      // Per SPEC-AUTOSHOW-PAINT, Metallic.xml, Matte.xml, and ui.xml are overlays over Normal.xml.
      out.metallic = out.normal;
      out.matte = out.normal;
      out.ui = out.normal;
      out.gauge_emissive_scale = out.normal.gauge_emissive_scale;
    }
    any |= parse_normal_cockpit_settings_xml(xml, out);
  }
  if (read_member("ShaderSettings/Metallic.xml", xml)) {
    any |= parse_shader_settings_xml(xml, out.metallic);
  }
  if (read_member("ShaderSettings/Matte.xml", xml)) {
    any |= parse_shader_settings_xml(xml, out.matte);
  }
  if (read_member("ShaderSettings/ui.xml", xml) || read_member("ShaderSettings/UI.xml", xml)) {
    if (parse_shader_settings_xml(xml, out.ui)) {
      out.has_ui = true;
      any = true;
    }
  }
  out.loaded_from_xml = any;
  return any;
}

const ShaderFinishParams* CarShaderOverrides::find_color_override(int sequence, int fallback_ordinal) const {
  if (color_overrides.empty()) return nullptr;
  if (auto it = color_overrides.find(sequence); it != color_overrides.end()) return &it->second;
  if (fallback_ordinal >= 0) {
    if (auto it = color_overrides.find(fallback_ordinal); it != color_overrides.end()) return &it->second;
  }
  // Support 0-based ColorShaderSettings0.xml when present.
  if (sequence >= 1 && color_overrides.count(0) > 0) {
    if (auto it = color_overrides.find(sequence - 1); it != color_overrides.end()) return &it->second;
  }
  // Sparse sequence ordinal fallback (e.g. car 1131 with gaps in ColorShaderSettings<N>.xml):
  // map 1-based ordinal index into the sorted present overrides, else nearest lower/first key.
  const int ord = (fallback_ordinal >= 1) ? fallback_ordinal : sequence;
  if (ord >= 1 && size_t(ord) <= color_overrides.size()) {
    auto it = color_overrides.begin();
    std::advance(it, ord - 1);
    return &it->second;
  }
  auto up = color_overrides.upper_bound(sequence);
  if (up != color_overrides.begin()) {
    --up;
    return &up->second;
  }
  return &color_overrides.begin()->second;
}

bool load_car_shader_overrides(const std::filesystem::path& car_archive_or_dir, CarShaderOverrides& out,
                               const ShaderFinishParams* base_finish, std::string* error,
                               const ShaderFinishParams* metallic_finish,
                               const std::map<int, bool>* metallic_by_seq) {
  out = CarShaderOverrides{};
  const ShaderFinishParams base = base_finish ? *base_finish : ShaderFinishParams{};
  out.gauge_emissive_scale = base.gauge_emissive_scale;

  namespace fs = std::filesystem;
  std::error_code ec;
  const bool is_dir = fs::is_directory(car_archive_or_dir, ec);
  std::unique_ptr<fh1::Archive> arch;
  if (!is_dir) {
    arch = fh1::Archive::open(car_archive_or_dir, error);
    if (!arch) return false;
  }

  auto process_xml = [&](const std::string& filename_lower, std::string_view xml) {
    if (filename_lower == "shadersettings.xml") {
      (void)parse_car_shader_settings_xml(xml, out);
      return;
    }
    if (filename_lower == "rimshadersettings.xml") {
      if (parse_rim_shader_settings_xml(xml, out.rim)) {
        out.loaded_any = true;
      }
      return;
    }
    if (filename_lower == "brakeshadersettings.xml") {
      ShaderFinishParams bp = base;
      bool parsed = false;
      for (std::string_view tech : {"caliper", "rotor", "brake", "body", "debugbody"}) {
        if (parse_shader_settings_xml_technique(xml, tech, bp)) {
          parsed = true;
          break;
        }
      }
      if (!parsed) parsed = parse_shader_settings_xml(xml, bp);
      if (parsed) {
        out.brake.params = bp;
        out.brake.has_override = true;
        out.loaded_any = true;
      }
      return;
    }
    // ColorShaderSettings0..256.xml (including sparse sequences such as car 1131).
    constexpr std::string_view kPrefix = "colorshadersettings";
    constexpr std::string_view kSuffix = ".xml";
    if (filename_lower.size() > kPrefix.size() + kSuffix.size() &&
        filename_lower.rfind(kPrefix, 0) == 0 &&
        filename_lower.compare(filename_lower.size() - kSuffix.size(), kSuffix.size(), kSuffix) == 0) {
      const std::string num_str =
          filename_lower.substr(kPrefix.size(), filename_lower.size() - kPrefix.size() - kSuffix.size());
      char* stop = nullptr;
      const long idx = std::strtol(num_str.c_str(), &stop, 10);
      if (stop == num_str.c_str() + num_str.size() && idx >= 0 && idx <= 256) {
        bool use_metallic = false;
        if (metallic_finish && metallic_by_seq) {
          if (auto mit = metallic_by_seq->find(int(idx)); mit != metallic_by_seq->end()) {
            use_metallic = mit->second;
          }
        }
        ShaderFinishParams fp = use_metallic ? *metallic_finish : base;
        if (parse_shader_settings_xml(xml, fp)) {
          out.color_overrides[int(idx)] = fp;
          out.loaded_any = true;
        }
      }
    }
  };

  if (is_dir) {
    for (const auto& entry : fs::directory_iterator(car_archive_or_dir, ec)) {
      if (!entry.is_regular_file(ec)) continue;
      const std::string fn = lower(entry.path().filename().string());
      if (fn.size() < 4 || fn.compare(fn.size() - 4, 4, ".xml") != 0) continue;
      std::string xml;
      if (read_text_file(entry.path(), xml)) process_xml(fn, xml);
    }
  } else {
    for (const auto& mem : arch->members()) {
      const std::string ln = lower(mem.name);
      if (ln.find('/') != std::string::npos) continue;
      if (ln.size() < 4 || ln.compare(ln.size() - 4, 4, ".xml") != 0) continue;
      auto r = arch->read(mem.name);
      if (!r.ok()) continue;
      process_xml(ln, std::string_view(reinterpret_cast<const char*>(r.data.data()), r.data.size()));
    }
  }
  return out.loaded_any;
}

bool query_special_colors(const PartsDb& db, std::vector<SpecialColorRow>& out, std::string* error) {
  out.clear();
  return db.each(
      "SELECT ID, DisplayName, Finish, PriColorValid, PriColorRGB, SecColorValid, SecColorRGB, "
      "TwoToneScale, TwoToneBias, TwoTonePower FROM List_SpecialColors ORDER BY ID",
      {},
      [&](sqlite3_stmt* st) {
        SpecialColorRow r;
        r.id = sqlite3_column_int64(st, 0);
        const auto* txt = sqlite3_column_text(st, 1);
        r.display_key = txt ? reinterpret_cast<const char*>(txt) : "";
        r.finish = sqlite3_column_int(st, 2);
        r.pri_valid = sqlite3_column_int(st, 3) != 0;
        r.pri_rgb = uint32_t(sqlite3_column_int64(st, 4)) & 0xFFFFFFu;
        r.sec_valid = sqlite3_column_int(st, 5) != 0;
        r.sec_rgb = uint32_t(sqlite3_column_int64(st, 6)) & 0xFFFFFFu;
        r.two_tone_scale = float(sqlite3_column_double(st, 7));
        r.two_tone_bias = float(sqlite3_column_double(st, 8));
        r.two_tone_power = float(sqlite3_column_double(st, 9));
        out.push_back(std::move(r));
      },
      error);
}

uint32_t hsv_to_rgb(float h, float s, float v) {
  h = h - std::floor(h);
  s = std::clamp(s, 0.0f, 1.0f);
  v = std::clamp(v, 0.0f, 1.0f);
  const float c = v * s;
  const float x = c * (1.0f - std::fabs(std::fmod(h * 6.0f, 2.0f) - 1.0f));
  const float m = v - c;
  float rf = 0, gf = 0, bf = 0;
  const int sector = int(h * 6.0f) % 6;
  switch (sector) {
    case 0: rf = c; gf = x; bf = 0; break;
    case 1: rf = x; gf = c; bf = 0; break;
    case 2: rf = 0; gf = c; bf = x; break;
    case 3: rf = 0; gf = x; bf = c; break;
    case 4: rf = x; gf = 0; bf = c; break;
    default: rf = c; gf = 0; bf = x; break;
  }
  const uint32_t r = uint32_t(std::clamp(std::lround((rf + m) * 255.0f), 0L, 255L));
  const uint32_t g = uint32_t(std::clamp(std::lround((gf + m) * 255.0f), 0L, 255L));
  const uint32_t b = uint32_t(std::clamp(std::lround((bf + m) * 255.0f), 0L, 255L));
  return (r << 16) | (g << 8) | b;
}

void rgb_to_hsv(uint32_t rgb, float& h, float& s, float& v) {
  const float r = float((rgb >> 16) & 0xFF) / 255.0f;
  const float g = float((rgb >> 8) & 0xFF) / 255.0f;
  const float b = float(rgb & 0xFF) / 255.0f;
  const float cmax = std::max({r, g, b});
  const float cmin = std::min({r, g, b});
  const float d = cmax - cmin;
  v = cmax;
  s = cmax > 1e-6f ? (d / cmax) : 0.0f;
  if (d < 1e-6f) {
    h = 0.0f;
  } else if (cmax == r) {
    h = std::fmod((g - b) / d + 6.0f, 6.0f) / 6.0f;
  } else if (cmax == g) {
    h = ((b - r) / d + 2.0f) / 6.0f;
  } else {
    h = ((r - g) / d + 4.0f) / 6.0f;
  }
}

}  // namespace cars
