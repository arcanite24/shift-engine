// Retail shaders_v16 tyre, wheel rim, chrome, carbon, underbody/trim, and brake rotor family.

void eval_car_tyre_material(inout CarSurface s, uint flags, vec4 t1, bool kIsInstPass, bool kIsPlayerDrive) {
  if (frame.track_shadow_color.w > 0.5) {
    float t_ao = (flags & kFlagSlot1) != 0u ? clamp(dot(t1.rgb, vec3(0.3333)), 0.0, 1.0) : 0.75;
    s.base = vec3(0.036, 0.038, 0.042) * mix(0.65, 1.20, t_ao);
  } else {
    s.base = (flags & kFlagSlot1) != 0u ? t1.rgb : vec3(0.035);
  }
  float tyre_dirt_amt = 0.0;
  if (!kIsInstPass && (flags & kFlagInstanced) == 0u) {
    tyre_dirt_amt = frame.damage_dirt.y;
  } else if (kIsInstPass || (flags & kFlagInstanced) != 0u) {
    uint td_bits = uint(round(max(car_instances[v_instance].pad.w, 0.0)));
    tyre_dirt_amt = float((td_bits >> 8u) & 255u) * (1.0 / 255.0);
  }
  if (tyre_dirt_amt > 0.01) {
    float mud_n = (kIsPlayerDrive || kIsInstPass)
                      ? (0.5 + 0.5 * sin(v_local_pos.y * 34.0 + v_local_pos.z * 29.0) * cos(v_local_pos.x * 23.0))
                      : fbm(v_local_pos.yz * 18.0 + vec2(v_local_pos.x * 14.0, -v_local_pos.x * 11.0));
    float mud = clamp(tyre_dirt_amt * (0.55 + 0.65 * mud_n), 0.0, 0.88);
    s.base = mix(s.base, vec3(0.16, 0.11, 0.065), mud);
  }
  s.reflectivity = 0.035;
  s.gloss = 0.18;
}

void eval_car_rim_material(inout CarSurface s, uint flags, uint submat, vec4 draw_tint, vec4 t0, vec4 t1,
                           bool kAllowOpaqueMats, bool kIsGlassBlend, bool kIsInstPass) {
  vec3 rim_default = (submat == 1u) ? vec3(0.76, 0.78, 0.82)
                   : (submat == 2u) ? vec3(0.055, 0.06, 0.065)
                   : (submat == 3u || submat == 13u) ? vec3(0.36, 0.37, 0.39)
                   : (submat == 14u) ? vec3(0.14, 0.145, 0.155)
                   : (submat == 4u) ? vec3(0.46, 0.48, 0.52)
                                    : vec3(0.56, 0.58, 0.62);
  vec3 rim_xml_tint = (!kIsInstPass && frame.rim_shader.w > 0.5 && (flags & kFlagInstanced) == 0u) ? frame.rim_tint_dirt.rgb : vec3(1.0);
  bool is_brake_or_hub = (submat == 3u || submat == 4u || submat == 13u || submat == 14u);
  bool is_rim_painted = !is_brake_or_hub && (submat != 2u) && ((flags & kFlagRimPaint) != 0u);
  vec3 rim_paint = is_rim_painted ? (draw_tint.rgb * rim_xml_tint) : rim_default;
  float wblur = clamp(draw.params.w, 0.0, 1.0);
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  if ((flags & kFlagBlurRim) != 0u) {
    float blur_vis = smoothstep(0.05, 0.55, wblur) * clamp(draw_tint.a, 0.0, 1.0);
    if (blur_vis <= 0.004) discard;
    vec4 btex = (flags & kFlagSlot1) != 0u ? t1 : t0;
    if (is_rim_painted) {
      float bluma = clamp(dot(btex.rgb, vec3(0.2126, 0.7152, 0.0722)) * 1.45 + 0.12, 0.20, 1.15);
      s.base = mix(rim_paint * bluma, btex.rgb * rim_xml_tint, 0.15);
    } else {
      s.base = btex.rgb * rim_xml_tint;
    }
    s.alpha = clamp(btex.a * blur_vis, 0.0, 1.0);
    if (s.alpha <= 0.01) discard;
  } else
#endif
  if (kAllowOpaqueMats || kIsGlassBlend) {
    if ((flags & kFlagNoSlot0) == 0u) {
      if (is_brake_or_hub) {
        s.base = mix(rim_default, t0.rgb, t0.a);
      } else if (is_rim_painted) {
        float luma_ao = clamp(dot(t0.rgb, vec3(0.2126, 0.7152, 0.0722)) * 1.45 + 0.12, 0.20, 1.15);
        s.base = mix(rim_paint * luma_ao, t0.rgb, t0.a);
      } else {
        s.base = t0.rgb * rim_xml_tint;
      }
    } else {
      s.base = rim_paint;
    }
    if (kIsGlassBlend && (flags & kFlagHasBlurMesh) != 0u && wblur > 0.35) {
      s.alpha = clamp(1.0 - smoothstep(0.35, 0.85, wblur), 0.0, 1.0);
      s.is_fading_spoke = true;
    }
    if (kAllowOpaqueMats && !kMobileFast && !kIsInstPass && (flags & kFlagHasBlurMesh) == 0u && wblur > 0.01 &&
        (flags & kFlagNoSlot0) == 0u) {
      highp vec2 duv = v_uv0 - vec2(0.5);
      vec3 acc = s.base;
      float span = wblur * 0.52;
      for (int k = -3; k <= 3; ++k) {
        if (k == 0) continue;
        float a = float(k) * (span / 3.0);
        float ca = cos(a), sa = sin(a);
        highp vec2 ruv = vec2(0.5) + vec2(ca * duv.x - sa * duv.y, sa * duv.x + ca * duv.y);
        vec4 s0 = texture(slot0, ruv);
        if (is_brake_or_hub) acc += mix(rim_default, s0.rgb, s0.a);
        else if (is_rim_painted) {
          float sluma = clamp(dot(s0.rgb, vec3(0.2126, 0.7152, 0.0722)) * 1.45 + 0.12, 0.20, 1.15);
          acc += mix(rim_paint * sluma, s0.rgb, s0.a);
        } else acc += s0.rgb * rim_xml_tint;
      }
      s.base = mix(s.base, acc / 7.0, wblur * 0.92);
      s.base = mix(s.base, vec3(dot(s.base, vec3(0.3, 0.59, 0.11))) * 1.08, wblur * 0.22);
    }
  }
  if (submat == 1u) { s.metal = 0.94; s.gloss = 0.96; s.reflectivity = 0.72; }
  else if (submat == 2u) { s.metal = 0.20; s.gloss = 0.28; s.reflectivity = 0.04; }
  else if (submat == 3u || submat == 13u) { s.metal = 0.65; s.gloss = 0.52; s.reflectivity = 0.24; }
  else if (submat == 14u) { s.metal = 0.35; s.gloss = 0.24; s.reflectivity = 0.06; }
  else if (submat == 4u) { s.metal = 0.72; s.gloss = 0.70; s.reflectivity = 0.35; }
  else {
    s.gloss = mix(0.80, 0.90, wblur);
    s.metal = 0.66;
    s.reflectivity = (!kIsInstPass && frame.rim_shader.w > 0.5 && (flags & kFlagInstanced) == 0u)
                         ? clamp(0.42 * frame.rim_shader.y * frame.rim_shader.z, 0.08, 0.90)
                         : 0.42;
  }
}

void eval_car_chrome_material(inout CarSurface s, uint flags, uint submat, vec4 draw_tint, vec4 t0, vec4 t1,
                              bool kAllowOpaqueMats, bool kIsGlassBlend, bool kIsInstPass) {
  float wblur = clamp(draw.params.w, 0.0, 1.0);
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  if ((flags & kFlagCutout) != 0u && (flags & kFlagNoSlot0) == 0u) {
    if (t0.a < 0.35) discard;
    s.alpha = t0.a;
  }
  if ((flags & kFlagBlurRim) != 0u) {
    float blur_vis = smoothstep(0.05, 0.55, wblur) * clamp(draw_tint.a, 0.0, 1.0);
    if (blur_vis <= 0.004) discard;
    vec4 btex = (flags & kFlagSlot1) != 0u ? t1 : t0;
    s.base = mix(vec3(0.76, 0.78, 0.82), btex.rgb, 0.75);
    s.alpha = clamp(btex.a * blur_vis, 0.0, 1.0);
    if (s.alpha <= 0.01) discard;
  } else
#endif
  if (kAllowOpaqueMats || kIsGlassBlend) {
    if (kIsGlassBlend && (flags & kFlagHasBlurMesh) != 0u && wblur > 0.35) {
      s.alpha = clamp(1.0 - smoothstep(0.35, 0.85, wblur), 0.0, 1.0);
      s.is_fading_spoke = true;
    }
    if (kAllowOpaqueMats && !kMobileFast && !kIsInstPass && (flags & kFlagHasBlurMesh) == 0u && wblur > 0.01 &&
        (flags & kFlagNoSlot0) == 0u) {
      vec2 duv = v_uv0 - vec2(0.5);
      vec3 acc = t0.rgb;
      float span = wblur * 0.52;
      for (int k = -3; k <= 3; ++k) {
        if (k == 0) continue;
        float a = float(k) * (span / 3.0);
        float ca = cos(a), sa = sin(a);
        vec2 ruv = vec2(0.5) + vec2(ca * duv.x - sa * duv.y, sa * duv.x + ca * duv.y);
        acc += texture(slot0, ruv).rgb;
      }
      s.base = mix(s.base, acc / 7.0, wblur * 0.88);
    }
  }
  if (submat == 24u) {
    // Retail shaders_v16::cockpit_chrome/p0: sh_amb * ChromeAmbientScale(0.02) + env^2 * CubeScale(0.30).
    // Keep metal = 0.0 and reflectivity = 1.0 so showroom_frag does not crush reflection by s.base (0.02).
    s.base = vec3(0.02);
    s.gloss = 0.80;
    s.metal = 0.0;
    s.reflectivity = 1.0;
  } else {
    s.gloss = 0.96;
    s.metal = 0.92;
    s.reflectivity = 0.80;
  }
}

void eval_car_opaque_material(inout CarSurface s, uint flags, uint submat, vec4 t0, vec4 t1, vec3 n_geom) {
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  if ((flags & kFlagCutout) != 0u && (flags & kFlagGrille) == 0u && (flags & kFlagNoSlot0) == 0u) {
    if (t0.a < 0.35) discard;
    s.alpha = t0.a;
  }
#endif
  if ((flags & kFlagGrille) != 0u) {
    s.gloss = 0.25;
    s.reflectivity = 0.04;
  } else if ((flags & kFlagFlat) != 0u) {
    s.gloss = 0.15;
    s.reflectivity = 0.03;
  } else if (submat == 26u) {
    // Retail shaders_v11::emblem/p0 ([105] PS) + Normal.xml: PaintScale=0.80 dielectric enamel under clearcoat
    // (preserve vivid emblem base artwork such as the blue Ford oval rather than crushing diffuse via high metalness).
    s.base = (flags & kFlagNoSlot0) == 0u ? t0.rgb : vec3(0.75);
    s.metal = 0.0;
    s.gloss = 0.88;
    s.reflectivity = 0.15;
    s.diffuse_scale = 0.80;
  } else if (submat == 27u) {
    s.base = ((flags & kFlagNoSlot0) == 0u ? t0.rgb : vec3(0.40)) * 0.30;
    s.metal = 0.45;
    s.gloss = 0.50;
    s.reflectivity = 0.12;
  } else if (submat == 28u) {
    if ((flags & kFlagNoSlot0) != 0u) s.base = vec3(0.045, 0.047, 0.050);
    else s.base = mix(vec3(0.0), t0.rgb, t0.a) * draw.tint.rgb;
    if (frame.track_shadow_color.w > 0.5 && frame.fog_params.w >= -0.5) s.base *= 0.24;
    s.gloss = 0.18;
    s.reflectivity = 0.03;
  } else if (submat == 29u) {
    vec3 ao_r = (flags & kFlagNoSlot0) == 0u ? mix(vec3(0.45), clamp(t0.rgb, vec3(0.0), vec3(1.0)), 0.55) : vec3(1.0);
    s.base = vec3(0.55, 0.02, 0.02) * ao_r;
    s.gloss = 0.62;
    s.reflectivity = 0.045;
  } else if (submat == 18u) {
    vec3 ao = (flags & kFlagNoSlot0) == 0u ? mix(vec3(0.35), clamp(t0.rgb, vec3(0.0), vec3(1.0)), 0.65) : vec3(1.0);
    vec3 uc = (flags & kFlagSlot1) != 0u ? mix(vec3(0.028, 0.030, 0.033), t1.rgb * 0.35, 0.70)
                                         : vec3(0.028, 0.030, 0.033);
    s.base = uc * ao;
    s.gloss = 0.10;
    s.reflectivity = 0.02;
  } else if ((flags & kFlagNoSlot0) != 0u) {
    s.base = vec3(0.040, 0.042, 0.046);
    s.gloss = 0.15;
    s.reflectivity = 0.025;
  } else if (t0.a < 0.10 && n_geom.y < -0.45) {
    s.base = vec3(0.030, 0.032, 0.035) * mix(vec3(0.40), clamp(t0.rgb, vec3(0.0), vec3(1.0)), 0.60);
    s.gloss = 0.10;
    s.reflectivity = 0.02;
  }
}

vec3 eval_car_rotor_shading(CarSurface s, uint flags, uint submat, vec3 h, vec3 T_frame, highp float geom_spec_var,
                            float ndl, float lit, float occ_refl, vec3 diffuse_light, vec3 direct_col,
                            vec3 dyn_spec_std, bool kIsInstPass) {
  vec3 rad_v = v_hub_radial - s.n * dot(v_hub_radial, s.n);
  float rlen = length(rad_v);
  vec3 R_axis = rlen > 1e-4 ? (rad_v / rlen) : T_frame;
  vec3 T_axis = normalize(cross(s.n, R_axis));
  highp float rotor_at = sqrt(clamp(0.09 * 0.09 + geom_spec_var, 1e-4, 0.95));
  highp float rotor_ab = sqrt(clamp(0.45 * 0.45 + geom_spec_var, 1e-4, 0.95));
  mediump float d_aniso = float(aniso_ggx_d(s.n, h, T_axis, R_axis, rotor_at, rotor_ab));
  mediump vec3 rotor_f0 = mix(vec3(0.04), s.base * 1.15, s.metal);
  mediump float omv_rot = 1.0 - s.nv;
  mediump float omv_rot2 = omv_rot * omv_rot;
  mediump vec3 rotor_f = rotor_f0 + (vec3(1.0) - rotor_f0) * (omv_rot2 * omv_rot2 * omv_rot);
  mediump vec3 aniso_spec = direct_col * rotor_f * (d_aniso * 0.18) * ndl * lit + dyn_spec_std * 0.45;
  mediump vec3 thermal_glow = vec3(0.0);
  {
    float disc_r = length(v_local_pos.yz);
    float rotor_r = (draw.params.w >= 0.08 && draw.params.w <= 0.30) ? draw.params.w : 0.175;
    mediump float pad_ring =
        smoothstep(rotor_r * 0.42, rotor_r * 0.64, disc_r) * (1.0 - smoothstep(rotor_r * 0.94, rotor_r * 1.18, disc_r));
    bool is_rear_rotor = (submat == 13u) || (v_position.z > 0.15);
    float rotor_heat = 0.0;
    if (!kIsInstPass && (flags & kFlagInstanced) == 0u) {
      mediump float front_h = max(frame.dyn_light_meta.y, frame.phase_b_params.y);
      mediump float rear_h = (frame.dyn_light_meta.y > 1e-4 || frame.dyn_light_meta.z > 1e-4)
                                 ? frame.dyn_light_meta.z
                                 : (frame.phase_b_params.y * 0.4286);
      rotor_heat = is_rear_rotor ? rear_h : front_h;
    } else {
      float ai_brk = clamp(car_instances[v_instance].lamp_rgb[1].r * 0.35, 0.0, 0.75);
      rotor_heat = is_rear_rotor ? (ai_brk * 0.45) : ai_brk;
    }
    thermal_glow = blackbody_rotor_rgb(rotor_heat) * pad_ring * clamp(frame.track_road_rotor.w, 0.0, 2.5);
  }
  mediump vec3 reflection = env(s.r, (1.0 - s.gloss) * 6.0) * frame.reflect_tint.rgb * occ_refl;
  return s.base * (1.0 - s.metal) * diffuse_light + rotor_f * reflection * 0.85 + aniso_spec + thermal_glow + s.emissive;
}
