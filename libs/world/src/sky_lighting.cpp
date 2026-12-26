#include "world/sky_lighting.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace world {
namespace {

constexpr float kPi = 3.14159265358979323846f;

std::string lower_ascii(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

std::array<float, 3> lerp3(const std::array<float, 3>& a, const std::array<float, 3>& b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}

std::array<float, 3> normalize3(std::array<float, 3> v) {
  const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (len > 1e-6f) return {v[0] / len, v[1] / len, v[2] / len};
  return {0.0f, 1.0f, 0.0f};
}

std::array<float, 3> sun_dir_from_elev_az_deg(float elev_deg, float az_deg) {
  const float elev = elev_deg * (kPi / 180.0f);
  const float az = az_deg * (kPi / 180.0f);
  const float cos_e = std::cos(elev);
  return normalize3({std::cos(az) * cos_e, std::sin(elev), std::sin(az) * cos_e});
}

}  // namespace

IblTodPreset parse_ibl_tod_preset(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  const std::string lo = lower_ascii(s);
  if (lo == "morning" || lo == "dawn" || lo == "sunrise") return IblTodPreset::kMorning;
  if (lo == "noon" || lo == "midday" || lo == "day" || lo == "daylight") return IblTodPreset::kNoon;
  if (lo == "afternoon" || lo == "golden" || lo == "golden_hour" || lo == "golden-hour") {
    return IblTodPreset::kAfternoon;
  }
  if (lo == "dusk" || lo == "sunset" || lo == "evening") return IblTodPreset::kDusk;
  if (lo == "night" || lo == "twilight" || lo == "midnight") return IblTodPreset::kNight;
  return IblTodPreset::kNoon;
}

const char* ibl_tod_preset_name(IblTodPreset preset) {
  switch (preset) {
    case IblTodPreset::kMorning: return "morning";
    case IblTodPreset::kNoon: return "noon";
    case IblTodPreset::kAfternoon: return "afternoon";
    case IblTodPreset::kDusk: return "dusk";
    case IblTodPreset::kNight: return "night";
  }
  return "noon";
}

BakedTrackLightingModel::BakedTrackLightingModel(const CircuitTrackLighting& settings, std::string cubemap_vpath)
    : settings_(settings), cubemap_vpath_(std::move(cubemap_vpath)) {}

SkyLightingSample BakedTrackLightingModel::evaluate(float /*hour_of_day*/) const {
  SkyLightingSample s{};
  s.kind = SkyLightingKind::kBakedTrack;
  s.cubemap_vpath = cubemap_vpath_;
  s.skybox_height_offset = settings_.skybox_height_offset;
  if (settings_.parsed) {
    s.ambient_rgb = settings_.ambient_rgb;
    s.sh_top_rgb = {
        0.5f * (settings_.sh_top_rgb[0] + settings_.ambient_rgb[0]),
        0.5f * (settings_.sh_top_rgb[1] + settings_.ambient_rgb[1]),
        0.5f * (settings_.sh_top_rgb[2] + settings_.ambient_rgb[2]),
    };
    const float bot_sum = settings_.sh_bottom_rgb[0] + settings_.sh_bottom_rgb[1] + settings_.sh_bottom_rgb[2];
    s.ground_bounce_rgb = {
        std::clamp(settings_.sh_bottom_rgb[0] + 0.14f, 0.10f, 0.45f),
        std::clamp(settings_.sh_bottom_rgb[1] + 0.14f, 0.10f, 0.45f),
        std::clamp(settings_.sh_bottom_rgb[2] + 0.16f, 0.10f, 0.45f),
    };
    s.sh_bottom_rgb = (bot_sum > 0.01f) ? settings_.sh_bottom_rgb : s.ground_bounce_rgb;
    s.sun_rgb = settings_.sh_dir_rgb;
    // Derive crisp California/circuit sky tones from SH hemisphere while avoiding washed-out white.
    s.sky_top_rgb = {
        std::clamp(settings_.sh_top_rgb[0] * 0.65f + 0.08f, 0.10f, 0.55f),
        std::clamp(settings_.sh_top_rgb[1] * 0.85f + 0.18f, 0.24f, 0.72f),
        std::clamp(settings_.sh_top_rgb[2] * 1.10f + 0.34f, 0.48f, 0.92f),
    };
    s.sky_horizon_rgb = {
        std::clamp(settings_.sh_dir_rgb[0] * 0.55f + 0.32f, 0.55f, 0.92f),
        std::clamp(settings_.sh_dir_rgb[1] * 0.55f + 0.35f, 0.60f, 0.92f),
        std::clamp(settings_.sh_dir_rgb[2] * 0.50f + 0.42f, 0.68f, 0.95f),
    };
    s.fog_rgb = settings_.fog_enabled ? settings_.fog_color_rgb : s.sky_horizon_rgb;
  } else {
    s.sky_top_rgb = {0.20f, 0.42f, 0.74f};
    s.sky_horizon_rgb = {0.74f, 0.80f, 0.88f};
    s.ground_bounce_rgb = {0.18f, 0.17f, 0.15f};
    s.sun_rgb = {1.02f, 0.96f, 0.86f};
    s.ambient_rgb = {0.28f, 0.30f, 0.34f};
    s.sh_top_rgb = {0.42f, 0.50f, 0.65f};
    s.sh_bottom_rgb = {0.16f, 0.14f, 0.12f};
    s.fog_rgb = s.sky_horizon_rgb;
  }
  if (settings_.has_sun_dir) {
    auto d = settings_.sun_dir;
    if (d[1] < 0.0f) {
      d = {-d[0], -d[1], -d[2]};
    }
    s.sun_direction = normalize3(d);
  } else {
    s.sun_direction = normalize3({0.46f, 0.76f, -0.45f});
  }
  if (settings_.fog_enabled && settings_.fog_far_density > 0.0f) {
    const float span = std::max(settings_.fog_far - settings_.fog_near, 10.0f);
    const float dens = std::clamp(settings_.fog_far_density, 0.001f, 0.98f);
    s.fog_density = std::clamp(-std::log(1.0f - dens) / span, 0.00002f, 0.05f);
  } else {
    s.fog_density = 0.00055f;
  }
  s.exposure = 1.0f;
  return s;
}

Dynamic24hSkyModel::Dynamic24hSkyModel(bool mediterranean_palette, const TodSystem* tod_system,
                                       std::string world_label)
    : mediterranean_(mediterranean_palette), tod_system_(tod_system) {
  if (world_label.empty()) {
    world_label = mediterranean_ ? "Mediterranean" : "Temperate";
  }
  proc_name_ = "Dynamic24hSky(" + world_label + ")";
  tod_name_ = "Dynamic24hSky(TodSystem/" + world_label + ")";
}

SkyLightingSample Dynamic24hSkyModel::evaluate(float hour_of_day) const {
  if (tod_system_ && tod_system_->loaded_tod) {
    TodClock clk{};
    clk.set_hour(static_cast<double>(hour_of_day));
    const TodState ts = tod_system_->evaluate(clk);
    SkyLightingSample s{};
    s.kind = SkyLightingKind::kDynamic24h;
    const float gain = std::clamp(ts.sky_gain, 0.1f, 4.0f);
    s.sky_top_rgb = {
        std::clamp(ts.atmo_top[0] * gain, 0.0f, 4.0f),
        std::clamp(ts.atmo_top[1] * gain, 0.0f, 4.0f),
        std::clamp(ts.atmo_top[2] * gain, 0.0f, 4.0f),
    };
    s.sky_horizon_rgb = {
        std::clamp(ts.atmo_bottom[0], 0.0f, 4.0f),
        std::clamp(ts.atmo_bottom[1], 0.0f, 4.0f),
        std::clamp(ts.atmo_bottom[2], 0.0f, 4.0f),
    };
    s.ground_bounce_rgb = ts.hl_bottom;
    s.sun_direction = normalize3(ts.sun_dir);
    s.sun_rgb = ts.sun_color;
    s.ambient_rgb = ts.ambient_color;
    s.sh_top_rgb = ts.hl_top;
    s.sh_bottom_rgb = ts.hl_bottom;
    s.fog_rgb = ts.fog_color;
    s.fog_density = std::clamp(ts.fog_density * 0.02f, 0.00005f, 0.05f);
    s.exposure = std::clamp(1.0f + tod_system_->post_config.exposure_bias * 0.25f, 0.25f, 4.0f);
    return s;
  }

  float h = std::fmod(hour_of_day, 24.0f);
  if (h < 0.0f) h += 24.0f;

  // Solar elevation peaks at 13:00 (0.0 at 6:00 and 20:00).
  const float phase = (h - 6.0f) / 14.0f * kPi;
  const float sun_elev = std::sin(std::clamp(phase, -0.35f, kPi + 0.35f));
  const float sun_az = (h - 6.0f) / 14.0f * kPi;
  const float day_k = std::clamp((sun_elev + 0.12f) / 0.62f, 0.0f, 1.0f);
  const float golden_k = std::clamp(1.0f - std::fabs(sun_elev - 0.18f) * 3.2f, 0.0f, 1.0f);

  const std::array<float, 3> night_top{0.02f, 0.04f, 0.10f};
  const std::array<float, 3> night_hor{0.05f, 0.08f, 0.16f};
  const std::array<float, 3> noon_top = mediterranean_ ? std::array<float, 3>{0.12f, 0.42f, 0.80f}
                                                       : std::array<float, 3>{0.16f, 0.38f, 0.74f};
  const std::array<float, 3> noon_hor = mediterranean_ ? std::array<float, 3>{0.74f, 0.84f, 0.92f}
                                                       : std::array<float, 3>{0.78f, 0.82f, 0.86f};
  const std::array<float, 3> gold_hor = mediterranean_ ? std::array<float, 3>{0.96f, 0.66f, 0.38f}
                                                       : std::array<float, 3>{0.92f, 0.62f, 0.36f};

  SkyLightingSample s{};
  s.kind = SkyLightingKind::kDynamic24h;
  s.sky_top_rgb = lerp3(night_top, noon_top, day_k);
  s.sky_horizon_rgb = lerp3(lerp3(night_hor, noon_hor, day_k), gold_hor, golden_k * 0.75f);
  s.ground_bounce_rgb = lerp3({0.04f, 0.05f, 0.06f}, {0.24f, 0.22f, 0.18f}, day_k);
  s.sun_direction = normalize3({std::cos(sun_az) * 0.75f, std::max(0.12f, sun_elev), -0.45f});
  s.sun_rgb = lerp3(lerp3({0.20f, 0.25f, 0.40f}, {1.06f, 0.98f, 0.88f}, day_k), {1.10f, 0.72f, 0.42f},
                    golden_k * 0.70f);
  s.ambient_rgb = lerp3({0.08f, 0.10f, 0.16f}, {0.30f, 0.32f, 0.36f}, day_k);
  s.sh_top_rgb = lerp3({0.08f, 0.12f, 0.22f}, {0.44f, 0.56f, 0.72f}, day_k);
  s.sh_bottom_rgb = s.ground_bounce_rgb;
  s.fog_rgb = s.sky_horizon_rgb;
  s.fog_density = mediterranean_ ? 0.00050f : 0.00065f;
  s.exposure = 1.0f;
  return s;
}

MultiTodIblLightingModel::MultiTodIblLightingModel(IblTodPreset preset, std::string probe_vpath,
                                                   const CircuitTrackLighting* track_settings)
    : preset_(preset),
      probe_vpath_(std::move(probe_vpath)),
      name_(std::string("MultiTodIbl(") + ibl_tod_preset_name(preset) + ")"),
      settings_(track_settings ? *track_settings : CircuitTrackLighting{}),
      skybox_height_offset_(settings_.parsed ? settings_.skybox_height_offset : 0.0f) {}

SkyLightingSample MultiTodIblLightingModel::evaluate(float /*hour_of_day*/) const {
  if (settings_.parsed) {
    // Retail FM4 Multi-TOD uses discrete per-TOD TrackSettings*.xml + staticCarCubemap*.xpr:
    // derive directly from parsed XML with zero synthetic RGB fallbacks.
    BakedTrackLightingModel baked(settings_, probe_vpath_);
    SkyLightingSample s = baked.evaluate(12.0f);
    s.kind = SkyLightingKind::kMultiTodIbl;
    return s;
  }
  SkyLightingSample s{};
  s.kind = SkyLightingKind::kMultiTodIbl;
  s.cubemap_vpath = probe_vpath_;
  s.skybox_height_offset = skybox_height_offset_;
  switch (preset_) {
    case IblTodPreset::kMorning:
      // Crisp low-elevation warm-gold sun (~18 deg), cool-blue zenith, soft misty pale-gold horizon.
      s.sky_top_rgb = {0.16f, 0.38f, 0.72f};
      s.sky_horizon_rgb = {0.90f, 0.82f, 0.68f};
      s.ground_bounce_rgb = {0.22f, 0.20f, 0.17f};
      s.sun_direction = sun_dir_from_elev_az_deg(18.0f, -35.0f);
      s.sun_rgb = {1.12f, 0.90f, 0.66f};
      s.ambient_rgb = {0.26f, 0.29f, 0.35f};
      s.sh_top_rgb = {0.34f, 0.50f, 0.78f};
      s.sh_bottom_rgb = {0.22f, 0.19f, 0.15f};
      s.fog_rgb = {0.86f, 0.80f, 0.70f};
      s.fog_density = 0.00062f;
      s.exposure = 1.04f;
      break;
    case IblTodPreset::kAfternoon:
      // Warm late-afternoon amber sun (~30 deg), rich azure zenith, warm golden horizon haze.
      s.sky_top_rgb = {0.15f, 0.40f, 0.78f};
      s.sky_horizon_rgb = {0.92f, 0.78f, 0.56f};
      s.ground_bounce_rgb = {0.26f, 0.22f, 0.16f};
      s.sun_direction = sun_dir_from_elev_az_deg(30.0f, -135.0f);
      s.sun_rgb = {1.14f, 0.90f, 0.64f};
      s.ambient_rgb = {0.30f, 0.29f, 0.28f};
      s.sh_top_rgb = {0.36f, 0.52f, 0.78f};
      s.sh_bottom_rgb = {0.25f, 0.20f, 0.14f};
      s.fog_rgb = {0.90f, 0.78f, 0.58f};
      s.fog_density = 0.00055f;
      s.exposure = 1.02f;
      break;
    case IblTodPreset::kDusk:
      // Dramatic low sunset sun (~8 deg), deep indigo-violet zenith, vivid orange-crimson horizon.
      s.sky_top_rgb = {0.11f, 0.14f, 0.36f};
      s.sky_horizon_rgb = {0.96f, 0.46f, 0.26f};
      s.ground_bounce_rgb = {0.28f, 0.16f, 0.11f};
      s.sun_direction = sun_dir_from_elev_az_deg(8.0f, -145.0f);
      s.sun_rgb = {1.18f, 0.56f, 0.28f};
      s.ambient_rgb = {0.21f, 0.18f, 0.24f};
      s.sh_top_rgb = {0.22f, 0.20f, 0.42f};
      s.sh_bottom_rgb = {0.30f, 0.16f, 0.10f};
      s.fog_rgb = {0.88f, 0.46f, 0.30f};
      s.fog_density = 0.00082f;
      s.exposure = 1.08f;
      break;
    case IblTodPreset::kNight:
      // Moonlight zenith, deep navy sky, subtle stadium ambient fill.
      s.sky_top_rgb = {0.02f, 0.04f, 0.11f};
      s.sky_horizon_rgb = {0.07f, 0.10f, 0.20f};
      s.ground_bounce_rgb = {0.06f, 0.07f, 0.10f};
      s.sun_direction = sun_dir_from_elev_az_deg(52.0f, -60.0f);
      s.sun_rgb = {0.30f, 0.38f, 0.58f};
      s.ambient_rgb = {0.11f, 0.13f, 0.19f};
      s.sh_top_rgb = {0.08f, 0.12f, 0.24f};
      s.sh_bottom_rgb = {0.07f, 0.08f, 0.11f};
      s.fog_rgb = {0.06f, 0.09f, 0.17f};
      s.fog_density = 0.00090f;
      s.exposure = 1.12f;
      break;
    case IblTodPreset::kNoon:
    default:
      // High neutral daylight sun (~58 deg), bright alpine blue sky, clean white-blue horizon.
      s.sky_top_rgb = {0.14f, 0.44f, 0.84f};
      s.sky_horizon_rgb = {0.78f, 0.85f, 0.93f};
      s.ground_bounce_rgb = {0.24f, 0.24f, 0.22f};
      s.sun_direction = sun_dir_from_elev_az_deg(58.0f, -48.0f);
      s.sun_rgb = {1.06f, 1.01f, 0.94f};
      s.ambient_rgb = {0.31f, 0.34f, 0.38f};
      s.sh_top_rgb = {0.42f, 0.58f, 0.86f};
      s.sh_bottom_rgb = {0.20f, 0.20f, 0.18f};
      s.fog_rgb = {0.78f, 0.84f, 0.91f};
      s.fog_density = 0.00042f;
      s.exposure = 1.00f;
      break;
  }
  return s;
}

std::unique_ptr<ISkyLightingModel> create_sky_lighting_model(std::string_view game_id,
                                                             const CircuitTrackLighting* track_settings,
                                                             IblTodPreset tod_preset,
                                                             std::string_view cubemap_vpath,
                                                             const TodSystem* tod_system,
                                                             std::string_view world_label) {
  const std::string id = lower_ascii(game_id);
  if (id == "fm3") {
    std::string cube = cubemap_vpath.empty() ? std::string("media/tracks/staticcarcubemap.xpr")
                                             : std::string(cubemap_vpath);
    return std::make_unique<BakedTrackLightingModel>(track_settings ? *track_settings : CircuitTrackLighting{},
                                                     std::move(cube));
  }
  if (id == "fm4" || id == "forza4" || id == "motorsport4") {
    std::string cube = cubemap_vpath.empty() ? std::string("media/tracks/staticcarcubemap.xpr")
                                             : std::string(cubemap_vpath);
    return std::make_unique<MultiTodIblLightingModel>(tod_preset, std::move(cube), track_settings);
  }
  if (id == "fh2") {
    return std::make_unique<Dynamic24hSkyModel>(/*mediterranean_palette=*/true, tod_system, std::string(world_label));
  }
  return std::make_unique<Dynamic24hSkyModel>(/*mediterranean_palette=*/false, tod_system, std::string(world_label));
}

std::unique_ptr<ISkyLightingModel> create_sky_lighting_model(const WorldManifest& manifest,
                                                             const CircuitTrackLighting* track_settings,
                                                             IblTodPreset tod_preset,
                                                             const TodSystem* tod_system) {
  return create_sky_lighting_model(manifest.game_id, track_settings, tod_preset, manifest.cubemap_vpath, tod_system,
                                   manifest.world_name);
}

}  // namespace world
