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
  vec4 dyn_light_meta;     // x active_count [0..6], y rotor_glow_front, z rotor_glow_rear, w unused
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
  if (frame.shadow.w > 1.5) {
    highp float t = frame.shadow.y * 0.75;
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

float drive_shadow(highp vec3 p, vec3 n, bool fast_1tap) {
  if (frame.shadow.x < 0.5) return 1.0;
  if (kMobileFast && kCarPassMode == 1) {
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
    float day_haze = smoothstep(-0.02, 0.16, dot(up, sun)) * (1.0 - clamp(frame.sky_color.w, 0.0, 1.0));
    float min_aerial = clamp(fog_dist * 0.30 * day_haze, 0.0, 0.42);
    fog_amt = clamp(max(fog_dist * (1.0 - h_smooth * frame.fog_params.w), min_aerial), 0.0, 1.0);
    fog_amt = max(fog_amt, smoothstep(6500.0, 11500.0, d));
    float sc_dist = clamp(d / 10000.0, 0.0, 1.0);
    fog_col = frame.fog_color.rgb;
    if (!kMobileFast || (fog_amt > 0.02 && sc_dist > 0.02)) {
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

void main() {
  uint klass = uint(round(draw.params.x));
  // Round-to-nearest without +0.5 so odd flag masks >= 2^23 (kFlagHasBlurMesh | kFlagSlot1)
  // decode bit-for-bit identically without round-to-even bit corruption.
  uint flags = uint(round(draw.params.y));
  vec4 draw_tint = draw.tint;
  // Pass 1 Multiply lamp lens transmittance (glass_mul_): zero lighting, shadow, or env work.
  // Structured if/else (no early return after specialization constant) avoids NVIDIA nvgpucomp64
  // CFG crash on unreachable post-return blocks.
  if (kCarPassMode == 2) {
    bool has_voxel_dmg_mul = (uint(round(max(frame.rim_tint_dirt.w, 0.0))) & 2u) != 0u;
    float lmask = (has_voxel_dmg_mul && (flags & kFlagDamageMap) != 0u && v_tex_damage > 0.01)
                      ? texture(damage_map, v_uv0).a
                      : 1.0;
    if ((flags & kFlagSlot1) != 0u && draw.params.w > 0.01) {
      // Retail shaders_v16 PS#287 (Pass 1 multiply): LightsSampler + DarkValues floor (0.03310)
      // masked by DamageLightsSampler.a when voxel damage > 0.
      vec3 tex1 = texture(slot1, v_uv0).rgb;
      vec3 trans = clamp(tex1 + vec3(0.03310), vec3(0.0), vec3(1.0));
      out_color = vec4(mix(vec3(0.06), trans, lmask), 1.0);
    } else {
      vec3 lens_tex = (flags & kFlagSlot1) != 0u ? mix(vec3(1.0), texture(slot1, v_uv0).rgb, 0.25) : vec3(1.0);
      bool is_red = draw_tint.r > 0.15 && draw_tint.g < 0.05;
      bool is_amber = draw_tint.r > 0.35 && draw_tint.g > 0.10 && draw_tint.b < 0.05;
      vec3 trans = is_red ? vec3(0.62, 0.06, 0.04)
                 : is_amber ? vec3(0.76, 0.38, 0.06)
                            : vec3(0.88, 0.90, 0.93);
      out_color = vec4(mix(vec3(0.06), clamp(trans * lens_tex, vec3(0.03), vec3(1.0)), lmask), 1.0);
    }
  } else {
  const bool kIsInstPass = (kCarPassMode == 1);
  const bool kIsPlayerDrive = (kCarPassMode == 5);
  const bool kIsGlassAdd = (kCarPassMode == 3);
  const bool kIsGlassBlend = (kCarPassMode == 4);
  const bool kAllowOpaqueMats = (kCarPassMode == 0 || kCarPassMode == 1 || kCarPassMode == 5);
  const bool kAllowPlayerOnly = (kCarPassMode == 0 || kCarPassMode == 4 || kCarPassMode == 5);
  const bool kAllowFullSpecial = (kCarPassMode == 0);
  vec3 stripe_rgb = frame.stripe.rgb;
  uint submat = uint(max(draw.params.z, 0.0) + 0.5);
  if (kIsInstPass || (!kIsPlayerDrive && (flags & kFlagInstanced) != 0u)) {
    stripe_rgb = car_instances[v_instance].stripe.rgb;
    uint ch = ((flags >> 14u) & 31u) | (((flags & kFlagLampEmissive) != 0u) ? 32u : 0u);
    flags &= ~kFlagLampEmissive;
    if (ch > 0u && ch < 40u) {
      vec3 lrgb = car_instances[v_instance].lamp_rgb[ch].rgb;
      if (max(lrgb.r, max(lrgb.g, lrgb.b)) > 1e-4) {
        draw_tint.rgb = lrgb;
        flags |= kFlagLampEmissive;
      }
    }
  }
  vec4 t0 = (kIsGlassAdd || (flags & kFlagNoSlot0) != 0u) ? vec4(1.0, 1.0, 1.0, 0.0) : texture(slot0, v_uv0);
  vec4 t1 = vec4(1.0);
  float cf_scale = (submat == 25u) ? 1.0 : 1.5;
  highp vec2 cf_uv_tex = ((flags & kFlagNormalUv1) != 0u ? v_uv1 : v_uv0) * cf_scale;
  if ((!kIsGlassAdd || draw.params.w > 0.01) && (flags & kFlagSlot1) != 0u) {
    highp vec2 uv1_s = (kAllowOpaqueMats && klass == kCarbon) ? cf_uv_tex : v_uv0;
    t1 = texture(slot1, uv1_s);
  }

  highp vec3 to_eye_car = frame.eye.xyz - v_position;
  highp float eye_dist = length(to_eye_car);
  vec3 view = vec3(to_eye_car / max(eye_dist, 1e-4));
  vec3 n_geom = safe_unit(v_normal, vec3(0.0, 1.0, 0.0));
  float flip_n = dot(n_geom, view) < 0.0 ? -1.0 : 1.0;
  vec3 n_smooth = n_geom * flip_n;
  // Geometric Specular AA normal variance computed in uniform control flow BEFORE any cutout discard.
  highp vec3 dndx_c = dFdx(n_smooth);
  highp vec3 dndy_c = dFdy(n_smooth);
  highp float geom_spec_var = min(0.18, 0.25 * (dot(dndx_c, dndx_c) + dot(dndy_c, dndy_c)));
  vec3 n = n_smooth;
  // Construct orthonormal tangent frame ONLY when actually used (normal maps, car detail flakes/peel,
  // carbon fiber weave, or radial brake rotors). Skipped on retail kPaint without carbon texture!
  vec3 T_frame = vec3(1.0, 0.0, 0.0);
  vec3 B_frame = vec3(0.0, 0.0, 1.0);
  bool need_tb_nm = (flags & kFlagNormalMap) != 0u && !(kMobileFast && kIsInstPass);
  if (kAllowOpaqueMats && !(kMobileFast && kIsInstPass) &&
      (need_tb_nm ||
       (klass == kPaint && ((!kMobileFast && kEnableCarDetail) || (!kIsInstPass && (flags & kFlagCarbonTex) != 0u))) ||
       klass == kCarbon ||
       (klass == kRim && (submat == 3u || submat == 13u)))) {
    vec3 up_ref = abs(n.y) < 0.95 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T_fb = safe_unit(cross(up_ref, n), vec3(1.0, 0.0, 0.0));
    vec3 B_fb = cross(n, T_fb);
    if (dot(v_tangent, v_tangent) > 1e-4 && dot(v_bitangent, v_bitangent) > 1e-4) {
      T_frame = safe_unit(v_tangent - n * dot(v_tangent, n), T_fb);
      B_frame = safe_unit(v_bitangent - n * dot(v_bitangent, n), B_fb);
    } else {
      T_frame = T_fb;
      B_frame = B_fb;
    }
  }
  // Tangent-space normal map perturbation (carbonFiberNormal, sidewall/tread NRM, leather/plastic/stitches NRM).
  if (kAllowOpaqueMats && !kEnvProbe && need_tb_nm) {
    highp vec2 nm_uv = (klass == kCarbon) ? cf_uv_tex : ((flags & kFlagNormalUv1) != 0u ? v_uv1 : v_uv0);
    vec2 nm_xy = texture(normal_map, nm_uv).xy * 2.0 - 1.0;
    float nm_strength = (klass == kInterior) ? clamp(draw_tint.w, 0.35, 4.0) : (klass == kTyre ? 1.15 : 1.0);
    nm_xy *= nm_strength;
    float nz = sqrt(max(1.0 - dot(nm_xy, nm_xy), 0.04));
    n = normalize(T_frame * nm_xy.x + B_frame * nm_xy.y + n * nz);
  }
  vec3 r = reflect(-view, n);
  float nv = clamp(dot(n, view), 0.0, 1.0);

  vec3 base = (flags & kFlagFlat) != 0u ? draw_tint.rgb : t0.rgb;
  float reflectivity = 0.04;
  float gloss = 0.3;
  float metal = 0.0;
  float diffuse_scale = 1.0;
  float alpha = 1.0;
  vec3 emissive = vec3(0.0);
  float flake_boost = 0.0;
  bool is_clearcoat = false;
  bool coat_uses_smooth_normal = false;
  bool is_matte_paint = false;
  bool is_factory_matte = false;
  bool is_fading_spoke = false;
  float coat_mask = 1.0;
  float paint_metallic = 0.0;
  float paint_scale = 1.0;
  float glass_crack_vein = 0.0;
  vec3 glass_crack_rgb = vec3(0.0);
  bool has_voxel_dmg_frag = ((flags & kFlagInstanced) == 0u) &&
                            ((uint(max(frame.rim_tint_dirt.w, 0.0) + 0.5) & 4u) != 0u);

  if (kAllowOpaqueMats && (flags & kFlagGrille) != 0u) {
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
    if ((flags & kFlagCutout) != 0u) {
      float g_fw = clamp(max(fwidth(t1.a), 1e-4), 0.015, 0.16);
      float g_a2c = (t1.a >= 0.85) ? 1.0 : clamp((t1.a - 0.35) / g_fw + 0.5, 0.0, 1.0);
      if (t1.a < 0.35 || g_a2c <= 0.004) discard;
      alpha = g_a2c;
    }
#endif
    base = t1.rgb;
  }

  if (kAllowOpaqueMats && klass == kPaint) {
    vec3 paint_col = draw_tint.rgb;
    bool is_inst_paint = kIsInstPass || ((flags & kFlagInstanced) != 0u);
    if (is_inst_paint && car_instances[v_instance].lamp_rgb[0].w > 0.5) {
      paint_col = car_instances[v_instance].lamp_rgb[0].rgb;
    }
    // CAR-29: Allow instanced AI/traffic cars to supply per-instance PaintFinish in stripe.w
    // (0 = draw default, 1..8 = PaintFinish + 1).
    float inst_fin_enc = is_inst_paint ? car_instances[v_instance].stripe.w : 0.0;
    // Select per-region paint finish & two-tone overrides (1=hood, 2=wing, 3=mirrors) when active,
    // falling back to per-draw override (draw.params.w > 0.5) or body-wide frame.paint_finish.
    bool use_reg = !kIsInstPass && ((flags & kFlagInstanced) == 0u || (!kDriveMode && frame.drive.w < 0.5)) &&
                   submat >= 1u && submat <= 3u && frame.region_finish[submat - 1u].w > 0.5;
    vec4 reg_fin = use_reg ? frame.region_finish[submat - 1u] : frame.paint_finish;
    vec4 reg_tt = use_reg ? frame.region_two_tone[submat - 1u] : frame.paint_two_tone;
    int finish = kIsInstPass
                     ? ((inst_fin_enc > 0.5)
                            ? (int(inst_fin_enc + 0.5) - 1)
                            : ((draw.params.w > 0.5) ? (int(draw.params.w + 0.5) - 1)
                                                     : (((flags & kFlagMetallic) != 0u) ? 1 : 0)))
                     : (use_reg
                            ? int(reg_fin.x + 0.5)
                            : ((draw.params.w > 0.5)
                                   ? (int(draw.params.w + 0.5) - 1)
                                   : (((flags & kFlagInstanced) == 0u || (!kDriveMode && frame.drive.w < 0.5))
                                          ? int(frame.paint_finish.x + 0.5)
                                          : ((inst_fin_enc > 0.5)
                                                 ? (int(inst_fin_enc + 0.5) - 1)
                                                 : (((flags & kFlagMetallic) != 0u) ? 1 : 0)))));
    float xml_paint_scale = clamp(draw_tint.a, 0.15, 1.85);
    if (finish == 1) {
      // Metallic Flake (ShaderSettings/Metallic.xml): multiscale anti-aliased sparkle + dual-lobe metallic depth.
      flake_boost = 1.0;
      is_clearcoat = true;
      paint_metallic = 1.0;
      paint_scale = 0.50;
      gloss = 0.94;
      reflectivity = 0.0465;
    } else if (finish == 2) {
      // CAR-22: Matte (ShaderSettings/Matte.xml): derive satin sheen & Fresnel from UBO
      // paint_shader_a/b/d parameters loaded from Matte.xml instead of hardcoded constants.
      is_matte_paint = true;
      bool use_matte_ubo = !is_inst_paint && !use_reg;
      float m_fidx = use_matte_ubo ? clamp(frame.paint_shader_a.x, 1.05, 2.6) : 1.32;
      float m_fscl = use_matte_ubo ? clamp(frame.paint_shader_a.y, 0.0, 1.2) : 0.30;
      float m_cube = use_matte_ubo ? clamp(frame.paint_shader_a.z, 0.05, 1.2) : 0.25;
      float m_f0 = (m_fidx - 1.0) / (m_fidx + 1.0);
      float m_p2 = use_matte_ubo ? clamp(frame.paint_shader_b.y, 2.0, 64.0) : 12.0;
      metal = 0.04;
      gloss = clamp(0.14 + sqrt(m_p2) * 0.032, 0.14, 0.42);
      reflectivity = clamp(m_f0 * m_f0 * max(m_fscl, 0.18) * max(m_cube, 0.20) * 1.4, 0.012, 0.065);
    } else if (!kIsInstPass && finish == 3) {
      // Two-Tone Pearlescent (List_SpecialColors): refracted viewing angle inside clearcoat (IOR=1.55).
      float sin2_t = max(1.0 - nv * nv, 0.0) / (1.55 * 1.55);
      float cos_t = sqrt(max(1.0 - sin2_t, 0.0));
      float tt_scale = max(reg_fin.y, 0.15);
      float tt_bias = reg_fin.z;
      float tt_pow = max(reg_tt.w, 1.0);
      float fres = clamp(pow(1.0 - cos_t, clamp(tt_pow * 0.25, 0.8, 5.0)) * (1.35 + tt_scale * 2.2) + tt_bias, 0.0, 1.0);
      paint_col = mix(paint_col, reg_tt.rgb, fres);
      flake_boost = 1.15;
      is_clearcoat = true;
      paint_metallic = 1.0;
      paint_scale = 0.50;
      gloss = 0.95;
      reflectivity = 0.0465;
    } else if (finish == 4) {
      // Chrome special finish.
      metal = 0.94;
      gloss = 0.97;
      reflectivity = 0.72;
    } else if (!kIsInstPass && finish == 5) {
      // Carbon Fiber weave special finish: sample authentic Shared/carbonfiber.xds +
      // Shared/carbonfibernormal.xds in car-local triplanar space when bound, else procedural weave.
      vec3 an_c = abs(n);
      vec2 cuv = (an_c.y >= an_c.x && an_c.y >= an_c.z) ? v_local_pos.xz
               : (an_c.x >= an_c.z)                     ? v_local_pos.zy
                                                        : v_local_pos.xy;
      if ((flags & kFlagCarbonTex) != 0u) {
        highp vec2 cf_uv = cuv * 12.0;
        vec4 cf_tex = texture(slot1, cf_uv);
        vec2 cf_nm = (texture(normal_map, cf_uv).xy * 2.0 - 1.0) * 0.85;
        float cf_nz = sqrt(max(1.0 - dot(cf_nm, cf_nm), 0.04));
        n = normalize(T_frame * cf_nm.x + B_frame * cf_nm.y + n * cf_nz);
        r = reflect(-view, n);
        nv = clamp(dot(n, view), 0.0, 1.0);
        // Shared/carbonFiber.xds stores the two-strand weave blend mask in alpha (cf_tex.a).
        paint_col = mix(paint_col * 0.22, paint_col * 0.62, cf_tex.a);
      } else {
        highp vec2 wuv = v_local_pos.xz * 55.0 + v_local_pos.yy * 55.0;
        float weave = sin(wuv.x) * cos(wuv.y);
        paint_col = mix(paint_col * 0.22, paint_col * 0.52, 0.5 + 0.5 * weave);
      }
      is_clearcoat = true;
      coat_uses_smooth_normal = true;
      paint_metallic = 0.20;
      paint_scale = 0.90;
      gloss = 0.92;
      reflectivity = 0.047;
    } else if (kAllowFullSpecial && finish == 6) {
      // Wood grain special finish (car-local space).
      float ring = sin((v_local_pos.z * 16.0 + fbm(v_local_pos.xz * 6.0) * 4.0) * 3.14159);
      paint_col = mix(paint_col * 0.45, paint_col * 1.05, 0.5 + 0.5 * ring);
      is_clearcoat = true;
      paint_metallic = 0.0;
      paint_scale = 1.0;
      gloss = 0.78;
      reflectivity = 0.047;
    } else if (kAllowFullSpecial && finish == 7) {
      // Camouflage special finish (car-local space).
      float c1 = fbm(v_local_pos.xz * 3.2 + v_local_pos.y * 2.4);
      float c2 = fbm(v_local_pos.xz * 5.8 - v_local_pos.y * 3.1 + 7.3);
      vec3 dark_c = paint_col * 0.30;
      vec3 mid_c = mix(paint_col, reg_tt.rgb, 0.6);
      paint_col = c1 < 0.42 ? dark_c : (c2 > 0.56 ? mid_c : paint_col);
      metal = 0.0;
      gloss = 0.18;
      reflectivity = 0.02;
    } else {
      // FH1 stock paint (Normal.xml / Metallic.xml / ColorShaderSettings*.xml): 2-layer clearcoat;
      // metallic rows get PaintScale=0.5 + blurred metallic cube + dual flake lobes.
      is_clearcoat = true;
      reflectivity = 0.047;
      gloss = 0.95;
      if ((flags & kFlagMetallic) != 0u) {
        paint_metallic = 1.0;
        paint_scale = 0.50;
        flake_boost = 0.72;
      }
    }

    // Apply per-car ColorShaderSettings*.xml / ShaderSettings MetalColor flip-flop when active.
    // On instanced AI/traffic metallic cars, derive a clean OEM grazing-angle flop from the
    // instance's own paint color instead of borrowing the player car's custom MetalColor.
    if (!use_reg && (finish == 0 || finish == 1 || finish == 2)) {
      if (!kIsInstPass && (flags & kFlagInstanced) == 0u) {
        float m_scale = frame.paint_shader_d.y;
        if (m_scale > 0.001) {
          float m_pow = clamp(frame.paint_shader_c.w, 0.25, 16.0);
          float m_bias = frame.paint_shader_d.x;
          float m_t = clamp(pow(1.0 - nv, m_pow) * m_scale + m_bias, 0.0, 1.0);
          paint_col = mix(paint_col, frame.paint_shader_c.rgb, m_t * (1.0 - t0.a));
        }
      } else if (finish == 1) {
        vec3 inst_flop = paint_col * vec3(0.58, 0.60, 0.68);
        float m_t = clamp(pow(1.0 - nv, 3.2) * 0.28, 0.0, 0.45);
        paint_col = mix(paint_col, inst_flop, m_t * (1.0 - t0.a));
      }
    }

#ifndef SHOWROOM_OPAQUE_NO_DISCARD
    if ((flags & kFlagCutout) != 0u && t0.a < 0.063) discard;
#endif
    // Retail shaders_v16 PS#434 / PS#258: when HasStripe=1 (StripeColor.w=1), blend PaintColor -> StripeColor
    // by baseSampler.a; when HasStripe=0, composite baseSampler.rgb over PaintColor by baseSampler.a.
    vec3 texel = (flags & kFlagStripe) != 0u ? stripe_rgb : t0.rgb;
    base = mix(paint_col, texel, t0.a);
    // Apply runtime Shared/ShaderSettings/{Normal,Metallic,Matte}.xml PaintScale only on standard
    // body finishes (not per-region custom finishes such as a matte carbon hood on a metallic body).
    if (!use_reg && draw.params.w <= 0.5 && (finish == 0 || finish == 1 || finish == 2) &&
        abs(xml_paint_scale - 1.0) > 0.01) {
      paint_scale = xml_paint_scale;
    }
    // Non-paint baked atlas details (badges, stripes, black trim) are not metallic flake.
    paint_metallic *= (1.0 - t0.a);
    paint_scale = mix(paint_scale, 1.0, t0.a);
    if ((flags & kFlagCutout) != 0u) {
      // stripe_badge matte decal finish (e.g. FOR_SVTRaptor_12/ShaderSettings.xml: FresnelIndex=1, FresnelScalar=0).
      paint_metallic = 0.0;
      coat_mask = 0.0;
      gloss = 0.20;
    }
    if ((flags & kFlagRaceLivery) != 0u) {
      base = t0.rgb;
      paint_metallic = 0.0;
      paint_scale = 1.0;
    }

    // Livery layer: options.z > 1.5 composites custom 1024^2 RGBA vinyls;
    // options.z in (0.5, 1.5) draws the legacy magenta mask overlay.
    if (!kIsInstPass) {
      if ((flags & kFlagLivery) != 0u && frame.options.z > 1.5) {
        vec4 liv = texture(livery, v_uv0);
        float mask_a = liv.a * (1.0 - t0.a);
        base = mix(base, liv.rgb, mask_a);
        // Vinyl decals sit under glossy clearcoat without metallic flake.
        paint_metallic *= (1.0 - mask_a * 0.85);
        paint_scale = mix(paint_scale, 1.0, mask_a);
        metal = mix(metal, 0.04, mask_a * 0.85);
        gloss = mix(gloss, 0.90, mask_a * 0.75);
      } else if ((flags & kFlagLivery) != 0u && frame.options.z > 0.5) {
        base = mix(base, vec3(1.0, 0.0, 1.0), 0.5 * texture(livery, v_uv0).r * (1.0 - t0.a));
      }
    }
  } else if (kAllowOpaqueMats && klass == kCaliper) {
    base = mix(draw_tint.rgb, t0.rgb, t0.a);
    gloss = 0.65;
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  } else if ((kIsGlassAdd || kIsGlassBlend || kCarPassMode == 0) && klass == kGlass) {
    if (kIsGlassAdd) {
      // Pass 2 Additive lamp cover reflection (submat == 8u).
      base = draw_tint.rgb;
      gloss = 0.98;
      alpha = 1.0;
    } else if (submat == 6u) {
      // Rear-window defroster heater lines (defrost_lines, 69 base cars): mask by slot1 alpha when textured,
      // and keep untextured quads ultra-subtle neutral dark so full-pane meshes never wash windows orange.
      base = vec3(0.04, 0.028, 0.018);
      reflectivity = 0.02;
      gloss = 0.35;
      alpha = ((flags & kFlagSlot1) != 0u) ? (t1.a * 0.18) : 0.025;
      if (alpha <= 0.005) discard;
    } else if ((flags & kFlagCover) != 0u) {
      bool is_red = draw_tint.r > 0.15 && draw_tint.g < 0.05;
      bool is_amber = draw_tint.r > 0.35 && draw_tint.g > 0.10 && draw_tint.b < 0.05;
      if (submat == 7u) {
        // Retail PS#287 (Pass 1 multiply): when voxel damage > 0, sample DamageLightsSampler.a
        // (`damagelights_lod0.xds`) to punch dark/shattered lens holes into the multiply pass.
        float lmask = (has_voxel_dmg_frag && (flags & kFlagDamageMap) != 0u && v_tex_damage > 0.01)
                          ? texture(damage_map, v_uv0).a
                          : 1.0;
        if ((flags & kFlagSlot1) != 0u && draw.params.w > 0.01) {
          // Exact retail Pass 1 multiply transmittance: rgb = clamp(s1.rgb + c157.rgb, 0, 1).
          vec3 trans = clamp(t1.rgb + vec3(0.03310), vec3(0.0), vec3(1.0));
          trans = mix(vec3(0.06), trans, lmask);
          out_color = vec4(trans, 1.0);
          return;
        }
        vec3 lens_tex = (flags & kFlagSlot1) != 0u ? mix(vec3(1.0), t1.rgb, 0.25) : vec3(1.0);
        vec3 trans = is_red ? vec3(0.62, 0.06, 0.04) :
                     is_amber ? vec3(0.76, 0.38, 0.06) :
                                vec3(0.88, 0.90, 0.93);
        trans = mix(vec3(0.06), clamp(trans * lens_tex, vec3(0.03), vec3(1.0)), lmask);
        out_color = vec4(trans, 1.0);
        return;
      }
      base = draw_tint.rgb;
      reflectivity = is_red ? 0.06 : is_amber ? 0.05 : 0.08;
      gloss = 0.98;
      alpha = is_red ? 0.65 : is_amber ? 0.45 : 0.16;
    } else {
      bool is_windshield = (submat == 20u);
      bool is_instrument_glass = (submat == 9u);
      bool cockpit_interior_glass = (frame.shadow_bias.y > 0.5) && ((flags & kFlagInstanced) == 0u);
      float raw_wtint = ((flags & kFlagInstanced) == 0u) ? clamp(frame.paint_finish.w, 0.0, 1.0) : 0.35;
      float wtint = is_instrument_glass ? 0.0 : (is_windshield ? (raw_wtint * 0.15) : raw_wtint);
      // CAR-19: Damp cockpit glass tint when looking outward from the interior camera so
      // dark tinted windows never darken the road ahead or wash out the cabin view.
      if (cockpit_interior_glass) {
        wtint *= 0.25;
      }
      // Retail Shared.zip/ShaderSettings/Normal.xml <frontwindow> / <window>:
      // GlassColor = (0, 0.0072, 0.0072, 0.05) front, (0, 0.0100, 0.0072, 0.29) side/rear.
      base = is_windshield
                 ? mix(vec3(0.0, 0.0072, 0.0072), vec3(0.001, 0.003, 0.0025), wtint)
                 : mix(vec3(0.0, 0.0100, 0.0072), vec3(0.002, 0.005, 0.004), wtint);
      reflectivity = cockpit_interior_glass ? 0.018 : (is_windshield ? 0.115 : 0.055);
      gloss = 0.97;
      alpha = is_instrument_glass ? 0.10 : (is_windshield ? mix(0.05, 0.22, raw_wtint) : mix(0.29, 0.82, wtint));
      if (!is_instrument_glass && !cockpit_interior_glass) {
        alpha = clamp(alpha * clamp(frame.mat_car_scales.z, 0.5, 1.6), 0.05, 0.92);
      }
      if (cockpit_interior_glass) {
        alpha *= (is_windshield ? 0.35 : 0.45);
      }
      if ((flags & kFlagLampEmissive) != 0u) {
        emissive = draw_tint.rgb;
      }
      if ((flags & kFlagInstanced) == 0u && submat != 9u) {
        float win_dmg = 0.0;
        if (has_voxel_dmg_frag) {
          // Exact TU4 per-pane glassdamageAmount = 1 - exp(-part_dmg) packed in frame.damage_corners (front,rear,left,right).
          if (submat == 20u) win_dmg = frame.damage_corners.x;
          else if (submat == 21u) win_dmg = frame.damage_corners.y;
          else if (submat == 22u) win_dmg = frame.damage_corners.z;
          else if (submat == 23u) win_dmg = frame.damage_corners.w;
          else if (v_uv0.x < 0.5) win_dmg = frame.damage_corners.x;
          else win_dmg = max(frame.damage_corners.y, max(frame.damage_corners.z, frame.damage_corners.w));
          if (win_dmg > 0.002) {
            highp vec2 guv = clamp(v_uv0, vec2(0.002), vec2(0.998));
            vec4 crack = texture(shared_glass_crack, guv);
            float lum = (crack.r + crack.g + crack.b) * (1.0 / 3.0);
            glass_crack_rgb = crack.rgb * win_dmg;
            glass_crack_vein = clamp(win_dmg * lum, 0.0, 1.0);
            alpha = clamp((alpha + win_dmg * lum) * crack.a, 0.0, 1.0);
          }
        } else {
          if (submat == 20u) {
            win_dmg = max(frame.damage_dirt.z, smoothstep(0.25, 0.92, frame.damage_zones.x));
          } else if (submat == 21u) {
            win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.y);
          } else if (submat == 22u) {
            win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.z);
          } else if (submat == 23u) {
            win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.w);
          } else if (v_uv0.x < 0.5) {
            win_dmg = max(frame.damage_dirt.z, smoothstep(0.25, 0.92, frame.damage_zones.x));
          } else if (v_local_pos.z > 0.55 && abs(v_local_pos.x) < 0.65) {
            win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.y);
          } else if (v_local_pos.x < -0.40) {
            win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.z);
          } else if (v_local_pos.x > 0.40) {
            win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.w);
          }
          if (win_dmg > 0.04) {
            highp vec2 guv = clamp(v_uv0, vec2(0.002), vec2(0.998));
            vec4 gt = texture(shared_glass_crack, guv);
            bool tempered = (submat == 21u || submat == 22u || submat == 23u || guv.x >= 0.5);
            if (tempered && win_dmg > 0.72 && gt.a < 0.5) discard;
            float crack_rgb = max(gt.r, max(gt.g, gt.b));
            float dmg_vis = smoothstep(0.04, 0.85, win_dmg);
            float vein = smoothstep(mix(0.30, 0.08, dmg_vis), 0.60, crack_rgb) * dmg_vis;
            glass_crack_vein = vein;
            base = mix(base, vec3(0.46, 0.54, 0.52), vein * 0.70);
            alpha = clamp(alpha + vein * 0.36, 0.0, 0.88);
            gloss = mix(gloss, 0.30, vein);
          }
        }
      }
    }
#endif
  } else if (kAllowOpaqueMats && klass == kLamp) {
    base = (flags & kFlagSlot1) != 0u ? t1.rgb : t0.rgb;
    bool lamp_emissive = (flags & kFlagLampEmissive) != 0u;
    reflectivity = lamp_emissive ? 0.30 : 0.14;
    gloss = lamp_emissive ? 0.85 : 0.62;
    metal = lamp_emissive ? 0.50 : 0.35;
    if (!lamp_emissive) {
      base *= 0.78;
    }
    float lamp_alive = 1.0;
    if (!kIsInstPass && (flags & kFlagInstanced) == 0u) {
      if (has_voxel_dmg_frag) {
        if ((flags & kFlagDamageMap) != 0u && v_tex_damage > 0.01) {
          float lmask = texture(damage_map, v_uv0).a;
          lamp_alive *= lmask;
          base *= mix(0.22, 1.0, lmask);
          gloss *= mix(0.20, 1.0, lmask);
        }
      } else {
        bool is_front = (v_local_pos.z < 0.0);
        bool is_left = (v_local_pos.x < 0.0);
        float corner_dmg = is_front
                               ? (is_left ? frame.damage_corners.x : frame.damage_corners.y)
                               : (is_left ? frame.damage_corners.z : frame.damage_corners.w);
        if (corner_dmg <= 0.001 && frame.damage_dirt.w > 0.01) {
          float lf = smoothstep(0.55, 1.75, -v_local_pos.z) * frame.damage_zones.x;
          float lr = smoothstep(0.55, 1.75, v_local_pos.z) * frame.damage_zones.y;
          float ll = smoothstep(0.35, 0.88, -v_local_pos.x) * frame.damage_zones.z;
          float lri = smoothstep(0.35, 0.88, v_local_pos.x) * frame.damage_zones.w;
          corner_dmg = clamp(max(lf, lr) * 0.72 + max(ll, lri) * 0.35, 0.0, 1.0) * frame.damage_dirt.w;
        }
        if (corner_dmg >= 0.45) {
          float shatter = smoothstep(0.45, 0.78, corner_dmg);
          lamp_alive = 0.0;
          base *= mix(0.55, 0.25, shatter);
          gloss *= mix(0.45, 0.18, shatter);
        } else if (corner_dmg > 0.22) {
          lamp_alive = mix(1.0, 0.65, smoothstep(0.22, 0.45, corner_dmg));
        }
      }
    }
    if ((flags & kFlagLampEmissive) != 0u) {
      float peak = max(base.r, max(base.g, base.b));
      float lens_detail = mix(0.65, 1.30, smoothstep(0.02, 0.60, peak));
      float ang = 0.65 + 0.35 * pow(nv, 0.85);
      vec3 lamp_tint = draw_tint.rgb;
      bool is_red_lamp = (lamp_tint.r > max(lamp_tint.g, lamp_tint.b) * 2.5);
      float lamp_hdr_gain = is_red_lamp ? mix(1.35, 3.60, clamp(frame.sky_color.w, 0.0, 1.0))
                                        : mix(1.25, 3.15, clamp(frame.sky_color.w, 0.0, 1.0));
      if (is_red_lamp) {
        // Keep red taillights & brake lamps deep ruby-red under filmic tonemapping while crossing night bloom cutoff.
        lamp_tint.gb *= 0.10;
      }
      emissive = lamp_tint * lens_detail * ang * (kLinearOut ? lamp_hdr_gain : 0.95) * lamp_alive;
    }
  } else if (kAllowOpaqueMats && (klass == kInterior || (kAllowFullSpecial && klass == kGauge))) {
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
    if ((flags & kFlagCutout) != 0u) {
      // Retail shaders_v16 PS#318 (cockpit_z_gauge_emissive_alpha): cutout tests CockpitInteriorHiSampler
      // (t0 = interior_lod0.xds DXT5), NOT t1 (interior_emissive_lod0.xds DXT1 which has a == 1.0 everywhere).
      if (klass == kGauge) {
        if ((flags & kFlagNoSlot0) == 0u && t0.a < 0.5) discard;
      } else if ((flags & kFlagSlot1) != 0u && t1.a < 0.5) {
        discard;
      }
    }
#endif
    base = (flags & kFlagSlot1) != 0u ? t1.rgb : t0.rgb;
    float head_amt = clamp(frame.cockpit_mfd_ext.w, 0.0, 1.0);
    float gauge_scale = clamp(frame.paint_shader_d.w / 3.0, 0.0, 3.0);
    // Retail Normal.xml <cockpit_gauge_emissive>: GaugeAmbientAmt = 0.003 (unlit dials stay dark in daylight).
    float gauge_night_atten = mix(1.0, 0.55, clamp(max(frame.sky_color.w, frame.ground_color.w), 0.0, 1.0));
    float gauge_day_lit = max(head_amt, clamp(frame.sky_color.w, 0.0, 1.0));
    float gauge_day_gate = mix(0.003, 1.0, gauge_day_lit);
    if (kAllowFullSpecial && submat == 15u) {
      // Retail shaders_v16 PS #316 (gauge_needle): diffuse from CockpitInteriorHiSampler * CockpitPlasticPaintScale (1.0),
      // night/headlight emissive from CockpitGaugeEmissiveSampler (slot1).
      base = (flags & kFlagNoSlot0) == 0u ? t0.rgb : base;
      vec3 needle_em = (flags & kFlagSlot1) != 0u ? t1.rgb : base;
      float needle_emit = (flags & kFlagLampEmissive) != 0u
                              ? max(draw_tint.r, max(draw_tint.g, draw_tint.b)) * gauge_day_gate
                              : (head_amt * gauge_scale);
      emissive = needle_em * needle_emit * gauge_night_atten;
      gloss = 0.25;
    } else if (kAllowFullSpecial && submat == 16u) {
      // Retail shaders_v16 PS #321 (digital_gauge): sample authored dashboard/interior texture when bound.
      if ((flags & kFlagSlot1) != 0u) {
        base = t1.rgb;
        emissive = t1.rgb * mix(0.25, 0.85, gauge_day_lit) * gauge_night_atten;
      } else {
        base = (flags & kFlagNoSlot0) == 0u ? t0.rgb : vec3(0.015, 0.018, 0.022);
        emissive = base * mix(0.15, 0.55, gauge_day_lit) * gauge_night_atten;
      }
      gloss = 0.45;
      reflectivity = 0.04;
    } else if (kAllowFullSpecial && submat == 17u) {
      // Retail shaders_v16 PS #316/#318 (gauge_emissive): diffuse from CockpitInteriorHiSampler * CockpitPlasticPaintScale (1.0),
      // night/headlight backlight from CockpitGaugeEmissiveSampler (slot1) * scale * dynamicLights2.x.
      vec3 dial_bg = (flags & kFlagNoSlot0) == 0u ? t0.rgb : vec3(0.015, 0.016, 0.018);
      vec3 mark = (flags & kFlagSlot1) != 0u ? t1.rgb : vec3(0.0);
      base = dial_bg;
      float dial_emit = (flags & kFlagLampEmissive) != 0u
                            ? max(draw_tint.r, max(draw_tint.g, draw_tint.b)) * gauge_day_gate
                            : (head_amt * gauge_scale);
      emissive = mark * dial_emit * gauge_night_atten;
      gloss = 0.25;
    } else if (!kAllowFullSpecial || klass == kInterior) {
      if ((flags & kFlagSlot1) != 0u) {
        base = t1.rgb * draw_tint.rgb;
      } else {
        vec3 fallback_col = (submat == 5u) ? vec3(0.24, 0.25, 0.27) : vec3(0.045, 0.048, 0.052);
        base = fallback_col * draw_tint.rgb;
      }
      if (submat == 5u) {
        metal = 0.42;
        gloss = 0.52;
        reflectivity = 0.10;
      } else if (submat == 19u) {
        gloss = 0.62;
        reflectivity = 0.05;
      } else if (submat == 21u) {
        gloss = 0.28;
        reflectivity = 0.0;
      } else if (submat == 22u) {
        gloss = 0.28;
        reflectivity = 0.0;
      } else if (submat == 23u) {
        gloss = 0.0;
        reflectivity = 0.0;
      } else {
        gloss = 0.22;
        reflectivity = 0.0;
      }
    } else {
      if ((flags & kFlagLampEmissive) != 0u) {
        emissive = base * draw_tint.rgb * gauge_night_atten * gauge_day_gate;
      }
      gloss = 0.25;
    }
  } else if (kAllowOpaqueMats && klass == kTyre) {
    if (frame.track_shadow_color.w > 0.5) {
      float t_ao = (flags & kFlagSlot1) != 0u ? clamp(dot(t1.rgb, vec3(0.3333)), 0.0, 1.0) : 0.75;
      base = vec3(0.036, 0.038, 0.042) * mix(0.65, 1.20, t_ao);
    } else {
      base = (flags & kFlagSlot1) != 0u ? t1.rgb : vec3(0.035);
    }
    float tyre_dirt_amt = 0.0;
    if (!kIsInstPass && (flags & kFlagInstanced) == 0u) {
      tyre_dirt_amt = frame.damage_dirt.y;
    } else if (kIsInstPass || (flags & kFlagInstanced) != 0u) {
      uint td_bits = uint(round(max(car_instances[v_instance].pad.w, 0.0)));
      tyre_dirt_amt = float((td_bits >> 8u) & 255u) * (1.0 / 255.0);
    }
    if (tyre_dirt_amt > 0.01) {
      float mud_n = (kIsPlayerDrive || kIsInstPass)
                        ? (0.5 + 0.5 * sin(v_local_pos.y * 34.0 + v_local_pos.z * 29.0) * cos(v_local_pos.x * 23.0))
                        : fbm(v_local_pos.yz * 18.0 + vec2(v_local_pos.x * 14.0, -v_local_pos.x * 11.0));
      float mud = clamp(tyre_dirt_amt * (0.55 + 0.65 * mud_n), 0.0, 0.88);
      base = mix(base, vec3(0.16, 0.11, 0.065), mud);
    }
    reflectivity = 0.035;
    gloss = 0.18;
  } else if ((kAllowOpaqueMats || kIsGlassBlend) && klass == kRim) {
    vec3 rim_default = (submat == 1u) ? vec3(0.76, 0.78, 0.82)
                     : (submat == 2u) ? vec3(0.055, 0.06, 0.065)
                     : (submat == 3u || submat == 13u) ? vec3(0.36, 0.37, 0.39)
                     : (submat == 14u) ? vec3(0.14, 0.145, 0.155)
                     : (submat == 4u) ? vec3(0.46, 0.48, 0.52)
                                      : vec3(0.56, 0.58, 0.62);
    vec3 rim_xml_tint = (!kIsInstPass && frame.rim_shader.w > 0.5 && (flags & kFlagInstanced) == 0u) ? frame.rim_tint_dirt.rgb : vec3(1.0);
    // CAR-27 / CAR-25: Exclude inner barrel (2), disc rotors (3/13), drum brakes (14), and hubs (4) from custom rim paint.
    bool is_brake_or_hub = (submat == 3u || submat == 4u || submat == 13u || submat == 14u);
    bool is_rim_painted = !is_brake_or_hub && (submat != 2u) && ((flags & kFlagRimPaint) != 0u);
    vec3 rim_paint = is_rim_painted ? (draw_tint.rgb * rim_xml_tint) : rim_default;
    float wblur = clamp(draw.params.w, 0.0, 1.0);
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
    if ((flags & kFlagBlurRim) != 0u) {
      float blur_vis = smoothstep(0.05, 0.55, wblur) * clamp(draw_tint.a, 0.0, 1.0);
      if (blur_vis <= 0.004) discard;
      vec4 btex = (flags & kFlagSlot1) != 0u ? t1 : t0;
      if (is_rim_painted) {
        float bluma = clamp(dot(btex.rgb, vec3(0.2126, 0.7152, 0.0722)) * 1.45 + 0.12, 0.20, 1.15);
        base = mix(rim_paint * bluma, btex.rgb * rim_xml_tint, 0.15);
      } else {
        base = btex.rgb * rim_xml_tint;
      }
      alpha = clamp(btex.a * blur_vis, 0.0, 1.0);
      if (alpha <= 0.01) discard;
    } else
#endif
    if (kAllowOpaqueMats || kIsGlassBlend) {
      if ((flags & kFlagNoSlot0) == 0u) {
        if (is_brake_or_hub) {
          base = mix(rim_default, t0.rgb, t0.a);
        } else if (is_rim_painted) {
          // Aftermarket List_Wheels.RGB or Paint Shop custom rim paint: tint paintable regions
          // (t0.a == 0) modulated by baked wheel AO luma, keeping center caps/lugs (t0.a == 1) intact.
          float luma_ao = clamp(dot(t0.rgb, vec3(0.2126, 0.7152, 0.0722)) * 1.45 + 0.12, 0.20, 1.15);
          base = mix(rim_paint * luma_ao, t0.rgb, t0.a);
        } else {
          // Unpainted stock wheel (and inner_rim): preserve OEM baked wheel color directly
          // (Zonda R gold, Sesto Elemento black, Veyron SS orange).
          base = t0.rgb * rim_xml_tint;
        }
      } else {
        base = rim_paint;
      }
      if (kIsGlassBlend && (flags & kFlagHasBlurMesh) != 0u && wblur > 0.35) {
        // CAR-09: Smooth alpha fade-out on spinning static spokes (replacing IGN screen-door dither).
        alpha = clamp(1.0 - smoothstep(0.35, 0.85, wblur), 0.0, 1.0);
        is_fading_spoke = true;
      }
      if (kAllowOpaqueMats && !kMobileFast && !kIsInstPass && (flags & kFlagHasBlurMesh) == 0u && wblur > 0.01 &&
          (flags & kFlagNoSlot0) == 0u) {
        highp vec2 duv = v_uv0 - vec2(0.5);
        vec3 acc = base;
        float span = wblur * 0.52;
        for (int k = -3; k <= 3; ++k) {
          if (k == 0) continue;
          float a = float(k) * (span / 3.0);
          float ca = cos(a), sa = sin(a);
          highp vec2 ruv = vec2(0.5) + vec2(ca * duv.x - sa * duv.y, sa * duv.x + ca * duv.y);
          vec4 s0 = texture(slot0, ruv);
          if (is_brake_or_hub) {
            acc += mix(rim_default, s0.rgb, s0.a);
          } else if (is_rim_painted) {
            float sluma = clamp(dot(s0.rgb, vec3(0.2126, 0.7152, 0.0722)) * 1.45 + 0.12, 0.20, 1.15);
            acc += mix(rim_paint * sluma, s0.rgb, s0.a);
          } else {
            acc += s0.rgb * rim_xml_tint;
          }
        }
        base = mix(base, acc / 7.0, wblur * 0.92);
        base = mix(base, vec3(dot(base, vec3(0.3, 0.59, 0.11))) * 1.08, wblur * 0.22);
      }
    }
    if (submat == 1u) {
      metal = 0.94;
      gloss = 0.96;
      reflectivity = 0.72;
    } else if (submat == 2u) {
      metal = 0.20;
      gloss = 0.28;
      reflectivity = 0.04;
    } else if (submat == 3u || submat == 13u) {
      metal = 0.65;
      gloss = 0.52;
      reflectivity = 0.24;
    } else if (submat == 14u) {
      // CAR-25: Cast-iron drum brake housing (matte metallic iron, never glows).
      metal = 0.35;
      gloss = 0.24;
      reflectivity = 0.06;
    } else if (submat == 4u) {
      metal = 0.72;
      gloss = 0.70;
      reflectivity = 0.35;
    } else {
      gloss = mix(0.80, 0.90, wblur);
      metal = 0.66;
      reflectivity = (!kIsInstPass && frame.rim_shader.w > 0.5 && (flags & kFlagInstanced) == 0u)
                         ? clamp(0.42 * frame.rim_shader.y * frame.rim_shader.z, 0.08, 0.90)
                         : 0.42;
    }
  } else if ((kAllowOpaqueMats || kIsGlassBlend) && klass == kChrome) {
    float wblur = clamp(draw.params.w, 0.0, 1.0);
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
    if ((flags & kFlagCutout) != 0u && (flags & kFlagNoSlot0) == 0u) {
      // CAR-27: Chrome badges with alpha surrounds use A2C on MSAA and crisp alpha test.
      if (t0.a < 0.35) discard;
      alpha = t0.a;
    }
    if ((flags & kFlagBlurRim) != 0u) {
      float blur_vis = smoothstep(0.05, 0.55, wblur) * clamp(draw_tint.a, 0.0, 1.0);
      if (blur_vis <= 0.004) discard;
      vec4 btex = (flags & kFlagSlot1) != 0u ? t1 : t0;
      base = mix(vec3(0.76, 0.78, 0.82), btex.rgb, 0.75);
      alpha = clamp(btex.a * blur_vis, 0.0, 1.0);
      if (alpha <= 0.01) discard;
    } else
#endif
    if (kAllowOpaqueMats || kIsGlassBlend) {
      if (kIsGlassBlend && (flags & kFlagHasBlurMesh) != 0u && wblur > 0.35) {
        alpha = clamp(1.0 - smoothstep(0.35, 0.85, wblur), 0.0, 1.0);
        is_fading_spoke = true;
      }
      if (kAllowOpaqueMats && !kMobileFast && !kIsInstPass && (flags & kFlagHasBlurMesh) == 0u && wblur > 0.01 &&
          (flags & kFlagNoSlot0) == 0u) {
        vec2 duv = v_uv0 - vec2(0.5);
        vec3 acc = t0.rgb;
        float span = wblur * 0.52;
        for (int k = -3; k <= 3; ++k) {
          if (k == 0) continue;
          float a = float(k) * (span / 3.0);
          float ca = cos(a), sa = sin(a);
          vec2 ruv = vec2(0.5) + vec2(ca * duv.x - sa * duv.y, sa * duv.x + ca * duv.y);
          acc += texture(slot0, ruv).rgb;
        }
        base = mix(base, acc / 7.0, wblur * 0.88);
      }
    }
    if (submat == 24u) {
      // Retail Normal.xml <cockpit_chrome> + shaders_v16 PS#346: ChromeDiffuseScale = 0.0,
      // ChromeAmbientScale = 0.02, CubeScale = 0.30, MinCockpitShadow = 0.20 (never samples interior_lod0).
      base = vec3(0.02);
      gloss = 0.80;
      metal = 0.96;
      reflectivity = 0.30;
    } else {
      gloss = 0.96;
      metal = 0.92;
      reflectivity = 0.80;
    }
  } else if (kAllowOpaqueMats && klass == kWorld) {
    base = draw_tint.rgb;
    reflectivity = 0.02;
    gloss = 0.05;
  } else if (kAllowOpaqueMats && klass == kCarbon) {
    // Shared/carbonFiber.xds encodes the two-strand weave blend mask in alpha (t1.a),
    // while t1.rgb is near-black (~0.003 linear) and UV0 tiles ~400x so t0 (nodamage) is unusable.
    float cf_weave = (flags & kFlagSlot1) != 0u ? t1.a : 0.5;
    base = mix(vec3(0.015), vec3(0.055), cf_weave);
    is_clearcoat = true;
    coat_uses_smooth_normal = true;
    paint_metallic = (submat == 25u) ? 0.05 : 0.12;
    paint_scale = 1.0;
    reflectivity = (submat == 25u) ? 0.03 : 0.06;
    gloss = (submat == 25u) ? 0.65 : 0.90;
  } else if (kAllowOpaqueMats && klass == kOpaque) {
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
    // Cutout opaque badges (e.g. manufacturer emblems, liveryBadge) carry alpha == 0 surrounds in slot 0.
    if ((flags & kFlagCutout) != 0u && (flags & kFlagGrille) == 0u && (flags & kFlagNoSlot0) == 0u) {
      if (t0.a < 0.35) discard;
      alpha = t0.a;
    }
#endif
    if ((flags & kFlagGrille) != 0u) {
      gloss = 0.25;
      reflectivity = 0.04;
    } else if ((flags & kFlagFlat) != 0u) {
      gloss = 0.15;
      reflectivity = 0.03;
    } else if (submat == 26u) {
      // Polished aluminum / chrome hardware emblem: scale diffuse so reflective metal never looks chalky white.
      base = (flags & kFlagNoSlot0) == 0u ? t0.rgb : vec3(0.75);
      metal = 0.82;
      gloss = 0.90;
      reflectivity = 0.65;
      diffuse_scale = 0.30;
    } else if (submat == 27u) {
      // Dark satin anodized metal (`misc`).
      base = ((flags & kFlagNoSlot0) == 0u ? t0.rgb : vec3(0.40)) * 0.30;
      metal = 0.45;
      gloss = 0.50;
      reflectivity = 0.12;
    } else if (submat == 28u) {
      // Satin-matte dielectric (`matte_colors` / `matte` / `dullplastic` / FM3 `plastic2`).
      if ((flags & kFlagNoSlot0) != 0u) base = vec3(0.045, 0.047, 0.050);
      else base = mix(vec3(0.0), t0.rgb, t0.a) * draw.tint.rgb;
      if (frame.track_shadow_color.w > 0.5) base *= 0.24;
      gloss = 0.18;
      reflectivity = 0.03;
    } else if (submat == 29u) {
      // Red race-kit rollcage / tow-hook (`race_kit_red`).
      vec3 ao_r = (flags & kFlagNoSlot0) == 0u ? mix(vec3(0.45), clamp(t0.rgb, vec3(0.0), vec3(1.0)), 0.55) : vec3(1.0);
      base = vec3(0.55, 0.02, 0.02) * ao_r;
      gloss = 0.62;
      reflectivity = 0.045;
    } else if (submat == 18u) {
      // Undercarriage / chassis / frame / black & rubber trim: sample Shared/undercarriage.xds
      // when bound in slot 1, modulated by @atlas AO (t0) so undersides never render bright white.
      vec3 ao = (flags & kFlagNoSlot0) == 0u ? mix(vec3(0.35), clamp(t0.rgb, vec3(0.0), vec3(1.0)), 0.65) : vec3(1.0);
      vec3 uc = (flags & kFlagSlot1) != 0u ? mix(vec3(0.028, 0.030, 0.033), t1.rgb * 0.35, 0.70)
                                           : vec3(0.028, 0.030, 0.033);
      base = uc * ao;
      gloss = 0.10;
      reflectivity = 0.02;
    } else if ((flags & kFlagNoSlot0) != 0u) {
      // Untextured kOpaque fallback: dark matte charcoal instead of (1,1,1) white.
      base = vec3(0.040, 0.042, 0.046);
      gloss = 0.15;
      reflectivity = 0.025;
    } else if (t0.a < 0.10 && n_geom.y < -0.45) {
      // Downward-facing unpainted underbody panels on @atlas: keep matte underbody charcoal.
      base = vec3(0.030, 0.032, 0.035) * mix(vec3(0.40), clamp(t0.rgb, vec3(0.0), vec3(1.0)), 0.60);
      gloss = 0.10;
      reflectivity = 0.02;
    }
  }

  // Real damage_LOD0.xds impact scratches/scuffs & Shared/dirt_pattern + dirt_mask accumulation.
  // CAR-29: Support both the player car (frame uniforms) and instanced AI/traffic cars
  // (per-instance packed zones/scratch/dirt in car_instances[v_instance].pad.yzw).
  if (kAllowOpaqueMats && !kCarClean && !(kMobileFast && kIsInstPass) &&
      (klass == kPaint || klass == kOpaque || klass == kCarbon || klass == kRim ||
       (klass == kLamp && (flags & kFlagDamageMap) != 0u))) {
    bool inst_dd = kIsInstPass || ((flags & kFlagInstanced) != 0u);
    vec4 dmg_zones_v = frame.damage_zones;
    float dmg_scratch_v = frame.damage_dirt.w;
    float body_dirt_v = frame.damage_dirt.x;
    if (inst_dd) {
      uint zbits = uint(round(max(car_instances[v_instance].pad.y, 0.0)));
      dmg_zones_v = vec4(float(zbits & 63u), float((zbits >> 6u) & 63u),
                         float((zbits >> 12u) & 63u), float((zbits >> 18u) & 63u)) * (1.0 / 63.0);
      dmg_scratch_v = clamp(car_instances[v_instance].pad.z, 0.0, 1.0);
      uint dbits = uint(round(max(car_instances[v_instance].pad.w, 0.0)));
      body_dirt_v = float(dbits & 255u) * (1.0 / 255.0);
    }
    float z_front = smoothstep(0.65, 1.95, -v_local_pos.z) * dmg_zones_v.x;
    float z_rear = smoothstep(0.65, 1.95, v_local_pos.z) * dmg_zones_v.y;
    float x_left = smoothstep(0.50, 0.95, -v_local_pos.x) * dmg_zones_v.z;
    float x_right = smoothstep(0.50, 0.95, v_local_pos.x) * dmg_zones_v.w;
    float local_dmg = clamp(max(max(z_front, z_rear), max(x_left, x_right)), 0.0, 1.0);
    if (has_voxel_dmg_frag && !inst_dd && (flags & kFlagDamageMap) != 0u && v_tex_damage > 0.004) {
      // Exact retail shaders_v16 PS#258 scrape alpha-wipe & spec/env kill:
      // DamageAlphaScale=0.6, DamageSpecularKillAmount=0.7, DamageEnvironmentKillAmount=0.2,
      // DamageAlphaEnvironmentKillAmount=3.0.
      float tex_t = clamp(v_tex_damage, 0.0, 1.0);
      vec4 dm = texture(damage_map, v_uv0);
      float clean_w = clamp(((1.0 - tex_t) - (dm.a - 0.6)) / 0.6, 0.0, 1.0);
      base = mix(dm.rgb, base, clean_w);
      float spec_mult = clamp(1.0 - tex_t * 0.7 * dm.a, 0.0, 1.0);
      float env_mult = clamp(1.0 - tex_t * 0.2, 0.0, 1.0) * clamp(1.0 - tex_t * 3.0 * dm.a, 0.0, 1.0);
      gloss *= mix(0.18, 1.0, spec_mult);
      coat_mask *= env_mult;
      paint_metallic *= clean_w;
    } else if (local_dmg > 0.02 && dmg_scratch_v > 0.01) {
      float dmg_amt = clamp(local_dmg * dmg_scratch_v, 0.0, 1.0);
      // Directional scrape streaks along car-local panels for subtle scuff breakup on fallback meshes.
      float streak = (kMobileFast || kIsPlayerDrive || inst_dd) ? 0.55 : smoothstep(0.48, 0.84, fbm(vec2(v_local_pos.z * 7.5 + v_local_pos.x * 3.0, v_local_pos.y * 22.0)));
      float scratch_mask = 0.0;
      vec3 dmg_col = vec3(0.14, 0.145, 0.155);
      if ((flags & kFlagDamageMap) != 0u) {
        vec4 dm = texture(damage_map, v_uv0);
        // damage_LOD0.xds uses the same paint-mask alpha convention as nodamage_LOD0.xds:
        // alpha=0 is clean paint, alpha>0 is authored scratches/chips/scuffs.
        float alpha_delta = clamp(dm.a - t0.a, 0.0, 1.0);
        float opaque_delta = smoothstep(0.08, 0.35, length(dm.rgb - t0.rgb)) * step(0.95, min(t0.a, dm.a));
        float tex_dmg = max(alpha_delta, opaque_delta);
        scratch_mask = clamp(tex_dmg * smoothstep(0.02, 0.55, dmg_amt) * (0.45 + 0.55 * dmg_amt), 0.0, 0.92);
        vec3 dm_safe = min(dm.rgb, vec3(0.36));
        vec3 bare_metal = mix(vec3(0.10, 0.105, 0.115), vec3(0.28, 0.30, 0.33), smoothstep(0.45, 0.85, tex_dmg));
        dmg_col = mix(dm_safe, bare_metal, smoothstep(0.50, 0.90, tex_dmg) * 0.55);
      } else {
        vec3 dp = texture(shared_dirt_pattern, v_uv0 * 4.0).rgb;
        scratch_mask = clamp(streak * dmg_amt * 0.65, 0.0, 0.65);
        dmg_col = mix(vec3(0.12, 0.125, 0.135), min(dp, vec3(0.28)), 0.35);
      }
      base = mix(base, dmg_col, scratch_mask);
      gloss = mix(gloss, 0.14, scratch_mask * 0.85);
      metal = mix(metal, 0.45, smoothstep(0.50, 0.88, scratch_mask));
      coat_mask *= (1.0 - scratch_mask * 0.92);
    }
    if (body_dirt_v > 0.01) {
      float low_mask = 1.0 - smoothstep(0.02, 0.76, v_local_pos.y);
      highp vec2 dirt_uv = v_local_pos.xz * 0.75 + vec2(v_local_pos.y * 0.9, v_local_pos.y * 0.6);
      vec4 dpat = texture(shared_dirt_pattern, dirt_uv * 2.5);
      bool has_car_dirt = !inst_dd && ((uint(max(frame.rim_tint_dirt.w, 0.0) + 0.5) & 1u) != 0u);
      float m = 0.5;
      float dirt = 0.0;
      if (has_car_dirt && (flags & kFlagNoSlot0) == 0u && klass != kRim && klass != kCarbon) {
        // Sample authentic per-car dirt_mask.xds on atlas UV0 for authored wheel-arch/rocker splatter.
        vec4 dmsk = texture(shared_dirt_mask, v_uv0);
        m = clamp(max(dmsk.r, max(dmsk.g, dmsk.a)), 0.05, 1.0);
        dirt = clamp(body_dirt_v * mix(0.45, 1.05, low_mask) * m, 0.0, 0.90);
      } else {
        vec4 dmsk = texture(shared_dirt_mask, dirt_uv * 1.2);
        m = clamp(max(dmsk.r, dmsk.a), 0.15, 1.0);
        dirt = clamp(body_dirt_v * (low_mask * 0.85 + 0.20) * m, 0.0, 0.88);
      }
      vec3 mud_col = mix(vec3(0.18, 0.12, 0.075), dpat.rgb * 0.45, 0.65);
      base = mix(base, mud_col, dirt);
      gloss = mix(gloss, 0.08, dirt * 0.92);
      metal = mix(metal, 0.0, dirt * 0.95);
      coat_mask *= (1.0 - dirt * 0.95);
    }
  }

  float occlusion = mix(0.35, 1.0, v_prt_sh.x);
  bool in_cockpit_interior = (frame.shadow_bias.y > 0.5) && ((flags & kFlagInstanced) == 0u) &&
                             (klass == kInterior || klass == kGauge || klass == kCarbon ||
                              (klass == kChrome && submat == 24u));
  vec3 key = safe_unit(frame.key_light.xyz, vec3(0.0, 1.0, 0.0));
  vec3 h = safe_half_vec(view, key);
  float nh = clamp(dot(n, h), 0.0, 1.0);
  float ndl = clamp(dot(n, key), 0.0, 1.0);

  vec3 diffuse_light = vec3(0.0);
  vec3 direct_col = vec3(0.0);
  vec3 dyn_spec_coat = vec3(0.0);
  vec3 dyn_spec_std = vec3(0.0);
  float lit = 1.0;
  float sun_hemi = 1.0;
  float occ_refl = occlusion;

  vec3 up = vec3(0.0, 1.0, 0.0);
  if (kDriveMode || frame.drive.w > 0.5) {
    up = dot(frame.drive.xyz, frame.drive.xyz) > 1e-6 ? normalize(frame.drive.xyz) : vec3(0.0, 1.0, 0.0);
    // Use car-specific sun color scaled by IBLDirectScaleCar (0.6238 vs env 1.30).
    vec3 sun_col = frame.car_sun_color.w >= 0.0
                       ? frame.car_sun_color.rgb
                       : (frame.sun_color.w >= 0.0 ? frame.sun_color.rgb * 0.48 : kSunColour * 0.48);
    vec3 sky_col = frame.sun_color.w >= 0.0 ? frame.car_light_top.rgb : kSkyColour;
    vec3 gnd_col = frame.sun_color.w >= 0.0 ? frame.car_light_bot.rgb : kGroundColour;
    if (frame.track_light_color.w > 0.5) sun_col *= frame.track_light_color.rgb;
    if (frame.track_dark_color.w > 0.001) {
      gnd_col = mix(gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
    }
    // Honor retail CarHLColourBottom = (0,0,0) with subtle outdoor ground-bounce illumination
    // derived from world HLBottomColour so vertical shadowed rear panels preserve true paint chroma.
    float car_night_w = clamp(frame.sky_color.w, 0.0, 1.0);
    sun_col *= mix(1.0, 0.22, car_night_w);
    vec3 world_gnd_bounce = frame.ground_color.w >= -0.5 ? (frame.ground_color.rgb * 0.16) : vec3(0.0);
    world_gnd_bounce *= mix(1.0, 0.18, car_night_w);
    gnd_col = max(gnd_col, max(world_gnd_bounce, min(sky_col * 0.08, vec3(0.018))));
    float shadow_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
    bool fast_car_sh = kIsInstPass || (kMobileFast && kIsGlassBlend && (flags & kFlagInstanced) != 0u);
    float raw_lit = (shadow_scale > 0.001 && ndl > 0.0) ? drive_shadow(v_position, n_geom, fast_car_sh) : 1.0;
    // Smooth grazing transition across the ndl=0 terminator avoids harsh clearcoat reflection
    // seams or curved-panel self-shadowing bands on bumpers, fenders, and decklids.
    float term_w = smoothstep(0.01, 0.10, ndl);
    lit = mix(1.0, mix(1.0, raw_lit, term_w), shadow_scale);
    // Shadows attenuate direct sun only (SKY_AND_TOD §8.2); hemisphere & L1 SH ambient stay decoupled.
    float sh_u = clamp(0.5 + 0.5 * dot(n, up), 0.0, 1.0);
    float sh_t = (kMobileFast ? (sh_u * sh_u) : pow(sh_u, 1.85)) * 0.56;
    float car_ibl_amb = (frame.sun_color.w >= 0.0 ? clamp(frame.car_light_top.w, 0.55, 1.45) : 1.0) *
                        mix(1.0, in_cockpit_interior ? 0.52 : 0.48, car_night_w);
    vec3 hemi_col = mix(gnd_col, sky_col, sh_t) * car_ibl_amb;
    if (frame.track_lightmap_params.w > 0.01) {
      vec3 prt_n = safe_unit(mix(n, safe_unit(v_prt_sh.yzw, n), 0.65), n);
      vec3 gn = safe_unit(vec3(dot(prt_n, frame.env_basis_x.xyz),
                               dot(prt_n, frame.env_basis_y.xyz),
                               dot(prt_n, frame.env_basis_z.xyz)),
                          vec3(0.0, 1.0, 0.0));
      // Retail shaders_v16 VS 0 + Lambertian cosine-convolved PRT SH basis (A0*Y00=1.1807, A1*Y1m=1.3633) * (1/pi).
      vec4 sh_b = vec4(1.1807, -1.3633 * gn.y, 1.3633 * gn.z, -1.3633 * gn.x) * 0.31830989;
      vec3 sh_amb = max(vec3(dot(frame.sh_l1_r, sh_b),
                             dot(frame.sh_l1_g, sh_b),
                             dot(frame.sh_l1_b, sh_b)), vec3(0.0)) *
                    mix(1.0, in_cockpit_interior ? 0.65 : 0.56, car_night_w);
      if (max(sh_amb.r, max(sh_amb.g, sh_amb.b)) > 0.001) {
        hemi_col = mix(hemi_col, min(sh_amb, vec3(4.0)), frame.track_lightmap_params.w);
      }
    }
    if (in_cockpit_interior || klass == kInterior || klass == kGauge || (klass == kChrome && submat == 24u)) {
      // Retail shaders_v16 PS #348 / #356-359 / #316 + Colorado TrackSettings.xml:
      // shLightScalars = (CockpitDirectionalScalar=2.5, CockpitHemisphericalScalar=4.0), Normal.xml PaintScale=0.50,
      // MinCockpitShadow (0.10, 0.60 smooth_metal, 0.20 chrome), and GaugeAmbientAmt (0.003) / GaugeDirectionalAmt (0.12).
      bool is_gauge_pix = (klass == kGauge) || (submat == 15u) || (submat == 16u) || (submat == 17u);
      float min_cp_shadow = (submat == 5u) ? 0.60 : ((klass == kChrome && submat == 24u) ? 0.20 : 0.10);
      float diff_shadow = max(lit, min_cp_shadow);
      float ny_up = clamp(dot(n, up), 0.0, 1.0);
      vec3 cp_lightmap = sky_col * (ny_up * ny_up * 0.18 * car_ibl_amb);
      if (is_gauge_pix) {
        // Retail shaders_v16 PS#316/#318: no PRT multiplication; direct = shDirectionalColour * shLightScalars.x (2.5)
        // * ndl * GaugeDirectionalAmt (0.12) * max(shadow, MinCockpitShadow),
        // ambient = (pow(saturate(N.y), LightmapPower) * psLightMapColour + GaugeAmbientAmt 0.003) * shLightScalars.y (4.0).
        diffuse_light = sun_col * (2.5 * 0.12) * ndl * diff_shadow + (cp_lightmap + vec3(0.003)) * 4.0;
      } else {
        float cp_dir_k = in_cockpit_interior ? 1.25 : 1.0;
        float cp_hemi_k = in_cockpit_interior ? 2.5 : 1.0;
        // Retail cockpit_headliner.fxobj PS#1: half-Lambert wrap (0.5 + 0.5*sat(N.L))^2 keeps roof/visor cloth non-black.
        float cp_ndl = (submat == 23u) ? pow(0.5 + 0.5 * ndl, 2.0) : ndl;
        vec3 cp_hemi = in_cockpit_interior ? max(hemi_col, mix(gnd_col, sky_col, max(sh_t, 0.45)) * car_ibl_amb) : hemi_col;
        diffuse_light = sun_col * cp_ndl * diff_shadow * cp_dir_k * occlusion + (cp_hemi + cp_lightmap) * cp_hemi_k * occlusion;
      }
    } else {
      diffuse_light = sun_col * ndl * lit * mix(0.6, 1.0, occlusion) + hemi_col * occlusion;
    }
    // Projected headlight beams illuminating other vehicles at night/tunnels (CAR-07: 24 beams).
    bool skip_inst_glass_lights = kMobileFast && kIsGlassBlend && ((flags & kFlagInstanced) != 0u);
    int hl_cap = kMobileFast ? (kIsInstPass ? 2 : 4) : 24;
    int hl_count = min(int(headlights.count_night.x + 0.5), hl_cap);
    mediump float hl_night = headlights.count_night.y;
    if (!kCarDayOnly && !skip_inst_glass_lights && hl_count > 0 && hl_night > (kMobileFast ? 0.02 : 0.004) &&
        (!kMobileFast || !kIsInstPass || eye_dist < 36.0)) {
      mediump vec3 hl_sum = vec3(0.0);
      for (int i = 0; i < hl_count; ++i) {
        highp vec3 origin = headlights.beams[i].origin_range.xyz;
        highp float range = headlights.beams[i].origin_range.w;
        highp vec3 to_p = v_position - origin;
        highp float d2 = dot(to_p, to_p);
        if (d2 >= range * range || d2 < 1.2) continue;
        highp vec3 bdir = headlights.beams[i].dir_power.xyz;
        if (dot(to_p, bdir) <= 0.35) continue;
        highp vec4 c = headlights.beams[i].proj * vec4(v_position, 1.0);
        if (c.w <= 0.1) continue;
        highp vec2 buv = c.xy / c.w * 0.5 + 0.5;
        if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) continue;
        vec4 ck = texture(headlight_cookie, buv);
        float pattern = max(max(ck.r, ck.g), ck.b) * max(ck.a, 0.25);
        highp float dist = sqrt(d2);
        float att = pow(clamp(float(1.0 - dist / range), 0.0, 1.0), 1.45);
        float edge = smoothstep(0.0, 0.08, float(buv.x)) * (1.0 - smoothstep(0.92, 1.0, float(buv.x))) *
                     smoothstep(0.0, 0.08, float(buv.y)) * (1.0 - smoothstep(0.92, 1.0, float(buv.y)));
        float facing = max(dot(n, vec3(-to_p / dist)), 0.0);
        hl_sum += headlights.beams[i].color.rgb * pattern * att * edge * facing * headlights.beams[i].dir_power.w;
      }
      diffuse_light += hl_sum * hl_night * 0.85;
    }
    // Dynamic point lights: nearby night streetlamps/tunnel lamps + active brake/reverse/backfire spill.
    int dyn_cap = kMobileFast ? 2 : 6;
    int dyn_count = clamp(int(frame.dyn_light_meta.x + 0.5), 0, dyn_cap);
    if (!kCarDayOnly && !skip_inst_glass_lights && dyn_count > 0) {
      mediump vec3 dyn_diff = vec3(0.0);
      mediump float std_pow = float(spec_aa_power(mix(12.0, 220.0, gloss), geom_spec_var));
      highp float dyn_coat_alpha = sqrt(clamp(0.09 * 0.09 + geom_spec_var, 1e-4, 0.90));
      mediump float day_sun_k = (frame.ground_color.w >= -0.5 ? 1.0 : 0.0) *
                                smoothstep(0.06, 0.30, dot(up, key)) *
                                (1.0 - clamp(frame.sky_color.w, 0.0, 1.0));
      for (int i = 0; i < dyn_count; ++i) {
        highp vec3 lpos = frame.dyn_light_pos[i].xyz;
        highp float radius = max(frame.dyn_light_pos[i].w, 0.5);
        highp vec3 to_l = lpos - v_position;
        highp float d2 = dot(to_l, to_l);
        highp float r2 = radius * radius;
        if (d2 >= r2 || d2 < 1e-4) continue;
        highp float dist = sqrt(d2);
        vec3 L = vec3(to_l / dist);
        mediump float ndl_l = max(dot(n, L), 0.0);
        if (ndl_l <= 0.001) continue;
        mediump float ratio = float(d2 / r2);
        mediump float win = clamp(1.0 - ratio * ratio, 0.0, 1.0);
        mediump float att = (win * win) / float(1.0 + 0.045 * d2);
        mediump vec3 raw_lc = frame.dyn_light_col[i].rgb;
        bool is_red_brake = (raw_lc.r > raw_lc.g * 4.5) && (raw_lc.r > raw_lc.b * 6.0);
        mediump float dyn_day_atten = is_red_brake ? mix(1.0, 0.05, day_sun_k) : mix(1.0, 0.65, day_sun_k);
        mediump float dyn_car_atten = (!is_red_brake && (kDriveMode || frame.drive.w > 0.5)) ? 0.85 : 1.0;
        mediump vec3 lcol = raw_lc * (att * dyn_day_atten * dyn_car_atten);
        mediump float spec_s = max(frame.dyn_light_col[i].w, 0.0);
        dyn_diff += lcol * ndl_l;
        if (!kMobileFast) {
          vec3 H_l = safe_half_vec(L, view);
          mediump float nh_l = clamp(dot(n, H_l), 0.0, 1.0);
          dyn_spec_coat += lcol * float(ggx_d(nh_l, dyn_coat_alpha) * 0.045) * ndl_l * spec_s;
          dyn_spec_std += lcol * float(safe_spec_pow(nh_l, std_pow)) * ((std_pow + 8.0) * 0.035) * ndl_l * gloss * spec_s;
        }
      }
      diffuse_light += dyn_diff;
    }
    direct_col = sun_col;
    // DynamicEnvLightmapDampner = 0.30 (0.50 for chrome per Normal.xml).
    float damp = (klass == kChrome && submat != 24u) ? 0.50 : 0.30;
    occ_refl = occlusion * mix(damp, 1.0, lit * sun_hemi);
  } else {
    vec3 fill = normalize(frame.fill_light.xyz);
    diffuse_light = env(n, 6.0) * frame.tint_light.rgb * occlusion +
                    (frame.key_light.w * ndl * mix(0.5, 1.0, occlusion) +
                     frame.fill_light.w * max(dot(n, fill), 0.0) * occlusion) * frame.tint_light.rgb;
    direct_col = frame.key_light.w * frame.tint_light.rgb;
  }

  vec3 colour;
  if (kCarPassMode == 0 && (flags & kFlagMirror) != 0u) {
    if (frame.shadow_far_bias.w > 0.5 && draw.uv1.y > 0.0 && draw.uv1.w > 0.0) {
      float u_lo = 0.338, u_hi = 0.662;
      if (submat == 10u) {
        u_lo = 0.004;
        u_hi = 0.329;
      } else if (submat == 12u) {
        u_lo = 0.671;
        u_hi = 0.996;
      }
      // CAR-23: Use authored mesh UV0 on curved mirrors (draw.params.w > 0.5), else planar XY.
      uint mir_mode = uint(max(draw.params.w, 0.0) + 0.5);
      float u_loc = 0.5;
      float v_loc = 0.5;
      if ((mir_mode & 1u) != 0u) {
        u_loc = clamp((v_uv0.x - draw.uv1.x) * draw.uv1.y, 0.0, 1.0);
        if ((mir_mode & 2u) != 0u) u_loc = 1.0 - u_loc;
        v_loc = clamp((v_uv0.y - draw.uv1.z) * draw.uv1.w, 0.0, 1.0);
        if ((mir_mode & 4u) != 0u) v_loc = 1.0 - v_loc;
      } else {
        u_loc = clamp((v_position.x - draw.uv1.x) * draw.uv1.y, 0.0, 1.0);
        v_loc = clamp(1.0 - (v_position.y - draw.uv1.z) * draw.uv1.w, 0.0, 1.0);
      }
      vec2 muv = vec2(mix(u_lo, u_hi, 1.0 - u_loc), clamp(v_loc, 0.01, 0.99));
      // Retail shaders_v16 PS #322-325: pure mirror RT output without artificial darkening or env glare.
      colour = texture(mirror_map, muv).rgb;
    } else {
      colour = env(r, 0.45) * (0.28 * occlusion);
    }
    alpha = 1.0;
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  } else if (kIsGlassAdd || ((kIsGlassBlend || kCarPassMode == 0) && klass == kGlass)) {
    if (kIsGlassAdd || ((flags & kFlagCover) != 0u && submat == 8u)) {
      // Retail shaders_v16 PS#288 (Pass 2 additive lamp cover): env cubemap dampened by shadow +
      // DamageLightsSampler.a, no sun specular; F_cov is authored for Xenos sqrt(L) RT -> F_cov * F_cov in linear HDR.
      float cov_occ = occlusion * mix(0.24, 1.0, lit * sun_hemi);
      vec3 cov_refl = env(r, clamp(float(geom_spec_var) * 8.0, 0.0, 3.0)) * frame.reflect_tint.rgb * cov_occ;
      float lmask_add = (has_voxel_dmg_frag && (flags & kFlagDamageMap) != 0u && v_tex_damage > 0.01)
                            ? texture(damage_map, v_uv0).a
                            : 1.0;
      float F_cov = mix(0.40, 0.10, pow(nv, 5.0));
      float F_cov_lin = F_cov * F_cov;
      if ((flags & kFlagSlot1) != 0u && draw.params.w > 0.01) {
        bool cov_lit = (flags & kFlagLampEmissive) != 0u;
        vec3 cov_emit = vec3(0.0);
        if (cov_lit) {
          float t1_max = max(t1.r, max(t1.g, t1.b));
          float lens_rib = mix(0.22, 0.92, smoothstep(0.04, 0.65, t1_max));
          float ang = 0.55 + 0.45 * pow(nv, 1.15);
          bool red_cov = (draw_tint.r > max(draw_tint.g, draw_tint.b) * 2.0);
          float cov_hdr_gain = red_cov ? mix(0.55, 2.2, clamp(frame.sky_color.w, 0.0, 1.0))
                                       : mix(0.42, 0.78, clamp(frame.sky_color.w, 0.0, 1.0));
          vec3 cov_tint = red_cov ? vec3(draw_tint.r, draw_tint.g * 0.12, draw_tint.b * 0.12) : draw_tint.rgb;
          cov_emit = cov_tint * mix(vec3(1.0), t1.rgb, 0.35) * lens_rib * ang * (kLinearOut ? cov_hdr_gain : 0.45);
        }
        colour = (F_cov_lin * cov_refl + cov_emit) * lmask_add;
      } else {
        colour = (F_cov_lin * cov_refl) * lmask_add;
      }
      alpha = 1.0;
    } else if (submat == 6u) {
      // Keep un-premultiplied until after out_rgb() so non-HDR encode_srgb does not lift alpha^0.45.
      colour = base * (diffuse_light + vec3(0.02));
    } else {
      bool cockpit_interior_glass = (frame.shadow_bias.y > 0.5) && ((flags & kFlagInstanced) == 0u);
      bool drive_ext_glass = !cockpit_interior_glass && (kDriveMode || frame.drive.w > 0.5);
      // Retail shaders_v16 PS #293 (<frontwindow>/<window>): FresnelIndex = 4.35 -> F0 = 0.3921,
      // FresnelScalar = 0.70, alpha = clamp(GlassColor.a + F_env, 0, GlassMaxOpacity 1.0),
      // rgb = mix(base * diffuse_light, env_refl, F_env) (premultiplied for Vulkan ONE / ONE_MINUS_SRC_ALPHA).
      float omv_g = clamp(1.0 - nv, 0.0, 1.0);
      float omv_g2 = omv_g * omv_g;
      float omv_g5 = omv_g2 * omv_g2 * omv_g;
      const float f0_g = 0.39210;  // ((4.35 - 1) / (4.35 + 1))^2
      float F_env = clamp((f0_g + (1.0 - f0_g) * omv_g5) * 0.70, 0.0, 1.0);
      float glass_spec_s = cockpit_interior_glass ? 1.0 : clamp(frame.mat_car_scales.w, 0.5, 1.6);
      float glass_refl_damp = (cockpit_interior_glass ? 0.18 : 1.0) * mix(1.0, glass_spec_s, 0.5);
      vec3 raw_glass_env = env(r, clamp(float(geom_spec_var) * 8.0, 0.0, 3.0));
      if (drive_ext_glass) {
        raw_glass_env = raw_glass_env / (vec3(1.0) + raw_glass_env * 0.08);
      }
      float glass_occ = mix(0.72, 1.0, occlusion) * mix(0.78, 1.0, lit);
      vec3 glass_refl = raw_glass_env * frame.reflect_tint.rgb * glass_occ * glass_refl_damp;
      vec3 glass_spec = dyn_spec_coat * (1.0 - glass_crack_vein * 0.50);
      if (cockpit_interior_glass) {
        float eff_alpha = min(alpha, 0.06);
        float glass_premul = kLinearOut ? eff_alpha : pow(clamp(eff_alpha, 0.0, 1.0), 2.2);
        colour = base * diffuse_light * glass_premul + (F_env * 0.16) * glass_refl + glass_spec +
                 glass_crack_rgb * (diffuse_light + vec3(0.18)) + emissive;
        alpha = clamp(max(eff_alpha + F_env * 0.08, glass_crack_vein * 0.75), 0.0, 0.85);
      } else {
        float out_a = clamp(alpha + F_env, 0.0, 1.0);
        vec3 glass_rgb = mix(base * diffuse_light, glass_refl, F_env) +
                         glass_crack_rgb * (diffuse_light + vec3(0.25)) + glass_spec + emissive;
        float premul_a = kLinearOut ? out_a : pow(out_a, 2.2);
        colour = glass_rgb * premul_a;
        alpha = out_a;
      }
    }
#endif
  } else if (kAllowOpaqueMats && is_clearcoat) {
    // Retail shaders_v16 car clearcoat uses clean vertex/smooth normal without procedural orange-peel.
    vec3 n_coat = coat_uses_smooth_normal ? n_smooth : n;
    vec3 r_coat = reflect(-view, n_coat);
    float nv_c = clamp(dot(n_coat, view), 0.0, 1.0);
    float nl_c = clamp(dot(n_coat, key), 0.0, 1.0);
    float nh_c = clamp(dot(n_coat, h), 0.0, 1.0);

    bool is_inst = kIsInstPass || ((flags & kFlagInstanced) != 0u);
    float p_fidx = 1.55;
    float p_fscl = 0.90;
    float p_cube = 1.00;
    if (klass == kCarbon) {
      // Retail Normal.xml <cockpit_carbon_fiber> / <carbon_fiber>: FresnelIndex=2.95, FresnelScalar=0.75.
      p_fidx = 2.95;
      p_fscl = (submat == 25u) ? 0.75 : 0.85;
      p_cube = 1.00;
    } else if (!is_inst) {
      p_fidx = clamp(frame.paint_shader_a.x, 1.0, 5.0);
      p_fscl = clamp(frame.paint_shader_a.y, 0.0, 1.5);
      p_cube = clamp(frame.paint_shader_a.z, 0.0, 2.0);
    }
    is_factory_matte = (klass != kCarbon) && (p_fidx <= 1.25 && p_fscl <= 0.30);
    float f0_ratio = (p_fidx - 1.0) / (p_fidx + 1.0);
    float F0_coat = clamp(f0_ratio * f0_ratio, is_factory_matte ? 0.004 : 0.038, 0.35);
    float omv_c = 1.0 - nv_c;
    float omv_c2 = omv_c * omv_c;
    float oml_c = 1.0 - nl_c;
    float oml_c2 = oml_c * oml_c;
    float coat_fres_v = (!kMobileFast && !is_factory_matte && (kDriveMode || frame.drive.w > 0.5))
                            ? pow(max(omv_c, 0.0), 4.5)
                            : (omv_c2 * omv_c2 * omv_c);
    float F_coat_v = clamp(F0_coat + (1.0 - F0_coat) * p_fscl * coat_fres_v, F0_coat, 0.90) * coat_mask;
    float F_coat_l = clamp(F0_coat + (1.0 - F0_coat) * p_fscl * (oml_c2 * oml_c2 * oml_c), F0_coat, 0.90) * coat_mask;
    // Clearcoat env reflection is decoupled from SpecularCubeScalar (0.0 in Normal.xml);
    // p_cube scales ONLY the metallic basecoat cube below. Weight upward-facing roofs/hoods
    // toward crisp sky shine while keeping shadowed vertical rear/side panels free of grey wash.
    float up_coat = smoothstep(0.0, 0.60, dot(n_coat, up));
    float mat_cc_scale = (klass == kPaint && !is_factory_matte) ? clamp(frame.mat_car_scales.x, 0.4, 1.8) : 1.0;
    float night_refl_damp = 1.0;
    float coat_env_scale = ((kDriveMode || frame.drive.w > 0.5) ? mix(0.75, 1.15, up_coat) : 0.72) *
                           (is_factory_matte ? mix(0.18, 0.65, clamp(p_fscl / 0.30, 0.0, 1.0)) : 1.0) * mat_cc_scale *
                           night_refl_damp;
    float coat_env_lod = clamp((is_factory_matte ? 3.8 : ((klass == kCarbon && submat == 25u) ? 2.2 : 0.20)) +
                                   float(geom_spec_var) * 10.0, 0.0, 5.5);
    vec3 coat_refl =
        (kMobileFast && is_inst && eye_dist > 75.0)
            ? (mix(frame.ground_color.rgb, frame.sky_color.rgb, 0.35 + 0.65 * up_coat) * occ_refl * coat_env_scale)
            : (env(r_coat, coat_env_lod) * frame.reflect_tint.rgb * occ_refl * coat_env_scale);
    float coat_rough = is_factory_matte ? 0.32 : ((klass == kCarbon && submat == 25u) ? 0.16 : 0.065);
    highp float coat_rough_aa = sqrt(clamp(coat_rough * coat_rough + geom_spec_var, 1e-4, 0.92));
    float coat_spec_scale = clamp(p_fscl * mat_cc_scale, 0.0, 1.5);
    float coat_ggx = float(ggx_d(nh_c, coat_rough_aa)) * 0.022 * coat_spec_scale;
    float xml_spec1 = 0.0;
    if (!is_inst && klass != kCarbon && frame.paint_shader_a.w > 0.001) {
      highp float p1_raw = clamp(frame.paint_shader_d.z, 8.0, 256.0);
      highp float p1_aa = spec_aa_power(p1_raw, geom_spec_var);
      highp float p1_e = clamp((p1_aa + 2.0) / (p1_raw + 2.0), 0.30, 1.0);
      xml_spec1 = float(safe_spec_pow(nh_c, p1_aa) * p1_e) * frame.paint_shader_a.w * 0.35;
    }
    vec3 coat_spec = (direct_col * (coat_ggx + xml_spec1) * nl_c * lit + dyn_spec_coat * coat_spec_scale) * coat_mask;

    float base_atten_direct = (1.0 - F_coat_v) * (1.0 - F_coat_l);
    float base_atten_ibl = 1.0 - F_coat_v;
    // Retail car paint uses physical basecoat diffuse + IBL without extra 53% lower-panel crush.
    float paint_drive_atten = (kDriveMode || frame.drive.w > 0.5) ? mix(0.89, 0.95, clamp(frame.sky_color.w, 0.0, 1.0)) : 1.0;
    vec3 basecoat = base * paint_scale * paint_drive_atten * diffuse_light * base_atten_ibl;
    if (paint_metallic > 0.01) {
      vec3 met_cube = (kMobileFast && !coat_uses_smooth_normal)
                          ? (coat_refl * (p_cube / max(coat_env_scale, 0.05)))
                          : (env(r, 3.4) * frame.reflect_tint.rgb * occ_refl * p_cube);
      vec4 ps_b = is_inst ? vec4(3.0, 12.0, 2.0, 4.0) : frame.paint_shader_b;
      float s2_gain = clamp(ps_b.x / 7.0, 0.25, 2.2);
      float s2_alpha = clamp(sqrt(2.0 / max(ps_b.y + 2.0, 3.0)) * 0.52, 0.14, 0.45);
      float s2_alpha_aa = sqrt(clamp(s2_alpha * s2_alpha + float(geom_spec_var) * 0.65, 1e-4, 0.95));
      float lobe_mid = float(ggx_d(nh, s2_alpha_aa)) * 0.15 * s2_gain;
      float lobe_broad = 0.0;
      if (!(kMobileFast && is_inst)) {
        float s3_gain = clamp(ps_b.z / 6.0, 0.25, 2.2);
        float s3_alpha = clamp(sqrt(2.0 / max(ps_b.w + 2.0, 3.0)) * 0.82, 0.28, 0.72);
        float s3_alpha_aa = sqrt(clamp(s3_alpha * s3_alpha + float(geom_spec_var) * 0.50, 1e-4, 0.95));
        lobe_broad = float(ggx_d(nh, s3_alpha_aa)) * 0.24 * s3_gain;
      }
      vec3 flake_tint = mix(base, vec3(0.95), 0.35);
      basecoat += base * met_cube * (0.25 * paint_drive_atten) * paint_metallic * base_atten_ibl;
      basecoat += base * direct_col * (lobe_mid + lobe_broad) * ndl * lit * paint_metallic * base_atten_direct;
      if (kEnableCarDetail && !kEnvProbe && !kMobileFast && !is_inst && flake_boost > 0.01) {
        float glint = eval_multiscale_flake(v_local_pos, n, h, T_frame, B_frame, 220.0, frame.phase_b_params.x);
        basecoat += flake_tint * direct_col * glint * (flake_boost * clamp(frame.mat_car_scales.y, 0.0, 2.5)) * ndl *
                    lit * paint_metallic * base_atten_direct;
      }
    }
    colour = basecoat + F_coat_v * coat_refl + coat_spec + emissive;
  } else if (kAllowOpaqueMats && !(kMobileFast && kIsInstPass) && klass == kRim && (submat == 3u || submat == 13u)) {
    vec3 rad_v = v_hub_radial - n * dot(v_hub_radial, n);
    float rlen = length(rad_v);
    vec3 R_axis = rlen > 1e-4 ? (rad_v / rlen) : T_frame;
    vec3 T_axis = normalize(cross(n, R_axis));
    highp float rotor_at = sqrt(clamp(0.09 * 0.09 + geom_spec_var, 1e-4, 0.95));
    highp float rotor_ab = sqrt(clamp(0.45 * 0.45 + geom_spec_var, 1e-4, 0.95));
    mediump float d_aniso = float(aniso_ggx_d(n, h, T_axis, R_axis, rotor_at, rotor_ab));
    mediump vec3 rotor_f0 = mix(vec3(0.04), base * 1.15, metal);
    mediump float omv_rot = 1.0 - nv;
    mediump float omv_rot2 = omv_rot * omv_rot;
    mediump vec3 rotor_f = rotor_f0 + (vec3(1.0) - rotor_f0) * (omv_rot2 * omv_rot2 * omv_rot);
    mediump vec3 aniso_spec = direct_col * rotor_f * (d_aniso * 0.18) * ndl * lit + dyn_spec_std * 0.45;
    mediump vec3 thermal_glow = vec3(0.0);
    {
      float disc_r = length(v_local_pos.yz);
      float rotor_r = (draw.params.w >= 0.08 && draw.params.w <= 0.30) ? draw.params.w : 0.175;
      mediump float pad_ring =
          smoothstep(rotor_r * 0.42, rotor_r * 0.64, disc_r) * (1.0 - smoothstep(rotor_r * 0.94, rotor_r * 1.18, disc_r));
      bool is_rear_rotor = (submat == 13u) || (v_position.z > 0.15);
      float rotor_heat = 0.0;
      if (!kIsInstPass && (flags & kFlagInstanced) == 0u) {
        mediump float front_h = max(frame.dyn_light_meta.y, frame.phase_b_params.y);
        mediump float rear_h = (frame.dyn_light_meta.y > 1e-4 || frame.dyn_light_meta.z > 1e-4)
                           ? frame.dyn_light_meta.z
                           : (frame.phase_b_params.y * 0.4286);
        rotor_heat = is_rear_rotor ? rear_h : front_h;
      } else {
        float ai_brk = clamp(car_instances[v_instance].lamp_rgb[1].r * 0.35, 0.0, 0.75);
        rotor_heat = is_rear_rotor ? (ai_brk * 0.45) : ai_brk;
      }
      thermal_glow = blackbody_rotor_rgb(rotor_heat) * pad_ring * clamp(frame.track_road_rotor.w, 0.0, 2.5);
    }
    mediump vec3 reflection = env(r, (1.0 - gloss) * 6.0) * frame.reflect_tint.rgb * occ_refl;
    colour = base * (1.0 - metal) * diffuse_light + rotor_f * reflection * 0.85 + aniso_spec + thermal_glow + emissive;
  } else {
    mediump float omv_std = 1.0 - nv;
    mediump float omv_std2 = omv_std * omv_std;
    // Roughness-damped Fresnel so rough matte interior/rubber/plastic surfaces never turn
    // into grazing-angle sky mirrors (while keeping full Schlick Fresnel on glossy chrome/rims).
    mediump float fresnel = reflectivity + (max(gloss, reflectivity) - reflectivity) * (omv_std2 * omv_std2 * omv_std);
    mediump vec3 specular_colour = mix(vec3(fresnel), base * mix(0.5, 1.0, fresnel), metal);
    mediump float env_gain = mix(0.12, 1.0, gloss * gloss);
    if (klass == kInterior || klass == kGauge) {
      // Retail shaders_v16 PS #348 / #356-359 / #316: NO env cubemap on gauges or plain/bumped plastic,
      // leather, stitching, cloth, mottled, or headliner; env cubemap ONLY on cockpit_wood (19) & smooth_metal (5).
      env_gain = (klass == kInterior && submat == 19u) ? 0.35 : ((klass == kInterior && submat == 5u) ? 0.22 : 0.0);
    } else if (klass == kChrome && submat == 24u) {
      env_gain = 0.30;
    } else if (is_matte_paint && !kIsInstPass && (flags & kFlagInstanced) == 0u) {
      env_gain = clamp(frame.paint_shader_a.z * 0.35, 0.04, 0.35);
    }
    mediump float std_env_lod = clamp((1.0 - gloss) * 6.0 + float(geom_spec_var) * 10.0, 0.0, 6.0);
    mediump vec3 reflection =
        (env_gain > 0.01) ? (env(r, std_env_lod) * frame.reflect_tint.rgb * occ_refl * env_gain) : vec3(0.0);
    if (klass == kInterior || klass == kGauge) {
      // Retail shaders_v16 PS #348/#356-359/#316 dual-lobe R*L Phong specular with Normal.xml powers/amounts.
      float rdotl_geom = clamp(dot(reflect(-view, n_geom), key), 0.0, 1.0);
      float rdotl_bump = clamp(dot(r, key), 0.0, 1.0);
      float spec_shadow = max(klass == kGauge ? (lit * v_prt_sh.x) : lit, (klass == kInterior && submat == 5u) ? 0.60 : 0.10);
      float sp = 0.0;
      if (klass == kGauge) {
        sp = pow(rdotl_bump, 7.0) * 0.05;
      } else if (submat == 5u) {
        sp = pow(rdotl_geom, 3.0) * 0.30 + pow(rdotl_bump, 5.0) * 1.00;
      } else if (submat == 19u) {
        sp = pow(rdotl_bump, 16.0) * 0.25;
      } else if (submat == 21u || submat == 22u) {
        sp = pow(rdotl_bump, 12.0) * 0.17;
      } else if (submat != 23u) {
        sp = pow(rdotl_bump, 7.0) * 0.17;
      }
      vec3 cp_spec = direct_col * sp * spec_shadow + dyn_spec_std * ((klass == kGauge || submat == 23u) ? 0.0 : 0.25);
      colour = base * (1.0 - metal) * diffuse_scale * diffuse_light + specular_colour * reflection + cp_spec + emissive;
    } else {
      mediump float spec_exp = mix(8.0, 400.0, gloss);
      mediump float spec_gain = gloss;
      if (is_matte_paint && !kIsInstPass && (flags & kFlagInstanced) == 0u) {
        spec_exp = clamp(frame.paint_shader_b.y, 4.0, 64.0);
        spec_gain = clamp(frame.paint_shader_b.x * 0.14, 0.08, 0.48);
      }
      highp float spec_exp_aa = spec_aa_power(spec_exp, geom_spec_var);
      mediump float spec_pow_v = float(safe_spec_pow(nh, spec_exp_aa));
      mediump vec3 highlight = (kDriveMode || frame.drive.w > 0.5)
                                   ? (direct_col * spec_pow_v * min(float(spec_exp_aa + 8.0) * 0.04, 12.0) * ndl * lit * spec_gain +
                                      dyn_spec_std)
                                   : (spec_pow_v * direct_col * spec_gain * clamp(float((spec_exp_aa + 2.0) / (spec_exp + 2.0)), 0.30, 1.0));
      colour = base * (1.0 - metal) * diffuse_scale * diffuse_light + specular_colour * (reflection + highlight) + emissive;
    }
    if (kAllowOpaqueMats && !(kMobileFast && kIsInstPass) && klass == kTyre) {
      mediump float nh2 = nh * nh;
      mediump float rubber_spec = (nh2 * nh2 * nh) * 0.16 * ndl * lit;
      mediump float rubber_rim = (omv_std2 * omv_std) * 0.06;
      mediump vec3 tyre_env = kMobileFast ? diffuse_light : env(n, 5.0);
      colour += direct_col * rubber_spec + tyre_env * rubber_rim * occlusion;
    }
  }
  if ((kDriveMode || frame.drive.w > 0.5) && (kCarPassMode != 0 || (flags & kFlagMirror) == 0u)) {
#ifdef SHOWROOM_OPAQUE_NO_DISCARD
    colour = apply_car_haze_dir(colour, eye_dist, -view, up, key, 1.0, false);
#else
    bool is_add_pass = kIsGlassAdd || (klass == kGlass && (flags & kFlagCover) != 0u && submat == 8u);
    float haze_alpha = (!is_add_pass && (klass == kGlass || is_fading_spoke)) ? alpha : 1.0;
    colour = apply_car_haze_dir(colour, eye_dist, -view, up, key, haze_alpha, is_add_pass);
#endif
  }
  colour *= frame.options.x;
  float out_a = alpha;
  bool post_premul = false;
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  if (!kIsGlassAdd && (((flags & kFlagBlurRim) != 0u) || is_fading_spoke || (klass == kGlass && submat == 6u))) {
    // Premultiply AFTER out_rgb() so non-HDR encode_srgb() never gamma-lifts alpha to alpha^0.45.
    post_premul = true;
    out_a = alpha;
  } else
#endif
  if (kLinearOut && kEnableSsr && kAllowOpaqueMats && klass != kGlass && (flags & kFlagCutout) == 0u &&
      (kCarPassMode != 0 || (flags & kFlagMirror) == 0u)) {
    // Encode automotive surface gloss into HDR alpha for Phase B Hi-Z SSR (0 on matte/tyre/interior).
    if (is_clearcoat) {
      out_a = is_factory_matte ? 0.0 : clamp(0.52 * coat_mask, 0.0, 0.58);
    } else if (klass == kChrome && submat != 24u) {
      out_a = 0.95;
    } else if (klass == kOpaque && submat == 26u) {
      out_a = 0.70;
    } else if (klass == kRim) {
      out_a = (submat == 1u) ? 0.85 : ((submat == 2u || submat == 14u) ? 0.0 : 0.45);
    } else {
      out_a = 0.0;
    }
  }
  vec3 encoded_rgb = out_rgb(colour);
  if (post_premul) encoded_rgb *= out_a;
  out_color = vec4(encoded_rgb, out_a);
  }
}
