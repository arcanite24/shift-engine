// Retail FH1 world foliage family: kind-7 TREE_BILLBOARD, kind-2 CProceduralVegetation, and mobile coverage.
#ifndef OPAQUE_NO_DISCARD
vec3 eval_world_billboard_nextgen_sss(vec3 bb_albedo, vec3 bb_n, vec3 bb_up, vec3 bb_sun, vec3 bb_sun_col,
                                      float bb_slope_sh) {
  float bb_sh_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
  float bb_sh = (bb_sh_scale > 0.001) ? mix(1.0, sun_shadow(v_position, bb_up, false, true), bb_sh_scale) : 1.0;
  return xb1_foliage_backlit_sss(bb_albedo, bb_n, bb_sun, bb_sun_col, bb_slope_sh * bb_sh,
                                 frame.nextgen_ibl_params.y) *
         draw.up.w;
}

vec4 eval_world_tree_billboard(vec4 early_cutout_t, float early_a2c_alpha) {
    vec3 bb_up = draw.up.xyz;
    vec3 bb_sun = draw.sun.xyz;
    highp vec3 bb_to_eye = frame.eye.xyz - v_position;
    highp float bb_eye_dist = length(bb_to_eye);
    vec3 bb_view = vec3(bb_to_eye / max(bb_eye_dist, 1e-4));
    vec3 bb_n = (dot(v_normal, v_normal) > 1e-8) ? normalize(v_normal) : bb_up;
    vec3 bb_sun_col = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : kSunColour;
    vec3 bb_sky_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb : kSkyColour;
    vec3 bb_gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb : kGroundColour;
    bool bb_is_fm3 = kWorldFm3Fm4 && ((frame.fog_params.w < -0.5) || (frame.fm3_sky_params.w > 1.5));
    if (!bb_is_fm3 && frame.track_light_color.w > 0.5) bb_sun_col *= frame.track_light_color.rgb;
    if (!bb_is_fm3 && frame.track_dark_color.w > 0.001) {
      bb_gnd_col = mix(bb_gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
    }
    // Retail TREE_BILLBOARD tint: exact 2.0 * COLOR0.rgb matching Draw #1411/#1733 VS.
    vec3 bb_albedo = early_cutout_t.rgb * (2.0 * max(v_colour.rgb, vec3(0.0)));
    // Retail Draw #1411/#1733 (kind-7 CProceduralModels billboards) VS+PS:
    //   PS has ZERO ShadowMaskSamp (s13) sampling (never self-shadows against X-card proxies);
    //   VS computes c221 + c251 * (c162.x + (1 - c162.x) * sat(dot(cornerN, sunDir))) * pow(sat(dot(terrN, sunDir)), c162.y)
    //   with retail Colorado c162 = (0.40, 1.00, 0.00, 0.75).
    mediump float bb_ndl = 0.40 + 0.60 * max(dot(bb_n, bb_sun), 0.0);
    vec3 bb_terr_n = (v_tangent.w > 0.5 && dot(v_tangent.xyz, v_tangent.xyz) > 1e-6) ? normalize(v_tangent.xyz) : bb_up;
    mediump float bb_slope_sh = max(dot(bb_terr_n, bb_sun), 0.0);
    mediump vec3 bb_amb = (frame.emissive_switch.y > 0.5)
                              ? frame.ambient_color.rgb
                              : mix(bb_gnd_col, bb_sky_col, 0.5 + 0.5 * dot(bb_n, bb_up));
    mediump vec3 bb_col = bb_albedo * (bb_sun_col * (bb_ndl * bb_slope_sh) + bb_amb) * draw.up.w;
    if (kWorldNextGen && frame.nextgen_flags.z >= 0.5) {
      bb_col += eval_world_billboard_nextgen_sss(bb_albedo, bb_n, bb_up, bb_sun, bb_sun_col, bb_slope_sh);
    }
    bb_col = apply_haze_dir(bb_col, bb_eye_dist, -bb_view, bb_up, bb_sun);
    return vec4(out_rgb(bb_col), early_a2c_alpha);
}

vec4 eval_world_proc_vegetation(uint flags, bool have_early_cutout, vec4 early_cutout_t, float early_a2c_alpha) {
    vec4 pv_t = have_early_cutout ? early_cutout_t : texture(albedo, v_uv0);
    float pv_alpha = have_early_cutout ? early_a2c_alpha : (pv_t.a * clamp(v_fade.x, 0.0, 1.0));
    if (((flags & kFlagAlphaTest) != 0u && pv_alpha < 0.5) || pv_alpha <= 0.004) discard;
    vec3 pv_up = draw.up.xyz;
    vec3 pv_sun = draw.sun.xyz;
    highp vec3 pv_to_eye = frame.eye.xyz - v_position;
    highp float pv_eye_dist = length(pv_to_eye);
    vec3 pv_view = vec3(pv_to_eye / max(pv_eye_dist, 1e-4));
    vec3 pv_n = (dot(v_normal, v_normal) > 1e-8) ? normalize(v_normal) : pv_up;
    vec3 pv_sun_col = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : kSunColour;
    vec3 pv_sky_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb : kSkyColour;
    vec3 pv_gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb : kGroundColour;
    bool pv_is_fm3 = kWorldFm3Fm4 && ((frame.fog_params.w < -0.5) || (frame.fm3_sky_params.w > 1.5));
    if (!pv_is_fm3 && frame.track_light_color.w > 0.5) pv_sun_col *= frame.track_light_color.rgb;
    if (!pv_is_fm3 && frame.track_dark_color.w > 0.001) {
      pv_gnd_col = mix(pv_gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
    }
    vec3 pv_amb = mix(pv_gnd_col, pv_sky_col, 0.5 + 0.5 * dot(pv_n, pv_up));
    vec3 pv_vert = max(dot(pv_n, pv_sun), 0.0) * pv_sun_col + pv_amb;
    float pv_sh_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
    float pv_night = (!kEnvProbe && !kWorldDayOnly) ? headlights.count_night.y : 0.0;
    vec3 pv_lit = pv_vert;
    float pv_shadow_vis = 1.0;
    bool pv_sampled_sh = false;
    if (pv_night <= 0.35 && pv_sh_scale > 0.001 && pv_eye_dist < ((kMobileFast && !kThreeCascades) ? 90.0 : 220.0) &&
        dot(pv_n, pv_sun) > 0.0) {
      float pv_sv = sun_shadow(v_position, pv_n, false, true);
      pv_shadow_vis = mix(1.0, pv_sv, pv_sh_scale);
      pv_sampled_sh = true;
      pv_lit = mix(pv_amb, pv_vert, pv_shadow_vis);
    }
    if (!kEnvProbe && !kWorldDayOnly && pv_night > 0.02 && pv_eye_dist < 75.0) {
      int phl_count = min(int(headlights.count_night.x + 0.5), 4);
      mediump vec3 pv_hl = vec3(0.0);
      for (int i = 0; i < phl_count; ++i) {
        highp vec3 h_o = headlights.beams[i].origin_range.xyz;
        highp float h_r = headlights.beams[i].origin_range.w;
        highp vec3 to_p = v_position - h_o;
        highp float d2 = dot(to_p, to_p);
        if (d2 >= h_r * h_r || d2 < 0.04) continue;
        highp float fwd_dot = dot(to_p, headlights.beams[i].dir_power.xyz);
        float near_fade = clamp(float(fwd_dot - 1.5), 0.0, 1.0);
        if (near_fade <= 0.001) continue;
        highp vec4 c_hl = headlights.beams[i].proj * vec4(v_position, 1.0);
        if (c_hl.w <= 0.05) continue;
        highp vec2 buv = c_hl.xy / c_hl.w * 0.5 + 0.5;
        if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) continue;
        vec3 ck = texture(headlight_cookie, buv).rgb;
        highp float dist_h = sqrt(d2);
        float t_r = clamp(float(dist_h / h_r), 0.0, 1.0);
        float att = 1.0 - t_r * t_r * (3.0 - 2.0 * t_r);
        highp vec3 to_hl_n = (h_o + pv_up * 1.42) - v_position;
        float facing = clamp(dot(pv_n, vec3(normalize(to_hl_n))), 0.0, 1.0);
        vec3 beam_l = min(ck * headlights.beams[i].color.rgb * (att * near_fade * headlights.beams[i].dir_power.w),
                          vec3(4.0));
        pv_hl += beam_l * facing;
      }
      pv_lit += pv_hl * pv_night;
    }
    vec3 pv_col = (pv_t.rgb * max(v_colour.rgb, vec3(0.15))) * pv_lit * draw.up.w;
    if (kWorldNextGen && frame.nextgen_flags.z >= 0.5) {
      float pv_sss_vis = pv_shadow_vis;
      if (!pv_sampled_sh && pv_sh_scale > 0.001) {
        pv_sss_vis = (pv_night <= 0.35) ? mix(1.0, sun_shadow(v_position, pv_up, false, true), pv_sh_scale) : 0.0;
      }
      pv_col += xb1_foliage_backlit_sss(pv_t.rgb * max(v_colour.rgb, vec3(0.15)), pv_n, pv_sun, pv_sun_col, pv_sss_vis,
                                        frame.nextgen_ibl_params.y) *
                draw.up.w;
    }
    pv_col = apply_haze_dir(pv_col, pv_eye_dist, -pv_view, pv_up, pv_sun);
    return vec4(out_rgb(pv_col), pv_alpha);
}

vec4 eval_world_mobile_coverage(uint blend, uint flags, bool have_early_cutout, vec4 early_cutout_t,
                                float early_a2c_alpha) {
    vec3 cov_up = draw.up.xyz;
    vec3 cov_sun = draw.sun.xyz;
    highp vec3 cov_to_eye = frame.eye.xyz - v_position;
    highp float cov_eye_dist = length(cov_to_eye);
    vec3 cov_view = vec3(cov_to_eye / max(cov_eye_dist, 1e-4));
    vec3 cov_n = (dot(v_normal, v_normal) > 1e-8) ? normalize(v_normal) : cov_up;
    if (dot(cov_n, cov_view) < 0.0) cov_n = -cov_n;
    vec4 cov_t = have_early_cutout
                     ? early_cutout_t
                     : (((flags & kFlagTextured) != 0u) ? texture(albedo, v_uv0 * draw.tint.xy)
                                                        : vec4(draw.tint.rgb, 1.0));
    bool cov_is_fm3 = kWorldFm3Fm4 && ((frame.fog_params.w < -0.5) || (frame.fm3_sky_params.w > 1.5));
    if ((flags & kFlagVertexLit) != 0u) {
      if (cov_is_fm3) {
        if ((flags & kFlagLightMap) != 0u) cov_t.rgb *= max(v_colour.rgb, vec3(0.0));
      } else {
        vec3 cvc = max(v_colour.rgb, blend == kCoverage ? vec3(0.24) : vec3(0.0));
        cov_t.rgb *= (blend == kCoverage) ? (cvc * mix(vec3(1.0), sqrt(cvc), 0.45)) : (cvc * cvc);
      }
    }
    float cov_ao = ((flags & kFlagAoMap) != 0u && cov_eye_dist < 55.0)
                       ? (0.05 + 0.95 * texture(ao_map, v_uv2).g)
                       : 1.0;
    vec3 cov_sun_col = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : kSunColour;
    vec3 cov_sky_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb : kSkyColour;
    vec3 cov_gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb : kGroundColour;
    if (!cov_is_fm3 && frame.track_light_color.w > 0.5) cov_sun_col *= frame.track_light_color.rgb;
    if (!cov_is_fm3 && frame.track_dark_color.w > 0.001) {
      cov_gnd_col = mix(cov_gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
    }
    float cov_sh_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
    float cov_ndl = max(dot(cov_n, cov_sun), 0.0);
    float cov_raw_sh = 1.0;
    // !kThreeCascades fades foliage shadow to 1.0 over 75..90m, so skip sun_shadow beyond 90m on all mobile shadow tiers.
    if (cov_sh_scale > 0.001 && cov_ndl > 0.0 && (kThreeCascades || cov_eye_dist < 90.0)) {
      float s_cov = sun_shadow(v_position, cov_n, false, true);
      cov_raw_sh = kThreeCascades ? s_cov : mix(s_cov, 1.0, smoothstep(75.0, 90.0, float(cov_eye_dist)));
    }
    mediump float cov_shade = mix(1.0, cov_raw_sh, cov_sh_scale);
    bool cov_is_prop = ((flags & (kFlagLodNear | kFlagLodFar | kFlagLodOne)) != 0u);
    mediump vec3 cov_hemi = cov_is_prop ? (0.7 * cov_sky_col + 0.3 * cov_gnd_col)
                                        : mix(cov_gnd_col, cov_sky_col, 0.5 + 0.5 * dot(cov_n, cov_up));
    mediump vec3 cov_lit;
    if (cov_is_fm3) {
      mediump vec3 fm3_d = frame.track_dark_color.rgb;
      mediump vec3 fm3_l = (frame.track_light_color.w > 0.5) ? frame.track_light_color.rgb : vec3(1.50);
      mediump vec3 fm3_sc = (frame.track_shadow_color.w > 0.5) ? frame.track_shadow_color.rgb : vec3(0.35);
      if ((flags & kFlagLightMap) != 0u) {
        cov_lit = mix(fm3_d, fm3_l, sample_light_map_clamp(v_uv2).rgb);
      } else if ((flags & kFlagVertexLit) != 0u) {
        cov_lit = mix(fm3_d, fm3_l, clamp(v_colour.rgb, vec3(0.0), vec3(1.0)));
      } else {
        cov_lit = (cov_sun_col * cov_ndl + frame.ambient_color.rgb) * mix(fm3_sc, vec3(1.0), cov_shade);
      }
    } else {
      cov_lit = (cov_sun_col * cov_ndl * cov_shade + cov_hemi) * cov_ao;
    }
    mediump vec3 cov_col = cov_t.rgb * cov_lit * draw.up.w;
    if (kWorldNextGen && frame.nextgen_flags.z >= 0.5 && !cov_is_fm3) {
      float cov_sss_vis = cov_shade;
      if (cov_sh_scale > 0.001 && cov_ndl <= 0.0 && (kThreeCascades || cov_eye_dist < 90.0)) {
        cov_sss_vis = mix(1.0, sun_shadow(v_position, cov_up, false, true), cov_sh_scale);
      }
      cov_col += xb1_foliage_backlit_sss(cov_t.rgb, cov_n, cov_sun, cov_sun_col, cov_sss_vis,
                                         frame.nextgen_ibl_params.y) *
                 cov_ao * draw.up.w;
    }
    if (!kEnvProbe && !kWorldDayOnly && cov_eye_dist < 42.0) {
      int chl_count = min(int(headlights.count_night.x + 0.5), 2);
      mediump float chl_night = headlights.count_night.y;
      if (chl_count > 0 && chl_night > 0.02) {
        mediump vec3 chl_sum = vec3(0.0);
        for (int i = 0; i < chl_count; ++i) {
          highp vec3 origin = headlights.beams[i].origin_range.xyz;
          highp float range = headlights.beams[i].origin_range.w;
          highp vec3 to_p = v_position - origin;
          highp float d2 = dot(to_p, to_p);
          if (d2 >= range * range || d2 < 0.04) continue;
          if (dot(to_p, headlights.beams[i].dir_power.xyz) <= 0.15) continue;
          float y_cut = smoothstep(3.2, 0.85, float(to_p.y));
          if (y_cut <= 0.002) continue;
          highp vec4 c = headlights.beams[i].proj * vec4(v_position, 1.0);
          if (c.w <= 0.05) continue;
          highp vec2 buv = c.xy / c.w * 0.5 + 0.5;
          if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) continue;
          vec4 ck = texture(headlight_cookie, buv);
          float pat = max(max(ck.r, ck.g), ck.b) * max(ck.a, 0.25);
          highp float dist = sqrt(d2);
          float att_u = clamp(float(1.0 - dist / range), 0.0, 1.0);
          float att = att_u * sqrt(att_u);
          float edge = smoothstep(0.0, 0.22, float(buv.x)) * (1.0 - smoothstep(0.78, 1.0, float(buv.x))) *
                       smoothstep(0.0, 0.16, float(buv.y)) * (1.0 - smoothstep(0.84, 1.0, float(buv.y)));
          float nl_hl = dot(cov_n, vec3(-to_p / dist));
          float facing = smoothstep(-0.05, 0.04, nl_hl) * mix(0.28, 1.0, clamp(nl_hl, 0.0, 1.0));
          chl_sum += headlights.beams[i].color.rgb * vec3(0.88, 0.94, 1.04) * (0.72 * pat) * att * edge * facing * y_cut *
                     headlights.beams[i].dir_power.w;
        }
        chl_sum = chl_sum / (vec3(1.0) + chl_sum * 0.22);
        cov_col += cov_t.rgb * chl_sum * chl_night * draw.up.w;
      }
    }
    if (!kWorldDayOnly && (flags & kFlagEmissiveMap) != 0u) {
      float em_f = clamp((draw.params.z - floor(draw.params.z + 0.01)) / 0.45, 0.0, 1.0);
      float em_g = max(smoothstep(v_emissive_thresh - 0.04, v_emissive_thresh + 0.04, frame.emissive_switch.x), em_f);
      if (em_g > 0.002) {
        highp vec2 em_uv = v_uv0 * draw.tint.xy;
        vec3 em = ((flags & kFlagLightMap) != 0u) ? texture(layer_c, em_uv).rgb : texture(light_map, em_uv).rgb;
        float em_c0_z_raw = world_materials[v_mat_id < 4096u ? v_mat_id : 0u].c0.z;
        float em_c0_z = (em_c0_z_raw > 0.001) ? em_c0_z_raw : 1.0;
        cov_col += em * em_g * (em_c0_z * frame.fog_scatter_range.w) * draw.up.w;
      }
    }
    cov_col = apply_haze_dir(cov_col, cov_eye_dist, -cov_view, cov_up, cov_sun);
    return vec4(out_rgb(cov_col), early_a2c_alpha);
}
#endif
