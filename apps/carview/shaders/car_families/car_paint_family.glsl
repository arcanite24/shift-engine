// Retail shaders_v16 car paint, livery, damage/dirt, and clearcoat BRDF family.

void eval_car_paint_material(inout CarSurface s, uint flags, uint submat, vec4 draw_tint, vec4 t0, vec4 t1,
                             vec3 stripe_rgb, vec3 view, vec3 T_frame, vec3 B_frame, bool kIsInstPass,
                             bool kAllowFullSpecial) {
  vec3 paint_col = draw_tint.rgb;
  bool is_inst_paint = kIsInstPass || ((flags & kFlagInstanced) != 0u);
  if (is_inst_paint && car_instances[v_instance].lamp_rgb[0].w > 0.5) {
    paint_col = car_instances[v_instance].lamp_rgb[0].rgb;
  }
  float inst_fin_enc = is_inst_paint ? car_instances[v_instance].stripe.w : 0.0;
  bool use_reg = !kIsInstPass && ((flags & kFlagInstanced) == 0u || (!kDriveMode && frame.drive.w < 0.5)) &&
                 submat >= 1u && submat <= 3u && frame.region_finish[submat - 1u].w > 0.5;
  vec4 reg_fin = use_reg ? frame.region_finish[submat - 1u] : frame.paint_finish;
  vec4 reg_tt = use_reg ? frame.region_two_tone[submat - 1u] : frame.paint_two_tone;
  int finish = kIsInstPass
                   ? ((inst_fin_enc > 0.5)
                          ? (int(inst_fin_enc + 0.5) - 1)
                          : ((draw.params.w > 0.5) ? (int(draw.params.w + 0.5) - 1)
                                                   : (((flags & kFlagMetallic) != 0u) ? 1 : 0)))
                   : (use_reg
                          ? int(reg_fin.x + 0.5)
                          : ((draw.params.w > 0.5)
                                 ? (int(draw.params.w + 0.5) - 1)
                                 : (((flags & kFlagInstanced) == 0u || (!kDriveMode && frame.drive.w < 0.5))
                                        ? int(frame.paint_finish.x + 0.5)
                                        : ((inst_fin_enc > 0.5)
                                               ? (int(inst_fin_enc + 0.5) - 1)
                                               : (((flags & kFlagMetallic) != 0u) ? 1 : 0)))));
  float xml_paint_scale = clamp(draw_tint.a, 0.15, 1.85);
  if (finish == 1) {
    s.flake_boost = 1.0;
    s.is_clearcoat = true;
    s.paint_metallic = 1.0;
    s.paint_scale = 0.50;
    s.gloss = 0.94;
    s.reflectivity = 0.0465;
  } else if (finish == 2) {
    s.is_matte_paint = true;
    bool use_matte_ubo = !is_inst_paint && !use_reg;
    float m_fidx = use_matte_ubo ? clamp(frame.paint_shader_a.x, 1.05, 2.6) : 1.32;
    float m_fscl = use_matte_ubo ? clamp(frame.paint_shader_a.y, 0.0, 1.2) : 0.30;
    float m_cube = use_matte_ubo ? clamp(frame.paint_shader_a.z, 0.05, 1.2) : 0.25;
    float m_f0 = (m_fidx - 1.0) / (m_fidx + 1.0);
    float m_p2 = use_matte_ubo ? clamp(frame.paint_shader_b.y, 2.0, 64.0) : 12.0;
    s.metal = 0.04;
    s.gloss = clamp(0.14 + sqrt(m_p2) * 0.032, 0.14, 0.42);
    s.reflectivity = clamp(m_f0 * m_f0 * max(m_fscl, 0.18) * max(m_cube, 0.20) * 1.4, 0.012, 0.065);
  } else if (!kIsInstPass && finish == 3) {
    float sin2_t = max(1.0 - s.nv * s.nv, 0.0) / (1.55 * 1.55);
    float cos_t = sqrt(max(1.0 - sin2_t, 0.0));
    float tt_scale = max(reg_fin.y, 0.15);
    float tt_bias = reg_fin.z;
    float tt_pow = max(reg_tt.w, 1.0);
    float fres = clamp(pow(1.0 - cos_t, clamp(tt_pow * 0.25, 0.8, 5.0)) * (1.35 + tt_scale * 2.2) + tt_bias, 0.0, 1.0);
    paint_col = mix(paint_col, reg_tt.rgb, fres);
    s.flake_boost = 1.15;
    s.is_clearcoat = true;
    s.paint_metallic = 1.0;
    s.paint_scale = 0.50;
    s.gloss = 0.95;
    s.reflectivity = 0.0465;
  } else if (finish == 4) {
    s.metal = 0.94;
    s.gloss = 0.97;
    s.reflectivity = 0.72;
  } else if (!kIsInstPass && finish == 5) {
    vec3 an_c = abs(s.n);
    vec2 cuv = (an_c.y >= an_c.x && an_c.y >= an_c.z) ? v_local_pos.xz
             : (an_c.x >= an_c.z)                     ? v_local_pos.zy
                                                      : v_local_pos.xy;
    if ((flags & kFlagCarbonTex) != 0u) {
      highp vec2 cf_uv = cuv * 12.0;
      vec4 cf_tex = texture(slot1, cf_uv);
      vec2 cf_nm = (texture(normal_map, cf_uv).xy * 2.0 - 1.0) * 0.85;
      float cf_nz = sqrt(max(1.0 - dot(cf_nm, cf_nm), 0.04));
      s.n = normalize(T_frame * cf_nm.x + B_frame * cf_nm.y + s.n * cf_nz);
      s.r = reflect(-view, s.n);
      s.nv = clamp(dot(s.n, view), 0.0, 1.0);
      paint_col = mix(paint_col * 0.22, paint_col * 0.62, cf_tex.a);
    } else {
      highp vec2 wuv = v_local_pos.xz * 55.0 + v_local_pos.yy * 55.0;
      float weave = sin(wuv.x) * cos(wuv.y);
      paint_col = mix(paint_col * 0.22, paint_col * 0.52, 0.5 + 0.5 * weave);
    }
    s.is_clearcoat = true;
    s.coat_uses_smooth_normal = true;
    s.paint_metallic = 0.20;
    s.paint_scale = 0.90;
    s.gloss = 0.92;
    s.reflectivity = 0.047;
  } else if (kAllowFullSpecial && finish == 6) {
    float ring = sin((v_local_pos.z * 16.0 + fbm(v_local_pos.xz * 6.0) * 4.0) * 3.14159);
    paint_col = mix(paint_col * 0.45, paint_col * 1.05, 0.5 + 0.5 * ring);
    s.is_clearcoat = true;
    s.paint_metallic = 0.0;
    s.paint_scale = 1.0;
    s.gloss = 0.78;
    s.reflectivity = 0.047;
  } else if (kAllowFullSpecial && finish == 7) {
    float c1 = fbm(v_local_pos.xz * 3.2 + v_local_pos.y * 2.4);
    float c2 = fbm(v_local_pos.xz * 5.8 - v_local_pos.y * 3.1 + 7.3);
    vec3 dark_c = paint_col * 0.30;
    vec3 mid_c = mix(paint_col, reg_tt.rgb, 0.6);
    paint_col = c1 < 0.42 ? dark_c : (c2 > 0.56 ? mid_c : paint_col);
    s.metal = 0.0;
    s.gloss = 0.18;
    s.reflectivity = 0.02;
  } else {
    s.is_clearcoat = true;
    s.reflectivity = 0.047;
    s.gloss = 0.95;
    if ((flags & kFlagMetallic) != 0u) {
      s.paint_metallic = 1.0;
      s.paint_scale = 0.50;
      s.flake_boost = 0.72;
    }
  }

  if (!use_reg && (finish == 0 || finish == 1 || finish == 2)) {
    if (!kIsInstPass && (flags & kFlagInstanced) == 0u) {
      float m_scale = frame.paint_shader_d.y;
      if (m_scale > 0.001) {
        float m_pow = clamp(frame.paint_shader_c.w, 0.25, 16.0);
        float m_bias = frame.paint_shader_d.x;
        float m_t = clamp(pow(1.0 - s.nv, m_pow) * m_scale + m_bias, 0.0, 1.0);
        paint_col = mix(paint_col, frame.paint_shader_c.rgb, m_t * (1.0 - t0.a));
      }
    } else if (finish == 1) {
      vec3 inst_flop = paint_col * vec3(0.58, 0.60, 0.68);
      float m_t = clamp(pow(1.0 - s.nv, 3.2) * 0.28, 0.0, 0.45);
      paint_col = mix(paint_col, inst_flop, m_t * (1.0 - t0.a));
    }
  }

#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  if ((flags & kFlagCutout) != 0u && t0.a < 0.063) discard;
#endif
  vec3 texel = (flags & kFlagStripe) != 0u ? stripe_rgb : t0.rgb;
  if (kCarFm3Fm4 && frame.fog_params.w < -0.5) {
    // Retail FM3 shaders_v11::body/p0 ([47] PS): gamma-space PaintColor * PaintScale (0.60 metallic / 0.80 normal),
    // albedo = (1 - s0.a) * (PaintColor * PaintScale) + s0.rgb * s0.a.
    vec3 v11_paint_col = encode_srgb(paint_col);
    float v11_ps = (s.paint_metallic > 0.01) ? 0.60 : clamp(xml_paint_scale, 0.60, 0.80);
    s.base = mix(v11_paint_col * v11_ps, texel, t0.a);
    s.paint_scale = v11_ps;
  } else {
    s.base = mix(paint_col, texel, t0.a);
    if (!use_reg && draw.params.w <= 0.5 && (finish == 0 || finish == 1 || finish == 2) &&
        abs(xml_paint_scale - 1.0) > 0.01) {
      s.paint_scale = xml_paint_scale;
    }
  }
  s.paint_metallic *= (1.0 - t0.a);
  s.paint_scale = mix(s.paint_scale, 1.0, t0.a);
  if ((flags & kFlagCutout) != 0u) {
    s.paint_metallic = 0.0;
    s.coat_mask = 0.0;
    s.gloss = 0.20;
  }
  if ((flags & kFlagRaceLivery) != 0u) {
    s.base = t0.rgb;
    s.paint_metallic = 0.0;
    s.paint_scale = 1.0;
  }

  if (!kIsInstPass) {
    if ((flags & kFlagLivery) != 0u && frame.options.z > 1.5) {
      vec4 liv = texture(livery, v_uv0);
      float mask_a = liv.a * (1.0 - t0.a);
      s.base = mix(s.base, liv.rgb, mask_a);
      s.paint_metallic *= (1.0 - mask_a * 0.85);
      s.paint_scale = mix(s.paint_scale, 1.0, mask_a);
      s.metal = mix(s.metal, 0.04, mask_a * 0.85);
      s.gloss = mix(s.gloss, 0.90, mask_a * 0.75);
    } else if ((flags & kFlagLivery) != 0u && frame.options.z > 0.5) {
      s.base = mix(s.base, vec3(1.0, 0.0, 1.0), 0.5 * texture(livery, v_uv0).r * (1.0 - t0.a));
    }
  }
}

void apply_car_damage_and_dirt(inout CarSurface s, uint klass, uint flags, vec4 t0, bool has_voxel_dmg_frag,
                               bool kIsInstPass, bool kIsPlayerDrive) {
  bool inst_dd = kIsInstPass || ((flags & kFlagInstanced) != 0u);
  if (!inst_dd && !has_voxel_dmg_frag && (frame.damage_dirt.x + frame.damage_dirt.w) < 0.005) return;
  vec4 dmg_zones_v = frame.damage_zones;
  float dmg_scratch_v = frame.damage_dirt.w;
  float body_dirt_v = frame.damage_dirt.x;
  if (inst_dd) {
    uint zbits = uint(round(max(car_instances[v_instance].pad.y, 0.0)));
    dmg_zones_v = vec4(float(zbits & 63u), float((zbits >> 6u) & 63u),
                       float((zbits >> 12u) & 63u), float((zbits >> 18u) & 63u)) * (1.0 / 63.0);
    dmg_scratch_v = clamp(car_instances[v_instance].pad.z, 0.0, 1.0);
    uint dbits = uint(round(max(car_instances[v_instance].pad.w, 0.0)));
    body_dirt_v = float(dbits & 255u) * (1.0 / 255.0);
  }
  float z_front = smoothstep(0.65, 1.95, -v_local_pos.z) * dmg_zones_v.x;
  float z_rear = smoothstep(0.65, 1.95, v_local_pos.z) * dmg_zones_v.y;
  float x_left = smoothstep(0.50, 0.95, -v_local_pos.x) * dmg_zones_v.z;
  float x_right = smoothstep(0.50, 0.95, v_local_pos.x) * dmg_zones_v.w;
  float local_dmg = clamp(max(max(z_front, z_rear), max(x_left, x_right)), 0.0, 1.0);
  if (has_voxel_dmg_frag && !inst_dd && (flags & kFlagDamageMap) != 0u && v_tex_damage > 0.004) {
    float tex_t = clamp(v_tex_damage, 0.0, 1.0);
    vec4 dm = texture(damage_map, v_uv0);
    float clean_w = clamp(((1.0 - tex_t) - (dm.a - 0.6)) / 0.6, 0.0, 1.0);
    s.base = mix(dm.rgb, s.base, clean_w);
    float spec_mult = clamp(1.0 - tex_t * 0.7 * dm.a, 0.0, 1.0);
    float env_mult = clamp(1.0 - tex_t * 0.2, 0.0, 1.0) * clamp(1.0 - tex_t * 3.0 * dm.a, 0.0, 1.0);
    s.gloss *= mix(0.18, 1.0, spec_mult);
    s.coat_mask *= env_mult;
    s.paint_metallic *= clean_w;
  } else if (local_dmg > 0.02 && dmg_scratch_v > 0.01) {
    float dmg_amt = clamp(local_dmg * dmg_scratch_v, 0.0, 1.0);
    float streak = (kMobileFast || kIsPlayerDrive || inst_dd) ? 0.55 : smoothstep(0.48, 0.84, fbm(vec2(v_local_pos.z * 7.5 + v_local_pos.x * 3.0, v_local_pos.y * 22.0)));
    float scratch_mask = 0.0;
    vec3 dmg_col = vec3(0.14, 0.145, 0.155);
    if ((flags & kFlagDamageMap) != 0u) {
      vec4 dm = texture(damage_map, v_uv0);
      float alpha_delta = clamp(dm.a - t0.a, 0.0, 1.0);
      float opaque_delta = smoothstep(0.08, 0.35, length(dm.rgb - t0.rgb)) * step(0.95, min(t0.a, dm.a));
      float tex_dmg = max(alpha_delta, opaque_delta);
      scratch_mask = clamp(tex_dmg * smoothstep(0.02, 0.55, dmg_amt) * (0.45 + 0.55 * dmg_amt), 0.0, 0.92);
      vec3 dm_safe = min(dm.rgb, vec3(0.36));
      vec3 bare_metal = mix(vec3(0.10, 0.105, 0.115), vec3(0.28, 0.30, 0.33), smoothstep(0.45, 0.85, tex_dmg));
      dmg_col = mix(dm_safe, bare_metal, smoothstep(0.50, 0.90, tex_dmg) * 0.55);
    } else {
      vec3 dp = texture(shared_dirt_pattern, v_uv0 * 4.0).rgb;
      scratch_mask = clamp(streak * dmg_amt * 0.65, 0.0, 0.65);
      dmg_col = mix(vec3(0.12, 0.125, 0.135), min(dp, vec3(0.28)), 0.35);
    }
    s.base = mix(s.base, dmg_col, scratch_mask);
    s.gloss = mix(s.gloss, 0.14, scratch_mask * 0.85);
    s.metal = mix(s.metal, 0.45, smoothstep(0.50, 0.88, scratch_mask));
    s.coat_mask *= (1.0 - scratch_mask * 0.92);
  }
  if (body_dirt_v > 0.01) {
    float low_mask = 1.0 - smoothstep(0.02, 0.76, v_local_pos.y);
    highp vec2 dirt_uv = v_local_pos.xz * 0.75 + vec2(v_local_pos.y * 0.9, v_local_pos.y * 0.6);
    vec4 dpat = texture(shared_dirt_pattern, dirt_uv * 2.5);
    bool has_car_dirt = !inst_dd && ((uint(max(frame.rim_tint_dirt.w, 0.0) + 0.5) & 1u) != 0u);
    float m = 0.5;
    float dirt = 0.0;
    if (has_car_dirt && (flags & kFlagNoSlot0) == 0u && klass != kRim && klass != kCarbon) {
      vec4 dmsk = texture(shared_dirt_mask, v_uv0);
      m = clamp(max(dmsk.r, max(dmsk.g, dmsk.a)), 0.05, 1.0);
      dirt = clamp(body_dirt_v * mix(0.45, 1.05, low_mask) * m, 0.0, 0.90);
    } else {
      vec4 dmsk = texture(shared_dirt_mask, dirt_uv * 1.2);
      m = clamp(max(dmsk.r, dmsk.a), 0.15, 1.0);
      dirt = clamp(body_dirt_v * (low_mask * 0.85 + 0.20) * m, 0.0, 0.88);
    }
    vec3 mud_col = mix(vec3(0.18, 0.12, 0.075), dpat.rgb * 0.45, 0.65);
    s.base = mix(s.base, mud_col, dirt);
    s.gloss = mix(s.gloss, 0.08, dirt * 0.92);
    s.metal = mix(s.metal, 0.0, dirt * 0.95);
    s.coat_mask *= (1.0 - dirt * 0.95);
  }
}

vec3 eval_car_clearcoat_shading(inout CarSurface s, uint klass, uint flags, uint submat, vec3 n_smooth, vec3 view,
                                vec3 key, vec3 h, vec3 up, vec3 T_frame, vec3 B_frame, highp float eye_dist,
                                highp float geom_spec_var, float ndl, float nh, float lit, float occ_refl,
                                vec3 diffuse_light, vec3 direct_col, vec3 dyn_spec_coat, bool kIsInstPass) {
  vec3 n_coat = s.coat_uses_smooth_normal ? n_smooth : s.n;
  // FH2 XB1 basewaterbeading: exact verified upward mask sat(N_geom.y + 0.934) * 2.45098
  // + time/speed-animated raindrop normal streaks sin(drop*100 + anim_t*6.630434) scaled by Car.BeadingIntensity.
  if (kCarNextGen && (uint(frame.nextgen_flags.x + 0.5) & 4u) != 0u && frame.nextgen_weather2.y > 0.01 && !kMobileFast) {
    float ny_up = dot(n_coat, up);
    float bead_slope = clamp(clamp(ny_up + 0.934, 0.0, 1.0) * 2.45098, 0.0, 1.0);
    float bead_amt = bead_slope * frame.nextgen_weather2.y * s.coat_mask;
    if (bead_amt > 0.02) {
      vec3 an_b = abs(n_coat);
      highp vec2 buv = (an_b.y >= an_b.x && an_b.y >= an_b.z) ? v_local_pos.xz
                     : (an_b.x >= an_b.z)                     ? v_local_pos.zy
                                                              : v_local_pos.xy;
      highp float spd = clamp(frame.cockpit_mfd.x, 0.0, 1.0);
      highp float anim_t = frame.env_basis_x.w * (1.0 + 2.5 * spd);
      highp vec2 flow = vec2(0.0, anim_t * (0.35 + 1.45 * spd));
      highp vec2 bp = buv * 48.0 - flow;
      highp vec2 ip = floor(bp);
      highp vec2 fp = fract(bp);
      highp float h1 = fract(sin(dot(ip, vec2(127.1, 311.7))) * 43758.5453);
      highp float h2 = fract(sin(dot(ip, vec2(269.5, 183.3))) * 43758.5453);
      highp vec2 jitter = (vec2(h1, h2) - vec2(0.5)) * 0.42;
      highp vec2 cell = fp - vec2(0.5) - jitter;
      highp float r_max = mix(0.11, 0.22, h2);
      highp float rad = length(vec2(cell.x, cell.y * mix(1.0, 0.58, spd)));
      float drop = (1.0 - smoothstep(r_max * 0.20, r_max, rad)) * step(0.38, h1);
      float streak_pulse = 0.65 + 0.35 * sin(drop * 100.0 + anim_t * 6.630434 + h2 * 6.283185);
      vec2 grad = vec2(cell / max(r_max, 0.05)) * (drop * streak_pulse * bead_amt * 0.30);
      n_coat = normalize(n_coat + T_frame * grad.x + B_frame * grad.y);
    }
  }
  vec3 r_coat = reflect(-view, n_coat);
  float nv_c = clamp(dot(n_coat, view), 0.0, 1.0);
  float nl_c = clamp(dot(n_coat, key), 0.0, 1.0);
  float nh_c = clamp(dot(n_coat, h), 0.0, 1.0);

  bool is_inst = kIsInstPass || ((flags & kFlagInstanced) != 0u);
  float p_fidx = 1.55;
  float p_fscl = 0.90;
  float p_cube = 1.00;
  if (klass == kCarbon) {
    // Retail Shared.zip/ShaderSettings/Normal.xml <carbon_fiber>: FresnelIndex=1.95, FresnelScalar=0.15;
    // AUD_R8Plus_13 <cockpit_carbon_fiber> (submat 25): FresnelScalar=0.20.
    p_fidx = 1.95;
    p_fscl = (submat == 25u) ? 0.20 : 0.15;
    p_cube = 1.00;
  } else if (!is_inst) {
    p_fidx = clamp(frame.paint_shader_a.x, 1.0, 5.0);
    p_fscl = clamp(frame.paint_shader_a.y, 0.0, 1.5);
    p_cube = clamp(frame.paint_shader_a.z, 0.0, 2.0);
  }
  s.is_factory_matte = (klass != kCarbon) && (p_fidx <= 1.25 && p_fscl <= 0.30);
  float f0_ratio = (p_fidx - 1.0) / (p_fidx + 1.0);
  float F0_coat = clamp(f0_ratio * f0_ratio, s.is_factory_matte ? 0.004 : 0.038, 0.35);
  float omv_c = 1.0 - nv_c;
  float omv_c2 = omv_c * omv_c;
  float oml_c = 1.0 - nl_c;
  float oml_c2 = oml_c * oml_c;
  float coat_fres_v = (!kMobileFast && !s.is_factory_matte && (kDriveMode || frame.drive.w > 0.5))
                          ? pow(max(omv_c, 0.0), 4.5)
                          : (omv_c2 * omv_c2 * omv_c);
  // Separate unmasked clearcoat Fresnel F_coat_v_raw from s.coat_mask so Lobe 2 transmission
  // T = 1.0 - s.coat_mask * F_coat_v_raw is strictly energy-conserving (fixes coat_mask^2 attenuation error).
  float coat_gloss_aa = s.is_factory_matte ? 0.35 : ((klass == kCarbon && submat == 25u) ? 0.65 : 0.94);
  if (kCarNextGen && frame.nextgen_flags.y >= 0.5 && !(kCarFm3Fm4 && frame.fog_params.w < -0.5)) {
    coat_gloss_aa = xb1_grad_spec_aa(coat_gloss_aa, n_coat, max(frame.nextgen_ibl_params.w, 0.05));
  }
  float F_coat_v_raw = (klass == kCarbon)
                           ? clamp((F0_coat + (1.0 - F0_coat) * coat_fres_v) * p_fscl, 0.0, 0.90)
                           : ((kCarNextGen && frame.nextgen_flags.y >= 0.5 && !s.is_factory_matte &&
                               !(kCarFm3Fm4 && frame.fog_params.w < -0.5))
                                  ? clamp(xb1_lagarde_fresnel(F0_coat, coat_gloss_aa, nv_c) *
                                              mix(1.0, p_fscl, clamp(coat_fres_v, 0.0, 1.0)),
                                          F0_coat, 0.90)
                                  : clamp(F0_coat + (1.0 - F0_coat) * p_fscl * coat_fres_v, F0_coat, 0.90));
  float F_coat_l_raw = (klass == kCarbon)
                           ? clamp((F0_coat + (1.0 - F0_coat) * (oml_c2 * oml_c2 * oml_c)) * p_fscl, 0.0, 0.90)
                           : clamp(F0_coat + (1.0 - F0_coat) * p_fscl * (oml_c2 * oml_c2 * oml_c), F0_coat, 0.90);
  float F_coat_v = F_coat_v_raw * s.coat_mask;
  float F_coat_l = F_coat_l_raw * s.coat_mask;
  float up_coat = smoothstep(0.0, 0.60, dot(n_coat, up));
  float mat_cc_scale = (klass == kPaint && !s.is_factory_matte) ? clamp(frame.mat_car_scales.x, 0.4, 1.8) : 1.0;
  // Retail shaders_v16::carbon_fiber/p0 ([311] PS case 5): r1.w = v_prt_sh.x * FresnelScalar * reflectionScaler
  // so shaded cabin-facing carbon (e.g. R8 mirrorL housing) tracks PRT occlusion instead of 0.35 floor + 1.15 sky lift.
  float coat_env_scale =
      (klass == kCarbon)
          ? (0.65 * clamp(v_prt_sh.x, 0.02, 1.0))
          : (((kDriveMode || frame.drive.w > 0.5) ? mix(0.75, 1.15, up_coat) : 0.72) *
             (s.is_factory_matte ? mix(0.18, 0.65, clamp(p_fscl / 0.30, 0.0, 1.0)) : 1.0) * mat_cc_scale);
  float coat_env_lod = clamp((s.is_factory_matte ? 3.8 : ((klass == kCarbon && submat == 25u) ? 2.2 : 0.20)) +
                                 float(geom_spec_var) * 10.0, 0.0, 5.5);
  vec3 coat_refl;
  if (kMobileFast && is_inst && eye_dist > 45.0) {
    coat_refl = mix(frame.ground_color.rgb, frame.sky_color.rgb, 0.35 + 0.65 * up_coat) * occ_refl * coat_env_scale;
  } else {
    vec3 raw_coat_env = env(r_coat, coat_env_lod);
    if (klass == kCarbon && !(kCarFm3Fm4 && frame.fog_params.w < -0.5)) {
      raw_coat_env = min(raw_coat_env, vec3(1.0));
    }
    coat_refl = raw_coat_env * frame.reflect_tint.rgb * occ_refl * coat_env_scale;
  }
  if (kCarNextGen && frame.nextgen_flags.y >= 0.5 && !(kCarFm3Fm4 && frame.fog_params.w < -0.5)) {
    coat_refl = xb1_clamp_shadowed_ibl(coat_refl, lit, max(frame.nextgen_ibl_params.x, 0.05));
  }
  if (kCarFm3Fm4 && frame.fog_params.w < -0.5 && klass == kPaint && !s.is_factory_matte) {
    // Retail FM3 shaders_v11::body/p0 ([47] PS cases 10..20, 32..34) + Normal.xml/Metallic.xml + TrackSettings.xml:
    // Fresnel = clamp(max(0.15, pow(1 - N.V, 1.5)), 0.15, 1.0) * (1 - lum * 0.20) with Rec.709 c255=(0.2125,0.7154,0.0721),
    // SHEnvMap hemisphere = mix(SHEnvMapBottom=0.15, SHEnvMapTop=1.00, 0.5 + 0.5 * dot(N, up)) * PRT occlusion,
    // env scale = CubeScale(1.50) * SHEnvMap * lerp(1.0, trackLightmap, DynamicEnvLightmapDampner=0.30 | Static=0.50),
    // PaintScale = 0.60 (metallic) / 0.80 (normal), dual-lobe R*L specular (1.40/75.0 + metallic 4.00/4.00).
    float v11_lum = dot(s.base, vec3(0.2125, 0.7154, 0.0721));
    float v11_fres = clamp(max(0.15, pow(max(1.0 - nv_c, 0.0), 1.5)), 0.15, 1.0) *
                     clamp(1.0 - v11_lum * 0.20, 0.0, 1.0) * s.coat_mask;
    float v11_sh_env = mix(0.15, 1.0, clamp(0.5 + 0.5 * dot(n_coat, up), 0.0, 1.0)) * mix(0.35, 1.0, v_prt_sh.x);
    float v11_lm_damp = (frame.shadow_far_bias.z > 0.5) ? 0.30 : 0.50;
    // Retail shaders_v11.fxobj PS[47] scales envCube * CubeScale(1.50) by c255.y * sqrt(3) = 0.2125 * 1.73205 = 0.36806.
    float v11_env_scale = (1.50 * 0.3680607) * v11_sh_env * mix(1.0 - v11_lm_damp, 1.0, lit);
    float v11_lod = clamp(0.18 + float(geom_spec_var) * 10.0, 0.0, 5.5);
    vec3 v11_refl = (kMobileFast && is_inst && eye_dist > 75.0)
                        ? (mix(frame.ground_color.rgb, frame.sky_color.rgb, 0.35 + 0.65 * up_coat) * v11_env_scale)
                        : (env(r_coat, v11_lod) * frame.reflect_tint.rgb * v11_env_scale);
    if (kCarNextGen && frame.nextgen_flags.y >= 0.5) {
      vec3 v11_refl_lin = pow(max(v11_refl, vec3(0.0)), vec3(2.2));
      v11_refl_lin = xb1_clamp_shadowed_ibl(v11_refl_lin, lit, max(frame.nextgen_ibl_params.x, 0.05));
      v11_refl = pow(max(v11_refl_lin, vec3(0.0)), vec3(1.0 / 2.2));
    }
    // PaintScale (0.60 metallic / 0.80 normal) already folded into paint half of s.base in eval_car_paint_material.
    vec3 v11_base = s.base * diffuse_light;
    highp float v11_rdotl = clamp(dot(r_coat, key), 0.0, 1.0);
    highp float v11_p1 = (kCarNextGen && frame.nextgen_flags.y >= 0.5)
                             ? xb1_grad_spec_aa_pow(75.0, n_coat, max(frame.nextgen_ibl_params.w, 0.05))
                             : spec_aa_power(75.0, geom_spec_var);
    float v11_sp1 = float(safe_spec_pow(v11_rdotl, v11_p1)) * 1.40;
    float v11_sp2 = (s.paint_metallic > 0.01) ? (float(safe_spec_pow(v11_rdotl, 4.0)) * 4.00 * 0.35) : 0.0;
    vec3 v11_spec = (direct_col * v11_sp1 + s.base * direct_col * v11_sp2) * nl_c * lit * s.coat_mask +
                    dyn_spec_coat * s.coat_mask;
    vec3 v11_out = v11_base + v11_fres * v11_refl + v11_spec + s.emissive;
    if (kCarNextGen && frame.nextgen_flags.y >= 1.5 && s.paint_metallic > 0.01 && !kEnvProbe && !kMobileFast) {
      vec3 an_f = abs(s.n);
      highp vec2 fuv = (an_f.y >= an_f.x && an_f.y >= an_f.z) ? v_local_pos.xz
                     : (an_f.x >= an_f.z)                     ? v_local_pos.zy
                                                              : v_local_pos.xy;
      highp vec2 fip = floor(fuv * 140.0);
      float fh1 = fract(sin(dot(fip, vec2(127.1, 311.7))) * 43758.5453);
      float fh2 = fract(sin(dot(fip, vec2(269.5, 183.3))) * 43758.5453);
      vec2 fgrad = (vec2(fh1, fh2) - vec2(0.5)) * 0.56;
      vec3 n_flake = normalize(s.n + T_frame * fgrad.x + B_frame * fgrad.y);
      vec3 r_flake = reflect(-view, n_flake);
      float nv_f = clamp(dot(n_flake, view), 0.0, 1.0);
      float flake_g_aa = xb1_grad_spec_aa(0.62, n_flake, max(frame.nextgen_ibl_params.w, 0.05));
      float flake_mip = xb1_pbr_gloss_to_cube_mip(flake_g_aa);
      vec3 flake_env_lin = pow(max(env(r_flake, flake_mip) * frame.reflect_tint.rgb * v11_env_scale, vec3(0.0)), vec3(2.2));
      flake_env_lin = xb1_clamp_shadowed_ibl(flake_env_lin, lit, max(frame.nextgen_ibl_params.x, 0.05));
      float f_flake = xb1_lagarde_fresnel(0.18, flake_g_aa, nv_f);
      float flake_amt = clamp(max(s.flake_boost, 0.45) * clamp(frame.mat_car_scales.y, 0.0, 2.5), 0.0, 1.5);
      vec3 base_lin = pow(max(s.base, vec3(0.0)), vec3(2.2));
      vec3 flake_add_lin = mix(base_lin, vec3(0.95), 0.35) * flake_env_lin * (f_flake * flake_amt * 0.24) *
                           s.paint_metallic * xb1_clearcoat_transmission(s.coat_mask, v11_fres);
      v11_out = pow(max(pow(max(v11_out, vec3(0.0)), vec3(2.2)) + flake_add_lin, vec3(0.0)), vec3(1.0 / 2.2));
    }
    return v11_out;
  }

  float coat_rough = s.is_factory_matte ? 0.32 : ((klass == kCarbon && submat == 25u) ? 0.16 : 0.065);
  highp float coat_rough_aa = sqrt(clamp(coat_rough * coat_rough + geom_spec_var, 1e-4, 0.92));
  float coat_spec_scale = clamp(p_fscl * mat_cc_scale, 0.0, 1.5);
  float coat_ggx = float(ggx_d(nh_c, coat_rough_aa)) * 0.022 * coat_spec_scale;
  float xml_spec1 = 0.0;
  if (!is_inst && klass != kCarbon && frame.paint_shader_a.w > 0.001) {
    highp float p1_raw = clamp(frame.paint_shader_d.z, 8.0, 256.0);
    highp float p1_aa = (kCarNextGen && frame.nextgen_flags.y >= 0.5)
                            ? xb1_grad_spec_aa_pow(p1_raw, n_coat, max(frame.nextgen_ibl_params.w, 0.05))
                            : spec_aa_power(p1_raw, geom_spec_var);
    highp float p1_e = clamp((p1_aa + 2.0) / (p1_raw + 2.0), 0.30, 1.0);
    xml_spec1 = float(safe_spec_pow(nh_c, p1_aa) * p1_e) * frame.paint_shader_a.w * 0.35;
  }
  vec3 coat_spec = (direct_col * (coat_ggx + xml_spec1) * nl_c * lit + dyn_spec_coat * coat_spec_scale) * s.coat_mask;

  float base_atten_direct = (1.0 - F_coat_v) * (1.0 - F_coat_l);
  float base_atten_ibl = (kCarNextGen && frame.nextgen_flags.y >= 1.5)
                             ? xb1_clearcoat_transmission(s.coat_mask, F_coat_v_raw)
                             : (1.0 - F_coat_v);
  float paint_drive_atten = (kDriveMode || frame.drive.w > 0.5) ? mix(0.89, 0.95, clamp(frame.sky_color.w, 0.0, 1.0)) : 1.0;
  vec3 basecoat = s.base * s.paint_scale * paint_drive_atten * diffuse_light * base_atten_ibl;
  if (s.paint_metallic > 0.01) {
    vec3 met_cube = (kMobileFast && !s.coat_uses_smooth_normal)
                        ? (coat_refl * (p_cube / max(coat_env_scale, 0.05)))
                        : (env(s.r, 3.4) * frame.reflect_tint.rgb * occ_refl * p_cube);
    if (kCarNextGen && frame.nextgen_flags.y >= 0.5) {
      met_cube = xb1_clamp_shadowed_ibl(met_cube, lit, max(frame.nextgen_ibl_params.x, 0.05));
    }
    vec4 ps_b = is_inst ? vec4(3.0, 12.0, 2.0, 4.0) : frame.paint_shader_b;
    float s2_gain = clamp(ps_b.x / 7.0, 0.25, 2.2);
    float s2_alpha = clamp(sqrt(2.0 / max(ps_b.y + 2.0, 3.0)) * 0.52, 0.14, 0.45);
    float s2_alpha_aa = sqrt(clamp(s2_alpha * s2_alpha + float(geom_spec_var) * 0.65, 1e-4, 0.95));
    float lobe_mid = float(ggx_d(nh, s2_alpha_aa)) * (kMobileFast ? 0.172 : 0.15) * s2_gain;
    float lobe_broad = 0.0;
    if (!kMobileFast) {
      float s3_gain = clamp(ps_b.z / 6.0, 0.25, 2.2);
      float s3_alpha = clamp(sqrt(2.0 / max(ps_b.w + 2.0, 3.0)) * 0.82, 0.28, 0.72);
      float s3_alpha_aa = sqrt(clamp(s3_alpha * s3_alpha + float(geom_spec_var) * 0.50, 1e-4, 0.95));
      lobe_broad = float(ggx_d(nh, s3_alpha_aa)) * 0.24 * s3_gain;
    }
    vec3 flake_tint = mix(s.base, vec3(0.95), 0.35);
    float met_sun_gate = smoothstep(0.20, 0.80, (direct_col * ndl).r);
    basecoat += s.base * met_cube * (0.25 * paint_drive_atten) * s.paint_metallic * base_atten_ibl;
    basecoat +=
        s.base * direct_col * ((lobe_mid + lobe_broad) * met_sun_gate) * ndl * lit * s.paint_metallic * base_atten_direct;
    if (kEnableCarDetail && !kEnvProbe && !kMobileFast && !is_inst && s.flake_boost > 0.01) {
      float glint = eval_multiscale_flake(v_local_pos, s.n, h, T_frame, B_frame, 220.0, frame.phase_b_params.x);
      basecoat += flake_tint * direct_col * glint * (s.flake_boost * clamp(frame.mat_car_scales.y, 0.0, 2.5)) * ndl *
                  lit * s.paint_metallic * base_atten_direct;
    }
    // FH2 XB1 Lobe 2 metallic micro-flake IBL: tangent-space (T,B,N) flake normal perturbation sampled at
    // FlakeGloss exact log2 mip with PaintFlakeF0, FlakeAmount & energy-conserving base_atten_ibl.
    if (kCarNextGen && frame.nextgen_flags.y >= 1.5 && !kEnvProbe && !kMobileFast) {
      vec3 an_f = abs(s.n);
      highp vec2 fuv = (an_f.y >= an_f.x && an_f.y >= an_f.z) ? v_local_pos.xz
                     : (an_f.x >= an_f.z)                     ? v_local_pos.zy
                                                              : v_local_pos.xy;
      highp vec2 fip = floor(fuv * 140.0);
      float fh1 = fract(sin(dot(fip, vec2(127.1, 311.7))) * 43758.5453);
      float fh2 = fract(sin(dot(fip, vec2(269.5, 183.3))) * 43758.5453);
      vec2 fgrad = (vec2(fh1, fh2) - vec2(0.5)) * 0.56;
      vec3 n_flake = normalize(s.n + T_frame * fgrad.x + B_frame * fgrad.y);
      vec3 r_flake = reflect(-view, n_flake);
      float nv_f = clamp(dot(n_flake, view), 0.0, 1.0);
      float flake_g_aa = xb1_grad_spec_aa(0.62, n_flake, max(frame.nextgen_ibl_params.w, 0.05));
      float flake_mip = xb1_pbr_gloss_to_cube_mip(flake_g_aa);
      vec3 flake_env = env(r_flake, flake_mip) * frame.reflect_tint.rgb * occ_refl * p_cube;
      flake_env = xb1_clamp_shadowed_ibl(flake_env, lit, max(frame.nextgen_ibl_params.x, 0.05));
      float f_flake = xb1_lagarde_fresnel(0.18, flake_g_aa, nv_f);
      float flake_amt = clamp(max(s.flake_boost, 0.45) * clamp(frame.mat_car_scales.y, 0.0, 2.5), 0.0, 1.5);
      basecoat += flake_tint * flake_env * (f_flake * flake_amt * 0.28 * paint_drive_atten) * s.paint_metallic *
                  base_atten_ibl;
    }
  }
  return basecoat + F_coat_v * coat_refl + coat_spec + s.emissive;
}
