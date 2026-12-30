// Car fragment shader dispatch root (shared by showroom.frag and showroom_opaque.frag).
// Organized into clean retail .fxobj shader family modules under car_families/.
#include "car_families/car_common.glsl"
#include "world_families/world_pbr_xb1.glsl"
#include "car_families/car_paint_family.glsl"
#include "car_families/car_cockpit_family.glsl"
#include "car_families/car_glass_lamp_family.glsl"
#include "car_families/car_rim_tyre_family.glsl"
void main() {
  uint klass = uint(round(draw.params.x));
  uint flags = uint(round(draw.params.y));
  vec4 draw_tint = draw.tint;
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  if (kCarPassMode == 2) {
    out_color = eval_car_lamp_multiply_pass(flags, draw_tint);
  } else {
#endif
  const bool kIsInstPass = (kCarPassMode == 1);
  const bool kIsPlayerDrive = (kCarPassMode == 5);
  const bool kIsGlassAdd = (kCarPassMode == 3);
  const bool kIsGlassBlend = (kCarPassMode == 4);
  const bool kAllowOpaqueMats = (kCarPassMode == 0 || kCarPassMode == 1 || kCarPassMode == 5 || kCarPassMode == 6);
  const bool kAllowFullSpecial = (kCarPassMode == 0 || kCarPassMode == 6);
  vec3 stripe_rgb = frame.stripe.rgb;
  uint submat = uint(max(draw.params.z, 0.0) + 0.5);
  if (kIsInstPass || (!kIsPlayerDrive && (flags & kFlagInstanced) != 0u)) {
    stripe_rgb = car_instances[v_instance].stripe.rgb;
    uint ch = ((flags >> 14u) & 31u) | (((flags & kFlagLampEmissive) != 0u) ? 32u : 0u);
    flags &= ~kFlagLampEmissive;
    if (ch > 0u && ch < 40u) {
      vec3 lrgb = car_instances[v_instance].lamp_rgb[ch].rgb;
      if (max(lrgb.r, max(lrgb.g, lrgb.b)) > 1e-4) {
        draw_tint.rgb = lrgb;
        flags |= kFlagLampEmissive;
      }
    }
  }
  vec4 t0 = (kIsGlassAdd || (flags & kFlagNoSlot0) != 0u) ? vec4(1.0, 1.0, 1.0, 0.0) : texture(slot0, v_uv0);
  vec4 t1 = vec4(1.0);
  float cf_scale = (submat == 25u) ? 1.0 : 1.5;
  highp vec2 cf_uv_tex = ((flags & kFlagNormalUv1) != 0u ? v_uv1 : v_uv0) * cf_scale;
  if ((!kIsGlassAdd || draw.params.w > 0.01) && (flags & kFlagSlot1) != 0u) {
    highp vec2 uv1_s = (kAllowOpaqueMats && klass == kCarbon) ? cf_uv_tex : v_uv0;
    t1 = texture(slot1, uv1_s);
  }
  highp vec3 to_eye_car = frame.eye.xyz - v_position;
  highp float eye_dist = length(to_eye_car);
  vec3 view = vec3(to_eye_car / max(eye_dist, 1e-4));
  vec3 n_geom = safe_unit(v_normal, vec3(0.0, 1.0, 0.0));
  vec3 n_smooth = n_geom * (dot(n_geom, view) < 0.0 ? -1.0 : 1.0);
  highp vec3 dndx_c = kMobileFast ? vec3(0.0) : dFdx(n_smooth);
  highp vec3 dndy_c = kMobileFast ? vec3(0.0) : dFdy(n_smooth);
  highp float geom_spec_var_raw = kMobileFast ? 0.0 : min(4.0, 0.25 * (dot(dndx_c, dndx_c) + dot(dndy_c, dndy_c)));
  highp float geom_spec_var = min(0.18, geom_spec_var_raw);
  CarSurface s;
  s.n = n_smooth;
  s.base = (flags & kFlagFlat) != 0u ? draw_tint.rgb : t0.rgb;
  s.reflectivity = 0.04; s.gloss = 0.3; s.metal = 0.0; s.diffuse_scale = 1.0; s.alpha = 1.0;
  s.emissive = vec3(0.0); s.flake_boost = 0.0; s.coat_mask = 1.0; s.paint_metallic = 0.0; s.paint_scale = 1.0;
  s.is_clearcoat = false; s.coat_uses_smooth_normal = false; s.is_matte_paint = false;
  s.is_factory_matte = false; s.is_fading_spoke = false;
  s.glass_crack_vein = 0.0; s.glass_crack_rgb = vec3(0.0);

  vec3 T_frame = vec3(1.0, 0.0, 0.0);
  vec3 B_frame = vec3(0.0, 0.0, 1.0);
  bool need_tb_nm = (flags & kFlagNormalMap) != 0u && !(kMobileFast && kIsInstPass);
  if (kAllowOpaqueMats && !(kMobileFast && kIsInstPass) &&
      (need_tb_nm ||
       (klass == kPaint && ((!kMobileFast && kEnableCarDetail) || (!kIsInstPass && (flags & kFlagCarbonTex) != 0u))) ||
       klass == kCarbon || (klass == kRim && (submat == 3u || submat == 13u)))) {
    vec3 up_ref = abs(s.n.y) < 0.95 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T_fb = safe_unit(cross(up_ref, s.n), vec3(1.0, 0.0, 0.0));
    vec3 B_fb = cross(s.n, T_fb);
    if (dot(v_tangent, v_tangent) > 1e-4 && dot(v_bitangent, v_bitangent) > 1e-4) {
      T_frame = safe_unit(v_tangent - s.n * dot(v_tangent, s.n), T_fb);
      B_frame = safe_unit(v_bitangent - s.n * dot(v_bitangent, s.n), B_fb);
    } else {
      T_frame = T_fb;
      B_frame = B_fb;
    }
  }
  if (kAllowOpaqueMats && !kEnvProbe && need_tb_nm) {
    highp vec2 nm_uv = (klass == kCarbon) ? cf_uv_tex : ((flags & kFlagNormalUv1) != 0u ? v_uv1 : v_uv0);
    vec2 nm_xy = texture(normal_map, nm_uv).xy * 2.0 - 1.0;
    float nm_strength = (klass == kInterior) ? clamp(draw_tint.w, 0.35, 4.0) : (klass == kTyre ? 1.15 : 1.0);
    nm_xy *= nm_strength;
    float nz = sqrt(max(1.0 - dot(nm_xy, nm_xy), 0.04));
    s.n = normalize(T_frame * nm_xy.x + B_frame * nm_xy.y + s.n * nz);
  }
  s.r = reflect(-view, s.n);
  s.nv = clamp(dot(s.n, view), 0.0, 1.0);
  bool has_voxel_dmg_frag = ((flags & kFlagInstanced) == 0u) &&
                            ((uint(max(frame.rim_tint_dirt.w, 0.0) + 0.5) & 4u) != 0u);

  if (kAllowOpaqueMats && (flags & kFlagGrille) != 0u) {
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
    if ((flags & kFlagCutout) != 0u) {
      float g_fw = clamp(max(fwidth(t1.a), 1e-4), 0.015, 0.16);
      float g_a2c = (t1.a >= 0.85) ? 1.0 : clamp((t1.a - 0.35) / g_fw + 0.5, 0.0, 1.0);
      if (t1.a < 0.35 || g_a2c <= 0.004) discard;
      s.alpha = g_a2c;
    }
#endif
    s.base = t1.rgb;
  }

  bool early_exit_mul = false;
  vec4 early_mul_color = vec4(0.0);
  if (kAllowOpaqueMats && klass == kPaint) {
    eval_car_paint_material(s, flags, submat, draw_tint, t0, t1, stripe_rgb, view, T_frame, B_frame, kIsInstPass,
                            kAllowFullSpecial);
  } else if (kAllowOpaqueMats && klass == kCaliper) {
    s.base = mix(draw_tint.rgb, t0.rgb, t0.a);
    s.gloss = 0.65;
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  } else if ((kIsGlassAdd || kIsGlassBlend || kCarPassMode == 0) && klass == kGlass) {
    early_exit_mul =
        eval_car_glass_material(s, flags, submat, draw_tint, t1, has_voxel_dmg_frag, kIsGlassAdd, early_mul_color);
#endif
  } else if (kAllowOpaqueMats && klass == kLamp) {
    eval_car_lamp_material(s, flags, submat, draw_tint, t0, t1, has_voxel_dmg_frag, kIsInstPass);
  } else if (kAllowOpaqueMats && (klass == kInterior || (kAllowFullSpecial && klass == kGauge))) {
    eval_car_cockpit_material(s, klass, flags, submat, draw_tint, t0, t1, kAllowFullSpecial);
  } else if (kAllowOpaqueMats && klass == kTyre) {
    eval_car_tyre_material(s, flags, t1, kIsInstPass, kIsPlayerDrive);
  } else if ((kAllowOpaqueMats || kIsGlassBlend) && klass == kRim) {
    eval_car_rim_material(s, flags, submat, draw_tint, t0, t1, kAllowOpaqueMats, kIsGlassBlend, kIsInstPass);
  } else if ((kAllowOpaqueMats || kIsGlassBlend) && klass == kChrome) {
    eval_car_chrome_material(s, flags, submat, draw_tint, t0, t1, kAllowOpaqueMats, kIsGlassBlend, kIsInstPass);
  } else if (kAllowOpaqueMats && klass == kWorld) {
    s.base = draw_tint.rgb;
    s.reflectivity = 0.02;
    s.gloss = 0.05;
  } else if (kAllowOpaqueMats && klass == kCarbon) {
    // Retail Normal.xml <carbon_fiber> sRGB CarbonFiberDiffuseColor/Color2 linearized to linear space:
    // FH1/FH2 (0.05..0.10 sRGB -> 0.0014..0.0063 lin), FM3 (0.01..0.10 sRGB -> 0.0001..0.0063 lin).
    float cf_weave = (flags & kFlagSlot1) != 0u ? t1.a : 0.5;
    s.base = (kCarFm3Fm4 && frame.fog_params.w < -0.5) ? mix(vec3(0.0001), vec3(0.0063), cf_weave)
                                                       : mix(vec3(0.0014), vec3(0.0063), cf_weave);
    s.is_clearcoat = true;
    s.coat_uses_smooth_normal = true;
    s.paint_metallic = 0.0;
    s.paint_scale = 1.0;
    s.reflectivity = (submat == 25u) ? 0.03 : 0.06;
    s.gloss = (submat == 25u) ? 0.65 : 0.90;
  } else if (kAllowOpaqueMats && klass == kOpaque) {
    eval_car_opaque_material(s, flags, submat, t0, t1, n_geom);
  }

  if (early_exit_mul) {
    out_color = early_mul_color;
  } else {
  if (kAllowOpaqueMats && !kCarClean && !(kMobileFast && kIsInstPass) &&
      (klass == kPaint || klass == kOpaque || klass == kCarbon || klass == kRim ||
       (klass == kLamp && (flags & kFlagDamageMap) != 0u))) {
    apply_car_damage_and_dirt(s, klass, flags, t0, has_voxel_dmg_frag, kIsInstPass, kIsPlayerDrive);
  }

  float occlusion = mix(0.35, 1.0, v_prt_sh.x);
  bool in_cockpit_interior = (frame.shadow_bias.y > 0.5) && ((flags & kFlagInstanced) == 0u) &&
                             (klass == kInterior || klass == kGauge || (klass == kCarbon && submat == 25u) ||
                              (klass == kChrome && submat == 24u));
  vec3 key = safe_unit(frame.key_light.xyz, vec3(0.0, 1.0, 0.0));
  vec3 h = safe_half_vec(view, key);
  float nh = clamp(dot(s.n, h), 0.0, 1.0);
  float ndl = clamp(dot(s.n, key), 0.0, 1.0);

  vec3 diffuse_light = vec3(0.0);
  vec3 direct_col = vec3(0.0);
  vec3 dyn_spec_coat = vec3(0.0);
  vec3 dyn_spec_std = vec3(0.0);
  float lit = 1.0;
  float sun_hemi = 1.0;
  float occ_refl = occlusion;
  vec3 up = vec3(0.0, 1.0, 0.0);
  if (kDriveMode || frame.drive.w > 0.5) {
    up = dot(frame.drive.xyz, frame.drive.xyz) > 1e-6 ? normalize(frame.drive.xyz) : vec3(0.0, 1.0, 0.0);
    vec3 sun_col = frame.car_sun_color.w >= 0.0
                       ? frame.car_sun_color.rgb
                       : (frame.sun_color.w >= 0.0 ? frame.sun_color.rgb * 0.48 : kSunColour * 0.48);
    vec3 sky_col = frame.sun_color.w >= 0.0 ? frame.car_light_top.rgb : kSkyColour;
    vec3 gnd_col = frame.sun_color.w >= 0.0 ? frame.car_light_bot.rgb : kGroundColour;
    bool car_is_fm3 = kCarFm3Fm4 && (frame.fog_params.w < -0.5);
    bool car_is_fm4 = kCarFm3Fm4 && (!car_is_fm3 && frame.fm3_sky_params.w > 1.5);
    if (!car_is_fm3 && !car_is_fm4 && frame.track_light_color.w > 0.5) sun_col *= frame.track_light_color.rgb;
    if (!car_is_fm3 && !car_is_fm4 && frame.track_dark_color.w > 0.001) {
      gnd_col = mix(gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
    }
    float car_night_w = clamp(frame.sky_color.w, 0.0, 1.0);
    if (!car_is_fm4) sun_col *= mix(1.0, 0.22, car_night_w);
    vec3 world_gnd_bounce = frame.ground_color.w >= -0.5 ? (frame.ground_color.rgb * 0.16) : vec3(0.0);
    world_gnd_bounce *= mix(1.0, 0.18, car_night_w);
    gnd_col = max(gnd_col, max(world_gnd_bounce, min(sky_col * 0.08, vec3(0.018))));
    float shadow_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
    bool fast_car_sh = kIsInstPass || kMobileFast;
    float raw_lit = (shadow_scale > 0.001 && ndl > 0.0) ? drive_shadow(v_position, n_geom, fast_car_sh) : 1.0;
    lit = mix(1.0, mix(1.0, raw_lit, smoothstep(0.01, 0.10, ndl)), shadow_scale);
    if (kCarNextGen && (uint(frame.nextgen_flags.x + 0.5) & 32u) != 0u && frame.nextgen_weather2.z > 0.001) {
      highp vec2 wxz = xb1_world_xz(v_position, frame.env_basis_x.xyz, frame.env_basis_z.xyz, frame.nextgen_world_xz.xy);
      lit *= xb1_eval_cloud_shadow(wxz, eye_dist, frame.env_basis_x.w, vec2(frame.env_basis_y.w, frame.env_basis_z.w),
                                   frame.nextgen_weather2.z, frame.nextgen_world_xz.z, frame.nextgen_world_xz.w,
                                   (uint(frame.nextgen_flags.x + 0.5) & 64u) != 0u);
    }
    float sh_u = clamp(0.5 + 0.5 * dot(s.n, up), 0.0, 1.0);
    float sh_t = (kMobileFast ? (sh_u * sh_u) : pow(sh_u, 1.85)) * 0.56;
    float car_ibl_amb = (frame.sun_color.w >= 0.0 ? clamp(frame.car_light_top.w, 0.55, car_is_fm4 ? 2.50 : 1.45) : 1.0) *
                        mix(1.0, in_cockpit_interior ? 0.52 : 0.48, car_night_w);
    vec3 hemi_col = mix(gnd_col, sky_col, sh_t) * car_ibl_amb;
    if (!car_is_fm3 && !in_cockpit_interior && klass != kInterior && klass != kGauge &&
        frame.car_lightmap_color.w > 0.5) {
      // Retail shaders_v16 psLightMapColour (c113) from kind-8 LightMap_*.pgeo:
      // draw #918 cases 2..3 weight c113 by pow(saturate(N.y), c125.x=10.0) into SH ambient.
      hemi_col += pow(clamp(dot(s.n, up), 0.0, 1.0), 10.0) * frame.car_lightmap_color.rgb;
    }
    if (frame.track_lightmap_params.w > 0.01) {
      vec3 prt_n = safe_unit(mix(s.n, safe_unit(v_prt_sh.yzw, s.n), 0.65), s.n);
      vec3 gn = safe_unit(vec3(dot(prt_n, frame.env_basis_x.xyz), dot(prt_n, frame.env_basis_y.xyz),
                               dot(prt_n, frame.env_basis_z.xyz)),
                          vec3(0.0, 1.0, 0.0));
      vec4 sh_b = vec4(1.1807, -1.3633 * gn.y, 1.3633 * gn.z, -1.3633 * gn.x) * 0.31830989;
      vec3 sh_amb = max(vec3(dot(frame.sh_l1_r, sh_b), dot(frame.sh_l1_g, sh_b), dot(frame.sh_l1_b, sh_b)), vec3(0.0)) *
                    mix(1.0, in_cockpit_interior ? 0.65 : 0.56, car_night_w);
      if (max(sh_amb.r, max(sh_amb.g, sh_amb.b)) > 0.001) {
        hemi_col = mix(hemi_col, min(sh_amb, vec3(4.0)), frame.track_lightmap_params.w);
      }
    }
    if (in_cockpit_interior || klass == kInterior || klass == kGauge || (klass == kChrome && submat == 24u)) {
      diffuse_light = eval_car_cockpit_diffuse_light(klass, submat, in_cockpit_interior, sun_col, sky_col, gnd_col,
                                                     hemi_col, ndl, lit, sh_t, car_ibl_amb, car_night_w, v_prt_sh.x);
    } else if (klass == kPaint) {
      if (car_is_fm3 || car_is_fm4) {
        // FM3 body/p0 & FM4 Hockenheim Dusk Draw #388: direct sun c42 * max(lit, c88) without FH1 smoothstep gate.
        float paint_lit = car_is_fm4 ? max(lit, 0.10) : lit;
        diffuse_light = sun_col * ndl * paint_lit * occlusion + hemi_col * mix(0.20, 1.0, v_prt_sh.x);
      } else {
        // Retail shaders_v16 Draw #1716/#1828/#1121: L1 SH sun visibility gated by smoothstep(0.20, 0.80, raw_sun.r).
        float prt_sun = max((0.5908 + 0.5112 * dot(s.n, key)) * occlusion, 0.0);
        vec3 raw_sun = sun_col * prt_sun;
        float sun_gate = smoothstep(0.20, 0.80, raw_sun.r);
        diffuse_light = raw_sun * (sun_gate * lit) + hemi_col * mix(0.20, 1.0, v_prt_sh.x);
      }
    } else if (klass == kOpaque && (submat == 27u || (submat == 28u && !car_is_fm3))) {
      // Retail shaders_v16::misc/p0 ([278] PS) & plastic2/p0 ([364] PS): L1 SH directional + MinShadowValue=0.10 + SH ambient.
      float misc_occ = mix(0.85, 1.0, occlusion);
      diffuse_light = sun_col * max(0.5908 + 0.5112 * dot(s.n, key), 0.0) * max(lit, 0.10) * misc_occ + hemi_col;
    } else if (klass == kCarbon) {
      // Retail shaders_v16::carbon_fiber/p0 ([311] PS): direct PRT-shaded diffuse without 0.35 floor on cabin rims.
      diffuse_light = sun_col * ndl * lit * mix(0.6, 1.0, occlusion) + hemi_col * mix(0.12, 1.0, v_prt_sh.x);
    } else {
      diffuse_light = sun_col * ndl * lit * mix(0.6, 1.0, occlusion) + hemi_col * occlusion;
    }
    bool skip_inst_glass_lights = kMobileFast && kIsGlassBlend && ((flags & kFlagInstanced) != 0u);
    int hl_count = min(int(headlights.count_night.x + 0.5), kMobileFast ? (kIsInstPass ? 2 : 4) : 24);
    mediump float hl_night = headlights.count_night.y;
    if (!kCarDayOnly && !skip_inst_glass_lights && hl_count > 0 && hl_night > (kMobileFast ? 0.02 : 0.004) &&
        (!kMobileFast || !kIsInstPass || eye_dist < 36.0)) {
      mediump vec3 hl_sum = vec3(0.0);
      for (int i = 0; i < hl_count; ++i) {
        highp vec3 origin = headlights.beams[i].origin_range.xyz;
        highp float range = headlights.beams[i].origin_range.w;
        highp vec3 to_p = v_position - origin;
        highp float d2 = dot(to_p, to_p);
        if (d2 >= range * range || d2 < 1.2) continue;
        if (dot(to_p, headlights.beams[i].dir_power.xyz) <= 0.35) continue;
        highp vec4 c = headlights.beams[i].proj * vec4(v_position, 1.0);
        if (c.w <= 0.1) continue;
        highp vec2 buv = c.xy / c.w * 0.5 + 0.5;
        if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) continue;
        vec4 ck = texture(headlight_cookie, buv);
        float pattern = max(max(ck.r, ck.g), ck.b) * max(ck.a, 0.25);
        highp float dist = sqrt(d2);
        float att = pow(clamp(float(1.0 - dist / range), 0.0, 1.0), 1.45);
        float edge = smoothstep(0.0, 0.08, float(buv.x)) * (1.0 - smoothstep(0.92, 1.0, float(buv.x))) *
                     smoothstep(0.0, 0.08, float(buv.y)) * (1.0 - smoothstep(0.92, 1.0, float(buv.y)));
        // Retail TU4 shaders_v16 car paint (maintown_midnight #1246):
        // c111 = (0.50, 0.20, 0.02, 0.00), c126.x = 4.0 -> diffuse *= 0.20 * pow(NdotL, 4.0).
        float ndl_hl = max(dot(s.n, vec3(-to_p / dist)), 0.0);
        float facing = ndl_hl * ndl_hl * ndl_hl * ndl_hl;
        float gobo_w = 1.0;
        if (kCarNextGen && (uint(frame.nextgen_flags.x + 0.5) & 16384u) != 0u) {
          float geom_vis = smoothstep(-0.04, 0.14, dot(n_geom, vec3(-to_p / dist)));
          int hl_tile = int(floor(headlights.beams[i].color.w + 0.5));
          if (hl_tile >= 0 && hl_tile < 4 && headlights.count_night.w > 0.5) {
            highp vec3 hl_pos = v_position + n_geom * 0.08;
            geom_vis *= xb1_eval_headlight_atlas_pcf(headlight_shadow_atlas, headlights.shadow_vp[hl_tile], hl_pos,
                                                     hl_tile, ndl_hl);
          }
          facing *= geom_vis;
          gobo_w = xb1_eval_headlight_gobo(buv);
        }
        hl_sum += headlights.beams[i].color.rgb * pattern * att * edge * gobo_w * facing * headlights.beams[i].dir_power.w;
      }
      diffuse_light += hl_sum * hl_night * 0.20;
    }
    // FH2 Xbox One Clustered Forward+ dynamic local lights on cars (0 cost on Retail Pure).
    if (kCarNextGen && !kCarDayOnly && !skip_inst_glass_lights && fplus.grid_dims.w > 0u) {
      uint cid = xb1_eval_cluster_id(gl_FragCoord.xy, v_position, frame.eye.xyz, fplus.cam_fwd_near.xyz,
                                     fplus.cam_fwd_near.w, fplus.depth_params, fplus.grid_dims);
      uint packed = fplus.cluster_grid[min(cid, 3071u)];
      uint c_off = packed >> 8u;
      uint c_cnt = min(packed & 0xFFu, 32u);
      if (c_cnt > 0u) {
        mediump vec3 fp_diff = vec3(0.0);
        mediump float fp_std_pow = float(spec_aa_power(mix(12.0, 220.0, s.gloss), geom_spec_var));
        highp float fp_coat_alpha = sqrt(clamp(0.09 * 0.09 + geom_spec_var, 1e-4, 0.90));
        for (uint ci = 0u; ci < c_cnt; ++ci) {
          uint li = fplus.cluster_indices[min(c_off + ci, 16383u)];
          if (li >= 64u) continue;
          Xb1LightGpu L = fplus.lights[li];
          highp vec3 to_l = L.pos_radius.xyz - v_position;
          highp float d2 = dot(to_l, to_l);
          highp float r = max(L.pos_radius.w, 0.25);
          highp float r2 = r * r;
          if (d2 >= r2 || d2 < 1e-4) continue;
          highp float dist = sqrt(d2);
          vec3 ldir = vec3(to_l / dist);
          float ltype = float(L.color_type.w);
          if (ltype >= 2.5 || L.spot_params.z < -1.5) continue;  // Rain-only mirrored headlight cone
          float spot_w = 1.0;
          if (ltype >= 1.5) {
            float ang = dot(-ldir, vec3(L.dir_cos.xyz));
            float outer_c = float(L.dir_cos.w);
            if (ang <= outer_c) continue;
            float inner_c = max(float(L.spot_params.x), outer_c + 0.02);
            spot_w = smoothstep(outer_c, inner_c, ang);
            int stile = int(floor(L.spot_params.z + 0.5));
            if (stile >= 0 && stile < 4 && headlights.count_night.w > 0.5) {
              spot_w *= xb1_eval_headlight_atlas_pcf(headlight_shadow_atlas, headlights.shadow_vp[stile],
                                                     v_position + n_geom * 0.08, stile, max(dot(s.n, ldir), 0.0));
            }
            if (spot_w <= 0.002) continue;
          }
          mediump float ndl_l = (ltype > 0.5 && ltype < 1.5) ? (0.45 + 0.55 * max(dot(s.n, ldir), 0.0))
                                                             : max(dot(s.n, ldir), 0.0);
          if (ndl_l <= 0.001) continue;
          mediump float ratio = float(d2 / r2);
          mediump float win = clamp(1.0 - ratio * ratio, 0.0, 1.0);
          mediump float att = (win * win) / float(1.0 + max(float(L.spot_params.w), 0.045) * d2);
          mediump vec3 lcol = vec3(L.color_type.rgb) * (att * spot_w);
          fp_diff += lcol * ndl_l;
          if (!kMobileFast && L.spot_params.y > 0.005) {
            vec3 H_l = safe_half_vec(ldir, view);
            mediump float nh_l = clamp(dot(s.n, H_l), 0.0, 1.0);
            mediump float sp_s = float(L.spot_params.y);
            dyn_spec_coat += lcol * float(ggx_d(nh_l, fp_coat_alpha) * 0.045) * ndl_l * sp_s;
            dyn_spec_std += lcol * float(safe_spec_pow(nh_l, fp_std_pow)) * ((fp_std_pow + 8.0) * 0.035) * ndl_l * s.gloss * sp_s;
          }
        }
        diffuse_light += fp_diff;
      }
    }
    int dyn_count = clamp(int(frame.dyn_light_meta.x + 0.5), 0, kMobileFast ? 2 : 6);
    if (!kCarDayOnly && !skip_inst_glass_lights && dyn_count > 0) {
      mediump vec3 dyn_diff = vec3(0.0);
      mediump float std_pow = float(spec_aa_power(mix(12.0, 220.0, s.gloss), geom_spec_var));
      highp float dyn_coat_alpha = sqrt(clamp(0.09 * 0.09 + geom_spec_var, 1e-4, 0.90));
      mediump float day_sun_k = (frame.ground_color.w >= -0.5 ? 1.0 : 0.0) *
                                smoothstep(0.06, 0.30, dot(up, key)) * (1.0 - car_night_w);
      for (int i = 0; i < dyn_count; ++i) {
        highp vec3 lpos = frame.dyn_light_pos[i].xyz;
        highp float radius = max(frame.dyn_light_pos[i].w, 0.5);
        highp vec3 to_l = lpos - v_position;
        highp float d2 = dot(to_l, to_l);
        highp float r2 = radius * radius;
        if (d2 >= r2 || d2 < 1e-4) continue;
        highp float dist = sqrt(d2);
        vec3 L = vec3(to_l / dist);
        mediump float ndl_l = max(dot(s.n, L), 0.0);
        if (ndl_l <= 0.001) continue;
        mediump float ratio = float(d2 / r2);
        mediump float win = clamp(1.0 - ratio * ratio, 0.0, 1.0);
        mediump float att = (win * win) / float(1.0 + 0.045 * d2);
        mediump vec3 raw_lc = frame.dyn_light_col[i].rgb;
        bool is_red_brake = (raw_lc.r > raw_lc.g * 4.5) && (raw_lc.r > raw_lc.b * 6.0);
        mediump float dyn_day_atten = is_red_brake ? mix(1.0, 0.05, day_sun_k) : mix(1.0, 0.65, day_sun_k);
        mediump vec3 lcol = raw_lc * (att * dyn_day_atten * ((!is_red_brake) ? 0.85 : 1.0));
        mediump float spec_s = max(frame.dyn_light_col[i].w, 0.0);
        dyn_diff += lcol * ndl_l;
        if (!kMobileFast) {
          vec3 H_l = safe_half_vec(L, view);
          mediump float nh_l = clamp(dot(s.n, H_l), 0.0, 1.0);
          dyn_spec_coat += lcol * float(ggx_d(nh_l, dyn_coat_alpha) * 0.045) * ndl_l * spec_s;
          dyn_spec_std += lcol * float(safe_spec_pow(nh_l, std_pow)) * ((std_pow + 8.0) * 0.035) * ndl_l * s.gloss * spec_s;
        }
      }
      diffuse_light += dyn_diff;
    }
    direct_col = sun_col;
    float damp = (klass == kChrome && submat != 24u) ? 0.50 : 0.30;
    occ_refl = occlusion * mix(damp, 1.0, lit * sun_hemi);
  } else {
    vec3 fill = normalize(frame.fill_light.xyz);
    diffuse_light = env(s.n, 6.0) * frame.tint_light.rgb * occlusion +
                    (frame.key_light.w * ndl * mix(0.5, 1.0, occlusion) +
                     frame.fill_light.w * max(dot(s.n, fill), 0.0) * occlusion) * frame.tint_light.rgb;
    direct_col = frame.key_light.w * frame.tint_light.rgb;
  }

  vec3 colour;
  if (kAllowFullSpecial && (flags & kFlagMirror) != 0u) {
    colour = eval_car_mirror_shading(submat, s.r, occlusion);
    s.alpha = 1.0;
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  } else if (kIsGlassAdd || ((kIsGlassBlend || kCarPassMode == 0) && klass == kGlass)) {
    colour = eval_car_glass_shading(s, flags, submat, draw_tint, t1, has_voxel_dmg_frag, kIsGlassAdd, geom_spec_var,
                                    occlusion, lit, sun_hemi, diffuse_light, dyn_spec_coat, key, direct_col, T_frame,
                                    B_frame);
#endif
  } else if (kAllowOpaqueMats && s.is_clearcoat) {
    colour = eval_car_clearcoat_shading(s, klass, flags, submat, n_smooth, view, key, h, up, T_frame, B_frame,
                                        eye_dist, geom_spec_var, ndl, nh, lit, occ_refl, diffuse_light, direct_col,
                                        dyn_spec_coat, kIsInstPass);
  } else if (kAllowOpaqueMats && !(kMobileFast && kIsInstPass) && klass == kRim && (submat == 3u || submat == 13u)) {
    colour = eval_car_rotor_shading(s, flags, submat, h, T_frame, geom_spec_var, ndl, lit, occ_refl, diffuse_light,
                                    direct_col, dyn_spec_std, kIsInstPass);
  } else if (kAllowOpaqueMats && klass == kOpaque && submat == 26u) {
    colour = eval_car_emblem_shading(s, key, geom_spec_var, ndl, lit, occlusion, diffuse_light, direct_col, dyn_spec_std);
  } else if (kAllowOpaqueMats && klass == kOpaque && submat == 27u) {
    colour = eval_car_misc_shading(s, key, geom_spec_var, ndl, lit, mix(0.70, 1.0, lit * sun_hemi), diffuse_light,
                                   direct_col, dyn_spec_std, draw_tint, draw.params.w);
  } else if (kAllowOpaqueMats && klass == kOpaque && submat == 28u && !s.is_matte_paint) {
    colour = eval_car_plastic2_shading(s, key, geom_spec_var_raw, ndl, lit, diffuse_light, direct_col, dyn_spec_std);
  } else if (kCarFm3Fm4 && kAllowOpaqueMats && klass == kOpaque && (submat == 33u || submat == 34u)) {
    colour = eval_car_v11_trim_shading(s, submat, key, geom_spec_var, ndl, lit, occ_refl, diffuse_light, direct_col,
                                       dyn_spec_std, draw_tint, draw.params.w);
  } else if (kCarFm3Fm4 && kAllowOpaqueMats && frame.fog_params.w < -0.5 && klass == kLamp && submat == 32u) {
    colour = eval_car_v11_headlight_shading(s, key, geom_spec_var, lit, occlusion, diffuse_light, direct_col, dyn_spec_coat);
  } else if (kAllowOpaqueMats && !(frame.fog_params.w < -0.5) && klass == kLamp && (submat == 34u || submat == 35u)) {
    colour = eval_car_v16_refl_drl_shading(s, draw.params.w, geom_spec_var_raw, occ_refl, diffuse_light);
  } else {
    mediump float omv_std = 1.0 - s.nv;
    mediump float omv_std2 = omv_std * omv_std;
    mediump float omv_std5 = omv_std2 * omv_std2 * omv_std;
    mediump float std_gloss_aa = (kCarNextGen && frame.nextgen_flags.y >= 0.5 && !(kCarFm3Fm4 && frame.fog_params.w < -0.5))
                                     ? xb1_grad_spec_aa(s.gloss, s.n, max(frame.nextgen_ibl_params.w, 0.05))
                                     : s.gloss;
    mediump float fresnel = (klass == kInterior && submat == 31u)
                                ? ((0.3086 + (1.0 - 0.3086) * omv_std5) * 0.20)
                                : ((kCarNextGen && frame.nextgen_flags.y >= 0.5) ? xb1_lagarde_fresnel(s.reflectivity, std_gloss_aa, s.nv)
                                                                                 : (s.reflectivity + (max(s.gloss, s.reflectivity) - s.reflectivity) * omv_std5));
    mediump vec3 specular_colour = mix(vec3(fresnel), s.base * mix(0.5, 1.0, fresnel), s.metal);
    mediump float env_gain = mix(0.12, 1.0, s.gloss * s.gloss);
    bool is_cp_refl = (klass == kInterior && submat == 31u);
    if ((flags & kFlagGrille) != 0u) { env_gain = 0.0; }
    else if (klass == kInterior || klass == kGauge) {
      env_gain = is_cp_refl ? 1.0 : ((klass == kInterior && submat == 19u) ? 0.35
          : ((klass == kInterior && submat == 5u && !(frame.fog_params.w < -0.5)) ? 0.04 : 0.0));
    } else if (klass == kChrome && submat == 24u) {
      env_gain = in_cockpit_interior ? 0.30 : 0.0;
    } else if (s.is_matte_paint && !kIsInstPass && (flags & kFlagInstanced) == 0u) {
      env_gain = clamp(frame.paint_shader_a.z * 0.35, 0.04, 0.35);
    }
    mediump float std_env_lod = is_cp_refl ? 4.5 : clamp((1.0 - s.gloss) * 6.0 + float(geom_spec_var_raw) * 8.0, 0.0, 6.0);
    mediump float refl_occ = is_cp_refl ? (mix(0.70, 1.0, lit) * mix(0.55, 1.0, occlusion))
        : ((klass == kChrome && submat == 24u && !(frame.fog_params.w < -0.5)) ? max(lit, 0.20) : occ_refl);
    if ((klass == kChrome && submat == 24u) || (klass == kInterior && submat == 5u)) refl_occ /= (1.0 + 2.5 * float(geom_spec_var_raw));
    mediump vec3 std_env = (env_gain > 0.01) ? env(s.r, std_env_lod) : vec3(0.0);
    if (!(frame.fog_params.w < -0.5) && ((klass == kChrome && submat == 24u) || klass == kInterior)) std_env = min(std_env, vec3(1.0));
    if (kCarNextGen && frame.nextgen_flags.y >= 0.5 && !(kCarFm3Fm4 && frame.fog_params.w < -0.5) && env_gain > 0.01) std_env = xb1_clamp_shadowed_ibl(std_env, lit, max(frame.nextgen_ibl_params.x, 0.05));
    mediump vec3 reflection = (env_gain > 0.01) ? (std_env * frame.reflect_tint.rgb * refl_occ * env_gain) : vec3(0.0);
    if (klass == kInterior || klass == kGauge) {
      vec3 cp_spec = eval_car_cockpit_specular(klass, submat, in_cockpit_interior, n_geom, s.r, view, key, direct_col, dyn_spec_std, lit, geom_spec_var_raw);
      vec3 cp_em = (klass == kGauge && submat == 16u && !(frame.fog_params.w < -0.5)) ? (s.emissive * mix(0.95, 1.0, lit)) : s.emissive;
      vec3 cp_lit = s.base * (1.0 - s.metal) * s.diffuse_scale * diffuse_light + cp_spec;
      colour = is_cp_refl ? (mix(cp_lit, reflection, fresnel) + cp_em) : (cp_lit + specular_colour * reflection + cp_em);
    } else {
      mediump float spec_exp = mix(8.0, 400.0, s.gloss);
      mediump float spec_gain = s.gloss;
      if (s.is_matte_paint && !kIsInstPass && (flags & kFlagInstanced) == 0u) {
        spec_exp = clamp(frame.paint_shader_b.y, 4.0, 64.0); spec_gain = clamp(frame.paint_shader_b.x * 0.14, 0.08, 0.48);
      }
      highp float spec_exp_aa = (kCarNextGen && frame.nextgen_flags.y >= 0.5 && !(kCarFm3Fm4 && frame.fog_params.w < -0.5))
                                    ? xb1_grad_spec_aa_pow(spec_exp, s.n, max(frame.nextgen_ibl_params.w, 0.05))
                                    : spec_aa_power(spec_exp, geom_spec_var);
      mediump float spec_pow_v = float(safe_spec_pow(nh, spec_exp_aa));
      mediump vec3 highlight =
          ((klass == kChrome && submat == 24u) || (flags & kFlagGrille) != 0u)
              ? vec3(0.0)
              : ((kDriveMode || frame.drive.w > 0.5)
                     ? (direct_col * spec_pow_v * min(float(spec_exp_aa + 8.0) * 0.04, 12.0) * ndl * lit * spec_gain +
                        dyn_spec_std)
                     : (spec_pow_v * direct_col * spec_gain *
                        clamp(float((spec_exp_aa + 2.0) / (spec_exp + 2.0)), 0.30, 1.0)));
      colour = s.base * (1.0 - s.metal) * s.diffuse_scale * diffuse_light + specular_colour * (reflection + highlight) + s.emissive;
    }
    if (kAllowOpaqueMats && !(kMobileFast && kIsInstPass) && klass == kTyre) {
      mediump float nh2 = nh * nh;
      mediump float rubber_spec = (nh2 * nh2 * nh) * 0.16 * ndl * lit;
      mediump float rubber_rim = (omv_std2 * omv_std) * 0.06;
      mediump vec3 tyre_env = kMobileFast ? diffuse_light : env(s.n, 5.0);
      colour += direct_col * rubber_spec + tyre_env * rubber_rim * occlusion;
    }
  }
  if ((kDriveMode || frame.drive.w > 0.5) && (!kAllowFullSpecial || (flags & kFlagMirror) == 0u)) {
#ifdef SHOWROOM_OPAQUE_NO_DISCARD
    colour = apply_car_haze_dir(colour, eye_dist, -view, up, key, 1.0, false);
#else
    bool is_add_pass = kIsGlassAdd || (klass == kGlass && (flags & kFlagCover) != 0u && submat == 8u);
    float haze_alpha = (!is_add_pass && (klass == kGlass || s.is_fading_spoke)) ? s.alpha : 1.0;
    colour = apply_car_haze_dir(colour, eye_dist, -view, up, key, haze_alpha, is_add_pass);
#endif
  }
  // FH2 XB1 spatial car-body lamp RadiosityMap bounce (replaces fake kLamp * 0.15 self-brighten):
  // active head/tail-brake/indicator lamps illuminate adjacent fenders & bumpers in car-local coords.
  if (kCarNextGen && frame.nextgen_flags.y >= 1.5 && (klass == kPaint || klass == kOpaque || klass == kCarbon)) {
    vec4 lamp_rad = vec4(0.0);
    if (kIsInstPass || (!kIsPlayerDrive && (flags & kFlagInstanced) != 0u)) {
      vec3 h12 = max(car_instances[v_instance].lamp_rgb[12].rgb,
                     max(car_instances[v_instance].lamp_rgb[13].rgb, car_instances[v_instance].lamp_rgb[14].rgb));
      vec3 tb = max(car_instances[v_instance].lamp_rgb[1].rgb, car_instances[v_instance].lamp_rgb[2].rgb * 0.5);
      vec3 il = car_instances[v_instance].lamp_rgb[6].rgb;
      vec3 ir = car_instances[v_instance].lamp_rgb[7].rgb;
      lamp_rad = vec4(max(h12.r, max(h12.g, h12.b)), max(tb.r, max(tb.g, tb.b)),
                      max(il.r, max(il.g, il.b)), max(ir.r, max(ir.g, ir.b)));
    } else {
      lamp_rad = frame.nextgen_radiosity.xyzw;
      lamp_rad.x = max(lamp_rad.x, clamp(frame.cockpit_mfd_ext.w, 0.0, 1.0));
    }
    colour += xb1_eval_car_radiosity(v_local_pos, n_geom, s.base, lamp_rad);
  }
  colour *= frame.options.x;
  float out_a = s.alpha;
  bool post_premul = false;
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  if (!kIsGlassAdd && (((flags & kFlagBlurRim) != 0u) || s.is_fading_spoke || (klass == kGlass && submat == 6u))) {
    post_premul = true;
    out_a = s.alpha;
  } else
#endif
  if (kLinearOut && kEnableSsr && kAllowOpaqueMats && klass != kGlass && (flags & kFlagCutout) == 0u &&
      (!kAllowFullSpecial || (flags & kFlagMirror) == 0u)) {
    if (s.is_clearcoat) out_a = s.is_factory_matte ? 0.0 : clamp(0.52 * s.coat_mask, 0.0, 0.58);
    else if (klass == kChrome && submat != 24u) out_a = 0.95;
    else if (klass == kOpaque && submat == 26u) out_a = 0.70;
    else if (klass == kRim) out_a = (submat == 1u) ? 0.85 : ((submat == 2u || submat == 14u) ? 0.0 : 0.45);
    else out_a = 0.0;
  }
  vec3 encoded_rgb = out_rgb(colour);
  if (post_premul) encoded_rgb *= out_a;
  out_color = vec4(encoded_rgb, out_a);
  }
#ifndef SHOWROOM_OPAQUE_NO_DISCARD
  }
#endif
}
