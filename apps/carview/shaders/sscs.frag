#version 450
precision highp int;
precision highp float;
// carview: Screen-Space Contact Shadows (SSCS).
// Short-range perspective-correct depth ray march along view-space sun direction
// (8..12 IGN-jittered taps with distance-adaptive thickness, bias, and screen-edge fade).
// Grounds tires, front splitters, curbs, fence posts, rocks, grass, and cockpit details
// cleanly across all 4 hardware tiers (including MoltenVK & Android).

layout(set = 0, binding = 0) uniform sampler2D depth_tex;

layout(push_constant) uniform SscsPush {
  vec4 proj_params;   // x = proj00, y = proj11, z = near_plane, w = far_plane
  vec4 sun_view;      // xyz = unit sun direction in view space, w = sun_elev_vis [0..1]
  vec4 sscs_params;   // x = steps (8..12), y = strength [0..1], z = reverse_z (0/1), w = frame_jitter [0..1]
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_shadow;

float linear_depth(vec2 uv) {
  float z = texture(depth_tex, clamp(uv, vec2(0.0005), vec2(0.9995))).r;
  float near_p = max(pc.proj_params.z, 0.05);
  if (pc.sscs_params.z > 0.5) {
    return z <= 1e-5 ? 1e5 : near_p / z;
  }
  float far_p = max(pc.proj_params.w, near_p + 1.0);
  return (near_p * far_p) / max(far_p - z * (far_p - near_p), 1e-4);
}

vec3 view_pos_from_depth(vec2 uv, float d) {
  vec2 ndc = uv * 2.0 - 1.0;
  float p00 = abs(pc.proj_params.x) > 1e-4 ? pc.proj_params.x : 1.0;
  float p11 = abs(pc.proj_params.y) > 1e-4 ? pc.proj_params.y : -1.0;
  return vec3(ndc.x * d / p00, ndc.y * d / p11, -d);
}

vec2 project_view_to_uv(vec3 p) {
  float d = max(-p.z, 1e-4);
  vec2 ndc = vec2(p.x * pc.proj_params.x / d, p.y * pc.proj_params.y / d);
  return ndc * 0.5 + 0.5;
}

float ign(vec2 px) {
  return fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715))));
}

vec3 reconstruct_view_normal(vec2 uv, vec3 P, float center_d) {
  vec2 tx = 1.0 / max(vec2(textureSize(depth_tex, 0)), vec2(1.0));
  vec2 du = vec2(tx.x, 0.0);
  vec2 dv = vec2(0.0, tx.y);
  float dl = linear_depth(uv - du);
  float dr = linear_depth(uv + du);
  float dt = linear_depth(uv - dv);
  float db = linear_depth(uv + dv);
  vec3 Pl = view_pos_from_depth(uv - du, dl);
  vec3 Pr = view_pos_from_depth(uv + du, dr);
  vec3 Pt = view_pos_from_depth(uv - dv, dt);
  vec3 Pb = view_pos_from_depth(uv + dv, db);
  vec3 dpx = (abs(dl - center_d) < abs(dr - center_d)) ? (P - Pl) : (Pr - P);
  vec3 dpy = (abs(dt - center_d) < abs(db - center_d)) ? (P - Pt) : (Pb - P);
  vec3 N = cross(dpy, dpx);
  float nlen = length(N);
  if (nlen < 1e-6) return vec3(0.0, 0.0, 1.0);
  N /= nlen;
  if (dot(N, normalize(-P)) < 0.0) N = -N;
  return N;
}

float bayer4x4(vec2 px) {
  ivec2 bp = ivec2(px) & 3;
  const float m[16] = float[16](
      0.03125, 0.53125, 0.15625, 0.65625,
      0.78125, 0.28125, 0.90625, 0.40625,
      0.21875, 0.71875, 0.09375, 0.59375,
      0.96875, 0.46875, 0.84375, 0.34375);
  return m[bp.y * 4 + bp.x];
}

void main() {
  float sun_vis = clamp(pc.sun_view.w, 0.0, 1.0);
  float strength = clamp(pc.sscs_params.y, 0.0, 1.0);
  if (sun_vis < 0.01 || strength < 0.01) {
    out_shadow = vec4(1.0);
    return;
  }

  float center_d = linear_depth(v_uv);
  // Contact shadows focus on near/mid detail (< 140 m) where CSM texels peter-pan.
  if (center_d > 140.0) {
    out_shadow = vec4(1.0);
    return;
  }

  vec3 P = view_pos_from_depth(v_uv, center_d);
  vec3 sun_v = pc.sun_view.xyz;
  float slen = length(sun_v);
  if (slen < 1e-4) {
    out_shadow = vec4(1.0);
    return;
  }
  sun_v /= slen;

  // Normal-aware grazing rejection & start offset prevent flat roads, dirt shoulders,
  // and curved body panels from self-intersecting into screen-space depth bands.
  vec3 N = reconstruct_view_normal(v_uv, P, center_d);
  float ndotl = dot(N, sun_v);
  float lit_face = smoothstep(0.14, 0.36, ndotl);
  if (lit_face <= 0.005) {
    out_shadow = vec4(1.0);
    return;
  }

  // World-space ray length scales gently with view distance (crisp 0.32 m under tires up to 1.6 m mid-range).
  float ray_len = clamp(center_d * 0.028, 0.30, 1.60);
  float near_p = max(pc.proj_params.z, 0.05);
  // Prevent ray from crossing behind the camera near plane.
  if (P.z + sun_v.z * ray_len > -near_p * 1.15) {
    float safe_t = (-near_p * 1.15 - P.z) / max(sun_v.z, 1e-4);
    ray_len = min(ray_len, max(safe_t, 0.0));
  }
  if (ray_len < 0.04) {
    out_shadow = vec4(1.0);
    return;
  }

  int steps = clamp(int(pc.sscs_params.x + 0.5), 10, 16);
  // Use IGN temporal jitter when temporal accumulation is active, or 4x4 Bayer ordered dither
  // when non-temporal so fixed step offsets never stamp translucent black bands across recesses/roads.
  float jitter = (pc.sscs_params.w > 0.0001)
                     ? fract(ign(gl_FragCoord.xy) + pc.sscs_params.w * 0.61803399)
                     : bayer4x4(gl_FragCoord.xy);

  // Offset ray start along the reconstructed surface normal to eliminate self-shadow bands
  // on flat ground/roads and gently curving car panels viewed at grazing angles.
  float grazing = 1.0 / clamp(ndotl, 0.28, 1.0);
  float view_grazing = 1.0 / clamp(abs(dot(N, normalize(-P))), 0.22, 1.0);
  vec3 P_start = P + N * clamp((0.022 + center_d * 0.0024) * min(view_grazing, 2.2), 0.022, 0.22);
  float bias = clamp((0.075 + center_d * 0.0070) * (0.65 + 0.35 * grazing), 0.075, 0.42);
  float thickness = clamp(0.16 + center_d * 0.014, 0.16, 0.60);

  float occ = 0.0;
  for (int i = 0; i < steps; ++i) {
    float t = (float(i) + jitter) / float(steps);
    // Slightly denser early steps for crisp tire-to-asphalt and curb grounding.
    float frac = t * (0.45 + 0.55 * t);
    vec3 ray_p = P_start + sun_v * (ray_len * frac);
    vec2 ray_uv = project_view_to_uv(ray_p);
    if (ray_uv.x <= 0.002 || ray_uv.x >= 0.998 || ray_uv.y <= 0.002 || ray_uv.y >= 0.998) break;

    float scene_d = linear_depth(ray_uv);
    float ray_d = -ray_p.z;
    float delta = ray_d - scene_d;
    if (delta > bias && delta < thickness) {
      float entry_fade = smoothstep(bias, bias + (thickness - bias) * 0.35, delta);
      float thick_fade = 1.0 - smoothstep(thickness * 0.58, thickness, delta);
      float step_fade = 1.0 - smoothstep(0.65, 1.0, frac);
      vec2 edge_d = min(ray_uv, vec2(1.0) - ray_uv);
      float edge_fade = smoothstep(0.0, 0.04, min(edge_d.x, edge_d.y));
      occ = max(occ, entry_fade * thick_fade * step_fade * edge_fade);
      if (occ > 0.96) break;
    }
  }

  float dist_fade = 1.0 - smoothstep(55.0, 135.0, center_d);
  float lit = 1.0 - clamp(occ * strength * sun_vis * dist_fade * lit_face, 0.0, 0.62);
  out_shadow = vec4(lit, lit, lit, 1.0);
}
