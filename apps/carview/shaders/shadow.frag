#version 450
// carview: the sun shadow pass's cut-outs (props, tree sprites): depth
// only, with retail TREE_DIFF_OPAC_DIRLIGHT_2_2SD PS [6] 0.75 alpha cutoff
// for tree canopy casters and 0.42 for non-tree cutouts.
// No moving-texel gl_FragCoord IGN dither here: LOD00/LOD02 handoff is
// deterministic at the midpoint in world_vert.glsl so tree shadows never flicker.

layout(set = 1, binding = 0) uniform sampler2D albedo;

layout(push_constant) uniform Draw {
  mat4 model;
  vec4 sun;
  vec4 up;
  vec4 tint;    // textured: the tilings in xy
  vec4 params;  // y flags
} draw;

layout(location = 2) in vec2 v_uv0;
layout(location = 5) flat in vec2 v_fade;

const uint kFlagTextured = 1u, kFlagGrass = 262144u;

void main() {
  uint flags = uint(round(draw.params.y));
  float cutoff = ((flags & kFlagGrass) != 0u) ? 0.75 : 0.42;
  if ((flags & kFlagTextured) != 0u && texture(albedo, v_uv0 * draw.tint.xy).a < cutoff) discard;
}
