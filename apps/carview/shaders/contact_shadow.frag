#version 450
// Phase B Universal Under-Car Soft Contact AO Grounding (< 0.05 ms on all 4 tiers):
// Analytical rounded-box chassis AO + 4 per-car wheel tire contact patches modulated by
// dynamic suspension clearance so player, AI, and traffic cars sit firmly planted in sun,
// shade, overcast, and night.
// Pipeline uses Multiply blend (srcColor=ZERO, dstColor=SRC_COLOR, alpha preserved).

layout(location = 0) in vec2 v_uv;          // [-1..1] across car footprint
layout(location = 1) flat in vec4 v_params; // x strength, y min_dark, z corner_r, w clearance [0..1]
layout(location = 2) flat in vec4 v_wheels; // x front_u, y front_v, z rear_u, w rear_v

layout(location = 0) out vec4 out_color;

float rounded_box_sdf(vec2 p, vec2 b, float r) {
  vec2 d = abs(p) - b + vec2(r);
  return length(max(d, vec2(0.0))) + min(max(d.x, d.y), 0.0) - r;
}

void main() {
  float strength = clamp(v_params.x, 0.0, 1.0);
  float min_dark = clamp(v_params.y, 0.02, 0.95);
  float corner_r = max(v_params.z, 0.15);
  float clearance = clamp(v_params.w, 0.0, 1.0);

  // Suspension clearance softens penumbra spread and gently lifts under-chassis core darkness.
  float spread = mix(0.24, 0.36, clearance);
  float core_w = mix(0.62, 0.42, clearance);
  float outer_w = mix(0.56, 0.42, clearance);

  // Soft outer body AO + diffused chassis core + tight dark wheel-tire contact patches so
  // bright daylight roads preserve surface texture inside the car's shadow (matching retail).
  float d_body = rounded_box_sdf(v_uv, vec2(0.78, 0.84), corner_r);
  float body_edge = 1.0 - smoothstep(-0.06, 0.22, d_body);
  float sd_core = rounded_box_sdf(v_uv, vec2(0.62, 0.74), corner_r * 0.82);
  float body_core = 1.0 - smoothstep(-0.14, spread * 0.85, sd_core);

  // Four per-car wheel contact patch darkenings aligned to actual LF/RF & LR/RR track/wheelbase.
  vec2 wf = vec2(abs(v_uv.x) - v_wheels.x, v_uv.y - v_wheels.y);
  vec2 wr = vec2(abs(v_uv.x) - v_wheels.z, v_uv.y - v_wheels.w);
  float tire_sharp = mix(5.8, 3.8, clearance);
  float front_tires = exp(-dot(wf * vec2(tire_sharp, tire_sharp * 0.82), wf * vec2(tire_sharp, tire_sharp * 0.82)));
  float rear_tires = exp(-dot(wr * vec2(tire_sharp, tire_sharp * 0.82), wr * vec2(tire_sharp, tire_sharp * 0.82)));
  float wheel_ao = max(front_tires, rear_tires);

  // Smooth fade to zero strictly inside quad bounds so edges never show hard clipping.
  float edge_fade = 1.0 - smoothstep(0.80, 1.0, max(abs(v_uv.x), abs(v_uv.y)));
  float eff_strength = edge_fade * strength * mix(1.0, 0.55, clearance);
  float body_ao = clamp(body_edge * outer_w + body_core * core_w, 0.0, 1.0) * eff_strength;
  float tire_ao = clamp(wheel_ao * 0.85, 0.0, 1.0) * eff_strength;

  float body_floor = max(min_dark, 0.16);
  float tire_floor = max(min_dark, 0.08);
  float mul = min(mix(1.0, body_floor, body_ao), mix(1.0, tire_floor, tire_ao));
  out_color = vec4(vec3(mul), 1.0);
}
