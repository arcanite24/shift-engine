// FH2 Xbox One (Durango ForzaTech) clean-room world-anchored 3-stage road wetness, puddles & ripples.
// Strictly opt-in via frame.nextgen_flags.x (kNextGenBitWeather = 1u, kNextGenBitPuddles = 2u).
// Zero effect on Retail/Ultra (when weather_quality == Off or dampness <= 0.001).
// All spatial patterns evaluate strictly in true world-space XZ (100% invariant to car movement/yaw).

float xb1_hash21(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

float xb1_value_noise(vec2 p) {
  vec2 i = floor(p);
  vec2 f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  float a = xb1_hash21(i);
  float b = xb1_hash21(i + vec2(1.0, 0.0));
  float c = xb1_hash21(i + vec2(0.0, 1.0));
  float d = xb1_hash21(i + vec2(1.0, 1.0));
  return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

// Verified diff1norm1_road specular exponent & log2 cubemap mip curve:
//   pow = exp2(1 + 13.684211 * g) * 4 + smoothstep(0.95, 1, g) * 983040
//   mip = 1 - 0.5 * log2(min(1, exp2(1 + 13.684211 * g) * 2^-14)) - smoothstep(0.95, 1, g)
highp float xb1_gloss_to_spec_power(float g) {
  float gc = clamp(g, 0.0, 1.0);
  return exp2(1.0 + 13.684211 * gc) * 4.0 + smoothstep(0.95, 1.0, gc) * 983040.0;
}

float xb1_gloss_to_cube_mip(float g) {
  float gc = clamp(g, 0.0, 1.0);
  float term = min(1.0, exp2(1.0 + 13.684211 * gc) * 0.00006103515625);
  return clamp(1.0 - 0.5 * log2(max(term, 1e-6)) - smoothstep(0.95, 1.0, gc), 0.0, 6.0);
}

// Verified diff1norm1_road animated concentric raindrop ripples in true world-space XZ:
//   phi = fract(fract(t) + phi0)
//   amp = sin(40 * sat(phi + r - 1.10)) * sat((1 - phi) - tau) * r
//   N_rip = normalize(vec3(grad.x, grad.y, 8.0))
vec2 xb1_eval_rain_ripple_grad(highp vec2 world_xz, highp float t_sec, float raindrop_thresh) {
  vec2 total_grad = vec2(0.0);
  for (int layer = 0; layer < 2; ++layer) {
    highp vec2 uv = world_xz * (layer == 0 ? 1.85 : 3.05) + vec2(float(layer) * 13.7, float(layer) * 7.3);
    vec2 cell = floor(uv);
    vec2 local = fract(uv) - vec2(0.5);
    float phi0 = xb1_hash21(cell + vec2(float(layer) * 31.1, 5.7));
    float r = length(local) * 2.0;
    if (r < 0.98 && r > 0.01) {
      float phi = fract(fract(t_sec * (1.20 + 0.35 * float(layer))) + phi0);
      float ring = clamp(phi + r - 1.10, 0.0, 1.0);
      float fade = clamp((1.0 - phi) - raindrop_thresh, 0.0, 1.0) * (1.0 - r);
      float amp = sin(40.0 * ring) * fade * r;
      total_grad += (local / max(r, 0.02)) * amp;
    }
  }
  return total_grad;
}

struct Xb1WetRoadResult {
  float m_damp;
  float m_wet;
  float m_puddle;
  float f0;
  float gloss;
  vec3 wet_normal;
  vec2 ripple_xy;
};

Xb1WetRoadResult xb1_eval_world_wetness(highp vec2 world_xz, vec3 n_in, vec3 n_geom, vec3 up, bool is_road,
                                        float alpha_spec) {
  Xb1WetRoadResult res;
  res.m_damp = 0.0;
  res.m_wet = 0.0;
  res.m_puddle = 0.0;
  float a_s = clamp(alpha_spec, 0.15, 1.0);
  res.f0 = a_s * 0.045594;
  res.gloss = a_s * 0.70;
  res.wet_normal = n_in;
  res.ripple_xy = vec2(0.0);

  uint ng_mask = uint(frame.nextgen_flags.x + 0.5);
  if ((ng_mask & 1u) == 0u || frame.nextgen_weather.x <= 0.001) {
    return res;
  }

  // True world-XZ drainage basin + micro-porosity height (100% world-anchored; zero car-space drift).
  float basin = xb1_value_noise(world_xz * 0.085) * 0.65 + xb1_value_noise(world_xz * 0.27) * 0.35;
  float micro = xb1_value_noise(world_xz * 1.45);
  float h = clamp(basin * 0.85 + (alpha_spec - 0.5) * 0.18, 0.0, 1.0);
  float n_var = 1.0 + 0.40 * (micro - 1.0);
  float nh = n_var * h;

  float damp_01 = clamp(frame.nextgen_weather.x, 0.0, 1.0);
  float wet_01 = clamp(frame.nextgen_weather.y, 0.0, 1.0);
  float puddle_01 = ((ng_mask & 2u) != 0u) ? clamp(frame.nextgen_weather.z, 0.0, 1.0) : 0.0;
  float up_facing = clamp(dot(n_geom, up), 0.0, 1.0);

  // Road/paved surfaces receive full WeatherManager.fxb 3-stage damp/wet/puddle masks;
  // non-road terrain/grass/rocks/roofs/walls strictly get 0% puddles and gentle dampness only.
  if (is_road) {
    res.m_damp = clamp(clamp(nh, 0.0, 1.0) * (damp_01 * 20.0), 0.0, 1.0);
    res.m_wet = clamp(clamp(nh - 0.10, 0.0, 1.0) * (wet_01 * 5.0), 0.0, 1.0);
    res.m_puddle = clamp(clamp(nh - 0.20, 0.0, 1.0) * (puddle_01 * 9.0) * up_facing, 0.0, 1.0);
  } else {
    res.m_damp = clamp(nh * damp_01 * 0.65 * up_facing, 0.0, 0.65);
    res.m_wet = 0.0;
    res.m_puddle = 0.0;
  }

  // Unified dry -> wet film -> standing puddle optical blend (zero double-counting).
  float f0_dry = a_s * 0.045594;
  float gloss_dry = a_s * 0.70;
  res.f0 = mix(mix(f0_dry, 0.017909, res.m_wet), 0.020373, res.m_puddle);
  res.gloss = mix(mix(gloss_dry, 0.40, res.m_wet), 1.0, res.m_puddle);

  if (is_road && (res.m_wet > 0.001 || res.m_puddle > 0.001)) {
    vec3 flat_n = normalize(mix(n_in, up, clamp(res.m_puddle * 0.94 + res.m_wet * 0.25, 0.0, 0.97)));
    if (res.m_puddle > 0.04 && frame.nextgen_weather.w > 0.01) {
      vec2 grad = xb1_eval_rain_ripple_grad(world_xz, frame.env_basis_x.w, frame.nextgen_weather2.x);
      vec3 rip_n = normalize(vec3(grad.x, grad.y, 8.0));
      vec3 t_w = normalize(abs(up.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : cross(up, vec3(0.0, 1.0, 0.0)));
      vec3 b_w = normalize(cross(up, t_w));
      vec3 world_rip = normalize(t_w * rip_n.x + b_w * rip_n.y + up * rip_n.z);
      float rip_w = clamp(res.m_puddle * frame.nextgen_weather.w, 0.0, 0.85);
      flat_n = normalize(mix(flat_n, world_rip, rip_w));
      res.ripple_xy = grad * rip_w;
    }
    res.wet_normal = flat_n;
  }
  return res;
}
