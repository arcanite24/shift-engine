#version 450
// carview: full-screen post-composite vertex shader that hoists uniform auto-exposure,
// Hable white-point reciprocal, viewport aspect, display gamma, and 3D LUT addressing
// out of the 2M-pixel fragment loop (runs 3x per frame instead of WxH times).

layout(set = 0, binding = 3) uniform sampler2D lum_adapt;
layout(set = 0, binding = 5) uniform Optical {
  highp vec4 flags_near;
  highp vec4 mblur;
  highp vec4 dof;
  highp vec4 sun;
  vec4 sun_color;
  vec4 vig_top_col;
  highp vec4 vig_top_geom;
  vec4 vig_top_rot;
  vec4 vig_bot_col;
  highp vec4 vig_bot_geom;
  vec4 vig_bot_rot;
  highp vec4 texel_size;
  vec4 modern_p;
  vec4 sota_p;
  highp vec4 phase_b;
  vec4 display_p;
  vec4 screen_fade;
} opt;

layout(push_constant) uniform Post {
  highp vec4 mode;
  highp vec4 abc;
  highp vec4 def;
  vec4 desat;
  highp vec4 bloom_p;
  vec4 balance;
  highp vec4 exp_keys;
  highp vec4 exp_ev;
} p;

layout(location = 0) out highp vec2 v_uv;
layout(location = 1) flat out highp vec4 v_post_const;  // x=exp_scale, y=inv_hable_white, z=aspect, w=disp_gamma
layout(location = 2) flat out mediump vec2 v_post_lut;  // x=(n-1)/m, y=0.5/m

highp float hable_white_v(highp float x) {
  highp float A = p.abc.x, B = p.abc.y, C = p.abc.z, D = p.def.x, E = p.def.y, F = p.def.z;
  return (x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F) - E / F;
}

highp float eval_auto_exposure_v() {
  uint flags = uint(p.bloom_p.z + 0.5);
  if ((flags & 4u) == 0u) return p.def.w;
  highp float raw_l = textureLod(lum_adapt, vec2(0.5), 0.0).r;
  if (isnan(raw_l) || isinf(raw_l)) raw_l = 0.25;
  highp float L = max(raw_l, 0.0);
  highp vec4 keys = p.exp_keys * (1.0 / 255.0);
  highp float ev_curve = p.exp_ev.x;
  if (L <= keys.x) {
    ev_curve = p.exp_ev.x;
  } else if (L <= keys.y) {
    ev_curve = mix(p.exp_ev.x, p.exp_ev.y, clamp((L - keys.x) / max(keys.y - keys.x, 1e-6), 0.0, 1.0));
  } else if (L <= keys.z) {
    ev_curve = mix(p.exp_ev.y, p.exp_ev.z, clamp((L - keys.y) / max(keys.z - keys.y, 1e-6), 0.0, 1.0));
  } else if (L <= keys.w) {
    ev_curve = mix(p.exp_ev.z, p.exp_ev.w, clamp((L - keys.z) / max(keys.w - keys.z, 1e-6), 0.0, 1.0));
  } else {
    ev_curve = p.exp_ev.w;
  }
  return exp2(clamp(ev_curve + p.def.w, -2.0, 6.0));
}

void main() {
  highp vec2 uv = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
  v_uv = uv;
  if (p.mode.x > 1.5 && p.mode.x < 2.5) {
    uint flags = uint(p.bloom_p.z + 0.5);
    highp float aspect = clamp(opt.texel_size.y / max(opt.texel_size.x, 1e-6), 0.5, 5.0);
    highp float disp_g = (abs(opt.display_p.x) > 1e-5) ? exp2(-clamp(opt.display_p.x, -0.35, 0.35) * 1.8) : 1.0;
    if ((flags & 16u) != 0u) {
      // Retail FM3 ToneMap VS (shader_39261B9EDF0BA567): interpolate DarkCurve..LightCurve across TrackLumLimits.
      highp float wp = max(p.abc.w, 0.25);
      highp float bp = 0.0;
      highp float inv_gam = 1.0;
      if ((flags & 4u) != 0u && p.exp_keys.y > p.exp_keys.x + 1e-3 && p.exp_keys.z > 1.0 && p.exp_keys.w > 1.0) {
        highp float raw_l = textureLod(lum_adapt, vec2(0.5), 0.0).r;
        if (isnan(raw_l) || isinf(raw_l)) raw_l = 0.35;
        highp float lum_255 = clamp(raw_l * 255.0, 0.0, 4096.0);
        highp float t_lum = clamp((lum_255 - p.exp_keys.x) / max(p.exp_keys.y - p.exp_keys.x, 1e-3), 0.0, 1.0);
        wp = clamp(mix(p.exp_keys.z, p.exp_keys.w, t_lum) / 255.0, 0.25, 4.0);
        bp = clamp(mix(p.exp_ev.x, p.exp_ev.y, t_lum), -0.5, wp - 0.05);
        inv_gam = 1.0 / clamp(mix(p.exp_ev.z, p.exp_ev.w, t_lum), 0.2, 4.0);
      }
      highp float inv_r = 1.0 / max(wp - bp, 0.05);
      v_post_const = vec4(p.def.w, inv_r, aspect, disp_g);
      v_post_lut = vec2(bp * inv_r, inv_gam);
    } else {
      highp float exp_scale = eval_auto_exposure_v();
      highp float inv_w = 1.0 / max(hable_white_v(max(p.abc.w, 0.05)), 1e-4);
      v_post_const = vec4(exp_scale, inv_w, aspect, disp_g);
      mediump float n = max(opt.modern_p.y, 2.0);
      mediump float m = opt.vig_top_rot.w > 1.5 ? opt.vig_top_rot.w : n;
      v_post_lut = vec2((n - 1.0) / m, 0.5 / m);
    }
  } else {
    v_post_const = vec4(1.0, 1.0, 1.7777778, 1.0);
    v_post_lut = vec2(15.0 / 16.0, 0.5 / 16.0);
  }
  gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
