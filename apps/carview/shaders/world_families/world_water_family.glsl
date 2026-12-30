// Retail FH1 LAKE_ANIM_NORM_OPAC_REFL_3, FH2 sea_anim_norm_grad_refl_2/3, and FM3 OCEAN_ANIM_NORM_REFL_5 water family.
#ifndef OPAQUE_NO_DISCARD
float xb1_eval_water_depth_m(highp vec3 v_pos, highp float eye_dist, float fallback_vcol_g) {
  float fallback_d = clamp(fallback_vcol_g, 0.05, 1.0) * 12.0;
  if (kEnvProbe || fplus.depth_params.z <= 0.0 || fplus.depth_params.w <= 0.0) return fallback_d;
  highp vec2 suv = clamp(gl_FragCoord.xy * fplus.depth_params.zw, vec2(0.001), vec2(0.999));
  highp float scene_z = textureLod(xb1_scene_depth, suv, 0.0).r;
  if (kWorldReverseZ ? (scene_z <= 1e-5) : (scene_z >= 0.99999)) return fallback_d;
  highp float near_p = max(fplus.cam_fwd_near.w, 0.05);
  highp float water_lin_z = max(dot(v_pos - frame.eye.xyz, fplus.cam_fwd_near.xyz), near_p);
  if (dot(fplus.cam_fwd_near.xyz, fplus.cam_fwd_near.xyz) < 0.25) water_lin_z = max(eye_dist, near_p);
  highp float scene_lin_z;
  if (kWorldReverseZ) {
    scene_lin_z = near_p / max(scene_z, 1e-6);
  } else {
    // Exact finite-far perspective linearization: |P22| = far/(far-near) -> d = (|P22|*near)/(|P22| - z).
    highp float p22_abs =
        length(vec3(frame.view_projection[0][2], frame.view_projection[1][2], frame.view_projection[2][2]));
    scene_lin_z = (p22_abs > 1.000001) ? ((p22_abs * near_p) / max(p22_abs - scene_z, 1e-6))
                                       : (near_p / max(1.0 - scene_z, 1e-6));
  }
  highp float thick = scene_lin_z - water_lin_z;
  return (thick > 0.01) ? clamp(thick, 0.02, 40.0) : fallback_d;
}

// Clean-room 1D coastal absorption LUT (waterTrackLightScenario t17 equivalent: Beer-Lambert depth gradient).
vec3 xb1_eval_water_depth_lut(float depth_m, vec3 deep_col, vec3 shallow_col) {
  vec3 absorb = exp(-max(depth_m, 0.0) * vec3(0.42, 0.13, 0.055));
  float t_d = clamp(depth_m / 18.0, 0.0, 1.0);
  vec3 c0 = max(shallow_col, vec3(0.06, 0.24, 0.28));
  vec3 c1 = mix(c0, vec3(0.025, 0.145, 0.205), 0.65);
  vec3 c2 = mix(deep_col, vec3(0.008, 0.048, 0.095), 0.55);
  vec3 c3 = max(deep_col * 0.72, vec3(0.002, 0.012, 0.032));
  vec3 lut_c = (t_d < 0.25)   ? mix(c0, c1, t_d * 4.0)
               : (t_d < 0.60) ? mix(c1, c2, (t_d - 0.25) / 0.35)
                              : mix(c2, c3, (t_d - 0.60) / 0.40);
  return mix(lut_c, lut_c * absorb + c0 * (absorb * 0.25), 0.45);
}

vec3 xb1_unpack_ts_normal(vec2 n_rg, vec3 t_hat, vec3 b_hat, vec3 n_geom, float scale) {
  vec2 nxy = (n_rg * 2.0 - 1.0) * scale;
  float nz = sqrt(max(1.0 - min(dot(nxy, nxy), 0.96), 0.04));
  return t_hat * nxy.x + b_hat * nxy.y + n_geom * nz;
}

vec4 eval_world_water_family(uint blend, uint flags, uint mat_idx, uint wmf, vec3 up, vec3 sun, vec3 view,
                             vec3 n_geom, highp float eye_dist, vec3 sun_col, vec3 sky_col, vec3 gnd_col,
                             float shadow_scale, highp vec2 uv0_dx_quad, highp vec2 uv0_dy_quad) {
    WorldMaterialGpu wmat = world_materials[mat_idx];
    highp float t_sec = frame.env_basis_x.w;
    highp vec2 wp = v_uv2;
    vec3 t_hat;
    if (abs(v_tangent.w) > 0.5) {
      vec3 tp = v_tangent.xyz - n_geom * dot(v_tangent.xyz, n_geom);
      t_hat = dot(tp, tp) > 1e-4 ? normalize(tp) : normalize(frame.env_basis_x.xyz);
    } else {
      vec3 t_x = normalize(frame.env_basis_x.xyz);
      vec3 t_proj = t_x - n_geom * dot(t_x, n_geom);
      t_hat = dot(t_proj, t_proj) > 1e-4 ? normalize(t_proj) : normalize(frame.env_basis_z.xyz);
    }
    vec3 b_hat = normalize(cross(n_geom, t_hat));

    bool has_wc = (wmf & kWmfHasWaterConst) != 0u;
    bool is_sea_anim = (wmat.meta.z & kWmfHiSeaAnim) != 0u;
    bool is_sea_foam = (wmat.meta.z & kWmfHiSeaAnimFoam) != 0u;
    bool is_fm3_ocean = (wmat.meta.z & kWmfHiFm3OceanAnim) != 0u;
    vec4 wc0 = has_wc ? vec4(wmat.c0) : vec4(1.0, 1.0, 0.85, 1.0);
    vec3 wc1 = has_wc ? vec3(wmat.c1.rgb) : (frame.mat_water_deep.w > 0.5 ? frame.mat_water_deep.rgb : vec3(0.002, 0.005, 0.008));
    vec4 wc2_v = has_wc ? vec4(wmat.c2) : vec4(frame.mat_water_deep.w > 0.5 ? frame.mat_water_shallow.rgb : vec3(0.045, 0.065, 0.070), 1.0);
    vec3 wc2 = wc2_v.rgb;
    highp vec4 wc3 = has_wc ? wmat.c3 : vec4(65.0, 0.10, 50.0, 0.010);
    highp vec4 wc4 = has_wc ? wmat.c4 : vec4(0.10, 30.0, 0.015, 0.10);

    highp float oc_fog_raw = (eye_dist - frame.fog_color.w) * frame.fog_params.x + frame.fog_params.y;
    float oc_fog = (is_fm3_ocean && frame.fog_params.w < -0.5)
                       ? clamp(max(float(oc_fog_raw), 0.0), 0.0, frame.fog_params.z)
                       : 0.0;
    bool has_authored_flow_uv = (length(uv0_dx_quad) + length(uv0_dy_quad)) > 1e-5;
    bool xb1_water_on = kWorldNextGen && frame.nextgen_flags.w >= 0.5 && !kMobileFast;
    vec3 nw = n_geom;
    float sea_foam = 0.0;
    float oc_nx_abs = 0.0;
    if (is_fm3_ocean) {
      // Retail FM3 OCEAN_ANIM_NORM_REFL_5.fxobj [1] PS: dual scrolling s1 NormalMapASampler
      // (vc360_8 in wc4, vc360_7 in wc3), averaged (n1+n2)-1, attenuated by vc360_7.x * (1 - fog).
      if ((flags & kFlagNormalMap) != 0u) {
        highp vec2 uv1 = (v_uv0 + (wc4.yz * 0.01) * t_sec) * wc4.w;
        highp vec2 uv2 = (v_uv0 + (wc3.yz * 0.01) * t_sec) * wc3.w;
        vec2 n1 = texture(normal_map, uv1).xy;
        vec2 n2 = texture(normal_map, uv2).xy;
        if (xb1_water_on) {
          // FH2 XB1 4-octave scrolling tangent-space normal sum on FM3 oceans.
          float sc = max(wc3.x * (1.0 - oc_fog), 0.15);
          highp vec2 uv3 = (v_uv0 + vec2(-2.2, 1.9) * (t_sec * 0.01)) * (max(abs(wc4.w), 1.0) * 1.9);
          highp vec2 uv4 = (v_uv0 + vec2(1.7, -2.9) * (t_sec * 0.01)) * (max(abs(wc3.w), 1.0) * 3.1);
          vec3 n_sum = xb1_unpack_ts_normal(n1, -t_hat, b_hat, n_geom, sc) +
                       xb1_unpack_ts_normal(n2, -t_hat, b_hat, n_geom, sc) +
                       xb1_unpack_ts_normal(texture(normal_map, uv3).xy, -t_hat, b_hat, n_geom, sc * 0.65) +
                       xb1_unpack_ts_normal(texture(normal_map, uv4).xy, -t_hat, b_hat, n_geom, sc * 0.45);
          nw = normalize(n_sum);
          oc_nx_abs = abs(dot(nw, b_hat));
        } else {
          vec2 n_avg = (n1 + n2) - vec2(1.0);
          vec2 n_sc = n_avg * (wc3.x * (1.0 - oc_fog));
          float nz2 = max(1.0 - dot(n_avg, n_avg), 0.0);
          float inv_len = inversesqrt(max(dot(n_sc, n_sc) + nz2, 1e-6));
          vec2 n_xy = n_sc * inv_len;
          float n_z = sqrt(nz2) * inv_len;
          oc_nx_abs = abs(n_xy.x);
          nw = normalize(-t_hat * n_xy.y + b_hat * n_xy.x + n_geom * n_z);
        }
      }
    } else if (is_sea_anim) {
      // Retail FH2 sea_anim_norm_grad_refl_2/3.fxobj: procedural world-XZ UVs (0.0005),
      // dual scrolling s1 NormalMapSampler modulated by s2 NoiseMapSampler (splat_map).
      highp vec2 uv_base = wp * 0.0005;
      highp vec2 wuv_a = uv_base * wc3.x + vec2(t_sec * wc3.z);
      highp vec2 wuv_b = uv_base * wc3.y + vec2(t_sec * wc3.w);
      highp vec2 nuv = uv_base * wc4.x;
      vec2 noise_s = ((flags & kFlagAuxSplat) != 0u) ? texture(splat_map, nuv).xy : vec2(1.0, 0.0);
      if ((flags & kFlagNormalMap) != 0u) {
        if (xb1_water_on) {
          // FH2 XB1 4-octave scrolling tangent-space wave normals on Mediterranean coastal sea (waterTrackLightScenario).
          float sea_sc = max(noise_s.x * wc0.w, 0.12);
          highp vec2 wuv_c = (uv_base + vec2(-2.2, 1.9) * (t_sec * 0.01)) * (max(abs(wc3.x), 1.0) * 1.9);
          highp vec2 wuv_d = (uv_base + vec2(1.7, -2.9) * (t_sec * 0.01)) * (max(abs(wc3.y), 1.0) * 3.1);
          vec3 ns0 = xb1_unpack_ts_normal(texture(normal_map, wuv_a).xy, t_hat, b_hat, n_geom, sea_sc);
          vec3 ns1 = xb1_unpack_ts_normal(texture(normal_map, wuv_b).xy, t_hat, b_hat, n_geom, sea_sc);
          vec3 ns2 = xb1_unpack_ts_normal(texture(normal_map, wuv_c).xy, t_hat, b_hat, n_geom, sea_sc * 0.70);
          vec3 ns3 = xb1_unpack_ts_normal(texture(normal_map, wuv_d).xy, t_hat, b_hat, n_geom, sea_sc * 0.45);
          nw = normalize(ns0 + ns1 + ns2 + ns3);
          float tilt2 = max(1.0 - dot(nw, n_geom) * dot(nw, n_geom), 0.0);
          if (is_sea_foam) sea_foam = clamp(20.0 * tilt2, 0.0, 1.0) * max(noise_s.y, 0.25);
        } else {
          vec2 nxy = (texture(normal_map, wuv_a).xy + texture(normal_map, wuv_b).xy) * 2.0 - 2.0;
          nxy *= (noise_s.x * wc0.w);
          float n_len2 = dot(nxy, nxy);
          float t_zn = sqrt(max(1.0 - min(n_len2, 0.96), 0.04));
          nw = normalize(t_hat * nxy.x + b_hat * nxy.y + n_geom * t_zn);
          if (is_sea_foam) sea_foam = clamp(20.0 * n_len2, 0.0, 1.0) * noise_s.y;
        }
      } else if (xb1_water_on) {
        // 4-octave analytic fallback when sea mesh has no normal map slot bound.
        highp float s0 = dot(wp, vec2(0.55, 0.22)) - t_sec * 1.10;
        highp float s1 = dot(wp, vec2(-0.38, 0.72)) - t_sec * 1.45;
        highp float s2 = dot(wp, vec2(1.15, -0.84)) - t_sec * 2.15;
        highp float s3 = dot(wp, vec2(-1.62, -1.10)) - t_sec * 2.85;
        vec2 g = vec2(0.06 * cos(s0) - 0.05 * cos(s1) + 0.03 * cos(s2) - 0.02 * cos(s3),
                      0.03 * cos(s0) + 0.06 * cos(s1) - 0.025 * cos(s2) - 0.02 * cos(s3));
        nw = normalize(n_geom + t_hat * g.x + b_hat * g.y);
      }
    } else if ((flags & kFlagNormalMap) != 0u) {
      highp vec2 wuv_a = has_authored_flow_uv ? (v_uv0 * wc3.z + t_sec * vec2(wc3.y, wc3.w))
                                              : (wp * 0.145 + t_sec * vec2(wc3.y, wc3.w));
      highp vec2 wuv_b = has_authored_flow_uv ? (v_uv0 * wc4.y + t_sec * vec2(wc4.x, wc4.z))
                                              : (wp * 0.090 + t_sec * vec2(wc4.x, wc4.z));
      vec2 na = texture(normal_map, wuv_a).xy;
      vec2 nb = ((wmf & kWmfWaterNormalB) != 0u) ? texture(layer_b, wuv_b).xy : texture(normal_map, wuv_b).xy;
      if (xb1_water_on) {
        // FH2 XB1 4-octave scrolling tangent-space wave normals (vel * 0.01 * time).
        float lk_sc = clamp(wc4.w, 0.08, 1.0);
        highp vec2 base_lk = has_authored_flow_uv ? v_uv0 : (wp * 0.145);
        highp vec2 wuv_c = (base_lk + vec2(-2.2, 1.9) * (t_sec * 0.01)) * 1.9;
        highp vec2 wuv_d = (base_lk + vec2(1.7, -2.9) * (t_sec * 0.01)) * 3.1;
        vec3 nl0 = xb1_unpack_ts_normal(na, -t_hat, b_hat, n_geom, lk_sc);
        vec3 nl1 = xb1_unpack_ts_normal(nb, -t_hat, b_hat, n_geom, lk_sc);
        vec3 nl2 = xb1_unpack_ts_normal(texture(normal_map, wuv_c).xy, -t_hat, b_hat, n_geom, lk_sc * 0.65);
        vec3 nl3 = xb1_unpack_ts_normal(texture(normal_map, wuv_d).xy, -t_hat, b_hat, n_geom, lk_sc * 0.45);
        nw = normalize(nl0 + nl1 + nl2 + nl3);
      } else {
        vec2 nm = water_overlay(na, nb);
        vec2 t_xy = 2.0 * nm - 1.0;
        float t_zn = sqrt(max(1.0 - dot(t_xy, t_xy), 0.0));
        vec3 n_ts = normalize(-t_hat * t_xy.x + b_hat * t_xy.y + n_geom * t_zn);
        nw = normalize(mix(n_geom, n_ts, clamp(wc4.w, 0.02, 1.0)));
      }
    } else {
      highp float s0 = dot(wp, vec2(0.82, 0.28)) - t_sec * 1.25;
      highp float s1 = dot(wp, vec2(-0.44, 1.18)) - t_sec * 1.65;
      vec2 grad = vec2(0.82 * cos(s0) * 0.08 - 0.44 * cos(s1) * 0.06,
                       0.28 * cos(s0) * 0.08 + 1.18 * cos(s1) * 0.06);
      nw = normalize(n_geom + (t_hat * grad.x + b_hat * grad.y));
    }

    float om_w = clamp(1.0 - abs(dot(view, nw)), 0.0, 1.0);
    float fresnel = is_sea_anim ? clamp(om_w * wc0.x, 0.0, 1.0) : clamp(wc0.y * om_w, 0.0, 1.0);
    vec3 r_dir = reflect(-view, nw);
    float r_up = dot(r_dir, up);
    if (r_up < 0.04) r_dir = normalize(r_dir + up * (0.04 - r_up));
    vec3 sky_refl = sanitize_hdr(sky_colour(r_dir, up, sun), 32.0);
    vec3 refl;
    if ((wmf & kWmfWaterCube) != 0u && wmat.meta.y > 0u) {
      refl = sanitize_hdr(sample_world_cubemap(wmat.meta.y, render_to_game_dir(r_dir), 0.0), 32.0);
    } else if (is_fm3_ocean && frame.shadow_far_bias.z > 0.5) {
      refl = sanitize_hdr(textureLod(environment, render_to_game_dir(r_dir), 0.0).rgb, 32.0);
    } else if (frame.shadow_far_bias.z > 0.5) {
      refl = max(sanitize_hdr(textureLod(environment, render_to_game_dir(r_dir), 0.25).rgb, 32.0), sky_refl * 0.54);
    } else {
      refl = sky_refl;
    }

    float sun_above = smoothstep(-0.04, 0.14, dot(up, sun));
    vec3 h_w = safe_half_vec(view, sun);
    highp float nh = clamp(dot(nw, h_w), 0.0, 1.0);
    float shade_w = (shadow_scale > 0.001) ? mix(1.0, sun_shadow_pcf(v_position, n_geom), shadow_scale) : 1.0;
    float xb1_depth_m = 0.0;
    if (xb1_water_on) {
      xb1_depth_m = xb1_eval_water_depth_m(v_position, eye_dist, v_colour.g);
      if (frame.nextgen_flags.y >= 0.5) {
        refl = xb1_clamp_shadowed_ibl(refl, shade_w, max(frame.nextgen_ibl_params.x, 0.05));
      }
      if (!kEnvProbe && fplus.depth_params.z > 0.0 && fplus.depth_params.w > 0.0) {
        // FH2 XB1 RealTimeWaterReflection (t63): screen-space water reflection perturbed by tangent wave normal.
        vec2 w_n_xy = vec2(dot(nw, t_hat), dot(nw, b_hat));
        highp vec2 ssr_uv = clamp(gl_FragCoord.xy * fplus.depth_params.zw + w_n_xy * 0.035, vec2(0.001), vec2(0.999));
        vec4 ssr_tap = textureLod(xb1_ssr_prefiltered, ssr_uv, 0.5);
        if (ssr_tap.a > 0.002 && (ssr_tap.r + ssr_tap.g + ssr_tap.b) > 1e-4) {
          float ssr_w = clamp(ssr_tap.a, 0.0, 0.85);
          refl = refl * (1.0 - ssr_w) + max(ssr_tap.rgb, vec3(0.0));
        }
      }
    }
    vec3 w_col;
    if (is_fm3_ocean) {
      // Retail FM3 OCEAN_ANIM_NORM_REFL_5.fxobj [1] PS:
      //   fres = sat(1 - sat(dot(nw, V)) * c360_2.w)
      //   body = mix(c360_1.rgb, c360_0.rgb, fres) + abs(n_xy.x) * (2.0 * COLOR0.a)
      //   lit  = body * mix(V2Lightmap1, V2Lightmap2, COLOR0.rgb) + cube * (fres * c360_2.x) + spec
      float oc_fres = xb1_water_on ? xb1_lagarde_fresnel(0.02037, 0.96, clamp(dot(nw, view), 0.0, 1.0))
                                   : clamp(1.0 - clamp(dot(nw, view), 0.0, 1.0) * wc2_v.w, 0.0, 1.0);
      vec3 fm3_dark = frame.track_dark_color.rgb;
      vec3 fm3_light = (frame.track_light_color.w > 0.5) ? frame.track_light_color.rgb : vec3(1.50);
      vec3 v2_lm = mix(fm3_dark, fm3_light, v_colour.rgb);
      vec3 oc_body = (xb1_water_on ? xb1_eval_water_depth_lut(xb1_depth_m, wc1, wc0.rgb) : mix(wc1, wc0.rgb, oc_fres)) +
                     vec3(oc_nx_abs * (2.0 * v_colour.a));
      vec3 oc_refl = refl * (oc_fres * wc2_v.x);
      float oc_fog_spec = clamp(1.0 - oc_fog * 8.0, 0.0, 1.0);
      float lm_dp = frame.fm3_road_spec2.z;
      float lm_lp = frame.fm3_road_spec2.w;
      float oc_lm_mask = (lm_lp > lm_dp + 1e-4) ? clamp((v_colour.r - lm_dp) / (lm_lp - lm_dp), 0.0, 1.0) : 1.0;
      float oc_spec_gain = max(wc2_v.y * oc_fres * oc_fog_spec * oc_lm_mask, 0.0);
      float oc_tg_w = (frame.fm3_sky_params.w > 0.5 && frame.fm3_sky_params.z > 0.001)
                          ? frame.fm3_sky_params.z
                          : ((frame.emissive_switch.z > 0.01) ? clamp(frame.emissive_switch.z, 0.0, 32.0) : 1.0);
      vec3 oc_spec = sun_col * float(safe_spec_pow_hp(nh, max(wc2_v.z, 1.0))) * (oc_spec_gain * oc_tg_w);
      w_col = oc_body * v2_lm + oc_refl + oc_spec;
    } else if (is_sea_anim) {
      // Retail FH2 sea_anim_norm_grad_refl_2/3.fxobj PS + unified Next-Gen 1D coastal depth LUT & Fresnel/SSR.
      vec3 env_tint = clamp((frame.ambient_color.rgb + sky_col) +
                            0.2 * clamp(dot(r_dir, sun), 0.0, 1.0) * (sun_col - sky_col),
                            vec3(0.0), vec3(1.0));
      float sea_fres = xb1_water_on ? xb1_lagarde_fresnel(0.02037, 0.96, clamp(dot(nw, view), 0.0, 1.0)) : fresnel;
      vec3 sea_depth_col = xb1_water_on ? xb1_eval_water_depth_lut(xb1_depth_m, wc1, wc2) : wc1;
      vec3 sea_base = is_sea_foam ? mix(sea_depth_col, vec3(1.0), sea_foam) : sea_depth_col;
      vec3 sea_refl = refl * env_tint * (wc0.y * sea_fres * (1.0 - sea_foam));
      highp float sea_spec_exp = max(wc0.z * 20.0, 1.0);
      vec3 sea_spec = sun_col * float(safe_spec_pow_hp(nh, sea_spec_exp)) * (0.2 * sea_fres) * shade_w * sun_above;
      w_col = env_tint * sea_base + sea_refl + sea_spec;
    } else {
      vec3 amb_w = 0.7 * sky_col + 0.3 * gnd_col;
      vec3 e_lit = clamp(amb_w + sun_col, vec3(0.0), vec3(1.0));
      vec3 c_body = mix(wc1, wc2, fresnel);
      if (xb1_water_on) {
        c_body = xb1_eval_water_depth_lut(xb1_depth_m, wc1, wc2);
        fresnel = xb1_lagarde_fresnel(0.02037, 0.96, clamp(dot(nw, view), 0.0, 1.0));
      }
      vec3 c_base = e_lit * (c_body + refl * (fresnel * clamp(wc0.z, 0.05, 4.0)));
      highp float spec_exp = clamp(wc3.x, 1.0, 128.0) * 20.0;
      vec3 spec_col = sun_col * float(safe_spec_pow_hp(nh, spec_exp)) * (0.2 * fresnel * max(wc0.w, 0.0) * 8.0) * shade_w * sun_above;
      w_col = c_base * clamp(wc0.x, 0.25, 3.0) + spec_col;
    }

    // Night vehicle headlight illumination & wave specular shimmer on water surfaces (WLD-15).
    int hl_cap_w = kMobileFast ? 4 : 24;
    int hl_count_w = min(int(headlights.count_night.x + 0.5), hl_cap_w);
    mediump float hl_night_w = headlights.count_night.y;
    if (!kEnvProbe && hl_count_w > 0 && hl_night_w > (kMobileFast ? 0.02 : 0.004) &&
        (!kMobileFast || eye_dist < 110.0)) {
      mediump vec3 hl_w_sum = vec3(0.0);
      for (int i = 0; i < hl_count_w; ++i) {
        highp vec3 origin = headlights.beams[i].origin_range.xyz;
        highp float range = headlights.beams[i].origin_range.w;
        highp vec3 to_p = v_position - origin;
        highp float d2 = dot(to_p, to_p);
        if (d2 >= range * range || d2 < 0.04) continue;
        highp vec3 bdir = headlights.beams[i].dir_power.xyz;
        if (dot(to_p, bdir) <= 0.15) continue;
        highp vec4 c = headlights.beams[i].proj * vec4(v_position, 1.0);
        if (c.w <= 0.05) continue;
        highp vec2 buv = c.xy / c.w * 0.5 + 0.5;
        if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) continue;
        vec4 ck = texture(headlight_cookie, buv);
        float pattern = max(max(ck.r, ck.g), ck.b) * max(ck.a, 0.25);
        highp float dist = sqrt(d2);
        float att = pow(clamp(1.0 - dist / range, 0.0, 1.0), 1.35);
        float edge = smoothstep(0.0, 0.08, buv.x) * (1.0 - smoothstep(0.92, 1.0, buv.x)) *
                     smoothstep(0.0, 0.08, buv.y) * (1.0 - smoothstep(0.92, 1.0, buv.y));
        vec3 l_w = vec3(-to_p / dist);
        float nl_hl = max(dot(nw, l_w), 0.0);
        float facing = smoothstep(-0.05, 0.02, dot(n_geom, l_w)) * mix(0.28, 1.0, nl_hl);
        vec3 h_hl = safe_half_vec(view, l_w);
        float spec_hl = float(safe_spec_pow(dot(nw, h_hl), 48.0)) * 0.65;
        vec3 beam_c = headlights.beams[i].color.rgb * (pattern * att * edge * headlights.beams[i].dir_power.w);
        hl_w_sum += beam_c * (vec3(0.08, 0.14, 0.15) * facing + vec3(spec_hl) * (0.35 + 0.65 * fresnel));
      }
      w_col += hl_w_sum * hl_night_w;
    }

    w_col *= draw.up.w;
    w_col = apply_haze(w_col, v_position, up, sun);
    vec3 w_enc = out_rgb(w_col);
    // Shoreline alpha: SEA_ANIM_2 uses c2.x..c2.y, SEA_ANIM_3 uses max(depth, 0.6)^2,
    // LAKE_* uses mix(COLOR0.g, 1.0, F) guarding UV-less default-white fallback meshes.
    bool is_fallback_water = !has_authored_flow_uv && v_colour.r > 0.995 && v_colour.g > 0.995 &&
                             v_colour.b > 0.995 && v_colour.a > 0.995;
    float base_opac = is_fallback_water ? 0.72 : clamp(v_colour.g, 0.0, 1.0);
    float wa;
    if (is_fm3_ocean) {
      wa = 1.0;
    } else if (is_sea_anim) {
      if (is_sea_foam) {
        float a_sea = clamp(max(base_opac, 0.6), 0.0, 1.0);
        wa = a_sea * a_sea;
      } else {
        wa = clamp(mix(wc2.x, wc2.y, clamp(base_opac, 0.0, 1.0)), 0.0, 1.0);
      }
    } else {
      wa = clamp(mix(base_opac, 1.0, fresnel), 0.0, 1.0);
    }
#ifndef OPAQUE_NO_DISCARD
    if (blend == kAlpha && wa < 0.004) discard;
#endif
    out_color = blend == kAlpha ? vec4(w_enc * wa, wa) : vec4(w_enc, 1.0);
  return blend == kAlpha ? vec4(w_enc * wa, wa) : vec4(w_enc, 1.0);
}
#endif
