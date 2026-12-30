// Shared body of showroom.frag and showroom_opaque.frag (SHOWROOM_OPAQUE_NO_DISCARD).
#ifdef SHOWROOM_OPAQUE_NO_DISCARD
layout(early_fragment_tests) in;
#endif
precision highp int;
// Keep UBO/SSBO/push-constant/sampler/interface declarations highp so vertex-to-fragment
// stage precision matches showroom.vert and avoids NVIDIA 621.14 nvgpucomp64 RelaxedPrecision
// crashes on interface/sampler bindings; helper functions and main() switch to mediump below.
precision highp float;
// carview showroom: car shader with Paint Shop finishes (Normal, Metallic
// flake, Matte, Two-Tone Pearlescent, Chrome, Carbon, Wood, Camo), 1024^2
// composited LiveryMasks vinyl layer stack, window tint, cosmetic impact
// scratches/dents, cracked glass, and dynamic body/tyre dirt & mud.
// Spec: FORMAT-CARS (Materials, Paint, Brakes, Lights, glass and shadow).

layout(set = 0, binding = 0) uniform Frame {
  highp mat4 view_projection;
  highp vec4 eye;
  vec4 key_light;
  vec4 fill_light;
  vec4 options;
  vec4 tint_light;
  vec4 reflect_tint;
  highp mat4 transparent_view_projection;  // glass and lamp covers
  vec4 stripe;  // the factory stripe colour (linear rgb)
  highp mat4 shadow_matrix;  // the drive's sun shadow (world.frag's block)
  highp vec4 shadow;
  highp vec4 shadow_bias;
  highp vec4 world_fade;
  vec4 drive;  // xyz world up in the car frame, w 1 in the drive: sun and sky lighting
  vec4 sun_color;      // rgb dynamic sun colour, w shadow_intensity [0..1] (<0 uses legacy noon)
  vec4 sky_color;      // rgb dynamic HLTopColour, w switch_on_lights [0..1]
  vec4 ground_color;   // rgb dynamic HLBottomColour, w day_night_post [0..1]
  highp vec4 fog_color;      // rgb dynamic FogColour, w fog_start
  vec4 fog_scatter;    // rgb dynamic FogSunScatterColour, w fog_scatter_power
  highp vec4 fog_params;     // x fog_density_scale, y height_start, z height_end, w height_fade_amount
  vec4 car_light_top;  // rgb CarHLColourTop, w ibl_ambient_scale
  highp vec4 car_light_bot;  // rgb CarHLColourBottom, w eye_game_y
  highp mat4 shadow_matrix_far;  // Far cascade orthographic sun shadow matrix
  highp vec4 shadow_far_bias;    // x far normal bias, y far on (>0.5), z dyn env cube on (>0.5), w mirror on (>0.5)
  highp vec4 env_basis_x;        // xyz game X in render space, w real_time_sec
  vec4 env_basis_y;        // xyz game Y in render space
  vec4 env_basis_z;        // xyz game Z in render space
  vec4 paint_two_tone;     // rgb secondary linear color, w two_tone_power
  vec4 paint_finish;       // x finish (0..7), y two_tone_scale, z two_tone_bias, w window_tint (0..1)
  vec4 damage_dirt;        // x body_dirt, y tyre_dirt, z glass_crack, w scratch_amount
  vec4 damage_zones;       // x front, y rear, z left, w right (0..1)
  vec4 car_sun_color;      // rgb sun scaled by IBLDirectScaleCar, w ibl_direct_car (<0 fallback)
  highp mat4 shadow_matrix_mid;  // Mid cascade orthographic sun shadow matrix (~90m)
  highp vec4 shadow_mid_bias;    // x mid bias, y 3-cascade (>0.5), z pcss (0/1/2), w cascades (2/3)
  highp vec4 phase_b_params;     // x car_detail, y rotor_glow, z frame_jitter, w ssr_active
  vec4 ambient_color;      // rgb TimeOfDayA AmbientColour, w ibl_ambient_scale
  vec4 cockpit_mfd;        // x speed_norm, y tach_norm, z fuel_norm, w boost_norm
  vec4 cockpit_mfd_ext;    // x gear (-1=R,0=N,1..8), y speed_display, z flags, w headlight_amt
  vec4 damage_corners;     // x corner_fl, y corner_fr, z corner_rl, w corner_rr
  vec4 paint_shader_a;     // x fresnel_index, y fresnel_scalar, z spec_cube_scalar, w spec_amount
  vec4 paint_shader_b;     // x spec_amount2, y spec_power2, z spec_amount3, w spec_power3
  vec4 paint_shader_c;     // xyz metal_color, w metal_power
  vec4 paint_shader_d;     // x metal_bias, y metal_scale, z spec_power, w gauge_emissive_scale
  vec4 region_two_tone[3]; // 0=hood, 1=wing, 2=mirrors: rgb secondary linear, w two_tone_power
  vec4 region_finish[3];   // 0=hood, 1=wing, 2=mirrors: x finish, y tt_scale, z tt_bias, w active
  vec4 rim_shader;         // x fresnel_index, y fresnel_scalar, z cube_scale, w has_override
  vec4 rim_tint_dirt;      // xyz rim_tint, w bit0=has_car_dirt_mask bit1=has_car_crush_weights
  highp vec4 dyn_light_pos[6];   // xyz car-frame pos, w radius (m)
  vec4 dyn_light_col[6];   // rgb linear color * intensity, w specular_scale
  vec4 dyn_light_meta;     // x active_count [0..6], y rotor_glow_front, z rotor_glow_rear, w countdown_led_sec
  vec4 mat_foliage_water;  // rgb foliage SSS scale, w water foam scale
  vec4 mat_water_deep;     // rgb linear deep water, w active (>0.5)
  vec4 mat_water_shallow;  // rgb linear shallow water, w night emissive scale
  vec4 mat_car_scales;     // x clearcoat, y flake, z glass tint, w glass spec
  highp vec4 track_road_rotor;  // x road spec fb, y gloss fb, z spec mult, w rotor glow
  vec4 track_shadow_color; // rgb TrackSettings ShadowColor, w active (>0.5)
  vec4 track_light_color;  // rgb TrackSettings LightColor, w active (>0.5)
  vec4 track_dark_color;   // rgb TrackSettings DarkColor, w blend [0..1]
  highp vec4 track_crowd_dark;  // rgb Crowds dark tint, w sprite_dist (m)
  vec4 track_crowd_light;  // rgb Crowds light tint, w active (>0.5)
  vec4 sh_l1_r;            // 4-band L1 .sh probe R [L0, L1y, L1z, L1x]
  vec4 sh_l1_g;            // 4-band L1 .sh probe G [L0, L1y, L1z, L1x]
  vec4 sh_l1_b;            // 4-band L1 .sh probe B [L0, L1y, L1z, L1x]
  vec4 track_lightmap_params;  // x lm_scale, y lm_bias, z ao_floor, w sh_blend [0..1]
  highp vec4 fog_scatter_range;  // x FogSunScatterStartDistance, y RampupDistance, z c213.y lm_gain, w c213.z em_gain
  vec4 emissive_switch;          // x c213.x SwitchOnLights threshold [-1..1], y auth_lighting_active
  vec4 fm3_road_spec1;           // PS c223: RoadSpec, RoadSpec2, RoadSkid, RoadSkid2
  vec4 fm3_road_spec2;           // PS c224: RoadGloss, RoadGloss2, DarkPoint, LightPoint
  vec4 fm3_sky_params;           // x c222.x SkyScale, y c249.y TimeGain.y, z c249.w TimeGain.w, w active (>0.5)
  vec4 car_lightmap_color;       // rgb retail kind-8 psLightMapColour (c113), w active (>0.5)
  highp vec4 nextgen_flags;      // x feature_mask, y pbr_ibl_tier, z foliage_tier, w water_tier
  vec4 nextgen_weather;          // x dampness, y wetness, z puddles, w rain_intensity
  vec4 nextgen_weather2;         // x raindrop_thresh, y car_beading, z cloud_sh_int, w wind_int
  vec4 nextgen_ibl_params;       // x max_cube_in_shadow, y veg_sss, z rt_refl, w spec_aa_k_grad
  highp vec4 nextgen_world_xz;   // x world_ox, y world_oz, z cloud_sh_blend, w cloud_sh_at_cam
  vec4 nextgen_radiosity;        // x head, y tail, z ind_l, w ind_r
} frame;
layout(set = 0, binding = 1) uniform samplerCube environment;
layout(set = 0, binding = 2) uniform sampler2DArrayShadow shadow_map;
layout(set = 0, binding = 3) uniform sampler2D headlight_cookie;
struct HeadlightBeam {
  highp mat4 proj;
  highp vec4 origin_range;
  highp vec4 dir_power;
  vec4 color;
};
layout(set = 0, binding = 4) uniform Headlights {
  highp vec4 count_night;
  HeadlightBeam beams[24];
  highp mat4 shadow_vp[4];
} headlights;
layout(set = 0, binding = 5) uniform sampler2D mirror_map;
struct CarInstanceGpu {
  highp mat4 model;
  vec4 stripe;
  vec4 lamp_rgb[40];
  vec4 pad;
};
layout(std430, set = 0, binding = 6) readonly buffer CarInstances { CarInstanceGpu car_instances[]; };
layout(set = 0, binding = 7) uniform samplerCube static_environment;
layout(set = 0, binding = 8) uniform sampler2D shared_dirt_pattern;
layout(set = 0, binding = 9) uniform sampler2D shared_dirt_mask;
layout(set = 0, binding = 10) uniform sampler2D shared_glass_crack;
layout(set = 0, binding = 11) uniform sampler2DArray shadow_depth_raw;
layout(set = 0, binding = 14) uniform sampler2DShadow headlight_shadow_atlas;
struct Xb1LightGpu {
  highp vec4 pos_radius;
  highp vec4 dir_cos;
  highp vec4 color_type;
  highp vec4 spot_params;
};
layout(std430, set = 0, binding = 16) readonly buffer Xb1ForwardPlusBuf {
  uvec4 grid_dims;             // x=nx(16), y=ny(8), z=nz(24), w=active_light_count(0..64)
  highp vec4 depth_params;     // x=log_scale, y=log_bias, z=inv_width, w=inv_height
  highp vec4 cam_fwd_near;     // xyz=camera forward unit dir, w=near_plane
  highp vec4 shadow_params;    // x=csm4_active, y=pssm_active, z=csm3_bias, w=pssm_inv_size
  highp vec4 pssm_biases;      // x=pssm0_bias, y=pssm1_bias, z=pssm2_bias, w=border_blend_width
  highp mat4 csm3_matrix;      // World CSM cascade 3
  highp mat4 pssm_matrix[3];   // Hero Car PSSM cascades 0..2
  Xb1LightGpu lights[64];      // Clustered Forward+ lights
  uint cluster_grid[3072];     // 16*8*24 packed (offset_24b << 8u) | count_8b
  uint cluster_indices[16384]; // Flat index list into lights[]
} fplus;

layout(set = 1, binding = 0) uniform sampler2D slot0;
layout(set = 1, binding = 1) uniform sampler2D slot1;
layout(set = 1, binding = 2) uniform sampler2D livery;
layout(set = 1, binding = 3) uniform sampler2D normal_map;
layout(set = 1, binding = 4) uniform sampler2D damage_map;

layout(push_constant) uniform Draw {
  highp mat4 model;
  highp vec4 uv0;
  highp vec4 uv1;
  vec4 tint;
  highp vec4 params;
} draw;

layout(location = 0) in highp vec3 v_position;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in highp vec2 v_uv0;
layout(location = 3) in highp vec2 v_uv1;
layout(location = 4) in vec4 v_prt_sh;
layout(location = 5) flat in uint v_instance;
layout(location = 6) in vec3 v_tangent;
layout(location = 7) in vec3 v_bitangent;
layout(location = 8) in highp vec3 v_local_pos;
layout(location = 9) in highp vec3 v_hub_radial;
layout(location = 10) in float v_tex_damage;

layout(location = 0) out mediump vec4 out_color;

precision mediump float;

const uint kOpaque = 0u, kPaint = 1u, kGlass = 2u, kLamp = 3u, kInterior = 4u, kGauge = 5u,
           kTyre = 6u, kRim = 7u, kCaliper = 8u, kChrome = 9u, kCarbon = 10u, kWorld = 11u;
const uint kFlagSlot1 = 1u, kFlagMetallic = 2u, kFlagBlurRim = 4u, kFlagLivery = 8u, kFlagNoSlot0 = 16u, kFlagStripe = 32u, kFlagRimPaint = 32u, kFlagFlat = 64u,
           kFlagRaceLivery = 128u, kFlagGrille = 256u, kFlagCutout = 512u, kFlagCover = 1024u,
           kFlagLampEmissive = 2048u, kFlagMirror = 4096u, kFlagInstanced = 8192u,
           kFlagNormalMap = 524288u, kFlagNormalUv1 = 1048576u, kFlagDamageMap = 2097152u,
           kFlagCarbonTex = 4194304u, kFlagHasBlurMesh = 8388608u;

vec3 encode_srgb(vec3 c) {
  c = max(c, vec3(0.0));
  return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

layout(constant_id = 0) const bool kLinearOut = false;
layout(constant_id = 2) const bool kMobileFast = false;
layout(constant_id = 3) const bool kCarClean = false;
layout(constant_id = 5) const bool kEnableCarDetail = true;
layout(constant_id = 6) const bool kEnvProbe = false;
layout(constant_id = 8) const bool kThreeCascades = true;
layout(constant_id = 9) const bool kEnableSsr = true;
// 0 = full/player opaque (Autoshow/MFD/Mirrors/Wood/Camo), 1 = instanced drive opaque (AI/traffic),
// 2 = glass_mul (lamp lens transmittance), 3 = glass_add (lamp cover reflection),
// 4 = glass_blend (windows, defrost lines, blur rims),
// 5 = player drive opaque (Drive-only lean player exterior: strips MFD/kMask/gauges/mirrors/Wood/Camo/Autoshow).
layout(constant_id = 10) const int kCarPassMode = 0;
layout(constant_id = 11) const bool kDriveMode = false;
layout(constant_id = 12) const bool kCarDayOnly = false;
layout(constant_id = 13) const bool kCarFm3Fm4 = true;
layout(constant_id = 14) const bool kCarNextGen = true;
vec3 filmic_showroom(vec3 x) {
  // Soft Hable shoulder for standalone UNORM showroom (drive.w < 0.5) so HDR
  // staticcarcubemap.xpr 80-97 studio strips roll cleanly without clipping white paint.
  const float A = 0.22, B = 0.30, C = 0.10, D = 0.20, E = 0.01, F = 0.30;
  vec3 num = (x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F) - E / F;
  float w = 8.0;
  float den = (w * (A * w + C * B) + D * E) / (w * (A * w + B) + D * F) - E / F;
  return clamp(num / den, vec3(0.0), vec3(1.0));
}
vec3 sanitize_hdr(vec3 c, float hi) {
  c = mix(vec3(0.0), c, greaterThanEqual(c, vec3(0.0)));
  return mix(vec3(0.0), min(c, vec3(hi)), lessThan(c, vec3(32768.0)));
}
vec3 safe_unit(highp vec3 v, vec3 fallback) {
  highp float l2 = dot(v, v);
  return l2 > 1e-8 ? vec3(v * inversesqrt(l2)) : fallback;
}
vec3 safe_half_vec(highp vec3 a, highp vec3 b) {
  highp vec3 s = a + b;
  highp float l2 = dot(s, s);
  return l2 > 1e-6 ? vec3(s * inversesqrt(l2)) : vec3(0.0);
}
highp float safe_spec_pow(highp float x, highp float e) {
  highp float xc = clamp(x, 0.0, 1.0);
  return xc > 1e-4 ? pow(xc, e) : 0.0;
}
vec3 out_rgb(vec3 c) {
  if (kLinearOut) return sanitize_hdr(c, 64.0);
  c = sanitize_hdr(c, 64.0);
  if (!kDriveMode && frame.drive.w < 0.5) return encode_srgb(filmic_showroom(c * 1.65));
  return encode_srgb(c);
}

const vec3 kSunColour = vec3(0.9695, 0.8358, 0.584);
const vec3 kSkyColour = vec3(0.1687, 0.2229, 0.2746);
const vec3 kGroundColour = vec3(0.1788, 0.1729, 0.1024);
const vec3 kSkyHorizon = vec3(0.42, 0.56, 0.72);
const vec3 kSkyZenith = vec3(0.05, 0.16, 0.50);
const vec3 kDirtReflect = vec3(0.50, 0.29, 0.15);

float hash21(highp vec2 p) {
  highp vec2 q = fract(p * vec2(123.34, 456.21));
  q += dot(q, q + 45.32);
  return float(fract(q.x * q.y));
}

float vnoise(highp vec2 p) {
  highp vec2 i = floor(p);
  highp vec2 f = fract(p);
  highp vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), float(u.x)),
             mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), float(u.x)), float(u.y));
}

float fbm(highp vec2 p) {
  float v = 0.0, a = 0.5;
  for (int i = 0; i < 4; ++i) {
    v += a * vnoise(p);
    p *= 2.07;
    a *= 0.5;
  }
  return v;
}

vec2 hash22(highp vec2 p) {
  highp vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
  p3 += dot(p3, p3.yzx + 33.33);
  return vec2(fract((p3.xx + p3.yz) * p3.zy));
}

// Geometric Specular Anti-Aliasing (Kaplanyan/Hill normal-variance roughness clamping):
// clamps Blinn-Phong exponents and GGX roughness along high-curvature body creases, trim, and glass.
highp float spec_aa_power(highp float p, highp float normal_var) {
  highp float r2 = 2.0 / max(p + 2.0, 2.001);
  highp float r2_aa = clamp(r2 + normal_var, 1e-4, 0.99);
  return max(2.0 / r2_aa - 2.0, 2.0);
}

// Isotropic GGX normal distribution function (FP32 to avoid FP16 FTZ divide-by-zero at alpha=0.065).
highp float ggx_d(highp float nh, highp float alpha) {
  highp float nhc = clamp(nh, 0.0, 1.0);
  highp float a2 = alpha * alpha;
  highp float denom = nhc * nhc * (a2 - 1.0) + 1.0;
  return min(a2 / max(3.14159265 * denom * denom, 1e-5), 120.0);
}

// Burley / Heitz Anisotropic GGX NDF for radial brushed-iron brake rotors (FP32 to avoid FTZ +INF).
highp float aniso_ggx_d(highp vec3 n, highp vec3 h, highp vec3 t, highp vec3 b, highp float at, highp float ab) {
  highp float th = dot(t, h);
  highp float bh = dot(b, h);
  highp float nh = clamp(dot(n, h), 0.0, 1.0);
  highp float a2 = at * ab;
  highp vec3 d = vec3(ab * th, at * bh, a2 * nh);
  highp float d2 = dot(d, d);
  highp float s = a2 / max(d2, 1e-6);
  return min((a2 * s * s) / 3.14159265, 120.0);
}

// Multiscale anti-aliased stochastic metallic flake glint (Deliot & Belcour 2023):
// projects pixel footprint into continuous pyramid mip levels so flakes sparkle crisply up close
// and converge smoothly into broad metallic GGX at speed/distance (zero shimmer at 150+ mph).
float eval_multiscale_flake(vec3 local_pos, vec3 n, vec3 h, vec3 T, vec3 B, float freq, float detail_on) {
  // Triplanar dominant-plane projection in car-local space (locked to body panels, never swims).
  vec3 an = abs(n);
  vec2 fuv = (an.y >= an.x && an.y >= an.z) ? local_pos.xz
           : (an.x >= an.z)                 ? local_pos.zy
                                            : local_pos.xy;
  vec2 duv = max(abs(dFdx(fuv)), abs(dFdy(fuv)));
  float fp = max(duv.x, duv.y);
  float lod = log2(max(fp * freq, 1.0));
  // Smooth convergence to zero discrete shimmer when pixel footprint spans many flakes.
  float vis = 1.0 - smoothstep(0.25, 3.2, lod);
  if (vis <= 0.002) return 0.0;

  float l0 = floor(clamp(lod, 0.0, 3.0));
  float l1 = min(l0 + 1.0, 3.0);
  float frac_l = clamp(lod - l0, 0.0, 1.0);

  float s0 = freq / exp2(l0);
  float s1 = freq / exp2(l1);
  vec2 h0 = hash22(floor(fuv * s0)) * 2.0 - 1.0;
  vec3 nf0 = normalize(n + (T * h0.x + B * h0.y) * 0.22);
  float g0 = min(ggx_d(max(dot(nf0, h), 0.0), 0.24) * 0.016, 1.25);
  if (detail_on < 0.5) return g0 * vis;
  vec2 h1 = hash22(floor(fuv * s1) + vec2(37.1, 91.7)) * 2.0 - 1.0;
  vec3 nf1 = normalize(n + (T * h1.x + B * h1.y) * 0.18);
  float g1 = min(ggx_d(max(dot(nf1, h), 0.0), 0.28) * 0.016, 1.15);
  return mix(g0, g1, frac_l) * vis;
}

// Planckian blackbody thermal ramp (900 K -> 1450 K) for glowing brake rotors under hard braking.
vec3 blackbody_rotor_rgb(float heat) {
  float h = clamp(heat, 0.0, 1.0);
  if (h <= 0.02) return vec3(0.0);
  float t = (h - 0.02) / 0.98;
  float radiance = t * t * (kLinearOut ? 11.5 : 3.2);
  vec3 tint = vec3(clamp(0.85 + 0.15 * t, 0.0, 1.0),
                   clamp(0.06 + 0.54 * t * t, 0.0, 1.0),
                   clamp(0.01 + 0.22 * t * t * t, 0.0, 1.0));
  return tint * radiance;
}

vec3 drive_env(vec3 dir, float lod) {
  vec3 up = dot(frame.drive.xyz, frame.drive.xyz) > 1e-6 ? normalize(frame.drive.xyz) : vec3(0.0, 1.0, 0.0);
  vec3 sun = dot(frame.key_light.xyz, frame.key_light.xyz) > 1e-6 ? normalize(frame.key_light.xyz) : vec3(0.0, 1.0, 0.0);
  float rough = lod / 7.0;
  float h = dot(dir, up);
  float sun_vis = frame.sun_color.w >= 0.0 ? smoothstep(-0.08, 0.14, dot(sun, up)) : 1.0;
  vec3 sun_col = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : kSunColour;
  vec3 hor_col = frame.sun_color.w >= 0.0 ? max(frame.fog_color.rgb * 2.0, frame.sky_color.rgb * 1.2) : kSkyHorizon;
  vec3 zen_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb * 0.75 : kSkyZenith;
  vec3 gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb * 1.6 : kDirtReflect;
  vec3 sky = mix(hor_col, zen_col, pow(clamp(h, 0.0, 1.0), 0.55));
  float toward = max(dot(dir, sun), 0.0);
  vec3 haze_c = frame.sun_color.w >= 0.0 ? frame.fog_scatter.rgb : vec3(0.80, 0.70, 0.55);
  sky = mix(sky, haze_c, pow(toward, 6.0) * (1.0 - clamp(h, 0.0, 1.0)) * 0.55 * sun_vis);
  sky += sun_col * pow(toward, mix(48.0, 6.0, rough)) * mix(0.9, 0.25, rough) * sun_vis;
  float edge = mix(0.02, 0.5, rough);
  return mix(gnd_col * (0.85 + 0.15 * clamp(-h * 3.0, 0.0, 1.0)), sky, smoothstep(-edge, edge, h));
}

// Balanced symmetric concentric PCF disk (inner 4 + outer 8 + mid 4) for noise-free
// hardware bilinear PCF on curved car body panels (zero IGN dither / zero 2x2 quad acne).
const vec2 kCarShadowDisk[16] = vec2[16](
    vec2( 0.3880,  0.1607), vec2(-0.1607,  0.3880),
    vec2(-0.3880, -0.1607), vec2( 0.1607, -0.3880),
    vec2( 1.0000,  0.0000), vec2( 0.7071,  0.7071),
    vec2( 0.0000,  1.0000), vec2(-0.7071,  0.7071),
    vec2(-1.0000,  0.0000), vec2(-0.7071, -0.7071),
    vec2( 0.0000, -1.0000), vec2( 0.7071, -0.7071),
    vec2( 0.5091,  0.5091), vec2(-0.5091,  0.5091),
    vec2(-0.5091, -0.5091), vec2( 0.5091, -0.5091));

highp float ign_shadow() {
  highp vec2 k = vec2(0.06711056, 0.00583715);
  return fract(52.9829189 * fract(dot(gl_FragCoord.xy, k)));
}

float sample_cascade_pcf(highp vec4 s, highp float layer) {
  highp vec2 uv = s.xy * 0.5 + 0.5;
  if (!kMobileFast && frame.shadow.w > 1.5) {
    highp float t = frame.shadow.y * 0.70;
    float acc = 0.0;
    acc += texture(shadow_map, vec4(clamp(uv + vec2(-t, -t), vec2(0.0005), vec2(0.9995)), layer, s.z)) * 1.0;
    acc += texture(shadow_map, vec4(clamp(uv + vec2(0.0, -t), vec2(0.0005), vec2(0.9995)), layer, s.z)) * 2.0;
    acc += texture(shadow_map, vec4(clamp(uv + vec2(t, -t), vec2(0.0005), vec2(0.9995)), layer, s.z)) * 1.0;
    acc += texture(shadow_map, vec4(clamp(uv + vec2(-t, 0.0), vec2(0.0005), vec2(0.9995)), layer, s.z)) * 2.0;
    acc += texture(shadow_map, vec4(clamp(uv, vec2(0.0005), vec2(0.9995)), layer, s.z)) * 4.0;
    acc += texture(shadow_map, vec4(clamp(uv + vec2(t, 0.0), vec2(0.0005), vec2(0.9995)), layer, s.z)) * 2.0;
    acc += texture(shadow_map, vec4(clamp(uv + vec2(-t, t), vec2(0.0005), vec2(0.9995)), layer, s.z)) * 1.0;
    acc += texture(shadow_map, vec4(clamp(uv + vec2(0.0, t), vec2(0.0005), vec2(0.9995)), layer, s.z)) * 2.0;
    acc += texture(shadow_map, vec4(clamp(uv + vec2(t, t), vec2(0.0005), vec2(0.9995)), layer, s.z)) * 1.0;
    return acc * 0.0625;
  }
  if (frame.shadow.w > 1.5) {
    highp float t = frame.shadow.y * 0.65;
    highp vec2 uv0 = clamp(uv + vec2(-t, -t), vec2(0.0005), vec2(0.9995));
    highp vec2 uv1 = clamp(uv + vec2(t, -t), vec2(0.0005), vec2(0.9995));
    highp vec2 uv2 = clamp(uv + vec2(-t, t), vec2(0.0005), vec2(0.9995));
    highp vec2 uv3 = clamp(uv + vec2(t, t), vec2(0.0005), vec2(0.9995));
    return 0.25 * (texture(shadow_map, vec4(uv0, layer, s.z)) + texture(shadow_map, vec4(uv1, layer, s.z)) +
                   texture(shadow_map, vec4(uv2, layer, s.z)) + texture(shadow_map, vec4(uv3, layer, s.z)));
  }
  highp vec2 uvc = clamp(uv, vec2(0.0005), vec2(0.9995));
  return texture(shadow_map, vec4(uvc, layer, s.z));
}

float sample_cascade_car(highp vec4 s, highp float layer, float pcss_mode, float cascade_scale) {
  if (kMobileFast || pcss_mode < 0.5) return sample_cascade_pcf(s, layer);
  highp vec2 uv = s.xy * 0.5 + 0.5;
  highp float radius = (pcss_mode > 1.5 ? 1.85 : 1.50) * cascade_scale;
  highp float filter_uv = frame.shadow.y * radius;
  int taps = pcss_mode > 1.5 ? 16 : 12;
  float lit = 0.0;
  float wsum = 0.0;
  for (int i = 0; i < taps; ++i) {
    float w = (i < 4) ? 1.35 : ((i < 12) ? 0.85 : 1.05);
    highp vec2 o = vec2(kCarShadowDisk[i]) * filter_uv;
    highp vec2 suv = clamp(uv + o, vec2(0.0005), vec2(0.9995));
    lit += texture(shadow_map, vec4(suv, layer, s.z)) * w;
    wsum += w;
  }
  return lit / wsum;
}

float sample_cascade_pcf_fast(highp vec4 s, highp float layer) {
  highp vec2 uvc = clamp(s.xy * 0.5 + 0.5, vec2(0.0005), vec2(0.9995));
  return texture(shadow_map, vec4(uvc, layer, s.z));
}

// FH2 Xbox One 16-tap gather4_c tent PCF: (1-fx, 1, 1, fx) x (1-fy, 1, 1, fy) * (1/9).
float xb1_sample_car_tent16(highp vec4 sc, highp float layer, highp float inv_size) {
  highp vec2 uv = sc.xy * 0.5 + 0.5;
  highp float sz = 1.0 / max(inv_size, 1e-6);
  highp vec2 tc = clamp(uv, vec2(inv_size * 1.5), vec2(1.0 - inv_size * 1.5)) * sz - 0.5;
  highp vec2 base = floor(tc);
  highp vec2 f = clamp(tc - base, vec2(0.0), vec2(1.0));
  highp vec4 g00 = textureGather(shadow_map, vec3(base * inv_size, layer), sc.z);
  highp vec4 g10 = textureGather(shadow_map, vec3((base + vec2(2.0, 0.0)) * inv_size, layer), sc.z);
  highp vec4 g01 = textureGather(shadow_map, vec3((base + vec2(0.0, 2.0)) * inv_size, layer), sc.z);
  highp vec4 g11 = textureGather(shadow_map, vec3((base + vec2(2.0, 2.0)) * inv_size, layer), sc.z);
  highp float w0x = 1.0 - f.x, w3x = f.x;
  highp float r0 = (g00.w * w0x + g00.z + g10.w + g10.z * w3x) * (1.0 - f.y);
  highp float r1 = (g00.x * w0x + g00.y + g10.x + g10.y * w3x);
  highp float r2 = (g01.w * w0x + g01.z + g11.w + g11.z * w3x);
  highp float r3 = (g01.x * w0x + g01.y + g11.x + g11.y * w3x) * f.y;
  return clamp(float((r0 + r1 + r2 + r3) * 0.11111111), 0.0, 1.0);
}

// FH2 Xbox One 3-Cascade Car PSSM + 4-Cascade World CSM with 5% border blend & 16-tap tent PCF (blob_173 min(pssm, csm)).
float drive_shadow_xb1(highp vec3 p, vec3 n) {
  highp float inv_sz = frame.shadow.y;
  highp float bw = max(fplus.pssm_biases.w, 0.01);
  vec3 sun_dir = normalize(frame.key_light.xyz);
  float ndl_s = clamp(dot(n, sun_dir), 0.0, 1.0);
  highp vec3 bias_u = normalize(vec3(n) * (0.95 + 1.25 * (1.0 - ndl_s)) + vec3(sun_dir) * (0.65 + 0.85 * (1.0 - ndl_s)));

  float csm_lit = 1.0;
  if (fplus.shadow_params.x > 0.5) {
    highp vec4 sc[4];
    sc[0] = frame.shadow_matrix * vec4(p + bias_u * min(frame.shadow_bias.x, 0.045), 1.0);
    sc[1] = frame.shadow_matrix_mid * vec4(p + bias_u * min(frame.shadow_mid_bias.x, 0.10), 1.0);
    sc[2] = frame.shadow_matrix_far * vec4(p + bias_u * min(frame.shadow_far_bias.x, 0.24), 1.0);
    sc[3] = fplus.csm3_matrix * vec4(p + bias_u * min(fplus.shadow_params.z, 0.48), 1.0);
    for (int ci = 0; ci < 4; ++ci) {
      highp vec2 uv = sc[ci].xy * 0.5 + 0.5;
      highp float edge = min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y));
      if (edge > 0.0 && sc[ci].z > 0.0 && sc[ci].z < 1.0) {
        float curr = xb1_sample_car_tent16(sc[ci], float(ci), inv_sz);
        if (edge < bw) {
          float w_curr = clamp(float(edge / bw), 0.0, 1.0);
          float nxt = 1.0;
          if (ci < 3) {
            highp vec2 nuv = sc[ci + 1].xy * 0.5 + 0.5;
            highp float nedge = min(min(nuv.x, nuv.y), min(1.0 - nuv.x, 1.0 - nuv.y));
            if (nedge > 0.0 && sc[ci + 1].z > 0.0 && sc[ci + 1].z < 1.0) {
              nxt = xb1_sample_car_tent16(sc[ci + 1], float(ci + 1), inv_sz);
            }
          }
          csm_lit = mix(nxt, curr, w_curr);
        } else {
          csm_lit = curr;
        }
        break;
      }
    }
  }

  float pssm_lit = 1.0;
  if (fplus.shadow_params.y > 0.5) {
    highp float p_inv = (fplus.shadow_params.w > 1e-6) ? fplus.shadow_params.w : inv_sz;
    highp vec4 ps[3];
    ps[0] = fplus.pssm_matrix[0] * vec4(p + bias_u * fplus.pssm_biases.x, 1.0);
    ps[1] = fplus.pssm_matrix[1] * vec4(p + bias_u * fplus.pssm_biases.y, 1.0);
    ps[2] = fplus.pssm_matrix[2] * vec4(p + bias_u * fplus.pssm_biases.z, 1.0);
    for (int pi = 0; pi < 3; ++pi) {
      highp vec2 uv = ps[pi].xy * 0.5 + 0.5;
      highp float edge = min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y));
      if (edge > 0.0 && ps[pi].z > 0.0 && ps[pi].z < 1.0) {
        float curr = xb1_sample_car_tent16(ps[pi], float(4 + pi), p_inv);
        if (edge < bw) {
          float w_curr = clamp(float(edge / bw), 0.0, 1.0);
          float nxt = 1.0;
          if (pi < 2) {
            highp vec2 nuv = ps[pi + 1].xy * 0.5 + 0.5;
            highp float nedge = min(min(nuv.x, nuv.y), min(1.0 - nuv.x, 1.0 - nuv.y));
            if (nedge > 0.0 && ps[pi + 1].z > 0.0 && ps[pi + 1].z < 1.0) {
              nxt = xb1_sample_car_tent16(ps[pi + 1], float(5 + pi), p_inv);
            }
          }
          pssm_lit = mix(nxt, curr, w_curr);
        } else {
          pssm_lit = curr;
        }
        break;
      }
    }
  }
  return min(pssm_lit, csm_lit);
}

float drive_shadow(highp vec3 p, vec3 n, bool fast_1tap) {
  if (frame.shadow.x < 0.5) return 1.0;
  if (kCarNextGen && !kMobileFast && (fplus.shadow_params.x > 0.5 || fplus.shadow_params.y > 0.5)) {
    return drive_shadow_xb1(p, n);
  }
  if (kMobileFast && (kCarPassMode == 1 || kCarPassMode == 5 || fast_1tap)) {
    // Lean single-cascade 1-tap shadow for mobile instanced AI/traffic cars (no cascade blend, no sqrt).
    highp vec4 sn_f = frame.shadow_matrix * vec4(p + vec3(n) * min(frame.shadow_bias.x * 1.5, 0.045), 1.0);
    if (max(abs(sn_f.x), abs(sn_f.y)) < 0.98 && sn_f.z > 0.0 && sn_f.z < 1.0) {
      return sample_cascade_pcf_fast(sn_f, 0.0);
    }
    if (frame.shadow_far_bias.y > 0.5) {
      highp vec4 sf_f = frame.shadow_matrix_far * vec4(p + vec3(n) * min(frame.shadow_far_bias.x * 1.5, 0.24), 1.0);
      if (max(abs(sf_f.x), abs(sf_f.y)) < 0.98 && sf_f.z > 0.0 && sf_f.z < 1.0) {
        return sample_cascade_pcf_fast(sf_f, 1.0);
      }
    }
    return 1.0;
  }
  bool three_c = kThreeCascades && (frame.shadow_mid_bias.y > 0.5);
  float pcss_mode = kMobileFast ? 0.0 : frame.shadow_mid_bias.z;

  vec3 sun_dir = normalize(frame.key_light.xyz);
  float ndl_s = clamp(dot(n, sun_dir), 0.0, 1.0);
  float sin_t = sqrt(max(1.0 - ndl_s * ndl_s, 0.0));
  highp vec3 bias_dir = vec3(n * (0.95 + 1.35 * sin_t) + sun_dir * (0.85 + 1.25 * (1.0 - ndl_s)));
  // CAR-20: Cap total world-space shadow lookup offset per cascade (<= 0.045 m Near, <= 0.10 m Mid,
  // <= 0.24 m Far) so thin mirrors, spoilers, and pillars never peter-pan off the body.
  highp float bias_len = max(length(bias_dir), 1e-4);
  highp vec3 bias_unit = bias_dir / bias_len;
  highp float off_n = min(bias_len * frame.shadow_bias.x, 0.045);
  highp float off_m = min(bias_len * frame.shadow_mid_bias.x, 0.10);
  highp float off_f = min(bias_len * frame.shadow_far_bias.x, 0.24);

  highp vec4 sn = frame.shadow_matrix * vec4(p + bias_unit * off_n, 1.0);
  highp float edge_n = max(abs(sn.x), abs(sn.y));
  bool near_ok = edge_n < 1.0 && sn.z > 0.0 && sn.z < 1.0;
  float lit_n = near_ok ? ((kCarPassMode == 1 || fast_1tap) ? sample_cascade_pcf_fast(sn, 0.0)
                                                            : sample_cascade_car(sn, 0.0, pcss_mode, 1.0))
                        : 1.0;

  if (kThreeCascades && three_c) {
    if (near_ok && edge_n < 0.80) return clamp(lit_n, 0.0, 1.0);
    highp vec4 sm = frame.shadow_matrix_mid * vec4(p + bias_unit * off_m, 1.0);
    highp float edge_m = max(abs(sm.x), abs(sm.y));
    bool mid_ok = edge_m < 1.0 && sm.z > 0.0 && sm.z < 1.0;
    float lit_m = mid_ok ? (fast_1tap ? sample_cascade_pcf_fast(sm, 1.0)
                                      : sample_cascade_car(sm, 1.0, pcss_mode, 0.70))
                         : 1.0;
    if (near_ok) {
      float bn = smoothstep(0.80, 0.98, edge_n);
      return clamp(mix(lit_n, lit_m, bn), 0.0, 1.0);
    }
    if (mid_ok && edge_m < 0.80) return clamp(lit_m, 0.0, 1.0);
    highp vec4 sf = frame.shadow_matrix_far * vec4(p + bias_unit * off_f, 1.0);
    highp float edge_f = max(abs(sf.x), abs(sf.y));
    float lit_f = 1.0;
    if (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) {
      lit_f = mix(sample_cascade_pcf_fast(sf, 2.0), 1.0, smoothstep(0.84, 1.0, edge_f));
    }
    float bm = mid_ok ? smoothstep(0.80, 0.98, edge_m) : 1.0;
    return clamp(mix(lit_m, lit_f, bm), 0.0, 1.0);
  }

  if (frame.shadow_far_bias.y > 0.5) {
    if (near_ok && edge_n < 0.78) return clamp(lit_n, 0.0, 1.0);
    highp vec4 sf = frame.shadow_matrix_far * vec4(p + bias_unit * off_f, 1.0);
    highp float edge_f = max(abs(sf.x), abs(sf.y));
    float lit_f = 1.0;
    if (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) {
      lit_f = mix(sample_cascade_pcf_fast(sf, 1.0), 1.0, smoothstep(0.82, 1.0, edge_f));
    }
    float blend = near_ok ? smoothstep(0.78, 0.98, edge_n) : 1.0;
    return clamp(mix(lit_n, lit_f, blend), 0.0, 1.0);
  }
  if (!near_ok) return 1.0;
  return clamp(mix(lit_n, 1.0, smoothstep(0.8, 1.0, edge_n)), 0.0, 1.0);
}

vec3 env(vec3 dir, float lod) {
  if (kDriveMode || frame.drive.w > 0.5) {
    if ((kMobileFast && (kCarPassMode == 1 || kCarPassMode == 5)) || frame.shadow_far_bias.z > 0.5) {
      vec3 gdir = vec3(dot(dir, frame.env_basis_x.xyz), dot(dir, frame.env_basis_y.xyz),
                       dot(dir, frame.env_basis_z.xyz));
      return sanitize_hdr(textureLod(environment, gdir, lod).rgb, 32.0);
    }
    return sanitize_hdr(drive_env(dir, lod), 32.0);
  }
  return sanitize_hdr(textureLod(static_environment, dir, lod).rgb * frame.options.y, 32.0);
}

// Crisp procedural 7-segment digit evaluator (0..9, 10='N', 11='r') in local cell p in [0,1]^2.
float mfd_seg_h(vec2 p, vec2 c, float hw, float hh) {
  vec2 d = abs(p - c);
  return (1.0 - smoothstep(hh * 0.45, hh, d.y)) * (1.0 - smoothstep(hw * 0.72, hw, d.x + d.y * 0.75));
}
float mfd_seg_v(vec2 p, vec2 c, float hw, float hh) {
  vec2 d = abs(p - c);
  return (1.0 - smoothstep(hw * 0.45, hw, d.x)) * (1.0 - smoothstep(hh * 0.72, hh, d.y + d.x * 0.75));
}
float mfd_digit(vec2 p, int digit) {
  // Bit order: 0=top, 1=tr, 2=br, 3=bot, 4=bl, 5=tl, 6=mid
  const int kMask[12] = int[12](0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x37, 0x50);
  int m = kMask[clamp(digit, 0, 11)];
  float v = 0.0;
  if ((m & 0x01) != 0) v = max(v, mfd_seg_h(p, vec2(0.50, 0.88), 0.34, 0.075));
  if ((m & 0x02) != 0) v = max(v, mfd_seg_v(p, vec2(0.84, 0.69), 0.09, 0.21));
  if ((m & 0x04) != 0) v = max(v, mfd_seg_v(p, vec2(0.84, 0.31), 0.09, 0.21));
  if ((m & 0x08) != 0) v = max(v, mfd_seg_h(p, vec2(0.50, 0.12), 0.34, 0.075));
  if ((m & 0x10) != 0) v = max(v, mfd_seg_v(p, vec2(0.16, 0.31), 0.09, 0.21));
  if ((m & 0x20) != 0) v = max(v, mfd_seg_v(p, vec2(0.16, 0.69), 0.09, 0.21));
  if ((m & 0x40) != 0) v = max(v, mfd_seg_h(p, vec2(0.50, 0.50), 0.34, 0.075));
  return v;
}

vec3 eval_cockpit_mfd(vec2 muv) {
  float spd_n = clamp(frame.cockpit_mfd.x, 0.0, 1.0);
  float rpm_n = clamp(frame.cockpit_mfd.y, 0.08, 1.0);
  float fuel_n = clamp(frame.cockpit_mfd.z, 0.05, 1.0);
  float boost_n = clamp(frame.cockpit_mfd.w, 0.0, 1.0);
  uint mfd_flags = uint(max(frame.cockpit_mfd_ext.z, 0.0) + 0.5);
  bool has_live = (mfd_flags & 256u) != 0u;
  bool is_metric = !has_live || ((mfd_flags & 1u) != 0u);
  bool warn_abs = (mfd_flags & 2u) != 0u;
  bool warn_tcs = (mfd_flags & 4u) != 0u;
  bool warn_hb = (mfd_flags & 8u) != 0u;
  bool ind_highbeam = (mfd_flags & 16u) != 0u;
  bool ind_turn_l = (mfd_flags & 32u) != 0u;
  bool ind_turn_r = (mfd_flags & 64u) != 0u;
  bool shift_led = (mfd_flags & 128u) != 0u;

  // Dark sapphire-charcoal backlit OLED background with subtle radial vignette & horizontal scanlines.
  vec2 dc = muv - vec2(0.5);
  float bg_glow = exp(-dot(dc * vec2(1.4, 2.0), dc * vec2(1.4, 2.0)) * 2.2);
  float scan = 0.92 + 0.08 * sin(muv.y * 140.0);
  vec3 col = mix(vec3(0.012, 0.020, 0.034), vec3(0.032, 0.068, 0.115), bg_glow) * scan;

  // Thin backlit outer frame border & header dividers.
  float bx = min(muv.x, 1.0 - muv.x);
  float by = min(muv.y, 1.0 - muv.y);
  float frame_line = (1.0 - smoothstep(0.012, 0.028, min(bx, by))) * step(0.006, min(bx, by));
  col += vec3(0.10, 0.34, 0.52) * frame_line * 0.65;
  float div_top = (1.0 - smoothstep(0.004, 0.014, abs(muv.y - 0.72))) * step(0.05, muv.x) * step(muv.x, 0.95);
  float div_bot = (1.0 - smoothstep(0.004, 0.014, abs(muv.y - 0.24))) * step(0.05, muv.x) * step(muv.x, 0.95);
  col += vec3(0.12, 0.32, 0.46) * max(div_top, div_bot) * 0.55;

  // Top zone (y in [0.76, 0.92]): 16-segment LED tachometer & pulsing shift-light bar,
  // flanked by left/right green turn-signal arrows.
  if (muv.y > 0.76 && muv.y < 0.91) {
    if (muv.x > 0.04 && muv.x < 0.11) {
      vec2 ap = vec2((muv.x - 0.04) / 0.07, (muv.y - 0.76) / 0.15);
      float tri = step(abs(ap.y - 0.5) * 1.4, ap.x);
      col += ind_turn_l ? vec3(0.12, 1.15, 0.26) * tri * 1.1 : vec3(0.02, 0.05, 0.03) * tri;
    } else if (muv.x > 0.89 && muv.x < 0.96) {
      vec2 ap = vec2((muv.x - 0.89) / 0.07, (muv.y - 0.76) / 0.15);
      float tri = step(abs(ap.y - 0.5) * 1.4, 1.0 - ap.x);
      col += ind_turn_r ? vec3(0.12, 1.15, 0.26) * tri * 1.1 : vec3(0.02, 0.05, 0.03) * tri;
    } else if (muv.x > 0.12 && muv.x < 0.88) {
      float tx = (muv.x - 0.12) / 0.76;
      float seg_f = tx * 16.0;
      float seg_idx = floor(seg_f);
      float seg_loc = fract(seg_f);
      float in_seg = step(0.12, seg_loc) * step(seg_loc, 0.88);
      float seg_t = (seg_idx + 0.5) / 16.0;
      float seg_h = mix(0.38, 1.0, seg_t);
      float ty = (muv.y - 0.76) / 0.15;
      if (in_seg > 0.5 && ty >= 0.0 && ty <= seg_h) {
        bool lit = seg_t <= max(rpm_n, 0.12);
        vec3 seg_col = seg_t > 0.84 ? vec3(1.15, 0.14, 0.08)
                       : (seg_t > 0.68 ? vec3(1.05, 0.58, 0.06) : vec3(0.24, 0.86, 1.08));
        if (shift_led) {
          float pulse = 0.65 + 0.35 * sin(frame.env_basis_x.w * 28.0);
          seg_col = mix(seg_col, vec3(1.25, 0.12, 0.10), 0.75 * pulse);
          lit = true;
        }
        col += lit ? seg_col * 0.95 : vec3(0.04, 0.08, 0.11);
      }
    }
  }

  // Center-left zone: 3-digit 7-segment authentic speed readout (km/h or MPH per user unit setting).
  int spd_val = has_live
                    ? int(clamp(floor(frame.cockpit_mfd_ext.y + 0.5), 0.0, 499.0))
                    : int(clamp(floor(spd_n * 260.0 + 0.5), 0.0, 499.0));
  int d_h = (spd_val / 100) % 10;
  int d_t = (spd_val / 10) % 10;
  int d_o = spd_val % 10;
  if (muv.y > 0.28 && muv.y < 0.68 && muv.x > 0.08 && muv.x < 0.65) {
    float ly = (muv.y - 0.32) / 0.34;
    if (ly >= 0.0 && ly <= 1.0) {
      float dig = 0.0;
      float ghost = 0.0;
      if (muv.x >= 0.10 && muv.x <= 0.26) {
        vec2 dp = vec2((muv.x - 0.10) / 0.16, ly);
        ghost = mfd_digit(dp, 8);
        if (d_h > 0) dig = mfd_digit(dp, d_h);
      } else if (muv.x >= 0.28 && muv.x <= 0.44) {
        vec2 dp = vec2((muv.x - 0.28) / 0.16, ly);
        ghost = mfd_digit(dp, 8);
        if (d_h > 0 || d_t > 0) dig = mfd_digit(dp, d_t);
      } else if (muv.x >= 0.46 && muv.x <= 0.62) {
        vec2 dp = vec2((muv.x - 0.46) / 0.16, ly);
        ghost = mfd_digit(dp, 8);
        dig = mfd_digit(dp, d_o);
      }
      col += vec3(0.025, 0.05, 0.07) * ghost;
      col += vec3(0.76, 0.94, 1.05) * dig * 1.15;
    } else if (muv.y > 0.285 && muv.y < 0.312 && muv.x >= 0.44 && muv.x <= 0.62) {
      // Subtle unit bar indicator (cool cyan = KM/H, warm amber-white = MPH).
      col += is_metric ? vec3(0.22, 0.72, 0.95) * 0.75 : vec3(0.95, 0.74, 0.36) * 0.75;
    }
  }

  // Center-right zone: framed real gear badge (r / N / 1..8 from live vehicle.gear()).
  if (muv.y > 0.28 && muv.y < 0.68 && muv.x > 0.70 && muv.x < 0.92) {
    vec2 gp = vec2((muv.x - 0.70) / 0.22, (muv.y - 0.28) / 0.40);
    float g_box = 1.0 - smoothstep(0.04, 0.09, min(min(gp.x, 1.0 - gp.x), min(gp.y, 1.0 - gp.y)));
    vec3 box_col = shift_led ? vec3(1.15, 0.12, 0.08) : vec3(0.85, 0.20, 0.08);
    col += box_col * g_box * 0.55;
    int raw_gear = has_live ? int(round(frame.cockpit_mfd_ext.x)) : 0;
    int gear_glyph = (raw_gear < 0) ? 11 : (raw_gear == 0 ? 10 : clamp(raw_gear, 1, 9));
    vec2 dp = clamp((gp - vec2(0.16, 0.12)) / vec2(0.68, 0.76), vec2(0.0), vec2(1.0));
    if (gp.x > 0.16 && gp.x < 0.84 && gp.y > 0.12 && gp.y < 0.88) {
      float gd = mfd_digit(dp, gear_glyph);
      vec3 gcol = (raw_gear < 0) ? vec3(1.10, 0.82, 0.18) : vec3(1.15, 0.34, 0.10);
      col += gcol * gd * 1.25;
    }
  }

  // Bottom zone (y in [0.06, 0.20]): fuel/boost bars + active warning lamps (ABS, TCS, Handbrake, HighBeam).
  if (muv.y > 0.13 && muv.y < 0.20) {
    if (muv.x > 0.08 && muv.x < 0.46) {
      float fx = (muv.x - 0.08) / 0.38;
      col += fx <= fuel_n ? vec3(0.18, 0.78, 0.42) * 0.75 : vec3(0.03, 0.06, 0.08);
    } else if (muv.x > 0.54 && muv.x < 0.92) {
      float px = (muv.x - 0.54) / 0.38;
      float bar = max(boost_n, rpm_n * 0.75);
      col += px <= bar ? vec3(0.98, 0.62, 0.14) * 0.80 : vec3(0.03, 0.06, 0.08);
    }
  } else if (muv.y > 0.05 && muv.y < 0.11) {
    // 4 compact warning telltales: ABS (amber), TCS (amber), Handbrake (red), High Beam (blue).
    if (muv.x > 0.10 && muv.x < 0.26) {
      col += warn_abs ? vec3(1.15, 0.72, 0.08) * 0.95 : vec3(0.03, 0.04, 0.05);
    } else if (muv.x > 0.32 && muv.x < 0.48) {
      col += warn_tcs ? vec3(1.15, 0.66, 0.06) * 0.95 : vec3(0.03, 0.04, 0.05);
    } else if (muv.x > 0.54 && muv.x < 0.70) {
      col += warn_hb ? vec3(1.20, 0.12, 0.10) * 1.05 : vec3(0.03, 0.04, 0.05);
    } else if (muv.x > 0.76 && muv.x < 0.92) {
      col += ind_highbeam ? vec3(0.18, 0.58, 1.35) * 1.05 : vec3(0.03, 0.04, 0.05);
    }
  }
  return col;
}

// Match world_frag.glsl ToD atmospheric distance fog + altitude fade + Mie sun in-scattering
// (SKY_AND_TOD.md §4) so distant rivals and highway traffic match terrain fog identically.
vec3 apply_car_haze_dir(vec3 colour, highp float d, vec3 view_dir, vec3 up, vec3 sun, float alpha_w, bool is_additive) {
  if (frame.sun_color.w >= 0.0 && frame.fog_params.w < -0.5) {
    // Retail FM3 linear-clamped c241 fog (verified live CrownJewel Draw #618 VS+PS).
    highp float raw = (d - frame.fog_color.w) * frame.fog_params.x + frame.fog_params.y;
    float fog_amt = float(clamp(max(raw, 0.0), 0.0, frame.fog_params.z));
    if (is_additive) return colour * (1.0 - fog_amt);
    return mix(colour, frame.fog_color.rgb * alpha_w, fog_amt);
  }
  if (d < 12.0) return colour;
  float fog_amt = 0.0;
  vec3 fog_col = vec3(0.50, 0.56, 0.64);
  if (frame.sun_color.w >= 0.0) {
    highp float fog_start = frame.fog_color.w;
    highp float fog_dens = max(frame.fog_params.x, 0.0);
    highp float fog_dist = 1.0 - exp2(-max(d - fog_start, 0.0) * fog_dens);
    highp vec3 vd_hp = view_dir;
    highp vec3 up_hp = up;
    highp float world_y = dot(vd_hp, up_hp) * d + frame.car_light_bot.w;
    highp float h_span = max(frame.fog_params.z - frame.fog_params.y, 1.0);
    float h_u = float(clamp((world_y - frame.fog_params.y) / h_span, 0.0, 1.0));
    float h_smooth = h_u * h_u * (3.0 - 2.0 * h_u);
    fog_amt = clamp(fog_dist * (1.0 - h_smooth * frame.fog_params.w), 0.0, 1.0);
    highp float sc_start = frame.fog_scatter_range.x;
    highp float sc_ramp = max(frame.fog_scatter_range.y, 1.0);
    float sc_dist = float(clamp((d - sc_start) / sc_ramp, 0.0, 1.0));
    fog_col = frame.fog_color.rgb;
    if (sc_dist > 0.0 && (!kMobileFast || fog_amt > 0.02)) {
      float sun_d = clamp(dot(view_dir, sun), 0.0, 1.0);
      if (!kMobileFast || sun_d > 0.05) {
        float sc_ang = pow(sun_d, max(frame.fog_scatter.w, 1.0));
        fog_col = mix(fog_col, frame.fog_scatter.rgb, sc_dist * sc_ang);
      }
    }
  } else {
    fog_amt = 0.78 * (1.0 - exp(-max(d - 60.0, 0.0) / 1400.0));
    float sc_ang = pow(clamp(dot(view_dir, sun), 0.0, 1.0), 6.0);
    fog_col = mix(vec3(0.46, 0.54, 0.66), vec3(0.95, 0.85, 0.68), sc_ang * 0.5);
  }
  if (is_additive) return colour * (1.0 - fog_amt);
  return colour * (1.0 - fog_amt) + fog_amt * fog_col * alpha_w;
}


struct CarSurface {
  vec3 base;
  float reflectivity;
  float gloss;
  float metal;
  float diffuse_scale;
  float alpha;
  vec3 emissive;
  float flake_boost;
  bool is_clearcoat;
  bool coat_uses_smooth_normal;
  bool is_matte_paint;
  bool is_factory_matte;
  bool is_fading_spoke;
  float coat_mask;
  float paint_metallic;
  float paint_scale;
  float glass_crack_vein;
  vec3 glass_crack_rgb;
  vec3 n;
  vec3 r;
  float nv;
};
