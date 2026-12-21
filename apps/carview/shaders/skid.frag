#version 450
// carview skidmark & tyre-rut fragment shader (SPEC-VFX-AND-PARTICLES).

layout(constant_id = 0) const bool kLinearOut = false;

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
  vec4 paint_two_tone;
  vec4 paint_finish;
  vec4 damage_dirt;
  vec4 damage_zones;
  vec4 car_sun_color;
  mat4 shadow_matrix_mid;
  vec4 shadow_mid_bias;
  vec4 phase_b_params;
} frame;
layout(set = 0, binding = 2) uniform sampler2DArrayShadow shadow_map;
layout(set = 0, binding = 3) uniform sampler2D headlight_cookie;

struct HeadlightBeam {
  mat4 proj;
  vec4 origin_range;
  vec4 dir_power;
  vec4 color;
};
layout(set = 0, binding = 4) uniform Headlights {
  vec4 count_night;
  HeadlightBeam beams[24];
} headlights;

layout(set = 1, binding = 0) uniform sampler2D skid_tex;

layout(push_constant) uniform SkidPush {
  mat4 model;
  vec4 sun_dir;  // xyz towards sun, w = exposure
  vec4 up_dir;   // xyz up, w = is_rut (0 asphalt, 1 rut)
} push_c;

layout(location = 0) in vec3 v_world_pos;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec2 v_uv;
layout(location = 3) in vec4 v_color;

layout(location = 0) out vec4 out_color;

float sample_cascade(vec4 s, float layer) {
  vec2 uvc = clamp(s.xy * 0.5 + 0.5, vec2(0.0005), vec2(0.9995));
  return texture(shadow_map, vec4(uvc, layer, s.z));
}

float skid_shadow(vec3 p, vec3 n) {
  if (frame.shadow.x < 0.5) return 1.0;
  bool three_c = frame.shadow_mid_bias.y > 0.5;
  vec4 sn = frame.shadow_matrix * vec4(p + n * frame.shadow_bias.x, 1.0);
  float edge_n = max(abs(sn.x), abs(sn.y));
  bool near_ok = edge_n < 1.0 && sn.z > 0.0 && sn.z < 1.0;
  float lit_n = near_ok ? sample_cascade(sn, 0.0) : 1.0;
  if (three_c) {
    if (near_ok && edge_n < 0.80) return clamp(lit_n, 0.0, 1.0);
    vec4 sm = frame.shadow_matrix_mid * vec4(p + n * frame.shadow_mid_bias.x, 1.0);
    float edge_m = max(abs(sm.x), abs(sm.y));
    bool mid_ok = edge_m < 1.0 && sm.z > 0.0 && sm.z < 1.0;
    float lit_m = mid_ok ? sample_cascade(sm, 1.0) : 1.0;
    if (near_ok) return clamp(mix(lit_n, lit_m, smoothstep(0.80, 0.98, edge_n)), 0.0, 1.0);
    if (mid_ok && edge_m < 0.80) return clamp(lit_m, 0.0, 1.0);
    if (frame.shadow_far_bias.y > 0.5) {
      vec4 sf = frame.shadow_matrix_far * vec4(p + n * frame.shadow_far_bias.x, 1.0);
      float edge_f = max(abs(sf.x), abs(sf.y));
      float lit_f = (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) ? sample_cascade(sf, 2.0) : 1.0;
      if (mid_ok) return clamp(mix(lit_m, lit_f, smoothstep(0.80, 0.98, edge_m)), 0.0, 1.0);
      return clamp(lit_f, 0.0, 1.0);
    }
    if (mid_ok) return clamp(lit_m, 0.0, 1.0);
    return 1.0;
  }
  if (near_ok && edge_n < 0.80) return clamp(lit_n, 0.0, 1.0);
  if (frame.shadow_far_bias.y > 0.5) {
    vec4 sf = frame.shadow_matrix_far * vec4(p + n * frame.shadow_far_bias.x, 1.0);
    float edge_f = max(abs(sf.x), abs(sf.y));
    float lit_f = (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) ? sample_cascade(sf, 1.0) : 1.0;
    if (near_ok) return clamp(mix(lit_n, lit_f, smoothstep(0.80, 0.98, edge_n)), 0.0, 1.0);
    return clamp(lit_f, 0.0, 1.0);
  }
  if (near_ok) return clamp(lit_n, 0.0, 1.0);
  return 1.0;
}

vec3 encode_srgb(vec3 c) {
  c = max(c, vec3(0.0));
  return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

void main() {
  vec4 tex = texture(skid_tex, v_uv);
  // Retail FH1 CSkidMarks pixel shader (verified via XenosRecomp on live FH1FRM01):
  // linear output = tex_lin.rgb * v_color.rgb (sqrt-encoded by post.frag), alpha = tex.a * v_color.a.
  float alpha = tex.a * v_color.a;
  if (alpha <= 0.005) discard;

  vec3 col = tex.rgb * v_color.rgb;
  vec3 out_c = kLinearOut ? min(max(col, vec3(0.0)), vec3(4.0)) : encode_srgb(col);
  out_color = vec4(out_c, clamp(alpha, 0.0, 1.0));
}
