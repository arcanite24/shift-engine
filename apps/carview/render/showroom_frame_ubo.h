// Frame uniform block (showroom.vert/frag, world.vert/frag, set 0 binding 0).
// Extracted from showroom.h so GPU frame UBO extensions never grow the header monolith.
#pragma once

#include <cstdint>

namespace carview {

struct ShowroomFrame {
  float view_projection[16];  // car space to Vulkan clip, column-major
  float eye[4];               // camera position in car space
  float key_light[4];         // towards the light, intensity
  float fill_light[4];
  float options[4];       // exposure, environment intensity, livery overlay, metallic paint's metal share
  float tint[4];          // light colour (linear rgb) for diffuse light: environment and both lights
  float reflect_tint[4];  // colour of environment reflections (linear rgb)
  float transparent_view_projection[16];  // glass and lamp covers; usually view_projection
  float stripe[4];                        // the factory stripe colour (linear rgb); set by the showroom
  float shadow_matrix[16];                // frame space to shadow map clip
  float shadow[4];                        // on, texel, strength, taps
  float shadow_bias[4];                   // normal offset (m), cockpit glass flag, hex-tile flag, packed shadow RGB
  float world_fade[4];                    // prop LOD distance, band, edge-fade start/end (m); band 0: off
  float drive[4];                         // xyz world up in car frame, w 1 in drive mode
  // Dynamic 24-hour Time-of-Day lighting & fog (sun_color[3] < 0 -> legacy midday constants).
  float sun_color[4] = {0.9695f, 0.8358f, 0.5840f, -1.0f};
  float sky_color[4] = {0.1687f, 0.2229f, 0.2746f, 0.0f};
  float ground_color[4] = {0.1788f, 0.1729f, 0.1024f, 0.0f};
  float fog_color[4] = {0.0910f, 0.1374f, 0.1446f, 975.0f};
  float fog_scatter[4] = {0.2233f, 0.2232f, 0.2232f, 5.0f};
  float fog_params[4] = {0.00045f, 200.0f, 4000.0f, 0.9f};
  float car_light_top[4] = {0.1687f, 0.2229f, 0.2746f, 1.0f};
  float car_light_bot[4] = {0.1788f, 0.1729f, 0.1024f, 150.0f};
  float shadow_matrix_far[16] = {};  // far cascade shadow matrix & dynamic cubemap basis
  float shadow_far_bias[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  float env_basis_x[4] = {1.0f, 0.0f, 0.0f, 0.0f};
  float env_basis_y[4] = {0.0f, 1.0f, 0.0f, 0.0f};
  float env_basis_z[4] = {0.0f, 0.0f, 1.0f, 0.0f};
  float paint_two_tone[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // paint shop, tint, cosmetic damage & dirt
  float paint_finish[4] = {0.0f, 0.25f, 0.0f, 0.0f};
  float damage_dirt[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  float damage_zones[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  float car_sun_color[4] = {0.464f, 0.400f, 0.280f, -1.0f};  // car direct sun (IBLDirectScaleCar)
  float shadow_matrix_mid[16] = {};                          // mid cascade shadow matrix & Phase B detail
  float shadow_mid_bias[4] = {0.0f, 0.0f, 0.0f, 2.0f};       // mid bias, 3-cascade, pcss, cascades
  float phase_b_params[4] = {0.0f, 0.0f, 0.0f, 0.0f};        // car_detail, rotor_glow, jitter, ssr
  float ambient_color[4] = {0.1717f, 0.2079f, 0.2229f, 1.0f};
  float cockpit_mfd[4] = {0.0f, 0.14f, 0.85f, 0.0f};     // speed, tach, fuel, boost
  float cockpit_mfd_ext[4] = {0.0f, 0.0f, 1.0f, 0.0f};   // gear, speed_display, flags, headlight_amt
  float damage_corners[4] = {0.0f, 0.0f, 0.0f, 0.0f};    // FL, FR, RL, RR breakage
  float paint_shader_a[4] = {1.55f, 0.90f, 1.0f, 0.0f};  // fresnel_index, fresnel_scalar, spec_cube, spec_amt
  float paint_shader_b[4] = {3.0f, 12.0f, 2.0f, 4.0f};   // spec_amount2, spec_power2, spec_amount3, spec_power3
  float paint_shader_c[4] = {0.0f, 0.0f, 1.0f, 5.0f};    // metal_color.rgb, metal_power
  float paint_shader_d[4] = {0.0f, 0.0f, 75.0f, 3.0f};   // metal_bias, metal_scale, spec_power, gauge_emissive
  float region_two_tone[3][4] = {{0, 0, 0, 4.0f}, {0, 0, 0, 4.0f}, {0, 0, 0, 4.0f}};
  float region_finish[3][4] = {{0, 0.25f, 0, 0}, {0, 0.25f, 0, 0}, {0, 0.25f, 0, 0}};
  float rim_shader[4] = {1.55f, 0.90f, 1.0f, 0.0f};       // fresnel_index, fresnel_scalar, cube_scale, override
  float rim_tint_dirt[4] = {1.0f, 1.0f, 1.0f, 0.0f};      // rim_tint.rgb, bit0=dirt_mask bit1=crush_weights
  float dyn_light_pos[6][4] = {};                         // xyz render-space pos, w radius (m)
  float dyn_light_col[6][4] = {};                         // rgb linear HDR color * intensity, w spec_scale
  float dyn_light_meta[4] = {0.0f, 0.0f, 0.0f, 0.0f};     // active count, rotor_front, rotor_rear, countdown_led_sec
  float mat_foliage_water[4] = {1.0f, 1.0f, 1.0f, 1.0f};  // rgb foliage SSS scale, w water foam scale
  float mat_water_deep[4] = {0.00121f, 0.00121f, 0.00182f, 0.0f};     // rgb deep water, w active (>0.5)
  float mat_water_shallow[4] = {0.04971f, 0.05448f, 0.06480f, 1.0f};  // rgb shallow water, w night emissive scale
  float mat_car_scales[4] = {1.0f, 1.0f, 1.0f, 1.0f};                 // clearcoat, flake, glass tint, glass spec
  float track_road_rotor[4] = {0.60f, 24.0f, 1.0f, 1.0f};             // road spec fb, gloss fb, spec mult, rotor glow
  float track_shadow_color[4] = {0.35f, 0.35f, 0.35f, 0.0f};          // rgb ShadowColor, w active (>0.5)
  float track_light_color[4] = {1.0f, 1.0f, 1.0f, 0.0f};              // rgb LightColor, w active (>0.5)
  float track_dark_color[4] = {0.18f, 0.20f, 0.24f, 0.0f};            // rgb DarkColor, w blend [0..1]
  float track_crowd_dark[4] = {0.501f, 0.521f, 0.541f, 60.0f};        // rgb Crowds dark tint, w sprite_dist (m)
  float track_crowd_light[4] = {1.5f, 1.5f, 1.5f, 0.0f};              // rgb Crowds light tint, w active (>0.5)
  float sh_l1_r[4] = {}, sh_l1_g[4] = {}, sh_l1_b[4] = {};            // 4-band L1 .sh probe [L0, L1y, L1z, L1x]
  float track_lightmap_params[4] = {1.4f, 0.0f, 0.05f, 0.0f};         // x lm_scale, y lm_bias, z ao_floor, w sh_blend
  float fog_scatter_range[4] = {5000.0f, 40000.0f, 0.0f, 1.0f};  // x sc_start, y sc_rampup, z c213.y lm_gain, w c213.z
  float emissive_switch[4] = {-1.0f, 0.0f, 0.0f, 0.0f};          // x c213.x thresh, y auth_lighting_active
  float fm3_road_spec1[4] = {}, fm3_road_spec2[4] = {}, fm3_sky_params[4] = {};  // FM3 c223/c224/c222+c249
  float car_lightmap_color[4] = {};  // rgb retail kind-8 psLightMapColour (c113 * 0.45 * switch_on_lights), w active
  // Next-Gen (FH2 XB1 ForzaTech) opt-in feature vectors — strictly zero on Retail..Ultra.
  float nextgen_flags[4] = {0.0f, 0.0f, 0.0f, 0.0f};     // x feature_mask, y pbr_ibl_tier, z foliage_tier, w water_tier
  float nextgen_weather[4] = {0.0f, 0.0f, 0.0f, 0.0f};   // x dampness, y wetness, z puddles, w rain_intensity
  float nextgen_weather2[4] = {1.0f, 0.0f, 0.0f, 0.4f};  // x raindrop_thresh, y car_beading, z cloud_sh_int, w wind_int
  float nextgen_ibl_params[4] = {0.0f, 0.0f, 0.0f,
                                 0.0f};                  // x max_cube_in_shadow, y veg_sss, z rt_refl, w spec_aa_k_grad
  float nextgen_world_xz[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // x world_ox, y world_oz, z cloud_sh_blend, w cloud_sh_at_cam
  float nextgen_radiosity[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // x head, y tail, z ind_l, w ind_r
};
static_assert(sizeof(ShowroomFrame) == 1680);

}  // namespace carview
