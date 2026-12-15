diagnostic(off, derivative_uniformity);

struct FxaaPush {
    rcp_frame: vec4<f32>,
}

struct FragmentOutput {
    @location(0) out_color: vec4<f32>,
}

@group(0) @binding(0) 
var src_tex_tex: texture_2d<f32>;
@group(0) @binding(16) 
var src_tex_smp: sampler;
@group(2) @binding(0) 
var<uniform> pc: FxaaPush;
var<private> v_uv_1: vec2<f32>;
var<private> out_color: vec4<f32>;

fn fxaa_luma(rgb: vec3<f32>) -> f32 {
    var rgb_1: vec3<f32>;

    rgb_1 = rgb;
    let _e9 = rgb_1;
    return dot(_e9, vec3<f32>(0.299f, 0.587f, 0.114f));
}

fn smaa_color_delta(a: vec3<f32>, b: vec3<f32>) -> f32 {
    var a_1: vec3<f32>;
    var b_1: vec3<f32>;
    var d: vec3<f32>;

    a_1 = a;
    b_1 = b;
    let _e11 = a_1;
    let _e12 = b_1;
    d = abs((_e11 - _e12));
    let _e16 = d;
    let _e18 = d;
    let _e20 = d;
    return max(_e16.x, max(_e18.y, _e20.z));
}

fn smaa_edge_weight(d1_: f32, d2_: f32, c1_: f32, c2_: f32) -> f32 {
    var d1_1: f32;
    var d2_1: f32;
    var c1_1: f32;
    var c2_1: f32;
    var span: f32;
    var local: f32;
    var mid: f32;
    var local_1: f32;
    var mid_1: f32;

    d1_1 = d1_;
    d2_1 = d2_;
    c1_1 = c1_;
    c2_1 = c2_;
    let _e15 = d1_1;
    let _e16 = d2_1;
    span = max((_e15 + _e16), 1f);
    let _e21 = d1_1;
    let _e22 = d2_1;
    if (_e21 <= _e22) {
        {
            let _e24 = c1_1;
            if (_e24 < 0.5f) {
                return 0f;
            }
            let _e28 = c2_1;
            if (_e28 >= 0.5f) {
                let _e32 = span;
                local = (0.5f * _e32);
            } else {
                let _e34 = span;
                local = _e34;
            }
            let _e36 = local;
            mid = _e36;
            let _e40 = d1_1;
            let _e43 = mid;
            return clamp((0.5f * (1f - ((_e40 + 0.5f) / max(_e43, 1f)))), 0f, 0.5f);
        }
    }
    let _e52 = c2_1;
    if (_e52 < 0.5f) {
        return 0f;
    }
    let _e56 = c1_1;
    if (_e56 >= 0.5f) {
        let _e60 = span;
        local_1 = (0.5f * _e60);
    } else {
        let _e62 = span;
        local_1 = _e62;
    }
    let _e64 = local_1;
    mid_1 = _e64;
    let _e68 = d2_1;
    let _e71 = mid_1;
    return clamp((0.5f * (1f - ((_e68 + 0.5f) / max(_e71, 1f)))), 0f, 0.5f);
}

fn run_smaa_1x(uv: vec2<f32>, rcp: vec2<f32>, center: vec4<f32>) -> vec4<f32> {
    var uv_1: vec2<f32>;
    var rcp_1: vec2<f32>;
    var center_1: vec4<f32>;
    var local_2: f32;
    var thresh: f32;
    var cL: vec3<f32>;
    var cR: vec3<f32>;
    var cT: vec3<f32>;
    var cB: vec3<f32>;
    var dL: f32;
    var dR: f32;
    var dT: f32;
    var dB: f32;
    var maxD: f32;
    var localThresh: f32;
    var eH: f32;
    var eV: f32;
    var isHorz: bool;
    var local_3: f32;
    var activeDelta: f32;
    var local_4: f32;
    var local_5: f32;
    var local_6: f32;
    var sideSign: f32;
    var local_7: vec2<f32>;
    var stepDir: vec2<f32>;
    var local_8: vec2<f32>;
    var normDir: vec2<f32>;
    var searchThresh: f32;
    var distNeg: f32 = 0f;
    var distPos: f32 = 0f;
    var stopNeg: bool = false;
    var stopPos: bool = false;
    var i: i32 = 1i;
    var fi: f32;
    var pA: vec2<f32>;
    var ed: f32;
    var pB: vec2<f32>;
    var ed_1: f32;
    var endNegA: vec2<f32>;
    var endNegB: vec2<f32>;
    var crossNegSide: f32;
    var crossNegOpp: f32;
    var local_9: f32;
    var cNeg: f32;
    var endPosA: vec2<f32>;
    var endPosB: vec2<f32>;
    var crossPosSide: f32;
    var crossPosOpp: f32;
    var local_10: f32;
    var cPos: f32;
    var weight: f32;
    var cDiag1_: vec3<f32>;
    var cDiag2_: vec3<f32>;
    var dDiag1_: f32;
    var dDiag2_: f32;
    var blended: vec3<f32>;

    uv_1 = uv;
    rcp_1 = rcp;
    center_1 = center;
    let _e13 = pc;
    if (_e13.rcp_frame.w > 0f) {
        let _e18 = pc;
        local_2 = _e18.rcp_frame.w;
    } else {
        local_2 = 0.08f;
    }
    let _e23 = local_2;
    thresh = _e23;
    let _e25 = uv_1;
    let _e26 = rcp_1;
    let _e32 = textureSample(src_tex_tex, src_tex_smp, (_e25 + vec2<f32>(-(_e26.x), 0f)));
    cL = _e32.xyz;
    let _e35 = uv_1;
    let _e36 = rcp_1;
    let _e41 = textureSample(src_tex_tex, src_tex_smp, (_e35 + vec2<f32>(_e36.x, 0f)));
    cR = _e41.xyz;
    let _e44 = uv_1;
    let _e46 = rcp_1;
    let _e51 = textureSample(src_tex_tex, src_tex_smp, (_e44 + vec2<f32>(0f, -(_e46.y))));
    cT = _e51.xyz;
    let _e54 = uv_1;
    let _e56 = rcp_1;
    let _e60 = textureSample(src_tex_tex, src_tex_smp, (_e54 + vec2<f32>(0f, _e56.y)));
    cB = _e60.xyz;
    let _e63 = center_1;
    let _e65 = cL;
    let _e66 = smaa_color_delta(_e63.xyz, _e65);
    dL = _e66;
    let _e68 = center_1;
    let _e70 = cR;
    let _e71 = smaa_color_delta(_e68.xyz, _e70);
    dR = _e71;
    let _e73 = center_1;
    let _e75 = cT;
    let _e76 = smaa_color_delta(_e73.xyz, _e75);
    dT = _e76;
    let _e78 = center_1;
    let _e80 = cB;
    let _e81 = smaa_color_delta(_e78.xyz, _e80);
    dB = _e81;
    let _e83 = dL;
    let _e84 = dR;
    let _e86 = dT;
    let _e87 = dB;
    maxD = max(max(_e83, _e84), max(_e86, _e87));
    let _e91 = maxD;
    let _e92 = thresh;
    if (_e91 < _e92) {
        let _e94 = center_1;
        return _e94;
    }
    let _e95 = thresh;
    let _e97 = maxD;
    localThresh = max(_e95, (0.5f * _e97));
    let _e101 = dT;
    let _e102 = dB;
    eH = max(_e101, _e102);
    let _e105 = dL;
    let _e106 = dR;
    eV = max(_e105, _e106);
    let _e109 = eH;
    let _e110 = eV;
    isHorz = (_e109 >= _e110);
    let _e113 = isHorz;
    if _e113 {
        let _e114 = eH;
        local_3 = _e114;
    } else {
        let _e115 = eV;
        local_3 = _e115;
    }
    let _e117 = local_3;
    activeDelta = _e117;
    let _e119 = activeDelta;
    let _e120 = localThresh;
    if (_e119 < _e120) {
        let _e122 = center_1;
        return _e122;
    }
    let _e123 = isHorz;
    if _e123 {
        let _e124 = dT;
        let _e125 = dB;
        if (_e124 >= _e125) {
            local_4 = -1f;
        } else {
            local_4 = 1f;
        }
        let _e131 = local_4;
        local_6 = _e131;
    } else {
        let _e132 = dL;
        let _e133 = dR;
        if (_e132 >= _e133) {
            local_5 = -1f;
        } else {
            local_5 = 1f;
        }
        let _e139 = local_5;
        local_6 = _e139;
    }
    let _e141 = local_6;
    sideSign = _e141;
    let _e143 = isHorz;
    if _e143 {
        let _e144 = rcp_1;
        local_7 = vec2<f32>(_e144.x, 0f);
    } else {
        let _e149 = rcp_1;
        local_7 = vec2<f32>(0f, _e149.y);
    }
    let _e153 = local_7;
    stepDir = _e153;
    let _e155 = isHorz;
    if _e155 {
        let _e157 = sideSign;
        let _e158 = rcp_1;
        local_8 = vec2<f32>(0f, (_e157 * _e158.y));
    } else {
        let _e162 = sideSign;
        let _e163 = rcp_1;
        local_8 = vec2<f32>((_e162 * _e163.x), 0f);
    }
    let _e169 = local_8;
    normDir = _e169;
    let _e171 = thresh;
    let _e174 = activeDelta;
    searchThresh = max((_e171 * 0.75f), (_e174 * 0.35f));
    loop {
        let _e189 = i;
        if !((_e189 <= 16i)) {
            break;
        }
        {
            let _e196 = stopNeg;
            let _e197 = stopPos;
            if (_e196 && _e197) {
                break;
            }
            let _e199 = i;
            fi = f32(_e199);
            let _e202 = stopNeg;
            if !(_e202) {
                {
                    let _e204 = uv_1;
                    let _e205 = stepDir;
                    let _e206 = fi;
                    pA = (_e204 - (_e205 * _e206));
                    let _e210 = pA;
                    let _e211 = textureSample(src_tex_tex, src_tex_smp, _e210);
                    let _e213 = pA;
                    let _e214 = normDir;
                    let _e216 = textureSample(src_tex_tex, src_tex_smp, (_e213 + _e214));
                    let _e218 = smaa_color_delta(_e211.xyz, _e216.xyz);
                    ed = _e218;
                    let _e220 = ed;
                    let _e221 = searchThresh;
                    if (_e220 >= _e221) {
                        {
                            let _e223 = fi;
                            distNeg = _e223;
                        }
                    } else {
                        {
                            stopNeg = true;
                        }
                    }
                }
            }
            let _e225 = stopPos;
            if !(_e225) {
                {
                    let _e227 = uv_1;
                    let _e228 = stepDir;
                    let _e229 = fi;
                    pB = (_e227 + (_e228 * _e229));
                    let _e233 = pB;
                    let _e234 = textureSample(src_tex_tex, src_tex_smp, _e233);
                    let _e236 = pB;
                    let _e237 = normDir;
                    let _e239 = textureSample(src_tex_tex, src_tex_smp, (_e236 + _e237));
                    let _e241 = smaa_color_delta(_e234.xyz, _e239.xyz);
                    ed_1 = _e241;
                    let _e243 = ed_1;
                    let _e244 = searchThresh;
                    if (_e243 >= _e244) {
                        {
                            let _e246 = fi;
                            distPos = _e246;
                        }
                    } else {
                        {
                            stopPos = true;
                        }
                    }
                }
            }
        }
        continuing {
            let _e193 = i;
            i = (_e193 + 1i);
        }
    }
    let _e248 = uv_1;
    let _e249 = stepDir;
    let _e250 = distNeg;
    endNegA = (_e248 - (_e249 * (_e250 + 1f)));
    let _e256 = endNegA;
    let _e257 = normDir;
    endNegB = (_e256 + _e257);
    let _e260 = endNegA;
    let _e261 = textureSample(src_tex_tex, src_tex_smp, _e260);
    let _e263 = endNegA;
    let _e264 = stepDir;
    let _e266 = textureSample(src_tex_tex, src_tex_smp, (_e263 + _e264));
    let _e268 = smaa_color_delta(_e261.xyz, _e266.xyz);
    crossNegSide = _e268;
    let _e270 = endNegB;
    let _e271 = textureSample(src_tex_tex, src_tex_smp, _e270);
    let _e273 = endNegB;
    let _e274 = stepDir;
    let _e276 = textureSample(src_tex_tex, src_tex_smp, (_e273 + _e274));
    let _e278 = smaa_color_delta(_e271.xyz, _e276.xyz);
    crossNegOpp = _e278;
    let _e280 = crossNegSide;
    let _e281 = searchThresh;
    let _e283 = crossNegSide;
    let _e284 = crossNegOpp;
    if ((_e280 >= _e281) && (_e283 >= (_e284 * 0.85f))) {
        local_9 = 1f;
    } else {
        local_9 = 0f;
    }
    let _e292 = local_9;
    cNeg = _e292;
    let _e294 = uv_1;
    let _e295 = stepDir;
    let _e296 = distPos;
    endPosA = (_e294 + (_e295 * (_e296 + 1f)));
    let _e302 = endPosA;
    let _e303 = normDir;
    endPosB = (_e302 + _e303);
    let _e306 = endPosA;
    let _e307 = textureSample(src_tex_tex, src_tex_smp, _e306);
    let _e309 = endPosA;
    let _e310 = stepDir;
    let _e312 = textureSample(src_tex_tex, src_tex_smp, (_e309 - _e310));
    let _e314 = smaa_color_delta(_e307.xyz, _e312.xyz);
    crossPosSide = _e314;
    let _e316 = endPosB;
    let _e317 = textureSample(src_tex_tex, src_tex_smp, _e316);
    let _e319 = endPosB;
    let _e320 = stepDir;
    let _e322 = textureSample(src_tex_tex, src_tex_smp, (_e319 - _e320));
    let _e324 = smaa_color_delta(_e317.xyz, _e322.xyz);
    crossPosOpp = _e324;
    let _e326 = crossPosSide;
    let _e327 = searchThresh;
    let _e329 = crossPosSide;
    let _e330 = crossPosOpp;
    if ((_e326 >= _e327) && (_e329 >= (_e330 * 0.85f))) {
        local_10 = 1f;
    } else {
        local_10 = 0f;
    }
    let _e338 = local_10;
    cPos = _e338;
    let _e340 = distNeg;
    let _e341 = distPos;
    let _e342 = cNeg;
    let _e343 = cPos;
    let _e344 = smaa_edge_weight(_e340, _e341, _e342, _e343);
    weight = _e344;
    let _e346 = distNeg;
    let _e349 = distPos;
    let _e353 = cNeg;
    let _e357 = cPos;
    if ((((_e346 < 0.5f) && (_e349 < 0.5f)) && (_e353 > 0.5f)) && (_e357 > 0.5f)) {
        {
            let _e361 = weight;
            weight = (_e361 * 0.25f);
        }
    }
    let _e364 = weight;
    let _e367 = distNeg;
    let _e371 = distPos;
    if (((_e364 <= 0.001f) && (_e367 <= 1f)) && (_e371 <= 1f)) {
        {
            let _e375 = uv_1;
            let _e376 = stepDir;
            let _e378 = normDir;
            let _e380 = textureSample(src_tex_tex, src_tex_smp, ((_e375 + _e376) + _e378));
            cDiag1_ = _e380.xyz;
            let _e383 = uv_1;
            let _e384 = stepDir;
            let _e386 = normDir;
            let _e388 = textureSample(src_tex_tex, src_tex_smp, ((_e383 - _e384) + _e386));
            cDiag2_ = _e388.xyz;
            let _e391 = center_1;
            let _e393 = cDiag1_;
            let _e394 = smaa_color_delta(_e391.xyz, _e393);
            dDiag1_ = _e394;
            let _e396 = center_1;
            let _e398 = cDiag2_;
            let _e399 = smaa_color_delta(_e396.xyz, _e398);
            dDiag2_ = _e399;
            let _e401 = dDiag1_;
            let _e402 = dDiag2_;
            let _e404 = searchThresh;
            let _e408 = dDiag1_;
            let _e409 = dDiag2_;
            let _e411 = searchThresh;
            if ((min(_e401, _e402) < (_e404 * 0.65f)) && (max(_e408, _e409) >= _e411)) {
                {
                    weight = 0.25f;
                }
            }
        }
    }
    let _e415 = weight;
    if (_e415 <= 0.001f) {
        let _e418 = center_1;
        return _e418;
    }
    let _e419 = uv_1;
    let _e420 = normDir;
    let _e421 = weight;
    let _e424 = textureSample(src_tex_tex, src_tex_smp, (_e419 + (_e420 * _e421)));
    blended = _e424.xyz;
    let _e427 = blended;
    let _e428 = center_1;
    return vec4<f32>(_e427.x, _e427.y, _e427.z, _e428.w);
}

fn main_1() {
    var rcp_2: vec2<f32>;
    var center_2: vec4<f32>;
    var lumaM: f32;
    var lumaN: f32;
    var lumaS: f32;
    var lumaW: f32;
    var lumaE: f32;
    var rangeMin: f32;
    var rangeMax: f32;
    var range: f32;
    var local_11: f32;
    var edgeThresh: f32;
    var lumaNW: f32;
    var lumaNE: f32;
    var lumaSW: f32;
    var lumaSE: f32;
    var lumaNS: f32;
    var lumaWE: f32;
    var subpixRcpRange: f32;
    var subpixNSWE: f32;
    var edgeHorz1_: f32;
    var edgeVert1_: f32;
    var lumaNESE: f32;
    var lumaNWNE: f32;
    var edgeHorz2_: f32;
    var edgeVert2_: f32;
    var lumaNWSW: f32;
    var lumaSWSE: f32;
    var edgeHorz4_: f32;
    var edgeVert4_: f32;
    var edgeHorz3_: f32;
    var edgeVert3_: f32;
    var edgeHorz: f32;
    var edgeVert: f32;
    var subpixNWSWNESE: f32;
    var lengthSign: f32;
    var horzSpan: bool;
    var subpixA: f32;
    var subpixB: f32;
    var gradientN: f32;
    var gradientS: f32;
    var lumaNN: f32;
    var lumaSS: f32;
    var pairN: bool;
    var gradient: f32;
    var subpixC: f32;
    var posB: vec2<f32>;
    var local_12: f32;
    var local_13: f32;
    var offNP: vec2<f32>;
    var posN: vec2<f32>;
    var posP: vec2<f32>;
    var subpixD: f32;
    var lumaEndN: f32;
    var subpixE: f32;
    var lumaEndP: f32;
    var gradientScaled: f32;
    var lumaMM: f32;
    var subpixF: f32;
    var lumaMLTZero: bool;
    var doneN: bool;
    var doneP: bool;
    var kSteps: array<f32, 4> = array<f32, 4>(2f, 2f, 4f, 8f);
    var s: i32 = 0i;
    var local_14: f32;
    var dstN: f32;
    var local_15: f32;
    var dstP: f32;
    var goodSpanN: bool;
    var spanLength: f32;
    var goodSpanP: bool;
    var spanLengthRcp: f32;
    var directionN: bool;
    var dst: f32;
    var local_16: bool;
    var goodSpan: bool;
    var subpixG: f32;
    var pixelOffset: f32;
    var local_17: f32;
    var subpixH: f32;
    var local_18: f32;
    var pixelOffsetGood: f32;
    var pixelOffsetSubpix: f32;
    var posM: vec2<f32>;

    let _e7 = pc;
    rcp_2 = _e7.rcp_frame.xy;
    let _e11 = v_uv_1;
    let _e12 = textureSample(src_tex_tex, src_tex_smp, _e11);
    center_2 = _e12;
    let _e14 = pc;
    if (_e14.rcp_frame.z < 0f) {
        {
            let _e19 = v_uv_1;
            let _e20 = rcp_2;
            let _e21 = center_2;
            let _e22 = run_smaa_1x(_e19, _e20, _e21);
            out_color = _e22;
            return;
        }
    }
    let _e23 = center_2;
    let _e25 = fxaa_luma(_e23.xyz);
    lumaM = _e25;
    let _e27 = v_uv_1;
    let _e32 = textureSample(src_tex_tex, src_tex_smp, _e27, vec2<i32>(0i, -1i));
    let _e34 = fxaa_luma(_e32.xyz);
    lumaN = _e34;
    let _e36 = v_uv_1;
    let _e40 = textureSample(src_tex_tex, src_tex_smp, _e36, vec2<i32>(0i, 1i));
    let _e42 = fxaa_luma(_e40.xyz);
    lumaS = _e42;
    let _e44 = v_uv_1;
    let _e49 = textureSample(src_tex_tex, src_tex_smp, _e44, vec2<i32>(-1i, 0i));
    let _e51 = fxaa_luma(_e49.xyz);
    lumaW = _e51;
    let _e53 = v_uv_1;
    let _e57 = textureSample(src_tex_tex, src_tex_smp, _e53, vec2<i32>(1i, 0i));
    let _e59 = fxaa_luma(_e57.xyz);
    lumaE = _e59;
    let _e61 = lumaM;
    let _e62 = lumaN;
    let _e63 = lumaS;
    let _e65 = lumaW;
    let _e66 = lumaE;
    rangeMin = min(_e61, min(min(_e62, _e63), min(_e65, _e66)));
    let _e71 = lumaM;
    let _e72 = lumaN;
    let _e73 = lumaS;
    let _e75 = lumaW;
    let _e76 = lumaE;
    rangeMax = max(_e71, max(max(_e72, _e73), max(_e75, _e76)));
    let _e81 = rangeMax;
    let _e82 = rangeMin;
    range = (_e81 - _e82);
    let _e85 = pc;
    if (_e85.rcp_frame.w > 0f) {
        let _e90 = pc;
        local_11 = _e90.rcp_frame.w;
    } else {
        local_11 = 0.125f;
    }
    let _e95 = local_11;
    edgeThresh = _e95;
    let _e97 = range;
    let _e99 = rangeMax;
    let _e100 = edgeThresh;
    if (_e97 < max(0.0312f, (_e99 * _e100))) {
        {
            let _e104 = center_2;
            out_color = _e104;
            return;
        }
    }
    let _e105 = v_uv_1;
    let _e111 = textureSample(src_tex_tex, src_tex_smp, _e105, vec2<i32>(-1i, -1i));
    let _e113 = fxaa_luma(_e111.xyz);
    lumaNW = _e113;
    let _e115 = v_uv_1;
    let _e120 = textureSample(src_tex_tex, src_tex_smp, _e115, vec2<i32>(1i, -1i));
    let _e122 = fxaa_luma(_e120.xyz);
    lumaNE = _e122;
    let _e124 = v_uv_1;
    let _e129 = textureSample(src_tex_tex, src_tex_smp, _e124, vec2<i32>(-1i, 1i));
    let _e131 = fxaa_luma(_e129.xyz);
    lumaSW = _e131;
    let _e133 = v_uv_1;
    let _e137 = textureSample(src_tex_tex, src_tex_smp, _e133, vec2<i32>(1i, 1i));
    let _e139 = fxaa_luma(_e137.xyz);
    lumaSE = _e139;
    let _e141 = lumaN;
    let _e142 = lumaS;
    lumaNS = (_e141 + _e142);
    let _e145 = lumaW;
    let _e146 = lumaE;
    lumaWE = (_e145 + _e146);
    let _e150 = range;
    subpixRcpRange = (1f / _e150);
    let _e153 = lumaNS;
    let _e154 = lumaWE;
    subpixNSWE = (_e153 + _e154);
    let _e159 = lumaM;
    let _e161 = lumaNS;
    edgeHorz1_ = ((-2f * _e159) + _e161);
    let _e166 = lumaM;
    let _e168 = lumaWE;
    edgeVert1_ = ((-2f * _e166) + _e168);
    let _e171 = lumaNE;
    let _e172 = lumaSE;
    lumaNESE = (_e171 + _e172);
    let _e175 = lumaNW;
    let _e176 = lumaNE;
    lumaNWNE = (_e175 + _e176);
    let _e181 = lumaE;
    let _e183 = lumaNESE;
    edgeHorz2_ = ((-2f * _e181) + _e183);
    let _e188 = lumaN;
    let _e190 = lumaNWNE;
    edgeVert2_ = ((-2f * _e188) + _e190);
    let _e193 = lumaNW;
    let _e194 = lumaSW;
    lumaNWSW = (_e193 + _e194);
    let _e197 = lumaSW;
    let _e198 = lumaSE;
    lumaSWSE = (_e197 + _e198);
    let _e201 = edgeHorz1_;
    let _e205 = edgeHorz2_;
    edgeHorz4_ = ((abs(_e201) * 2f) + abs(_e205));
    let _e209 = edgeVert1_;
    let _e213 = edgeVert2_;
    edgeVert4_ = ((abs(_e209) * 2f) + abs(_e213));
    let _e219 = lumaW;
    let _e221 = lumaNWSW;
    edgeHorz3_ = ((-2f * _e219) + _e221);
    let _e226 = lumaS;
    let _e228 = lumaSWSE;
    edgeVert3_ = ((-2f * _e226) + _e228);
    let _e231 = edgeHorz3_;
    let _e233 = edgeHorz4_;
    edgeHorz = (abs(_e231) + _e233);
    let _e236 = edgeVert3_;
    let _e238 = edgeVert4_;
    edgeVert = (abs(_e236) + _e238);
    let _e241 = lumaNWSW;
    let _e242 = lumaNESE;
    subpixNWSWNESE = (_e241 + _e242);
    let _e245 = rcp_2;
    lengthSign = _e245.x;
    let _e248 = edgeHorz;
    let _e249 = edgeVert;
    horzSpan = (_e248 >= _e249);
    let _e252 = subpixNSWE;
    let _e255 = subpixNWSWNESE;
    subpixA = ((_e252 * 2f) + _e255);
    let _e258 = horzSpan;
    if !(_e258) {
        let _e260 = lumaW;
        lumaN = _e260;
    }
    let _e261 = horzSpan;
    if !(_e261) {
        let _e263 = lumaE;
        lumaS = _e263;
    }
    let _e264 = horzSpan;
    if _e264 {
        let _e265 = rcp_2;
        lengthSign = _e265.y;
    }
    let _e267 = subpixA;
    let _e272 = lumaM;
    subpixB = ((_e267 * 0.083333336f) - _e272);
    let _e275 = lumaN;
    let _e276 = lumaM;
    gradientN = (_e275 - _e276);
    let _e279 = lumaS;
    let _e280 = lumaM;
    gradientS = (_e279 - _e280);
    let _e283 = lumaN;
    let _e284 = lumaM;
    lumaNN = (_e283 + _e284);
    let _e287 = lumaS;
    let _e288 = lumaM;
    lumaSS = (_e287 + _e288);
    let _e291 = gradientN;
    let _e293 = gradientS;
    pairN = (abs(_e291) >= abs(_e293));
    let _e297 = gradientN;
    let _e299 = gradientS;
    gradient = max(abs(_e297), abs(_e299));
    let _e303 = pairN;
    if _e303 {
        let _e304 = lengthSign;
        lengthSign = -(_e304);
    }
    let _e306 = subpixB;
    let _e308 = subpixRcpRange;
    subpixC = clamp((abs(_e306) * _e308), 0f, 1f);
    let _e314 = v_uv_1;
    posB = _e314;
    let _e316 = horzSpan;
    if _e316 {
        let _e317 = rcp_2;
        local_12 = _e317.x;
    } else {
        local_12 = 0f;
    }
    let _e321 = local_12;
    let _e322 = horzSpan;
    if _e322 {
        local_13 = 0f;
    } else {
        let _e324 = rcp_2;
        local_13 = _e324.y;
    }
    let _e327 = local_13;
    offNP = vec2<f32>(_e321, _e327);
    let _e330 = horzSpan;
    if !(_e330) {
        let _e333 = posB;
        let _e335 = lengthSign;
        posB.x = (_e333.x + (_e335 * 0.5f));
    }
    let _e339 = horzSpan;
    if _e339 {
        let _e341 = posB;
        let _e343 = lengthSign;
        posB.y = (_e341.y + (_e343 * 0.5f));
    }
    let _e347 = posB;
    let _e348 = offNP;
    posN = (_e347 - _e348);
    let _e351 = posB;
    let _e352 = offNP;
    posP = (_e351 + _e352);
    let _e357 = subpixC;
    subpixD = ((-2f * _e357) + 3f);
    let _e362 = posN;
    let _e363 = textureSample(src_tex_tex, src_tex_smp, _e362);
    let _e365 = fxaa_luma(_e363.xyz);
    lumaEndN = _e365;
    let _e367 = subpixC;
    let _e368 = subpixC;
    subpixE = (_e367 * _e368);
    let _e371 = posP;
    let _e372 = textureSample(src_tex_tex, src_tex_smp, _e371);
    let _e374 = fxaa_luma(_e372.xyz);
    lumaEndP = _e374;
    let _e376 = pairN;
    if !(_e376) {
        let _e378 = lumaSS;
        lumaNN = _e378;
    }
    let _e379 = gradient;
    gradientScaled = (_e379 * 0.25f);
    let _e385 = lumaM;
    let _e386 = lumaNN;
    lumaMM = (_e385 - (_e386 * 0.5f));
    let _e391 = subpixD;
    let _e392 = subpixE;
    subpixF = (_e391 * _e392);
    let _e395 = lumaMM;
    lumaMLTZero = (_e395 < 0f);
    let _e399 = lumaEndN;
    let _e400 = lumaNN;
    lumaEndN = (_e399 - (_e400 * 0.5f));
    let _e404 = lumaEndP;
    let _e405 = lumaNN;
    lumaEndP = (_e404 - (_e405 * 0.5f));
    let _e409 = lumaEndN;
    let _e411 = gradientScaled;
    doneN = (abs(_e409) >= _e411);
    let _e414 = lumaEndP;
    let _e416 = gradientScaled;
    doneP = (abs(_e414) >= _e416);
    let _e419 = doneN;
    if !(_e419) {
        let _e421 = posN;
        let _e422 = offNP;
        posN = (_e421 - (_e422 * 1.5f));
    }
    let _e426 = doneP;
    if !(_e426) {
        let _e428 = posP;
        let _e429 = offNP;
        posP = (_e428 + (_e429 * 1.5f));
    }
    loop {
        let _e441 = s;
        if !((_e441 < 4i)) {
            break;
        }
        {
            let _e448 = doneN;
            let _e449 = doneP;
            if (_e448 && _e449) {
                break;
            }
            let _e451 = doneN;
            if !(_e451) {
                let _e453 = posN;
                let _e454 = textureSample(src_tex_tex, src_tex_smp, _e453);
                let _e456 = fxaa_luma(_e454.xyz);
                let _e457 = lumaNN;
                lumaEndN = (_e456 - (_e457 * 0.5f));
            }
            let _e461 = doneP;
            if !(_e461) {
                let _e463 = posP;
                let _e464 = textureSample(src_tex_tex, src_tex_smp, _e463);
                let _e466 = fxaa_luma(_e464.xyz);
                let _e467 = lumaNN;
                lumaEndP = (_e466 - (_e467 * 0.5f));
            }
            let _e471 = lumaEndN;
            let _e473 = gradientScaled;
            doneN = (abs(_e471) >= _e473);
            let _e475 = lumaEndP;
            let _e477 = gradientScaled;
            doneP = (abs(_e475) >= _e477);
            let _e479 = doneN;
            if !(_e479) {
                let _e481 = posN;
                let _e482 = offNP;
                let _e483 = s;
                let _e485 = kSteps[_e483];
                posN = (_e481 - (_e482 * _e485));
            }
            let _e488 = doneP;
            if !(_e488) {
                let _e490 = posP;
                let _e491 = offNP;
                let _e492 = s;
                let _e494 = kSteps[_e492];
                posP = (_e490 + (_e491 * _e494));
            }
        }
        continuing {
            let _e445 = s;
            s = (_e445 + 1i);
        }
    }
    let _e497 = horzSpan;
    if _e497 {
        let _e498 = v_uv_1;
        let _e500 = posN;
        local_14 = (_e498.x - _e500.x);
    } else {
        let _e503 = v_uv_1;
        let _e505 = posN;
        local_14 = (_e503.y - _e505.y);
    }
    let _e509 = local_14;
    dstN = _e509;
    let _e511 = horzSpan;
    if _e511 {
        let _e512 = posP;
        let _e514 = v_uv_1;
        local_15 = (_e512.x - _e514.x);
    } else {
        let _e517 = posP;
        let _e519 = v_uv_1;
        local_15 = (_e517.y - _e519.y);
    }
    let _e523 = local_15;
    dstP = _e523;
    let _e525 = lumaEndN;
    let _e528 = lumaMLTZero;
    goodSpanN = ((_e525 < 0f) != _e528);
    let _e531 = dstP;
    let _e532 = dstN;
    spanLength = (_e531 + _e532);
    let _e535 = lumaEndP;
    let _e538 = lumaMLTZero;
    goodSpanP = ((_e535 < 0f) != _e538);
    let _e542 = spanLength;
    spanLengthRcp = (1f / max(_e542, 0.000001f));
    let _e547 = dstN;
    let _e548 = dstP;
    directionN = (_e547 < _e548);
    let _e551 = dstN;
    let _e552 = dstP;
    dst = min(_e551, _e552);
    let _e555 = directionN;
    if _e555 {
        let _e556 = goodSpanN;
        local_16 = _e556;
    } else {
        let _e557 = goodSpanP;
        local_16 = _e557;
    }
    let _e559 = local_16;
    goodSpan = _e559;
    let _e561 = subpixF;
    let _e562 = subpixF;
    subpixG = (_e561 * _e562);
    let _e565 = dst;
    let _e566 = spanLengthRcp;
    pixelOffset = ((_e565 * -(_e566)) + 0.5f);
    let _e572 = subpixG;
    let _e573 = pc;
    if (_e573.rcp_frame.z > 0f) {
        let _e578 = pc;
        local_17 = _e578.rcp_frame.z;
    } else {
        local_17 = 0.75f;
    }
    let _e583 = local_17;
    subpixH = (_e572 * _e583);
    let _e586 = goodSpan;
    if _e586 {
        let _e587 = pixelOffset;
        local_18 = _e587;
    } else {
        local_18 = 0f;
    }
    let _e590 = local_18;
    pixelOffsetGood = _e590;
    let _e592 = pixelOffsetGood;
    let _e593 = subpixH;
    pixelOffsetSubpix = max(_e592, _e593);
    let _e596 = v_uv_1;
    posM = _e596;
    let _e598 = horzSpan;
    if !(_e598) {
        let _e601 = posM;
        let _e603 = pixelOffsetSubpix;
        let _e604 = lengthSign;
        posM.x = (_e601.x + (_e603 * _e604));
    }
    let _e607 = horzSpan;
    if _e607 {
        let _e609 = posM;
        let _e611 = pixelOffsetSubpix;
        let _e612 = lengthSign;
        posM.y = (_e609.y + (_e611 * _e612));
    }
    let _e615 = posM;
    let _e616 = textureSample(src_tex_tex, src_tex_smp, _e615);
    let _e617 = _e616.xyz;
    let _e618 = center_2;
    out_color = vec4<f32>(_e617.x, _e617.y, _e617.z, _e618.w);
    return;
}

@fragment 
fn main(@location(0) v_uv: vec2<f32>) -> FragmentOutput {
    v_uv_1 = v_uv;
    main_1();
    let _e14 = out_color;
    return FragmentOutput(_e14);
}
