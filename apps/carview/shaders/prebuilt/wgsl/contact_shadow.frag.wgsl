diagnostic(off, derivative_uniformity);

struct FragmentOutput {
    @location(0) out_color: vec4<f32>,
}

var<private> v_uv_1: vec2<f32>;
var<private> v_params_1: vec4<f32>;
var<private> v_wheels_1: vec4<f32>;
var<private> out_color: vec4<f32>;

fn rounded_box_sdf(p: vec2<f32>, b: vec2<f32>, r: f32) -> f32 {
    var p_1: vec2<f32>;
    var b_1: vec2<f32>;
    var r_1: f32;
    var d: vec2<f32>;

    p_1 = p;
    b_1 = b;
    r_1 = r;
    let _e10 = p_1;
    let _e12 = b_1;
    let _e14 = r_1;
    d = ((abs(_e10) - _e12) + vec2(_e14));
    let _e18 = d;
    let _e23 = d;
    let _e25 = d;
    let _e31 = r_1;
    return ((length(max(_e18, vec2(0f))) + min(max(_e23.x, _e25.y), 0f)) - _e31);
}

fn main_1() {
    var strength: f32;
    var min_dark: f32;
    var corner_r: f32;
    var clearance: f32;
    var spread: f32;
    var core_w: f32;
    var outer_w: f32;
    var d_body: f32;
    var body_edge: f32;
    var sd_core: f32;
    var body_core: f32;
    var wf: vec2<f32>;
    var wr: vec2<f32>;
    var tire_sharp: f32;
    var front_tires: f32;
    var rear_tires: f32;
    var wheel_ao: f32;
    var edge_fade: f32;
    var eff_strength: f32;
    var body_ao: f32;
    var tire_ao: f32;
    var body_floor: f32;
    var tire_floor: f32;
    var mul: f32;

    let _e4 = v_params_1;
    strength = clamp(_e4.x, 0f, 1f);
    let _e10 = v_params_1;
    min_dark = clamp(_e10.y, 0.02f, 0.95f);
    let _e16 = v_params_1;
    corner_r = max(_e16.z, 0.15f);
    let _e21 = v_params_1;
    clearance = clamp(_e21.w, 0f, 1f);
    let _e29 = clearance;
    spread = mix(0.24f, 0.36f, _e29);
    let _e34 = clearance;
    core_w = mix(0.62f, 0.42f, _e34);
    let _e39 = clearance;
    outer_w = mix(0.56f, 0.42f, _e39);
    let _e42 = v_uv_1;
    let _e46 = corner_r;
    let _e47 = rounded_box_sdf(_e42, vec2<f32>(0.78f, 0.84f), _e46);
    d_body = _e47;
    let _e53 = d_body;
    body_edge = (1f - smoothstep(-0.06f, 0.22f, _e53));
    let _e57 = v_uv_1;
    let _e61 = corner_r;
    let _e64 = rounded_box_sdf(_e57, vec2<f32>(0.62f, 0.74f), (_e61 * 0.82f));
    sd_core = _e64;
    let _e69 = spread;
    let _e72 = sd_core;
    body_core = (1f - smoothstep(-0.14f, (_e69 * 0.85f), _e72));
    let _e76 = v_uv_1;
    let _e79 = v_wheels_1;
    let _e82 = v_uv_1;
    let _e84 = v_wheels_1;
    wf = vec2<f32>((abs(_e76.x) - _e79.x), (_e82.y - _e84.y));
    let _e89 = v_uv_1;
    let _e92 = v_wheels_1;
    let _e95 = v_uv_1;
    let _e97 = v_wheels_1;
    wr = vec2<f32>((abs(_e89.x) - _e92.z), (_e95.y - _e97.w));
    let _e104 = clearance;
    tire_sharp = mix(5.8f, 3.8f, _e104);
    let _e107 = wf;
    let _e108 = tire_sharp;
    let _e109 = tire_sharp;
    let _e114 = wf;
    let _e115 = tire_sharp;
    let _e116 = tire_sharp;
    front_tires = exp(-(dot((_e107 * vec2<f32>(_e108, (_e109 * 0.82f))), (_e114 * vec2<f32>(_e115, (_e116 * 0.82f))))));
    let _e125 = wr;
    let _e126 = tire_sharp;
    let _e127 = tire_sharp;
    let _e132 = wr;
    let _e133 = tire_sharp;
    let _e134 = tire_sharp;
    rear_tires = exp(-(dot((_e125 * vec2<f32>(_e126, (_e127 * 0.82f))), (_e132 * vec2<f32>(_e133, (_e134 * 0.82f))))));
    let _e143 = front_tires;
    let _e144 = rear_tires;
    wheel_ao = max(_e143, _e144);
    let _e150 = v_uv_1;
    let _e153 = v_uv_1;
    edge_fade = (1f - smoothstep(0.8f, 1f, max(abs(_e150.x), abs(_e153.y))));
    let _e160 = edge_fade;
    let _e161 = strength;
    let _e165 = clearance;
    eff_strength = ((_e160 * _e161) * mix(1f, 0.55f, _e165));
    let _e169 = body_edge;
    let _e170 = outer_w;
    let _e172 = body_core;
    let _e173 = core_w;
    let _e179 = eff_strength;
    body_ao = (clamp(((_e169 * _e170) + (_e172 * _e173)), 0f, 1f) * _e179);
    let _e182 = wheel_ao;
    let _e188 = eff_strength;
    tire_ao = (clamp((_e182 * 0.85f), 0f, 1f) * _e188);
    let _e191 = min_dark;
    body_floor = max(_e191, 0.26f);
    let _e195 = min_dark;
    tire_floor = max(_e195, 0.11f);
    let _e200 = body_floor;
    let _e201 = body_ao;
    let _e204 = tire_floor;
    let _e205 = tire_ao;
    mul = min(mix(1f, _e200, _e201), mix(1f, _e204, _e205));
    let _e209 = mul;
    let _e210 = vec3(_e209);
    out_color = vec4<f32>(_e210.x, _e210.y, _e210.z, 1f);
    return;
}

@fragment 
fn main(@location(0) v_uv: vec2<f32>, @location(1) @interpolate(flat) v_params: vec4<f32>, @location(2) @interpolate(flat) v_wheels: vec4<f32>) -> FragmentOutput {
    v_uv_1 = v_uv;
    v_params_1 = v_params;
    v_wheels_1 = v_wheels;
    main_1();
    let _e15 = out_color;
    return FragmentOutput(_e15);
}
