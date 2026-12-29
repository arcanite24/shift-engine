#version 450
// Shared Vulkan 1.3 GPU Loop-Blinn Vector Font & CJK Bitmap Vertex Shader (Wave P2-1: FH1/FH2/FM3 #354/#363).

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in float in_sign;  // +1 inside curve, -1 outer skirt, 0 solid interior, +2 CJK bitmap quad
layout(location = 3) in vec4 in_color;

layout(push_constant) uniform Ui4VFontPush {
  mat4 mvp;
  vec4 params;  // (.x = gamma2_encode [1=FH1/FH2, 0=FM3], .y = alpha_clip, .z = fm3_revz, .w = reserved)
} pc;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out float v_sign;
layout(location = 2) out vec4 v_color;

void main() {
  vec4 clip = pc.mvp * vec4(in_pos, 1.0);
  if (pc.params.z > 0.5) {
    clip.z = clip.w - clip.z;
  }
  gl_Position = clip;
  v_uv = in_uv;
  v_sign = in_sign;
  v_color = in_color;
}
