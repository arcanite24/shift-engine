// Verified FH2 Xbox One (Durango ForzaTech) shadow-coupled 4-harmonic foliage wind
// (pg_vegetation/tree_foliage_animated_alphacoverage_hiq VS & CarShadowDepthLightScenario VS).
// Shared identically across main color passes (world.vert, world_gpu.vert, world_tree_gpu.vert)
// and shadow depth passes (kWorldVertMode != 0) so tree shadows never detach from canopies.

// 4 irrational harmonics (1.975, 0.793, 0.375, 0.193) smooth-triangle wave in [0, 1].
vec4 xb1_smooth_triangle_wave4(float phase_t, float freq_scale) {
  const vec4 kFreq = vec4(1.975, 0.793, 0.375, 0.193);
  vec4 tri = abs(fract((phase_t * freq_scale) * kFreq + vec4(0.5)) * 2.0 - 1.0);
  return tri * tri * (3.0 - 2.0 * tri);
}

// Smooth C^1 quartic trunk bend: h = max(y, 0)*TrunkHeightScale + 1; h2 = h*h; bend = h2*h2 - h2.
// Exact 0.0 displacement and continuous derivative at y = 0 (zero 1.2 m step kink).
float xb1_trunk_quartic_bend(float local_y, float height_scale) {
  float h = max(local_y, 0.0) * height_scale + 1.0;
  float h2 = h * h;
  return min(h2 * h2 - h2, 4.0);
}

// True world-space horizontal wind direction (anchored to TrackSettings Wind.Direction, never -sun or camera-right).
vec3 xb1_world_wind_dir(vec3 basis_x, vec3 basis_z, float wind_dir_x, float wind_dir_z) {
  vec2 wd = vec2(wind_dir_x, wind_dir_z);
  float l2 = dot(wd, wd);
  wd = (l2 > 1e-8) ? (wd * inversesqrt(l2)) : vec2(0.8, 0.6);
  vec3 d = basis_x * wd.x + basis_z * wd.y;
  float dl = length(d);
  return (dl > 1e-5) ? (d / dl) : vec3(0.8, 0.0, 0.6);
}

// Shadow-coupled 4-harmonic trunk sway + radial length renormalization + branch-phased leaf flutter.
vec3 xb1_apply_tree_wind(vec3 world_pos, vec3 rel_world, vec3 orig_local, vec3 prop_base, vec3 v_norm_world,
                         vec3 up_world, vec3 v_col_rgb, vec3 wind_dir, float time_sec, float wind_mag,
                         bool allow_leaf_flutter) {
  float local_y = dot(rel_world, up_world);
  float orig_len = length(rel_world);
  if (local_y <= 0.0 || orig_len <= 1e-5 || wind_mag <= 1e-5) return world_pos;

  float obj_phase = dot(prop_base.xz, vec2(0.117, 0.139));
  vec4 sw_trunk = xb1_smooth_triangle_wave4(obj_phase + time_sec, 0.35);
  // Centered [-1..+1] directional gust signal from exact 4-harmonic smooth-triangle sum.
  float wave = dot(sw_trunk, vec4(1.0)) * 0.5 - 1.0;
  float bend = xb1_trunk_quartic_bend(local_y, 0.085);
  vec3 rel_disp = rel_world;

  // Branch-phased leaf flutter applied in local tree coordinates before radial trunk renormalization
  // so radial length is preserved strictly while leaf tips oscillate independently per branch.
  if (allow_leaf_flutter) {
    float branch_phase = v_col_rgb.g * 123.456 + obj_phase;
    float vtx_phase = dot(orig_local, vec3(branch_phase));
    vec4 sw_leaf = xb1_smooth_triangle_wave4(vtx_phase + time_sec, 0.85) * 2.0 - 1.0;
    float lat_sig = (sw_leaf.x + sw_leaf.y) * 0.5;
    float vrt_sig = (sw_leaf.z + sw_leaf.w) * 0.5;
    float leaf_amp = clamp(local_y * 0.25, 0.0, 1.0) * wind_mag;
    vec3 n_h = v_norm_world - up_world * dot(v_norm_world, up_world);
    float nh_l = length(n_h);
    vec3 n_lat = (nh_l > 1e-4) ? (n_h / nh_l) : wind_dir;
    float leaf_mask = dot(v_col_rgb, vec3(0.3333));
    rel_disp += (n_lat * (lat_sig * 0.014) + up_world * (vrt_sig * 0.009)) * (leaf_amp * leaf_mask);
  }

  vec3 bent_rel = rel_disp + wind_dir * (wind_mag * 0.075 * wave * bend);
  float bent_len = length(bent_rel);
  vec3 final_rel = (bent_len > 1e-5) ? (bent_rel * (orig_len / bent_len)) : rel_world;
  return (world_pos - rel_world) + final_rel;
}

// World-wind-aligned quartic 4-harmonic sway for GPU instanced tree billboards (zero camera-right drift).
vec3 xb1_apply_billboard_wind(vec3 bb_off, vec3 base_world, vec3 wind_dir, float oy, float time_sec, float wind_mag,
                              float eye_dist) {
  float orig_len = length(bb_off);
  if (oy <= 0.0 || orig_len <= 1e-5 || wind_mag <= 1e-5 || eye_dist >= 160.0) return bb_off;
  float obj_phase = dot(base_world.xz, vec2(0.117, 0.139));
  vec4 sw = xb1_smooth_triangle_wave4(obj_phase + time_sec, 0.35);
  float wave = dot(sw, vec4(1.0)) * 0.5 - 1.0;
  float bend = xb1_trunk_quartic_bend(oy, 0.085);
  float dfade = 1.0 - smoothstep(65.0, 160.0, eye_dist);
  vec3 bent = bb_off + wind_dir * (wind_mag * 0.065 * wave * bend * dfade);
  float bent_len = length(bent);
  return (bent_len > 1e-5) ? (bent * (orig_len / bent_len)) : bb_off;
}
