#version 450
precision highp int;
precision highp float;
// carview: FH2 Xbox One Tonemap-Aware HDR MSAA Resolve (blob_022 equivalent).
// Evaluates UNCLAMPED Hable filmic tonemap with live adapted exposure per MSAA subsample,
// averages in perceptual space (suppressing specular fireflies without clipping HDR highlights
// above white=11.0 / 5.5), and applies the exact algebraic quadratic inverse back to linear HDR.

layout(set = 0, binding = 0) uniform sampler2DMS msaa_hdr;
layout(set = 0, binding = 1) uniform sampler2D lum_adapt;

layout(push_constant) uniform ResolveParams {
  vec4 abc;       // A, B, C, white
  vec4 def;       // D, E, F, exposure_bias_or_scale
  vec4 meta;      // x = sample_count (2..8), y = flags (bit0=auto_exp, bit1=force_full_path), z/w unused
  vec4 exp_keys;  // 0..255 adapted luminance curve keys
  vec4 exp_ev;    // EV curve values
} u;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

float eval_exp_scale() {
  uint flags = uint(u.meta.y + 0.5);
  if ((flags & 1u) == 0u) return max(u.def.w, 1e-4);
  float raw_l = textureLod(lum_adapt, vec2(0.5), 0.0).r;
  if (isnan(raw_l) || isinf(raw_l)) raw_l = 0.25;
  float L = max(raw_l, 0.0);
  vec4 keys = u.exp_keys * (1.0 / 255.0);
  float ev_curve = u.exp_ev.x;
  if (L <= keys.x) {
    ev_curve = u.exp_ev.x;
  } else if (L <= keys.y) {
    ev_curve = mix(u.exp_ev.x, u.exp_ev.y, clamp((L - keys.x) / max(keys.y - keys.x, 1e-6), 0.0, 1.0));
  } else if (L <= keys.z) {
    ev_curve = mix(u.exp_ev.y, u.exp_ev.z, clamp((L - keys.y) / max(keys.z - keys.y, 1e-6), 0.0, 1.0));
  } else if (L <= keys.w) {
    ev_curve = mix(u.exp_ev.z, u.exp_ev.w, clamp((L - keys.z) / max(keys.w - keys.z, 1e-6), 0.0, 1.0));
  } else {
    ev_curve = u.exp_ev.w;
  }
  return exp2(clamp(ev_curve + u.def.w, -2.0, 6.0));
}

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

// Exact blob_022 algebraic inverse (D*E*F cancels identically; never clamps y to [0,1]):
//   k0 = A*(F - E) / W_val,  k1 = B*(C*F - E) / W_val
//   k2 = A*F,                k3 = B*F,                 k4 = D*F*F
//   p = k0 - k2*y (> 0 for all finite HDR x),  q = k1 - k3*y
//   x = (-q + sqrt(max(q*q + 4*k4*y*p, 0))) / (2*p)
float hable_inv_unclamped(float y, float k0, float k1, float k2, float k3, float k4) {
  float yc = max(y, 0.0);
  float p = max(k0 - k2 * yc, 1e-7);
  float q = k1 - k3 * yc;
  float disc = max(q * q + 4.0 * k4 * yc * p, 0.0);
  return max((-q + sqrt(disc)) / (2.0 * p), 0.0);
}

vec3 sanitize_rgb(vec3 rgb) {
  rgb = mix(rgb, vec3(0.0), isnan(rgb));
  rgb = mix(rgb, vec3(0.0), isinf(rgb));
  return clamp(rgb, vec3(0.0), vec3(65504.0));
}

void main() {
  ivec2 px = ivec2(gl_FragCoord.xy);
  int count = clamp(int(u.meta.x + 0.5), 1, 8);
  uint flags = uint(u.meta.y + 0.5);

  vec4 s0 = texelFetch(msaa_hdr, px, 0);
  vec3 rgb0 = sanitize_rgb(s0.rgb);
  float a0 = clamp(isnan(s0.a) ? 0.0 : s0.a, 0.0, 1.0);

  // Single-fragment fast path (equivalent to FMask == 0 uniform pixel) unless force_full_path bit is set.
  bool all_equal = ((flags & 2u) == 0u);
  vec3 samples_rgb[8];
  float a_sum = a0;
  samples_rgb[0] = rgb0;
  for (int i = 1; i < count; ++i) {
    vec4 s = texelFetch(msaa_hdr, px, i);
    vec3 rgb = sanitize_rgb(s.rgb);
    float a = clamp(isnan(s.a) ? 0.0 : s.a, 0.0, 1.0);
    samples_rgb[i] = rgb;
    a_sum += a;
    if (all_equal && any(greaterThan(abs(rgb - rgb0), vec3(1e-6)))) {
      all_equal = false;
    }
  }
  float inv_n = 1.0 / float(count);
  if (all_equal) {
    out_color = vec4(rgb0, a_sum * inv_n);
    return;
  }

  float exp_s = eval_exp_scale();
  float w_val = max(hable_unnorm(max(u.abc.w, 0.1)), 1e-5);
  float inv_w = 1.0 / w_val;
  float k0 = u.abc.x * (u.def.z - u.def.y) * inv_w;
  float k1 = u.abc.y * (u.abc.z * u.def.z - u.def.y) * inv_w;
  float k2 = u.abc.x * u.def.z;
  float k3 = u.abc.y * u.def.z;
  float k4 = u.def.x * u.def.z * u.def.z;

  vec3 tm_sum = vec3(0.0);
  for (int i = 0; i < count; ++i) {
    tm_sum += max(hable_unnorm3(samples_rgb[i] * exp_s) * inv_w, vec3(0.0));
  }
  vec3 avg_tm = tm_sum * inv_n;
  vec3 hdr_lin = vec3(hable_inv_unclamped(avg_tm.r, k0, k1, k2, k3, k4),
                      hable_inv_unclamped(avg_tm.g, k0, k1, k2, k3, k4),
                      hable_inv_unclamped(avg_tm.b, k0, k1, k2, k3, k4)) /
                 exp_s;
  out_color = vec4(clamp(hdr_lin, vec3(0.0), vec3(65504.0)), a_sum * inv_n);
}
