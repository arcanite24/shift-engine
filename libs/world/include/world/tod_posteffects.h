// Xbox 360 FH2 Ribbon_00/TimeOfDay.xml <posteffects> loader and TimeOfDayA/B preset blender.
#pragma once

#include <string_view>

#include "world/tod.h"

namespace world {

// Parses <posteffects> from Ribbon_00/TimeOfDay.xml into `cfg` for sections that
// TrackSettings.xml omitted or left zeroed (filmicTone, toneAdaptiveExposure, bloom,
// tonemapDelay, cameraExposureRange). Returns true if any parameter was updated.
bool apply_tod_posteffects_xml(std::string_view xml_text, TrackPostConfig& cfg, std::string_view track_settings_xml);

// Evaluates TimeOfDayA / TimeOfDayB with continuous guest blend factor [0..1].
TodState evaluate_tod_blended(const TodSystem& sys, const TodClock& clock, bool preset_b_active, float preset_blend);

}  // namespace world
