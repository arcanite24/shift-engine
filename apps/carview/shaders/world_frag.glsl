// Shared body of world.frag and world_gpu.frag (GPU_DRIVEN defined by the latter).
#ifdef GPU_DRIVEN
#extension GL_EXT_nonuniform_qualifier : require
#endif
precision highp int;
// Keep UBO/push-constant/sampler/interface declarations highp so vertex-to-fragment
// stage precision matches world_vert.glsl and avoids an NVIDIA 621.14 nvgpucomp64
// RelaxedPrecision crash on interface/sampler bindings; helper functions and main()
// switch to mediump below for 2x FP16 ALU throughput on Adreno/mobile GPUs.
precision highp float;
#ifdef OPAQUE_NO_DISCARD
layout(early_fragment_tests) in;
#endif
// carview: Colorado's first-pass shading (WORLD-MATERIALS, "Minimal
// recipe"): slot 0's texture (sRGB when its format word says gamma) lit by
// the frame's sun and two-colour sky. Not the game's shading: no layer
// blends, AO, lightmaps or fog yet. Cut-outs (props, trees) write their
// diffuse alpha for alpha to coverage; decals and the lake blend with the
// texture's alpha times the vertex colour's (ours: which alpha the game
// uses is open). Output is encoded to sRGB here (UNORM targets) or linear
// for the drive's post chain (kLinearOut).

layout(set = 0, binding = 0) uniform Frame {
  highp mat4 view_projection;
  highp vec4 eye;
  vec4 key_light;
  vec4 fill_light;
  vec4 options;
  vec4 tint_light;
  vec4 reflect_tint;
  highp mat4 transparent_view_projection;
  vec4 stripe;
  highp mat4 shadow_matrix;  // the frame's space to the shadow map's clip
  highp vec4 shadow;
  highp vec4 shadow_bias;
  highp vec4 world_fade;  // prop LOD distance, its band; the edge fade's start and end
  vec4 drive;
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
  vec4 env_basis_y;        // xyz game Y in render space, w wind_dir_x
  vec4 env_basis_z;        // xyz game Z in render space, w wind_dir_z
  vec4 paint_two_tone;
  vec4 paint_finish;
  vec4 damage_dirt;
  vec4 damage_zones;
  vec4 car_sun_color;
  highp mat4 shadow_matrix_mid;  // Mid cascade orthographic sun shadow matrix (~90m)
  highp vec4 shadow_mid_bias;    // x mid bias, y 3-cascade (>0.5), z pcss (0/1/2), w cascades (2/3)
  highp vec4 phase_b_params;     // x car_detail, y rotor_glow, z frame_jitter, w ssr_active
  vec4 ambient_color;      // rgb TimeOfDayA AmbientColour (prop ambient), w ibl_ambient_scale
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
  highp vec4 dyn_light_pos[6];   // xyz render-space pos, w radius (m)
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
layout(set = 0, binding = 11) uniform sampler2DArray shadow_depth_raw;
struct WorldMaterialGpu {
  highp vec4 c0, c1, c2, c3, c4, c5, aux;
  uvec4 meta;
};
layout(std430, set = 0, binding = 12) readonly buffer WorldMaterials { WorldMaterialGpu world_materials[]; };
layout(set = 0, binding = 13) uniform samplerCube world_cubemaps[4];

const uint kWmfSpecIsNormB = 1u << 0u, kWmfSplatGreen = 1u << 1u, kWmfFoliage = 1u << 2u,
           kWmfNm1Only = 1u << 3u, kWmfWaterCube = 1u << 4u, kWmfRoadModulate = 1u << 9u,
           kWmfAddScroll = 1u << 10u, kWmfHasC5Spec = 1u << 11u, kWmfHasRoadC4 = 1u << 12u,
           kWmfRoadBlend = 1u << 13u, kWmfVblndOvly = 1u << 14u, kWmfHasWaterConst = 1u << 15u,
           kWmfHasNormalStr = 1u << 16u, kWmfVblndOpac = 1u << 19u, kWmfWaterNormalB = 1u << 22u,
           kWmfRoadNoise = 1u << 23u, kWmfDecalNoise = 1u << 24u, kWmfFm3RoadModulate = 1u << 25u;

vec3 sample_world_cubemap(uint slot, vec3 dir, float lod) {
  if (slot == 1u) return textureLod(world_cubemaps[1], dir, lod).rgb;
  if (slot == 2u) return textureLod(world_cubemaps[2], dir, lod).rgb;
  if (slot == 3u) return textureLod(world_cubemaps[3], dir, lod).rgb;
  return textureLod(environment, dir, lod).rgb;
}

vec3 perturb_normal_tangent(vec3 n_geom, vec4 vt, vec2 dxy) {
  vec3 t_proj = vt.xyz - n_geom * dot(vt.xyz, n_geom);
  float tl2 = dot(t_proj, t_proj);
  if (tl2 <= 1e-6) return n_geom;
  vec3 t_hat = t_proj * inversesqrt(tl2);
  vec3 b_hat = cross(n_geom, t_hat) * (vt.w < 0.0 ? -1.0 : 1.0);
  float nz = sqrt(max(1.0 - dot(dxy, dxy), 0.0));
  return normalize(t_hat * dxy.x + b_hat * dxy.y + n_geom * nz);
}

struct HeadlightBeam {
  highp mat4 proj;          // render-space pos -> headlight clip space
  highp vec4 origin_range;  // xyz origin in render space, w range (m)
  highp vec4 dir_power;     // xyz forward unit dir, w intensity
  vec4 color;         // rgb tint (xenon/halogen/HID), w unused
};
layout(set = 0, binding = 4) uniform Headlights {
  highp vec4 count_night;   // x active beam count (0..24), y night_scale (0..1), z time_sec, w unused
  HeadlightBeam beams[24];
} headlights;

#ifdef GPU_DRIVEN
// Bindless (world_gpu.cpp): shared REPEAT sampler + CLAMP_TO_EDGE sampler + array of sampled images
// (split descriptors keep per-stage sampler count well below MoltenVK/Android limits).
layout(set = 1, binding = 0) uniform sampler world_sampler;
layout(set = 1, binding = 1) uniform texture2D textures[];
layout(set = 1, binding = 2) uniform sampler world_clamp_sampler;
struct DrawGpu {
  highp vec4 tint;
  highp vec4 params;
  uvec4 tex0;  // albedo, layer_b, splat, light_map
  uvec4 tex1;  // normal_map, ao_map, layer_c, bit 0: fades in with the swap
  highp vec4 box_min;
  highp vec4 box_max;
  uvec4 draw;
  highp vec4 shift;
};
layout(std430, set = 2, binding = 0) readonly buffer Draws { DrawGpu items[]; };
layout(push_constant) uniform Push {
  highp mat4 model;
  vec4 sun;
  vec4 up;
  vec4 swap_pad;
  vec4 pad;
} push;
struct DrawView {
  highp mat4 model;
  vec4 sun;
  vec4 up;
  highp vec4 tint;
  highp vec4 params;
};
DrawView draw;
uvec4 g_tex0, g_tex1;
#define albedo sampler2D(textures[nonuniformEXT(g_tex0.x)], world_sampler)
#define layer_b sampler2D(textures[nonuniformEXT(g_tex0.y)], world_sampler)
#define splat_map sampler2D(textures[nonuniformEXT(g_tex0.z)], world_sampler)
#define light_map sampler2D(textures[nonuniformEXT(g_tex0.w)], world_sampler)
#define normal_map sampler2D(textures[nonuniformEXT(g_tex1.x)], world_sampler)
#define ao_map sampler2D(textures[nonuniformEXT(g_tex1.y)], world_clamp_sampler)
#define layer_c sampler2D(textures[nonuniformEXT(g_tex1.z)], world_sampler)
#define spec_map sampler2D(textures[nonuniformEXT(g_tex1.w >> 1u)], world_sampler)
vec4 sample_light_map_clamp(highp vec2 uv) {
  return texture(sampler2D(textures[nonuniformEXT(g_tex0.w)], world_clamp_sampler), uv);
}
layout(location = 6) flat in uint v_draw;
#else
layout(set = 1, binding = 0) uniform sampler2D albedo;
layout(set = 1, binding = 1) uniform sampler2D layer_b;     // Blend_B
layout(set = 1, binding = 2) uniform sampler2D splat_map;   // Splat
layout(set = 1, binding = 3) uniform sampler2D light_map;   // Light_Map (night emissive spill)
layout(set = 1, binding = 4) uniform sampler2D normal_map;  // NormalMap (DXN/BC5, Sub-Milestone 3)
layout(set = 1, binding = 5) uniform sampler2D ao_map;      // AO / AOMap (Sub-Milestone 3)
layout(set = 1, binding = 6) uniform sampler2D layer_c;     // Blend_C (Sub-Milestone 3)
layout(set = 1, binding = 7) uniform sampler2D spec_map;    // SpecularMap
vec4 sample_light_map_clamp(highp vec2 uv) { return texture(light_map, uv); }

layout(push_constant) uniform Draw {
  highp mat4 model;
  vec4 sun;
  vec4 up;
  highp vec4 tint;
  highp vec4 params;
} draw;
#endif

layout(location = 0) in highp vec3 v_position;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in highp vec2 v_uv0;
layout(location = 3) in highp vec2 v_uv1;
layout(location = 4) in vec4 v_colour;
layout(location = 5) flat in vec2 v_fade;  // the instance's fade weights (world.vert)
layout(location = 7) in highp vec2 v_uv2;        // TEXCOORD2 lightmap / AO UV
layout(location = 8) flat in float v_emissive_thresh;
layout(location = 9) in vec4 v_tangent;
layout(location = 10) flat in uint v_mat_id;

layout(location = 0) out mediump vec4 out_color;

precision mediump float;

const uint kOpaque = 0u, kCoverage = 1u, kAlpha = 2u, kAdditive = 3u;
const uint kFlagTextured = 1u, kFlagSky = 2u, kFlagVertexBlend = 4u, kFlagSplat = 8u, kFlagVertexFade = 16u,
           kFlagBillboard = 32u, kFlagAlphaTest = 64u, kFlagLodNear = 128u, kFlagLodFar = 256u, kFlagLodOne = 512u,
           kFlagUnlitVertexColor = 1024u, kFlagLightMap = 2048u, kFlagNormalMap = 4096u, kFlagAoMap = 8192u,
           kFlagLayerC = 16384u, kFlagWater = 32768u, kFlagVertexLit = 65536u, kFlagAnimFlag = 131072u,
           kFlagGrass = 262144u, kFlagSpecMap = 524288u,
           kFlagRoad = 1048576u, kFlagAuxSplat = 2097152u, kFlagDriver = 4194304u,
           kFlagEmissiveMap = 8388608u;

// The screen-door threshold of this pixel (interleaved gradient noise): one
// pattern shared by every draw, so fades that split a pixel between two
// draws by it leave neither a gap nor a double (ours).
highp float dither_threshold() {
  highp vec2 k = vec2(0.06711056, 0.00583715);
  return fract(52.9829189 * fract(dot(gl_FragCoord.xy, k)));
}

// The sky gradient (ours, linear): pale haze at the horizon to blue above.
const vec3 kSkyHorizon = vec3(0.42, 0.56, 0.72);
const vec3 kSkyZenith = vec3(0.05, 0.16, 0.50);

const float kFogNear = 200.0, kFogFar = 4000.0, kFogMax = 0.9;

// The frame's lighting constants (daytime free-roam dump).
const vec3 kSunColour = vec3(0.9695, 0.8358, 0.584);
const vec3 kSkyColour = vec3(0.1687, 0.2229, 0.2746);
const vec3 kGroundColour = vec3(0.1788, 0.1729, 0.1024);

// The sky (ours, until a sky spec): the gradient, a warm glow and a disc
// around the sun, and two layers of value-noise clouds on a plane above
// the eye, thinning towards the horizon.
float sky_hash(vec2 p) {  // no sin: stable at large coordinates
  vec3 q = fract(vec3(p.xyx) * 0.1031);
  q += dot(q, q.yzx + 33.33);
  return fract((q.x + q.y) * q.z);
}
float sky_noise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(sky_hash(i), sky_hash(i + vec2(1, 0)), f.x), mix(sky_hash(i + vec2(0, 1)), sky_hash(i + vec2(1, 1)), f.x),
             f.y);
}
float sky_fbm(vec2 p) {
  float v = 0.0, a = 0.5;
  for (int i = 0; i < 5; ++i) {
    v += a * sky_noise(p);
    p = p * 2.03 + vec2(17.1, 9.2);
    a *= 0.5;
  }
  return v;
}
vec3 sky_colour(vec3 dir, vec3 up, vec3 sun) {
  float h = dot(dir, up);
  float hc = clamp(h, 0.0, 1.0);
  float toward = max(dot(dir, sun), 0.0);
  if (frame.sun_color.w >= 0.0) {
    // Dynamic Time-of-Day sky reflection & fallback (SPEC-SKY-AND-TOD §§3-4):
    // scales horizon, zenith, sun scatter, and clouds by actual TOD luminance and sun elevation
    // so midnight lakes and cockpit rearview mirrors reflect dark starlit night sky instead of noon cyan.
    float sun_elev = dot(sun, up);
    float day_vis = smoothstep(-0.08, 0.16, sun_elev);
    float night_amt = clamp(frame.sky_color.w, 0.0, 1.0);
    vec3 tod_horizon = mix(frame.fog_color.rgb * 1.45, frame.sky_color.rgb * 0.72, night_amt * 0.55) +
                       vec3(0.016, 0.022, 0.036) * night_amt;
    vec3 tod_zenith = frame.sky_color.rgb * mix(1.25, 0.45, night_amt) + vec3(0.012, 0.018, 0.032) * night_amt;
    vec3 sky = mix(tod_horizon, tod_zenith, pow(hc, 0.55));
    // Warm horizon in-scattering only while sun is near or above horizon.
    sky = mix(sky, frame.fog_scatter.rgb, pow(toward, 6.0) * (1.0 - hc) * 0.55 * day_vis);
    sky += frame.sun_color.rgb * (pow(toward, 64.0) * 0.55 + pow(toward, 900.0) * 5.0) * day_vis;
    if (h > 0.02) {
      vec3 side = normalize(abs(up.y) < 0.9 ? cross(up, vec3(0, 1, 0)) : cross(up, vec3(1, 0, 0)));
      vec3 fwd = cross(side, up);
      vec2 uv = vec2(dot(dir, side), dot(dir, fwd)) / (h + 0.08);
      uv = clamp(uv, vec2(-40.0), vec2(40.0));
      float c = sky_fbm(uv * 1.6);
      float cover = smoothstep(0.48, 0.78, c) * smoothstep(0.02, 0.22, h);
      vec3 cloud_lit = frame.sky_color.rgb * mix(1.4, 0.55, night_amt) +
                       frame.sun_color.rgb * (0.65 * max(sun_elev, 0.0) * day_vis) +
                       vec3(0.028, 0.036, 0.052) * night_amt;
      vec3 cloud = mix(cloud_lit * 0.65, cloud_lit * 1.15, smoothstep(0.5, 0.9, c));
      cloud += frame.sun_color.rgb * pow(toward, 8.0) * 0.30 * day_vis;
      sky = mix(sky, cloud, cover * mix(0.82, 0.52, night_amt));
    }
    return max(sky, vec3(0.0)) * (h < 0.0 ? 0.65 : 1.0);
  }
  vec3 sky = mix(kSkyHorizon, kSkyZenith, pow(hc, 0.55));
  // Haze warms towards the sun, low down.
  sky = mix(sky, vec3(0.80, 0.70, 0.55), pow(toward, 6.0) * (1.0 - hc) * 0.55);
  sky += kSunColour * (pow(toward, 64.0) * 0.6 + pow(toward, 900.0) * 6.0);
  if (h > 0.02) {  // none lower: the clouds thin out to nothing there
    // A plane 1 unit above: its point along dir, in the up frame.
    vec3 side = normalize(abs(up.y) < 0.9 ? cross(up, vec3(0, 1, 0)) : cross(up, vec3(1, 0, 0)));
    vec3 fwd = cross(side, up);
    vec2 uv = vec2(dot(dir, side), dot(dir, fwd)) / (h + 0.08);
    uv = clamp(uv, vec2(-40.0), vec2(40.0));
    float c = sky_fbm(uv * 1.6);
    float cover = smoothstep(0.48, 0.78, c) * smoothstep(0.02, 0.22, h);
    vec3 cloud = mix(vec3(0.62, 0.65, 0.70), vec3(1.05, 1.0, 0.94), smoothstep(0.5, 0.9, c));
    cloud += kSunColour * pow(toward, 8.0) * 0.35;
    sky = mix(sky, cloud, cover * 0.85);
  }
  return sky * (h < 0.0 ? 0.85 : 1.0);
}

// The drive renders linear HDR for its post chain (post.frag), clipped at
// 4.0 as the game's resolve is; the showroom encodes sRGB here.
layout(constant_id = 0) const bool kLinearOut = false;
layout(constant_id = 2) const bool kMobileFast = false;
layout(constant_id = 3) const bool kEnablePcss = true;
layout(constant_id = 4) const bool kEnableHexTiling = true;
layout(constant_id = 6) const bool kEnvProbe = false;
layout(constant_id = 7) const int kWorldPassMode = 3;  // 0=opaque, 1=dither_opaque, 2=coverage, 3=all/water, 4=billboard, 5=alpha_no_water
layout(constant_id = 12) const bool kWorldDayOnly = false;
layout(constant_id = 8) const bool kThreeCascades = true;
layout(constant_id = 9) const bool kEnableSsr = true;

// Geometric Specular Anti-Aliasing (Kaplanyan/Hill normal-variance roughness clamping):
// converts Blinn-Phong exponent p to equivalent GGX roughness^2, adds screen-space normal
// variance, and converts back so curved edges/guardrails/asphalt never sparkle with 1px fireflies.
highp float spec_aa_power(highp float p, highp float normal_var) {
  highp float r2 = 2.0 / max(p + 2.0, 2.001);
  highp float r2_aa = clamp(r2 + normal_var, 1e-4, 0.99);
  return max(2.0 / r2_aa - 2.0, 2.0);
}

// Distance haze (WORLD-MATERIALS, Lighting: FogConsts2 (200, 4000, 0.9) is
// start, end and the most fog; the ramp between and the colour are ours):
// an exponential rise from the start to most of the maximum at the end, towards the sky's own haze in
// that direction, so far scenery dissolves into the horizon, tinted warm
// towards the sun.
// The post chain's warm grade (showroom_main's kPostBalance, ours) is fitted
// to the lit ground and would tint the sky and haze pink: they are written
// pre-divided by it, so they reach the screen as designed (the drive only).
const vec3 kPostGrade = vec3(1.10, 0.88, 0.88);
vec3 sky_grade(vec3 c) { return kLinearOut ? c / kPostGrade : c; }

vec3 haze_colour(vec3 dir, vec3 up, vec3 sun) {
  float hc = clamp(dot(dir, up), 0.0, 1.0);
  vec3 c = mix(kSkyHorizon, kSkyZenith, pow(hc, 0.55));
  float toward = max(dot(dir, sun), 0.0);
  return sky_grade(mix(c, vec3(0.80, 0.70, 0.55), pow(toward, 6.0) * (1.0 - hc) * 0.55));
}
mediump float haze_transmittance(highp vec3 position, mediump vec3 up) {
  highp vec3 to = position - frame.eye.xyz;
  highp float d = length(to);
  if (frame.sun_color.w >= 0.0) {
    highp float fog_start = frame.fog_color.w;
    highp float fog_dens = max(frame.fog_params.x, 0.0);
    mediump float t_dist = exp2(-max(d - fog_start, 0.0) * fog_dens);
    mediump float fog_dist = 1.0 - t_dist;
    highp float world_y = dot(to, vec3(up)) + frame.car_light_bot.w;
    highp float h_span = max(frame.fog_params.z - frame.fog_params.y, 1.0);
    mediump float h_u = clamp((world_y - frame.fog_params.y) / h_span, 0.0, 1.0);
    mediump float h_smooth = h_u * h_u * (3.0 - 2.0 * h_u);
    mediump float fog_amt = clamp(fog_dist * (1.0 - h_smooth * frame.fog_params.w), 0.0, 1.0);
    return 1.0 - fog_amt;
  }
  mediump float f = kFogMax * (1.0 - exp(-max(d - kFogNear, 0.0) / ((kFogFar - kFogNear) * 0.47)));
  return 1.0 - f;
}
mediump vec3 apply_haze_dir(mediump vec3 colour, highp float d, mediump vec3 view_dir, mediump vec3 up, mediump vec3 sun) {
  if (frame.sun_color.w >= 0.0) {
    highp float fog_start = frame.fog_color.w;
    highp float fog_dens = max(frame.fog_params.x, 0.0);
    mediump float t_dist = exp2(-max(d - fog_start, 0.0) * fog_dens);
    mediump float fog_dist = 1.0 - t_dist;
    highp float world_y = d * dot(view_dir, up) + frame.car_light_bot.w;
    highp float h_span = max(frame.fog_params.z - frame.fog_params.y, 1.0);
    mediump float h_u = clamp((world_y - frame.fog_params.y) / h_span, 0.0, 1.0);
    mediump float h_smooth = h_u * h_u * (3.0 - 2.0 * h_u);
    mediump float fog_amt = clamp(fog_dist * (1.0 - h_smooth * frame.fog_params.w), 0.0, 1.0);
    // Single XML-aligned sun-scatter distance ramp (frame.fog_scatter.rgb carries un-attenuated scatter color).
    mediump float sc_dist = clamp(d / 10000.0, 0.0, 1.0);
    mediump vec3 fog_col = frame.fog_color.rgb;
    if (!kMobileFast || (fog_amt > 0.02 && sc_dist > 0.02)) {
      mediump float sun_d = clamp(dot(view_dir, sun), 0.0, 1.0);
      if (!kMobileFast || sun_d > 0.05) {
        mediump float sc_ang = pow(sun_d, max(frame.fog_scatter.w, 1.0));
        fog_col = mix(fog_col, frame.fog_scatter.rgb, sc_dist * sc_ang);
      }
    }
    return colour * (1.0 - fog_amt) + fog_amt * fog_col;
  }
  mediump float f = kFogMax * (1.0 - exp(-max(d - kFogNear, 0.0) / ((kFogFar - kFogNear) * 0.47)));
  return mix(colour, haze_colour(view_dir, up, sun), f);
}
mediump vec3 apply_haze(mediump vec3 colour, highp vec3 position, mediump vec3 up, mediump vec3 sun) {
  highp vec3 to = position - frame.eye.xyz;
  highp float d = length(to);
  mediump vec3 view_dir = vec3(to / max(d, 1e-3));
  return apply_haze_dir(colour, d, view_dir, up, sun);
}

vec3 encode_srgb(vec3 c) {
  c = max(c, vec3(0.0));
  return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

vec3 sanitize_hdr(vec3 c, float hi) {
  c = mix(vec3(0.0), c, greaterThanEqual(c, vec3(0.0)));
  return mix(vec3(0.0), min(c, vec3(hi)), lessThan(c, vec3(32768.0)));
}
highp vec3 safe_half_vec(highp vec3 a, highp vec3 b) {
  highp vec3 s = a + b;
  highp float l2 = dot(s, s);
  return l2 > 1e-5 ? s * inversesqrt(l2) : vec3(0.0);
}
highp float safe_spec_pow(highp float x, highp float e) {
  highp float xc = clamp(x, 0.0, 1.0);
  return xc > 1e-4 ? pow(xc, e) : 0.0;
}
highp float safe_spec_pow_hp(highp float x, highp float e) {
  highp float xc = clamp(x, 0.0, 1.0);
  return xc > 1e-4 ? pow(xc, e) : 0.0;
}

vec3 out_rgb(vec3 c) { return kLinearOut ? sanitize_hdr(c, 64.0) : encode_srgb(sanitize_hdr(c, 64.0)); }

// 2/3-layer 2D array stabilized CSM + Contact-Hardening PCSS (Near ~24m, Mid ~90m, Far ~320m)
// with fast hardware bilinear / 4-tap PCF on retail & mobile presets.
float sample_cascade_pcf(highp vec4 s, highp float layer, bool is_far) {
  highp vec2 uv = s.xy * 0.5 + 0.5;
  if ((!is_far || !kMobileFast) && frame.shadow.w > 1.5) {
    highp float pcf_r = kMobileFast ? 0.95 : (is_far ? 1.25 : 1.65);
    highp float t = frame.shadow.y * pcf_r;
    highp vec2 uv0 = clamp(uv + vec2(-t, -0.5 * t), vec2(0.0005), vec2(0.9995));
    highp vec2 uv1 = clamp(uv + vec2(0.5 * t, -t), vec2(0.0005), vec2(0.9995));
    highp vec2 uv2 = clamp(uv + vec2(t, 0.5 * t), vec2(0.0005), vec2(0.9995));
    highp vec2 uv3 = clamp(uv + vec2(-0.5 * t, t), vec2(0.0005), vec2(0.9995));
    float acc = texture(shadow_map, vec4(uv0, layer, s.z));
    acc += texture(shadow_map, vec4(uv1, layer, s.z));
    acc += texture(shadow_map, vec4(uv2, layer, s.z));
    acc += texture(shadow_map, vec4(uv3, layer, s.z));
    return acc * 0.25;
  }
  highp vec2 uvc = clamp(uv, vec2(0.0005), vec2(0.9995));
  return texture(shadow_map, vec4(uvc, layer, s.z));
}

float sample_cascade_pcss(highp vec4 s, highp float layer, float pcss_mode, float cascade_scale, bool is_far) {
  if (!kEnablePcss || kMobileFast || pcss_mode < 0.5) return sample_cascade_pcf(s, layer, is_far);
  highp vec2 uv = s.xy * 0.5 + 0.5;
  highp float texel = frame.shadow.y;

  // Use smooth fixed Vogel rotation when temporal jitter is disabled (non-temporal upscalers)
  // so PCSS shadows never leave a static per-pixel IGN dirty grain overlay.
  float ang = (frame.phase_b_params.z > 0.0001)
                  ? (6.2831853 * fract(dither_threshold() + frame.phase_b_params.z * 0.61803399))
                  : 0.78539816;

  // 1. Blocker search on raw shadow depth (center + 8 rotated Vogel taps).
  highp float search_r = (pcss_mode > 1.5 ? 6.5 : 5.0) * cascade_scale;
  highp float search_uv = texel * search_r;
  highp float blocker_sum = 0.0;
  int blockers = 0;
  highp vec2 uvc = clamp(uv, vec2(0.0005), vec2(0.9995));
  highp float d_center = texture(shadow_depth_raw, vec3(uvc, layer)).r;
  if (d_center < s.z - 0.00020) {
    blocker_sum += d_center;
    ++blockers;
  }
  for (int i = 0; i < 8; ++i) {
    highp float r = sqrt((float(i) + 0.5) * 0.125);
    highp float th = float(i) * 2.39996323 + ang;
    highp vec2 o = vec2(cos(th), sin(th)) * (r * search_uv);
    highp vec2 suv = clamp(uv + o, vec2(0.0005), vec2(0.9995));
    highp float d = texture(shadow_depth_raw, vec3(suv, layer)).r;
    if (d < s.z - 0.00025) {
      blocker_sum += d;
      ++blockers;
    }
  }
  if (blockers == 0) {
    return texture(shadow_map, vec4(uvc, layer, s.z));
  }

  // 2. Contact-hardening penumbra radius (derive 2*kDepth dynamically from matching cascade row 2).
  highp float avg_blocker = blocker_sum / float(blockers);
  highp mat4 sm_mat = (layer < 0.5) ? frame.shadow_matrix : frame.shadow_matrix_mid;
  highp float inv_depth_span = length(vec3(sm_mat[0].z, sm_mat[1].z, sm_mat[2].z));
  highp float depth_span_m = inv_depth_span > 1e-6 ? (1.0 / inv_depth_span) : 720.0;
  highp float blocker_dist_m = max(s.z - avg_blocker, 0.0) * depth_span_m;
  highp float max_r = pcss_mode > 1.5 ? 8.5 : 6.0;
  highp float penumbra = clamp(blocker_dist_m * 0.62 * cascade_scale, 0.85, max_r);
  highp float filter_uv = texel * penumbra;

  // 3. Variable-radius IGN-rotated Vogel PCF (12-tap High / 16-tap Ultra).
  int taps = pcss_mode > 1.5 ? 16 : 12;
  float inv_taps = 1.0 / float(taps);
  float lit = 0.0;
  for (int i = 0; i < taps; ++i) {
    highp float r = sqrt((float(i) + 0.5) * inv_taps);
    highp float th = float(i) * 2.39996323 + ang;
    highp vec2 o = vec2(cos(th), sin(th)) * (r * filter_uv);
    highp vec2 suv = clamp(uv + o, vec2(0.0005), vec2(0.9995));
    lit += texture(shadow_map, vec4(suv, layer, s.z));
  }
  return lit * inv_taps;
}

// Select primary cascade plus optional smooth secondary cascade blend across
// transition bands (no screen-space IGN dithering, while keeping a single
// sample_cascade_pcss() call site for low register pressure).
bool select_sun_cascade(highp vec3 p, vec3 n, out highp vec4 out_sc, out highp float out_layer,
                        out float out_c_scale, out float out_fade, out bool out_use_pcss,
                        out highp vec4 out_sc2, out highp float out_layer2, out float out_blend) {
  out_sc = vec4(0.0);
  out_layer = 0.0;
  out_c_scale = 1.0;
  out_fade = 0.0;
  out_use_pcss = true;
  out_sc2 = vec4(0.0);
  out_layer2 = 0.0;
  out_blend = 0.0;
  if (frame.shadow.x < 0.5) return false;

  bool three_c = kThreeCascades && (frame.shadow_mid_bias.y > 0.5);
  highp vec3 nh = vec3(n);

  highp float ndl_sh = clamp(dot(n, draw.sun.xyz), 0.0, 1.0);
  highp float near_nb = frame.shadow_bias.x * (1.0 + 1.4 * (1.0 - ndl_sh));
  highp vec3 near_p = p + nh * near_nb + vec3(draw.sun.xyz) * (frame.shadow_bias.x * 0.45 * (1.0 - ndl_sh));
  highp vec4 sn = frame.shadow_matrix * vec4(near_p, 1.0);
  highp float edge_n = max(abs(sn.x), abs(sn.y));
  bool near_ok = edge_n < 1.0 && sn.z > 0.0 && sn.z < 1.0;

  highp float mid_nb = frame.shadow_mid_bias.x * (1.0 + 1.1 * (1.0 - ndl_sh));
  highp float far_nb = frame.shadow_far_bias.x * (1.0 + 1.1 * (1.0 - ndl_sh));
  if (three_c) {
    if (near_ok) {
      out_sc = sn;
      if (edge_n >= 0.80) {
        highp vec4 sm = frame.shadow_matrix_mid * vec4(p + nh * mid_nb, 1.0);
        highp float edge_m = max(abs(sm.x), abs(sm.y));
        if (edge_m < 1.0 && sm.z > 0.0 && sm.z < 1.0) {
          out_sc2 = sm;
          out_layer2 = 1.0;
          out_blend = smoothstep(0.80, 0.98, edge_n);
        }
      }
      return true;
    }
    highp vec4 sm = frame.shadow_matrix_mid * vec4(p + nh * mid_nb, 1.0);
    highp float edge_m = max(abs(sm.x), abs(sm.y));
    bool mid_ok = edge_m < 1.0 && sm.z > 0.0 && sm.z < 1.0;
    if (mid_ok) {
      out_sc = sm;
      out_layer = 1.0;
      out_c_scale = 0.35;
      if (edge_m >= 0.80) {
        highp vec4 sf = frame.shadow_matrix_far * vec4(p + nh * far_nb, 1.0);
        highp float edge_f = max(abs(sf.x), abs(sf.y));
        if (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) {
          out_sc2 = sf;
          out_layer2 = 2.0;
          out_blend = smoothstep(0.80, 0.98, edge_m);
        }
      }
      return true;
    }
    highp vec4 sf = frame.shadow_matrix_far * vec4(p + nh * far_nb, 1.0);
    highp float edge_f = max(abs(sf.x), abs(sf.y));
    if (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) {
      out_sc = sf;
      out_layer = 2.0;
      float z_fade = max(1.0 - smoothstep(0.0, 0.04, sf.z), smoothstep(0.96, 1.0, sf.z));
      out_fade = max(smoothstep(0.88, 1.0, edge_f), z_fade);
      out_use_pcss = false;
      return true;
    }
    return false;
  }

  if (frame.shadow_far_bias.y > 0.5) {
    if (near_ok) {
      out_sc = sn;
      if (edge_n >= 0.78) {
        highp vec4 sf = frame.shadow_matrix_far * vec4(p + nh * frame.shadow_far_bias.x, 1.0);
        highp float edge_f = max(abs(sf.x), abs(sf.y));
        if (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) {
          out_sc2 = sf;
          out_layer2 = 1.0;
          out_blend = smoothstep(0.78, 0.98, edge_n);
        }
      }
      return true;
    }
    highp vec4 sf = frame.shadow_matrix_far * vec4(p + nh * frame.shadow_far_bias.x, 1.0);
    highp float edge_f = max(abs(sf.x), abs(sf.y));
    if (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) {
      out_sc = sf;
      out_layer = 1.0;
      out_fade = smoothstep(0.88, 1.0, edge_f);
      out_use_pcss = false;
      return true;
    }
    return false;
  }

  if (!near_ok) return false;
  out_sc = sn;
  out_fade = smoothstep(0.8, 1.0, edge_n);
  return true;
}

float sun_shadow_fast_1tap(highp vec3 p, mediump vec3 n) {
  if (frame.shadow.x < 0.5) return 1.0;
  highp vec3 nh = vec3(n);
  highp vec4 sn = frame.shadow_matrix * vec4(p + nh * frame.shadow_bias.x, 1.0);
  highp float edge_n = max(abs(sn.x), abs(sn.y));
  if (edge_n < 1.0 && sn.z > 0.0 && sn.z < 1.0) {
    highp vec2 uvc = clamp(sn.xy * 0.5 + 0.5, vec2(0.0005), vec2(0.9995));
    float lit = texture(shadow_map, vec4(uvc, 0.0, sn.z));
    if (frame.shadow_far_bias.y <= 0.5) {
      lit = mix(lit, 1.0, smoothstep(0.8, 1.0, edge_n));
    }
    return lit;
  }
  if (frame.shadow_far_bias.y > 0.5) {
    highp vec4 sf = frame.shadow_matrix_far * vec4(p + nh * frame.shadow_far_bias.x, 1.0);
    highp float edge_f = max(abs(sf.x), abs(sf.y));
    if (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) {
      highp vec2 uvc = clamp(sf.xy * 0.5 + 0.5, vec2(0.0005), vec2(0.9995));
      float lit = texture(shadow_map, vec4(uvc, 1.0, sf.z));
      return mix(lit, 1.0, smoothstep(0.88, 1.0, edge_f));
    }
  }
  return 1.0;
}

float sun_shadow(highp vec3 p, vec3 n, bool allow_pcss, bool fast_1tap) {
  if (kMobileFast && !kThreeCascades && (fast_1tap || frame.shadow.w <= 1.5)) return sun_shadow_fast_1tap(p, n);
  highp vec4 sc, sc2;
  highp float layer, layer2;
  float c_scale, fade_out, blend;
  bool use_pcss;
  if (!select_sun_cascade(p, n, sc, layer, c_scale, fade_out, use_pcss, sc2, layer2, blend)) return 1.0;
  float pcss_mode = (allow_pcss && use_pcss) ? frame.shadow_mid_bias.z : 0.0;
  float lit = sample_cascade_pcss(sc, layer, pcss_mode, c_scale, fast_1tap || !use_pcss);
  if (blend > 0.001) {
    lit = mix(lit, sample_cascade_pcf(sc2, layer2, true), blend);
  }
  return clamp(mix(lit, 1.0, fade_out), 0.0, 1.0);
}

#ifndef OPAQUE_NO_DISCARD
float sun_shadow_pcf(highp vec3 p, vec3 n) {
  highp vec4 sc, sc2;
  highp float layer, layer2;
  float c_scale, fade_out, blend;
  bool use_pcss;
  if (!select_sun_cascade(p, n, sc, layer, c_scale, fade_out, use_pcss, sc2, layer2, blend)) return 1.0;
  float lit = sample_cascade_pcf(sc, layer, !use_pcss);
  if (blend > 0.001) {
    lit = mix(lit, sample_cascade_pcf(sc2, layer2, true), blend);
  }
  return clamp(mix(lit, 1.0, fade_out), 0.0, 1.0);
}
#endif

// Cotangent-frame tangent-space normal perturbation from DXN/BC5 normal map slope dxy in [-1, 1],
// using precomputed uniform-quad position and UV derivatives (valid even after alpha/LOD discards).
vec3 perturb_normal_dxy_dp_duv(vec3 n, highp vec3 dp1, highp vec3 dp2, highp vec2 duv1, highp vec2 duv2, vec2 dxy) {
  // Reject degenerate/sliver UV frames along road edges or texture seams so cotangent perturbation
  // never tilts the shading normal into a single-pixel specular firefly.
  highp float uv_det = abs(duv1.x * duv2.y - duv1.y * duv2.x);
  if (uv_det < 1e-10) return n;
  highp vec2 dxy_h = vec2(dxy);
  highp float dxy_l2 = dot(dxy_h, dxy_h);
  if (dxy_l2 > 0.85) dxy_h *= inversesqrt(dxy_l2) * 0.922;
  highp float nz = sqrt(max(1.0 - dot(dxy_h, dxy_h), 0.15));
  highp vec3 nh = vec3(n);
  highp vec3 dp2perp = cross(dp2, nh);
  highp vec3 dp1perp = cross(nh, dp1);
  highp vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
  highp vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
  highp float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-8);
  if (invmax > 1e3) return n;
  highp float sx = dxy_h.x * invmax;
  highp float sy = dxy_h.y * invmax;
  highp vec3 r = T * sx + B * sy + nh * nz;
  highp float rl2 = dot(r, r);
  return (rl2 > 1e-6 && rl2 < 1e12) ? vec3(r * inversesqrt(rl2)) : n;
}

vec3 perturb_normal_dxy_dp(vec3 n, highp vec3 dp1, highp vec3 dp2, highp vec2 uv, vec2 dxy) {
  return perturb_normal_dxy_dp_duv(n, dp1, dp2, dFdx(uv), dFdy(uv), dxy);
}

vec3 perturb_normal_dxy(vec3 n, highp vec3 pos, highp vec2 uv, vec2 dxy) {
  return perturb_normal_dxy_dp(n, dFdx(pos), dFdy(pos), uv, dxy);
}

vec3 perturb_normal(vec3 n, highp vec3 pos, highp vec2 uv, vec2 nm_xy) {
  return perturb_normal_dxy(n, pos, uv, nm_xy * 2.0 - 1.0);
}

vec3 render_to_game_dir(vec3 d) {
  return normalize(vec3(dot(d, frame.env_basis_x.xyz), dot(d, frame.env_basis_y.xyz), dot(d, frame.env_basis_z.xyz)));
}

// Mikkelsen (JCGT 2022) Practical Real-Time Hex-Tiling with analytical derivative rotation
// (preserves 16x anisotropic filtering at grazing angles while breaking up macro terrain repetition).
vec2 hex_hash22(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.xx + p3.yz) * p3.zy);
}

vec2 hex_rot_v(vec2 cs, vec2 v) {
  return vec2(cs.x * v.x + cs.y * v.y, -cs.y * v.x + cs.x * v.y);
}

vec2 hex_rot_t(vec2 cs, vec2 v) {
  return vec2(cs.x * v.x - cs.y * v.y, cs.y * v.x + cs.x * v.y);
}

// Compact 12-float HexTileSample (down from 33 floats) to minimize live registers on TBDR/AGX.
struct HexTileSample {
  highp vec2 uv1, uv2, uv3;
  vec2 cs1, cs2, cs3;
};

HexTileSample hex_tile_setup(highp vec2 uv, out vec3 base_w) {
  // Skew UV onto simplex/hexagonal lattice (side length ~1.0 in UV tile space).
  const highp float kScale = 0.65;
  highp vec2 st = uv * kScale;
  highp mat2 to_grid = mat2(1.0, 0.0, -0.57735027, 1.15470054);
  highp vec2 g = to_grid * st;
  highp vec2 gi = floor(g);
  highp vec2 gf = fract(g);

  highp vec2 v1, v2, v3;
  float w1, w2, w3;
  if (gf.x > gf.y) {
    v1 = gi;
    v2 = gi + vec2(1.0, 0.0);
    v3 = gi + vec2(1.0, 1.0);
    w1 = float(1.0 - gf.x);
    w2 = float(gf.x - gf.y);
    w3 = float(gf.y);
  } else {
    v1 = gi;
    v2 = gi + vec2(0.0, 1.0);
    v3 = gi + vec2(1.0, 1.0);
    w1 = float(1.0 - gf.y);
    w2 = float(gf.y - gf.x);
    w3 = float(gf.x);
  }

  highp vec2 h1 = hex_hash22(v1);
  highp vec2 h2 = hex_hash22(v2);
  highp vec2 h3 = hex_hash22(v3);

  highp float a1 = h1.x * 6.2831853;
  highp float a2 = h2.x * 6.2831853;
  highp float a3 = h3.x * 6.2831853;

  HexTileSample s;
  s.cs1 = vec2(cos(a1), sin(a1));
  s.cs2 = vec2(cos(a2), sin(a2));
  s.cs3 = vec2(cos(a3), sin(a3));
  s.uv1 = hex_rot_v(s.cs1, uv) + h1;
  s.uv2 = hex_rot_v(s.cs2, uv) + h2;
  s.uv3 = hex_rot_v(s.cs3, uv) + h3;
  base_w = pow(max(vec3(w1, w2, w3), vec3(0.0)), vec3(5.0));
  return s;
}

vec3 hex_tile_weights(vec4 c1, vec4 c2, vec4 c3, vec3 base_w) {
  // Contrast-preserving soft-max weights prevent muddy grey blending across hex borders.
  vec3 lum = vec3(dot(c1.rgb, vec3(0.299, 0.587, 0.114)),
                  dot(c2.rgb, vec3(0.299, 0.587, 0.114)),
                  dot(c3.rgb, vec3(0.299, 0.587, 0.114)));
  vec3 w = base_w * exp2(lum * 0.5);
  return w / max(w.x + w.y + w.z, 1e-5);
}

#define SAMPLE_HEX_TILE_STATE_GRAD(TEX, UV, DDX, DDY, HS, W_OUT, DST)                                       \
  do {                                                                                                      \
    vec3 _bw;                                                                                               \
    HS = hex_tile_setup(UV, _bw);                                                                           \
    vec4 _c1 = textureGrad(TEX, HS.uv1, hex_rot_v(HS.cs1, DDX), hex_rot_v(HS.cs1, DDY));                    \
    vec4 _c2 = textureGrad(TEX, HS.uv2, hex_rot_v(HS.cs2, DDX), hex_rot_v(HS.cs2, DDY));                    \
    vec4 _c3 = textureGrad(TEX, HS.uv3, hex_rot_v(HS.cs3, DDX), hex_rot_v(HS.cs3, DDY));                    \
    W_OUT = hex_tile_weights(_c1, _c2, _c3, _bw);                                                           \
    DST = _c1 * W_OUT.x + _c2 * W_OUT.y + _c3 * W_OUT.z;                                                    \
  } while (false)

#define SAMPLE_HEX_TILE_GRAD(TEX, UV, DDX, DDY, DST)                                                        \
  do {                                                                                                      \
    HexTileSample _hs;                                                                                      \
    vec3 _hw;                                                                                               \
    SAMPLE_HEX_TILE_STATE_GRAD(TEX, UV, DDX, DDY, _hs, _hw, DST);                                           \
  } while (false)

#define SAMPLE_HEX_TILE_NORMAL_DXY(TEX, HS, DDX, DDY, W, DXY_OUT)                                           \
  do {                                                                                                      \
    vec2 _n1 = hex_rot_t(HS.cs1, textureGrad(TEX, HS.uv1, hex_rot_v(HS.cs1, DDX), hex_rot_v(HS.cs1, DDY)).xy * 2.0 - 1.0); \
    vec2 _n2 = hex_rot_t(HS.cs2, textureGrad(TEX, HS.uv2, hex_rot_v(HS.cs2, DDX), hex_rot_v(HS.cs2, DDY)).xy * 2.0 - 1.0); \
    vec2 _n3 = hex_rot_t(HS.cs3, textureGrad(TEX, HS.uv3, hex_rot_v(HS.cs3, DDX), hex_rot_v(HS.cs3, DDY)).xy * 2.0 - 1.0); \
    DXY_OUT = _n1 * W.x + _n2 * W.y + _n3 * W.z;                                                            \
  } while (false)

#define SAMPLE_HEX_TILE_WEIGHTED(TEX, HS, DDX, DDY, W, DST)                                                 \
  do {                                                                                                      \
    vec4 _s1 = textureGrad(TEX, HS.uv1, hex_rot_v(HS.cs1, DDX), hex_rot_v(HS.cs1, DDY));                    \
    vec4 _s2 = textureGrad(TEX, HS.uv2, hex_rot_v(HS.cs2, DDX), hex_rot_v(HS.cs2, DDY));                    \
    vec4 _s3 = textureGrad(TEX, HS.uv3, hex_rot_v(HS.cs3, DDX), hex_rot_v(HS.cs3, DDY));                    \
    DST = _s1 * W.x + _s2 * W.y + _s3 * W.z;                                                                \
  } while (false)

// Per-component Photoshop Overlay blend used by LAKE_ANIM_NORM_OPAC_REFL_3 dual normal maps (branches on b < 0.5).
vec2 water_overlay(vec2 base_v, vec2 blend_v) {
  return mix(2.0 * base_v * blend_v, vec2(1.0) - 2.0 * (vec2(1.0) - base_v) * (vec2(1.0) - blend_v),
             step(vec2(0.5), blend_v));
}

void main() {
#ifdef GPU_DRIVEN
  draw.model = push.model;
  draw.sun = push.sun;
  draw.up = push.up;
  draw.tint = items[v_draw].tint;
  draw.params = items[v_draw].params;
  g_tex0 = items[v_draw].tex0;
  g_tex1 = items[v_draw].tex1;
  // Draws new to this scenery fade in by the swap's progress; the rest are as they were (2: none).
  draw.sun.w = (g_tex1.w & 1u) != 0u ? push.swap_pad.x : 2.0;
#endif
  uint blend = uint(draw.params.x + 0.5) & 3u;
  // Round-to-nearest without +0.5 so odd flag masks >= 2^23 (kFlagEmissiveMap | kFlagTextured)
  // decode bit-for-bit identically without flipping bit 0 into kFlagSky (bit 1).
  uint flags = uint(round(draw.params.y));
  WorldMaterialGpu wmat = world_materials[v_mat_id < 4096u ? v_mat_id : 0u];
  uint wmf = wmat.meta.x;
  // Compute uniform 2x2 quad derivatives BEFORE any per-pixel discard or divergent branch
  // so cotangent frames, flat normals, and textureGrad mips stay clean across discarded edges.
  // Under OPAQUE_NO_DISCARD && kMobileFast, there is no discard so normal-map derivatives are
  // deferred directly into the normal_map branch (frees 10 highp GPRs across world_opaque_day_).
#ifdef OPAQUE_NO_DISCARD
  // Under OPAQUE_NO_DISCARD there is no discard anywhere; when hex-tiling is off, defer
  // position/UV quad derivatives directly into the normal-map / flat-normal branches so
  // distant mountains and non-normal-mapped 4K pixels free ~10 FP32 GPRs.
  bool need_quad_uv_deriv = !kMobileFast && kEnableHexTiling && (kWorldPassMode != 4);
  bool need_quad_pos_deriv = !kMobileFast && kEnableHexTiling && (kWorldPassMode != 4);
#else
  bool need_quad_uv_deriv =
      (kWorldPassMode != 4) && !(kMobileFast && kWorldPassMode == 2) &&
      (!kMobileFast || ((flags & (kFlagNormalMap | kFlagSpecMap | kFlagWater)) != 0u));
  bool need_quad_pos_deriv =
      (kWorldPassMode != 4) && !(kMobileFast && kWorldPassMode == 2) &&
      (!kMobileFast || ((flags & kFlagNormalMap) != 0u));
#endif
  highp vec3 dp1_quad = need_quad_pos_deriv ? dFdx(v_position) : vec3(0.0);
  highp vec3 dp2_quad = need_quad_pos_deriv ? dFdy(v_position) : vec3(0.0);
  highp vec2 uv0_dx_quad = need_quad_uv_deriv ? dFdx(v_uv0) : vec2(0.0);
  highp vec2 uv0_dy_quad = need_quad_uv_deriv ? dFdy(v_uv0) : vec2(0.0);
  // Geometric Specular AA normal variance in uniform control flow BEFORE any discard/branch.
  bool has_v_normal = dot(v_normal, v_normal) > 1e-8;
  bool need_geom_spec_aa = !kEnvProbe && (kWorldPassMode != 2) && (kWorldPassMode != 4) &&
                           ((flags & (kFlagBillboard | kFlagSky)) == 0u);
  highp vec3 v_norm_dir = (need_geom_spec_aa && has_v_normal) ? normalize(v_normal) : vec3(0.0, 1.0, 0.0);
  highp vec3 dndx_q = need_geom_spec_aa ? dFdx(v_norm_dir) : vec3(0.0);
  highp vec3 dndy_q = need_geom_spec_aa ? dFdy(v_norm_dir) : vec3(0.0);
  highp float geom_spec_var = min(0.18, 0.25 * (dot(dndx_q, dndx_q) + dot(dndy_q, dndy_q)));
  // Guard early-exit branches via structured if/else (avoiding OpReturn inside dead
  // specialization-constant branches, which crashes NVIDIA nvgpucomp64.dll 621.x).
#ifndef OPAQUE_NO_DISCARD
  if (kWorldPassMode != 2 && kWorldPassMode != 4 && kWorldPassMode != 5 && (flags & kFlagSky) != 0u) {
    out_color = vec4(out_rgb(sky_grade(sky_colour(normalize(v_position), normalize(draw.up.xyz), normalize(draw.sun.xyz)))), 1.0);
  } else {
#endif
#ifndef OPAQUE_NO_DISCARD
  // Retail BUNTING_* banners (e.g. OBJ_FEST_BannerSingleLane) have both front & back geometry
  // with opposite UVs; cull back-facing triangles just like retail hardware backface culling.
  if ((world_materials[v_mat_id].meta.x & (1u << 20)) != 0u && !gl_FrontFacing) discard;
  // Early alpha-cutout test BEFORE screen-door dither for world_coverage_ / world_billboard_:
  // transparent foliage/fence/tree fringe pixels exit immediately without running dither math.
  const bool is_proc_veg = ((flags & (kFlagBillboard | kFlagGrass)) == (kFlagBillboard | kFlagGrass));
  vec4 early_cutout_t = vec4(1.0);
  float early_a2c_alpha = 1.0;
  bool have_early_cutout = false;
  if ((kWorldPassMode == 2 || kWorldPassMode == 4) && (flags & kFlagTextured) != 0u && blend == kCoverage) {
    early_cutout_t = texture(albedo, v_uv0 * draw.tint.xy);
    if (is_proc_veg) {
      early_a2c_alpha = early_cutout_t.a * clamp(v_fade.x, 0.0, 1.0);
      if (((flags & kFlagAlphaTest) != 0u && early_a2c_alpha < 0.5) || early_a2c_alpha <= 0.004) discard;
    } else {
      if (kMobileFast) {
        early_a2c_alpha = (early_cutout_t.a >= 0.85) ? 1.0 : clamp((early_cutout_t.a - 0.36) * 8.0, 0.0, 1.0);
      } else {
        float a_fw_e = clamp(max(fwidth(early_cutout_t.a), 1e-4), 0.015, 0.16);
        early_a2c_alpha = (early_cutout_t.a >= 0.85) ? 1.0 : clamp((early_cutout_t.a - 0.42) / a_fw_e + 0.5, 0.0, 1.0);
      }
      if (((flags & kFlagAlphaTest) != 0u && early_cutout_t.a < 0.42) || early_a2c_alpha <= 0.004) discard;
    }
    have_early_cutout = true;
  }
  // Cross-fades by the screen door (ours). Skip dither_threshold() completely on static draws
  // and on solid-band LOD/billboard triangles (v_fade is flat, so whole waves skip coherently).
  float swap = draw.sun.w;
  bool has_swap_dither = (swap < 1.5 || swap > 2.5);
  bool has_lod_dither = false;
  if (frame.world_fade.y > 0.0 && !is_proc_veg) {
    if ((flags & kFlagBillboard) != 0u) {
      has_lod_dither = (v_fade.x < 0.999) || (v_fade.y > 0.001);
    } else if (kWorldPassMode != 4) {
      if ((flags & kFlagLodNear) != 0u) {
        has_lod_dither = (v_fade.x > 0.001);
      } else if ((flags & kFlagLodFar) != 0u) {
        has_lod_dither = (v_fade.y > 0.001) || (v_fade.x < 0.999);
      } else if ((flags & kFlagLodOne) != 0u) {
        has_lod_dither = (v_fade.y > 0.001);
      }
    }
  }
  if (has_swap_dither || has_lod_dither) {
    float door = dither_threshold();
    if (swap < 1.5 ? door >= swap : swap > 2.5 && door < swap - 3.0) discard;
    if (!is_proc_veg && (flags & kFlagBillboard) != 0u && frame.world_fade.y > 0.0) {
      if (door >= v_fade.x || door < v_fade.y) discard;
    } else if (!is_proc_veg && kWorldPassMode != 4 && (flags & (kFlagLodNear | kFlagLodFar | kFlagLodOne)) != 0u && frame.world_fade.y > 0.0) {
      float s = v_fade.x, e = v_fade.y;
      if ((flags & kFlagLodNear) != 0u ? door < s : door < e || ((flags & kFlagLodFar) != 0u && door >= s)) discard;
    }
  }
  if (kWorldPassMode == 4) {
    // Dedicated lean tree billboard path: bit-identical lighting, 1-tap shadow, foliage SSS,
    // and haze with all terrain/road/normal/spec/water/headlight/point-light code stripped.
    vec3 bb_up = draw.up.xyz;
    vec3 bb_sun = draw.sun.xyz;
    highp vec3 bb_to_eye = frame.eye.xyz - v_position;
    highp float bb_eye_dist = length(bb_to_eye);
    vec3 bb_view = vec3(bb_to_eye / max(bb_eye_dist, 1e-4));
    vec3 bb_n = (dot(v_normal, v_normal) > 1e-8) ? normalize(v_normal) : bb_up;
    vec3 bb_sun_col = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : kSunColour;
    vec3 bb_sky_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb : kSkyColour;
    vec3 bb_gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb : kGroundColour;
    if (frame.track_light_color.w > 0.5) bb_sun_col *= frame.track_light_color.rgb;
    if (frame.track_dark_color.w > 0.001) {
      bb_gnd_col = mix(bb_gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
    }
    float bb_sh_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
    vec3 bb_vc = max(v_colour.rgb, vec3(0.0));
    vec3 bb_tint = kMobileFast ? (bb_vc * mix(vec3(1.0), sqrt(bb_vc), 0.70)) : pow(bb_vc, vec3(1.35));
    vec3 bb_albedo = early_cutout_t.rgb * (1.85 * bb_tint);
    // Retail kind-7 tree billboard PS (maintown_golden Draw #1952): c162.x = 0.0 (no NdotL floor),
    // full [0..1] shadow mask r7.w (no 0.25 floor), and no synthetic bounce/SSS glow.
    float bb_ndl = max(dot(bb_n, bb_sun), 0.0);
    float bb_raw_sh = 1.0;
    highp float bb_sh_lim = (kMobileFast && !kThreeCascades && frame.shadow.w <= 1.5) ? 240.0 : 420.0;
    if (bb_sh_scale > 0.001 && bb_ndl > 0.0 && (!kMobileFast || kThreeCascades || bb_eye_dist < bb_sh_lim)) {
      bb_raw_sh = sun_shadow(v_position, bb_up, false, true);
    }
    mediump float bb_shade = mix(1.0, bb_raw_sh, bb_sh_scale);
    mediump vec3 bb_hemi = mix(bb_gnd_col, bb_sky_col, 0.5 + 0.5 * dot(bb_n, bb_up));
    mediump vec3 bb_col = bb_albedo * (bb_sun_col * bb_ndl * bb_shade + bb_hemi) * draw.up.w;
    bb_col = apply_haze_dir(bb_col, bb_eye_dist, -bb_view, bb_up, bb_sun);
    out_color = vec4(out_rgb(bb_col), early_a2c_alpha);
  } else if (is_proc_veg) {
    // Retail PROC_VEGETATION_PS (day shadow lerp / night headlight sum + hardware A2C Diffuse.a * fade).
    vec4 pv_t = have_early_cutout ? early_cutout_t : texture(albedo, v_uv0);
    float pv_alpha = have_early_cutout ? early_a2c_alpha : (pv_t.a * clamp(v_fade.x, 0.0, 1.0));
    if (((flags & kFlagAlphaTest) != 0u && pv_alpha < 0.5) || pv_alpha <= 0.004) discard;
    vec3 pv_up = draw.up.xyz;
    vec3 pv_sun = draw.sun.xyz;
    highp vec3 pv_to_eye = frame.eye.xyz - v_position;
    highp float pv_eye_dist = length(pv_to_eye);
    vec3 pv_view = vec3(pv_to_eye / max(pv_eye_dist, 1e-4));
    vec3 pv_n = (dot(v_normal, v_normal) > 1e-8) ? normalize(v_normal) : pv_up;
    vec3 pv_sun_col = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : kSunColour;
    vec3 pv_sky_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb : kSkyColour;
    vec3 pv_gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb : kGroundColour;
    if (frame.track_light_color.w > 0.5) pv_sun_col *= frame.track_light_color.rgb;
    if (frame.track_dark_color.w > 0.001) {
      pv_gnd_col = mix(pv_gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
    }
    vec3 pv_amb = mix(pv_gnd_col, pv_sky_col, 0.5 + 0.5 * dot(pv_n, pv_up));
    vec3 pv_vert = max(dot(pv_n, pv_sun), 0.0) * pv_sun_col + pv_amb;
    float pv_sh_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
    float pv_night = (!kEnvProbe && !kWorldDayOnly) ? headlights.count_night.y : 0.0;
    vec3 pv_lit = pv_vert;
    if (pv_night <= 0.35 && pv_sh_scale > 0.001 && pv_eye_dist < 220.0) {
      float pv_sv = sun_shadow(v_position, pv_n, false, true);
      pv_lit = mix(pv_amb, pv_vert, mix(1.0, pv_sv, pv_sh_scale));
    }
    if (!kEnvProbe && !kWorldDayOnly && pv_night > 0.02 && pv_eye_dist < 85.0) {
      int phl_count = min(int(headlights.count_night.x + 0.5), 4);
      vec3 pv_hl = vec3(0.0);
      for (int i = 0; i < phl_count; ++i) {
        highp vec3 h_o = headlights.beams[i].origin_range.xyz;
        highp float h_r = headlights.beams[i].origin_range.w;
        highp vec3 to_p = v_position - h_o;
        highp float d2 = dot(to_p, to_p);
        if (d2 >= h_r * h_r || d2 < 0.04) continue;
        float dist_h = sqrt(d2);
        vec3 dir_h = vec3(to_p / dist_h);
        float cone = smoothstep(0.65, 0.94, dot(dir_h, headlights.beams[i].dir_power.xyz));
        float atten = (1.0 - dist_h / h_r);
        pv_hl += headlights.beams[i].color.rgb * (cone * atten * atten * headlights.beams[i].dir_power.w * pv_night);
      }
      pv_lit += pv_hl;
    }
    vec3 pv_col = (pv_t.rgb * max(v_colour.rgb, vec3(0.15))) * pv_lit * draw.up.w;
    pv_col = apply_haze_dir(pv_col, pv_eye_dist, -pv_view, pv_up, pv_sun);
    out_color = vec4(out_rgb(pv_col), pv_alpha);
  } else if (kMobileFast && kWorldPassMode == 2) {
    // Dedicated ultra-lean mobile alpha-cutout path (3D trees, bushes, fences, trusses):
    // strips dFdx/dFdy cotangent frames, normal/spec maps, Blinn-Phong specular, road/water/sky
    // and dead billboard branches (handled by kWorldPassMode == 4) to minimize QCC GPRs.
    vec3 cov_up = draw.up.xyz;
    vec3 cov_sun = draw.sun.xyz;
    highp vec3 cov_to_eye = frame.eye.xyz - v_position;
    highp float cov_eye_dist = length(cov_to_eye);
    vec3 cov_view = vec3(cov_to_eye / max(cov_eye_dist, 1e-4));
    vec3 cov_n = (dot(v_normal, v_normal) > 1e-8) ? normalize(v_normal) : cov_up;
    if (dot(cov_n, cov_view) < 0.0) cov_n = -cov_n;
    vec4 cov_t = have_early_cutout
                     ? early_cutout_t
                     : (((flags & kFlagTextured) != 0u) ? texture(albedo, v_uv0 * draw.tint.xy)
                                                        : vec4(draw.tint.rgb, 1.0));
    if ((flags & kFlagVertexLit) != 0u) {
      vec3 cvc = max(v_colour.rgb, blend == kCoverage ? vec3(0.24) : vec3(0.0));
      cov_t.rgb *= (blend == kCoverage) ? (cvc * mix(vec3(1.0), sqrt(cvc), 0.45)) : (cvc * cvc);
    }
    float cov_ao = ((flags & kFlagAoMap) != 0u) ? (0.05 + 0.95 * texture(ao_map, v_uv2).g) : 1.0;
    vec3 cov_sun_col = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : kSunColour;
    vec3 cov_sky_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb : kSkyColour;
    vec3 cov_gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb : kGroundColour;
    if (frame.track_light_color.w > 0.5) cov_sun_col *= frame.track_light_color.rgb;
    if (frame.track_dark_color.w > 0.001) {
      cov_gnd_col = mix(cov_gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
    }
    float cov_sh_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
    float cov_ndl = max(dot(cov_n, cov_sun), 0.0);
    float cov_raw_sh = 1.0;
    highp float cov_sh_lim = (!kThreeCascades && frame.shadow.w <= 1.5) ? 240.0 : 420.0;
    if (cov_sh_scale > 0.001 && cov_ndl > 0.0 && (kThreeCascades || cov_eye_dist < cov_sh_lim)) {
      cov_raw_sh = sun_shadow(v_position, cov_n, false, true);
    }
    mediump float cov_shade = mix(1.0, cov_raw_sh, cov_sh_scale);
    bool cov_is_prop = ((flags & (kFlagLodNear | kFlagLodFar | kFlagLodOne)) != 0u);
    mediump vec3 cov_hemi = cov_is_prop ? (0.7 * cov_sky_col + 0.3 * cov_gnd_col)
                                        : mix(cov_gnd_col, cov_sky_col, 0.5 + 0.5 * dot(cov_n, cov_up));
    mediump vec3 cov_col = cov_t.rgb * ((cov_sun_col * cov_ndl * cov_shade + cov_hemi) * cov_ao) * draw.up.w;
    if (!kEnvProbe && !kWorldDayOnly && cov_eye_dist < 42.0) {
      int chl_count = min(int(headlights.count_night.x + 0.5), 2);
      mediump float chl_night = headlights.count_night.y;
      if (chl_count > 0 && chl_night > 0.02) {
        mediump vec3 chl_sum = vec3(0.0);
        for (int i = 0; i < chl_count; ++i) {
          highp vec3 origin = headlights.beams[i].origin_range.xyz;
          highp float range = headlights.beams[i].origin_range.w;
          highp vec3 to_p = v_position - origin;
          highp float d2 = dot(to_p, to_p);
          if (d2 >= range * range || d2 < 0.04) continue;
          if (dot(to_p, headlights.beams[i].dir_power.xyz) <= 0.15) continue;
          float y_cut = smoothstep(3.2, 0.85, float(to_p.y));
          if (y_cut <= 0.002) continue;
          highp vec4 c = headlights.beams[i].proj * vec4(v_position, 1.0);
          if (c.w <= 0.05) continue;
          highp vec2 buv = c.xy / c.w * 0.5 + 0.5;
          if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) continue;
          vec4 ck = texture(headlight_cookie, buv);
          float pat = max(max(ck.r, ck.g), ck.b) * max(ck.a, 0.25);
          highp float dist = sqrt(d2);
          float att_u = clamp(float(1.0 - dist / range), 0.0, 1.0);
          float att = att_u * sqrt(att_u);
          float edge = smoothstep(0.0, 0.22, float(buv.x)) * (1.0 - smoothstep(0.78, 1.0, float(buv.x))) *
                       smoothstep(0.0, 0.16, float(buv.y)) * (1.0 - smoothstep(0.84, 1.0, float(buv.y)));
          float nl_hl = dot(cov_n, vec3(-to_p / dist));
          float facing = smoothstep(-0.05, 0.04, nl_hl) * mix(0.28, 1.0, clamp(nl_hl, 0.0, 1.0));
          chl_sum += headlights.beams[i].color.rgb * vec3(0.88, 0.94, 1.04) * (0.72 * pat) * att * edge * facing * y_cut *
                     headlights.beams[i].dir_power.w;
        }
        chl_sum = chl_sum / (vec3(1.0) + chl_sum * 0.22);
        cov_col += cov_t.rgb * chl_sum * chl_night * draw.up.w;
      }
    }
    if ((flags & kFlagEmissiveMap) != 0u) {
      float em_f = clamp((draw.params.z - floor(draw.params.z + 0.01)) / 0.45, 0.0, 1.0);
      float em_g = max(smoothstep(v_emissive_thresh - 0.04, v_emissive_thresh + 0.04, frame.sky_color.w), em_f);
      if (em_g > 0.002) {
        highp vec2 em_uv = v_uv0 * draw.tint.xy;
        vec3 em = ((flags & kFlagLightMap) != 0u) ? texture(layer_c, em_uv).rgb : texture(light_map, em_uv).rgb;
        cov_col += em * em_g * (1.6 * frame.mat_water_shallow.w) * draw.up.w;
      }
    }
    cov_col = apply_haze_dir(cov_col, cov_eye_dist, -cov_view, cov_up, cov_sun);
    out_color = vec4(out_rgb(cov_col), early_a2c_alpha);
  } else {
#endif
  // Terrain layers (WORLD-MATERIALS, Terrain shading): tint holds the
  // tilings, Blend_A's in xy and Blend_B's in zw; the weight is the vertex
  // colour's R (H_VBLND, baked from c4) or Splat's R (H_BLND2/3, uv1
  // pre-tiled). Blend_C is not drawn (its weight is not settled).
  // Unlit premultiplied-alpha vertex colour overlay (e.g. 3D driving/braking line ribbon),
  // OR animated unlit emissive LED gantry countdown / 8x2 flipbook display when kFlagTextured is set.
  // Animated unlit emissive LED gantry countdown / 8x2 flipbook displays use Blend::kOpaque,
  // so handle them before OPAQUE_NO_DISCARD strips out alpha-blended overlays.
  if (kWorldPassMode != 2 && blend != kAlpha && (flags & kFlagUnlitVertexColor) != 0u && (flags & kFlagTextured) != 0u) {
    if (draw.tint.w < 0.0) {
      out_color = vec4(out_rgb(texture(albedo, v_uv0 * draw.tint.xy).rgb * draw.up.w), kLinearOut ? 0.0 : 1.0);
    } else {
    vec3 up_led = normalize(draw.up.xyz);
    vec3 sun_led = normalize(draw.sun.xyz);
    highp float t_led = max(frame.env_basis_x.w, 0.0);
    float mask_rep = clamp(draw.tint.z, 4.0, 128.0);
    highp vec2 anim_uv = v_uv0;
    float emissive_boost = 1.35;
    if (draw.tint.w < 1.5) {
      // Exact H_DIFF_COUNTDOWN_NOLIGHT_MASKED_1: c360_3=(8,6,8,0.96 s/row), c360_0.z=1.5.
      highp float t_cd = (frame.dyn_light_meta.w >= 0.0) ? frame.dyn_light_meta.w : t_led;
      highp float step_f = max(t_cd, 0.0) / 0.96;
      float row_f = min(floor(step_f), 7.0);
      anim_uv = vec2(v_uv0.x, fract(v_uv0.y + row_f * 0.125));
      emissive_boost = 1.50;
    } else {
      // Exact H_DIFF_FLIPBOOK_NOLIGHT_MASKED_1: c360_3=(1.0s, 8 cols, 2 rows, 1.0s end pause), c360_0.z=1.2.
      highp float t_cyc = mod(t_led, 17.0);
      float frame_f = min(15.0, floor(t_cyc));
      float col_f = mod(frame_f, 8.0);
      float row_f = floor(frame_f * 0.125);
      anim_uv = vec2(fract(v_uv0.x + col_f * 0.125), fract(v_uv0.y + row_f * 0.5));
      emissive_boost = 1.85;
    }
    vec3 led_rgb = texture(albedo, anim_uv).rgb;
    vec3 led_col = led_rgb * emissive_boost * draw.up.w;
    led_col = apply_haze(led_col, v_position, up_led, sun_led);
    if ((flags & kFlagVertexBlend) != 0u) {
      float mask_rows = (draw.tint.w < 1.5) ? 24.0 : 20.0;
      vec3 mask_rgb = texture(layer_b, v_uv0 * vec2(mask_rep, mask_rows)).rgb;
      led_col *= mask_rgb;
    }
    out_color = vec4(out_rgb(led_col), kLinearOut ? 0.0 : 1.0);
    }
  } else {
#ifndef OPAQUE_NO_DISCARD
  if (kWorldPassMode != 2 && (flags & kFlagUnlitVertexColor) != 0u) {
    if (draw.params.w > 1.5) {
      // 1:1 Forza Horizon 1 3D driving/braking line:
      // Discrete forward-pointing arrowheads (no continuous underlay bar) with retail
      // green -> golden-yellow -> crimson braking-heat ramp.
      float t_lo = clamp((v_colour.r - 0.17255) / (0.75294 - 0.17255), 0.0, 1.0);
      float g_expected = 0.57647 + 0.06667 * t_lo;
      float t_hi = clamp((g_expected - v_colour.g) / (0.64314 - 0.15294), 0.0, 1.0);
      float u_heat = 0.5 * (t_lo + t_hi);

      vec3 srgb_green  = vec3(0.14, 0.72, 0.20);
      vec3 srgb_yellow = vec3(0.94, 0.80, 0.14);
      vec3 srgb_orange = vec3(0.96, 0.40, 0.08);
      vec3 srgb_red    = vec3(0.92, 0.12, 0.14);

      vec3 srgb_col = mix(srgb_green, srgb_yellow, smoothstep(0.00, 0.48, u_heat));
      srgb_col = mix(srgb_col, srgb_orange, smoothstep(0.46, 0.76, u_heat));
      srgb_col = mix(srgb_col, srgb_red,    smoothstep(0.72, 1.00, u_heat));

      const highp float kChevronPitch = 4.2;   // meters between successive retail FH1 arrowheads
      const highp float kChevronSweep = 1.65;  // forward arrowhead sweep matched to guest half-width
      highp float au = abs(v_uv0.x);
      highp float chev_s = v_uv0.y + au * kChevronSweep;
      highp float cell_u = chev_s / kChevronPitch;
      float phase = float(fract(cell_u));

      highp float aa_s = max(fwidth(cell_u), 0.014);
      float aa_u = float(max(fwidth(v_uv0.x), 0.016));

      float lat_ribbon = 1.0 - smoothstep(0.76 - aa_u, 0.96 + aa_u, au);
      float back_cut = 0.42 + au * 0.22;
      float back_edge = smoothstep(back_cut - aa_s, back_cut + aa_s, phase);
      float front_edge = 1.0 - smoothstep(0.86 - aa_s, 0.92 + aa_s, phase);
      float chev_raw = back_edge * front_edge;
      float far_filter = smoothstep(0.22, 0.52, aa_s);
      float chev_mask = mix(chev_raw, 0.36, far_filter);
      float chev = chev_mask * lat_ribbon;

      vec3 srgb_lit = mix(srgb_col, min(srgb_col + vec3(0.10, 0.10, 0.08), vec3(1.0)), 0.12 * chev);
      vec3 lin_col = pow(max(srgb_lit, vec3(0.0)), vec3(2.2));
      float night_k = clamp(frame.sky_color.w, 0.0, 1.0);
      float tod_gain = mix(1.32, 0.85, night_k);

      float brake_presence = mix(1.0, 1.18, smoothstep(0.45, 0.90, u_heat));
      float shape_a = clamp(chev * 0.64 * brake_presence, 0.0, 0.78);
      float a = shape_a * v_colour.a;
      vec3 encoded = a > 0.004 ? out_rgb(lin_col * draw.up.w * tod_gain) : vec3(0.0);
      out_color = vec4(encoded * a, a);
    } else {
      vec4 tex_u = ((flags & kFlagTextured) != 0u) ? texture(albedo, v_uv0) : vec4(1.0);
      vec3 c = pow(v_colour.rgb, vec3(2.2)) * tex_u.rgb;
      vec3 encoded = out_rgb(c * draw.up.w);
      float a = v_colour.a * tex_u.a;
      out_color = vec4(encoded * a, a);
    }
  } else {
#endif
  vec3 up = normalize(draw.up.xyz);
  vec3 sun = normalize(draw.sun.xyz);
  highp vec3 to_eye = frame.eye.xyz - v_position;
  highp float eye_dist = length(to_eye);
  vec3 view = vec3(to_eye / max(eye_dist, 1e-4));
  vec3 n_geom;
  if (has_v_normal) {
    n_geom = need_geom_spec_aa ? vec3(v_norm_dir) : normalize(v_normal);
  } else {
    // Zero-normal stride-16/32 meshes (cloth flags, un-normaled props): derive flat face normal safely.
#ifdef OPAQUE_NO_DISCARD
    highp vec3 fn = need_quad_pos_deriv ? cross(dp1_quad, dp2_quad) : cross(dFdx(v_position), dFdy(v_position));
#else
    highp vec3 fn = cross(dp1_quad, dp2_quad);
#endif
    n_geom = dot(fn, fn) > 1e-10 ? vec3(normalize(fn)) : up;
  }
  // Two-sided cloth flags, alpha-cutout props, and alpha-blended signs/decals flip their shading
  // normal when viewed from behind so back-facing sign geometry stays lit instead of black.
  if ((blend == kCoverage || (blend == kAlpha && (flags & kFlagWater) == 0u) || (flags & kFlagAnimFlag) != 0u) &&
      (flags & kFlagBillboard) == 0u && dot(n_geom, view) < 0.0) {
    n_geom = -n_geom;
  }
  vec3 sun_col = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : kSunColour;
  vec3 sky_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb : kSkyColour;
  vec3 gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb : kGroundColour;
  if (frame.track_light_color.w > 0.5) sun_col *= frame.track_light_color.rgb;
  if (frame.track_dark_color.w > 0.001) {
    gnd_col = mix(gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
  }
  float shadow_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);

  // LAKE_ANIM_NORM_OPAC_REFL_3 water shader (kFlagWater):
  // Dual-scroll Photoshop Overlay tangent normal maps, Fresnel cubemap reflection,
  // deep/shallow body tint, crisp Blinn-Phong sun glint, and Fresnel-boosted shoreline alpha.
#ifndef OPAQUE_NO_DISCARD
  if (kWorldPassMode == 3 && (flags & kFlagWater) != 0u) {
    highp float t_sec = frame.env_basis_x.w;
    highp vec2 wp = v_uv2;
    vec3 t_hat;
    if (abs(v_tangent.w) > 0.5) {
      vec3 tp = v_tangent.xyz - n_geom * dot(v_tangent.xyz, n_geom);
      t_hat = dot(tp, tp) > 1e-4 ? normalize(tp) : normalize(frame.env_basis_x.xyz);
    } else {
      vec3 t_x = normalize(frame.env_basis_x.xyz);
      vec3 t_proj = t_x - n_geom * dot(t_x, n_geom);
      t_hat = dot(t_proj, t_proj) > 1e-4 ? normalize(t_proj) : normalize(frame.env_basis_z.xyz);
    }
    vec3 b_hat = normalize(cross(n_geom, t_hat));

    bool has_wc = (wmf & kWmfHasWaterConst) != 0u;
    vec4 wc0 = has_wc ? vec4(wmat.c0) : vec4(1.0, 1.0, 0.85, 1.0);
    vec3 wc1 = has_wc ? vec3(wmat.c1.rgb) : (frame.mat_water_deep.w > 0.5 ? frame.mat_water_deep.rgb : vec3(0.002, 0.005, 0.008));
    vec3 wc2 = has_wc ? vec3(wmat.c2.rgb) : (frame.mat_water_deep.w > 0.5 ? frame.mat_water_shallow.rgb : vec3(0.045, 0.065, 0.070));
    highp vec4 wc3 = has_wc ? wmat.c3 : vec4(65.0, 0.10, 50.0, 0.010);
    highp vec4 wc4 = has_wc ? wmat.c4 : vec4(0.10, 30.0, 0.015, 0.10);

    bool has_authored_flow_uv = (length(uv0_dx_quad) + length(uv0_dy_quad)) > 1e-5;
    vec3 nw = n_geom;
    if ((flags & kFlagNormalMap) != 0u) {
      highp vec2 wuv_a = has_authored_flow_uv ? (v_uv0 * wc3.z + t_sec * vec2(wc3.y, wc3.w))
                                              : (wp * 0.145 + t_sec * vec2(wc3.y, wc3.w));
      highp vec2 wuv_b = has_authored_flow_uv ? (v_uv0 * wc4.y + t_sec * vec2(wc4.x, wc4.z))
                                              : (wp * 0.090 + t_sec * vec2(wc4.x, wc4.z));
      vec2 na = texture(normal_map, wuv_a).xy;
      vec2 nb = ((wmf & kWmfWaterNormalB) != 0u) ? texture(layer_b, wuv_b).xy : texture(normal_map, wuv_b).xy;
      vec2 nm = water_overlay(na, nb);
      vec2 t_xy = 2.0 * nm - 1.0;
      float t_zn = sqrt(max(1.0 - dot(t_xy, t_xy), 0.0));
      vec3 n_ts = normalize(-t_hat * t_xy.x + b_hat * t_xy.y + n_geom * t_zn);
      nw = normalize(mix(n_geom, n_ts, clamp(wc4.w, 0.02, 1.0)));
    } else {
      highp float s0 = dot(wp, vec2(0.82, 0.28)) - t_sec * 1.25;
      highp float s1 = dot(wp, vec2(-0.44, 1.18)) - t_sec * 1.65;
      vec2 grad = vec2(0.82 * cos(s0) * 0.08 - 0.44 * cos(s1) * 0.06,
                       0.28 * cos(s0) * 0.08 + 1.18 * cos(s1) * 0.06);
      nw = normalize(n_geom + (t_hat * grad.x + b_hat * grad.y));
    }

    float om_w = clamp(1.0 - abs(dot(view, nw)), 0.0, 1.0);
    float fresnel = clamp(wc0.y * om_w, 0.0, 1.0);
    vec3 r_dir = reflect(-view, nw);
    float r_up = dot(r_dir, up);
    if (r_up < 0.04) r_dir = normalize(r_dir + up * (0.04 - r_up));
    vec3 sky_refl = sanitize_hdr(sky_colour(r_dir, up, sun), 32.0);
    vec3 refl;
    if ((wmf & kWmfWaterCube) != 0u && wmat.meta.y > 0u) {
      refl = sanitize_hdr(sample_world_cubemap(wmat.meta.y, render_to_game_dir(r_dir), 0.0), 32.0);
    } else if (frame.shadow_far_bias.z > 0.5) {
      refl = max(sanitize_hdr(textureLod(environment, render_to_game_dir(r_dir), 0.25).rgb, 32.0), sky_refl * 0.54);
    } else {
      refl = sky_refl;
    }

    vec3 amb_w = 0.7 * sky_col + 0.3 * gnd_col;
    vec3 e_lit = clamp(amb_w + sun_col, vec3(0.0), vec3(1.0));
    vec3 c_body = mix(wc1, wc2, fresnel);
    vec3 c_base = e_lit * (c_body + refl * (fresnel * clamp(wc0.z, 0.05, 4.0)));

    float sun_above = smoothstep(-0.04, 0.14, dot(up, sun));
    vec3 h_w = safe_half_vec(view, sun);
    highp float nh = clamp(dot(nw, h_w), 0.0, 1.0);
    float shade_w = (shadow_scale > 0.001) ? mix(1.0, sun_shadow_pcf(v_position, n_geom), shadow_scale) : 1.0;
    highp float spec_exp = clamp(wc3.x, 1.0, 128.0) * 20.0;
    vec3 spec_col = sun_col * float(safe_spec_pow_hp(nh, spec_exp)) * (0.2 * fresnel * max(wc0.w, 0.0) * 8.0) * shade_w * sun_above;
    vec3 w_col = c_base * clamp(wc0.x, 0.25, 3.0) + spec_col;

    // Night vehicle headlight illumination & wave specular shimmer on water surfaces (WLD-15).
    int hl_cap_w = kMobileFast ? 4 : 24;
    int hl_count_w = min(int(headlights.count_night.x + 0.5), hl_cap_w);
    mediump float hl_night_w = headlights.count_night.y;
    if (!kEnvProbe && hl_count_w > 0 && hl_night_w > (kMobileFast ? 0.02 : 0.004) &&
        (!kMobileFast || eye_dist < 110.0)) {
      mediump vec3 hl_w_sum = vec3(0.0);
      for (int i = 0; i < hl_count_w; ++i) {
        highp vec3 origin = headlights.beams[i].origin_range.xyz;
        highp float range = headlights.beams[i].origin_range.w;
        highp vec3 to_p = v_position - origin;
        highp float d2 = dot(to_p, to_p);
        if (d2 >= range * range || d2 < 0.04) continue;
        highp vec3 bdir = headlights.beams[i].dir_power.xyz;
        if (dot(to_p, bdir) <= 0.15) continue;
        highp vec4 c = headlights.beams[i].proj * vec4(v_position, 1.0);
        if (c.w <= 0.05) continue;
        highp vec2 buv = c.xy / c.w * 0.5 + 0.5;
        if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) continue;
        vec4 ck = texture(headlight_cookie, buv);
        float pattern = max(max(ck.r, ck.g), ck.b) * max(ck.a, 0.25);
        highp float dist = sqrt(d2);
        float att = pow(clamp(1.0 - dist / range, 0.0, 1.0), 1.35);
        float edge = smoothstep(0.0, 0.08, buv.x) * (1.0 - smoothstep(0.92, 1.0, buv.x)) *
                     smoothstep(0.0, 0.08, buv.y) * (1.0 - smoothstep(0.92, 1.0, buv.y));
        vec3 l_w = vec3(-to_p / dist);
        float nl_hl = max(dot(nw, l_w), 0.0);
        float facing = smoothstep(-0.05, 0.02, dot(n_geom, l_w)) * mix(0.28, 1.0, nl_hl);
        vec3 h_hl = safe_half_vec(view, l_w);
        float spec_hl = float(safe_spec_pow(dot(nw, h_hl), 48.0)) * 0.65;
        vec3 beam_c = headlights.beams[i].color.rgb * (pattern * att * edge * headlights.beams[i].dir_power.w);
        hl_w_sum += beam_c * (vec3(0.08, 0.14, 0.15) * facing + vec3(spec_hl) * (0.35 + 0.65 * fresnel));
      }
      w_col += hl_w_sum * hl_night_w;
    }

    w_col *= draw.up.w;
    w_col = apply_haze(w_col, v_position, up, sun);
    vec3 w_enc = out_rgb(w_col);
    // Shoreline alpha: mix(COLOR0.g, 1.0, F), guarding UV-less default-white fallback meshes.
    bool is_fallback_water = !has_authored_flow_uv && v_colour.r > 0.995 && v_colour.g > 0.995 &&
                             v_colour.b > 0.995 && v_colour.a > 0.995;
    float base_opac = is_fallback_water ? 0.72 : clamp(v_colour.g, 0.0, 1.0);
    float wa = clamp(mix(base_opac, 1.0, fresnel), 0.0, 1.0);
#ifndef OPAQUE_NO_DISCARD
    if (blend == kAlpha && wa < 0.004) discard;
#endif
    out_color = blend == kAlpha ? vec4(w_enc * wa, wa) : vec4(w_enc, 1.0);
  } else {
#endif

  vec4 t;
  bool use_hex = false;
  float hex_blend = 0.0;
  HexTileSample hex_a;
  vec3 hex_w_a = vec3(1.0, 0.0, 0.0);
  HexTileSample hex_b;
  vec3 hex_w_b = vec3(1.0, 0.0, 0.0);
  highp vec2 uv_b_saved = v_uv0 * draw.tint.zw;
  float layer_b_w = 0.0;
  float layer_c_w = 0.0;
  float layer_a_luma = 0.0, layer_b_luma = 0.0, layer_c_luma = 0.0;
  float road_spec_mod = 1.0;
  float road_noise_luma = -1.0;
  float a2c_alpha = 1.0;
  if ((flags & kFlagTextured) != 0u) {
    // Retail FH1 uses authored .rmb.bin multi-layer tiling (no synthetic hex-tiling).
    const bool hex_global = false;
    highp vec2 uv_a = v_uv0 * draw.tint.xy;
    if (hex_global) {
      highp vec2 uv_a_dx = uv0_dx_quad * draw.tint.xy;
      highp vec2 uv_a_dy = uv0_dy_quad * draw.tint.xy;
      t = textureGrad(albedo, uv_a, uv_a_dx, uv_a_dy);
    } else {
#ifndef OPAQUE_NO_DISCARD
      t = (kWorldPassMode == 2 && have_early_cutout) ? early_cutout_t : texture(albedo, uv_a);
#else
      t = texture(albedo, uv_a);
#endif
    }
    layer_a_luma = dot(t.rgb, vec3(0.3333));
    if (kWorldPassMode != 2 && (flags & (kFlagVertexBlend | kFlagSplat)) != 0u) {
      highp vec2 uv_b = v_uv0 * draw.tint.zw;
      uv_b_saved = uv_b;
      vec4 b = texture(layer_b, uv_b);
      layer_b_luma = dot(b.rgb, vec3(0.3333));
      if ((flags & kFlagSplat) != 0u) {
        vec4 sp = texture(splat_map, v_uv1);
        layer_b_w = clamp(((wmf & kWmfSplatGreen) != 0u) ? sp.g : sp.r, 0.0, 1.0);
        t = mix(t, b, layer_b_w);
        if ((flags & kFlagLayerC) != 0u) {
          highp vec2 tc = unpackHalf2x16(floatBitsToUint(draw.params.w));
          if (abs(tc.x) < 1e-4) tc.x = draw.tint.z;
          if (abs(tc.y) < 1e-4) tc.y = draw.tint.w;
          vec4 c = texture(layer_c, v_uv0 * tc);
          layer_c_luma = dot(c.rgb, vec3(0.3333));
          float wc = clamp(sp.g * c.a, 0.0, 1.0);
          layer_c_w = wc;
          t = mix(t, c, wc);
        }
      } else {
        vec2 rn_rg = vec2(0.5);
        bool has_road_noise = false;
        if (!kEnvProbe && (!kMobileFast || eye_dist < 50.0) && (flags & kFlagRoad) != 0u &&
            (flags & kFlagAuxSplat) != 0u && (wmf & kWmfRoadNoise) != 0u) {
          highp vec2 noise_tile = ((wmf & kWmfHasRoadC4) != 0u) ? wmat.c1.zw : vec2(0.5);
          vec4 rn_s = texture(splat_map, v_uv0 * noise_tile);
          rn_rg = rn_s.rg;
          road_noise_luma = dot(rn_s.rgb, vec3(0.299, 0.587, 0.114));
          has_road_noise = true;
        }
        if ((wmf & kWmfHasRoadC4) != 0u) {
          float n_term_b = has_road_noise ? (wmat.c4.y * (rn_rg.r - 0.5)) : 0.0;
          layer_b_w = clamp(0.5 + wmat.c4.x * (v_colour.r - 0.5) + n_term_b, 0.0, 1.0);
        } else {
          float raw_b = clamp(v_colour.r, 0.0, 1.0);
          float noise_edge = has_road_noise ? ((road_noise_luma - 0.5) * 1.15) : 0.0;
          float edge_mask_b = smoothstep(0.0, 0.08, raw_b) * (1.0 - smoothstep(0.92, 1.0, raw_b));
          float sharp_b = has_road_noise ? clamp(0.5 + (raw_b - 0.5) * 2.4 + noise_edge, 0.0, 1.0) : raw_b;
          layer_b_w = mix(raw_b, sharp_b, edge_mask_b);
        }
        t = mix(t, b, layer_b_w);
        if ((flags & kFlagLayerC) != 0u) {
          highp vec2 tc = unpackHalf2x16(floatBitsToUint(draw.params.w));
          if (abs(tc.x) < 1e-4) tc.x = draw.tint.z;
          if (abs(tc.y) < 1e-4) tc.y = draw.tint.w;
          vec4 c = texture(layer_c, v_uv0 * tc);
          layer_c_luma = dot(c.rgb, vec3(0.3333));
          if ((wmf & kWmfHasRoadC4) != 0u) {
            float n_term_c = has_road_noise ? (wmat.c4.w * (rn_rg.g - 0.5)) : 0.0;
            layer_c_w = clamp(0.5 + wmat.c4.z * (v_colour.g - 0.5) + n_term_c, 0.0, 1.0);
          } else {
            float raw_c = clamp(v_colour.g, 0.0, 1.0);
            float noise_edge = has_road_noise ? ((road_noise_luma - 0.5) * 1.15) : 0.0;
            float edge_mask_c = smoothstep(0.0, 0.08, raw_c) * (1.0 - smoothstep(0.92, 1.0, raw_c));
            float sharp_c = has_road_noise ? clamp(0.5 + (raw_c - 0.5) * 2.4 + noise_edge, 0.0, 1.0) : raw_c;
            layer_c_w = mix(raw_c, sharp_c, edge_mask_c);
          }
          if ((wmf & kWmfVblndOvly) != 0u) layer_c_w *= c.a;
          t = mix(t, c, layer_c_w);
        }
      }
    }
    if (kWorldPassMode != 2 && !kEnvProbe && (flags & kFlagRoad) != 0u) {
      if ((flags & kFlagAuxSplat) != 0u && (wmf & kWmfRoadNoise) != 0u && (!kMobileFast || eye_dist < 50.0)) {
        highp vec2 noise_tile = ((wmf & kWmfHasRoadC4) != 0u) ? wmat.c1.zw : vec2(0.5);
        float rn_spec = (road_noise_luma >= 0.0)
                            ? road_noise_luma
                            : dot(texture(splat_map, v_uv0 * noise_tile).rgb, vec3(0.299, 0.587, 0.114));
        road_spec_mod *= mix(0.88, 1.12, rn_spec);
      }
      if (((wmf & (kWmfRoadModulate | kWmfFm3RoadModulate)) != 0u) && (!kMobileFast || eye_dist < 85.0)) {
        highp vec2 mod_tile = ((wmf & kWmfRoadModulate) != 0u) ? wmat.c2.xy : vec2(1.0);
        vec3 r_mod = texture(spec_map, v_uv1 * mod_tile).rgb;
        if ((wmf & kWmfRoadModulate) != 0u) {
          float mod_w = clamp(v_colour.b, 0.0, 1.0);
          t.rgb *= mix(vec3(1.0), r_mod, mod_w);
          road_spec_mod *= mix(1.0, r_mod.g, mod_w);
        } else {
          t.rgb *= clamp(mix(vec3(0.72), vec3(1.24), r_mod), vec3(0.66), vec3(1.28));
          road_spec_mod *= mix(0.82, 1.18, dot(r_mod, vec3(0.3333)));
        }
      }
    }
    if ((flags & kFlagVertexLit) != 0u) {
      if ((flags & kFlagRoad) != 0u) {
        vec3 paint_lin = max(v_colour.rgb, vec3(0.0));
        float p_lum = dot(paint_lin, vec3(0.299, 0.587, 0.114));
        vec3 paint_soft = mix(vec3(p_lum), paint_lin, 0.72);
        float tex_l = dot(t.rgb, vec3(0.299, 0.587, 0.114));
        float grain = clamp(tex_l * 2.4 + 0.42, 0.55, 1.38);
        t.rgb = mix(t.rgb * 1.15, paint_soft * grain * 1.05, 0.82);
      } else {
        vec3 vc = max(v_colour.rgb, blend == kCoverage ? vec3(0.24) : vec3(0.0));
        t.rgb *= (blend == kCoverage) ? clamp(pow(vc, vec3(0.95)) * 1.20, vec3(0.26), vec3(1.18))
                                      : (kMobileFast ? (vc * vc) : pow(vc, vec3(2.2)));
      }
    }
  } else if ((flags & kFlagVertexLit) != 0u) {
    vec3 vc = max(v_colour.rgb, vec3(0.0));
    t = vec4((kMobileFast ? (vc * vc) : pow(vc, vec3(2.2))) * draw.tint.rgb, v_colour.a);
  } else {
    t = vec4(draw.tint.rgb, 1.0);
  }
#ifndef OPAQUE_NO_DISCARD
  // Additive world effects: ADD_DIFF_OPAC_RGBA waterfalls/foam (tagged kFlagVertexBlend) scroll
  // vertically and react to TOD sky/sun light, while DIFF_GLOW_* glow cards stay static & unlit.
  // Additive blending (SRC + DST) attenuates by fog transmittance only—never adds in-scattered fog.
  if ((kWorldPassMode == 3 || kWorldPassMode == 5) && blend == kAdditive) {
    vec4 add_col = t;
    if ((flags & kFlagTextured) != 0u && (flags & kFlagVertexBlend) != 0u && (flags & kFlagBillboard) == 0u) {
      highp float t_sec = frame.env_basis_x.w;
      highp vec2 scroll_period = ((wmf & kWmfAddScroll) != 0u) ? wmat.c0.xy : vec2(1.0, -1.28);
      highp vec2 q_scr = vec2(t_sec) / scroll_period;
      highp vec2 scr = sign(q_scr) * fract(abs(q_scr));
      vec4 f1 = texture(albedo, v_uv0 + scr);
      vec4 op = texture(layer_b, v_uv0);
      float sun_l = dot(sun_col, vec3(0.2126, 0.7152, 0.0722));
      float amb_l = dot(0.7 * sky_col + 0.3 * gnd_col, vec3(0.2126, 0.7152, 0.0722));
      vec3 t_lit = max(clamp(mix(sun_col, vec3(sun_l), 0.5) + vec3(amb_l), vec3(0.0), vec3(1.0)),
                       vec3(0.55 * clamp(frame.sky_color.w, 0.0, 1.0)));
      add_col = vec4(f1.rgb * v_colour.rgb * t_lit, clamp(op.a < 0.99 ? op.a : dot(op.rgb, vec3(0.3333)), 0.0, 1.0));
    }
    float add_alpha = ((flags & kFlagTextured) != 0u) ? (add_col.a * v_colour.a) : (add_col.a * 1.85);
    vec3 add_lin = add_col.rgb * add_alpha * draw.up.w * haze_transmittance(v_position, up);
    out_color = vec4(out_rgb(add_lin), 0.0);
  } else {
  // Execute cutout alpha-test & exact A2C zero-coverage discard BEFORE normal mapping, shadows,
  // specular, SSS, headlights, and fog (cuts ~30-40% of transparent foliage/tree fringe shading
  // with bit-identical final coverage). Compute fwidth(t.a) BEFORE discard for valid 2x2 derivatives.
  if ((kWorldPassMode == 2 || kWorldPassMode == 3) && blend == kCoverage) {
    if (kWorldPassMode == 2 && have_early_cutout) {
      a2c_alpha = early_a2c_alpha;
    } else {
      float a_fw = clamp(max(fwidth(t.a), 1e-4), 0.055, 0.22);
      a2c_alpha = (t.a >= 0.88) ? 1.0 : clamp((t.a - 0.42) / a_fw + 0.5, 0.0, 1.0);
      if (((flags & kFlagAlphaTest) != 0u && t.a < 0.42) || a2c_alpha <= 0.004) discard;
    }
  }
  // Retail TREE_BILLBOARD tint: exact 2.0 * COLOR0.rgb without dark-crushing ridge conifers.
  if ((flags & kFlagBillboard) != 0u) {
    t.rgb *= 2.0 * max(v_colour.rgb, vec3(0.0));
  }
#endif

  vec3 n = n_geom;
  bool spec_slot_is_norm_b = (wmf & kWmfSpecIsNormB) != 0u;
  vec4 nm_sample_cached = vec4(0.5, 0.5, 0.0, 1.0);
  bool have_nm_sample = false;
  if (!kEnvProbe && (flags & kFlagNormalMap) != 0u && (flags & kFlagBillboard) == 0u && draw.params.z < 0.5) {
    highp float nm_near = kMobileFast ? ((flags & kFlagRoad) != 0u ? 24.0 : 22.0)
                                      : ((flags & kFlagRoad) != 0u ? 95.0 : 75.0);
    highp float nm_far = kMobileFast ? ((flags & kFlagRoad) != 0u ? 44.0 : 40.0)
                                     : ((flags & kFlagRoad) != 0u ? 165.0 : 130.0);
    float fade_nm = 1.0 - smoothstep(nm_near, nm_far, eye_dist);
    if (fade_nm > 0.001) {
      highp vec2 nm_uv = v_uv0 * draw.tint.xy;
      bool use_vtan = abs(v_tangent.w) > 0.5;
#ifdef OPAQUE_NO_DISCARD
      const bool defer_nm_deriv = kMobileFast || !kEnableHexTiling;
      highp vec3 nm_dp1 = (!use_vtan && defer_nm_deriv) ? dFdx(v_position) : dp1_quad;
      highp vec3 nm_dp2 = (!use_vtan && defer_nm_deriv) ? dFdy(v_position) : dp2_quad;
      highp vec2 uv0_dx_nm = (!use_vtan && defer_nm_deriv) ? dFdx(v_uv0) : uv0_dx_quad;
      highp vec2 uv0_dy_nm = (!use_vtan && defer_nm_deriv) ? dFdy(v_uv0) : uv0_dy_quad;
#else
      highp vec3 nm_dp1 = dp1_quad;
      highp vec3 nm_dp2 = dp2_quad;
      highp vec2 uv0_dx_nm = uv0_dx_quad;
      highp vec2 uv0_dy_nm = uv0_dy_quad;
#endif
      highp vec2 nm_dx = uv0_dx_nm * draw.tint.xy;
      highp vec2 nm_dy = uv0_dy_nm * draw.tint.xy;
      bool is_anim_flag_dual_nm = ((wmf & (1u << 21u)) != 0u) && spec_slot_is_norm_b;
      vec2 nm_dxy;
      if (is_anim_flag_dual_nm) {
        // Retail ANIM_FLAG_DIFF_SPEC_NORM_3_LM (#1961): dual DXN normals (s1 scrolling, s2 rotating) via Overlay blend.
        float t_flag = frame.env_basis_x.w;
        vec2 uv_a = v_uv0 * wmat.c1.xy + vec2(0.0, t_flag * wmat.c1.z);
        float ang_b = fract(t_flag * wmat.c1.w * 0.15915494) * 6.2831853 - 3.14159265;
        float ca = cos(ang_b), sa = sin(ang_b);
        vec2 uv_b_base = v_uv0 * wmat.c2.xy;
        vec2 uv_b = vec2(uv_b_base.x * ca - uv_b_base.y * sa, uv_b_base.x * sa + uv_b_base.y * ca);
        vec2 na = texture(normal_map, uv_a).xy;
        vec2 nb = texture(spec_map, uv_b).xy;
        vec2 ov = mix(2.0 * na * nb, 1.0 - 2.0 * (1.0 - na) * (1.0 - nb), step(0.5, nb));
        nm_dxy = ov * 2.0 - 1.0;
      } else {
        nm_sample_cached = texture(normal_map, nm_uv);
        have_nm_sample = true;
        nm_dxy = nm_sample_cached.xy * 2.0 - 1.0;
      }
      vec3 np = use_vtan ? perturb_normal_tangent(n_geom, v_tangent, nm_dxy)
                         : perturb_normal_dxy_dp_duv(n_geom, nm_dp1, nm_dp2, nm_dx, nm_dy, nm_dxy);
      float nm_strength = is_anim_flag_dual_nm
                              ? clamp(wmat.c2.z * 0.5, 0.05, 1.0)
                              : (((wmf & kWmfHasNormalStr) != 0u) ? clamp(wmat.c3.z, 0.05, 2.0) : 0.78);
      if ((wmf & kWmfNm1Only) != 0u) {
        nm_strength *= (1.0 - layer_b_w) * (1.0 - layer_c_w);
      }
      if (spec_slot_is_norm_b && !is_anim_flag_dual_nm && layer_b_w > 0.01) {
        vec2 nm_b_dxy = texture(spec_map, uv_b_saved).xy * 2.0 - 1.0;
        vec3 np_b = use_vtan
                        ? perturb_normal_tangent(n_geom, v_tangent, nm_b_dxy)
                        : perturb_normal_dxy_dp_duv(n_geom, nm_dp1, nm_dp2, uv0_dx_nm * draw.tint.zw,
                                                    uv0_dy_nm * draw.tint.zw, nm_b_dxy);
        highp vec3 np_m = mix(vec3(np), vec3(np_b), layer_b_w);
        highp float np_l2 = dot(np_m, np_m);
        np = np_l2 > 1e-6 ? vec3(np_m * inversesqrt(np_l2)) : n_geom;
      }
      if (!spec_slot_is_norm_b && (flags & kFlagRoad) != 0u && (layer_b_w > 0.01 || layer_c_w > 0.01)) {
        nm_strength *= mix(1.0, 0.58, layer_b_w) * mix(1.0, 0.45, layer_c_w);
      }
      highp vec3 n_m = mix(vec3(n_geom), vec3(np), fade_nm * nm_strength);
      highp float n_l2 = dot(n_m, n_m);
      n = n_l2 > 1e-6 ? vec3(n_m * inversesqrt(n_l2)) : n_geom;
    }
  }

  float spec_mask = 0.0;
  bool has_real_spec = !kEnvProbe && (flags & kFlagSpecMap) != 0u && !spec_slot_is_norm_b && (flags & kFlagBillboard) == 0u &&
                       !(kMobileFast && (flags & (kFlagVertexBlend | kFlagSplat)) != 0u && (flags & kFlagNormalMap) != 0u) &&
                       (!kMobileFast || ((flags & kFlagRoad) != 0u) || eye_dist < 48.0);
  if (has_real_spec) {
    highp vec2 sp_uv = v_uv0 * draw.tint.xy;
    vec4 sp_sample;
    if (kEnableHexTiling && !kMobileFast && (frame.shadow_bias.z > 0.5) && use_hex) {
      highp vec2 sp_dx = uv0_dx_quad * draw.tint.xy;
      highp vec2 sp_dy = uv0_dy_quad * draw.tint.xy;
      SAMPLE_HEX_TILE_WEIGHTED(spec_map, hex_a, sp_dx, sp_dy, hex_w_a, sp_sample);
      if (hex_blend < 0.999) {
        sp_sample = mix(textureGrad(spec_map, sp_uv, sp_dx, sp_dy), sp_sample, hex_blend);
      }
    } else {
#ifdef OPAQUE_NO_DISCARD
      sp_sample = (kMobileFast || !kEnableHexTiling) ? texture(spec_map, sp_uv) : textureGrad(spec_map, sp_uv, uv0_dx_quad * draw.tint.xy, uv0_dy_quad * draw.tint.xy);
#else
      sp_sample = textureGrad(spec_map, sp_uv, uv0_dx_quad * draw.tint.xy, uv0_dy_quad * draw.tint.xy);
#endif
    }
    spec_mask = sp_sample.g;
  } else if (!kEnvProbe && spec_slot_is_norm_b && (flags & kFlagNormalMap) != 0u && (flags & kFlagBillboard) == 0u) {
    spec_mask = have_nm_sample ? nm_sample_cached.b : texture(normal_map, v_uv0 * draw.tint.xy).b;
  }

  // TrackSettings.xml TrackLightMapParams (scale, bias & AO floor) default from Frame UBO
  // so ALL _LM/_AO draws (including H_ROAD*_LM and H_BLND3*_LM) honor TrackSettings.xml.
  float lm_scale = frame.track_lightmap_params.x > 0.01 ? frame.track_lightmap_params.x : 1.4;
  float lm_bias = max(frame.track_lightmap_params.y, 0.0);
  float ao_floor = clamp(frame.track_lightmap_params.z, 0.0, 0.5);
  float refl_strength = 0.0;
  if ((flags & (kFlagLayerC | kFlagRoad | kFlagVertexFade | kFlagWater | kFlagBillboard)) == 0u) {
    vec2 lmp = unpackHalf2x16(floatBitsToUint(draw.params.w));
    if (lmp.y < -0.01 && lmp.y >= -4.5) {
      refl_strength = -lmp.y;
      if ((flags & kFlagLightMap) != 0u && lmp.x > 0.01 && lmp.x <= 6.0) lm_scale = lmp.x;
    } else if ((flags & kFlagLightMap) != 0u && lmp.x > 0.01 && lmp.x <= 6.0) {
      lm_scale = lmp.x;
      if (lmp.y >= 0.0 && lmp.y <= 0.5) ao_floor = lmp.y;
    }
  }

  // FH1 terrain/world AO at TEXCOORD2 (v_uv2, separate from Splat uv1): ao_floor + (1 - ao_floor) * AO.g.
  float ao = 1.0;
  if ((flags & kFlagAoMap) != 0u && (flags & kFlagBillboard) == 0u) {
    ao = ao_floor + (1.0 - ao_floor) * texture(ao_map, v_uv2).g;
  }

  float ndl = max(dot(n, sun), 0.0);
  float raw_shade = 1.0;
  bool is_bb_shadow = (flags & kFlagBillboard) != 0u;
  bool is_flag_cloth = (blend != kCoverage) && ((flags & kFlagAnimFlag) != 0u) && ((flags & kFlagGrass) == 0u);
  bool is_foliage_mat = ((wmf & kWmfFoliage) != 0u) || ((flags & kFlagGrass) != 0u);
  // Retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD PS [4]/[5] has no shadow-map sampler and VS [0] uses smoothstep half-Lambert.
  bool is_3d_tree = is_foliage_mat && !is_bb_shadow && !is_flag_cloth && (blend == kCoverage);
  bool is_fol_soft = is_bb_shadow || ((flags & kFlagAnimFlag) != 0u) || is_foliage_mat;
  highp float sh_dist_lim = (kMobileFast && !kThreeCascades && frame.shadow.w <= 1.5) ? 240.0 : 420.0;
  if (!is_3d_tree && shadow_scale > 0.001 && (is_bb_shadow || ndl > 0.0) &&
      (!kMobileFast || kThreeCascades || eye_dist < sh_dist_lim)) {
    // Tree billboard cards, alpha-cutout foliage (world_coverage_, kWorldPassMode == 2), and
    // wind-animated flags (offset along sun/up so waving cloth never self-shadows its static CSM plane)
    // use 1-tap hardware bilinear compare; solid world opaque geometry uses full 4-tap PCF.
    vec3 sh_pos = is_flag_cloth ? (v_position + up * 0.35 + sun * 0.25) : v_position;
    float s_val = sun_shadow(sh_pos, (is_bb_shadow || is_flag_cloth) ? up : n_geom,
                             !is_bb_shadow && !is_flag_cloth && blend != kCoverage,
                             (kWorldPassMode == 2) || (blend == kCoverage) || is_bb_shadow || is_flag_cloth ||
                                 (kMobileFast && eye_dist > 24.0));
    raw_shade = is_flag_cloth ? mix(0.62, 1.0, s_val) : s_val;
  }
  mediump float shade = mix(1.0, raw_shade, shadow_scale);
  mediump float ibl_amb = frame.sun_color.w >= 0.0 ? max(frame.car_light_top.w, 0.01) : 1.0;
  // Q110 daylight/night luma parity: pure hemisphere ambient (props use 0.7*sky + 0.3*ground;
  // terrain/roads interpolate ground->sky by normal up-dot) with cast-shadow grounding.
  bool is_prop_pix = (flags & (kFlagLodNear | kFlagLodFar | kFlagLodOne)) != 0u && (flags & kFlagBillboard) == 0u;
  bool is_veg_pix = (is_fol_soft || is_foliage_mat) && !is_flag_cloth;
  mediump vec3 hemi_amb = (is_veg_pix
                               ? (0.64 * sky_col + 0.36 * gnd_col)
                               : ((is_prop_pix || is_flag_cloth)
                                      ? (0.72 * sky_col + 0.28 * gnd_col)
                                      : mix(gnd_col, sky_col, 0.5 + 0.5 * dot(n, up))));
  mediump float night_amb_w = clamp(frame.sky_color.w, 0.0, 1.0);
  // World night Light_Map (slot 7): sums into diffuse irradiance BEFORE multiplying by albedo.
  // c3.w (emissive_force) encoded in fractional part of draw.params.z enables daytime interior/sign glow.
  float emissive_force = clamp((draw.params.z - floor(draw.params.z + 0.01)) / 0.45, 0.0, 1.0);
  bool has_lm = (flags & kFlagLightMap) != 0u;
  bool has_em = (flags & kFlagEmissiveMap) != 0u;
  mediump vec3 lm_irrad = vec3(0.0);
  if (has_lm) {
    float lm_gain = max(frame.sky_color.w, emissive_force);
    if (lm_gain > 0.002) {
      lm_irrad = max(sample_light_map_clamp(v_uv2).rgb * lm_scale + vec3(lm_bias), vec3(0.0)) * lm_gain;
    }
  }
  // Opaque H_BLND* / H_ROAD* / non-decal H_VBLND* and H_VBLND_*_OPAC* preserve authored COLOR0.a^2 darkening
  // (verified H_VBLND_NORM_MASK_OPAC_BIAS_LM[#4] r5.w*r5.w and Festival plaza / Dam decks).
  bool is_terrain_or_road = ((blend == kOpaque) &&
                             ((flags & (kFlagSplat | kFlagRoad | kFlagVertexBlend)) != 0u) &&
                             ((flags & (kFlagVertexFade | kFlagBillboard | kFlagWater | kFlagVertexLit | kFlagAnimFlag)) == 0u)) ||
                            ((wmf & kWmfVblndOpac) != 0u);
  float vcol_a_dark = (is_terrain_or_road && v_colour.a < 0.995) ? (v_colour.a * v_colour.a) : 1.0;
  mediump vec3 albedo_shaded = t.rgb * vcol_a_dark;
  // Retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD VS [0]: smoothstep half-Lambert wrap s = h*h*(3 - 2*h), h = saturate(0.5 + 0.5*dot(N,L)).
  bool is_driver_pix = (flags & kFlagDriver) != 0u;
  mediump float tree_h = clamp(0.5 + 0.5 * dot(n, sun), 0.0, 1.0);
  mediump float tree_wrap = tree_h * tree_h * (3.0 - 2.0 * tree_h);
  mediump float ndl_eff = is_flag_cloth ? max(abs(dot(n, sun)), 0.42) : (is_3d_tree ? tree_wrap : ndl);
  mediump float shade_eff = is_flag_cloth ? mix(1.0, shade, 0.75) : shade;
  mediump float cloth_day_w = is_flag_cloth ? (smoothstep(-0.02, 0.18, dot(up, sun)) * (1.0 - night_amb_w)) : 0.0;
  mediump vec3 light = (sun_col * ndl_eff * shade_eff + hemi_amb) * ao + lm_irrad;
  if (is_driver_pix) {
    // draw.params.z < 0.5: cockpit hands (DriverHands/DiffNormSpec.fxobj).
    // draw.params.z >= 0.5: exterior seated driver (CCarDriverModel PS#12, Draw #1736:
    // closed_cab=1 -> DriverAmbient 0.015 + roof_occ 1-saturate(N.y) + dir_scale 0.80;
    // open_cab=2 -> DriverOpenAmbient 0.035; zero shadow floor min(saturate((sh-0.3)/0.7), sh)).
    if (draw.params.z >= 0.5) {
      bool closed_cab = (draw.params.z < 1.5);
      mediump float drv_amb_c = closed_cab ? 0.015 : 0.035;
      mediump float roof_occ = closed_cab ? (1.0 - clamp(dot(n, up), 0.0, 1.0)) : 1.0;
      mediump float dir_scale = closed_cab ? 0.80 : 1.0;
      mediump float drv_sh = min(clamp((shade - 0.30) / 0.70, 0.0, 1.0), shade);
      light = (sun_col * ndl * dir_scale * drv_sh + vec3(drv_amb_c * (1.0 - 0.85 * night_amb_w))) * roof_occ;
    } else {
      mediump float drv_sh = mix(0.43, 1.0, shade);
      mediump float drv_wrap = clamp((dot(n, sun) + 0.20) / 1.20, 0.0, 1.0);
      mediump float drv_sss = smoothstep(0.0, 0.30, drv_wrap) * (1.0 - smoothstep(0.30, 0.85, drv_wrap));
      mediump vec3 drv_amb = max(hemi_amb, vec3(0.035) * (1.0 - 0.85 * night_amb_w));
      light = (sun_col * 0.80 * drv_sh) * (vec3(drv_wrap) + drv_sss * vec3(0.15, 0.0, 0.0)) + drv_amb;
    }
  }
  mediump vec3 colour = albedo_shaded * light * draw.up.w;
  if (cloth_day_w > 0.01) {
    mediump float v_back = clamp(dot(view, -sun), 0.0, 1.0);
    mediump float v_bs = kMobileFast ? (v_back * v_back) : pow(v_back, 1.8);
    mediump float v_wrap = clamp(dot(-n, sun) * 0.5 + 0.5, 0.0, 1.0);
    colour += albedo_shaded * vec3(1.05, 1.02, 0.98) * sun_col * (v_bs * 0.58 + v_wrap * 0.42) * mix(0.60, 1.0, shade) *
              (0.52 * cloth_day_w) * ao * draw.up.w;
  }

  // Per-material Blinn-Phong sun specular: H_ROAD asphalt glossiness & SpecularMap modulation,
  // preserving distinct Layer B/C roughness/specular contrast on H_ROAD_DIFF2/3 and H_BLND2/3.
  // Only evaluate road/refl/terrain specular helpers inside their respective guards (zero wasted
  // divisions or sqrt on matte rocks, buildings, foliage, and billboards).
  float surf_gloss = 0.0;
  float road_layer_spec = 0.0;
  float road_layer_gloss = 1.0;
  bool is_road_pix = (kWorldPassMode != 2) && (flags & kFlagRoad) != 0u && (flags & kFlagBillboard) == 0u;
  if (is_road_pix) {
    float road_edge_fade = (blend == kAlpha) ? (1.0 - clamp(v_colour.b, 0.0, 1.0)) : 1.0;
    if ((wmf & kWmfHasC5Spec) != 0u) {
      float s_ab = mix(layer_a_luma * wmat.c5.x, layer_b_luma * wmat.c5.y, layer_b_w);
      float s_abc = mix(s_ab, layer_c_luma * wmat.c5.z, layer_c_w);
      road_layer_spec = clamp(s_abc * 0.55, 0.0, 2.0) * road_edge_fade;
      road_layer_gloss = mix(1.0, 0.60, layer_b_w) * mix(1.0, 0.40, layer_c_w);
    } else {
      road_layer_spec = mix(1.0, 0.56, layer_b_w) * mix(1.0, 0.36, layer_c_w) * road_edge_fade;
      road_layer_gloss = mix(1.0, 0.50, layer_b_w) * mix(1.0, 0.32, layer_c_w);
    }
    if (kEnableSsr) surf_gloss = clamp((0.06 + 0.14 * spec_mask) * road_spec_mod * road_layer_spec, 0.02, 0.22);
  }
  float refl_mask = 0.0;
  if ((kWorldPassMode != 2) && refl_strength > 0.01 && (flags & kFlagBillboard) == 0u) {
    // Retail FH1 H_DIFF_SPEC_REFL_*: SpecularMap.g splits strictly at 0.5 (<=0.5 matte siding/pillars, >0.5 glass windows).
    refl_mask = clamp((spec_mask - 0.5) * 2.0, 0.0, 1.0);
    if (refl_mask > 0.005) {
      if (kEnableSsr && !is_road_pix) surf_gloss = clamp(0.32 + 0.36 * refl_mask, 0.30, 0.68);
      float nv_r = clamp(dot(n, view), 0.0, 1.0);
      vec3 r_dir = reflect(-view, n);
      float r_up = dot(r_dir, up);
      if (r_up < 0.04) r_dir = normalize(r_dir + up * (0.04 - r_up));
      float refl_mip = clamp(mix(2.5, 1.2, clamp(refl_strength * 0.45, 0.0, 1.0)) + float(geom_spec_var) * 8.0, 0.0, 5.0);
      vec3 env_refl = (frame.shadow_far_bias.z > 0.5 && (!kMobileFast || eye_dist < 120.0))
                          ? sanitize_hdr(textureLod(environment, render_to_game_dir(r_dir), refl_mip).rgb, 32.0)
                          : mix(gnd_col, sky_col, smoothstep(-0.08, 0.35, dot(r_dir, up))) * ibl_amb;
      float up_fac = clamp(dot(n, up) * 0.5 + 0.5, 0.0, 1.0);
      vec3 bounce_floor = mix(gnd_col, sky_col, 0.25 + 0.55 * up_fac) * ibl_amb * 0.72;
      env_refl = max(env_refl, bounce_floor);
      mediump float omv_r = 1.0 - nv_r;
      mediump float fres_refl = (0.15 + 0.65 * (omv_r * omv_r * omv_r)) * refl_mask *
                                clamp(refl_strength * 0.42, 0.12, 0.85);
      mediump vec3 satin_sheen = hemi_amb * (0.06 + 0.06 * up_fac) * refl_mask;
      colour += (env_refl * fres_refl + satin_sheen * ao) * draw.up.w;
    }
  }
  if (ndl > 0.0 && (flags & kFlagBillboard) == 0u) {
    highp vec3 n_hp = n;
    highp vec3 v_hp = view;
    highp vec3 s_hp = sun;
    highp vec3 h_v = safe_half_vec(v_hp, s_hp);
    highp float nv_s = clamp(dot(n_hp, v_hp), 0.0, 1.0);
    highp float omv_s = 1.0 - nv_s;
    highp float omv_s2 = omv_s * omv_s;
    if (is_road_pix) {
      highp float road_spec_scale = frame.track_road_rotor.x > 0.01 ? frame.track_road_rotor.x : 0.60;
      highp float road_gloss = frame.track_road_rotor.y >= 4.0 ? frame.track_road_rotor.y : 24.0;
      if ((flags & (kFlagLayerC | kFlagVertexFade)) == 0u) {
        vec2 rp = unpackHalf2x16(floatBitsToUint(draw.params.w));
        if (rp.x > 0.01 && rp.x <= 4.0 && rp.y >= 4.0 && rp.y <= 256.0) {
          road_spec_scale = rp.x;
          road_gloss = rp.y;
        }
      }
      road_spec_scale *= clamp(frame.track_road_rotor.z, 0.1, 3.0);
      // Geometric crease specular AA suppresses 1-pixel road-edge/crest starlights without
      // crushing flat sunlit Colorado asphalt golden sheen.
      highp vec3 dn_dx = dFdx(n_hp);
      highp vec3 dn_dy = dFdy(n_hp);
      highp float nm_spec_var = clamp(dot(dn_dx, dn_dx) + dot(dn_dy, dn_dy), 0.0, 1.0);
      highp float road_spec_var = max(geom_spec_var, nm_spec_var * 0.35);
      highp float aa_gloss_cap = mix(kMobileFast ? 52.0 : 68.0, 18.0, clamp(eye_dist / 100.0, 0.0, 1.0));
      highp float eff_gloss_raw = min(max(road_gloss * road_layer_gloss, 6.0), aa_gloss_cap);
      highp float eff_gloss = spec_aa_power(eff_gloss_raw, road_spec_var);
      highp float road_aa_e = clamp((eff_gloss + 2.0) / (eff_gloss_raw + 2.0), 0.42, 1.0);
      highp float fres_r = 0.06 + 0.44 * (kMobileFast ? (omv_s2 * omv_s) : pow(omv_s, 3.4));
      highp float nh_r = clamp(dot(n_hp, h_v), 0.0, 1.0);
      highp float nh_r2 = nh_r * nh_r;
      highp float road_sun_vis = smoothstep(0.0, 0.14, ndl) * mix(0.58, 1.0, ndl);
      highp float broad_spec = kMobileFast ? (nh_r2 * nh_r2) : safe_spec_pow(nh_r, max(eff_gloss * 0.22, 4.2));
      // Drive seam suppression strictly from geometric curvature (not normal-map grain) so flat
      // sunlit asphalt retains full golden specular sheen while sharp road edges stay firefly-free.
      highp float seam_damp = 1.0 - 0.78 * smoothstep(0.05, 0.28, geom_spec_var);
      highp float road_spec_m =
          has_real_spec ? spec_mask : (((wmf & (kWmfRoadModulate | kWmfFm3RoadModulate)) != 0u) ? 0.65 : 0.45);
      highp float spec_r = (safe_spec_pow(nh_r, eff_gloss) * (0.78 * road_aa_e * seam_damp) + broad_spec * 0.18) *
                           (road_spec_scale / 0.72) * road_layer_spec * fres_r * road_spec_m * road_spec_mod *
                           road_sun_vis * shade;
      highp float spec_cap = kMobileFast ? 1.50 : 2.00;
      spec_r = spec_r / (1.0 + spec_r / spec_cap);
      colour += sun_col * float(spec_r) * draw.up.w;
    } else if ((kWorldPassMode != 2) && refl_strength > 0.01) {
      highp float nh_g = clamp(dot(n_hp, h_v), 0.0, 1.0);
      highp float fres_g = 0.14 + 0.48 * (omv_s2 * omv_s);
      highp float p36_aa = spec_aa_power(36.0, geom_spec_var);
      highp float p36_e = clamp((p36_aa + 2.0) / 38.0, 0.35, 1.0);
      highp float spec_g = (safe_spec_pow(nh_g, 6.5) * 0.42 + safe_spec_pow(nh_g, p36_aa) * (0.48 * p36_e)) *
                           fres_g * refl_mask * ndl * shade;
      colour += sun_col * float(spec_g) * draw.up.w;
    } else if (has_real_spec || (wmf & kWmfHasC5Spec) != 0u) {
      float terrain_spec_m = has_real_spec ? spec_mask : 1.0;
      float terrain_layer_spec;
      if ((wmf & kWmfHasC5Spec) != 0u) {
        float s_ab = mix(layer_a_luma * wmat.c5.x, layer_b_luma * wmat.c5.y, layer_b_w);
        float s_abc = mix(s_ab, layer_c_luma * wmat.c5.z, layer_c_w);
        terrain_layer_spec = max(0.0, 0.1 * s_abc);
      } else {
        terrain_layer_spec = mix(1.0, 0.50, layer_b_w) * mix(1.0, 0.36, layer_c_w);
      }
      float terrain_layer_gloss =
          ((wmf & kWmfHasC5Spec) != 0u) ? 20.0 : mix(14.0, 8.0, clamp(layer_b_w * 0.72 + layer_c_w * 0.88, 0.0, 1.0));
      highp float terrain_gloss_aa = spec_aa_power(terrain_layer_gloss, geom_spec_var);
      if (kEnableSsr) surf_gloss = clamp((0.05 + 0.08 * terrain_spec_m) * terrain_layer_spec, 0.0, 0.13);
      highp float fres = 0.03 + 0.12 * (omv_s2 * omv_s2);
      highp float spec = safe_spec_pow(dot(n_hp, h_v), terrain_gloss_aa) *
                         (((wmf & kWmfHasC5Spec) != 0u) ? (terrain_layer_spec * 8.0) : (fres * terrain_spec_m * terrain_layer_spec * 0.22)) *
                         ndl * shade;
      colour += sun_col * float(spec) * draw.up.w;
    }
  }

  // Exact retail TU4 projected vehicle road headlights (verified embedded deferred PS + H_VBLND_DECAL_MASK_BIAS_LM):
  // up to 8 nearest merged projectors, smoothstep falloff 1-(3t^2-2t^3), near_fade = sat(L.z - 1.5), N dot L facing.
  int hl_cap = kMobileFast ? ((kWorldPassMode == 2) ? 2 : 4) : 8;
  int hl_count = min(int(headlights.count_night.x + 0.5), hl_cap);
  mediump float hl_night = headlights.count_night.y;
  highp float hl_max_dist = (kWorldPassMode == 2) ? 42.0 : 75.0;
  if (!kEnvProbe && !kWorldDayOnly && hl_count > 0 && hl_night > (kMobileFast ? 0.02 : 0.004) &&
      (!kMobileFast || (eye_dist < hl_max_dist && ((flags & kFlagBillboard) == 0u)))) {
    mediump vec3 hl_sum = vec3(0.0);
    for (int i = 0; i < hl_count; ++i) {
      highp vec3 origin = headlights.beams[i].origin_range.xyz;
      highp float range = headlights.beams[i].origin_range.w;
      highp vec3 to_p = v_position - origin;
      highp float d2 = dot(to_p, to_p);
      if (d2 >= range * range || d2 < 0.04) continue;
      highp vec3 bdir = headlights.beams[i].dir_power.xyz;
      highp float fwd_dot = dot(to_p, bdir);
      float near_fade = clamp(float(fwd_dot - 1.5), 0.0, 1.0);
      if (near_fade <= 0.001) continue;
      highp vec4 c = headlights.beams[i].proj * vec4(v_position, 1.0);
      if (c.w <= 0.05) continue;
      highp vec2 buv = c.xy / c.w * 0.5 + 0.5;
      if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) continue;
      vec3 ck = texture(headlight_cookie, buv).rgb;
      highp float dist = sqrt(d2);
      float t_r = clamp(float(dist / range), 0.0, 1.0);
      float att = 1.0 - t_r * t_r * (3.0 - 2.0 * t_r);
      // Retail HeadLightParams1 sits +2.0 m above car origin (~+1.42 m above headlamp lens) for road N.L.
      highp vec3 to_hl_n = (origin + up * 1.42) - v_position;
      float facing = clamp(dot(n, vec3(normalize(to_hl_n))), 0.0, 1.0);
      vec3 beam_l = min(ck * headlights.beams[i].color.rgb * (att * near_fade * headlights.beams[i].dir_power.w), vec3(4.0));
      hl_sum += beam_l * facing;
    }
    colour += albedo_shaded * hl_sum * hl_night * draw.up.w;
  }

  // Dynamic vehicle point lights (brake, reverse, backfire spill) on nearby roads, walls & tunnels (WLD-07).
  int dyn_cap = kMobileFast ? 2 : 6;
  int dyn_count = clamp(int(frame.dyn_light_meta.x + 0.5), 0, dyn_cap);
  if (!kEnvProbe && !kWorldDayOnly && dyn_count > 0 && (flags & kFlagBillboard) == 0u) {
    mediump vec3 dyn_diff = vec3(0.0);
    mediump vec3 dyn_spec = vec3(0.0);
    mediump float w_spec_pow = is_road_pix ? 24.0 : 14.0;
    mediump float w_spec_gain =
        is_road_pix ? (0.28 * road_layer_spec * road_spec_mod * spec_mask)
                    : (refl_strength > 0.01 ? (0.35 * refl_mask) : (has_real_spec ? (0.12 * spec_mask) : 0.0));
    mediump float day_sun_w = (frame.ground_color.w >= -0.5 ? 1.0 : 0.0) *
                              smoothstep(0.06, 0.30, dot(up, sun)) *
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
      mediump float att = (win * win) / float(1.0 + 0.016 * d2);
      mediump vec3 raw_lc = frame.dyn_light_col[i].rgb;
      bool is_red_brake = (raw_lc.r > raw_lc.g * 4.5) && (raw_lc.r > raw_lc.b * 6.0);
      mediump float dyn_day_atten = is_red_brake ? mix(1.0, 0.05, day_sun_w) : mix(1.0, 0.65, day_sun_w);
      mediump vec3 lcol = raw_lc * (att * dyn_day_atten);
      dyn_diff += lcol * ndl_l;
      if (!kMobileFast && w_spec_gain > 0.005) {
        vec3 H_l = safe_half_vec(L, view);
        mediump float nh_l = clamp(dot(n, H_l), 0.0, 1.0);
        mediump float spec_s = max(frame.dyn_light_col[i].w, 0.0);
        dyn_spec += lcol * float(safe_spec_pow(nh_l, w_spec_pow)) * (w_spec_gain * ndl_l * spec_s);
      }
    }
    colour += (albedo_shaded * dyn_diff + dyn_spec) * ao * draw.up.w;
  }

  // Staggered dusk/dawn self-emissive EmissiveMapSampler (slot 3; lit windows & neon signs).
  // Dual _EMIS + _LM building props read EmissiveMap from layer_c while Light_Map summed pre-albedo above.
  if (has_em) {
    float lit_flag = smoothstep(v_emissive_thresh - 0.04, v_emissive_thresh + 0.04, frame.sky_color.w);
    float em_gain = max(lit_flag, emissive_force);
    if (em_gain > 0.002) {
      highp vec2 em_uv = v_uv0 * draw.tint.xy;
      vec3 em = has_lm ? texture(layer_c, em_uv).rgb : texture(light_map, em_uv).rgb;
      colour += em * em_gain * (4.10 * frame.mat_water_shallow.w) * draw.up.w;
    }
  } else if (refl_mask > 0.01 && frame.sky_color.w > 0.12) {
    // Retail SpecularMap.g dusk/night warm interior window glow on reflective buildings.
    float win_lit = smoothstep(v_emissive_thresh - 0.05, v_emissive_thresh + 0.05, frame.sky_color.w);
    colour += vec3(0.98, 0.66, 0.36) * (refl_mask * refl_mask * win_lit * 3.10 * frame.mat_water_shallow.w) * draw.up.w;
  }

  // The hub rooms' interiors (day_night_post -1; Q222, decoded H_INT_*
  // pixel shaders): no sun, the light baked in the Light_Map at TEXCOORD2
  // over the AO's green channel lifting the room's LightAmbient,
  // albedo x c0.z x (LM + (AO + 0.05) x ambient); the emissive surfaces add
  // their EmissiveMap (at the diffuse's UV) x c0.z. params.w holds (c0.z,
  // c2.x); the cube reflection (c2.x, lit by the absent sun and the
  // ambient) is left out. H_INT_ROAD (the paint shop's floor) lifts by a
  // sky / ground hemisphere instead; both take the frame's ambient here.
  if (!kWorldDayOnly && (kWorldPassMode != 2) && frame.ground_color.w < -0.5 && (has_lm || has_em)) {
    vec2 ip = unpackHalf2x16(floatBitsToUint(draw.params.w));
    vec3 amb = frame.ambient_color.rgb;
    if (has_lm) {
      float ao_i = (flags & kFlagAoMap) != 0u ? texture(ao_map, v_uv2).g : 1.0;
      colour = t.rgb * ip.x * (sample_light_map_clamp(v_uv2).rgb + (ao_i + 0.05) * amb);
      if (has_em) colour += texture(layer_c, v_uv0 * draw.tint.xy).rgb * ip.x;
    } else {
      colour = t.rgb * ip.x * amb + texture(light_map, v_uv0 * draw.tint.xy).rgb * ip.x;
    }
    colour *= draw.up.w;
  }

  if (frame.track_crowd_light.w > 0.5 && blend == kOpaque && flags == (kFlagTextured | kFlagLightMap) &&
      abs(draw.params.w - 1.0) < 0.001) {
    mediump float crowd_u = clamp(0.5 + 0.5 * dot(n, up), 0.0, 1.0);
    mediump vec3 c_dark = clamp(frame.track_crowd_dark.rgb, vec3(0.20), vec3(1.5));
    mediump vec3 c_light = clamp(frame.track_crowd_light.rgb, vec3(0.50), vec3(2.0));
    mediump vec3 c_def = mix(vec3(0.501, 0.521, 0.541), vec3(1.5, 1.5, 1.5), crowd_u);
    colour *= clamp(mix(c_dark, c_light, crowd_u) / max(c_def, vec3(0.1)), vec3(0.55), vec3(1.55));
  }

  colour = apply_haze_dir(colour, eye_dist, -view, up, sun);

  float alpha = 1.0;
#ifndef OPAQUE_NO_DISCARD
  if (kWorldPassMode == 2 || (kWorldPassMode == 3 && blend == kCoverage)) {
    alpha = a2c_alpha;
  } else if ((kWorldPassMode == 3 || kWorldPassMode == 5) && blend == kAlpha) {
    // Retail H_VBLND_DECAL* vs H_VBLND_*_OPAC* (verified .fxobj microcode):
    if ((flags & kFlagVertexFade) != 0u && (flags & kFlagAuxSplat) != 0u && (wmf & kWmfDecalNoise) != 0u) {
      vec2 c4 = unpackHalf2x16(floatBitsToUint(draw.params.w));
      vec4 mask_s = texture(splat_map, v_uv0 * draw.tint.zw);
      if ((wmf & kWmfVblndOpac) != 0u) {
        // Exact H_VBLND_NORM_MASK_OPAC_BIAS_LM[#4]: 1 - sat(0.5 + (COLOR0.r - 0.5)*c4.x + (Noise.r - 0.5)*c4.y).
        float fade = (c4.y < 0.0)
                         ? (1.0 - clamp(v_colour.r, 0.0, 1.0)) * ((mask_s.a < 0.99) ? mask_s.a : mask_s.r)
                         : (1.0 - clamp(0.5 + (v_colour.r - 0.5) * c4.x + (mask_s.r - 0.5) * c4.y, 0.0, 1.0));
        alpha = t.a * fade;
      } else if (c4.y < 0.0) {
        float mask_val = (mask_s.a < 0.99) ? mask_s.a : mask_s.r;
        alpha = t.a * mask_val * clamp(v_colour.a, 0.0, 1.0);
      } else {
        // Exact H_VBLND_DECAL_MASK_BIAS_LM[#4]: sat(0.5 + (COLOR0.a - 0.5)*c4.x - (Noise.r - 0.5)*c4.y).
        float fade = clamp(0.5 + (v_colour.a - 0.5) * c4.x - (mask_s.r - 0.5) * c4.y, 0.0, 1.0);
        alpha = t.a * fade;
      }
    } else if ((flags & kFlagVertexFade) != 0u) {
      vec2 c4 = unpackHalf2x16(floatBitsToUint(draw.params.w));
      float gain = (abs(c4.x) > 1e-4) ? c4.x : 1.0;
      float fade = ((wmf & kWmfVblndOpac) != 0u)
                       ? (1.0 - clamp(0.5 + (v_colour.r - 0.5) * gain, 0.0, 1.0))
                       : clamp(0.5 + (v_colour.a - 0.5) * gain, 0.0, 1.0);
      alpha = t.a * fade;
    } else if ((flags & kFlagRoad) != 0u) {
      // H_ROAD_*_BLEND_* shoulder skirts fade by (1 - COLOR0.b) * (1 - smoothstep(100, 200, eye_dist)),
      // with raw uninverted COLOR0.b preserved by world.cpp (B=0 at opaque shoulder seam, B=1 at outer edge).
      alpha = (1.0 - clamp(v_colour.b, 0.0, 1.0)) * (1.0 - smoothstep(100.0, 200.0, float(eye_dist)));
    } else if ((flags & kFlagVertexLit) != 0u) {
      // kFlagVertexLit already stores v_colour.a in t.a; do not square alpha.
      alpha = clamp(t.a, 0.0, 1.0);
    } else {
      alpha = t.a * v_colour.a;
    }
  }
#endif
  vec3 encoded = out_rgb(colour);
  // Blended draws are premultiplied (ONE, ONE_MINUS_SRC_ALPHA); opaque HDR encodes surface gloss in .a for Hi-Z SSR.
  if (blend == kAlpha) {
    out_color = vec4(encoded * alpha, alpha);
  } else if (blend == kOpaque && kLinearOut) {
    out_color = vec4(encoded, surf_gloss);
  } else {
    out_color = vec4(encoded, alpha);
  }
#ifndef OPAQUE_NO_DISCARD
  }  // !kAdditive
  }  // !kFlagWater
  }  // !kFlagUnlitVertexColor
#endif
  }  // !kAnimLed
#ifndef OPAQUE_NO_DISCARD
  }  // kWorldPassMode != 4
  }  // !kFlagSky
#endif
}
