#version 450
// carview showroom: car-space vertices, per-draw model matrix, impact-zone
// cosmetic damage deformation, and the tyre's radial fit (FORMAT-CARS).

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec4 in_frame;  // unit quaternion (x, y, z, w), snorm
layout(location = 2) in vec2 in_uv0;    // unorm, before the sub-section's transform
layout(location = 3) in vec2 in_uv1;
layout(location = 4) in vec4 in_light;  // baked lighting bytes, unorm

layout(set = 0, binding = 0) uniform Frame {
  mat4 view_projection;
  vec4 eye;
  vec4 key_light;
  vec4 fill_light;
  vec4 options;
  vec4 tint_light;
  vec4 reflect_tint;
  mat4 transparent_view_projection;
  vec4 stripe;
  mat4 shadow_matrix;
  vec4 shadow;
  vec4 shadow_bias;
  vec4 world_fade;
  vec4 drive;
  vec4 sun_color;
  vec4 sky_color;
  vec4 ground_color;
  vec4 fog_color;
  vec4 fog_scatter;
  vec4 fog_params;
  vec4 car_light_top;
  vec4 car_light_bot;
  mat4 shadow_matrix_far;
  vec4 shadow_far_bias;
  vec4 env_basis_x;
  vec4 env_basis_y;
  vec4 env_basis_z;
  vec4 paint_two_tone;
  vec4 paint_finish;
  vec4 damage_dirt;
  vec4 damage_zones;  // x front, y rear, z left, w right (0..1)
  vec4 car_sun_color; // rgb sun scaled by IBLDirectScaleCar, w ibl_direct_car (<0 fallback)
  mat4 shadow_matrix_mid;
  vec4 shadow_mid_bias;
  vec4 phase_b_params;
  vec4 ambient_color;
  vec4 cockpit_mfd;
  vec4 cockpit_mfd_ext;
  vec4 damage_corners;
  vec4 paint_shader_a;
  vec4 paint_shader_b;
  vec4 paint_shader_c;
  vec4 paint_shader_d;
  vec4 region_two_tone[3];
  vec4 region_finish[3];
  vec4 rim_shader;
  vec4 rim_tint_dirt;
} frame;

layout(push_constant) uniform Draw {
  mat4 model;
  vec4 uv0;     // U offset, U scale, V offset, V scale
  vec4 uv1;
  vec4 tint;
  vec4 params;  // x material class, y flags
} draw;

struct CarInstanceGpu {
  mat4 model;
  vec4 stripe;
  vec4 lamp_rgb[40];
  vec4 pad;
};
layout(std430, set = 0, binding = 6) readonly buffer CarInstances { CarInstanceGpu car_instances[]; };

layout(location = 0) out vec3 v_position;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec2 v_uv0;
layout(location = 3) out vec2 v_uv1;
layout(location = 4) out vec4 v_prt_sh;  // x = L0 AO [0..1], yzw = car-frame PRT bent normal
layout(location = 5) flat out uint v_instance;
layout(location = 6) out vec3 v_tangent;
layout(location = 7) out vec3 v_bitangent;
layout(location = 8) out vec3 v_local_pos;
layout(location = 9) out vec3 v_hub_radial;
layout(location = 10) out float v_tex_damage;

// 0 = full car vertex shader, 1 = depth-only shadow fast path, 2 = lean mobile instanced AI fast path
layout(constant_id = 10) const int kCarVertMode = 0;

const uint kFlagInstanced = 8192u;

vec3 rotate(vec4 q, vec3 v) {
  return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

void main() {
  vec3 p = in_position;
  uint flags = uint(round(draw.params.y));
  v_instance = uint(gl_InstanceIndex);
  mat4 model_mat = (flags & kFlagInstanced) != 0u ? (car_instances[v_instance].model * draw.model) : draw.model;
  vec4 world = model_mat * vec4(p, 1.0);
  if (kCarVertMode == 1) {
    // Shadow-only fast path: zero quaternion rotations, zero 3x3 cofactor matrix, zero damage ripple.
    v_position = vec3(0.0);
    v_normal = vec3(0.0, 1.0, 0.0);
    v_tangent = vec3(1.0, 0.0, 0.0);
    v_bitangent = vec3(0.0, 0.0, 1.0);
    v_local_pos = vec3(0.0);
    v_hub_radial = vec3(0.0);
    v_uv0 = vec2(0.0);
    v_uv1 = vec2(0.0);
    v_prt_sh = vec4(1.0, 0.0, 1.0, 0.0);
    v_tex_damage = 0.0;
    gl_Position = frame.view_projection * world;
  } else {
  vec4 q = normalize(in_frame);
  vec3 n = rotate(q, vec3(1.0, 0.0, 0.0));
  // Cofactor matrix avoids expensive per-vertex mat3 inverse() while preserving exact normals
  // under non-uniform wheel/tyre scaling and mirrored transforms.
  mat3 m3 = mat3(model_mat);
  vec3 cf0 = cross(m3[1], m3[2]);
  vec3 cf1 = cross(m3[2], m3[0]);
  vec3 cf2 = cross(m3[0], m3[1]);
  float det_sign = dot(m3[0], cf0) < 0.0 ? -1.0 : 1.0;
  mat3 normal_matrix = mat3(cf0 * det_sign, cf1 * det_sign, cf2 * det_sign);
  vec3 wn = normalize(normal_matrix * n);
  vec3 wt = vec3(1.0, 0.0, 0.0);
  vec3 wb = vec3(0.0, 0.0, 1.0);
  if (kCarVertMode != 2) {
    vec3 t = rotate(q, vec3(0.0, 1.0, 0.0));
    vec3 b = rotate(q, vec3(0.0, 0.0, -1.0));
    wt = normalize(m3 * t);
    wb = normalize(m3 * b);
  }

  // Cosmetic impact-zone mesh dent deformation ONLY on exterior crushable panels
  // (kOpaque=0, kPaint=1, kLamp=3, kChrome=9, kCarbon=10; excludes kGlass=2, kInterior=4,
  // kGauge=5, kTyre=6, kRim=7, kCaliper=8, kWorld=11). Weighted by per-vertex .carbin crush
  // weight in_light.w when present, with clean fallback for legacy bakes without crush weights.
  // CAR-29: Instanced AI/traffic cars unpack per-instance damage zones from car_instances[].pad.y.
  uint klass = uint(round(draw.params.x));
  bool crushable_class = (klass == 0u || klass == 1u || klass == 3u || klass == 9u || klass == 10u);
  bool is_inst = (flags & kFlagInstanced) != 0u;
  uint dmg_flags_u = uint(max(frame.rim_tint_dirt.w, 0.0) + 0.5);
  bool has_voxel_dmg = !is_inst && ((dmg_flags_u & 4u) != 0u);
  // Retail VS#0: when live 10x10x10 voxel deformation is active, vertices are already morphed
  // by exact 3D .carbin crush vectors (normals untouched) and in_light.w carries tex_t.
  v_tex_damage = has_voxel_dmg ? in_light.w : 0.0;
  vec4 dmg_zones = frame.damage_zones;
  if (is_inst) {
    uint pk = uint(round(max(car_instances[v_instance].pad.y, 0.0)));
    dmg_zones = vec4(float(pk & 63u), float((pk >> 6u) & 63u),
                     float((pk >> 12u) & 63u), float((pk >> 18u) & 63u)) * (1.0 / 63.0);
  }
  if (!has_voxel_dmg && crushable_class &&
      (dmg_zones.x + dmg_zones.y + dmg_zones.z + dmg_zones.w) > 0.001) {
    float z_front = (1.0 - smoothstep(-1.95, -0.75, p.z)) * dmg_zones.x;
    float z_rear = smoothstep(0.75, 1.95, p.z) * dmg_zones.y;
    float x_left = (1.0 - smoothstep(-0.95, -0.55, p.x)) * dmg_zones.z;
    float x_right = smoothstep(0.55, 0.95, p.x) * dmg_zones.w;
    bool has_car_crush = !is_inst && ((dmg_flags_u & 2u) != 0u);
    float crush_w = (in_light.w > 0.003) ? in_light.w : (has_car_crush ? 0.0 : 0.65);
    float dent = clamp(max(max(z_front, z_rear), max(x_left, x_right)), 0.0, 1.0) * crush_w;
    if (dent > 0.005) {
      // Subtle realistic panel denting (<= 2.6 cm) without turning thin hoods into wavy floating sheets.
      float crumple = 0.72 + 0.28 * sin(p.x * 11.3 + p.z * 9.7 + p.y * 13.1);
      vec3 push_in = -wn * (dent * 0.026 * crumple);
      world.xyz += push_in;
      vec3 ripple = vec3(sin(p.z * 14.0 + p.y * 10.0), cos(p.x * 13.0 + p.z * 11.0),
                         sin(p.x * 15.0 - p.y * 10.0));
      wn = normalize(wn + ripple * (dent * 0.14));
    }
  }

  v_position = world.xyz;
  v_normal = wn;
  v_tangent = wt;
  v_bitangent = wb;
  v_local_pos = p;
  v_hub_radial = (kCarVertMode == 2) ? vec3(0.0) : (mat3(model_mat) * vec3(0.0, p.y, p.z));
  v_uv0 = vec2(draw.uv0.x + draw.uv0.y * in_uv0.x, draw.uv0.z + draw.uv0.w * in_uv0.y);
  v_uv1 = vec2(draw.uv1.x + draw.uv1.y * in_uv1.x, draw.uv1.z + draw.uv1.w * in_uv1.y);
  // The first lighting byte behaves as L0 occlusion (~100 open to sky); bytes 1..3 store
  // signed int8 bent-normal (-ny, nz, -nx) at length ~90 (CARS.md). When crush weights
  // occupy byte 3 on non-instanced bodies, reconstruct nx magnitude from unit-sphere length.
  float occ = clamp(in_light.x * 255.0 / 100.0, 0.0, 1.0);
  vec3 raw_b = round(in_light.yzw * 255.0);
  vec3 s_b = mix(raw_b, raw_b - 256.0, step(vec3(128.0), raw_b)) * (1.0 / 90.0);
  bool has_car_crush_prt = !is_inst && ((dmg_flags_u & 6u) != 0u);
  float prt_ny = clamp(-s_b.x, -1.0, 1.0);
  float prt_nz = clamp(s_b.y, -1.0, 1.0);
  float prt_nx = has_car_crush_prt
                     ? (sqrt(max(0.0, 1.0 - prt_ny * prt_ny - prt_nz * prt_nz)) * (n.x >= 0.0 ? 1.0 : -1.0))
                     : clamp(-s_b.z, -1.0, 1.0);
  vec3 prt_car = vec3(prt_nx, prt_ny, prt_nz);
  float prt_len2 = dot(prt_car, prt_car);
  vec3 prt_wn = wn;
  if (prt_len2 > 0.08 && dot(prt_car, n) > 0.15) {
    prt_wn = normalize(normal_matrix * (prt_car * inversesqrt(prt_len2)));
  }
  v_prt_sh = vec4(occ, prt_wn);
  // Glass and lamp covers (class 2) are drawn in the game's transparent
  // pass with their own matrix (AUTOSHOW_REFERENCE, up to about 1 px off).
  gl_Position = (klass == 2u ? frame.transparent_view_projection : frame.view_projection) * world;
  }
}
