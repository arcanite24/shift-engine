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

layout(location = 0) in highp vec2 v_ndc;
layout(location = 1) in highp vec2 v_uv;

layout(location = 0) out mediump vec4 out_color;

const highp float kPi = 3.14159265359;
const highp float kTwoPi = 6.28318530718;

mediump vec3 encode_srgb(mediump vec3 c) {
  c = clamp(c, vec3(0.0), vec3(1.0));
  return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

mediump vec3 out_rgb(mediump vec3 c) {
  c = mix(c, vec3(0.0), isnan(c));
  c = mix(c, vec3(0.0), isinf(c));
  c = clamp(c, vec3(0.0), vec3(64.0));
  return kLinearOut ? c : encode_srgb(c);
}

// FH2 Xbox One physical Rayleigh + Henyey-Greenstein Mie sky (TimeOfDay.fxb + blob_119/120):
//   SunIntensity=5.0, RayleighScatter=0.55, RGB=(1.00, 2.36, 4.07), MieScatter=0.21, MiePhase=0.76.
vec3 xb1_eval_rayleigh_mie(highp vec3 V, highp vec3 sun_u, int atmo_tier, bool is_cube, float sky_alpha) {
  highp float vy = max(V.y, 0.015);
  highp float sy = sun_u.y;
  highp float cos_t = clamp(dot(V, sun_u), -1.0, 1.0);
  highp float day_w = smoothstep(-0.10, 0.16, sy);
  highp float airmass_v = 1.0 / (vy + 0.15 * pow(vy * 90.0 + 3.885, -1.253));
  highp float airmass_s = 1.0 / (max(sy, 0.02) + 0.15);
  highp float opt_d = min(airmass_v * 0.42 + airmass_s * 0.18, 14.0);
  highp float phase_r = (3.0 / (16.0 * kPi)) * (1.0 + cos_t * cos_t);
  const highp float g = 0.76;
  const highp float g2 = g * g;
  highp float phase_m = ((1.0 - g2) / (4.0 * kPi)) / pow(max(1.0 + g2 - 2.0 * g * cos_t, 1e-3), 1.5);
  highp vec3 beta_r = vec3(1.00, 2.36, 4.07) * (0.55 * 0.042);
  highp float beta_m = 0.21 * 0.045;
  highp vec3 trans_r = exp(-beta_r * opt_d);
  highp float trans_m = exp(-beta_m * 1.10 * opt_d);
  vec3 res = vec3((beta_r * phase_r * airmass_v * trans_r + vec3(beta_m * phase_m * min(airmass_v, 6.0) * trans_m)) *
                  (5.0 * day_w));
  if (atmo_tier >= 2) {
    float night_w = 1.0 - float(smoothstep(-0.14, 0.10, sy));
    float day_fade = clamp(max(0.8 - clamp(sky_alpha, 0.0, 1.0), 0.0) * 1.25, 0.0, 1.0);
    float horiz = pow(1.0 - clamp(float(vy), 0.0, 1.0), 2.4);
    res += vec3(0.010 + 0.018 * horiz, 0.018 + 0.036 * horiz, 0.036 + 0.048 * horiz) * night_w;
    highp vec3 mdir = normalize(vec3(-sun_u.x, max(-sun_u.y, 0.12), -sun_u.z));
    highp float cm = clamp(dot(V, mdir), -1.0, 1.0);
    highp float mmie = ((1.0 - g2) / (4.0 * kPi)) / pow(max(1.0 + g2 - 2.0 * g * cm, 1e-3), 1.5);
    res += vec3(0.78, 0.86, 1.00) * (min(float(mmie) * 0.06, 0.45) * night_w * day_fade);
  }
  if (is_cube) {
    float pk = max(res.r, max(res.g, res.b));
    res *= 1.0 / (1.0 + pk * 0.25);
  }
  return max(res, vec3(0.0));
}

// FH2 XB1 procedural post-storm anti-solar rainbow (40.0..42.6 deg around -sun_dir).
vec3 xb1_eval_rainbow(highp vec3 V, highp vec3 sun_u, float inten) {
  if (inten <= 0.005 || V.y <= 0.0) return vec3(0.0);
  highp float ang_deg = degrees(acos(clamp(-dot(V, sun_u), -1.0, 1.0)));
  float u = float((ang_deg - 40.0) / 2.6);
  if (u <= 0.0 || u >= 1.0) return vec3(0.0);
  float env = sin(u * 3.14159265) * float(smoothstep(0.0, 0.09, V.y));
  vec3 spec = vec3(clamp(1.0 - abs(u - 0.82) * 3.2, 0.0, 1.0),
                   clamp(1.0 - abs(u - 0.50) * 3.0, 0.0, 1.0),
                   clamp(1.0 - abs(u - 0.20) * 3.2, 0.0, 1.0));
  return spec * (inten * env * 0.42);
}

void main() {
  highp vec3 V = normalize(sky.cam_fwd.xyz + v_ndc.x * sky.cam_right.xyz - v_ndc.y * sky.cam_up.xyz);
  int mode = int(sky.cam_fwd.w + 0.5);

  highp vec3 sun_u = sky.sun_dir.xyz;
  int atmo_bits = int(sky.fog_scatter_range.z + 0.5);
  int atmo_tier = atmo_bits & 3;
  bool is_cube_sky = (atmo_bits & 4) != 0;
  highp float sun_sc_cached = -1.0;
  vec3 base_lin_rgb = vec3(0.0);
  if (mode == 0 || mode == 2) {
    // 1. Atmosphere gradient dome + elliptical sun haze (SKY_AND_TOD.md §3.2):
    // honor AtmosphereBottomClampPower (atmo_bottom.w), AtmosphereClampPower (atmo_haze.w),
    // and AtmosphereColourPower (atmo_top.w) with a C1-smooth soft knee at the horizon so
    // atmo_pow < 1.0 never creates a razor-sharp horizontal white shelf at V.y = lo.
    highp float lo = clamp(sky.atmo_bottom.w, 0.0, 0.85);
    highp float hi = max(sky.atmo_haze.w, lo + 0.08);
    highp float atmo_pow = max(sky.atmo_top.w, 0.04);
    highp float h_u = clamp((V.y - lo * 0.25) / max(hi - lo * 0.25, 0.08), 0.0, 1.0);
    highp float h_raw = pow(max(h_u, 0.0), atmo_pow);
    highp float h_t = clamp(h_raw, 0.0, 1.0) * smoothstep(-0.015, 0.045, V.y);
    vec3 base_rgb = mix(sky.atmo_bottom.rgb, sky.atmo_top.rgb, float(h_t));

    // Retail #3949 Sky Dome: vertical tangent orthogonal to haze_dir stretches sunset haze along horizon.
    highp vec3 S = sky.haze_dir.xyz;
    highp vec3 up_t = vec3(0.0, -1.0, 0.0) - dot(vec3(0.0, -1.0, 0.0), S) * S;
    highp float tl = length(up_t);
    highp vec3 T = tl > 1e-4 ? (up_t / tl) : vec3(0.0, -1.0, 0.0);
    highp float haze_dot = clamp(dot(V, S), 0.0, 1.0) *
                           clamp(1.0 + (sky.atmo_haze_p.z - 1.0) * abs(dot(V, T)), 0.15, 4.0);
    highp float haze_t = clamp(sky.atmo_haze_p.y * pow(max(haze_dot, 0.0), max(sky.atmo_haze_p.x, 0.5)), 0.0, 1.0) *
                         sky.atmo_haze_p.w;

    vec3 lin_rgb = clamp(mix(base_rgb, sky.atmo_haze.rgb, float(haze_t)), vec3(0.0), vec3(1.0)) * float(sky.sun_dir.w);
    if (atmo_tier >= 1) {
      float retail_luma = max(dot(lin_rgb, vec3(0.2125, 0.7154, 0.0721)), 0.04);
      vec3 phys_sky = xb1_eval_rayleigh_mie(V, sun_u, atmo_tier, is_cube_sky, clamp(retail_luma, 0.0, 1.0));
      float phys_luma = max(dot(phys_sky, vec3(0.2125, 0.7154, 0.0721)), 0.04);
      // Match TOD exposure energy while bringing physical Rayleigh gradient + Mie solar scatter.
      vec3 phys_matched = phys_sky * clamp(retail_luma / phys_luma, 0.45, 2.20);
      lin_rgb = mix(lin_rgb, phys_matched, 0.58 * float(smoothstep(-0.02, 0.08, V.y)));
      if (atmo_tier >= 2 && sky.fog_scatter_range.w > 0.005) {
        lin_rgb += xb1_eval_rainbow(V, sun_u, sky.fog_scatter_range.w) * float(sky.sun_dir.w);
      }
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
      out_color = vec4(out_rgb(lin_rgb), 1.0);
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
      if (far_a > 0.001) {
        if (atmo_tier >= 1) {
          float cloud_aerial = exp(-max(float(V.y), 0.01) * 5.5) * 0.45;
          far_premul = mix(far_premul, sky.fog_color.rgb * float(sky.sun_dir.w) * far_a, cloud_aerial);
        }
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
          vec3 back_f = sky.close_back_col.rgb * sky.close_intens.x * back_phase * (1.0 - ad_f.g);
          vec3 top_f = sky.close_top_col.rgb * sky.close_intens.y * top_phase * pow(tb_f.r, top_mask_pow);
          vec3 bot_f = sky.close_bot_col.rgb * sky.close_intens.z *
                       mix(0.36, 1.0, pow(sun_wrap, max(sky.close_bot_col.w * 0.5, 0.5))) *
                       pow(tb_f.g, bot_mask_pow);
          lit_f = base_f + back_f + top_f + bot_f;
          ca_f = pow(smoothstep(0.03, 0.96, ad_f.r), alpha_curve) * sky.close_layers.x;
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
          vec3 back_b = sky.close_back_col.rgb * sky.close_back_curves.y * back_phase_b * (1.0 - ad_b.g);
          vec3 top_b = sky.close_top_col.rgb * sky.close_back_curves.w * top_phase_b * pow(tb_b.r, top_mask_pow);
          vec3 bot_b = sky.close_back_bot_col.rgb * sky.close_back_thin_col.w *
                       (kMobileFast ? top_phase : mix(0.36, 1.0, pow(sun_wrap, max(sky.close_back_bot_col.w * 0.5, 0.5)))) *
                       pow(tb_b.g, bot_mask_pow);
          lit_b = base_b + back_b + top_b + bot_b;
          ca_b = pow(smoothstep(0.03, 0.96, ad_b.r), alpha_curve) * sky.close_layers.y;
          }
        }

        float ca_b_h = clamp(ca_b * h_fade, 0.0, 1.0);
        float close_a = clamp(ca_f_h + ca_b_h * (1.0 - ca_f_h), 0.0, 1.0);
        vec3 close_premul = lit_f * ca_f_h + lit_b * ca_b_h * (1.0 - ca_f_h);
        if (close_a > 0.001) {
          acc_premul = close_premul + acc_premul * (1.0 - close_a);
          acc_a = close_a + acc_a * (1.0 - close_a);
        }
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
    out_color = vec4(out_rgb(combined), 1.0);
    return;
  }
  vec3 straight_rgb = acc_a > 1e-4 ? (acc_premul / acc_a) : vec3(0.0);
  float acc_luma = dot(straight_rgb, vec3(0.2126, 0.7152, 0.0722));
  straight_rgb = max(mix(vec3(acc_luma), straight_rgb, sky_sat), vec3(0.0));
  vec3 enc = out_rgb(straight_rgb);
  out_color = vec4(enc * acc_a + out_rgb(sun_add_lin * (1.0 - acc_a)), acc_a);
}
