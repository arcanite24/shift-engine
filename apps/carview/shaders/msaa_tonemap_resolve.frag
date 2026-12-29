#version 450
precision highp int;
precision highp float;
// carview: FH2 Xbox One Tonemap-Aware HDR MSAA Resolve.
// Evaluates Hable filmic tonemap per MSAA subsample, averages in perceptual space
// (eliminating bright specular/edge fireflies), and analytically inverts the Hable
// rational quadratic back to linear HDR RGB while preserving linear alpha (SSR gloss).

layout(set = 0, binding = 0) uniform sampler2DMS msaa_hdr;

layout(push_constant) uniform ResolveParams {
  vec4 abc;   // A, B, C, white
  vec4 def;   // D, E, F, exposure
  vec4 meta;  // x = sample_count (2..8), yzw unused
} u;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

float hable_unnorm(float x) {
  float xc = max(x, 0.0);
  return (xc * (u.abc.x * xc + u.abc.z * u.abc.y) + u.def.x * u.def.y) /
             max(xc * (u.abc.x * xc + u.abc.y) + u.def.x * u.def.z, 1e-7) -
         u.def.y / max(u.def.z, 1e-6);
}

vec3 hable_unnorm3(vec3 x) {
  vec3 xc = max(x, vec3(0.0));
  return (xc * (u.abc.x * xc + u.abc.z * u.abc.y) + u.def.x * u.def.y) /
             max(xc * (u.abc.x * xc + u.abc.y) + u.def.x * u.def.z, vec3(1e-7)) -
         vec3(u.def.y / max(u.def.z, 1e-6));
}

float hable_inv_scalar(float y, float w_val, float e_over_f) {
  float yc = clamp(y, 0.0, 0.9999);
  float uu = min(yc * w_val + e_over_f, 0.9995);
  float aq = u.abc.x * (1.0 - uu);
  float bq = u.abc.y * (u.abc.z - uu);
  float cq = u.def.x * (u.def.y - uu * u.def.z);
  if (abs(aq) < 1e-6) {
    return (abs(bq) > 1e-7) ? max(-cq / bq, 0.0) : 0.0;
  }
  float disc = max(bq * bq - 4.0 * aq * cq, 0.0);
  return max((-bq + sqrt(disc)) / (2.0 * aq), 0.0);
}

void main() {
  ivec2 px = ivec2(gl_FragCoord.xy);
  int count = clamp(int(u.meta.x + 0.5), 1, 8);
  float exp_s = max(u.def.w, 1e-4);
  float w_val = max(hable_unnorm(max(u.abc.w, 0.1)), 1e-5);
  float inv_w = 1.0 / w_val;
  float e_over_f = u.def.y / max(u.def.z, 1e-6);

  vec3 tm_sum = vec3(0.0);
  float a_sum = 0.0;
  for (int i = 0; i < count; ++i) {
    vec4 s = texelFetch(msaa_hdr, px, i);
    vec3 rgb = s.rgb;
    rgb = mix(rgb, vec3(0.0), isnan(rgb));
    rgb = mix(rgb, vec3(0.0), isinf(rgb));
    rgb = clamp(rgb, vec3(0.0), vec3(64.0));
    tm_sum += clamp(hable_unnorm3(rgb * exp_s) * inv_w, vec3(0.0), vec3(0.9999));
    a_sum += clamp(isnan(s.a) ? 0.0 : s.a, 0.0, 1.0);
  }
  float inv_n = 1.0 / float(count);
  vec3 avg_tm = tm_sum * inv_n;
  vec3 hdr_lin = vec3(hable_inv_scalar(avg_tm.r, w_val, e_over_f),
                      hable_inv_scalar(avg_tm.g, w_val, e_over_f),
                      hable_inv_scalar(avg_tm.b, w_val, e_over_f)) /
                 exp_s;
  out_color = vec4(hdr_lin, a_sum * inv_n);
}
