// FH2 Xbox One (Durango ForzaTech) clean-room PBR & IBL shading helpers.
// Strictly opt-in via frame.nextgen_flags (zero behavioral change when Next-Gen PBR tier is Retail/Off).

// Shadowed specular IBL luminance clamp preserving Rec.709 hue (monotonic upper clamp):
//   luma  = dot(rgb, (0.2125, 0.7154, 0.0721)) + 1e-4
//   scale = min(1.0, max_in_shadow / luma)
//   out   = mix(rgb * scale, rgb, shadow_vis)
vec3 xb1_clamp_shadowed_ibl(vec3 env_rgb, float shadow_vis, float max_in_shadow) {
  vec3 e = max(env_rgb, vec3(0.0));
  float luma = dot(e, vec3(0.2125, 0.7154, 0.0721)) + 0.0001;
  float scale = min(1.0, max(max_in_shadow, 0.0) / luma);
  return mix(e * scale, e, clamp(shadow_vis, 0.0, 1.0));
}

// Lagarde roughness-attenuated IBL Fresnel: f0 + (max(f0, 0.75 * gloss) - f0) * (1 - N.V)^5.
float xb1_lagarde_fresnel(float f0, float gloss, float ndotv) {
  float omv = 1.0 - clamp(ndotv, 0.0, 1.0);
  float omv2 = omv * omv;
  return f0 + (max(f0, 0.75 * clamp(gloss, 0.0, 1.0)) - f0) * (omv2 * omv2 * omv);
}

// Exact FH2 XB1 normal-gradient Specular AA cap on Blinn-Phong exponent:
//   g = max(max(|dFdxFine(N)|), max(|dFdyFine(N)|))
//   max_spec_pow_aa = GradientSpecAmount / max(g * g, 1e-8)
highp float xb1_grad_spec_aa_pow(highp float spec_pow, vec3 n_world, float k_grad) {
  vec3 dx = abs(dFdxFine(n_world));
  vec3 dy = abs(dFdyFine(n_world));
  float g = max(max(dx.x, max(dx.y, dx.z)), max(dy.x, max(dy.y, dy.z)));
  float g2 = max(g * g, 1e-8);
  highp float max_pow = max(k_grad, 1e-4) / g2;
  return min(spec_pow, max(max_pow, 1.0));
}

// Screen-space normal-gradient Specular AA in XB1 gloss space [0..1].
float xb1_grad_spec_aa(float gloss, vec3 n_world, float k_grad) {
  float gc = clamp(gloss, 0.0, 1.0);
  highp float raw_pow = exp2(1.0 + 13.684211 * gc) * 4.0;
  highp float aa_pow = xb1_grad_spec_aa_pow(raw_pow, n_world, k_grad);
  float aa_g = (log2(max(aa_pow * 0.25, 2.0)) - 1.0) / 13.684211;
  return clamp(min(gc, aa_g), 0.0, 1.0);
}

// Exact XB1 log2 specular cubemap mip curve:
//   mip = 1 - 0.5 * log2(min(1, exp2(1 + 13.684211 * g) * 2^-14)) - smoothstep(0.95, 1, g)
float xb1_pbr_gloss_to_cube_mip(float g) {
  float gc = clamp(g, 0.0, 1.0);
  float term = min(1.0, exp2(1.0 + 13.684211 * gc) * 0.00006103515625);
  return clamp(1.0 - 0.5 * log2(max(term, 1e-6)) - smoothstep(0.95, 1.0, gc), 0.0, 6.0);
}

// Energy-conserving dual-lobe clearcoat transmission attenuating underlying metallic basecoat:
//   T = 1.0 - coat_mask * F_coat (fed unmasked F_coat to avoid coat_mask^2 attenuation error).
float xb1_clearcoat_transmission(float coat_mask, float f_coat) {
  return clamp(1.0 - clamp(coat_mask, 0.0, 1.0) * clamp(f_coat, 0.0, 1.0), 0.0, 1.0);
}

// Spatial car-body lamp RadiosityMap bounce (replaces kLamp self-brighten hack):
// active head/tail-brake/indicator channels illuminate adjacent fenders & bumpers in car-local coords.
vec3 xb1_eval_car_radiosity(vec3 local_pos, vec3 n_local, vec3 base_rgb, vec4 lamp_intensities) {
  float head_i = clamp(lamp_intensities.x, 0.0, 1.5);
  float tail_i = clamp(lamp_intensities.y, 0.0, 1.5);
  float ind_l = clamp(lamp_intensities.z, 0.0, 1.5);
  float ind_r = clamp(lamp_intensities.w, 0.0, 1.5);
  if ((head_i + tail_i + ind_l + ind_r) <= 0.005) return vec3(0.0);
  float ax = abs(local_pos.x);
  // 3-channel spatial masks anchored to front headlight pods (-z), rear tail/brake pods (+z), and corners.
  float m_head = exp(-dot(vec3(ax - 0.64, (local_pos.y - 0.60) * 1.4, local_pos.z + 1.88),
                          vec3(ax - 0.64, (local_pos.y - 0.60) * 1.4, local_pos.z + 1.88)) * 3.8) *
                 smoothstep(1.15, 1.55, -local_pos.z) * (0.45 + 0.55 * clamp(-n_local.z * 0.5 + 0.5, 0.0, 1.0));
  float m_tail = exp(-dot(vec3(ax - 0.64, (local_pos.y - 0.72) * 1.4, local_pos.z - 1.88),
                          vec3(ax - 0.64, (local_pos.y - 0.72) * 1.4, local_pos.z - 1.88)) * 3.8) *
                 smoothstep(1.15, 1.55, local_pos.z) * (0.45 + 0.55 * clamp(n_local.z * 0.5 + 0.5, 0.0, 1.0));
  float corner_z = max(smoothstep(1.25, 1.75, local_pos.z), smoothstep(1.25, 1.75, -local_pos.z));
  float il_x = local_pos.x + 0.72;
  float ir_x = local_pos.x - 0.72;
  float ind_y = local_pos.y - 0.66;
  float m_ind_l = exp(-(il_x * il_x) * 6.5 - (ind_y * ind_y) * 5.0) * corner_z;
  float m_ind_r = exp(-(ir_x * ir_x) * 6.5 - (ind_y * ind_y) * 5.0) * corner_z;
  vec3 tint_head = vec3(1.00, 0.94, 0.84) * (m_head * head_i * 0.42);
  vec3 tint_tail = vec3(1.00, 0.12, 0.06) * (m_tail * tail_i * 0.48);
  vec3 tint_ind = vec3(1.00, 0.52, 0.06) * ((m_ind_l * ind_l + m_ind_r * ind_r) * 0.36);
  return max(base_rgb, vec3(0.06)) * (tint_head + tint_tail + tint_ind);
}

highp float xb1_cloud_hash21(highp vec2 p) {
  highp vec2 pw = mod(p, 1024.0);
  highp vec3 p3 = fract(vec3(pw.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

highp float xb1_cloud_noise(highp vec2 p) {
  highp vec2 i = floor(p);
  highp vec2 f = fract(p);
  highp vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(xb1_cloud_hash21(i), xb1_cloud_hash21(i + vec2(1.0, 0.0)), u.x),
             mix(xb1_cloud_hash21(i + vec2(0.0, 1.0)), xb1_cloud_hash21(i + vec2(1.0, 1.0)), u.x), u.y);
}

// Maps any render/car-space point to true world-space XZ (100% invariant to car translation & yaw).
highp vec2 xb1_world_xz(highp vec3 render_pos, highp vec3 basis_x, highp vec3 basis_z, highp vec2 origin_xz) {
  return vec2(dot(render_pos, basis_x), dot(render_pos, basis_z)) + origin_xz;
}

// FH2 Xbox One world-XZ dual-layer projected cloud shadows (TimeOfDay.fxb: Size=5866.32,
// AtCameraIntensity=0.65, Intensity=0.85, FullIntensityDistance=170.0, MaxSpeed=4.0).
float xb1_eval_cloud_shadow(highp vec2 world_xz, highp float eye_dist, highp float t_sec, vec2 wind_xz,
                            float cloud_intensity, float cloud_blend, float at_cam_intensity, bool dual_layer) {
  float ci = clamp(cloud_intensity, 0.0, 1.0);
  if (ci <= 0.001) return 1.0;
  float wl = length(wind_xz);
  vec2 wd = (wl > 1e-4) ? (wind_xz / wl) : vec2(0.8, 0.6);
  // Tile period matches TimeOfDay.fxb Clouds.Shadows.Size = 5866.32 m; drift speed <= MaxSpeed = 4 m/s.
  highp vec2 uv1 = (world_xz + wd * (t_sec * 4.0)) * (16.0 / 5866.3169);
  float c = 1.0 - smoothstep(0.42, 0.78, xb1_cloud_noise(uv1));
  if (dual_layer && cloud_blend > 0.001) {
    highp vec2 uv2 = (world_xz + wd * (t_sec * 2.8)) * (29.0 / 5866.3169) + vec2(17.3, -9.1);
    float c2 = 1.0 - smoothstep(0.44, 0.80, xb1_cloud_noise(uv2));
    c = mix(c, c2, clamp(cloud_blend, 0.0, 1.0));
  }
  float t_dist = smoothstep(0.0, 1.0, clamp(float(eye_dist) / 170.0, 0.0, 1.0));
  float eff = mix(clamp(at_cam_intensity, 0.0, 1.0), ci, t_dist);
  return clamp(1.0 - (1.0 - c) * eff, 0.15, 1.0);
}

// FH2 Xbox One foliage Half-Lambert backlit SSS transmission (Misc.VegetationTranslucency = 0.20):
//   albedo * (1 - albedo) * (1 - F0) * s_trans * sat(dot(-N, L)*(1 - 0.5*hl) + 0.5*hl) * sun_col * shadow.
vec3 xb1_foliage_backlit_sss(vec3 alb, vec3 n_dir, vec3 sun_dir, vec3 sun_col, float shadow_vis, float s_trans) {
  if (s_trans <= 1e-4) return vec3(0.0);
  vec3 a = clamp(alb, vec3(0.0), vec3(1.0));
  float wrap_back = clamp(dot(-n_dir, sun_dir) * 0.75 + 0.25, 0.0, 1.0);
  return a * (vec3(1.0) - a) * (0.96 * s_trans * wrap_back * clamp(shadow_vis, 0.0, 1.0)) * max(sun_col, vec3(0.0));
}

// Clean-room analytic FH2 XB1 projected headlight gobo beam attenuation
// (g_ForwardPlusProjectedTexture equivalent: asymmetric ECE/DOT low-beam horizon cutoff,
// kerb kick-up, central dual-lobe hotspot, and smooth optical lens vignette).
float xb1_eval_headlight_gobo(highp vec2 buv) {
  if (buv.x <= 0.0 || buv.x >= 1.0 || buv.y <= 0.0 || buv.y >= 1.0) return 0.0;
  float u = float(buv.x);
  float v = float(buv.y);
  // Asymmetric horizon cutoff: flat on oncoming left (u <= 0.5), gentle 15-deg kerb kick-up on right (u > 0.5).
  float cutoff_v = 0.44 - clamp((u - 0.50) * 0.36, 0.0, 0.14);
  float horizon_mask = smoothstep(cutoff_v - 0.055, cutoff_v + 0.045, v);
  // Dual-lobe central optical hotspot + wide road-shoulder spread.
  float dx = (u - 0.50) * 2.0;
  float dy = (v - 0.62) * 2.0;
  float core = exp(-dx * dx * 6.5 - dy * dy * 10.5);
  float spread = exp(-dx * dx * 1.9 - dy * dy * 3.2);
  float lens_edge = smoothstep(0.0, 0.08, u) * (1.0 - smoothstep(0.92, 1.0, u)) *
                    smoothstep(0.0, 0.08, v) * (1.0 - smoothstep(0.90, 1.0, v));
  return clamp((0.55 * spread + 0.65 * core) * horizon_mask * lens_edge, 0.0, 1.25);
}

// Shared 2x2 512x512 D32 headlight spot-shadow atlas 4-tap PCF visibility lookup (world & car consumers).
float xb1_eval_headlight_atlas_pcf(sampler2DShadow atlas, highp mat4 svp, highp vec3 hl_pos, int hl_tile,
                                   float facing) {
  highp vec4 sc = svp * vec4(hl_pos, 1.0);
  if (sc.w <= 0.1) return 1.0;
  highp vec2 suv = (sc.xy / sc.w) * 0.5 + 0.5;
  highp float sz = sc.z / sc.w;
  if (suv.x <= 0.004 || suv.x >= 0.996 || suv.y <= 0.004 || suv.y >= 0.996 || sz <= 0.001 || sz >= 0.999) {
    return 1.0;
  }
  vec2 tile_org = vec2(float(hl_tile & 1), float((hl_tile >> 1) & 1)) * 0.5;
  vec2 auv = tile_org + clamp(vec2(suv), vec2(0.003), vec2(0.997)) * 0.5;
  float ref_z = clamp(float(sz) - (0.00045 + 0.00065 * (1.0 - clamp(facing, 0.0, 1.0))), 0.0, 1.0);
  vec2 tx = vec2(1.0 / 1024.0);
  return 0.25 * (texture(atlas, vec3(auv + vec2(-tx.x, -tx.y), ref_z)) +
                 texture(atlas, vec3(auv + vec2(tx.x, -tx.y), ref_z)) +
                 texture(atlas, vec3(auv + vec2(-tx.x, tx.y), ref_z)) +
                 texture(atlas, vec3(auv + vec2(tx.x, tx.y), ref_z)));
}

// Clustered Forward+ logarithmic depth slice + 3D cluster flat index (blob_160 contract).
uint xb1_eval_cluster_id(highp vec2 frag_xy, highp vec3 v_pos, highp vec3 eye_pos, highp vec3 cam_fwd,
                         highp float near_p, highp vec4 depth_params, uvec4 grid_dims) {
  highp float z = max(dot(v_pos - eye_pos, cam_fwd), max(near_p, 0.05));
  int nx = max(int(grid_dims.x), 1);
  int ny = max(int(grid_dims.y), 1);
  int nz = max(int(grid_dims.z), 1);
  int slice = clamp(int(floor(log2(max(z, 1e-3)) * depth_params.x + depth_params.y)), 0, nz - 1);
  int cx = clamp(int(frag_xy.x * depth_params.z * float(nx)), 0, nx - 1);
  int cy = clamp(int(frag_xy.y * depth_params.w * float(ny)), 0, ny - 1);
  return uint((slice * ny + cy) * nx + cx);
}
