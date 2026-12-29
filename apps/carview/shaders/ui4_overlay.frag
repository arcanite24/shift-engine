#version 450
// Shared Vulkan 1.3 COverlayRenderer Fragment Shader (Wave P2-1: FH1/FH2/FM3 byte-identical #354/#363).
// Exact linear lerp without gamma-2.0 sqrt encode.

layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_uv;
layout(location = 2) in vec2 v_ndc_xy;

layout(set = 0, binding = 0, std140) uniform Ui4OverlayUniforms {
  mat4 transform;
  vec4 uv_scale_offset;
  vec4 diffuse_color;
  vec4 ambient_color;
  vec4 weights;          // (.x = diffuse_w, .y = tex_w, .z = override_tex_alpha, .w = override_tex_alpha_w)
  vec4 global_params;    // (.x = global_alpha, .y = has_texture, .zw = FM3 half-pixel offset (+1/w, -1/h) or (0,0))
} u;

layout(set = 0, binding = 1) uniform sampler2D tex_overlay;

layout(location = 0) out vec4 out_color;

void main() {
  vec4 tex = (u.global_params.y > 0.5) ? texture(tex_overlay, v_uv) : vec4(1.0);
  vec3 base_rgb = mix(v_color.rgb, u.diffuse_color.rgb, u.weights.x);
  vec3 rgb = mix(base_rgb, tex.rgb, u.weights.y) + u.ambient_color.rgb;
  float tex_a = mix(tex.a, u.weights.z, u.weights.w);
  float alpha = (mix(v_color.a, tex_a, u.weights.y) + u.ambient_color.a) * u.global_params.x;
  // Retail FM3 COverlayRenderer PS (c255 = {1.0, 0.7, 10/3, 0.0}): linear edge fade across |ndc| in [0.7, 1.0].
  if (u.global_params.z > 0.0) {
    vec2 a = abs(v_ndc_xy);
    float m = max(a.x, a.y);
    if (m > 0.7) {
      alpha *= clamp((1.0 - m) * (10.0 / 3.0), 0.0, 1.0);
    }
  }
  out_color = vec4(rgb, alpha);
}
