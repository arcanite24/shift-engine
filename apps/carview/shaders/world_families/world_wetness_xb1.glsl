// FH2 Xbox One (Durango ForzaTech) clean-room 3-stage road wetness, puddles & raindrop ripples.
// Strictly opt-in via frame.nextgen_flags.x (kNextGenBitWeather = 1u, kNextGenBitPuddles = 2u).
// Zero effect on Retail/Ultra (when weather_quality == Off or dampness <= 0.001).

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

// Animated concentric raindrop ripples on standing water (verified diff1norm1_road PS):
//   phase = fract(fract(t) + phi0)
//   wave  = sin(40.0 * sat(phase + r - 1.10)) * sat((1.0 - phase) - raindrop_thresh) * r
//   N_rip = normalize(vec3(wave * n_xy, 8.0))
vec3 xb1_eval_rain_ripples(highp vec2 world_xz, highp float t_sec, float raindrop_thresh, vec3 up) {
  vec2 total_grad = vec2(0.0);
  for (int layer = 0; layer < 2; ++layer) {
    highp vec2 uv = world_xz * (layer == 0 ? 1.85 : 2.95) + vec2(float(layer) * 13.7, float(layer) * 7.3);
    vec2 cell = floor(uv);
    vec2 local = fract(uv) - vec2(0.5);
    float phi0 = xb1_hash21(cell + vec2(float(layer) * 31.1, 5.7));
    float r = length(local) * 2.0;
    if (r < 0.98 && r > 0.01) {
      float phase = fract(fract(t_sec * (1.25 + 0.35 * float(layer))) + phi0);
      float ring = clamp(phase + r - 1.10, 0.0, 1.0);
      float fade = clamp((1.0 - phase) - raindrop_thresh, 0.0, 1.0) * (1.0 - r);
      float wave = sin(40.0 * ring) * fade * r;
      total_grad += (local / max(r, 0.02)) * wave;
    }
  }
  return normalize(vec3(total_grad.x, 8.0, total_grad.y));
}

struct Xb1WetRoadResult {
  float m_damp;
  float m_wet;
  float m_puddle;
  float f0;
  float gloss;
  vec3 wet_normal;
};

Xb1WetRoadResult xb1_eval_world_wetness(highp vec3 world_pos, vec3 n_in, vec3 n_geom, vec3 up, bool is_road,
                                        float spec_luma) {
  Xb1WetRoadResult res;
  res.m_damp = 0.0;
  res.m_wet = 0.0;
  res.m_puddle = 0.0;
  res.f0 = 0.04559;
  res.gloss = 0.10;
  res.wet_normal = n_in;

  uint ng_mask = uint(frame.nextgen_flags.x + 0.5);
  if ((ng_mask & 1u) == 0u || frame.nextgen_weather.x <= 0.001) {
    return res;
  }
  // Procedural world-space drainage basin height + micro porosity noise (smooth, tile-free).
  float basin = xb1_value_noise(world_pos.xz * 0.085) * 0.65 + xb1_value_noise(world_pos.xz * 0.27) * 0.35;
  float micro = xb1_value_noise(world_pos.xz * 1.45);
  float h = clamp(basin * (is_road ? 1.15 : 0.80) + (spec_luma - 0.5) * 0.15, 0.0, 1.0);
  float noise = mix(1.0, micro, 0.40);
  float nh = noise * h;

  float damp_ch = frame.nextgen_weather.x;
  float wet_ch = frame.nextgen_weather.y;
  float puddle_ch = ((ng_mask & 2u) != 0u) ? frame.nextgen_weather.z : 0.0;
  float up_facing = clamp(dot(n_geom, up), 0.0, 1.0);

  res.m_damp = clamp(nh, 0.0, 1.0) * damp_ch;
  res.m_wet = clamp((nh - 0.10) * 1.1111, 0.0, 1.0) * wet_ch;
  res.m_puddle = is_road ? (clamp((nh - 0.20) * 1.25, 0.0, 1.0) * puddle_ch * up_facing)
                         : (clamp((nh - 0.32) * 1.4706, 0.0, 1.0) * puddle_ch * up_facing * 0.65);

  res.f0 = mix(mix(0.04559, 0.01791, res.m_wet), 0.02037, res.m_puddle);
  res.gloss = mix(mix(0.10, 0.40, res.m_wet), 1.0, res.m_puddle);

  // Standing puddles flatten micro-asphalt normals toward world up and receive animated raindrop ripples.
  vec3 flat_n = normalize(mix(n_in, up, clamp(res.m_puddle * 0.92 + res.m_wet * 0.25, 0.0, 0.96)));
  if (res.m_puddle > 0.05 && frame.nextgen_weather.w > 0.01) {
    vec3 rip_n = xb1_eval_rain_ripples(world_pos.xz, frame.env_basis_x.w, frame.nextgen_weather2.x, up);
    // Align ripple perturbation to surface up frame.
    vec3 t_w = normalize(abs(up.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : cross(up, vec3(0.0, 1.0, 0.0)));
    vec3 b_w = normalize(cross(up, t_w));
    vec3 world_rip = normalize(t_w * rip_n.x + up * rip_n.y + b_w * rip_n.z);
    flat_n = normalize(mix(flat_n, world_rip, clamp(res.m_puddle * frame.nextgen_weather.w, 0.0, 0.85)));
  }
  res.wet_normal = flat_n;
  return res;
}
