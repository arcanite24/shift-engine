#version 450
// Guest-authoritative CMapRenderer vertex shader matching verified Xenos microcode.
// 24-byte vertex input: vec3 pos (@0), vec2 uv (@12), unorm RGBA color (@20).

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_color;

layout(push_constant) uniform MapPush {
  mat4 view_proj;
  uint shader_mode;
  uint is_pwl_srgb;
  float chunk_alpha;
  float half_px_x;
  float half_px_y;
} pc;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;

void main() {
  vec4 clip = pc.view_proj * vec4(in_pos, 1.0);
  // Convert Xenos Y-up NDC (negative viewport height) to Vulkan Y-down positive viewport,
  // and apply exact D3D9/Xenos pixel-center (0,0) -> Vulkan (0.5,0.5) half-pixel offset.
  gl_Position = vec4(clip.x + pc.half_px_x * clip.w,
                     -clip.y + pc.half_px_y * clip.w,
                     clip.z, clip.w);
  v_uv = in_uv;
  v_color = in_color;
}
