struct Ui4Push {
    uv_scale_offset: vec4<f32>,
    uv_rot_flags: vec4<f32>,
    effect_rgba: vec4<f32>,
    effect_params: vec4<f32>,
}

struct VertexOutput {
    @location(0) v_uv0_: vec2<f32>,
    @location(1) v_uv1_: vec2<f32>,
    @location(2) v_color: vec4<f32>,
    @builtin(position) gl_Position: vec4<f32>,
}

var<private> in_clip_pos_1: vec4<f32>;
var<private> in_uv0_1: vec2<f32>;
var<private> in_uv1_1: vec2<f32>;
var<private> in_color_1: vec4<f32>;
@group(2) @binding(0) 
var<uniform> pc: Ui4Push;
var<private> v_uv0_: vec2<f32>;
var<private> v_uv1_: vec2<f32>;
var<private> v_color: vec4<f32>;
var<private> gl_Position: vec4<f32>;

fn transform_uv(uv: vec2<f32>) -> vec2<f32> {
    var uv_1: vec2<f32>;
    var centered: vec2<f32>;
    var c: f32;
    var s: f32;
    var rotated: vec2<f32>;

    uv_1 = uv;
    let _e18 = uv_1;
    centered = (_e18 - vec2(0.5f));
    let _e23 = pc;
    c = _e23.uv_rot_flags.x;
    let _e27 = pc;
    s = _e27.uv_rot_flags.y;
    let _e31 = centered;
    let _e33 = c;
    let _e35 = centered;
    let _e37 = s;
    let _e40 = centered;
    let _e42 = s;
    let _e44 = centered;
    let _e46 = c;
    rotated = vec2<f32>(((_e31.x * _e33) - (_e35.y * _e37)), ((_e40.x * _e42) + (_e44.y * _e46)));
    let _e51 = rotated;
    let _e52 = pc;
    let _e59 = pc;
    return (((_e51 * _e52.uv_scale_offset.xy) + vec2(0.5f)) + _e59.uv_scale_offset.zw);
}

fn main_1() {
    let _e17 = in_clip_pos_1;
    gl_Position = _e17;
    let _e18 = in_uv0_1;
    let _e19 = transform_uv(_e18);
    v_uv0_ = _e19;
    let _e20 = in_uv1_1;
    v_uv1_ = _e20;
    let _e21 = in_color_1;
    v_color = _e21;
    return;
}

@vertex 
fn main(@location(0) in_clip_pos: vec4<f32>, @location(1) in_uv0_: vec2<f32>, @location(2) in_uv1_: vec2<f32>, @location(3) in_color: vec4<f32>) -> VertexOutput {
    in_clip_pos_1 = in_clip_pos;
    in_uv0_1 = in_uv0_;
    in_uv1_1 = in_uv1_;
    in_color_1 = in_color;
    main_1();
    gl_Position.y = -(gl_Position.y);
    let _e32 = v_uv0_;
    let _e34 = v_uv1_;
    let _e36 = v_color;
    let _e38 = gl_Position;
    return VertexOutput(_e32, _e34, _e36, _e38);
}
