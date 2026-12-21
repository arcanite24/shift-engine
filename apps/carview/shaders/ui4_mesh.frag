#version 450
// Layer 3 Shared Anark UI4 Mesh, 3-Texture Combiner & Stencil Mask Fragment Shader (M5.3).
layout(location = 0) in vec2 v_uv0;
layout(location = 1) in vec2 v_uv1;
layout(location = 2) in vec4 v_color;

layout(push_constant) uniform Ui4Push {
  vec4 uv_scale_offset;  // (scale_u, scale_v, offset_u, offset_v)
  vec4 uv_rot_flags;     // (cos_rot, sin_rot, color_op, flags_bits)
  vec4 effect_rgba;      // secondary tint / outline color
  vec4 effect_params;    // (outline_width, bevel_strength, bevel_dir_x, bevel_dir_y)
} pc;

layout(set = 0, binding = 0) uniform sampler2D tex_albedo;
layout(set = 0, binding = 1) uniform sampler2D tex_mask;
layout(set = 0, binding = 2) uniform sampler2D tex_detail;

layout(location = 0) out vec4 out_color;

vec2 apply_address(vec2 uv, uint flags) {
  vec2 res = uv;
  if ((flags & 16u) != 0u) {
    res.x = fract(res.x);
  } else {
    res.x = clamp(res.x, 0.0, 1.0);
  }
  if ((flags & 32u) != 0u) {
    res.y = fract(res.y);
  } else {
    res.y = clamp(res.y, 0.0, 1.0);
  }
  return res;
}

void main() {
  uint flags = uint(pc.uv_rot_flags.w + 0.5);
  uint color_op = uint(pc.uv_rot_flags.z + 0.5);

  vec4 c = v_color;
  if ((flags & 1u) != 0u) {
    bool oob = (((flags & 128u) != 0u) && (v_uv0.x < 0.0 || v_uv0.x > 1.0)) ||
               (((flags & 256u) != 0u) && (v_uv0.y < 0.0 || v_uv0.y > 1.0));
    vec4 s0 = oob ? vec4(0.0) : texture(tex_albedo, apply_address(v_uv0, flags));
    if (color_op == 5u) {
      c = vec4(clamp(c.rgb * s0.rgb * 2.0, 0.0, 1.0), c.a * s0.a);
    } else if (color_op == 3u) {
      c = vec4(clamp(c.rgb + s0.rgb, 0.0, 1.0), c.a * s0.a);
    } else {
      c *= s0;
    }
  }
  if ((flags & 2u) != 0u) {
    vec4 s1 = texture(tex_mask, clamp(v_uv1, 0.0, 1.0));
    c *= s1;
  }
  if ((flags & 4u) != 0u) {
    vec4 s2 = texture(tex_detail, clamp(v_uv1, 0.0, 1.0));
    c.rgb = clamp(c.rgb * s2.rgb, 0.0, 1.0);
    c.a *= s2.a;
  }
  if ((flags & 8u) != 0u && c.a < 0.02) {
    discard;
  }
  // Optional premultiplied output flag (bit 6)
  if ((flags & 64u) != 0u) {
    c.rgb *= c.a;
  }
  out_color = c;
}
