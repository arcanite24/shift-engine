#version 450
// carview batched/instanced soft particle vertex shader (SPEC-VFX-AND-PARTICLES).
// Draws 6 vertices per particle instance (billboarded or velocity-aligned quad).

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
  vec4 world_fade;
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
  vec4 env_basis_x;
  vec4 env_basis_y;
  vec4 env_basis_z;
} frame;

layout(push_constant) uniform ParticlePush {
  vec4 viewport_near;  // xy = 1/width, 1/height; z = near_plane (m); w = cockpit_clip_dist (m)
  vec4 sun_dir;        // xyz towards sun in render space, w = exposure
  vec4 up_dir;         // xyz up in render space, w = has_scene_depth (0 or 1)
} push_c;

// Per-instance attributes (128 bytes, divisor = 1):
layout(location = 0) in vec4 in_pos_sx;       // xyz pos (render space), w full quad width (m)
layout(location = 1) in vec4 in_vel_sy;       // xyz vel (render space), w full quad height (m)
layout(location = 2) in vec4 in_uv_rect;      // xy primary frame UV min, zw span
layout(location = 3) in vec4 in_color;        // linear rgb, alpha
layout(location = 4) in vec4 in_light;        // LightInfluences (x=emissive, y=amb, z=sun, w=weight)
layout(location = 5) in vec4 in_extra;        // x spin_rad, y packed_soft_grad, z headlight_power, w flags
layout(location = 6) in vec4 in_uv_next;      // xy next flipbook frame UV min, zw span
layout(location = 7) in vec4 in_spec_params;  // x spec_scale, y spec_power, z min_diffuse, w max_screen_size

layout(location = 0) out vec3 v_world_pos;
layout(location = 1) out vec4 v_uv;           // xy = primary frame UV, zw = next frame UV
layout(location = 2) out vec4 v_color;
layout(location = 3) out vec4 v_light;
layout(location = 4) out vec4 v_extra;        // x packed_soft_grad, y headlight_power, z flags_low8, w eye_dist
layout(location = 5) out vec3 v_quad_normal;  // geometric quad normal in render space
layout(location = 6) out vec4 v_shadow_near;
layout(location = 7) out vec2 v_age_blend;    // x = age_u, y = flipbook crossfade blend_t
layout(location = 8) out vec3 v_spec_params;  // x = spec_scale, y = spec_power, z = min_diffuse

void main() {
  const vec2 corners[6] = vec2[6](
      vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(0.5, 0.5),
      vec2(-0.5, -0.5), vec2(0.5, 0.5), vec2(-0.5, 0.5));
  vec2 c = corners[gl_VertexIndex % 6];
  vec2 local_uv = c + 0.5;

  vec3 pos = in_pos_sx.xyz;
  vec3 to_eye = frame.eye.xyz - pos;
  float dist = length(to_eye);
  if (dist < 0.08 || in_color.a <= 0.002) {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    v_color = vec4(0.0);
    v_world_pos = pos;
    v_uv = vec4(0.0);
    v_light = vec4(0.0);
    v_extra = vec4(0.0);
    v_quad_normal = vec3(0.0, 1.0, 0.0);
    v_shadow_near = vec4(2.0);
    v_age_blend = vec2(0.0);
    v_spec_params = vec3(0.0);
    return;
  }

  vec3 view_dir = to_eye / dist;
  uint flags = uint(in_extra.w + 0.5);
  bool vel_aligned = (flags & 1u) != 0u;
  bool dynamic_light = (flags & 2u) != 0u;
  bool force_edge_fade = (flags & 16u) != 0u;
  bool facing_matches_vel = (flags & 32u) != 0u;

  // Retail particles_common_vs:107-112 max_screen_size scale + smooth fade-out saturate(4*scale - 1.2).
  // raw_sx/raw_sy are full quad diameters (corners in [-0.5, +0.5]), so compare against 2 * max_scr * dist.
  float max_scr = max(in_spec_params.w, 0.01);
  float raw_sx = max(in_pos_sx.w, 0.01);
  float raw_sy = max(in_vel_sy.w, 0.01);
  float scr_sc = min((max_scr * dist * 2.0) / max(raw_sx, raw_sy), 1.0);
  float scr_fade = clamp(4.0 * scr_sc - 1.2, 0.0, 1.0);
  float sx = raw_sx * scr_sc;
  float sy = raw_sy * scr_sc;

  vec3 right, up, quad_normal;
  if (vel_aligned && dot(in_vel_sy.xyz, in_vel_sy.xyz) > 1e-4) {
    vec3 vdir = normalize(in_vel_sy.xyz);
    vec3 side = cross(view_dir, vdir);
    float sl = length(side);
    if (sl > 1e-3) {
      right = side / sl;
      up = vdir;
      quad_normal = normalize(cross(right, up));
    } else {
      vec3 ref = abs(view_dir.y) < 0.96 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
      right = normalize(cross(ref, view_dir));
      up = cross(view_dir, right);
      quad_normal = vdir;
    }
  } else {
    vec3 ref = abs(view_dir.y) < 0.96 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 base_r = normalize(cross(ref, view_dir));
    vec3 base_u = cross(view_dir, base_r);
    // Retail particles_common_vs Mode 0 FacingMatchesVelocity: flip horizontal U when moving screen-left.
    if (facing_matches_vel && dot(base_r, in_vel_sy.xyz) < 0.0) {
      local_uv.x = 1.0 - local_uv.x;
    }
    float cs = cos(in_extra.x);
    float sn = sin(in_extra.x);
    right = base_r * cs - base_u * sn;
    up = base_r * sn + base_u * cs;
    quad_normal = view_dir;
  }

  // Retail particles_common_vs:456-463 forceEdgeOnFadeOff: alpha *= saturate(abs(dot(V, N)) * 10 - 4).
  float edge_fade = force_edge_fade ? clamp(abs(dot(view_dir, quad_normal)) * 10.0 - 4.0, 0.0, 1.0) : 1.0;

  vec3 world_p = pos + right * (c.x * sx) + up * (c.y * sy);
  v_world_pos = world_p;
  v_uv = vec4(in_uv_rect.xy + local_uv * in_uv_rect.zw, in_uv_next.xy + local_uv * in_uv_next.zw);
  v_color = vec4(max(in_color.rgb, vec3(0.0)), in_color.a * scr_fade * edge_fade);
  v_light = in_light;
  v_extra = vec4(in_extra.y, in_extra.z, float(flags & 0xFFu), dist);
  v_quad_normal = quad_normal;
  v_age_blend = vec2(float((flags >> 16u) & 0xFFu) * (1.0 / 255.0),
                     float((flags >> 8u) & 0xFFu) * (1.0 / 255.0));
  v_spec_params = in_spec_params.xyz;
  v_shadow_near = (dynamic_light && frame.shadow.x >= 0.5)
                      ? (frame.shadow_matrix * vec4(world_p, 1.0))
                      : vec4(2.0);
  gl_Position = frame.view_projection * vec4(world_p, 1.0);
}
