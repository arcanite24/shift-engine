diagnostic(off, derivative_uniformity);

struct Ui4Push {
    uv_scale_offset: vec4<f32>,
    uv_rot_flags: vec4<f32>,
    effect_rgba: vec4<f32>,
    effect_params: vec4<f32>,
}

struct FragmentOutput {
    @location(0) out_color: vec4<f32>,
}

var<private> v_uv0_1: vec2<f32>;
var<private> v_uv1_1: vec2<f32>;
var<private> v_color_1: vec4<f32>;
@group(2) @binding(0) 
var<uniform> pc: Ui4Push;
@group(0) @binding(0) 
var tex_albedo_tex: texture_2d<f32>;
@group(0) @binding(16) 
var tex_albedo_smp: sampler;
@group(0) @binding(1) 
var tex_mask_tex: texture_2d<f32>;
@group(0) @binding(17) 
var tex_mask_smp: sampler;
@group(0) @binding(2) 
var tex_detail_tex: texture_2d<f32>;
@group(0) @binding(18) 
var tex_detail_smp: sampler;
var<private> out_color: vec4<f32>;

fn apply_address(uv: vec2<f32>, flags: u32) -> vec2<f32> {
    var uv_1: vec2<f32>;
    var flags_1: u32;
    var res: vec2<f32>;

    uv_1 = uv;
    flags_1 = flags;
    let _e23 = uv_1;
    res = _e23;
    let _e25 = flags_1;
    if ((_e25 & 16u) != 0u) {
        {
            let _e31 = res;
            res.x = fract(_e31.x);
        }
    } else {
        {
            let _e35 = res;
            res.x = clamp(_e35.x, 0f, 1f);
        }
    }
    let _e40 = flags_1;
    if ((_e40 & 32u) != 0u) {
        {
            let _e46 = res;
            res.y = fract(_e46.y);
        }
    } else {
        {
            let _e50 = res;
            res.y = clamp(_e50.y, 0f, 1f);
        }
    }
    let _e55 = res;
    return _e55;
}

fn main_1() {
    var flags_2: u32;
    var color_op: u32;
    var c: vec4<f32>;
    var s0_: vec4<f32>;
    var s1_: vec4<f32>;
    var s2_: vec4<f32>;

    let _e19 = pc;
    flags_2 = u32((_e19.uv_rot_flags.w + 0.5f));
    let _e26 = pc;
    color_op = u32((_e26.uv_rot_flags.z + 0.5f));
    let _e33 = v_color_1;
    c = _e33;
    let _e35 = flags_2;
    if ((_e35 & 1u) != 0u) {
        {
            let _e40 = v_uv0_1;
            let _e41 = flags_2;
            let _e42 = apply_address(_e40, _e41);
            let _e43 = textureSample(tex_albedo_tex, tex_albedo_smp, _e42);
            s0_ = _e43;
            let _e45 = color_op;
            if (_e45 == 5u) {
                {
                    let _e48 = c;
                    let _e50 = s0_;
                    let _e59 = clamp(((_e48.xyz * _e50.xyz) * 2f), vec3(0f), vec3(1f));
                    let _e60 = c;
                    let _e62 = s0_;
                    c = vec4<f32>(_e59.x, _e59.y, _e59.z, (_e60.w * _e62.w));
                }
            } else {
                let _e69 = color_op;
                if (_e69 == 3u) {
                    {
                        let _e72 = c;
                        let _e74 = s0_;
                        let _e81 = clamp((_e72.xyz + _e74.xyz), vec3(0f), vec3(1f));
                        let _e82 = c;
                        let _e84 = s0_;
                        c = vec4<f32>(_e81.x, _e81.y, _e81.z, (_e82.w * _e84.w));
                    }
                } else {
                    {
                        let _e91 = c;
                        let _e92 = s0_;
                        c = (_e91 * _e92);
                    }
                }
            }
        }
    }
    let _e94 = flags_2;
    if ((_e94 & 2u) != 0u) {
        {
            let _e99 = v_uv1_1;
            let _e105 = textureSample(tex_mask_tex, tex_mask_smp, clamp(_e99, vec2(0f), vec2(1f)));
            s1_ = _e105;
            let _e107 = c;
            let _e108 = s1_;
            c = (_e107 * _e108);
        }
    }
    let _e110 = flags_2;
    if ((_e110 & 4u) != 0u) {
        {
            let _e115 = v_uv1_1;
            let _e121 = textureSample(tex_detail_tex, tex_detail_smp, clamp(_e115, vec2(0f), vec2(1f)));
            s2_ = _e121;
            let _e123 = c;
            let _e125 = c;
            let _e127 = s2_;
            let _e134 = clamp((_e125.xyz * _e127.xyz), vec3(0f), vec3(1f));
            c.x = _e134.x;
            c.y = _e134.y;
            c.z = _e134.z;
            let _e142 = c;
            let _e144 = s2_;
            c.w = (_e142.w * _e144.w);
        }
    }
    let _e147 = flags_2;
    let _e152 = c;
    if (((_e147 & 8u) != 0u) && (_e152.w < 0.02f)) {
        {
            discard;
        }
    }
    let _e157 = flags_2;
    if ((_e157 & 64u) != 0u) {
        {
            let _e162 = c;
            let _e164 = c;
            let _e166 = c;
            let _e168 = (_e164.xyz * _e166.w);
            c.x = _e168.x;
            c.y = _e168.y;
            c.z = _e168.z;
        }
    }
    let _e175 = c;
    out_color = _e175;
    return;
}

@fragment 
fn main(@location(0) v_uv0_: vec2<f32>, @location(1) v_uv1_: vec2<f32>, @location(2) v_color: vec4<f32>) -> FragmentOutput {
    v_uv0_1 = v_uv0_;
    v_uv1_1 = v_uv1_;
    v_color_1 = v_color;
    main_1();
    let _e36 = out_color;
    return FragmentOutput(_e36);
}
