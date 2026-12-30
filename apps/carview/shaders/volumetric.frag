#version 450
precision highp int;
precision highp float;
// carview: Phase B Volumetric Sun Shafts, Aerial Perspective & Night Headlight Cones.
// Quarter-res (High) or Half-res (Ultra) IGN-jittered 3D ray march sampling the
// 3-cascade D32 sun CSM shadow map + up to 8 active vehicle headlight cones with
// Henyey-Greenstein forward scattering and height-stratified Colorado valley mist.
//
// Modes (pc.vol_params.z):
//   0 = jittered 3D volumetric ray march -> RGBA16F (in_scattered_rgb, transmittance)
//   1 = 5-tap depth-aware bilateral spatial denoise

layout(set = 0, binding = 0) uniform sampler2D depth_tex;
layout(set = 0, binding = 1) uniform sampler2DArrayShadow shadow_map;
layout(set = 0, binding = 2) uniform sampler2D vol_in;
layout(set = 0, binding = 4) uniform sampler2DShadow headlight_shadow_atlas;

struct VolBeam {
  vec4 origin_range;  // xyz origin (render space), w range (m)
  vec4 dir_power;     // xyz unit forward dir (render space), w intensity
  vec4 color_cos;     // rgb beam tint, w cos(half_cone_angle)
};

layout(set = 0, binding = 3) uniform VolumetricUbo {
  mat4 inv_view_proj;
  mat4 shadow_matrix;
  mat4 shadow_matrix_mid;
  mat4 shadow_matrix_far;
  vec4 eye_time;      // xyz camera eye (render space), w time_sec
  vec4 sun_dir_vis;   // xyz unit dir towards sun (render space), w sun_elev_vis [0..1]
  vec4 sun_col_str;   // rgb sun scatter tint, w shaft_strength
  vec4 fog_col_dens;  // rgb fog/ambient mist color, w base_density
  vec4 shadow_p;      // x shadows_on, y three_cascades, z night_factor, w beam_count (0..8)
  vec4 up_eyey;       // xyz world_up (render space), w eye_game_y
  vec4 height_p;      // x height_start, y height_end, z height_fade, w frame_jitter [0..1]
  VolBeam beams[8];
  mat4 hl_shadow_vp[4];
  vec4 hl_shadow_info;  // beam index assigned to each 2x2 atlas tile (-1 if inactive)
} vol;

layout(push_constant) uniform VolPush {
  vec4 proj_params;  // x = near_plane, y = far_plane, z = reverse_z (0/1), w = rain_mist_opacity [0..1] (0 on Retail)
  vec4 vol_params;   // x = steps (16/24), y = 1/w, z = mode (0=march, 1=denoise), w = 1/h
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_vol;

bool is_sky_z(float z) {
  return pc.proj_params.z > 0.5 ? (z <= 1e-4) : (z >= 0.9999);
}

float linear_depth_m(float z) {
  float near_p = max(pc.proj_params.x, 0.05);
  if (pc.proj_params.z > 0.5) {
    return z <= 1e-5 ? 1e5 : near_p / z;
  }
  float far_p = max(pc.proj_params.y, near_p + 1.0);
  return (near_p * far_p) / max(far_p - z * (far_p - near_p), 1e-4);
}

float ign(vec2 px) {
  return fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715))));
}

// Henyey-Greenstein scattering phase function (g in [-1, 1]).
mediump float hg_phase(mediump float cos_theta, mediump float g) {
  mediump float g2 = g * g;
  mediump float denom = max(1.0 + g2 - 2.0 * g * cos_theta, 0.02);
  return (1.0 - g2) / (4.0 * 3.14159265 * denom * sqrt(denom));
}

float sample_csm_vol(vec3 p) {
  if (vol.shadow_p.x < 0.5) return 1.0;
  bool three_c = vol.shadow_p.y > 0.5;

  vec4 sn = vol.shadow_matrix * vec4(p, 1.0);
  if (max(abs(sn.x), abs(sn.y)) < 0.98 && sn.z > 0.0 && sn.z < 1.0) {
    vec2 uv = clamp(sn.xy * 0.5 + 0.5, vec2(0.0005), vec2(0.9995));
    return texture(shadow_map, vec4(uv, 0.0, sn.z));
  }
  if (three_c) {
    vec4 sm = vol.shadow_matrix_mid * vec4(p, 1.0);
    if (max(abs(sm.x), abs(sm.y)) < 0.98 && sm.z > 0.0 && sm.z < 1.0) {
      vec2 uv = clamp(sm.xy * 0.5 + 0.5, vec2(0.0005), vec2(0.9995));
      return texture(shadow_map, vec4(uv, 1.0, sm.z));
    }
  }
  vec4 sf = vol.shadow_matrix_far * vec4(p, 1.0);
  if (max(abs(sf.x), abs(sf.y)) < 0.98 && sf.z > 0.0 && sf.z < 1.0) {
    float layer = three_c ? 2.0 : 1.0;
    vec2 uv = clamp(sf.xy * 0.5 + 0.5, vec2(0.0005), vec2(0.9995));
    return texture(shadow_map, vec4(uv, layer, sf.z));
  }
  return 1.0;
}

void main() {
  int mode = int(pc.vol_params.z + 0.5);
  if (mode == 1) {
    // Depth-aware 13-tap 2-ring bilateral spatial denoise covering a full 4x4 Bayer footprint
    // so quarter-res non-temporal volumetric shafts never leave repeating 16px spatial bands.
    float d_c = linear_depth_m(texture(depth_tex, v_uv).r);
    vec4 acc = texture(vol_in, v_uv) * 1.6;
    float wsum = 1.6;
    vec2 step_uv = vec2(pc.vol_params.y, pc.vol_params.w);
    const vec2 offs[12] = vec2[12](
        vec2(-1.0,  0.0), vec2(1.0,  0.0), vec2( 0.0, -1.0), vec2(0.0, 1.0),
        vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(-1.0,  1.0), vec2(1.0, 1.0),
        vec2(-2.0,  0.0), vec2(2.0,  0.0), vec2( 0.0, -2.0), vec2(0.0, 2.0));
    const float kW[12] = float[12](
        1.00, 1.00, 1.00, 1.00,
        0.80, 0.80, 0.80, 0.80,
        0.55, 0.55, 0.55, 0.55);
    float z_tol = max(d_c * 0.09, 3.0);
    for (int i = 0; i < 12; ++i) {
      vec2 suv = clamp(v_uv + offs[i] * step_uv, vec2(0.001), vec2(0.999));
      float sd = linear_depth_m(texture(depth_tex, suv).r);
      float w = kW[i] * exp(-abs(sd - d_c) / z_tol);
      acc += texture(vol_in, suv) * w;
      wsum += w;
    }
    out_vol = acc / max(wsum, 1e-4);
    return;
  }

  // Pass 0: Jittered 3D volumetric ray march in render space.
  float z = texture(depth_tex, v_uv).r;
  bool sky = is_sky_z(z);

  // Reconstruct unit world ray direction from clip NDC through inv_view_proj.
  vec2 ndc = v_uv * 2.0 - 1.0;
  vec4 wp = vol.inv_view_proj * vec4(ndc, 0.5, 1.0);
  vec3 world_pt = wp.xyz / max(abs(wp.w), 1e-5) * (wp.w >= 0.0 ? 1.0 : -1.0);
  vec3 eye = vol.eye_time.xyz;
  vec3 ray_vec = world_pt - eye;
  float rlen = length(ray_vec);
  if (rlen < 1e-4) {
    out_vol = vec4(0.0, 0.0, 0.0, 1.0);
    return;
  }
  vec3 ray_dir = ray_vec / rlen;

  float scene_dist = 260.0;
  if (!sky) {
    vec4 hp = vol.inv_view_proj * vec4(ndc, z, 1.0);
    if (abs(hp.w) > 1e-6) {
      vec3 hit_pt = hp.xyz / hp.w;
      scene_dist = min(length(hit_pt - eye), 260.0);
    } else {
      scene_dist = min(linear_depth_m(z), 260.0);
    }
  }

  vec3 sun_dir = normalize(vol.sun_dir_vis.xyz);
  float sun_vis = clamp(vol.sun_dir_vis.w, 0.0, 1.0);
  float night = clamp(vol.shadow_p.z, 0.0, 1.0);
  int beam_count = clamp(int(vol.shadow_p.w + 0.5), 0, 8);
  vec3 world_up = normalize(vol.up_eyey.xyz);

  // Golden-hour boost: sun shafts peak dramatically when sun is low over Colorado mountains
  // (elevation 0..25 deg), while staying crisp and subtle at high noon.
  float sun_elev = clamp(dot(sun_dir, world_up), 0.0, 1.0);
  float golden_hour = (1.0 - smoothstep(0.06, 0.65, sun_elev)) * sun_vis;
  float cos_sun = dot(ray_dir, sun_dir);
  float sun_phase = mix(0.22, hg_phase(cos_sun, 0.72) * 1.35 + hg_phase(cos_sun, 0.25) * 0.45, 0.85);

  int steps = clamp(int(pc.vol_params.x + 0.5), 8, 24);
  // Use smooth 4x4 Bayer offset when temporal jitter is disabled so quarter-res volumetrics
  // avoid both coarse 2x2 grid noise and static per-pixel IGN dirty grain.
  float jitter;
  if (vol.height_p.w > 0.0001) {
    jitter = fract(ign(gl_FragCoord.xy) + vol.height_p.w * 0.61803399);
  } else {
    ivec2 bp = ivec2(gl_FragCoord.xy) & 3;
    const float bayer16[16] = float[16](
        0.03125, 0.53125, 0.15625, 0.65625,
        0.78125, 0.28125, 0.90625, 0.40625,
        0.21875, 0.71875, 0.09375, 0.59375,
        0.96875, 0.46875, 0.84375, 0.34375);
    jitter = bayer16[bp.y * 4 + bp.x];
  }
  float max_march = min(scene_dist, 240.0);
  // Start sun-shaft march past the immediate foreground car/road so close scenery stays crisp
  // (night headlight cones still march from 2.0 m).
  float min_march = (night > 0.02 && beam_count > 0) ? 2.0 : 8.0;
  if (max_march <= min_march) {
    out_vol = vec4(0.0, 0.0, 0.0, 1.0);
    return;
  }

  // Sun shafts & headlight cones only — world_frag already applies full FH1 TOD distance fog,
  // so do NOT stack a second uniform ambient mist layer or crush foreground contrast.
  float base_dens = clamp(vol.fog_col_dens.w * 0.45 + golden_hour * 0.0014 + night * 0.0016, 0.0003, 0.0065);
  float h_start = vol.height_p.x;
  float h_span = max(vol.height_p.y - h_start, 20.0);
  float h_fade_amt = clamp(vol.height_p.z, 0.0, 0.95);

  vec3 scatter_acc = vec3(0.0);
  float transmittance = 1.0;
  float prev_d = min_march;

  // Precompute clip-space beam origins once per fragment when night headlight cones are active
  // so screen-space depth occlusion along each beam ray (orig -> P) costs zero mat4 multiplies in-loop.
  mat4 view_proj = mat4(1.0);
  vec4 beam_oc[8];
  bool eval_beams = (night > 0.02 && beam_count > 0);
  if (eval_beams) {
    view_proj = inverse(vol.inv_view_proj);
    for (int bi = 0; bi < beam_count; ++bi) {
      beam_oc[bi] = view_proj * vec4(vol.beams[bi].origin_range.xyz, 1.0);
    }
  }

  for (int i = 0; i < steps; ++i) {
    float u = (float(i) + jitter) / float(steps);
    float d = mix(min_march, max_march, u * (0.28 + 0.72 * u));
    float ds = max(d - prev_d, 0.15);
    prev_d = d;

    vec3 P = eye + ray_dir * d;
    float world_y = dot(P - eye, world_up) + vol.up_eyey.w;
    float hu = clamp((world_y - h_start) / h_span, 0.0, 1.0);
    float h_smooth = hu * hu * (3.0 - 2.0 * hu);
    float dens = base_dens * (1.0 - h_smooth * h_fade_amt * 0.75);

    vec3 step_in = vec3(0.0);

    // 1. Shadowed volumetric sun shafts (additive directional Mie scatter only; no duplicate ambient fog).
    if (sun_vis > 0.01 && d > 8.0) {
      float lit = sample_csm_vol(P);
      float shaft_gain = vol.sun_col_str.w * (0.35 + 1.45 * golden_hour);
      step_in += vol.sun_col_str.rgb * (lit * sun_phase * shaft_gain);
    }

    // 2. Night volumetric vehicle headlight cones slicing through valley mist,
    //    screen-space occluded against scene depth so cones cannot bleed through hills, walls, or cars.
    if (eval_beams && d < 120.0 && d < scene_dist) {
      vec4 pc_p = view_proj * vec4(P, 1.0);
      float depth_p = (pc_p.w > 0.05) ? linear_depth_m(pc_p.z / pc_p.w) : d;
      for (int bi = 0; bi < beam_count; ++bi) {
        vec3 orig = vol.beams[bi].origin_range.xyz;
        float range = max(vol.beams[bi].origin_range.w, 1.0);
        vec3 to_p = P - orig;
        float d2 = dot(to_p, to_p);
        if (d2 >= range * range || d2 < 0.25) continue;
        float dist = sqrt(d2);
        vec3 ldir = to_p / dist;
        float ang_cos = dot(ldir, vol.beams[bi].dir_power.xyz);
        float cone_cos = vol.beams[bi].color_cos.w;
        if (ang_cos <= cone_cos) continue;

        // Live 2x2 D32 headlight spot-shadow atlas occlusion takes sole authority when a shadow tile
        // is assigned (eliminates double screen-space occlusion on Next-Gen); non-shadowed distant beams
        // retain the 3-tap screen-space depth occlusion fallback cleanly.
        int hl_tile = -1;
        for (int ti = 0; ti < 4; ++ti) {
          if (abs(vol.hl_shadow_info[ti] - float(bi)) < 0.25) {
            hl_tile = ti;
            break;
          }
        }
        float beam_vis = 1.0;
        float gobo_w = 1.0;
        if (hl_tile >= 0) {
          vec4 sc = vol.hl_shadow_vp[hl_tile] * vec4(P, 1.0);
          if (sc.w > 0.1) {
            vec2 suv = sc.xy / sc.w * 0.5 + 0.5;
            float sz = sc.z / sc.w;
            if (suv.x > 0.004 && suv.x < 0.996 && suv.y > 0.004 && suv.y < 0.996 && sz > 0.001 && sz < 0.999) {
              vec2 tile_org = vec2(float(hl_tile & 1), float((hl_tile >> 1) & 1)) * 0.5;
              vec2 auv = tile_org + clamp(suv, vec2(0.003), vec2(0.997)) * 0.5;
              beam_vis = texture(headlight_shadow_atlas, vec3(auv, clamp(sz - 0.0006, 0.0, 1.0)));
              // Analytic XB1 gobo vertical cutoff so volumetric beam mist respects low-beam optics.
              float cut_v = 0.44 - clamp((suv.x - 0.50) * 0.36, 0.0, 0.14);
              gobo_w = mix(0.45, 1.0, smoothstep(cut_v - 0.08, cut_v + 0.06, suv.y));
            }
          }
        } else {
          // 3-tap screen-space depth occlusion fallback for non-shadow-atlas beams (Retail/Ultra or distant cars).
          vec4 oc = beam_oc[bi];
          float depth_o = (oc.w > 0.05) ? linear_depth_m(oc.z / oc.w) : 0.0;
          float min_end_d = min(depth_o, depth_p);
          const float kProbes[3] = float[3](0.25, 0.55, 0.82);
          for (int pi = 0; pi < 3; ++pi) {
            vec4 qc = mix(oc, pc_p, kProbes[pi]);
            if (qc.w <= 0.1) continue;
            vec2 quv = (qc.xy / qc.w) * 0.5 + 0.5;
            if (quv.x <= 0.002 || quv.x >= 0.998 || quv.y <= 0.002 || quv.y >= 0.998) continue;
            float qz = texture(depth_tex, quv).r;
            if (is_sky_z(qz)) continue;
            float q_d = linear_depth_m(qc.z / qc.w);
            float s_d = linear_depth_m(qz);
            if (s_d < min_end_d - 0.35 && s_d < 7.5 && depth_o < depth_p) continue;
            float bias = max(0.35, q_d * 0.035);
            float occ = smoothstep(bias, bias + max(1.2, q_d * 0.08), q_d - s_d);
            beam_vis *= (1.0 - occ);
            if (beam_vis < 0.02) break;
          }
        }
        if (beam_vis < 0.02) continue;

        // Tighter core falloff keeps distinct left/right volumetric cones without whiteout.
        float cone_w = smoothstep(cone_cos, mix(cone_cos, 1.0, 0.58), ang_cos);
        cone_w = cone_w * cone_w;
        // Clear zone right in front of the windshield (0..2.4 m) so cockpit view stays razor sharp.
        float near_w = smoothstep(2.0, 7.0, dist);
        float dist_w = pow(clamp(1.0 - dist / range, 0.0, 1.0), 1.8) / (1.0 + 0.028 * d2);
        // Balanced Mie scatter (gentle forward glow from cockpit, vivid beams from oncoming/chase).
        float beam_phase = 0.22 + 0.42 * hg_phase(dot(ray_dir, ldir), 0.48) + 0.65 * hg_phase(dot(-ray_dir, ldir), 0.52);
        // Compress physical HDR candela power cleanly into atmospheric scattering range,
        // coupled to WeatherManager.fxb Rain.MistOpacity [0..1] (0.0 on Retail Pure).
        float mist_boost = 1.0 + clamp(pc.proj_params.w, 0.0, 1.0) * 1.85;
        float raw_p = max(vol.beams[bi].dir_power.w, 0.0);
        float power = (min(raw_p, 2.0) * 0.35 + log2(1.0 + max(raw_p - 2.0, 0.0)) * 0.14) * night * mist_boost;
        step_in += vol.beams[bi].color_cos.rgb * (cone_w * near_w * dist_w * beam_phase * power * beam_vis * gobo_w * 1.15);
      }
    }

    float ext = exp(-dens * ds);
    scatter_acc += transmittance * step_in * (dens * ds);
    transmittance *= ext;
    if (transmittance < 0.08) break;
  }

  // Preserve scene contrast (transmittance = 1.0) because world_frag already applies TOD distance fog.
  out_vol = vec4(clamp(scatter_acc, vec3(0.0), vec3(2.0)), 1.0);
}
