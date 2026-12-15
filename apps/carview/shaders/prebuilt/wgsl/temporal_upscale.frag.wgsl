diagnostic(off, derivative_uniformity);

struct TemporalPush {
    render_size: vec4<f32>,
    output_size: vec4<f32>,
    params: vec4<f32>,
}

struct FragmentOutput {
    @location(0) out_color: vec4<f32>,
}

@group(0) @binding(0) 
var curr_color_tex: texture_2d<f32>;
@group(0) @binding(16) 
var curr_color_smp: sampler;
@group(0) @binding(1) 
var history_color_tex: texture_2d<f32>;
@group(0) @binding(17) 
var history_color_smp: sampler;
@group(0) @binding(2) 
var motion_tex_tex: texture_2d<f32>;
@group(0) @binding(18) 
var motion_tex_smp: sampler;
@group(2) @binding(0) 
var<uniform> pc: TemporalPush;
var<private> v_uv_1: vec2<f32>;
var<private> out_color: vec4<f32>;

fn rgb_to_ycocg(c: vec3<f32>) -> vec3<f32> {
    var c_1: vec3<f32>;
    var y: f32;
    var co: f32;
    var cg: f32;

    c_1 = c;
    let _e18 = c_1;
    let _e22 = c_1;
    let _e27 = c_1;
    y = (((0.25f * _e18.x) + (0.5f * _e22.y)) + (0.25f * _e27.z));
    let _e33 = c_1;
    let _e37 = c_1;
    co = ((0.5f * _e33.x) - (0.5f * _e37.z));
    let _e44 = c_1;
    let _e48 = c_1;
    let _e53 = c_1;
    cg = (((-0.25f * _e44.x) + (0.5f * _e48.y)) - (0.25f * _e53.z));
    let _e58 = y;
    let _e59 = co;
    let _e60 = cg;
    return vec3<f32>(_e58, _e59, _e60);
}

fn ycocg_to_rgb(ycc: vec3<f32>) -> vec3<f32> {
    var ycc_1: vec3<f32>;
    var t: f32;

    ycc_1 = ycc;
    let _e17 = ycc_1;
    let _e19 = ycc_1;
    t = (_e17.x - _e19.z);
    let _e23 = t;
    let _e24 = ycc_1;
    let _e27 = ycc_1;
    let _e29 = ycc_1;
    let _e32 = t;
    let _e33 = ycc_1;
    return clamp(vec3<f32>((_e23 + _e24.y), (_e27.x + _e29.z), (_e32 - _e33.y)), vec3(0f), vec3(1f));
}

fn clip_aabb(aabb_min: vec3<f32>, aabb_max: vec3<f32>, hist: vec3<f32>) -> vec3<f32> {
    var aabb_min_1: vec3<f32>;
    var aabb_max_1: vec3<f32>;
    var hist_1: vec3<f32>;
    var center: vec3<f32>;
    var extents: vec3<f32>;
    var offset: vec3<f32>;
    var unit: vec3<f32>;
    var max_unit: f32;

    aabb_min_1 = aabb_min;
    aabb_max_1 = aabb_max;
    hist_1 = hist;
    let _e22 = aabb_max_1;
    let _e23 = aabb_min_1;
    center = (0.5f * (_e22 + _e23));
    let _e28 = aabb_max_1;
    let _e29 = aabb_min_1;
    extents = max((0.5f * (_e28 - _e29)), vec3(0.0001f));
    let _e36 = hist_1;
    let _e37 = center;
    offset = (_e36 - _e37);
    let _e40 = offset;
    let _e41 = extents;
    unit = abs((_e40 / _e41));
    let _e45 = unit;
    let _e47 = unit;
    let _e49 = unit;
    max_unit = max(_e45.x, max(_e47.y, _e49.z));
    let _e54 = max_unit;
    if (_e54 > 1f) {
        {
            let _e57 = center;
            let _e58 = offset;
            let _e59 = max_unit;
            return (_e57 + (_e58 / vec3(_e59)));
        }
    }
    let _e63 = hist_1;
    return _e63;
}

fn sample_catmull_rom(tex_t: texture_2d<f32>, tex_s: sampler, uv: vec2<f32>, tex_size: vec2<f32>, inv_size: vec2<f32>) -> vec3<f32> {
    var uv_1: vec2<f32>;
    var tex_size_1: vec2<f32>;
    var inv_size_1: vec2<f32>;
    var pos: vec2<f32>;
    var tc: vec2<f32>;
    var f: vec2<f32>;
    var f2_: vec2<f32>;
    var f3_: vec2<f32>;
    var w0_: vec2<f32>;
    var w1_: vec2<f32>;
    var w3_: vec2<f32>;
    var w2_: vec2<f32>;
    var s0_: vec2<f32>;
    var s1_: vec2<f32>;
    var t0_: vec2<f32>;
    var t1_: vec2<f32>;

    uv_1 = uv;
    tex_size_1 = tex_size;
    inv_size_1 = inv_size;
    let _e23 = uv_1;
    let _e24 = tex_size_1;
    pos = (_e23 * _e24);
    let _e27 = pos;
    tc = (floor((_e27 - vec2(0.5f))) + vec2(0.5f));
    let _e36 = pos;
    let _e37 = tc;
    f = (_e36 - _e37);
    let _e40 = f;
    let _e41 = f;
    f2_ = (_e40 * _e41);
    let _e44 = f2_;
    let _e45 = f;
    f3_ = (_e44 * _e45);
    let _e48 = f2_;
    let _e50 = f3_;
    let _e51 = f;
    w0_ = (_e48 - (0.5f * (_e50 + _e51)));
    let _e57 = f3_;
    let _e60 = f2_;
    w1_ = (((1.5f * _e57) - (2.5f * _e60)) + vec2(1f));
    let _e68 = f3_;
    let _e69 = f2_;
    w3_ = (0.5f * (_e68 - _e69));
    let _e74 = w0_;
    let _e77 = w1_;
    let _e79 = w3_;
    w2_ = (((vec2(1f) - _e74) - _e77) - _e79);
    let _e82 = w0_;
    let _e83 = w1_;
    s0_ = (_e82 + _e83);
    let _e86 = w2_;
    let _e87 = w3_;
    s1_ = (_e86 + _e87);
    let _e90 = tc;
    let _e94 = w1_;
    let _e95 = s0_;
    let _e101 = inv_size_1;
    t0_ = (((_e90 - vec2(1f)) + (_e94 / max(_e95, vec2(0.00001f)))) * _e101);
    let _e104 = tc;
    let _e108 = w3_;
    let _e109 = s1_;
    let _e115 = inv_size_1;
    t1_ = (((_e104 + vec2(1f)) + (_e108 / max(_e109, vec2(0.00001f)))) * _e115);
    let _e118 = t0_;
    let _e120 = t0_;
    let _e123 = textureSample(tex_t, tex_s, vec2<f32>(_e118.x, _e120.y));
    let _e125 = s0_;
    let _e128 = s0_;
    let _e131 = t1_;
    let _e133 = t0_;
    let _e136 = textureSample(tex_t, tex_s, vec2<f32>(_e131.x, _e133.y));
    let _e138 = s1_;
    let _e141 = s0_;
    let _e145 = t0_;
    let _e147 = t1_;
    let _e150 = textureSample(tex_t, tex_s, vec2<f32>(_e145.x, _e147.y));
    let _e152 = s0_;
    let _e155 = s1_;
    let _e159 = t1_;
    let _e161 = t1_;
    let _e164 = textureSample(tex_t, tex_s, vec2<f32>(_e159.x, _e161.y));
    let _e166 = s1_;
    let _e169 = s1_;
    return max((((((_e123.xyz * _e125.x) * _e128.y) + ((_e136.xyz * _e138.x) * _e141.y)) + ((_e150.xyz * _e152.x) * _e155.y)) + ((_e164.xyz * _e166.x) * _e169.y)), vec3(0f));
}

fn main_1() {
    var src_uv: vec2<f32>;
    var d: vec2<f32>;
    var c0_: vec3<f32>;
    var c0_ycc: vec3<f32>;
    var m1_: vec3<f32> = vec3(0f);
    var m2_: vec3<f32> = vec3(0f);
    var cmin9_: vec3<f32>;
    var cmax9_: vec3<f32>;
    var cmin5_: vec3<f32>;
    var cmax5_: vec3<f32>;
    var y_1: i32 = -1i;
    var x: i32;
    var local: vec3<f32>;
    var s_rgb: vec3<f32>;
    var s_ycc: vec3<f32>;
    var mu: vec3<f32>;
    var sigma: vec3<f32>;
    var nmin: vec3<f32>;
    var nmax: vec3<f32>;
    var best_vel: vec2<f32> = vec2(0f);
    var best_depth: f32 = 1000000000f;
    var max_reactive: f32 = 0f;
    var y_2: i32 = -1i;
    var x_1: i32;
    var mv: vec4<f32>;
    var hist_uv: vec2<f32>;
    var raw_hist: vec3<f32>;
    var hist_ycc: vec3<f32>;
    var chroma_sat: f32;
    var gamma: f32;
    var vmin: vec3<f32>;
    var vmax: vec3<f32>;
    var clipped_ycc: vec3<f32>;
    var clip_dist: f32;
    var diff_chroma: f32;
    var rel_luma: f32;
    var box_reject: f32;
    var chroma_reject: f32;
    var luma_reject: f32;
    var reject: f32;
    var hist_rgb: vec3<f32>;
    var motion_px: f32;
    var base_alpha: f32;
    var keep: f32;
    var alpha: f32;
    var luma_curr: f32;
    var luma_hist: f32;
    var w_curr: f32;
    var w_hist: f32;
    var resolved: vec3<f32>;

    let _e15 = v_uv_1;
    let _e16 = pc;
    src_uv = clamp((_e15 + _e16.params.xy), vec2(0f), vec2(1f));
    let _e26 = pc;
    d = _e26.render_size.zw;
    let _e30 = src_uv;
    let _e31 = textureSample(curr_color_tex, curr_color_smp, _e30);
    c0_ = _e31.xyz;
    let _e34 = pc;
    if (_e34.params.z > 0.5f) {
        {
            let _e39 = c0_;
            out_color = vec4<f32>(_e39.x, _e39.y, _e39.z, 0f);
            return;
        }
    }
    let _e45 = c0_;
    let _e46 = rgb_to_ycocg(_e45);
    c0_ycc = _e46;
    let _e54 = c0_ycc;
    cmin9_ = _e54;
    let _e56 = c0_ycc;
    cmax9_ = _e56;
    let _e58 = c0_ycc;
    cmin5_ = _e58;
    let _e60 = c0_ycc;
    cmax5_ = _e60;
    loop {
        let _e65 = y_1;
        if !((_e65 <= 1i)) {
            break;
        }
        {
            x = -1i;
            loop {
                let _e75 = x;
                if !((_e75 <= 1i)) {
                    break;
                }
                {
                    let _e82 = x;
                    let _e85 = y_1;
                    if ((_e82 == 0i) && (_e85 == 0i)) {
                        let _e89 = c0_;
                        local = _e89;
                    } else {
                        let _e90 = src_uv;
                        let _e91 = x;
                        let _e93 = y_1;
                        let _e96 = d;
                        let _e104 = textureSample(curr_color_tex, curr_color_smp, clamp((_e90 + (vec2<f32>(f32(_e91), f32(_e93)) * _e96)), vec2(0f), vec2(1f)));
                        local = _e104.xyz;
                    }
                    let _e107 = local;
                    s_rgb = _e107;
                    let _e109 = s_rgb;
                    let _e110 = rgb_to_ycocg(_e109);
                    s_ycc = _e110;
                    let _e112 = m1_;
                    let _e113 = s_ycc;
                    m1_ = (_e112 + _e113);
                    let _e115 = m2_;
                    let _e116 = s_ycc;
                    let _e117 = s_ycc;
                    m2_ = (_e115 + (_e116 * _e117));
                    let _e120 = cmin9_;
                    let _e121 = s_ycc;
                    cmin9_ = min(_e120, _e121);
                    let _e123 = cmax9_;
                    let _e124 = s_ycc;
                    cmax9_ = max(_e123, _e124);
                    let _e126 = x;
                    let _e129 = y_1;
                    if ((_e126 == 0i) || (_e129 == 0i)) {
                        {
                            let _e133 = cmin5_;
                            let _e134 = s_ycc;
                            cmin5_ = min(_e133, _e134);
                            let _e136 = cmax5_;
                            let _e137 = s_ycc;
                            cmax5_ = max(_e136, _e137);
                        }
                    }
                }
                continuing {
                    let _e79 = x;
                    x = (_e79 + 1i);
                }
            }
        }
        continuing {
            let _e69 = y_1;
            y_1 = (_e69 + 1i);
        }
    }
    let _e139 = m1_;
    mu = (_e139 * 0.11111111f);
    let _e145 = m2_;
    let _e150 = mu;
    let _e151 = mu;
    sigma = sqrt(max(((_e145 * 0.11111111f) - (_e150 * _e151)), vec3(0f)));
    let _e160 = cmin5_;
    let _e161 = cmin9_;
    nmin = (0.5f * (_e160 + _e161));
    let _e166 = cmax5_;
    let _e167 = cmax9_;
    nmax = (0.5f * (_e166 + _e167));
    loop {
        let _e181 = y_2;
        if !((_e181 <= 1i)) {
            break;
        }
        {
            x_1 = -1i;
            loop {
                let _e191 = x_1;
                if !((_e191 <= 1i)) {
                    break;
                }
                {
                    let _e198 = src_uv;
                    let _e199 = x_1;
                    let _e201 = y_2;
                    let _e204 = d;
                    let _e212 = textureSample(motion_tex_tex, motion_tex_smp, clamp((_e198 + (vec2<f32>(f32(_e199), f32(_e201)) * _e204)), vec2(0f), vec2(1f)));
                    mv = _e212;
                    let _e214 = max_reactive;
                    let _e215 = mv;
                    max_reactive = max(_e214, _e215.z);
                    let _e218 = mv;
                    let _e220 = best_depth;
                    if (_e218.w < _e220) {
                        {
                            let _e222 = mv;
                            best_depth = _e222.w;
                            let _e224 = mv;
                            best_vel = _e224.xy;
                        }
                    }
                }
                continuing {
                    let _e195 = x_1;
                    x_1 = (_e195 + 1i);
                }
            }
        }
        continuing {
            let _e185 = y_2;
            y_2 = (_e185 + 1i);
        }
    }
    let _e226 = v_uv_1;
    let _e227 = best_vel;
    hist_uv = (_e226 - _e227);
    let _e230 = hist_uv;
    let _e235 = hist_uv;
    if (any((_e230 < vec2(0f))) || any((_e235 > vec2(1f)))) {
        {
            let _e241 = c0_;
            out_color = vec4<f32>(_e241.x, _e241.y, _e241.z, 0f);
            return;
        }
    }
    let _e247 = hist_uv;
    let _e248 = pc;
    let _e251 = pc;
    let _e254 = sample_catmull_rom(history_color_tex, history_color_smp, _e247, _e248.output_size.xy, _e251.output_size.zw);
    raw_hist = _e254;
    let _e256 = raw_hist;
    let _e257 = rgb_to_ycocg(_e256);
    hist_ycc = _e257;
    let _e259 = c0_ycc;
    let _e262 = hist_ycc;
    chroma_sat = max(length(_e259.yz), length(_e262.yz));
    let _e269 = max_reactive;
    let _e272 = chroma_sat;
    gamma = mix(1.05f, 0.72f, clamp(max(_e269, smoothstep(0.08f, 0.3f, _e272)), 0f, 1f));
    let _e280 = nmin;
    let _e281 = mu;
    let _e282 = gamma;
    let _e283 = sigma;
    vmin = max(_e280, (_e281 - (_e282 * _e283)));
    let _e288 = nmax;
    let _e289 = mu;
    let _e290 = gamma;
    let _e291 = sigma;
    vmax = min(_e288, (_e289 + (_e290 * _e291)));
    let _e296 = vmin;
    let _e297 = vmax;
    let _e298 = hist_ycc;
    let _e299 = clip_aabb(_e296, _e297, _e298);
    clipped_ycc = _e299;
    let _e301 = hist_ycc;
    let _e302 = clipped_ycc;
    clip_dist = length((_e301 - _e302));
    let _e306 = hist_ycc;
    let _e308 = c0_ycc;
    diff_chroma = length((_e306.yz - _e308.yz));
    let _e313 = hist_ycc;
    let _e315 = c0_ycc;
    let _e319 = c0_ycc;
    rel_luma = (abs((_e313.x - _e315.x)) / max((_e319.x + 0.12f), 0.12f));
    let _e329 = clip_dist;
    box_reject = smoothstep(0.008f, 0.065f, _e329);
    let _e334 = diff_chroma;
    chroma_reject = smoothstep(0.025f, 0.11f, _e334);
    let _e339 = rel_luma;
    luma_reject = smoothstep(0.07f, 0.28f, _e339);
    let _e342 = box_reject;
    let _e343 = chroma_reject;
    let _e345 = luma_reject;
    let _e348 = max_reactive;
    reject = clamp(max(max(_e342, _e343), max((_e345 * 0.85f), _e348)), 0f, 1f);
    let _e355 = clipped_ycc;
    let _e356 = ycocg_to_rgb(_e355);
    hist_rgb = _e356;
    let _e358 = best_vel;
    let _e359 = pc;
    motion_px = length((_e358 * _e359.output_size.xy));
    let _e365 = pc;
    let _e369 = motion_px;
    base_alpha = mix(_e365.params.w, 0.35f, clamp((_e369 * 0.05f), 0f, 1f));
    let _e378 = reject;
    keep = (1f - _e378);
    let _e381 = base_alpha;
    let _e382 = keep;
    let _e384 = keep;
    alpha = ((_e381 * _e382) * _e384);
    let _e387 = c0_;
    luma_curr = dot(_e387, vec3<f32>(0.299f, 0.587f, 0.114f));
    let _e394 = hist_rgb;
    luma_hist = dot(_e394, vec3<f32>(0.299f, 0.587f, 0.114f));
    let _e402 = alpha;
    let _e405 = luma_curr;
    w_curr = ((1f - _e402) / (1f + _e405));
    let _e409 = alpha;
    let _e411 = luma_hist;
    w_hist = (_e409 / (1f + _e411));
    let _e415 = c0_;
    let _e416 = w_curr;
    let _e418 = hist_rgb;
    let _e419 = w_hist;
    let _e422 = w_curr;
    let _e423 = w_hist;
    resolved = (((_e415 * _e416) + (_e418 * _e419)) / vec3(max((_e422 + _e423), 0.00001f)));
    let _e430 = resolved;
    out_color = vec4<f32>(_e430.x, _e430.y, _e430.z, 0f);
    return;
}

@fragment 
fn main(@location(0) v_uv: vec2<f32>) -> FragmentOutput {
    v_uv_1 = v_uv;
    main_1();
    let _e26 = out_color;
    return FragmentOutput(_e26);
}
