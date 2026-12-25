#version 450
precision highp int;
precision mediump float;
// carview batched/instanced soft particle fragment shader (SPEC-VFX-AND-PARTICLES).
// Matches retail Playground particles_* microcode (dual-frame flipbook crossfade,
// clip(tex.a - 0.06), two-sided NdotL + SpecLightInfluences on alpha & additive,
// premultiplied alpha output) and FM3 Line/classic particles.

layout(constant_id = 0) const bool kLinearOut = false;
layout(constant_id = 1) const bool kReverseZ = false;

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
  highp mat4 shadow_matrix;
  vec4 shadow;
  vec4 shadow_bias;
  vec4 world_fade;
  vec4 drive;
  vec4 sun_color;
  vec4 sky_color;
  vec4 ground_color;
  highp vec4 fog_color;
  vec4 fog_scatter;
  highp vec4 fog_params;
  vec4 car_light_top;
  vec4 car_light_bot;
  highp mat4 shadow_matrix_far;
  vec4 shadow_far_bias;
  vec4 env_basis_x;
  vec4 env_basis_y;
  vec4 env_basis_z;
  vec4 paint_two_tone;
  vec4 paint_finish;
  vec4 damage_dirt;
  vec4 damage_zones;
  vec4 car_sun_color;
  highp mat4 shadow_matrix_mid;
  vec4 shadow_mid_bias;
  vec4 phase_b_params;
} frame;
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

layout(set = 1, binding = 0) uniform sampler2D particle_tex;
layout(set = 1, binding = 1) uniform sampler2D scene_depth;
layout(set = 1, binding = 2) uniform sampler2D particle_grad;

layout(push_constant) uniform ParticlePush {
  highp vec4 viewport_near;  // xy = 1/width, 1/height; z = near_plane (m); w = cockpit_clip_dist (m)
  vec4 sun_dir;              // xyz towards sun in render space, w = exposure
  vec4 up_dir;               // xyz up in render space, w = has_scene_depth (0 or 1)
} push_c;

layout(location = 0) in highp vec3 v_world_pos;
layout(location = 1) in highp vec4 v_uv;
layout(location = 2) in vec4 v_color;
layout(location = 3) in vec4 v_light;
layout(location = 4) in highp vec4 v_extra;
layout(location = 5) in vec3 v_quad_normal;
layout(location = 6) in highp vec4 v_shadow_near;
layout(location = 7) in vec2 v_age_blend;
layout(location = 8) in vec3 v_spec_params;

layout(location = 0) out mediump vec4 out_color;

float sample_cascade(highp vec4 s, highp float layer) {
  highp vec2 uvc = clamp(s.xy * 0.5 + 0.5, vec2(0.0005), vec2(0.9995));
  return texture(shadow_map, vec4(uvc, layer, s.z));
}

float particle_shadow(highp vec3 p) {
  if (frame.shadow.x < 0.5) return 1.0;
  bool three_c = frame.shadow_mid_bias.y > 0.5;
  highp vec4 sn = v_shadow_near;
  highp float edge_n = max(abs(sn.x), abs(sn.y));
  if (edge_n < 0.85 && sn.z > 0.0 && sn.z < 1.0) {
    return clamp(sample_cascade(sn, 0.0), 0.0, 1.0);
  }
  bool near_ok = edge_n < 1.0 && sn.z > 0.0 && sn.z < 1.0;
  float lit_n = near_ok ? sample_cascade(sn, 0.0) : 1.0;
  if (three_c) {
    highp vec4 sm = frame.shadow_matrix_mid * vec4(p, 1.0);
    highp float edge_m = max(abs(sm.x), abs(sm.y));
    bool mid_ok = edge_m < 1.0 && sm.z > 0.0 && sm.z < 1.0;
    float lit_m = mid_ok ? sample_cascade(sm, 1.0) : 1.0;
    if (near_ok) return clamp(mix(lit_n, lit_m, smoothstep(0.85, 1.0, edge_n)), 0.0, 1.0);
    if (mid_ok && edge_m < 0.85) return clamp(lit_m, 0.0, 1.0);
    if (frame.shadow_far_bias.y > 0.5) {
      highp vec4 sf = frame.shadow_matrix_far * vec4(p, 1.0);
      highp float edge_f = max(abs(sf.x), abs(sf.y));
      float lit_f = (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) ? sample_cascade(sf, 2.0) : 1.0;
      if (mid_ok) return clamp(mix(lit_m, lit_f, smoothstep(0.85, 1.0, edge_m)), 0.0, 1.0);
      return clamp(lit_f, 0.0, 1.0);
    }
    return clamp(lit_m, 0.0, 1.0);
  }
  if (frame.shadow_far_bias.y > 0.5) {
    highp vec4 sf = frame.shadow_matrix_far * vec4(p, 1.0);
    highp float edge_f = max(abs(sf.x), abs(sf.y));
    float lit_f = (edge_f < 1.0 && sf.z > 0.0 && sf.z < 1.0) ? sample_cascade(sf, 1.0) : 1.0;
    float blend = near_ok ? smoothstep(0.85, 1.0, edge_n) : 1.0;
    return clamp(mix(lit_n, lit_f, blend), 0.0, 1.0);
  }
  return clamp(lit_n, 0.0, 1.0);
}

highp float linearize_depth(highp float d, highp float near_p) {
  if (kReverseZ) {
    return near_p / max(d, 1e-5);
  }
  const highp float far_p = 16000.0;
  return (near_p * far_p) / max(far_p - d * (far_p - near_p), 1e-4);
}

vec3 encode_srgb(vec3 c) {
  c = max(c, vec3(0.0));
  return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

void main() {
  if (v_color.a <= 0.002) discard;

  // Cockpit interior protection: keep exterior smoke/dust out of the cabin.
  float eye_dist = v_extra.w;
  if (push_c.viewport_near.w > 0.05 && eye_dist < push_c.viewport_near.w) {
    float cock_fade = smoothstep(push_c.viewport_near.w * 0.55, push_c.viewport_near.w, eye_dist);
    if (cock_fade <= 0.01) discard;
  }

  uint flags = uint(v_extra.z + 0.5);
  bool dynamic_light = (flags & 2u) != 0u;
  bool use_gradient = (flags & 8u) != 0u;
  bool untextured = (flags & 64u) != 0u;
  bool apply_fog = (flags & 128u) != 0u;

  vec4 tex = vec4(1.0);
  if (!untextured) {
    tex = texture(particle_tex, v_uv.xy);
    // Retail particles_animated*_ps: blend primary (N) and next (N+1) frames BEFORE clip(tex.a - 0.06).
    if (v_age_blend.y > 0.002) {
      vec4 tex_next = texture(particle_tex, v_uv.zw);
      tex = mix(tex, tex_next, v_age_blend.y);
    }
    if (!apply_fog && tex.a < 0.06) discard;
  }

  // Decode packed soft-particle <Density> and exact <Gradient> row V from v_extra.x when _gradient is active.
  float raw_soft = v_extra.x;
  float soft_density = raw_soft;
  if (use_gradient) {
    float grad_q = max(floor(raw_soft * 0.25) - 1.0, 0.0);
    soft_density = fract(raw_soft * 0.25) * 4.0;
    float grad_v = clamp(grad_q / 255.0, 0.005, 0.995);
    float grad_u = clamp(v_age_blend.x, 0.005, 0.995);
    vec4 tex2 = texture(particle_grad, vec2(grad_u, grad_v));
    tex *= tex2;
  }

  float alpha = tex.a * v_color.a;
  if (alpha <= 0.004) discard;

  // Retail particles_soft_*_ps: alpha *= saturate(Density * (scene_view_z - particle_view_z)).
  if (soft_density > 0.01 && push_c.up_dir.w > 0.5) {
    highp vec2 suv = clamp(gl_FragCoord.xy * push_c.viewport_near.xy, vec2(0.0), vec2(1.0));
    ivec2 dsz = textureSize(scene_depth, 0);
    ivec2 dpx = clamp(ivec2(suv * vec2(dsz)), ivec2(0), max(dsz - ivec2(1), ivec2(0)));
    highp float sd = texelFetch(scene_depth, dpx, 0).r;
    highp float near_p = max(push_c.viewport_near.z, 0.05);
    highp float z_scene = linearize_depth(sd, near_p);
    highp float z_part = linearize_depth(gl_FragCoord.z, near_p);
    highp float dz = z_scene - z_part;
    if (dz <= 0.0) discard;
    alpha *= clamp(soft_density * float(dz), 0.0, 1.0);
  }
  if (push_c.viewport_near.w > 0.05) {
    alpha *= smoothstep(push_c.viewport_near.w * 0.55, push_c.viewport_near.w, eye_dist);
  }
  if (alpha <= 0.003) discard;

  vec3 col = tex.rgb * v_color.rgb;
  // Retail particles_common_vs:325-468 lighting applies to BOTH alpha AND additive particles
  // (preserves self-emissive LightInfluences.x = 2.5 on Backfire and 3.0 on Sparks1).
  float light_w = clamp(v_light.w, 0.0, 1.0);
  if (light_w > 0.001) {
    vec3 sun_raw = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : vec3(0.9695, 0.8358, 0.5840);
    vec3 sky_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb : vec3(0.1687, 0.2229, 0.2746);
    vec3 gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb : vec3(0.1788, 0.1729, 0.1024);
    float shadow_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
    float amb_luma = dot(sky_col * 0.62 + gnd_col * 0.38, vec3(0.2125, 0.7154, 0.0721));
    float sun_luma = dot(sun_raw, vec3(0.2125, 0.7154, 0.0721));
    vec3 light_sun = mix(sun_raw, vec3(sun_luma), 0.5);
    float sh = dynamic_light ? mix(1.0, particle_shadow(v_world_pos), shadow_scale) : 1.0;

    // Two-sided quad normal facing camera: dif = max(saturate(dot(N, L)), SpecLightInfluences.z).
    vec3 view_dir = normalize(frame.eye.xyz - v_world_pos);
    vec3 n_quad = normalize(v_quad_normal);
    if (dot(view_dir, n_quad) < 0.0) n_quad = -n_quad;
    vec3 sun_dir = normalize(push_c.sun_dir.xyz);
    float ndotl = clamp(dot(n_quad, sun_dir), 0.0, 1.0);
    float dif = max(ndotl, max(v_spec_params.z, 0.0));
    float spc = 0.0;
    if (v_spec_params.x > 0.001 && v_spec_params.y > 0.001) {
      vec3 h_vec = normalize(view_dir + sun_dir);
      spc = v_spec_params.x * pow(clamp(dot(n_quad, h_vec), 0.0, 1.0), v_spec_params.y);
    }

    vec3 hl_lit = vec3(0.0);
    int n_beams = int(headlights.count_night.x + 0.5);
    float night_s = headlights.count_night.y;
    float hl_pow = v_extra.y;
    if (n_beams > 0 && night_s > 0.01 && hl_pow > 0.01) {
      vec3 hl_acc = vec3(0.0);
      for (int i = 0; i < 24; ++i) {
        if (i >= n_beams) break;
        highp vec3 to_p = v_world_pos - headlights.beams[i].origin_range.xyz;
        highp float dist = length(to_p);
        highp float range = headlights.beams[i].origin_range.w;
        if (dist > range || dist < 0.2) continue;
        highp vec4 lp = headlights.beams[i].proj * vec4(v_world_pos, 1.0);
        if (lp.w <= 0.1) continue;
        highp vec2 luv = lp.xy / lp.w * 0.5 + 0.5;
        if (luv.x < 0.0 || luv.x > 1.0 || luv.y < 0.0 || luv.y > 1.0) continue;
        float cookie = texture(headlight_cookie, luv).r;
        float att = pow(clamp(float(1.0 - dist / range), 0.0, 1.0), 1.8);
        hl_acc += headlights.beams[i].color.rgb * (cookie * att * headlights.beams[i].dir_power.w * 0.45);
      }
      vec3 hl_scaled = hl_acc * (night_s * clamp(hl_pow, 0.0, 1.5));
      hl_lit = hl_scaled / (vec3(1.0) + hl_scaled * 1.15);
    }
    vec3 amb_term = vec3(amb_luma * max(v_light.y, 0.0) + max(v_light.x, 0.0));
    vec3 sun_term = light_sun * ((dif * max(v_light.z, 0.0) + spc) * sh);
    vec3 lit = mix(vec3(1.0), amb_term + sun_term + hl_lit, light_w);
    col *= lit;
  }
  col *= push_c.sun_dir.w;

  // Distance fog applies ONLY to FM3 classic particle_{smoke,sparks,glass}.fxobj (never Playground particles_*).
  if (apply_fog && frame.sun_color.w >= 0.0) {
    highp float fog_start = frame.fog_color.w;
    highp float fog_dens = max(frame.fog_params.x, 0.0);
    float fog_amt = float(clamp(1.0 - exp2(-max(eye_dist - fog_start, 0.0) * fog_dens), 0.0, 0.85));
    col = mix(col, frame.fog_color.rgb, fog_amt);
  }

  // Retail 7e3 HDR ceiling (16.0 linear) + premultiplied output matching ONE/INVSRCALPHA & ONE/ONE.
  float a = clamp(alpha, 0.0, 1.0);
  vec3 out_c = kLinearOut ? min(max(col, vec3(0.0)), vec3(16.0)) : encode_srgb(col);
  out_color = vec4(out_c * a, a);
}
