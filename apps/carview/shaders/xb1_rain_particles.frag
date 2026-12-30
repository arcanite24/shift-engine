#version 450
// FH2 Xbox One Forward+-Lit GPU Rain Streak Fragment Shader (blob_277 equivalent).
// Outputs quarter-res depth-occluded premultiplied HDR rain streaks lit by Clustered Forward+
// dynamic lights (headlights, streetlamps, brake lights) for bilateral upsample.
layout(set = 0, binding = 1) uniform sampler2D scene_depth;
struct Xb1LightGpu {
  vec4 pos_radius;
  vec4 dir_cos;
  vec4 color_type;
  vec4 spot_params;
};
layout(std430, set = 0, binding = 2) readonly buffer Xb1ForwardPlusBuf {
  uvec4 grid_dims;
  vec4 depth_params;
  vec4 cam_fwd_near;
  vec4 shadow_params;
  vec4 pssm_biases;
  mat4 csm3_matrix;
  mat4 pssm_matrix[3];
  Xb1LightGpu lights[64];
  uint cluster_grid[3072];
  uint cluster_indices[16384];
} fplus;

layout(push_constant) uniform RainDrawPc {
  mat4 view_proj;
  vec4 eye_near;     // xyz eye, w near
  vec4 light_revz;   // xyz sun_dir, w reverse_z
  vec4 light_col_r;  // rgb directional+ambient rain light, w eff_rain
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in float v_alpha;
layout(location = 2) in float v_lin_depth;
layout(location = 3) in vec3 v_world_pos;

layout(location = 0) out vec4 out_rain;

float linear_depth(float z, bool rev_z) {
  float n = max(pc.eye_near.w, 0.05);
  if (rev_z) return (z <= 1e-6) ? 1e5 : (n / z);
  return (z >= 0.999999) ? 1e5 : (n / (1.0 - z));
}

void main() {
  if (v_alpha <= 0.001) discard;
  uint rflags = uint(pc.light_revz.w + 0.5);
  bool rev_z = (rflags & 1u) != 0u;
  bool cockpit_cam = (rflags & 2u) != 0u;
  vec2 dsz = max(vec2(textureSize(scene_depth, 0)), vec2(1.0));
  vec2 qsz = max(floor(dsz * 0.25), vec2(1.0));
  vec2 depth_uv = clamp(gl_FragCoord.xy / qsz, vec2(0.001), vec2(0.999));
  // Conservative 4-corner min-depth across the 4x4 full-res pixel footprint so thin foreground
  // occluders (cockpit A-pillars, mirror stalks, roof frames) never leak outdoor rain streaks.
  vec2 foot = 1.5 / dsz;
  float sd0 = linear_depth(textureLod(scene_depth, clamp(depth_uv + vec2(-foot.x, -foot.y), vec2(0.001), vec2(0.999)), 0.0).r, rev_z);
  float sd1 = linear_depth(textureLod(scene_depth, clamp(depth_uv + vec2( foot.x, -foot.y), vec2(0.001), vec2(0.999)), 0.0).r, rev_z);
  float sd2 = linear_depth(textureLod(scene_depth, clamp(depth_uv + vec2(-foot.x,  foot.y), vec2(0.001), vec2(0.999)), 0.0).r, rev_z);
  float sd3 = linear_depth(textureLod(scene_depth, clamp(depth_uv + vec2( foot.x,  foot.y), vec2(0.001), vec2(0.999)), 0.0).r, rev_z);
  float sd = min(min(sd0, sd1), min(sd2, sd3));
  if (cockpit_cam && sd < 2.25) discard;
  float soft_occ = clamp((sd - v_lin_depth) / 0.45, 0.0, 1.0);
  if (soft_occ <= 0.005) discard;

  float radial_x = 1.0 - abs(v_uv.x * 2.0 - 1.0);
  float taper_y = sin(clamp(v_uv.y, 0.0, 1.0) * 3.14159265);
  float shape = radial_x * radial_x * taper_y;
  float a = clamp(v_alpha * shape * soft_occ, 0.0, 0.85);
  vec3 lit = max(pc.light_col_r.rgb, vec3(0.08, 0.10, 0.13));

  // Clustered Forward+ local illumination on rain streaks (headlight beams & streetlamps).
  if (fplus.grid_dims.w > 0u) {
    int nx = max(int(fplus.grid_dims.x), 1);
    int ny = max(int(fplus.grid_dims.y), 1);
    int nz = max(int(fplus.grid_dims.z), 1);
    float z = max(v_lin_depth, max(fplus.cam_fwd_near.w, 0.05));
    int slice = clamp(int(floor(log2(max(z, 1e-3)) * fplus.depth_params.x + fplus.depth_params.y)), 0, nz - 1);
    int cx = clamp(int(depth_uv.x * float(nx)), 0, nx - 1);
    int cy = clamp(int(depth_uv.y * float(ny)), 0, ny - 1);
    uint cid = uint((slice * ny + cy) * nx + cx);
    uint packed = fplus.cluster_grid[min(cid, 3071u)];
    uint c_off = packed >> 8u;
    uint c_cnt = min(packed & 0xFFu, 32u);
    for (uint ci = 0u; ci < c_cnt; ++ci) {
      uint li = fplus.cluster_indices[min(c_off + ci, 16383u)];
      if (li >= 64u) continue;
      Xb1LightGpu L = fplus.lights[li];
      vec3 to_l = L.pos_radius.xyz - v_world_pos;
      float d2 = dot(to_l, to_l);
      float r = max(L.pos_radius.w, 0.25);
      if (d2 >= r * r || d2 < 1e-4) continue;
      float dist = sqrt(d2);
      float spot_w = 1.0;
      if (L.color_type.w >= 1.5) {
        float ang = dot(-to_l / dist, L.dir_cos.xyz);
        if (ang <= L.dir_cos.w) continue;
        spot_w = smoothstep(L.dir_cos.w, max(L.spot_params.x, L.dir_cos.w + 0.02), ang);
      }
      float ratio = d2 / (r * r);
      float win = clamp(1.0 - ratio * ratio, 0.0, 1.0);
      float att = (win * win) / (1.0 + max(L.spot_params.w, 0.02) * d2);
      lit += L.color_type.rgb * (att * spot_w * 0.65);
    }
  }
  lit *= vec3(0.86, 0.91, 0.98);
  out_rain = vec4(lit * a, a);
}
