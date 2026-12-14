diagnostic(off, derivative_uniformity);

struct UiBlurPush {
    inv_tex_size: vec2<f32>,
    offset_px: f32,
    alpha: f32,
    tint_desat: vec4<f32>,
}

struct FragmentOutput {
    @location(0) out_color: vec4<f32>,
}

var<private> v_uv_1: vec2<f32>;
@group(2) @binding(0) 
var<uniform> pc: UiBlurPush;
@group(0) @binding(0) 
var src_tex_tex: texture_2d<f32>;
@group(0) @binding(16) 
var src_tex_smp: sampler;
var<private> out_color: vec4<f32>;

fn main_1() {
    var half_px: vec2<f32>;
    var c: vec3<f32>;
    var luma: f32;
    var graded: vec3<f32>;

    let _e13 = pc;
    let _e15 = pc;
    half_px = (_e13.inv_tex_size * _e15.offset_px);
    let _e19 = v_uv_1;
    let _e20 = textureSample(src_tex_tex, src_tex_smp, _e19);
    c = (_e20.xyz * 0.2f);
    let _e25 = c;
    let _e26 = v_uv_1;
    let _e27 = half_px;
    let _e30 = half_px;
    let _e40 = textureSample(src_tex_tex, src_tex_smp, clamp((_e26 + vec2<f32>(-(_e27.x), -(_e30.y))), vec2(0f), vec2(1f)));
    c = (_e25 + (_e40.xyz * 0.2f));
    let _e45 = c;
    let _e46 = v_uv_1;
    let _e47 = half_px;
    let _e49 = half_px;
    let _e59 = textureSample(src_tex_tex, src_tex_smp, clamp((_e46 + vec2<f32>(_e47.x, -(_e49.y))), vec2(0f), vec2(1f)));
    c = (_e45 + (_e59.xyz * 0.2f));
    let _e64 = c;
    let _e65 = v_uv_1;
    let _e66 = half_px;
    let _e69 = half_px;
    let _e78 = textureSample(src_tex_tex, src_tex_smp, clamp((_e65 + vec2<f32>(-(_e66.x), _e69.y)), vec2(0f), vec2(1f)));
    c = (_e64 + (_e78.xyz * 0.2f));
    let _e83 = c;
    let _e84 = v_uv_1;
    let _e85 = half_px;
    let _e87 = half_px;
    let _e96 = textureSample(src_tex_tex, src_tex_smp, clamp((_e84 + vec2<f32>(_e85.x, _e87.y)), vec2(0f), vec2(1f)));
    c = (_e83 + (_e96.xyz * 0.2f));
    let _e101 = pc;
    if (_e101.alpha < 0f) {
        {
            let _e105 = c;
            out_color = vec4<f32>(_e105.x, _e105.y, _e105.z, 1f);
            return;
        }
    }
    let _e111 = c;
    luma = dot(_e111, vec3<f32>(0.2126f, 0.7152f, 0.0722f));
    let _e118 = c;
    let _e119 = luma;
    let _e121 = pc;
    let _e129 = pc;
    graded = (mix(_e118, vec3(_e119), vec3(clamp(_e121.tint_desat.w, 0f, 1f))) * _e129.tint_desat.xyz);
    let _e134 = graded;
    let _e135 = pc;
    out_color = vec4<f32>(_e134.x, _e134.y, _e134.z, clamp(_e135.alpha, 0f, 1f));
    return;
}

@fragment 
fn main(@location(0) v_uv: vec2<f32>) -> FragmentOutput {
    v_uv_1 = v_uv;
    main_1();
    let _e20 = out_color;
    return FragmentOutput(_e20);
}
