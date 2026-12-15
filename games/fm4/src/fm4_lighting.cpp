#include "games/fm4/fm4_lighting.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "shift/core/string_utils.h"

namespace shift::games::fm4 {
namespace {

using shift::core::lower_ascii;

std::array<float, 3> normalize3(std::array<float, 3> v) {
  const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (len > 1e-6f) return {v[0] / len, v[1] / len, v[2] / len};
  return {0.0f, 1.0f, 0.0f};
}

std::array<float, 3> mul3(const std::array<float, 3>& a, const std::array<float, 3>& b) {
  return {a[0] * b[0], a[1] * b[1], a[2] * b[2]};
}

std::array<float, 3> lerp3(const std::array<float, 3>& a, const std::array<float, 3>& b, float t) {
  const float u = std::clamp(t, 0.0f, 1.0f);
  return {a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u};
}

struct PresetMod {
  std::array<float, 3> sun_tint;
  std::array<float, 3> amb_tint;
  float sky_blend;
  float min_sun_y;
  float max_sun_y;
};

PresetMod modulation_for_preset(world::IblTodPreset preset) {
  switch (preset) {
    case world::IblTodPreset::kMorning:
      return {{1.08f, 0.92f, 0.74f}, {0.92f, 0.96f, 1.04f}, 0.40f, 0.24f, 0.45f};
    case world::IblTodPreset::kAfternoon:
      return {{1.10f, 0.90f, 0.70f}, {0.98f, 0.94f, 0.88f}, 0.35f, 0.36f, 0.62f};
    case world::IblTodPreset::kDusk:
      return {{1.14f, 0.62f, 0.36f}, {0.74f, 0.62f, 0.76f}, 0.60f, 0.12f, 0.26f};
    case world::IblTodPreset::kNight:
      return {{0.30f, 0.38f, 0.58f}, {0.36f, 0.42f, 0.58f}, 0.75f, 0.35f, 0.85f};
    case world::IblTodPreset::kNoon:
    default:
      return {{1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, 0.20f, 0.55f, 0.96f};
  }
}

}  // namespace

bool load_fm4_track_settings_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view track_name,
                                      std::string_view ribbon_name, world::IblTodPreset preset,
                                      world::CircuitTrackLighting& out_lighting, bool* out_preset_specific,
                                      std::string* out_source_vpath) {
  out_lighting = world::CircuitTrackLighting{};
  if (out_preset_specific) *out_preset_specific = false;
  if (out_source_vpath) out_source_vpath->clear();

  const std::string tlo = lower_ascii(track_name);
  if (tlo.empty()) return false;
  const std::string rlo = ribbon_name.empty() ? std::string("ribbon_00") : lower_ascii(ribbon_name);
  const std::string plo = world::ibl_tod_preset_name(preset);

  struct Candidate {
    std::string vpath;
    bool preset_specific = false;
  };
  const std::vector<Candidate> candidates = {
      {"media/tracks/" + tlo + "/" + rlo + "/tracksettings_" + plo + ".xml", true},
      {"media/tracks/" + tlo + "/tracksettings_" + plo + ".xml", true},
      {"media/tracks/" + tlo + "/" + rlo + "/tracksettings.xml", false},
      {"media/tracks/" + tlo + "/tracksettings.xml", false},
  };

  std::vector<uint8_t> bytes;
  for (const auto& c : candidates) {
    bytes.clear();
    if (!vfs.read_file(c.vpath, bytes, nullptr) || bytes.empty()) continue;
    const std::string_view xml(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    world::CircuitTrackLighting parsed{};
    if (world::parse_track_settings_xml(xml, parsed) && parsed.parsed) {
      out_lighting = parsed;
      if (out_preset_specific) *out_preset_specific = c.preset_specific;
      if (out_source_vpath) *out_source_vpath = c.vpath;
      return true;
    }
  }
  return false;
}

std::string resolve_fm4_ibl_cubemap_vpath(const shift::vfs::VirtualFileSystem& vfs, std::string_view track_name,
                                          std::string_view ribbon_name, world::IblTodPreset preset,
                                          std::string_view fallback_vpath) {
  const std::string tlo = lower_ascii(track_name);
  const std::string rlo = ribbon_name.empty() ? std::string("ribbon_00") : lower_ascii(ribbon_name);
  const std::string plo = world::ibl_tod_preset_name(preset);

  const std::vector<std::string> candidates = {
      "media/tracks/" + tlo + "/" + rlo + "/staticcarcubemap_" + plo + ".xpr",
      "media/tracks/" + tlo + "/staticcarcubemap_" + plo + ".xpr",
      "media/tracks/" + tlo + "/" + rlo + "/staticcarcubemap.xpr",
      "media/tracks/" + tlo + "/staticcarcubemap.xpr",
      "media/tracks/staticcarcubemap_" + plo + ".xpr",
      "media/tracks/staticcarcubemap.xpr",
  };
  for (const auto& vp : candidates) {
    if (!tlo.empty() || vp.find("//") == std::string::npos) {
      if (vfs.exists(vp)) return vp;
    }
  }
  if (!fallback_vpath.empty()) return std::string(fallback_vpath);
  return "media/tracks/staticcarcubemap.xpr";
}

Fm4TrackSettingsIblModel::Fm4TrackSettingsIblModel(world::IblTodPreset preset, std::string probe_vpath,
                                                   const world::CircuitTrackLighting& track_settings,
                                                   bool preset_specific_xml)
    : base_(preset, std::move(probe_vpath), &track_settings),
      settings_(track_settings),
      preset_specific_xml_(preset_specific_xml) {
  if (settings_.parsed) {
    name_ = std::string("MultiTodIbl(") + world::ibl_tod_preset_name(preset) + "+TrackSettings.xml)";
  } else {
    name_ = std::string(base_.name());
  }
}

world::SkyLightingSample Fm4TrackSettingsIblModel::evaluate(float hour_of_day) const {
  world::SkyLightingSample s = base_.evaluate(hour_of_day);
  if (!settings_.parsed) return s;

  const PresetMod mod = preset_specific_xml_ ? PresetMod{{1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, 0.0f, 0.05f, 0.99f}
                                             : modulation_for_preset(base_.preset());

  s.skybox_height_offset = settings_.skybox_height_offset;

  const std::array<float, 3> xml_sun = {
      std::clamp(0.65f * settings_.sh_dir_rgb[0] + 0.35f * settings_.light_color_rgb[0], 0.05f, 2.5f),
      std::clamp(0.65f * settings_.sh_dir_rgb[1] + 0.35f * settings_.light_color_rgb[1], 0.05f, 2.5f),
      std::clamp(0.65f * settings_.sh_dir_rgb[2] + 0.35f * settings_.light_color_rgb[2], 0.05f, 2.5f),
  };
  s.sun_rgb = mul3(xml_sun, mod.sun_tint);
  s.ambient_rgb = mul3(settings_.ambient_rgb, mod.amb_tint);
  s.sh_top_rgb = mul3(settings_.sh_top_rgb, mod.amb_tint);
  s.sh_bottom_rgb = mul3(settings_.sh_bottom_rgb, mod.amb_tint);

  const std::array<float, 3> xml_sky_top = {
      std::clamp(s.sh_top_rgb[0] * 0.65f + 0.06f, 0.02f, 0.65f),
      std::clamp(s.sh_top_rgb[1] * 0.85f + 0.14f, 0.04f, 0.80f),
      std::clamp(s.sh_top_rgb[2] * 1.10f + 0.28f, 0.08f, 0.95f),
  };
  const std::array<float, 3> xml_sky_hor = {
      std::clamp(s.sun_rgb[0] * 0.55f + 0.28f, 0.06f, 0.98f),
      std::clamp(s.sun_rgb[1] * 0.55f + 0.30f, 0.08f, 0.96f),
      std::clamp(s.sun_rgb[2] * 0.50f + 0.36f, 0.12f, 0.98f),
  };
  const std::array<float, 3> xml_bounce = {
      std::clamp(s.sh_bottom_rgb[0] + 0.12f, 0.04f, 0.50f),
      std::clamp(s.sh_bottom_rgb[1] + 0.12f, 0.04f, 0.50f),
      std::clamp(s.sh_bottom_rgb[2] + 0.10f, 0.04f, 0.48f),
  };
  s.sky_top_rgb = lerp3(xml_sky_top, s.sky_top_rgb, mod.sky_blend);
  s.sky_horizon_rgb = lerp3(xml_sky_hor, s.sky_horizon_rgb, mod.sky_blend);
  s.ground_bounce_rgb = lerp3(xml_bounce, s.ground_bounce_rgb, mod.sky_blend * 0.5f);

  if (settings_.has_sun_dir) {
    std::array<float, 3> d = settings_.sun_dir;
    if (d[1] < 0.0f) d = {-d[0], -d[1], -d[2]};
    d = normalize3(d);
    if (!preset_specific_xml_) {
      d[1] = std::clamp(d[1], mod.min_sun_y, mod.max_sun_y);
      d = normalize3(d);
    }
    s.sun_direction = d;
  }

  if (settings_.fog_enabled) {
    s.fog_rgb = lerp3(mul3(settings_.fog_color_rgb, mod.amb_tint), s.fog_rgb, mod.sky_blend * 0.5f);
    if (settings_.fog_far_density > 0.0f) {
      const float span = std::max(settings_.fog_far - settings_.fog_near, 10.0f);
      const float dens = std::clamp(settings_.fog_far_density, 0.001f, 0.98f);
      s.fog_density = std::clamp(-std::log(1.0f - dens) / span, 0.00002f, 0.05f);
    }
  } else {
    s.fog_rgb = s.sky_horizon_rgb;
  }

  if (settings_.bloom_scale > 0.01f && settings_.bloom_cutoff > 0.01f) {
    const float xml_exp = std::clamp(0.90f + 0.10f * settings_.bloom_scale, 0.80f, 1.25f);
    s.exposure = std::clamp(s.exposure * xml_exp, 0.75f, 1.35f);
  }
  return s;
}

}  // namespace shift::games::fm4
