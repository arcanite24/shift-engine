diagnostic(off, derivative_uniformity);

struct Optical {
    flags_near: vec4<f32>,
    mblur: vec4<f32>,
    dof: vec4<f32>,
    sun: vec4<f32>,
    sun_color: vec4<f32>,
    vig_top_col: vec4<f32>,
    vig_top_geom: vec4<f32>,
    vig_top_rot: vec4<f32>,
    vig_bot_col: vec4<f32>,
    vig_bot_geom: vec4<f32>,
    vig_bot_rot: vec4<f32>,
    texel_size: vec4<f32>,
    modern_p: vec4<f32>,
    sota_p: vec4<f32>,
    phase_b: vec4<f32>,
    display_p: vec4<f32>,
}

struct Post {
    mode: vec4<f32>,
    abc: vec4<f32>,
    def: vec4<f32>,
    desat: vec4<f32>,
    bloom_p: vec4<f32>,
    balance: vec4<f32>,
    exp_keys: vec4<f32>,
    exp_ev: vec4<f32>,
}

struct FragmentOutput {
    @location(0) out_color: vec4<f32>,
}

@id(0) override kPostCompositeOnly: bool = false;
@id(1) override kPostEnableSota: bool = true;
@id(2) override kPostHableOnly: bool = false;
@id(3) override kPostViewportDrs: bool = false;

@group(0) @binding(0) 
var src_tex: texture_2d<f32>;
@group(0) @binding(16) 
var src_smp: sampler;
@group(0) @binding(1) 
var aux_tex: texture_2d<f32>;
@group(0) @binding(17) 
var aux_smp: sampler;
@group(0) @binding(2) 
var lut3d_tex: texture_3d<f32>;
@group(0) @binding(18) 
var lut3d_smp: sampler;
@group(0) @binding(3) 
var lum_adapt_tex: texture_2d<f32>;
@group(0) @binding(19) 
var lum_adapt_smp: sampler;
@group(0) @binding(4) 
var depth_tex_tex: texture_2d<f32>;
@group(0) @binding(20) 
var depth_tex_smp: sampler;
@group(0) @binding(6) 
var ao_tex_tex: texture_2d<f32>;
@group(0) @binding(22) 
var ao_tex_smp: sampler;
@group(0) @binding(7) 
var sscs_tex_tex: texture_2d<f32>;
@group(0) @binding(23) 
var sscs_tex_smp: sampler;
@group(0) @binding(8) 
var motion_tex_tex: texture_2d<f32>;
@group(0) @binding(24) 
var motion_tex_smp: sampler;
@group(0) @binding(9) 
var mblur_neighbor_tex_tex: texture_2d<f32>;
@group(0) @binding(25) 
var mblur_neighbor_tex_smp: sampler;
@group(0) @binding(10) 
var ssr_tex_tex: texture_2d<f32>;
@group(0) @binding(26) 
var ssr_tex_smp: sampler;
@group(0) @binding(11) 
var vol_tex_tex: texture_2d<f32>;
@group(0) @binding(27) 
var vol_tex_smp: sampler;
@group(0) @binding(12) 
var virtual_mirror_tex_tex: texture_2d<f32>;
@group(0) @binding(28) 
var virtual_mirror_tex_smp: sampler;
@group(0) @binding(5) 
var<uniform> opt: Optical;
@group(2) @binding(0) 
var<uniform> p: Post;
var<private> v_uv_1: vec2<f32>;
var<private> out_color: vec4<f32>;
var<private> gl_FragCoord_1: vec4<f32>;

fn wgsl_isnan(v: f32) -> bool {
    var v_1: f32;

    v_1 = v;
    let _e2 = v_1;
    return ((bitcast<u32>(_e2) & 2147483647u) > 2139095040u);
}

fn wgsl_isinf(v_2: f32) -> bool {
    var v_3: f32;

    v_3 = v_2;
    let _e2 = v_3;
    return ((bitcast<u32>(_e2) & 2147483647u) == 2139095040u);
}

fn wgsl_isnan_1(v_4: vec3<f32>) -> vec3<bool> {
    var v_5: vec3<f32>;

    v_5 = v_4;
    let _e2 = v_5;
    let _e4 = wgsl_isnan(_e2.x);
    let _e5 = v_5;
    let _e7 = wgsl_isnan(_e5.y);
    let _e8 = v_5;
    let _e10 = wgsl_isnan(_e8.z);
    return vec3<bool>(_e4, _e7, _e10);
}

fn wgsl_isinf_1(v_6: vec3<f32>) -> vec3<bool> {
    var v_7: vec3<f32>;

    v_7 = v_6;
    let _e2 = v_7;
    let _e4 = wgsl_isinf(_e2.x);
    let _e5 = v_7;
    let _e7 = wgsl_isinf(_e5.y);
    let _e8 = v_7;
    let _e10 = wgsl_isinf(_e8.z);
    return vec3<bool>(_e4, _e7, _e10);
}

fn hable(x: vec3<f32>) -> vec3<f32> {
    var x_1: vec3<f32>;
    var A: f32;
    var B: f32;
    var C: f32;
    var D: f32;
    var E: f32;
    var F: f32;

    x_1 = x;
    let _e82 = p;
    A = _e82.abc.x;
    let _e86 = p;
    B = _e86.abc.y;
    let _e90 = p;
    C = _e90.abc.z;
    let _e94 = p;
    D = _e94.def.x;
    let _e98 = p;
    E = _e98.def.y;
    let _e102 = p;
    F = _e102.def.z;
    let _e106 = x_1;
    let _e107 = A;
    let _e108 = x_1;
    let _e110 = C;
    let _e111 = B;
    let _e116 = D;
    let _e117 = E;
    let _e121 = x_1;
    let _e122 = A;
    let _e123 = x_1;
    let _e125 = B;
    let _e129 = D;
    let _e130 = F;
    let _e135 = E;
    let _e136 = F;
    return ((((_e106 * ((_e107 * _e108) + vec3((_e110 * _e111)))) + vec3((_e116 * _e117))) / ((_e121 * ((_e122 * _e123) + vec3(_e125))) + vec3((_e129 * _e130)))) - vec3((_e135 / _e136)));
}

fn hable_scalar(x_2: f32) -> f32 {
    var x_3: f32;
    var A_1: f32;
    var B_1: f32;
    var C_1: f32;
    var D_1: f32;
    var E_1: f32;
    var F_1: f32;

    x_3 = x_2;
    let _e82 = p;
    A_1 = _e82.abc.x;
    let _e86 = p;
    B_1 = _e86.abc.y;
    let _e90 = p;
    C_1 = _e90.abc.z;
    let _e94 = p;
    D_1 = _e94.def.x;
    let _e98 = p;
    E_1 = _e98.def.y;
    let _e102 = p;
    F_1 = _e102.def.z;
    let _e106 = x_3;
    let _e107 = A_1;
    let _e108 = x_3;
    let _e110 = C_1;
    let _e111 = B_1;
    let _e115 = D_1;
    let _e116 = E_1;
    let _e119 = x_3;
    let _e120 = A_1;
    let _e121 = x_3;
    let _e123 = B_1;
    let _e126 = D_1;
    let _e127 = F_1;
    let _e131 = E_1;
    let _e132 = F_1;
    return ((((_e106 * ((_e107 * _e108) + (_e110 * _e111))) + (_e115 * _e116)) / ((_e119 * ((_e120 * _e121) + _e123)) + (_e126 * _e127))) - (_e131 / _e132));
}

fn tonemap_agx(color: vec3<f32>) -> vec3<f32> {
    var color_1: vec3<f32>;
    var kAgxInset: mat3x3<f32> = mat3x3<f32>(vec3<f32>(0.84247905f, 0.042328242f, 0.042375654f), vec3<f32>(0.0784336f, 0.87846863f, 0.0784336f), vec3<f32>(0.079223745f, 0.07916613f, 0.879143f));
    var kAgxOutset: mat3x3<f32> = mat3x3<f32>(vec3<f32>(1.196879f, -0.052896854f, -0.052971635f), vec3<f32>(-0.09802088f, 1.1519032f, -0.09804345f), vec3<f32>(-0.09902974f, -0.098961174f, 1.1510737f));
    var v_8: vec3<f32>;
    var kMinEv: f32 = -12.47393f;
    var kMaxEv: f32 = 4.026069f;
    var v2_: vec3<f32>;
    var v4_: vec3<f32>;
    var out_srgb: vec3<f32>;

    color_1 = color;
    let _e82 = color_1;
    color_1 = max(_e82, vec3(0f));
    let _e120 = kAgxInset;
    let _e121 = color_1;
    v_8 = (_e120 * _e121);
    let _e129 = v_8;
    let _e134 = kMinEv;
    let _e136 = kMaxEv;
    v_8 = clamp(log2(max(_e129, vec3(0.000001f))), vec3(_e134), vec3(_e136));
    let _e139 = v_8;
    let _e140 = kMinEv;
    let _e143 = kMaxEv;
    let _e144 = kMinEv;
    v_8 = ((_e139 - vec3(_e140)) / vec3((_e143 - _e144)));
    let _e148 = v_8;
    let _e149 = v_8;
    v2_ = (_e148 * _e149);
    let _e152 = v2_;
    let _e153 = v2_;
    v4_ = (_e152 * _e153);
    let _e157 = v4_;
    let _e159 = v2_;
    let _e162 = v4_;
    let _e164 = v_8;
    let _e168 = v4_;
    let _e172 = v2_;
    let _e174 = v_8;
    let _e178 = v2_;
    let _e182 = v_8;
    v_8 = ((((((((15.5f * _e157) * _e159) - ((40.14f * _e162) * _e164)) + (31.96f * _e168)) - ((6.868f * _e172) * _e174)) + (0.4298f * _e178)) + (0.1191f * _e182)) - vec3(0.00232f));
    let _e188 = kAgxOutset;
    let _e189 = v_8;
    out_srgb = clamp((_e188 * _e189), vec3(0f), vec3(1f));
    let _e197 = out_srgb;
    return pow(_e197, vec3(2.2f));
}

fn gt_filmic_channel(x_4: f32) -> f32 {
    var x_5: f32;
    var P: f32 = 1f;
    var a: f32 = 1f;
    var m: f32 = 0.22f;
    var l: f32 = 0.4f;
    var c: f32 = 1.33f;
    var b: f32 = 0f;
    var l0_: f32;
    var S0_: f32;
    var S1_: f32;
    var C2_: f32;
    var CP: f32;
    var w0_: f32;
    var w2_: f32;
    var w1_: f32;
    var T: f32;
    var S: f32;
    var L: f32;

    x_5 = x_4;
    let _e94 = P;
    let _e95 = m;
    let _e97 = l;
    let _e99 = a;
    l0_ = (((_e94 - _e95) * _e97) / _e99);
    let _e102 = m;
    let _e103 = l0_;
    S0_ = (_e102 + _e103);
    let _e106 = m;
    let _e107 = a;
    let _e108 = l0_;
    S1_ = (_e106 + (_e107 * _e108));
    let _e112 = a;
    let _e113 = P;
    let _e115 = P;
    let _e116 = S1_;
    C2_ = ((_e112 * _e113) / (_e115 - _e116));
    let _e120 = C2_;
    let _e122 = P;
    CP = (-(_e120) / _e122);
    let _e125 = x_5;
    x_5 = max(_e125, 0f);
    let _e130 = m;
    let _e131 = x_5;
    w0_ = (1f - smoothstep(0f, _e130, _e131));
    let _e135 = m;
    let _e136 = l0_;
    let _e138 = x_5;
    w2_ = step((_e135 + _e136), _e138);
    let _e142 = w0_;
    let _e144 = w2_;
    w1_ = ((1f - _e142) - _e144);
    let _e147 = m;
    let _e148 = x_5;
    let _e149 = m;
    let _e151 = c;
    let _e154 = b;
    T = ((_e147 * pow((_e148 / _e149), _e151)) + _e154);
    let _e157 = P;
    let _e158 = P;
    let _e159 = S1_;
    let _e161 = CP;
    let _e162 = x_5;
    let _e163 = S0_;
    S = (_e157 - ((_e158 - _e159) * exp((_e161 * (_e162 - _e163)))));
    let _e170 = m;
    let _e171 = a;
    let _e172 = x_5;
    let _e173 = m;
    L = (_e170 + (_e171 * (_e172 - _e173)));
    let _e178 = T;
    let _e179 = w0_;
    let _e181 = L;
    let _e182 = w1_;
    let _e185 = S;
    let _e186 = w2_;
    return clamp((((_e178 * _e179) + (_e181 * _e182)) + (_e185 * _e186)), 0f, 1f);
}

fn tonemap_gt_filmic(color_2: vec3<f32>) -> vec3<f32> {
    var color_3: vec3<f32>;

    color_3 = color_2;
    let _e82 = color_3;
    let _e84 = gt_filmic_channel(_e82.x);
    let _e85 = color_3;
    let _e87 = gt_filmic_channel(_e85.y);
    let _e88 = color_3;
    let _e90 = gt_filmic_channel(_e88.z);
    return vec3<f32>(_e84, _e87, _e90);
}

fn tonemap_pbr_neutral(color_4: vec3<f32>) -> vec3<f32> {
    var color_5: vec3<f32>;
    var startCompression: f32 = 0.76f;
    var desaturation: f32 = 0.15f;
    var x_6: f32;
    var local: f32;
    var offset: f32;
    var peak: f32;
    var d: f32;
    var newPeak: f32;
    var g: f32;

    color_5 = color_4;
    let _e82 = color_5;
    color_5 = max(_e82, vec3(0f));
    let _e92 = color_5;
    let _e94 = color_5;
    let _e96 = color_5;
    x_6 = min(_e92.x, min(_e94.y, _e96.z));
    let _e101 = x_6;
    if (_e101 < 0.08f) {
        let _e104 = x_6;
        let _e106 = x_6;
        let _e108 = x_6;
        local = (_e104 - ((6.25f * _e106) * _e108));
    } else {
        local = 0.04f;
    }
    let _e113 = local;
    offset = _e113;
    let _e115 = color_5;
    let _e116 = offset;
    color_5 = (_e115 - vec3(_e116));
    let _e119 = color_5;
    let _e121 = color_5;
    let _e123 = color_5;
    peak = max(_e119.x, max(_e121.y, _e123.z));
    let _e128 = peak;
    let _e129 = startCompression;
    if (_e128 < _e129) {
        let _e131 = color_5;
        return clamp(_e131, vec3(0f), vec3(1f));
    }
    let _e138 = startCompression;
    d = (1f - _e138);
    let _e142 = d;
    let _e143 = d;
    let _e145 = peak;
    let _e146 = d;
    let _e148 = startCompression;
    newPeak = (1f - ((_e142 * _e143) / ((_e145 + _e146) - _e148)));
    let _e153 = color_5;
    let _e154 = newPeak;
    let _e155 = peak;
    color_5 = (_e153 * (_e154 / max(_e155, 0.000001f)));
    let _e162 = desaturation;
    let _e163 = peak;
    let _e164 = newPeak;
    g = (1f - (1f / ((_e162 * (_e163 - _e164)) + 1f)));
    let _e172 = color_5;
    let _e173 = newPeak;
    let _e175 = g;
    return clamp(mix(_e172, vec3(_e173), vec3(_e175)), vec3(0f), vec3(1f));
}

fn gtao_multi_bounce(visibility: f32, albedo_approx: vec3<f32>) -> vec3<f32> {
    var visibility_1: f32;
    var albedo_approx_1: vec3<f32>;
    var a_1: vec3<f32>;
    var b_1: vec3<f32>;
    var c_1: vec3<f32>;
    var v_9: f32;

    visibility_1 = visibility;
    albedo_approx_1 = albedo_approx;
    let _e85 = albedo_approx_1;
    a_1 = ((2.0404f * _e85) - vec3(0.3324f));
    let _e93 = albedo_approx_1;
    b_1 = ((-4.7951f * _e93) + vec3(0.6417f));
    let _e100 = albedo_approx_1;
    c_1 = ((2.7552f * _e100) + vec3(0.6903f));
    let _e106 = visibility_1;
    v_9 = clamp(_e106, 0f, 1f);
    let _e111 = v_9;
    let _e113 = v_9;
    let _e114 = a_1;
    let _e116 = b_1;
    let _e118 = v_9;
    let _e120 = c_1;
    let _e122 = v_9;
    return max(vec3(_e111), (((((_e113 * _e114) + _e116) * _e118) + _e120) * _e122));
}

fn eval_auto_exposure() -> f32 {
    var flags: u32;
    var raw_l: f32;
    var L_1: f32;
    var keys: vec4<f32>;
    var ev_curve: f32;
    var t: f32;
    var t_1: f32;
    var t_2: f32;
    var ev_total: f32;

    let _e80 = p;
    flags = u32((_e80.bloom_p.z + 0.5f));
    let _e87 = flags;
    if ((_e87 & 4u) == 0u) {
        let _e92 = p;
        return _e92.def.w;
    }
    let _e97 = textureSample(lum_adapt_tex, lum_adapt_smp, vec2(0.5f));
    raw_l = _e97.x;
    let _e100 = raw_l;
    let _e101 = wgsl_isnan(_e100);
    let _e102 = raw_l;
    let _e103 = wgsl_isinf(_e102);
    if (_e101 || _e103) {
        raw_l = 0.25f;
    }
    let _e106 = raw_l;
    L_1 = max(_e106, 0f);
    let _e110 = p;
    keys = (_e110.exp_keys * 0.003921569f);
    let _e117 = p;
    ev_curve = _e117.exp_ev.x;
    let _e121 = L_1;
    let _e122 = keys;
    if (_e121 <= _e122.x) {
        {
            let _e125 = p;
            ev_curve = _e125.exp_ev.x;
        }
    } else {
        let _e128 = L_1;
        let _e129 = keys;
        if (_e128 <= _e129.y) {
            {
                let _e132 = L_1;
                let _e133 = keys;
                let _e136 = keys;
                let _e138 = keys;
                t = clamp(((_e132 - _e133.x) / max((_e136.y - _e138.x), 0.000001f)), 0f, 1f);
                let _e148 = p;
                let _e151 = p;
                let _e154 = t;
                ev_curve = mix(_e148.exp_ev.x, _e151.exp_ev.y, _e154);
            }
        } else {
            let _e156 = L_1;
            let _e157 = keys;
            if (_e156 <= _e157.z) {
                {
                    let _e160 = L_1;
                    let _e161 = keys;
                    let _e164 = keys;
                    let _e166 = keys;
                    t_1 = clamp(((_e160 - _e161.y) / max((_e164.z - _e166.y), 0.000001f)), 0f, 1f);
                    let _e176 = p;
                    let _e179 = p;
                    let _e182 = t_1;
                    ev_curve = mix(_e176.exp_ev.y, _e179.exp_ev.z, _e182);
                }
            } else {
                let _e184 = L_1;
                let _e185 = keys;
                if (_e184 <= _e185.w) {
                    {
                        let _e188 = L_1;
                        let _e189 = keys;
                        let _e192 = keys;
                        let _e194 = keys;
                        t_2 = clamp(((_e188 - _e189.z) / max((_e192.w - _e194.z), 0.000001f)), 0f, 1f);
                        let _e204 = p;
                        let _e207 = p;
                        let _e210 = t_2;
                        ev_curve = mix(_e204.exp_ev.z, _e207.exp_ev.w, _e210);
                    }
                } else {
                    {
                        let _e212 = p;
                        ev_curve = _e212.exp_ev.w;
                    }
                }
            }
        }
    }
    let _e215 = ev_curve;
    let _e216 = p;
    ev_total = clamp((_e215 + _e216.def.w), -2f, 6f);
    let _e225 = ev_total;
    return exp2(_e225);
}

fn scene_uv(uv: vec2<f32>) -> vec2<f32> {
    var uv_1: vec2<f32>;
    var local_1: f32;
    var sc: f32;
    var lo: vec2<f32>;
    var hi: vec2<f32>;

    uv_1 = uv;
    if !(kPostViewportDrs) {
        let _e83 = uv_1;
        return _e83;
    }
    let _e84 = opt;
    if (_e84.display_p.w > 0f) {
        let _e89 = opt;
        local_1 = _e89.display_p.w;
    } else {
        local_1 = 1f;
    }
    let _e94 = local_1;
    sc = _e94;
    let _e96 = opt;
    let _e100 = sc;
    lo = (_e96.texel_size.xy * (0.5f * _e100));
    let _e104 = sc;
    let _e106 = lo;
    let _e108 = lo;
    hi = max((vec2(_e104) - _e106), _e108);
    let _e111 = uv_1;
    let _e112 = sc;
    let _e114 = lo;
    let _e115 = hi;
    return clamp((_e111 * _e112), _e114, _e115);
}

fn raw_scene(uv_2: vec2<f32>) -> vec3<f32> {
    var uv_3: vec2<f32>;
    var c_2: vec3<f32>;

    uv_3 = uv_2;
    let _e82 = uv_3;
    let _e83 = scene_uv(_e82);
    let _e84 = textureSample(src_tex, src_smp, _e83);
    c_2 = _e84.xyz;
    let _e87 = c_2;
    let _e90 = c_2;
    let _e91 = wgsl_isnan_1(_e90);
    c_2 = select(_e87, vec3(0f), _e91);
    let _e93 = c_2;
    let _e96 = c_2;
    let _e97 = wgsl_isinf_1(_e96);
    c_2 = select(_e93, vec3(0f), _e97);
    let _e99 = c_2;
    return clamp(_e99, vec3(0f), vec3(64f));
}

fn is_sky_depth(z: f32, rev_z: bool) -> bool {
    var z_1: f32;
    var rev_z_1: bool;
    var local_2: bool;

    z_1 = z;
    rev_z_1 = rev_z;
    let _e84 = rev_z_1;
    if _e84 {
        let _e85 = z_1;
        local_2 = (_e85 <= 0.0001f);
    } else {
        let _e88 = z_1;
        local_2 = (_e88 >= 0.9999f);
    }
    let _e92 = local_2;
    return _e92;
}

fn linear_depth_m(uv_4: vec2<f32>, rev_z_2: bool) -> f32 {
    var uv_5: vec2<f32>;
    var rev_z_3: bool;
    var z_2: f32;
    var near_p: f32;
    var local_3: f32;
    var far_p: f32 = 16000f;

    uv_5 = uv_4;
    rev_z_3 = rev_z_2;
    let _e84 = uv_5;
    let _e85 = scene_uv(_e84);
    let _e86 = textureSample(depth_tex_tex, depth_tex_smp, _e85);
    z_2 = _e86.x;
    let _e89 = opt;
    near_p = max(_e89.flags_near.y, 0.05f);
    let _e95 = rev_z_3;
    if _e95 {
        {
            let _e96 = z_2;
            if (_e96 <= 0.00001f) {
                local_3 = 100000f;
            } else {
                let _e100 = near_p;
                let _e101 = z_2;
                local_3 = (_e100 / _e101);
            }
            let _e104 = local_3;
            return _e104;
        }
    }
    let _e107 = near_p;
    let _e108 = far_p;
    let _e110 = far_p;
    let _e111 = z_2;
    let _e112 = far_p;
    let _e113 = near_p;
    return ((_e107 * _e108) / max((_e110 - (_e111 * (_e112 - _e113))), 0.0001f));
}

fn ign_noise(px: vec2<f32>) -> f32 {
    var px_1: vec2<f32>;
    var k: vec2<f32> = vec2<f32>(0.06711056f, 0.00583715f);

    px_1 = px;
    let _e87 = px_1;
    let _e88 = k;
    return fract((52.982918f * fract(dot(_e87, _e88))));
}

fn soft_depth_compare(za: f32, zb: f32) -> f32 {
    var za_1: f32;
    var zb_1: f32;
    var soft_z: f32;

    za_1 = za;
    zb_1 = zb;
    let _e85 = za_1;
    let _e86 = zb_1;
    soft_z = max((0.06f * min(_e85, _e86)), 0.25f);
    let _e93 = za_1;
    let _e94 = zb_1;
    let _e96 = soft_z;
    return clamp((1f - ((_e93 - _e94) / _e96)), 0f, 1f);
}

fn cone_weight(d_1: f32, v_10: f32) -> f32 {
    var d_2: f32;
    var v_11: f32;

    d_2 = d_1;
    v_11 = v_10;
    let _e84 = v_11;
    if (_e84 <= 0.00001f) {
        return 0f;
    }
    let _e89 = d_2;
    let _e90 = v_11;
    return clamp((1f - (_e89 / _e90)), 0f, 1f);
}

fn cylinder_weight(d_3: f32, v_12: f32) -> f32 {
    var d_4: f32;
    var v_13: f32;

    d_4 = d_3;
    v_13 = v_12;
    let _e84 = v_13;
    if (_e84 <= 0.00001f) {
        return 0f;
    }
    let _e90 = v_13;
    let _e93 = v_13;
    let _e95 = d_4;
    return (1f - smoothstep((0.95f * _e90), (1.05f * _e93), _e95));
}

fn eval_rotated_vignette(uv_6: vec2<f32>, geom: vec4<f32>, rot: vec4<f32>, half_sign: f32) -> f32 {
    var uv_7: vec2<f32>;
    var geom_1: vec4<f32>;
    var rot_1: vec4<f32>;
    var half_sign_1: f32;
    var local_4: f32;
    var d_5: vec2<f32>;
    var r: vec2<f32>;
    var half_w: f32;
    var scale: vec2<f32>;
    var vp: vec2<f32>;
    var vig_power: f32;

    uv_7 = uv_6;
    geom_1 = geom;
    rot_1 = rot;
    half_sign_1 = half_sign;
    let _e88 = uv_7;
    let _e89 = geom_1;
    let _e92 = half_sign_1;
    if (_e92 < 0f) {
        local_4 = 1.22f;
    } else {
        local_4 = 1f;
    }
    let _e98 = local_4;
    d_5 = ((_e88 - _e89.xy) * _e98);
    let _e101 = rot_1;
    let _e103 = d_5;
    let _e106 = rot_1;
    let _e108 = d_5;
    let _e112 = rot_1;
    let _e115 = d_5;
    let _e118 = rot_1;
    let _e120 = d_5;
    r = vec2<f32>(((_e101.x * _e103.x) + (_e106.y * _e108.y)), ((-(_e112.y) * _e115.x) + (_e118.x * _e120.y)));
    let _e129 = r;
    let _e131 = half_sign_1;
    half_w = smoothstep(-0.04f, 0.04f, (_e129.y * _e131));
    let _e135 = geom_1;
    scale = max(_e135.zw, vec2(0f));
    let _e141 = r;
    let _e142 = scale;
    vp = (_e141 * _e142);
    let _e145 = rot_1;
    vig_power = max(_e145.z, 0.25f);
    let _e150 = vp;
    let _e151 = vp;
    let _e155 = vig_power;
    let _e160 = half_w;
    return (clamp(pow(max(dot(_e150, _e151), 0f), _e155), 0f, 1f) * _e160);
}

fn hash12_(q: vec2<f32>) -> f32 {
    var q_1: vec2<f32>;
    var p3_: vec3<f32>;

    q_1 = q;
    let _e82 = q_1;
    p3_ = fract((vec3<f32>(_e82.xyx) * 0.1031f));
    let _e89 = p3_;
    let _e90 = p3_;
    let _e91 = p3_;
    p3_ = (_e89 + vec3(dot(_e90, (_e91.yzx + vec3(33.33f)))));
    let _e99 = p3_;
    let _e101 = p3_;
    let _e104 = p3_;
    return fract(((_e99.x + _e101.y) * _e104.z));
}

fn procedural_lens_dirt(uv_8: vec2<f32>) -> f32 {
    var uv_9: vec2<f32>;
    var g1_: vec2<f32>;
    var f1_: vec2<f32>;
    var r1_: f32;
    var speck1_: f32;
    var g2_: vec2<f32>;
    var f2_: vec2<f32>;
    var r2_: f32;
    var smudge: f32;

    uv_9 = uv_8;
    let _e82 = uv_9;
    g1_ = floor((_e82 * vec2<f32>(18f, 11f)));
    let _e89 = uv_9;
    f1_ = (fract((_e89 * vec2<f32>(18f, 11f))) - vec2(0.5f));
    let _e99 = g1_;
    let _e100 = hash12_(_e99);
    r1_ = _e100;
    let _e105 = f1_;
    let _e106 = g1_;
    let _e110 = hash12_((_e106 + vec2(7.1f)));
    let _e111 = g1_;
    let _e115 = hash12_((_e111 + vec2(19.3f)));
    let _e127 = r1_;
    speck1_ = ((1f - smoothstep(0.05f, 0.32f, length((_e105 - ((vec2<f32>(_e110, _e115) - vec2(0.5f)) * 0.45f))))) * step(0.74f, _e127));
    let _e131 = uv_9;
    g2_ = floor((_e131 * vec2<f32>(9f, 6f)));
    let _e138 = uv_9;
    f2_ = (fract((_e138 * vec2<f32>(9f, 6f))) - vec2(0.5f));
    let _e148 = g2_;
    let _e152 = hash12_((_e148 + vec2(41f)));
    r2_ = _e152;
    let _e157 = f2_;
    let _e162 = r2_;
    smudge = (((1f - smoothstep(0.05f, 0.45f, length(_e157))) * step(0.78f, _e162)) * 0.65f);
    let _e168 = speck1_;
    let _e171 = smudge;
    return clamp(((_e168 * 0.7f) + _e171), 0f, 1f);
}

fn main_1() {
    var local_5: i32;
    var mode: i32;
    var local_6: f32;
    var lsc: f32;
    var luv: vec2<f32>;
    var t_3: vec2<f32>;
    var c0_: vec3<f32>;
    var c1_: vec3<f32>;
    var c2_: vec3<f32>;
    var c3_: vec3<f32>;
    var s0_: vec3<f32>;
    var s1_: vec3<f32>;
    var s2_: vec3<f32>;
    var s3_: vec3<f32>;
    var avg_sqrt: vec3<f32>;
    var c_3: vec3<f32>;
    var lum: f32;
    var w_inner: f32;
    var w_outer: f32;
    var w: f32 = 1f;
    var dv: f32;
    var u: f32;
    var sum_l: f32 = 0f;
    var sum_w: f32 = 0f;
    var y: i32 = 0i;
    var x_7: i32;
    var uv_10: vec2<f32>;
    var s: vec2<f32>;
    var l_frame: f32;
    var l_prev: f32;
    var alpha: f32;
    var l_adapt: f32;
    var exp_scale: f32;
    var t_4: vec2<f32>;
    var c_4: vec3<f32>;
    var lum_1: f32;
    var cutoff: f32;
    var lo_g: f32;
    var hi_g: f32;
    var mapped: f32;
    var bright: vec3<f32>;
    var w_1: array<f32, 3> = array<f32, 3>(0.227027f, 0.3162162f, 0.0702703f);
    var o: array<f32, 3> = array<f32, 3>(0f, 1.3846154f, 3.2307692f);
    var c_5: vec3<f32>;
    var i: i32 = 1i;
    var cur: vec3<f32>;
    var prev: vec3<f32>;
    var flags_1: u32;
    var oflags: u32;
    var rev_z_4: bool;
    var exp_scale_1: f32;
    var scene_rgba: vec4<f32>;
    var scene_raw: vec3<f32>;
    var scene_gloss: f32;
    var need_depth_pix: bool;
    var local_7: f32;
    var pix_dist: f32;
    var local_8: vec2<i32>;
    var depth_sz: vec2<i32>;
    var ssr_sz: vec2<i32>;
    var ssr: vec4<f32>;
    var lr_size: vec2<f32>;
    var lr_inv: vec2<f32>;
    var lr_coord: vec2<f32>;
    var lr_base: vec2<f32>;
    var f: vec2<f32>;
    var kTapOff: array<vec2<f32>, 4> = array<vec2<f32>, 4>(vec2<f32>(0.5f, 0.5f), vec2<f32>(1.5f, 0.5f), vec2<f32>(0.5f, 1.5f), vec2<f32>(1.5f, 1.5f));
    var sp_w: array<f32, 4>;
    var z_tol: f32;
    var acc: vec4<f32> = vec4(0f);
    var w_sum: f32 = 0f;
    var best_s: vec4<f32> = vec4(0f);
    var best_dz: f32 = 1000000000f;
    var i_1: i32 = 0i;
    var suv: vec2<f32>;
    var sd: f32;
    var dz: f32;
    var sv: vec4<f32>;
    var w_2: f32;
    var local_9: vec4<f32>;
    var w_ssr: f32;
    var diff_floor: vec3<f32>;
    var res_scale: f32;
    var aspect: f32;
    var focal_d: f32;
    var focal_rng: f32;
    var local_10: f32;
    var coc: f32;
    var rad: vec2<f32>;
    var acc_1: vec3<f32>;
    var poisson: array<vec2<f32>, 8> = array<vec2<f32>, 8>(vec2<f32>(-0.707f, -0.707f), vec2<f32>(0.707f, -0.707f), vec2<f32>(-0.707f, 0.707f), vec2<f32>(0.707f, 0.707f), vec2<f32>(1f, 0f), vec2<f32>(-1f, 0f), vec2<f32>(0f, 1f), vec2<f32>(0f, -1f));
    var rad_1: vec2<f32>;
    var acc_2: vec3<f32>;
    var wsum: f32 = 1f;
    var i_2: i32 = 0i;
    var suv_1: vec2<f32>;
    var sd_1: f32;
    var local_11: f32;
    var w_3: f32;
    var local_12: i32;
    var mcguire_taps: i32;
    var vn: vec2<f32>;
    var shutter: f32;
    var inv_texel: vec2<f32>;
    var max_px: f32;
    var vn_px: f32;
    var mv_c: vec4<f32>;
    var vc: vec2<f32>;
    var vc_px: f32;
    var jitter: f32;
    var wsum_1: f32;
    var acc_3: vec3<f32>;
    var n_taps: i32;
    var i_3: i32 = 0i;
    var t_5: f32;
    var suv_2: vec2<f32>;
    var mv_s: vec4<f32>;
    var ds: f32;
    var vs: vec2<f32>;
    var vs_px: f32;
    var sample_d_px: f32;
    var f_1: f32;
    var b_2: f32;
    var ay: f32;
    var s_col: vec3<f32>;
    var protect_m: f32;
    var local_13: f32;
    var car_mask: f32;
    var far_fade: f32;
    var rad_v: vec2<f32>;
    var rad_w: f32;
    var span: vec2<f32>;
    var span_len: f32;
    var j: f32;
    var acc_4: vec3<f32> = vec3(0f);
    var k_1: i32 = 0i;
    var t_6: f32;
    var acc_5: vec3<f32> = vec3(0f);
    var k_2: i32 = 0i;
    var t_7: f32;
    var to_edge: vec2<f32>;
    var r_1: f32;
    var protect_m_1: f32;
    var local_14: f32;
    var car_mask_1: f32;
    var blur_w: f32;
    var step_uv: vec2<f32>;
    var acc_6: vec3<f32>;
    var wsum_2: f32 = 0.28f;
    var k_3: i32 = 1i;
    var fk: f32;
    var wt: f32;
    var c_lin: vec3<f32>;
    var ao_sz: vec2<i32>;
    var gtao: vec4<f32>;
    var lr_size_1: vec2<f32>;
    var lr_inv_1: vec2<f32>;
    var lr_coord_1: vec2<f32>;
    var lr_base_1: vec2<f32>;
    var f_2: vec2<f32>;
    var kTapOff_1: array<vec2<f32>, 4> = array<vec2<f32>, 4>(vec2<f32>(0.5f, 0.5f), vec2<f32>(1.5f, 0.5f), vec2<f32>(0.5f, 1.5f), vec2<f32>(1.5f, 1.5f));
    var sp_w_1: array<f32, 4>;
    var z_tol_1: f32;
    var acc_7: vec4<f32> = vec4(0f);
    var w_sum_1: f32 = 0f;
    var best_a: vec4<f32> = vec4<f32>(1f, 0.5f, 0.5f, 1f);
    var best_dz_1: f32 = 1000000000f;
    var i_4: i32 = 0i;
    var suv_3: vec2<f32>;
    var sd_2: f32;
    var dz_1: f32;
    var sv_1: vec4<f32>;
    var w_4: f32;
    var local_15: vec4<f32>;
    var ao_vis: f32;
    var albedo_est: vec3<f32>;
    var ao_mb: vec3<f32>;
    var bn_raw: vec3<f32>;
    var bn_len: f32;
    var local_16: vec3<f32>;
    var bent_n: vec3<f32>;
    var bn_open: f32;
    var bn_mod: f32;
    var lum_lin: f32;
    var direct_fade: f32;
    var spec_keep: f32;
    var emissive_keep: f32;
    var ao_amt: f32;
    var sstep: vec2<f32>;
    var sscs_c: f32;
    var sscs_acc: f32;
    var sscs_w: f32 = 2f;
    var z_tol_s: f32;
    var soffs: array<vec2<f32>, 4> = array<vec2<f32>, 4>(vec2<f32>(-1f, 0f), vec2<f32>(1f, 0f), vec2<f32>(0f, -1f), vec2<f32>(0f, 1f));
    var i_5: i32 = 0i;
    var suv_4: vec2<f32>;
    var sd_3: f32;
    var w_5: f32;
    var sscs: f32;
    var lum_lin_1: f32;
    var shadow_floor: f32;
    var sscs_eff: f32;
    var emissive_keep_1: f32;
    var vstep: vec2<f32>;
    var boffs: array<vec2<f32>, 4> = array<vec2<f32>, 4>(vec2<f32>(-0.5f, -0.5f), vec2<f32>(0.5f, -0.5f), vec2<f32>(-0.5f, 0.5f), vec2<f32>(0.5f, 0.5f));
    var vol_acc: vec4<f32> = vec4(0f);
    var w_sum_2: f32 = 0f;
    var best_v: vec4<f32> = vec4<f32>(0f, 0f, 0f, 1f);
    var best_dz_2: f32 = 1000000000f;
    var z_tol_2: f32;
    var i_6: i32 = 0i;
    var suv_5: vec2<f32>;
    var sd_4: f32;
    var dz_2: f32;
    var sv_2: vec4<f32>;
    var w_6: f32;
    var local_17: vec4<f32>;
    var vol_s: vec4<f32>;
    var sun_uv: vec2<f32>;
    var sun_dist: f32;
    var radial_falloff: f32;
    var ray_weight: f32;
    var local_18: i32;
    var ray_taps: i32;
    var to_sun: vec2<f32>;
    var ray_len: f32;
    var delta: vec2<f32>;
    var sub: f32;
    var sample_uv: vec2<f32>;
    var use_bloom_aux: bool;
    var illum: vec3<f32> = vec3(0f);
    var decay: f32 = 1f;
    var w_norm: f32 = 0f;
    var i_7: i32 = 0i;
    var sz: f32;
    var local_19: f32;
    var sky_w: f32;
    var local_20: vec3<f32>;
    var sky_s: vec3<f32>;
    var s_lum: f32;
    var sun_uv_1: vec2<f32>;
    var asp: vec2<f32>;
    var d_sun: vec2<f32>;
    var r_sun: f32;
    var axis: vec2<f32>;
    var g_dist0_: f32;
    var g_dist1_: f32;
    var g_dist2_: f32;
    var unocc: f32 = 0f;
    var o_1: vec2<f32>;
    var local_21: f32;
    var local_22: f32;
    var local_23: f32;
    var local_24: f32;
    var local_25: f32;
    var flare_vis: f32;
    var halo: f32;
    var streak: f32;
    var flare: vec3<f32>;
    var fg_atten: f32;
    var g_rad: array<f32, 3> = array<f32, 3>(0.032f, 0.048f, 0.026f);
    var g_d: array<f32, 3>;
    var g_col: array<vec3<f32>, 3> = array<vec3<f32>, 3>(vec3<f32>(1f, 0.78f, 0.52f), vec3<f32>(0.62f, 0.88f, 1f), vec3<f32>(1f, 0.66f, 0.82f));
    var i_8: i32 = 0i;
    var gd: f32;
    var w_r: f32;
    var ring_r: f32;
    var ring_g: f32;
    var ring_b: f32;
    var dirt: f32;
    var bloom_rgb: vec3<f32>;
    var local_26: i32;
    var tm_mode: i32;
    var t_8: vec3<f32>;
    var inv_denom: f32;
    var n: f32;
    var local_27: f32;
    var m_1: f32;
    var c_clamped: vec3<f32>;
    var t_perc: vec3<f32>;
    var uvw: vec3<f32>;
    var lut_perc: vec3<f32>;
    var uvw_1: vec3<f32>;
    var lut_lin: vec3<f32>;
    var vig_scale: f32;
    var s_1: vec3<f32>;
    var m_top: f32;
    var a_top: f32;
    var target_top: vec3<f32>;
    var m_bot: f32;
    var a_bot: f32;
    var target_bot: vec3<f32>;
    var local_28: f32;
    var contrast: f32;
    var bright_off: f32;
    var l_1: f32;
    var sep: vec3<f32>;
    var vm_alpha: f32;
    var half_h: f32 = 0.056f;
    var half_w_1: f32;
    var m_center: vec2<f32> = vec2<f32>(0.5f, 0.082f);
    var p_m: vec2<f32>;
    var b_in: vec2<f32>;
    var r_in: f32 = 0.0085f;
    var bezel_w: f32 = 0.0055f;
    var q_in: vec2<f32>;
    var sd_in: f32;
    var sd_out: f32;
    var aa: f32;
    var shadow_a: f32;
    var bezel_cov: f32;
    var top_sheen: f32;
    var rim_hi: f32;
    var bezel_col: vec3<f32>;
    var glass_cov: f32;
    var mirror_col: vec3<f32>;
    var local_u: f32;
    var local_v: f32;
    var muv: vec2<f32>;
    var m_raw: vec3<f32>;
    var m_lin: vec3<f32>;
    var m_tm: vec3<f32>;
    var denom: vec3<f32>;
    var n_1: f32;
    var local_29: f32;
    var m_2: f32;
    var m_clamped: vec3<f32>;
    var m_perc: vec3<f32>;
    var uvw_2: vec3<f32>;
    var lut_perc_1: vec3<f32>;
    var uvw_3: vec3<f32>;
    var lut_lin_1: vec3<f32>;
    var ml: f32;
    var edge_vig: f32;
    var disp: vec3<f32>;
    var g_1: f32;
    var r0_: f32;
    var r1_1: f32;
    var tpdf: f32;

    if kPostCompositeOnly {
        local_5 = 2i;
    } else {
        let _e81 = p;
        local_5 = i32((_e81.mode.x + 0.5f));
    }
    let _e88 = local_5;
    mode = _e88;
    let _e91 = mode;
    if (!(kPostCompositeOnly) && (_e91 == 3i)) {
        {
            let _e95 = opt;
            if (_e95.display_p.w > 0f) {
                let _e100 = opt;
                local_6 = _e100.display_p.w;
            } else {
                local_6 = 1f;
            }
            let _e105 = local_6;
            lsc = _e105;
            let _e107 = v_uv_1;
            let _e108 = lsc;
            luv = (_e107 * _e108);
            let _e111 = p;
            let _e114 = lsc;
            t_3 = (_e111.mode.yz * _e114);
            let _e117 = luv;
            let _e118 = t_3;
            let _e121 = t_3;
            let _e126 = textureSample(src_tex, src_smp, (_e117 + vec2<f32>(-(_e118.x), -(_e121.y))));
            c0_ = _e126.xyz;
            let _e129 = luv;
            let _e130 = t_3;
            let _e132 = t_3;
            let _e137 = textureSample(src_tex, src_smp, (_e129 + vec2<f32>(_e130.x, -(_e132.y))));
            c1_ = _e137.xyz;
            let _e140 = luv;
            let _e141 = t_3;
            let _e144 = t_3;
            let _e148 = textureSample(src_tex, src_smp, (_e140 + vec2<f32>(-(_e141.x), _e144.y)));
            c2_ = _e148.xyz;
            let _e151 = luv;
            let _e152 = t_3;
            let _e154 = t_3;
            let _e158 = textureSample(src_tex, src_smp, (_e151 + vec2<f32>(_e152.x, _e154.y)));
            c3_ = _e158.xyz;
            let _e161 = c0_;
            let _e164 = c0_;
            let _e166 = wgsl_isnan(_e164.x);
            let _e167 = c0_;
            let _e169 = wgsl_isinf(_e167.x);
            let _e171 = c0_;
            let _e173 = wgsl_isnan(_e171.y);
            let _e174 = c0_;
            let _e176 = wgsl_isinf(_e174.y);
            let _e178 = c0_;
            let _e180 = wgsl_isnan(_e178.z);
            let _e181 = c0_;
            let _e183 = wgsl_isinf(_e181.z);
            c0_ = select(_e161, vec3(0f), vec3<bool>((_e166 || _e169), (_e173 || _e176), (_e180 || _e183)));
            let _e187 = c1_;
            let _e190 = c1_;
            let _e192 = wgsl_isnan(_e190.x);
            let _e193 = c1_;
            let _e195 = wgsl_isinf(_e193.x);
            let _e197 = c1_;
            let _e199 = wgsl_isnan(_e197.y);
            let _e200 = c1_;
            let _e202 = wgsl_isinf(_e200.y);
            let _e204 = c1_;
            let _e206 = wgsl_isnan(_e204.z);
            let _e207 = c1_;
            let _e209 = wgsl_isinf(_e207.z);
            c1_ = select(_e187, vec3(0f), vec3<bool>((_e192 || _e195), (_e199 || _e202), (_e206 || _e209)));
            let _e213 = c2_;
            let _e216 = c2_;
            let _e218 = wgsl_isnan(_e216.x);
            let _e219 = c2_;
            let _e221 = wgsl_isinf(_e219.x);
            let _e223 = c2_;
            let _e225 = wgsl_isnan(_e223.y);
            let _e226 = c2_;
            let _e228 = wgsl_isinf(_e226.y);
            let _e230 = c2_;
            let _e232 = wgsl_isnan(_e230.z);
            let _e233 = c2_;
            let _e235 = wgsl_isinf(_e233.z);
            c2_ = select(_e213, vec3(0f), vec3<bool>((_e218 || _e221), (_e225 || _e228), (_e232 || _e235)));
            let _e239 = c3_;
            let _e242 = c3_;
            let _e244 = wgsl_isnan(_e242.x);
            let _e245 = c3_;
            let _e247 = wgsl_isinf(_e245.x);
            let _e249 = c3_;
            let _e251 = wgsl_isnan(_e249.y);
            let _e252 = c3_;
            let _e254 = wgsl_isinf(_e252.y);
            let _e256 = c3_;
            let _e258 = wgsl_isnan(_e256.z);
            let _e259 = c3_;
            let _e261 = wgsl_isinf(_e259.z);
            c3_ = select(_e239, vec3(0f), vec3<bool>((_e244 || _e247), (_e251 || _e254), (_e258 || _e261)));
            let _e265 = c0_;
            s0_ = sqrt(min(max(vec3<f32>(_e265), vec3(0f)), vec3(16f)));
            let _e275 = c1_;
            s1_ = sqrt(min(max(vec3<f32>(_e275), vec3(0f)), vec3(16f)));
            let _e285 = c2_;
            s2_ = sqrt(min(max(vec3<f32>(_e285), vec3(0f)), vec3(16f)));
            let _e295 = c3_;
            s3_ = sqrt(min(max(vec3<f32>(_e295), vec3(0f)), vec3(16f)));
            let _e306 = s0_;
            let _e307 = s1_;
            let _e309 = s2_;
            let _e311 = s3_;
            avg_sqrt = (0.25f * (((_e306 + _e307) + _e309) + _e311));
            let _e315 = avg_sqrt;
            let _e316 = avg_sqrt;
            c_3 = (_e315 * _e316);
            let _e319 = c_3;
            lum = dot(_e319, vec3<f32>(0.2125f, 0.7154f, 0.0721f));
            let _e326 = opt;
            w_inner = _e326.display_p.y;
            let _e330 = opt;
            w_outer = _e330.display_p.z;
            let _e336 = w_outer;
            let _e337 = w_inner;
            if (_e336 > (_e337 + 0.0001f)) {
                {
                    let _e342 = v_uv_1;
                    dv = (0.5f - abs((_e342.y - 0.5f)));
                    let _e349 = dv;
                    let _e350 = w_inner;
                    let _e352 = w_outer;
                    let _e353 = w_inner;
                    u = clamp(((_e349 - _e350) / (_e352 - _e353)), 0f, 1f);
                    let _e360 = u;
                    let _e361 = u;
                    let _e365 = u;
                    w = ((_e360 * _e361) * (3f - (2f * _e365)));
                }
            }
            let _e369 = lum;
            let _e370 = w;
            let _e372 = w;
            out_color = vec4<f32>((_e369 * _e370), _e372, 0f, 1f);
            return;
        }
    }
    let _e377 = mode;
    if (!(kPostCompositeOnly) && (_e377 == 4i)) {
        {
            loop {
                let _e387 = y;
                if !((_e387 < 8i)) {
                    break;
                }
                {
                    x_7 = 0i;
                    loop {
                        let _e396 = x_7;
                        if !((_e396 < 8i)) {
                            break;
                        }
                        {
                            let _e403 = x_7;
                            let _e405 = y;
                            uv_10 = ((vec2<f32>(f32(_e403), f32(_e405)) + vec2(0.5f)) / vec2(8f));
                            let _e415 = uv_10;
                            let _e416 = textureSample(src_tex, src_smp, _e415);
                            s = _e416.xy;
                            let _e419 = sum_l;
                            let _e420 = s;
                            sum_l = (_e419 + _e420.x);
                            let _e423 = sum_w;
                            let _e424 = s;
                            sum_w = (_e423 + _e424.y);
                        }
                        continuing {
                            let _e400 = x_7;
                            x_7 = (_e400 + 1i);
                        }
                    }
                }
                continuing {
                    let _e391 = y;
                    y = (_e391 + 1i);
                }
            }
            let _e427 = sum_l;
            let _e428 = sum_w;
            l_frame = (_e427 / max(_e428, 0.0001f));
            let _e433 = l_frame;
            let _e434 = wgsl_isnan(_e433);
            let _e435 = l_frame;
            let _e436 = wgsl_isinf(_e435);
            if (_e434 || _e436) {
                l_frame = 0.25f;
            }
            let _e439 = l_frame;
            l_frame = clamp(_e439, 0.0001f, 16f);
            let _e445 = textureSample(aux_tex, aux_smp, vec2(0.5f));
            l_prev = _e445.x;
            let _e448 = l_prev;
            let _e449 = wgsl_isnan(_e448);
            let _e450 = l_prev;
            let _e451 = wgsl_isinf(_e450);
            let _e453 = l_prev;
            if ((_e449 || _e451) || (_e453 <= 0f)) {
                let _e457 = l_frame;
                l_prev = _e457;
            }
            let _e458 = l_prev;
            l_prev = clamp(_e458, 0.0001f, 16f);
            let _e462 = p;
            alpha = clamp(_e462.mode.w, 0f, 1f);
            let _e469 = l_prev;
            let _e470 = l_frame;
            let _e471 = alpha;
            l_adapt = clamp(mix(_e469, _e470, _e471), 0.0001f, 16f);
            let _e477 = l_adapt;
            let _e478 = l_frame;
            out_color = vec4<f32>(_e477, _e478, 0f, 1f);
            return;
        }
    }
    let _e483 = mode;
    if (!(kPostCompositeOnly) && (_e483 == 0i)) {
        {
            let _e487 = eval_auto_exposure();
            exp_scale = _e487;
            let _e489 = p;
            t_4 = _e489.mode.yz;
            let _e494 = v_uv_1;
            let _e495 = t_4;
            let _e498 = t_4;
            let _e503 = raw_scene((_e494 + vec2<f32>(-(_e495.x), -(_e498.y))));
            let _e504 = v_uv_1;
            let _e505 = t_4;
            let _e507 = t_4;
            let _e512 = raw_scene((_e504 + vec2<f32>(_e505.x, -(_e507.y))));
            let _e514 = v_uv_1;
            let _e515 = t_4;
            let _e518 = t_4;
            let _e522 = raw_scene((_e514 + vec2<f32>(-(_e515.x), _e518.y)));
            let _e524 = v_uv_1;
            let _e525 = t_4;
            let _e527 = t_4;
            let _e531 = raw_scene((_e524 + vec2<f32>(_e525.x, _e527.y)));
            let _e534 = exp_scale;
            c_4 = ((0.25f * (((_e503 + _e512) + _e522) + _e531)) * _e534);
            let _e537 = c_4;
            lum_1 = dot(_e537, vec3<f32>(0.2125f, 0.7154f, 0.0721f));
            let _e544 = p;
            cutoff = max(_e544.bloom_p.x, 0.01f);
            let _e550 = p;
            lo_g = max(_e550.bloom_p.w, 0f);
            let _e556 = p;
            hi_g = max(_e556.balance.w, 0.01f);
            let _e562 = lo_g;
            let _e563 = lum_1;
            let _e565 = hi_g;
            let _e566 = lum_1;
            let _e567 = cutoff;
            let _e570 = lo_g;
            let _e571 = cutoff;
            mapped = max((_e562 * _e563), ((_e565 * (_e566 - _e567)) + (_e570 * _e571)));
            let _e576 = c_4;
            let _e577 = mapped;
            let _e578 = lum_1;
            let _e583 = cutoff;
            bright = max(((_e576 * (_e577 / max(_e578, 0.0001f))) - vec3(_e583)), vec3(0f));
            let _e590 = bright;
            out_color = vec4<f32>(_e590.x, _e590.y, _e590.z, 1f);
            return;
        }
    }
    let _e597 = mode;
    if (!(kPostCompositeOnly) && (_e597 == 1i)) {
        {
            let _e611 = v_uv_1;
            let _e612 = textureSample(src_tex, src_smp, _e611);
            let _e616 = w_1[0];
            c_5 = (_e612.xyz * _e616);
            loop {
                let _e621 = i;
                if !((_e621 < 3i)) {
                    break;
                }
                {
                    let _e628 = c_5;
                    let _e629 = v_uv_1;
                    let _e630 = p;
                    let _e633 = i;
                    let _e635 = o[_e633];
                    let _e638 = textureSample(src_tex, src_smp, (_e629 + (_e630.mode.yz * _e635)));
                    let _e640 = i;
                    let _e642 = w_1[_e640];
                    c_5 = (_e628 + (_e638.xyz * _e642));
                    let _e645 = c_5;
                    let _e646 = v_uv_1;
                    let _e647 = p;
                    let _e650 = i;
                    let _e652 = o[_e650];
                    let _e655 = textureSample(src_tex, src_smp, (_e646 - (_e647.mode.yz * _e652)));
                    let _e657 = i;
                    let _e659 = w_1[_e657];
                    c_5 = (_e645 + (_e655.xyz * _e659));
                }
                continuing {
                    let _e625 = i;
                    i = (_e625 + 1i);
                }
            }
            let _e662 = c_5;
            out_color = vec4<f32>(_e662.x, _e662.y, _e662.z, 1f);
            return;
        }
    }
    let _e669 = mode;
    if (!(kPostCompositeOnly) && (_e669 == 5i)) {
        {
            let _e673 = v_uv_1;
            let _e674 = textureSample(src_tex, src_smp, _e673);
            let _e676 = p;
            cur = (_e674.xyz * _e676.mode.y);
            let _e681 = v_uv_1;
            let _e682 = textureSample(aux_tex, aux_smp, _e681);
            let _e684 = p;
            prev = (_e682.xyz * _e684.mode.z);
            let _e689 = cur;
            let _e690 = prev;
            let _e691 = (_e689 + _e690);
            out_color = vec4<f32>(_e691.x, _e691.y, _e691.z, 1f);
            return;
        }
    }
    let _e697 = p;
    flags_1 = u32((_e697.bloom_p.z + 0.5f));
    let _e704 = opt;
    oflags = u32((_e704.flags_near.x + 0.5f));
    let _e711 = oflags;
    rev_z_4 = ((_e711 & 16u) != 0u);
    let _e717 = eval_auto_exposure();
    exp_scale_1 = _e717;
    let _e719 = v_uv_1;
    let _e720 = scene_uv(_e719);
    let _e721 = textureSample(src_tex, src_smp, _e720);
    scene_rgba = _e721;
    let _e723 = scene_rgba;
    scene_raw = min(max(_e723.xyz, vec3(0f)), vec3(64f));
    let _e732 = scene_rgba;
    scene_gloss = clamp(_e732.w, 0f, 1f);
    let _e738 = oflags;
    let _e743 = opt;
    let _e749 = oflags;
    let _e754 = opt;
    let _e761 = oflags;
    let _e766 = opt;
    let _e772 = opt;
    let _e779 = opt;
    let _e784 = opt;
    let _e790 = opt;
    let _e796 = opt;
    need_depth_pix = ((((((_e738 & 1u) != 0u) && (_e743.mblur.z > 0.005f)) || (((_e749 & 2u) != 0u) && (_e754.dof.z > 0.005f))) || ((((_e761 & 8u) != 0u) && (_e766.sun.z > 0.01f)) && (_e772.sun_color.w > 0.005f))) || (kPostEnableSota && ((((_e779.phase_b.x > 0.001f) || (_e784.phase_b.y > 0.5f)) || (_e790.modern_p.x > 0.001f)) || (_e796.sota_p.y > 0.001f))));
    let _e805 = need_depth_pix;
    if _e805 {
        let _e806 = v_uv_1;
        let _e807 = rev_z_4;
        let _e808 = linear_depth_m(_e806, _e807);
        local_7 = _e808;
    } else {
        local_7 = 100f;
    }
    let _e811 = local_7;
    pix_dist = _e811;
    if kPostEnableSota {
        let _e814 = textureDimensions(depth_tex_tex, 0i);
        local_8 = vec2<i32>(_e814);
    } else {
        local_8 = vec2(1i);
    }
    let _e819 = local_8;
    depth_sz = _e819;
    let _e821 = opt;
    if (kPostEnableSota && (_e821.phase_b.x > 0.001f)) {
        {
            let _e828 = textureDimensions(ssr_tex_tex, 0i);
            ssr_sz = vec2<i32>(_e828);
            let _e832 = ssr_sz;
            let _e836 = ssr_sz;
            let _e838 = depth_sz;
            if ((_e832.x > 1i) && (_e836.x < _e838.x)) {
                {
                    let _e842 = ssr_sz;
                    lr_size = vec2<f32>(_e842);
                    let _e846 = lr_size;
                    lr_inv = (vec2(1f) / max(_e846, vec2(1f)));
                    let _e853 = v_uv_1;
                    let _e854 = lr_size;
                    lr_coord = ((_e853 * _e854) - vec2(0.5f));
                    let _e860 = lr_coord;
                    lr_base = floor(_e860);
                    let _e863 = lr_coord;
                    let _e864 = lr_base;
                    f = clamp((_e863 - _e864), vec2(0f), vec2(1f));
                    let _e887 = f;
                    let _e891 = f;
                    let _e895 = f;
                    let _e898 = f;
                    let _e903 = f;
                    let _e906 = f;
                    let _e909 = f;
                    let _e911 = f;
                    sp_w = array<f32, 4>(((1f - _e887.x) * (1f - _e891.y)), (_e895.x * (1f - _e898.y)), ((1f - _e903.x) * _e906.y), (_e909.x * _e911.y));
                    let _e916 = pix_dist;
                    z_tol = max((_e916 * 0.06f), 0.35f);
                    loop {
                        let _e934 = i_1;
                        if !((_e934 < 4i)) {
                            break;
                        }
                        {
                            let _e941 = lr_base;
                            let _e942 = i_1;
                            let _e944 = kTapOff[_e942];
                            let _e946 = lr_inv;
                            suv = clamp(((_e941 + _e944) * _e946), vec2(0.001f), vec2(0.999f));
                            let _e954 = suv;
                            let _e955 = rev_z_4;
                            let _e956 = linear_depth_m(_e954, _e955);
                            sd = _e956;
                            let _e958 = sd;
                            let _e959 = pix_dist;
                            dz = abs((_e958 - _e959));
                            let _e963 = suv;
                            let _e964 = textureSample(ssr_tex_tex, ssr_tex_smp, _e963);
                            sv = _e964;
                            let _e966 = dz;
                            let _e967 = best_dz;
                            if (_e966 < _e967) {
                                {
                                    let _e969 = dz;
                                    best_dz = _e969;
                                    let _e970 = sv;
                                    best_s = _e970;
                                }
                            }
                            let _e971 = i_1;
                            let _e973 = sp_w[_e971];
                            let _e974 = dz;
                            let _e976 = z_tol;
                            w_2 = (_e973 * exp((-(_e974) / _e976)));
                            let _e981 = acc;
                            let _e982 = sv;
                            let _e983 = w_2;
                            acc = (_e981 + (_e982 * f32(_e983)));
                            let _e987 = w_sum;
                            let _e988 = w_2;
                            w_sum = (_e987 + _e988);
                        }
                        continuing {
                            let _e938 = i_1;
                            i_1 = (_e938 + 1i);
                        }
                    }
                    let _e990 = w_sum;
                    if (_e990 > 0.0001f) {
                        let _e993 = acc;
                        let _e994 = w_sum;
                        local_9 = (_e993 / vec4(f32(_e994)));
                    } else {
                        let _e998 = best_s;
                        local_9 = _e998;
                    }
                    let _e1000 = local_9;
                    ssr = _e1000;
                }
            } else {
                {
                    let _e1001 = v_uv_1;
                    let _e1007 = textureSample(ssr_tex_tex, ssr_tex_smp, clamp(_e1001, vec2(0.001f), vec2(0.999f)));
                    ssr = _e1007;
                }
            }
            let _e1008 = ssr;
            if (_e1008.w > 0.002f) {
                {
                    let _e1012 = ssr;
                    let _e1014 = opt;
                    w_ssr = clamp((_e1012.w * _e1014.phase_b.x), 0f, 0.85f);
                    let _e1022 = scene_raw;
                    let _e1025 = w_ssr;
                    diff_floor = (_e1022 * (1f - (0.38f * _e1025)));
                    let _e1030 = scene_raw;
                    let _e1031 = ssr;
                    let _e1033 = diff_floor;
                    let _e1035 = w_ssr;
                    scene_raw = mix(_e1030, max(_e1031.xyz, _e1033), vec3(_e1035));
                }
            }
        }
    }
    let _e1039 = opt;
    res_scale = clamp(((1f / max(_e1039.texel_size.y, 0.00001f)) / 720f), 0.5f, 6f);
    let _e1051 = opt;
    let _e1054 = opt;
    aspect = clamp((_e1051.texel_size.y / max(_e1054.texel_size.x, 0.000001f)), 0.5f, 5f);
    let _e1064 = oflags;
    let _e1069 = opt;
    if (((_e1064 & 2u) != 0u) && (_e1069.dof.z > 0.005f)) {
        {
            let _e1075 = opt;
            focal_d = max(_e1075.dof.x, 2f);
            let _e1081 = opt;
            focal_rng = max(_e1081.dof.y, 6f);
            let _e1087 = oflags;
            if ((_e1087 & 128u) != 0u) {
                let _e1092 = opt;
                local_10 = _e1092.dof.z;
            } else {
                let _e1095 = pix_dist;
                let _e1096 = focal_d;
                let _e1101 = focal_rng;
                let _e1107 = opt;
                local_10 = (f32(clamp(((abs((_e1095 - _e1096)) - 4f) / _e1101), 0f, 1f)) * _e1107.dof.z);
            }
            let _e1112 = local_10;
            coc = _e1112;
            let _e1114 = coc;
            if (_e1114 > 0.02f) {
                {
                    let _e1117 = oflags;
                    if ((_e1117 & 128u) != 0u) {
                        {
                            let _e1122 = opt;
                            let _e1125 = coc;
                            let _e1128 = res_scale;
                            rad = (_e1122.texel_size.xy * ((_e1125 * 5f) * _e1128));
                            let _e1132 = scene_raw;
                            acc_1 = _e1132;
                            let _e1134 = acc_1;
                            let _e1135 = v_uv_1;
                            let _e1141 = rad;
                            let _e1149 = raw_scene(clamp((_e1135 + (vec2<f32>(-0.707f, -0.707f) * _e1141)), vec2(0.001f), vec2(0.999f)));
                            acc_1 = (_e1134 + _e1149);
                            let _e1151 = acc_1;
                            let _e1152 = v_uv_1;
                            let _e1157 = rad;
                            let _e1165 = raw_scene(clamp((_e1152 + (vec2<f32>(0.707f, -0.707f) * _e1157)), vec2(0.001f), vec2(0.999f)));
                            acc_1 = (_e1151 + _e1165);
                            let _e1167 = acc_1;
                            let _e1168 = v_uv_1;
                            let _e1173 = rad;
                            let _e1181 = raw_scene(clamp((_e1168 + (vec2<f32>(-0.707f, 0.707f) * _e1173)), vec2(0.001f), vec2(0.999f)));
                            acc_1 = (_e1167 + _e1181);
                            let _e1183 = acc_1;
                            let _e1184 = v_uv_1;
                            let _e1188 = rad;
                            let _e1196 = raw_scene(clamp((_e1184 + (vec2<f32>(0.707f, 0.707f) * _e1188)), vec2(0.001f), vec2(0.999f)));
                            acc_1 = (_e1183 + _e1196);
                            let _e1198 = scene_raw;
                            let _e1199 = acc_1;
                            let _e1202 = coc;
                            scene_raw = mix(_e1198, (_e1199 * 0.2f), vec3(_e1202));
                        }
                    } else {
                        {
                            let _e1237 = opt;
                            let _e1240 = coc;
                            let _e1243 = res_scale;
                            rad_1 = (_e1237.texel_size.xy * ((_e1240 * 5.5f) * _e1243));
                            let _e1247 = scene_raw;
                            acc_2 = _e1247;
                            loop {
                                let _e1253 = i_2;
                                if !((_e1253 < 8i)) {
                                    break;
                                }
                                {
                                    let _e1260 = v_uv_1;
                                    let _e1261 = i_2;
                                    let _e1263 = poisson[_e1261];
                                    let _e1264 = rad_1;
                                    suv_1 = clamp((_e1260 + (_e1263 * _e1264)), vec2(0.001f), vec2(0.999f));
                                    let _e1273 = suv_1;
                                    let _e1274 = rev_z_4;
                                    let _e1275 = linear_depth_m(_e1273, _e1274);
                                    sd_1 = _e1275;
                                    let _e1277 = sd_1;
                                    let _e1280 = pix_dist;
                                    let _e1282 = pix_dist;
                                    let _e1283 = focal_d;
                                    if (((_e1277 + 1.5f) < _e1280) && (_e1282 > _e1283)) {
                                        local_11 = 0.15f;
                                    } else {
                                        local_11 = 1f;
                                    }
                                    let _e1289 = local_11;
                                    w_3 = _e1289;
                                    let _e1291 = acc_2;
                                    let _e1292 = suv_1;
                                    let _e1293 = raw_scene(_e1292);
                                    let _e1294 = w_3;
                                    acc_2 = (_e1291 + (_e1293 * _e1294));
                                    let _e1297 = wsum;
                                    let _e1298 = w_3;
                                    wsum = (_e1297 + _e1298);
                                }
                                continuing {
                                    let _e1257 = i_2;
                                    i_2 = (_e1257 + 1i);
                                }
                            }
                            let _e1300 = scene_raw;
                            let _e1301 = acc_2;
                            let _e1302 = wsum;
                            let _e1305 = coc;
                            scene_raw = mix(_e1300, (_e1301 / vec3(_e1302)), vec3(_e1305));
                        }
                    }
                }
            }
        }
    }
    let _e1308 = oflags;
    let _e1313 = opt;
    if (((_e1308 & 1u) != 0u) && (_e1313.mblur.z > 0.005f)) {
        {
            if kPostEnableSota {
                let _e1319 = opt;
                local_12 = i32((_e1319.sota_p.z + 0.5f));
            } else {
                local_12 = 0i;
            }
            let _e1327 = local_12;
            mcguire_taps = _e1327;
            let _e1329 = mcguire_taps;
            if (kPostEnableSota && (_e1329 >= 7i)) {
                {
                    let _e1333 = v_uv_1;
                    let _e1339 = textureSample(mblur_neighbor_tex_tex, mblur_neighbor_tex_smp, clamp(_e1333, vec2(0.001f), vec2(0.999f)));
                    vn = _e1339.xy;
                    let _e1342 = opt;
                    shutter = clamp(((_e1342.mblur.z * 0.85f) + 0.2f), 0.15f, 1.15f);
                    let _e1353 = vn;
                    let _e1354 = shutter;
                    vn = (_e1353 * _e1354);
                    let _e1357 = opt;
                    inv_texel = (vec2(1f) / max(_e1357.texel_size.xy, vec2(0.000001f)));
                    let _e1367 = res_scale;
                    max_px = (24f * _e1367);
                    let _e1370 = vn;
                    let _e1371 = inv_texel;
                    vn_px = length((_e1370 * _e1371));
                    let _e1375 = vn_px;
                    let _e1376 = max_px;
                    if (_e1375 > _e1376) {
                        {
                            let _e1378 = vn;
                            let _e1379 = max_px;
                            let _e1380 = vn_px;
                            vn = (_e1378 * (_e1379 / _e1380));
                            let _e1383 = max_px;
                            vn_px = _e1383;
                        }
                    }
                    let _e1384 = vn_px;
                    if (_e1384 > 0.6f) {
                        {
                            let _e1387 = v_uv_1;
                            let _e1388 = textureSample(motion_tex_tex, motion_tex_smp, _e1387);
                            mv_c = _e1388;
                            let _e1390 = mv_c;
                            let _e1392 = shutter;
                            vc = (_e1390.xy * _e1392);
                            let _e1395 = vc;
                            let _e1396 = inv_texel;
                            let _e1399 = max_px;
                            vc_px = min(length((_e1395 * _e1396)), _e1399);
                            let _e1403 = gl_FragCoord_1;
                            let _e1405 = ign_noise(_e1403.xy);
                            let _e1406 = opt;
                            jitter = (fract((_e1405 + (_e1406.texel_size.w * 0.618034f))) - 0.5f);
                            let _e1417 = vc_px;
                            wsum_1 = (1f / max((_e1417 * 0.5f), 0.5f));
                            let _e1424 = scene_raw;
                            acc_3 = _e1424;
                            let _e1426 = acc_3;
                            let _e1427 = wsum_1;
                            acc_3 = (_e1426 * _e1427);
                            let _e1429 = mcguire_taps;
                            n_taps = clamp(_e1429, 7i, 15i);
                            loop {
                                let _e1436 = i_3;
                                let _e1437 = n_taps;
                                if !((_e1436 < _e1437)) {
                                    break;
                                }
                                {
                                    let _e1443 = i_3;
                                    let _e1447 = jitter;
                                    let _e1449 = n_taps;
                                    t_5 = (((((f32(_e1443) + 0.5f) + _e1447) / f32(_e1449)) - 0.5f) * 2f);
                                    let _e1457 = v_uv_1;
                                    let _e1458 = vn;
                                    let _e1459 = t_5;
                                    suv_2 = clamp((_e1457 + (_e1458 * _e1459)), vec2(0.001f), vec2(0.999f));
                                    let _e1468 = suv_2;
                                    let _e1469 = textureSample(motion_tex_tex, motion_tex_smp, _e1468);
                                    mv_s = _e1469;
                                    let _e1471 = mv_s;
                                    ds = _e1471.w;
                                    let _e1474 = mv_s;
                                    let _e1476 = shutter;
                                    vs = (_e1474.xy * _e1476);
                                    let _e1479 = vs;
                                    let _e1480 = inv_texel;
                                    let _e1483 = max_px;
                                    vs_px = min(length((_e1479 * _e1480)), _e1483);
                                    let _e1486 = t_5;
                                    let _e1488 = vn_px;
                                    sample_d_px = (abs(_e1486) * _e1488);
                                    let _e1491 = ds;
                                    let _e1492 = pix_dist;
                                    let _e1493 = soft_depth_compare(_e1491, _e1492);
                                    f_1 = _e1493;
                                    let _e1495 = pix_dist;
                                    let _e1496 = ds;
                                    let _e1497 = soft_depth_compare(_e1495, _e1496);
                                    b_2 = _e1497;
                                    let _e1499 = f_1;
                                    let _e1500 = sample_d_px;
                                    let _e1501 = vs_px;
                                    let _e1502 = cone_weight(_e1500, _e1501);
                                    let _e1504 = b_2;
                                    let _e1505 = sample_d_px;
                                    let _e1506 = vc_px;
                                    let _e1507 = cone_weight(_e1505, _e1506);
                                    let _e1510 = sample_d_px;
                                    let _e1511 = vs_px;
                                    let _e1512 = cylinder_weight(_e1510, _e1511);
                                    let _e1513 = sample_d_px;
                                    let _e1514 = vc_px;
                                    let _e1515 = cylinder_weight(_e1513, _e1514);
                                    ay = (((_e1499 * _e1502) + (_e1504 * _e1507)) + ((_e1512 * _e1515) * 2f));
                                    let _e1521 = suv_2;
                                    let _e1522 = raw_scene(_e1521);
                                    s_col = _e1522;
                                    let _e1524 = acc_3;
                                    let _e1525 = s_col;
                                    let _e1526 = ay;
                                    acc_3 = (_e1524 + (_e1525 * _e1526));
                                    let _e1529 = wsum_1;
                                    let _e1530 = ay;
                                    wsum_1 = (_e1529 + _e1530);
                                }
                                continuing {
                                    let _e1440 = i_3;
                                    i_3 = (_e1440 + 1i);
                                }
                            }
                            let _e1532 = acc_3;
                            let _e1533 = wsum_1;
                            scene_raw = vec3<f32>((_e1532 / vec3(max(_e1533, 0.0001f))));
                        }
                    }
                }
            } else {
                let _e1539 = oflags;
                if ((_e1539 & 64u) != 0u) {
                    {
                        let _e1544 = opt;
                        protect_m = max(_e1544.mblur.w, 0f);
                        let _e1550 = protect_m;
                        if (_e1550 > 0.05f) {
                            let _e1553 = protect_m;
                            let _e1556 = protect_m;
                            let _e1559 = pix_dist;
                            local_13 = f32(smoothstep((_e1553 * 0.7f), (_e1556 * 1.1f), _e1559));
                        } else {
                            local_13 = 1f;
                        }
                        let _e1564 = local_13;
                        car_mask = _e1564;
                        let _e1569 = pix_dist;
                        far_fade = (1f - smoothstep(140f, 420f, f32(_e1569)));
                        let _e1574 = v_uv_1;
                        rad_v = (_e1574 - vec2<f32>(0.5f, 0.44f));
                        let _e1582 = rad_v;
                        let _e1586 = far_fade;
                        rad_w = (smoothstep(0.05f, 0.62f, f32(length(_e1582))) * _e1586);
                        let _e1589 = opt;
                        let _e1592 = rad_v;
                        let _e1594 = rad_w;
                        let _e1598 = opt;
                        let _e1601 = car_mask;
                        span = ((_e1589.mblur.xy + (_e1592 * (0.105f * _e1594))) * (_e1598.mblur.z * _e1601));
                        let _e1605 = span;
                        span_len = length(_e1605);
                        let _e1608 = span_len;
                        if (_e1608 > 0.028f) {
                            let _e1611 = span;
                            let _e1613 = span_len;
                            span = (_e1611 * (0.028f / _e1613));
                        }
                        let _e1616 = span;
                        let _e1617 = span;
                        let _e1619 = opt;
                        let _e1622 = opt;
                        if (dot(_e1616, _e1617) > (dot(_e1619.texel_size.xy, _e1622.texel_size.xy) * 0.25f)) {
                            {
                                if !(kPostEnableSota) {
                                    {
                                        let _e1630 = gl_FragCoord_1;
                                        let _e1632 = ign_noise(_e1630.xy);
                                        let _e1633 = opt;
                                        j = (fract((_e1632 + (_e1633.texel_size.w * 0.618034f))) - 0.5f);
                                        loop {
                                            let _e1648 = k_1;
                                            if !((_e1648 < 8i)) {
                                                break;
                                            }
                                            {
                                                let _e1655 = k_1;
                                                let _e1659 = j;
                                                t_6 = ((((f32(_e1655) + 0.5f) + (_e1659 * 0.65f)) * 0.125f) - 0.5f);
                                                let _e1668 = acc_4;
                                                let _e1669 = v_uv_1;
                                                let _e1670 = span;
                                                let _e1671 = t_6;
                                                let _e1679 = raw_scene(clamp((_e1669 - (_e1670 * _e1671)), vec2(0.001f), vec2(0.999f)));
                                                acc_4 = (_e1668 + _e1679);
                                            }
                                            continuing {
                                                let _e1652 = k_1;
                                                k_1 = (_e1652 + 1i);
                                            }
                                        }
                                        let _e1681 = acc_4;
                                        scene_raw = (_e1681 * 0.125f);
                                    }
                                } else {
                                    {
                                        loop {
                                            let _e1689 = k_2;
                                            if !((_e1689 < 8i)) {
                                                break;
                                            }
                                            {
                                                let _e1696 = k_2;
                                                t_7 = (((f32(_e1696) + 0.5f) * 0.125f) - 0.5f);
                                                let _e1705 = acc_5;
                                                let _e1706 = v_uv_1;
                                                let _e1707 = span;
                                                let _e1708 = t_7;
                                                let _e1716 = raw_scene(clamp((_e1706 - (_e1707 * _e1708)), vec2(0.001f), vec2(0.999f)));
                                                acc_5 = (_e1705 + _e1716);
                                            }
                                            continuing {
                                                let _e1693 = k_2;
                                                k_2 = (_e1693 + 1i);
                                            }
                                        }
                                        let _e1718 = acc_5;
                                        scene_raw = (_e1718 * 0.125f);
                                    }
                                }
                            }
                        }
                    }
                } else {
                    {
                        let _e1721 = v_uv_1;
                        let _e1722 = opt;
                        to_edge = (_e1721 - _e1722.mblur.xy);
                        let _e1727 = to_edge;
                        r_1 = f32(length(_e1727));
                        let _e1731 = opt;
                        protect_m_1 = max(_e1731.mblur.w, 0f);
                        let _e1737 = protect_m_1;
                        if (_e1737 > 0.05f) {
                            let _e1740 = protect_m_1;
                            let _e1743 = protect_m_1;
                            let _e1746 = pix_dist;
                            local_14 = f32(smoothstep((_e1740 * 0.75f), (_e1743 * 1.45f), _e1746));
                        } else {
                            local_14 = 1f;
                        }
                        let _e1751 = local_14;
                        car_mask_1 = _e1751;
                        let _e1755 = r_1;
                        let _e1757 = opt;
                        let _e1761 = car_mask_1;
                        blur_w = ((smoothstep(0.1f, 0.85f, _e1755) * _e1757.mblur.z) * _e1761);
                        let _e1764 = blur_w;
                        if (_e1764 > 0.005f) {
                            {
                                let _e1767 = to_edge;
                                let _e1768 = blur_w;
                                step_uv = (_e1767 * (_e1768 * 0.032f));
                                let _e1773 = scene_raw;
                                acc_6 = (_e1773 * 0.28f);
                                loop {
                                    let _e1781 = k_3;
                                    if !((_e1781 <= 5i)) {
                                        break;
                                    }
                                    {
                                        let _e1788 = k_3;
                                        fk = (f32(_e1788) / 5f);
                                        let _e1796 = fk;
                                        wt = (0.18f * (1f - (0.55f * _e1796)));
                                        let _e1801 = acc_6;
                                        let _e1802 = v_uv_1;
                                        let _e1803 = step_uv;
                                        let _e1804 = fk;
                                        let _e1807 = raw_scene((_e1802 - (_e1803 * _e1804)));
                                        let _e1808 = wt;
                                        acc_6 = (_e1801 + (_e1807 * _e1808));
                                        let _e1811 = wsum_2;
                                        let _e1812 = wt;
                                        wsum_2 = (_e1811 + _e1812);
                                    }
                                    continuing {
                                        let _e1785 = k_3;
                                        k_3 = (_e1785 + 1i);
                                    }
                                }
                                let _e1814 = acc_6;
                                let _e1815 = wsum_2;
                                scene_raw = (_e1814 / vec3(_e1815));
                            }
                        }
                    }
                }
            }
        }
    }
    let _e1818 = scene_raw;
    let _e1819 = exp_scale_1;
    c_lin = (_e1818 * _e1819);
    let _e1822 = opt;
    if (kPostEnableSota && (_e1822.modern_p.x > 0.001f)) {
        {
            let _e1829 = textureDimensions(ao_tex_tex, 0i);
            ao_sz = vec2<i32>(_e1829);
            let _e1833 = ao_sz;
            let _e1837 = ao_sz;
            let _e1839 = depth_sz;
            if ((_e1833.x > 1i) && (_e1837.x < _e1839.x)) {
                {
                    let _e1843 = ao_sz;
                    lr_size_1 = vec2<f32>(_e1843);
                    let _e1847 = lr_size_1;
                    lr_inv_1 = (vec2(1f) / max(_e1847, vec2(1f)));
                    let _e1854 = v_uv_1;
                    let _e1855 = lr_size_1;
                    lr_coord_1 = ((_e1854 * _e1855) - vec2(0.5f));
                    let _e1861 = lr_coord_1;
                    lr_base_1 = floor(_e1861);
                    let _e1864 = lr_coord_1;
                    let _e1865 = lr_base_1;
                    f_2 = clamp((_e1864 - _e1865), vec2(0f), vec2(1f));
                    let _e1888 = f_2;
                    let _e1892 = f_2;
                    let _e1896 = f_2;
                    let _e1899 = f_2;
                    let _e1904 = f_2;
                    let _e1907 = f_2;
                    let _e1910 = f_2;
                    let _e1912 = f_2;
                    sp_w_1 = array<f32, 4>(((1f - _e1888.x) * (1f - _e1892.y)), (_e1896.x * (1f - _e1899.y)), ((1f - _e1904.x) * _e1907.y), (_e1910.x * _e1912.y));
                    let _e1917 = pix_dist;
                    z_tol_1 = max((_e1917 * 0.06f), 0.35f);
                    loop {
                        let _e1938 = i_4;
                        if !((_e1938 < 4i)) {
                            break;
                        }
                        {
                            let _e1945 = lr_base_1;
                            let _e1946 = i_4;
                            let _e1948 = kTapOff_1[_e1946];
                            let _e1950 = lr_inv_1;
                            suv_3 = clamp(((_e1945 + _e1948) * _e1950), vec2(0.001f), vec2(0.999f));
                            let _e1958 = suv_3;
                            let _e1959 = rev_z_4;
                            let _e1960 = linear_depth_m(_e1958, _e1959);
                            sd_2 = _e1960;
                            let _e1962 = sd_2;
                            let _e1963 = pix_dist;
                            dz_1 = abs((_e1962 - _e1963));
                            let _e1967 = suv_3;
                            let _e1968 = textureSample(ao_tex_tex, ao_tex_smp, _e1967);
                            sv_1 = _e1968;
                            let _e1970 = dz_1;
                            let _e1971 = best_dz_1;
                            if (_e1970 < _e1971) {
                                {
                                    let _e1973 = dz_1;
                                    best_dz_1 = _e1973;
                                    let _e1974 = sv_1;
                                    best_a = _e1974;
                                }
                            }
                            let _e1975 = i_4;
                            let _e1977 = sp_w_1[_e1975];
                            let _e1978 = dz_1;
                            let _e1980 = z_tol_1;
                            w_4 = (_e1977 * exp((-(_e1978) / _e1980)));
                            let _e1985 = acc_7;
                            let _e1986 = sv_1;
                            let _e1987 = w_4;
                            acc_7 = (_e1985 + (_e1986 * f32(_e1987)));
                            let _e1991 = w_sum_1;
                            let _e1992 = w_4;
                            w_sum_1 = (_e1991 + _e1992);
                        }
                        continuing {
                            let _e1942 = i_4;
                            i_4 = (_e1942 + 1i);
                        }
                    }
                    let _e1994 = w_sum_1;
                    if (_e1994 > 0.0001f) {
                        let _e1997 = acc_7;
                        let _e1998 = w_sum_1;
                        local_15 = (_e1997 / vec4(f32(_e1998)));
                    } else {
                        let _e2002 = best_a;
                        local_15 = _e2002;
                    }
                    let _e2004 = local_15;
                    gtao = _e2004;
                }
            } else {
                {
                    let _e2005 = v_uv_1;
                    let _e2011 = textureSample(ao_tex_tex, ao_tex_smp, clamp(_e2005, vec2(0.001f), vec2(0.999f)));
                    gtao = _e2011;
                }
            }
            let _e2012 = gtao;
            ao_vis = clamp(_e2012.x, 0f, 1f);
            let _e2018 = c_lin;
            let _e2019 = c_lin;
            albedo_est = clamp((_e2018 / (_e2019 + vec3(0.45f))), vec3(0.02f), vec3(0.92f));
            let _e2030 = ao_vis;
            let _e2031 = albedo_est;
            let _e2032 = gtao_multi_bounce(_e2030, _e2031);
            ao_mb = _e2032;
            let _e2034 = gtao;
            bn_raw = ((vec3<f32>(_e2034.yzw) * 2f) - vec3(1f));
            let _e2043 = bn_raw;
            bn_len = length(_e2043);
            let _e2046 = bn_len;
            if (_e2046 > 0.0001f) {
                let _e2049 = bn_raw;
                let _e2050 = bn_len;
                local_16 = vec3<f32>((_e2049 / vec3(_e2050)));
            } else {
                local_16 = vec3<f32>(0f, 0f, 1f);
            }
            let _e2059 = local_16;
            bent_n = _e2059;
            let _e2061 = bent_n;
            bn_open = clamp(((_e2061.z * 0.5f) + 0.5f), 0.25f, 1f);
            let _e2072 = bn_open;
            let _e2074 = ao_vis;
            let _e2076 = opt;
            bn_mod = mix(1f, mix(_e2072, 1f, _e2074), (clamp(_e2076.sota_p.w, 0f, 1f) * 0.35f));
            let _e2086 = c_lin;
            lum_lin = dot(_e2086, vec3<f32>(0.2126f, 0.7152f, 0.0722f));
            let _e2097 = lum_lin;
            direct_fade = (1f - (0.65f * smoothstep(0.25f, 1.15f, _e2097)));
            let _e2104 = scene_gloss;
            let _e2108 = lum_lin;
            spec_keep = (1f - ((0.35f * _e2104) * smoothstep(0.2f, 0.85f, _e2108)));
            let _e2115 = lum_lin;
            emissive_keep = (1f / (1f + (max((_e2115 - 1.2f), 0f) * 1.6f)));
            let _e2125 = opt;
            let _e2131 = direct_fade;
            let _e2133 = spec_keep;
            let _e2135 = emissive_keep;
            ao_amt = (((clamp(_e2125.modern_p.x, 0f, 1f) * _e2131) * _e2133) * _e2135);
            let _e2138 = c_lin;
            let _e2141 = ao_mb;
            let _e2142 = bn_mod;
            let _e2144 = ao_amt;
            c_lin = (_e2138 * mix(vec3(1f), (_e2141 * _e2142), vec3(_e2144)));
        }
    }
    let _e2148 = opt;
    if (kPostEnableSota && (_e2148.sota_p.y > 0.001f)) {
        {
            let _e2154 = opt;
            sstep = (_e2154.texel_size.xy * 1.5f);
            let _e2160 = v_uv_1;
            let _e2166 = textureSample(sscs_tex_tex, sscs_tex_smp, clamp(_e2160, vec2(0.001f), vec2(0.999f)));
            sscs_c = _e2166.x;
            let _e2169 = sscs_c;
            sscs_acc = (_e2169 * 2f);
            let _e2175 = pix_dist;
            z_tol_s = max((_e2175 * 0.06f), 0.35f);
            loop {
                let _e2199 = i_5;
                if !((_e2199 < 4i)) {
                    break;
                }
                {
                    let _e2206 = v_uv_1;
                    let _e2207 = i_5;
                    let _e2209 = soffs[_e2207];
                    let _e2210 = sstep;
                    suv_4 = clamp((_e2206 + (_e2209 * _e2210)), vec2(0.001f), vec2(0.999f));
                    let _e2219 = suv_4;
                    let _e2220 = rev_z_4;
                    let _e2221 = linear_depth_m(_e2219, _e2220);
                    sd_3 = _e2221;
                    let _e2223 = sd_3;
                    let _e2224 = pix_dist;
                    let _e2228 = z_tol_s;
                    w_5 = f32(exp((-(abs((_e2223 - _e2224))) / _e2228)));
                    let _e2233 = sscs_acc;
                    let _e2234 = suv_4;
                    let _e2235 = textureSample(sscs_tex_tex, sscs_tex_smp, _e2234);
                    let _e2237 = w_5;
                    sscs_acc = (_e2233 + (_e2235.x * _e2237));
                    let _e2240 = sscs_w;
                    let _e2241 = w_5;
                    sscs_w = (_e2240 + _e2241);
                }
                continuing {
                    let _e2203 = i_5;
                    i_5 = (_e2203 + 1i);
                }
            }
            let _e2243 = sscs_acc;
            let _e2244 = sscs_w;
            sscs = clamp((_e2243 / _e2244), 0f, 1f);
            let _e2250 = c_lin;
            lum_lin_1 = dot(_e2250, vec3<f32>(0.2126f, 0.7152f, 0.0722f));
            let _e2261 = lum_lin_1;
            shadow_floor = mix(0.65f, 0f, smoothstep(0.04f, 0.22f, _e2261));
            let _e2265 = sscs;
            let _e2266 = shadow_floor;
            sscs_eff = max(_e2265, _e2266);
            let _e2271 = lum_lin_1;
            emissive_keep_1 = (1f / (1f + (max((_e2271 - 1.4f), 0f) * 1.2f)));
            let _e2281 = c_lin;
            let _e2283 = sscs_eff;
            let _e2284 = opt;
            let _e2290 = emissive_keep_1;
            c_lin = (_e2281 * mix(1f, _e2283, (clamp(_e2284.sota_p.y, 0f, 1f) * _e2290)));
        }
    }
    let _e2294 = opt;
    if (kPostEnableSota && (_e2294.phase_b.y > 0.5f)) {
        {
            let _e2300 = opt;
            let _e2303 = opt;
            vstep = max(_e2300.phase_b.zw, (_e2303.texel_size.xy * 2f));
            let _e2341 = pix_dist;
            z_tol_2 = max((_e2341 * 0.06f), 0.35f);
            loop {
                let _e2349 = i_6;
                if !((_e2349 < 4i)) {
                    break;
                }
                {
                    let _e2356 = v_uv_1;
                    let _e2357 = i_6;
                    let _e2359 = boffs[_e2357];
                    let _e2360 = vstep;
                    suv_5 = clamp((_e2356 + (_e2359 * _e2360)), vec2(0.001f), vec2(0.999f));
                    let _e2369 = suv_5;
                    let _e2370 = rev_z_4;
                    let _e2371 = linear_depth_m(_e2369, _e2370);
                    sd_4 = _e2371;
                    let _e2373 = sd_4;
                    let _e2374 = pix_dist;
                    dz_2 = abs((_e2373 - _e2374));
                    let _e2378 = suv_5;
                    let _e2379 = textureSample(vol_tex_tex, vol_tex_smp, _e2378);
                    sv_2 = _e2379;
                    let _e2381 = dz_2;
                    let _e2382 = best_dz_2;
                    if (_e2381 < _e2382) {
                        {
                            let _e2384 = dz_2;
                            best_dz_2 = _e2384;
                            let _e2385 = sv_2;
                            best_v = _e2385;
                        }
                    }
                    let _e2386 = dz_2;
                    let _e2388 = z_tol_2;
                    w_6 = exp((-(_e2386) / _e2388));
                    let _e2392 = vol_acc;
                    let _e2393 = sv_2;
                    let _e2394 = w_6;
                    vol_acc = (_e2392 + (_e2393 * f32(_e2394)));
                    let _e2398 = w_sum_2;
                    let _e2399 = w_6;
                    w_sum_2 = (_e2398 + _e2399);
                }
                continuing {
                    let _e2353 = i_6;
                    i_6 = (_e2353 + 1i);
                }
            }
            let _e2401 = w_sum_2;
            if (_e2401 > 0.0001f) {
                let _e2404 = vol_acc;
                let _e2405 = w_sum_2;
                local_17 = (_e2404 / vec4(f32(_e2405)));
            } else {
                let _e2409 = best_v;
                local_17 = _e2409;
            }
            let _e2411 = local_17;
            vol_s = _e2411;
            let _e2413 = c_lin;
            let _e2414 = vol_s;
            let _e2420 = vol_s;
            let _e2425 = exp_scale_1;
            c_lin = ((_e2413 * clamp(_e2414.w, 0.55f, 1f)) + (max(_e2420.xyz, vec3(0f)) * _e2425));
        }
    } else {
        let _e2428 = oflags;
        let _e2433 = opt;
        let _e2439 = opt;
        if ((((_e2428 & 4u) != 0u) && (_e2433.sun.z > 0.01f)) && (_e2439.sun.w > 0.005f)) {
            {
                let _e2445 = opt;
                sun_uv = _e2445.sun.xy;
                let _e2449 = v_uv_1;
                let _e2450 = sun_uv;
                let _e2452 = aspect;
                sun_dist = length(((_e2449 - _e2450) * vec2<f32>(_e2452, 1f)));
                let _e2458 = sun_dist;
                let _e2466 = sun_dist;
                radial_falloff = (exp((-(_e2458) * 2.15f)) * (1f - smoothstep(0.65f, 1.35f, _e2466)));
                let _e2471 = radial_falloff;
                let _e2472 = opt;
                let _e2476 = opt;
                ray_weight = (((_e2471 * _e2472.sun.z) * _e2476.sun.w) * 0.9f);
                let _e2483 = ray_weight;
                if (_e2483 > 0.003f) {
                    {
                        let _e2486 = opt;
                        if (_e2486.texel_size.y > 0.0012f) {
                            local_18 = 8i;
                        } else {
                            local_18 = 20i;
                        }
                        let _e2494 = local_18;
                        ray_taps = _e2494;
                        let _e2496 = sun_uv;
                        let _e2497 = v_uv_1;
                        to_sun = ((_e2496 - _e2497) * 0.5f);
                        let _e2502 = to_sun;
                        ray_len = length(_e2502);
                        let _e2505 = ray_len;
                        if (_e2505 > 0.42f) {
                            let _e2508 = to_sun;
                            let _e2510 = ray_len;
                            to_sun = (_e2508 * (0.42f / _e2510));
                        }
                        let _e2513 = to_sun;
                        let _e2515 = ray_taps;
                        delta = (_e2513 * (1f / f32(_e2515)));
                        let _e2520 = gl_FragCoord_1;
                        let _e2522 = ign_noise(_e2520.xy);
                        let _e2523 = opt;
                        sub = fract((_e2522 + (_e2523.texel_size.w * 0.618034f)));
                        let _e2531 = v_uv_1;
                        let _e2532 = delta;
                        let _e2533 = sub;
                        sample_uv = (_e2531 + (_e2532 * _e2533));
                        let _e2537 = flags_1;
                        use_bloom_aux = ((_e2537 & 1u) != 0u);
                        loop {
                            let _e2552 = i_7;
                            let _e2553 = ray_taps;
                            if !((_e2552 < _e2553)) {
                                break;
                            }
                            {
                                let _e2559 = sample_uv;
                                let _e2563 = sample_uv;
                                let _e2568 = sample_uv;
                                let _e2573 = sample_uv;
                                if ((((_e2559.x < 0.001f) || (_e2563.x > 0.999f)) || (_e2568.y < 0.001f)) || (_e2573.y > 0.999f)) {
                                    break;
                                }
                                let _e2578 = sample_uv;
                                let _e2579 = scene_uv(_e2578);
                                let _e2580 = textureSample(depth_tex_tex, depth_tex_smp, _e2579);
                                sz = _e2580.x;
                                let _e2583 = rev_z_4;
                                if _e2583 {
                                    let _e2587 = sz;
                                    local_19 = (1f - smoothstep(0.00004f, 0.00035f, _e2587));
                                } else {
                                    let _e2592 = sz;
                                    local_19 = smoothstep(0.99965f, 0.99996f, _e2592);
                                }
                                let _e2595 = local_19;
                                sky_w = _e2595;
                                let _e2597 = sky_w;
                                if (_e2597 > 0.005f) {
                                    {
                                        let _e2600 = use_bloom_aux;
                                        if _e2600 {
                                            let _e2601 = sample_uv;
                                            let _e2602 = textureSample(aux_tex, aux_smp, _e2601);
                                            local_20 = _e2602.xyz;
                                        } else {
                                            let _e2604 = sample_uv;
                                            let _e2605 = raw_scene(_e2604);
                                            local_20 = _e2605;
                                        }
                                        let _e2607 = local_20;
                                        sky_s = _e2607;
                                        let _e2609 = sky_s;
                                        s_lum = clamp(dot(_e2609, vec3<f32>(0.2125f, 0.7154f, 0.0721f)), 0f, 2f);
                                        let _e2619 = illum;
                                        let _e2620 = opt;
                                        let _e2625 = s_lum;
                                        let _e2629 = sky_w;
                                        let _e2630 = decay;
                                        illum = (_e2619 + ((_e2620.sun_color.xyz * (0.45f + (0.55f * _e2625))) * (_e2629 * _e2630)));
                                    }
                                }
                                let _e2634 = w_norm;
                                let _e2635 = decay;
                                w_norm = (_e2634 + _e2635);
                                let _e2637 = decay;
                                decay = (_e2637 * 0.92f);
                                let _e2640 = sample_uv;
                                let _e2641 = delta;
                                sample_uv = (_e2640 + _e2641);
                            }
                            continuing {
                                let _e2556 = i_7;
                                i_7 = (_e2556 + 1i);
                            }
                        }
                        let _e2643 = illum;
                        let _e2644 = w_norm;
                        illum = (_e2643 / vec3(max(_e2644, 1f)));
                        let _e2649 = c_lin;
                        let _e2650 = illum;
                        let _e2651 = ray_weight;
                        c_lin = (_e2649 + (_e2650 * _e2651));
                    }
                }
            }
        }
    }
    let _e2654 = oflags;
    let _e2659 = opt;
    let _e2665 = opt;
    if ((((_e2654 & 8u) != 0u) && (_e2659.sun.z > 0.01f)) && (_e2665.sun_color.w > 0.005f)) {
        {
            let _e2671 = opt;
            sun_uv_1 = _e2671.sun.xy;
            let _e2675 = sun_uv_1;
            let _e2680 = sun_uv_1;
            let _e2685 = sun_uv_1;
            let _e2691 = sun_uv_1;
            if ((((_e2675.x > -0.15f) && (_e2680.x < 1.15f)) && (_e2685.y > -0.15f)) && (_e2691.y < 1.15f)) {
                {
                    let _e2696 = aspect;
                    asp = vec2<f32>(_e2696, 1f);
                    let _e2700 = v_uv_1;
                    let _e2701 = sun_uv_1;
                    let _e2703 = asp;
                    d_sun = ((_e2700 - _e2701) * _e2703);
                    let _e2706 = d_sun;
                    r_sun = length(_e2706);
                    let _e2711 = sun_uv_1;
                    axis = (vec2(0.5f) - _e2711);
                    let _e2714 = v_uv_1;
                    let _e2717 = axis;
                    let _e2722 = asp;
                    g_dist0_ = length(((_e2714 - (vec2(0.5f) + (_e2717 * 0.45f))) * _e2722));
                    let _e2726 = v_uv_1;
                    let _e2729 = axis;
                    let _e2734 = asp;
                    g_dist1_ = length(((_e2726 - (vec2(0.5f) + (_e2729 * 0.92f))) * _e2734));
                    let _e2738 = v_uv_1;
                    let _e2741 = axis;
                    let _e2746 = asp;
                    g_dist2_ = length(((_e2738 - (vec2(0.5f) + (_e2741 * 1.48f))) * _e2746));
                    let _e2750 = r_sun;
                    let _e2753 = g_dist0_;
                    let _e2754 = g_dist1_;
                    let _e2755 = g_dist2_;
                    if ((_e2750 < 0.75f) || (min(_e2753, min(_e2754, _e2755)) < 0.085f)) {
                        {
                            let _e2763 = opt;
                            let _e2767 = res_scale;
                            o_1 = (_e2763.texel_size.xy * (5f * _e2767));
                            let _e2771 = unocc;
                            let _e2772 = sun_uv_1;
                            let _e2773 = scene_uv(_e2772);
                            let _e2774 = textureSample(depth_tex_tex, depth_tex_smp, _e2773);
                            let _e2776 = rev_z_4;
                            let _e2777 = is_sky_depth(_e2774.x, _e2776);
                            if _e2777 {
                                local_21 = 0.4f;
                            } else {
                                local_21 = 0f;
                            }
                            let _e2781 = local_21;
                            unocc = (_e2771 + _e2781);
                            let _e2783 = unocc;
                            let _e2784 = sun_uv_1;
                            let _e2785 = o_1;
                            let _e2790 = scene_uv((_e2784 + vec2<f32>(_e2785.x, 0f)));
                            let _e2791 = textureSample(depth_tex_tex, depth_tex_smp, _e2790);
                            let _e2793 = rev_z_4;
                            let _e2794 = is_sky_depth(_e2791.x, _e2793);
                            if _e2794 {
                                local_22 = 0.15f;
                            } else {
                                local_22 = 0f;
                            }
                            let _e2798 = local_22;
                            unocc = (_e2783 + _e2798);
                            let _e2800 = unocc;
                            let _e2801 = sun_uv_1;
                            let _e2802 = o_1;
                            let _e2807 = scene_uv((_e2801 - vec2<f32>(_e2802.x, 0f)));
                            let _e2808 = textureSample(depth_tex_tex, depth_tex_smp, _e2807);
                            let _e2810 = rev_z_4;
                            let _e2811 = is_sky_depth(_e2808.x, _e2810);
                            if _e2811 {
                                local_23 = 0.15f;
                            } else {
                                local_23 = 0f;
                            }
                            let _e2815 = local_23;
                            unocc = (_e2800 + _e2815);
                            let _e2817 = unocc;
                            let _e2818 = sun_uv_1;
                            let _e2820 = o_1;
                            let _e2824 = scene_uv((_e2818 + vec2<f32>(0f, _e2820.y)));
                            let _e2825 = textureSample(depth_tex_tex, depth_tex_smp, _e2824);
                            let _e2827 = rev_z_4;
                            let _e2828 = is_sky_depth(_e2825.x, _e2827);
                            if _e2828 {
                                local_24 = 0.15f;
                            } else {
                                local_24 = 0f;
                            }
                            let _e2832 = local_24;
                            unocc = (_e2817 + _e2832);
                            let _e2834 = unocc;
                            let _e2835 = sun_uv_1;
                            let _e2837 = o_1;
                            let _e2841 = scene_uv((_e2835 - vec2<f32>(0f, _e2837.y)));
                            let _e2842 = textureSample(depth_tex_tex, depth_tex_smp, _e2841);
                            let _e2844 = rev_z_4;
                            let _e2845 = is_sky_depth(_e2842.x, _e2844);
                            if _e2845 {
                                local_25 = 0.15f;
                            } else {
                                local_25 = 0f;
                            }
                            let _e2849 = local_25;
                            unocc = (_e2834 + _e2849);
                            let _e2853 = unocc;
                            let _e2855 = opt;
                            let _e2859 = opt;
                            flare_vis = ((smoothstep(0.35f, 0.9f, _e2853) * _e2855.sun.z) * _e2859.sun_color.w);
                            let _e2864 = flare_vis;
                            if (_e2864 > 0.005f) {
                                {
                                    let _e2867 = r_sun;
                                    let _e2874 = r_sun;
                                    halo = ((exp((-(_e2867) * 4.2f)) * 0.34f) + (exp((-(_e2874) * 11f)) * 0.24f));
                                    let _e2883 = d_sun;
                                    let _e2890 = d_sun;
                                    streak = ((exp((-(abs(_e2883.y)) * 72f)) * exp((-(abs(_e2890.x)) * 2.8f))) * 0.26f);
                                    let _e2901 = opt;
                                    let _e2904 = halo;
                                    let _e2905 = streak;
                                    flare = (_e2901.sun_color.xyz * (_e2904 + _e2905));
                                    let _e2911 = pix_dist;
                                    fg_atten = smoothstep(2.5f, 9.5f, _e2911);
                                    let _e2914 = fg_atten;
                                    if (_e2914 > 0.01f) {
                                        {
                                            let _e2922 = g_dist0_;
                                            let _e2923 = g_dist1_;
                                            let _e2924 = g_dist2_;
                                            g_d = array<f32, 3>(_e2922, _e2923, _e2924);
                                            loop {
                                                let _e2943 = i_8;
                                                if !((_e2943 < 3i)) {
                                                    break;
                                                }
                                                {
                                                    let _e2950 = i_8;
                                                    let _e2952 = g_d[_e2950];
                                                    gd = _e2952;
                                                    let _e2954 = i_8;
                                                    let _e2956 = g_rad[_e2954];
                                                    w_r = (_e2956 * 0.2f);
                                                    let _e2960 = gd;
                                                    let _e2961 = i_8;
                                                    let _e2963 = g_rad[_e2961];
                                                    let _e2967 = w_r;
                                                    ring_r = exp(-(pow(((_e2960 - (_e2963 * 0.96f)) / _e2967), 2f)));
                                                    let _e2974 = gd;
                                                    let _e2975 = i_8;
                                                    let _e2977 = g_rad[_e2975];
                                                    let _e2979 = w_r;
                                                    ring_g = exp(-(pow(((_e2974 - _e2977) / _e2979), 2f)));
                                                    let _e2986 = gd;
                                                    let _e2987 = i_8;
                                                    let _e2989 = g_rad[_e2987];
                                                    let _e2993 = w_r;
                                                    ring_b = exp(-(pow(((_e2986 - (_e2989 * 1.04f)) / _e2993), 2f)));
                                                    let _e3000 = flare;
                                                    let _e3001 = i_8;
                                                    let _e3003 = g_col[_e3001];
                                                    let _e3004 = ring_r;
                                                    let _e3005 = ring_g;
                                                    let _e3006 = ring_b;
                                                    let _e3010 = fg_atten;
                                                    flare = (_e3000 + ((_e3003 * vec3<f32>(_e3004, _e3005, _e3006)) * (0.045f * _e3010)));
                                                }
                                                continuing {
                                                    let _e2947 = i_8;
                                                    i_8 = (_e2947 + 1i);
                                                }
                                            }
                                            let _e3014 = v_uv_1;
                                            let _e3015 = procedural_lens_dirt(_e3014);
                                            let _e3016 = r_sun;
                                            let _e3024 = fg_atten;
                                            dirt = (((_e3015 * exp((-(_e3016) * 2.4f))) * 0.045f) * _e3024);
                                            let _e3027 = flare;
                                            let _e3028 = opt;
                                            let _e3031 = dirt;
                                            flare = (_e3027 + (_e3028.sun_color.xyz * _e3031));
                                        }
                                    }
                                    let _e3034 = c_lin;
                                    let _e3035 = flare;
                                    let _e3036 = flare_vis;
                                    c_lin = (_e3034 + (_e3035 * _e3036));
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    let _e3039 = flags_1;
    if ((_e3039 & 1u) != 0u) {
        {
            let _e3044 = v_uv_1;
            let _e3050 = textureSample(aux_tex, aux_smp, clamp(_e3044, vec2(0.001f), vec2(0.999f)));
            bloom_rgb = _e3050.xyz;
            let _e3053 = bloom_rgb;
            let _e3056 = bloom_rgb;
            let _e3057 = wgsl_isnan_1(_e3056);
            bloom_rgb = select(_e3053, vec3(0f), _e3057);
            let _e3059 = bloom_rgb;
            let _e3062 = bloom_rgb;
            let _e3063 = wgsl_isinf_1(_e3062);
            bloom_rgb = select(_e3059, vec3(0f), _e3063);
            let _e3065 = bloom_rgb;
            bloom_rgb = clamp(_e3065, vec3(0f), vec3(8f));
            let _e3071 = c_lin;
            let _e3072 = bloom_rgb;
            let _e3073 = p;
            c_lin = (_e3071 + (_e3072 * _e3073.bloom_p.y));
        }
    }
    if kPostHableOnly {
        local_26 = 0i;
    } else {
        let _e3079 = opt;
        local_26 = i32((_e3079.sota_p.x + 0.5f));
    }
    let _e3086 = local_26;
    tm_mode = _e3086;
    let _e3090 = tm_mode;
    if (!(kPostHableOnly) && (_e3090 == 1i)) {
        {
            let _e3094 = c_lin;
            let _e3097 = tonemap_agx((_e3094 * 2.5f));
            t_8 = _e3097;
        }
    } else {
        let _e3099 = tm_mode;
        if (!(kPostHableOnly) && (_e3099 == 2i)) {
            {
                let _e3103 = c_lin;
                let _e3106 = tonemap_gt_filmic((_e3103 * 2.3f));
                t_8 = _e3106;
            }
        } else {
            let _e3108 = tm_mode;
            if (!(kPostHableOnly) && (_e3108 == 3i)) {
                {
                    let _e3112 = c_lin;
                    let _e3115 = tonemap_pbr_neutral((_e3112 * 2.2f));
                    t_8 = _e3115;
                }
            } else {
                {
                    let _e3117 = p;
                    let _e3122 = hable_scalar(max(_e3117.abc.w, 0.05f));
                    inv_denom = (1f / max(_e3122, 0.0001f));
                    let _e3127 = c_lin;
                    let _e3128 = hable(_e3127);
                    let _e3130 = inv_denom;
                    t_8 = clamp((vec3<f32>(_e3128) * _e3130), vec3(0f), vec3(1f));
                }
            }
        }
    }
    let _e3137 = flags_1;
    let _e3142 = opt;
    if (((_e3137 & 2u) != 0u) && (_e3142.modern_p.z > 0.001f)) {
        {
            let _e3148 = opt;
            n = max(_e3148.modern_p.y, 2f);
            let _e3154 = opt;
            if (_e3154.vig_top_rot.w > 1.5f) {
                let _e3159 = opt;
                local_27 = _e3159.vig_top_rot.w;
            } else {
                let _e3162 = n;
                local_27 = _e3162;
            }
            let _e3164 = local_27;
            m_1 = _e3164;
            let _e3166 = t_8;
            c_clamped = clamp(_e3166, vec3(0f), vec3(1f));
            let _e3173 = flags_1;
            if ((_e3173 & 8u) != 0u) {
                {
                    let _e3178 = c_clamped;
                    t_perc = sqrt(_e3178);
                    let _e3181 = t_perc;
                    let _e3182 = n;
                    let _e3185 = m_1;
                    let _e3189 = m_1;
                    uvw = ((_e3181 * ((_e3182 - 1f) / _e3185)) + vec3((0.5f / _e3189)));
                    let _e3194 = uvw;
                    let _e3195 = textureSample(lut3d_tex, lut3d_smp, _e3194);
                    lut_perc = clamp(_e3195.xyz, vec3(0f), vec3(1f));
                    let _e3203 = t_8;
                    let _e3204 = lut_perc;
                    let _e3205 = lut_perc;
                    let _e3207 = opt;
                    t_8 = mix(_e3203, (_e3204 * _e3205), vec3(clamp(_e3207.modern_p.z, 0f, 1f)));
                }
            } else {
                {
                    let _e3215 = c_clamped;
                    let _e3216 = n;
                    let _e3219 = m_1;
                    let _e3223 = m_1;
                    uvw_1 = ((_e3215 * ((_e3216 - 1f) / _e3219)) + vec3((0.5f / _e3223)));
                    let _e3228 = uvw_1;
                    let _e3229 = textureSample(lut3d_tex, lut3d_smp, _e3228);
                    lut_lin = clamp(_e3229.xyz, vec3(0f), vec3(1f));
                    let _e3237 = t_8;
                    let _e3238 = lut_lin;
                    let _e3239 = opt;
                    t_8 = mix(_e3237, _e3238, vec3(clamp(_e3239.modern_p.z, 0f, 1f)));
                }
            }
        }
    }
    let _e3247 = p;
    vig_scale = clamp(_e3247.mode.w, 0f, 1f);
    let _e3254 = oflags;
    let _e3259 = vig_scale;
    if (((_e3254 & 32u) != 0u) && (_e3259 > 0.001f)) {
        {
            let _e3263 = t_8;
            s_1 = sqrt(max(_e3263, vec3(0f)));
            let _e3269 = opt;
            if (_e3269.vig_top_col.w > 0.001f) {
                {
                    let _e3274 = v_uv_1;
                    let _e3275 = opt;
                    let _e3277 = opt;
                    let _e3281 = eval_rotated_vignette(_e3274, _e3275.vig_top_geom, _e3277.vig_top_rot, -1f);
                    m_top = _e3281;
                    let _e3283 = m_top;
                    let _e3284 = opt;
                    let _e3288 = vig_scale;
                    a_top = clamp(((_e3283 * _e3284.vig_top_col.w) * _e3288), 0f, 1f);
                    let _e3294 = s_1;
                    let _e3298 = opt;
                    target_top = clamp(((_e3294 - vec3(1f)) + _e3298.vig_top_col.xyz), vec3(0f), vec3(1f));
                    let _e3308 = s_1;
                    let _e3309 = target_top;
                    let _e3310 = a_top;
                    s_1 = mix(_e3308, _e3309, vec3(_e3310));
                }
            }
            let _e3313 = opt;
            if (_e3313.vig_bot_col.w > 0.001f) {
                {
                    let _e3318 = v_uv_1;
                    let _e3319 = opt;
                    let _e3321 = opt;
                    let _e3324 = eval_rotated_vignette(_e3318, _e3319.vig_bot_geom, _e3321.vig_bot_rot, 1f);
                    m_bot = _e3324;
                    let _e3326 = m_bot;
                    let _e3327 = opt;
                    let _e3331 = vig_scale;
                    a_bot = clamp(((_e3326 * _e3327.vig_bot_col.w) * _e3331), 0f, 1f);
                    let _e3337 = s_1;
                    let _e3341 = opt;
                    target_bot = clamp(((_e3337 - vec3(1f)) + _e3341.vig_bot_col.xyz), vec3(0f), vec3(1f));
                    let _e3351 = s_1;
                    let _e3352 = target_bot;
                    let _e3353 = a_bot;
                    s_1 = mix(_e3351, _e3352, vec3(_e3353));
                }
            }
            let _e3356 = s_1;
            let _e3357 = s_1;
            t_8 = (_e3356 * _e3357);
        }
    }
    let _e3359 = opt;
    if (_e3359.flags_near.z > 0.01f) {
        let _e3364 = opt;
        local_28 = _e3364.flags_near.z;
    } else {
        local_28 = 1f;
    }
    let _e3369 = local_28;
    contrast = _e3369;
    let _e3371 = opt;
    bright_off = _e3371.flags_near.w;
    let _e3375 = t_8;
    let _e3379 = contrast;
    let _e3382 = bright_off;
    t_8 = clamp((((_e3375 - vec3(0.5f)) * _e3379) + vec3((0.5f + _e3382))), vec3(0f), vec3(1f));
    let _e3391 = t_8;
    let _e3392 = p;
    l_1 = dot(_e3391, _e3392.desat.xyz);
    let _e3397 = l_1;
    let _e3399 = t_8;
    let _e3400 = p;
    t_8 = mix(vec3(_e3397), _e3399, vec3(_e3400.desat.w));
    let _e3405 = opt;
    if (_e3405.dof.w > 0.001f) {
        {
            let _e3410 = t_8;
            let _e3416 = t_8;
            let _e3422 = t_8;
            sep = clamp(vec3<f32>(dot(_e3410, vec3<f32>(0.393f, 0.769f, 0.189f)), dot(_e3416, vec3<f32>(0.349f, 0.686f, 0.168f)), dot(_e3422, vec3<f32>(0.272f, 0.534f, 0.131f))), vec3(0f), vec3(1f));
            let _e3435 = t_8;
            let _e3436 = sep;
            let _e3437 = opt;
            t_8 = mix(_e3435, _e3436, vec3(clamp(_e3437.dof.w, 0f, 1f)));
        }
    }
    let _e3445 = t_8;
    let _e3446 = p;
    t_8 = clamp((_e3445 * _e3446.balance.xyz), vec3(0f), vec3(1f));
    let _e3455 = opt;
    vm_alpha = clamp(_e3455.vig_bot_rot.w, 0f, 1f);
    let _e3462 = vm_alpha;
    if (_e3462 > 0.01f) {
        {
            let _e3467 = half_h;
            let _e3469 = aspect;
            half_w_1 = min((_e3467 * (3.6f / _e3469)), 0.24f);
            let _e3479 = v_uv_1;
            let _e3480 = m_center;
            let _e3482 = aspect;
            p_m = ((_e3479 - _e3480) * vec2<f32>(_e3482, 1f));
            let _e3487 = half_w_1;
            let _e3488 = aspect;
            let _e3490 = half_h;
            b_in = vec2<f32>((_e3487 * _e3488), _e3490);
            let _e3497 = p_m;
            let _e3499 = b_in;
            let _e3500 = r_in;
            q_in = (abs(_e3497) - (_e3499 - vec2(_e3500)));
            let _e3505 = q_in;
            let _e3510 = q_in;
            let _e3512 = q_in;
            let _e3518 = r_in;
            sd_in = ((length(max(_e3505, vec2(0f))) + min(max(_e3510.x, _e3512.y), 0f)) - _e3518);
            let _e3521 = sd_in;
            let _e3522 = bezel_w;
            sd_out = (_e3521 - _e3522);
            let _e3525 = sd_out;
            if (_e3525 < 0.02f) {
                {
                    let _e3528 = opt;
                    aa = max((_e3528.texel_size.y * 1.35f), 0.0008f);
                    let _e3539 = sd_out;
                    let _e3546 = vm_alpha;
                    shadow_a = (((1f - smoothstep(0f, 0.018f, max(_e3539, 0f))) * 0.45f) * _e3546);
                    let _e3549 = t_8;
                    let _e3551 = shadow_a;
                    t_8 = (_e3549 * (1f - _e3551));
                    let _e3555 = aa;
                    let _e3557 = aa;
                    let _e3558 = sd_out;
                    let _e3561 = vm_alpha;
                    bezel_cov = ((1f - smoothstep(-(_e3555), _e3557, _e3558)) * _e3561);
                    let _e3564 = bezel_cov;
                    if (_e3564 > 0.001f) {
                        {
                            let _e3568 = half_h;
                            let _e3570 = bezel_w;
                            let _e3572 = half_h;
                            let _e3573 = bezel_w;
                            let _e3575 = p_m;
                            top_sheen = ((1f - smoothstep((-(_e3568) - _e3570), (_e3572 + _e3573), _e3575.y)) * 0.025f);
                            let _e3585 = sd_in;
                            rim_hi = ((1f - smoothstep(0f, 0.0022f, abs(_e3585))) * 0.16f);
                            let _e3596 = top_sheen;
                            let _e3597 = rim_hi;
                            bezel_col = (vec3<f32>(0.026f, 0.03f, 0.038f) + vec3((_e3596 + _e3597)));
                            let _e3603 = aa;
                            let _e3605 = aa;
                            let _e3606 = sd_in;
                            glass_cov = (1f - smoothstep(-(_e3603), _e3605, _e3606));
                            let _e3610 = bezel_col;
                            mirror_col = _e3610;
                            let _e3612 = glass_cov;
                            if (_e3612 > 0.001f) {
                                {
                                    let _e3615 = v_uv_1;
                                    let _e3617 = m_center;
                                    let _e3619 = half_w_1;
                                    let _e3623 = half_w_1;
                                    local_u = clamp(((_e3615.x - (_e3617.x - _e3619)) / max((2f * _e3623), 0.0001f)), 0f, 1f);
                                    let _e3632 = v_uv_1;
                                    let _e3634 = m_center;
                                    let _e3636 = half_h;
                                    let _e3640 = half_h;
                                    local_v = clamp(((_e3632.y - (_e3634.y - _e3636)) / max((2f * _e3640), 0.0001f)), 0f, 1f);
                                    let _e3651 = local_u;
                                    let _e3655 = local_v;
                                    muv = vec2<f32>(mix(0.662f, 0.338f, _e3651), mix(0.02f, 0.98f, _e3655));
                                    let _e3659 = muv;
                                    let _e3660 = textureSample(virtual_mirror_tex_tex, virtual_mirror_tex_smp, _e3659);
                                    m_raw = _e3660.xyz;
                                    let _e3663 = m_raw;
                                    let _e3666 = m_raw;
                                    let _e3667 = wgsl_isnan_1(_e3666);
                                    m_raw = select(_e3663, vec3(0f), _e3667);
                                    let _e3669 = m_raw;
                                    let _e3672 = m_raw;
                                    let _e3673 = wgsl_isinf_1(_e3672);
                                    m_raw = select(_e3669, vec3(0f), _e3673);
                                    let _e3675 = m_raw;
                                    let _e3682 = exp_scale_1;
                                    m_lin = (min(max(_e3675, vec3(0f)), vec3(64f)) * _e3682);
                                    let _e3686 = tm_mode;
                                    if (_e3686 == 1i) {
                                        {
                                            let _e3689 = m_lin;
                                            let _e3692 = tonemap_agx((_e3689 * 2.5f));
                                            m_tm = _e3692;
                                        }
                                    } else {
                                        let _e3693 = tm_mode;
                                        if (_e3693 == 2i) {
                                            {
                                                let _e3696 = m_lin;
                                                let _e3699 = tonemap_gt_filmic((_e3696 * 2.3f));
                                                m_tm = _e3699;
                                            }
                                        } else {
                                            let _e3700 = tm_mode;
                                            if (_e3700 == 3i) {
                                                {
                                                    let _e3703 = m_lin;
                                                    let _e3706 = tonemap_pbr_neutral((_e3703 * 2.2f));
                                                    m_tm = _e3706;
                                                }
                                            } else {
                                                {
                                                    let _e3707 = p;
                                                    let _e3713 = hable(vec3(max(_e3707.abc.w, 0.05f)));
                                                    denom = max(_e3713, vec3(0.0001f));
                                                    let _e3718 = m_lin;
                                                    let _e3719 = hable(_e3718);
                                                    let _e3720 = denom;
                                                    m_tm = clamp((_e3719 / _e3720), vec3(0f), vec3(1f));
                                                }
                                            }
                                        }
                                    }
                                    let _e3727 = flags_1;
                                    let _e3732 = opt;
                                    if (((_e3727 & 2u) != 0u) && (_e3732.modern_p.z > 0.001f)) {
                                        {
                                            let _e3738 = opt;
                                            n_1 = max(_e3738.modern_p.y, 2f);
                                            let _e3744 = opt;
                                            if (_e3744.vig_top_rot.w > 1.5f) {
                                                let _e3749 = opt;
                                                local_29 = _e3749.vig_top_rot.w;
                                            } else {
                                                let _e3752 = n_1;
                                                local_29 = _e3752;
                                            }
                                            let _e3754 = local_29;
                                            m_2 = _e3754;
                                            let _e3756 = m_tm;
                                            m_clamped = clamp(_e3756, vec3(0f), vec3(1f));
                                            let _e3763 = flags_1;
                                            if ((_e3763 & 8u) != 0u) {
                                                {
                                                    let _e3768 = m_clamped;
                                                    m_perc = sqrt(_e3768);
                                                    let _e3771 = m_perc;
                                                    let _e3772 = n_1;
                                                    let _e3775 = m_2;
                                                    let _e3779 = m_2;
                                                    uvw_2 = ((_e3771 * ((_e3772 - 1f) / _e3775)) + vec3((0.5f / _e3779)));
                                                    let _e3784 = uvw_2;
                                                    let _e3785 = textureSample(lut3d_tex, lut3d_smp, _e3784);
                                                    lut_perc_1 = clamp(_e3785.xyz, vec3(0f), vec3(1f));
                                                    let _e3793 = m_tm;
                                                    let _e3794 = lut_perc_1;
                                                    let _e3795 = lut_perc_1;
                                                    let _e3797 = opt;
                                                    m_tm = mix(_e3793, (_e3794 * _e3795), vec3(clamp(_e3797.modern_p.z, 0f, 1f)));
                                                }
                                            } else {
                                                {
                                                    let _e3805 = m_clamped;
                                                    let _e3806 = n_1;
                                                    let _e3809 = m_2;
                                                    let _e3813 = m_2;
                                                    uvw_3 = ((_e3805 * ((_e3806 - 1f) / _e3809)) + vec3((0.5f / _e3813)));
                                                    let _e3818 = uvw_3;
                                                    let _e3819 = textureSample(lut3d_tex, lut3d_smp, _e3818);
                                                    lut_lin_1 = clamp(_e3819.xyz, vec3(0f), vec3(1f));
                                                    let _e3827 = m_tm;
                                                    let _e3828 = lut_lin_1;
                                                    let _e3829 = opt;
                                                    m_tm = mix(_e3827, _e3828, vec3(clamp(_e3829.modern_p.z, 0f, 1f)));
                                                }
                                            }
                                        }
                                    }
                                    let _e3837 = m_tm;
                                    let _e3841 = contrast;
                                    let _e3844 = bright_off;
                                    m_tm = clamp((((_e3837 - vec3(0.5f)) * _e3841) + vec3((0.5f + _e3844))), vec3(0f), vec3(1f));
                                    let _e3853 = m_tm;
                                    let _e3854 = p;
                                    ml = dot(_e3853, _e3854.desat.xyz);
                                    let _e3859 = ml;
                                    let _e3861 = m_tm;
                                    let _e3862 = p;
                                    m_tm = mix(vec3(_e3859), _e3861, vec3(_e3862.desat.w));
                                    let _e3867 = m_tm;
                                    let _e3868 = p;
                                    m_tm = clamp(((_e3867 * _e3868.balance.xyz) * vec3<f32>(0.95f, 0.97f, 0.99f)), vec3(0f), vec3(1f));
                                    let _e3884 = local_v;
                                    edge_vig = (1f - (0.14f * pow(abs(((_e3884 * 2f) - 1f)), 3f)));
                                    let _e3895 = bezel_col;
                                    let _e3896 = m_tm;
                                    let _e3897 = edge_vig;
                                    let _e3899 = glass_cov;
                                    mirror_col = mix(_e3895, (_e3896 * _e3897), vec3(_e3899));
                                }
                            }
                            let _e3902 = t_8;
                            let _e3903 = mirror_col;
                            let _e3904 = bezel_cov;
                            t_8 = mix(_e3902, _e3903, vec3(_e3904));
                        }
                    }
                }
            }
        }
    }
    let _e3907 = t_8;
    disp = sqrt(max(_e3907, vec3(0f)));
    let _e3913 = opt;
    if (abs(_e3913.display_p.x) > 0.00001f) {
        {
            let _e3919 = opt;
            g_1 = exp2((-(clamp(_e3919.display_p.x, -0.35f, 0.35f)) * 1.8f));
            let _e3931 = disp;
            let _e3932 = g_1;
            disp = clamp(pow(_e3931, vec3(_e3932)), vec3(0f), vec3(1f));
        }
    }
    let _e3940 = gl_FragCoord_1;
    let _e3942 = opt;
    let _e3949 = ign_noise((_e3940.xy + vec2((_e3942.texel_size.w * 5.588238f))));
    r0_ = f32(_e3949);
    let _e3952 = gl_FragCoord_1;
    let _e3958 = opt;
    let _e3965 = ign_noise(((_e3952.xy + vec2<f32>(17f, 59.4f)) + vec2((_e3958.texel_size.w * 5.588238f))));
    r1_1 = f32(_e3965);
    let _e3968 = r0_;
    let _e3969 = r1_1;
    tpdf = ((_e3968 - _e3969) * 0.003921569f);
    let _e3976 = disp;
    let _e3977 = tpdf;
    let _e3981 = disp;
    disp = clamp((_e3976 + (vec3(_e3977) * step(vec3(0.00001f), _e3981))), vec3(0f), vec3(1f));
    let _e3990 = disp;
    let _e3991 = opt;
    out_color = vec4<f32>(_e3990.x, _e3990.y, _e3990.z, _e3991.modern_p.w);
    return;
}

@fragment 
fn main(@location(0) v_uv: vec2<f32>, @builtin(position) gl_FragCoord: vec4<f32>) -> FragmentOutput {
    v_uv_1 = v_uv;
    gl_FragCoord_1 = gl_FragCoord;
    main_1();
    let _e115 = out_color;
    return FragmentOutput(_e115);
}
