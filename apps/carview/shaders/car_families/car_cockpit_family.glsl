// Retail shaders_v16 cockpit interior, gauge cluster, headliner, and rearview mirror family.
// Constants verified directly from live TU4 FH1FRM01 cockpit capture (PS#316/#318/#322-325/#346/#348/#1177/#1180/#1190).

void eval_car_cockpit_material(inout CarSurface s, uint klass, uint flags, uint submat, vec4 draw_tint, vec4 t0,
                               vec4 t1, bool kAllowFullSpecial) {
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  if ((flags & kFlagCutout) != 0u) {
    // Retail shaders_v16 PS#318 (cockpit_z_gauge_emissive_alpha): cutout tests CockpitInteriorHiSampler
    // (t0 = interior_lod0.xds DXT5), NOT t1 (interior_emissive_lod0.xds DXT1 which has a == 1.0 everywhere).
    if (klass == kGauge) {
      if ((flags & kFlagNoSlot0) == 0u && t0.a < 0.5) discard;
    } else if ((flags & kFlagSlot1) != 0u && t1.a < 0.5) {
      discard;
    }
  }
#endif
  s.base = (flags & kFlagSlot1) != 0u ? t1.rgb : t0.rgb;
  float head_amt = clamp(frame.cockpit_mfd_ext.w, 0.0, 1.0);
  // Retail PS#316/#1180: CockpitGaugesEmissive = 0.30 modulated strictly by dynamicLights2.x (head_amt).
  float gauge_night_atten = mix(1.0, 0.72, clamp(max(frame.sky_color.w, frame.ground_color.w), 0.0, 1.0));
  if (kAllowFullSpecial && submat == 15u) {
    bool is_v11_gn = (frame.fog_params.w < -0.5);
    s.base = (flags & kFlagNoSlot0) == 0u ? t0.rgb : s.base;
    if (is_v11_gn) {
      // Retail FM3 shaders_v11::gauge_needle/p0 ([65] PS):
      // oC0.rgb = (cockpitInteriorHiSampler.rgb * GaugeEmissiveScale) * SH_lighting + spec.
      float gn_scale = (draw_tint.r > 0.01) ? clamp(draw_tint.r, 0.5, 8.0) : 1.0;
      s.base *= gn_scale;
      s.emissive = vec3(0.0);
    } else {
      // Retail FH1/FH2 PS#316 (gauge_needle / #1179): s1 * 1.0 diffuse, s2 * 0.30 * dynamicLights2.x emissive.
      vec3 needle_em = (flags & kFlagSlot1) != 0u ? t1.rgb : s.base;
      s.emissive = needle_em * (0.30 * head_amt * gauge_night_atten);
    }
    s.gloss = 0.25;
  } else if (kAllowFullSpecial && submat == 16u) {
    // Retail FM3 shaders_v11 PS[67] (cockpit_digital_gauge/p0) + Media/Cars/ShaderSettings/Normal.xml:
    //   oC0.rgb = digitalGaugeSampler * DigitalGaugeScale(0.70) (linear UNORM 0x18280186, unshadowed).
    // Retail FH1/FH2 shaders_v16 PS#321 (cockpit_digital_gauge/p0) + Normal.xml:
    //   pure emissive tex_lin * DigitalGaugeScale(0.09) * max(shadow, MinShadowValue(0.95)).
    bool is_v11_dig = (frame.fog_params.w < -0.5);
    vec3 dig_tex = (flags & kFlagSlot1) != 0u
                       ? t1.rgb
                       : ((flags & kFlagNoSlot0) == 0u ? t0.rgb : vec3(0.015, 0.018, 0.022));
    s.base = vec3(0.0);
    s.emissive = dig_tex * (is_v11_dig ? 0.70 : 0.09);
    s.gloss = 0.0;
    s.reflectivity = 0.0;
  } else if (kAllowFullSpecial && submat == 17u) {
    // Retail gauge dial (#1180): CockpitInteriorHiSampler * CockpitPlasticPaintScale (0.009)
    // plus backlit CockpitGaugeEmissiveSampler * CockpitGaugesEmissive (0.30) * dynamicLights2.x.
    vec3 dial_bg = (flags & kFlagNoSlot0) == 0u ? t0.rgb : vec3(0.015, 0.016, 0.018);
    vec3 mark = (flags & kFlagSlot1) != 0u ? t1.rgb : vec3(0.0);
    s.base = dial_bg * 0.009;
    s.emissive = mark * (0.30 * head_amt * gauge_night_atten);
    s.gloss = 0.25;
  } else if (!kAllowFullSpecial || klass == kInterior) {
    bool is_v16_headliner = (frame.fog_params.w >= -0.5 && submat == 23u && draw.params.w > 0.001);
    if (is_v16_headliner) {
      // Retail shaders_v16 cockpit_headliner (FH1 PS#343 / FM4 Draw #412): flat linear CockpitHeadlinerColor (0.04666),
      // zero diffuse sampler (only s13 ShadowMaskSamp).
      s.base = vec3(draw.params.w);
    } else if ((flags & kFlagSlot1) != 0u) {
      s.base = t1.rgb * draw_tint.rgb;
    } else if (submat == 5u) {
      s.base = vec3(0.24, 0.25, 0.27) * draw_tint.rgb;
    } else {
      // Fallback when interior_lod0.xds is absent: linearized dark solid (0.047 sRGB -> 0.0036 lin)
      // or FM3 cockpit_headliner CockpitHeadlinerColor.
      s.base = (submat == 23u) ? draw_tint.rgb : vec3(0.0036);
    }
    if (submat == 5u) {
      // Retail shaders_v11::cockpit_metal/p0 ([73] PS) has ZERO CubeSampler reflection;
      // shaders_v16::cockpit_metal/p0 (#339) adds env reflection.
      bool is_v11_cp_mat = (frame.fog_params.w < -0.5);
      s.metal = 0.0;
      s.gloss = is_v11_cp_mat ? 0.35 : 0.52;
      s.reflectivity = is_v11_cp_mat ? 0.0 : 0.25;
    } else if (submat == 19u) {
      s.gloss = 0.62;
      s.reflectivity = 0.05;
    } else if (submat == 21u || submat == 22u) {
      s.gloss = 0.28;
      s.reflectivity = 0.0;
    } else if (submat == 23u) {
      s.gloss = 0.0;
      s.reflectivity = 0.0;
    } else if (submat == 31u) {
      // Retail Shared.zip/ShaderSettings/Normal.xml <cockpit_reflector>:
      // FresnelIndex = 3.50 (F0 = 0.3086), FresnelScalar = 0.20, PaintScale = 0.50.
      s.gloss = 0.96;
      s.reflectivity = 0.3086;
    } else {
      s.gloss = 0.22;
      s.reflectivity = 0.0;
    }
  } else {
    // Retail shaders_v11::gauge_emissive/p0 (FM3 Draw #912, no interior_emissive_lod0.xds):
    // single-texture analog gauge dials shade directly from interior_lod0.xds without 0.009 crush.
    s.base = (flags & kFlagSlot1) != 0u ? t1.rgb : t0.rgb;
    s.emissive = s.base * (0.30 * head_amt * gauge_night_atten);
    s.gloss = 0.25;
  }
}

vec3 eval_car_cockpit_diffuse_light(uint klass, uint submat, bool in_cockpit_interior, vec3 sun_col, vec3 sky_col,
                                    vec3 gnd_col, vec3 hemi_col, float ndl, float lit, float sh_t, float car_ibl_amb,
                                    float car_night_w, float prt_l0) {
  // Retail shaders_v16: FM4 live PS c69 shLightScalars = (5.0, 8.0) (verified LeMans/Hockenheim draws #351/#412),
  // FH1/FH2 = (2.5, 4.0); FM3 shaders_v11 (fog_params.w < -0.5) = (1.5, 1.0).
  bool is_v11_cp = (frame.fog_params.w < -0.5);
  bool is_fm4_cp = (!is_v11_cp && frame.fm3_sky_params.w > 1.5);
  // Retail FM3 shaders_v11::gauge_needle/p0 ([65] PS) uses full cockpit SH ambient & MinShadowValue=0.25;
  // only FH1/FH2 v16 submat 15/17 and digital gauge submat 16 use the dark-gauge branch.
  bool is_v16_dark_gauge = (!is_v11_cp && (submat == 15u || submat == 17u)) || (submat == 16u);
  if (is_v16_dark_gauge) {
    if (submat == 16u) return vec3(0.0);
    float g_dir_k = is_v11_cp ? 1.5 : 2.5;
    if (submat == 17u) {
      // Retail Draw #1062 (Miata gauge dial): c128.x = 0.0 (no 0.10 shadow leak), c129.x * c69.y = 0.003 * 4.0 = 0.012
      // (expressed against s.base = dial_bg * 0.009 so dial_bg * 0.009 * (0.003 * 4.0 / 0.009) == dial_bg * 0.012).
      return sun_col * g_dir_k * ndl * lit + vec3(0.003 * 4.0 / 0.009) * mix(1.0, 0.25, car_night_w);
    }
    // Retail #1179 gauge needle/overlay: direct * g_dir_k * max(shadow, 0.0) + GaugeAmbientAmt (0.003) * 4.0.
    return sun_col * g_dir_k * ndl * lit + vec3(0.003 * 4.0) * mix(1.0, 0.25, car_night_w);
  }
  float min_cp_shadow = 0.0;
  if (is_v11_cp) {
    // Retail FM3 Normal.xml: cockpit_plastic (submat 33) MinShadowValue=1.50 (disables VSM self-shadowing),
    // cockpit_bump_plastic / cockpit_leather / cockpit_metal / cockpit_stitching / cloth / rubber = 0.25.
    if (in_cockpit_interior) {
      min_cp_shadow = (submat == 33u) ? 1.50 : ((klass == kChrome && submat == 24u) ? 0.20 : 0.25);
    }
  } else if (is_fm4_cp) {
    // Retail FM4 live Hockenheim Dusk cockpit Draw #403/#413: c87 MinShadowValue = 0.20 (plastic/leather) / 0.60+ (metal),
    // Draw #412 cockpit_headliner (submat 23 + params.w > 0): c82.x = 0.0.
    min_cp_shadow =
        (submat == 5u) ? 0.60 : ((submat == 23u && draw.params.w > 0.001) ? 0.0 : (in_cockpit_interior ? 0.20 : 0.0));
  } else {
    min_cp_shadow = (submat == 5u) ? 0.60
                                   : ((klass == kChrome && submat == 24u) ? (in_cockpit_interior ? 0.20 : 0.0) : 0.0);
  }
  float diff_shadow = clamp(max(lit, min_cp_shadow), 0.0, 1.0);
  // Vertex L0 SH irradiance scaled by shLightScalars.y (4.0 on v16, 1.0 on v11) without double-darkening * occlusion.
  // Retail FM3 shaders_v11 [71]/[73]/[74]/[79] PS apply zero prt_vis darkening; FH1/FH2 v16 preserve PRT occlusion.
  float prt_vis = is_v11_cp ? 1.0
                            : ((submat == 23u) ? clamp(mix(0.32, 0.92, prt_l0), 0.32, 0.95)
                                               : clamp(mix(0.16, 0.92, prt_l0), 0.16, 0.95));
  vec3 l0_probe = max(vec3(frame.sh_l1_r.x, frame.sh_l1_g.x, frame.sh_l1_b.x) * (1.1807 * 0.31830989),
                      mix(gnd_col, sky_col, max(sh_t, 0.45)) * car_ibl_amb);
  l0_probe *= mix(1.0, 0.45, car_night_w);
  vec3 sh_amb_cp =
      (submat == 23u || submat == 34u) ? (l0_probe * prt_vis) : (mix(hemi_col, l0_probe, 0.45) * prt_vis);
  if (!is_v11_cp && klass == kChrome && submat == 24u) {
    // Retail shaders_v16::cockpit_chrome/p0 ([346] PS): ChromeDiffuseScale=0.0, ChromeAmbientScale=0.02
    // (s.base already carries 0.02; no 2.5x sun or 4.0x shLightScalars amplification).
    return sh_amb_cp;
  }
  float cp_dir_k = in_cockpit_interior ? (is_v11_cp ? 1.5 : (is_fm4_cp ? 5.0 : 2.5)) : (is_v11_cp ? 0.18 : 1.0);
  float cp_hemi_k = in_cockpit_interior ? (is_v11_cp ? 1.0 : (is_fm4_cp ? 8.0 : 4.0)) : (is_v11_cp ? 0.32 : 1.0);
  return sun_col * (cp_dir_k * ndl * diff_shadow) + sh_amb_cp * cp_hemi_k;
}

vec3 eval_car_cockpit_specular(uint klass, uint submat, bool in_cockpit_interior, vec3 n_geom, vec3 r, vec3 view,
                               vec3 key, vec3 direct_col, vec3 dyn_spec_std, float lit,
                               highp float geom_spec_var_raw) {
  // Retail shaders_v16 PS#348/#1177/#1179/#1180/#1191: R*L Phong specular scaled by shLightScalars.x (2.5 on v16,
  // 1.5 on FM3 v11) and max(shadow, MinCockpitSpecular = 0.02); cloth/headliner (submat 23) has zero specular.
  // Apply Toksvig/Kaplanyan geometric normal-variance spec-AA so thin curved air-vent slats never firefly.
  bool is_v11_cp = (frame.fog_params.w < -0.5);
  bool is_fm4_cp = (!is_v11_cp && frame.fm3_sky_params.w > 1.5);
  float cp_spec_k = is_v11_cp ? 1.5 : (is_fm4_cp ? 5.0 : 2.5);
  float rdotl_geom = clamp(dot(reflect(-view, n_geom), key), 0.0, 1.0);
  float rdotl_bump = clamp(dot(r, key), 0.0, 1.0);
  float aa_damp = 1.0 / (1.0 + 3.5 * float(geom_spec_var_raw));
  float min_cp_spec = (klass == kInterior && submat == 5u)
                          ? (is_v11_cp ? (in_cockpit_interior ? 0.25 : 0.02) : (0.10 * aa_damp))
                          : 0.02;
  float spec_shadow = max(lit, min_cp_spec);
  float sp = 0.0;
  if (klass == kGauge) {
    highp float gp = spec_aa_power((submat == 17u) ? 11.0 : 38.0, geom_spec_var_raw);
    sp = (submat == 16u) ? 0.0 : (float(safe_spec_pow(rdotl_bump, gp)) * ((submat == 17u) ? 0.03 : 0.13) * aa_damp);
  } else if (submat == 5u) {
    // Retail FM3 Normal.xml <cockpit_metal>: Power=40/Amount=0.093, Power2=5/Amount2=0.36;
    // Retail FH1/FH2 Normal.xml <cockpit_metal> + PS[339]: Power=95/Amount=0.75, Power2=8.5/Amount2=0.25, MinSpec=0.10.
    highp float m1 = spec_aa_power(is_v11_cp ? 40.0 : 95.0, geom_spec_var_raw);
    highp float m2 = spec_aa_power(is_v11_cp ? 5.0 : 8.5, geom_spec_var_raw);
    sp = is_v11_cp
             ? (float(safe_spec_pow(rdotl_bump, m1)) * 0.093 + float(safe_spec_pow(rdotl_bump, m2)) * 0.36) * aa_damp
             : (float(safe_spec_pow(rdotl_geom, m1)) * 0.75 + float(safe_spec_pow(rdotl_bump, m2)) * 0.25) * aa_damp;
  } else if (submat == 19u) {
    highp float wp = spec_aa_power(16.0, geom_spec_var_raw);
    sp = float(safe_spec_pow(rdotl_bump, wp)) * 0.25 * aa_damp;
  } else if (submat == 21u || submat == 22u) {
    highp float lp = spec_aa_power(12.0, geom_spec_var_raw);
    sp = float(safe_spec_pow(rdotl_bump, lp)) * 0.17 * aa_damp;
  } else if (submat != 23u && submat != 31u && submat != 34u) {
    highp float pp = spec_aa_power(7.0, geom_spec_var_raw);
    sp = float(safe_spec_pow(rdotl_bump, pp)) * 0.17 * aa_damp;
  }
  return direct_col * (cp_spec_k * sp * spec_shadow) +
         dyn_spec_std * ((klass == kGauge || submat == 23u || submat == 34u) ? 0.0 : 0.25);
}

vec3 eval_car_mirror_shading(uint submat, vec3 r, float occlusion) {
  if (frame.shadow_far_bias.w > 0.5 && draw.uv1.y > 0.0 && draw.uv1.w > 0.0) {
    // Retail shaders_v16 PS#322-325 (live FH1FRM01 #1162/#1165/#1193):
    // Single rear-facing mirror RT sampled across three horizontal U bands:
    //   mirrorLeft   (10): car-left 30%  [0.70, 1.00]
    //   mirrorMiddle (11): full 100%     [0.00, 1.00]
    //   mirrorRight  (12): car-right 30% [0.00, 0.30]
    float u_lo = 0.004, u_hi = 0.996;
    if (submat == 10u) {
      u_lo = 0.70;
      u_hi = 0.996;
    } else if (submat == 12u) {
      u_lo = 0.004;
      u_hi = 0.30;
    }
    uint mir_mode = uint(max(draw.params.w, 0.0) + 0.5);
    float u_loc = 0.5;
    float v_loc = 0.5;
    if ((mir_mode & 1u) != 0u) {
      u_loc = clamp((v_uv0.x - draw.uv1.x) * draw.uv1.y, 0.0, 1.0);
      if ((mir_mode & 2u) != 0u) u_loc = 1.0 - u_loc;
      v_loc = clamp((v_uv0.y - draw.uv1.z) * draw.uv1.w, 0.0, 1.0);
      if ((mir_mode & 4u) != 0u) v_loc = 1.0 - v_loc;
    } else {
      u_loc = clamp((v_position.x - draw.uv1.x) * draw.uv1.y, 0.0, 1.0);
      v_loc = clamp(1.0 - (v_position.y - draw.uv1.z) * draw.uv1.w, 0.0, 1.0);
    }
    vec2 muv = vec2(mix(u_lo, u_hi, 1.0 - u_loc), clamp(v_loc, 0.01, 0.99));
    return texture(mirror_map, muv).rgb;
  }
  return env(r, 0.45) * (0.28 * occlusion);
}
