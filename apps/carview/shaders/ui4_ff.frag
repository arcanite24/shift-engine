#version 450
// Shared Vulkan 1.3 CFixedFunctionRendererX360 Fragment Shader (Wave P2-1: FH1/FH2 + FM3).
// Matches verified Xenos microcode (#354 & #363): 3-tap blur, BT.709-2 luma saturation
// (0.2125, 0.7154, 0.0721), exact 4-float color/alpha combiners, 4 address modes, D3D9 alpha test,
// and per-title gamma2_encode toggle (sqrt(abs(...)) on FH1/FH2; linear passthrough on FM3).

layout(location = 0) in vec4 v_color0;
layout(location = 1) in vec3 v_color1;
layout(location = 2) in vec2 v_uv0;
layout(location = 3) in vec2 v_uv1;
layout(location = 4) in vec2 v_uv2;

layout(set = 0, binding = 0, std140) uniform Ui4FfUniforms {
  mat4 world;
  mat4 world_view;
  mat4 world_view_proj;
  vec4 viewport_size;
  vec4 mat_ambient;
  vec4 mat_diffuse;
  vec4 mat_emissive;
  vec4 mat_specular;
  vec4 mat_params;      // (.x = spec_power, .y = opacity, .zw = blur_step)
  vec4 flags_vec;       // (.x = light_count, .y = spec_en, .z = gamma2_encode, .w = fm3_pixel_snap)
  vec4 alpha_test_vec;  // (.x = enable, .y = func [1..8], .z = ref [0..1], .w = active_stage_mask)
  vec4 lights[56];
  mat4 tex_xform[3];
  vec4 color_stage[3];
  vec4 alpha_stage[3];
  vec4 tex_sat_addr[3]; // (.x = saturation, .y = addr_u, .z = addr_v, .w = xenos_pwl_srgb_flag)
  vec4 border_color[3];
} u;

layout(set = 0, binding = 1) uniform sampler2D tex_stage0;
layout(set = 0, binding = 2) uniform sampler2D tex_stage1;
layout(set = 0, binding = 3) uniform sampler2D tex_stage2;

layout(location = 0) out vec4 out_color;

float address_axis(float c, int mode, out bool is_border) {
  is_border = false;
  if (mode == 0) return fract(c);  // WRAP
  if (mode == 1) {                 // MIRROR
    float t = mod(abs(c), 2.0);
    return (t <= 1.0) ? t : (2.0 - t);
  }
  if (mode == 3) {                 // BORDER
    if (c < 0.0 || c > 1.0) {
      is_border = true;
      return clamp(c, 0.0, 1.0);
    }
    return c;
  }
  return clamp(c, 0.0, 1.0);       // CLAMP (default = 2)
}

// Exact Xbox 360 Xenos hardware 4-segment PWL decode (TextureSign::kGamma;
// knots 64/255, 96/255, 192/255, slopes (1,2,4,8)/1024, + trunc(lin*scale), /1023).
vec3 xenos_pwl_to_linear(vec3 c) {
  vec3 g = clamp(c, 0.0, 1.0);
  bvec3 ge3 = greaterThanEqual(g, vec3(192.0 / 255.0));
  bvec3 ge2 = greaterThanEqual(g, vec3(96.0 / 255.0));
  bvec3 ge1 = greaterThanEqual(g, vec3(64.0 / 255.0));
  vec3 s32 = mix(vec3(4.0 / 1024.0), vec3(8.0 / 1024.0), ge3);
  vec3 o32 = mix(vec3(-256.0), vec3(-1024.0), ge3);
  vec3 s10 = mix(vec3(1.0 / 1024.0), vec3(2.0 / 1024.0), ge1);
  vec3 o10 = mix(vec3(0.0), vec3(-64.0), ge1);
  vec3 scale = mix(s10, s32, ge2);
  vec3 offset = mix(o10, o32, ge2);
  vec3 lin = g * (255.0 * 1024.0) * scale + offset;
  lin += trunc(lin * scale);
  return lin * (1.0 / 1023.0);
}

vec4 sample_with_addr(int stage_idx, vec2 uv, int addr_u, int addr_v, vec4 border_col) {
  bool bu = false;
  bool bv = false;
  vec2 auv = vec2(address_axis(uv.x, addr_u, bu), address_axis(uv.y, addr_v, bv));
  if (bu || bv) return border_col;
  vec4 t = (stage_idx == 0) ? texture(tex_stage0, auv)
                            : ((stage_idx == 1) ? texture(tex_stage1, auv) : texture(tex_stage2, auv));
  if (u.tex_sat_addr[stage_idx].w > 0.5) {
    t.rgb = xenos_pwl_to_linear(t.rgb);
  }
  return t;
}

vec4 sample_stage(int stage_idx, vec2 uv) {
  int addr_u = int(u.tex_sat_addr[stage_idx].y + 0.5);
  int addr_v = int(u.tex_sat_addr[stage_idx].z + 0.5);
  vec4 bcol = u.border_color[stage_idx];
  vec2 blur = u.mat_params.zw;
  if (stage_idx == 0 && (abs(blur.x) > 1e-6 || abs(blur.y) > 1e-6)) {
    // Exact RenderSceneBlur 3-tap directional blur (#354): (S(uv) + S(uv+step/3) + S(uv+2*step/3)) / 3.
    vec4 s0 = sample_with_addr(0, uv, addr_u, addr_v, bcol);
    vec4 s1 = sample_with_addr(0, uv + blur * (1.0 / 3.0), addr_u, addr_v, bcol);
    vec4 s2 = sample_with_addr(0, uv + blur * (2.0 / 3.0), addr_u, addr_v, bcol);
    return (s0 + s1 + s2) * (1.0 / 3.0);
  }
  return sample_with_addr(stage_idx, uv, addr_u, addr_v, bcol);
}

bool pass_alpha_test(float a, int func, float ref_a) {
  if (func == 1) return false;              // NEVER
  if (func == 2) return a < ref_a;          // LESS
  if (func == 3) return abs(a - ref_a) < (0.5 / 255.0);  // EQUAL
  if (func == 4) return a <= ref_a;         // LESSEQUAL
  if (func == 5) return a > ref_a;          // GREATER
  if (func == 6) return abs(a - ref_a) >= (0.5 / 255.0); // NOTEQUAL
  if (func == 7) return a >= ref_a;         // GREATEREQUAL
  return true;                              // ALWAYS (8)
}

void main() {
  vec3 cur_rgb = v_color0.rgb;
  float cur_a = v_color0.a;
  uint stage_mask = uint(u.alpha_test_vec.w + 0.5);
  vec2 uvs[3] = vec2[3](v_uv0, v_uv1, v_uv2);

  for (int s = 0; s < 3; ++s) {
    if ((stage_mask & (1u << uint(s))) == 0u) continue;
    vec4 tex = sample_stage(s, uvs[s]);
    // Exact BT.709-2 luma weights (0x3E59999A, 0x3F372474, 0x3D93A92A) from TU4/FM3 microcode.
    float luma = dot(tex.rgb, vec3(0.2125, 0.7154, 0.0721));
    vec3 t = mix(vec3(luma), tex.rgb, u.tex_sat_addr[s].x);
    vec4 cs = u.color_stage[s];
    vec4 as = u.alpha_stage[s];
    cur_rgb = (cur_rgb * (vec3(1.0) + cs.x * (t - vec3(1.0))) + t * cs.z + vec3(cs.w)) * cs.y;
    cur_a = cur_a + as.x * (cur_a * (as.y * tex.a - 1.0) + (u.mat_params.y * tex.a) * as.z);
  }

  if (u.alpha_test_vec.x > 0.5) {
    if (!pass_alpha_test(cur_a, int(u.alpha_test_vec.y + 0.5), u.alpha_test_vec.z)) {
      discard;
    }
  }

  vec3 lit = cur_rgb + v_color1;
  if (u.flags_vec.z > 0.5) {
    // FH1/FH2 exact PS gamma-2.0 encode: sqrt(abs(cur_rgb + iColor1.rgb));
    // FM4 RenderScene p0/p1 also squares alpha: oC0.w = r1.w * r1.w (flags_vec.z == 2.0).
    float out_a = (u.flags_vec.z > 1.5) ? (cur_a * cur_a) : cur_a;
    out_color = vec4(sqrt(abs(lit)), out_a);
  } else {
    // FM3 exact PS: linear/gamma-space passthrough (no sqrt).
    out_color = vec4(lit, cur_a);
  }
}
