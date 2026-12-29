#version 450
// Pixel-exact player-car & driver motion-vector pass (matching retail FH1 #3928
// per-pixel vehicle mask without 3D OBB leakage onto under-car asphalt).
// Rasterizes player car + driver geometry directly into motion_vec_ (RGBA16F)
// depth-tested read-only against resolved scene depth (depthWrite = false),
// outputting unjittered velocity in .rg, reactive mask in .b, and -lin_d in .a.

layout(set = 1, binding = 0) uniform CarMotionUbo {
  mat4 prev_vp_inv_curr_vp;
  vec4 inv_size_jit;  // xy = 1.0 / vec2(rw, rh), zw = curr_jitter_uv
  vec4 params;        // x = near_plane, y = rev_z (0 or 1), z = need_reactive (0 or 1), w = 0
} ubo;

layout(location = 0) out vec4 out_motion;

float linear_depth_m(float z, float near_p, bool rev_z) {
  float np = max(near_p, 0.05);
  if (rev_z) {
    return z <= 1e-5 ? 1e5 : np / z;
  }
  float far_p = 16000.0;
  return (np * far_p) / max(far_p - z * (far_p - np), 1e-4);
}

void main() {
  vec2 v_uv = gl_FragCoord.xy * ubo.inv_size_jit.xy;
  float z = gl_FragCoord.z;
  bool rev_z = ubo.params.y > 0.5;
  float near_p = max(ubo.params.x, 0.05);
  float lin_d = linear_depth_m(z, near_p, rev_z);

  vec2 unjit_uv = v_uv - ubo.inv_size_jit.zw;
  vec2 ndc = unjit_uv * 2.0 - 1.0;
  vec4 prev_clip = ubo.prev_vp_inv_curr_vp * vec4(ndc, z, 1.0);
  vec2 vel = vec2(0.0);
  if (abs(prev_clip.w) >= 1e-6) {
    vec2 prev_uv = (prev_clip.xy / prev_clip.w) * 0.5 + 0.5;
    vel = unjit_uv - prev_uv;
    float vlen = length(vel);
    if (vlen > 0.25) vel *= (0.25 / vlen);
  }

  float speed_reactive = (ubo.params.z > 0.5) ? (clamp(length(vel) * 18.0, 0.0, 1.0) * 0.35) : 0.0;
  out_motion = vec4(vel, speed_reactive, -lin_d);
}
