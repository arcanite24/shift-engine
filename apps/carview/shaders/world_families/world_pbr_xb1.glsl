// FH2 Xbox One (Durango ForzaTech) clean-room PBR & IBL shading helpers.
// Strictly opt-in via frame.nextgen_flags (zero behavioral change when Next-Gen PBR tier is Retail/Off).

// Shadowed specular IBL luminance clamp preserving Rec.709 hue:
//   luma = dot(rgb, (0.2125, 0.7154, 0.0721)) + 1e-4
//   out  = mix(rgb * clamp(1 / luma, 0, 1) * max_in_shadow, rgb, shadow_vis)
vec3 xb1_clamp_shadowed_ibl(vec3 env_rgb, float shadow_vis, float max_in_shadow) {
  float luma = dot(max(env_rgb, vec3(0.0)), vec3(0.2125, 0.7154, 0.0721)) + 0.0001;
  vec3 norm_rgb = max(env_rgb, vec3(0.0)) * clamp(1.0 / luma, 0.0, 1.0);
  return mix(norm_rgb * max(max_in_shadow, 0.0), max(env_rgb, vec3(0.0)), clamp(shadow_vis, 0.0, 1.0));
}

// Lagarde roughness-attenuated IBL Fresnel: f0 + (max(f0, 0.75 * gloss) - f0) * (1 - N.V)^5.
float xb1_lagarde_fresnel(float f0, float gloss, float ndotv) {
  float omv = 1.0 - clamp(ndotv, 0.0, 1.0);
  float omv2 = omv * omv;
  return f0 + (max(f0, 0.75 * clamp(gloss, 0.0, 1.0)) - f0) * (omv2 * omv2 * omv);
}

// Screen-space normal-gradient Specular AA suppressing distant micro-detail shimmer.
float xb1_grad_spec_aa(float gloss, vec3 n_world, float k_grad) {
  float grad_l = max(length(dFdx(n_world)), length(dFdy(n_world)));
  return clamp(gloss, 0.0, 1.0) * (1.0 - clamp(grad_l * k_grad, 0.0, 1.0));
}

// Energy-conserving dual-lobe clearcoat transmission attenuating underlying metallic basecoat.
float xb1_clearcoat_transmission(float coat_mask, float f_coat) {
  return clamp(1.0 - clamp(coat_mask, 0.0, 1.0) * clamp(f_coat, 0.0, 1.0), 0.0, 1.0);
}

float xb1_cloud_hash21(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

float xb1_cloud_noise(vec2 p) {
  vec2 i = floor(p);
  vec2 f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(xb1_cloud_hash21(i), xb1_cloud_hash21(i + vec2(1.0, 0.0)), u.x),
             mix(xb1_cloud_hash21(i + vec2(0.0, 1.0)), xb1_cloud_hash21(i + vec2(1.0, 1.0)), u.x), u.y);
}

// FH2 Xbox One scrolling world-XZ projected cloud shadows (faded AtCameraIntensity -> FullIntensityDistance).
float xb1_eval_cloud_shadow(highp vec2 world_xz, highp float eye_dist, highp float t_sec, vec2 wind_xz,
                            float cloud_intensity, bool dual_layer) {
  float ci = clamp(cloud_intensity, 0.0, 1.0);
  if (ci <= 0.001) return 1.0;
  float wl = length(wind_xz);
  vec2 wd = (wl > 1e-4) ? (wind_xz / wl) : vec2(0.8, 0.6);
  float cov = xb1_cloud_noise(world_xz * 0.0028 + wd * (t_sec * 0.018));
  if (dual_layer) {
    cov = cov * 0.65 + xb1_cloud_noise(world_xz * 0.0061 + wd * (t_sec * 0.031) + vec2(17.3, -9.1)) * 0.35;
  }
  float mask = smoothstep(0.46, 0.78, cov);
  float dist_w = mix(0.35, 1.0, smoothstep(8.0, 120.0, float(eye_dist)));
  return clamp(1.0 - mask * ci * dist_w, 0.25, 1.0);
}

// FH2 Xbox One foliage Half-Lambert backlit SSS transmission (Misc.VegetationTranslucency = 0.20):
//   albedo * (1 - albedo) * (1 - F0) * s_trans * sat(dot(-N, L)*(1 - 0.5*hl) + 0.5*hl) * sun_col * shadow.
vec3 xb1_foliage_backlit_sss(vec3 alb, vec3 n_dir, vec3 sun_dir, vec3 sun_col, float shadow_vis, float s_trans) {
  if (s_trans <= 1e-4) return vec3(0.0);
  vec3 a = clamp(alb, vec3(0.0), vec3(1.0));
  float wrap_back = clamp(dot(-n_dir, sun_dir) * 0.75 + 0.25, 0.0, 1.0);
  return a * (vec3(1.0) - a) * (0.96 * s_trans * wrap_back * clamp(shadow_vis, 0.0, 1.0)) * max(sun_col, vec3(0.0));
}
