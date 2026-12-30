#version 450
// FH2 Xbox One Depth-Aware Bilateral Quarter-Res Rain Upsample (blob_222 equivalent).
// Compares fullResDepthTex against 2x2 quarter-res depth envelope via smoothstep to eliminate halos.
layout(set = 0, binding = 0) uniform sampler2D rain_quarter;
layout(set = 0, binding = 1) uniform sampler2D full_depth;

layout(push_constant) uniform RainUpsamplePc {
  vec4 params;  // x = inv_q_w, y = inv_q_h, z = near, w = reverse_z (>0.5)
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

float linear_depth(float z) {
  float n = max(pc.params.z, 0.05);
  if (pc.params.w > 0.5) return (z <= 1e-6) ? 1e5 : (n / z);
  return (z >= 0.999999) ? 1e5 : (n / (1.0 - z));
}

void main() {
  float d_full = linear_depth(textureLod(full_depth, v_uv, 0.0).r);
  vec2 qstep = pc.params.xy;
  vec2 offs[4] = vec2[4](
      vec2(-0.5, -0.5) * qstep, vec2(0.5, -0.5) * qstep,
      vec2(-0.5,  0.5) * qstep, vec2(0.5,  0.5) * qstep);

  vec4 sum = vec4(0.0);
  float wsum = 0.0;
  float d_min = 1e6;
  float d_max = 0.0;
  float ds[4];
  for (int i = 0; i < 4; ++i) {
    vec2 suv = clamp(v_uv + offs[i], vec2(0.001), vec2(0.999));
    float d = linear_depth(textureLod(full_depth, suv, 0.0).r);
    ds[i] = d;
    d_min = min(d_min, d);
    d_max = max(d_max, d);
  }
  float span = max(d_max - d_min, max(d_full * 0.04, 0.35));
  for (int i = 0; i < 4; ++i) {
    vec2 suv = clamp(v_uv + offs[i], vec2(0.001), vec2(0.999));
    float w = 1.0 - smoothstep(0.0, span, abs(ds[i] - d_full));
    w = max(w, 0.02);
    sum += textureLod(rain_quarter, suv, 0.0) * w;
    wsum += w;
  }
  out_color = sum / max(wsum, 1e-4);
}
