#version 450
// carview: hardware-instanced GPU-driven tree sprite vertex shader (world_gpu.cpp).
// Draws 6 vertices per visible tree instance (indexless quad) and shares
// world_gpu.frag + bindless textures with world_gpu.vert.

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
  vec4 pad_ng_a[4];
  vec4 car_sun_color;
  mat4 shadow_matrix_mid;
  vec4 pad_ng_b[10];
  vec4 region_two_tone[3];
  vec4 region_finish[3];
  vec4 pad_ng_c[2];
  vec4 dyn_light_pos[6];
  vec4 dyn_light_col[6];
  vec4 pad_ng_d[21];
  vec4 nextgen_flags;
  vec4 nextgen_weather;
  vec4 nextgen_weather2;
  vec4 nextgen_ibl_params;
  vec4 nextgen_world_xz;
  vec4 nextgen_radiosity;
} frame;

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

struct TreeInstanceGpu {
  vec4 base_hw;   // xyz base in scenery frame, w half_width
  vec4 up_h;      // xyz up axis in scenery frame, w height
  vec4 uv_rect;   // u0, v0, u1, v1
  uvec4 col_tex;  // x RGBA8 tint, y bindless tex slot (unused here), z DrawGpu row, w unused
};

layout(std430, set = 2, binding = 0) readonly buffer Draws { DrawGpu items[]; };
layout(std430, set = 2, binding = 1) readonly buffer Trees { TreeInstanceGpu trees[]; };
layout(std430, set = 3, binding = 0) readonly buffer VisibleTrees { uint visible_indices[]; };

const uint kFlagLodFar = 256u;

layout(push_constant) uniform Push {
  mat4 model;
  vec4 sun;
  vec4 up;
  vec4 swap_pad;
  vec4 pad;
} push;

layout(location = 0) out vec3 v_position;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec2 v_uv0;
layout(location = 3) out vec2 v_uv1;
layout(location = 4) out vec4 v_colour;
layout(location = 5) flat out vec2 v_fade;
layout(location = 6) flat out uint v_draw;
layout(location = 7) out vec2 v_uv2;
layout(location = 8) flat out float v_emissive_thresh;
layout(location = 9) out vec4 v_tangent;
layout(location = 10) flat out uint v_mat_id;
layout(location = 11) out vec3 v_tree_rel;

vec3 unpack_oct_norm_u16(uint p) {
  int ix = int(p & 0xFFu);
  int iy = int((p >> 8u) & 0xFFu);
  if (ix >= 128) ix -= 256;
  if (iy >= 128) iy -= 256;
  float ox = float(ix) / 127.0;
  float oy = float(iy) / 127.0;
  float oz = 1.0 - abs(ox) - abs(oy);
  float x = ox, y = oy;
  if (oz < 0.0) {
    float t = -oz;
    x += (x >= 0.0) ? -t : t;
    y += (y >= 0.0) ? -t : t;
  }
  float l = length(vec3(x, y, oz));
  return l > 1e-5 ? (vec3(x, y, oz) / l) : vec3(0.0, 1.0, 0.0);
}

void main() {
  v_tangent = vec4(0.0);
  v_mat_id = 0u;
  v_tree_rel = vec3(0.0);
  const uint tid = visible_indices[uint(gl_InstanceIndex)];
  const TreeInstanceGpu t = trees[tid];
  const int kQuad[6] = int[6](0, 1, 2, 0, 2, 3);
  const int c = kQuad[gl_VertexIndex % 6];

  const float ox = (c == 1 || c == 2) ? t.base_hw.w : -t.base_hw.w;
  const float oy = (c >= 2) ? t.up_h.w : 0.0;
  const vec2 uv = vec2((c == 1 || c == 2) ? t.uv_rect.z : t.uv_rect.x,
                       (c >= 2) ? t.uv_rect.y : t.uv_rect.w);

  vec4 world = push.model * vec4(t.base_hw.xyz, 1.0);
  const vec3 u_axis = normalize(mat3(push.model) * t.up_h.xyz);
  const vec3 to_eye = frame.eye.xyz - world.xyz;
  const float eye_dist = length(to_eye);

  // Per-billboard kind-7 .pgeo [near, far] range in col_tex.y (fallback to world_fade when unauthored).
  v_fade = vec2(1.0, 0.0);
  const vec2 nf = unpackHalf2x16(t.col_tex.y);
  if (nf.y > 1.0) {
    const float s_end = min(nf.x + 16.0, nf.y);
    const float s = (nf.x > 1.0) ? smoothstep(min(nf.x * 0.88, s_end - 1.0), s_end, eye_dist) : 1.0;
    const float e_start = max(nf.y - 140.0, nf.x + 20.0);
    const float e = (nf.y < 50000.0) ? smoothstep(min(e_start, nf.y - 1.0), nf.y, eye_dist) : 0.0;
    v_fade = vec2(s, e);
    if (s <= 0.001 || e >= 0.999) {
      gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
      v_position = vec3(0.0); v_normal = vec3(0.0); v_uv0 = vec2(0.0); v_uv1 = vec2(0.0);
      v_uv2 = vec2(0.0); v_colour = vec4(0.0); v_draw = t.col_tex.z; v_emissive_thresh = 0.06;
      return;
    }
  } else if (frame.world_fade.y > 0.0) {
    const float near_start = max(frame.world_fade.x * 0.88, 24.0);
    const float near_end = max(frame.world_fade.x + max(frame.world_fade.y, 16.0), near_start + 16.0);
    const float s = smoothstep(near_start, near_end, eye_dist);
    const float far_end = clamp(frame.world_fade.w * 4.5, 1400.0, 2550.0);
    const float far_start = far_end - max(frame.world_fade.y * 8.0, 240.0);
    const float e = smoothstep(far_start, far_end, eye_dist);
    v_fade = vec2(s, e);
    if (s <= 0.001 || e >= 0.999) {
      gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
      v_position = vec3(0.0); v_normal = vec3(0.0); v_uv0 = vec2(0.0); v_uv1 = vec2(0.0);
      v_uv2 = vec2(0.0); v_colour = vec4(0.0); v_draw = t.col_tex.z; v_emissive_thresh = 0.06;
      return;
    }
  }

  const uint mode = (t.col_tex.w >> 16u) & 3u;
  const bool has_bn = ((t.col_tex.w >> 18u) & 1u) != 0u;
  const vec3 bn_world = has_bn ? normalize(mat3(push.model) * unpack_oct_norm_u16(t.col_tex.w & 0xFFFFu)) : u_axis;
  vec3 face_dir = to_eye;
  if (mode == 1u && has_bn) {
    face_dir = bn_world;
  } else if (mode == 2u) {
    // 4SIDED: snap horizontal facing vector to nearest cardinal axis.
    vec3 fh = face_dir - u_axis * dot(face_dir, u_axis);
    face_dir = (abs(fh.x) >= abs(fh.z)) ? vec3(sign(fh.x + 1e-5), 0.0, 0.0) : vec3(0.0, 0.0, sign(fh.z + 1e-5));
  }
  vec3 r_axis = cross(u_axis, face_dir);
  const float len = length(r_axis);
  r_axis = len > 1e-4 ? (r_axis / len) : vec3(1.0, 0.0, 0.0);

  // Retail TREE_BILLBOARD has zero artificial wind sway (eliminates distant ridge shimmer).
  // Opt-in FH2 XB1 FoliageQuality==kSssAndWind applies root-pinned, distance-faded 4-harmonic top sway.
  vec3 bb_off = r_axis * ox + u_axis * oy;
  if (frame.nextgen_flags.z >= 1.5 && oy > 0.01 && eye_dist < 160.0) {
    float ph = (world.x + world.z) * 0.11;
    vec4 wt = frame.env_basis_x.w * vec4(1.975, 0.793, 0.375, 0.193) + vec4(ph);
    vec4 ws = abs(2.0 * fract(wt) - 1.0);
    ws = ws * ws * (3.0 - 2.0 * ws);
    float sig = ((ws.z + 0.5 * ws.w) / 1.5) * 2.0 - 1.0;
    float dfade = 1.0 - smoothstep(65.0, 160.0, eye_dist);
    float disp = sig * min(oy * 0.032, 0.32) * clamp(frame.nextgen_weather2.w, 0.2, 2.0) * dfade;
    float orig_l = length(bb_off);
    vec3 bent = bb_off + r_axis * disp;
    bb_off = (orig_l > 1e-4) ? (normalize(bent) * orig_l) : bent;
  }
  world.xyz += bb_off;
  v_tree_rel = bb_off;

  v_position = world.xyz;
  // Retail Draw #1411/#1733 VS (kind-7 CProceduralModels billboards):
  //   r6 = normalize(±right + up_top) billboard corner normal;
  //   r9 = authored terrain surface normal (bn_world for facing billboards).
  v_normal = normalize(r_axis * (ox >= 0.0 ? 1.0 : -1.0) + u_axis * (oy > 0.0 ? 1.0 : 0.0));
  v_tangent = vec4(bn_world, (has_bn && mode == 0u) ? 1.0 : 0.0);
  v_uv0 = uv;
  v_uv1 = vec2(ox, oy);
  v_colour = unpackUnorm4x8(t.col_tex.x);
  v_draw = t.col_tex.z;
  v_uv2 = vec2(0.0);
  v_emissive_thresh = 0.06;
  gl_Position = frame.view_projection * world;
}
