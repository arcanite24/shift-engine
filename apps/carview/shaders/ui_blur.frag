#version 450
// Title-agnostic Vulkan 1.3 Dual-Kawase UI4 Backdrop Blur & Frosted Glass Composite Shader.
layout(location = 0) in vec2 v_uv;

layout(push_constant) uniform UiBlurPush {
  vec2 inv_tex_size;  // 1.0 / vec2(src_w, src_h)
  float offset_px;    // Kawase tap radius in source texels
  float alpha;        // < 0: raw intermediate blur pass; [0..1]: final composite alpha
  vec4 tint_desat;    // rgb = glass tint multiplier, a = desaturation [0..1]
} pc;

layout(set = 0, binding = 0) uniform sampler2D src_tex;

layout(location = 0) out vec4 out_color;

void main() {
  vec2 half_px = pc.inv_tex_size * pc.offset_px;
  vec3 c = texture(src_tex, v_uv).rgb * 0.20;
  c += texture(src_tex, clamp(v_uv + vec2(-half_px.x, -half_px.y), 0.0, 1.0)).rgb * 0.20;
  c += texture(src_tex, clamp(v_uv + vec2( half_px.x, -half_px.y), 0.0, 1.0)).rgb * 0.20;
  c += texture(src_tex, clamp(v_uv + vec2(-half_px.x,  half_px.y), 0.0, 1.0)).rgb * 0.20;
  c += texture(src_tex, clamp(v_uv + vec2( half_px.x,  half_px.y), 0.0, 1.0)).rgb * 0.20;

  if (pc.alpha < 0.0) {
    out_color = vec4(c, 1.0);
    return;
  }

  float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
  vec3 graded = mix(c, vec3(luma), clamp(pc.tint_desat.a, 0.0, 1.0)) * pc.tint_desat.rgb;
  out_color = vec4(graded, clamp(pc.alpha, 0.0, 1.0));
}
