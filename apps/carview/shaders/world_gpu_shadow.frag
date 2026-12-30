#version 450
#extension GL_EXT_nonuniform_qualifier : require
precision highp int;
precision highp float;
// GPU-driven world alpha-cutout shadow depth fragment shader (used by headlight shadow atlas
// and Next-Gen 4-cascade CSM / 3-cascade Car PSSM indirect draws).
// Matches retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD 0.75 foliage cutoff and 0.42 prop cutoff.

layout(set = 1, binding = 0) uniform sampler world_sampler;
layout(set = 1, binding = 1) uniform texture2D textures[];

struct DrawGpu {
  vec4 tint;
  vec4 params;
  uvec4 tex0;
  uvec4 tex1;
  vec4 box_min;
  vec4 box_max;
  uvec4 draw;
  vec4 shift;
};
layout(std430, set = 2, binding = 0) readonly buffer Draws { DrawGpu items[]; };

layout(location = 2) in vec2 v_uv0;
layout(location = 5) flat in vec2 v_fade;
layout(location = 6) flat in uint v_draw;

const uint kFlagTextured = 1u, kFlagGrass = 262144u;

void main() {
  DrawGpu d = items[v_draw];
  uint flags = uint(round(d.params.y));
  if ((flags & kFlagTextured) != 0u) {
    float cutoff = ((flags & kFlagGrass) != 0u) ? 0.75 : 0.42;
    float a = texture(sampler2D(textures[nonuniformEXT(d.tex0.x)], world_sampler), v_uv0 * d.tint.xy).a;
    if (a < cutoff) discard;
  }
}
