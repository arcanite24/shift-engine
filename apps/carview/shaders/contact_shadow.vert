#version 450
// Under-car contact / ambient-occlusion drop shadow quad in drive mode.

layout(set = 0, binding = 0) uniform Frame {
  mat4 view_projection;
} frame;

layout(push_constant) uniform ShadowQuad {
  mat4 model;
  vec4 params;     // x strength [0..1], y min_floor [0..1], z corner_radius, w suspension_clearance [0..1]
  vec4 wheels_uv;  // x front_track_u, y front_axle_v, z rear_track_u, w rear_axle_v (normalized [-1..1])
  vec4 edge_height[2];
} q;

layout(location = 0) out vec2 v_uv;
layout(location = 1) flat out vec4 v_params;
layout(location = 2) flat out vec4 v_wheels;

void main() {
  const vec2 corners[6] = vec2[6](
      vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0),
      vec2(-1.0, -1.0), vec2( 1.0,  1.0), vec2(-1.0,  1.0));
  const vec2 ring[8] = vec2[8](vec2(-1,-1), vec2(0,-1), vec2(1,-1), vec2(1,0),
                               vec2(1,1), vec2(0,1), vec2(-1,1), vec2(-1,0));
  vec2 c;
  float height = 0.0;
  int vid = int(gl_VertexIndex);
  if (int(gl_InstanceIndex) == 1) {
    int corner = vid % 3;
    int i = (vid / 3 + corner + 7) % 8;
    c = corner == 0 ? vec2(0.0) : ring[i];
    height = corner == 0 ? 0.0 : q.edge_height[i / 4][i % 4];
  } else {
    c = corners[vid];
  }
  v_uv = c;
  v_params = q.params;
  v_wheels = q.wheels_uv;
  vec4 world = q.model * vec4(c.x, height, c.y, 1.0);
  gl_Position = frame.view_projection * world;
}
