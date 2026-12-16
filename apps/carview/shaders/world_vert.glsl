// Shared body of world.vert and world_gpu.vert (GPU_DRIVEN defined by the latter).
// carview: Colorado's render models with their own textures
// (WORLD-MATERIALS, "Minimal recipe"). Positions relative to the scenery's
// origin in the game frame; the push constant's model matrix takes them to
// the frame's space.

// Reversed depth (the drive): the sky sits at 0 rather than 1.
layout(constant_id = 1) const bool kReverseZ = false;
// 0 = main scene/env, 1 = shadow_opaque (depth only), 2 = shadow_cutout (depth + uv0 only)
layout(constant_id = 7) const int kWorldVertMode = 0;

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
} frame;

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
           kFlagWater = 32768u, kFlagVertexLit = 65536u, kFlagAnimFlag = 131072u, kFlagGrass = 262144u;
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

// 4-harmonic cubic-Hermite triangle-wave oscillator for 3D tree sway & leaf flutter.
vec4 crysis_wind_waves(float t_sec, float phase) {
  const vec4 kFreq = vec4(0.375, 0.193, 0.793, 1.975);
  vec4 t = t_sec * kFreq + vec4(phase);
  vec4 s = abs(2.0 * fract(t) - 1.0);
  return s * s * (3.0 - 2.0 * s);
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

void main() {
#ifdef GPU_DRIVEN
  const uint did = uint(gl_InstanceIndex);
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
  if (kWorldVertMode != 0) {
    // Dedicated shadow vertex fast path (1 = opaque depth-only, 2 = cutout depth+uv0):
    // strips emissive sin() hash, sky, water, billboard, wind sway, normal transforms, and unused varyings.
    vec4 sh_world = draw.model * vec4(in_pos, 1.0);
    bool sh_hidden = false;
    if ((flags & (kFlagLodNear | kFlagLodFar | kFlagLodOne)) != 0u && (flags & kFlagBillboard) == 0u &&
        frame.world_fade.y > 0.0) {
      vec3 centre = sh_world.xyz + mat3(draw.model) * (vec3(in_centre.xyz) * 0.1);
      float d = length(centre - frame.eye.xyz);
      float s = smoothstep(frame.world_fade.x, frame.world_fade.x + frame.world_fade.y, d);
      float e = smoothstep(frame.world_fade.z, frame.world_fade.w, d);
      sh_hidden = (flags & kFlagLodNear) != 0u ? s >= 1.0 : e >= 1.0 || ((flags & kFlagLodFar) != 0u && s <= 0.0);
    }
    gl_Position = sh_hidden ? vec4(2.0, 2.0, 2.0, 1.0) : (frame.view_projection * sh_world);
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
  if ((flags & kFlagSky) != 0u) {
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
  // Night-only vertex-lit stage searchlight / laser cones (rgba.a in (0.02, 0.22), params.w > 0.75):
  // collapse off-screen in daylight so festival laser beams only illuminate at dusk/night,
  // while fading smashable debris (params.w == 0.5) never pops out in daylight.
  if ((flags & kFlagVertexLit) != 0u && draw.params.w > 0.75 && in_colour.a > 0.01 && in_colour.a < 0.22 &&
      frame.sky_color.w < 0.08) {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    v_position = vec3(0.0);
    v_normal = vec3(0.0);
    v_uv0 = vec2(0.0);
    v_uv1 = vec2(0.0);
    v_uv2 = vec2(0.0);
    v_colour = vec4(0.0);
    return;
  }
  if ((flags & kFlagWater) != 0u) {
    // LAKE_ANIM_NORM_OPAC_REFL_3 vertex wave height displacement driven by real-time seconds,
    // vertex alpha phase, and vertex red amplitude mask (guarded on UV-less white fallback meshes).
    bool has_water_attr = (in_colour.r < 0.995 || in_colour.g < 0.995 || in_colour.b < 0.995 || in_colour.a < 0.995) ||
                          (dot(in_uv0, in_uv0) > 1e-6);
    if (has_water_attr && in_colour.r > 0.001) {
      const float kPiW = 3.14159265;
      float phase = mod(10.0 * in_colour.a - 5.0 + frame.env_basis_x.w + kPiW, 2.0 * kPiW) - kPiW;
      in_pos.y += 0.05 * in_colour.r * sin(phase);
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
      gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
      v_position = vec3(0.0);
      v_normal = vec3(0.0);
      v_uv0 = vec2(0.0);
      v_uv1 = vec2(0.0);
      v_uv2 = vec2(0.0);
      v_colour = vec4(0.0);
      return;
    }
  }
  if ((flags & kFlagBillboard) != 0u) {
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
      float near_start = is_distant_proxy ? min(frame.world_fade.x, frame.world_fade.z) : 8.0;
      float near_end = is_distant_proxy ? (near_start + max(frame.world_fade.y, 20.0))
                                        : (near_start + min(max(frame.world_fade.y, 12.0), 18.0));
      float s = smoothstep(near_start, near_end, eye_dist);
      float far_end = clamp(frame.world_fade.w * 5.0, 1400.0, 3200.0);
      float far_start = far_end - max(frame.world_fade.y * 8.0, 240.0);
      float e = smoothstep(far_start, far_end, eye_dist);
      v_fade = vec2(s, e);
      if (s <= 0.001 || e >= 0.999) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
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
    vec3 bb_sway = vec3(0.0);
    float t_bb = frame.env_basis_x.w;
    float wspd_raw, wamp_raw;
    resolve_wind_params(wspd_raw, wamp_raw);
    float wspd_bb = max(wspd_raw, 0.4);
    float wamp_bb = clamp(wamp_raw, 0.0, 0.85);
    if (in_uv1.y > 0.01 && wamp_bb > 0.001 && eye_dist < 260.0) {
      vec2 w_xz = dynamic_wind_xz(t_bb, wspd_bb);
      vec3 wind_world = frame.env_basis_x.xyz * w_xz.x + frame.env_basis_z.xyz * w_xz.y;
      wind_world -= u * dot(wind_world, u);
      float wlen = length(wind_world);
      vec3 wind_dir = wlen > 1e-4 ? (wind_world / wlen) : r;
      vec3 wind_side = cross(u, wind_dir);
      float phase = dot(in_pos.xz, w_xz * 0.20) - t_bb * wspd_bb * 1.15;
      float gust = sin(phase) + 0.35 * sin(phase * 2.3 + 1.1);
      float cross_gust = sin(phase * 1.47 + 2.4) * 0.22;
      float amp = wamp_bb * min(in_uv1.y * 0.045, 0.40);
      bb_sway = (wind_dir * gust + wind_side * cross_gust) * amp;
    }
    world.xyz += r * in_uv1.x + u * in_uv1.y + bb_sway;
    v_position = world.xyz;
    v_normal = normalize(u * 0.65 + normalize(to_eye + vec3(0.0, 0.001, 0.0)) * 0.35);
    v_uv0 = in_uv0;
    v_uv1 = in_uv1;
    v_uv2 = vec2(0.0);
    v_colour = in_colour;
    gl_Position = frame.view_projection * world;
    return;
  }
  v_position = world.xyz;
  v_normal = dot(in_normal.xyz, in_normal.xyz) > 0.01 ? normal_matrix * in_normal.xyz : vec3(0.0);
  uint p0_bits = uint(draw.params.x + 0.5);
  uint blend_v = p0_bits & 3u;
  bool is_decal_v = (p0_bits & 4u) != 0u;
  bool is_tree_sway = (flags & (kFlagAnimFlag | kFlagGrass)) == (kFlagAnimFlag | kFlagGrass);
  if (is_tree_sway && (flags & kFlagWater) == 0u) {
    // 4-harmonic Crysis-style 3D tree canopy/trunk sway & leaf-edge flutter on animated TREE_* / DIFF_TREEBEND* props.
    // in_centre holds (prop_origin - in_pos) in decimetres, so rel_y is exact height above prop base in metres.
    // Skip tiny leaf flutter beyond 95 m where 2 cm displacement is < 0.1 px.
    vec3 sway_to_eye = world.xyz - frame.eye.xyz;
    float rel_y = -float(in_centre.y) * 0.1;
    float wspd_raw, wamp_raw;
    resolve_wind_params(wspd_raw, wamp_raw);
    float wamp = clamp(wamp_raw, 0.0, 0.65);
    if (dot(sway_to_eye, sway_to_eye) < 95.0 * 95.0 && rel_y > 1.2 && wamp > 0.001) {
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
      // Primary trunk/branch bend along horizontal -sunDir with pivot-distance renormalization.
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
      // High-frequency leaf-edge flutter weighted by vertex colour along vertex normal and +Y.
      float leaf_w = dot(in_colour.rgb, vec3(0.3333));
      vec3 n_dir = dot(v_normal, v_normal) > 1e-4 ? normalize(v_normal) : wind_dir;
      float flutter_n = (w_leaf.z * 2.0 - 1.0) * 0.026 * w_scale;
      float flutter_y = (w_leaf.w * 2.0 - 1.0) * 0.018 * w_scale;
      world.xyz += (n_dir * flutter_n + up_v * flutter_y) * leaf_w;
      v_position = world.xyz;
    }
  } else if ((flags & kFlagAnimFlag) != 0u) {
    // Waving flag cloth displacement (ANIM_FLAG*): pin pole side (uv0.x ~ 0 / low vertex-alpha weight),
    // ripple free edge smoothly along a horizontal wind-perpendicular axis so curved feather flags never shred.
    vec3 flag_to_eye = world.xyz - frame.eye.xyz;
    if (dot(flag_to_eye, flag_to_eye) < 110.0 * 110.0) {
      float t = frame.env_basis_x.w;
      float wspd_raw, wamp_raw;
      resolve_wind_params(wspd_raw, wamp_raw);
      float wspd = clamp(max(wspd_raw, 0.8), 0.8, 2.2);
      float wamp = clamp(wamp_raw, 0.05, 0.45);
      vec2 w_xz = dynamic_wind_xz(t, wspd);
      float pin = clamp(in_uv0.x, 0.0, 1.0) * smoothstep(0.0, 0.25, max(in_colour.a, in_uv0.x));
      float phase = dot(in_pos.xyz, vec3(w_xz.x * 1.35, 0.65, w_xz.y * 1.35));
      float wave = sin(t * (2.6 + wspd * 1.4) - phase) + 0.25 * sin(t * 5.4 - phase * 1.6);
      vec3 horiz_n = vec3(v_normal.x, 0.0, v_normal.z);
      vec3 fallback_dir = normalize(frame.env_basis_x.xyz * w_xz.x + frame.env_basis_z.xyz * w_xz.y);
      vec3 wave_dir = length(horiz_n) > 0.15 ? normalize(horiz_n) : fallback_dir;
      world.xyz += wave_dir * (wave * pin * (0.025 + wamp * 0.07));
      v_position = world.xyz;
    }
  } else if ((flags & kFlagGrass) != 0u) {
    // Procedural grass quads smoothly emerge out of the terrain over [0.58..1.0] * grass_end
    // and collapse cleanly past grass_end so grass never pops abruptly near the car.
    float d_grass = length(world.xyz - frame.eye.xyz);
    float grass_end = frame.world_fade.y > 0.0 ? min(frame.world_fade.w, 120.0) : 120.0;
    if (d_grass >= grass_end) {
      gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
      v_position = vec3(0.0);
      v_normal = vec3(0.0);
      v_uv0 = vec2(0.0);
      v_uv1 = vec2(0.0);
      v_uv2 = vec2(0.0);
      v_colour = vec4(0.0);
      return;
    }
    float grass_fade_start = grass_end * 0.58;
    if (d_grass > grass_fade_start) {
      float t_fade = smoothstep(grass_fade_start, grass_end, d_grass);
      vec3 up_g = length(v_normal) > 0.1 ? normalize(v_normal) : vec3(0.0, 1.0, 0.0);
      world.xyz -= up_g * (t_fade * 0.46);
      v_position = world.xyz;
    }
  }
  v_uv0 = in_uv0;
  // Preserve authored river/lake flow UVs in v_uv0/v_uv1 when non-degenerate; pass stable
  // game-world meter coordinates (in_pos.xz) in v_uv2 for water micro-ripples & foam synthesis.
  if ((flags & kFlagWater) != 0u) {
    v_uv1 = dot(in_uv1, in_uv1) > 1e-6 ? in_uv1 : in_pos.xz;
    v_uv2 = in_pos.xz;
  } else {
    v_uv1 = in_uv1;
    v_uv2 = in_uv2;
  }
  v_colour = in_colour;
  vec4 placed = world;
  if (draw.params.z > 0.5) {
    // Push MIDDIST (1) slightly behind near rock cliffs at close/mid range (+2% -> +0.8%)
    // while keeping distant hills accurate enough to occlude far opponent cars;
    // push UberLOD (2) +8% (min 500m) so coarse macro horizon mountains never poke through.
    vec3 ray = world.xyz - frame.eye.xyz;
    float dist = length(ray);
    float far_push = draw.params.z > 1.5 ? 0.08 : mix(0.02, 0.008, smoothstep(250.0, 500.0, dist));
    float min_dist = draw.params.z > 1.5 ? 500.0 : 0.0;
    float scale = max(1.0 + far_push, min_dist / max(dist, 0.5));
    placed.xyz = frame.eye.xyz + ray * scale;
  }
  gl_Position = frame.view_projection * placed;
  if (is_decal_v && draw.params.z < 0.5) {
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
