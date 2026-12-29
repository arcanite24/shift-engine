#version 450
// Guest-authoritative CMapRenderer fragment shader matching verified retail microcode
// for road fade, road solid AA, and textured map icons.

layout(set = 0, binding = 0) uniform sampler2D u_tex;

layout(push_constant) uniform MapPush {
  layout(offset = 64) uint shader_mode;  // 0=road_fade, 1=road_solid, 2=icon_quad, 3=ellipse
  uint is_pwl_srgb;
  float chunk_alpha;
  float half_px_x;
  float half_px_y;
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;

layout(location = 0) out vec4 out_color;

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

void main() {
  if (pc.shader_mode == 0u) {
    float rx = clamp(-v_uv.x, 0.0, 1.0);
    float dist = sqrt(rx * rx + v_uv.y * v_uv.y);
    // Exact Xenos kGetTextureGradients (#3535 [9],[12]): r2 = (ddx(rx), ddy(rx), ddx(v_uv.y), ddy(v_uv.y)).
    vec2 drx = vec2(dFdxCoarse(rx), dFdyCoarse(rx));
    vec2 dvy = vec2(dFdxCoarse(v_uv.y), dFdyCoarse(v_uv.y));
    float d2 = dot(drx, drx) + dot(dvy, dvy);
    float inv_g = inversesqrt(max(d2, 1e-30));
    float width_aa = clamp(inv_g * 0.5, 0.0, 1.0);
    float dist2 = dist + dist;
    float fade = clamp(2.0 - dist2, 0.0, 1.0) * 0.75;
    float r2x = clamp((inv_g * 0.5) * (1.0 - dist2) + 0.5, 0.0, 1.0);
    float alpha_shape = (1.0 - fade) * r2x + fade;
    float a = (v_color.a * width_aa) * alpha_shape;
    if (a <= 0.0) discard;
    out_color = vec4(sqrt(abs(v_color.rgb)), a);
    return;
  }
  if (pc.shader_mode == 1u) {
    float rx = clamp(-v_uv.x, 0.0, 1.0);
    float dist = sqrt(rx * rx + v_uv.y * v_uv.y);
    // Exact Xenos kGetTextureGradients (#3556 [9],[12]): r2 = (ddx(rx), ddy(rx), ddx(v_uv.y), ddy(v_uv.y)).
    vec2 drx = vec2(dFdxCoarse(rx), dFdyCoarse(rx));
    vec2 dvy = vec2(dFdxCoarse(v_uv.y), dFdyCoarse(v_uv.y));
    float d2 = dot(drx, drx) + dot(dvy, dvy);
    float inv_g = inversesqrt(max(d2, 1e-30));
    float width_aa = clamp(0.5 * inv_g, 0.0, 1.0) * v_color.a;
    float edge = clamp((0.5 * inv_g) * (-2.0 * dist + 1.0) + 0.5, 0.0, 1.0);
    float a = width_aa * edge * pc.chunk_alpha;
    if (a <= 0.0) discard;
    out_color = vec4(sqrt(abs(v_color.rgb)), a);
    return;
  }
  if (pc.shader_mode == 3u) {
    // Exact cockpit.fh1frame #3533/#3534 (PS=638f0b7126): c254=(0.5,-2.0,2.0,0.0), c255=(6.0,0.0,-1.0,1.0).
    vec4 t = texture(u_tex, v_uv * 6.0);
    if (pc.is_pwl_srgb != 0u) t.rgb = xenos_pwl_to_linear(t.rgb);
    vec2 p = v_uv * 2.0 - vec2(1.0);
    float dist = sqrt(max(dot(p, p), 0.0));
    // Exact Xenos kGetTextureGradients (#3533 [15]): r3 = (ddx(p.x), ddy(p.x), ddx(p.y), ddy(p.y)).
    vec2 dpx = vec2(dFdxCoarse(p.x), dFdyCoarse(p.x));
    vec2 dpy = vec2(dFdxCoarse(p.y), dFdyCoarse(p.y));
    float d2 = dot(dpx, dpx) + dot(dpy, dpy);
    float inv_g = inversesqrt(max(d2, 1e-30));
    float width_aa = clamp(0.5 * inv_g, 0.0, 1.0) * v_color.a;
    float edge = clamp((0.5 * inv_g) * (-2.0 * dist + 1.0) + 0.5, 0.0, 1.0);
    float a = pc.chunk_alpha * (width_aa * edge) * t.a;
    if (a <= 0.0) discard;
    out_color = vec4(sqrt(abs(t.rgb * v_color.rgb)), a);
    return;
  }
  if (pc.shader_mode == 4u) {
    // World Map terrain tiles (PS=9d70fb7f93): 4-tap +/-0.25 texel box filter at mip 0.
    vec2 d = vec2(0.25) / vec2(textureSize(u_tex, 0));
    vec4 s0 = textureLod(u_tex, v_uv + vec2(-d.x, -d.y), 0.0);
    vec4 s1 = textureLod(u_tex, v_uv + vec2( d.x, -d.y), 0.0);
    vec4 s2 = textureLod(u_tex, v_uv + vec2(-d.x,  d.y), 0.0);
    vec4 s3 = textureLod(u_tex, v_uv + vec2( d.x,  d.y), 0.0);
    if (pc.is_pwl_srgb != 0u) {
      s0.rgb = xenos_pwl_to_linear(s0.rgb);
      s1.rgb = xenos_pwl_to_linear(s1.rgb);
      s2.rgb = xenos_pwl_to_linear(s2.rgb);
      s3.rgb = xenos_pwl_to_linear(s3.rgb);
    }
    vec4 t = 0.25 * (s0 + s1 + s2 + s3);
    float a = (pc.chunk_alpha * v_color.a) * t.a;
    if (a <= 0.0) discard;
    out_color = vec4(sqrt(abs(t.rgb * v_color.rgb)), a);
    return;
  }
  vec4 t = texture(u_tex, v_uv);
  if (pc.is_pwl_srgb != 0u) t.rgb = xenos_pwl_to_linear(t.rgb);
  vec3 rgb = t.rgb * v_color.rgb;
  float a = (pc.chunk_alpha * t.a) * v_color.a;
  if (a <= 0.0) discard;
  out_color = vec4(sqrt(abs(rgb)), a);
}
