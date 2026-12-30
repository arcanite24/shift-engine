// Car sub-material classification, lamp cover transmittance/opacity parameters,
// interior albedo scale overrides, and active lamp emission helpers.
#pragma once

#include <cstdint>
#include <string_view>

#include "cars/shader_settings.h"
#include "drive/lamps.h"

namespace carview {

struct ShowroomPush;

// Returns true for glass techniques that sample car lights_lod0.xds / lights.xds in slot 1.
bool is_lamp_glass_slot1_technique(std::string_view technique);

// Configures kGlass lamp covers (detail_glass_*, lights_gls_*, lights_glass, light_glass,
// red_glass, and lamp cover parts) for two-pass multiply + additive rendering.
void configure_lamp_cover_draw(std::string_view technique, std::string_view part_name_l,
                               const cars::CarShaderOverrides& overrides, uint32_t& flags, bool& is_cover,
                               ShowroomPush& push);

// Returns true for flat-colour interior techniques (cockpit_solid always; cockpit_headliner /
// suede_headliner on retail FM3 shaders_v11 where CockpitHeadlinerColor shades against
// cp_hemi_k=1.0, while FH1/FH2 shaders_v16 keep car:interior_lod0.xds to avoid 4x blowout).
bool is_flat_interior_technique(std::string_view technique, bool is_v11_profile = false);

// Configures kInterior sub-material ID and per-car / per-technique albedo scaling.
void configure_interior_draw(std::string_view technique, const cars::CarShaderOverrides& overrides, float& submat_id,
                             ShowroomPush& push, const cars::ShaderSettingsSet* settings = nullptr);

// Configures kOpaque cutout flags, sub-material ID, and matte_colors / plastic2 PaintScale tint.
void configure_opaque_draw(std::string_view technique, std::string_view part_name_l,
                           const cars::CarShaderOverrides& overrides, uint32_t& flags, float& submat_id,
                           ShowroomPush& push, const cars::ShaderSettingsSet* settings = nullptr);

// Configures kLamp sub-material ID and retail shaders_v16 PaintScale (textured_reflector, drl*, head_light).
void configure_lamp_draw(std::string_view technique, const cars::CarShaderOverrides& overrides, float& submat_id,
                         ShowroomPush& push);

// Evaluates active lamp emission for `channel` and writes emissive tint + flag into `push`.
void apply_lamp_emission(drive::LampChannel channel, const drive::LampShaderVectors& vectors,
                         const drive::LampColorTable& colors, ShowroomPush& push);

}  // namespace carview
