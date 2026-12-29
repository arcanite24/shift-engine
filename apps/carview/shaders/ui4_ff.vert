#version 450
// Shared Vulkan 1.3 CFixedFunctionRendererX360 Vertex Shader (Wave P2-1: FH1/FH2 + FM3).
// Matches verified Xenos microcode (#354 & #363): 32B POS3+NORM3+UV2, up to 8 Blinn-Phong lights,
// 3-stage 4x4 g_TextureTransforms, and optional FM3 viewportSize NDC pixel-snapping.

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec3 in_norm;
layout(location = 2) in vec2 in_uv;

layout(set = 0, binding = 0, std140) uniform Ui4FfUniforms {
  mat4 world;
  mat4 world_view;
  mat4 world_view_proj;
  vec4 viewport_size;   // (.xy = 0.5*w, 0.5*h; .zw = 2/w, 2/h) for FM3 pixel-snap
  vec4 mat_ambient;
  vec4 mat_diffuse;
  vec4 mat_emissive;
  vec4 mat_specular;
  vec4 mat_params;      // (.x = spec_power, .y = opacity, .zw = blur_step)
  vec4 flags_vec;       // (.x = light_count [0..8], .y = spec_en, .z = gamma2_encode, .w = fm3_pixel_snap)
  vec4 alpha_test_vec;  // (.x = enable, .y = func [1..8], .z = ref [0..1], .w = active_stage_mask)
  vec4 lights[56];      // 8 lights x 7 vec4s (pos, neg_dir_is_dir, amb, diff, spec, atten, spot_flags)
  mat4 tex_xform[3];
  vec4 color_stage[3];
  vec4 alpha_stage[3];
  vec4 tex_sat_addr[3]; // (.x = saturation, .y = addr_u, .z = addr_v, .w = bound_flag)
  vec4 border_color[3];
} u;

layout(location = 0) out vec4 v_color0;
layout(location = 1) out vec3 v_color1;
layout(location = 2) out vec2 v_uv0;
layout(location = 3) out vec2 v_uv1;
layout(location = 4) out vec2 v_uv2;

vec2 apply_tex_xform(mat4 m, vec2 uv) {
  // Exact row-major g_TextureTransforms[s]: uv_s = u*T[0].xy + v*T[1].xy + T[3].xy.
  return vec2(uv.x * m[0].x + uv.y * m[1].x + m[3].x,
              uv.x * m[0].y + uv.y * m[1].y + m[3].y);
}

void main() {
  vec4 pos4 = vec4(in_pos, 1.0);
  vec4 clip = u.world_view_proj * pos4;

  // FM3 VS pixel-snapping (#363): Xenos D3D9 computes floor((ndc + 1) * vp.xy + 0.001) - 0.5
  // (D3D9 pixel centers at (0,0)). Converting Xenos D3D9 snapped NDC to Vulkan pixel centers
  // at (0.5,0.5) adds (+0.5, -0.5) in Y-up pixel space: (-0.5,-0.5) + (+0.5,-0.5) = (0.0,-1.0).
  if (u.flags_vec.w > 0.5 && abs(clip.w) > 1e-6) {
    vec2 ndc = clip.xy / clip.w;
    vec2 snapped =
        (floor((ndc + vec2(1.0)) * u.viewport_size.xy + vec2(0.001)) + vec2(0.0, -1.0)) * u.viewport_size.zw -
        vec2(1.0);
    clip.xy = snapped * clip.w;
  }
  if (u.flags_vec.w > 1.5) {
    // Exact Xbox 360 Xenos D24FS8 Reverse-Z viewport transform (zscale=-1, zoff=+1 -> z_hw = 1 - z_ndc).
    clip.z = clip.w - clip.z;
  }
  gl_Position = clip;

  v_uv0 = apply_tex_xform(u.tex_xform[0], in_uv);
  v_uv1 = apply_tex_xform(u.tex_xform[1], in_uv);
  v_uv2 = apply_tex_xform(u.tex_xform[2], in_uv);

  int light_count = clamp(int(u.flags_vec.x + 0.5), 0, 8);
  bool spec_en = u.flags_vec.y > 0.5;
  vec3 amb_acc = vec3(0.0);
  vec3 diff_acc = vec3(0.0);
  vec3 spec_acc = vec3(0.0);

  if (light_count > 0) {
    vec3 wpos = (u.world * pos4).xyz;
    vec3 wnorm = normalize((mat3(u.world) * in_norm) + vec3(1e-7));
    vec3 vpos = (u.world_view * pos4).xyz;
    vec3 view_dir = normalize(-vpos + vec3(0.0, 0.0, 1e-7));

    for (int i = 0; i < 8; ++i) {
      if (i >= light_count) break;
      int base = i * 7;
      vec4 l_pos = u.lights[base + 0];
      vec4 l_dir = u.lights[base + 1];
      vec4 l_amb = u.lights[base + 2];
      vec4 l_diff = u.lights[base + 3];
      vec4 l_spec = u.lights[base + 4];
      vec4 l_atten = u.lights[base + 5];
      vec4 l_spot = u.lights[base + 6];

      float is_dir = l_dir.w;
      vec3 to_light = l_pos.xyz - wpos;
      float dist = length(to_light);
      vec3 L = (is_dir > 0.5) ? normalize(l_dir.xyz + vec3(1e-7)) : (to_light / max(dist, 1e-5));

      float att = 1.0;
      if (is_dir <= 0.5) {
        float denom = l_atten.x + l_atten.y * dist + l_atten.z * dist * dist;
        att = (denom > 1e-6) ? (1.0 / denom) : 1.0;
        if (l_spot.w > 0.5) {
          float rho = dot(L, normalize(l_dir.xyz + vec3(1e-7)));
          float s = clamp((rho - l_spot.x) * max(l_spot.y, 1e-4), 0.0, 1.0);
          att *= s;
        }
      }

      float ndotl = max(dot(wnorm, L), 0.0);
      amb_acc += l_amb.rgb * att;
      diff_acc += l_diff.rgb * ndotl * att;

      if (spec_en && ndotl > 0.0) {
        vec3 H = normalize(L + view_dir);
        float ndoth = max(dot(wnorm, H), 0.0);
        float sp = pow(ndoth, max(u.mat_params.x, 1.0));
        spec_acc += l_spec.rgb * sp * att;
      }
    }
    v_color0.rgb = amb_acc * u.mat_ambient.rgb + diff_acc * u.mat_diffuse.rgb + u.mat_emissive.rgb;
  } else {
    // Unlit UI4 elements pass diffuse + emissive directly (opacity in alpha).
    v_color0.rgb = u.mat_diffuse.rgb + u.mat_emissive.rgb;
  }
  // Retail FM3 Xenos VS (untextured 360B & textured 396B): oTexCoord.w = mat_diffuse.a * mat_ambient.a ONLY;
  // opacity (ps_c5.x) is applied solely in PS alpha_stage when arg2 == TFACTOR (as.z == 1).
  // FH1/FH2 (flags_vec.w == 0) and un-hooked FM3 streams (flags_vec.w == 1) stay 100% bit-identical.
  v_color0.a = (u.flags_vec.w > 1.5) ? (u.mat_diffuse.a * u.mat_ambient.a)
                                     : (u.mat_diffuse.a * u.mat_ambient.a * u.mat_params.y);
  v_color1 = spec_en ? (spec_acc * u.mat_specular.rgb) : vec3(0.0);
}
