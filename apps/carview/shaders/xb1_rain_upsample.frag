#version 450
// FH2 Xbox One Depth-Aware Bilateral Quarter-Res Rain Upsample (blob_222 equivalent).
// Compares fullResDepthTex against 2x2 quarter-res depth envelope via smoothstep to eliminate halos.
layout(set = 0, binding = 0) uniform sampler2D rain_quarter;
layout(set = 0, binding = 1) uniform sampler2D full_depth;

layout(push_constant) uniform RainUpsamplePc {
  vec4 params;  // x = inv_q_w, y = inv_q_h, z = near, w = flags (bit0=reverse_z, bit1=cockpit_camera)
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

float linear_depth(float z, bool rev_z) {
  float n = max(pc.params.z, 0.05);
  if (rev_z) return (z <= 1e-6) ? 1e5 : (n / z);
  return (z >= 0.999999) ? 1e5 : (n / (1.0 - z));
}

void main() {
  uint uflags = uint(pc.params.w + 0.5);
  bool rev_z = (uflags & 1u) != 0u;
  bool cockpit_cam = (uflags & 2u) != 0u;
  float d_full = linear_depth(textureLod(full_depth, v_uv, 0.0).r, rev_z);
  // Hard cabin interior protection: opaque cockpit geometry (A-pillars, dash, wheel, roof, hood)
  // within 2.25m of the driver eye must NEVER receive outdoor rain streaks.
  if (cockpit_cam && d_full < 2.25) {
    out_color = vec4(0.0);
    return;
  }

  vec2 qstep = pc.params.xy;
  vec2 offs[4] = vec2[4](
      vec2(-0.5, -0.5) * qstep, vec2(0.5, -0.5) * qstep,
      vec2(-0.5,  0.5) * qstep, vec2(0.5,  0.5) * qstep);

  // Tight bilateral depth tolerance with zero minimum-weight floor so background rain never bleeds
  // across silhouette edges onto foreground occluders (A-pillars, mirrors, bridge piers, car roof).
  float tol = max(d_full * 0.10, 0.45);
  vec4 sum = vec4(0.0);
  float wsum = 0.0;
  for (int i = 0; i < 4; ++i) {
    vec2 suv = clamp(v_uv + offs[i], vec2(0.001), vec2(0.999));
    float d = linear_depth(textureLod(full_depth, suv, 0.0).r, rev_z);
    if (d > d_full + tol) continue;
    float w = 1.0 - smoothstep(0.0, tol, abs(d - d_full));
    if (w <= 0.001) continue;
    sum += textureLod(rain_quarter, suv, 0.0) * w;
    wsum += w;
  }
  out_color = (wsum > 0.005) ? (sum / wsum) : vec4(0.0);
}
