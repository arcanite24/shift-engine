#version 450
// Shared Vulkan 1.3 GPU Loop-Blinn Vector Font & CJK Bitmap Fragment Shader (Wave P2-1: FH1/FH2/FM3 #354/#363).
// Evaluates g = sign * (u^2 - v), coverage = clamp(0.5 - g / |grad(g)|, 0, 1) with zero-gradient guard.

layout(location = 0) in vec2 v_uv;
layout(location = 1) in float v_sign;
layout(location = 2) in vec4 v_color;

layout(push_constant) uniform Ui4VFontPush {
  mat4 mvp;
  vec4 params;  // (.x = gamma2_encode [1=FH1/FH2, 0=FM3], .y = alpha_clip, .z = fm3_revz, .w = straight_grad_clamp)
} pc;

layout(set = 0, binding = 0) uniform sampler2D tex_cjk_atlas;

layout(location = 0) out vec4 out_color;

void main() {
  float cov = 1.0;
  if (v_sign > 1.5) {
    // CJK bitmap glyph fallback (.abc/.sbm atlas).
    cov = texture(tex_cjk_atlas, v_uv).r;
  } else if (abs(v_sign) > 0.01) {
    // Exact retail VectorFont PS Loop-Blinn quadratic curve AA:
    // Xenos getGradients computes 2x2 coarse quad derivatives (dFdxCoarse/dFdyCoarse) of g = sign * (u^2 - v).
    float g = v_sign * (v_uv.x * v_uv.x - v_uv.y);
    vec2 dg = vec2(dFdxCoarse(g), dFdyCoarse(g));
    // Retail FH2 VectorFont PS clamps coarse gradients to [-1, 1] on straight-edge triangles (u == 0).
    if (pc.params.w > 0.5 && v_uv.x == 0.0) {
      dg = clamp(dg, vec2(-1.0), vec2(1.0));
    }
    float grad_len = length(dg);
    cov = (grad_len > 1e-6) ? clamp(0.5 - g / grad_len, 0.0, 1.0) : ((g <= 0.0) ? 1.0 : 0.0);
  }
  float out_a = v_color.a * cov;
  if (out_a <= pc.params.y) discard;
  vec3 rgb = (pc.params.x > 0.5) ? sqrt(abs(v_color.rgb)) : v_color.rgb;
  out_color = vec4(rgb, out_a);
}
