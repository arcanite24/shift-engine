#version 450
// Layer 3 Shared Anark UI4 Mesh & Perspective Quad Vertex Shader (M5.3).
layout(location = 0) in vec4 in_clip_pos;
layout(location = 1) in vec2 in_uv0;
layout(location = 2) in vec2 in_uv1;
layout(location = 3) in vec4 in_color;

layout(push_constant) uniform Ui4Push {
  vec4 uv_scale_offset;  // (scale_u, scale_v, offset_u, offset_v)
  vec4 uv_rot_flags;     // (cos_rot, sin_rot, color_op, flags_bits)
  vec4 effect_rgba;      // text outline/shadow tint or paper-white multiplier
  vec4 effect_params;    // (outline_width, bevel_strength, bevel_dir_x, bevel_dir_y)
} pc;

layout(location = 0) out vec2 v_uv0;
layout(location = 1) out vec2 v_uv1;
layout(location = 2) out vec4 v_color;

vec2 transform_uv(vec2 uv) {
  vec2 centered = uv - vec2(0.5);
  float c = pc.uv_rot_flags.x;
  float s = pc.uv_rot_flags.y;
  vec2 rotated = vec2(centered.x * c - centered.y * s, centered.x * s + centered.y * c);
  return rotated * pc.uv_scale_offset.xy + vec2(0.5) + pc.uv_scale_offset.zw;
}

void main() {
  gl_Position = in_clip_pos;
  v_uv0 = transform_uv(in_uv0);
  v_uv1 = in_uv1;
  v_color = in_color;
}
