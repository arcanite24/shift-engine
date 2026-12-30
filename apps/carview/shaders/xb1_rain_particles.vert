#version 450
// FH2 Xbox One GPU Rain Streak Vertex Shader (blob_277 equivalent).
// Expands simulated SSBO rain streaks into velocity-aligned camera-facing quads (zero gl_PointSize).
struct RainDropGpu {
  vec4 pos_len;
  vec4 vel_alpha;
};

layout(std430, set = 0, binding = 0) readonly buffer RainDrops {
  RainDropGpu drops[];
};

layout(push_constant) uniform RainDrawPc {
  mat4 view_proj;
  vec4 eye_near;     // xyz eye, w near
  vec4 light_revz;   // xyz sun_dir, w reverse_z
  vec4 light_col_r;  // rgb directional+ambient rain light, w eff_rain
} pc;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out float v_alpha;
layout(location = 2) out float v_lin_depth;
layout(location = 3) out vec3 v_world_pos;

const vec2 kQuadCorner[6] = vec2[6](
    vec2(-1.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0),
    vec2(-1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));

void main() {
  uint drop_idx = uint(gl_VertexIndex) / 6u;
  uint corner_idx = uint(gl_VertexIndex) % 6u;
  RainDropGpu d = drops[drop_idx];
  if (d.vel_alpha.w <= 0.001) {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    v_uv = vec2(0.0);
    v_alpha = 0.0;
    v_lin_depth = 0.0;
    v_world_pos = vec3(0.0);
    return;
  }

  vec3 pos = d.pos_len.xyz;
  float slen = d.pos_len.w;
  vec3 vdir = normalize(d.vel_alpha.xyz + vec3(0.0, -1e-4, 0.0));
  vec3 to_eye = normalize(pc.eye_near.xyz - pos);
  vec3 side = cross(to_eye, vdir);
  float sl2 = dot(side, side);
  side = (sl2 > 1e-6) ? (side * inversesqrt(sl2)) : vec3(1.0, 0.0, 0.0);

  vec2 c = kQuadCorner[corner_idx];
  const float kHalfWidth = 0.014;
  vec3 wpos = pos + side * (c.x * kHalfWidth) + vdir * ((c.y - 0.5) * slen);
  vec4 clip = pc.view_proj * vec4(wpos, 1.0);
  gl_Position = clip;
  v_uv = vec2(c.x * 0.5 + 0.5, c.y);
  v_alpha = d.vel_alpha.w;
  v_lin_depth = max(clip.w, 0.05);
  v_world_pos = wpos;
}
