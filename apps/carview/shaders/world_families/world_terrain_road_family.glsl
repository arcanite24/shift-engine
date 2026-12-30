// Retail FH1 terrain (H_BLND/H_VBLND), road (H_ROAD), building/prop (H_DIFF/H_INT),
// LED flipbook/countdown, unlit driving line, and additive waterfall family.

vec4 eval_world_anim_led(uint flags) {
  if (draw.tint.w < 0.0) {
    vec4 sk = texture(albedo, v_uv0 * draw.tint.xy);
    vec3 sky_rgb = sk.rgb;
    WorldMaterialGpu wmat_sky = world_materials[v_mat_id < 4096u ? v_mat_id : 0u];
    uint wmf_hi = wmat_sky.meta.z;
    if ((wmf_hi & kWmfHiFm4HdriLogLuv) != 0u) {
      // Retail FM4 HS_SKY_DIFF_HDRI_1 / HS_SKY_DIFF_HDRI_SHAD_1 PS[1] Christer Ericson LogLuv32 decode:
      // Yp = exp2((z * 255 + w - 127) * 0.5), Zp = Yp / y, Xp = Zp * x, RGB = M^-1 * (Zp, Xp, Yp).
      highp float log_exp = clamp((sk.z * 255.0 + sk.w - 127.0) * 0.5, -16.0, 16.0);
      highp float lum = exp2(log_exp);
      highp float zsum = lum / max(sk.y, 1e-4);
      highp vec3 zp_xp_yp = vec3(zsum, zsum * sk.x, lum);
      sky_rgb = max(vec3(dot(zp_xp_yp, vec3(0.3007, 6.0013, -1.3320)),
                         dot(zp_xp_yp, vec3(-1.0880, -2.7000, 3.1029)),
                         dot(zp_xp_yp, vec3(5.6268, -1.7995, -5.7720))),
                    vec3(0.0));
      float sky_sc = (frame.fm3_sky_params.w > 0.5) ? max(frame.fm3_sky_params.x, 0.0) : 1.0;
      sky_rgb *= sky_sc;
      if (wmat_sky.c0.w > 0.01) {
        // Retail HS_SKY_DIFF_HDRI_SHAD_1 (live Xenos HomeSpace03 Draw #524): car shadow floor c240 = 0.41.
        float sh_hdri = sun_shadow(v_position, vec3(0.0, 1.0, 0.0), false, false);
        sky_rgb *= mix(wmat_sky.c0.w, 1.0, sh_hdri);
      }
    } else if (((frame.fog_params.w < -0.5) || ((wmf_hi & kWmfHiFm4Circuit) != 0u)) && frame.fm3_sky_params.w > 0.5) {
      // Retail FM3/FM4 sky_diff_1.fxobj: Diffuse.rgb * (Diffuse.a * TimeGain.y + SkyScale.x).
      sky_rgb = sk.rgb * max(sk.a * frame.fm3_sky_params.y + frame.fm3_sky_params.x, 0.0);
    }
    return vec4(out_rgb(sky_rgb * draw.up.w), kLinearOut ? 0.0 : 1.0);
  }
    vec3 up_led = normalize(draw.up.xyz);
    vec3 sun_led = normalize(draw.sun.xyz);
    highp float t_led = max(frame.env_basis_x.w, 0.0);
    float mask_rep = clamp(draw.tint.z, 4.0, 128.0);
    highp vec2 anim_uv = v_uv0;
    float emissive_boost = 1.35;
    if (draw.tint.w < 1.5) {
      // Exact H_DIFF_COUNTDOWN_NOLIGHT_MASKED_1: c360_3=(8,6,8,0.96 s/row), c360_0.z=1.5.
      highp float t_cd = (frame.dyn_light_meta.w >= 0.0) ? frame.dyn_light_meta.w : t_led;
      highp float step_f = max(t_cd, 0.0) / 0.96;
      float row_f = min(floor(step_f), 7.0);
      anim_uv = vec2(v_uv0.x, fract(v_uv0.y + row_f * 0.125));
      emissive_boost = 1.50;
    } else {
      // Exact H_DIFF_FLIPBOOK_NOLIGHT_MASKED_1: c360_3=(1.0s, 8 cols, 2 rows, 1.0s end pause), c360_0.z=1.2.
      highp float t_cyc = mod(t_led, 17.0);
      float frame_f = min(15.0, floor(t_cyc));
      float col_f = mod(frame_f, 8.0);
      float row_f = floor(frame_f * 0.125);
      anim_uv = vec2(fract(v_uv0.x + col_f * 0.125), fract(v_uv0.y + row_f * 0.5));
      WorldMaterialGpu wmat = world_materials[v_mat_id];
      emissive_boost = (wmat.c0.z > 0.01) ? wmat.c0.z : 1.20;
    }
    vec3 led_rgb = texture(albedo, anim_uv).rgb;
    vec3 led_col = led_rgb * emissive_boost * draw.up.w;
    led_col = apply_haze(led_col, v_position, up_led, sun_led);
    if ((flags & kFlagVertexBlend) != 0u) {
      float mask_rows = (draw.tint.w < 1.5) ? 24.0 : 20.0;
      vec3 mask_rgb = texture(layer_b, v_uv0 * vec2(mask_rep, mask_rows)).rgb;
      led_col *= mask_rgb;
    }
    out_color = vec4(out_rgb(led_col), kLinearOut ? 0.0 : 1.0);
  return vec4(out_rgb(led_col), kLinearOut ? 0.0 : 1.0);
}

#ifndef OPAQUE_NO_DISCARD
vec4 eval_world_unlit_overlay(uint flags) {
    if (draw.params.w > 1.5) {
      // 1:1 Forza Horizon 1 3D driving/braking line:
      // Discrete forward-pointing arrowheads (no continuous underlay bar) with retail
      // green -> golden-yellow -> crimson braking-heat ramp.
      float t_lo = clamp((v_colour.r - 0.17255) / (0.75294 - 0.17255), 0.0, 1.0);
      float g_expected = 0.57647 + 0.06667 * t_lo;
      float t_hi = clamp((g_expected - v_colour.g) / (0.64314 - 0.15294), 0.0, 1.0);
      float u_heat = 0.5 * (t_lo + t_hi);

      vec3 srgb_green  = vec3(0.14, 0.72, 0.20);
      vec3 srgb_yellow = vec3(0.94, 0.80, 0.14);
      vec3 srgb_orange = vec3(0.96, 0.40, 0.08);
      vec3 srgb_red    = vec3(0.92, 0.12, 0.14);

      vec3 srgb_col = mix(srgb_green, srgb_yellow, smoothstep(0.00, 0.48, u_heat));
      srgb_col = mix(srgb_col, srgb_orange, smoothstep(0.46, 0.76, u_heat));
      srgb_col = mix(srgb_col, srgb_red,    smoothstep(0.72, 1.00, u_heat));

      const highp float kChevronPitch = 4.2;   // meters between successive retail FH1 arrowheads
      const highp float kChevronSweep = 1.65;  // forward arrowhead sweep matched to guest half-width
      highp float au = abs(v_uv0.x);
      highp float chev_s = v_uv0.y + au * kChevronSweep;
      highp float cell_u = chev_s / kChevronPitch;
      float phase = float(fract(cell_u));

      highp float aa_s = max(fwidth(cell_u), 0.014);
      float aa_u = float(max(fwidth(v_uv0.x), 0.016));

      float lat_ribbon = 1.0 - smoothstep(0.76 - aa_u, 0.96 + aa_u, au);
      float back_cut = 0.42 + au * 0.22;
      float back_edge = smoothstep(back_cut - aa_s, back_cut + aa_s, phase);
      float front_edge = 1.0 - smoothstep(0.86 - aa_s, 0.92 + aa_s, phase);
      float chev_raw = back_edge * front_edge;
      float far_filter = smoothstep(0.22, 0.52, aa_s);
      float chev_mask = mix(chev_raw, 0.36, far_filter);
      float chev = chev_mask * lat_ribbon;

      vec3 srgb_lit = mix(srgb_col, min(srgb_col + vec3(0.10, 0.10, 0.08), vec3(1.0)), 0.12 * chev);
      vec3 lin_col = pow(max(srgb_lit, vec3(0.0)), vec3(2.2));
      float night_k = clamp(frame.sky_color.w, 0.0, 1.0);
      float tod_gain = mix(1.32, 0.85, night_k);

      float brake_presence = mix(1.0, 1.18, smoothstep(0.45, 0.90, u_heat));
      float shape_a = clamp(chev * 0.64 * brake_presence, 0.0, 0.78);
      float a = shape_a * v_colour.a;
      vec3 encoded = a > 0.004 ? out_rgb(lin_col * draw.up.w * tod_gain) : vec3(0.0);
      return vec4(encoded * a, a);
    } else {
      vec4 tex_u = ((flags & kFlagTextured) != 0u) ? texture(albedo, v_uv0) : vec4(1.0);
      vec3 c = pow(v_colour.rgb, vec3(2.2)) * tex_u.rgb;
      vec3 encoded = out_rgb(c * draw.up.w);
      float a = v_colour.a * tex_u.a;
      return vec4(encoded * a, a);
    }

}
#endif

vec3 fm3_lin_to_srgb(vec3 c) { return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); }
vec3 fm3_srgb_to_lin(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }
vec3 fm3_to_eval(vec3 c) { return (frame.fog_params.w < -0.5) ? c : fm3_lin_to_srgb(c); }
vec3 fm3_from_eval(vec3 c) { return (frame.fog_params.w < -0.5) ? c : fm3_srgb_to_lin(c); }
vec3 fm3_to_eval(vec3 c, bool direct_eval) { return direct_eval ? c : fm3_lin_to_srgb(c); }
vec3 fm3_from_eval(vec3 c, bool direct_eval) { return direct_eval ? c : fm3_srgb_to_lin(c); }
vec3 fm3_overlay(vec3 b, vec3 d) {
  return mix(2.0 * b * d, 1.0 - 2.0 * (1.0 - b) * (1.0 - d), step(0.5, d));
}

vec4 eval_world_terrain_road_family(uint blend, uint flags, uint mat_idx, uvec4 wmeta, uint wmf, vec3 up, vec3 sun,
                                    vec3 view, vec3 n_geom, highp float eye_dist, vec3 sun_col, vec3 sky_col,
                                    vec3 gnd_col, float shadow_scale, highp vec3 dp1_quad, highp vec3 dp2_quad,
                                    highp vec2 uv0_dx_quad, highp vec2 uv0_dy_quad, highp float geom_spec_var,
                                    bool have_early_cutout, vec4 early_cutout_t, float early_a2c_alpha) {
  vec4 final_out = vec4(0.0);
  vec4 t;
  bool use_hex = false;
  float hex_blend = 0.0;
  HexTileSample hex_a;
  vec3 hex_w_a = vec3(1.0, 0.0, 0.0);
  HexTileSample hex_b;
  vec3 hex_w_b = vec3(1.0, 0.0, 0.0);
  highp vec2 uv_b_saved = v_uv0 * draw.tint.zw;
  float layer_b_w = 0.0;
  float layer_c_w = 0.0;
  float layer_a_luma = 0.0, layer_b_luma = 0.0, layer_c_luma = 0.0;
  uint wmf_hi = wmeta.z;
  bool is_fm4 = kWorldFm3Fm4 && ((wmf_hi & kWmfHiFm4Circuit) != 0u);
  bool fm3_srgb_rt = kWorldFm3Fm4 && (frame.fog_params.w < -0.5);
  bool is_fm3 = kWorldFm3Fm4 && (fm3_srgb_rt || is_fm4);
  bool fm3_direct = is_fm3;
  float road_spec_mod = 1.0;
  float road_noise_luma = -1.0;
  float fm3_road_alpha = 0.5;
  float fm3_skid_r = 0.0;
  float fm3_rdedg_mask = -1.0;
  float a2c_alpha = 1.0;
  if ((flags & kFlagTextured) != 0u) {
    // Retail FH1 uses authored .rmb.bin multi-layer tiling (no synthetic hex-tiling).
    const bool hex_global = false;
    highp vec2 uv_a = v_uv0 * draw.tint.xy;
    if (hex_global) {
      highp vec2 uv_a_dx = uv0_dx_quad * draw.tint.xy;
      highp vec2 uv_a_dy = uv0_dy_quad * draw.tint.xy;
      t = textureGrad(albedo, uv_a, uv_a_dx, uv_a_dy);
    } else {
#ifndef OPAQUE_NO_DISCARD
      t = (kWorldPassMode == 2 && have_early_cutout)
              ? early_cutout_t
              : (((flags & kFlagBillboard) != 0u) ? sample_albedo_clamp(uv_a) : texture(albedo, uv_a));
#else
      t = texture(albedo, uv_a);
#endif
    }
    layer_a_luma = dot(t.rgb, vec3(0.3333));
    if (kWorldPassMode != 2 && (flags & (kFlagVertexBlend | kFlagSplat)) != 0u) {
      highp vec2 uv_b = (((wmf_hi & kWmfHiSumoLayerBUv1) != 0u) ? v_uv1 : v_uv0) * draw.tint.zw;
      uv_b_saved = uv_b;
      if ((flags & kFlagSplat) != 0u) {
        if (is_fm3 && (wmf_hi & kWmfHiFm3RdedgBump4) != 0u) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          // Retail ui_rdedg_blnd_diff_spec_bump_4 / rdedg_blnd_diff_spec_bump_4.fxobj:
          // s0=Road (world.xz*c0.x), s1=Skids (TC2 via c4 remap), s2=Shoulder (TC0*c0.yz),
          // s3=BumpBlend (.ra at (TC1.x, TC1.y*c3.y), .g at world.xz*c3.z).
          bool fm3_unorm = fm3_direct;
          highp float r_sc = (abs(world_materials[mat_idx].c0.x) > 1e-4) ? world_materials[mat_idx].c0.x : 1.0;
          highp vec2 world_xz = v_tree_rel.xz;
          vec4 road_t = texture(albedo, world_xz * r_sc);
          fm3_road_alpha = road_t.a;
          vec4 sk = ((flags & kFlagSpecMap) != 0u) ? texture(spec_map, v_uv2 * world_materials[mat_idx].c4.xy + world_materials[mat_idx].c4.zw) : vec4(1.0, 1.0, 1.0, 0.0);
          float sk_ch = is_fm4 ? sk.g : sk.r;
          fm3_skid_r = clamp(fm3_unorm ? sk_ch : pow(max(sk_ch, 0.0), 1.0 / 2.2), 0.0, 1.0);
          float skid_a = clamp(sk.a, 0.0, 1.0);
          highp float bb_vy = (abs(world_materials[mat_idx].c3.y) > 1e-4) ? world_materials[mat_idx].c3.y : 1.0;
          highp float bb_gz = (abs(world_materials[mat_idx].c3.z) > 1e-4) ? world_materials[mat_idx].c3.z : 1.0;
          vec4 bb_ra = texture(splat_map, vec2(v_uv1.x, v_uv1.y * bb_vy));
          float bb_g_raw = texture(splat_map, world_xz * bb_gz).g;
          float bb_g = clamp(fm3_unorm ? bb_g_raw : pow(max(bb_g_raw, 0.0), 1.0 / 2.2), 0.0, 1.0);
          float mask = clamp(fm3_unorm ? bb_ra.r : pow(max(bb_ra.r, 0.0), 1.0 / 2.2), 0.0, 1.0);
          float bb_a = clamp(bb_ra.a, 0.0, 1.0);
          vec3 road_base = clamp(fm3_to_eval(road_t.rgb, fm3_direct) + world_materials[mat_idx].c1.rgb, vec3(0.0), vec3(1.0)) * bb_a * mix(1.0, bb_g, skid_a);
          vec3 road_m = road_base * (mask * mask * mask);
          vec3 road_skid = mix(road_m * world_materials[mat_idx].c2.rgb, road_m, fm3_skid_r);
          vec3 shldr_col = fm3_to_eval(b.rgb, fm3_direct) * bb_a;
          t.rgb = fm3_from_eval(mix(shldr_col, road_skid, mask), fm3_direct);
          layer_b_w = 1.0 - mask;
          fm3_rdedg_mask = mask;
        } else if (is_fm3 && (wmf_hi & kWmfHiFm3ShldrVclrMix3) != 0u) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          // Retail shldr_blnd_spec_vclr_mix_3.fxobj: Blend_A1 rotated by c0.z (rad),
          // mix_a = mix(A, A1, sp.b) * COLOR0.rgb + COLOR0.a * c1.rgb; out = mix(mix_a, B * c2.rgb, sp.r).
          vec4 sp = texture(splat_map, v_uv1);
          float ang = fract(world_materials[mat_idx].c0.z * 0.15915494 + 0.5) * 6.2831853 - 3.14159265;
          float ca = cos(ang), sa = sin(ang);
          highp vec2 uv_a1 = vec2(uv_a.x * ca - uv_a.y * sa, uv_a.x * sa + uv_a.y * ca);
          vec3 a1_rgb = ((flags & kFlagSpecMap) != 0u) ? texture(spec_map, uv_a1).rgb : texture(albedo, uv_a1).rgb;
          vec3 mix_a = mix(fm3_to_eval(t.rgb, fm3_direct), fm3_to_eval(a1_rgb, fm3_direct), clamp(sp.b, 0.0, 1.0)) * max(v_colour.rgb, vec3(0.0)) +
                       clamp(v_colour.a, 0.0, 1.0) * world_materials[mat_idx].c1.rgb;
          vec3 out_s = mix(mix_a, fm3_to_eval(b.rgb, fm3_direct) * world_materials[mat_idx].c2.rgb, clamp(sp.r, 0.0, 1.0));
          t.rgb = fm3_from_eval(out_s, fm3_direct);
          layer_b_w = clamp(sp.r, 0.0, 1.0);
        } else if (is_fm3 && (wmf_hi & kWmfHiFm3RdedgOvly3) != 0u) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          // Retail rdedg_ovly_blnd_diff_spec_3.fxobj (FM3 gamma-space UNORM):
          // base = mix(Blend_A, Blend_B, Blend_Value.a); albedo = overlay(base, Blend_Value.rgb).
          highp vec2 bv_sc = (abs(world_materials[mat_idx].c2.x) > 1e-4 && abs(world_materials[mat_idx].c2.y) > 1e-4) ? world_materials[mat_idx].c2.xy : vec2(1.0);
          vec4 bv = texture(splat_map, v_uv1 * bv_sc);
          layer_b_w = clamp(bv.a, 0.0, 1.0);
          t.rgb = fm3_overlay(mix(t.rgb, b.rgb, layer_b_w), bv.rgb);
          fm3_road_alpha = b.a;
        } else {
        vec4 sp = texture(splat_map, v_uv1);
        if (is_fm4 && (wmf_hi & kWmfHiFm4ShldrDeposit5) != 0u) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          vec3 base_ab = t.rgb;
          if ((wmf & kWmfSplatGreen) != 0u) {
            float bv_w = clamp(texture(splat_map, v_uv2 * world_materials[mat_idx].c4.xy + world_materials[mat_idx].c4.zw).g, 0.0, 1.0);
            base_ab = mix(t.rgb, b.rgb, bv_w);
            layer_b_w = bv_w;
          }
          if ((flags & kFlagLayerC) != 0u) {
            highp vec2 tc = unpackHalf2x16(floatBitsToUint(draw.params.w));
            if (abs(tc.x) < 1e-4) tc.x = 1.0;
            if (abs(tc.y) < 1e-4) tc.y = 1.0;
            vec4 dep = texture(layer_c, v_uv1 * tc);
            highp vec2 hm_sc = (abs(world_materials[mat_idx].c3.x) > 1e-4 && abs(world_materials[mat_idx].c3.y) > 1e-4) ? world_materials[mat_idx].c3.xy : vec2(1.0);
            float h_m = ((flags & kFlagSpecMap) != 0u) ? texture(spec_map, v_uv0 * hm_sc).g : 0.0;
            float sharp = max(world_materials[mat_idx].c0.w, 0.01);
            float dep_w = 1.0 / (1.0 + exp2(clamp(-sharp * (v_colour.a - h_m), -32.0, 32.0)));
            base_ab = mix(base_ab, dep.rgb, dep_w);
            layer_c_w = dep_w;
          }
          float gain = (world_materials[mat_idx].c0.x > 1e-4) ? world_materials[mat_idx].c0.x : 1.0;
          t.rgb = base_ab * max(v_colour.rgb, vec3(0.0)) * gain;
        } else if (is_fm4 && (wmf_hi & kWmfHiFm4ShldrSpec6) != 0u) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          float bv_w = clamp(sp.g, 0.0, 1.0);
          vec3 base_ab = mix(t.rgb, b.rgb, bv_w);
          vec3 sk_m = ((flags & kFlagSpecMap) != 0u) ? texture(spec_map, v_uv1).rgb : vec3(1.0);
          t.rgb = mix(base_ab * world_materials[mat_idx].c0.rgb, base_ab, sk_m) * max(v_colour.rgb, vec3(0.0));
          layer_b_w = bv_w;
        } else if (is_fm4 && (wmf_hi & kWmfHiFm4TerrVclrMul) != 0u) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          float bv_w = ((wmf_hi & kWmfHiSumoLayerBUv1) != 0u)
                           ? clamp(texture(splat_map, v_uv2 * world_materials[mat_idx].c4.xy + world_materials[mat_idx].c4.zw).g, 0.0, 1.0)
                           : clamp(sp.g, 0.0, 1.0);
          float c1z = (world_materials[mat_idx].c1.z > 1e-4) ? world_materials[mat_idx].c1.z : 1.0;
          t.rgb = (mix(t.rgb * world_materials[mat_idx].c0.rgb, b.rgb * world_materials[mat_idx].c2.rgb, bv_w) * max(v_colour.rgb, vec3(0.0)) +
                   clamp(v_colour.a, 0.0, 1.0) * world_materials[mat_idx].c3.rgb) * c1z;
          layer_b_w = bv_w;
        } else if (is_fm3 && (wmf & kWmfFm3TerrVclr) != 0u) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          vec3 ba = t.rgb * max(v_colour.rgb, vec3(0.0));
          vec3 bb = mix(b.rgb, b.rgb * world_materials[mat_idx].c2.rgb, clamp(v_colour.a, 0.0, 1.0));
          vec4 sp_eff = (is_fm4 && ((wmf_hi & kWmfHiSumoLayerBUv1) != 0u))
                            ? texture(splat_map, v_uv2 * world_materials[mat_idx].c4.xy + world_materials[mat_idx].c4.zw)
                            : sp;
          vec3 sp_w = ((wmf & kWmfSplatGreen) != 0u) ? vec3(sp_eff.g) : sp_eff.rgb;
          t.rgb = mix(ba, bb, clamp(sp_w, vec3(0.0), vec3(1.0)));
          layer_b_w = clamp(sp_w.r, 0.0, 1.0);
        } else if (is_fm3 && (wmf & kWmfFm3TerrBlend) != 0u && (wmf & kWmfSplatGreen) != 0u) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          vec3 base_ab = mix(t.rgb, b.rgb, clamp(sp.g, 0.0, 1.0));
          if ((flags & kFlagLayerC) != 0u) {
            highp vec2 tc = unpackHalf2x16(floatBitsToUint(draw.params.w));
            if (abs(tc.x) < 1e-4) tc.x = draw.tint.z;
            if (abs(tc.y) < 1e-4) tc.y = draw.tint.w;
            base_ab = mix(base_ab, texture(layer_c, v_uv0 * tc).rgb, clamp(sp.b, 0.0, 1.0));
          }
          t.rgb = base_ab * sp.r * world_materials[mat_idx].c0.rgb;
          layer_b_w = clamp(sp.g, 0.0, 1.0);
        } else if (is_fm3 && (wmf & kWmfFm3TerrBlend) != 0u) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          t.rgb = mix(t.rgb * world_materials[mat_idx].c0.rgb, b.rgb, clamp(sp.rgb, vec3(0.0), vec3(1.0)));
          layer_b_w = clamp(sp.r, 0.0, 1.0);
        } else {
          layer_b_w = clamp(((wmf & kWmfSplatGreen) != 0u) ? sp.g : sp.r, 0.0, 1.0);
          if (layer_b_w > 0.001) {
            vec4 b = texture(layer_b, uv_b);
            layer_b_luma = dot(b.rgb, vec3(0.3333));
            t = mix(t, b, layer_b_w);
          }
          if ((flags & kFlagLayerC) != 0u && sp.g > 0.001) {
            highp vec2 tc = unpackHalf2x16(floatBitsToUint(draw.params.w));
            if (abs(tc.x) < 1e-4) tc.x = draw.tint.z;
            if (abs(tc.y) < 1e-4) tc.y = draw.tint.w;
            vec4 c = texture(layer_c, v_uv0 * tc);
            layer_c_luma = dot(c.rgb, vec3(0.3333));
            float wc = clamp(sp.g * c.a, 0.0, 1.0);
            layer_c_w = wc;
            t = mix(t, c, wc);
          }
        }
        }
      } else if (is_fm4 && (wmf_hi & kWmfHiFm4ShldrMul2) != 0u) {
        vec4 b = texture(layer_b, uv_b);
        layer_b_luma = dot(b.rgb, vec3(0.3333));
        t.rgb = t.rgb * b.rgb * max(world_materials[mat_idx].c0.z, 0.0);
        layer_b_w = 0.5;
      } else {
        vec2 rn_rg = vec2(0.5);
        bool has_road_noise = false;
        if (!kEnvProbe && (!kMobileFast || eye_dist < 50.0) && (flags & kFlagRoad) != 0u &&
            (flags & kFlagAuxSplat) != 0u && (wmf & kWmfRoadNoise) != 0u) {
          highp vec2 noise_tile = ((wmf & kWmfHasRoadC4) != 0u) ? world_materials[mat_idx].c1.zw : vec2(0.5);
          vec4 rn_s = texture(splat_map, v_uv0 * noise_tile);
          rn_rg = rn_s.rg;
          road_noise_luma = dot(rn_s.rgb, vec3(0.299, 0.587, 0.114));
          has_road_noise = true;
        }
        if ((wmf & kWmfHasRoadC4) != 0u) {
          vec4 rc4 = world_materials[mat_idx].c4;
          float n_term_b = has_road_noise ? (rc4.y * (rn_rg.r - 0.5)) : 0.0;
          layer_b_w = clamp(0.5 + rc4.x * (v_colour.r - 0.5) + n_term_b, 0.0, 1.0);
        } else {
          float raw_b = clamp(v_colour.r, 0.0, 1.0);
          float noise_edge = has_road_noise ? ((road_noise_luma - 0.5) * 1.15) : 0.0;
          float edge_mask_b = smoothstep(0.0, 0.08, raw_b) * (1.0 - smoothstep(0.92, 1.0, raw_b));
          float sharp_b = has_road_noise ? clamp(0.5 + (raw_b - 0.5) * 2.4 + noise_edge, 0.0, 1.0) : raw_b;
          layer_b_w = mix(raw_b, sharp_b, edge_mask_b);
        }
        if (layer_b_w > 0.001) {
          vec4 b = texture(layer_b, uv_b);
          layer_b_luma = dot(b.rgb, vec3(0.3333));
          t = mix(t, b, layer_b_w);
        }
        if ((flags & kFlagLayerC) != 0u) {
          if ((wmf & kWmfHasRoadC4) != 0u) {
            vec4 rc4 = world_materials[mat_idx].c4;
            float n_term_c = has_road_noise ? (rc4.w * (rn_rg.g - 0.5)) : 0.0;
            layer_c_w = clamp(0.5 + rc4.z * (v_colour.g - 0.5) + n_term_c, 0.0, 1.0);
          } else {
            float raw_c = clamp(v_colour.g, 0.0, 1.0);
            float noise_edge = has_road_noise ? ((road_noise_luma - 0.5) * 1.15) : 0.0;
            float edge_mask_c = smoothstep(0.0, 0.08, raw_c) * (1.0 - smoothstep(0.92, 1.0, raw_c));
            float sharp_c = has_road_noise ? clamp(0.5 + (raw_c - 0.5) * 2.4 + noise_edge, 0.0, 1.0) : raw_c;
            layer_c_w = mix(raw_c, sharp_c, edge_mask_c);
          }
          if (layer_c_w > 0.001) {
            highp vec2 tc = unpackHalf2x16(floatBitsToUint(draw.params.w));
            if (abs(tc.x) < 1e-4) tc.x = draw.tint.z;
            if (abs(tc.y) < 1e-4) tc.y = draw.tint.w;
            highp vec2 uv_c = (((wmf_hi & kWmfHiSumoLayerCUv1) != 0u) ? v_uv1 : v_uv0) * tc;
            vec4 c = texture(layer_c, uv_c);
            layer_c_luma = dot(c.rgb, vec3(0.3333));
            if ((wmf & kWmfVblndOvly) != 0u) layer_c_w *= c.a;
            t = mix(t, c, layer_c_w);
          }
        }
      }
    }
    if (kWorldPassMode != 2 && !kEnvProbe && (flags & kFlagRoad) != 0u) {
      if ((flags & kFlagAuxSplat) != 0u && (wmf & kWmfRoadNoise) != 0u && ((wmf_hi & kWmfHiSumoVblnd3) == 0u) &&
          (!kMobileFast || eye_dist < 50.0)) {
        highp vec2 noise_tile = ((wmf & kWmfHasRoadC4) != 0u) ? world_materials[mat_idx].c1.zw : vec2(0.5);
        float rn_spec = (road_noise_luma >= 0.0)
                            ? road_noise_luma
                            : dot(texture(splat_map, v_uv0 * noise_tile).rgb, vec3(0.299, 0.587, 0.114));
        road_spec_mod *= mix(0.88, 1.12, rn_spec);
      }
      if (((wmf & (kWmfRoadModulate | kWmfFm3RoadModulate)) != 0u) && (is_fm3 || !kMobileFast || eye_dist < 85.0)) {
        fm3_road_alpha = t.a;
        if ((wmf & kWmfRoadModulate) != 0u) {
          if ((wmf_hi & kWmfHiSumoModulate2x) != 0u) {
            // Retail FH2 H_VBLND3_*_MODULATE_*_SUMO / H_VBLND3_112_NORM_MOD_1_2_R_AO_LM_SUMO:
            // mod_factor = (2.0 * Modulate.rgb - 1.0) * COLOR0.a + 1.0, applied to albedo & road specular.
            highp vec2 mod_uv = (((wmf_hi & kWmfHiSumoModUv1) != 0u) ? v_uv1 : v_uv0) * world_materials[mat_idx].c2.xy;
            vec3 r_mod = texture(spec_map, mod_uv).rgb;
            float mod_w = clamp(v_colour.a, 0.0, 1.0);
            vec3 mod_factor = max((2.0 * r_mod - 1.0) * mod_w + 1.0, vec3(0.0));
            t.rgb *= mod_factor;
            road_spec_mod *= mod_factor.g;
          } else {
            vec3 r_mod = texture(spec_map, v_uv1 * world_materials[mat_idx].c2.xy).rgb;
            float mod_w = clamp(v_colour.b, 0.0, 1.0);
            t.rgb *= mix(vec3(1.0), r_mod, mod_w);
            road_spec_mod *= mix(1.0, r_mod.g, mod_w);
          }
        } else if (is_fm3 && (wmf & kWmfFm3Shldr4ClrMask) != 0u) {
          // Retail shldr_4clr_blnd_mask_2.fxobj: evaluate in gamma constant space;
          // base = sat(mask * c2.rgb + Diff_Spec.rgb); albedo = mix(base * c0.rgb, base + c4.rgb, Blend_Value.rgb).
          highp vec2 pm_sc = (abs(world_materials[mat_idx].c3.x) > 1e-4 && abs(world_materials[mat_idx].c3.y) > 1e-4) ? world_materials[mat_idx].c3.xy : vec2(1.0);
          vec2 pm = texture(spec_map, v_uv1 * pm_sc).rg;
          float mask_w = (abs(world_materials[mat_idx].c1.y) < 1e-4) ? pm.r : pm.g;
          vec3 base_s = clamp(mask_w * world_materials[mat_idx].c2.rgb + fm3_to_eval(t.rgb, fm3_direct), vec3(0.0), vec3(1.0));
          vec3 bv_s = vec3(1.0);
          if ((flags & kFlagAuxSplat) != 0u) {
            highp vec2 bv_sc = (abs(world_materials[mat_idx].c5.z) > 1e-4 && abs(world_materials[mat_idx].c5.w) > 1e-4) ? world_materials[mat_idx].c5.zw : vec2(1.0);
            highp vec2 bv_uv = v_uv2 * bv_sc + world_materials[mat_idx].c3.zw;
            bv_s = clamp(fm3_to_eval(texture(splat_map, bv_uv).rgb, fm3_direct), vec3(0.0), vec3(1.0));
            fm3_skid_r = bv_s.r;
          }
          vec3 out_s = mix(base_s * world_materials[mat_idx].c0.rgb, max(base_s + world_materials[mat_idx].c4.rgb, vec3(0.0)), bv_s);
          t.rgb = fm3_from_eval(out_s, fm3_direct);
        } else if (is_fm3 && (wmf & kWmfFm3RoadDiffSpec3) != 0u) {
          // Retail FM3/FM4 road_blnd_diff_spec_3 / road_blnd_diff_localspec_3 / road_blnd_diff_spec_trilin_3:
          // FM4 samples Skids at remapped TC2 (v_uv2*c4.xy+c4.zw), BumpBlend.a at (TC1.x, TC1.y*c0.y),
          // and BumpBlend.g at fract(world.xz*c0.z) -> road_base * bb_a * mix(1.0, bb_g, skid_a).
          vec4 r_skid = is_fm4 ? texture(spec_map, v_uv2 * world_materials[mat_idx].c4.xy + world_materials[mat_idx].c4.zw) : texture(spec_map, v_uv1);
          bool fm3_unorm = fm3_direct;
          float skid_ch = is_fm4 ? r_skid.g : r_skid.r;
          fm3_skid_r = clamp(fm3_unorm ? skid_ch : pow(max(skid_ch, 0.0), 1.0 / 2.2), 0.0, 1.0);
          float skid_a = clamp(r_skid.a, 0.0, 1.0);
          vec3 road_base = clamp(fm3_to_eval(t.rgb, fm3_direct) + world_materials[mat_idx].c1.rgb, vec3(0.0), vec3(1.0));
          if ((flags & kFlagAuxSplat) != 0u) {
            highp vec2 world_xz = v_uv0 * 0.8;
            highp float bb_sc_y = (abs(world_materials[mat_idx].c0.y) > 1e-4) ? world_materials[mat_idx].c0.y : 1.0;
            highp float bb_sc_z = (abs(world_materials[mat_idx].c0.z) > 1e-4) ? world_materials[mat_idx].c0.z : 1.0;
            if (is_fm4) {
              float bb_a = clamp(texture(splat_map, vec2(v_uv1.x, v_uv1.y * bb_sc_y)).a, 0.0, 1.0);
              float bb_g = clamp(texture(splat_map, fract(world_xz * bb_sc_z)).g, 0.0, 1.0);
              road_base *= bb_a * mix(1.0, bb_g, skid_a);
            } else if (world_materials[mat_idx].c4.x > 0.5) {
              highp float bb_sc_w = (abs(world_materials[mat_idx].c0.w) > 1e-4) ? world_materials[mat_idx].c0.w : bb_sc_z;
              float bb_a = clamp(texture(splat_map, world_xz * bb_sc_z).a, 0.0, 1.0);
              float bb_g_raw = texture(splat_map, world_xz * bb_sc_w).g;
              float bb_g = clamp(fm3_unorm ? bb_g_raw : pow(max(bb_g_raw, 0.0), 1.0 / 2.2), 0.0, 1.0);
              road_base *= bb_a * mix(1.0, bb_g, skid_a);
            } else {
              float bb_a = clamp(texture(splat_map, world_xz * bb_sc_y).a, 0.0, 1.0);
              vec4 bb_b = texture(splat_map, world_xz * bb_sc_z);
              float bb_g = clamp(fm3_unorm ? bb_b.g : pow(max(bb_b.g, 0.0), 1.0 / 2.2), 0.0, 1.0);
              road_base *= (1.0 - (1.0 - bb_a) * skid_a) * (1.0 - (1.0 - bb_g) * skid_a);
            }
          }
          vec3 out_s = mix(road_base * world_materials[mat_idx].c2.rgb, road_base, fm3_skid_r);
          t.rgb = fm3_from_eval(out_s, fm3_direct);
        } else if (is_fm3 && (wmf_hi & kWmfHiFm3RdlineBlnd) != 0u) {
          // Retail RDLINE_BLND_DIFF_OPAC_2 / RDLINE_BLND_SPEC_OPAC_3:
          // albedo = mix(c0.rgb, s0.rgb, s1.r) * c1.z; oC0.w = s0.a; s1 UV scaled by c2.xy.
          highp vec2 al_sc = (abs(world_materials[mat_idx].c2.x) > 1e-4 && abs(world_materials[mat_idx].c2.y) > 1e-4) ? world_materials[mat_idx].c2.xy : vec2(1.0);
          float wear = clamp(texture(spec_map, v_uv1 * al_sc).r, 0.0, 1.0);
          float c1_gain = (world_materials[mat_idx].c1.z > 1e-4) ? world_materials[mat_idx].c1.z : 1.0;
          vec3 out_s = mix(world_materials[mat_idx].c0.rgb, fm3_to_eval(t.rgb, fm3_direct), wear) * c1_gain;
          t.rgb = fm3_from_eval(out_s, fm3_direct);
        } else if (is_fm3 && (wmf_hi & kWmfHiFm3RdedgLow3) != 0u) {
          // Retail rdedg_blnd_diff_spec_low_3.fxobj (Fujimi shoulders):
          // s0=Blend_A (world.xz*c1.x), s1=Blend_B (TC0*c1.yz), s2=Blend_Value (TC2 via c4 remap);
          // albedo = mix(Blend_A + c0.rgb, Blend_B * c2.rgb, Blend_Value.r).
          highp vec2 b_sc = (abs(world_materials[mat_idx].c1.y) > 1e-4 && abs(world_materials[mat_idx].c1.z) > 1e-4) ? world_materials[mat_idx].c1.yz : vec2(1.0);
          vec3 b_col = fm3_to_eval(texture(spec_map, v_uv1 * b_sc).rgb, fm3_direct);
          float bv_r = 0.0;
          if ((flags & kFlagAuxSplat) != 0u) {
            bv_r = clamp(texture(splat_map, v_uv2 * world_materials[mat_idx].c4.xy + world_materials[mat_idx].c4.zw).r, 0.0, 1.0);
          }
          vec3 a_col = clamp(fm3_to_eval(t.rgb, fm3_direct) + world_materials[mat_idx].c0.rgb, vec3(0.0), vec3(1.0));
          t.rgb = fm3_from_eval(mix(a_col, b_col * world_materials[mat_idx].c2.rgb, bv_r), fm3_direct);
        } else if (is_fm3 && (wmf_hi & kWmfHiFm3RoadOvly2) != 0u) {
          // Retail road_diff_spec_ovly_2 / road_diff_spec_ovly_blur_detailscale_2 / shldr_diff_spec_ovly_vendor_2:
          // Photoshop Overlay(base, blend); c1.z > 0.5 swaps operands for SHLDR_DIFF_SPEC_OVLY_VENDOR_2.
          highp vec2 ov_sc = (abs(world_materials[mat_idx].c1.x) > 1e-4 && abs(world_materials[mat_idx].c1.y) > 1e-4) ? world_materials[mat_idx].c1.xy : vec2(1.0);
          vec3 s1_rgb = texture(spec_map, v_uv1 * ov_sc).rgb;
          if (world_materials[mat_idx].c1.w > 0.5) fm3_skid_r = clamp(s1_rgb.r, 0.0, 1.0);
          bool swap_ov = (world_materials[mat_idx].c1.z > 0.5);
          t.rgb = fm3_overlay(swap_ov ? s1_rgb : t.rgb, swap_ov ? t.rgb : s1_rgb);
        } else if (is_fm3) {
          // Retail road_blnd_2.fxobj: FM4 uses scalar Blend_Value.y in linear space; FM3 uses .rgb.
          highp vec2 bv_sc = (abs(world_materials[mat_idx].c1.y) > 1e-4 && abs(world_materials[mat_idx].c1.z) > 1e-4) ? world_materials[mat_idx].c1.yz : vec2(1.0);
          vec3 bv_tex = texture(spec_map, v_uv1 * bv_sc).rgb;
          vec3 r_bv = is_fm4 ? vec3(clamp(bv_tex.g, 0.0, 1.0)) : clamp(fm3_to_eval(bv_tex, fm3_direct), vec3(0.0), vec3(1.0));
          fm3_skid_r = r_bv.r;
          vec3 t_s = fm3_to_eval(t.rgb, fm3_direct);
          vec3 out_s = mix(t_s * world_materials[mat_idx].c0.rgb, clamp(t_s + world_materials[mat_idx].c2.rgb, vec3(0.0), vec3(1.0)), r_bv);
          t.rgb = fm3_from_eval(out_s, fm3_direct);
        } else {
          vec3 r_mod = texture(spec_map, v_uv1).rgb;
          t.rgb *= clamp(mix(vec3(0.72), vec3(1.24), r_mod), vec3(0.66), vec3(1.28));
          road_spec_mod *= mix(0.82, 1.18, dot(r_mod, vec3(0.3333)));
        }
      }
      if (is_fm4 && (wmf_hi & kWmfHiFm4RoadVclr1) != 0u) {
        // Retail FM4 ROAD_VCLR_1.fxobj: Road(world.xz * c1.x) * COLOR0.rgb + c0.rgb.
        t.rgb = max(t.rgb * max(v_colour.rgb, vec3(0.0)) + world_materials[mat_idx].c0.rgb, vec3(0.0));
      }
      if (is_fm3 && (wmf_hi & kWmfHiFm3ShldrDiffSpec1) != 0u) {
        // Retail shldr_diff_spec_1.fxobj: albedo = Diffuse.rgb * c0.z.
        t.rgb = fm3_from_eval(fm3_to_eval(t.rgb, fm3_direct) * world_materials[mat_idx].c0.z, fm3_direct);
      }
    }
    if (is_fm4 && (wmf_hi & kWmfHiFm4TintC0C1z) != 0u) {
      // Retail FM4 DIFF_SPEC_TINT_1 / DIFF_SPEC_TINT_VLIT_1: Diffuse(TC0 * c1.xy) * c0.rgb * c1.z.
      t.rgb *= world_materials[mat_idx].c0.rgb * max(world_materials[mat_idx].c1.z, 0.0);
    }
    if (kWorldPassMode != 2 && is_fm3 && (wmf & kWmfFm3BarrOvrly) != 0u && (flags & kFlagSpecMap) != 0u) {
      // Retail diff_spec_ovly_2.fxobj (with LightMap): Photoshop Overlay(Overlay_s0, Diffuse_s1) in gamma space;
      // retail barr_shad_diff_spec_ovrly_nolm_1.fxobj (noLM): multiplicative Skid_Texture * Diffuse_Texture.
      highp vec2 ov_sc = (abs(world_materials[mat_idx].c0.x) > 1e-4 && abs(world_materials[mat_idx].c0.y) > 1e-4) ? world_materials[mat_idx].c0.xy : vec2(1.0);
      vec3 ov_tex = texture(spec_map, v_uv1 * ov_sc).rgb;
      t.rgb = ((flags & kFlagLightMap) != 0u)
                  ? (is_fm4 ? fm3_overlay(ov_tex, t.rgb)
                            : fm3_from_eval(fm3_overlay(fm3_to_eval(ov_tex), fm3_to_eval(t.rgb))))
                  : (t.rgb * ov_tex);
    }
    if ((flags & kFlagVertexLit) != 0u) {
      if (is_fm3) {
        // Retail tree_diff_opac_vclr_2_2sd.fxobj multiplies albedo linearly by COLOR0.rgb;
        // *_NOLM_VCLR* & barr_shad_diff_spec_nolm_1 use COLOR0.rgb as the V2Lightmap lerp factor below.
        if ((flags & kFlagLightMap) != 0u) t.rgb *= max(v_colour.rgb, vec3(0.0));
      } else if ((flags & kFlagRoad) != 0u) {
        vec3 paint_lin = max(v_colour.rgb, vec3(0.0));
        float p_lum = dot(paint_lin, vec3(0.299, 0.587, 0.114));
        vec3 paint_soft = mix(vec3(p_lum), paint_lin, 0.72);
        float tex_l = dot(t.rgb, vec3(0.299, 0.587, 0.114));
        float grain = clamp(tex_l * 2.4 + 0.42, 0.55, 1.38);
        t.rgb = mix(t.rgb * 1.15, paint_soft * grain * 1.05, 0.82);
      } else {
        vec3 vc = max(v_colour.rgb, vec3(0.0));
        t.rgb *= (blend == kCoverage) ? clamp(pow(vc, vec3(0.95)) * 1.20, vec3(0.0), vec3(1.18))
                                      : (kMobileFast ? (vc * vc) : pow(vc, vec3(2.2)));
      }
    }
  } else if ((flags & kFlagVertexLit) != 0u) {
    vec3 vc = max(v_colour.rgb, vec3(0.0));
    t = vec4((is_fm3 ? vec3(1.0) : (kMobileFast ? (vc * vc) : pow(vc, vec3(2.2)))) * draw.tint.rgb, v_colour.a);
  } else {
    t = vec4(draw.tint.rgb, 1.0);
  }
#ifndef OPAQUE_NO_DISCARD
  // Additive world effects: ADD_DIFF_OPAC_RGBA waterfalls/foam (tagged kFlagVertexBlend) scroll
  // vertically and react to TOD sky/sun light, while DIFF_GLOW_* glow cards stay static & unlit.
  // Additive blending (SRC + DST) attenuates by fog transmittance only—never adds in-scattered fog.
  if ((kWorldPassMode == 3 || kWorldPassMode == 5) && blend == kAdditive) {
    vec4 add_col = t;
    bool is_lit_beam = (draw.params.w > 1.5);
    float add_alpha = ((flags & kFlagTextured) != 0u) ? (add_col.a * v_colour.a)
                                                      : (is_lit_beam ? add_col.a : (add_col.a * 1.85));
    if (is_lit_beam) {
      // Retail animated .pgeo additive light beam (blend SRC_ALPHA, ONE in sqrt space):
      // 2-sided crossed beam planes use abs(dot(N, sunDir)) so back-facing cone planes stay lit,
      // and sqrt-space cross-term uses actual sky background sqrt(sky_col) (not hardcoded 0.32).
      vec3 beam_lit = frame.ambient_color.rgb + abs(dot(n_geom, sun)) * sun_col;
      add_alpha *= clamp((float(eye_dist) - 2.0) * 0.25, 0.0, 1.0);
      vec3 beam_raw = max(add_col.rgb * beam_lit, vec3(0.0));
      vec3 beam_sqrt = sqrt(beam_raw);
      vec3 dst_sqrt = sqrt(max(sky_col, vec3(0.005)));
      add_col.rgb = kLinearOut ? (beam_sqrt * (2.0 * dst_sqrt + add_alpha * beam_sqrt)) : beam_raw;
    } else if ((flags & kFlagTextured) != 0u && (flags & kFlagVertexBlend) != 0u && (flags & kFlagBillboard) == 0u) {
      highp float t_sec = frame.env_basis_x.w;
      highp vec2 scroll_period = ((wmf & kWmfAddScroll) != 0u) ? world_materials[mat_idx].c0.xy : vec2(1.0, -1.28);
      highp vec2 q_scr = vec2(t_sec) / scroll_period;
      highp vec2 scr = sign(q_scr) * fract(abs(q_scr));
      vec4 f1 = texture(albedo, v_uv0 + scr);
      vec4 op = texture(layer_b, v_uv0);
      float sun_l = dot(sun_col, vec3(0.2126, 0.7152, 0.0722));
      float amb_l = dot(0.7 * sky_col + 0.3 * gnd_col, vec3(0.2126, 0.7152, 0.0722));
      vec3 t_lit = max(clamp(mix(sun_col, vec3(sun_l), 0.5) + vec3(amb_l), vec3(0.0), vec3(1.0)),
                       vec3(0.55 * clamp(frame.sky_color.w, 0.0, 1.0)));
      add_col = vec4(f1.rgb * v_colour.rgb * t_lit, clamp(op.a < 0.99 ? op.a : dot(op.rgb, vec3(0.3333)), 0.0, 1.0));
      add_alpha = add_col.a * v_colour.a;
    }
    vec3 add_lin = add_col.rgb * add_alpha * draw.up.w * haze_transmittance(v_position, up);
    final_out = vec4(out_rgb(add_lin), 0.0);
  } else {
  // Execute cutout alpha-test & exact A2C zero-coverage discard BEFORE normal mapping, shadows,
  // specular, SSS, headlights, and fog (cuts ~30-40% of transparent foliage/tree fringe shading
  // with bit-identical final coverage). Compute fwidth(t.a) BEFORE discard for valid 2x2 derivatives.
  if ((kWorldPassMode == 2 || kWorldPassMode == 3) && blend == kCoverage) {
    if (kWorldPassMode == 2 && have_early_cutout) {
      a2c_alpha = early_a2c_alpha;
    } else {
      float a_fw = clamp(max(fwidth(t.a), 1e-4), 0.12, 0.35);
      a2c_alpha = (t.a >= 0.88) ? 1.0 : clamp((t.a - 0.42) / a_fw + 0.5, 0.0, 1.0);
      if (((kWorldPassMode != 2 || kMobileFast) && (flags & kFlagAlphaTest) != 0u && t.a < 0.42) || a2c_alpha <= 0.004) discard;
    }
  }
  // Retail TREE_BILLBOARD tint: exact 2.0 * COLOR0.rgb without dark-crushing ridge conifers.
  if ((flags & kFlagBillboard) != 0u) {
    t.rgb *= 2.0 * max(v_colour.rgb, vec3(0.0));
  }
#endif

  vec3 n = n_geom;
  bool spec_slot_is_norm_b = (wmf & kWmfSpecIsNormB) != 0u;
  vec4 nm_sample_cached = vec4(0.5, 0.5, 0.0, 1.0);
  bool have_nm_sample = false;
  if (!kEnvProbe && !(kMobileFast && kWorldPassMode == 2) && (flags & kFlagNormalMap) != 0u &&
      (flags & kFlagBillboard) == 0u && draw.params.z < 0.5) {
    highp float nm_near = kMobileFast ? ((kWorldPassMode == 2) ? 6.0 : ((flags & kFlagRoad) != 0u ? 18.0 : 16.0))
                                      : ((flags & kFlagRoad) != 0u ? 95.0 : 75.0);
    highp float nm_far = kMobileFast ? ((kWorldPassMode == 2) ? 12.0 : ((flags & kFlagRoad) != 0u ? 32.0 : 28.0))
                                     : ((flags & kFlagRoad) != 0u ? 165.0 : 130.0);
    float fade_nm = 1.0 - smoothstep(nm_near, nm_far, eye_dist);
    if (fade_nm > 0.001) {
      highp vec2 nm_uv = v_uv0 * draw.tint.xy;
      bool use_vtan = abs(v_tangent.w) > 0.5;
#ifdef OPAQUE_NO_DISCARD
      const bool defer_nm_deriv = kMobileFast || !kEnableHexTiling;
      highp vec3 nm_dp1 = (!use_vtan && defer_nm_deriv) ? dFdx(v_position) : dp1_quad;
      highp vec3 nm_dp2 = (!use_vtan && defer_nm_deriv) ? dFdy(v_position) : dp2_quad;
      highp vec2 uv0_dx_nm = (!use_vtan && defer_nm_deriv) ? dFdx(v_uv0) : uv0_dx_quad;
      highp vec2 uv0_dy_nm = (!use_vtan && defer_nm_deriv) ? dFdy(v_uv0) : uv0_dy_quad;
#else
      highp vec3 nm_dp1 = dp1_quad;
      highp vec3 nm_dp2 = dp2_quad;
      highp vec2 uv0_dx_nm = uv0_dx_quad;
      highp vec2 uv0_dy_nm = uv0_dy_quad;
#endif
      highp vec2 nm_dx = uv0_dx_nm * draw.tint.xy;
      highp vec2 nm_dy = uv0_dy_nm * draw.tint.xy;
      bool is_anim_flag_dual_nm = ((wmf & (1u << 21u)) != 0u) && spec_slot_is_norm_b;
      vec2 nm_dxy;
      if (is_anim_flag_dual_nm) {
        // Retail ANIM_FLAG_DIFF_SPEC_NORM_3_LM (#1961): dual DXN normals (s1 scrolling, s2 rotating) via Overlay blend.
        float t_flag = frame.env_basis_x.w;
        vec2 uv_a = v_uv0 * world_materials[mat_idx].c1.xy + vec2(0.0, t_flag * world_materials[mat_idx].c1.z);
        float ang_b = fract(t_flag * world_materials[mat_idx].c1.w * 0.15915494) * 6.2831853 - 3.14159265;
        float ca = cos(ang_b), sa = sin(ang_b);
        vec2 uv_b_base = v_uv0 * world_materials[mat_idx].c2.xy;
        vec2 uv_b = vec2(uv_b_base.x * ca - uv_b_base.y * sa, uv_b_base.x * sa + uv_b_base.y * ca);
        vec2 na = texture(normal_map, uv_a).xy;
        vec2 nb = texture(spec_map, uv_b).xy;
        vec2 ov = mix(2.0 * na * nb, 1.0 - 2.0 * (1.0 - na) * (1.0 - nb), step(0.5, nb));
        nm_dxy = ov * 2.0 - 1.0;
      } else {
        nm_sample_cached = texture(normal_map, nm_uv);
        have_nm_sample = true;
        nm_dxy = nm_sample_cached.xy * 2.0 - 1.0;
      }
      vec3 np = use_vtan ? perturb_normal_tangent(n_geom, v_tangent, nm_dxy)
                         : perturb_normal_dxy_dp_duv(n_geom, nm_dp1, nm_dp2, nm_dx, nm_dy, nm_dxy);
      float nm_strength = is_anim_flag_dual_nm
                              ? clamp(world_materials[mat_idx].c2.z * 0.5, 0.05, 1.0)
                              : (((wmf & kWmfHasNormalStr) != 0u) ? clamp(world_materials[mat_idx].c3.z, 0.05, 2.0) : 0.78);
      if ((wmf & kWmfNm1Only) != 0u) {
        nm_strength *= (1.0 - layer_b_w) * (1.0 - layer_c_w);
      }
      if (spec_slot_is_norm_b && !is_anim_flag_dual_nm && layer_b_w > 0.01) {
        vec2 nm_b_dxy = texture(spec_map, uv_b_saved).xy * 2.0 - 1.0;
        vec3 np_b = use_vtan
                        ? perturb_normal_tangent(n_geom, v_tangent, nm_b_dxy)
                        : perturb_normal_dxy_dp_duv(n_geom, nm_dp1, nm_dp2, uv0_dx_nm * draw.tint.zw,
                                                    uv0_dy_nm * draw.tint.zw, nm_b_dxy);
        highp vec3 np_m = mix(vec3(np), vec3(np_b), layer_b_w);
        highp float np_l2 = dot(np_m, np_m);
        np = np_l2 > 1e-6 ? vec3(np_m * inversesqrt(np_l2)) : n_geom;
      }
      if (!spec_slot_is_norm_b && (flags & kFlagRoad) != 0u && (layer_b_w > 0.01 || layer_c_w > 0.01)) {
        nm_strength *= mix(1.0, 0.58, layer_b_w) * mix(1.0, 0.45, layer_c_w);
      }
      highp vec3 n_m = mix(vec3(n_geom), vec3(np), fade_nm * nm_strength);
      highp float n_l2 = dot(n_m, n_m);
      n = n_l2 > 1e-6 ? vec3(n_m * inversesqrt(n_l2)) : n_geom;
    }
  }

  // TrackSettings.xml TrackLightMapParams (scale, bias & AO floor) default from Frame UBO
  // so ALL _LM/_AO draws (including H_ROAD*_LM and H_BLND3*_LM) honor TrackSettings.xml.
  float lm_scale = frame.track_lightmap_params.x > 0.01 ? frame.track_lightmap_params.x : 1.4;
  float lm_bias = max(frame.track_lightmap_params.y, 0.0);
  float ao_floor = clamp(frame.track_lightmap_params.z, 0.0, 0.5);
  float refl_strength = 0.0;
  if ((flags & (kFlagLayerC | kFlagRoad | kFlagVertexFade | kFlagWater | kFlagBillboard)) == 0u) {
    vec2 lmp = unpackHalf2x16(floatBitsToUint(draw.params.w));
    if (lmp.y < -0.01 && lmp.y >= -4.5) {
      refl_strength = -lmp.y;
      if ((flags & kFlagLightMap) != 0u && lmp.x > 0.01 && lmp.x <= 6.0) lm_scale = lmp.x;
    } else if ((flags & kFlagLightMap) != 0u && lmp.x > 0.01 && lmp.x <= 6.0) {
      lm_scale = lmp.x;
      if (lmp.y >= 0.0 && lmp.y <= 0.5) ao_floor = lmp.y;
    }
  }
  float ndl = max(dot(n, sun), 0.0);
  bool is_road_pix = (kWorldPassMode != 2) && (flags & kFlagRoad) != 0u && (flags & kFlagBillboard) == 0u;
  int dyn_cap = kMobileFast ? 2 : 6;
  int dyn_count = clamp(int(frame.dyn_light_meta.x + 0.5), 0, dyn_cap);
  // Skip 4K spec_map fetch on back-facing matte non-road pixels when no dynamic point lights are active.
  bool need_spec_mask =
      is_road_pix || refl_strength > 0.01 || ((wmf_hi & kWmfHiReflEmissive) != 0u) || ndl > 0.0 ||
      (!kEnvProbe && !kWorldDayOnly && dyn_count > 0);

  float spec_mask = 0.0;
  bool has_real_spec = !kEnvProbe && !(kMobileFast && kWorldPassMode == 2) && (flags & kFlagSpecMap) != 0u &&
                       !spec_slot_is_norm_b && ((wmf & kWmfFm3BarrOvrly) == 0u) &&
                       ((wmf_hi & (kWmfHiFm3RdedgBump4 | kWmfHiFm3ShldrVclrMix3 | kWmfHiFm3RoadOvly2 | kWmfHiFm4ShldrSpec6 | kWmfHiFm4ShldrDeposit5)) == 0u) &&
                       (flags & kFlagBillboard) == 0u &&
                       !(kMobileFast && (flags & (kFlagVertexBlend | kFlagSplat)) != 0u && (flags & kFlagNormalMap) != 0u) &&
                       (!kMobileFast || ((flags & kFlagRoad) != 0u) || eye_dist < 48.0);
  if (has_real_spec && need_spec_mask) {
    highp vec2 sp_uv = v_uv0 * draw.tint.xy;
    vec4 sp_sample;
    if (kEnableHexTiling && !kMobileFast && (frame.shadow_bias.z > 0.5) && use_hex) {
      highp vec2 sp_dx = uv0_dx_quad * draw.tint.xy;
      highp vec2 sp_dy = uv0_dy_quad * draw.tint.xy;
      SAMPLE_HEX_TILE_WEIGHTED(spec_map, hex_a, sp_dx, sp_dy, hex_w_a, sp_sample);
      if (hex_blend < 0.999) {
        sp_sample = mix(textureGrad(spec_map, sp_uv, sp_dx, sp_dy), sp_sample, hex_blend);
      }
    } else {
      sp_sample = (kMobileFast || !kEnableHexTiling)
                      ? texture(spec_map, sp_uv)
                      : textureGrad(spec_map, sp_uv, uv0_dx_quad * draw.tint.xy, uv0_dy_quad * draw.tint.xy);
    }
    spec_mask = sp_sample.g;
  } else if (need_spec_mask && !kEnvProbe && spec_slot_is_norm_b && (flags & kFlagNormalMap) != 0u && (flags & kFlagBillboard) == 0u) {
    spec_mask = have_nm_sample ? nm_sample_cached.b : texture(normal_map, v_uv0 * draw.tint.xy).b;
  }

  // FH1 terrain/world AO at TEXCOORD2 (v_uv2, separate from Splat uv1): ao_floor + (1 - ao_floor) * AO.g.
  float ao = 1.0;
  if ((flags & kFlagAoMap) != 0u && (flags & kFlagBillboard) == 0u) {
    ao = ao_floor + (1.0 - ao_floor) * texture(ao_map, v_uv2).g;
  }

  float raw_shade = 1.0;
  bool is_bb_shadow = (flags & kFlagBillboard) != 0u;
  bool is_flag_cloth = (blend != kCoverage) && ((flags & kFlagAnimFlag) != 0u) && ((flags & kFlagGrass) == 0u);
  bool is_foliage_mat = ((wmf & kWmfFoliage) != 0u) || ((flags & kFlagGrass) != 0u);
  // Retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD[_NOANIM] & FH2 DIFF_TREEBEND_1_NOANIM have no CSM sun
  // shadow-map sampler (s13 ShadowMaskSamp is log2-decoded deferred headlight radiance, not sun CSM).
  bool is_3d_tree = is_foliage_mat && !is_bb_shadow && !is_flag_cloth && (blend == kCoverage);
  bool skip_fh2_trunk_shadow = (wmf_hi & kWmfHiFh2TreeTrunkNoShadow) != 0u;
  bool is_fol_soft = is_bb_shadow || ((flags & kFlagAnimFlag) != 0u) || is_foliage_mat;
  highp float sh_dist_lim = (kMobileFast && !kThreeCascades) ? 140.0 : 420.0;
  if (!is_3d_tree && !is_bb_shadow && shadow_scale > 0.001 && ndl > 0.0 && !skip_fh2_trunk_shadow &&
      (!kMobileFast || kThreeCascades || eye_dist < sh_dist_lim)) {
    // Tree billboard cards, alpha-cutout foliage (world_coverage_, kWorldPassMode == 2), and
    // wind-animated flags (offset along sun/up so waving cloth never self-shadows its static CSM plane)
    // use 1-tap hardware bilinear compare; solid world opaque geometry uses full 4-tap PCF.
    // Tree billboard cards sample terrain shadow at ground base (v_position - v_tree_rel) so
    // neighboring X-card shadow planes never project razor-sharp vertical seams onto flat quads.
    vec3 sh_pos = is_flag_cloth ? (v_position + up * 0.35 + sun * 0.25)
                                : (is_bb_shadow ? (v_position - v_tree_rel) : v_position);
    float s_val = sun_shadow(sh_pos, (is_bb_shadow || is_flag_cloth) ? up : n_geom,
                             !is_bb_shadow && !is_flag_cloth && blend != kCoverage,
                             (kWorldPassMode == 2) || (blend == kCoverage) || is_bb_shadow || is_flag_cloth ||
                                 (kMobileFast && eye_dist > 10.0));
    raw_shade = is_flag_cloth ? mix(0.62, 1.0, s_val) : s_val;
  }
  mediump float shade = mix(1.0, raw_shade, shadow_scale);
  mediump float ibl_amb = frame.sun_color.w >= 0.0 ? max(frame.car_light_top.w, 0.01) : 1.0;
  // Q110 daylight/night luma parity: pure hemisphere ambient (props use 0.7*sky + 0.3*ground;
  // terrain/roads interpolate ground->sky by normal up-dot) with cast-shadow grounding.
  bool is_prop_pix = (flags & (kFlagLodNear | kFlagLodFar | kFlagLodOne)) != 0u && (flags & kFlagBillboard) == 0u;
  bool is_tree_trunk = ((wmf & kWmfFoliage) != 0u) && (blend == kOpaque) && !is_bb_shadow && !is_flag_cloth;
  bool is_veg_pix = (is_fol_soft || is_foliage_mat) && !is_flag_cloth;
  mediump vec3 prop_amb = frame.emissive_switch.y > 0.5 ? frame.ambient_color.rgb : (0.70 * sky_col + 0.30 * gnd_col);
  // Retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD & DIFF_TREEBEND_1 use c221 (ambColor) verbatim.
  mediump vec3 hemi_amb = ((is_3d_tree || is_tree_trunk) && frame.emissive_switch.y > 0.5)
                              ? frame.ambient_color.rgb
                              : (is_veg_pix
                                     ? (0.64 * sky_col + 0.36 * gnd_col)
                                     : ((is_prop_pix || is_flag_cloth)
                                            ? prop_amb
                                            : mix(gnd_col, sky_col, 0.5 + 0.5 * dot(n, up))));
  mediump float night_amb_w = clamp(frame.fog_scatter_range.z, 0.0, 1.0);
  // World night Light_Map (slot 7): sums into diffuse irradiance BEFORE multiplying by albedo.
  // c3.w (emissive_force) encoded in fractional part of draw.params.z enables daytime interior/sign glow.
  float emissive_force = clamp((draw.params.z - floor(draw.params.z + 0.01)) / 0.45, 0.0, 1.0);
  bool has_lm = (flags & kFlagLightMap) != 0u;
  bool has_em = (flags & kFlagEmissiveMap) != 0u;
  mediump vec3 lm_irrad = vec3(0.0);
  mediump float fm3_lm_r = 1.0;
  if (has_lm && !is_fm3) {
    float lm_gain = max(frame.fog_scatter_range.z, emissive_force);
    if (lm_gain > 0.002) {
      lm_irrad = max(sample_light_map_clamp(v_uv2).rgb * lm_scale + vec3(lm_bias), vec3(0.0)) * lm_gain;
    }
  }
  // Opaque H_BLND* / H_ROAD* / non-decal H_VBLND* and H_VBLND_*_OPAC* preserve authored COLOR0.a^2 darkening
  // (verified H_VBLND_NORM_MASK_OPAC_BIAS_LM[#4] r5.w*r5.w and Festival plaza / Dam decks).
  bool is_terrain_or_road = ((blend == kOpaque) &&
                             ((flags & (kFlagSplat | kFlagRoad | kFlagVertexBlend)) != 0u) &&
                             ((flags & (kFlagVertexFade | kFlagBillboard | kFlagWater | kFlagVertexLit | kFlagAnimFlag)) == 0u)) ||
                            ((wmf & kWmfVblndOpac) != 0u);
  float vcol_a_dark = (!is_fm3 && ((wmf_hi & kWmfHiSumoVblnd3) == 0u) && is_terrain_or_road && v_colour.a < 0.995)
                          ? (v_colour.a * v_colour.a)
                          : 1.0;
  mediump vec3 albedo_shaded = t.rgb * vcol_a_dark;
  // Retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD VS (Draw #1514/#1525):
  //   3D spherical radial canopy normal normalize(x, y - vc5.x, z), smoothstep half-Lambert s = h*h*(3-2*h),
  //   3D ellipsoidal core AO ao_1 = (1 - vc8.w) + vc8.w * sat(sqrt(x^2 + z^2 + ((y - vc5.x)/vc9.x)^2) / vc9.y)^2,
  //   applied twice (VS oTexCoord1.xyz *= ao_1 AND PS tex.rgb *= oTexCoord1.w -> ao^2).
  // Retail DIFF_TREEBEND_1 VS+PS (Draw #1515/#1526):
  //   c221 * c360_1.x ambient, height power pow(sat(y / vc3.z), c360_3.y) * half-Lambert, single-power ellipsoidal AO.
  bool is_driver_pix = (flags & kFlagDriver) != 0u;
  mediump float tree_ao = 1.0;
  mediump float tree_amb_w = 1.0;
  mediump float tree_sun_w = 1.0;
  mediump float ndl_eff = ndl;
  if (is_3d_tree || is_tree_trunk) {
    highp vec3 tree_rel = v_tree_rel;
    highp float tree_y = dot(tree_rel, vec3(up));
    highp vec3 tree_xz = tree_rel - vec3(up) * tree_y;
    highp float dy_c = tree_y - world_materials[mat_idx].c1.z;
    if (is_3d_tree) {
      highp vec3 tree_sph = tree_xz + vec3(up) * dy_c;
      highp float sph_l2 = dot(tree_sph, tree_sph);
      vec3 tree_n = (sph_l2 > 1e-4) ? vec3(tree_sph * inversesqrt(sph_l2)) : up;
      mediump float tree_h = clamp(0.5 + 0.5 * dot(tree_n, sun), 0.0, 1.0);
      ndl_eff = tree_h * tree_h * (3.0 - 2.0 * tree_h);
    } else {
      float h_scale = max(world_materials[mat_idx].c4.z, 0.5);
      float h_pow = (world_materials[mat_idx].c3.y > 0.01) ? clamp(world_materials[mat_idx].c3.y, 0.05, 4.0) : 0.8;
      float h_fade = (dot(tree_rel, tree_rel) > 0.01) ? pow(clamp(float(tree_y) / h_scale, 0.0, 1.0), h_pow) : 1.0;
      ndl_eff = clamp(dot(n, sun) * 0.5 + 0.5, 0.0, 1.0) * h_fade;
    }
    tree_amb_w = clamp(world_materials[mat_idx].c1.x, 0.0, 2.0);
    tree_sun_w = clamp(world_materials[mat_idx].c1.y, 0.0, 2.0);
    float ao_str = clamp(world_materials[mat_idx].c5.w, 0.0, 1.0);
    if (ao_str > 0.001 && dot(tree_rel, tree_rel) > 0.01) {
      float dy_s = float(dy_c) / max(world_materials[mat_idx].c1.w, 0.1);
      float ell_d = sqrt(float(dot(tree_xz, tree_xz)) + dy_s * dy_s);
      float ao_lin = clamp(ell_d / max(world_materials[mat_idx].c5.z, 0.1), 0.0, 1.0);
      float ao_1 = (1.0 - ao_str) + ao_str * (ao_lin * ao_lin);
      tree_ao = is_3d_tree ? (ao_1 * ao_1) : ao_1;
    }
  }
  mediump vec3 light;
  highp vec2 world_xz = vec2(0.0);
  if (kWorldNextGen) {
    world_xz = xb1_world_xz(v_position, frame.env_basis_x.xyz, frame.env_basis_z.xyz, frame.nextgen_world_xz.xy);
  }
  if (kWorldNextGen && (uint(frame.nextgen_flags.x + 0.5) & 32u) != 0u && frame.nextgen_weather2.z > 0.001 && !is_driver_pix) {
    bool dual_cs = (uint(frame.nextgen_flags.x + 0.5) & 64u) != 0u;
    shade *= xb1_eval_cloud_shadow(world_xz, eye_dist, frame.env_basis_x.w, vec2(frame.env_basis_y.w, frame.env_basis_z.w),
                                   frame.nextgen_weather2.z, frame.nextgen_world_xz.z, frame.nextgen_world_xz.w, dual_cs);
  }
  if (is_fm3 && !is_driver_pix) {
    // Retail FM3 daytime baked V2Lightmap lighting (verified diff_1, road_blnd_2, road_blnd_diff_spec_3,
    // terr_blnd_spec_3, diff_nolm_vclr_1, diff_spec_1_nolm, barr_shad_diff_spec_nolm_1 .fxobj).
    mediump vec3 fm3_dark = frame.track_dark_color.rgb;
    mediump vec3 fm3_light = (frame.track_light_color.w > 0.5) ? frame.track_light_color.rgb : vec3(1.50);
    mediump vec3 fm3_shad_col = (frame.track_shadow_color.w > 0.5) ? frame.track_shadow_color.rgb : vec3(0.35);
    mediump vec3 fm3_sh_irrad = mix(fm3_dark, fm3_light, mix(fm3_shad_col, vec3(1.0), shade));
    if (has_lm) {
      mediump vec3 fm3_lm = sample_light_map_clamp(v_uv2).rgb;
      fm3_lm_r = fm3_lm.r;
      mediump vec3 fm3_lm_lit = mix(fm3_dark, fm3_light, fm3_lm);
      light = is_road_pix ? min(fm3_lm_lit, fm3_sh_irrad) : fm3_lm_lit;
    } else if ((flags & kFlagVertexLit) != 0u) {
      // Retail FM3 DIFF_NoLM_VCLR_1 & DIFF_SPEC_VERT_noLM_1 have ZERO shadow map sampler (s11):
      // irradiance is strictly lerp(V2LightmapColor1, V2LightmapColor2, COLOR0.rgb).
      light = mix(fm3_dark, fm3_light, clamp(v_colour.rgb, vec3(0.0), vec3(1.0)));
    } else {
      light = (sun_col * ndl + frame.ambient_color.rgb) * mix(fm3_shad_col, vec3(1.0), shade);
    }
    if ((wmf_hi & kWmfHiFm3BarrWrapSun) != 0u) {
      // Retail ui_barr_shad_diff_spec_norm*_nolm_2 / ui_rddet_diff_opac_norm_3:
      // lit_diff *= sunColor * (sat(N.L + 0.25) + sat(-N.L + 0.25)).
      float ndl_raw = dot(n, sun);
      float wrap_sun = clamp(ndl_raw + 0.25, 0.0, 1.0) + clamp(-ndl_raw + 0.25, 0.0, 1.0);
      light *= sun_col * wrap_sun;
    }
  } else {
    light = (sun_col * (ndl_eff * tree_sun_w) * shade + hemi_amb * tree_amb_w) * (ao * tree_ao) + lm_irrad;
  }
  if (is_flag_cloth) {
    // Retail ANIM_FLAG_DIFF_SPEC_NORM_3_LM PS (Draw #2124):
    //   sunColor * (c360_0.x + (1 - c360_0.x) * sat(N.L) * shadow) + ambColor, scaled by c360_0.y on back face.
    float flag_c0x = ((wmf & (1u << 21u)) != 0u) ? clamp(world_materials[mat_idx].c0.x, 0.05, 1.0) : 0.50;
    float flag_c0y = ((wmf & (1u << 21u)) != 0u) ? clamp(world_materials[mat_idx].c0.y, 0.10, 1.0) : 0.80;
    float flag_ndl = clamp(dot(n, sun), 0.0, 1.0) * shade;
    mediump vec3 flag_irrad = sun_col * (flag_c0x + (1.0 - flag_c0x) * flag_ndl) + prop_amb;
    mediump float flag_side = gl_FrontFacing ? 1.0 : flag_c0y;
    light = flag_irrad * (flag_side * ao) + lm_irrad;
  }
#ifndef GPU_DRIVEN
  if (is_driver_pix) {
    if (is_fm3) {
      // Retail FM3 DriverHands/Apendages{Fabric,Piping,Logo,Suede}.fxobj PS [3] + FXLite default pool:
      // half-Lambert squared (hl * hl), shadow floor max(shade, 0.25), DiffuseSpecularAmt=0.90,
      // AmbientAmt=0.20 (Fabric=0.10/Piping=0.20/Logo=0.50), Glossiness=15.0, SpecularColor=0.051,
      // evaluated in FM3 gamma space (Driver.xds uploaded sRGB -> fm3_lin_to_srgb enters eval gamma;
      // fm3_from_eval preserves gamma directly into FM3's no_gamma_sqrt HDR RT and linearizes on FM4).
      mediump float hl = clamp(dot(n, sun) * 0.5 + 0.5, 0.0, 1.0);
      mediump float hl_ndl = hl * hl;
      mediump float drv_sh = max(shade, 0.25);
      bool fm3_ext = (draw.params.z >= 0.5);
      bool fm3_closed = fm3_ext && (draw.params.z < 1.5);
      mediump float amb_amt = fm3_closed ? 0.12 : 0.20;
      mediump float roof_occ = fm3_closed ? (0.45 + 0.55 * (1.0 - clamp(dot(n, up), 0.0, 1.0))) : 1.0;
      vec3 h_drv = safe_half_vec(sun, view);
      mediump float nh_drv = clamp(dot(n, h_drv), 0.0, 1.0);
      mediump float spec_w = fm3_ext ? mix(0.051, 0.28, clamp(t.a, 0.0, 1.0)) : 0.051;
      mediump float spec_g = float(safe_spec_pow(nh_drv, 15.0)) * spec_w;
      mediump vec3 alb_g = fm3_lin_to_srgb(albedo_shaded);
      if (!fm3_ext) {
        // Retail FM3 DriverHands/Apendages{Fabric,Piping,Logo,Suede}.fxobj PS [3]:
        // Sample Driver.xds directly (contains authentic charcoal fabric, grey suede, orange-red
        // Forza logo (183,52,31), and white 3-bar glyphs — never overwrite RGB with synthetic red).
        // Apply retail Logo/Piping AmbientAmt (0.50 vs 0.20 Fabric) and open-cockpit lightmap floor.
        mediump float drv_lum = dot(alb_g, vec3(0.299, 0.587, 0.114));
        mediump float orange_m = clamp((alb_g.r - max(alb_g.g, alb_g.b)) * 2.5, 0.0, 1.0);
        mediump float white_m = smoothstep(0.55, 0.80, drv_lum) * (1.0 - orange_m);
        amb_amt = mix(0.20, 0.50, max(white_m, orange_m));
        drv_sh = max(drv_sh, 0.72);
      }
      mediump vec3 lit_g = ((alb_g * hl_ndl + vec3(spec_g)) * (0.90 * drv_sh) + alb_g * amb_amt) * roof_occ;
      albedo_shaded = fm3_from_eval(lit_g);
      light = vec3(1.0);
    } else if (draw.params.z >= 0.5) {
      // draw.params.z < 0.5: cockpit hands (DriverHands/DiffNormSpec.fxobj).
      // draw.params.z >= 0.5: exterior seated driver (CCarDriverModel PS#12, Draw #1736:
      // closed_cab=1 -> DriverAmbient 0.015 + roof_occ 1-saturate(N.y) + dir_scale 0.80;
      // open_cab=2 -> DriverOpenAmbient 0.035; zero shadow floor min(saturate((sh-0.3)/0.7), sh)).
      bool closed_cab = (draw.params.z < 1.5);
      mediump float drv_amb_c = closed_cab ? 0.015 : 0.035;
      mediump float roof_occ = closed_cab ? (1.0 - clamp(dot(n, up), 0.0, 1.0)) : 1.0;
      mediump float dir_scale = closed_cab ? 0.80 : 1.0;
      mediump float drv_sh = min(clamp((shade - 0.30) / 0.70, 0.0, 1.0), shade);
      light = (sun_col * ndl * dir_scale * drv_sh + vec3(drv_amb_c * (1.0 - 0.85 * night_amb_w))) * roof_occ;
    } else {
      // Retail DriverHands/DiffNormSpec.fxobj PS [3] + Wristband.fxobj (no shLightScalars c69 in shader):
      // c115 psDriverLightScales = (0.20 shadowVis, 40.0 gloss, 0.23 ambScale, 0.10 dirScale),
      // c116 psDriverSSSSettings = (0.30, 0.20), c117 psDriverSSSColour = (0.15, 0, 0);
      // exact microcode: psDriverAmbient * psDriverLightScales.z + shDirectionalColour * psDriverLightScales.w * drv_sh.
      mediump float drv_sh = mix(0.20, 1.0, shade);
      mediump float drv_wrap = clamp((dot(n, sun) + 0.20) / 1.20, 0.0, 1.0);
      mediump float drv_sss = smoothstep(0.0, 0.30, drv_wrap) * (1.0 - smoothstep(0.30, 0.85, drv_wrap));
      mediump vec3 drv_l0 = max(vec3(frame.sh_l1_r.x, frame.sh_l1_g.x, frame.sh_l1_b.x) * (1.1807 * 0.31830989), hemi_amb);
      mediump vec3 drv_amb = drv_l0 * (0.23 * mix(1.0, 0.45, night_amb_w));
      light = (sun_col * (0.10 * drv_sh)) * (vec3(drv_wrap) + drv_sss * vec3(0.15, 0.0, 0.0)) + drv_amb;
    }
  }
#endif
  Xb1WetRoadResult wet_res;
  wet_res.m_damp = 0.0;
  wet_res.m_wet = 0.0;
  wet_res.m_puddle = 0.0;
  wet_res.f0 = 0.045594;
  wet_res.gloss = 0.0;
  wet_res.wet_normal = n;
  wet_res.ripple_xy = vec2(0.0);
  if (kWorldNextGen) {
    wet_res = xb1_eval_world_wetness(world_xz, n, n_geom, up, is_road_pix, spec_mask);
    if (blend == kAlpha && is_road_pix && !is_fm3 && (wmf_hi & kWmfHiFm3RoadOpac) == 0u) {
      float skirt_fade = 1.0 - clamp(v_colour.b, 0.0, 1.0);
      wet_res.m_puddle *= skirt_fade;
      wet_res.m_wet *= skirt_fade;
    }
    if (wet_res.m_damp > 0.001 && !is_driver_pix && (flags & kFlagBillboard) == 0u) {
      // Verified WeatherManager.fxb Track.DiffuseScale = 0.78 sRGB (~0.55 linear; 45% max darkening).
      float damp_atten = 1.0 - 0.45 * wet_res.m_damp;
      albedo_shaded = fm3_srgb_rt ? fm3_lin_to_srgb(fm3_srgb_to_lin(albedo_shaded) * damp_atten)
                                  : (albedo_shaded * damp_atten);
      n = wet_res.wet_normal;
    }
  }
  bool xb1_wet_road_unified =
      kWorldNextGen && is_road_pix && (wet_res.m_wet > 0.001 || wet_res.m_puddle > 0.001) && !is_driver_pix &&
      (flags & kFlagBillboard) == 0u;
  mediump vec3 colour = albedo_shaded * light * draw.up.w;
  if (kWorldNextGen && frame.nextgen_flags.z >= 0.5 &&
      (is_3d_tree || (is_foliage_mat && !is_bb_shadow && !is_flag_cloth))) {
    // Shadow-coupled backlit SSS: sample real CSM visibility even for 3D trees & back-facing leaves (0 tunnel glow).
    float fol_sss_vis = shade;
    if (shadow_scale > 0.001 && (is_3d_tree || ndl <= 0.0)) {
      fol_sss_vis = mix(1.0, sun_shadow(v_position, up, false, true), shadow_scale);
    }
    if (fm3_srgb_rt) {
      vec3 sss_lin = xb1_foliage_backlit_sss(fm3_srgb_to_lin(albedo_shaded), n, sun, fm3_srgb_to_lin(sun_col),
                                             fol_sss_vis, frame.nextgen_ibl_params.y) *
                     (ao * tree_ao * draw.up.w);
      colour = fm3_lin_to_srgb(fm3_srgb_to_lin(colour) + sss_lin);
    } else {
      colour += xb1_foliage_backlit_sss(albedo_shaded, n, sun, sun_col, fol_sss_vis, frame.nextgen_ibl_params.y) *
                (ao * tree_ao * draw.up.w);
    }
  }

  // Per-material Blinn-Phong sun specular: H_ROAD asphalt glossiness & SpecularMap modulation,
  // preserving distinct Layer B/C roughness/specular contrast on H_ROAD_DIFF2/3 and H_BLND2/3.
  // Only evaluate road/refl/terrain specular helpers inside their respective guards (zero wasted
  // divisions or sqrt on matte rocks, buildings, foliage, and billboards).
  float surf_gloss = 0.0;
  float road_layer_spec = 0.0;
  float road_layer_gloss = 1.0;
  if (is_road_pix) {
    float road_edge_fade = (blend == kAlpha && !is_fm3 && (wmf_hi & kWmfHiFm3RoadOpac) == 0u)
                               ? (1.0 - clamp(v_colour.b, 0.0, 1.0))
                               : 1.0;
    if ((wmf & kWmfHasC5Spec) != 0u) {
      float s_ab = mix(layer_a_luma * world_materials[mat_idx].c5.x, layer_b_luma * world_materials[mat_idx].c5.y, layer_b_w);
      float s_abc = mix(s_ab, layer_c_luma * world_materials[mat_idx].c5.z, layer_c_w);
      road_layer_spec = clamp(s_abc * 0.55, 0.0, 2.0) * road_edge_fade;
      road_layer_gloss = mix(1.0, 0.60, layer_b_w) * mix(1.0, 0.40, layer_c_w);
    } else {
      road_layer_spec = mix(1.0, 0.56, layer_b_w) * mix(1.0, 0.36, layer_c_w) * road_edge_fade;
      road_layer_gloss = mix(1.0, 0.50, layer_b_w) * mix(1.0, 0.32, layer_c_w);
    }
    if (kEnableSsr) surf_gloss = clamp((0.06 + 0.14 * spec_mask) * road_spec_mod * road_layer_spec, 0.02, 0.22);
  }
  float refl_mask = 0.0;
  if ((kWorldPassMode != 2) && refl_strength > 0.01 && (flags & kFlagBillboard) == 0u) {
    // Retail FH1 H_DIFF_SPEC_REFL_*: SpecularMap.g splits strictly at 0.5 (<=0.5 matte siding/pillars, >0.5 glass windows).
    refl_mask = clamp((spec_mask - 0.5) * 2.0, 0.0, 1.0);
    if (refl_mask > 0.005) {
      if (kEnableSsr && !is_road_pix) surf_gloss = clamp(0.32 + 0.36 * refl_mask, 0.30, 0.68);
      float nv_r = clamp(dot(n, view), 0.0, 1.0);
      vec3 r_dir = reflect(-view, n);
      float r_up = dot(r_dir, up);
      if (r_up < 0.04) r_dir = normalize(r_dir + up * (0.04 - r_up));
      float refl_mip = clamp(mix(2.5, 1.2, clamp(refl_strength * 0.45, 0.0, 1.0)) + float(geom_spec_var) * 8.0, 0.0, 5.0);
      vec3 env_refl = (wmeta.y > 0u && (!kMobileFast || eye_dist < 55.0))
                          ? sanitize_hdr(sample_world_cubemap(wmeta.y, render_to_game_dir(r_dir), refl_mip), 32.0)
                          : ((frame.shadow_far_bias.z > 0.5 && (!kMobileFast || eye_dist < 55.0))
                                 ? sanitize_hdr(textureLod(environment, render_to_game_dir(r_dir), refl_mip).rgb, 32.0)
                                 : mix(gnd_col, sky_col, smoothstep(-0.08, 0.35, dot(r_dir, up))) * ibl_amb);
      float up_fac = clamp(dot(n, up) * 0.5 + 0.5, 0.0, 1.0);
      vec3 bounce_floor = mix(gnd_col, sky_col, 0.25 + 0.55 * up_fac) * ibl_amb * 0.72;
      env_refl = max(env_refl, bounce_floor);
      mediump float omv_r = 1.0 - nv_r;
      mediump float fres_refl = (0.15 + 0.65 * (omv_r * omv_r * omv_r)) * refl_mask *
                                clamp(refl_strength * 0.42, 0.12, 0.85);
      if (kWorldNextGen && frame.nextgen_flags.y >= 0.5) {
        vec3 env_eval = fm3_srgb_rt ? fm3_srgb_to_lin(env_refl) : env_refl;
        env_eval = xb1_clamp_shadowed_ibl(env_eval, shade, max(frame.nextgen_ibl_params.x, 0.05));
        float g_aa = xb1_grad_spec_aa(clamp(refl_strength * 0.5, 0.05, 1.0), n, max(frame.nextgen_ibl_params.w, 0.05));
        fres_refl = xb1_lagarde_fresnel(0.04, g_aa, nv_r) * refl_mask * clamp(refl_strength * 0.85, 0.18, 1.0);
        mediump vec3 satin_sheen = hemi_amb * (0.06 + 0.06 * up_fac) * refl_mask;
        if (fm3_srgb_rt) {
          colour = fm3_lin_to_srgb(fm3_srgb_to_lin(colour) +
                                   (env_eval * fres_refl + fm3_srgb_to_lin(satin_sheen) * ao) * draw.up.w);
        } else {
          colour += (env_eval * fres_refl + satin_sheen * ao) * draw.up.w;
        }
      } else {
        mediump vec3 satin_sheen = hemi_amb * (0.06 + 0.06 * up_fac) * refl_mask;
        colour += (env_refl * fres_refl + satin_sheen * ao) * draw.up.w;
      }
    }
  }
  if (ndl > 0.0 && (!kMobileFast || shade > 0.001) && (flags & kFlagBillboard) == 0u) {
    if (is_road_pix && !xb1_wet_road_unified) {
      if (is_fm3) {
        // Retail FM3 road_blnd_2 / road_blnd_diff_spec_3 specular (PS c223/c224 + TimeGain.w).
        highp vec3 n_hp = n;
        highp vec3 h_v = safe_half_vec(vec3(view), vec3(sun));
        bool has_c224 = (frame.fm3_road_spec2.x > 0.5 || frame.fm3_road_spec2.y > 0.5);
        vec4 rsp1 = has_c224 ? frame.fm3_road_spec1 : vec4(0.15, 0.45, 0.0, 0.25);
        vec4 rsp2 = has_c224 ? frame.fm3_road_spec2 : vec4(16.0, 48.0, 0.25, 0.85);
        float spec_amt = mix(rsp1.x, rsp1.y, fm3_road_alpha) + clamp(mix(rsp1.w, rsp1.z, fm3_skid_r), 0.0, 1.0);
        float lm_vis = clamp((fm3_lm_r - rsp2.z) / max(rsp2.w - rsp2.z, 1e-4), 0.0, 1.0);
        highp float sp_pow = clamp(mix(rsp2.x, rsp2.y, clamp(spec_amt, 0.0, 1.5)), 2.0, 128.0);
        highp float tg_w = (frame.emissive_switch.z > 0.01) ? clamp(frame.emissive_switch.z, 0.0, 32.0) : 1.0;
        highp float nh_r = clamp(dot(n_hp, h_v), 0.0, 1.0);
        highp float seam_damp = kMobileFast ? 1.0 : (1.0 - 0.75 * smoothstep(0.08, 0.30, geom_spec_var));
        highp float spec_r = safe_spec_pow(nh_r, sp_pow) * max(lm_vis * spec_amt, 0.0) * tg_w * seam_damp * shade;
        colour += sun_col * float(spec_r) * draw.up.w;
        if ((wmf & kWmfFm3RoadDiffSpec3) != 0u && world_materials[mat_idx].c4.x > 0.5) {
          // Retail UI_ROAD_BLND_DIFF_SPEC_3 (#211): final r0.xyz *= dot(perturbedN, sunDir) before fog.
          colour *= clamp(dot(n, sun), 0.0, 1.0);
        }
      } else if (frame.emissive_switch.y > 0.5) {
        // Exact retail H_ROAD_* PS#4 (verified verbatim across H_ROAD_DIFF1/2/3 & NORM1 .fxobj):
        //   spec = sunColor.rgb * pow(sat(dot(N, H)), c251.w) * (0.1 * c249.w) * max(mod_spec * layer_spec, 0) * shadow
        float road_edge_fade = (blend == kAlpha) ? (1.0 - clamp(v_colour.b, 0.0, 1.0)) : 1.0;
        vec3 c5_r = ((wmf & kWmfHasC5Spec) != 0u) ? vec3(world_materials[mat_idx].c5.xyz) : vec3(1.0);
        float s_retail = max(mix(mix(layer_a_luma * c5_r.x, layer_b_luma * c5_r.y, layer_b_w),
                                 layer_c_luma * c5_r.z, layer_c_w), 0.0) * road_edge_fade;
        if (kMobileFast) {
          mediump vec3 h_mp = safe_half_vec_mp(view, sun);
          mediump float nh_mp = clamp(dot(n, h_mp), 0.0, 1.0);
          mediump float spec_pow_mp = clamp(frame.emissive_switch.w, 2.0, 128.0);
          mediump float spec_gain_mp = clamp(frame.emissive_switch.z, 0.0, 32.0) * 0.1;
          mediump float spec_mp = safe_spec_pow_mp(nh_mp, spec_pow_mp) * spec_gain_mp * s_retail * road_spec_mod * shade;
          colour += sun_col * spec_mp * draw.up.w;
        } else {
          highp vec3 h_v = safe_half_vec(vec3(view), vec3(sun));
          highp float nh_r = clamp(dot(vec3(n), h_v), 0.0, 1.0);
          highp float spec_pow = clamp(frame.emissive_switch.w, 2.0, 128.0);
          highp float spec_gain = clamp(frame.emissive_switch.z, 0.0, 32.0) * 0.1;
          highp float seam_damp = 1.0 - 0.75 * smoothstep(0.08, 0.30, geom_spec_var);
          highp float spec_r = safe_spec_pow(nh_r, spec_pow) * spec_gain * s_retail * road_spec_mod * seam_damp * shade;
          colour += sun_col * float(spec_r) * draw.up.w;
        }
      } else {
      highp vec3 n_hp = n;
      highp vec3 v_hp = view;
      highp vec3 s_hp = sun;
      highp vec3 h_v = safe_half_vec(v_hp, s_hp);
      highp float nv_s = clamp(dot(n_hp, v_hp), 0.0, 1.0);
      highp float omv_s = 1.0 - nv_s;
      highp float omv_s2 = omv_s * omv_s;
      highp float road_spec_scale = frame.track_road_rotor.x > 0.01 ? frame.track_road_rotor.x : 0.60;
      highp float road_gloss = frame.track_road_rotor.y >= 4.0 ? frame.track_road_rotor.y : 24.0;
      if ((flags & (kFlagLayerC | kFlagVertexFade)) == 0u) {
        vec2 rp = unpackHalf2x16(floatBitsToUint(draw.params.w));
        if (rp.x > 0.01 && rp.x <= 4.0 && rp.y >= 4.0 && rp.y <= 256.0) {
          road_spec_scale = rp.x;
          road_gloss = rp.y;
        }
      }
      road_spec_scale *= clamp(frame.track_road_rotor.z, 0.1, 3.0);
      // Geometric crease specular AA suppresses 1-pixel road-edge/crest starlights without
      // crushing flat sunlit Colorado asphalt golden sheen.
      highp float nm_spec_var = 0.0;
      if (!kMobileFast) {
        highp vec3 dn_dx = dFdx(n_hp);
        highp vec3 dn_dy = dFdy(n_hp);
        nm_spec_var = clamp(dot(dn_dx, dn_dx) + dot(dn_dy, dn_dy), 0.0, 1.0);
      }
      highp float road_spec_var = max(geom_spec_var, nm_spec_var * 0.35);
      highp float aa_gloss_cap = mix(kMobileFast ? 52.0 : 68.0, 18.0, clamp(eye_dist / 100.0, 0.0, 1.0));
      highp float eff_gloss_raw = min(max(road_gloss * road_layer_gloss, 6.0), aa_gloss_cap);
      highp float eff_gloss = kMobileFast ? eff_gloss_raw : spec_aa_power(eff_gloss_raw, road_spec_var);
      highp float road_aa_e = kMobileFast ? 1.0 : clamp((eff_gloss + 2.0) / (eff_gloss_raw + 2.0), 0.42, 1.0);
      highp float fres_r = 0.06 + 0.44 * (kMobileFast ? (omv_s2 * omv_s) : pow(omv_s, 3.4));
      highp float nh_r = clamp(dot(n_hp, h_v), 0.0, 1.0);
      highp float nh_r2 = nh_r * nh_r;
      highp float road_sun_vis = smoothstep(0.0, 0.14, ndl) * mix(0.58, 1.0, ndl);
      highp float broad_spec = kMobileFast ? (nh_r2 * nh_r2) : safe_spec_pow(nh_r, max(eff_gloss * 0.22, 4.2));
      // Drive seam suppression strictly from geometric curvature (not normal-map grain) so flat
      // sunlit asphalt retains full golden specular sheen while sharp road edges stay firefly-free.
      highp float seam_damp = kMobileFast ? 1.0 : (1.0 - 0.78 * smoothstep(0.05, 0.28, geom_spec_var));
      highp float road_spec_m =
          has_real_spec ? spec_mask : (((wmf & (kWmfRoadModulate | kWmfFm3RoadModulate)) != 0u) ? 0.65 : 0.45);
      highp float spec_r = (safe_spec_pow(nh_r, eff_gloss) * (0.78 * road_aa_e * seam_damp) + broad_spec * 0.18) *
                           (road_spec_scale / 0.72) * road_layer_spec * fres_r * road_spec_m * road_spec_mod *
                           road_sun_vis * shade;
      highp float spec_cap = kMobileFast ? 1.50 : 2.00;
      spec_r = spec_r / (1.0 + spec_r / spec_cap);
      colour += sun_col * float(spec_r) * draw.up.w;
      }
    } else if ((kWorldPassMode != 2) && refl_strength > 0.01) {
      if (kMobileFast) {
        mediump vec3 h_mp = safe_half_vec_mp(view, sun);
        mediump float nh_g = clamp(dot(n, h_mp), 0.0, 1.0);
        mediump float omv_m = 1.0 - clamp(dot(n, view), 0.0, 1.0);
        mediump float fres_g = 0.14 + 0.48 * (omv_m * omv_m * omv_m);
        mediump float spec_g = (safe_spec_pow_mp(nh_g, 6.5) * 0.42 + safe_spec_pow_mp(nh_g, 36.0) * 0.48) *
                               fres_g * refl_mask * ndl * shade;
        colour += sun_col * spec_g * draw.up.w;
      } else {
        highp vec3 n_hp = n;
        highp vec3 h_v = safe_half_vec(vec3(view), vec3(sun));
        highp float omv_s = 1.0 - clamp(dot(n_hp, vec3(view)), 0.0, 1.0);
        highp float nh_g = clamp(dot(n_hp, h_v), 0.0, 1.0);
        highp float fres_g = 0.14 + 0.48 * (omv_s * omv_s * omv_s);
        highp float p36_aa = spec_aa_power(36.0, geom_spec_var);
        highp float p36_e = clamp((p36_aa + 2.0) / 38.0, 0.35, 1.0);
        highp float spec_g = (safe_spec_pow(nh_g, 6.5) * 0.42 + safe_spec_pow(nh_g, p36_aa) * (0.48 * p36_e)) *
                             fres_g * refl_mask * ndl * shade;
        colour += sun_col * float(spec_g) * draw.up.w;
      }
    } else if (has_real_spec || (wmf & kWmfHasC5Spec) != 0u) {
      float terrain_spec_m = has_real_spec ? spec_mask : 1.0;
      float terrain_layer_spec;
      if ((wmf & kWmfHasC5Spec) != 0u) {
        float s_ab = mix(layer_a_luma * world_materials[mat_idx].c5.x, layer_b_luma * world_materials[mat_idx].c5.y, layer_b_w);
        float s_abc = mix(s_ab, layer_c_luma * world_materials[mat_idx].c5.z, layer_c_w);
        terrain_layer_spec = max(0.0, 0.1 * s_abc);
      } else {
        terrain_layer_spec = mix(1.0, 0.50, layer_b_w) * mix(1.0, 0.36, layer_c_w);
      }
      float terrain_layer_gloss =
          ((wmf & kWmfHasC5Spec) != 0u) ? 20.0 : mix(14.0, 8.0, clamp(layer_b_w * 0.72 + layer_c_w * 0.88, 0.0, 1.0));
      if (kEnableSsr) surf_gloss = clamp((0.05 + 0.08 * terrain_spec_m) * terrain_layer_spec, 0.0, 0.13);
      if (kMobileFast) {
        mediump vec3 h_mp = safe_half_vec_mp(view, sun);
        mediump float omv_m = 1.0 - clamp(dot(n, view), 0.0, 1.0);
        mediump float omv_m2 = omv_m * omv_m;
        mediump float fres = 0.03 + 0.12 * (omv_m2 * omv_m2);
        mediump float spec = safe_spec_pow_mp(dot(n, h_mp), terrain_layer_gloss) *
                             (((wmf & kWmfHasC5Spec) != 0u) ? (terrain_layer_spec * 8.0) : (fres * terrain_spec_m * terrain_layer_spec * 0.22)) *
                             ndl * shade;
        colour += sun_col * spec * draw.up.w;
      } else {
        highp vec3 n_hp = n;
        highp vec3 h_v = safe_half_vec(vec3(view), vec3(sun));
        highp float omv_s = 1.0 - clamp(dot(n_hp, vec3(view)), 0.0, 1.0);
        highp float omv_s2 = omv_s * omv_s;
        highp float terrain_gloss_aa = spec_aa_power(terrain_layer_gloss, geom_spec_var);
        highp float fres = 0.03 + 0.12 * (omv_s2 * omv_s2);
        highp float spec = safe_spec_pow(dot(n_hp, h_v), terrain_gloss_aa) *
                           (((wmf & kWmfHasC5Spec) != 0u) ? (terrain_layer_spec * 8.0) : (fres * terrain_spec_m * terrain_layer_spec * 0.22)) *
                           ndl * shade;
        colour += sun_col * float(spec) * draw.up.w;
      }
    }
  }
  if (xb1_wet_road_unified) {
    // Verified FH2 XB1 diff1norm1_road single unified PBR specular + Pre-Forward SSR (t60) evaluation:
    // zero double-counted dry+wet specular; exact XB1 log2 cubemap mip curve & RealTimeReflection blend.
    float nv_w = clamp(dot(n, view), 0.0, 1.0);
    vec3 r_w = reflect(-view, n);
    float r_w_up = dot(r_w, up);
    if (r_w_up < 0.03) r_w = normalize(r_w + up * (0.03 - r_w_up));
    float wet_mip = xb1_gloss_to_cube_mip(wet_res.gloss);
    vec3 wet_env = (frame.shadow_far_bias.z > 0.5 && (!kMobileFast || eye_dist < 65.0))
                       ? sanitize_hdr(textureLod(environment, render_to_game_dir(r_w), wet_mip).rgb, 32.0)
                       : mix(gnd_col, sky_col, smoothstep(-0.08, 0.45, dot(r_w, up))) * ibl_amb;
    if (fm3_srgb_rt) wet_env = fm3_srgb_to_lin(wet_env);
    if (frame.nextgen_flags.y >= 0.5) {
      wet_env = xb1_clamp_shadowed_ibl(wet_env, shade, max(frame.nextgen_ibl_params.x, 0.05));
    }
    float rt_refl_mag = clamp(frame.nextgen_ibl_params.z, 0.0, 1.0);
    if (!kEnvProbe && rt_refl_mag > 0.005) {
      highp vec4 ssr_clip = frame.view_projection * vec4(v_position, 1.0);
      if (ssr_clip.w > 0.05) {
        vec2 ssr_uv = vec2(ssr_clip.xy / ssr_clip.w) * 0.5 + 0.5 + wet_res.ripple_xy * 0.018;
        if (ssr_uv.x > 0.001 && ssr_uv.x < 0.999 && ssr_uv.y > 0.001 && ssr_uv.y < 0.999) {
          vec4 ssr_tap = textureLod(xb1_ssr_prefiltered, ssr_uv, clamp(wet_mip * 0.75, 0.0, 4.0));
          vec3 ssr_rgb = fm3_srgb_rt ? fm3_srgb_to_lin(max(ssr_tap.rgb, vec3(0.0))) : max(ssr_tap.rgb, vec3(0.0));
          float ssr_w = clamp(ssr_tap.a * rt_refl_mag * max(wet_res.m_wet, wet_res.m_puddle), 0.0, 1.0);
          wet_env = wet_env * (1.0 - ssr_w) + ssr_rgb * (rt_refl_mag * max(wet_res.m_wet, wet_res.m_puddle));
        }
      }
    }
    float wet_fres = xb1_lagarde_fresnel(wet_res.f0, wet_res.gloss, nv_w);
    vec3 wet_add_lin = wet_env * wet_fres * draw.up.w;
    if (ndl > 0.0) {
      highp vec3 h_wet = safe_half_vec(vec3(view), vec3(sun));
      highp float nh_w = clamp(dot(vec3(n), h_wet), 0.0, 1.0);
      highp float w_pow = min(xb1_gloss_to_spec_power(wet_res.gloss), 4096.0);
      if (frame.nextgen_flags.y >= 0.5) {
        w_pow = xb1_grad_spec_aa_pow(w_pow, n, max(frame.nextgen_ibl_params.w, 0.05));
      }
      highp float w_norm = clamp((w_pow + 2.0) * 0.0397887, 0.1, 48.0);
      highp float spec_w = min(safe_spec_pow(nh_w, w_pow) * w_norm * float(wet_fres), 16.0);
      vec3 wet_sun_lin = fm3_srgb_rt ? fm3_srgb_to_lin(sun_col) : sun_col;
      wet_add_lin += wet_sun_lin * float(spec_w) * ndl * shade * draw.up.w;
    }
    colour = fm3_srgb_rt ? fm3_lin_to_srgb(fm3_srgb_to_lin(colour) + wet_add_lin) : (colour + wet_add_lin);
    if (kEnableSsr) {
      // Pre-forward SSR already evaluated road puddles; keep post-SSR gloss <= 0.22 to prevent double-reflection
      // or ocean-wave perturbation on road surfaces (fallback <= 0.80 only if pre-forward SSR is disabled).
      surf_gloss = (rt_refl_mag > 0.005) ? min(surf_gloss, 0.22)
                                         : mix(max(surf_gloss, 0.28 * wet_res.m_wet), 0.80,
                                               smoothstep(0.15, 0.70, wet_res.m_puddle));
    }
  }
  if (is_fm3 && fm3_rdedg_mask >= 0.0) {
    // Retail UI_/RDEDG_BLND_DIFF_SPEC_BUMP_4 PS lines 402/423: colour *= mix(1.0, sat(dot(N, sunDir)), mask).
    colour *= mix(1.0, clamp(dot(n, sun), 0.0, 1.0), fm3_rdedg_mask);
  }

  // Exact retail TU4 projected vehicle road headlights (verified embedded deferred PS + H_VBLND_DECAL_MASK_BIAS_LM):
  // up to 8 nearest merged projectors, smoothstep falloff 1-(3t^2-2t^3), near_fade = sat(L.z - 1.5), N dot L facing.
  int hl_cap = kMobileFast ? ((kWorldPassMode == 2) ? 2 : 4) : 8;
  int hl_count = min(int(headlights.count_night.x + 0.5), hl_cap);
  mediump float hl_night = headlights.count_night.y;
  highp float hl_max_dist = (kWorldPassMode == 2) ? 42.0 : 75.0;
  if (!kEnvProbe && !kWorldDayOnly && hl_count > 0 && hl_night > (kMobileFast ? 0.02 : 0.004) &&
      (!kMobileFast || (eye_dist < hl_max_dist && ((flags & kFlagBillboard) == 0u)))) {
    mediump vec3 hl_sum = vec3(0.0);
    for (int i = 0; i < hl_count; ++i) {
      highp vec3 origin = headlights.beams[i].origin_range.xyz;
      highp float range = headlights.beams[i].origin_range.w;
      highp vec3 to_p = v_position - origin;
      highp float d2 = dot(to_p, to_p);
      if (d2 >= range * range || d2 < 0.04) continue;
      highp vec3 bdir = headlights.beams[i].dir_power.xyz;
      highp float fwd_dot = dot(to_p, bdir);
      float near_fade = clamp(float(fwd_dot - 1.5), 0.0, 1.0);
      if (near_fade <= 0.001) continue;
      highp vec4 c = headlights.beams[i].proj * vec4(v_position, 1.0);
      if (c.w <= 0.05) continue;
      highp vec2 buv = c.xy / c.w * 0.5 + 0.5;
      if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) continue;
      vec3 ck = texture(headlight_cookie, buv).rgb;
      highp float dist = sqrt(d2);
      float t_r = clamp(float(dist / range), 0.0, 1.0);
      float att = 1.0 - t_r * t_r * (3.0 - 2.0 * t_r);
      // Retail HeadLightParams1 sits +2.0 m above car origin (~+1.42 m above headlamp lens) for road N.L.
      highp vec3 to_hl_n = (origin + up * 1.42) - v_position;
      float facing = clamp(dot(n, vec3(normalize(to_hl_n))), 0.0, 1.0);
      float gobo_w = 1.0;
      if (kWorldNextGen && (uint(frame.nextgen_flags.x + 0.5) & 16384u) != 0u) {
        // FH2 XB1 headlight shadow/horizon occlusion + live 2x2 512x512 D32 spot-shadow atlas 4-tap PCF + analytic gobo.
        float geom_vis = smoothstep(-0.04, 0.14, dot(n_geom, vec3(normalize(origin - v_position))));
        int hl_tile = int(floor(headlights.beams[i].color.w + 0.5));
        if (hl_tile >= 0 && hl_tile < 4 && headlights.count_night.w > 0.5) {
          highp vec3 hl_pos = v_position + n_geom * 0.08;
          geom_vis *= xb1_eval_headlight_atlas_pcf(headlight_shadow_atlas, headlights.shadow_vp[hl_tile], hl_pos,
                                                   hl_tile, facing);
        }
        facing *= geom_vis;
        gobo_w = xb1_eval_headlight_gobo(buv);
      }
      vec3 beam_l = min(ck * headlights.beams[i].color.rgb * (att * near_fade * gobo_w * headlights.beams[i].dir_power.w), vec3(4.0));
      hl_sum += beam_l * facing;
    }
    colour += albedo_shaded * hl_sum * hl_night * draw.up.w;
  }

  // FH2 Xbox One Clustered Forward+ dynamic local lights (streetlamps, brake/festival lights; 0 cost on Retail Pure).
  if (kWorldNextGen && !kEnvProbe && !kWorldDayOnly && fplus.grid_dims.w > 0u && (flags & kFlagBillboard) == 0u) {
    uint cid = xb1_eval_cluster_id(gl_FragCoord.xy, v_position, frame.eye.xyz, fplus.cam_fwd_near.xyz,
                                   fplus.cam_fwd_near.w, fplus.depth_params, fplus.grid_dims);
    uint packed = fplus.cluster_grid[min(cid, 3071u)];
    uint c_off = packed >> 8u;
    uint c_cnt = min(packed & 0xFFu, 32u);
    if (c_cnt > 0u) {
      mediump vec3 fp_diff = vec3(0.0);
      mediump vec3 fp_spec = vec3(0.0);
      mediump float fp_spec_pow = is_road_pix ? 24.0 : 14.0;
      mediump float fp_spec_gain =
          is_road_pix ? (0.28 * road_layer_spec * road_spec_mod * spec_mask)
                      : (refl_strength > 0.01 ? (0.35 * refl_mask) : (has_real_spec ? (0.12 * spec_mask) : 0.0));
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
                                                   v_position + n_geom * 0.08, stile, max(dot(n, ldir), 0.0));
          }
          if (spot_w <= 0.002) continue;
        }
        mediump float ratio = float(d2 / r2);
        mediump float win = clamp(1.0 - ratio * ratio, 0.0, 1.0);
        mediump float att = (win * win) / float(1.0 + max(float(L.spot_params.w), 0.016) * d2);
        mediump float ndl_l = (ltype > 0.5 && ltype < 1.5) ? (0.45 + 0.55 * max(dot(n, ldir), 0.0))
                                                           : max(dot(n, ldir), 0.0);
        if (ndl_l <= 0.001) continue;
        mediump vec3 lcol = vec3(L.color_type.rgb) * (att * spot_w);
        fp_diff += lcol * ndl_l;
        if (!kMobileFast && fp_spec_gain > 0.005 && L.spot_params.y > 0.005) {
          vec3 H_l = safe_half_vec(ldir, view);
          mediump float nh_l = clamp(dot(n, H_l), 0.0, 1.0);
          fp_spec += lcol * float(safe_spec_pow(nh_l, fp_spec_pow)) * (fp_spec_gain * ndl_l * float(L.spot_params.y));
        }
      }
      colour += (albedo_shaded * fp_diff + fp_spec) * ao * draw.up.w;
    }
  }

  // Dynamic vehicle point lights (brake, reverse, backfire spill) on nearby roads, walls & tunnels (WLD-07).
  if (!kEnvProbe && !kWorldDayOnly && dyn_count > 0 && (flags & kFlagBillboard) == 0u) {
    mediump vec3 dyn_diff = vec3(0.0);
    mediump vec3 dyn_spec = vec3(0.0);
    mediump float w_spec_pow = is_road_pix ? 24.0 : 14.0;
    mediump float w_spec_gain =
        is_road_pix ? (0.28 * road_layer_spec * road_spec_mod * spec_mask)
                    : (refl_strength > 0.01 ? (0.35 * refl_mask) : (has_real_spec ? (0.12 * spec_mask) : 0.0));
    mediump float day_sun_w = (frame.ground_color.w >= -0.5 ? 1.0 : 0.0) *
                              smoothstep(0.06, 0.30, dot(up, sun)) *
                              (1.0 - clamp(frame.sky_color.w, 0.0, 1.0));
    for (int i = 0; i < dyn_count; ++i) {
      highp vec3 lpos = frame.dyn_light_pos[i].xyz;
      highp float radius = max(frame.dyn_light_pos[i].w, 0.5);
      highp vec3 to_l = lpos - v_position;
      highp float d2 = dot(to_l, to_l);
      highp float r2 = radius * radius;
      if (d2 >= r2 || d2 < 1e-4) continue;
      highp float dist = sqrt(d2);
      vec3 L = vec3(to_l / dist);
      mediump float ndl_l = max(dot(n, L), 0.0);
      if (ndl_l <= 0.001) continue;
      mediump float ratio = float(d2 / r2);
      mediump float win = clamp(1.0 - ratio * ratio, 0.0, 1.0);
      mediump float att = (win * win) / float(1.0 + 0.016 * d2);
      mediump vec3 raw_lc = frame.dyn_light_col[i].rgb;
      bool is_red_brake = (raw_lc.r > raw_lc.g * 4.5) && (raw_lc.r > raw_lc.b * 6.0);
      mediump float dyn_day_atten = is_red_brake ? mix(1.0, 0.05, day_sun_w) : mix(1.0, 0.65, day_sun_w);
      mediump vec3 lcol = raw_lc * (att * dyn_day_atten);
      dyn_diff += lcol * ndl_l;
      if (!kMobileFast && w_spec_gain > 0.005) {
        vec3 H_l = safe_half_vec(L, view);
        mediump float nh_l = clamp(dot(n, H_l), 0.0, 1.0);
        mediump float spec_s = max(frame.dyn_light_col[i].w, 0.0);
        dyn_spec += lcol * float(safe_spec_pow(nh_l, w_spec_pow)) * (w_spec_gain * ndl_l * spec_s);
      }
    }
    colour += (albedo_shaded * dyn_diff + dyn_spec) * ao * draw.up.w;
  }

  // Staggered dusk/dawn self-emissive EmissiveMapSampler (slot 3; lit windows & neon signs).
  // Exact retail H_DIFF_SPEC_EMISSIVE_2 PS[4]: em * (c360_0.z * EmissiveSwitchOnThreshold.z) * win_lit.
  if (has_em && !(kMobileFast && kWorldPassMode == 2 && kWorldDayOnly)) {
    float lit_flag = smoothstep(v_emissive_thresh - 0.04, v_emissive_thresh + 0.04, frame.emissive_switch.x);
    float em_gain = max(lit_flag, emissive_force);
    if (em_gain > 0.002) {
      highp vec2 em_uv = v_uv0 * draw.tint.xy;
      vec3 em = has_lm ? texture(layer_c, em_uv).rgb : texture(light_map, em_uv).rgb;
      float em_c0_z = (world_materials[mat_idx].c0.z > 0.001) ? world_materials[mat_idx].c0.z : 1.0;
      colour += em * em_gain * (em_c0_z * frame.fog_scatter_range.w) * draw.up.w;
    }
  } else if (!kWorldDayOnly && ((wmf_hi & kWmfHiReflEmissive) != 0u) && has_real_spec) {
    // Exact retail H_DIFF_SPEC_REFL_EMISSIVE_AO_4[_LM] PS[4]: r6.x = saturate(c253.y + r5.z) (c253.y = -0.25).
    float win_m = clamp(spec_mask - 0.25, 0.0, 1.0);
    float win_lit = smoothstep(v_emissive_thresh - 0.04, v_emissive_thresh + 0.04, frame.emissive_switch.x);
    if (win_m > 0.001 && win_lit > 0.002) {
      float em_c0_z = (world_materials[mat_idx].c0.z > 0.001) ? world_materials[mat_idx].c0.z : 1.0;
      colour += vec3(0.81, 0.50, 0.32) * (win_m * win_m * win_lit * em_c0_z * frame.fog_scatter_range.w) * draw.up.w;
    }
  }

  // The hub rooms' interiors (day_night_post -1; Q222, decoded H_INT_*
  // pixel shaders): no sun, the light baked in the Light_Map at TEXCOORD2
  // over the AO's green channel lifting the room's LightAmbient,
  // albedo x c0.z x (LM + (AO + 0.05) x ambient); the emissive surfaces add
  // their EmissiveMap (at the diffuse's UV) x c0.z. params.w holds (c0.z,
  // c2.x); the cube reflection (c2.x, lit by the absent sun and the
  // ambient) is left out. H_INT_ROAD (the paint shop's floor) lifts by a
  // sky / ground hemisphere instead; both take the frame's ambient here.
  if (!kWorldDayOnly && (kWorldPassMode != 2) && frame.ground_color.w < -0.5 && (has_lm || has_em)) {
    vec2 ip = unpackHalf2x16(floatBitsToUint(draw.params.w));
    vec3 amb = frame.ambient_color.rgb;
    if (has_lm) {
      float ao_i = (flags & kFlagAoMap) != 0u ? texture(ao_map, v_uv2).g : 1.0;
      colour = t.rgb * ip.x * (sample_light_map_clamp(v_uv2).rgb + (ao_i + 0.05) * amb);
      if (has_em) colour += texture(layer_c, v_uv0 * draw.tint.xy).rgb * ip.x;
    } else {
      colour = t.rgb * ip.x * amb + texture(light_map, v_uv0 * draw.tint.xy).rgb * ip.x;
    }
    colour *= draw.up.w;
  }

  if (frame.track_crowd_light.w > 0.5 && blend == kOpaque && flags == (kFlagTextured | kFlagLightMap) &&
      abs(draw.params.w - 1.0) < 0.001) {
    mediump float crowd_u = clamp(0.5 + 0.5 * dot(n, up), 0.0, 1.0);
    mediump vec3 c_dark = clamp(frame.track_crowd_dark.rgb, vec3(0.20), vec3(1.5));
    mediump vec3 c_light = clamp(frame.track_crowd_light.rgb, vec3(0.50), vec3(2.0));
    mediump vec3 c_def = mix(vec3(0.501, 0.521, 0.541), vec3(1.5, 1.5, 1.5), crowd_u);
    colour *= clamp(mix(c_dark, c_light, crowd_u) / max(c_def, vec3(0.1)), vec3(0.55), vec3(1.55));
  }

  colour = apply_haze_dir(colour, eye_dist, -view, up, sun);

  float alpha = 1.0;
#ifndef OPAQUE_NO_DISCARD
  if (kWorldPassMode == 2 || (kWorldPassMode == 3 && blend == kCoverage)) {
    alpha = a2c_alpha;
  } else if ((kWorldPassMode == 3 || kWorldPassMode == 5) && blend == kAlpha) {
    // Retail H_VBLND_DECAL* vs H_VBLND_*_OPAC* (verified .fxobj microcode):
    if ((flags & kFlagVertexFade) != 0u && (flags & kFlagAuxSplat) != 0u && (wmf & kWmfDecalNoise) != 0u) {
      bool has_c4 = (wmf & kWmfHasRoadC4) != 0u;
      vec2 c4 = has_c4 ? world_materials[mat_idx].c4.xy : unpackHalf2x16(floatBitsToUint(draw.params.w));
      vec4 mask_s = texture(splat_map, v_uv0 * draw.tint.zw);
      if ((wmf & kWmfVblndOpac) != 0u) {
        // Exact H_VBLND_NORM_MASK_OPAC_BIAS_LM[#4]: 1 - sat(0.5 + (COLOR0.r - 0.5)*c4.x + (Noise.r - 0.5)*c4.y).
        float fade = (!has_c4 && c4.y < 0.0)
                         ? (1.0 - clamp(v_colour.r, 0.0, 1.0)) * ((mask_s.a < 0.99) ? mask_s.a : mask_s.r)
                         : (1.0 - clamp(0.5 + (v_colour.r - 0.5) * c4.x + (mask_s.r - 0.5) * c4.y, 0.0, 1.0));
        alpha = t.a * fade;
      } else if (!has_c4 && c4.y < 0.0) {
        float mask_val = (mask_s.a < 0.99) ? mask_s.a : mask_s.r;
        alpha = t.a * mask_val * clamp(v_colour.a, 0.0, 1.0);
      } else {
        // Exact H_VBLND_DECAL_MASK_BIAS_LM[#4]: 1 - sat(0.5 + (0.5 - COLOR0.a)*c4.x + (Noise.r - 0.5)*c4.y).
        float fade = 1.0 - clamp(0.5 + (0.5 - v_colour.a) * c4.x + (mask_s.r - 0.5) * c4.y, 0.0, 1.0);
        alpha = t.a * fade;
      }
    } else if ((flags & kFlagVertexFade) != 0u) {
      vec2 c4 = unpackHalf2x16(floatBitsToUint(draw.params.w));
      float gain = (abs(c4.x) > 1e-4) ? c4.x : 1.0;
      float fade = ((wmf & kWmfVblndOpac) != 0u)
                       ? (1.0 - clamp(0.5 + (v_colour.r - 0.5) * gain, 0.0, 1.0))
                       : clamp(0.5 + (v_colour.a - 0.5) * gain, 0.0, 1.0);
      alpha = t.a * fade;
    } else if ((wmf_hi & kWmfHiFm3RoadOpac) != 0u || is_fm3) {
      // Retail FM3 RDDET_DIFF_OPAC_2 (#605) & RDLINE_BLND_DIFF_OPAC_2 (#607): oC0.w = Diffuse_TextureSampler.a.
      alpha = clamp(t.a, 0.0, 1.0);
    } else if ((flags & kFlagRoad) != 0u) {
      // H_ROAD_*_BLEND_* shoulder skirts fade by (1 - COLOR0.b) * (1 - smoothstep(100, 200, eye_dist)),
      // with raw uninverted COLOR0.b preserved by world.cpp (B=0 at opaque shoulder seam, B=1 at outer edge).
      alpha = (1.0 - clamp(v_colour.b, 0.0, 1.0)) * (1.0 - smoothstep(100.0, 200.0, float(eye_dist)));
    } else if ((flags & kFlagVertexLit) != 0u) {
      // kFlagVertexLit already stores v_colour.a in t.a; do not square alpha.
      alpha = clamp(t.a, 0.0, 1.0);
    } else {
      alpha = t.a * v_colour.a;
    }
  }
#endif
  vec3 encoded = out_rgb(colour);
  // Blended draws are premultiplied (ONE, ONE_MINUS_SRC_ALPHA); opaque HDR encodes surface gloss in .a for Hi-Z SSR.
  if (blend == kAlpha) {
    final_out = vec4(encoded * alpha, alpha);
  } else if (blend == kOpaque && kLinearOut) {
    final_out = vec4(encoded, surf_gloss);
  } else {
    final_out = vec4(encoded, alpha);
  }
#ifndef OPAQUE_NO_DISCARD
  }  // !kAdditive
#endif

  return final_out;
}
