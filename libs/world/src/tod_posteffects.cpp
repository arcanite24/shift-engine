// Xbox 360 FH2 Ribbon_00/TimeOfDay.xml <posteffects> parser and TimeOfDayA/B blender.
#include "world/tod_posteffects.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include "shift/core/string_utils.h"

namespace world {
namespace {

using shift::core::lower_ascii;

bool find_tag_attrs(std::string_view xml, std::string_view low_xml, std::string_view tag_low,
                    std::string_view& out_attrs) {
  const std::string needle = "<" + std::string(tag_low);
  size_t pos = 0;
  while ((pos = low_xml.find(needle, pos)) != std::string_view::npos) {
    const size_t after = pos + needle.size();
    if (after < low_xml.size() && !std::isspace(static_cast<unsigned char>(low_xml[after])) && low_xml[after] != '/' &&
        low_xml[after] != '>') {
      pos = after;
      continue;
    }
    const size_t gt = xml.find('>', after);
    if (gt == std::string_view::npos) return false;
    out_attrs = xml.substr(after, gt - after);
    return true;
  }
  return false;
}

bool read_attr_f(std::string_view attrs, std::string_view attr_low, float& dst) {
  const std::string low = lower_ascii(attrs);
  size_t p = 0;
  while ((p = low.find(attr_low, p)) != std::string::npos) {
    if (p > 0 && std::isalnum(static_cast<unsigned char>(low[p - 1]))) {
      p += attr_low.size();
      continue;
    }
    size_t q = p + attr_low.size();
    while (q < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[q]))) ++q;
    if (q >= attrs.size() || attrs[q] != '=') {
      p += attr_low.size();
      continue;
    }
    ++q;
    while (q < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[q]))) ++q;
    if (q >= attrs.size() || (attrs[q] != '"' && attrs[q] != '\'')) {
      p += attr_low.size();
      continue;
    }
    const char quote = attrs[q++];
    const size_t end = attrs.find(quote, q);
    if (end == std::string_view::npos) return false;
    const std::string val_str(attrs.substr(q, end - q));
    char* stop = nullptr;
    const float v = std::strtof(val_str.c_str(), &stop);
    if (stop != val_str.c_str() && std::isfinite(v)) {
      dst = v;
      return true;
    }
    return false;
  }
  return false;
}

bool has_xml_tag(std::string_view low_xml, std::string_view tag_low) {
  std::string_view dummy;
  return !low_xml.empty() && find_tag_attrs(low_xml, low_xml, tag_low, dummy);
}

float lerpf(float a, float b, float t) {
  return a + (b - a) * t;
}

std::array<float, 3> lerp3(const std::array<float, 3>& a, const std::array<float, 3>& b, float t) {
  return {lerpf(a[0], b[0], t), lerpf(a[1], b[1], t), lerpf(a[2], b[2], t)};
}

std::array<float, 3> norm3(const std::array<float, 3>& v) {
  const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (len <= 1e-6f) return v;
  return {v[0] / len, v[1] / len, v[2] / len};
}

}  // namespace

bool apply_tod_posteffects_xml(std::string_view xml_text, TrackPostConfig& cfg, std::string_view track_settings_xml) {
  if (xml_text.empty()) return false;
  const std::string low_pe = lower_ascii(xml_text);
  const std::string low_ts = lower_ascii(track_settings_xml);
  bool updated = false;

  std::string_view attrs;
  const bool ts_has_filmic = has_xml_tag(low_ts, "filmictone");
  if ((!ts_has_filmic || cfg.white_day <= 0.0f) && find_tag_attrs(xml_text, low_pe, "filmictone", attrs)) {
    updated |= read_attr_f(attrs, "white", cfg.white_day);
    updated |= read_attr_f(attrs, "exposure", cfg.filmic_exposure);
    static constexpr const char* kKeys[6] = {"shoulderstrength", "linearstrength", "linearangle",
                                             "toestrength",      "toenumerator",   "toedenominator"};
    for (int i = 0; i < 6; ++i) updated |= read_attr_f(attrs, kKeys[i], cfg.hable_day[i]);
  }

  auto read_exp_attrs = [&](std::string_view tag, float keys[4], float ev[4]) -> bool {
    std::string_view ea;
    if (!find_tag_attrs(xml_text, low_pe, tag, ea)) return false;
    bool hit = false;
    hit |= read_attr_f(ea, "key_extradark", keys[0]);
    hit |= read_attr_f(ea, "key_dark", keys[1]);
    hit |= read_attr_f(ea, "key_light", keys[2]);
    hit |= read_attr_f(ea, "key_extralight", keys[3]);
    hit |= read_attr_f(ea, "exp_extradark", ev[0]);
    hit |= read_attr_f(ea, "exp_dark", ev[1]);
    hit |= read_attr_f(ea, "exp_light", ev[2]);
    hit |= read_attr_f(ea, "exp_extralight", ev[3]);
    return hit;
  };
  const bool ts_has_adapt = has_xml_tag(low_ts, "tonemapadaptiveexposure");
  const bool zero_adapt = (cfg.exterior_keys[3] <= 0.0f && cfg.exterior_ev[0] == 0.0f && cfg.exterior_ev[1] == 0.0f);
  if (!ts_has_adapt || zero_adapt)
    updated |= read_exp_attrs("toneadaptiveexposure", cfg.exterior_keys, cfg.exterior_ev);
  if (!cfg.has_bumper_exposure && read_exp_attrs("tonemaphighbumperexposure", cfg.bumper_keys, cfg.bumper_ev)) {
    cfg.has_bumper_exposure = true;
    updated = true;
  }
  if (!cfg.has_hood_exposure && read_exp_attrs("tonemaphoodexposure", cfg.hood_keys, cfg.hood_ev)) {
    cfg.has_hood_exposure = true;
    updated = true;
  }

  const bool ts_has_bloom = has_xml_tag(low_ts, "bloom");
  const bool zero_bloom = (cfg.bloom_cutoff <= 0.0f && cfg.bloom_scale <= 0.0f);
  if ((!ts_has_bloom || zero_bloom) && find_tag_attrs(xml_text, low_pe, "bloom", attrs)) {
    updated |= read_attr_f(attrs, "bloomcutoff", cfg.bloom_cutoff);
    updated |= read_attr_f(attrs, "bloomscale", cfg.bloom_scale);
    updated |= read_attr_f(attrs, "bloompersist", cfg.bloom_persist);
    updated |= read_attr_f(attrs, "bloomlowergradient", cfg.bloom_lower_grad);
    updated |= read_attr_f(attrs, "bloomuppergradient", cfg.bloom_upper_grad);
    static constexpr const char* kWk[5] = {"bloomweights0", "bloomweights1", "bloomweights2", "bloomweights3",
                                           "bloomweights4"};
    for (int i = 0; i < 5; ++i) updated |= read_attr_f(attrs, kWk[i], cfg.bloom_weights[i]);
  }

  if (!has_xml_tag(low_ts, "tonemapedelay") && find_tag_attrs(xml_text, low_pe, "tonemapdelay", attrs)) {
    updated |= read_attr_f(attrs, "val", cfg.tonemap_delay);
  }
  if (!has_xml_tag(low_ts, "cameraexposurerange") && find_tag_attrs(xml_text, low_pe, "cameraexposurerange", attrs)) {
    updated |= read_attr_f(attrs, "minval", cfg.exposure_min);
    updated |= read_attr_f(attrs, "maxval", cfg.exposure_max);
  }
  // Retail FH2 Anthem/Ribbon_00/TimeOfDay.xml carries <motionBlur motionBlurAmount="0.500000"/>
  // while TrackSettings.xml zeroes motionBlurAmount to 0.0; preserve any explicit non-zero value.
  if (cfg.motion_blur_amount <= 0.0f && find_tag_attrs(xml_text, low_pe, "motionblur", attrs)) {
    updated |= read_attr_f(attrs, "motionbluramount", cfg.motion_blur_amount);
  }
  return updated;
}

TodState evaluate_tod_blended(const TodSystem& sys, const TodClock& clock, bool preset_b_active, float preset_blend) {
  const float b = std::clamp(std::isfinite(preset_blend) ? preset_blend : 0.0f, 0.0f, 1.0f);
  TodClock clk = clock;
  if (b <= 0.001f) {
    clk.use_preset_b = preset_b_active;
    return sys.evaluate(clk);
  }
  if (b >= 0.999f) {
    clk.use_preset_b = true;
    return sys.evaluate(clk);
  }
  clk.use_preset_b = false;
  const TodState a = sys.evaluate(clk);
  clk.use_preset_b = true;
  const TodState s2 = sys.evaluate(clk);
  TodState out = a;
  out.sun_dir = norm3(lerp3(a.sun_dir, s2.sun_dir, b));
  out.sun_object_dir = norm3(lerp3(a.sun_object_dir, s2.sun_object_dir, b));
  out.haze_dir = norm3(lerp3(a.haze_dir, s2.haze_dir, b));
  out.sun_color = lerp3(a.sun_color, s2.sun_color, b);
  out.car_sun_color = lerp3(a.car_sun_color, s2.car_sun_color, b);
  out.hl_top = lerp3(a.hl_top, s2.hl_top, b);
  out.hl_bottom = lerp3(a.hl_bottom, s2.hl_bottom, b);
  out.ambient_color = lerp3(a.ambient_color, s2.ambient_color, b);
  out.car_hl_top = lerp3(a.car_hl_top, s2.car_hl_top, b);
  out.car_hl_bottom = lerp3(a.car_hl_bottom, s2.car_hl_bottom, b);
  out.ibl_ambient_scale = lerpf(a.ibl_ambient_scale, s2.ibl_ambient_scale, b);
  out.ibl_direct_env = lerpf(a.ibl_direct_env, s2.ibl_direct_env, b);
  out.ibl_direct_car = lerpf(a.ibl_direct_car, s2.ibl_direct_car, b);
  out.sky_gain = lerpf(a.sky_gain, s2.sky_gain, b);
  out.atmo_top = lerp3(a.atmo_top, s2.atmo_top, b);
  out.atmo_bottom = lerp3(a.atmo_bottom, s2.atmo_bottom, b);
  out.atmo_haze_color = lerp3(a.atmo_haze_color, s2.atmo_haze_color, b);
  out.fog_color = lerp3(a.fog_color, s2.fog_color, b);
  out.fog_density = lerpf(a.fog_density, s2.fog_density, b);
  out.fog_start = lerpf(a.fog_start, s2.fog_start, b);
  out.fog_sun_scatter_color = lerp3(a.fog_sun_scatter_color, s2.fog_sun_scatter_color, b);
  out.fog_sun_scatter_power = lerpf(a.fog_sun_scatter_power, s2.fog_sun_scatter_power, b);
  out.fog_height_fade_amount = lerpf(a.fog_height_fade_amount, s2.fog_height_fade_amount, b);
  out.fog_height_fade_start = lerpf(a.fog_height_fade_start, s2.fog_height_fade_start, b);
  out.fog_height_fade_end = lerpf(a.fog_height_fade_end, s2.fog_height_fade_end, b);
  out.switch_on_lights = lerpf(a.switch_on_lights, s2.switch_on_lights, b);
  out.day_night_post = lerpf(a.day_night_post, s2.day_night_post, b);
  out.day_color_grade = lerpf(a.day_color_grade, s2.day_color_grade, b);
  out.night_color_grade = lerpf(a.night_color_grade, s2.night_color_grade, b);
  out.bloom_scale_mult = lerpf(a.bloom_scale_mult, s2.bloom_scale_mult, b);
  out.bloom_cutoff_mult = lerpf(a.bloom_cutoff_mult, s2.bloom_cutoff_mult, b);
  out.desat_amount_mult = lerpf(a.desat_amount_mult, s2.desat_amount_mult, b);
  out.contrast_mult = lerpf(a.contrast_mult, s2.contrast_mult, b);
  return out;
}

}  // namespace world
