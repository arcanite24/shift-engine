#version 450
precision highp int;
precision mediump float;
// carview: the drive's HDR post-processing chain (SPEC-SKY-AND-TOD §5, SPEC-VFX-AND-PARTICLES)
// + Phase A SOTA upgrades:
//   - XeGTAO multi-bounce + Bent Normal directional occlusion (ao_tex RGBA8)
//   - Screen-Space Contact Shadows (sscs_tex R8)
//   - Physically-based Jimenez / Dual-Kawase 6-mip bloom (aux)
//   - McGuire Tile-Max / Neighbor-Max depth-aware velocity motion blur (motion_tex, mblur_neighbor_tex)
//   - Selectable SOTA Filmic Tonemapper suite: FH1 Hable (default), AgX, GT Filmic, Khronos PBR Neutral
//
// Modes (p.mode.x):
//   0 bright pass (legacy fallback; primary bloom uses bloom_down.frag / bloom_up.frag)
//   1 blur (legacy fallback)
//   2 composite: HDR scene + DoF + McGuire/radial motion blur + XeGTAO + SSCS + god rays +
//                lens flare + Jimenez bloom -> exposure -> selected filmic tonemapper ->
//                N^3 3D LUT -> paired vignettes -> contrast/brightness + desat -> display transfer
//   3 lum_16: 16x16 centre-weighted Rec.709 luminance reduction from HDR scene
//   4 lum_adapt: 1x1 temporal adaptation from 16x16 lum grid + previous 1x1 lum
//   5 upsample_add (legacy fallback)

layout(set = 0, binding = 0) uniform sampler2D src;
layout(set = 0, binding = 1) uniform sampler2D aux;
layout(set = 0, binding = 2) uniform sampler3D lut3d;
layout(set = 0, binding = 3) uniform sampler2D lum_adapt;
layout(set = 0, binding = 4) uniform sampler2D depth_tex;
layout(set = 0, binding = 6) uniform sampler2D ao_tex;
layout(set = 0, binding = 7) uniform sampler2D sscs_tex;
layout(set = 0, binding = 8) uniform sampler2D motion_tex;
layout(set = 0, binding = 9) uniform sampler2D mblur_neighbor_tex;
layout(set = 0, binding = 10) uniform sampler2D ssr_tex;
layout(set = 0, binding = 11) uniform sampler2D vol_tex;
layout(set = 0, binding = 12) uniform sampler2D virtual_mirror_tex;

layout(set = 0, binding = 5) uniform Optical {
  highp vec4 flags_near;    // x flags (1=mblur, 2=dof, 4=god_rays, 8=lens_flare, 16=reverse_z, 32=paired_vig, 64=camera mblur, 128=backdrop blur), y near, z contrast, w brightness
  highp vec4 mblur;         // xy center uv (radial) or camera screen motion uv (flag 64), z strength [0..1], w car_protect_dist_m
  highp vec4 dof;           // x focal_distance_m, y focal_range_m, z max_blur [0..1], w sepia [0..1]
  highp vec4 sun;           // xy sun_screen_uv, z sun_visibility [0..1], w god_ray_strength
  vec4 sun_color;     // rgb sun_scatter_color, w lens_flare_strength
  vec4 vig_top_col;   // rgb color, w opacity
  highp vec4 vig_top_geom;  // xy center, zw multiplicative scale (ScaleX, ScaleY)
  vec4 vig_top_rot;   // x cos(rot), y sin(rot), z power, w unused
  vec4 vig_bot_col;   // rgb color, w opacity
  highp vec4 vig_bot_geom;  // xy center, zw multiplicative scale (ScaleX, ScaleY)
  vec4 vig_bot_rot;   // x cos(rot), y sin(rot), z power, w virtual_mirror_alpha [0..1]
  highp vec4 texel_size;    // xy 1/w, 1/h, z time_sec, w frame_jitter [0..1]
  vec4 modern_p;      // x ao_strength, y lut_size, z lut_strength, w out_alpha
  vec4 sota_p;        // x tonemapper (0=Hable, 1=AgX, 2=GT, 3=PBRNeutral), y sscs_strength, z mblur_taps (0/9/13), w gtao_bent_strength
  highp vec4 phase_b;       // x ssr_strength, y volumetric_active (>0.5), z vol_inv_w, w vol_inv_h
  vec4 display_p;     // x sdr_brightness_offset, yz tonemapWeightRange (inner, outer), w unused
  vec4 screen_fade;   // rgb fade overlay color, a fade opacity [0..1]
} opt;

layout(push_constant) uniform Post {
  highp vec4 mode;     // x mode, yz texel step, w mode-param (adapt_alpha / upsample_weight / vignette_amount)
  highp vec4 abc;      // Hable A, B, C, white
  highp vec4 def;      // Hable D, E, F, exposure (filmic_exposure+bias when auto-exp, else linear multiplier)
  vec4 desat;    // luminance weights rgb, amount s
  highp vec4 bloom_p;  // x cutoff, y scale, z flags (1=bloom, 2=lut, 4=auto_exp, 8=lut_perceptual, 16=no_gamma_sqrt), w lower_grad
  vec4 balance;  // rgb post-mod / balance, w upper_grad
  highp vec4 exp_keys; // Key_ExtraDark, Key_Dark, Key_Light, Key_ExtraLight
  highp vec4 exp_ev;   // Exp_ExtraDark, Exp_Dark, Exp_Light, Exp_ExtraLight
} p;

layout(location = 0) in highp vec2 v_uv;
layout(location = 1) flat in highp vec4 v_post_const;
layout(location = 2) flat in mediump vec2 v_post_lut;
layout(location = 0) out mediump vec4 out_color;

layout(constant_id = 0) const bool kPostCompositeOnly = false;
layout(constant_id = 1) const bool kPostEnableSota = true;
layout(constant_id = 2) const bool kPostHableOnly = false;
layout(constant_id = 3) const bool kPostViewportDrs = false;
layout(constant_id = 4) const bool kPostMobileFast = false;

mediump vec3 hable_fast(mediump vec3 x) {
  mediump float A = float(p.abc.x), B = float(p.abc.y), C = float(p.abc.z);
  mediump float D = float(p.def.x), E = float(p.def.y), F = float(p.def.z);
  return (x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F) - E / F;
}

mediump float hable_scalar_fast(mediump float x) {
  mediump float A = float(p.abc.x), B = float(p.abc.y), C = float(p.abc.z);
  mediump float D = float(p.def.x), E = float(p.def.y), F = float(p.def.z);
  return (x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F) - E / F;
}

highp vec3 hable(highp vec3 x) {
  highp float A = p.abc.x, B = p.abc.y, C = p.abc.z, D = p.def.x, E = p.def.y, F = p.def.z;
  return (x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F) - E / F;
}

highp float hable_scalar(highp float x) {
  highp float A = p.abc.x, B = p.abc.y, C = p.abc.z, D = p.def.x, E = p.def.y, F = p.def.z;
  return (x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F) - E / F;
}

// Troy Sobotka AgX (hue-preserving highlight desaturation, calibrated to 18% mid-grey).
highp vec3 tonemap_agx(highp vec3 color) {
  color = max(color, vec3(0.0));
  const highp mat3 kAgxInset = mat3(
      0.842479062253094,  0.0423282422610123, 0.0423756549057051,
      0.0784335999999992, 0.878468636469772,  0.0784336,
      0.0792237451477643, 0.0791661274605434, 0.879142973793104);
  const highp mat3 kAgxOutset = mat3(
       1.19687900512017,  -0.0528968517574562, -0.0529716355144438,
      -0.0980208811401368, 1.15190312990417,   -0.0980434501171241,
      -0.0990297440797205,-0.0989611768448433,  1.15107367264116);
  highp vec3 v = kAgxInset * color;
  const highp float kMinEv = -12.47393;
  const highp float kMaxEv = 4.026069;
  v = clamp(log2(max(v, vec3(1e-6))), vec3(kMinEv), vec3(kMaxEv));
  v = (v - kMinEv) / (kMaxEv - kMinEv);
  highp vec3 v2 = v * v;
  highp vec3 v4 = v2 * v2;
  v = +15.5 * v4 * v2 - 40.14 * v4 * v + 31.96 * v4 - 6.868 * v2 * v + 0.4298 * v2 + 0.1191 * v - 0.00232;
  highp vec3 out_srgb = clamp(kAgxOutset * v, vec3(0.0), vec3(1.0));
  return pow(out_srgb, vec3(2.2));
}

// Gran Turismo / Uchimura Filmic (Hajime Uchimura, Polyphony Digital CEDEC 2017).
mediump float gt_filmic_channel(mediump float x) {
  const mediump float P = 1.0, a = 1.0, m = 0.22, l = 0.4, c = 1.33, b = 0.0;
  const mediump float l0 = ((P - m) * l) / a;
  const mediump float S0 = m + l0;
  const mediump float S1 = m + a * l0;
  const mediump float C2 = (a * P) / (P - S1);
  const mediump float CP = -C2 / P;
  x = max(x, 0.0);
  mediump float w0 = 1.0 - smoothstep(0.0, m, x);
  mediump float w2 = step(m + l0, x);
  mediump float w1 = 1.0 - w0 - w2;
  mediump float T = m * pow(x / m, c) + b;
  mediump float S = P - (P - S1) * exp(CP * (x - S0));
  mediump float L = m + a * (x - m);
  return clamp(T * w0 + L * w1 + S * w2, 0.0, 1.0);
}

mediump vec3 tonemap_gt_filmic(mediump vec3 color) {
  return vec3(gt_filmic_channel(color.r), gt_filmic_channel(color.g), gt_filmic_channel(color.b));
}

// Khronos PBR Neutral Tone Mapper (2024 spec, exact hue fidelity for paint & liveries).
mediump vec3 tonemap_pbr_neutral(mediump vec3 color) {
  color = max(color, vec3(0.0));
  const mediump float startCompression = 0.8 - 0.04;
  const mediump float desaturation = 0.15;
  mediump float x = min(color.r, min(color.g, color.b));
  mediump float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
  color -= offset;
  mediump float peak = max(color.r, max(color.g, color.b));
  if (peak < startCompression) return clamp(color, vec3(0.0), vec3(1.0));
  const mediump float d = 1.0 - startCompression;
  mediump float newPeak = 1.0 - d * d / (peak + d - startCompression);
  color *= newPeak / max(peak, 1e-6);
  mediump float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
  return clamp(mix(color, vec3(newPeak), g), vec3(0.0), vec3(1.0));
}

// Jimenez et al. GTAO multi-bounce diffuse albedo approximation (restores warm colored crevice bounce).
mediump vec3 gtao_multi_bounce(mediump float visibility, mediump vec3 albedo_approx) {
  mediump vec3 a =  2.0404 * albedo_approx - 0.3324;
  mediump vec3 b = -4.7951 * albedo_approx + 0.6417;
  mediump vec3 c =  2.7552 * albedo_approx + 0.6903;
  mediump float v = clamp(visibility, 0.0, 1.0);
  return max(vec3(v), ((v * a + b) * v + c) * v);
}

// Must stay bit-identical to eval_auto_exposure() in bloom_down.frag so bloom bright-pass
// and final filmic tonemapping share exact exposure math (including negative EVs).
highp float eval_auto_exposure() {
  uint flags = uint(p.bloom_p.z + 0.5);
  if ((flags & 4u) == 0u) return p.def.w;
  // XML exposure curve keys (0, 4, 13, 65) scale by exact 1 / 255 into linear luminance
  // (SPEC-SKY-AND-TOD §8.1: 0.0, 0.015686, 0.050980, 0.254902).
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

highp vec2 scene_uv(highp vec2 uv) {
  if (!kPostViewportDrs) return uv;
  highp float sc = opt.display_p.w > 0.0 ? opt.display_p.w : 1.0;
  highp vec2 lo = opt.texel_size.xy * (0.5 * sc);
  highp vec2 hi = max(vec2(sc) - lo, lo);
  return clamp(uv * sc, lo, hi);
}

vec3 raw_scene(highp vec2 uv) {
  vec3 c = texture(src, scene_uv(uv)).rgb;
  c = mix(c, vec3(0.0), isnan(c));
  c = mix(c, vec3(0.0), isinf(c));
  return clamp(c, vec3(0.0), vec3(64.0));
}

bool is_sky_depth(highp float z, bool rev_z) {
  return rev_z ? (z <= 1e-4) : (z >= 0.9999);
}

highp float linear_depth_m(highp vec2 uv, bool rev_z) {
  highp float z = texture(depth_tex, scene_uv(uv)).r;
  highp float near_p = max(opt.flags_near.y, 0.05);
  if (rev_z) {
    return z <= 1e-5 ? 1e5 : near_p / z;
  }
  highp float far_p = 16000.0;
  return (near_p * far_p) / max(far_p - z * (far_p - near_p), 1e-4);
}

highp float ign_noise(highp vec2 px) {
  highp vec2 k = vec2(0.06711056, 0.00583715);
  return fract(52.9829189 * fract(dot(px, k)));
}

// McGuire et al. (2012) depth-aware velocity motion blur helpers.
highp float soft_depth_compare(highp float za, highp float zb) {
  highp float soft_z = max(0.06 * min(za, zb), 0.25);
  return clamp(1.0 - (za - zb) / soft_z, 0.0, 1.0);
}

highp float cone_weight(highp float d, highp float v) {
  if (v <= 1e-5) return 0.0;
  return clamp(1.0 - d / v, 0.0, 1.0);
}

highp float cylinder_weight(highp float d, highp float v) {
  if (v <= 1e-5) return 0.0;
  return 1.0 - smoothstep(0.95 * v, 1.05 * v, d);
}

// Exact retail FH1 rotated elliptical vignette (verified against live #4145/#4146 ToneMap PS):
//   r8 = (uv - 0.5) + vec2(PosX, PosY)
//   r3 = vec2(ScaleX * (cos(a) * r8.x * aspect + sin(a) * r8.y),
//             ScaleY * (-sin(a) * r8.x * aspect + cos(a) * r8.y))
// Exact retail #4145/#4146 rotated elliptical vignette (verified live FH1FRM01 microcode):
//   r8 = (0.5 - uv) + (PosX, PosY)
//   r3 = (ScaleX * (cos*r8.x*aspect + sin*r8.y), ScaleY * (-sin*r8.x*aspect + cos*r8.y))
//   m  = clamp(pow(dot(r3, r3), Power * 0.5), 0, 1)
// Retail splits the screen strictly at y = 0.5 (top 360px = VignetteTop, bottom 360px = VignetteBottom).
float eval_rotated_vignette(vec2 uv, vec4 geom, vec4 rot, float aspect) {
  vec2 d = (vec2(0.5) - uv) + geom.xy;
  vec2 da = vec2(d.x * aspect, d.y);
  vec2 r = vec2(rot.x * da.x + rot.y * da.y, -rot.y * da.x + rot.x * da.y);
  vec2 vp = r * max(geom.zw, vec2(0.0));
  float vig_half_power = max(rot.z, 0.25) * 0.5;
  return clamp(pow(max(dot(vp, vp), 0.0), vig_half_power), 0.0, 1.0);
}

float hash12(vec2 q) {
  vec3 p3 = fract(vec3(q.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

float procedural_lens_dirt(vec2 uv) {
  vec2 g1 = floor(uv * vec2(18.0, 11.0));
  vec2 f1 = fract(uv * vec2(18.0, 11.0)) - 0.5;
  float r1 = hash12(g1);
  float speck1 = (1.0 - smoothstep(0.05, 0.32, length(f1 - (vec2(hash12(g1 + 7.1), hash12(g1 + 19.3)) - 0.5) * 0.45))) *
                 step(0.74, r1);
  vec2 g2 = floor(uv * vec2(9.0, 6.0));
  vec2 f2 = fract(uv * vec2(9.0, 6.0)) - 0.5;
  float r2 = hash12(g2 + 41.0);
  float smudge = (1.0 - smoothstep(0.05, 0.45, length(f2))) * step(0.78, r2) * 0.65;
  return clamp(speck1 * 0.7 + smudge, 0.0, 1.0);
}

void main() {
  int mode = kPostCompositeOnly ? 2 : int(p.mode.x + 0.5);
  if (!kPostCompositeOnly && mode == 5) {
    // Retail #4001 (DownSample16XGammaCorrect): 4x4 full-cell linear RGB box average -> sqrt(avg).
    highp float lsc = opt.display_p.w > 0.0 ? opt.display_p.w : 1.0;
    highp vec2 luv = v_uv * lsc;
    highp vec2 step_uv = p.mode.yz * lsc;
    highp vec3 avg_lin = vec3(0.0);
    for (int gy = 0; gy < 4; ++gy) {
      for (int gx = 0; gx < 4; ++gx) {
        highp vec2 off = (vec2(float(gx) - 1.5, float(gy) - 1.5)) * step_uv;
        vec3 ci = texture(src, clamp(luv + off, vec2(0.0005), vec2(lsc - 0.0005))).rgb;
        ci = mix(ci, vec3(0.0), bvec3(isnan(ci.r) || isinf(ci.r), isnan(ci.g) || isinf(ci.g), isnan(ci.b) || isinf(ci.b)));
        avg_lin += min(max(vec3(ci), vec3(0.0)), vec3(16.0));
      }
    }
    out_color = vec4(sqrt(avg_lin * (1.0 / 16.0)), 1.0);
    return;
  }
  if (!kPostCompositeOnly && mode == 6) {
    // Retail #4003 (DownSample16XGammaCorrect): 4x4 box from stage1 sqrt buffer -> linear avg -> sqrt.
    highp vec2 step_uv = p.mode.yz;
    highp vec3 avg_lin = vec3(0.0);
    for (int gy = 0; gy < 4; ++gy) {
      for (int gx = 0; gx < 4; ++gx) {
        highp vec2 off = (vec2(float(gx) - 1.5, float(gy) - 1.5)) * step_uv;
        highp vec3 cs = max(texture(src, clamp(v_uv + off, vec2(0.0005), vec2(0.9995))).rgb, vec3(0.0));
        avg_lin += cs * cs;
      }
    }
    out_color = vec4(sqrt(avg_lin * (1.0 / 16.0)), 1.0);
    return;
  }
  if (!kPostCompositeOnly && mode == 3) {
    // Retail #4005/#4007 (16x16 reduction from 64x32 sqrt buffer):
    // 4-tap horizontal average in sqrt space -> square to linear -> 2-tap vertical linear average -> Rec.709 lum.
    highp vec2 step_uv = p.mode.yz;
    highp vec3 avg_lin = vec3(0.0);
    for (int gy = 0; gy < 2; ++gy) {
      highp vec3 row_sqrt = vec3(0.0);
      highp float oy = (float(gy) - 0.5) * step_uv.y;
      for (int gx = 0; gx < 4; ++gx) {
        highp float ox = (float(gx) - 1.5) * step_uv.x;
        row_sqrt += max(texture(src, clamp(v_uv + vec2(ox, oy), vec2(0.0005), vec2(0.9995))).rgb, vec3(0.0));
      }
      row_sqrt *= 0.25;
      avg_lin += row_sqrt * row_sqrt;
    }
    highp vec3 c = avg_lin * 0.5;
    highp float lum = dot(c, vec3(0.2125, 0.7154, 0.0721));
    highp float w_inner = opt.display_p.y;
    highp float w_outer = opt.display_p.z;
    highp float w = 1.0;
    // XB1 Next-Gen full grading (flag bit 64) already uses the Durango Cockpit exposure curve
    // (Keys=[0,7,35,101]) calibrated for full-frame metering; skip the 360 center-window mask to
    // avoid double-compensating cockpit exposure (~1.2 EV dash crush). Retail Pure is untouched.
    uint lum_flags = uint(p.bloom_p.z + 0.5);
    if ((lum_flags & 64u) == 0u && w_outer > w_inner + 1e-4) {
      highp float dv = 0.5 - abs(v_uv.y - 0.5);
      highp float u = clamp((dv - w_inner) / (w_outer - w_inner), 0.0, 1.0);
      w = u * u * (3.0 - 2.0 * u);
    }
    out_color = vec4(lum * w, w, 0.0, 1.0);
    return;
  }
  if (!kPostCompositeOnly && mode == 4) {
    // 1x1 linear-space temporal adaptation (SPEC-SKY-AND-TOD §§5.2, 8.1):
    // 8x8 bilinear taps over the 16x16 grid = full 256-cell arithmetic Rec.709 average,
    // adapted linearly with ToneMapeDelay = 0.075 current-frame weight (tau = 0.42725 s at 30 fps).
    highp float sum_l = 0.0, sum_w = 0.0;
    for (int y = 0; y < 8; ++y) {
      for (int x = 0; x < 8; ++x) {
        highp vec2 uv = (vec2(float(x), float(y)) + 0.5) / 8.0;
        highp vec2 s = texture(src, uv).rg;
        sum_l += s.r;
        sum_w += s.g;
      }
    }
    highp float l_frame = sum_l / max(sum_w, 1e-4);
    if (isnan(l_frame) || isinf(l_frame)) l_frame = 0.25;
    l_frame = clamp(l_frame, 1e-4, 16.0);
    highp float l_prev = texture(aux, vec2(0.5)).r;
    if (isnan(l_prev) || isinf(l_prev) || l_prev <= 0.0) l_prev = l_frame;
    l_prev = clamp(l_prev, 1e-4, 16.0);
    highp float alpha = clamp(p.mode.w, 0.0, 1.0);
    highp float l_adapt = clamp(mix(l_prev, l_frame, alpha), 1e-4, 16.0);
    if (alpha < 0.999) {
      // Bound per-frame exposure jump to +/-0.25 EV (2^-0.25 .. 2^+0.25) so camera cuts stay smooth.
      l_adapt = clamp(l_adapt, l_prev * 0.8408964, l_prev * 1.1892071);
    }
    out_color = vec4(l_adapt, l_frame, 0.0, 1.0);
    return;
  }
  if (!kPostCompositeOnly && mode == 0) {
    float exp_scale = v_post_const.x;
    vec2 t = p.mode.yz;
    vec3 c = 0.25 * (raw_scene(v_uv + vec2(-t.x, -t.y)) + raw_scene(v_uv + vec2(t.x, -t.y)) +
                     raw_scene(v_uv + vec2(-t.x, t.y)) + raw_scene(v_uv + vec2(t.x, t.y))) * exp_scale;
    float lum = dot(c, vec3(0.2125, 0.7154, 0.0721));
    float cutoff = max(p.bloom_p.x, 0.01);
    float lo_g = max(p.bloom_p.w, 0.0);
    float hi_g = max(p.balance.w, 0.01);
    float mapped = max(lo_g * lum, hi_g * (lum - cutoff) + lo_g * cutoff);
    vec3 bright = max(c * (mapped / max(lum, 1e-4)) - vec3(cutoff), vec3(0.0));
    out_color = vec4(bright, 1.0);
    return;
  }
  if (!kPostCompositeOnly && mode == 1) {
    const float w[3] = float[](0.2270270, 0.3162162, 0.0702703);
    const float o[3] = float[](0.0, 1.3846154, 3.2307692);
    vec3 c = texture(src, v_uv).rgb * w[0];
    for (int i = 1; i < 3; ++i) {
      c += texture(src, v_uv + p.mode.yz * o[i]).rgb * w[i];
      c += texture(src, v_uv - p.mode.yz * o[i]).rgb * w[i];
    }
    out_color = vec4(c, 1.0);
    return;
  }
  if (!kPostCompositeOnly && mode == 5) {
    vec3 cur = texture(src, v_uv).rgb * p.mode.y;
    vec3 prev = texture(aux, v_uv).rgb * p.mode.z;
    out_color = vec4(cur + prev, 1.0);
    return;
  }

  // Mode 2: Final composite.
  uint flags = uint(p.bloom_p.z + 0.5);
  uint oflags = uint(opt.flags_near.x + 0.5);
  bool rev_z = (oflags & 16u) != 0u;
  float exp_scale = v_post_const.x;
  vec4 scene_rgba = texture(src, scene_uv(v_uv));
  vec3 scene_raw = min(max(scene_rgba.rgb, vec3(0.0)), vec3(64.0));
  float scene_gloss = clamp(scene_rgba.a, 0.0, 1.0);

  // Lightweight optical FX (god rays, lens flare, DoF, backdrop blur, virtual mirror) stay active
  // on the lean Hable/non-SOTA composite pipeline so daytime Colorado avoids the giant SOTA uber-shader.
  bool need_depth_pix =
      (((oflags & 1u) != 0u && opt.mblur.z > 0.005) || ((oflags & 2u) != 0u && opt.dof.z > 0.005)) ||
      (kPostEnableSota &&
       (opt.phase_b.x > 0.001 || opt.phase_b.y > 0.5 || opt.modern_p.x > 0.001 || opt.sota_p.y > 0.001));
  highp float pix_dist = need_depth_pix ? linear_depth_m(v_uv, rev_z) : 100.0;

  // Phase B Hi-Z Stochastic SSR composite with 4-tap depth-aware bilateral upsample when half-res (RT-14):
  // seamlessly blends crisp screen-space reflections over the underlying GGX dynamic cubemap fallback
  // on glossy car clearcoat, wet roads, and lakes with zero 2-px silhouette halos.
  if (kPostEnableSota && opt.phase_b.x > 0.001) {
    ivec2 depth_sz = textureSize(depth_tex, 0);
    ivec2 ssr_sz = textureSize(ssr_tex, 0);
    vec4 ssr;
    if (ssr_sz.x > 1 && ssr_sz.x < depth_sz.x) {
      highp vec2 lr_size = vec2(ssr_sz);
      highp vec2 lr_inv = 1.0 / max(lr_size, vec2(1.0));
      highp vec2 lr_coord = v_uv * lr_size - vec2(0.5);
      highp vec2 lr_base = floor(lr_coord);
      highp vec2 f = clamp(lr_coord - lr_base, vec2(0.0), vec2(1.0));
      const highp vec2 kTapOff[4] = vec2[4](vec2(0.5, 0.5), vec2(1.5, 0.5), vec2(0.5, 1.5), vec2(1.5, 1.5));
      highp float sp_w[4] = float[4]((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
      highp float z_tol = max(pix_dist * 0.06, 0.35);
      vec4 acc = vec4(0.0);
      highp float w_sum = 0.0;
      vec4 best_s = vec4(0.0);
      highp float best_dz = 1e9;
      for (int i = 0; i < 4; ++i) {
        highp vec2 suv = clamp((lr_base + kTapOff[i]) * lr_inv, vec2(0.001), vec2(0.999));
        highp float sd = linear_depth_m(suv, rev_z);
        highp float dz = abs(sd - pix_dist);
        vec4 sv = texture(ssr_tex, suv);
        if (dz < best_dz) {
          best_dz = dz;
          best_s = sv;
        }
        highp float w = sp_w[i] * exp(-dz / z_tol);
        acc += sv * float(w);
        w_sum += w;
      }
      ssr = w_sum > 1e-4 ? (acc / float(w_sum)) : best_s;
    } else {
      ssr = texture(ssr_tex, clamp(v_uv, vec2(0.001), vec2(0.999)));
    }
    if (ssr.a > 0.002) {
      float w_ssr = clamp(ssr.a * opt.phase_b.x, 0.0, 0.85);
      // Energy-conserving Fresnel-weighted composite: preserve sunlit diffuse albedo & direct
      // highlights on glossy clearcoat/wet roads while allowing full reflections on water/chrome.
      vec3 diff_floor = scene_raw * (1.0 - 0.38 * w_ssr);
      scene_raw = mix(scene_raw, max(ssr.rgb, diff_floor), w_ssr);
    }
  }

  // Resolution & true aspect-ratio scale (normalized to 720p reference so 4K/ultrawide match 720p/1080p weight).
  highp float res_scale = clamp((1.0 / max(opt.texel_size.y, 1e-5)) / 720.0, 0.5, 6.0);
  highp float aspect = v_post_const.z;

  // Depth of Field (Poisson bokeh gather driven by TrackSettings focal parameters).
  if ((oflags & 2u) != 0u && opt.dof.z > 0.005) {
    highp float focal_d = max(opt.dof.x, 2.0);
    highp float focal_rng = max(opt.dof.y, 6.0);
    // 128: a UI popup's backdrop, blurred evenly at any depth.
    float coc = (oflags & 128u) != 0u ? opt.dof.z
                                      : float(clamp((abs(pix_dist - focal_d) - 4.0) / focal_rng, 0.0, 1.0)) * opt.dof.z;
    if (coc > 0.02) {
      if ((oflags & 128u) != 0u) {
        // Fast Pause/UI backdrop blur: use the pre-filtered quarter-res bloom mip when available
        // (avoids 21 full-4K HDR fetches), falling back to a 9-tap disk when bloom is off.
        highp vec2 rad = opt.texel_size.xy * (coc * 4.2 * res_scale);
        vec3 acc = scene_raw * 1.0;
        float wsum = 1.0;
        if ((flags & 1u) != 0u) {
          const vec2 r1[4] = vec2[4](vec2(0.55, 0.0), vec2(-0.55, 0.0), vec2(0.0, 0.55), vec2(0.0, -0.55));
          for (int i = 0; i < 4; ++i) {
            acc += raw_scene(clamp(v_uv + r1[i] * rad, vec2(0.001), vec2(0.999))) * 0.72;
            wsum += 0.72;
          }
          const vec2 r2[4] = vec2[4](vec2(1.0, 1.0), vec2(-1.0, 1.0), vec2(1.0, -1.0), vec2(-1.0, -1.0));
          for (int i = 0; i < 4; ++i) {
            acc += texture(aux, clamp(v_uv + r2[i] * rad * 1.25, vec2(0.001), vec2(0.999))).rgb * 0.65;
            wsum += 0.65;
          }
        } else {
          const vec2 r1[4] = vec2[4](vec2(0.38, 0.0), vec2(-0.38, 0.0), vec2(0.0, 0.38), vec2(0.0, -0.38));
          for (int i = 0; i < 4; ++i) {
            acc += raw_scene(clamp(v_uv + r1[i] * rad, vec2(0.001), vec2(0.999))) * 0.78;
            wsum += 0.78;
          }
          const vec2 r2[4] = vec2[4](vec2(0.707, 0.707), vec2(-0.707, 0.707), vec2(0.707, -0.707), vec2(-0.707, -0.707));
          for (int i = 0; i < 4; ++i) {
            acc += raw_scene(clamp(v_uv + r2[i] * rad, vec2(0.001), vec2(0.999))) * 0.46;
            wsum += 0.46;
          }
        }
        scene_raw = mix(scene_raw, acc / wsum, coc);
      } else {
        const vec2 poisson[8] = vec2[8](
            vec2(-0.707, -0.707), vec2(0.707, -0.707), vec2(-0.707, 0.707), vec2(0.707, 0.707),
            vec2(1.0, 0.0), vec2(-1.0, 0.0), vec2(0.0, 1.0), vec2(0.0, -1.0));
        highp vec2 rad = opt.texel_size.xy * (coc * 5.5 * res_scale);
        vec3 acc = scene_raw;
        float wsum = 1.0;
        for (int i = 0; i < 8; ++i) {
          highp vec2 suv = clamp(v_uv + poisson[i] * rad, vec2(0.001), vec2(0.999));
          highp float sd = linear_depth_m(suv, rev_z);
          float w = (sd + 1.5 < pix_dist && pix_dist > focal_d) ? 0.15 : 1.0;
          acc += raw_scene(suv) * w;
          wsum += w;
        }
        scene_raw = mix(scene_raw, acc / wsum, coc);
      }
    }
  }

  // Motion Blur: McGuire Tile-Max / Neighbor-Max depth-aware velocity reconstruction (Tier 1-3)
  // driven by true per-object motion vectors (player car carries exact near-zero relative velocity
  // right up to its sharp silhouette while road 1 px outside the bumper blurs cleanly and passing
  // AI/traffic vehicles streak naturally), or on Tier 0 the camera-motion blur (driving) or
  // the radial blur (photo mode).
  if ((oflags & 1u) != 0u && opt.mblur.z > 0.005) {
    int mcguire_taps = kPostEnableSota ? int(opt.sota_p.z + 0.5) : 0;
    if (kPostEnableSota && mcguire_taps >= 7) {
      highp float far_fade_mb = 1.0 - smoothstep(180.0, 480.0, float(pix_dist));
      // Small +/-0.25-tile stochastic offset eliminates 16x16 NeighborMax tile boundaries.
      highp vec2 tile_sz_uv = opt.texel_size.xy * 16.0;
      highp float tj_x = fract(ign_noise(gl_FragCoord.xy + vec2(17.0, 31.0)) + opt.texel_size.w * 0.61803399) - 0.5;
      highp float tj_y = fract(ign_noise(gl_FragCoord.xy + vec2(53.0, 11.0)) + opt.texel_size.w * 0.38196601) - 0.5;
      highp vec2 vn_uv = clamp(v_uv + vec2(tj_x, tj_y) * (tile_sz_uv * 0.5), vec2(0.001), vec2(0.999));
      highp vec2 vn = texture(mblur_neighbor_tex, vn_uv).rg;
      // Retail 180-deg shutter full diameter = 0.50 * vel_uv at motionBlurAmount=0.50:
      // sampling t in [-1, +1] uses half_shutter = 0.5 * motionBlurAmount = 0.25.
      highp float half_shutter = 0.5 * clamp(opt.mblur.z, 0.0, 2.0);
      vn *= half_shutter;
      highp vec2 inv_texel = 1.0 / max(opt.texel_size.xy, vec2(1e-6));
      highp float max_px = 12.0 * res_scale;
      highp float vn_px = length(vn * inv_texel);
      if (vn_px > max_px) {
        vn *= (max_px / vn_px);
        vn_px = max_px;
      }
      // Player-car pixels carry negative signed depth in motion_tex.a: isolate from background/road bleed.
      highp vec4 mv_c = texture(motion_tex, v_uv);
      bool center_is_player = (mv_c.a < 0.0);
      highp float protect_m = max(opt.mblur.w, 0.0);
      bool center_fg_sota = center_is_player || ((protect_m > 0.05) && (pix_dist < protect_m));
      if (!center_fg_sota && pix_dist < 5000.0 && far_fade_mb > 0.01 && vn_px > 0.35) {
        highp vec2 vc = mv_c.rg * half_shutter;
        highp float vc_px = min(length(vc * inv_texel), max_px);
        if (length(vc * inv_texel) > max_px) vc *= (max_px / max(length(vc * inv_texel), 1e-6));
        highp float jitter = fract(ign_noise(gl_FragCoord.xy) + opt.texel_size.w * 0.61803399) - 0.5;
        int n_taps = clamp(mcguire_taps, 7, 15);
        // Normalize center weight by tap count so 9-tap (LOW) and 13-tap (HIGH) keep consistent blend ratio.
        highp float wsum = (float(n_taps) / 8.0) / max(vc_px, 0.5);
        highp vec3 acc = scene_raw;
        acc *= wsum;
        for (int i = 0; i < n_taps; ++i) {
          highp float t = ((float(i) + 0.5 + jitter) / float(n_taps) - 0.5) * 2.0;
          // Jimenez dual-velocity split: odd taps sample along local vc when moving so cross-moving AI cars
          // blur along their own trajectory instead of inheriting the road's NeighborMax vector.
          bool use_vc = ((i & 1) == 1) && (vc_px > 0.75);
          highp vec2 dir_uv = use_vc ? vc : vn;
          highp float dir_px = use_vc ? vc_px : vn_px;
          highp vec2 suv = clamp(v_uv + dir_uv * t, vec2(0.001), vec2(0.999));
          highp vec4 mv_s = texture(motion_tex, suv);
          bool tap_is_player = (mv_s.a < 0.0);
          highp float ds = abs(mv_s.a);
          if (tap_is_player != center_is_player || tap_is_player || (protect_m > 0.05 && ds < protect_m)) continue;
          highp vec2 vs = (ds > 5000.0) ? vec2(0.0) : (mv_s.rg * half_shutter);
          highp float vs_px = min(length(vs * inv_texel), max_px);
          highp float sample_d_px = abs(t) * dir_px;
          highp float f = soft_depth_compare(ds, pix_dist);
          highp float b = soft_depth_compare(pix_dist, ds);
          highp float dir_align = 1.0;
          if (vs_px > 0.5 && dir_px > 0.5) {
            dir_align = max(abs(dot(normalize(vs), normalize(dir_uv))), 0.15);
          }
          highp float ay = (f * cone_weight(sample_d_px, vs_px) + b * cone_weight(sample_d_px, vc_px) +
                            cylinder_weight(sample_d_px, vs_px) * cylinder_weight(sample_d_px, vc_px) * 2.0) *
                           dir_align;
          highp vec3 s_col = raw_scene(suv);
          acc += s_col * ay;
          wsum += ay;
        }
        scene_raw = mix(scene_raw, vec3(acc / max(wsum, 1e-4)), far_fade_mb);
      }
    } else if (kPostEnableSota && (mcguire_taps == 5 || mcguire_taps == 6)) {
      // Retail FH1 (#3928/#3930/#4033) & FH2 TU2 (#2807/#2809/#2842) per-pixel 5-tap motion blur:
      // zero TileMax/NeighborMax dilation. Velocity computes vel_ndc = 2.0 * vel_uv, applies soft
      // rolloff v_scaled = v_len + (v_len * rolloff_k) / (1 + (v_len * 16.66667)^4) (FH1 c133.w=1.0,
      // FH2 #2807=0.83770), radially clamps length <= 0.10 NDC (preserving exact blur angle),
      // scales full UV span by c42.x=0.25 (max 0.025 UV diameter / +/-0.0125 half-span = 16 px @ 1280),
      // isolates player car & depth discontinuities, and gathers 5 equal 0.20 taps with 3 independent jitters.
      highp float far_fade_mb = 1.0 - smoothstep(180.0, 480.0, float(pix_dist));
      highp float protect_m = max(opt.mblur.w, 0.0);
      highp vec4 mv_c = texture(motion_tex, v_uv);
      bool center_is_player = (mv_c.a < 0.0);
      bool center_fg = center_is_player || ((protect_m > 0.05) && (pix_dist < protect_m));
      highp float amount_scale = clamp(opt.mblur.z * 2.0, 0.0, 1.0);
      highp vec2 vel_ndc = center_fg ? vec2(0.0) : (mv_c.rg * 2.0);
      highp float v_len = length(vel_ndc);
      highp float x = v_len * 16.66667;
      highp float x2 = x * x;
      highp float rolloff_k = (mcguire_taps == 6) ? 0.83770 : 1.0;
      highp float v_scaled = v_len + (v_len * rolloff_k) / (1.0 + x2 * x2);
      // Retail #3928 radial magnitude clamp (preserves exact blur direction; zero 45-deg box distortion).
      highp float v_clamped = min(v_scaled, 0.10);
      highp vec2 vel_unpacked = (v_len > 1e-5) ? (vel_ndc * (v_clamped / v_len)) : vec2(0.0);
      // Retail #4033 full diameter = vel_ndc * c42.x(0.25) = 0.50 * vel_uv (180-deg shutter; half-span <= 0.0125 UV).
      highp vec2 full_span_uv = vel_unpacked * (0.25 * amount_scale);
      highp float full_len = length(full_span_uv);
      highp float max_full_uv = 0.025 * amount_scale;
      if (full_len > max_full_uv && full_len > 1e-6) full_span_uv *= (max_full_uv / full_len);
      highp vec2 inv_texel = 1.0 / max(opt.texel_size.xy, vec2(1e-6));
      highp float span_px = 0.5 * length(full_span_uv * inv_texel);
      if (!center_fg && pix_dist < 5000.0 && far_fade_mb > 0.01 && span_px > 0.35) {
        // Retail #4033 3 independent jitter channels in [-0.07, +0.07] (c42.z = 0.70).
        highp float j0 = (fract(ign_noise(gl_FragCoord.xy) + opt.texel_size.w * 0.61803399) * 0.20 - 0.10) * 0.70;
        highp float j1 = (fract(ign_noise(gl_FragCoord.xy + vec2(37.0, 17.0)) + opt.texel_size.w * 0.38196601) * 0.20 - 0.10) * 0.70;
        highp float j2 = (fract(ign_noise(gl_FragCoord.xy + vec2(13.0, 71.0)) + opt.texel_size.w * 0.75487767) * 0.20 - 0.10) * 0.70;
        highp float tap_t[5] = float[5](-0.50 + j1, -0.25 + j2, 0.0 + j0, 0.25 + j1, 0.50 + j1);
        highp float depth_thresh = max(pix_dist * 0.25, 3.0);
        highp vec3 acc = vec3(0.0);
        for (int i = 0; i < 5; ++i) {
          highp vec2 suv = clamp(v_uv + full_span_uv * tap_t[i], vec2(0.001), vec2(0.999));
          highp vec4 mv_s = texture(motion_tex, suv);
          bool tap_is_player = (mv_s.a < 0.0);
          highp float tap_dist = abs(mv_s.a);
          bool sample_fg = tap_is_player || ((protect_m > 0.05) && (tap_dist < protect_m));
          bool depth_edge = abs(tap_dist - pix_dist) > depth_thresh;
          bool fg_still = (tap_dist < pix_dist - 0.4) && (dot(mv_s.rg, mv_s.rg) < dot(mv_c.rg, mv_c.rg) * 0.0625);
          acc += (sample_fg || fg_still || depth_edge) ? scene_raw : raw_scene(suv);
        }
        scene_raw = mix(scene_raw, vec3(acc * 0.20), far_fade_mb);
      }
    } else if ((oflags & 64u) != 0u) {
      // Tier-0 driving motion blur: combines camera rotation motion (mblur.xy) with a depth-faded
      // forward radial speed streak on near road/barriers/roadside props while keeping the player
      // car (car_mask) and distant sky/mountains (far_fade) razor sharp.
      highp float protect_m = max(opt.mblur.w, 0.0);
      float car_mask = protect_m > 0.05 ? float(smoothstep(protect_m * 0.70, protect_m * 1.10, pix_dist)) : 1.0;
      float far_fade = 1.0 - smoothstep(140.0, 420.0, float(pix_dist));
      highp vec2 rad_v = v_uv - vec2(0.5, 0.44);
      float rad_w = smoothstep(0.05, 0.62, float(length(rad_v)));
      highp vec2 span = (opt.mblur.xy + rad_v * (0.105 * rad_w)) * (opt.mblur.z * car_mask * far_fade);
      highp float span_len = length(span);
      if (span_len > 0.028) span *= (0.028 / span_len);
      if (dot(span, span) > dot(opt.texel_size.xy, opt.texel_size.xy) * 0.25) {
        if (!kPostEnableSota) {
          highp float j = fract(ign_noise(gl_FragCoord.xy) + opt.texel_size.w * 0.61803399) - 0.5;
          vec3 acc = vec3(0.0);
          for (int k = 0; k < 8; ++k) {
            highp float t = (float(k) + 0.5 + j * 0.65) * 0.125 - 0.5;
            acc += raw_scene(clamp(v_uv - span * t, vec2(0.001), vec2(0.999)));
          }
          scene_raw = acc * 0.125;
        } else {
          vec3 acc = vec3(0.0);
          for (int k = 0; k < 8; ++k) {
            highp float t = (float(k) + 0.5) * 0.125 - 0.5;
            acc += raw_scene(clamp(v_uv - span * t, vec2(0.001), vec2(0.999)));
          }
          scene_raw = acc * 0.125;
        }
      }
    } else {
      // Tier-0 radial blur around mblur.xy (photo mode's shutter blur).
      highp vec2 to_edge = v_uv - opt.mblur.xy;
      float r = float(length(to_edge));
      highp float protect_m = max(opt.mblur.w, 0.0);
      float car_mask = protect_m > 0.05 ? float(smoothstep(protect_m * 0.75, protect_m * 1.45, pix_dist)) : 1.0;
      float blur_w = smoothstep(0.10, 0.85, r) * opt.mblur.z * car_mask;
      if (blur_w > 0.005) {
        highp vec2 step_uv = to_edge * (blur_w * 0.032);
        vec3 acc = scene_raw * 0.28;
        float wsum = 0.28;
        for (int k = 1; k <= 5; ++k) {
          float fk = float(k) / 5.0;
          float wt = 0.18 * (1.0 - 0.55 * fk);
          acc += raw_scene(v_uv - step_uv * fk) * wt;
          wsum += wt;
        }
        scene_raw = acc / wsum;
      }
    }
  }

  vec3 c_lin = scene_raw * exp_scale;

  // XeGTAO multi-bounce diffuse occlusion + Bent-Normal directional darkening
  // with 4-tap depth-aware bilateral upsample (RT-14) and direct-sun/specular attenuation (RT-18).
  if (kPostEnableSota && opt.modern_p.x > 0.001) {
    ivec2 depth_sz = textureSize(depth_tex, 0);
    ivec2 ao_sz = textureSize(ao_tex, 0);
    vec4 gtao;
    if (ao_sz.x > 1 && ao_sz.x < depth_sz.x) {
      highp vec2 lr_size = vec2(ao_sz);
      highp vec2 lr_inv = 1.0 / max(lr_size, vec2(1.0));
      highp vec2 lr_coord = v_uv * lr_size - vec2(0.5);
      highp vec2 lr_base = floor(lr_coord);
      highp vec2 f = clamp(lr_coord - lr_base, vec2(0.0), vec2(1.0));
      const highp vec2 kTapOff[4] = vec2[4](vec2(0.5, 0.5), vec2(1.5, 0.5), vec2(0.5, 1.5), vec2(1.5, 1.5));
      highp float sp_w[4] = float[4]((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
      highp float z_tol = max(pix_dist * 0.06, 0.35);
      vec4 acc = vec4(0.0);
      highp float w_sum = 0.0;
      vec4 best_a = vec4(1.0, 0.5, 0.5, 1.0);
      highp float best_dz = 1e9;
      for (int i = 0; i < 4; ++i) {
        highp vec2 suv = clamp((lr_base + kTapOff[i]) * lr_inv, vec2(0.001), vec2(0.999));
        highp float sd = linear_depth_m(suv, rev_z);
        highp float dz = abs(sd - pix_dist);
        vec4 sv = texture(ao_tex, suv);
        if (dz < best_dz) {
          best_dz = dz;
          best_a = sv;
        }
        highp float w = sp_w[i] * exp(-dz / z_tol);
        acc += sv * float(w);
        w_sum += w;
      }
      gtao = w_sum > 1e-4 ? (acc / float(w_sum)) : best_a;
    } else {
      gtao = texture(ao_tex, clamp(v_uv, vec2(0.001), vec2(0.999)));
    }
    float ao_vis = clamp(gtao.r, 0.0, 1.0);
    // Estimate local diffuse reflectance for Jimenez multi-bounce colored AO restoration.
    vec3 albedo_est = clamp(c_lin / (c_lin + vec3(0.45)), vec3(0.02), vec3(0.92));
    vec3 ao_mb = gtao_multi_bounce(ao_vis, albedo_est);
    // Bent-normal crevice specular/sky occlusion with zero-length guard (prevents NaN).
    highp vec3 bn_raw = vec3(gtao.gba) * 2.0 - 1.0;
    highp float bn_len = length(bn_raw);
    vec3 bent_n = bn_len > 1e-4 ? vec3(bn_raw / bn_len) : vec3(0.0, 0.0, 1.0);
    float bn_open = clamp(bent_n.z * 0.5 + 0.5, 0.25, 1.0);
    float bn_mod = mix(1.0, mix(bn_open, 1.0, ao_vis), clamp(opt.sota_p.w, 0.0, 1.0) * 0.35);
    // Attenuate post-HDR AO as luminance rises above diffuse ambient scale and on glossy sunlit
    // clearcoat/specular highlights, while keeping shadowed crevices and wheel wells grounded.
    float lum_lin = dot(c_lin, vec3(0.2126, 0.7152, 0.0722));
    float direct_fade = 1.0 - 0.65 * smoothstep(0.25, 1.15, lum_lin);
    float spec_keep = 1.0 - 0.35 * scene_gloss * smoothstep(0.20, 0.85, lum_lin);
    float emissive_keep = 1.0 / (1.0 + max(lum_lin - 1.2, 0.0) * 1.6);
    // Cockpit interior geometry (< 2.2m) already carries baked ForzaTech PRT vertex occlusion;
    // fade screen-space XeGTAO inside the cabin so dashes & recessed gauges never double-crush.
    float cp_ao_fade = (opt.display_p.y > 0.01) ? smoothstep(1.4, 2.6, float(pix_dist)) : 1.0;
    float ao_amt = clamp(opt.modern_p.x, 0.0, 1.0) * direct_fade * spec_keep * emissive_keep * cp_ao_fade;
    c_lin *= mix(vec3(1.0), ao_mb * bn_mod, ao_amt);
  }

  // Screen-Space Contact Shadows (SSCS): micro-scale sun contact grounding on tires, curbs & rocks.
  // 13-tap 2-ring depth-aware bilateral filter covers the full 4x4 Bayer tile cleanly with zero bands.
  if (kPostEnableSota && opt.sota_p.y > 0.001) {
    ivec2 sscs_sz = max(textureSize(sscs_tex, 0), ivec2(1));
    highp vec2 sstep = 1.0 / vec2(sscs_sz);
    float sscs_c = texture(sscs_tex, clamp(v_uv, vec2(0.001), vec2(0.999))).r;
    float sscs_acc = sscs_c * 1.6;
    float sscs_w = 1.6;
    highp float z_tol_s = max(pix_dist * 0.06, 0.35);
    const vec2 soffs[4] = vec2[4](vec2(-1.0, -0.5), vec2(1.0, 0.5), vec2(-0.5, 1.0), vec2(0.5, -1.0));
    for (int i = 0; i < 4; ++i) {
      highp vec2 suv = clamp(v_uv + soffs[i] * sstep, vec2(0.001), vec2(0.999));
      highp float sd = linear_depth_m(suv, rev_z);
      float w = float(exp(-abs(sd - pix_dist) / z_tol_s));
      sscs_acc += texture(sscs_tex, suv).r * w;
      sscs_w += w;
    }
    float sscs = clamp(sscs_acc / sscs_w, 0.0, 1.0);
    float lum_lin = dot(c_lin, vec3(0.2126, 0.7152, 0.0722));
    // Floor SSCS in already-shadowed ambient pixels (e.g. inside wheel wells / underbody) so
    // direct-sun contact shadows never double-crush ambient crevices to pitch black (RT-18).
    float shadow_floor = mix(0.65, 0.0, smoothstep(0.04, 0.22, lum_lin));
    float sscs_eff = max(sscs, shadow_floor);
    float emissive_keep = 1.0 / (1.0 + max(lum_lin - 1.4, 0.0) * 1.2);
    float cp_sc_fade = (opt.display_p.y > 0.01) ? smoothstep(1.4, 2.6, float(pix_dist)) : 1.0;
    c_lin *= mix(1.0, sscs_eff, clamp(opt.sota_p.y, 0.0, 1.0) * emissive_keep * cp_sc_fade);
  }

  // Phase B Volumetric Sun Shafts, Aerial Perspective & Night Headlight Cones (bilateral upsample).
  if (kPostEnableSota && opt.phase_b.y > 0.5) {
    highp vec2 vstep = max(opt.phase_b.zw, opt.texel_size.xy * 2.0);
    const vec2 boffs[4] = vec2[4](vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(-0.5, 0.5), vec2(0.5, 0.5));
    vec4 vol_acc = vec4(0.0);
    highp float w_sum = 0.0;
    vec4 best_v = vec4(0.0, 0.0, 0.0, 1.0);
    highp float best_dz = 1e9;
    highp float z_tol = max(pix_dist * 0.06, 0.35);
    for (int i = 0; i < 4; ++i) {
      highp vec2 suv = clamp(v_uv + boffs[i] * vstep, vec2(0.001), vec2(0.999));
      highp float sd = linear_depth_m(suv, rev_z);
      highp float dz = abs(sd - pix_dist);
      vec4 sv = texture(vol_tex, suv);
      if (dz < best_dz) {
        best_dz = dz;
        best_v = sv;
      }
      highp float w = exp(-dz / z_tol);
      vol_acc += sv * float(w);
      w_sum += w;
    }
    vec4 vol_s = w_sum > 1e-4 ? (vol_acc / float(w_sum)) : best_v;
    c_lin = c_lin * clamp(vol_s.a, 0.55, 1.0) + max(vol_s.rgb, vec3(0.0)) * exp_scale;
  }
  float ray_accum = 0.0;
  if ((oflags & 4u) != 0u && opt.sun.z > 0.01 && opt.sun.w > 0.005) {
    // Retail #3924/#3926 LightRays: 100% radial occlusion march toward SunObjectPos using
    // depthMultiplier=90.0, unscaled UV lengthScale=0.50 falloff, and #4145 sqrt-bloom coupling.
    highp vec2 sun_uv = opt.sun.xy;
    float radial_falloff = clamp(1.0 - length(sun_uv - v_uv) / 0.50, 0.0, 1.0);
    float ray_scale = radial_falloff * opt.sun.z * opt.sun.w;
    if (ray_scale > (kPostMobileFast ? 0.005 : 0.001)) {
      int ray_taps = kPostMobileFast ? 8 : 16;
      highp vec2 delta = (sun_uv - v_uv) * (1.0 / float(ray_taps));
      highp float sub = fract(ign_noise(gl_FragCoord.xy) + opt.texel_size.w * 0.61803399);
      highp vec2 sample_uv = v_uv + delta * sub;
      float occ_sum = 0.0;
      for (int i = 0; i < ray_taps; ++i) {
        highp vec2 suv = clamp(sample_uv, vec2(0.001), vec2(0.999));
        highp float sz = texture(depth_tex, scene_uv(suv)).r;
        float occ = rev_z ? clamp(1.0 - sz * 90.0, 0.0, 1.0) : clamp(1.0 - (1.0 - sz) * 90.0, 0.0, 1.0);
        occ_sum += occ;
        sample_uv += delta;
      }
      ray_accum = (occ_sum / float(ray_taps)) * ray_scale;
    }
  }

  // Subtle physically positioned solar corona, horizontal anamorphic streak & hollow chromatic
  // iris ghosts — only when the sun disc is visibly unoccluded in the sky (never muddy filled blobs over the car).
  if ((oflags & 8u) != 0u && opt.sun.z > 0.01 && opt.sun_color.w > 0.005) {
    vec2 sun_uv = opt.sun.xy;
    if (sun_uv.x > -0.15 && sun_uv.x < 1.15 && sun_uv.y > -0.15 && sun_uv.y < 1.15) {
      vec2 asp = vec2(aspect, 1.0);
      vec2 d_sun = (v_uv - sun_uv) * asp;
      float r_sun = length(d_sun);
      vec2 axis = vec2(0.5) - sun_uv;
      float g_dist0 = length((v_uv - (vec2(0.5) + axis * 0.45)) * asp);
      float g_dist1 = length((v_uv - (vec2(0.5) + axis * 0.92)) * asp);
      float g_dist2 = length((v_uv - (vec2(0.5) + axis * 1.48)) * asp);
      if (r_sun < 0.75 || min(g_dist0, min(g_dist1, g_dist2)) < 0.085) {
        float unocc = 0.0;
        vec2 o = opt.texel_size.xy * (5.0 * res_scale);
        unocc += is_sky_depth(texture(depth_tex, scene_uv(sun_uv)).r, rev_z) ? 0.40 : 0.0;
        unocc += is_sky_depth(texture(depth_tex, scene_uv(sun_uv + vec2(o.x, 0.0))).r, rev_z) ? 0.15 : 0.0;
        unocc += is_sky_depth(texture(depth_tex, scene_uv(sun_uv - vec2(o.x, 0.0))).r, rev_z) ? 0.15 : 0.0;
        unocc += is_sky_depth(texture(depth_tex, scene_uv(sun_uv + vec2(0.0, o.y))).r, rev_z) ? 0.15 : 0.0;
        unocc += is_sky_depth(texture(depth_tex, scene_uv(sun_uv - vec2(0.0, o.y))).r, rev_z) ? 0.15 : 0.0;

        // Require clear center/multi-tap sky visibility so tree canopies don't flicker ghosts.
        float flare_vis = smoothstep(0.35, 0.90, unocc) * opt.sun.z * opt.sun_color.w;
        if (flare_vis > 0.005) {
          float halo = exp(-r_sun * 4.2) * 0.34 + exp(-r_sun * 11.0) * 0.24;
          float streak = exp(-abs(d_sun.y) * 72.0) * exp(-abs(d_sun.x) * 2.8) * 0.26;
          vec3 flare = opt.sun_color.rgb * (halo + streak);

          // Delicate hollow chromatic iris rings attenuated over the foreground player car hull.
          highp float flare_dist = need_depth_pix ? pix_dist : linear_depth_m(v_uv, rev_z);
          float fg_atten = smoothstep(2.5, 9.5, flare_dist);
          if (fg_atten > 0.01) {
            const float g_rad[3] = float[](0.032, 0.048, 0.026);
            const float g_d[3] = float[](g_dist0, g_dist1, g_dist2);
            const vec3 g_col[3] = vec3[3](vec3(1.0, 0.78, 0.52), vec3(0.62, 0.88, 1.0), vec3(1.0, 0.66, 0.82));
            for (int i = 0; i < 3; ++i) {
              float gd = g_d[i];
              float w_r = g_rad[i] * 0.20;
              float ring_r = exp(-pow((gd - g_rad[i] * 0.96) / w_r, 2.0));
              float ring_g = exp(-pow((gd - g_rad[i]) / w_r, 2.0));
              float ring_b = exp(-pow((gd - g_rad[i] * 1.04) / w_r, 2.0));
              flare += g_col[i] * vec3(ring_r, ring_g, ring_b) * (0.045 * fg_atten);
            }

            float dirt = procedural_lens_dirt(v_uv) * exp(-r_sun * 2.4) * 0.045 * fg_atten;
            flare += opt.sun_color.rgb * dirt;
          }
          c_lin += flare * flare_vis;
        }
      }
    }
  }

  // Exact retail FH1 bloom + LightRays composite (verified live #4009 + #3926 + #4145 PS),
  // OR FH2 XB1 dual-band bloom (flag bit 32, non-FM3) where txCombinedBloom is already in
  // exposed linear HDR space (exposure applied strictly ONCE in xb1_bloom_extract.comp).
  if ((flags & 1u) != 0u || ray_accum > 0.0005) {
    vec3 bloom_rgb = ((flags & 1u) != 0u) ? texture(aux, clamp(v_uv, vec2(0.001), vec2(0.999))).rgb : vec3(0.0);
    bloom_rgb = mix(bloom_rgb, vec3(0.0), isnan(bloom_rgb));
    bloom_rgb = mix(bloom_rgb, vec3(0.0), isinf(bloom_rgb));
    if ((flags & 32u) != 0u) {
      if ((flags & 16u) != 0u) {
        // FM3 sRGB-in-linear RT: stage to linear before adding linear dual-band bloom, then re-encode cleanly.
        vec3 base_lin = pow(max(c_lin, vec3(0.0)), vec3(2.2));
        vec3 ray_lin = (ray_accum * opt.sun_color.rgb) * (ray_accum * opt.sun_color.rgb);
        c_lin = pow(max(base_lin + clamp(bloom_rgb, vec3(0.0), vec3(32.0)) + ray_lin, vec3(0.0)), vec3(1.0 / 2.2));
      } else {
        vec3 ray_lin = (ray_accum * opt.sun_color.rgb) * (ray_accum * opt.sun_color.rgb) * exp_scale;
        c_lin += clamp(bloom_rgb, vec3(0.0), vec3(32.0)) + ray_lin;
      }
    } else {
      vec3 bloom_sqrt = sqrt(clamp(bloom_rgb, vec3(0.0), vec3(16.0)));
      vec3 combined_sqrt = bloom_sqrt + ray_accum * opt.sun_color.rgb;
      c_lin += (combined_sqrt * combined_sqrt) * exp_scale;
    }
  }

  // Selectable SOTA Filmic Tonemapper (0 = FH1 Hable default, 1 = AgX, 2 = GT Filmic, 3 = Khronos PBR Neutral).
  // FH1's TrackSettings exposure (~0.31) is calibrated for Hable's ~2.4x mid-tone shoulder gain;
  // matching the exposure pivot keeps AgX / GT Filmic / PBR Neutral luminance-matched at mid-grey.
  int tm_mode = kPostHableOnly ? 0 : int(opt.sota_p.x + 0.5);
  bool no_gamma_sqrt = (flags & 16u) != 0u;
  vec3 t;
  if (no_gamma_sqrt) {
    // Retail FM3 ToneMap PS (shader_8F98F16E32A856BA): adapted DarkCurve..LightCurve divide & gamma.
    float inv_r = float(v_post_const.y);
    float bp_n = float(v_post_lut.x);
    float inv_g = float(v_post_lut.y);
    if (abs(bp_n) < 1e-4 && abs(inv_g - 1.0) < 1e-4) {
      t = clamp(c_lin * inv_r, vec3(0.0), vec3(1.0));
    } else {
      float lum_in = max(dot(c_lin, p.desat.rgb), 1e-5);
      float u_in = max(lum_in * inv_r - bp_n, 1e-5);
      float lum_out = pow(u_in, inv_g);
      t = clamp(c_lin * (lum_out / lum_in), vec3(0.0), vec3(1.0));
    }
  } else if (!kPostHableOnly && tm_mode == 1) {
    t = tonemap_agx(c_lin * 2.5);
  } else if (!kPostHableOnly && tm_mode == 2) {
    t = tonemap_gt_filmic(c_lin * 2.3);
  } else if (!kPostHableOnly && tm_mode == 3) {
    t = tonemap_pbr_neutral(c_lin * 2.2);
  } else if (kPostHableOnly) {
    t = clamp(hable_fast(min(c_lin, vec3(64.0))) * float(v_post_const.y), vec3(0.0), vec3(1.0));
  } else {
    t = clamp(vec3(hable(c_lin)) * float(v_post_const.y), vec3(0.0), vec3(1.0));
  }

  // N^3 3D colour-grading volume LUT (texel-centre addressing within M^3 backing texture).
  // Retail 16^3 .dds LUTs (SKY_AND_TOD.md §5.5 step 3, WLD-02) operate directly in linear
  // post-tonemap C_tm space; user .cube mod LUTs (flag bit 8) index in perceptual gamma-2.0 sqrt(t) space.
  if ((flags & 2u) != 0u && opt.modern_p.z > 0.001) {
    vec3 c_clamped = clamp(t, vec3(0.0), vec3(1.0));
    float lut_n = max(opt.modern_p.y, 2.0);
    float lut_m = opt.vig_top_rot.w > 1.5 ? opt.vig_top_rot.w : lut_n;
    vec2 lut_ab = no_gamma_sqrt ? vec2((lut_n - 1.0) / lut_m, 0.5 / lut_m) : v_post_lut;
    if ((flags & 8u) != 0u && !no_gamma_sqrt) {
      vec3 t_perc = sqrt(c_clamped);
      vec3 uvw = t_perc * lut_ab.x + vec3(lut_ab.y);
      vec3 lut_perc = clamp(texture(lut3d, uvw).rgb, vec3(0.0), vec3(1.0));
      t = mix(t, lut_perc * lut_perc, clamp(opt.modern_p.z, 0.0, 1.0));
    } else {
      vec3 uvw = c_clamped * lut_ab.x + vec3(lut_ab.y);
      vec3 lut_lin = clamp(texture(lut3d, uvw).rgb, vec3(0.0), vec3(1.0));
      t = mix(t, lut_lin, clamp(opt.modern_p.z, 0.0, 1.0));
    }
  }

  // Paired rotated elliptical VignetteTop + VignetteBottom (SKY_AND_TOD.md §5.5 step 4):
  // evaluated in sqrt (gamma-2) space with FH1's subtractive sky-tinting formula.
  // Per-zone MinIntensity / MaxIntensity bounds from Vignette_Templates.xml are folded into
  // vig_top_col.w and vig_bot_col.w on the CPU so no hardcoded intensity caps override templates.
  float vig_scale = clamp(p.mode.w, 0.0, 1.0);
  if ((oflags & 32u) != 0u && vig_scale > 0.001) {
    vec3 s = sqrt(max(t, vec3(0.0)));
    if (v_uv.y < 0.5) {
      if (opt.vig_top_col.w > 0.001) {
        float m_top = eval_rotated_vignette(v_uv, opt.vig_top_geom, opt.vig_top_rot, aspect);
        float a_top = clamp(m_top * opt.vig_top_col.w * vig_scale, 0.0, 1.0);
        vec3 target_top = clamp(s - vec3(1.0) + opt.vig_top_col.rgb, vec3(0.0), vec3(1.0));
        s = mix(s, target_top, a_top);
      }
    } else {
      if (opt.vig_bot_col.w > 0.001) {
        float m_bot = eval_rotated_vignette(v_uv, opt.vig_bot_geom, opt.vig_bot_rot, aspect);
        float a_bot = clamp(m_bot * opt.vig_bot_col.w * vig_scale, 0.0, 1.0);
        vec3 target_bot = clamp(s - vec3(1.0) + opt.vig_bot_col.rgb, vec3(0.0), vec3(1.0));
        s = mix(s, target_bot, a_bot);
      }
    }
    t = s * s;
  }

  // ColorSettings_Templates.xml Contrast + Brightness, then Desaturation + post-mod.
  float contrast = opt.flags_near.z > 0.01 ? opt.flags_near.z : 1.0;
  float bright_off = opt.flags_near.w;
  t = clamp((t - vec3(0.5)) * contrast + vec3(0.5 + bright_off), vec3(0.0), vec3(1.0));

  float l = dot(t, p.desat.rgb);
  t = mix(vec3(l), t, p.desat.w);
  if (opt.dof.w > 0.001) {
    vec3 sep = clamp(vec3(dot(t, vec3(0.393, 0.769, 0.189)),
                          dot(t, vec3(0.349, 0.686, 0.168)),
                          dot(t, vec3(0.272, 0.534, 0.131))), vec3(0.0), vec3(1.0));
    t = mix(t, sep, clamp(opt.dof.w, 0.0, 1.0));
  }
  t = clamp(t * p.balance.rgb, vec3(0.0), vec3(1.0));

  // Virtual rearview mirror strip for Bumper & Hood cameras (center band of live 1024x256 mirror_tex_).
  float vm_alpha = clamp(opt.vig_bot_rot.w, 0.0, 1.0);
  if (vm_alpha > 0.01) {
    float half_h = 0.056;
    float half_w = min(half_h * (3.6 / aspect), 0.24);
    vec2 m_center = vec2(0.5, 0.082);
    vec2 p_m = (v_uv - m_center) * vec2(aspect, 1.0);
    vec2 b_in = vec2(half_w * aspect, half_h);
    float r_in = 0.0085;
    float bezel_w = 0.0055;
    // Rounded-box SDF for inner glass and outer bezel in aspect-normalized viewport height units.
    vec2 q_in = abs(p_m) - (b_in - vec2(r_in));
    float sd_in = length(max(q_in, vec2(0.0))) + min(max(q_in.x, q_in.y), 0.0) - r_in;
    float sd_out = sd_in - bezel_w;
    if (sd_out < 0.020) {
      float aa = max(opt.texel_size.y * 1.35, 0.0008);
      // Soft drop shadow behind bezel.
      float shadow_a = (1.0 - smoothstep(0.0, 0.018, max(sd_out, 0.0))) * 0.45 * vm_alpha;
      t *= (1.0 - shadow_a);
      // Outer dark anodized bezel with subtle top bevel highlight.
      float bezel_cov = (1.0 - smoothstep(-aa, aa, sd_out)) * vm_alpha;
      if (bezel_cov > 0.001) {
        float top_sheen = (1.0 - smoothstep(-half_h - bezel_w, half_h + bezel_w, p_m.y)) * 0.025;
        float rim_hi = (1.0 - smoothstep(0.0, 0.0022, abs(sd_in))) * 0.16;
        vec3 bezel_col = vec3(0.026, 0.030, 0.038) + vec3(top_sheen + rim_hi);
        // Inner live rear reflection sampled from single full-width rear mirror RT [0.004..0.996].
        float glass_cov = 1.0 - smoothstep(-aa, aa, sd_in);
        vec3 mirror_col = bezel_col;
        if (glass_cov > 0.001) {
          float local_u = clamp((v_uv.x - (m_center.x - half_w)) / max(2.0 * half_w, 1e-4), 0.0, 1.0);
          float local_v = clamp((v_uv.y - (m_center.y - half_h)) / max(2.0 * half_h, 1e-4), 0.0, 1.0);
          vec2 muv = vec2(mix(0.996, 0.004, local_u), mix(0.02, 0.98, local_v));
          vec3 m_raw = texture(virtual_mirror_tex, muv).rgb;
          m_raw = mix(m_raw, vec3(0.0), isnan(m_raw));
          m_raw = mix(m_raw, vec3(0.0), isinf(m_raw));
          vec3 m_lin = min(max(m_raw, vec3(0.0)), vec3(64.0)) * exp_scale;
          vec3 m_tm;
          if (no_gamma_sqrt) {
            m_tm = clamp(m_lin * float(v_post_const.y), vec3(0.0), vec3(1.0));
          } else if (!kPostHableOnly && tm_mode == 1) {
            m_tm = tonemap_agx(m_lin * 2.5);
          } else if (!kPostHableOnly && tm_mode == 2) {
            m_tm = tonemap_gt_filmic(m_lin * 2.3);
          } else if (!kPostHableOnly && tm_mode == 3) {
            m_tm = tonemap_pbr_neutral(m_lin * 2.2);
          } else if (kPostHableOnly) {
            m_tm = clamp(hable_fast(m_lin) * float(v_post_const.y), vec3(0.0), vec3(1.0));
          } else {
            vec3 denom = max(hable(vec3(max(p.abc.w, 0.05))), vec3(1e-4));
            m_tm = clamp(hable(m_lin) / denom, vec3(0.0), vec3(1.0));
          }
          if ((flags & 2u) != 0u && opt.modern_p.z > 0.001) {
            float n = max(opt.modern_p.y, 2.0);
            float m = opt.vig_top_rot.w > 1.5 ? opt.vig_top_rot.w : n;
            vec3 m_clamped = clamp(m_tm, vec3(0.0), vec3(1.0));
            if ((flags & 8u) != 0u) {
              vec3 m_perc = sqrt(m_clamped);
              vec3 uvw = m_perc * ((n - 1.0) / m) + vec3(0.5 / m);
              vec3 lut_perc = clamp(texture(lut3d, uvw).rgb, vec3(0.0), vec3(1.0));
              m_tm = mix(m_tm, lut_perc * lut_perc, clamp(opt.modern_p.z, 0.0, 1.0));
            } else {
              vec3 uvw = m_clamped * ((n - 1.0) / m) + vec3(0.5 / m);
              vec3 lut_lin = clamp(texture(lut3d, uvw).rgb, vec3(0.0), vec3(1.0));
              m_tm = mix(m_tm, lut_lin, clamp(opt.modern_p.z, 0.0, 1.0));
            }
          }
          m_tm = clamp((m_tm - vec3(0.5)) * contrast + vec3(0.5 + bright_off), vec3(0.0), vec3(1.0));
          float ml = dot(m_tm, p.desat.rgb);
          m_tm = mix(vec3(ml), m_tm, p.desat.w);
          m_tm = clamp(m_tm * p.balance.rgb * vec3(0.95, 0.97, 0.99), vec3(0.0), vec3(1.0));
          // Subtle glass edge shading inside the mirror frame.
          float edge_vig = 1.0 - 0.14 * pow(abs(local_v * 2.0 - 1.0), 3.0);
          mirror_col = mix(bezel_col, m_tm * edge_vig, glass_cov);
        }
        t = mix(t, mirror_col, bezel_cov);
      }
    }
  }

  // FH1 display transfer (SKY_AND_TOD.md §5.5): gamma-2.0 sqrt output, preserving modern_p.w alpha.
  // Apply display brightness as a black-preserving power curve so pure blacks never lift to milky gray.
  vec3 disp = no_gamma_sqrt ? clamp(t, vec3(0.0), vec3(1.0)) : sqrt(max(t, vec3(0.0)));
  if (abs(opt.display_p.x) > 1e-5) {
    disp = clamp(pow(disp, vec3(float(v_post_const.w))), 0.0, 1.0);
  }
  float fade_a = clamp(opt.screen_fade.a, 0.0, 1.0);
  if (fade_a > 0.001) {
    disp = mix(disp, clamp(opt.screen_fade.rgb, vec3(0.0), vec3(1.0)), fade_a);
  }
  // Display dither (WLD-21): 1-tap IGN on mobile fast path, 2-tap TPDF on desktop/SOTA.
  float r0 = float(ign_noise(gl_FragCoord.xy + opt.texel_size.w * 5.588238));
  float tpdf = (kPostHableOnly && !kPostEnableSota)
                   ? ((r0 - 0.5) * (1.0 / 255.0))
                   : ((r0 - float(ign_noise(gl_FragCoord.xy + vec2(17.0, 59.4) + opt.texel_size.w * 5.588238))) *
                      (1.0 / 255.0));
  disp = clamp(disp + vec3(tpdf) * step(vec3(1e-5), disp), vec3(0.0), vec3(1.0));
  out_color = vec4(disp, opt.modern_p.w);
}
