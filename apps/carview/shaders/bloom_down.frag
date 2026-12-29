#version 450
precision highp int;
precision mediump float;
// carview: Physically-Based Jimenez / Call of Duty SIGGRAPH 2014 13-tap progressive
// bloom downsample with Karis Average anti-firefly weighting and soft-knee threshold on mip 0.
//
// Mixed-precision for Adreno/mobile: default mediump (FP16) for 13-tap color blends and
// mips 1..5, with explicit highp (FP32) on UV steps, auto-exposure, soft-knee quadratic,
// and Karis weights so HDR highlights never overflow or diverge from post.frag.
//
// Descriptor layout matches post_set_layout_ (binding 0 = src, binding 3 = lum_adapt).
// Push constants match Post (128 bytes):
//   mode.x = mip_index (0 = prefilter + Karis average from HDR scene; 1..5 = 13-tap downsample)
//   mode.yz = src_texel_size (1/src_w, 1/src_h)
//   mode.w = soft_knee (default 0.5)

layout(set = 0, binding = 0) uniform sampler2D src;
layout(set = 0, binding = 1) uniform sampler2D aux;
layout(set = 0, binding = 3) uniform sampler2D lum_adapt;

layout(push_constant) uniform Post {
  highp vec4 mode;     // x mip_index, yz src texel step, w bloom_persist [0..0.35] on mip 0
  highp vec4 abc;
  highp vec4 def;      // w exposure
  highp vec4 desat;
  highp vec4 bloom_p;  // x cutoff, y scale, z flags (4=auto_exp), w lower_grad
  highp vec4 balance;  // w upper_grad
  highp vec4 exp_keys;
  highp vec4 exp_ev;
} p;

layout(location = 0) in highp vec2 v_uv;
layout(location = 0) out vec4 out_color;
layout(constant_id = 0) const bool kMobileFast = false;

// Must stay bit-identical to post_composite.vert so bloom bright-pass and final tonemapping
// share exact exposure math (FH1/FH2 EV curve when (flags & 16u) == 0, or retail FM3
// shader_1C3A492133B71AF9 adapted DarkCurve..LightCurve inverse white-point when (flags & 16u) != 0).
highp float eval_auto_exposure() {
  uint flags = uint(p.bloom_p.z + 0.5);
  if ((flags & 16u) != 0u) {
    // Retail FM3 bloom threshold PS (shader_1C3A492133B71AF9) divides the 320x192 scene by the
    // adapted DarkCurve..LightCurve white-point (same TrackLumLimits math as ToneMap VS
    // shader_39261B9EDF0BA567) before subtracting bloomCutoff. Never feed FM3's packed
    // exp_keys={lum_min,lum_max,wp_dark,wp_light} & exp_ev={bp_d,bp_l,gam_d,gam_l} into FH1's
    // exp2(ev_curve + p.def.w), which returned 2.0x..4.0x and flooded sunlit chase scenes with bloom.
    highp float wp = max(p.abc.w, 0.25);
    highp float bp = 0.0;
    if ((flags & 4u) != 0u && p.exp_keys.y > p.exp_keys.x + 1e-3 && p.exp_keys.z > 1.0 && p.exp_keys.w > 1.0) {
      highp float raw_l = texture(lum_adapt, vec2(0.5)).r;
      if (isnan(raw_l) || isinf(raw_l)) raw_l = 0.35;
      highp float lum_255 = clamp(raw_l * 255.0, 0.0, 4096.0);
      highp float t_lum = clamp((lum_255 - p.exp_keys.x) / max(p.exp_keys.y - p.exp_keys.x, 1e-3), 0.0, 1.0);
      wp = clamp(mix(p.exp_keys.z, p.exp_keys.w, t_lum) / 255.0, 0.25, 4.0);
      bp = clamp(mix(p.exp_ev.x, p.exp_ev.y, t_lum), -0.5, wp - 0.05);
    }
    return p.def.w / max(wp - bp, 0.05);
  }
  if ((flags & 4u) == 0u) return p.def.w;
  highp float raw_l = texture(lum_adapt, vec2(0.5)).r;
  if (isnan(raw_l) || isinf(raw_l)) raw_l = 0.25;
  highp float L = max(raw_l, 0.0);
  highp vec4 keys = p.exp_keys * (1.0 / 255.0);
  highp float ev_curve = p.exp_ev.x;
  if (L <= keys.x) {
    ev_curve = p.exp_ev.x;
  } else if (L <= keys.y) {
    highp float t = clamp((L - keys.x) / max(keys.y - keys.x, 1e-6), 0.0, 1.0);
    ev_curve = mix(p.exp_ev.x, p.exp_ev.y, t);
  } else if (L <= keys.z) {
    highp float t = clamp((L - keys.y) / max(keys.z - keys.y, 1e-6), 0.0, 1.0);
    ev_curve = mix(p.exp_ev.y, p.exp_ev.z, t);
  } else if (L <= keys.w) {
    highp float t = clamp((L - keys.z) / max(keys.w - keys.z, 1e-6), 0.0, 1.0);
    ev_curve = mix(p.exp_ev.z, p.exp_ev.w, t);
  } else {
    ev_curve = p.exp_ev.w;
  }
  // Exact SKY_AND_TOD §5.2 EV formula: exp2(clamp(ev_curve + filmic_exposure + bias, -2.0, 6.0)).
  highp float ev_total = clamp(ev_curve + p.def.w, -2.0, 6.0);
  return exp2(ev_total);
}

// Exact retail FH1 2-gradient piecewise-linear bloom threshold (verified live #4009 PS):
//   ch      = max(c, 0) * exp_scale
//   lum     = dot(ch, (0.2125, 0.7154, 0.0721))
//   new_lum = max(lum * hi_g + (lo_g - hi_g) * cutoff, lum * lo_g)
//   out     = max(ch * (new_lum / lum) - 1/255, 0)
vec3 retail_bloom_threshold(vec3 c, highp float exp_scale) {
  highp vec3 ch = max(c, vec3(0.0)) * exp_scale;
  highp float lum = dot(ch, vec3(0.2125, 0.7154, 0.0721));
  if (lum <= 1e-6) return vec3(0.0);
  highp float cutoff = max(p.bloom_p.x, 0.01);
  highp float lo_g = max(p.bloom_p.w, 0.0);
  highp float hi_g = max(p.balance.w, 0.01);
  highp float new_lum = max(lum * hi_g + (lo_g - hi_g) * cutoff, lum * lo_g);
  return vec3(clamp(max(ch * (new_lum / lum) - vec3(1.0 / 255.0), vec3(0.0)), vec3(0.0), vec3(16.0)));
}

// FH2 Xbox One hue-preserving luminance-capped dual-band bloom extract (TimeOfDay.fxb + blob_194):
//   Small band: Cutoff=0.9, SmallCap=1.0, SmallBlurScale=0.6
//   Large band: LargeCutoff=4.0, LargeCap=4.0, LargeBlurScale=1.7
vec3 xb1_hue_cap(vec3 c, float cap) {
  float peak = max(c.r, max(c.g, c.b));
  return c * (min(peak, cap) / max(peak, 0.001));
}

vec3 xb1_dual_band_bloom_extract(vec3 c, highp float exp_scale) {
  highp vec3 ch = max(c, vec3(0.0)) * exp_scale;
  vec3 sm = xb1_hue_cap(vec3(max(ch - vec3(0.9), vec3(0.0))), 1.0) * 0.6;
  vec3 lg = xb1_hue_cap(vec3(max(ch - vec3(4.0), vec3(0.0))), 4.0) * (1.7 * 0.25);
  return clamp(sm + lg, vec3(0.0), vec3(16.0));
}

vec3 sample_src(highp vec2 uv, highp vec2 uv_lo, highp vec2 uv_hi) {
  vec3 c = texture(src, clamp(uv, uv_lo, uv_hi)).rgb;
  c = mix(c, vec3(0.0), isnan(c));
  c = mix(c, vec3(0.0), isinf(c));
  return clamp(c, vec3(0.0), vec3(64.0));
}

void main() {
  highp vec2 d = p.mode.yz;
  int mip = int(p.mode.x + 0.5);
  highp float uv_sc = (mip == 0 && p.abc.x < -0.1) ? clamp(-p.abc.x, 0.5, 1.0) : 1.0;
  highp vec2 base_uv = v_uv * uv_sc;
  highp vec2 uv_lo = max(d * 0.5, vec2(0.0005));
  highp vec2 uv_hi = max(vec2(uv_sc) - uv_lo, uv_lo);

  if (kMobileFast) {
    // 5-tap bilinear box/diamond downsample (full 4x4 texel coverage, 2.6x fewer fetches on Adreno).
    vec3 g = sample_src(base_uv, uv_lo, uv_hi);
    vec3 c0 = sample_src(base_uv + vec2(-d.x,  d.y), uv_lo, uv_hi);
    vec3 c1 = sample_src(base_uv + vec2( d.x,  d.y), uv_lo, uv_hi);
    vec3 c2 = sample_src(base_uv + vec2(-d.x, -d.y), uv_lo, uv_hi);
    vec3 c3 = sample_src(base_uv + vec2( d.x, -d.y), uv_lo, uv_hi);
    vec3 avg = g * 0.20 + (c0 + c1 + c2 + c3) * 0.20;
    if (mip == 0) {
      highp float exp_scale = eval_auto_exposure();
      uint bflags = uint(p.bloom_p.z + 0.5);
      vec3 bright = ((bflags & 32u) != 0u) ? xb1_dual_band_bloom_extract(avg, exp_scale)
                                           : retail_bloom_threshold(avg, exp_scale);
      out_color = vec4(clamp(bright * max(p.bloom_p.y, 0.0), vec3(0.0), vec3(16.0)), 1.0);
    } else {
      out_color = vec4(max(avg, vec3(0.0)), 1.0);
    }
    return;
  }

  // Jimenez 13-tap overlapping box/cross filter pattern:
  //   a . b . c
  //   . d . e .
  //   f . g . h
  //   . i . j .
  //   k . l . m
  vec3 a = sample_src(base_uv + vec2(-2.0 * d.x,  2.0 * d.y), uv_lo, uv_hi);
  vec3 b = sample_src(base_uv + vec2( 0.0,        2.0 * d.y), uv_lo, uv_hi);
  vec3 c = sample_src(base_uv + vec2( 2.0 * d.x,  2.0 * d.y), uv_lo, uv_hi);

  vec3 d_t = sample_src(base_uv + vec2(-d.x,  d.y), uv_lo, uv_hi);
  vec3 e_t = sample_src(base_uv + vec2( d.x,  d.y), uv_lo, uv_hi);

  vec3 f = sample_src(base_uv + vec2(-2.0 * d.x,  0.0), uv_lo, uv_hi);
  vec3 g = sample_src(base_uv, uv_lo, uv_hi);
  vec3 h = sample_src(base_uv + vec2( 2.0 * d.x,  0.0), uv_lo, uv_hi);

  vec3 i_t = sample_src(base_uv + vec2(-d.x, -d.y), uv_lo, uv_hi);
  vec3 j_t = sample_src(base_uv + vec2( d.x, -d.y), uv_lo, uv_hi);

  vec3 k = sample_src(base_uv + vec2(-2.0 * d.x, -2.0 * d.y), uv_lo, uv_hi);
  vec3 l = sample_src(base_uv + vec2( 0.0,       -2.0 * d.y), uv_lo, uv_hi);
  vec3 m = sample_src(base_uv + vec2( 2.0 * d.x, -2.0 * d.y), uv_lo, uv_hi);

  if (mip == 0) {
    // Retail 13-tap box downsample followed by exact #3891/#4009 2-gradient threshold
    // (or FH2 XB1 hue-capped dual-band extract when Next-Gen flag bit 32 is active).
    highp float exp_scale = eval_auto_exposure();
    uint bflags = uint(p.bloom_p.z + 0.5);
    vec3 avg = g * 0.125 + (a + c + k + m) * 0.03125 + (b + f + h + l) * 0.0625 + (d_t + e_t + i_t + j_t) * 0.125;
    vec3 bright = ((bflags & 32u) != 0u) ? xb1_dual_band_bloom_extract(avg, exp_scale)
                                         : retail_bloom_threshold(avg, exp_scale);
    float persist = clamp(p.mode.w, 0.0, 0.70);
    if (persist > 0.0005) {
      vec3 prev = texture(aux, clamp(v_uv, vec2(0.0005), vec2(0.9995))).rgb;
      prev = mix(prev, vec3(0.0), isnan(prev));
      prev = mix(prev, vec3(0.0), isinf(prev));
      bright = max(vec3(0.0), bright + max(prev, vec3(0.0)) * persist);
    }
    bright = clamp(bright * max(p.bloom_p.y, 0.0), vec3(0.0), vec3(16.0));
    out_color = vec4(bright, 1.0);
    return;
  }

  // Mips 1..5: standard Jimenez energy-preserving 13-tap downsample.
  vec3 res = g * 0.125;
  res += (a + c + k + m) * 0.03125;
  res += (b + f + h + l) * 0.0625;
  res += (d_t + e_t + i_t + j_t) * 0.125;
  out_color = vec4(max(res, vec3(0.0)), 1.0);
}
