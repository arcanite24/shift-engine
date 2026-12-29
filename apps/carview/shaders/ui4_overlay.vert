#version 450
// Shared Vulkan 1.3 COverlayRenderer Vertex Shader (Wave P2-1: FH1/FH2/FM3 byte-identical #354/#363).
// Unified 32B input (POS3 + RGBA8 + UV2); FM3 16B POS3+ARGB vertices are padded with UV=(0,0) on upload.

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec4 in_color;
layout(location = 2) in vec2 in_uv;

layout(set = 0, binding = 0, std140) uniform Ui4OverlayUniforms {
  mat4 transform;
  vec4 uv_scale_offset;  // (.xy = uv_scale, .zw = uv_offset)
  vec4 diffuse_color;
  vec4 ambient_color;
  vec4 weights;          // (.x = diffuse_w, .y = tex_w, .z = override_tex_alpha, .w = override_tex_alpha_w)
  vec4 global_params;    // (.x = global_alpha, .y = has_texture, .zw = FM3 half-pixel offset (+1/w, -1/h) or (0,0))
} u;

layout(location = 0) out vec4 v_color;
layout(location = 1) out vec2 v_uv;
layout(location = 2) out vec2 v_ndc_xy;

void main() {
  vec4 clip = u.transform * vec4(in_pos, 1.0);
  v_ndc_xy = (abs(clip.w) > 1e-6) ? (clip.xy / clip.w) : clip.xy;
  // FM3 D3D9->Vulkan half-pixel center alignment (+1/vp_w, -1/vp_h); (0,0) on FH1/FH2.
  clip.xy += u.global_params.zw * clip.w;
  gl_Position = clip;
  v_color = in_color;
  v_uv = in_uv * u.uv_scale_offset.xy + u.uv_scale_offset.zw;
}
