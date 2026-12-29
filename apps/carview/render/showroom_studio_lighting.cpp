// Title-agnostic interior showroom / paint-shop studio lighting & post settings
// derived from retail TrackSettings.xml + staticcarcubemap.xpr (FH1 hub_room parity).
#include "render/showroom_studio_lighting.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <string>

#include "renderer.h"
#include "shift/core/string_utils.h"
#include "shift/vfs/vfs.h"

namespace carview {
namespace {

std::mutex g_active_studio_mutex;
bool g_active_studio_valid = false;
StudioInteriorLighting g_active_studio{};

float parse_xml_tag_attr(const std::string& xml_lo, std::string_view tag_lo, std::string_view attr_lo, float fallback) {
  const std::string open = "<" + std::string(tag_lo) + " ";
  const size_t at = xml_lo.find(open);
  if (at == std::string::npos) return fallback;
  const size_t end = xml_lo.find('>', at);
  if (end == std::string::npos) return fallback;
  const std::string key = " " + std::string(attr_lo) + "=\"";
  const size_t q = xml_lo.find(key, at);
  if (q == std::string::npos || q > end) return fallback;
  char* endp = nullptr;
  const float v = std::strtof(xml_lo.c_str() + q + key.size(), &endp);
  return (endp != xml_lo.c_str() + q + key.size() && std::isfinite(v)) ? v : fallback;
}

void recompute_ibl_ambient(StudioInteriorLighting& out) {
  const auto& m = out.cube_mean;
  const float lum = 0.2125f * m[0] + 0.7154f * m[1] + 0.0721f * m[2];
  // Scale studio ambient from retail <LightAmbient> plus ibl_ambient_scale-weighted cubemap
  // radiance (matching hub_room.cpp) so concrete studio floors render medium-grey without
  // clipping lit walls under filmic white.
  const float scale = std::clamp(out.ibl_ambient_scale, 0.5f, 4.0f);
  for (size_t k = 0; k < 3u; ++k) {
    const float cube_c = lum + (m[k] - lum) * out.ibl_ambient_saturation;
    const float raw = out.ambient[k] + cube_c * scale * 0.90f;
    out.ibl_ambient[k] = std::clamp(raw, 0.12f, 0.55f);
  }
}

void parse_studio_bloom(const std::string& xml_lo, StudioInteriorLighting& out) {
  const size_t b0 = xml_lo.find("<bloom>");
  const size_t b1 = (b0 != std::string::npos) ? xml_lo.find("</bloom>", b0) : std::string::npos;
  if (b0 != std::string::npos && b1 != std::string::npos) {
    const std::string sub = xml_lo.substr(b0, b1 - b0);
    out.bloom_cutoff = std::max(0.20f, parse_xml_tag_attr(sub, "cutoff", "value", out.bloom_cutoff));
    out.bloom_scale = std::clamp(parse_xml_tag_attr(sub, "scale", "value", out.bloom_scale), 0.0f, 1.5f);
    static constexpr const char* kLayers[5] = {"layer0", "layer1", "layer2", "layer3", "layer4"};
    for (int i = 0; i < 5; ++i) {
      out.bloom_weights[size_t(i)] =
          std::clamp(parse_xml_tag_attr(sub, "weights", kLayers[i], out.bloom_weights[size_t(i)]), 0.0f, 3.0f);
    }
    return;
  }
  // FM3 TrackSettings.xml stores standalone <bloomCutoff value="..."/> and <bloomScale value="..."/>.
  if (xml_lo.find("<bloomcutoff ") != std::string::npos) {
    out.bloom_cutoff = std::max(0.20f, parse_xml_tag_attr(xml_lo, "bloomcutoff", "value", out.bloom_cutoff));
  }
  if (xml_lo.find("<bloomscale ") != std::string::npos) {
    out.bloom_scale = std::clamp(parse_xml_tag_attr(xml_lo, "bloomscale", "value", out.bloom_scale), 0.0f, 2.5f);
  }
}

}  // namespace

bool parse_studio_track_settings_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view cubemap_vpath,
                                          StudioInteriorLighting& out) {
  out = StudioInteriorLighting{};
  const size_t sl = cubemap_vpath.find_last_of("/\\");
  if (sl == std::string_view::npos) return false;
  const std::string ts_vpath = std::string(cubemap_vpath.substr(0, sl)) + "/tracksettings.xml";
  std::vector<uint8_t> bytes;
  if (!vfs.read_file(ts_vpath, bytes, nullptr) || bytes.empty()) return false;

  const std::string xml_lo =
      shift::core::lower_ascii(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
  out.ambient[0] = parse_xml_tag_attr(xml_lo, "lightambient", "r", out.ambient[0]);
  out.ambient[1] = parse_xml_tag_attr(xml_lo, "lightambient", "g", out.ambient[1]);
  out.ambient[2] = parse_xml_tag_attr(xml_lo, "lightambient", "b", out.ambient[2]);
  out.hemi_top[0] = parse_xml_tag_attr(xml_lo, "lighthemitop", "r", out.hemi_top[0]);
  out.hemi_top[1] = parse_xml_tag_attr(xml_lo, "lighthemitop", "g", out.hemi_top[1]);
  out.hemi_top[2] = parse_xml_tag_attr(xml_lo, "lighthemitop", "b", out.hemi_top[2]);
  out.hemi_bottom[0] = parse_xml_tag_attr(xml_lo, "lighthemibottom", "r", out.hemi_bottom[0]);
  out.hemi_bottom[1] = parse_xml_tag_attr(xml_lo, "lighthemibottom", "g", out.hemi_bottom[1]);
  out.hemi_bottom[2] = parse_xml_tag_attr(xml_lo, "lighthemibottom", "b", out.hemi_bottom[2]);

  // FM3 UITrack/TrackSettings.xml uses <SHLighting SHTopRed/Green/Blue, SHBottom*, SHDir*>
  // instead of FH1's <LightHemiTop>/<LightHemiBottom>/<ImageBasedLighting>.
  const bool has_fm3_sh = (xml_lo.find("<shlighting ") != std::string::npos);
  if (has_fm3_sh && xml_lo.find("<lighthemitop ") == std::string::npos) {
    out.hemi_top = {parse_xml_tag_attr(xml_lo, "shlighting", "shtopred", out.hemi_top[0]),
                    parse_xml_tag_attr(xml_lo, "shlighting", "shtopgreen", out.hemi_top[1]),
                    parse_xml_tag_attr(xml_lo, "shlighting", "shtopblue", out.hemi_top[2])};
    out.hemi_bottom = {parse_xml_tag_attr(xml_lo, "shlighting", "shbottomred", out.hemi_bottom[0]),
                       parse_xml_tag_attr(xml_lo, "shlighting", "shbottomgreen", out.hemi_bottom[1]),
                       parse_xml_tag_attr(xml_lo, "shlighting", "shbottomblue", out.hemi_bottom[2])};
  }

  if (parse_xml_tag_attr(xml_lo, "overrideshadowlightdirection", "value", 0.0f) > 0.5f) {
    out.light_travel = {
        parse_xml_tag_attr(xml_lo, "shadowlightdirection", "x", 0.0f),
        parse_xml_tag_attr(xml_lo, "shadowlightdirection", "y", -1.0f),
        parse_xml_tag_attr(xml_lo, "shadowlightdirection", "z", 0.0f),
    };
  }
  if (xml_lo.find("<performance ") != std::string::npos) {
    out.dynamic_cubemap = parse_xml_tag_attr(xml_lo, "performance", "dynamiccubemap", 0.0f) > 0.5f;
  }
  if (xml_lo.find("<imagebasedlighting ") != std::string::npos) {
    const float direct_scale = parse_xml_tag_attr(xml_lo, "imagebasedlighting", "ibldirectscale", 1.0f);
    const float ibl_dir = direct_scale * parse_xml_tag_attr(xml_lo, "imagebasedlighting", "ibldirectscalecar", 0.63f);
    const std::array<float, 3> ibl_sun = {
        parse_xml_tag_attr(xml_lo, "imagebasedlighting", "iblsuncolorr", 1.0f),
        parse_xml_tag_attr(xml_lo, "imagebasedlighting", "iblsuncolorg", 1.0f),
        parse_xml_tag_attr(xml_lo, "imagebasedlighting", "iblsuncolorb", 1.0f),
    };
    out.car_key = {ibl_sun[0] * ibl_dir, ibl_sun[1] * ibl_dir, ibl_sun[2] * ibl_dir};
    out.world_key = {ibl_sun[0] * direct_scale, ibl_sun[1] * direct_scale, ibl_sun[2] * direct_scale};
    out.ibl_ambient_scale = std::clamp(
        parse_xml_tag_attr(xml_lo, "imagebasedlighting", "iblambientscale", out.ibl_ambient_scale), 0.2f, 8.0f);
    out.ibl_ambient_saturation =
        std::clamp(parse_xml_tag_attr(xml_lo, "imagebasedlighting", "iblambientsaturation", out.ibl_ambient_saturation),
                   0.0f, 1.5f);
  } else if (has_fm3_sh) {
    out.car_key = {parse_xml_tag_attr(xml_lo, "shlighting", "shdirred", out.car_key[0]),
                   parse_xml_tag_attr(xml_lo, "shlighting", "shdirgreen", out.car_key[1]),
                   parse_xml_tag_attr(xml_lo, "shlighting", "shdirblue", out.car_key[2])};
  }

  if (xml_lo.find("<cameraexposurerange ") != std::string::npos) {
    out.exposure_min = parse_xml_tag_attr(xml_lo, "cameraexposurerange", "minval", out.exposure_min);
    out.exposure_max = parse_xml_tag_attr(xml_lo, "cameraexposurerange", "maxval", out.exposure_max);
  }
  if (xml_lo.find("<filmictone ") != std::string::npos) {
    out.has_filmic_tone = true;
    static constexpr const char* kKeys[6] = {
        "shoulderstrength", "linearstrength", "linearangle", "toestrength", "toenumerator", "toedenominator",
    };
    for (int i = 0; i < 6; ++i) {
      out.hable[size_t(i)] = parse_xml_tag_attr(xml_lo, "filmictone", kKeys[i], out.hable[size_t(i)]);
    }
    out.white = std::max(0.25f, parse_xml_tag_attr(xml_lo, "filmictone", "white", out.white));
    const float raw_exp = parse_xml_tag_attr(xml_lo, "filmictone", "exposure", out.exposure_ev);
    // FH1 TrackSettings.xml <filmicTone exposure="..."> is already in EV stops,
    // clamped by <CameraExposureRange minval maxval/> (matching tod.cpp:921).
    out.exposure_ev = std::clamp(raw_exp + parse_xml_tag_attr(xml_lo, "exposurebias", "value", 0.0f), out.exposure_min,
                                 out.exposure_max);
  } else if (xml_lo.find("<tonemappinglevels ") != std::string::npos) {
    // FM3 TrackSettings.xml <ToneMappingLevels LightCurveWhitePoint="275" DarkCurveWhitePoint="165" .../>:
    // normalize white point (255 = 1.0) and derive studio exposure without clipping white studio sweep.
    const float light_wp = parse_xml_tag_attr(xml_lo, "tonemappinglevels", "lightcurvewhitepoint", 255.0f);
    const float dark_wp = parse_xml_tag_attr(xml_lo, "tonemappinglevels", "darkcurvewhitepoint", light_wp);
    const float avg_wp = std::clamp(0.5f * (light_wp + dark_wp) / 255.0f, 0.25f, 4.0f);
    out.white = std::clamp(avg_wp * 1.50f, 0.75f, 4.0f);
    out.exposure_ev =
        std::clamp(std::log2(1.0f / avg_wp), -1.0f, 1.0f) + parse_xml_tag_attr(xml_lo, "exposurebias", "value", 0.0f);
  }
  out.desaturate = std::clamp(parse_xml_tag_attr(xml_lo, "desaturateamount", "value", out.desaturate), 0.75f, 1.15f);
  out.luminance[0] = parse_xml_tag_attr(xml_lo, "desatluminosity", "r", out.luminance[0]);
  out.luminance[1] = parse_xml_tag_attr(xml_lo, "desatluminosity", "g", out.luminance[1]);
  out.luminance[2] = parse_xml_tag_attr(xml_lo, "desatluminosity", "b", out.luminance[2]);
  parse_studio_bloom(xml_lo, out);
  recompute_ibl_ambient(out);
  out.parsed_xml = true;
  return true;
}

void update_studio_cubemap_mean(const std::array<std::vector<std::array<float, 3>>, 6>& faces,
                                StudioInteriorLighting& out) {
  double acc[3] = {0.0, 0.0, 0.0};
  size_t count = 0;
  for (const auto& face : faces) {
    for (const auto& px : face) {
      if (std::isfinite(px[0]) && std::isfinite(px[1]) && std::isfinite(px[2])) {
        acc[0] += std::clamp(double(px[0]), 0.0, 32.0);
        acc[1] += std::clamp(double(px[1]), 0.0, 32.0);
        acc[2] += std::clamp(double(px[2]), 0.0, 32.0);
        ++count;
      }
    }
  }
  if (count > 0) {
    for (size_t k = 0; k < 3u; ++k) {
      out.cube_mean[k] = std::clamp(float(acc[k] / double(count)), 0.08f, 4.0f);
    }
    out.has_cubemap = true;
    recompute_ibl_ambient(out);
  }
}

world::TodState build_studio_interior_tod(const StudioInteriorLighting& studio) {
  world::TodState t{};
  // Use exact normalized retail ShadowLightDirection when parsed; otherwise angle slightly
  // front-3/4 when strictly vertical so clearcoat highlights sweep naturally across the hood.
  float sx = -studio.light_travel[0];
  float sy = -studio.light_travel[1];
  float sz = -studio.light_travel[2];
  if (!studio.parsed_xml && std::fabs(sx) < 0.05f && std::fabs(sz) < 0.05f) {
    sx = 0.24f;
    sy = 0.94f;
    sz = 0.24f;
  }
  const float len = std::sqrt(sx * sx + sy * sy + sz * sz);
  t.sun_dir =
      (len > 1e-4f) ? std::array<float, 3>{sx / len, sy / len, sz / len} : std::array<float, 3>{0.24f, 0.94f, 0.24f};
  t.sun_object_dir = t.sun_dir;
  t.haze_dir = t.sun_dir;
  t.sun_color = studio.world_key;
  t.hl_top = studio.hemi_top;
  t.hl_bottom = studio.hemi_bottom;
  for (size_t k = 0; k < 3u; ++k) {
    t.ambient_color[k] = std::clamp(studio.ibl_ambient[k], 0.12f, 0.55f);
  }
  for (size_t k = 0; k < 3u; ++k) {
    if (studio.parsed_xml) {
      t.car_sun_color[k] = studio.car_key[k];
      t.car_hl_top[k] = studio.hemi_top[k] + studio.cube_mean[k] * 0.90f;
      t.car_hl_bottom[k] = studio.hemi_bottom[k] + studio.cube_mean[k] * 0.90f;
    } else {
      t.car_sun_color[k] = std::max(studio.car_key[k] * 1.15f, 0.58f);
      t.car_hl_top[k] = std::max(studio.cube_mean[k] * 0.90f, 0.34f);
      t.car_hl_bottom[k] = std::max(studio.cube_mean[k] * 1.25f, 0.44f);
    }
  }
  t.day_night_post = -1.0f;
  t.ibl_ambient_scale = 1.0f;
  t.ibl_direct_car = 1.0f;
  t.switch_on_lights = 0.0f;
  t.shadow_intensity = 0.72f;
  t.fog_density = 0.0f;
  t.fog_start = 1.0e6f;
  t.fog_height_fade_amount = 0.0f;
  return t;
}

void apply_showroom_auth_lighting_override(const world::TodState* tod_state, world::TodState& eff_tod) {
  if (!tod_state || !tod_state->auth_lighting_active) return;
  eff_tod.sun_dir = eff_tod.sun_object_dir = eff_tod.haze_dir = tod_state->sun_dir;
  eff_tod.sun_color = tod_state->sun_color;
  eff_tod.hl_top = tod_state->hl_top;
  eff_tod.hl_bottom = tod_state->hl_bottom;
}

void apply_studio_interior_post(const StudioInteriorLighting& studio, double cfg_exposure_given, PostSettings& ps) {
  for (size_t k = 0; k < 6u; ++k) ps.hable[k] = studio.hable[k];
  ps.white = std::max(studio.white, 0.25f);
  ps.auto_exposure = false;
  if (cfg_exposure_given > 0.0) {
    ps.exposure = float(cfg_exposure_given);
  } else {
    ps.exposure = std::clamp(std::exp2(studio.exposure_ev), 0.55f, 2.40f);
  }
  ps.desaturate = std::clamp(studio.desaturate, 0.85f, 1.08f);
  for (size_t k = 0; k < 3u; ++k) {
    ps.luminance[k] = studio.luminance[k];
    ps.balance[k] = 1.0f;
  }
  ps.contrast = 1.02f;
  ps.brightness = 0.0f;
  ps.bloom = (studio.bloom_scale > 0.0f);
  ps.bloom_cutoff = studio.bloom_cutoff;
  ps.bloom_scale = studio.bloom_scale;
  ps.bloom_persist = 0.001f;
  ps.bloom_lower_grad = 0.06f;
  ps.bloom_upper_grad = 3.0f;
  for (size_t k = 0; k < 5u; ++k) ps.bloom_weights[k] = studio.bloom_weights[k];
  ps.dof = true;
  ps.dof_focal_distance = 4.2f;
  ps.dof_focal_range = 7.5f;
  ps.dof_max_blur = 0.45f;
  ps.vignette_amount = 0.16f;
  ps.paired_vignette = false;
  ps.god_rays = false;
  ps.god_ray_strength = 0.0f;
}

void set_active_studio_interior_lighting(const StudioInteriorLighting* studio) {
  std::lock_guard<std::mutex> lock(g_active_studio_mutex);
  if (studio) {
    g_active_studio = *studio;
    g_active_studio_valid = true;
  } else {
    g_active_studio_valid = false;
  }
}

const StudioInteriorLighting* active_studio_interior_lighting() {
  std::lock_guard<std::mutex> lock(g_active_studio_mutex);
  return g_active_studio_valid ? &g_active_studio : nullptr;
}

}  // namespace carview
