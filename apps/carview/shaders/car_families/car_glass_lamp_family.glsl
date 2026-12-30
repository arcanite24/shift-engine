// Retail shaders_v16 2-pass lamp lens/cover, window glass, and lamp housing family.

#ifndef SHOWROOM_OPAQUE_NO_DISCARD
vec4 eval_car_lamp_multiply_pass(uint flags, vec4 draw_tint) {
  bool has_voxel_dmg_mul = (uint(round(max(frame.rim_tint_dirt.w, 0.0))) & 2u) != 0u;
  float lmask = (has_voxel_dmg_mul && (flags & kFlagDamageMap) != 0u && v_tex_damage > 0.01)
                    ? texture(damage_map, v_uv0).a
                    : 1.0;
  if ((flags & kFlagSlot1) != 0u && draw.params.w > 0.01) {
    vec3 tex1 = texture(slot1, v_uv0).rgb;
    vec3 trans = clamp(tex1 + vec3(0.03310), vec3(0.0), vec3(1.0));
    return vec4(mix(vec3(0.06), trans, lmask), 1.0);
  }
  vec3 lens_tex = (flags & kFlagSlot1) != 0u ? mix(vec3(1.0), texture(slot1, v_uv0).rgb, 0.25) : vec3(1.0);
  bool is_red = draw_tint.r > 0.15 && draw_tint.g < 0.05;
  bool is_amber = draw_tint.r > 0.35 && draw_tint.g > 0.10 && draw_tint.b < 0.05;
  vec3 trans = is_red ? vec3(0.62, 0.06, 0.04)
             : is_amber ? vec3(0.76, 0.38, 0.06)
                        : vec3(0.88, 0.90, 0.93);
  return vec4(mix(vec3(0.06), clamp(trans * lens_tex, vec3(0.03), vec3(1.0)), lmask), 1.0);
}

bool eval_car_glass_material(inout CarSurface s, uint flags, uint submat, vec4 draw_tint, vec4 t1,
                             bool has_voxel_dmg_frag, bool kIsGlassAdd, out vec4 early_mul_out) {
  early_mul_out = vec4(0.0);
  if (kIsGlassAdd) {
    s.base = draw_tint.rgb;
    s.gloss = 0.98;
    s.alpha = 1.0;
    return false;
  }
  if (submat == 6u) {
    s.base = vec3(0.04, 0.028, 0.018);
    s.reflectivity = 0.02;
    s.gloss = 0.35;
    s.alpha = ((flags & kFlagSlot1) != 0u) ? (t1.a * 0.18) : 0.025;
    if (s.alpha <= 0.005) discard;
    return false;
  }
  if ((flags & kFlagCover) != 0u) {
    bool is_red = draw_tint.r > 0.15 && draw_tint.g < 0.05;
    bool is_amber = draw_tint.r > 0.35 && draw_tint.g > 0.10 && draw_tint.b < 0.05;
    if (submat == 7u) {
      float lmask = (has_voxel_dmg_frag && (flags & kFlagDamageMap) != 0u && v_tex_damage > 0.01)
                        ? texture(damage_map, v_uv0).a
                        : 1.0;
      if ((flags & kFlagSlot1) != 0u && draw.params.w > 0.01) {
        vec3 trans = clamp(t1.rgb + vec3(0.03310), vec3(0.0), vec3(1.0));
        early_mul_out = vec4(mix(vec3(0.06), trans, lmask), 1.0);
        return true;
      }
      vec3 lens_tex = (flags & kFlagSlot1) != 0u ? mix(vec3(1.0), t1.rgb, 0.25) : vec3(1.0);
      vec3 trans = is_red ? vec3(0.62, 0.06, 0.04) : (is_amber ? vec3(0.76, 0.38, 0.06) : vec3(0.88, 0.90, 0.93));
      early_mul_out = vec4(mix(vec3(0.06), clamp(trans * lens_tex, vec3(0.03), vec3(1.0)), lmask), 1.0);
      return true;
    }
    s.base = draw_tint.rgb;
    s.reflectivity = is_red ? 0.06 : is_amber ? 0.05 : 0.08;
    s.gloss = 0.98;
    s.alpha = is_red ? 0.65 : is_amber ? 0.45 : 0.16;
    return false;
  }
  bool is_windshield = (submat == 20u);
  bool is_instrument_glass = (submat == 9u);
  bool cockpit_interior_glass = (frame.shadow_bias.y > 0.5) && ((flags & kFlagInstanced) == 0u);
  float raw_wtint = ((flags & kFlagInstanced) == 0u) ? clamp(frame.paint_finish.w, 0.0, 1.0) : 0.35;
  float wtint = is_instrument_glass ? 0.0 : (is_windshield ? (raw_wtint * 0.15) : raw_wtint);
  if (cockpit_interior_glass) wtint *= 0.25;
  s.base = is_windshield
               ? mix(vec3(0.0, 0.0072, 0.0072), vec3(0.001, 0.003, 0.0025), wtint)
               : mix(vec3(0.0, 0.0100, 0.0072), vec3(0.002, 0.005, 0.004), wtint);
  s.reflectivity = cockpit_interior_glass ? 0.018 : (is_windshield ? 0.115 : 0.055);
  s.gloss = 0.97;
  s.alpha = is_instrument_glass ? 0.10 : (is_windshield ? mix(0.05, 0.22, raw_wtint) : mix(0.29, 0.82, wtint));
  if (frame.fog_params.w < -0.5 && !is_instrument_glass && !cockpit_interior_glass) {
    // Retail FM3 shaders_v11::window/p0 ([60] PS): GlassColor = (0.10, 0.10, 0.10, 0.30) in gamma space.
    s.base = vec3(0.10);
    s.alpha = is_windshield ? mix(0.15, 0.30, raw_wtint) : mix(0.30, 0.70, wtint);
  }
  if (!is_instrument_glass && !cockpit_interior_glass) {
    s.alpha = clamp(s.alpha * clamp(frame.mat_car_scales.z, 0.5, 1.6), 0.05, 0.92);
  }
  if (cockpit_interior_glass) s.alpha *= (is_windshield ? 0.35 : 0.45);
  if ((flags & kFlagLampEmissive) != 0u) s.emissive = draw_tint.rgb;
  if ((flags & kFlagInstanced) == 0u && submat != 9u) {
    float win_dmg = 0.0;
    if (has_voxel_dmg_frag) {
      if (submat == 20u) win_dmg = frame.damage_corners.x;
      else if (submat == 21u) win_dmg = frame.damage_corners.y;
      else if (submat == 22u) win_dmg = frame.damage_corners.z;
      else if (submat == 23u) win_dmg = frame.damage_corners.w;
      else if (v_uv0.x < 0.5) win_dmg = frame.damage_corners.x;
      else win_dmg = max(frame.damage_corners.y, max(frame.damage_corners.z, frame.damage_corners.w));
      if (win_dmg > 0.002) {
        highp vec2 guv = clamp(v_uv0, vec2(0.002), vec2(0.998));
        vec4 crack = texture(shared_glass_crack, guv);
        float lum = (crack.r + crack.g + crack.b) * (1.0 / 3.0);
        s.glass_crack_rgb = crack.rgb * win_dmg;
        s.glass_crack_vein = clamp(win_dmg * lum, 0.0, 1.0);
        s.alpha = clamp((s.alpha + win_dmg * lum) * crack.a, 0.0, 1.0);
      }
    } else {
      if (submat == 20u) win_dmg = max(frame.damage_dirt.z, smoothstep(0.25, 0.92, frame.damage_zones.x));
      else if (submat == 21u) win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.y);
      else if (submat == 22u) win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.z);
      else if (submat == 23u) win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.w);
      else if (v_uv0.x < 0.5) win_dmg = max(frame.damage_dirt.z, smoothstep(0.25, 0.92, frame.damage_zones.x));
      else if (v_local_pos.z > 0.55 && abs(v_local_pos.x) < 0.65) win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.y);
      else if (v_local_pos.x < -0.40) win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.z);
      else if (v_local_pos.x > 0.40) win_dmg = smoothstep(0.22, 0.92, frame.damage_zones.w);
      if (win_dmg > 0.04) {
        highp vec2 guv = clamp(v_uv0, vec2(0.002), vec2(0.998));
        vec4 gt = texture(shared_glass_crack, guv);
        bool tempered = (submat == 21u || submat == 22u || submat == 23u || guv.x >= 0.5);
        if (tempered && win_dmg > 0.72 && gt.a < 0.5) discard;
        float crack_rgb = max(gt.r, max(gt.g, gt.b));
        float dmg_vis = smoothstep(0.04, 0.85, win_dmg);
        float vein = smoothstep(mix(0.30, 0.08, dmg_vis), 0.60, crack_rgb) * dmg_vis;
        s.glass_crack_vein = vein;
        s.base = mix(s.base, vec3(0.46, 0.54, 0.52), vein * 0.70);
        s.alpha = clamp(s.alpha + vein * 0.36, 0.0, 0.88);
        s.gloss = mix(s.gloss, 0.30, vein);
      }
    }
  }
  return false;
}

vec3 eval_car_glass_shading(inout CarSurface s, uint flags, uint submat, vec4 draw_tint, vec4 t1,
                            bool has_voxel_dmg_frag, bool kIsGlassAdd, highp float geom_spec_var, float occlusion,
                            float lit, float sun_hemi, vec3 diffuse_light, vec3 dyn_spec_coat, vec3 key,
                            vec3 direct_col, vec3 T_frame, vec3 B_frame) {
  if (kIsGlassAdd || ((flags & kFlagCover) != 0u && submat == 8u)) {
    float cov_occ = occlusion * mix(0.24, 1.0, lit * sun_hemi);
    vec3 cov_refl = env(s.r, clamp(float(geom_spec_var) * 8.0, 0.0, 3.0)) * frame.reflect_tint.rgb * cov_occ;
    float lmask_add = (has_voxel_dmg_frag && (flags & kFlagDamageMap) != 0u && v_tex_damage > 0.01)
                          ? texture(damage_map, v_uv0).a
                          : 1.0;
    float F_cov = mix(0.40, 0.10, pow(s.nv, 5.0));
    float F_cov_lin = F_cov * F_cov;
    s.alpha = 1.0;
    if ((flags & kFlagSlot1) != 0u && draw.params.w > 0.01) {
      bool cov_lit = (flags & kFlagLampEmissive) != 0u;
      vec3 cov_emit = vec3(0.0);
      if (cov_lit) {
        float t1_max = max(t1.r, max(t1.g, t1.b));
        float lens_rib = smoothstep(0.04, 0.65, t1_max);
        float ang = 0.55 + 0.45 * pow(s.nv, 1.15);
        bool red_cov = (draw_tint.r > max(draw_tint.g, draw_tint.b) * 2.0);
        // Retail shaders_v16::tail_light/p0 (#1033) outputs BrakeColor/TailLightColor directly
        // modulated by lens filament texture without solid-fill red halo over-bloom.
        float cov_hdr_gain = red_cov ? 0.22 : 0.35;
        vec3 cov_tint = red_cov ? vec3(draw_tint.r, draw_tint.g * 0.12, draw_tint.b * 0.12) : draw_tint.rgb;
        cov_emit = cov_tint * mix(vec3(0.25), t1.rgb, 0.75) * lens_rib * ang * (kLinearOut ? cov_hdr_gain : 0.35);
      }
      return (F_cov_lin * cov_refl + cov_emit) * lmask_add;
    }
    return (F_cov_lin * cov_refl) * lmask_add;
  }
  if (submat == 6u) {
    return s.base * (diffuse_light + vec3(0.02));
  }
  bool cockpit_interior_glass = (frame.shadow_bias.y > 0.5) && ((flags & kFlagInstanced) == 0u);
  bool drive_ext_glass = !cockpit_interior_glass && (kDriveMode || frame.drive.w > 0.5);
  // FH2 XB1 car_windsheild tangent-space raindrop perturbation + dual-sweep wiper & drying band
  // (SweepDuration=1.2s, SweepDelay=0.5s, DryingBandSize=0.30, DryingSpeed=0.25) gated on kCarNextGen.
  float xb1_ws_refl_mod = 1.0;
  if (kCarNextGen && submat == 20u && (uint(frame.nextgen_flags.x + 0.5) & 4u) != 0u &&
      frame.nextgen_weather.w > 0.01 && !kMobileFast) {
    float rain_w = clamp(max(frame.nextgen_weather.w, frame.nextgen_weather2.y * 0.65), 0.0, 1.0);
    // WeatherManager.fxb Windscreen.ReflectionIntensity: 0.989 dry -> 0.0 heavy storm.
    xb1_ws_refl_mod = mix(0.989, 0.25, smoothstep(0.37, 0.57, rain_w));
    const float kSweepDur = 1.2;
    const float kSweepCycle = 1.7;  // SweepDuration (1.2s) + SweepDelay (0.5s)
    float cyc = mod(frame.env_basis_x.w, kSweepCycle);
    float wiper_clear = 0.0;
    float dry_band = 0.0;
    if (frame.nextgen_weather.w > 0.05) {
      float wp = clamp(cyc / kSweepDur, 0.0, 1.0);
      float wang = (cyc <= kSweepDur) ? ((wp < 0.5) ? (wp * 2.0) : (2.0 - wp * 2.0)) : 0.0;
      vec2 wrel = vec2(v_uv0.x - 0.5, 1.0 - v_uv0.y);
      float wr = length(wrel);
      if (wr > 0.08 && wr < 0.78) {
        float nang = clamp(atan(wrel.x, max(wrel.y, 0.001)) / 1.15 + 0.5, 0.0, 1.0);
        if (cyc <= kSweepDur) {
          float dist_a = abs(nang - wang);
          wiper_clear = clamp(1.0 - dist_a / 0.30, 0.0, 1.0);
          dry_band = smoothstep(0.30, 0.02, dist_a) * 0.25;
        } else {
          float delay_t = (cyc - kSweepDur) / 0.5;
          wiper_clear = clamp((1.0 - delay_t * 0.25) * 0.35, 0.0, 0.35);
        }
      }
    }
    highp float spd = clamp(frame.cockpit_mfd.x, 0.0, 1.0);
    highp vec2 suv =
        vec2(v_uv0.x * 28.0, v_uv0.y * 13.0 - frame.env_basis_x.w * (1.2 + (2.4 + 2.0 * spd) * frame.nextgen_weather.w));
    highp vec2 sip = floor(suv);
    highp float sh = fract(sin(dot(sip, vec2(127.1, 311.7))) * 43758.5453);
    highp float sh2 = fract(sin(dot(sip, vec2(269.5, 183.3))) * 43758.5453);
    highp vec2 scell = fract(suv) - vec2(0.5) - (vec2(sh, sh2) - vec2(0.5)) * 0.36;
    float streak = (1.0 - smoothstep(0.04, 0.28, length(vec2(scell.x * 1.8, scell.y * 0.7)))) * step(0.50, sh);
    float drop_vis = streak * rain_w * clamp(1.0 - wiper_clear * 0.90 - dry_band, 0.0, 1.0);
    if (drop_vis > 0.01) {
      vec2 t_grad = scell * (drop_vis * 0.45);
      s.n = normalize(s.n + T_frame * t_grad.x + B_frame * t_grad.y);
      s.r = reflect(-normalize(frame.eye.xyz - v_position), s.n);
      s.nv = clamp(dot(s.n, normalize(frame.eye.xyz - v_position)), 0.0, 1.0);
      s.alpha = clamp(s.alpha + drop_vis * 0.14, 0.0, 0.92);
    }
  }
  float omv_g = clamp(1.0 - s.nv, 0.0, 1.0);
  float omv_g2 = omv_g * omv_g;
  float omv_g5 = omv_g2 * omv_g2 * omv_g;
  const float f0_g = 0.39210;
  float F_env = clamp((f0_g + (1.0 - f0_g) * omv_g5) * 0.70, 0.0, 1.0);
  float glass_spec_s = cockpit_interior_glass ? 1.0 : clamp(frame.mat_car_scales.w, 0.5, 1.6);
  float glass_refl_damp = (cockpit_interior_glass ? 0.18 : 1.0) * mix(1.0, glass_spec_s, 0.5) * xb1_ws_refl_mod;
  // On Next-Gen windshields (submat == 20u), sample dedicated crisp 256x256 dynamic environment cubemap (mip 0).
  float glass_env_mip = (kCarNextGen && submat == 20u && frame.shadow_far_bias.z > 0.5)
                            ? clamp(float(geom_spec_var) * 2.0, 0.0, 1.0)
                            : clamp(float(geom_spec_var) * 8.0, 0.0, 3.0);
  if (kCarNextGen && frame.nextgen_flags.y >= 0.5 && !cockpit_interior_glass && !(frame.fog_params.w < -0.5)) {
    float g_glass_aa = xb1_grad_spec_aa(0.95, s.n, max(frame.nextgen_ibl_params.w, 0.05));
    glass_env_mip = max(glass_env_mip, xb1_pbr_gloss_to_cube_mip(g_glass_aa));
  }
  vec3 raw_glass_env = env(s.r, glass_env_mip);
  if (kCarNextGen && frame.nextgen_flags.y >= 0.5 && !cockpit_interior_glass && !(frame.fog_params.w < -0.5)) {
    raw_glass_env = xb1_clamp_shadowed_ibl(raw_glass_env, lit, max(frame.nextgen_ibl_params.x, 0.05));
  }
  if (drive_ext_glass) raw_glass_env = raw_glass_env / (vec3(1.0) + raw_glass_env * 0.08);
  float glass_occ = mix(0.72, 1.0, occlusion) * mix(0.78, 1.0, lit);
  vec3 glass_refl = raw_glass_env * frame.reflect_tint.rgb * glass_occ * glass_refl_damp;
  vec3 glass_spec = dyn_spec_coat * (1.0 - s.glass_crack_vein * 0.50);
  if (cockpit_interior_glass) {
    float eff_alpha = min(s.alpha, 0.06);
    float glass_premul = kLinearOut ? eff_alpha : pow(clamp(eff_alpha, 0.0, 1.0), 2.2);
    s.alpha = clamp(max(eff_alpha + F_env * 0.08, s.glass_crack_vein * 0.75), 0.0, 0.85);
    return s.base * diffuse_light * glass_premul + (F_env * 0.16) * glass_refl + glass_spec +
           s.glass_crack_rgb * (diffuse_light + vec3(0.18)) + s.emissive;
  }
  if (frame.fog_params.w < -0.5 && !cockpit_interior_glass) {
    // Retail FM3 shaders_v11::window/p0 ([60] PS): GlassColor=(0.10,0.10,0.10,0.30),
    // F = clamp((1-N.V)^1.5, 0.15, 1.0), oC0.w = min(F + 0.30, 1.0),
    // oC0.rgb = lerp(GlassColor.rgb * shade + spec(3.5, 50), envCube * CubeScale(1.0), F).
    float F_v11 = clamp(pow(omv_g, 1.5), 0.15, 1.0);
    vec3 v11_refl = raw_glass_env * frame.reflect_tint.rgb * glass_occ;
    highp float v11_g_rdotl = clamp(dot(s.r, key), 0.0, 1.0);
    highp float v11_g_p = spec_aa_power(50.0, geom_spec_var);
    vec3 v11_spec = direct_col * (3.5 * float(safe_spec_pow(v11_g_rdotl, v11_g_p)) * lit) + glass_spec;
    float out_a = clamp(s.alpha + F_v11, 0.0, 1.0);
    vec3 glass_rgb = mix(s.base * diffuse_light + v11_spec, v11_refl, F_v11) +
                     s.glass_crack_rgb * (diffuse_light + vec3(0.25)) + s.emissive;
    float premul_a = kLinearOut ? out_a : pow(out_a, 2.2);
    s.alpha = out_a;
    return glass_rgb * premul_a;
  }
  float out_a = clamp(s.alpha + F_env, 0.0, 1.0);
  vec3 glass_rgb = mix(s.base * diffuse_light, glass_refl, F_env) +
                   s.glass_crack_rgb * (diffuse_light + vec3(0.25)) + glass_spec + s.emissive;
  float premul_a = kLinearOut ? out_a : pow(out_a, 2.2);
  s.alpha = out_a;
  return glass_rgb * premul_a;
}
#endif

void eval_car_lamp_material(inout CarSurface s, uint flags, uint submat, vec4 draw_tint, vec4 t0, vec4 t1,
                            bool has_voxel_dmg_frag, bool kIsInstPass) {
  s.base = (flags & kFlagSlot1) != 0u ? t1.rgb : t0.rgb;
  bool lamp_emissive = (flags & kFlagLampEmissive) != 0u;
  bool is_v11_headlight = (frame.fog_params.w < -0.5) && (submat == 32u);
  bool is_v16_refl_or_drl = !(frame.fog_params.w < -0.5) && (submat == 34u || submat == 35u);
  s.reflectivity = lamp_emissive ? 0.30 : (is_v11_headlight ? 0.15 : 0.14);
  s.gloss = lamp_emissive ? 0.85 : (is_v11_headlight ? 0.90 : 0.62);
  s.metal = lamp_emissive ? 0.50 : (is_v11_headlight ? 0.0 : 0.35);
  if (!lamp_emissive && !is_v11_headlight && !is_v16_refl_or_drl) s.base *= 0.78;
  float lamp_alive = 1.0;
  if (!kIsInstPass && (flags & kFlagInstanced) == 0u) {
    if (has_voxel_dmg_frag) {
      if ((flags & kFlagDamageMap) != 0u && v_tex_damage > 0.01) {
        float lmask = texture(damage_map, v_uv0).a;
        lamp_alive *= lmask;
        s.base *= mix(0.22, 1.0, lmask);
        s.gloss *= mix(0.20, 1.0, lmask);
      }
    } else {
      bool is_front = (v_local_pos.z < 0.0);
      bool is_left = (v_local_pos.x < 0.0);
      float corner_dmg = is_front
                             ? (is_left ? frame.damage_corners.x : frame.damage_corners.y)
                             : (is_left ? frame.damage_corners.z : frame.damage_corners.w);
      if (corner_dmg <= 0.001 && frame.damage_dirt.w > 0.01) {
        float lf = smoothstep(0.55, 1.75, -v_local_pos.z) * frame.damage_zones.x;
        float lr = smoothstep(0.55, 1.75, v_local_pos.z) * frame.damage_zones.y;
        float ll = smoothstep(0.35, 0.88, -v_local_pos.x) * frame.damage_zones.z;
        float lri = smoothstep(0.35, 0.88, v_local_pos.x) * frame.damage_zones.w;
        corner_dmg = clamp(max(lf, lr) * 0.72 + max(ll, lri) * 0.35, 0.0, 1.0) * frame.damage_dirt.w;
      }
      if (corner_dmg >= 0.45) {
        float shatter = smoothstep(0.45, 0.78, corner_dmg);
        lamp_alive = 0.0;
        s.base *= mix(0.55, 0.25, shatter);
        s.gloss *= mix(0.45, 0.18, shatter);
      } else if (corner_dmg > 0.22) {
        lamp_alive = mix(1.0, 0.65, smoothstep(0.22, 0.45, corner_dmg));
      }
    }
  }
  if ((flags & kFlagLampEmissive) != 0u) {
    if (is_v16_refl_or_drl && submat == 35u) {
      // Retail shaders_v16 [392] PS: emissive = DRLWhiteColor * dynamicLights2.z * LightsSampler.a (LED dot mask).
      float em_mask = ((flags & kFlagSlot1) != 0u) ? t1.a : 1.0;
      s.emissive = draw_tint.rgb * em_mask * (kLinearOut ? 1.0 : 0.95) * lamp_alive;
      return;
    }
    float peak = max(s.base.r, max(s.base.g, s.base.b));
    float lens_detail = mix(0.12, 1.0, smoothstep(0.02, 0.55, peak));
    float ang = 0.65 + 0.35 * pow(s.nv, 0.85);
    vec3 lamp_tint = draw_tint.rgb;
    bool is_red_lamp = (lamp_tint.r > max(lamp_tint.g, lamp_tint.b) * 2.5);
    // Retail shaders_v16::tail_light/p0 (#1033) outputs BrakeColor/TailLightColor directly
    // (zero synthetic sky_color.w night boost or unlit housing bleed).
    float lamp_hdr_gain = 1.0;
    if (is_red_lamp) lamp_tint.gb *= 0.10;
    s.emissive = lamp_tint * lens_detail * ang * (kLinearOut ? lamp_hdr_gain : 0.95) * lamp_alive;
  }
}

vec3 eval_car_v16_refl_drl_shading(CarSurface s, float paint_scale, highp float geom_spec_var_raw, float occ_refl,
                                   vec3 diffuse_light) {
  // Retail shaders_v16 [369] textured_reflector & [392] drlwhite:
  // LightsSampler.rgb multiplies both PaintScale diffuse and CubeScale(0.90) envCube (zero white Fresnel on dark bezels).
  float tr_ps = (paint_scale > 0.01) ? paint_scale : 0.30;
  vec3 tr_env = env(s.r, clamp(float(geom_spec_var_raw) * 8.0, 0.0, 4.0)) * frame.reflect_tint.rgb * occ_refl;
  return s.base * (tr_ps * diffuse_light + 0.90 * tr_env) + s.emissive;
}
