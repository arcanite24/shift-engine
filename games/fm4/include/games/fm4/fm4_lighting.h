// FM4 TrackSettings.xml-driven Multi-TOD IBL sky lighting model and probe resolver.
#pragma once

#include <string>
#include <string_view>

#include "shift/vfs/vfs.h"
#include "world/sky_lighting.h"
#include "world/world_backend.h"

namespace shift::games::fm4 {

// Loads the highest-priority mounted FM4 TrackSettings.xml for `(track_name, ribbon_name, preset)`.
// Checks preset-specific XMLs (`tracksettings_<preset>.xml`), ribbon-level XML, then track-level XML.
bool load_fm4_track_settings_from_vfs(const shift::vfs::VirtualFileSystem& vfs, std::string_view track_name,
                                      std::string_view ribbon_name, world::IblTodPreset preset,
                                      world::CircuitTrackLighting& out_lighting, bool* out_preset_specific = nullptr,
                                      std::string* out_source_vpath = nullptr);

// Resolves the best mounted FM4 IBL cubemap probe for `(track_name, ribbon_name, preset)`.
std::string resolve_fm4_ibl_cubemap_vpath(const shift::vfs::VirtualFileSystem& vfs, std::string_view track_name,
                                          std::string_view ribbon_name, world::IblTodPreset preset,
                                          std::string_view fallback_vpath = {});

// Wraps world::MultiTodIblLightingModel and drives its SH hemisphere, sun direction/color,
// ambient, fog, skybox height offset, and exposure from mounted TrackSettings.xml.
class Fm4TrackSettingsIblModel final : public world::ISkyLightingModel {
 public:
  Fm4TrackSettingsIblModel(world::IblTodPreset preset, std::string probe_vpath,
                           const world::CircuitTrackLighting& track_settings, bool preset_specific_xml = false);

  world::SkyLightingKind kind() const override { return world::SkyLightingKind::kMultiTodIbl; }
  std::string_view name() const override { return name_; }
  world::IblTodPreset preset() const { return base_.preset(); }
  bool has_track_settings() const { return settings_.parsed; }
  const world::CircuitTrackLighting& track_settings() const { return settings_; }

  world::SkyLightingSample evaluate(float hour_of_day = 12.0f) const override;

 private:
  world::MultiTodIblLightingModel base_;
  world::CircuitTrackLighting settings_{};
  bool preset_specific_xml_ = false;
  std::string name_;
};

}  // namespace shift::games::fm4
