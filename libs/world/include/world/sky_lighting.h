// Pluggable Sky & Lighting Models (ARCH-23).
// Abstracts FM3 Static Baked Track lighting (TrackSettings.xml + staticCarCubemap.xpr),
// FH1/FH2 Dynamic 24-Hour Procedural Sky (realtimesky.zip + dynamicpost.zip), and
// FM4 Multi-TOD IBL presets behind a single title-agnostic ISkyLightingModel.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "world/tod.h"
#include "world/world_backend.h"

namespace world {

enum class SkyLightingKind : uint8_t {
  kBakedTrack = 0,   // FM3: static TrackSettings.xml + staticCarCubemap.xpr
  kDynamic24h = 1,   // FH1/FH2: continuous 24h solar arc + horizon scattering
  kMultiTodIbl = 2,  // FM4: Morning / Noon / Dusk IBL cubemap + HDR probe presets
};

enum class IblTodPreset : uint8_t {
  kMorning = 0,
  kNoon = 1,
  kAfternoon = 2,
  kDusk = 3,
  kNight = 4,
};

IblTodPreset parse_ibl_tod_preset(std::string_view s);
const char* ibl_tod_preset_name(IblTodPreset preset);

struct SkyLightingSample {
  SkyLightingKind kind = SkyLightingKind::kDynamic24h;
  std::array<float, 3> sky_top_rgb{0.18f, 0.42f, 0.78f};
  std::array<float, 3> sky_horizon_rgb{0.78f, 0.84f, 0.90f};
  std::array<float, 3> ground_bounce_rgb{0.22f, 0.21f, 0.19f};
  std::array<float, 3> sun_direction{0.42f, 0.78f, -0.45f};
  std::array<float, 3> sun_rgb{1.05f, 0.96f, 0.84f};
  std::array<float, 3> ambient_rgb{0.28f, 0.30f, 0.34f};
  std::array<float, 3> sh_top_rgb{0.42f, 0.52f, 0.68f};
  std::array<float, 3> sh_bottom_rgb{0.16f, 0.14f, 0.12f};
  std::array<float, 3> fog_rgb{0.76f, 0.81f, 0.87f};
  float fog_density = 0.0008f;
  float exposure = 1.0f;
  float skybox_height_offset = 0.0f;
  std::string cubemap_vpath;
};

class ISkyLightingModel {
 public:
  virtual ~ISkyLightingModel() = default;

  virtual SkyLightingKind kind() const = 0;
  virtual std::string_view name() const = 0;
  virtual SkyLightingSample evaluate(float hour_of_day = 12.0f) const = 0;
};

// FM3 Static Baked Track lighting driven by TrackSettings.xml + staticCarCubemap.xpr.
class BakedTrackLightingModel final : public ISkyLightingModel {
 public:
  explicit BakedTrackLightingModel(const CircuitTrackLighting& settings = {},
                                   std::string cubemap_vpath = "media/tracks/staticcarcubemap.xpr");

  SkyLightingKind kind() const override { return SkyLightingKind::kBakedTrack; }
  std::string_view name() const override { return "BakedTrack(TrackSettings.xml)"; }
  SkyLightingSample evaluate(float hour_of_day = 12.0f) const override;

 private:
  CircuitTrackLighting settings_;
  std::string cubemap_vpath_;
};

// Dynamic 24-Hour Procedural Sky & solar arc model.
class Dynamic24hSkyModel final : public ISkyLightingModel {
 public:
  explicit Dynamic24hSkyModel(bool mediterranean_palette = false, const TodSystem* tod_system = nullptr,
                              std::string world_label = {});

  SkyLightingKind kind() const override { return SkyLightingKind::kDynamic24h; }
  std::string_view name() const override {
    return (tod_system_ && tod_system_->loaded_tod) ? tod_name_ : proc_name_;
  }
  SkyLightingSample evaluate(float hour_of_day = 12.0f) const override;

 private:
  bool mediterranean_ = false;
  const TodSystem* tod_system_ = nullptr;
  std::string proc_name_;
  std::string tod_name_;
};

// FM4 Multi-TOD IBL lighting model (Morning / Noon / Afternoon / Dusk / Night probes).
class MultiTodIblLightingModel final : public ISkyLightingModel {
 public:
  explicit MultiTodIblLightingModel(IblTodPreset preset = IblTodPreset::kNoon, std::string probe_vpath = {},
                                    const CircuitTrackLighting* track_settings = nullptr);

  SkyLightingKind kind() const override { return SkyLightingKind::kMultiTodIbl; }
  std::string_view name() const override { return name_; }
  IblTodPreset preset() const { return preset_; }
  SkyLightingSample evaluate(float hour_of_day = 12.0f) const override;

 private:
  IblTodPreset preset_ = IblTodPreset::kNoon;
  std::string probe_vpath_;
  std::string name_;
  CircuitTrackLighting settings_;
  float skybox_height_offset_ = 0.0f;
};

// Factory selecting the canonical lighting model for any supported title id.
std::unique_ptr<ISkyLightingModel> create_sky_lighting_model(std::string_view game_id,
                                                             const CircuitTrackLighting* track_settings = nullptr,
                                                             IblTodPreset tod_preset = IblTodPreset::kNoon,
                                                             std::string_view cubemap_vpath = {},
                                                             const TodSystem* tod_system = nullptr,
                                                             std::string_view world_label = {});

std::unique_ptr<ISkyLightingModel> create_sky_lighting_model(const WorldManifest& manifest,
                                                             const CircuitTrackLighting* track_settings = nullptr,
                                                             IblTodPreset tod_preset = IblTodPreset::kNoon,
                                                             const TodSystem* tod_system = nullptr);

}  // namespace world
