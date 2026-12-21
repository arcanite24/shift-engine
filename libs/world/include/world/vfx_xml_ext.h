// Retail effects.zip XML extensions: <Wind>, <BubbleMotion>, <Friction startFrom>,
// <SpinAxis type>, <specular_light_influence>, and forceEdgeOnFadeOff.
#pragma once

#include <cstdint>

namespace world {

struct ParticleXmlExt {
  float wind_influence = 0.0f;
  float wind_dir[3] = {1.0f, 0.0f, 0.0f};
  float wind_turbulence = 0.0f;
  bool has_wind_override = false;
  float bubble_amplitude = 0.0f;
  float bubble_frequency = 0.0f;
  float friction_start_from = 0.0f;
  uint8_t spin_axis_mode = 0u;
  float specular_light_influence = 0.0f;
  bool force_edge_on_fade_off = false;
};

}  // namespace world
