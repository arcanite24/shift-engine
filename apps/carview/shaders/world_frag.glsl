// World fragment shader dispatch root (shared by world.frag, world_opaque.frag, world_gpu*.frag).
// Organized into clean retail .fxobj shader family modules under world_families/.
#include "world_families/world_common.glsl"
#include "world_families/world_pbr_xb1.glsl"
#include "world_families/world_wetness_xb1.glsl"
#include "world_families/world_foliage_family.glsl"
#include "world_families/world_water_family.glsl"
#include "world_families/world_terrain_road_family.glsl"

void main() {
#ifdef GPU_DRIVEN
  draw.model = push.model;
  draw.sun = push.sun;
  draw.up = push.up;
  draw.tint = items[v_draw].tint;
  draw.params = items[v_draw].params;
  g_tex0 = items[v_draw].tex0;
  g_tex1 = items[v_draw].tex1;
  draw.sun.w = (g_tex1.w & 1u) != 0u ? push.swap_pad.x : 2.0;
#endif
  uint blend = uint(round(draw.params.x)) & 3u;
  uint flags = uint(round(draw.params.y));
  uint mat_idx = v_mat_id < 4096u ? v_mat_id : 0u;
#ifdef OPAQUE_NO_DISCARD
  uvec4 wmeta = world_materials[mat_idx].meta;
  uint wmf = wmeta.x;
  bool need_quad_uv_deriv = !kMobileFast && kEnableHexTiling && (kWorldPassMode != 4);
  bool need_quad_pos_deriv = !kMobileFast && kEnableHexTiling && (kWorldPassMode != 4);
#else
  bool need_quad_uv_deriv =
      (kWorldPassMode != 4) && !(kMobileFast && kWorldPassMode == 2) &&
      (!kMobileFast || ((flags & (kFlagNormalMap | kFlagSpecMap | kFlagWater)) != 0u));
  bool need_quad_pos_deriv =
      (kWorldPassMode != 4) && !(kMobileFast && kWorldPassMode == 2) &&
      (!kMobileFast || ((flags & kFlagNormalMap) != 0u));
#endif
  highp vec3 dp1_quad = need_quad_pos_deriv ? dFdx(v_position) : vec3(0.0);
  highp vec3 dp2_quad = need_quad_pos_deriv ? dFdy(v_position) : vec3(0.0);
  highp vec2 uv0_dx_quad = need_quad_uv_deriv ? dFdx(v_uv0) : vec2(0.0);
  highp vec2 uv0_dy_quad = need_quad_uv_deriv ? dFdy(v_uv0) : vec2(0.0);
  bool has_v_normal = dot(v_normal, v_normal) > 1e-8;
  bool need_geom_spec_aa = !kEnvProbe && !kMobileFast && (kWorldPassMode != 2) && (kWorldPassMode != 4) &&
                           ((flags & (kFlagBillboard | kFlagSky | kFlagUnlitVertexColor)) == 0u);
  highp vec3 v_norm_dir = (need_geom_spec_aa && has_v_normal) ? normalize(v_normal) : vec3(0.0, 1.0, 0.0);
  highp vec3 dndx_q = need_geom_spec_aa ? dFdx(v_norm_dir) : vec3(0.0);
  highp vec3 dndy_q = need_geom_spec_aa ? dFdy(v_norm_dir) : vec3(0.0);
  highp float geom_spec_var = min(0.18, 0.25 * (dot(dndx_q, dndx_q) + dot(dndy_q, dndy_q)));

  vec4 early_cutout_t = vec4(1.0);
  float early_a2c_alpha = 1.0;
  bool have_early_cutout = false;
#ifndef OPAQUE_NO_DISCARD
  if (kWorldPassMode != 2 && kWorldPassMode != 4 && kWorldPassMode != 5 && (flags & kFlagSky) != 0u) {
    out_color = vec4(out_rgb(sky_colour(normalize(v_position), normalize(draw.up.xyz), normalize(draw.sun.xyz))), 1.0);
  } else {
  const bool is_proc_veg = ((flags & (kFlagBillboard | kFlagGrass)) == (kFlagBillboard | kFlagGrass));
  if ((kWorldPassMode == 2 || kWorldPassMode == 4) && (flags & kFlagTextured) != 0u && blend == kCoverage) {
    early_cutout_t = ((flags & kFlagBillboard) != 0u) ? sample_albedo_clamp(v_uv0 * draw.tint.xy)
                                                      : texture(albedo, v_uv0 * draw.tint.xy);
    if (is_proc_veg) {
      early_a2c_alpha = early_cutout_t.a * clamp(v_fade.x, 0.0, 1.0);
      if (((kWorldPassMode != 2 || kMobileFast) && (flags & kFlagAlphaTest) != 0u && early_a2c_alpha < 0.5) ||
          early_a2c_alpha <= 0.004)
        discard;
    } else {
      if (kMobileFast) {
        early_a2c_alpha = (early_cutout_t.a >= 0.85) ? 1.0 : clamp((early_cutout_t.a - 0.36) * 8.0, 0.0, 1.0);
      } else {
        float a_fw_e = clamp(max(fwidth(early_cutout_t.a), 1e-4), 0.12, 0.35);
        early_a2c_alpha = (early_cutout_t.a >= 0.85) ? 1.0 : clamp((early_cutout_t.a - 0.42) / a_fw_e + 0.5, 0.0, 1.0);
      }
      if (((kWorldPassMode != 2 || kMobileFast) && (flags & kFlagAlphaTest) != 0u && early_cutout_t.a < 0.42) ||
          early_a2c_alpha <= 0.004)
        discard;
    }
    have_early_cutout = true;
  }
  uvec4 wmeta = (kWorldPassMode == 4) ? uvec4(0u) : world_materials[mat_idx].meta;
  uint wmf = wmeta.x;
  if (kWorldPassMode != 4 && (wmf & (1u << 20)) != 0u && !gl_FrontFacing) discard;
  float swap = draw.sun.w;
  bool has_swap_dither = (swap < 1.5 || swap > 2.5);
  bool has_pvs_dither = !is_proc_veg && (kWorldPassMode != 4) && (v_fade.y < -0.5);
  bool has_lod_dither = false;
  if (!is_proc_veg) {
    if ((flags & kFlagBillboard) != 0u) {
      has_lod_dither = (v_fade.x < 0.999) || (v_fade.y > 0.001);
    } else if (has_pvs_dither) {
      has_lod_dither = true;
    } else if (frame.world_fade.y > 0.0 && kWorldPassMode != 4) {
      if ((flags & kFlagLodNear) != 0u) has_lod_dither = (v_fade.x > 0.001);
      else if ((flags & kFlagLodFar) != 0u) has_lod_dither = (v_fade.y > 0.001) || (v_fade.x < 0.999);
      else if ((flags & kFlagLodOne) != 0u) has_lod_dither = (v_fade.y > 0.001);
    }
  }
  if (has_swap_dither || has_lod_dither) {
    // Low-res mirror/env-probe RTs use a clean 0.5 cutover to avoid coarse screen-door grid holes.
    float door = kEnvProbe ? 0.5 : dither_threshold();
    if (swap < 1.5 ? door >= swap : swap > 2.5 && door < swap - 3.0) discard;
    if (!is_proc_veg && (flags & kFlagBillboard) != 0u) {
      if (door >= v_fade.x || door < v_fade.y) discard;
    } else if (has_pvs_dither) {
      if (v_fade.y < -1.5 ? door >= v_fade.x : door < v_fade.x) discard;
    } else if (!is_proc_veg && kWorldPassMode != 4 && (flags & (kFlagLodNear | kFlagLodFar | kFlagLodOne)) != 0u && frame.world_fade.y > 0.0) {
      float s = v_fade.x, e = v_fade.y;
      if ((flags & kFlagLodNear) != 0u ? door < s : door < e || ((flags & kFlagLodFar) != 0u && door >= s)) discard;
    }
  }
  if (kWorldPassMode == 4) {
    out_color = eval_world_tree_billboard(early_cutout_t, early_a2c_alpha);
  } else if (is_proc_veg) {
    out_color = eval_world_proc_vegetation(flags, have_early_cutout, early_cutout_t, early_a2c_alpha);
  } else if (kMobileFast && kWorldPassMode == 2) {
    out_color = eval_world_mobile_coverage(blend, flags, have_early_cutout, early_cutout_t, early_a2c_alpha);
  } else {
#endif
  if (kWorldPassMode != 2 && blend != kAlpha && (flags & kFlagUnlitVertexColor) != 0u && (flags & kFlagTextured) != 0u) {
    out_color = eval_world_anim_led(flags);
  } else {
#ifndef OPAQUE_NO_DISCARD
  if (kWorldPassMode != 2 && (flags & kFlagUnlitVertexColor) != 0u) {
    out_color = eval_world_unlit_overlay(flags);
  } else {
#endif
  vec3 up = normalize(draw.up.xyz);
  vec3 sun = normalize(draw.sun.xyz);
  highp vec3 to_eye = frame.eye.xyz - v_position;
  highp float eye_dist = length(to_eye);
  vec3 view = vec3(to_eye / max(eye_dist, 1e-4));
  vec3 n_geom;
  if (has_v_normal) {
    n_geom = need_geom_spec_aa ? vec3(v_norm_dir) : normalize(v_normal);
  } else {
#ifdef OPAQUE_NO_DISCARD
    highp vec3 fn = need_quad_pos_deriv ? cross(dp1_quad, dp2_quad) : cross(dFdx(v_position), dFdy(v_position));
#else
    highp vec3 fn = cross(dp1_quad, dp2_quad);
#endif
    n_geom = dot(fn, fn) > 1e-10 ? vec3(normalize(fn)) : up;
  }
  if ((blend == kCoverage || (blend == kAlpha && (flags & kFlagWater) == 0u) || (flags & kFlagAnimFlag) != 0u) &&
      (flags & kFlagBillboard) == 0u && dot(n_geom, view) < 0.0) {
    n_geom = -n_geom;
  }
  bool is_fm3 = kWorldFm3Fm4 && ((frame.fog_params.w < -0.5) || ((wmeta.z & kWmfHiFm4Circuit) != 0u));
  vec3 sun_col = frame.sun_color.w >= 0.0 ? frame.sun_color.rgb : kSunColour;
  vec3 sky_col = frame.sun_color.w >= 0.0 ? frame.sky_color.rgb : kSkyColour;
  vec3 gnd_col = frame.sun_color.w >= 0.0 ? frame.ground_color.rgb : kGroundColour;
  if (!is_fm3 && frame.track_light_color.w > 0.5) sun_col *= frame.track_light_color.rgb;
  if (!is_fm3 && frame.track_dark_color.w > 0.001) {
    gnd_col = mix(gnd_col, frame.track_dark_color.rgb, clamp(frame.track_dark_color.w, 0.0, 1.0));
  }
  float shadow_scale = frame.sun_color.w >= 0.0 ? clamp(frame.sun_color.w, 0.0, 1.0) : clamp(frame.shadow.z, 0.0, 1.0);
#ifndef OPAQUE_NO_DISCARD
  if (kWorldPassMode == 3 && (flags & kFlagWater) != 0u) {
    out_color = eval_world_water_family(blend, flags, mat_idx, wmf, up, sun, view, n_geom, eye_dist, sun_col, sky_col,
                                        gnd_col, shadow_scale, uv0_dx_quad, uv0_dy_quad);
  } else {
#endif
  out_color = eval_world_terrain_road_family(blend, flags, mat_idx, wmeta, wmf, up, sun, view, n_geom, eye_dist, sun_col,
                                             sky_col, gnd_col, shadow_scale, dp1_quad, dp2_quad, uv0_dx_quad,
                                             uv0_dy_quad, geom_spec_var, have_early_cutout, early_cutout_t,
                                             early_a2c_alpha);
#ifndef OPAQUE_NO_DISCARD
  }
  }
#endif
  }
#ifndef OPAQUE_NO_DISCARD
  }
  }
#endif
}
