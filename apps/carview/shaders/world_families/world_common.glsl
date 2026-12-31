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
layout(set = 0, binding = 11) uniform sampler2DArray shadow_depth_raw;
struct WorldMaterialGpu {
  highp vec4 c0, c1, c2, c3, c4, c5, aux;
  uvec4 meta;
};
layout(std430, set = 0, binding = 12) readonly buffer WorldMaterials { WorldMaterialGpu world_materials[]; };
layout(set = 0, binding = 13) uniform samplerCube world_cubemaps[4];
layout(set = 0, binding = 14) uniform sampler2DShadow headlight_shadow_atlas;
layout(set = 0, binding = 15) uniform sampler2D xb1_ssr_prefiltered;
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
  highp mat4 csm3_matrix;      // World CSM cascade 3 (4th cascade)
  highp mat4 pssm_matrix[3];   // Hero Car PSSM cascades 0..2
  Xb1LightGpu lights[64];      // Clustered Forward+ lights
  uint cluster_grid[3072];     // 16*8*24 packed (offset_24b << 8u) | count_8b
  uint cluster_indices[16384]; // Flat index list into lights[]
} fplus;
layout(set = 0, binding = 17) uniform sampler2D xb1_scene_depth;

const uint kWmfSpecIsNormB = 1u << 0u, kWmfSplatGreen = 1u << 1u, kWmfFoliage = 1u << 2u,
           kWmfNm1Only = 1u << 3u, kWmfWaterCube = 1u << 4u, kWmfRoadModulate = 1u << 9u,
           kWmfAddScroll = 1u << 10u, kWmfHasC5Spec = 1u << 11u, kWmfHasRoadC4 = 1u << 12u,
           kWmfRoadBlend = 1u << 13u, kWmfVblndOvly = 1u << 14u, kWmfHasWaterConst = 1u << 15u,
           kWmfHasNormalStr = 1u << 16u, kWmfVblndOpac = 1u << 19u, kWmfWaterNormalB = 1u << 22u,
           kWmfRoadNoise = 1u << 23u, kWmfDecalNoise = 1u << 24u, kWmfFm3RoadModulate = 1u << 25u,
           kWmfFm3RoadDiffSpec3 = 1u << 26u, kWmfFm3TerrBlend = 1u << 27u, kWmfFm3TerrVclr = 1u << 28u,
           kWmfFm3Shldr4ClrMask = 1u << 29u, kWmfFm3BarrOvrly = 1u << 30u, kWmfTreeNoAnimShadow = 1u << 31u;
const uint kWmfHiFm4HdriLogLuv = 1u << 0u, kWmfHiFm4Circuit = 1u << 1u,
           kWmfHiFm4ProjLightmap = 1u << 2u, kWmfHiFm4DynamicCubeLogLuv = 1u << 3u,
           kWmfHiSumoVblnd3 = 1u << 4u, kWmfHiSumoModulate2x = 1u << 5u,
           kWmfHiSumoLayerBUv1 = 1u << 6u, kWmfHiSumoLayerCUv1 = 1u << 7u,
           kWmfHiSumoModUv1 = 1u << 8u, kWmfHiFm3RoadOpac = 1u << 9u, kWmfHiFm3RdlineBlnd = 1u << 10u,
           kWmfHiSeaAnim = 1u << 11u, kWmfHiSeaAnimFoam = 1u << 12u,
           kWmfHiFm3RdedgLow3 = 1u << 13u, kWmfHiFm3ShldrDiffSpec1 = 1u << 14u,
           kWmfHiFm3RdedgBump4 = 1u << 15u, kWmfHiFm3ShldrVclrMix3 = 1u << 16u,
           kWmfHiFm3BarrWrapSun = 1u << 17u, kWmfHiFm3RoadOvly2 = 1u << 18u,
           kWmfHiFm3RdedgOvly3 = 1u << 19u, kWmfHiFm3OceanAnim = 1u << 20u, kWmfHiFh2TreeTrunkNoShadow = 1u << 21u,
           kWmfHiReflEmissive = 1u << 22u, kWmfHiFm4TintC0C1z = 1u << 23u, kWmfHiFm4RoadVclr1 = 1u << 24u,
           kWmfHiFm4ShldrMul2 = 1u << 25u, kWmfHiFm4TerrVclrMul = 1u << 26u, kWmfHiFm4ShldrSpec6 = 1u << 27u,
           kWmfHiFm4ShldrDeposit5 = 1u << 28u;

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
  highp vec4 count_night;   // x active beam count (0..24), y night_scale (0..1), z time_sec, w shadow_tile_count
  HeadlightBeam beams[24];
  highp mat4 shadow_vp[4];  // 2x2 512x512 D32 headlight spot-shadow atlas matrices (Next-Gen)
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
vec4 sample_albedo_clamp(highp vec2 uv) {
  return texture(sampler2D(textures[nonuniformEXT(g_tex0.x)], world_clamp_sampler), uv);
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
vec4 sample_albedo_clamp(highp vec2 uv) { return texture(albedo, uv); }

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
layout(location = 11) in highp vec3 v_tree_rel;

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
// Guard high-exponent / zero-base pow() in highp so Adreno FP16 mediump never produces NaN/Inf.
highp float safe_pow_hp(highp float base, highp float exp_v) {
  return (base <= 1e-6) ? 0.0 : pow(base, exp_v);
}

vec3 sky_colour(vec3 dir, vec3 up, vec3 sun) {
  float h = dot(dir, up);
  highp float hc = clamp(float(h), 0.0, 1.0);
  highp float toward = max(float(dot(dir, sun)), 0.0);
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
    vec3 sky = mix(tod_horizon, tod_zenith, float(safe_pow_hp(hc, 0.55)));
    // Warm horizon in-scattering only while sun is near or above horizon.
    sky = mix(sky, frame.fog_scatter.rgb, float(safe_pow_hp(toward, 6.0) * (1.0 - hc)) * 0.55 * day_vis);
    sky += frame.sun_color.rgb * float(safe_pow_hp(toward, 64.0) * 0.55 + safe_pow_hp(toward, 900.0) * 5.0) * day_vis;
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
      cloud += frame.sun_color.rgb * float(safe_pow_hp(toward, 8.0)) * 0.30 * day_vis;
      sky = mix(sky, cloud, cover * mix(0.82, 0.52, night_amt));
    }
    return max(sky, vec3(0.0)) * (h < 0.0 ? 0.65 : 1.0);
  }
  vec3 sky = mix(kSkyHorizon, kSkyZenith, float(safe_pow_hp(hc, 0.55)));
  // Haze warms towards the sun, low down.
  sky = mix(sky, vec3(0.80, 0.70, 0.55), float(safe_pow_hp(toward, 6.0) * (1.0 - hc)) * 0.55);
  sky += kSunColour * float(safe_pow_hp(toward, 64.0) * 0.6 + safe_pow_hp(toward, 900.0) * 6.0);
  if (h > 0.02) {  // none lower: the clouds thin out to nothing there
    // A plane 1 unit above: its point along dir, in the up frame.
    vec3 side = normalize(abs(up.y) < 0.9 ? cross(up, vec3(0, 1, 0)) : cross(up, vec3(1, 0, 0)));
    vec3 fwd = cross(side, up);
    vec2 uv = vec2(dot(dir, side), dot(dir, fwd)) / (h + 0.08);
    uv = clamp(uv, vec2(-40.0), vec2(40.0));
    float c = sky_fbm(uv * 1.6);
    float cover = smoothstep(0.48, 0.78, c) * smoothstep(0.02, 0.22, h);
    vec3 cloud = mix(vec3(0.62, 0.65, 0.70), vec3(1.05, 1.0, 0.94), smoothstep(0.5, 0.9, c));
    cloud += kSunColour * float(safe_pow_hp(toward, 8.0)) * 0.35;
    sky = mix(sky, cloud, cover * 0.85);
  }
  return sky * (h < 0.0 ? 0.85 : 1.0);
}

// The drive renders linear HDR for its post chain (post.frag), clipped at
// 4.0 as the game's resolve is; the showroom encodes sRGB here.
layout(constant_id = 0) const bool kLinearOut = false;
layout(constant_id = 1) const bool kWorldReverseZ = false;
layout(constant_id = 2) const bool kMobileFast = false;
layout(constant_id = 3) const bool kEnablePcss = true;
layout(constant_id = 4) const bool kEnableHexTiling = true;
layout(constant_id = 6) const bool kEnvProbe = false;
layout(constant_id = 7) const int kWorldPassMode = 3;  // 0=opaque, 1=dither_opaque, 2=coverage, 3=all/water, 4=billboard, 5=alpha_no_water
layout(constant_id = 12) const bool kWorldDayOnly = false;
layout(constant_id = 13) const bool kWorldFm3Fm4 = true;
layout(constant_id = 14) const bool kWorldNextGen = true;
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

// Distance haze fallback when dynamic ToD is inactive (legacy showroom mode).
vec3 haze_colour(vec3 dir, vec3 up, vec3 sun) {
  highp float hc = clamp(float(dot(dir, up)), 0.0, 1.0);
  vec3 c = mix(kSkyHorizon, kSkyZenith, float(safe_pow_hp(hc, 0.55)));
  highp float toward = max(float(dot(dir, sun)), 0.0);
  return mix(c, vec3(0.80, 0.70, 0.55), float(safe_pow_hp(toward, 6.0) * (1.0 - hc)) * 0.55);
}
mediump float haze_transmittance(highp vec3 position, mediump vec3 up) {
  highp vec3 to = position - frame.eye.xyz;
  highp float d = length(to);
  if (frame.sun_color.w >= 0.0) {
    if (kWorldFm3Fm4 && frame.fog_params.w < -0.5) {
      // Retail FM3 linear-clamped c241 fog: clamp(max((d - c241.x) * c241.y + c241.z, 0), 0, c241.w).
      highp float raw = (d - frame.fog_color.w) * frame.fog_params.x + frame.fog_params.y;
      mediump float fog_amt = clamp(max(raw, 0.0), 0.0, frame.fog_params.z);
      return 1.0 - fog_amt;
    }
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
    if (kWorldFm3Fm4 && frame.fog_params.w < -0.5) {
      // Retail FM3 linear-clamped c241 fog (verified live CrownJewel Draw #618 VS+PS).
      highp float raw = (d - frame.fog_color.w) * frame.fog_params.x + frame.fog_params.y;
      mediump float fog_amt = clamp(max(raw, 0.0), 0.0, frame.fog_params.z);
      return mix(colour, frame.fog_color.rgb, fog_amt);
    }
    highp float fog_start = frame.fog_color.w;
    highp float fog_dens = max(frame.fog_params.x, 0.0);
    mediump float t_dist = exp2(-max(d - fog_start, 0.0) * fog_dens);
    mediump float fog_dist = 1.0 - t_dist;
    highp float world_y = d * dot(view_dir, up) + frame.car_light_bot.w;
    highp float h_span = max(frame.fog_params.z - frame.fog_params.y, 1.0);
    mediump float h_u = clamp((world_y - frame.fog_params.y) / h_span, 0.0, 1.0);
    mediump float h_smooth = h_u * h_u * (3.0 - 2.0 * h_u);
    mediump float fog_amt = clamp(fog_dist * (1.0 - h_smooth * frame.fog_params.w), 0.0, 1.0);
    // Retail WORLD_FOG_VS sun-scatter distance ramp (VS c242.w start, c215.w rampup).
    highp float sc_start = frame.fog_scatter_range.x;
    highp float sc_ramp = max(frame.fog_scatter_range.y, 1.0);
    mediump float sc_dist = clamp((d - sc_start) / sc_ramp, 0.0, 1.0);
    mediump vec3 fog_col = frame.fog_color.rgb;
    if (sc_dist > 0.0 && (!kMobileFast || fog_amt > 0.02)) {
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
mediump vec3 safe_half_vec_mp(mediump vec3 a, mediump vec3 b) {
  mediump vec3 s = a + b;
  mediump float l2 = dot(s, s);
  return l2 > 1e-4 ? s * inversesqrt(l2) : vec3(0.0);
}
highp float safe_spec_pow(highp float x, highp float e) {
  highp float xc = clamp(x, 0.0, 1.0);
  return xc > 1e-4 ? pow(xc, e) : 0.0;
}
mediump float safe_spec_pow_mp(mediump float x, mediump float e) {
  mediump float xc = clamp(x, 0.0, 1.0);
  return xc > 1e-3 ? pow(xc, e) : 0.0;
}
highp float safe_spec_pow_hp(highp float x, highp float e) {
  highp float xc = clamp(x, 0.0, 1.0);
  return xc > 1e-4 ? pow(xc, e) : 0.0;
}

vec3 out_rgb(vec3 c) { return kLinearOut ? sanitize_hdr(c, 64.0) : encode_srgb(sanitize_hdr(c, 64.0)); }

// 2/3-layer 2D array stabilized CSM + Contact-Hardening PCSS (Near 16m, Mid ~56m, Far ~202m)
// with gap-free 9-tap 3x3 Tent PCF on desktop Retail Pure (zero 4-ghost stairstepping)
// and tight 4-tap PCF on mobile.
float sample_cascade_pcf(highp vec4 s, highp float layer, bool is_far) {
  highp vec2 uv = s.xy * 0.5 + 0.5;
  if (!kMobileFast && frame.shadow.w > 1.5) {
    highp float t = frame.shadow.y * (is_far ? 0.65 : 0.85);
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
  if (!is_far && frame.shadow.w > 1.5) {
    highp float t = frame.shadow.y * 0.65;
    highp vec2 uv0 = clamp(uv + vec2(-t, -0.5 * t), vec2(0.0005), vec2(0.9995));
    highp vec2 uv1 = clamp(uv + vec2(0.5 * t, -t), vec2(0.0005), vec2(0.9995));
    highp vec2 uv2 = clamp(uv + vec2(t, 0.5 * t), vec2(0.0005), vec2(0.9995));
    highp vec2 uv3 = clamp(uv + vec2(-0.5 * t, t), vec2(0.0005), vec2(0.9995));
    return 0.25 * (texture(shadow_map, vec4(uv0, layer, s.z)) + texture(shadow_map, vec4(uv1, layer, s.z)) +
                   texture(shadow_map, vec4(uv2, layer, s.z)) + texture(shadow_map, vec4(uv3, layer, s.z)));
  }
  highp vec2 uvc = clamp(uv, vec2(0.0005), vec2(0.9995));
  return texture(shadow_map, vec4(uvc, layer, s.z));
}

const vec2 kVogel8[8] = vec2[8](
    vec2(0.250000, 0.000000), vec2(-0.319290, 0.292496), vec2(0.048872, -0.556877), vec2(0.402444, 0.524918),
    vec2(-0.738535, -0.130636), vec2(0.699605, -0.445031), vec2(-0.234004, 0.870484), vec2(-0.446271, -0.859268));
const vec2 kVogel12[12] = vec2[12](
    vec2(0.204124, 0.000000), vec2(-0.260699, 0.238822), vec2(0.039904, -0.454688), vec2(0.328595, 0.428593),
    vec2(-0.603011, -0.106664), vec2(0.571225, -0.363367), vec2(-0.191064, 0.710747), vec2(-0.364379, -0.701590),
    vec2(0.790557, 0.288710), vec2(-0.822442, 0.339492), vec2(0.396472, -0.847237), vec2(0.292982, 0.934074));
const vec2 kVogel16[16] = vec2[16](
    vec2(0.176777, 0.000000), vec2(-0.225772, 0.206826), vec2(0.034558, -0.393771), vec2(0.284571, 0.371173),
    vec2(-0.522223, -0.092374), vec2(0.494695, -0.314685), vec2(-0.165466, 0.615525), vec2(-0.315561, -0.607594),
    vec2(0.684642, 0.250030), vec2(-0.712256, 0.294009), vec2(0.343355, -0.733729), vec2(0.253730, 0.808932),
    vec2(-0.764746, -0.443186), vec2(0.897134, -0.197232), vec2(-0.547507, 0.778772), vec2(-0.126487, -0.976090));

float sample_cascade_pcss(highp vec4 s, highp float layer, float pcss_mode, float cascade_scale, bool is_far) {
  if (!kEnablePcss || kMobileFast || pcss_mode < 0.5) return sample_cascade_pcf(s, layer, is_far);
  highp vec2 uv = s.xy * 0.5 + 0.5;
  highp float texel = frame.shadow.y;

  // Use smooth fixed Vogel rotation when temporal jitter is disabled (non-temporal upscalers)
  // so PCSS shadows never leave a static per-pixel IGN dirty grain overlay.
  float ang = (frame.phase_b_params.z > 0.0001)
                  ? (6.2831853 * fract(dither_threshold() + frame.phase_b_params.z * 0.61803399))
                  : 0.78539816;
  highp float ca = cos(ang), sa = sin(ang);

  // 1. Blocker search on raw shadow depth (center + 8 precomputed rotated Vogel taps).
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
    highp vec2 vp = kVogel8[i];
    highp vec2 o = vec2(vp.x * ca - vp.y * sa, vp.x * sa + vp.y * ca) * search_uv;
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
  highp vec3 sz = vec3(sm_mat[0].z, sm_mat[1].z, sm_mat[2].z);
  highp float inv_ds2 = dot(sz, sz);
  highp float depth_span_m = inv_ds2 > 1e-12 ? inversesqrt(inv_ds2) : 720.0;
  highp float blocker_dist_m = max(s.z - avg_blocker, 0.0) * depth_span_m;
  highp float max_r = pcss_mode > 1.5 ? 8.5 : 6.0;
  highp float penumbra = clamp(blocker_dist_m * 0.62 * cascade_scale, 0.85, max_r);
  // Lossless uniform-shadow early-exit when every blocker probe inside filter radius is occluded.
  if (blockers == 9 && penumbra <= search_r) return 0.0;
  highp float filter_uv = texel * penumbra;

  // 3. Variable-radius precomputed Vogel PCF (12-tap High / 16-tap Ultra, 0 loop transcendentals).
  float lit = 0.0;
  if (pcss_mode > 1.5) {
    for (int i = 0; i < 16; ++i) {
      highp vec2 vp = kVogel16[i];
      highp vec2 o = vec2(vp.x * ca - vp.y * sa, vp.x * sa + vp.y * ca) * filter_uv;
      highp vec2 suv = clamp(uv + o, vec2(0.0005), vec2(0.9995));
      lit += texture(shadow_map, vec4(suv, layer, s.z));
    }
    return lit * 0.0625;
  }
  for (int i = 0; i < 12; ++i) {
    highp vec2 vp = kVogel12[i];
    highp vec2 o = vec2(vp.x * ca - vp.y * sa, vp.x * sa + vp.y * ca) * filter_uv;
    highp vec2 suv = clamp(uv + o, vec2(0.0005), vec2(0.9995));
    lit += texture(shadow_map, vec4(suv, layer, s.z));
  }
  return lit * (1.0 / 12.0);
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

float sun_shadow_fast_1tap(highp vec3 p, mediump vec3 n, bool fast_1tap) {
  if (frame.shadow.x < 0.5) return 1.0;
  highp vec3 nh = vec3(n);
  highp vec4 sn = frame.shadow_matrix * vec4(p + nh * frame.shadow_bias.x, 1.0);
  highp float edge_n = max(abs(sn.x), abs(sn.y));
  if (edge_n < 1.0 && sn.z > 0.0 && sn.z < 1.0) {
    highp vec2 uv = sn.xy * 0.5 + 0.5;
    float lit;
    if (fast_1tap) {
      lit = texture(shadow_map, vec4(clamp(uv, vec2(0.0005), vec2(0.9995)), 0.0, sn.z));
    } else {
      highp float t = frame.shadow.y * 0.95;
      lit = 0.25 * (texture(shadow_map, vec4(clamp(uv + vec2(-t, -0.5 * t), vec2(0.0005), vec2(0.9995)), 0.0, sn.z)) +
                    texture(shadow_map, vec4(clamp(uv + vec2(0.5 * t, -t), vec2(0.0005), vec2(0.9995)), 0.0, sn.z)) +
                    texture(shadow_map, vec4(clamp(uv + vec2(t, 0.5 * t), vec2(0.0005), vec2(0.9995)), 0.0, sn.z)) +
                    texture(shadow_map, vec4(clamp(uv + vec2(-0.5 * t, t), vec2(0.0005), vec2(0.9995)), 0.0, sn.z)));
    }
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

// FH2 Xbox One 16-tap gather4_c tent PCF: (1-fx, 1, 1, fx) x (1-fy, 1, 1, fy) * (1/9).
float xb1_sample_csm_tent16(highp vec4 sc, highp float layer, highp float inv_size) {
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

// FH2 Xbox One 4-cascade World CSM + 5% border blend + 16-tap tent PCF (zero cost on Retail Pure).
float sun_shadow_xb1_csm4(highp vec3 p, vec3 n) {
  if (frame.shadow.x < 0.5) return 1.0;
  highp float inv_sz = frame.shadow.y;
  highp float bw = max(fplus.pssm_biases.w, 0.01);
  highp vec3 nh = vec3(n);
  highp float ndl_sh = clamp(dot(n, draw.sun.xyz), 0.0, 1.0);
  highp float slope_k = 1.0 + 1.2 * (1.0 - ndl_sh);

  highp vec4 sc[4];
  sc[0] = frame.shadow_matrix * vec4(p + nh * (frame.shadow_bias.x * slope_k), 1.0);
  sc[1] = frame.shadow_matrix_mid * vec4(p + nh * (frame.shadow_mid_bias.x * slope_k), 1.0);
  sc[2] = frame.shadow_matrix_far * vec4(p + nh * (frame.shadow_far_bias.x * slope_k), 1.0);
  sc[3] = fplus.csm3_matrix * vec4(p + nh * (fplus.shadow_params.z * slope_k), 1.0);

  for (int ci = 0; ci < 4; ++ci) {
    highp vec2 uv = sc[ci].xy * 0.5 + 0.5;
    highp float edge = min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y));
    if (edge > 0.0 && sc[ci].z > 0.0 && sc[ci].z < 1.0) {
      float curr = xb1_sample_csm_tent16(sc[ci], float(ci), inv_sz);
      if (edge < bw) {
        float w_curr = clamp(float(edge / bw), 0.0, 1.0);
        if (ci < 3) {
          highp vec2 nuv = sc[ci + 1].xy * 0.5 + 0.5;
          highp float nedge = min(min(nuv.x, nuv.y), min(1.0 - nuv.x, 1.0 - nuv.y));
          float nxt = (nedge > 0.0 && sc[ci + 1].z > 0.0 && sc[ci + 1].z < 1.0)
                          ? xb1_sample_csm_tent16(sc[ci + 1], float(ci + 1), inv_sz)
                          : 1.0;
          return mix(nxt, curr, w_curr);
        }
        return mix(1.0, curr, w_curr);
      }
      return curr;
    }
  }
  return 1.0;
}

float sun_shadow(highp vec3 p, vec3 n, bool allow_pcss, bool fast_1tap) {
  if (kWorldNextGen && fplus.shadow_params.x > 0.5 && !kMobileFast) {
    return sun_shadow_xb1_csm4(p, n);
  }
  if (kMobileFast && !kThreeCascades) return sun_shadow_fast_1tap(p, n, fast_1tap);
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

