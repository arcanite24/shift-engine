// Shared body of world.vert and world_gpu.vert (GPU_DRIVEN defined by the latter).
// carview: Colorado's render models with their own textures
// (WORLD-MATERIALS, "Minimal recipe"). Positions relative to the scenery's
// origin in the game frame; the push constant's model matrix takes them to
// the frame's space.

// Reversed depth (the drive): the sky sits at 0 rather than 1.
layout(constant_id = 1) const bool kReverseZ = false;
layout(constant_id = 2) const bool kMobileFast = false;
// 0 = main scene/env, 1 = shadow_opaque (depth only), 2 = shadow_cutout (depth + uv0 only)
layout(constant_id = 7) const int kWorldVertMode = 0;
layout(constant_id = 10) const bool kVertOpaqueOnly = false;
layout(constant_id = 11) const bool kVertCutoutOnly = false;

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec4 in_normal;  // snorm, game frame; zero when the layout has none
layout(location = 2) in vec2 in_uv0;     // surface UV, dequantised
layout(location = 3) in vec2 in_uv1;     // lightmap UV
layout(location = 4) in vec4 in_colour;  // vertex colour, unorm RGBA
layout(location = 5) in ivec4 in_centre;  // a prop's origin less the corner, decimetres
layout(location = 6) in vec2 in_uv2;     // TEXCOORD2 lightmap / AO UV (separate from Splat uv1)

layout(set = 0, binding = 0) uniform Frame {
  mat4 view_projection;
  vec4 eye;
  vec4 key_light;
  vec4 fill_light;
  vec4 options;
  vec4 tint_light;
  vec4 reflect_tint;
  mat4 transparent_view_projection;
  vec4 stripe;
  mat4 shadow_matrix;
  vec4 shadow;
  vec4 shadow_bias;
  vec4 world_fade;  // prop LOD distance, its band; the edge fade's start and end
  vec4 drive;
  vec4 sun_color;
  vec4 sky_color;
  vec4 ground_color;
  vec4 fog_color;
  vec4 fog_scatter;
  vec4 fog_params;
  vec4 car_light_top;
  vec4 car_light_bot;
  mat4 shadow_matrix_far;
  vec4 shadow_far_bias;
  vec4 env_basis_x;  // xyz game X in render space, w real_time_sec
  vec4 env_basis_y;  // xyz game Y in render space, w wind_dir_x (TrackSettings WindDirection.x)
  vec4 env_basis_z;  // xyz game Z in render space, w wind_dir_z (TrackSettings WindDirection.z)
  vec4 paint_two_tone;
  vec4 paint_finish;
  vec4 damage_dirt;
  vec4 damage_zones;
  vec4 car_sun_color;
  mat4 shadow_matrix_mid;
  vec4 shadow_mid_bias;
  vec4 phase_b_params;
  vec4 ambient_color;
  vec4 cockpit_mfd;
  vec4 cockpit_mfd_ext;
  vec4 damage_corners;
  vec4 paint_shader_a;
  vec4 paint_shader_b;
  vec4 paint_shader_c;
  vec4 paint_shader_d;
  vec4 region_two_tone[3];
  vec4 region_finish[3];
  vec4 rim_shader;
  vec4 rim_tint_dirt;
  vec4 dyn_light_pos[6];
  vec4 dyn_light_col[6];
  vec4 dyn_light_meta;
  vec4 mat_foliage_water;
  vec4 mat_water_deep;
  vec4 mat_water_shallow;
  vec4 mat_car_scales;
  vec4 track_road_rotor;
  vec4 track_shadow_color;
  vec4 track_light_color;
  vec4 track_dark_color;
  vec4 track_crowd_dark;
  vec4 track_crowd_light;
  vec4 sh_l1_r;
  vec4 sh_l1_g;
  vec4 sh_l1_b;
  vec4 track_lightmap_params;
  vec4 fog_scatter_range;
  vec4 emissive_switch;
  vec4 fm3_road_spec1;
  vec4 fm3_road_spec2;
  vec4 fm3_sky_params;
  vec4 car_lightmap_color;
  vec4 nextgen_flags;
  vec4 nextgen_weather;
  vec4 nextgen_weather2;
  vec4 nextgen_ibl_params;
  vec4 nextgen_world_xz;
  vec4 nextgen_radiosity;
} frame;

struct WorldMaterialGpu {
  vec4 c0, c1, c2, c3, c4, c5, aux;
  uvec4 meta;
};
layout(std430, set = 0, binding = 12) readonly buffer WorldMaterials { WorldMaterialGpu world_materials[]; };

#ifdef GPU_DRIVEN
// The GPU-driven world (world_gpu.cpp): the draw index is the instance (the
// indirect command's firstInstance); the per-draw values come from a table.
// A global stands in for the legacy push block, so the code below is shared.
struct DrawGpu {
  vec4 tint;
  vec4 params;
  uvec4 tex0;
  uvec4 tex1;
  vec4 box_min;
  vec4 box_max;
  uvec4 draw;
  vec4 shift;
};
layout(std430, set = 2, binding = 0) readonly buffer Draws { DrawGpu items[]; };
layout(push_constant) uniform Push {
  mat4 model;
  vec4 sun;
  vec4 up;
  vec4 swap_pad;  // x: swap progress of the draws marked incoming
  vec4 pad;
} push;
struct DrawView {
  mat4 model;
  vec4 sun;
  vec4 up;
  vec4 tint;
  vec4 params;
};
DrawView draw;
layout(location = 6) flat out uint v_draw;
#else
layout(push_constant) uniform Draw {
  mat4 model;
  vec4 sun;     // xyz towards the sun in the frame's space
  vec4 up;      // xyz up in the frame's space, w exposure
  vec4 tint;    // flat colour of an untextured material
  vec4 params;  // x blend mode, y flags, z far-ring level
} draw;
#endif

const uint kFlagSky = 2u, kFlagBillboard = 32u, kFlagLodNear = 128u, kFlagLodFar = 256u, kFlagLodOne = 512u,
           kFlagUnlitVertexColor = 1024u, kFlagWater = 32768u, kFlagVertexLit = 65536u, kFlagAnimFlag = 131072u,
           kFlagGrass = 262144u, kFlagRoad = 1048576u;
// Far-ring levels are pushed away from the eye by this much each (ours):
// unchanged on screen, behind the near terrain where both are drawn.
const float kFarPush = 0.03;

// Dynamic world-space horizontal wind direction anchored to TrackSettings WindDirection
// (frame.env_basis_y.w, frame.env_basis_z.w) with gentle Colorado mountain breeze veering.
vec2 dynamic_wind_xz(float t_sec, float wind_spd) {
  vec2 ubo_dir = vec2(frame.env_basis_y.w, frame.env_basis_z.w);
  float ulen = length(ubo_dir);
  vec2 b = (ulen > 1e-4) ? (ubo_dir / ulen) : vec2(0.8, 0.6);
  // Small-angle veering avoids per-vertex atan()+2*trig SFU chains on hundreds of thousands of foliage vertices.
  float da = 0.14 * sin(t_sec * 0.075 * max(wind_spd, 0.4)) + 0.06 * cos(t_sec * 0.19);
  return normalize(vec2(b.x - b.y * da, b.y + b.x * da));
}

void resolve_wind_params(out float wspd, out float wamp) {
#ifdef GPU_DRIVEN
  wspd = push.pad.y > 0.0 ? push.pad.y : 1.45;
  wamp = push.pad.z > 0.0 ? push.pad.z : 0.20;
#else
  wspd = 1.45;
  wamp = 0.20;
#endif
}

// 4-harmonic cubic-Hermite triangle-wave oscillator for Retail 3D tree sway & leaf flutter.
vec4 crysis_wind_waves(float t_sec, float phase) {
  const vec4 kFreq = vec4(0.375, 0.193, 0.793, 1.975);
  vec4 t = t_sec * kFreq + vec4(phase);
  vec4 s = abs(2.0 * fract(t) - 1.0);
  return s * s * (3.0 - 2.0 * s);
}

#include "world_families/world_wind_xb1.glsl"

vec3 eval_world_tree_wind_xb1(vec3 world_pos, vec3 in_pos, vec3 up_v, mat3 normal_matrix, uint mat_id) {
  vec3 sway_to_eye = world_pos - frame.eye.xyz;
  float sway_lim = kMobileFast ? 42.0 : 95.0;
  if (dot(sway_to_eye, sway_to_eye) >= sway_lim * sway_lim) return world_pos;
  vec3 rel_world = -(normal_matrix * (vec3(in_centre.xyz) * 0.1));
  vec3 prop_base = in_pos + vec3(in_centre.xyz) * 0.1;
  vec3 v_norm_w = dot(in_normal.xyz, in_normal.xyz) > 0.01 ? (normal_matrix * in_normal.xyz) : up_v;
  vec3 wind_dir = xb1_world_wind_dir(frame.env_basis_x.xyz, frame.env_basis_z.xyz, frame.env_basis_y.w,
                                     frame.env_basis_z.w);
  float dist_fade = 1.0 - smoothstep(45.0, sway_lim, length(sway_to_eye));
  float wind_mag = clamp(frame.nextgen_weather2.w, 0.1, 2.0) * dist_fade;
  bool allow_leaf = ((world_materials[mat_id].meta.x & (1u << 18u)) != 0u) &&
                    (dot(sway_to_eye, sway_to_eye) < 24.0 * 24.0);
  return xb1_apply_tree_wind(world_pos, rel_world, in_pos, prop_base, v_norm_w, up_v, in_colour.rgb, wind_dir,
                             frame.env_basis_x.w, wind_mag, allow_leaf);
}

layout(location = 0) out vec3 v_position;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec2 v_uv0;
layout(location = 3) out vec2 v_uv1;
layout(location = 4) out vec4 v_colour;
// The prop's fade weights (ours): x the LOD band's, y the edge's, by the
// instance's distance; the fragment dithers only while one is between 0
// and 1.
layout(location = 5) flat out vec2 v_fade;
layout(location = 7) out vec2 v_uv2;
layout(location = 8) flat out float v_emissive_thresh;
layout(location = 9) out vec4 v_tangent;
layout(location = 10) flat out uint v_mat_id;
layout(location = 11) out vec3 v_tree_rel;

vec3 unpack_oct_tangent_s16(int packed) {
  int u = packed & 0xFFFF;
  int ix = (u & 0xFF);
  if (ix >= 128) ix -= 256;
  int iy = ((u >> 8) & 0xFF);
  if (iy >= 128) iy -= 256;
  vec2 o = vec2(float(ix), float(iy)) / 127.0;
  float oz = 1.0 - abs(o.x) - abs(o.y);
  vec2 xy = o;
  if (oz < 0.0) {
    xy += vec2(xy.x >= 0.0 ? oz : -oz, xy.y >= 0.0 ? oz : -oz);
  }
  vec3 v = vec3(xy, oz);
  float l2 = dot(v, v);
  return l2 > 1e-8 ? (v * inversesqrt(l2)) : vec3(1.0, 0.0, 0.0);
}

void main() {
#ifdef GPU_DRIVEN
  const uint packed_inst = uint(gl_InstanceIndex);
  const uint did = packed_inst & 0xFFFFFu;
  const uint pvs_fade_mode = (packed_inst >> 28u) & 3u;
  const uint pvs_fade_q = (packed_inst >> 20u) & 0xFFu;
  draw.model = push.model;
  draw.sun = push.sun;
  draw.up = push.up;
  draw.tint = items[did].tint;
  draw.params = items[did].params;
  v_draw = did;
#endif
#ifdef GPU_DRIVEN
  vec3 in_pos = in_position + items[did].shift.xyz;  // the origin difference of a resident draw
#else
  vec3 in_pos = in_position;
#endif
  // Round-to-nearest without +0.5: IEEE-754 float32 is exact for all integer flag masks
  // up to 2^24, whereas adding 0.5 to odd flags >= 2^23 (kFlagEmissiveMap | kFlagTextured)
  // rounds to even, clearing kFlagTextured (bit 0) and spuriously setting kFlagSky (bit 1).
  uint flags = uint(round(draw.params.y));
#ifdef GPU_DRIVEN
  uint mat_id = floatBitsToUint(items[did].box_min.w);
#else
  uint mat_id = ((flags & kFlagWater) != 0u) ? floatBitsToUint(draw.tint.w)
                                             : ((uint(round(draw.params.x)) >> 3u) & 0xFFFu);
#endif
  if (mat_id >= 4096u) mat_id = 0u;
  v_mat_id = mat_id;
  v_tangent = vec4(0.0);
  v_tree_rel = ((flags & kFlagRoad) != 0u && (flags & kFlagBillboard) == 0u) ? in_pos : vec3(0.0);
  if (kWorldVertMode != 0) {
    // Dedicated shadow vertex fast path (1 = opaque depth-only, 2 = cutout depth+uv0):
    // strips emissive sin() hash, sky, water, billboard, normal transforms, and unused varyings,
    // while running IDENTICAL XB1 4-harmonic wind displacement on Next-Gen so canopy shadows never detach.
    const bool is_tex_sky = ((flags & kFlagUnlitVertexColor) != 0u) && (draw.tint.w < 0.0);
    vec4 sh_world = draw.model * vec4(in_pos, 1.0);
    bool sh_hidden = is_tex_sky;
    if ((flags & (kFlagLodNear | kFlagLodFar | kFlagLodOne)) != 0u && (flags & kFlagBillboard) == 0u &&
        frame.world_fade.y > 0.0) {
      vec3 centre = sh_world.xyz + mat3(draw.model) * (vec3(in_centre.xyz) * 0.1);
      float d = length(centre - frame.eye.xyz);
      float s = smoothstep(frame.world_fade.x, frame.world_fade.x + frame.world_fade.y, d);
      float e = smoothstep(frame.world_fade.z, frame.world_fade.w, d);
      // Deterministic midpoint LOD handoff in shadow cascades (no moving-texel IGN dither flicker).
      sh_hidden = (flags & kFlagLodNear) != 0u ? (s >= 0.5) : (e >= 0.5 || ((flags & kFlagLodFar) != 0u && s < 0.5));
    }
    const bool sh_tree_sway = (flags & (kFlagAnimFlag | kFlagGrass)) == (kFlagAnimFlag | kFlagGrass);
    if (!sh_hidden && !kVertOpaqueOnly && frame.nextgen_flags.z >= 1.5 && sh_tree_sway && (flags & kFlagWater) == 0u &&
        (flags & kFlagBillboard) == 0u) {
      vec3 up_sh = dot(draw.up.xyz, draw.up.xyz) > 1e-4 ? normalize(draw.up.xyz) : normalize(frame.env_basis_y.xyz);
      sh_world.xyz = eval_world_tree_wind_xb1(sh_world.xyz, in_pos, up_sh, mat3(draw.model), mat_id);
    }
    gl_Position = sh_hidden ? vec4(uintBitsToFloat(0x7FC00000u)) : (frame.view_projection * sh_world);
    v_uv0 = (kWorldVertMode == 2) ? in_uv0 : vec2(0.0);
    v_position = vec3(0.0);
    v_normal = vec3(0.0);
    v_uv1 = vec2(0.0);
    v_uv2 = vec2(0.0);
    v_colour = vec4(1.0);
    v_fade = vec2(0.0);
    v_emissive_thresh = 0.06;
  } else {
  v_fade = vec2(0.0);
#ifdef GPU_DRIVEN
  if (pvs_fade_mode != 0u) {
    v_fade = vec2(float(pvs_fade_q) / 255.0, (pvs_fade_mode == 1u) ? -1.0 : -2.0);
  }
#endif
  // Deterministic per-building dusk/dawn switch-on threshold (ModelData.x in [0.06, 0.94])
  // computed from absolute world coordinates on CPU (shift.w) so windows never blink on stream swaps.
  if ((flags & 8388608u) != 0u) {
#ifdef GPU_DRIVEN
    if (items[did].shift.w > 0.0) {
      v_emissive_thresh = items[did].shift.w;
    } else {
      vec3 sz = floor((items[did].box_max.xyz - items[did].box_min.xyz) * 0.5 + vec3(0.5));
      float wy = floor((items[did].box_min.y + items[did].box_max.y) * 0.25 + 0.5);
      v_emissive_thresh = 0.06 + 0.88 * fract(sin(dot(vec3(sz.x, wy, sz.z), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
    }
#else
    v_emissive_thresh = 0.25;
#endif
  } else {
    v_emissive_thresh = 0.06;
  }
  // A prop's level, picked per instance: its LOD00 inside the LOD band,
  // its LOD02 outside it, both dithered only across the band; the far
  // levels fade out at the gather's edge. An instance wholly hidden goes
  // off screen (every corner the same point outside the clip volume), so
  // its triangles cost no fragments.
  if (!kVertOpaqueOnly && !kVertCutoutOnly && (flags & kFlagSky) != 0u) {
    // The sky dome: a direction, centred on the eye, at the far plane.
    vec3 dir = mat3(draw.model) * in_position;
    v_position = dir;
    v_normal = vec3(0.0);
    v_uv0 = vec2(0.0);
    v_uv1 = vec2(0.0);
    v_uv2 = vec2(0.0);
    v_colour = vec4(1.0);
    gl_Position = frame.view_projection * vec4(frame.eye.xyz + dir, 1.0);
    gl_Position.z = kReverseZ ? 0.0 : gl_Position.w * 0.9999999;
    return;
  }
  if (!kVertCutoutOnly && (flags & kFlagUnlitVertexColor) != 0u && draw.tint.w < 0.0) {
    if ((world_materials[mat_id].meta.z & 1u) != 0u) {
      // Retail FM4 HS_SKY_DIFF_HDRI_SHAD_1 / HS_SKY_DIFF_HDRI_1 (live Xenos HomeSpace03 Draw #524):
      // world-space hangar/stage shell with real depth (floor at Y=0), NOT eye-centered far-plane skybox.
      vec4 world_p = draw.model * vec4(in_pos, 1.0);
      v_position = world_p.xyz;
      v_normal = vec3(0.0, 1.0, 0.0);
      v_uv0 = in_uv0;
      v_uv1 = in_uv1;
      v_uv2 = in_uv2;
      v_colour = in_colour;
      gl_Position = frame.view_projection * world_p;
      return;
    }
    // Camera-centered textured circuit sky dome (FM3/FM4 *.sky.rmb.bin, e.g. uitrackout.sky.rmb.bin):
    // When Next-Gen physical atmosphere (kNextGenBitAtmosphere = 8u) is active, cull the static painted dome so
    // sky.frag renders physical Rayleigh+Mie atmosphere, 4-layer clouds, and ApplyCubemapSettings unobstructed.
    if ((uint(frame.nextgen_flags.x + 0.5) & 8u) != 0u) {
      gl_Position = vec4(uintBitsToFloat(0x7FC00000u));
      v_position = vec3(0.0);
      v_normal = vec3(0.0, 1.0, 0.0);
      v_uv0 = vec2(0.0);
      v_uv1 = vec2(0.0);
      v_uv2 = vec2(0.0);
      v_colour = vec4(0.0);
      return;
    }
    // multi-ToD FM4 tracks tag each SKY_DIFF_1 dome with its 1-based <SkyboxIndex> in c5.w (default 0.0) so
    // runtime tod_index switches (TopGear overcast, Hockenheim dusk) cull inactive domes with zero Z-fighting.
    float dome_idx = world_materials[mat_id].c5.w;
    if (dome_idx > 0.5) {
      float req_sky = (frame.fm3_sky_params.w > 2.5) ? floor(frame.fm3_sky_params.w - 1.5) : 1.0;
      if (abs(dome_idx - req_sky) > 0.5) {
        gl_Position = vec4(uintBitsToFloat(0x7FC00000u));
        v_position = vec3(0.0);
        v_normal = vec3(0.0, 1.0, 0.0);
        v_uv0 = vec2(0.0);
        v_uv1 = vec2(0.0);
        v_uv2 = vec2(0.0);
        v_colour = vec4(0.0);
        return;
      }
    }
    vec3 sky_dir = mat3(draw.model) * in_position;
    v_position = sky_dir;
    v_normal = vec3(0.0, 1.0, 0.0);
    v_uv0 = in_uv0;
    v_uv1 = in_uv1;
    v_uv2 = in_uv2;
    v_colour = in_colour;
    gl_Position = frame.view_projection * vec4(frame.eye.xyz + sky_dir, 1.0);
    gl_Position.z = kReverseZ ? (gl_Position.w * 1e-6) : (gl_Position.w * 0.999999);
    return;
  }
  // Night-only vertex-lit stage searchlight / laser cones (rgba.a in (0.02, 0.22), params.w > 0.75):
  // collapse off-screen in daylight so festival laser beams only illuminate at dusk/night,
  // while fading smashable debris (params.w == 0.5) never pops out in daylight.
  if (!kVertOpaqueOnly && !kVertCutoutOnly && (flags & kFlagVertexLit) != 0u && draw.params.w > 0.75 && in_colour.a > 0.01 &&
      in_colour.a < 0.22 && frame.sky_color.w < 0.08) {
    gl_Position = vec4(uintBitsToFloat(0x7FC00000u));
    v_position = vec3(0.0);
    v_normal = vec3(0.0);
    v_uv0 = vec2(0.0);
    v_uv1 = vec2(0.0);
    v_uv2 = vec2(0.0);
    v_colour = vec4(0.0);
    return;
  }
  if (!kVertOpaqueOnly && !kVertCutoutOnly && (flags & kFlagWater) != 0u) {
    // LAKE_ANIM_NORM_OPAC_REFL_3 vertex wave height displacement driven by authored vc360_3.xy
    // (calm ponds have waveAmp == 0.0; lakes use 0.05 / 1.0).
    WorldMaterialGpu wmat = world_materials[mat_id];
    float wave_amp = ((wmat.meta.x & 32768u) != 0u) ? wmat.aux.x : 0.05;
    float wave_spd = ((wmat.meta.x & 32768u) != 0u) ? wmat.aux.y : 1.0;
    bool has_water_attr = (in_colour.r < 0.995 || in_colour.g < 0.995 || in_colour.b < 0.995 || in_colour.a < 0.995) ||
                          (dot(in_uv0, in_uv0) > 1e-6);
    if (has_water_attr && in_colour.r > 0.001 && abs(wave_amp) > 1e-5) {
      const float kPiW = 3.14159265;
      float phase = mod(10.0 * in_colour.a - 5.0 + wave_spd * frame.env_basis_x.w + kPiW, 2.0 * kPiW) - kPiW;
      in_pos.y += wave_amp * in_colour.r * sin(phase);
    }
  }
  vec4 world = draw.model * vec4(in_pos, 1.0);
  // The scenery's transform is orthogonal (the car's pose inverted, with
  // the z mirror; no scale), so it turns normals as it is: no per-vertex
  // inverse.
  mat3 normal_matrix = mat3(draw.model);
  if ((flags & (kFlagLodNear | kFlagLodFar | kFlagLodOne)) != 0u && (flags & kFlagBillboard) == 0u &&
      frame.world_fade.y > 0.0) {
    vec3 centre = world.xyz + normal_matrix * (vec3(in_centre.xyz) * 0.1);
    float d = length(centre - frame.eye.xyz);
    float s = smoothstep(frame.world_fade.x, frame.world_fade.x + frame.world_fade.y, d);
    float e = smoothstep(frame.world_fade.z, frame.world_fade.w, d);
    v_fade = vec2(s, e);
    bool hidden = (flags & kFlagLodNear) != 0u ? s >= 1.0 : e >= 1.0 || ((flags & kFlagLodFar) != 0u && s <= 0.0);
    if (hidden) {
      gl_Position = vec4(uintBitsToFloat(0x7FC00000u));
      v_position = vec3(0.0);
      v_normal = vec3(0.0);
      v_uv0 = vec2(0.0);
      v_uv1 = vec2(0.0);
      v_uv2 = vec2(0.0);
      v_colour = vec4(0.0);
      return;
    }
  }
  if (!kVertOpaqueOnly && (flags & kFlagBillboard) != 0u) {
    if ((flags & kFlagGrass) != 0u) {
      // Retail FH1 CProceduralVegetation (kind-2 .pgeo) screen-facing grass/shrub billboard:
      // exact FadeValues collapse past fade_end, horizontal cross(N, CamLook), vertical world +Y, zero wind sway.
      vec3 to_eye_v = frame.eye.xyz - world.xyz;
      float eye_dist_v = length(to_eye_v);
      float fade_start = draw.tint.z;
      float fade_end = max(draw.tint.w, fade_start + 0.001);
      float veg_fade = 1.0 - clamp((eye_dist_v - fade_start) / (fade_end - fade_start), 0.0, 1.0);
      if (veg_fade <= 0.001) {
        gl_Position = vec4(uintBitsToFloat(0x7FC00000u));
        v_position = vec3(0.0);
        v_normal = vec3(0.0);
        v_uv0 = vec2(0.0);
        v_uv1 = vec2(0.0);
        v_uv2 = vec2(0.0);
        v_colour = vec4(0.0);
        v_fade = vec2(0.0);
        return;
      }
      vec3 surf_n = dot(in_normal.xyz, in_normal.xyz) > 1e-4 ? normalize(normal_matrix * in_normal.xyz)
                                                             : normalize(draw.up.xyz);
      vec3 cam_look = eye_dist_v > 1e-4 ? (-to_eye_v / eye_dist_v) : vec3(0.0, 0.0, 1.0);
      vec3 r_v = cross(surf_n, cam_look);
      float rlen_v = length(r_v);
      r_v = rlen_v > 1e-4 ? (r_v / rlen_v) : vec3(1.0, 0.0, 0.0);
      vec3 up_v = normalize(draw.up.xyz);
      world.xyz += r_v * in_uv1.x + up_v * in_uv1.y;
      v_position = world.xyz;
      v_normal = surf_n;
      v_uv0 = in_uv0;
      v_uv1 = in_uv1;
      v_uv2 = vec2(0.0);
      v_colour = in_colour;
      v_fade = vec2(veg_fade, 0.0);
      gl_Position = frame.view_projection * world;
      return;
    }
    // A tree sprite (WORLD-MATERIALS, Tree billboards): the base point B,
    // the trunk axis U in the normal, the corner's offset in uv1. Width
    // runs along R, at right angles to U and to the direction to the
    // camera; height along U.
    vec3 u = normalize(normal_matrix * in_normal.xyz);
    vec3 to_eye = frame.eye.xyz - world.xyz;
    float eye_dist = length(to_eye);
    v_fade = vec2(1.0, 0.0);
    if (frame.world_fade.y > 0.0) {
      // Distant 3D-tree proxy billboards (tagged kFlagBillboard | kFlagLodFar) fade in only at
      // [world_fade.z, world_fade.w] where 3D trees fade out — preventing duplicate billboards on
      // top of nearby 3D trees on the CPU direct-indexed path.
      bool is_distant_proxy = (flags & kFlagLodFar) != 0u;
      float near_start = is_distant_proxy ? max(frame.world_fade.x, 24.0) : 8.0;
      float near_end = is_distant_proxy ? (near_start + max(frame.world_fade.y, 24.0))
                                        : (near_start + min(max(frame.world_fade.y, 12.0), 18.0));
      float s = smoothstep(near_start, near_end, eye_dist);
      float far_end = clamp(frame.world_fade.w * 5.0, 1400.0, 3200.0);
      float far_start = far_end - max(frame.world_fade.y * 8.0, 240.0);
      float e = smoothstep(far_start, far_end, eye_dist);
      v_fade = vec2(s, e);
      if (s <= 0.001 || e >= 0.999) {
        gl_Position = vec4(uintBitsToFloat(0x7FC00000u));
        v_position = vec3(0.0);
        v_normal = vec3(0.0);
        v_uv0 = vec2(0.0);
        v_uv1 = vec2(0.0);
        v_uv2 = vec2(0.0);
        v_colour = vec4(0.0);
        return;
      }
    }
    vec3 r = cross(u, to_eye);
    float len = length(r);
    r = len > 1e-4 ? r / len : vec3(1.0, 0.0, 0.0);
    // Retail TREE_BILLBOARD has zero artificial wind sway.
    world.xyz += r * in_uv1.x + u * in_uv1.y;
    v_tree_rel = r * in_uv1.x + u * in_uv1.y;
    v_position = world.xyz;
    v_normal = normalize(r * (in_uv1.x >= 0.0 ? 1.0 : -1.0) + u * (in_uv1.y > 0.0 ? 1.0 : 0.0));
    v_tangent = vec4(u, 1.0);
    v_uv0 = in_uv0;
    v_uv1 = in_uv1;
    v_uv2 = vec2(0.0);
    v_colour = in_colour;
    gl_Position = frame.view_projection * world;
    return;
  }
  v_position = world.xyz;
  v_tree_rel = -(normal_matrix * (vec3(in_centre.xyz) * 0.1));
  v_normal = dot(in_normal.xyz, in_normal.xyz) > 0.01 ? normal_matrix * in_normal.xyz : vec3(0.0);
  uint p0_bits = uint(round(draw.params.x));
  uint blend_v = p0_bits & 3u;
  bool is_decal_v = (p0_bits & 4u) != 0u;
  bool is_tree_sway = (flags & (kFlagAnimFlag | kFlagGrass)) == (kFlagAnimFlag | kFlagGrass);
  if (!kVertOpaqueOnly && is_tree_sway && (flags & kFlagWater) == 0u) {
    if (frame.nextgen_flags.z >= 1.5) {
      // Verified FH2 XB1 shadow-coupled quartic 4-harmonic wind (exact match with kWorldVertMode != 0 shadow pass).
      vec3 up_v = dot(draw.up.xyz, draw.up.xyz) > 1e-4 ? normalize(draw.up.xyz) : normalize(frame.env_basis_y.xyz);
      world.xyz = eval_world_tree_wind_xb1(world.xyz, in_pos, up_v, normal_matrix, mat_id);
      v_position = world.xyz;
    } else {
      // Retail Pure Crysis-style 3D tree canopy/trunk sway & leaf-edge flutter (100% untouched on Retail Pure).
      vec3 sway_to_eye = world.xyz - frame.eye.xyz;
      float rel_y = -float(in_centre.y) * 0.1;
      float wspd_raw, wamp_raw;
      resolve_wind_params(wspd_raw, wamp_raw);
      float wamp = clamp(wamp_raw, 0.0, 0.65);
      float sway_lim = kMobileFast ? 42.0 : 95.0;
      if (dot(sway_to_eye, sway_to_eye) < sway_lim * sway_lim && rel_y > 1.2 && wamp > 0.001) {
        float t = frame.env_basis_x.w;
        float wspd = max(wspd_raw, 0.5);
        vec3 up_v = normalize(draw.up.xyz);
        vec3 sun_h = -draw.sun.xyz - up_v * dot(-draw.sun.xyz, up_v);
        float sh_len = length(sun_h);
        vec2 w_xz = dynamic_wind_xz(t, wspd);
        vec3 wind_dir = sh_len > 0.08
                            ? (sun_h / sh_len)
                            : normalize(frame.env_basis_x.xyz * w_xz.x + frame.env_basis_z.xyz * w_xz.y);
        vec3 prop_base = in_pos + vec3(in_centre.xyz) * 0.1;
        float tree_phase = (prop_base.x + prop_base.z) * 0.12;
        vec4 w_trunk = crysis_wind_waves(t * (0.45 * wspd), tree_phase);
        vec4 w_leaf = crysis_wind_waves(t * (0.65 * wspd), tree_phase + dot(in_pos.xyz, vec3(0.37, 0.23, 0.41)));
        float height_w = smoothstep(1.2, 8.5, rel_y);
        float w_scale = height_w * min(wamp, 0.55);
        float bend_sig = ((w_trunk.x + 0.5 * w_trunk.y) / 1.5) * 2.0 - 1.0;
        float bend_amp = bend_sig * min(rel_y * 0.028, 0.24) * w_scale;
        vec3 rel_world = -(normal_matrix * (vec3(in_centre.xyz) * 0.1));
        float orig_len = length(rel_world);
        if (orig_len > 0.05) {
          vec3 bent_rel = rel_world + wind_dir * bend_amp;
          vec3 pivot_world = world.xyz - rel_world;
          world.xyz = pivot_world + normalize(bent_rel) * orig_len;
        } else {
          world.xyz += wind_dir * bend_amp;
        }
        const uint wmf_v = world_materials[v_mat_id].meta.x;
        if ((wmf_v & (1u << 18)) != 0u) {
          float near_flutter = 1.0 - smoothstep(12.0, 24.0, length(sway_to_eye));
          if (near_flutter > 0.001) {
            float leaf_w = dot(in_colour.rgb, vec3(0.3333)) * near_flutter;
            vec3 n_dir = dot(v_normal, v_normal) > 1e-4 ? normalize(v_normal) : wind_dir;
            float flutter_n = (w_leaf.z * 2.0 - 1.0) * 0.006 * w_scale;
            float flutter_y = (w_leaf.w * 2.0 - 1.0) * 0.004 * w_scale;
            world.xyz += (n_dir * flutter_n + up_v * flutter_y) * leaf_w;
          }
        }
        v_position = world.xyz;
      }
    }
  } else if ((flags & kFlagAnimFlag) != 0u) {
    // Separate retail BUNTING_* vs ANIM_FLAG_* cloth displacement; never displace along +/-v_normal
    // (which turns 2-sided overhead banners like OBJ_FEST_BannerSingleLane inside-out).
    vec3 flag_to_eye = world.xyz - frame.eye.xyz;
    float flag_lim = kMobileFast ? 75.0 : 160.0;
    if (dot(flag_to_eye, flag_to_eye) < flag_lim * flag_lim) {
      float t = frame.env_basis_x.w;
      const uint wmf_c = world_materials[v_mat_id].meta.x;
      vec3 up_c = normalize(draw.up.xyz);
      vec3 prop_orig = in_pos + vec3(in_centre.xyz) * 0.1;
      vec3 local_rel = -(normal_matrix * (vec3(in_centre.xyz) * 0.1));
      if ((wmf_c & (1u << 20)) != 0u) {
        // Retail BUNTING_DIFF_FADE_MASK_1.fxobj VS:
        //   u = (fract(tx + tz) * 100.0 + TimeGain.x) * vc360_5.x + local_x;
        //   w = sin(u * vc360_4.x) + sin(u * vc360_4.y);
        //   local.y += abs(0.5 * w) * vc360_4.w * in_colour.g;
        //   local.z += (0.5 * w) * vc360_4.z * in_colour.r;
        // Canonicalize horizontal normal sign into a fixed hemisphere so front (+N) and back (-N)
        // faces of 2-sided banners displace identically in lockstep without crossing in depth.
        vec3 n_h = v_normal - up_c * dot(v_normal, up_c);
        vec3 banner_z = dot(n_h, n_h) > 1e-4 ? normalize(n_h) : vec3(0.0, 0.0, 1.0);
        if (banner_z.z < -1e-4 || (abs(banner_z.z) <= 1e-4 && banner_z.x < 0.0)) banner_z = -banner_z;
        vec3 banner_x = normalize(cross(up_c, banner_z));
        vec4 b4 = world_materials[v_mat_id].c4;
        float b_spd = world_materials[v_mat_id].c5.x;
        if (abs(b4.x) < 1e-4 && abs(b4.y) < 1e-4) b4 = vec4(0.15, 0.30, 0.20, 0.05);
        if (abs(b_spd) < 1e-4) b_spd = 12.0;
        float seed = fract(prop_orig.x + prop_orig.z);
        float u = (seed * 100.0 + t) * b_spd + dot(local_rel, banner_x);
        float w = sin(u * b4.x) + sin(u * b4.y);
        world.xyz += up_c * (abs(0.5 * w) * b4.w * in_colour.g) + banner_z * (0.5 * w * b4.z * in_colour.r);
      } else {
        // Retail ANIM_FLAG_* VS: wind-aligned multi-harmonic cloth wave weighted by uv1.x & in_colour.a.
        float wspd_raw, wamp_raw;
        resolve_wind_params(wspd_raw, wamp_raw);
        float wspd = clamp(max(wspd_raw, 0.8), 0.8, 2.2);
        float wamp = clamp(wamp_raw, 0.05, 0.45);
        vec2 w_xz = dynamic_wind_xz(t, wspd);
        vec3 wind_v = normalize(frame.env_basis_x.xyz * w_xz.x + frame.env_basis_z.xyz * w_xz.y);
        vec3 lat_v = normalize(cross(up_c, wind_v));
        float pole_u = (dot(in_uv1, in_uv1) > 1e-5) ? clamp(in_uv1.x, 0.0, 1.0) : clamp(in_uv0.x, 0.0, 1.0);
        float flutter_w = pole_u * smoothstep(0.0, 0.25, max(in_colour.a, pole_u));
        float freq = (world_materials[v_mat_id].c4.x > 0.05) ? clamp(world_materials[v_mat_id].c4.x, 0.2, 6.0) : 1.35;
        float amp_z = (world_materials[v_mat_id].c4.z > 0.005) ? clamp(world_materials[v_mat_id].c4.z, 0.01, 0.25)
                                                               : (0.025 + wamp * 0.07);
        float phase = dot(in_pos.xyz, vec3(w_xz.x * freq, 0.65, w_xz.y * freq));
        float wave = sin(t * (2.6 + wspd * 1.4) - phase) + 0.25 * sin(t * 5.4 - phase * 1.6);
        world.xyz += lat_v * (wave * flutter_w * amp_z);
      }
      v_position = world.xyz;
    }
  } else if (!kVertOpaqueOnly && (flags & kFlagGrass) != 0u) {
    // Procedural grass quads smoothly emerge out of the terrain over [0.58..1.0] * grass_end
    // and sink cleanly into the ground past grass_end (never snapping to clip corner, which
    // explodes triangles straddling the grass_end ring across the screen).
    float d_grass = length(world.xyz - frame.eye.xyz);
    float grass_end = frame.world_fade.y > 0.0 ? min(frame.world_fade.w, 120.0) : 120.0;
    float grass_fade_start = grass_end * 0.58;
    if (d_grass > grass_fade_start) {
      float t_fade = smoothstep(grass_fade_start, grass_end, d_grass);
      vec3 up_g = length(v_normal) > 0.1 ? normalize(v_normal) : vec3(0.0, 1.0, 0.0);
      world.xyz -= up_g * (t_fade * 0.52);
      v_position = world.xyz;
    }
  }
  v_uv0 = in_uv0;
  // Preserve authored river/lake flow UVs in v_uv0/v_uv1 when non-degenerate; pass stable
  // game-world meter coordinates (in_pos.xz) in v_uv2 for water micro-ripples & foam synthesis.
  if (!kVertOpaqueOnly && !kVertCutoutOnly && (flags & kFlagWater) != 0u) {
    v_uv1 = dot(in_uv1, in_uv1) > 1e-6 ? in_uv1 : in_pos.xz;
    v_uv2 = in_pos.xz;
  } else {
    v_uv1 = in_uv1;
    v_uv2 = in_uv2;
  }
  v_colour = in_colour;
  if (!(kMobileFast && kVertCutoutOnly) && abs(in_normal.w) > 0.5 && (flags & kFlagBillboard) == 0u) {
    vec3 t_loc = unpack_oct_tangent_s16(in_centre.w);
    v_tangent = vec4(normalize(normal_matrix * t_loc), in_normal.w >= 0.0 ? 1.0 : -1.0);
  }
  vec4 placed = world;
  if (!kVertCutoutOnly && draw.params.z >= 0.5) {
    // Subtle view-ray depth offset on MIDDIST (1) / UberLOD (2) distant mountains prevents
    // snow-cap and ridge Z-fighting against overlapping fine terrain without losing ridge occlusion.
    vec3 to_far = placed.xyz - frame.eye.xyz;
    float fdist = length(to_far);
    if (fdist > 80.0) {
      placed.xyz += (to_far / fdist) * (kFarPush * draw.params.z * min(fdist * 0.015, 22.0));
    }
  }
  gl_Position = frame.view_projection * placed;
  if (!kVertCutoutOnly && is_decal_v && draw.params.z < 0.5) {
    // Resolution- and distance-independent view-ray depth bias for road/wall decals
    // (ForzaTech H_VBLND_DECAL road markings sit ~45 mm below the road mesh).
    // Shifts clip Z strictly along the camera ray so screen-space (x/w, y/w) has zero parallax.
    vec3 to_eye = frame.eye.xyz - placed.xyz;
    float dist = length(to_eye);
    if (dist > 0.35) {
      vec3 view_dir = to_eye / dist;
      vec3 wn = length(v_normal) > 0.1 ? normalize(v_normal) : vec3(0.0, 1.0, 0.0);
      float ndotv = clamp(abs(dot(wn, view_dir)), 0.08, 1.0);
      float pull = min(0.06 / ndotv, min(0.35 * dist, 1.25));
      vec4 clip_b = frame.view_projection * vec4(placed.xyz + view_dir * pull, 1.0);
      if (clip_b.w > 1e-5) {
        gl_Position.z = (clip_b.z / clip_b.w) * gl_Position.w;
      }
    }
  }
  }
}
