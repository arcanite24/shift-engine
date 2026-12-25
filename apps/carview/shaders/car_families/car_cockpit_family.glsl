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
    // Retail PS#316 (gauge_needle / #1179): s1 * 1.0 diffuse, s2 * 0.30 * dynamicLights2.x emissive.
    s.base = (flags & kFlagNoSlot0) == 0u ? t0.rgb : s.base;
    vec3 needle_em = (flags & kFlagSlot1) != 0u ? t1.rgb : s.base;
    s.emissive = needle_em * (0.30 * head_amt * gauge_night_atten);
    s.gloss = 0.25;
  } else if (kAllowFullSpecial && submat == 16u) {
    // Retail shaders_v16 PS#321 (cockpit_digital_gauge/p0) + Normal.xml:
    // pure emissive tex_lin * DigitalGaugeScale(0.09) * max(shadow, MinShadowValue(0.95));
    // zero diffuse sun/SH blow-out and zero specular (fixes R8 nav screen white clip).
    vec3 dig_tex = (flags & kFlagSlot1) != 0u
                       ? t1.rgb
                       : ((flags & kFlagNoSlot0) == 0u ? t0.rgb : vec3(0.015, 0.018, 0.022));
    s.base = vec3(0.0);
    s.emissive = dig_tex * (0.09 * gauge_night_atten);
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
    if ((flags & kFlagSlot1) != 0u) {
      s.base = t1.rgb * draw_tint.rgb;
    } else if (submat == 5u) {
      s.base = vec3(0.24, 0.25, 0.27) * draw_tint.rgb;
    } else {
      // Retail cockpit_solid (#1190: c156=0.047) and cockpit_headliner (#921/[343]: CockpitHeadlinerColor).
      s.base = (submat == 23u) ? draw_tint.rgb : vec3(0.047);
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
  // Retail shaders_v16 (FH1/FH2) shLightScalars = (2.5, 4.0); retail shaders_v11 (FM3 circuit fog_params.w < -0.5)
  // uses worldLightDirScalar = 1.5 and SH ambient scale = 1.0 (verified FM3 frame_1880 Draws #897-#921).
  bool is_v11_cp = (frame.fog_params.w < -0.5);
  bool is_v16_dark_gauge = (submat == 15u) || (submat == 16u) || (submat == 17u);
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
  float min_cp_shadow = (submat == 5u) ? (is_v11_cp ? (in_cockpit_interior ? 0.25 : 0.0) : 0.60)
                                       : ((klass == kChrome && submat == 24u) ? (in_cockpit_interior ? 0.20 : 0.0) : 0.0);
  float diff_shadow = max(lit, min_cp_shadow);
  // Vertex L0 SH irradiance scaled by shLightScalars.y (4.0 on v16, 1.0 on v11) without double-darkening * occlusion.
  // Keep downward-facing roof headliner (submat 23) lit by cabin L0 ambient bounce while honoring
  // dark recessed binnacle/dash PRT occlusion (0.16..0.92).
  float prt_vis = (submat == 23u) ? clamp(mix(0.32, 0.92, prt_l0), 0.32, 0.95)
                                  : clamp(mix(0.16, 0.92, prt_l0), 0.16, 0.95);
  vec3 l0_probe = max(vec3(frame.sh_l1_r.x, frame.sh_l1_g.x, frame.sh_l1_b.x) * (1.1807 * 0.31830989),
                      mix(gnd_col, sky_col, max(sh_t, 0.45)) * car_ibl_amb);
  l0_probe *= mix(1.0, 0.45, car_night_w);
  vec3 sh_amb_cp = (submat == 23u) ? (l0_probe * prt_vis) : (mix(hemi_col, l0_probe, 0.45) * prt_vis);
  float cp_dir_k = in_cockpit_interior ? (is_v11_cp ? 1.5 : 2.5) : (is_v11_cp ? 0.18 : 1.0);
  float cp_hemi_k = in_cockpit_interior ? (is_v11_cp ? 1.0 : 4.0) : (is_v11_cp ? 0.32 : 1.0);
  return sun_col * (cp_dir_k * ndl * diff_shadow) + sh_amb_cp * cp_hemi_k;
}

vec3 eval_car_cockpit_specular(uint klass, uint submat, bool in_cockpit_interior, vec3 n_geom, vec3 r, vec3 view,
                               vec3 key, vec3 direct_col, vec3 dyn_spec_std, float lit) {
  // Retail shaders_v16 PS#348/#1177/#1179/#1180/#1191: R*L Phong specular scaled by shLightScalars.x (2.5 on v16,
  // 1.5 on FM3 v11) and max(shadow, MinCockpitSpecular = 0.02); cloth/headliner (submat 23) has zero specular.
  bool is_v11_cp = (frame.fog_params.w < -0.5);
  float cp_spec_k = is_v11_cp ? 1.5 : 2.5;
  float rdotl_geom = clamp(dot(reflect(-view, n_geom), key), 0.0, 1.0);
  float rdotl_bump = clamp(dot(r, key), 0.0, 1.0);
  float min_cp_spec = (klass == kInterior && submat == 5u)
                          ? (is_v11_cp ? (in_cockpit_interior ? 0.25 : 0.02) : 0.60)
                          : 0.02;
  float spec_shadow = max(lit, min_cp_spec);
  float sp = 0.0;
  if (klass == kGauge) {
    sp = (submat == 16u) ? 0.0 : ((submat == 17u) ? (pow(rdotl_bump, 11.0) * 0.03) : (pow(rdotl_bump, 38.0) * 0.13));
  } else if (submat == 5u) {
    // Retail FM3 Normal.xml <cockpit_metal>: CockpitSpecularPower=40/Amount=0.093, Power2=5/Amount2=0.36.
    sp = is_v11_cp ? (pow(rdotl_bump, 40.0) * 0.093 + pow(rdotl_bump, 5.0) * 0.36)
                   : (pow(rdotl_geom, 3.0) * 0.30 + pow(rdotl_bump, 5.0) * 1.00);
  } else if (submat == 19u) {
    sp = pow(rdotl_bump, 16.0) * 0.25;
  } else if (submat == 21u || submat == 22u) {
    sp = pow(rdotl_bump, 12.0) * 0.17;
  } else if (submat != 23u && submat != 31u) {
    sp = pow(rdotl_bump, 7.0) * 0.17;
  }
  return direct_col * (cp_spec_k * sp * spec_shadow) + dyn_spec_std * ((klass == kGauge || submat == 23u) ? 0.0 : 0.25);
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
