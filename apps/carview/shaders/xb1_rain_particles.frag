#version 450
// FH2 Xbox One Forward+-Lit GPU Rain Streak Fragment Shader (blob_277 equivalent).
// Outputs quarter-res depth-occluded premultiplied HDR rain streaks for bilateral upsample.
layout(set = 0, binding = 1) uniform sampler2D scene_depth;

layout(push_constant) uniform RainDrawPc {
  mat4 view_proj;
  vec4 eye_near;     // xyz eye, w near
  vec4 light_revz;   // xyz sun_dir, w reverse_z
  vec4 light_col_r;  // rgb directional+ambient rain light, w eff_rain
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in float v_alpha;
layout(location = 2) in float v_lin_depth;

layout(location = 0) out vec4 out_rain;

float linear_depth(float z) {
  float n = max(pc.eye_near.w, 0.05);
  if (pc.light_revz.w > 0.5) return (z <= 1e-6) ? 1e5 : (n / z);
  return (z >= 0.999999) ? 1e5 : (n / (1.0 - z));
}

void main() {
  if (v_alpha <= 0.001) discard;
  vec2 depth_uv = clamp(gl_FragCoord.xy / max(vec2(textureSize(scene_depth, 0)) * 0.25, vec2(1.0)),
                        vec2(0.001), vec2(0.999));
  float sd = linear_depth(textureLod(scene_depth, depth_uv, 0.0).r);
  float soft_occ = clamp((sd - v_lin_depth) / 0.45, 0.0, 1.0);
  if (soft_occ <= 0.005) discard;

  float radial_x = 1.0 - abs(v_uv.x * 2.0 - 1.0);
  float taper_y = sin(clamp(v_uv.y, 0.0, 1.0) * 3.14159265);
  float shape = radial_x * radial_x * taper_y;
  float a = clamp(v_alpha * shape * soft_occ, 0.0, 0.85);
  vec3 lit = max(pc.light_col_r.rgb, vec3(0.08, 0.10, 0.13)) * vec3(0.86, 0.91, 0.98);
  out_rain = vec4(lit * a, a);
}
