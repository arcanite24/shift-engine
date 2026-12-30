#version 450
precision highp int;
precision highp float;
// FH2 Xbox One Depth-Faded Anti-Solar Rainbow Pass (blob_290 VS + blob_221 PS).
// Evaluates exact primary rainbow arc (40.0..42.6 deg around -sun_dir) with cosine-squared
// spectral dispersion and DepthBufferTexture terrain/building occlusion fade.

layout(set = 0, binding = 0) uniform sampler2D depth_tex;

layout(push_constant) uniform RainbowCB {
  vec4 cam_fwd;    // xyz forward (game frame), w primary_intensity
  vec4 cam_right;  // xyz right * tan_half_fov_x, w rainbow_depth_m
  vec4 cam_up;     // xyz up * tan_half_fov_y, w depth_fade_rcp
  vec4 sun_dir;    // xyz sun_dir (game frame), w near_plane
  vec4 arc_cfg;    // x center_deg(41.3), y half_width_deg(1.3), z spread(0.45), w flags(bit0=reverse_z)
} u;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

const float kHalfPi = 1.57079632679;

float linear_depth_m(vec2 uv, bool rev_z, float near_p) {
  float d = textureLod(depth_tex, clamp(uv, vec2(0.0005), vec2(0.9995)), 0.0).r;
  if (rev_z) {
    return (d <= 1e-6) ? 1e6 : (near_p / d);
  }
  return (d >= 0.999999) ? 1e6 : (near_p / max(1.0 - d, 1e-6));
}

float cos2_band(float x) {
  float c = cos(min(abs(x), 1.0) * kHalfPi);
  return c * c;
}

void main() {
  float intensity = clamp(u.cam_fwd.w, 0.0, 2.0);
  if (intensity <= 0.001) {
    out_color = vec4(0.0);
    return;
  }

  vec2 ndc = v_uv * 2.0 - 1.0;
  vec3 V = normalize(u.cam_fwd.xyz + ndc.x * u.cam_right.xyz - ndc.y * u.cam_up.xyz);
  if (V.y <= 0.0) {
    out_color = vec4(0.0);
    return;
  }

  vec3 sun_u = normalize(u.sun_dir.xyz);
  float cos_anti = clamp(-dot(V, sun_u), -1.0, 1.0);
  float ang_deg = degrees(acos(cos_anti));
  float center_deg = (u.arc_cfg.x > 1.0) ? u.arc_cfg.x : 41.3;
  float half_w = max(u.arc_cfg.y, 0.25);
  float spread = clamp(u.arc_cfg.z, 0.15, 0.90);

  // Signed spectral coordinate X in [-(1 + spread), +(1 + spread)] (inner violet -> outer red).
  float X = (ang_deg - center_deg) / half_w;
  if (abs(X) >= 1.0 + spread) {
    out_color = vec4(0.0);
    return;
  }

  // Exact blob_221 DepthBufferTexture & ground horizon occlusion fade:
  //   fade = sat(min(|scene_depth| - |rainbow_depth|, dist_to_ground) * depth_fade_rcp) * intensity
  uint flags = uint(u.arc_cfg.w + 0.5);
  bool rev_z = (flags & 1u) != 0u;
  float scene_d = linear_depth_m(v_uv, rev_z, max(u.sun_dir.w, 0.05));
  float rb_d = max(u.cam_right.w, 10.0);
  float dist_to_ground = max(V.y * rb_d, 0.0);
  float fade_rcp = max(u.cam_up.w, 1e-4);
  float fade = clamp(min(scene_d - rb_d, dist_to_ground) * fade_rcp, 0.0, 1.0) * intensity;
  if (fade <= 1e-5) {
    out_color = vec4(0.0);
    return;
  }

  // Exact blob_221 cosine-squared spectral dispersion (R outer +spread, G center 0, B inner -spread).
  vec3 spec = vec3(cos2_band(X - spread), cos2_band(X), cos2_band(X + spread));
  out_color = vec4(spec * fade, 1.0);
}
