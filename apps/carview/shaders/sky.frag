#version 450
precision highp int;
precision mediump float;
// carview real-time sky shader (SPEC-SKY-AND-TOD §3):
//   mode 0: atmosphere gradient dome + elliptical sun haze + sky dither
//   mode 1: sun/moon billboard disc + far clouds (2 layers) + close lit clouds
//           (2 layers) + sky horizon fog skirt, alpha-blended over sky + stars.
//   mode 2: combined single-pass daytime sky (atmosphere + disc + clouds + fog)
//           used when star_fade <= 0.005 to halve sky fullscreen passes & bandwidth.
// Mixed-precision for Adreno/mobile: default mediump (FP16) for cloud/fog color blends,
// with explicit highp (FP32) on camera rays, horizon exp/pow, disc projection, and UVs.
// All view directions V are in game frame (+Y up, +X East, +Z North).

layout(early_fragment_tests) in;
layout(constant_id = 0) const bool kLinearOut = false;
layout(constant_id = 2) const bool kMobileFast = false;

layout(set = 0, binding = 0) uniform SkyUniforms {
  // Camera basis in game frame: V = normalize(cam_fwd + ndc.x * cam_right - ndc.y * cam_up)
  highp vec4 cam_fwd;      // xyz forward, w mode (0 = atmo, 1 = disc+clouds+fog)
  highp vec4 cam_right;    // xyz right * tan_half_fov_x, w time_days (tod_sec / 86400)
  highp vec4 cam_up;       // xyz up * tan_half_fov_y, w real_time_sec

  highp vec4 sun_dir;      // xyz SunDir (game frame), w sky_gain
  highp vec4 sun_obj_dir;  // xyz SunObjectDir (game frame), w sun_disc_radius_rad
  highp vec4 haze_dir;     // xyz HazeObjectDir (game frame), w is_moon (0 or 1)

  highp vec4 atmo_top;     // rgb AtmosphereTopColour, w atmo_color_power
  highp vec4 atmo_bottom;  // rgb AtmosphereBottomColour, w atmo_clamp_lo
  highp vec4 atmo_haze;    // rgb AtmosphereHazeColour, w atmo_clamp_hi
  highp vec4 atmo_haze_p;  // x power, y intensity, z elliptical_scale, w alpha

  vec4 sun_obj_col;  // rgb SunObjectColour, w SunObjectAlpha

  vec4 far_dense;        // rgb FarCloudDenseColour, w far_thin_intensity
  vec4 far_thin;         // rgb FarCloudThinColour, w far_alpha_power
  vec4 far_params;       // x front_centre_a, y front_edge_a, z front_coverage, w back_coverage
  vec4 far_back_dense;   // rgb FarCloudBackDenseColour, w back_centre_a
  vec4 far_back_thin;    // rgb FarCloudBackThinColour, w back_edge_a
  highp vec4 far_scroll; // xy front scroll uv, zw back scroll uv

  vec4 close_top_col;    // rgb CloseCloudTopColour, w top_power
  vec4 close_bot_col;    // rgb CloseCloudBottomColour, w bot_power
  vec4 close_back_col;   // rgb CloseCloudBackColour, w back_power
  vec4 close_dense_col;  // rgb CloseCloudDenseColour, w dense_intensity
  vec4 close_thin_col;   // rgb CloseCloudThinColour, w thin_intensity
  vec4 close_intens;     // x back_int, y top_int, z bot_int, w alpha_curve
  vec4 close_masks;      // x top_mask_pow, y bot_mask_pow, z top_alpha, w bot_alpha
  highp vec4 close_layers; // x front_alpha, y back_alpha, z front_rev_off, w back_rev_off
  vec4 close_back_dense_col; // rgb CloseCloudDenseColourBack, w sky_saturation (1.0 main, cubeSkySaturation cubemap)
  vec4 close_back_thin_col;  // rgb CloseCloudThinColourBack, w CloseCloudBottomIntensityBack
  vec4 close_back_bot_col;   // rgb CloseCloudBottomColourBack, w CloseCloudBottomPowerBack

  vec4 fog_color;        // rgb FogColour, w sky_fog_start_norm
  highp vec4 fog_scatter;// rgb FogSunScatterColour, w FogSunScatterPower
  vec4 fog_sky;          // x sky_fog_end_norm, y sky_fog_density, z has_textures, w star_fade
  vec4 close_back_curves;     // x back_power, y back_intensity, z top_power, w top_intensity
  highp vec4 fog_scatter_range; // x FogSunScatterStartDistance, y FogSunScatterRampupDistance
} sky;

layout(set = 0, binding = 1) uniform sampler2D tex_disc;       // Sun.xds or active MoonN.xds
layout(set = 0, binding = 2) uniform sampler2D tex_dither;     // SkyDither.xds
layout(set = 0, binding = 3) uniform sampler2D tex_far_front;  // FarCloudMapFront0.xds
layout(set = 0, binding = 4) uniform sampler2D tex_far_back;   // FarCloudMapBack0.xds
layout(set = 0, binding = 5) uniform sampler2D tex_far_mask;   // FarCloudMask.xds
layout(set = 0, binding = 6) uniform sampler2D tex_close_ad_f; // CloseCloudAlphaDensityFront0.xds
layout(set = 0, binding = 7) uniform sampler2D tex_close_ad_b; // CloseCloudAlphaDensityBack0.xds
layout(set = 0, binding = 8) uniform sampler2D tex_close_am_f; // CloseCloudAmbientFront0.xds
layout(set = 0, binding = 9) uniform sampler2D tex_close_am_b; // CloseCloudAmbientBack0.xds
layout(set = 0, binding = 10) uniform sampler2D tex_close_tb_f;// CloseCloudTopBottomAmbientFront0.xds
layout(set = 0, binding = 11) uniform sampler2D tex_close_tb_b;// CloseCloudTopBottomAmbientBack0.xds
layout(set = 0, binding = 12) uniform sampler2D tex_xb1_sky_lut; // 128x32 RGBA16F precomputed Rayleigh|Mie integral
layout(set = 0, binding = 13) uniform Xb1SkyUbo {
  highp vec4 rayleigh_mie_k;   // x k_R, y k_M, z p_z(1+g^2), w p_w(2g)
  vec4 airglow_bot;            // rgb AirGlowBottom, w airglow_power
  vec4 airglow_top;            // rgb AirGlowTop, w alpha_scale
  highp vec4 moon_dir;         // xyz real MoonDirection (game frame), w alpha_pow
  vec4 moon_glow;              // rgb MoonGlowColour, w m_k
  highp vec4 moon_mie;         // x m_z, y m_w, z brightness_max, w cloud_storm_darken
  vec4 cube_tweak;             // rgb cube_glow_col, w cube_glow_pow
  highp vec4 cube_scale_fog;   // x cube_scale, y cube_clamp, z sky_fog_density, w sky_fog_near_dist
  vec4 sky_fog_col;            // rgb SkyFogColour, w cloud_fade_bias
  vec4 cloud_layer_w;          // x Cirrus, y Summer, z Threatening, w Stormy coverage weights
  highp vec4 cloud_speeds;     // x Cirrus(0.2), y Summer(0.3), z Threatening(1.0), w Stormy(0.7) scroll phase
  vec4 cloud_bot2_col;         // rgb BottomLight2 color, w BottomLight2 intensity
  vec4 cloud_bot2_p;           // x bot2_pow, y bot2_mask_pow, z back_mask_pow, w cube_cloud_scale
} xb1;

layout(location = 0) in highp vec2 v_ndc;
layout(location = 1) in highp vec2 v_uv;

layout(location = 0) out mediump vec4 out_color;

const highp float kPi = 3.14159265359;
const highp float kTwoPi = 6.28318530718;

mediump vec3 encode_srgb(mediump vec3 c) {
  c = clamp(c, vec3(0.0), vec3(1.0));
  return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

mediump vec3 out_rgb(mediump vec3 c, bool fm3_srgb_rt) {
  c = mix(c, vec3(0.0), isnan(c));
  c = mix(c, vec3(0.0), isinf(c));
  c = clamp(c, vec3(0.0), vec3(64.0));
  if (!kLinearOut) return encode_srgb(c);
  return fm3_srgb_rt ? pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)) : c;
}

float xb1_sky_hash21(highp vec2 p) {
  highp vec3 q = fract(vec3(p.xyx) * 0.1031);
  q += dot(q, q.yzx + 33.33);
  return float(fract((q.x + q.y) * q.z));
}

float xb1_sky_noise(highp vec2 p) {
  highp vec2 i = floor(p);
  highp vec2 f = fract(p);
  highp vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(xb1_sky_hash21(i), xb1_sky_hash21(i + vec2(1.0, 0.0)), float(u.x)),
             mix(xb1_sky_hash21(i + vec2(0.0, 1.0)), xb1_sky_hash21(i + vec2(1.0, 1.0)), float(u.x)), float(u.y));
}

float xb1_sky_fbm(highp vec2 p) {
  float v = 0.0;
  float a = 0.5;
  for (int i = 0; i < 4; ++i) {
    v += a * xb1_sky_noise(p);
    p = p * 2.04 + vec2(13.7, 7.1);
    a *= 0.5;
  }
  return v;
}

// FH2 Xbox One physical Rayleigh + Cornette-Shanks Mie sky (blob_119 + blob_264/265 integral LUT):
// Zero 58% blending over the 360 gradient dome; evaluates exact precomputed integral LUT + phase +
// TimeOfDay.fxb NightAirglow + real MoonDir Mie halo + ApplyCubemapSettings glow/clamp.
vec3 xb1_eval_physical_sky(highp vec3 V, highp vec3 sun_u, int atmo_tier, bool is_cube) {
  highp vec2 sh = sun_u.xz;
  highp float sh_l = length(sh);
  highp vec2 s_fwd = (sh_l > 1e-4) ? (sh / sh_l) : vec2(1.0, 0.0);
  highp vec2 vh = V.xz;
  highp float vh_l = length(vh);
  highp float cos_az = (vh_l > 1e-4) ? clamp(dot(vh / vh_l, s_fwd), -1.0, 1.0) : 1.0;
  highp float u_lut = clamp(0.5 - 0.5 * cos_az, 0.0, 1.0);
  highp float v_lin = clamp((V.y + 0.05) / 1.05, 0.0, 1.0);
  highp float v_lut = clamp(sqrt(v_lin), 0.0, 1.0);

  // Half-width texel-centre addressing into 128x32 side-by-side Rayleigh (left) | Mie (right) LUT.
  highp float u_r = (0.5 + u_lut * 63.0) / 128.0;
  highp float u_m = (64.5 + u_lut * 63.0) / 128.0;
  highp float v_c = (0.5 + v_lut * 31.0) / 32.0;
  vec3 v_rayleigh = max(textureLod(tex_xb1_sky_lut, vec2(u_r, v_c), 0.0).rgb, vec3(0.0));
  vec3 v_mie = max(textureLod(tex_xb1_sky_lut, vec2(u_m, v_c), 0.0).rgb, vec3(0.0));

  // Exact blob_119 Rayleigh + Cornette-Shanks Mie phase functions.
  highp float cos_s = clamp(dot(V, sun_u), -1.0, 1.0);
  highp float c2 = 1.0 + cos_s * cos_s;
  highp float p_r = xb1.rayleigh_mie_k.x * c2;
  highp float p_m = xb1.rayleigh_mie_k.y * c2 /
                    pow(max(abs(xb1.rayleigh_mie_k.z - xb1.rayleigh_mie_k.w * cos_s), 1e-4), 1.5);
  vec3 res = v_rayleigh * float(p_r) + v_mie * float(p_m);

  if (atmo_tier >= 2) {
    // Exact blob_119 Night Airglow + Moon daylight fade max(0.8 - alpha, 0) * 1.25 + real MoonDir halo.
    highp float t_air = pow(clamp(0.5 * (V.y + 1.0), 0.0, 1.0), max(xb1.airglow_bot.w, 0.1));
    res += mix(xb1.airglow_bot.rgb, xb1.airglow_top.rgb, float(t_air));
    highp float sky_alpha = pow(clamp(length(res) * xb1.airglow_top.w, 0.0, 1.0), max(xb1.moon_dir.w, 0.1));
    float moon_fade = clamp(max(0.8 - float(sky_alpha), 0.0) * 1.25, 0.0, 1.0);
    highp vec3 moon_u = normalize(xb1.moon_dir.xyz);
    highp float cos_m = clamp(dot(V, moon_u), -1.0, 1.0);
    highp float p_moon = xb1.moon_glow.w * (1.0 + cos_m * cos_m) /
                         pow(max(abs(xb1.moon_mie.x - xb1.moon_mie.y * cos_m), 1e-4), 1.5);
    res += xb1.moon_glow.rgb * (moon_fade * float(p_moon));
  }

  if (is_cube) {
    // Exact blob_119 ApplyCubemapSettings: glow + CubemapScale + CubemapClamp.
    highp float g_c = pow(clamp(0.5 * (cos_s + 1.0), 0.0, 1.0), max(xb1.cube_tweak.w, 0.5));
    res = min((res + xb1.cube_tweak.rgb * float(g_c)) * float(xb1.cube_scale_fog.x), vec3(xb1.cube_scale_fog.y));
  }
  return clamp(res, vec3(0.0), vec3(max(xb1.moon_mie.z, 1.0)));
}

// Exact blob_120 & blob_155 exponential SkyFogParams aerial perspective applied across ALL cloud layers.
vec3 xb1_apply_cloud_aerial(vec3 cloud_rgb, vec3 sky_scatter, highp float vy, float alpha, bool is_cube) {
  highp float dist_km = clamp(1.8 / max(vy + 0.06, 0.04), 0.0, 80.0);
  highp float near_km = max(xb1.cube_scale_fog.w, 0.0);
  highp float fog_d = max(xb1.cube_scale_fog.z, 0.0) * 0.045;
  float trans = float(exp(-max(dist_km - near_km, 0.0) * fog_d));
  vec3 c = mix(sky_scatter, cloud_rgb, trans);
  if (is_cube) {
    c = min(c * xb1.cloud_bot2_p.w, vec3(xb1.cube_scale_fog.y));
  }
  return c * alpha;
}

void main() {
  highp vec3 V = normalize(sky.cam_fwd.xyz + v_ndc.x * sky.cam_right.xyz - v_ndc.y * sky.cam_up.xyz);
  int mode = int(sky.cam_fwd.w + 0.5);

  highp vec3 sun_u = sky.sun_dir.xyz;
  int atmo_bits = int(sky.fog_scatter_range.z + 0.5);
  int atmo_tier = atmo_bits & 3;
  bool is_cube_sky = (atmo_bits & 4) != 0;
  bool is_fm3_srgb_rt = (atmo_bits & 8) != 0 && (atmo_tier >= 1);
  highp float sun_sc_cached = -1.0;
  vec3 base_lin_rgb = vec3(0.0);
  if (mode == 0 || mode == 2) {
    vec3 lin_rgb;
    if (atmo_tier >= 1) {
      lin_rgb = xb1_eval_physical_sky(V, sun_u, atmo_tier, is_cube_sky);
    } else {
      // 1. Retail 360 atmosphere gradient dome + elliptical sun haze (SKY_AND_TOD.md §3.2).
      highp float lo = clamp(sky.atmo_bottom.w, 0.0, 0.85);
      highp float hi = max(sky.atmo_haze.w, lo + 0.08);
      highp float atmo_pow = max(sky.atmo_top.w, 0.04);
      highp float h_u = clamp((V.y - lo * 0.25) / max(hi - lo * 0.25, 0.08), 0.0, 1.0);
      highp float h_raw = pow(max(h_u, 0.0), atmo_pow);
      highp float h_t = clamp(h_raw, 0.0, 1.0) * smoothstep(-0.015, 0.045, V.y);
      vec3 base_rgb = mix(sky.atmo_bottom.rgb, sky.atmo_top.rgb, float(h_t));

      highp vec3 S = sky.haze_dir.xyz;
      highp vec3 up_t = vec3(0.0, -1.0, 0.0) - dot(vec3(0.0, -1.0, 0.0), S) * S;
      highp float tl = length(up_t);
      highp vec3 T = tl > 1e-4 ? (up_t / tl) : vec3(0.0, -1.0, 0.0);
      highp float haze_dot = clamp(dot(V, S), 0.0, 1.0) *
                             clamp(1.0 + (sky.atmo_haze_p.z - 1.0) * abs(dot(V, T)), 0.15, 4.0);
      highp float haze_t = clamp(sky.atmo_haze_p.y * pow(max(haze_dot, 0.0), max(sky.atmo_haze_p.x, 0.5)), 0.0, 1.0) *
                           sky.atmo_haze_p.w;
      lin_rgb = clamp(mix(base_rgb, sky.atmo_haze.rgb, float(haze_t)), vec3(0.0), vec3(1.0)) * float(sky.sun_dir.w);
    }
    // Transition smoothly across the geometric horizon into the horizon fog colour over a wide
    // C1-smooth band (-0.08..+0.04) so high-elevation mountain gaps never show a bright-to-dark
    // horizontal shelf or crease at V.y = 0.
    float below_t = 1.0 - smoothstep(-0.08, 0.04, V.y);
    if (below_t > 0.001) {
      sun_sc_cached = pow(clamp(dot(V, sun_u), 0.0, 1.0), max(sky.fog_scatter.w, 1.0));
      vec3 horiz_fog = mix(sky.fog_color.rgb, sky.fog_scatter.rgb, float(sun_sc_cached)) * float(sky.sun_dir.w);
      lin_rgb = mix(lin_rgb, horiz_fog, below_t * 0.85);
      // Strictly below the geometric horizon (V.y <= -0.005, looking down into road/terrain),
      // clamp sky radiance below bloom cutoff and blend into neutral road/terrain fog tone so
      // sub-pixel road chunk T-junction cracks neither bloom into starlights nor shelf above eye level.
      float ground_t = 1.0 - smoothstep(-0.075, -0.005, V.y);
      vec3 ground_fill = clamp(sky.fog_color.rgb * 0.58, vec3(0.16, 0.15, 0.14), vec3(0.55, 0.52, 0.48));
      lin_rgb = mix(lin_rgb, ground_fill, ground_t);
      if (V.y < -0.005) {
        lin_rgb = min(lin_rgb, vec3(mix(1.25, 0.65, ground_t)));
      }
    }
    // Scale sky gradient dither proportionally to sky luminance so night auto-exposure
    // does not amplify a fixed noise floor into a visible repeating 128x128 grid (WLD-21).
    if (!kMobileFast) {
      float sky_lum_d = dot(lin_rgb, vec3(0.2126, 0.7152, 0.0722));
      float dither = (texture(tex_dither, gl_FragCoord.xy / 128.0).r - 0.5) * (0.0015 * sky_lum_d);
      lin_rgb = max(lin_rgb + vec3(dither), vec3(0.0));
    }
    base_lin_rgb = lin_rgb;
    if (mode == 0) {
      float sky_sat = clamp(sky.close_back_dense_col.w, 0.0, 2.0);
      float sky_luma = dot(lin_rgb, vec3(0.2126, 0.7152, 0.0722));
      lin_rgb = max(mix(vec3(sky_luma), lin_rgb, sky_sat), vec3(0.0));
      out_color = vec4(out_rgb(lin_rgb, is_fm3_srgb_rt), 1.0);
      return;
    }
  }

  // Mode 1: Sun/Moon disc -> Far clouds -> Close lit clouds -> Sky horizon fog skirt.
  // Accumulated in true premultiplied linear Porter-Duff OVER space (zero dark-halo double-premul).
  vec3 acc_premul = vec3(0.0);
  vec3 sun_add_lin = vec3(0.0);
  float acc_a = 0.0;
  {
    // 3. Sun / Moon billboard disc (SKY_AND_TOD.md §3.4).
    highp vec3 D = sky.sun_obj_dir.xyz;
    highp float rad = max(sky.sun_obj_dir.w, 0.005);
    highp float cos_ang = dot(V, D);
    if (cos_ang > 0.0 && sky.sun_obj_col.w > 0.001) {
      highp vec3 up_ref = abs(D.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
      highp vec3 right_d = normalize(cross(up_ref, D));
      highp vec3 up_d = cross(D, right_d);
      highp vec3 proj = V / max(cos_ang, 1e-4) - D;
      highp vec2 duv = vec2(dot(proj, right_d), -dot(proj, up_d)) / (rad * 2.0) + vec2(0.5);
      if (duv.x >= 0.0 && duv.x <= 1.0 && duv.y >= 0.0 && duv.y <= 1.0) {
        vec4 tex = texture(tex_disc, duv);
        vec3 tex_lin = pow(max(tex.rgb, vec3(0.0)), vec3(2.2));
        float vis_h = smoothstep(-0.02, 0.04, V.y);
        if (sky.haze_dir.w < 0.5) {
          // Retail #3951 Sun Billboard: additive blend in sqrt space (RS[72]=SRCALPHA, RS[76]=ONE),
          // c1 = (clamp(SunObjectColour, 0, 1) * SunObjectAlpha, 1.0) so sun disc clears BloomCutoff=1.5.
          vec3 add_sqrt = tex.a * vis_h * sqrt(max(tex_lin * clamp(sky.sun_obj_col.rgb, 0.0, 1.0) * sky.sun_obj_col.w, vec3(0.0)));
          if (mode == 2) {
            vec3 out_sqrt = sqrt(max(base_lin_rgb, vec3(0.0))) + add_sqrt;
            base_lin_rgb = out_sqrt * out_sqrt;
          } else {
            sun_add_lin += add_sqrt * add_sqrt;
          }
        } else {
          // Retail #3951 Moon Billboard (IsMoon > 0.5): alpha-over in sqrt space.
          vec3 disc_rgb = tex_lin * clamp(sky.sun_obj_col.rgb, 0.0, 1.0);
          float disc_a = clamp(tex.a * sky.sun_obj_col.w * vis_h, 0.0, 1.0);
          acc_premul = disc_rgb * disc_a + acc_premul * (1.0 - disc_a);
          acc_a = disc_a + acc_a * (1.0 - disc_a);
        }
      }
    }

    // 4. Far high-altitude clouds (2 scrolling layers, SKY_AND_TOD.md §3.5 — unmultiplied by SkyGain).
    if (sky.fog_sky.z > 0.5 && V.y > -0.01) {
      highp vec2 plane_uv = V.xz / (max(V.y, 0.0) + 0.14) * 0.22;
      float horizon_t = smoothstep(-0.01, 0.24, V.y);

      // Retail FarClouds (#1560 PS 210dcbb39b): far_thin.w = FarCloudAlphaPower (10.0) shapes horizon
      // falloff lerp(centre_alpha, edge_alpha, pow(1 - horizon_t, far_alpha_power)), NOT density gamma.
      float far_horiz_pow = clamp(sky.far_thin.w, 0.5, 24.0);
      float far_horiz_w = pow(clamp(1.0 - horizon_t, 0.0, 1.0), far_horiz_pow);
      // Front far layer first so mobile can skip back far layer when opaque front cloud covers pixel.
      float alpha_f = 0.0;
      vec3 col_f = vec3(0.0);
      if (sky.far_params.z > 0.001 && (sky.far_params.x > 0.001 || sky.far_params.y > 0.001)) {
        highp vec2 uv_f_diff = plane_uv * 5.0 + sky.far_scroll.xy * 0.4;
        float mf1 = texture(tex_far_mask, plane_uv * 1.01 + sky.far_scroll.xy).r;
        float mf2 = kMobileFast ? mf1 : texture(tex_far_mask, plane_uv * 3.20 + sky.far_scroll.xy).r;
        float raw_f = texture(tex_far_front, uv_f_diff).r * (0.5 * (mf1 + mf2));
        float dens_f = clamp((raw_f - (1.0 - sky.far_params.z)) * 1.45, 0.0, 1.0);
        alpha_f = (dens_f > 0.001)
                      ? (dens_f * mix(sky.far_params.x, sky.far_params.y, far_horiz_w) * horizon_t * 0.55)
                      : 0.0;
        col_f = mix(sky.far_thin.rgb * sky.far_dense.w, sky.far_dense.rgb, dens_f);
      }

      // Back far layer: density at uv*5.0 + 0.4*scroll, mask taps averaged 0.5*(m1 + m2) at uv*1.01 and uv*3.20
      float alpha_b = 0.0;
      vec3 col_b = vec3(0.0);
      if (!kMobileFast && sky.far_params.w > 0.001 &&
          (sky.far_back_dense.w > 0.001 || sky.far_back_thin.w > 0.001)) {
        highp vec2 uv_b_diff = plane_uv * 5.0 + sky.far_scroll.zw * 0.4;
        float mb1 = texture(tex_far_mask, plane_uv * 1.01 + sky.far_scroll.zw).r;
        float mb2 = kMobileFast ? mb1 : texture(tex_far_mask, plane_uv * 3.20 + sky.far_scroll.zw).r;
        float raw_b = texture(tex_far_back, uv_b_diff).r * (0.5 * (mb1 + mb2));
        float dens_b = clamp((raw_b - (1.0 - sky.far_params.w)) * 1.45, 0.0, 1.0);
        alpha_b = (dens_b > 0.001)
                      ? (dens_b * mix(sky.far_back_dense.w, sky.far_back_thin.w, far_horiz_w) * horizon_t * 0.45)
                      : 0.0;
        col_b = mix(sky.far_back_thin.rgb * sky.far_dense.w, sky.far_back_dense.rgb, dens_b);
      }

      float far_a = clamp(alpha_f + alpha_b * (1.0 - alpha_f), 0.0, 1.0);
      vec3 far_premul = col_f * alpha_f + col_b * alpha_b * (1.0 - alpha_f);
      if (atmo_tier >= 1) {
        // XB1 4-layer dynamic cloud progression: Layer 0 Cirrus (0.2) + Layer 1 Summer (0.3)
        // with smooth non-clipping coverage scaling and SkyFogParams aerial perspective.
        float w_cirrus = clamp(xb1.cloud_layer_w.x, 0.0, 1.0);
        float w_summer = clamp(xb1.cloud_layer_w.y, 0.0, 1.0);
        float storm_cov = smoothstep(0.32, 0.92, max(xb1.cloud_layer_w.z, xb1.cloud_layer_w.w));
        float op_f = alpha_f * mix(0.55, 1.0, w_cirrus);
        float op_b = alpha_b * mix(0.55, 1.0, w_summer);
        far_a = clamp(op_f + op_b * (1.0 - op_f), 0.0, 1.0);
        vec3 sky_sc = (mode == 2) ? base_lin_rgb : (xb1.sky_fog_col.rgb * float(sky.sun_dir.w));
        if (far_a > 0.001) {
          vec3 far_straight = (col_f * op_f + col_b * op_b * (1.0 - op_f)) / max(far_a, 1e-4);
          float storm_dk = mix(1.0, clamp(xb1.moon_mie.w, 0.42, 1.0), storm_cov);
          far_straight *= storm_dk;
          far_premul = xb1_apply_cloud_aerial(far_straight, sky_sc, V.y, far_a, is_cube_sky);
        } else {
          far_premul = vec3(0.0);
        }
        // Continuous soft multi-octave overcast storm stratus veil filling gaps between sparse
        // clear-day cloud textures when Threatening/Stormy layers are active (zero bright holes).
        if (storm_cov > 0.01 && V.y > -0.01) {
          highp vec2 str_uv = V.xz / (max(V.y, 0.0) + 0.22);
          highp vec2 warp = vec2(xb1_sky_fbm(str_uv * 0.26 + vec2(xb1.cloud_speeds.z * 3.0, 2.1)),
                                 xb1_sky_fbm(str_uv * 0.26 + vec2(-1.7, xb1.cloud_speeds.w * 2.4))) -
                            vec2(0.5);
          float str_hi = xb1_sky_fbm((str_uv + warp * 0.65) * 0.42 + vec2(xb1.cloud_speeds.z * 5.0, xb1.cloud_speeds.z * 3.2));
          float str_lo = xb1_sky_fbm((str_uv - warp * 0.45) * 0.78 + vec2(-xb1.cloud_speeds.w * 4.0, xb1.cloud_speeds.w * 2.8) +
                                     vec2(17.3, 9.1));
          float deck_n = str_hi * 0.62 + str_lo * 0.38;
          float h_str = smoothstep(-0.01, 0.14, V.y);
          float str_a = clamp(storm_cov * mix(0.62, 0.94, smoothstep(0.22, 0.78, deck_n)) * h_str, 0.0, 0.94);
          float day_v = smoothstep(-0.08, 0.16, sun_u.y);
          float sky_lum = clamp(dot(sky_sc, vec3(0.2126, 0.7152, 0.0722)), 0.008, 1.8);
          float sun_sc = pow(clamp(dot(V, sun_u), 0.0, 1.0), 4.0) * day_v;
          vec3 deck_base = mix(vec3(0.32, 0.35, 0.40), vec3(0.62, 0.66, 0.72), smoothstep(0.28, 0.78, deck_n));
          vec3 deck_col = (deck_base * mix(0.18, 1.0, day_v) + vec3(0.22, 0.21, 0.19) * sun_sc * (1.0 - 0.5 * deck_n)) *
                          max(sky_lum * 1.15, 0.025);
          vec3 str_premul = xb1_apply_cloud_aerial(deck_col, sky_sc, V.y, str_a, is_cube_sky);
          acc_premul = str_premul + acc_premul * (1.0 - str_a);
          acc_a = str_a + acc_a * (1.0 - str_a);
        }
      }
      if (far_a > 0.001) {
        acc_premul = far_premul + acc_premul * (1.0 - far_a);
        acc_a = far_a + acc_a * (1.0 - far_a);
      }

      // 5. Close lit dome clouds (2 rotating bands, SKY_AND_TOD.md §3.6 — unmultiplied by SkyGain).
      if (sky.close_layers.x > 0.001 || sky.close_layers.y > 0.001) {
      highp float az = 1.0 - (atan(V.z, V.x) / kTwoPi + 0.5);
      // Clamp V slightly inside (0,1) so REPEAT sampler never wraps a bright/dark seam at the horizon.
      highp float elev_v = clamp(1.0 - (asin(clamp(V.y, 0.0, 1.0)) / (kPi * 0.5)), 0.002, 0.996);
      // Unwrap 1.0 <-> 0.0 azimuth wrap derivatives so 2x2 quads crossing -X (or fract wrap)
      // never spike implicit mip gradients into the coarsest mip (eliminates the 1-px sky seam).
      highp vec2 cuv_dx = kMobileFast ? vec2(0.0) : vec2(fract(dFdx(az) + 0.5) - 0.5, dFdx(elev_v));
      highp vec2 cuv_dy = kMobileFast ? vec2(0.0) : vec2(fract(dFdy(az) + 0.5) - 0.5, dFdy(elev_v));
      highp vec2 cuv_f = vec2(fract(az + sky.close_layers.z), elev_v);
      highp vec2 cuv_b = vec2(fract(az + sky.close_layers.w), elev_v);
      vec2 ad_f = sky.close_layers.x > 0.001
                      ? (kMobileFast ? textureLod(tex_close_ad_f, cuv_f, 0.0).rg
                                     : textureGrad(tex_close_ad_f, cuv_f, cuv_dx, cuv_dy).rg)
                      : vec2(0.0);
      vec2 ad_b = (!kMobileFast && sky.close_layers.y > 0.001)
                      ? textureGrad(tex_close_ad_b, cuv_b, cuv_dx, cuv_dy).rg
                      : vec2(0.0);
      bool has_f = ad_f.r > 0.03 && sky.close_layers.x > 0.001;
      bool has_b = kMobileFast ? (sky.close_layers.y > 0.001) : (ad_b.r > 0.03 && sky.close_layers.y > 0.001);
      if (has_f || has_b) {
        float sun_dot = clamp(dot(V, D), 0.0, 1.0);
        // Gentle half-Lambert wrap keeps clouds away from the sun softly lit at dawn/dusk.
        float sun_wrap = clamp(dot(V, D) * 0.5 + 0.5, 0.0, 1.0);
        // Hoist identical sun phase terms shared by front and back close cloud layers.
        float back_phase = pow(sun_dot, max(sky.close_back_col.w, 0.5));
        float top_phase = mix(0.42, 1.0, pow(sun_wrap, max(sky.close_top_col.w * 0.5, 0.5)));
        float top_mask_pow = max(sky.close_masks.x, 0.25);
        float bot_mask_pow = max(sky.close_masks.y, 0.25);
        float alpha_curve = clamp(sky.close_intens.w * 0.25, 0.85, 3.0);

        // Soft horizon dissolution so clouds extend down to the horizon mist instead of cutting off above it.
        float h_fade = smoothstep(-0.005, 0.16, V.y) *
                       mix(sky.close_masks.w, sky.close_masks.z, clamp(V.y * 2.5, 0.0, 1.0));
        vec3 lit_f = vec3(0.0);
        float ca_f = 0.0;
        if (has_f) {
          float am_f = kMobileFast ? textureLod(tex_close_am_f, cuv_f, 0.0).r
                                   : textureGrad(tex_close_am_f, cuv_f, cuv_dx, cuv_dy).r;
          vec2 tb_f = kMobileFast ? textureLod(tex_close_tb_f, cuv_f, 0.0).rg
                                  : textureGrad(tex_close_tb_f, cuv_f, cuv_dx, cuv_dy).rg;
          vec3 base_f = mix(sky.close_dense_col.rgb * sky.close_dense_col.w,
                            sky.close_thin_col.rgb * sky.close_thin_col.w, am_f);
          float back_m_f = (atmo_tier >= 1) ? pow(clamp(1.0 - ad_f.g, 0.0, 1.0), max(xb1.cloud_bot2_p.z, 0.25))
                                            : (1.0 - ad_f.g);
          vec3 back_f = sky.close_back_col.rgb * sky.close_intens.x * back_phase * back_m_f;
          vec3 top_f = sky.close_top_col.rgb * sky.close_intens.y * top_phase * pow(tb_f.r, top_mask_pow);
          vec3 bot_f = sky.close_bot_col.rgb * sky.close_intens.z *
                       mix(0.36, 1.0, pow(sun_wrap, max(sky.close_bot_col.w * 0.5, 0.5))) *
                       pow(tb_f.g, bot_mask_pow);
          if (atmo_tier >= 1) {
            float bot2_ph = pow(sun_dot, max(xb1.cloud_bot2_p.x, 0.5));
            bot_f += xb1.cloud_bot2_col.rgb * xb1.cloud_bot2_col.w * bot2_ph *
                     pow(tb_f.g, max(xb1.cloud_bot2_p.y, 0.25));
          }
          lit_f = base_f + back_f + top_f + bot_f;
          ca_f = pow(smoothstep(0.03, 0.96, ad_f.r), alpha_curve) * sky.close_layers.x;
          if (atmo_tier >= 1) {
            float storm_cov = smoothstep(0.32, 0.92, max(xb1.cloud_layer_w.z, xb1.cloud_layer_w.w));
            // Preserve soft retail cloud fringes on clear/night skies (no hard camo clipping);
            // smoothly soften & harmonize close cloud strata into overcast storm lighting.
            ca_f = mix(ca_f, smoothstep(0.03, 0.85, ad_f.r) * sky.close_layers.x * 0.72, storm_cov);
            float luma_f = dot(lit_f, vec3(0.2126, 0.7152, 0.0722));
            vec3 soft_storm_f = mix(lit_f, vec3(luma_f) * vec3(0.92, 0.95, 1.02), storm_cov * 0.65);
            lit_f = soft_storm_f * mix(1.0, clamp(xb1.moon_mie.w, 0.52, 1.0), storm_cov);
          }
        }
        float ca_f_h = clamp(ca_f * h_fade, 0.0, 1.0);

        vec3 lit_b = vec3(0.0);
        float ca_b = 0.0;
        if (has_b && ca_f_h < (kMobileFast ? 0.45 : 0.985)) {
          if (kMobileFast) {
            ad_b = textureLod(tex_close_ad_b, cuv_b, 0.0).rg;
          }
          if (!kMobileFast || ad_b.r > 0.08) {
          float am_b = kMobileFast ? textureLod(tex_close_am_b, cuv_b, 0.0).r
                                   : textureGrad(tex_close_am_b, cuv_b, cuv_dx, cuv_dy).r;
          vec2 tb_b = kMobileFast ? textureLod(tex_close_tb_b, cuv_b, 0.0).rg
                                  : textureGrad(tex_close_tb_b, cuv_b, cuv_dx, cuv_dy).rg;
          vec3 base_b = mix(sky.close_back_dense_col.rgb * sky.close_dense_col.w,
                            sky.close_back_thin_col.rgb * sky.close_thin_col.w, am_b);
          float back_phase_b = kMobileFast ? back_phase : pow(sun_dot, max(sky.close_back_curves.x, 0.5));
          float top_phase_b = kMobileFast ? top_phase : mix(0.42, 1.0, pow(sun_wrap, max(sky.close_back_curves.z * 0.5, 0.5)));
          float back_m_b = (atmo_tier >= 1) ? pow(clamp(1.0 - ad_b.g, 0.0, 1.0), max(xb1.cloud_bot2_p.z, 0.25))
                                            : (1.0 - ad_b.g);
          vec3 back_b = sky.close_back_col.rgb * sky.close_back_curves.y * back_phase_b * back_m_b;
          vec3 top_b = sky.close_top_col.rgb * sky.close_back_curves.w * top_phase_b * pow(tb_b.r, top_mask_pow);
          vec3 bot_b = sky.close_back_bot_col.rgb * sky.close_back_thin_col.w *
                       (kMobileFast ? top_phase : mix(0.36, 1.0, pow(sun_wrap, max(sky.close_back_bot_col.w * 0.5, 0.5)))) *
                       pow(tb_b.g, bot_mask_pow);
          if (atmo_tier >= 1) {
            float bot2_ph = pow(sun_dot, max(xb1.cloud_bot2_p.x, 0.5));
            bot_b += xb1.cloud_bot2_col.rgb * xb1.cloud_bot2_col.w * bot2_ph *
                     pow(tb_b.g, max(xb1.cloud_bot2_p.y, 0.25));
          }
          lit_b = base_b + back_b + top_b + bot_b;
          ca_b = pow(smoothstep(0.03, 0.96, ad_b.r), alpha_curve) * sky.close_layers.y;
          if (atmo_tier >= 1) {
            float storm_cov = smoothstep(0.32, 0.92, max(xb1.cloud_layer_w.z, xb1.cloud_layer_w.w));
            ca_b = mix(ca_b, smoothstep(0.03, 0.85, ad_b.r) * sky.close_layers.y * 0.78, storm_cov);
            float luma_b = dot(lit_b, vec3(0.2126, 0.7152, 0.0722));
            vec3 soft_storm_b = mix(lit_b, vec3(luma_b) * vec3(0.90, 0.94, 1.02), storm_cov * 0.70);
            lit_b = soft_storm_b * mix(1.0, clamp(xb1.moon_mie.w, 0.50, 1.0), storm_cov);
          }
          }
        }

        float ca_b_h = clamp(ca_b * h_fade, 0.0, 1.0);
        float close_a = clamp(ca_f_h + ca_b_h * (1.0 - ca_f_h), 0.0, 1.0);
        vec3 close_premul = lit_f * ca_f_h + lit_b * ca_b_h * (1.0 - ca_f_h);
        if (close_a > 0.001) {
          if (atmo_tier >= 1) {
            vec3 sky_sc = (mode == 2) ? base_lin_rgb : (xb1.sky_fog_col.rgb * float(sky.sun_dir.w));
            close_premul = xb1_apply_cloud_aerial(close_premul / max(close_a, 1e-4), sky_sc, V.y, close_a, is_cube_sky);
          }
          acc_premul = close_premul + acc_premul * (1.0 - close_a);
          acc_a = close_a + acc_a * (1.0 - close_a);
        }
      }
      }
    } else if (atmo_tier >= 1 && V.y > -0.01) {
      // FM3/FM4 circuit tracks without realtimesky.zip textures: clean-room 4-layer XB1 dynamic clouds
      // driven by CloudDefinitions.xml speeds (0.2, 0.3, 1.0, 0.7), cloud_layer_w, storm darkening,
      // and ApplyCubemapSettings aerial perspective.
      highp vec2 dome_uv = V.xz / (max(V.y, 0.0) + 0.16);
      float h_fade = smoothstep(-0.01, 0.22, V.y);
      float sun_dot = clamp(dot(V, sun_u), 0.0, 1.0);
      float sun_wrap = clamp(dot(V, sun_u) * 0.5 + 0.5, 0.0, 1.0);
      float day_vis = smoothstep(-0.08, 0.16, sun_u.y);
      float storm_dk = clamp(xb1.moon_mie.w, 0.42, 1.0);
      vec3 sky_sc = (mode == 2) ? base_lin_rgb : (xb1.sky_fog_col.rgb * float(sky.sun_dir.w));
      float sky_ill = clamp(dot(sky_sc, vec3(0.2126, 0.7152, 0.0722)) * 3.2, 0.015, 1.5);

      highp vec2 warp_p = vec2(xb1_sky_fbm(dome_uv * 0.25 + vec2(xb1.cloud_speeds.z * 2.5, 4.1)),
                               xb1_sky_fbm(dome_uv * 0.25 + vec2(9.3, -xb1.cloud_speeds.w * 2.1))) -
                          vec2(0.5);
      highp vec2 p_uv = dome_uv + warp_p * 0.55;
      float n0 = xb1_sky_fbm(p_uv * 1.10 + vec2(xb1.cloud_speeds.x * 8.0, xb1.cloud_speeds.x * 5.0));
      float n1 = xb1_sky_fbm(p_uv * 0.72 + vec2(xb1.cloud_speeds.y * 6.0, -xb1.cloud_speeds.y * 4.0) + vec2(11.3, 3.7));
      float n2 = xb1_sky_fbm(p_uv * 0.48 + vec2(-xb1.cloud_speeds.z * 5.0, xb1.cloud_speeds.z * 4.0) + vec2(23.1, 17.9));
      float n3 = xb1_sky_fbm(p_uv * 0.34 + vec2(xb1.cloud_speeds.w * 4.0, xb1.cloud_speeds.w * 3.0) + vec2(5.9, 31.4));

      float weights[4] = float[4](xb1.cloud_layer_w.x, xb1.cloud_layer_w.y, xb1.cloud_layer_w.z, xb1.cloud_layer_w.w);
      float noises[4] = float[4](n0, n1, n2, n3);
      float max_op[4] = float[4](0.40, 0.58, 0.78, 0.90);
      for (int li = 0; li < 4; ++li) {
        float wl = clamp(weights[li], 0.0, 1.0);
        // Smooth coverage threshold lowers continuously with layer weight so Threatening/Stormy
        // form soft continuous overcast strata instead of hard-edged camo blobs with bright holes.
        float lo = mix(0.58, 0.16, wl);
        float hi = mix(0.86, 0.72, wl);
        float ml = smoothstep(lo, hi, noises[li]);
        float op = clamp(ml * mix(0.18, max_op[li], wl) * h_fade, 0.0, 1.0);
        if (op > 0.002) {
          float depth_l = float(li) * 0.25;
          vec3 amb_c = mix(vec3(0.46, 0.50, 0.56), vec3(0.30, 0.33, 0.38), depth_l) * mix(0.08, 1.0, day_vis);
          vec3 sun_c = vec3(1.12, 1.05, 0.95) * (day_vis * (0.32 + 0.58 * sun_wrap + 0.45 * pow(sun_dot, 6.0) * (1.0 - 0.5 * ml)));
          vec3 bot2 = xb1.cloud_bot2_col.rgb * xb1.cloud_bot2_col.w * pow(sun_dot, max(xb1.cloud_bot2_p.x, 0.5));
          vec3 lit_c = (amb_c + sun_c + bot2) * (sky_ill * storm_dk);
          vec3 layer_premul = xb1_apply_cloud_aerial(lit_c, sky_sc, V.y, op, is_cube_sky);
          acc_premul = layer_premul + acc_premul * (1.0 - op);
          acc_a = op + acc_a * (1.0 - op);
        }
      }
    }

    // 6. Sky horizon fog skirt (SPEC-SKY-AND-TOD §3.7, WLD-11):
    // Honors FogSkyHeightFadeStart/End and world horizon fog density with a generous smooth band
    // so distant mountains merge cleanly into the sky without a sharp horizon cut line.
    float f_start = min(sky.fog_color.w, -0.06);
    float f_end = max(sky.fog_sky.x, max(f_start + 0.16, 0.14));
    float ft = clamp((V.y - f_start) / (f_end - f_start), 0.0, 1.0);
    float fog_a = clamp((1.0 - ft * ft * (3.0 - 2.0 * ft)) * clamp(sky.fog_sky.y, 0.0, 1.0), 0.0, 1.0);
    // Fade the bright horizon fog skirt out below -0.04 so downward-looking road cracks stay dark.
    fog_a *= smoothstep(-0.14, -0.04, V.y);
    if (fog_a > 0.001) {
      // Retail #3954 Sky Horizon Fog Skirt: full angular sun scatter * SkyGain (reuses cached scatter when computed).
      highp float scatter = (sun_sc_cached >= 0.0) ? sun_sc_cached
                                                   : pow(clamp(dot(V, sun_u), 0.0, 1.0), max(sky.fog_scatter.w, 1.0));
      vec3 fog_rgb = mix(sky.fog_color.rgb, sky.fog_scatter.rgb, float(scatter)) * float(sky.sun_dir.w);
      acc_premul = fog_rgb * fog_a + acc_premul * (1.0 - fog_a);
      acc_a = fog_a + acc_a * (1.0 - fog_a);
    }
  }

  float sky_sat = clamp(sky.close_back_dense_col.w, 0.0, 2.0);
  if (mode == 2) {
    // Retail Sky Dome (#3949) outputs linear sky + clouds directly into HDR without Reinhard rolloff.
    vec3 combined = acc_premul + base_lin_rgb * (1.0 - acc_a);
    float c_luma = dot(combined, vec3(0.2126, 0.7152, 0.0722));
    combined = max(mix(vec3(c_luma), combined, sky_sat), vec3(0.0));
    out_color = vec4(out_rgb(combined, is_fm3_srgb_rt), 1.0);
    return;
  }
  vec3 straight_rgb = acc_a > 1e-4 ? (acc_premul / acc_a) : vec3(0.0);
  float acc_luma = dot(straight_rgb, vec3(0.2126, 0.7152, 0.0722));
  straight_rgb = max(mix(vec3(acc_luma), straight_rgb, sky_sat), vec3(0.0));
  vec3 enc = out_rgb(straight_rgb, is_fm3_srgb_rt);
  out_color = vec4(enc * acc_a + out_rgb(sun_add_lin * (1.0 - acc_a), is_fm3_srgb_rt), acc_a);
}
