// Retail effects.zip XML extensions: <Wind>, <BubbleMotion>, <Friction startFrom>,
// <SpinAxis type>, <specular_light_influence>, and forceEdgeOnFadeOff.
#pragma once

#include <array>
#include <string_view>

#include "world/vfx.h"

namespace world {

void parse_particle_effect_xml_ext(std::string_view xml, ParticleEffectDef& out);

void apply_particle_xml_ext_forces(const ParticleEffectDef& def, float age, float life, float step_dt,
                                   bool world_ambient, const std::array<float, 3>& wind_dir, float wind_speed,
                                   uint32_t seed, std::array<float, 3>& vel);

}  // namespace world
