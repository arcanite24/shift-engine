diagnostic(off, derivative_uniformity);

struct Frame {
    view_projection: mat4x4<f32>,
    eye: vec4<f32>,
    key_light: vec4<f32>,
    fill_light: vec4<f32>,
    options: vec4<f32>,
    tint_light: vec4<f32>,
    reflect_tint: vec4<f32>,
    transparent_view_projection: mat4x4<f32>,
    stripe: vec4<f32>,
    shadow_matrix: mat4x4<f32>,
    shadow: vec4<f32>,
    shadow_bias: vec4<f32>,
    world_fade: vec4<f32>,
    drive: vec4<f32>,
    sun_color: vec4<f32>,
    sky_color: vec4<f32>,
    ground_color: vec4<f32>,
    fog_color: vec4<f32>,
    fog_scatter: vec4<f32>,
    fog_params: vec4<f32>,
    car_light_top: vec4<f32>,
    car_light_bot: vec4<f32>,
    shadow_matrix_far: mat4x4<f32>,
    shadow_far_bias: vec4<f32>,
    env_basis_x: vec4<f32>,
    env_basis_y: vec4<f32>,
    env_basis_z: vec4<f32>,
    paint_two_tone: vec4<f32>,
    paint_finish: vec4<f32>,
    damage_dirt: vec4<f32>,
    damage_zones: vec4<f32>,
    car_sun_color: vec4<f32>,
    shadow_matrix_mid: mat4x4<f32>,
    shadow_mid_bias: vec4<f32>,
    phase_b_params: vec4<f32>,
    ambient_color: vec4<f32>,
    cockpit_mfd: vec4<f32>,
    cockpit_mfd_ext: vec4<f32>,
    damage_corners: vec4<f32>,
    paint_shader_a: vec4<f32>,
    paint_shader_b: vec4<f32>,
    paint_shader_c: vec4<f32>,
    paint_shader_d: vec4<f32>,
    region_two_tone: array<vec4<f32>, 3>,
    region_finish: array<vec4<f32>, 3>,
    rim_shader: vec4<f32>,
    rim_tint_dirt: vec4<f32>,
    dyn_light_pos: array<vec4<f32>, 6>,
    dyn_light_col: array<vec4<f32>, 6>,
    dyn_light_meta: vec4<f32>,
}

struct HeadlightBeam {
    proj: mat4x4<f32>,
    origin_range: vec4<f32>,
    dir_power: vec4<f32>,
    color: vec4<f32>,
}

struct Headlights {
    count_night: vec4<f32>,
    beams: array<HeadlightBeam, 24>,
}

struct CarInstanceGpu {
    model: mat4x4<f32>,
    stripe: vec4<f32>,
    lamp_rgb: array<vec4<f32>, 30>,
    pad: vec4<f32>,
}

struct CarInstances {
    car_instances: array<CarInstanceGpu>,
}

struct Draw {
    model: mat4x4<f32>,
    uv0_: vec4<f32>,
    uv1_: vec4<f32>,
    tint: vec4<f32>,
    params: vec4<f32>,
}

struct FragmentOutput {
    @location(0) out_color: vec4<f32>,
}

const kOpaque: u32 = 0u;
const kPaint: u32 = 1u;
const kGlass: u32 = 2u;
const kLamp: u32 = 3u;
const kInterior: u32 = 4u;
const kGauge: u32 = 5u;
const kTyre: u32 = 6u;
const kRim: u32 = 7u;
const kCaliper: u32 = 8u;
const kChrome: u32 = 9u;
const kCarbon: u32 = 10u;
const kWorld: u32 = 11u;
const kFlagSlot1_: u32 = 1u;
const kFlagMetallic: u32 = 2u;
const kFlagBlurRim: u32 = 4u;
const kFlagLivery: u32 = 8u;
const kFlagNoSlot0_: u32 = 16u;
const kFlagStripe: u32 = 32u;
const kFlagRimPaint: u32 = 32u;
const kFlagFlat: u32 = 64u;
const kFlagRaceLivery: u32 = 128u;
const kFlagGrille: u32 = 256u;
const kFlagCutout: u32 = 512u;
const kFlagCover: u32 = 1024u;
const kFlagLampEmissive: u32 = 2048u;
const kFlagMirror: u32 = 4096u;
const kFlagInstanced: u32 = 8192u;
const kFlagNormalMap: u32 = 524288u;
const kFlagNormalUv1_: u32 = 1048576u;
const kFlagDamageMap: u32 = 2097152u;
const kFlagCarbonTex: u32 = 4194304u;
const kFlagHasBlurMesh: u32 = 8388608u;
const kSunColour: vec3<f32> = vec3<f32>(0.9695f, 0.8358f, 0.584f);
const kSkyColour: vec3<f32> = vec3<f32>(0.1687f, 0.2229f, 0.2746f);
const kGroundColour: vec3<f32> = vec3<f32>(0.1788f, 0.1729f, 0.1024f);
const kSkyHorizon: vec3<f32> = vec3<f32>(0.42f, 0.56f, 0.72f);
const kSkyZenith: vec3<f32> = vec3<f32>(0.05f, 0.16f, 0.5f);
const kDirtReflect: vec3<f32> = vec3<f32>(0.5f, 0.29f, 0.15f);
const kCarShadowDisk: array<vec2<f32>, 16> = array<vec2<f32>, 16>(vec2<f32>(0.388f, 0.1607f), vec2<f32>(-0.1607f, 0.388f), vec2<f32>(-0.388f, -0.1607f), vec2<f32>(0.1607f, -0.388f), vec2<f32>(1f, 0f), vec2<f32>(0.7071f, 0.7071f), vec2<f32>(0f, 1f), vec2<f32>(-0.7071f, 0.7071f), vec2<f32>(-1f, 0f), vec2<f32>(-0.7071f, -0.7071f), vec2<f32>(0f, -1f), vec2<f32>(0.7071f, -0.7071f), vec2<f32>(0.5091f, 0.5091f), vec2<f32>(-0.5091f, 0.5091f), vec2<f32>(-0.5091f, -0.5091f), vec2<f32>(0.5091f, -0.5091f));

@id(0) override kLinearOut: bool = false;
@id(2) override kMobileFast: bool = false;
@id(3) override kCarClean: bool = false;
@id(5) override kEnableCarDetail: bool = true;
@id(6) override kEnvProbe: bool = false;
@id(8) override kThreeCascades: bool = true;
@id(9) override kEnableSsr: bool = true;
@id(10) override kCarPassMode: i32 = 0i;
@id(11) override kDriveMode: bool = false;
@id(12) override kCarDayOnly: bool = false;

@group(0) @binding(0) 
var<uniform> frame: Frame;
@group(0) @binding(1) 
var environment_tex: texture_cube<f32>;
@group(0) @binding(17) 
var environment_smp: sampler;
@group(0) @binding(2) 
var shadow_map_tex: texture_depth_2d_array;
@group(0) @binding(18) 
var shadow_map_smp: sampler_comparison;
@group(0) @binding(3) 
var headlight_cookie_tex: texture_2d<f32>;
@group(0) @binding(19) 
var headlight_cookie_smp: sampler;
@group(0) @binding(4) 
var<uniform> headlights: Headlights;
@group(0) @binding(5) 
var mirror_map_tex: texture_2d<f32>;
@group(0) @binding(21) 
var mirror_map_smp: sampler;
@group(0) @binding(6) 
var<storage> global: CarInstances;
@group(0) @binding(7) 
var static_environment_tex: texture_cube<f32>;
@group(0) @binding(23) 
var static_environment_smp: sampler;
@group(0) @binding(8) 
var shared_dirt_pattern_tex: texture_2d<f32>;
@group(0) @binding(24) 
var shared_dirt_pattern_smp: sampler;
@group(0) @binding(9) 
var shared_dirt_mask_tex: texture_2d<f32>;
@group(0) @binding(25) 
var shared_dirt_mask_smp: sampler;
@group(0) @binding(10) 
var shared_glass_crack_tex: texture_2d<f32>;
@group(0) @binding(26) 
var shared_glass_crack_smp: sampler;
@group(0) @binding(11) 
var shadow_depth_raw_tex: texture_2d_array<f32>;
@group(0) @binding(27) 
var shadow_depth_raw_smp: sampler;
@group(1) @binding(0) 
var slot0_tex: texture_2d<f32>;
@group(1) @binding(16) 
var slot0_smp: sampler;
@group(1) @binding(1) 
var slot1_tex: texture_2d<f32>;
@group(1) @binding(17) 
var slot1_smp: sampler;
@group(1) @binding(2) 
var livery_tex: texture_2d<f32>;
@group(1) @binding(18) 
var livery_smp: sampler;
@group(1) @binding(3) 
var normal_map_tex: texture_2d<f32>;
@group(1) @binding(19) 
var normal_map_smp: sampler;
@group(1) @binding(4) 
var damage_map_tex: texture_2d<f32>;
@group(1) @binding(20) 
var damage_map_smp: sampler;
@group(2) @binding(0) 
var<uniform> draw: Draw;
var<private> v_position_1: vec3<f32>;
var<private> v_normal_1: vec3<f32>;
var<private> v_uv0_1: vec2<f32>;
var<private> v_uv1_1: vec2<f32>;
var<private> v_occlusion_1: f32;
var<private> v_instance_1: u32;
var<private> v_tangent_1: vec3<f32>;
var<private> v_bitangent_1: vec3<f32>;
var<private> v_local_pos_1: vec3<f32>;
var<private> v_hub_radial_1: vec3<f32>;
var<private> out_color: vec4<f32>;
var<private> gl_FragCoord_1: vec4<f32>;

fn encode_srgb(c: vec3<f32>) -> vec3<f32> {
    var c_1: vec3<f32>;

    c_1 = c;
    let _e192 = c_1;
    c_1 = max(_e192, vec3(0f));
    let _e196 = c_1;
    let _e200 = c_1;
    let _e212 = c_1;
    return mix((_e196 * 12.92f), ((1.055f * pow(_e200, vec3(0.41666666f))) - vec3(0.055f)), step(vec3(0.0031308f), _e212));
}

fn filmic_showroom(x: vec3<f32>) -> vec3<f32> {
    var x_1: vec3<f32>;
    var A: f32 = 0.22f;
    var B: f32 = 0.3f;
    var C: f32 = 0.1f;
    var D: f32 = 0.2f;
    var E: f32 = 0.01f;
    var F: f32 = 0.3f;
    var num: vec3<f32>;
    var w: f32 = 8f;
    var den: f32;

    x_1 = x;
    let _e214 = x_1;
    let _e215 = A;
    let _e216 = x_1;
    let _e218 = C;
    let _e219 = B;
    let _e224 = D;
    let _e225 = E;
    let _e229 = x_1;
    let _e230 = A;
    let _e231 = x_1;
    let _e233 = B;
    let _e237 = D;
    let _e238 = F;
    let _e243 = E;
    let _e244 = F;
    num = ((((_e214 * ((_e215 * _e216) + vec3((_e218 * _e219)))) + vec3((_e224 * _e225))) / ((_e229 * ((_e230 * _e231) + vec3(_e233))) + vec3((_e237 * _e238)))) - vec3((_e243 / _e244)));
    let _e251 = w;
    let _e252 = A;
    let _e253 = w;
    let _e255 = C;
    let _e256 = B;
    let _e260 = D;
    let _e261 = E;
    let _e264 = w;
    let _e265 = A;
    let _e266 = w;
    let _e268 = B;
    let _e271 = D;
    let _e272 = F;
    let _e276 = E;
    let _e277 = F;
    den = ((((_e251 * ((_e252 * _e253) + (_e255 * _e256))) + (_e260 * _e261)) / ((_e264 * ((_e265 * _e266) + _e268)) + (_e271 * _e272))) - (_e276 / _e277));
    let _e281 = num;
    let _e282 = den;
    return clamp((_e281 / vec3(_e282)), vec3(0f), vec3(1f));
}

fn sanitize_hdr(c_2: vec3<f32>, hi: f32) -> vec3<f32> {
    var c_3: vec3<f32>;
    var hi_1: f32;

    c_3 = c_2;
    hi_1 = hi;
    let _e206 = c_3;
    let _e207 = c_3;
    c_3 = select(vec3(0f), _e206, (_e207 >= vec3(0f)));
    let _e214 = c_3;
    let _e215 = hi_1;
    let _e218 = c_3;
    return select(vec3(0f), min(_e214, vec3(_e215)), (_e218 < vec3(32768f)));
}

fn safe_unit(v: vec3<f32>, fallback: vec3<f32>) -> vec3<f32> {
    var v_1: vec3<f32>;
    var fallback_1: vec3<f32>;
    var l2_: f32;
    var local: vec3<f32>;

    v_1 = v;
    fallback_1 = fallback;
    let _e204 = v_1;
    let _e205 = v_1;
    l2_ = dot(_e204, _e205);
    let _e208 = l2_;
    if (_e208 > 0.00000001f) {
        let _e211 = v_1;
        let _e212 = l2_;
        local = vec3<f32>((_e211 * inverseSqrt(_e212)));
    } else {
        let _e216 = fallback_1;
        local = _e216;
    }
    let _e218 = local;
    return _e218;
}

fn safe_half_vec(a: vec3<f32>, b: vec3<f32>) -> vec3<f32> {
    var a_1: vec3<f32>;
    var b_1: vec3<f32>;
    var s: vec3<f32>;
    var l2_1: f32;
    var local_1: vec3<f32>;

    a_1 = a;
    b_1 = b;
    let _e204 = a_1;
    let _e205 = b_1;
    s = (_e204 + _e205);
    let _e208 = s;
    let _e209 = s;
    l2_1 = dot(_e208, _e209);
    let _e212 = l2_1;
    if (_e212 > 0.000001f) {
        let _e215 = s;
        let _e216 = l2_1;
        local_1 = vec3<f32>((_e215 * inverseSqrt(_e216)));
    } else {
        local_1 = vec3(0f);
    }
    let _e223 = local_1;
    return _e223;
}

fn safe_spec_pow(x_2: f32, e: f32) -> f32 {
    var x_3: f32;
    var e_1: f32;
    var xc: f32;
    var local_2: f32;

    x_3 = x_2;
    e_1 = e;
    let _e204 = x_3;
    xc = clamp(_e204, 0f, 1f);
    let _e209 = xc;
    if (_e209 > 0.0001f) {
        let _e212 = xc;
        let _e213 = e_1;
        local_2 = pow(_e212, _e213);
    } else {
        local_2 = 0f;
    }
    let _e217 = local_2;
    return _e217;
}

fn out_rgb(c_4: vec3<f32>) -> vec3<f32> {
    var c_5: vec3<f32>;

    c_5 = c_4;
    if kLinearOut {
        let _e202 = c_5;
        let _e204 = sanitize_hdr(_e202, 64f);
        return _e204;
    }
    let _e205 = c_5;
    let _e207 = sanitize_hdr(_e205, 64f);
    c_5 = _e207;
    let _e209 = frame;
    if (!(kDriveMode) && (_e209.drive.w < 0.5f)) {
        let _e215 = c_5;
        let _e218 = filmic_showroom((_e215 * 1.65f));
        let _e219 = encode_srgb(_e218);
        return _e219;
    }
    let _e220 = c_5;
    let _e221 = encode_srgb(_e220);
    return _e221;
}

fn hash21_(p: vec2<f32>) -> f32 {
    var p_1: vec2<f32>;

    p_1 = p;
    let _e208 = p_1;
    p_1 = fract((_e208 * vec2<f32>(123.34f, 456.21f)));
    let _e214 = p_1;
    let _e215 = p_1;
    let _e216 = p_1;
    p_1 = (_e214 + vec2(dot(_e215, (_e216 + vec2(45.32f)))));
    let _e223 = p_1;
    let _e225 = p_1;
    return fract((_e223.x * _e225.y));
}

fn vnoise(p_2: vec2<f32>) -> f32 {
    var p_3: vec2<f32>;
    var i: vec2<f32>;
    var f: vec2<f32>;
    var u: vec2<f32>;

    p_3 = p_2;
    let _e208 = p_3;
    i = floor(_e208);
    let _e211 = p_3;
    f = fract(_e211);
    let _e214 = f;
    let _e215 = f;
    let _e219 = f;
    u = ((_e214 * _e215) * (vec2(3f) - (2f * _e219)));
    let _e225 = i;
    let _e226 = hash21_(_e225);
    let _e227 = i;
    let _e232 = hash21_((_e227 + vec2<f32>(1f, 0f)));
    let _e233 = u;
    let _e236 = i;
    let _e241 = hash21_((_e236 + vec2<f32>(0f, 1f)));
    let _e242 = i;
    let _e247 = hash21_((_e242 + vec2<f32>(1f, 1f)));
    let _e248 = u;
    let _e251 = u;
    return mix(mix(_e226, _e232, _e233.x), mix(_e241, _e247, _e248.x), _e251.y);
}

fn fbm(p_4: vec2<f32>) -> f32 {
    var p_5: vec2<f32>;
    var v_2: f32 = 0f;
    var a_2: f32 = 0.5f;
    var i_1: i32 = 0i;

    p_5 = p_4;
    loop {
        let _e214 = i_1;
        if !((_e214 < 4i)) {
            break;
        }
        {
            let _e221 = v_2;
            let _e222 = a_2;
            let _e223 = p_5;
            let _e224 = vnoise(_e223);
            v_2 = (_e221 + (_e222 * _e224));
            let _e227 = p_5;
            p_5 = (_e227 * 2.07f);
            let _e230 = a_2;
            a_2 = (_e230 * 0.5f);
        }
        continuing {
            let _e218 = i_1;
            i_1 = (_e218 + 1i);
        }
    }
    let _e233 = v_2;
    return _e233;
}

fn hash22_(p_6: vec2<f32>) -> vec2<f32> {
    var p_7: vec2<f32>;
    var p3_: vec3<f32>;

    p_7 = p_6;
    let _e208 = p_7;
    p3_ = fract((vec3<f32>(_e208.xyx) * vec3<f32>(0.1031f, 0.103f, 0.0973f)));
    let _e218 = p3_;
    let _e219 = p3_;
    let _e220 = p3_;
    p3_ = (_e218 + vec3(dot(_e219, (_e220.yzx + vec3(33.33f)))));
    let _e228 = p3_;
    let _e230 = p3_;
    let _e233 = p3_;
    return fract(((_e228.xx + _e230.yz) * _e233.zy));
}

fn ggx_d(nh: f32, alpha: f32) -> f32 {
    var nh_1: f32;
    var alpha_1: f32;
    var nhc: f32;
    var a2_: f32;
    var denom: f32;

    nh_1 = nh;
    alpha_1 = alpha;
    let _e210 = nh_1;
    nhc = clamp(_e210, 0f, 1f);
    let _e215 = alpha_1;
    let _e216 = alpha_1;
    a2_ = (_e215 * _e216);
    let _e219 = nhc;
    let _e220 = nhc;
    let _e222 = a2_;
    denom = (((_e219 * _e220) * (_e222 - 1f)) + 1f);
    let _e229 = a2_;
    let _e231 = denom;
    let _e233 = denom;
    return min((_e229 / max(((3.1415927f * _e231) * _e233), 0.00001f)), 120f);
}

fn aniso_ggx_d(n: vec3<f32>, h: vec3<f32>, t: vec3<f32>, b_2: vec3<f32>, at: f32, ab: f32) -> f32 {
    var n_1: vec3<f32>;
    var h_1: vec3<f32>;
    var t_1: vec3<f32>;
    var b_3: vec3<f32>;
    var at_1: f32;
    var ab_1: f32;
    var th: f32;
    var bh: f32;
    var nh_2: f32;
    var a2_1: f32;
    var d: vec3<f32>;
    var d2_: f32;
    var s_1: f32;

    n_1 = n;
    h_1 = h;
    t_1 = t;
    b_3 = b_2;
    at_1 = at;
    ab_1 = ab;
    let _e218 = t_1;
    let _e219 = h_1;
    th = dot(_e218, _e219);
    let _e222 = b_3;
    let _e223 = h_1;
    bh = dot(_e222, _e223);
    let _e226 = n_1;
    let _e227 = h_1;
    nh_2 = clamp(dot(_e226, _e227), 0f, 1f);
    let _e233 = at_1;
    let _e234 = ab_1;
    a2_1 = (_e233 * _e234);
    let _e237 = ab_1;
    let _e238 = th;
    let _e240 = at_1;
    let _e241 = bh;
    let _e243 = a2_1;
    let _e244 = nh_2;
    d = vec3<f32>((_e237 * _e238), (_e240 * _e241), (_e243 * _e244));
    let _e248 = d;
    let _e249 = d;
    d2_ = dot(_e248, _e249);
    let _e252 = a2_1;
    let _e253 = d2_;
    s_1 = (_e252 / max(_e253, 0.000001f));
    let _e258 = a2_1;
    let _e259 = s_1;
    let _e261 = s_1;
    return min((((_e258 * _e259) * _e261) / 3.1415927f), 120f);
}

fn eval_multiscale_flake(local_pos: vec3<f32>, n_2: vec3<f32>, h_2: vec3<f32>, T: vec3<f32>, B_1: vec3<f32>, freq: f32, detail_on: f32) -> f32 {
    var local_pos_1: vec3<f32>;
    var n_3: vec3<f32>;
    var h_3: vec3<f32>;
    var T_1: vec3<f32>;
    var B_2: vec3<f32>;
    var freq_1: f32;
    var detail_on_1: f32;
    var an: vec3<f32>;
    var local_3: vec2<f32>;
    var local_4: vec2<f32>;
    var fuv: vec2<f32>;
    var duv: vec2<f32>;
    var fp: f32;
    var lod: f32;
    var vis: f32;
    var l0_: f32;
    var l1_: f32;
    var frac_l: f32;
    var s0_: f32;
    var s1_: f32;
    var h0_: vec2<f32>;
    var nf0_: vec3<f32>;
    var g0_: f32;
    var h1_: vec2<f32>;
    var nf1_: vec3<f32>;
    var g1_: f32;

    local_pos_1 = local_pos;
    n_3 = n_2;
    h_3 = h_2;
    T_1 = T;
    B_2 = B_1;
    freq_1 = freq;
    detail_on_1 = detail_on;
    let _e220 = n_3;
    an = abs(_e220);
    let _e223 = an;
    let _e225 = an;
    let _e228 = an;
    let _e230 = an;
    if ((_e223.y >= _e225.x) && (_e228.y >= _e230.z)) {
        let _e234 = local_pos_1;
        local_4 = _e234.xz;
    } else {
        let _e236 = an;
        let _e238 = an;
        if (_e236.x >= _e238.z) {
            let _e241 = local_pos_1;
            local_3 = _e241.zy;
        } else {
            let _e243 = local_pos_1;
            local_3 = _e243.xy;
        }
        let _e246 = local_3;
        local_4 = _e246;
    }
    let _e248 = local_4;
    fuv = _e248;
    let _e250 = fuv;
    let _e251 = dpdx(_e250);
    let _e253 = fuv;
    let _e254 = dpdy(_e253);
    duv = max(abs(_e251), abs(_e254));
    let _e258 = duv;
    let _e260 = duv;
    fp = max(_e258.x, _e260.y);
    let _e264 = fp;
    let _e265 = freq_1;
    lod = log2(max((_e264 * _e265), 1f));
    let _e274 = lod;
    vis = (1f - smoothstep(0.25f, 3.2f, _e274));
    let _e278 = vis;
    if (_e278 <= 0.002f) {
        return 0f;
    }
    let _e282 = lod;
    l0_ = floor(clamp(_e282, 0f, 3f));
    let _e288 = l0_;
    l1_ = min((_e288 + 1f), 3f);
    let _e294 = lod;
    let _e295 = l0_;
    frac_l = clamp((_e294 - _e295), 0f, 1f);
    let _e301 = freq_1;
    let _e302 = l0_;
    s0_ = (_e301 / exp2(_e302));
    let _e306 = freq_1;
    let _e307 = l1_;
    s1_ = (_e306 / exp2(_e307));
    let _e311 = fuv;
    let _e312 = s0_;
    let _e315 = hash22_(floor((_e311 * _e312)));
    h0_ = ((_e315 * 2f) - vec2(1f));
    let _e322 = n_3;
    let _e323 = T_1;
    let _e324 = h0_;
    let _e327 = B_2;
    let _e328 = h0_;
    nf0_ = normalize((_e322 + (((_e323 * _e324.x) + (_e327 * _e328.y)) * 0.22f)));
    let _e337 = nf0_;
    let _e338 = h_3;
    let _e343 = ggx_d(max(dot(_e337, _e338), 0f), 0.24f);
    g0_ = min((_e343 * 0.016f), 1.25f);
    let _e349 = detail_on_1;
    if (_e349 < 0.5f) {
        let _e352 = g0_;
        let _e353 = vis;
        return (_e352 * _e353);
    }
    let _e355 = fuv;
    let _e356 = s1_;
    let _e363 = hash22_((floor((_e355 * _e356)) + vec2<f32>(37.1f, 91.7f)));
    h1_ = ((_e363 * 2f) - vec2(1f));
    let _e370 = n_3;
    let _e371 = T_1;
    let _e372 = h1_;
    let _e375 = B_2;
    let _e376 = h1_;
    nf1_ = normalize((_e370 + (((_e371 * _e372.x) + (_e375 * _e376.y)) * 0.18f)));
    let _e385 = nf1_;
    let _e386 = h_3;
    let _e391 = ggx_d(max(dot(_e385, _e386), 0f), 0.28f);
    g1_ = min((_e391 * 0.016f), 1.15f);
    let _e397 = g0_;
    let _e398 = g1_;
    let _e399 = frac_l;
    let _e401 = vis;
    return (mix(_e397, _e398, _e399) * _e401);
}

fn blackbody_rotor_rgb(heat: f32) -> vec3<f32> {
    var heat_1: f32;
    var h_4: f32;
    var t_2: f32;
    var local_5: f32;
    var radiance: f32;
    var tint: vec3<f32>;

    heat_1 = heat;
    let _e208 = heat_1;
    h_4 = clamp(_e208, 0f, 1f);
    let _e213 = h_4;
    if (_e213 <= 0.02f) {
        return vec3(0f);
    }
    let _e218 = h_4;
    t_2 = ((_e218 - 0.02f) / 0.98f);
    let _e224 = t_2;
    let _e225 = t_2;
    if kLinearOut {
        local_5 = 11.5f;
    } else {
        local_5 = 3.2f;
    }
    let _e230 = local_5;
    radiance = ((_e224 * _e225) * _e230);
    let _e235 = t_2;
    let _e243 = t_2;
    let _e245 = t_2;
    let _e253 = t_2;
    let _e255 = t_2;
    let _e257 = t_2;
    tint = vec3<f32>(clamp((0.85f + (0.15f * _e235)), 0f, 1f), clamp((0.06f + ((0.54f * _e243) * _e245)), 0f, 1f), clamp((0.01f + (((0.22f * _e253) * _e255) * _e257)), 0f, 1f));
    let _e265 = tint;
    let _e266 = radiance;
    return (_e265 * _e266);
}

fn drive_env(dir: vec3<f32>, lod_1: f32) -> vec3<f32> {
    var dir_1: vec3<f32>;
    var lod_2: f32;
    var local_6: vec3<f32>;
    var up: vec3<f32>;
    var local_7: vec3<f32>;
    var sun: vec3<f32>;
    var rough: f32;
    var h_5: f32;
    var local_8: f32;
    var sun_vis: f32;
    var local_9: vec3<f32>;
    var sun_col: vec3<f32>;
    var local_10: vec3<f32>;
    var hor_col: vec3<f32>;
    var local_11: vec3<f32>;
    var zen_col: vec3<f32>;
    var local_12: vec3<f32>;
    var gnd_col: vec3<f32>;
    var sky: vec3<f32>;
    var toward: f32;
    var local_13: vec3<f32>;
    var haze_c: vec3<f32>;
    var edge: f32;

    dir_1 = dir;
    lod_2 = lod_1;
    let _e210 = frame;
    let _e213 = frame;
    if (dot(_e210.drive.xyz, _e213.drive.xyz) > 0.000001f) {
        let _e219 = frame;
        local_6 = normalize(_e219.drive.xyz);
    } else {
        local_6 = vec3<f32>(0f, 1f, 0f);
    }
    let _e228 = local_6;
    up = _e228;
    let _e230 = frame;
    let _e233 = frame;
    if (dot(_e230.key_light.xyz, _e233.key_light.xyz) > 0.000001f) {
        let _e239 = frame;
        local_7 = normalize(_e239.key_light.xyz);
    } else {
        local_7 = vec3<f32>(0f, 1f, 0f);
    }
    let _e248 = local_7;
    sun = _e248;
    let _e250 = lod_2;
    rough = (_e250 / 7f);
    let _e254 = dir_1;
    let _e255 = up;
    h_5 = dot(_e254, _e255);
    let _e258 = frame;
    if (_e258.sun_color.w >= 0f) {
        let _e266 = sun;
        let _e267 = up;
        local_8 = smoothstep(-0.08f, 0.14f, dot(_e266, _e267));
    } else {
        local_8 = 1f;
    }
    let _e272 = local_8;
    sun_vis = _e272;
    let _e274 = frame;
    if (_e274.sun_color.w >= 0f) {
        let _e279 = frame;
        local_9 = _e279.sun_color.xyz;
    } else {
        local_9 = kSunColour;
    }
    let _e283 = local_9;
    sun_col = _e283;
    let _e285 = frame;
    if (_e285.sun_color.w >= 0f) {
        let _e290 = frame;
        let _e295 = frame;
        local_10 = max((_e290.fog_color.xyz * 2f), (_e295.sky_color.xyz * 1.2f));
    } else {
        local_10 = kSkyHorizon;
    }
    let _e302 = local_10;
    hor_col = _e302;
    let _e304 = frame;
    if (_e304.sun_color.w >= 0f) {
        let _e309 = frame;
        local_11 = (_e309.sky_color.xyz * 0.75f);
    } else {
        local_11 = kSkyZenith;
    }
    let _e315 = local_11;
    zen_col = _e315;
    let _e317 = frame;
    if (_e317.sun_color.w >= 0f) {
        let _e322 = frame;
        local_12 = (_e322.ground_color.xyz * 1.6f);
    } else {
        local_12 = kDirtReflect;
    }
    let _e328 = local_12;
    gnd_col = _e328;
    let _e330 = hor_col;
    let _e331 = zen_col;
    let _e332 = h_5;
    sky = mix(_e330, _e331, vec3(pow(clamp(_e332, 0f, 1f), 0.55f)));
    let _e341 = dir_1;
    let _e342 = sun;
    toward = max(dot(_e341, _e342), 0f);
    let _e347 = frame;
    if (_e347.sun_color.w >= 0f) {
        let _e352 = frame;
        local_13 = _e352.fog_scatter.xyz;
    } else {
        local_13 = vec3<f32>(0.8f, 0.7f, 0.55f);
    }
    let _e360 = local_13;
    haze_c = _e360;
    let _e362 = sky;
    let _e363 = haze_c;
    let _e364 = toward;
    let _e368 = h_5;
    let _e376 = sun_vis;
    sky = mix(_e362, _e363, vec3((((pow(_e364, 6f) * (1f - clamp(_e368, 0f, 1f))) * 0.55f) * _e376)));
    let _e380 = sky;
    let _e381 = sun_col;
    let _e382 = toward;
    let _e385 = rough;
    let _e391 = rough;
    let _e394 = sun_vis;
    sky = (_e380 + (((_e381 * pow(_e382, mix(48f, 6f, _e385))) * mix(0.9f, 0.25f, _e391)) * _e394));
    let _e399 = rough;
    edge = mix(0.02f, 0.5f, _e399);
    let _e402 = gnd_col;
    let _e405 = h_5;
    let _e415 = sky;
    let _e416 = edge;
    let _e418 = edge;
    let _e419 = h_5;
    return mix((_e402 * (0.85f + (0.15f * clamp((-(_e405) * 3f), 0f, 1f)))), _e415, vec3(smoothstep(-(_e416), _e418, _e419)));
}

fn ign_shadow() -> f32 {
    var k: vec2<f32> = vec2<f32>(0.06711056f, 0.00583715f);

    let _e213 = gl_FragCoord_1;
    let _e215 = k;
    return fract((52.982918f * fract(dot(_e213.xy, _e215))));
}

fn sample_cascade_pcf(s_2: vec4<f32>, layer: f32) -> f32 {
    var s_3: vec4<f32>;
    var layer_1: f32;
    var uv: vec2<f32>;
    var t_3: f32;
    var uv0_: vec2<f32>;
    var uv1_: vec2<f32>;
    var uv2_: vec2<f32>;
    var uv3_: vec2<f32>;
    var uvc: vec2<f32>;

    s_3 = s_2;
    layer_1 = layer;
    let _e212 = s_3;
    uv = ((_e212.xy * 0.5f) + vec2(0.5f));
    let _e220 = frame;
    if (_e220.shadow.w > 1.5f) {
        {
            let _e225 = frame;
            t_3 = (_e225.shadow.y * 0.75f);
            let _e231 = uv;
            let _e232 = t_3;
            let _e234 = t_3;
            uv0_ = clamp((_e231 + vec2<f32>(-(_e232), -(_e234))), vec2(0.0005f), vec2(0.9995f));
            let _e244 = uv;
            let _e245 = t_3;
            let _e246 = t_3;
            uv1_ = clamp((_e244 + vec2<f32>(_e245, -(_e246))), vec2(0.0005f), vec2(0.9995f));
            let _e256 = uv;
            let _e257 = t_3;
            let _e259 = t_3;
            uv2_ = clamp((_e256 + vec2<f32>(-(_e257), _e259)), vec2(0.0005f), vec2(0.9995f));
            let _e268 = uv;
            let _e269 = t_3;
            let _e270 = t_3;
            uv3_ = clamp((_e268 + vec2<f32>(_e269, _e270)), vec2(0.0005f), vec2(0.9995f));
            let _e280 = uv0_;
            let _e281 = layer_1;
            let _e282 = s_3;
            let _e286 = vec4<f32>(_e280.x, _e280.y, _e281, _e282.z);
            let _e291 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e286.xy, i32(_e286.z), _e286.w);
            let _e292 = uv1_;
            let _e293 = layer_1;
            let _e294 = s_3;
            let _e298 = vec4<f32>(_e292.x, _e292.y, _e293, _e294.z);
            let _e303 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e298.xy, i32(_e298.z), _e298.w);
            let _e305 = uv2_;
            let _e306 = layer_1;
            let _e307 = s_3;
            let _e311 = vec4<f32>(_e305.x, _e305.y, _e306, _e307.z);
            let _e316 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e311.xy, i32(_e311.z), _e311.w);
            let _e318 = uv3_;
            let _e319 = layer_1;
            let _e320 = s_3;
            let _e324 = vec4<f32>(_e318.x, _e318.y, _e319, _e320.z);
            let _e329 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e324.xy, i32(_e324.z), _e324.w);
            return (0.25f * (((_e291 + _e303) + _e316) + _e329));
        }
    }
    let _e332 = uv;
    uvc = clamp(_e332, vec2(0.0005f), vec2(0.9995f));
    let _e339 = uvc;
    let _e340 = layer_1;
    let _e341 = s_3;
    let _e345 = vec4<f32>(_e339.x, _e339.y, _e340, _e341.z);
    let _e350 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e345.xy, i32(_e345.z), _e345.w);
    return _e350;
}

fn sample_cascade_car(s_4: vec4<f32>, layer_2: f32, pcss_mode: f32, cascade_scale: f32) -> f32 {
    var s_5: vec4<f32>;
    var layer_3: f32;
    var pcss_mode_1: f32;
    var cascade_scale_1: f32;
    var uv_1: vec2<f32>;
    var local_14: f32;
    var radius: f32;
    var filter_uv: f32;
    var local_15: i32;
    var taps: i32;
    var lit: f32 = 0f;
    var wsum: f32 = 0f;
    var i_2: i32 = 0i;
    var local_16: f32;
    var local_17: f32;
    var w_1: f32;
    var local_18: array<vec2<f32>, 16> = kCarShadowDisk;
    var o: vec2<f32>;
    var suv: vec2<f32>;

    s_5 = s_4;
    layer_3 = layer_2;
    pcss_mode_1 = pcss_mode;
    cascade_scale_1 = cascade_scale;
    let _e216 = pcss_mode_1;
    if (kMobileFast || (_e216 < 0.5f)) {
        let _e220 = s_5;
        let _e221 = layer_3;
        let _e222 = sample_cascade_pcf(_e220, _e221);
        return _e222;
    }
    let _e223 = s_5;
    uv_1 = ((_e223.xy * 0.5f) + vec2(0.5f));
    let _e231 = pcss_mode_1;
    if (_e231 > 1.5f) {
        local_14 = 1.85f;
    } else {
        local_14 = 1.5f;
    }
    let _e237 = local_14;
    let _e238 = cascade_scale_1;
    radius = (_e237 * _e238);
    let _e241 = frame;
    let _e244 = radius;
    filter_uv = (_e241.shadow.y * _e244);
    let _e247 = pcss_mode_1;
    if (_e247 > 1.5f) {
        local_15 = 16i;
    } else {
        local_15 = 12i;
    }
    let _e253 = local_15;
    taps = _e253;
    loop {
        let _e261 = i_2;
        let _e262 = taps;
        if !((_e261 < _e262)) {
            break;
        }
        {
            let _e268 = i_2;
            if (_e268 < 4i) {
                local_17 = 1.35f;
            } else {
                let _e272 = i_2;
                if (_e272 < 12i) {
                    local_16 = 0.85f;
                } else {
                    local_16 = 1.05f;
                }
                let _e278 = local_16;
                local_17 = _e278;
            }
            let _e280 = local_17;
            w_1 = _e280;
            let _e282 = i_2;
            let _e286 = local_18[_e282];
            let _e288 = filter_uv;
            o = (vec2<f32>(_e286) * _e288);
            let _e291 = uv_1;
            let _e292 = o;
            suv = clamp((_e291 + _e292), vec2(0.0005f), vec2(0.9995f));
            let _e300 = lit;
            let _e301 = suv;
            let _e302 = layer_3;
            let _e303 = s_5;
            let _e307 = vec4<f32>(_e301.x, _e301.y, _e302, _e303.z);
            let _e312 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e307.xy, i32(_e307.z), _e307.w);
            let _e313 = w_1;
            lit = (_e300 + (_e312 * _e313));
            let _e316 = wsum;
            let _e317 = w_1;
            wsum = (_e316 + _e317);
        }
        continuing {
            let _e265 = i_2;
            i_2 = (_e265 + 1i);
        }
    }
    let _e319 = lit;
    let _e320 = wsum;
    return (_e319 / _e320);
}

fn decode_shadow_color() -> vec3<f32> {
    var bits: u32;

    let _e208 = frame;
    bits = bitcast<u32>(_e208.shadow_bias.w);
    let _e213 = bits;
    if ((_e213 >> 24u) != 63u) {
        return vec3(1f);
    }
    let _e220 = bits;
    let _e224 = bits;
    let _e230 = bits;
    return (vec3<f32>(f32((_e220 & 255u)), f32(((_e224 >> 8u) & 255u)), f32(((_e230 >> 16u) & 255u))) * 0.003921569f);
}

fn shadow_ambient_tint(occluded: f32) -> vec3<f32> {
    var occluded_1: f32;
    var sc: vec3<f32>;
    var luma: f32;
    var local_19: vec3<f32>;
    var chroma: vec3<f32>;
    var depth: f32;

    occluded_1 = occluded;
    let _e210 = occluded_1;
    if (_e210 <= 0.001f) {
        return vec3(1f);
    }
    let _e215 = decode_shadow_color();
    sc = _e215;
    let _e217 = sc;
    luma = dot(_e217, vec3<f32>(0.2126f, 0.7152f, 0.0722f));
    let _e224 = luma;
    if (_e224 > 0.01f) {
        let _e227 = sc;
        let _e228 = luma;
        local_19 = clamp((_e227 / vec3(_e228)), vec3(0.65f), vec3(1.35f));
    } else {
        local_19 = vec3(1f);
    }
    let _e239 = local_19;
    chroma = _e239;
    let _e243 = luma;
    depth = mix(0.76f, 1f, clamp(_e243, 0f, 1f));
    let _e251 = chroma;
    let _e252 = depth;
    let _e254 = occluded_1;
    return mix(vec3(1f), (_e251 * _e252), vec3(clamp(_e254, 0f, 1f)));
}

fn sample_cascade_pcf_fast(s_6: vec4<f32>, layer_4: f32) -> f32 {
    var s_7: vec4<f32>;
    var layer_5: f32;
    var uvc_1: vec2<f32>;

    s_7 = s_6;
    layer_5 = layer_4;
    let _e212 = s_7;
    uvc_1 = clamp(((_e212.xy * 0.5f) + vec2(0.5f)), vec2(0.0005f), vec2(0.9995f));
    let _e225 = uvc_1;
    let _e226 = layer_5;
    let _e227 = s_7;
    let _e231 = vec4<f32>(_e225.x, _e225.y, _e226, _e227.z);
    let _e236 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e231.xy, i32(_e231.z), _e231.w);
    return _e236;
}

fn drive_shadow(p_8: vec3<f32>, n_4: vec3<f32>, fast_1tap: bool) -> f32 {
    var p_9: vec3<f32>;
    var n_5: vec3<f32>;
    var fast_1tap_1: bool;
    var sn_f: vec4<f32>;
    var sf_f: vec4<f32>;
    var three_c: bool;
    var local_20: f32;
    var pcss_mode_2: f32;
    var sun_dir: vec3<f32>;
    var ndl_s: f32;
    var sin_t: f32;
    var bias_dir: vec3<f32>;
    var bias_len: f32;
    var bias_unit: vec3<f32>;
    var off_n: f32;
    var off_m: f32;
    var off_f: f32;
    var sn: vec4<f32>;
    var edge_n: f32;
    var near_ok: bool;
    var local_21: f32;
    var local_22: f32;
    var lit_n: f32;
    var sm: vec4<f32>;
    var edge_m: f32;
    var mid_ok: bool;
    var local_23: f32;
    var local_24: f32;
    var lit_m: f32;
    var bn: f32;
    var sf: vec4<f32>;
    var edge_f: f32;
    var lit_f: f32 = 1f;
    var local_25: f32;
    var bm: f32;
    var sf_1: vec4<f32>;
    var edge_f_1: f32;
    var lit_f_1: f32 = 1f;
    var local_26: f32;
    var blend: f32;

    p_9 = p_8;
    n_5 = n_4;
    fast_1tap_1 = fast_1tap;
    let _e214 = frame;
    if (_e214.shadow.x < 0.5f) {
        return 1f;
    }
    if (kMobileFast && (kCarPassMode == 1i)) {
        {
            let _e223 = frame;
            let _e225 = p_9;
            let _e226 = n_5;
            let _e228 = frame;
            let _e236 = (_e225 + (vec3<f32>(_e226) * min((_e228.shadow_bias.x * 1.5f), 0.045f)));
            sn_f = (_e223.shadow_matrix * vec4<f32>(_e236.x, _e236.y, _e236.z, 1f));
            let _e244 = sn_f;
            let _e247 = sn_f;
            let _e253 = sn_f;
            let _e258 = sn_f;
            if (((max(abs(_e244.x), abs(_e247.y)) < 0.98f) && (_e253.z > 0f)) && (_e258.z < 1f)) {
                {
                    let _e263 = sn_f;
                    let _e265 = sample_cascade_pcf_fast(_e263, 0f);
                    return _e265;
                }
            }
            let _e266 = frame;
            if (_e266.shadow_far_bias.y > 0.5f) {
                {
                    let _e271 = frame;
                    let _e273 = p_9;
                    let _e274 = n_5;
                    let _e276 = frame;
                    let _e284 = (_e273 + (vec3<f32>(_e274) * min((_e276.shadow_far_bias.x * 1.5f), 0.24f)));
                    sf_f = (_e271.shadow_matrix_far * vec4<f32>(_e284.x, _e284.y, _e284.z, 1f));
                    let _e292 = sf_f;
                    let _e295 = sf_f;
                    let _e301 = sf_f;
                    let _e306 = sf_f;
                    if (((max(abs(_e292.x), abs(_e295.y)) < 0.98f) && (_e301.z > 0f)) && (_e306.z < 1f)) {
                        {
                            let _e311 = sf_f;
                            let _e313 = sample_cascade_pcf_fast(_e311, 1f);
                            return _e313;
                        }
                    }
                }
            }
            return 1f;
        }
    }
    let _e315 = frame;
    three_c = (kThreeCascades && (_e315.shadow_mid_bias.y > 0.5f));
    if kMobileFast {
        local_20 = 0f;
    } else {
        let _e323 = frame;
        local_20 = _e323.shadow_mid_bias.z;
    }
    let _e327 = local_20;
    pcss_mode_2 = _e327;
    let _e329 = frame;
    sun_dir = normalize(_e329.key_light.xyz);
    let _e334 = n_5;
    let _e335 = sun_dir;
    ndl_s = clamp(dot(_e334, _e335), 0f, 1f);
    let _e342 = ndl_s;
    let _e343 = ndl_s;
    sin_t = sqrt(max((1f - (_e342 * _e343)), 0f));
    let _e350 = n_5;
    let _e353 = sin_t;
    let _e357 = sun_dir;
    let _e361 = ndl_s;
    bias_dir = vec3<f32>(((_e350 * (0.95f + (1.35f * _e353))) + (_e357 * (0.85f + (1.25f * (1f - _e361))))));
    let _e369 = bias_dir;
    bias_len = max(length(_e369), 0.0001f);
    let _e374 = bias_dir;
    let _e375 = bias_len;
    bias_unit = (_e374 / vec3(_e375));
    let _e379 = bias_len;
    let _e380 = frame;
    off_n = min((_e379 * _e380.shadow_bias.x), 0.045f);
    let _e387 = bias_len;
    let _e388 = frame;
    off_m = min((_e387 * _e388.shadow_mid_bias.x), 0.1f);
    let _e395 = bias_len;
    let _e396 = frame;
    off_f = min((_e395 * _e396.shadow_far_bias.x), 0.24f);
    let _e403 = frame;
    let _e405 = p_9;
    let _e406 = bias_unit;
    let _e407 = off_n;
    let _e409 = (_e405 + (_e406 * _e407));
    sn = (_e403.shadow_matrix * vec4<f32>(_e409.x, _e409.y, _e409.z, 1f));
    let _e417 = sn;
    let _e420 = sn;
    edge_n = max(abs(_e417.x), abs(_e420.y));
    let _e425 = edge_n;
    let _e428 = sn;
    let _e433 = sn;
    near_ok = (((_e425 < 1f) && (_e428.z > 0f)) && (_e433.z < 1f));
    let _e439 = near_ok;
    if _e439 {
        let _e442 = fast_1tap_1;
        if ((kCarPassMode == 1i) || _e442) {
            let _e444 = sn;
            let _e446 = sample_cascade_pcf_fast(_e444, 0f);
            local_21 = _e446;
        } else {
            let _e447 = sn;
            let _e449 = pcss_mode_2;
            let _e451 = sample_cascade_car(_e447, 0f, _e449, 1f);
            local_21 = _e451;
        }
        let _e453 = local_21;
        local_22 = _e453;
    } else {
        local_22 = 1f;
    }
    let _e456 = local_22;
    lit_n = _e456;
    let _e458 = three_c;
    if (kThreeCascades && _e458) {
        {
            let _e460 = near_ok;
            let _e461 = edge_n;
            if (_e460 && (_e461 < 0.8f)) {
                let _e465 = lit_n;
                return clamp(_e465, 0f, 1f);
            }
            let _e469 = frame;
            let _e471 = p_9;
            let _e472 = bias_unit;
            let _e473 = off_m;
            let _e475 = (_e471 + (_e472 * _e473));
            sm = (_e469.shadow_matrix_mid * vec4<f32>(_e475.x, _e475.y, _e475.z, 1f));
            let _e483 = sm;
            let _e486 = sm;
            edge_m = max(abs(_e483.x), abs(_e486.y));
            let _e491 = edge_m;
            let _e494 = sm;
            let _e499 = sm;
            mid_ok = (((_e491 < 1f) && (_e494.z > 0f)) && (_e499.z < 1f));
            let _e505 = mid_ok;
            if _e505 {
                let _e506 = fast_1tap_1;
                if _e506 {
                    let _e507 = sm;
                    let _e509 = sample_cascade_pcf_fast(_e507, 1f);
                    local_23 = _e509;
                } else {
                    let _e510 = sm;
                    let _e512 = pcss_mode_2;
                    let _e514 = sample_cascade_car(_e510, 1f, _e512, 0.7f);
                    local_23 = _e514;
                }
                let _e516 = local_23;
                local_24 = _e516;
            } else {
                local_24 = 1f;
            }
            let _e519 = local_24;
            lit_m = _e519;
            let _e521 = near_ok;
            if _e521 {
                {
                    let _e524 = edge_n;
                    bn = smoothstep(0.8f, 0.98f, _e524);
                    let _e527 = lit_n;
                    let _e528 = lit_m;
                    let _e529 = bn;
                    return clamp(mix(_e527, _e528, _e529), 0f, 1f);
                }
            }
            let _e534 = mid_ok;
            let _e535 = edge_m;
            if (_e534 && (_e535 < 0.8f)) {
                let _e539 = lit_m;
                return clamp(_e539, 0f, 1f);
            }
            let _e543 = frame;
            let _e545 = p_9;
            let _e546 = bias_unit;
            let _e547 = off_f;
            let _e549 = (_e545 + (_e546 * _e547));
            sf = (_e543.shadow_matrix_far * vec4<f32>(_e549.x, _e549.y, _e549.z, 1f));
            let _e557 = sf;
            let _e560 = sf;
            edge_f = max(abs(_e557.x), abs(_e560.y));
            let _e567 = edge_f;
            let _e570 = sf;
            let _e575 = sf;
            if (((_e567 < 1f) && (_e570.z > 0f)) && (_e575.z < 1f)) {
                {
                    let _e580 = sf;
                    let _e582 = sample_cascade_pcf_fast(_e580, 2f);
                    let _e586 = edge_f;
                    lit_f = mix(_e582, 1f, smoothstep(0.84f, 1f, _e586));
                }
            }
            let _e589 = mid_ok;
            if _e589 {
                let _e592 = edge_m;
                local_25 = smoothstep(0.8f, 0.98f, _e592);
            } else {
                local_25 = 1f;
            }
            let _e596 = local_25;
            bm = _e596;
            let _e598 = lit_m;
            let _e599 = lit_f;
            let _e600 = bm;
            return clamp(mix(_e598, _e599, _e600), 0f, 1f);
        }
    }
    let _e605 = frame;
    if (_e605.shadow_far_bias.y > 0.5f) {
        {
            let _e610 = near_ok;
            let _e611 = edge_n;
            if (_e610 && (_e611 < 0.78f)) {
                let _e615 = lit_n;
                return clamp(_e615, 0f, 1f);
            }
            let _e619 = frame;
            let _e621 = p_9;
            let _e622 = bias_unit;
            let _e623 = off_f;
            let _e625 = (_e621 + (_e622 * _e623));
            sf_1 = (_e619.shadow_matrix_far * vec4<f32>(_e625.x, _e625.y, _e625.z, 1f));
            let _e633 = sf_1;
            let _e636 = sf_1;
            edge_f_1 = max(abs(_e633.x), abs(_e636.y));
            let _e643 = edge_f_1;
            let _e646 = sf_1;
            let _e651 = sf_1;
            if (((_e643 < 1f) && (_e646.z > 0f)) && (_e651.z < 1f)) {
                {
                    let _e656 = sf_1;
                    let _e658 = sample_cascade_pcf_fast(_e656, 1f);
                    let _e662 = edge_f_1;
                    lit_f_1 = mix(_e658, 1f, smoothstep(0.82f, 1f, _e662));
                }
            }
            let _e665 = near_ok;
            if _e665 {
                let _e668 = edge_n;
                local_26 = smoothstep(0.78f, 0.98f, _e668);
            } else {
                local_26 = 1f;
            }
            let _e672 = local_26;
            blend = _e672;
            let _e674 = lit_n;
            let _e675 = lit_f_1;
            let _e676 = blend;
            return clamp(mix(_e674, _e675, _e676), 0f, 1f);
        }
    }
    let _e681 = near_ok;
    if !(_e681) {
        return 1f;
    }
    let _e684 = lit_n;
    let _e688 = edge_n;
    return clamp(mix(_e684, 1f, smoothstep(0.8f, 1f, _e688)), 0f, 1f);
}

fn env(dir_2: vec3<f32>, lod_3: f32) -> vec3<f32> {
    var dir_3: vec3<f32>;
    var lod_4: f32;
    var gdir: vec3<f32>;

    dir_3 = dir_2;
    lod_4 = lod_3;
    let _e212 = frame;
    if (kDriveMode || (_e212.drive.w > 0.5f)) {
        {
            let _e224 = frame;
            if ((kMobileFast && ((kCarPassMode == 1i) || (kCarPassMode == 5i))) || (_e224.shadow_far_bias.z > 0.5f)) {
                {
                    let _e230 = dir_3;
                    let _e231 = frame;
                    let _e235 = dir_3;
                    let _e236 = frame;
                    let _e240 = dir_3;
                    let _e241 = frame;
                    gdir = vec3<f32>(dot(_e230, _e231.env_basis_x.xyz), dot(_e235, _e236.env_basis_y.xyz), dot(_e240, _e241.env_basis_z.xyz));
                    let _e247 = gdir;
                    let _e248 = lod_4;
                    let _e249 = textureSampleLevel(environment_tex, environment_smp, _e247, _e248);
                    let _e252 = sanitize_hdr(_e249.xyz, 32f);
                    return _e252;
                }
            }
            let _e253 = dir_3;
            let _e254 = lod_4;
            let _e255 = drive_env(_e253, _e254);
            let _e257 = sanitize_hdr(_e255, 32f);
            return _e257;
        }
    }
    let _e258 = dir_3;
    let _e259 = lod_4;
    let _e260 = textureSampleLevel(static_environment_tex, static_environment_smp, _e258, _e259);
    let _e262 = frame;
    let _e267 = sanitize_hdr((_e260.xyz * _e262.options.y), 32f);
    return _e267;
}

fn mfd_seg_h(p_10: vec2<f32>, c_6: vec2<f32>, hw: f32, hh: f32) -> f32 {
    var p_11: vec2<f32>;
    var c_7: vec2<f32>;
    var hw_1: f32;
    var hh_1: f32;
    var d_1: vec2<f32>;

    p_11 = p_10;
    c_7 = c_6;
    hw_1 = hw;
    hh_1 = hh;
    let _e216 = p_11;
    let _e217 = c_7;
    d_1 = abs((_e216 - _e217));
    let _e222 = hh_1;
    let _e225 = hh_1;
    let _e226 = d_1;
    let _e231 = hw_1;
    let _e234 = hw_1;
    let _e235 = d_1;
    let _e237 = d_1;
    return ((1f - smoothstep((_e222 * 0.45f), _e225, _e226.y)) * (1f - smoothstep((_e231 * 0.72f), _e234, (_e235.x + (_e237.y * 0.75f)))));
}

fn mfd_seg_v(p_12: vec2<f32>, c_8: vec2<f32>, hw_2: f32, hh_2: f32) -> f32 {
    var p_13: vec2<f32>;
    var c_9: vec2<f32>;
    var hw_3: f32;
    var hh_3: f32;
    var d_2: vec2<f32>;

    p_13 = p_12;
    c_9 = c_8;
    hw_3 = hw_2;
    hh_3 = hh_2;
    let _e216 = p_13;
    let _e217 = c_9;
    d_2 = abs((_e216 - _e217));
    let _e222 = hw_3;
    let _e225 = hw_3;
    let _e226 = d_2;
    let _e231 = hh_3;
    let _e234 = hh_3;
    let _e235 = d_2;
    let _e237 = d_2;
    return ((1f - smoothstep((_e222 * 0.45f), _e225, _e226.x)) * (1f - smoothstep((_e231 * 0.72f), _e234, (_e235.y + (_e237.x * 0.75f)))));
}

fn mfd_digit(p_14: vec2<f32>, digit: i32) -> f32 {
    var p_15: vec2<f32>;
    var digit_1: i32;
    var kMask: array<i32, 12> = array<i32, 12>(63i, 6i, 91i, 79i, 102i, 109i, 125i, 7i, 127i, 111i, 55i, 80i);
    var m: i32;
    var v_3: f32 = 0f;

    p_15 = p_14;
    digit_1 = digit;
    let _e226 = digit_1;
    let _e231 = kMask[clamp(_e226, 0i, 11i)];
    m = _e231;
    let _e235 = m;
    if ((_e235 & 1i) != 0i) {
        let _e240 = v_3;
        let _e241 = p_15;
        let _e247 = mfd_seg_h(_e241, vec2<f32>(0.5f, 0.88f), 0.34f, 0.075f);
        v_3 = max(_e240, _e247);
    }
    let _e249 = m;
    if ((_e249 & 2i) != 0i) {
        let _e254 = v_3;
        let _e255 = p_15;
        let _e261 = mfd_seg_v(_e255, vec2<f32>(0.84f, 0.69f), 0.09f, 0.21f);
        v_3 = max(_e254, _e261);
    }
    let _e263 = m;
    if ((_e263 & 4i) != 0i) {
        let _e268 = v_3;
        let _e269 = p_15;
        let _e275 = mfd_seg_v(_e269, vec2<f32>(0.84f, 0.31f), 0.09f, 0.21f);
        v_3 = max(_e268, _e275);
    }
    let _e277 = m;
    if ((_e277 & 8i) != 0i) {
        let _e282 = v_3;
        let _e283 = p_15;
        let _e289 = mfd_seg_h(_e283, vec2<f32>(0.5f, 0.12f), 0.34f, 0.075f);
        v_3 = max(_e282, _e289);
    }
    let _e291 = m;
    if ((_e291 & 16i) != 0i) {
        let _e296 = v_3;
        let _e297 = p_15;
        let _e303 = mfd_seg_v(_e297, vec2<f32>(0.16f, 0.31f), 0.09f, 0.21f);
        v_3 = max(_e296, _e303);
    }
    let _e305 = m;
    if ((_e305 & 32i) != 0i) {
        let _e310 = v_3;
        let _e311 = p_15;
        let _e317 = mfd_seg_v(_e311, vec2<f32>(0.16f, 0.69f), 0.09f, 0.21f);
        v_3 = max(_e310, _e317);
    }
    let _e319 = m;
    if ((_e319 & 64i) != 0i) {
        let _e324 = v_3;
        let _e325 = p_15;
        let _e331 = mfd_seg_h(_e325, vec2<f32>(0.5f, 0.5f), 0.34f, 0.075f);
        v_3 = max(_e324, _e331);
    }
    let _e333 = v_3;
    return _e333;
}

fn eval_cockpit_mfd(muv: vec2<f32>) -> vec3<f32> {
    var muv_1: vec2<f32>;
    var spd_n: f32;
    var rpm_n: f32;
    var fuel_n: f32;
    var boost_n: f32;
    var mfd_flags: u32;
    var has_live: bool;
    var is_metric: bool;
    var warn_abs: bool;
    var warn_tcs: bool;
    var warn_hb: bool;
    var ind_highbeam: bool;
    var ind_turn_l: bool;
    var ind_turn_r: bool;
    var shift_led: bool;
    var dc: vec2<f32>;
    var bg_glow: f32;
    var scan: f32;
    var col: vec3<f32>;
    var bx: f32;
    var by: f32;
    var frame_line: f32;
    var div_top: f32;
    var div_bot: f32;
    var ap: vec2<f32>;
    var tri: f32;
    var local_27: vec3<f32>;
    var ap_1: vec2<f32>;
    var tri_1: f32;
    var local_28: vec3<f32>;
    var tx: f32;
    var seg_f: f32;
    var seg_idx: f32;
    var seg_loc: f32;
    var in_seg: f32;
    var seg_t: f32;
    var seg_h: f32;
    var ty: f32;
    var lit_1: bool;
    var local_29: vec3<f32>;
    var local_30: vec3<f32>;
    var seg_col: vec3<f32>;
    var pulse: f32;
    var local_31: vec3<f32>;
    var local_32: i32;
    var spd_val: i32;
    var d_h: i32;
    var d_t: i32;
    var d_o: i32;
    var ly: f32;
    var dig: f32 = 0f;
    var ghost: f32 = 0f;
    var dp: vec2<f32>;
    var dp_1: vec2<f32>;
    var dp_2: vec2<f32>;
    var local_33: vec3<f32>;
    var gp: vec2<f32>;
    var g_box: f32;
    var local_34: vec3<f32>;
    var box_col: vec3<f32>;
    var local_35: i32;
    var raw_gear: i32;
    var local_36: i32;
    var local_37: i32;
    var gear_glyph: i32;
    var dp_3: vec2<f32>;
    var gd: f32;
    var local_38: vec3<f32>;
    var gcol: vec3<f32>;
    var fx: f32;
    var local_39: vec3<f32>;
    var px: f32;
    var bar: f32;
    var local_40: vec3<f32>;
    var local_41: vec3<f32>;
    var local_42: vec3<f32>;
    var local_43: vec3<f32>;
    var local_44: vec3<f32>;

    muv_1 = muv;
    let _e210 = frame;
    spd_n = clamp(_e210.cockpit_mfd.x, 0f, 1f);
    let _e217 = frame;
    rpm_n = clamp(_e217.cockpit_mfd.y, 0.08f, 1f);
    let _e224 = frame;
    fuel_n = clamp(_e224.cockpit_mfd.z, 0.05f, 1f);
    let _e231 = frame;
    boost_n = clamp(_e231.cockpit_mfd.w, 0f, 1f);
    let _e238 = frame;
    mfd_flags = u32((max(_e238.cockpit_mfd_ext.z, 0f) + 0.5f));
    let _e247 = mfd_flags;
    has_live = ((_e247 & 256u) != 0u);
    let _e253 = has_live;
    let _e255 = mfd_flags;
    is_metric = (!(_e253) || ((_e255 & 1u) != 0u));
    let _e262 = mfd_flags;
    warn_abs = ((_e262 & 2u) != 0u);
    let _e268 = mfd_flags;
    warn_tcs = ((_e268 & 4u) != 0u);
    let _e274 = mfd_flags;
    warn_hb = ((_e274 & 8u) != 0u);
    let _e280 = mfd_flags;
    ind_highbeam = ((_e280 & 16u) != 0u);
    let _e286 = mfd_flags;
    ind_turn_l = ((_e286 & 32u) != 0u);
    let _e292 = mfd_flags;
    ind_turn_r = ((_e292 & 64u) != 0u);
    let _e298 = mfd_flags;
    shift_led = ((_e298 & 128u) != 0u);
    let _e304 = muv_1;
    dc = (_e304 - vec2(0.5f));
    let _e309 = dc;
    let _e314 = dc;
    bg_glow = exp((-(dot((_e309 * vec2<f32>(1.4f, 2f)), (_e314 * vec2<f32>(1.4f, 2f)))) * 2.2f));
    let _e327 = muv_1;
    scan = (0.92f + (0.08f * sin((_e327.y * 140f))));
    let _e343 = bg_glow;
    let _e346 = scan;
    col = (mix(vec3<f32>(0.012f, 0.02f, 0.034f), vec3<f32>(0.032f, 0.068f, 0.115f), vec3(_e343)) * _e346);
    let _e349 = muv_1;
    let _e352 = muv_1;
    bx = min(_e349.x, (1f - _e352.x));
    let _e357 = muv_1;
    let _e360 = muv_1;
    by = min(_e357.y, (1f - _e360.y));
    let _e368 = bx;
    let _e369 = by;
    let _e374 = bx;
    let _e375 = by;
    frame_line = ((1f - smoothstep(0.012f, 0.028f, min(_e368, _e369))) * step(0.006f, min(_e374, _e375)));
    let _e380 = col;
    let _e385 = frame_line;
    col = (_e380 + ((vec3<f32>(0.1f, 0.34f, 0.52f) * _e385) * 0.65f));
    let _e393 = muv_1;
    let _e401 = muv_1;
    let _e405 = muv_1;
    div_top = (((1f - smoothstep(0.004f, 0.014f, abs((_e393.y - 0.72f)))) * step(0.05f, _e401.x)) * step(_e405.x, 0.95f));
    let _e414 = muv_1;
    let _e422 = muv_1;
    let _e426 = muv_1;
    div_bot = (((1f - smoothstep(0.004f, 0.014f, abs((_e414.y - 0.24f)))) * step(0.05f, _e422.x)) * step(_e426.x, 0.95f));
    let _e432 = col;
    let _e437 = div_top;
    let _e438 = div_bot;
    col = (_e432 + ((vec3<f32>(0.12f, 0.32f, 0.46f) * max(_e437, _e438)) * 0.55f));
    let _e444 = muv_1;
    let _e448 = muv_1;
    if ((_e444.y > 0.76f) && (_e448.y < 0.91f)) {
        {
            let _e453 = muv_1;
            let _e457 = muv_1;
            if ((_e453.x > 0.04f) && (_e457.x < 0.11f)) {
                {
                    let _e462 = muv_1;
                    let _e468 = muv_1;
                    ap = vec2<f32>(((_e462.x - 0.04f) / 0.07f), ((_e468.y - 0.76f) / 0.15f));
                    let _e476 = ap;
                    let _e483 = ap;
                    tri = step((abs((_e476.y - 0.5f)) * 1.4f), _e483.x);
                    let _e487 = col;
                    let _e488 = ind_turn_l;
                    if _e488 {
                        let _e493 = tri;
                        local_27 = ((vec3<f32>(0.12f, 1.15f, 0.26f) * _e493) * 1.1f);
                    } else {
                        let _e501 = tri;
                        local_27 = (vec3<f32>(0.02f, 0.05f, 0.03f) * _e501);
                    }
                    let _e504 = local_27;
                    col = (_e487 + _e504);
                }
            } else {
                let _e506 = muv_1;
                let _e510 = muv_1;
                if ((_e506.x > 0.89f) && (_e510.x < 0.96f)) {
                    {
                        let _e515 = muv_1;
                        let _e521 = muv_1;
                        ap_1 = vec2<f32>(((_e515.x - 0.89f) / 0.07f), ((_e521.y - 0.76f) / 0.15f));
                        let _e529 = ap_1;
                        let _e537 = ap_1;
                        tri_1 = step((abs((_e529.y - 0.5f)) * 1.4f), (1f - _e537.x));
                        let _e542 = col;
                        let _e543 = ind_turn_r;
                        if _e543 {
                            let _e548 = tri_1;
                            local_28 = ((vec3<f32>(0.12f, 1.15f, 0.26f) * _e548) * 1.1f);
                        } else {
                            let _e556 = tri_1;
                            local_28 = (vec3<f32>(0.02f, 0.05f, 0.03f) * _e556);
                        }
                        let _e559 = local_28;
                        col = (_e542 + _e559);
                    }
                } else {
                    let _e561 = muv_1;
                    let _e565 = muv_1;
                    if ((_e561.x > 0.12f) && (_e565.x < 0.88f)) {
                        {
                            let _e570 = muv_1;
                            tx = ((_e570.x - 0.12f) / 0.76f);
                            let _e577 = tx;
                            seg_f = (_e577 * 16f);
                            let _e581 = seg_f;
                            seg_idx = floor(_e581);
                            let _e584 = seg_f;
                            seg_loc = fract(_e584);
                            let _e588 = seg_loc;
                            let _e590 = seg_loc;
                            in_seg = (step(0.12f, _e588) * step(_e590, 0.88f));
                            let _e595 = seg_idx;
                            seg_t = ((_e595 + 0.5f) / 16f);
                            let _e603 = seg_t;
                            seg_h = mix(0.38f, 1f, _e603);
                            let _e606 = muv_1;
                            ty = ((_e606.y - 0.76f) / 0.15f);
                            let _e613 = in_seg;
                            let _e616 = ty;
                            let _e620 = ty;
                            let _e621 = seg_h;
                            if (((_e613 > 0.5f) && (_e616 >= 0f)) && (_e620 <= _e621)) {
                                {
                                    let _e624 = seg_t;
                                    let _e625 = rpm_n;
                                    lit_1 = (_e624 <= max(_e625, 0.12f));
                                    let _e630 = seg_t;
                                    if (_e630 > 0.84f) {
                                        local_30 = vec3<f32>(1.15f, 0.14f, 0.08f);
                                    } else {
                                        let _e637 = seg_t;
                                        if (_e637 > 0.68f) {
                                            local_29 = vec3<f32>(1.05f, 0.58f, 0.06f);
                                        } else {
                                            local_29 = vec3<f32>(0.24f, 0.86f, 1.08f);
                                        }
                                        let _e649 = local_29;
                                        local_30 = _e649;
                                    }
                                    let _e651 = local_30;
                                    seg_col = _e651;
                                    let _e653 = shift_led;
                                    if _e653 {
                                        {
                                            let _e656 = frame;
                                            pulse = (0.65f + (0.35f * sin((_e656.env_basis_x.w * 28f))));
                                            let _e665 = seg_col;
                                            let _e671 = pulse;
                                            seg_col = mix(_e665, vec3<f32>(1.25f, 0.12f, 0.1f), vec3((0.75f * _e671)));
                                            lit_1 = true;
                                        }
                                    }
                                    let _e676 = col;
                                    let _e677 = lit_1;
                                    if _e677 {
                                        let _e678 = seg_col;
                                        local_31 = (_e678 * 0.95f);
                                    } else {
                                        local_31 = vec3<f32>(0.04f, 0.08f, 0.11f);
                                    }
                                    let _e686 = local_31;
                                    col = (_e676 + _e686);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    let _e688 = has_live;
    if _e688 {
        let _e689 = frame;
        local_32 = i32(clamp(floor((_e689.cockpit_mfd_ext.y + 0.5f)), 0f, 499f));
    } else {
        let _e699 = spd_n;
        local_32 = i32(clamp(floor(((_e699 * 260f) + 0.5f)), 0f, 499f));
    }
    let _e710 = local_32;
    spd_val = _e710;
    let _e712 = spd_val;
    d_h = ((_e712 / 100i) % 10i);
    let _e718 = spd_val;
    d_t = ((_e718 / 10i) % 10i);
    let _e724 = spd_val;
    d_o = (_e724 % 10i);
    let _e728 = muv_1;
    let _e732 = muv_1;
    let _e737 = muv_1;
    let _e742 = muv_1;
    if ((((_e728.y > 0.28f) && (_e732.y < 0.68f)) && (_e737.x > 0.08f)) && (_e742.x < 0.65f)) {
        {
            let _e747 = muv_1;
            ly = ((_e747.y - 0.32f) / 0.34f);
            let _e754 = ly;
            let _e757 = ly;
            if ((_e754 >= 0f) && (_e757 <= 1f)) {
                {
                    let _e765 = muv_1;
                    let _e769 = muv_1;
                    if ((_e765.x >= 0.1f) && (_e769.x <= 0.26f)) {
                        {
                            let _e774 = muv_1;
                            let _e780 = ly;
                            dp = vec2<f32>(((_e774.x - 0.1f) / 0.16f), _e780);
                            let _e783 = dp;
                            let _e785 = mfd_digit(_e783, 8i);
                            ghost = _e785;
                            let _e786 = d_h;
                            if (_e786 > 0i) {
                                let _e789 = dp;
                                let _e790 = d_h;
                                let _e791 = mfd_digit(_e789, _e790);
                                dig = _e791;
                            }
                        }
                    } else {
                        let _e792 = muv_1;
                        let _e796 = muv_1;
                        if ((_e792.x >= 0.28f) && (_e796.x <= 0.44f)) {
                            {
                                let _e801 = muv_1;
                                let _e807 = ly;
                                dp_1 = vec2<f32>(((_e801.x - 0.28f) / 0.16f), _e807);
                                let _e810 = dp_1;
                                let _e812 = mfd_digit(_e810, 8i);
                                ghost = _e812;
                                let _e813 = d_h;
                                let _e816 = d_t;
                                if ((_e813 > 0i) || (_e816 > 0i)) {
                                    let _e820 = dp_1;
                                    let _e821 = d_t;
                                    let _e822 = mfd_digit(_e820, _e821);
                                    dig = _e822;
                                }
                            }
                        } else {
                            let _e823 = muv_1;
                            let _e827 = muv_1;
                            if ((_e823.x >= 0.46f) && (_e827.x <= 0.62f)) {
                                {
                                    let _e832 = muv_1;
                                    let _e838 = ly;
                                    dp_2 = vec2<f32>(((_e832.x - 0.46f) / 0.16f), _e838);
                                    let _e841 = dp_2;
                                    let _e843 = mfd_digit(_e841, 8i);
                                    ghost = _e843;
                                    let _e844 = dp_2;
                                    let _e845 = d_o;
                                    let _e846 = mfd_digit(_e844, _e845);
                                    dig = _e846;
                                }
                            }
                        }
                    }
                    let _e847 = col;
                    let _e852 = ghost;
                    col = (_e847 + (vec3<f32>(0.025f, 0.05f, 0.07f) * _e852));
                    let _e855 = col;
                    let _e860 = dig;
                    col = (_e855 + ((vec3<f32>(0.76f, 0.94f, 1.05f) * _e860) * 1.15f));
                }
            } else {
                let _e865 = muv_1;
                let _e869 = muv_1;
                let _e874 = muv_1;
                let _e879 = muv_1;
                if ((((_e865.y > 0.285f) && (_e869.y < 0.312f)) && (_e874.x >= 0.44f)) && (_e879.x <= 0.62f)) {
                    {
                        let _e884 = col;
                        let _e885 = is_metric;
                        if _e885 {
                            local_33 = vec3<f32>(0.16499999f, 0.54f, 0.7125f);
                        } else {
                            local_33 = vec3<f32>(0.7125f, 0.555f, 0.27f);
                        }
                        let _e907 = local_33;
                        col = (_e884 + _e907);
                    }
                }
            }
        }
    }
    let _e909 = muv_1;
    let _e913 = muv_1;
    let _e918 = muv_1;
    let _e923 = muv_1;
    if ((((_e909.y > 0.28f) && (_e913.y < 0.68f)) && (_e918.x > 0.7f)) && (_e923.x < 0.92f)) {
        {
            let _e928 = muv_1;
            let _e934 = muv_1;
            gp = vec2<f32>(((_e928.x - 0.7f) / 0.22f), ((_e934.y - 0.28f) / 0.4f));
            let _e945 = gp;
            let _e948 = gp;
            let _e952 = gp;
            let _e955 = gp;
            g_box = (1f - smoothstep(0.04f, 0.09f, min(min(_e945.x, (1f - _e948.x)), min(_e952.y, (1f - _e955.y)))));
            let _e963 = shift_led;
            if _e963 {
                local_34 = vec3<f32>(1.15f, 0.12f, 0.08f);
            } else {
                local_34 = vec3<f32>(0.85f, 0.2f, 0.08f);
            }
            let _e973 = local_34;
            box_col = _e973;
            let _e975 = col;
            let _e976 = box_col;
            let _e977 = g_box;
            col = (_e975 + ((_e976 * _e977) * 0.55f));
            let _e982 = has_live;
            if _e982 {
                let _e983 = frame;
                local_35 = i32(round(_e983.cockpit_mfd_ext.x));
            } else {
                local_35 = 0i;
            }
            let _e990 = local_35;
            raw_gear = _e990;
            let _e992 = raw_gear;
            if (_e992 < 0i) {
                local_37 = 11i;
            } else {
                let _e996 = raw_gear;
                if (_e996 == 0i) {
                    local_36 = 10i;
                } else {
                    let _e1000 = raw_gear;
                    local_36 = clamp(_e1000, 1i, 9i);
                }
                let _e1005 = local_36;
                local_37 = _e1005;
            }
            let _e1007 = local_37;
            gear_glyph = _e1007;
            let _e1009 = gp;
            dp_3 = clamp(((_e1009 - vec2<f32>(0.16f, 0.12f)) / vec2<f32>(0.68f, 0.76f)), vec2(0f), vec2(1f));
            let _e1024 = gp;
            let _e1028 = gp;
            let _e1033 = gp;
            let _e1038 = gp;
            if ((((_e1024.x > 0.16f) && (_e1028.x < 0.84f)) && (_e1033.y > 0.12f)) && (_e1038.y < 0.88f)) {
                {
                    let _e1043 = dp_3;
                    let _e1044 = gear_glyph;
                    let _e1045 = mfd_digit(_e1043, _e1044);
                    gd = _e1045;
                    let _e1047 = raw_gear;
                    if (_e1047 < 0i) {
                        local_38 = vec3<f32>(1.1f, 0.82f, 0.18f);
                    } else {
                        local_38 = vec3<f32>(1.15f, 0.34f, 0.1f);
                    }
                    let _e1059 = local_38;
                    gcol = _e1059;
                    let _e1061 = col;
                    let _e1062 = gcol;
                    let _e1063 = gd;
                    col = (_e1061 + ((_e1062 * _e1063) * 1.25f));
                }
            }
        }
    }
    let _e1068 = muv_1;
    let _e1072 = muv_1;
    if ((_e1068.y > 0.13f) && (_e1072.y < 0.2f)) {
        {
            let _e1077 = muv_1;
            let _e1081 = muv_1;
            if ((_e1077.x > 0.08f) && (_e1081.x < 0.46f)) {
                {
                    let _e1086 = muv_1;
                    fx = ((_e1086.x - 0.08f) / 0.38f);
                    let _e1093 = col;
                    let _e1094 = fx;
                    let _e1095 = fuel_n;
                    if (_e1094 <= _e1095) {
                        local_39 = vec3<f32>(0.135f, 0.585f, 0.315f);
                    } else {
                        local_39 = vec3<f32>(0.03f, 0.06f, 0.08f);
                    }
                    let _e1112 = local_39;
                    col = (_e1093 + _e1112);
                }
            } else {
                let _e1114 = muv_1;
                let _e1118 = muv_1;
                if ((_e1114.x > 0.54f) && (_e1118.x < 0.92f)) {
                    {
                        let _e1123 = muv_1;
                        px = ((_e1123.x - 0.54f) / 0.38f);
                        let _e1130 = boost_n;
                        let _e1131 = rpm_n;
                        bar = max(_e1130, (_e1131 * 0.75f));
                        let _e1136 = col;
                        let _e1137 = px;
                        let _e1138 = bar;
                        if (_e1137 <= _e1138) {
                            local_40 = vec3<f32>(0.78400004f, 0.49600002f, 0.112f);
                        } else {
                            local_40 = vec3<f32>(0.03f, 0.06f, 0.08f);
                        }
                        let _e1155 = local_40;
                        col = (_e1136 + _e1155);
                    }
                }
            }
        }
    } else {
        let _e1157 = muv_1;
        let _e1161 = muv_1;
        if ((_e1157.y > 0.05f) && (_e1161.y < 0.11f)) {
            {
                let _e1166 = muv_1;
                let _e1170 = muv_1;
                if ((_e1166.x > 0.1f) && (_e1170.x < 0.26f)) {
                    {
                        let _e1175 = col;
                        let _e1176 = warn_abs;
                        if _e1176 {
                            local_41 = vec3<f32>(1.0925f, 0.684f, 0.076f);
                        } else {
                            local_41 = vec3<f32>(0.03f, 0.04f, 0.05f);
                        }
                        let _e1192 = local_41;
                        col = (_e1175 + _e1192);
                    }
                } else {
                    let _e1194 = muv_1;
                    let _e1198 = muv_1;
                    if ((_e1194.x > 0.32f) && (_e1198.x < 0.48f)) {
                        {
                            let _e1203 = col;
                            let _e1204 = warn_tcs;
                            if _e1204 {
                                local_42 = vec3<f32>(1.0925f, 0.62700003f, 0.056999996f);
                            } else {
                                local_42 = vec3<f32>(0.03f, 0.04f, 0.05f);
                            }
                            let _e1220 = local_42;
                            col = (_e1203 + _e1220);
                        }
                    } else {
                        let _e1222 = muv_1;
                        let _e1226 = muv_1;
                        if ((_e1222.x > 0.54f) && (_e1226.x < 0.7f)) {
                            {
                                let _e1231 = col;
                                let _e1232 = warn_hb;
                                if _e1232 {
                                    local_43 = vec3<f32>(1.26f, 0.12599999f, 0.105f);
                                } else {
                                    local_43 = vec3<f32>(0.03f, 0.04f, 0.05f);
                                }
                                let _e1248 = local_43;
                                col = (_e1231 + _e1248);
                            }
                        } else {
                            let _e1250 = muv_1;
                            let _e1254 = muv_1;
                            if ((_e1250.x > 0.76f) && (_e1254.x < 0.92f)) {
                                {
                                    let _e1259 = col;
                                    let _e1260 = ind_highbeam;
                                    if _e1260 {
                                        local_44 = vec3<f32>(0.189f, 0.60899997f, 1.4175f);
                                    } else {
                                        local_44 = vec3<f32>(0.03f, 0.04f, 0.05f);
                                    }
                                    let _e1276 = local_44;
                                    col = (_e1259 + _e1276);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    let _e1278 = col;
    return _e1278;
}

fn apply_car_haze_dir(colour: vec3<f32>, d_3: f32, view_dir: vec3<f32>, up_1: vec3<f32>, sun_1: vec3<f32>, alpha_w: f32, is_additive: bool) -> vec3<f32> {
    var colour_1: vec3<f32>;
    var d_4: f32;
    var view_dir_1: vec3<f32>;
    var up_2: vec3<f32>;
    var sun_2: vec3<f32>;
    var alpha_w_1: f32;
    var is_additive_1: bool;
    var fog_amt: f32 = 0f;
    var fog_col: vec3<f32> = vec3<f32>(0.5f, 0.56f, 0.64f);
    var fog_start: f32;
    var fog_dens: f32;
    var fog_dist: f32;
    var vd_hp: vec3<f32>;
    var up_hp: vec3<f32>;
    var world_y: f32;
    var h_span: f32;
    var h_u: f32;
    var h_smooth: f32;
    var day_haze: f32;
    var min_aerial: f32;
    var sc_dist: f32;
    var sc_ang: f32;
    var sc_ang_1: f32;

    colour_1 = colour;
    d_4 = d_3;
    view_dir_1 = view_dir;
    up_2 = up_1;
    sun_2 = sun_1;
    alpha_w_1 = alpha_w;
    is_additive_1 = is_additive;
    let _e222 = d_4;
    if (_e222 < 12f) {
        let _e225 = colour_1;
        return _e225;
    }
    let _e233 = frame;
    if (_e233.sun_color.w >= 0f) {
        {
            let _e238 = frame;
            fog_start = _e238.fog_color.w;
            let _e242 = frame;
            fog_dens = max(_e242.fog_params.x, 0f);
            let _e249 = d_4;
            let _e250 = fog_start;
            let _e255 = fog_dens;
            fog_dist = (1f - exp2((-(max((_e249 - _e250), 0f)) * _e255)));
            let _e260 = view_dir_1;
            vd_hp = _e260;
            let _e262 = up_2;
            up_hp = _e262;
            let _e264 = vd_hp;
            let _e265 = up_hp;
            let _e267 = d_4;
            let _e269 = frame;
            world_y = ((dot(_e264, _e265) * _e267) + _e269.car_light_bot.w);
            let _e274 = frame;
            let _e277 = frame;
            h_span = max((_e274.fog_params.z - _e277.fog_params.y), 1f);
            let _e284 = world_y;
            let _e285 = frame;
            let _e289 = h_span;
            h_u = f32(clamp(((_e284 - _e285.fog_params.y) / _e289), 0f, 1f));
            let _e296 = h_u;
            let _e297 = h_u;
            let _e301 = h_u;
            h_smooth = ((_e296 * _e297) * (3f - (2f * _e301)));
            let _e309 = up_2;
            let _e310 = sun_2;
            let _e314 = frame;
            day_haze = (smoothstep(-0.02f, 0.16f, dot(_e309, _e310)) * (1f - clamp(_e314.sky_color.w, 0f, 1f)));
            let _e323 = fog_dist;
            let _e326 = day_haze;
            min_aerial = clamp(((_e323 * 0.3f) * _e326), 0f, 0.42f);
            let _e332 = fog_dist;
            let _e334 = h_smooth;
            let _e335 = frame;
            let _e341 = min_aerial;
            fog_amt = clamp(max((_e332 * (1f - (_e334 * _e335.fog_params.w))), _e341), 0f, 1f);
            let _e346 = fog_amt;
            let _e349 = d_4;
            fog_amt = max(_e346, smoothstep(6500f, 11500f, _e349));
            let _e352 = d_4;
            sc_dist = clamp((_e352 / 10000f), 0f, 1f);
            let _e359 = frame;
            fog_col = _e359.fog_color.xyz;
            let _e363 = fog_amt;
            let _e366 = sc_dist;
            if (!(kMobileFast) || ((_e363 > 0.02f) && (_e366 > 0.02f))) {
                {
                    let _e371 = view_dir_1;
                    let _e372 = sun_2;
                    let _e377 = frame;
                    sc_ang = pow(clamp(dot(_e371, _e372), 0f, 1f), max(_e377.fog_scatter.w, 1f));
                    let _e384 = fog_col;
                    let _e385 = frame;
                    let _e388 = sc_dist;
                    let _e389 = sc_ang;
                    fog_col = mix(_e384, _e385.fog_scatter.xyz, vec3((_e388 * _e389)));
                }
            }
        }
    } else {
        {
            let _e395 = d_4;
            fog_amt = (0.78f * (1f - exp((-(max((_e395 - 60f), 0f)) / 1400f))));
            let _e406 = view_dir_1;
            let _e407 = sun_2;
            sc_ang_1 = pow(clamp(dot(_e406, _e407), 0f, 1f), 6f);
            let _e423 = sc_ang_1;
            fog_col = mix(vec3<f32>(0.46f, 0.54f, 0.66f), vec3<f32>(0.95f, 0.85f, 0.68f), vec3((_e423 * 0.5f)));
        }
    }
    let _e428 = is_additive_1;
    if _e428 {
        let _e429 = colour_1;
        let _e431 = fog_amt;
        return (_e429 * (1f - _e431));
    }
    let _e434 = colour_1;
    let _e436 = fog_amt;
    let _e439 = fog_amt;
    let _e440 = fog_col;
    let _e442 = alpha_w_1;
    return ((_e434 * (1f - _e436)) + ((_e439 * _e440) * _e442));
}

fn main_1() {
    var klass: u32;
    var flags: u32;
    var draw_tint: vec4<f32>;
    var tex1_: vec3<f32>;
    var opacity: f32;
    var local_45: vec3<f32>;
    var lens_tex: vec3<f32>;
    var is_red: bool;
    var is_amber: bool;
    var local_46: vec3<f32>;
    var local_47: vec3<f32>;
    var trans: vec3<f32>;
    var kIsInstPass: bool;
    var kIsPlayerDrive: bool;
    var kIsGlassAdd: bool;
    var kIsGlassBlend: bool;
    var kAllowOpaqueMats: bool;
    var kAllowPlayerOnly: bool;
    var kAllowFullSpecial: bool;
    var stripe_rgb: vec3<f32>;
    var submat: u32;
    var ch: u32;
    var lrgb: vec3<f32>;
    var local_48: vec4<f32>;
    var t0_: vec4<f32>;
    var t1_: vec4<f32> = vec4(1f);
    var local_49: f32;
    var cf_scale: f32;
    var local_50: vec2<f32>;
    var cf_uv_tex: vec2<f32>;
    var local_51: vec2<f32>;
    var uv1_s: vec2<f32>;
    var to_eye_car: vec3<f32>;
    var eye_dist: f32;
    var view: vec3<f32>;
    var n_geom: vec3<f32>;
    var local_52: f32;
    var flip_n: f32;
    var n_smooth: vec3<f32>;
    var n_6: vec3<f32>;
    var T_frame: vec3<f32> = vec3<f32>(1f, 0f, 0f);
    var B_frame: vec3<f32> = vec3<f32>(0f, 0f, 1f);
    var need_tb_nm: bool;
    var local_53: vec3<f32>;
    var up_ref: vec3<f32>;
    var T_fb: vec3<f32>;
    var B_fb: vec3<f32>;
    var local_54: vec2<f32>;
    var local_55: vec2<f32>;
    var nm_uv: vec2<f32>;
    var nm_xy: vec2<f32>;
    var local_56: f32;
    var local_57: f32;
    var nm_strength: f32;
    var nz: f32;
    var r: vec3<f32>;
    var nv: f32;
    var local_58: vec3<f32>;
    var base: vec3<f32>;
    var reflectivity: f32 = 0.04f;
    var gloss: f32 = 0.3f;
    var metal: f32 = 0f;
    var diffuse_scale: f32 = 1f;
    var alpha_2: f32 = 1f;
    var emissive: vec3<f32> = vec3(0f);
    var flake_boost: f32 = 0f;
    var is_clearcoat: bool = false;
    var coat_uses_smooth_normal: bool = false;
    var is_matte_paint: bool = false;
    var is_factory_matte: bool = false;
    var is_fading_spoke: bool = false;
    var coat_mask: f32 = 1f;
    var paint_metallic: f32 = 0f;
    var paint_scale: f32 = 1f;
    var glass_crack_vein: f32 = 0f;
    var paint_col: vec3<f32>;
    var is_inst_paint: bool;
    var local_59: f32;
    var inst_fin_enc: f32;
    var use_reg: bool;
    var local_60: vec4<f32>;
    var reg_fin: vec4<f32>;
    var local_61: vec4<f32>;
    var reg_tt: vec4<f32>;
    var local_62: i32;
    var local_63: i32;
    var local_64: i32;
    var local_65: i32;
    var local_66: i32;
    var local_67: i32;
    var local_68: i32;
    var local_69: i32;
    var local_70: i32;
    var finish: i32;
    var xml_paint_scale: f32;
    var use_matte_ubo: bool;
    var local_71: f32;
    var m_fidx: f32;
    var local_72: f32;
    var m_fscl: f32;
    var local_73: f32;
    var m_cube: f32;
    var m_f0_: f32;
    var local_74: f32;
    var m_p2_: f32;
    var sin2_t: f32;
    var cos_t: f32;
    var tt_scale: f32;
    var tt_bias: f32;
    var tt_pow: f32;
    var fres: f32;
    var an_c: vec3<f32>;
    var local_75: vec2<f32>;
    var local_76: vec2<f32>;
    var cuv: vec2<f32>;
    var cf_uv: vec2<f32>;
    var cf_tex: vec4<f32>;
    var cf_nm: vec2<f32>;
    var cf_nz: f32;
    var wuv: vec2<f32>;
    var weave: f32;
    var ring: f32;
    var c1_: f32;
    var c2_: f32;
    var dark_c: vec3<f32>;
    var mid_c: vec3<f32>;
    var local_77: vec3<f32>;
    var local_78: vec3<f32>;
    var m_scale: f32;
    var m_pow: f32;
    var m_bias: f32;
    var m_t: f32;
    var inst_flop: vec3<f32>;
    var m_t_1: f32;
    var local_79: vec3<f32>;
    var texel: vec3<f32>;
    var liv: vec4<f32>;
    var mask_a: f32;
    var local_80: f32;
    var is_red_1: bool;
    var is_amber_1: bool;
    var opacity_1: f32;
    var local_81: vec3<f32>;
    var lens_tex_1: vec3<f32>;
    var local_82: vec3<f32>;
    var local_83: vec3<f32>;
    var trans_1: vec3<f32>;
    var local_84: f32;
    var local_85: f32;
    var local_86: f32;
    var local_87: f32;
    var is_windshield: bool;
    var is_instrument_glass: bool;
    var cockpit_interior_glass: bool;
    var local_88: f32;
    var raw_wtint: f32;
    var local_89: f32;
    var local_90: f32;
    var wtint: f32;
    var local_91: f32;
    var local_92: f32;
    var local_93: f32;
    var local_94: f32;
    var win_dmg: f32 = 0f;
    var guv: vec2<f32>;
    var gt: vec4<f32>;
    var tempered: bool;
    var crack_rgb: f32;
    var spider_uv: vec2<f32>;
    var sp: vec3<f32>;
    var dmg_vis: f32;
    var vein: f32;
    var local_95: vec3<f32>;
    var lamp_emissive: bool;
    var local_96: f32;
    var local_97: f32;
    var local_98: f32;
    var lamp_alive: f32 = 1f;
    var is_front: bool;
    var is_left: bool;
    var local_99: f32;
    var local_100: f32;
    var local_101: f32;
    var corner_dmg: f32;
    var lf: f32;
    var lr: f32;
    var ll: f32;
    var lri: f32;
    var shatter: f32;
    var peak: f32;
    var lens_detail: f32;
    var ang: f32;
    var lamp_hdr_gain: f32;
    var local_102: f32;
    var local_103: vec3<f32>;
    var head_amt: f32;
    var gauge_scale: f32;
    var gauge_night_atten: f32;
    var local_104: f32;
    var needle_emit: f32;
    var local_105: f32;
    var local_106: vec2<f32>;
    var muv_2: vec2<f32>;
    var mfd_lit: vec3<f32>;
    var local_107: f32;
    var mfd_gain: f32;
    var local_108: vec3<f32>;
    var dial_bg: vec3<f32>;
    var local_109: vec3<f32>;
    var mark: vec3<f32>;
    var local_110: f32;
    var dial_emit: f32;
    var local_111: f32;
    var local_112: vec3<f32>;
    var fallback_col: vec3<f32>;
    var surround_a: f32;
    var mint_excess: f32;
    var keep_dial: f32;
    var local_113: vec3<f32>;
    var tyre_dirt_amt: f32 = 0f;
    var td_bits: u32;
    var local_114: f32;
    var mud_n: f32;
    var mud: f32;
    var local_115: vec3<f32>;
    var local_116: vec3<f32>;
    var local_117: vec3<f32>;
    var local_118: vec3<f32>;
    var local_119: vec3<f32>;
    var rim_default: vec3<f32>;
    var local_120: vec3<f32>;
    var rim_xml_tint: vec3<f32>;
    var is_brake_or_hub: bool;
    var is_rim_painted: bool;
    var local_121: vec3<f32>;
    var rim_paint: vec3<f32>;
    var wblur: f32;
    var blur_vis: f32;
    var local_122: vec4<f32>;
    var btex: vec4<f32>;
    var bluma: f32;
    var luma_ao: f32;
    var duv_1: vec2<f32>;
    var acc: vec3<f32>;
    var span: f32;
    var k_1: i32 = -3i;
    var a_3: f32;
    var ca: f32;
    var sa: f32;
    var ruv: vec2<f32>;
    var s0_1: vec4<f32>;
    var sluma: f32;
    var local_123: f32;
    var wblur_1: f32;
    var blur_vis_1: f32;
    var local_124: vec4<f32>;
    var btex_1: vec4<f32>;
    var duv_2: vec2<f32>;
    var acc_1: vec3<f32>;
    var span_1: f32;
    var k_2: i32 = -3i;
    var a_4: f32;
    var ca_1: f32;
    var sa_1: f32;
    var ruv_1: vec2<f32>;
    var local_125: vec3<f32>;
    var local_126: f32;
    var cf_weave: f32;
    var local_127: f32;
    var local_128: f32;
    var local_129: f32;
    var local_130: vec3<f32>;
    var local_131: vec3<f32>;
    var local_132: vec3<f32>;
    var ao_r: vec3<f32>;
    var local_133: vec3<f32>;
    var ao: vec3<f32>;
    var local_134: vec3<f32>;
    var uc: vec3<f32>;
    var inst_dd: bool;
    var dmg_zones_v: vec4<f32>;
    var dmg_scratch_v: f32;
    var body_dirt_v: f32;
    var zbits: u32;
    var dbits: u32;
    var z_front: f32;
    var z_rear: f32;
    var x_left: f32;
    var x_right: f32;
    var local_dmg: f32;
    var dmg_amt: f32;
    var local_135: f32;
    var streak: f32;
    var scratch_mask: f32 = 0f;
    var dmg_col: vec3<f32> = vec3<f32>(0.14f, 0.145f, 0.155f);
    var dm: vec4<f32>;
    var alpha_delta: f32;
    var opaque_delta: f32;
    var tex_dmg: f32;
    var dm_safe: vec3<f32>;
    var bare_metal: vec3<f32>;
    var dp_4: vec3<f32>;
    var low_mask: f32;
    var dirt_uv: vec2<f32>;
    var dpat: vec4<f32>;
    var has_car_dirt: bool;
    var m_1: f32 = 0.5f;
    var dirt: f32 = 0f;
    var dmsk: vec4<f32>;
    var dmsk_1: vec4<f32>;
    var mud_col: vec3<f32>;
    var occlusion: f32;
    var ext_cabin: bool;
    var local_136: f32;
    var key: vec3<f32>;
    var h_6: vec3<f32>;
    var nh_3: f32;
    var ndl: f32;
    var diffuse_light: vec3<f32> = vec3(0f);
    var direct_col: vec3<f32> = vec3(0f);
    var dyn_spec_coat: vec3<f32> = vec3(0f);
    var dyn_spec_std: vec3<f32> = vec3(0f);
    var lit_2: f32 = 1f;
    var sun_hemi: f32 = 1f;
    var occ_refl: f32;
    var up_3: vec3<f32> = vec3<f32>(0f, 1f, 0f);
    var local_137: vec3<f32>;
    var local_138: vec3<f32>;
    var local_139: vec3<f32>;
    var sun_col_1: vec3<f32>;
    var local_140: vec3<f32>;
    var sky_col: vec3<f32>;
    var local_141: vec3<f32>;
    var gnd_col_1: vec3<f32>;
    var local_142: vec3<f32>;
    var world_gnd_bounce: vec3<f32>;
    var local_143: f32;
    var shadow_scale: f32;
    var fast_car_sh: bool;
    var local_144: f32;
    var raw_lit: f32;
    var term_w: f32;
    var sh_t: f32;
    var sh_amb_tint: vec3<f32>;
    var local_145: f32;
    var car_ibl_amb: f32;
    var skip_inst_glass_lights: bool;
    var local_146: i32;
    var local_147: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_148: f32;
    var hl_sum: vec3<f32> = vec3(0f);
    var i_3: i32 = 0i;
    var origin: vec3<f32>;
    var range: f32;
    var to_p: vec3<f32>;
    var d2_1: f32;
    var bdir: vec3<f32>;
    var c_10: vec4<f32>;
    var buv: vec2<f32>;
    var ck: vec4<f32>;
    var pattern: f32;
    var dist: f32;
    var att: f32;
    var edge_1: f32;
    var facing: f32;
    var local_149: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var std_pow: f32;
    var local_150: f32;
    var day_sun_k: f32;
    var i_4: i32 = 0i;
    var lpos: vec3<f32>;
    var radius_1: f32;
    var to_l: vec3<f32>;
    var d2_2: f32;
    var r2_: f32;
    var dist_1: f32;
    var L: vec3<f32>;
    var ndl_l: f32;
    var ratio: f32;
    var win: f32;
    var att_1: f32;
    var raw_lc: vec3<f32>;
    var is_red_brake: bool;
    var local_151: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var spec_s: f32;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var local_152: f32;
    var damp: f32;
    var fill: vec3<f32>;
    var colour_2: vec3<f32>;
    var u_lo: f32 = 0.338f;
    var u_hi: f32 = 0.662f;
    var mir_mode: u32;
    var u_loc: f32 = 0.5f;
    var v_loc: f32 = 0.5f;
    var muv_3: vec2<f32>;
    var cov_occ: f32;
    var cov_refl: vec3<f32>;
    var cov_spec: vec3<f32>;
    var F_cov: f32;
    var local_153: f32;
    var lens_ps: f32;
    var lens_diff: vec3<f32>;
    var cov_emit: vec3<f32> = vec3(0f);
    var peak_1: f32;
    var lens_detail_1: f32;
    var ang_1: f32;
    var cov_hdr_gain: f32;
    var local_154: f32;
    var is_red_2: bool;
    var is_amber_2: bool;
    var F_cov_1: f32;
    var local_155: vec3<f32>;
    var local_156: vec3<f32>;
    var lens_diff_1: vec3<f32>;
    var cockpit_interior_glass_1: bool;
    var drive_ext_glass: bool;
    var local_157: f32;
    var F_glass: f32;
    var local_158: f32;
    var local_159: f32;
    var glass_refl_damp: f32;
    var raw_glass_env: vec3<f32>;
    var glass_occ: f32;
    var glass_refl: vec3<f32>;
    var local_160: f32;
    var sun_glass_spec: vec3<f32>;
    var glass_spec: vec3<f32>;
    var crack_scatter: vec3<f32>;
    var local_161: f32;
    var glass_premul: f32;
    var local_162: f32;
    var local_163: vec3<f32>;
    var n_coat: vec3<f32>;
    var peel_fade: f32;
    var an_p: vec3<f32>;
    var local_164: vec2<f32>;
    var local_165: vec2<f32>;
    var puv: vec2<f32>;
    var gp_1: vec2<f32>;
    var p0_: f32;
    var g_peel: vec2<f32>;
    var r_coat: vec3<f32>;
    var nv_c: f32;
    var nl_c: f32;
    var nh_c: f32;
    var is_inst: bool;
    var p_fidx: f32 = 1.55f;
    var p_fscl: f32 = 0.9f;
    var p_cube: f32 = 1f;
    var local_166: f32;
    var f0_ratio: f32;
    var local_167: f32;
    var F0_coat: f32;
    var omv_c: f32;
    var omv_c2_: f32;
    var oml_c: f32;
    var oml_c2_: f32;
    var local_168: f32;
    var coat_fres_v: f32;
    var F_coat_v: f32;
    var F_coat_l: f32;
    var up_coat: f32;
    var local_169: f32;
    var local_170: f32;
    var coat_env_scale: f32;
    var local_171: f32;
    var local_172: f32;
    var coat_env_lod: f32;
    var coat_refl: vec3<f32>;
    var local_173: f32;
    var local_174: f32;
    var coat_rough: f32;
    var coat_spec_scale: f32;
    var coat_ggx: f32;
    var local_175: f32;
    var xml_spec1_: f32;
    var coat_spec: vec3<f32>;
    var base_atten_direct: f32;
    var base_atten_ibl: f32;
    var paint_drive_atten: f32 = 1f;
    var lower_ao: f32;
    var sun_face: f32;
    var basecoat: vec3<f32>;
    var local_176: vec3<f32>;
    var met_cube: vec3<f32>;
    var local_177: vec4<f32>;
    var ps_b: vec4<f32>;
    var s2_gain: f32;
    var s2_alpha: f32;
    var lobe_mid: f32;
    var lobe_broad: f32 = 0f;
    var s3_gain: f32;
    var s3_alpha: f32;
    var flake_tint: vec3<f32>;
    var glint: f32;
    var rad_v: vec3<f32>;
    var rlen: f32;
    var local_178: vec3<f32>;
    var R_axis: vec3<f32>;
    var T_axis: vec3<f32>;
    var d_aniso: f32;
    var rotor_f0_: vec3<f32>;
    var omv_rot: f32;
    var omv_rot2_: f32;
    var rotor_f: vec3<f32>;
    var aniso_spec: vec3<f32>;
    var thermal_glow: vec3<f32> = vec3(0f);
    var rotor_heat: f32 = 0f;
    var disc_r: f32;
    var local_179: f32;
    var rotor_r: f32;
    var pad_ring: f32;
    var is_rear_rotor: bool;
    var front_h: f32;
    var local_180: f32;
    var rear_h: f32;
    var local_181: f32;
    var reflection: vec3<f32>;
    var omv_std: f32;
    var omv_std2_: f32;
    var fresnel: f32;
    var specular_colour: vec3<f32>;
    var env_gain: f32;
    var local_182: f32;
    var local_183: f32;
    var local_184: f32;
    var local_185: vec3<f32>;
    var reflection_1: vec3<f32>;
    var spec_exp: f32;
    var spec_gain: f32;
    var spec_pow_v: f32;
    var local_186: f32;
    var local_187: vec3<f32>;
    var highlight: vec3<f32>;
    var nh2_: f32;
    var rubber_spec: f32;
    var rubber_rim: f32;
    var local_188: vec3<f32>;
    var tyre_env: vec3<f32>;
    var is_add_pass: bool;
    var local_189: f32;
    var haze_alpha: f32;
    var out_a: f32;
    var post_premul: bool = false;
    var local_190: f32;
    var local_191: f32;
    var local_192: f32;
    var encoded_rgb: vec3<f32>;

    let _e208 = draw;
    klass = u32(round(_e208.params.x));
    let _e214 = draw;
    flags = u32(round(_e214.params.y));
    let _e220 = draw;
    draw_tint = _e220.tint;
    if (kCarPassMode == 2i) {
        {
            let _e225 = flags;
            let _e229 = draw;
            if (((_e225 & kFlagSlot1_) != 0u) && (_e229.params.w > 0.01f)) {
                {
                    let _e235 = v_uv0_1;
                    let _e236 = textureSample(slot1_tex, slot1_smp, _e235);
                    tex1_ = _e236.xyz;
                    let _e239 = draw;
                    opacity = clamp(_e239.params.w, 0f, 1f);
                    let _e246 = tex1_;
                    let _e249 = opacity;
                    let _e256 = clamp((_e246 * mix(1f, 0.28f, _e249)), vec3(0.02f), vec3(1f));
                    out_color = vec4<f32>(_e256.x, _e256.y, _e256.z, 1f);
                    return;
                }
            } else {
                {
                    let _e262 = flags;
                    if ((_e262 & kFlagSlot1_) != 0u) {
                        let _e268 = v_uv0_1;
                        let _e269 = textureSample(slot1_tex, slot1_smp, _e268);
                        local_45 = mix(vec3(1f), _e269.xyz, vec3(0.25f));
                    } else {
                        local_45 = vec3(1f);
                    }
                    let _e277 = local_45;
                    lens_tex = _e277;
                    let _e279 = draw_tint;
                    let _e283 = draw_tint;
                    is_red = ((_e279.x > 0.15f) && (_e283.y < 0.05f));
                    let _e289 = draw_tint;
                    let _e293 = draw_tint;
                    let _e298 = draw_tint;
                    is_amber = (((_e289.x > 0.35f) && (_e293.y > 0.1f)) && (_e298.z < 0.05f));
                    let _e304 = is_red;
                    if _e304 {
                        local_47 = vec3<f32>(0.62f, 0.06f, 0.04f);
                    } else {
                        let _e309 = is_amber;
                        if _e309 {
                            local_46 = vec3<f32>(0.76f, 0.38f, 0.06f);
                        } else {
                            local_46 = vec3<f32>(0.88f, 0.9f, 0.93f);
                        }
                        let _e319 = local_46;
                        local_47 = _e319;
                    }
                    let _e321 = local_47;
                    trans = _e321;
                    let _e323 = trans;
                    let _e324 = lens_tex;
                    let _e330 = clamp((_e323 * _e324), vec3(0.03f), vec3(1f));
                    out_color = vec4<f32>(_e330.x, _e330.y, _e330.z, 1f);
                    return;
                }
            }
        }
    } else {
        {
            kIsInstPass = (kCarPassMode == 1i);
            kIsPlayerDrive = (kCarPassMode == 5i);
            kIsGlassAdd = (kCarPassMode == 3i);
            kIsGlassBlend = (kCarPassMode == 4i);
            kAllowOpaqueMats = (((kCarPassMode == 0i) || (kCarPassMode == 1i)) || (kCarPassMode == 5i));
            kAllowPlayerOnly = (((kCarPassMode == 0i) || (kCarPassMode == 4i)) || (kCarPassMode == 5i));
            kAllowFullSpecial = (kCarPassMode == 0i);
            let _e369 = frame;
            stripe_rgb = _e369.stripe.xyz;
            let _e373 = draw;
            submat = u32((max(_e373.params.z, 0f) + 0.5f));
            let _e382 = kIsInstPass;
            let _e383 = kIsPlayerDrive;
            let _e385 = flags;
            if (_e382 || (!(_e383) && ((_e385 & kFlagInstanced) != 0u))) {
                {
                    let _e391 = v_instance_1;
                    let _e393 = global.car_instances[_e391];
                    stripe_rgb = _e393.stripe.xyz;
                    let _e396 = flags;
                    ch = ((_e396 >> 14u) & 31u);
                    let _e402 = ch;
                    let _e405 = ch;
                    if ((_e402 > 0u) && (_e405 < 30u)) {
                        {
                            let _e409 = ch;
                            let _e410 = v_instance_1;
                            let _e414 = global.car_instances[_e410].lamp_rgb[_e409];
                            lrgb = _e414.xyz;
                            let _e417 = lrgb;
                            let _e419 = lrgb;
                            let _e421 = lrgb;
                            if (max(_e417.x, max(_e419.y, _e421.z)) > 0.0001f) {
                                {
                                    let _e427 = draw_tint;
                                    let _e429 = lrgb;
                                    draw_tint.x = _e429.x;
                                    draw_tint.y = _e429.y;
                                    draw_tint.z = _e429.z;
                                    let _e436 = flags;
                                    flags = (_e436 | kFlagLampEmissive);
                                }
                            }
                        }
                    }
                }
            }
            let _e438 = kIsGlassAdd;
            let _e439 = flags;
            if (_e438 || ((_e439 & kFlagNoSlot0_) != 0u)) {
                local_48 = vec4<f32>(1f, 1f, 1f, 0f);
            } else {
                let _e449 = v_uv0_1;
                let _e450 = textureSample(slot0_tex, slot0_smp, _e449);
                local_48 = _e450;
            }
            let _e452 = local_48;
            t0_ = _e452;
            let _e457 = submat;
            if (_e457 == 25u) {
                local_49 = 1f;
            } else {
                local_49 = 1.5f;
            }
            let _e463 = local_49;
            cf_scale = _e463;
            let _e465 = flags;
            if ((_e465 & kFlagNormalUv1_) != 0u) {
                let _e469 = v_uv1_1;
                local_50 = _e469;
            } else {
                let _e470 = v_uv0_1;
                local_50 = _e470;
            }
            let _e472 = local_50;
            let _e473 = cf_scale;
            cf_uv_tex = (_e472 * _e473);
            let _e476 = kIsGlassAdd;
            let _e478 = draw;
            let _e484 = flags;
            if ((!(_e476) || (_e478.params.w > 0.01f)) && ((_e484 & kFlagSlot1_) != 0u)) {
                {
                    let _e489 = kAllowOpaqueMats;
                    let _e490 = klass;
                    if (_e489 && (_e490 == kCarbon)) {
                        let _e493 = cf_uv_tex;
                        local_51 = _e493;
                    } else {
                        let _e494 = v_uv0_1;
                        local_51 = _e494;
                    }
                    let _e496 = local_51;
                    uv1_s = _e496;
                    let _e498 = uv1_s;
                    let _e499 = textureSample(slot1_tex, slot1_smp, _e498);
                    t1_ = _e499;
                }
            }
            let _e500 = frame;
            let _e503 = v_position_1;
            to_eye_car = (_e500.eye.xyz - _e503);
            let _e506 = to_eye_car;
            eye_dist = length(_e506);
            let _e509 = to_eye_car;
            let _e510 = eye_dist;
            view = vec3<f32>((_e509 / vec3(max(_e510, 0.0001f))));
            let _e517 = v_normal_1;
            let _e522 = safe_unit(_e517, vec3<f32>(0f, 1f, 0f));
            n_geom = _e522;
            let _e524 = n_geom;
            let _e525 = view;
            if (dot(_e524, _e525) < 0f) {
                local_52 = -1f;
            } else {
                local_52 = 1f;
            }
            let _e533 = local_52;
            flip_n = _e533;
            let _e535 = n_geom;
            let _e536 = flip_n;
            n_smooth = (_e535 * _e536);
            let _e539 = n_smooth;
            n_6 = _e539;
            let _e551 = flags;
            let _e555 = kIsInstPass;
            need_tb_nm = (((_e551 & kFlagNormalMap) != 0u) && !((kMobileFast && _e555)));
            let _e560 = kAllowOpaqueMats;
            let _e561 = kIsInstPass;
            let _e565 = need_tb_nm;
            let _e566 = klass;
            let _e570 = kIsInstPass;
            let _e572 = flags;
            let _e580 = klass;
            let _e583 = klass;
            let _e585 = submat;
            let _e588 = submat;
            if ((_e560 && !((kMobileFast && _e561))) && (((_e565 || ((_e566 == kPaint) && ((!(kMobileFast) && kEnableCarDetail) || (!(_e570) && ((_e572 & kFlagCarbonTex) != 0u))))) || (_e580 == kCarbon)) || ((_e583 == kRim) && ((_e585 == 3u) || (_e588 == 13u))))) {
                {
                    let _e595 = n_6;
                    if (abs(_e595.y) < 0.95f) {
                        local_53 = vec3<f32>(0f, 1f, 0f);
                    } else {
                        local_53 = vec3<f32>(1f, 0f, 0f);
                    }
                    let _e609 = local_53;
                    up_ref = _e609;
                    let _e611 = up_ref;
                    let _e612 = n_6;
                    let _e618 = safe_unit(cross(_e611, _e612), vec3<f32>(1f, 0f, 0f));
                    T_fb = _e618;
                    let _e620 = n_6;
                    let _e621 = T_fb;
                    B_fb = cross(_e620, _e621);
                    let _e624 = v_tangent_1;
                    let _e625 = v_tangent_1;
                    let _e629 = v_bitangent_1;
                    let _e630 = v_bitangent_1;
                    if ((dot(_e624, _e625) > 0.0001f) && (dot(_e629, _e630) > 0.0001f)) {
                        {
                            let _e635 = v_tangent_1;
                            let _e636 = n_6;
                            let _e637 = v_tangent_1;
                            let _e638 = n_6;
                            let _e642 = T_fb;
                            let _e643 = safe_unit((_e635 - (_e636 * dot(_e637, _e638))), _e642);
                            T_frame = _e643;
                            let _e644 = v_bitangent_1;
                            let _e645 = n_6;
                            let _e646 = v_bitangent_1;
                            let _e647 = n_6;
                            let _e651 = B_fb;
                            let _e652 = safe_unit((_e644 - (_e645 * dot(_e646, _e647))), _e651);
                            B_frame = _e652;
                        }
                    } else {
                        {
                            let _e653 = T_fb;
                            T_frame = _e653;
                            let _e654 = B_fb;
                            B_frame = _e654;
                        }
                    }
                }
            }
            let _e655 = kAllowOpaqueMats;
            let _e658 = need_tb_nm;
            if ((_e655 && !(kEnvProbe)) && _e658) {
                {
                    let _e660 = klass;
                    if (_e660 == kCarbon) {
                        let _e662 = cf_uv_tex;
                        local_55 = _e662;
                    } else {
                        let _e663 = flags;
                        if ((_e663 & kFlagNormalUv1_) != 0u) {
                            let _e667 = v_uv1_1;
                            local_54 = _e667;
                        } else {
                            let _e668 = v_uv0_1;
                            local_54 = _e668;
                        }
                        let _e670 = local_54;
                        local_55 = _e670;
                    }
                    let _e672 = local_55;
                    nm_uv = _e672;
                    let _e674 = nm_uv;
                    let _e675 = textureSample(normal_map_tex, normal_map_smp, _e674);
                    nm_xy = ((_e675.xy * 2f) - vec2(1f));
                    let _e683 = klass;
                    if (_e683 == kInterior) {
                        local_57 = 0.5f;
                    } else {
                        let _e686 = klass;
                        if (_e686 == kTyre) {
                            local_56 = 1.15f;
                        } else {
                            local_56 = 1f;
                        }
                        let _e691 = local_56;
                        local_57 = _e691;
                    }
                    let _e693 = local_57;
                    nm_strength = _e693;
                    let _e695 = nm_xy;
                    let _e696 = nm_strength;
                    nm_xy = (_e695 * _e696);
                    let _e699 = nm_xy;
                    let _e700 = nm_xy;
                    nz = sqrt(max((1f - dot(_e699, _e700)), 0.04f));
                    let _e707 = T_frame;
                    let _e708 = nm_xy;
                    let _e711 = B_frame;
                    let _e712 = nm_xy;
                    let _e716 = n_6;
                    let _e717 = nz;
                    n_6 = normalize((((_e707 * _e708.x) + (_e711 * _e712.y)) + (_e716 * _e717)));
                }
            }
            let _e721 = view;
            let _e723 = n_6;
            r = reflect(-(_e721), _e723);
            let _e726 = n_6;
            let _e727 = view;
            nv = clamp(dot(_e726, _e727), 0f, 1f);
            let _e733 = flags;
            if ((_e733 & kFlagFlat) != 0u) {
                let _e737 = draw_tint;
                local_58 = _e737.xyz;
            } else {
                let _e739 = t0_;
                local_58 = _e739.xyz;
            }
            let _e742 = local_58;
            base = _e742;
            let _e777 = kAllowOpaqueMats;
            let _e778 = flags;
            if (_e777 && ((_e778 & kFlagGrille) != 0u)) {
                {
                    let _e783 = flags;
                    if ((_e783 & kFlagCutout) != 0u) {
                        {
                            let _e787 = t1_;
                            if (_e787.w < 0.35f) {
                                discard;
                            }
                            let _e791 = t1_;
                            alpha_2 = _e791.w;
                        }
                    }
                    let _e793 = t1_;
                    base = _e793.xyz;
                }
            }
            let _e795 = kAllowOpaqueMats;
            let _e796 = klass;
            if (_e795 && (_e796 == kPaint)) {
                {
                    let _e799 = draw_tint;
                    paint_col = _e799.xyz;
                    let _e802 = kIsInstPass;
                    let _e803 = flags;
                    is_inst_paint = (_e802 || ((_e803 & kFlagInstanced) != 0u));
                    let _e809 = is_inst_paint;
                    let _e811 = v_instance_1;
                    let _e815 = global.car_instances[_e811].lamp_rgb[0];
                    if (_e809 && (_e815.w > 0.5f)) {
                        {
                            let _e821 = v_instance_1;
                            let _e825 = global.car_instances[_e821].lamp_rgb[0];
                            paint_col = _e825.xyz;
                        }
                    }
                    let _e827 = is_inst_paint;
                    if _e827 {
                        let _e828 = v_instance_1;
                        let _e830 = global.car_instances[_e828];
                        local_59 = _e830.stripe.w;
                    } else {
                        local_59 = 0f;
                    }
                    let _e835 = local_59;
                    inst_fin_enc = _e835;
                    let _e837 = kIsInstPass;
                    let _e839 = flags;
                    let _e844 = frame;
                    let _e852 = submat;
                    let _e856 = submat;
                    let _e860 = submat;
                    let _e865 = frame.region_finish[(_e860 - 1u)];
                    use_reg = ((((!(_e837) && (((_e839 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e844.drive.w < 0.5f)))) && (_e852 >= 1u)) && (_e856 <= 3u)) && (_e865.w > 0.5f));
                    let _e871 = use_reg;
                    if _e871 {
                        let _e872 = submat;
                        let _e877 = frame.region_finish[(_e872 - 1u)];
                        local_60 = _e877;
                    } else {
                        let _e878 = frame;
                        local_60 = _e878.paint_finish;
                    }
                    let _e881 = local_60;
                    reg_fin = _e881;
                    let _e883 = use_reg;
                    if _e883 {
                        let _e884 = submat;
                        let _e889 = frame.region_two_tone[(_e884 - 1u)];
                        local_61 = _e889;
                    } else {
                        let _e890 = frame;
                        local_61 = _e890.paint_two_tone;
                    }
                    let _e893 = local_61;
                    reg_tt = _e893;
                    let _e895 = kIsInstPass;
                    if _e895 {
                        let _e896 = inst_fin_enc;
                        if (_e896 > 0.5f) {
                            let _e899 = inst_fin_enc;
                            local_64 = (i32((_e899 + 0.5f)) - 1i);
                        } else {
                            let _e905 = draw;
                            if (_e905.params.w > 0.5f) {
                                let _e910 = draw;
                                local_63 = (i32((_e910.params.w + 0.5f)) - 1i);
                            } else {
                                let _e918 = flags;
                                if ((_e918 & kFlagMetallic) != 0u) {
                                    local_62 = 1i;
                                } else {
                                    local_62 = 0i;
                                }
                                let _e925 = local_62;
                                local_63 = _e925;
                            }
                            let _e927 = local_63;
                            local_64 = _e927;
                        }
                        let _e929 = local_64;
                        local_70 = _e929;
                    } else {
                        let _e930 = use_reg;
                        if _e930 {
                            let _e931 = reg_fin;
                            local_69 = i32((_e931.x + 0.5f));
                        } else {
                            let _e936 = draw;
                            if (_e936.params.w > 0.5f) {
                                let _e941 = draw;
                                local_68 = (i32((_e941.params.w + 0.5f)) - 1i);
                            } else {
                                let _e949 = flags;
                                let _e954 = frame;
                                if (((_e949 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e954.drive.w < 0.5f))) {
                                    let _e961 = frame;
                                    local_67 = i32((_e961.paint_finish.x + 0.5f));
                                } else {
                                    let _e967 = inst_fin_enc;
                                    if (_e967 > 0.5f) {
                                        let _e970 = inst_fin_enc;
                                        local_66 = (i32((_e970 + 0.5f)) - 1i);
                                    } else {
                                        let _e976 = flags;
                                        if ((_e976 & kFlagMetallic) != 0u) {
                                            local_65 = 1i;
                                        } else {
                                            local_65 = 0i;
                                        }
                                        let _e983 = local_65;
                                        local_66 = _e983;
                                    }
                                    let _e985 = local_66;
                                    local_67 = _e985;
                                }
                                let _e987 = local_67;
                                local_68 = _e987;
                            }
                            let _e989 = local_68;
                            local_69 = _e989;
                        }
                        let _e991 = local_69;
                        local_70 = _e991;
                    }
                    let _e993 = local_70;
                    finish = _e993;
                    let _e995 = draw_tint;
                    xml_paint_scale = clamp(_e995.w, 0.15f, 1.85f);
                    let _e1001 = finish;
                    if (_e1001 == 1i) {
                        {
                            flake_boost = 1f;
                            is_clearcoat = true;
                            paint_metallic = 1f;
                            paint_scale = 0.5f;
                            gloss = 0.94f;
                            reflectivity = 0.0465f;
                        }
                    } else {
                        let _e1010 = finish;
                        if (_e1010 == 2i) {
                            {
                                is_matte_paint = true;
                                let _e1014 = is_inst_paint;
                                let _e1016 = use_reg;
                                use_matte_ubo = (!(_e1014) && !(_e1016));
                                let _e1020 = use_matte_ubo;
                                if _e1020 {
                                    let _e1021 = frame;
                                    local_71 = clamp(_e1021.paint_shader_a.x, 1.05f, 2.6f);
                                } else {
                                    local_71 = 1.32f;
                                }
                                let _e1029 = local_71;
                                m_fidx = _e1029;
                                let _e1031 = use_matte_ubo;
                                if _e1031 {
                                    let _e1032 = frame;
                                    local_72 = clamp(_e1032.paint_shader_a.y, 0f, 1.2f);
                                } else {
                                    local_72 = 0.3f;
                                }
                                let _e1040 = local_72;
                                m_fscl = _e1040;
                                let _e1042 = use_matte_ubo;
                                if _e1042 {
                                    let _e1043 = frame;
                                    local_73 = clamp(_e1043.paint_shader_a.z, 0.05f, 1.2f);
                                } else {
                                    local_73 = 0.25f;
                                }
                                let _e1051 = local_73;
                                m_cube = _e1051;
                                let _e1053 = m_fidx;
                                let _e1056 = m_fidx;
                                m_f0_ = ((_e1053 - 1f) / (_e1056 + 1f));
                                let _e1061 = use_matte_ubo;
                                if _e1061 {
                                    let _e1062 = frame;
                                    local_74 = clamp(_e1062.paint_shader_b.y, 2f, 64f);
                                } else {
                                    local_74 = 12f;
                                }
                                let _e1070 = local_74;
                                m_p2_ = _e1070;
                                metal = 0.04f;
                                let _e1074 = m_p2_;
                                gloss = clamp((0.14f + (sqrt(_e1074) * 0.032f)), 0.14f, 0.42f);
                                let _e1082 = m_f0_;
                                let _e1083 = m_f0_;
                                let _e1085 = m_fscl;
                                let _e1089 = m_cube;
                                reflectivity = clamp(((((_e1082 * _e1083) * max(_e1085, 0.18f)) * max(_e1089, 0.2f)) * 1.4f), 0.012f, 0.065f);
                            }
                        } else {
                            let _e1098 = kIsInstPass;
                            let _e1100 = finish;
                            if (!(_e1098) && (_e1100 == 3i)) {
                                {
                                    let _e1105 = nv;
                                    let _e1106 = nv;
                                    sin2_t = (max((1f - (_e1105 * _e1106)), 0f) / 2.4025f);
                                    let _e1117 = sin2_t;
                                    cos_t = sqrt(max((1f - _e1117), 0f));
                                    let _e1123 = reg_fin;
                                    tt_scale = max(_e1123.y, 0.15f);
                                    let _e1128 = reg_fin;
                                    tt_bias = _e1128.z;
                                    let _e1131 = reg_tt;
                                    tt_pow = max(_e1131.w, 1f);
                                    let _e1137 = cos_t;
                                    let _e1139 = tt_pow;
                                    let _e1147 = tt_scale;
                                    let _e1152 = tt_bias;
                                    fres = clamp(((pow((1f - _e1137), clamp((_e1139 * 0.25f), 0.8f, 5f)) * (1.35f + (_e1147 * 2.2f))) + _e1152), 0f, 1f);
                                    let _e1158 = paint_col;
                                    let _e1159 = reg_tt;
                                    let _e1161 = fres;
                                    paint_col = mix(_e1158, _e1159.xyz, vec3(_e1161));
                                    flake_boost = 1.15f;
                                    is_clearcoat = true;
                                    paint_metallic = 1f;
                                    paint_scale = 0.5f;
                                    gloss = 0.95f;
                                    reflectivity = 0.0465f;
                                }
                            } else {
                                let _e1170 = finish;
                                if (_e1170 == 4i) {
                                    {
                                        metal = 0.94f;
                                        gloss = 0.97f;
                                        reflectivity = 0.72f;
                                    }
                                } else {
                                    let _e1176 = kIsInstPass;
                                    let _e1178 = finish;
                                    if (!(_e1176) && (_e1178 == 5i)) {
                                        {
                                            let _e1182 = n_6;
                                            an_c = abs(_e1182);
                                            let _e1185 = an_c;
                                            let _e1187 = an_c;
                                            let _e1190 = an_c;
                                            let _e1192 = an_c;
                                            if ((_e1185.y >= _e1187.x) && (_e1190.y >= _e1192.z)) {
                                                let _e1196 = v_local_pos_1;
                                                local_76 = _e1196.xz;
                                            } else {
                                                let _e1198 = an_c;
                                                let _e1200 = an_c;
                                                if (_e1198.x >= _e1200.z) {
                                                    let _e1203 = v_local_pos_1;
                                                    local_75 = _e1203.zy;
                                                } else {
                                                    let _e1205 = v_local_pos_1;
                                                    local_75 = _e1205.xy;
                                                }
                                                let _e1208 = local_75;
                                                local_76 = _e1208;
                                            }
                                            let _e1210 = local_76;
                                            cuv = _e1210;
                                            let _e1212 = flags;
                                            if ((_e1212 & kFlagCarbonTex) != 0u) {
                                                {
                                                    let _e1216 = cuv;
                                                    cf_uv = (_e1216 * 12f);
                                                    let _e1220 = cf_uv;
                                                    let _e1221 = textureSample(slot1_tex, slot1_smp, _e1220);
                                                    cf_tex = _e1221;
                                                    let _e1223 = cf_uv;
                                                    let _e1224 = textureSample(normal_map_tex, normal_map_smp, _e1223);
                                                    cf_nm = (((_e1224.xy * 2f) - vec2(1f)) * 0.85f);
                                                    let _e1235 = cf_nm;
                                                    let _e1236 = cf_nm;
                                                    cf_nz = sqrt(max((1f - dot(_e1235, _e1236)), 0.04f));
                                                    let _e1243 = T_frame;
                                                    let _e1244 = cf_nm;
                                                    let _e1247 = B_frame;
                                                    let _e1248 = cf_nm;
                                                    let _e1252 = n_6;
                                                    let _e1253 = cf_nz;
                                                    n_6 = normalize((((_e1243 * _e1244.x) + (_e1247 * _e1248.y)) + (_e1252 * _e1253)));
                                                    let _e1257 = view;
                                                    let _e1259 = n_6;
                                                    r = reflect(-(_e1257), _e1259);
                                                    let _e1261 = n_6;
                                                    let _e1262 = view;
                                                    nv = clamp(dot(_e1261, _e1262), 0f, 1f);
                                                    let _e1267 = paint_col;
                                                    let _e1270 = paint_col;
                                                    let _e1273 = cf_tex;
                                                    paint_col = mix((_e1267 * 0.22f), (_e1270 * 0.62f), vec3(_e1273.w));
                                                }
                                            } else {
                                                {
                                                    let _e1277 = v_local_pos_1;
                                                    let _e1281 = v_local_pos_1;
                                                    wuv = ((_e1277.xz * 55f) + (_e1281.yy * 55f));
                                                    let _e1287 = wuv;
                                                    let _e1290 = wuv;
                                                    weave = (sin(_e1287.x) * cos(_e1290.y));
                                                    let _e1295 = paint_col;
                                                    let _e1298 = paint_col;
                                                    let _e1303 = weave;
                                                    paint_col = mix((_e1295 * 0.22f), (_e1298 * 0.52f), vec3((0.5f + (0.5f * _e1303))));
                                                }
                                            }
                                            is_clearcoat = true;
                                            coat_uses_smooth_normal = true;
                                            paint_metallic = 0.2f;
                                            paint_scale = 0.9f;
                                            gloss = 0.92f;
                                            reflectivity = 0.047f;
                                        }
                                    } else {
                                        let _e1314 = kAllowFullSpecial;
                                        let _e1315 = finish;
                                        if (_e1314 && (_e1315 == 6i)) {
                                            {
                                                let _e1319 = v_local_pos_1;
                                                let _e1323 = v_local_pos_1;
                                                let _e1327 = fbm((_e1323.xz * 6f));
                                                ring = sin((((_e1319.z * 16f) + (_e1327 * 4f)) * 3.14159f));
                                                let _e1335 = paint_col;
                                                let _e1338 = paint_col;
                                                let _e1343 = ring;
                                                paint_col = mix((_e1335 * 0.45f), (_e1338 * 1.05f), vec3((0.5f + (0.5f * _e1343))));
                                                is_clearcoat = true;
                                                paint_metallic = 0f;
                                                paint_scale = 1f;
                                                gloss = 0.78f;
                                                reflectivity = 0.047f;
                                            }
                                        } else {
                                            let _e1353 = kAllowFullSpecial;
                                            let _e1354 = finish;
                                            if (_e1353 && (_e1354 == 7i)) {
                                                {
                                                    let _e1358 = v_local_pos_1;
                                                    let _e1362 = v_local_pos_1;
                                                    let _e1368 = fbm(((_e1358.xz * 3.2f) + vec2((_e1362.y * 2.4f))));
                                                    c1_ = _e1368;
                                                    let _e1370 = v_local_pos_1;
                                                    let _e1374 = v_local_pos_1;
                                                    let _e1383 = fbm((((_e1370.xz * 5.8f) - vec2((_e1374.y * 3.1f))) + vec2(7.3f)));
                                                    c2_ = _e1383;
                                                    let _e1385 = paint_col;
                                                    dark_c = (_e1385 * 0.3f);
                                                    let _e1389 = paint_col;
                                                    let _e1390 = reg_tt;
                                                    mid_c = mix(_e1389, _e1390.xyz, vec3(0.6f));
                                                    let _e1396 = c1_;
                                                    if (_e1396 < 0.42f) {
                                                        let _e1399 = dark_c;
                                                        local_78 = _e1399;
                                                    } else {
                                                        let _e1400 = c2_;
                                                        if (_e1400 > 0.56f) {
                                                            let _e1403 = mid_c;
                                                            local_77 = _e1403;
                                                        } else {
                                                            let _e1404 = paint_col;
                                                            local_77 = _e1404;
                                                        }
                                                        let _e1406 = local_77;
                                                        local_78 = _e1406;
                                                    }
                                                    let _e1408 = local_78;
                                                    paint_col = _e1408;
                                                    metal = 0f;
                                                    gloss = 0.18f;
                                                    reflectivity = 0.02f;
                                                }
                                            } else {
                                                {
                                                    is_clearcoat = true;
                                                    reflectivity = 0.047f;
                                                    gloss = 0.95f;
                                                    let _e1415 = flags;
                                                    if ((_e1415 & kFlagMetallic) != 0u) {
                                                        {
                                                            paint_metallic = 1f;
                                                            paint_scale = 0.5f;
                                                            flake_boost = 0.72f;
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    let _e1422 = use_reg;
                    let _e1424 = finish;
                    let _e1427 = finish;
                    let _e1431 = finish;
                    if (!(_e1422) && (((_e1424 == 0i) || (_e1427 == 1i)) || (_e1431 == 2i))) {
                        {
                            let _e1436 = kIsInstPass;
                            let _e1438 = flags;
                            if (!(_e1436) && ((_e1438 & kFlagInstanced) == 0u)) {
                                {
                                    let _e1443 = frame;
                                    m_scale = _e1443.paint_shader_d.y;
                                    let _e1447 = m_scale;
                                    if (_e1447 > 0.001f) {
                                        {
                                            let _e1450 = frame;
                                            m_pow = clamp(_e1450.paint_shader_c.w, 0.25f, 16f);
                                            let _e1457 = frame;
                                            m_bias = _e1457.paint_shader_d.x;
                                            let _e1462 = nv;
                                            let _e1464 = m_pow;
                                            let _e1466 = m_scale;
                                            let _e1468 = m_bias;
                                            m_t = clamp(((pow((1f - _e1462), _e1464) * _e1466) + _e1468), 0f, 1f);
                                            let _e1474 = paint_col;
                                            let _e1475 = frame;
                                            let _e1478 = m_t;
                                            let _e1480 = t0_;
                                            paint_col = mix(_e1474, _e1475.paint_shader_c.xyz, vec3((_e1478 * (1f - _e1480.w))));
                                        }
                                    }
                                }
                            } else {
                                let _e1486 = finish;
                                if (_e1486 == 1i) {
                                    {
                                        let _e1489 = paint_col;
                                        inst_flop = (_e1489 * vec3<f32>(0.58f, 0.6f, 0.68f));
                                        let _e1497 = nv;
                                        m_t_1 = clamp((pow((1f - _e1497), 3.2f) * 0.28f), 0f, 0.45f);
                                        let _e1507 = paint_col;
                                        let _e1508 = inst_flop;
                                        let _e1509 = m_t_1;
                                        let _e1511 = t0_;
                                        paint_col = mix(_e1507, _e1508, vec3((_e1509 * (1f - _e1511.w))));
                                    }
                                }
                            }
                        }
                    }
                    let _e1517 = flags;
                    if ((_e1517 & kFlagStripe) != 0u) {
                        let _e1521 = t0_;
                        let _e1523 = stripe_rgb;
                        local_79 = (_e1521.xyz * _e1523);
                    } else {
                        let _e1525 = t0_;
                        local_79 = _e1525.xyz;
                    }
                    let _e1528 = local_79;
                    texel = _e1528;
                    let _e1530 = paint_col;
                    let _e1531 = texel;
                    let _e1532 = t0_;
                    base = mix(_e1530, _e1531, vec3(_e1532.w));
                    let _e1536 = use_reg;
                    let _e1538 = draw;
                    let _e1544 = finish;
                    let _e1547 = finish;
                    let _e1551 = finish;
                    let _e1556 = xml_paint_scale;
                    if (((!(_e1536) && (_e1538.params.w <= 0.5f)) && (((_e1544 == 0i) || (_e1547 == 1i)) || (_e1551 == 2i))) && (abs((_e1556 - 1f)) > 0.01f)) {
                        {
                            let _e1563 = xml_paint_scale;
                            paint_scale = _e1563;
                        }
                    }
                    let _e1564 = paint_metallic;
                    let _e1566 = t0_;
                    paint_metallic = (_e1564 * (1f - _e1566.w));
                    let _e1570 = paint_scale;
                    let _e1572 = t0_;
                    paint_scale = mix(_e1570, 1f, _e1572.w);
                    let _e1575 = flags;
                    if ((_e1575 & kFlagRaceLivery) != 0u) {
                        {
                            let _e1579 = t0_;
                            base = _e1579.xyz;
                            paint_metallic = 0f;
                            paint_scale = 1f;
                        }
                    }
                    let _e1583 = kIsInstPass;
                    if !(_e1583) {
                        {
                            let _e1585 = flags;
                            let _e1589 = frame;
                            if (((_e1585 & kFlagLivery) != 0u) && (_e1589.options.z > 1.5f)) {
                                {
                                    let _e1595 = v_uv0_1;
                                    let _e1596 = textureSample(livery_tex, livery_smp, _e1595);
                                    liv = _e1596;
                                    let _e1598 = liv;
                                    let _e1601 = t0_;
                                    mask_a = (_e1598.w * (1f - _e1601.w));
                                    let _e1606 = base;
                                    let _e1607 = liv;
                                    let _e1609 = mask_a;
                                    base = mix(_e1606, _e1607.xyz, vec3(_e1609));
                                    let _e1612 = paint_metallic;
                                    let _e1614 = mask_a;
                                    paint_metallic = (_e1612 * (1f - (_e1614 * 0.85f)));
                                    let _e1619 = paint_scale;
                                    let _e1621 = mask_a;
                                    paint_scale = mix(_e1619, 1f, _e1621);
                                    let _e1623 = metal;
                                    let _e1625 = mask_a;
                                    metal = mix(_e1623, 0.04f, (_e1625 * 0.85f));
                                    let _e1629 = gloss;
                                    let _e1631 = mask_a;
                                    gloss = mix(_e1629, 0.9f, (_e1631 * 0.75f));
                                }
                            } else {
                                let _e1635 = flags;
                                let _e1639 = frame;
                                if (((_e1635 & kFlagLivery) != 0u) && (_e1639.options.z > 0.5f)) {
                                    {
                                        let _e1645 = base;
                                        let _e1651 = v_uv0_1;
                                        let _e1652 = textureSample(livery_tex, livery_smp, _e1651);
                                        let _e1656 = t0_;
                                        base = mix(_e1645, vec3<f32>(1f, 0f, 1f), vec3(((0.5f * _e1652.x) * (1f - _e1656.w))));
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                let _e1662 = kAllowOpaqueMats;
                let _e1663 = klass;
                if (_e1662 && (_e1663 == kCaliper)) {
                    {
                        let _e1666 = draw_tint;
                        let _e1668 = t0_;
                        let _e1670 = t0_;
                        base = mix(_e1666.xyz, _e1668.xyz, vec3(_e1670.w));
                        gloss = 0.65f;
                    }
                } else {
                    let _e1675 = kIsGlassAdd;
                    let _e1676 = kIsGlassBlend;
                    let _e1681 = klass;
                    if (((_e1675 || _e1676) || (kCarPassMode == 0i)) && (_e1681 == kGlass)) {
                        {
                            let _e1684 = kIsGlassAdd;
                            if _e1684 {
                                {
                                    let _e1685 = draw_tint;
                                    base = _e1685.xyz;
                                    gloss = 0.98f;
                                    alpha_2 = 1f;
                                }
                            } else {
                                let _e1689 = submat;
                                if (_e1689 == 6u) {
                                    {
                                        base = vec3<f32>(0.04f, 0.028f, 0.018f);
                                        reflectivity = 0.02f;
                                        gloss = 0.35f;
                                        let _e1698 = flags;
                                        if ((_e1698 & kFlagSlot1_) != 0u) {
                                            let _e1702 = t1_;
                                            local_80 = (_e1702.w * 0.18f);
                                        } else {
                                            local_80 = 0.025f;
                                        }
                                        let _e1708 = local_80;
                                        alpha_2 = _e1708;
                                        let _e1709 = alpha_2;
                                        if (_e1709 <= 0.005f) {
                                            discard;
                                        }
                                    }
                                } else {
                                    let _e1712 = flags;
                                    if ((_e1712 & kFlagCover) != 0u) {
                                        {
                                            let _e1716 = draw_tint;
                                            let _e1720 = draw_tint;
                                            is_red_1 = ((_e1716.x > 0.15f) && (_e1720.y < 0.05f));
                                            let _e1726 = draw_tint;
                                            let _e1730 = draw_tint;
                                            let _e1735 = draw_tint;
                                            is_amber_1 = (((_e1726.x > 0.35f) && (_e1730.y > 0.1f)) && (_e1735.z < 0.05f));
                                            let _e1741 = submat;
                                            if (_e1741 == 7u) {
                                                {
                                                    let _e1744 = flags;
                                                    let _e1748 = draw;
                                                    if (((_e1744 & kFlagSlot1_) != 0u) && (_e1748.params.w > 0.01f)) {
                                                        {
                                                            let _e1754 = draw;
                                                            opacity_1 = clamp(_e1754.params.w, 0f, 1f);
                                                            let _e1761 = t1_;
                                                            let _e1765 = opacity_1;
                                                            let _e1772 = clamp((_e1761.xyz * mix(1f, 0.16f, _e1765)), vec3(0.02f), vec3(1f));
                                                            out_color = vec4<f32>(_e1772.x, _e1772.y, _e1772.z, 1f);
                                                            return;
                                                        }
                                                    }
                                                    let _e1778 = flags;
                                                    if ((_e1778 & kFlagSlot1_) != 0u) {
                                                        let _e1784 = t1_;
                                                        local_81 = mix(vec3(1f), _e1784.xyz, vec3(0.25f));
                                                    } else {
                                                        local_81 = vec3(1f);
                                                    }
                                                    let _e1792 = local_81;
                                                    lens_tex_1 = _e1792;
                                                    let _e1794 = is_red_1;
                                                    if _e1794 {
                                                        local_83 = vec3<f32>(0.62f, 0.06f, 0.04f);
                                                    } else {
                                                        let _e1799 = is_amber_1;
                                                        if _e1799 {
                                                            local_82 = vec3<f32>(0.76f, 0.38f, 0.06f);
                                                        } else {
                                                            local_82 = vec3<f32>(0.88f, 0.9f, 0.93f);
                                                        }
                                                        let _e1809 = local_82;
                                                        local_83 = _e1809;
                                                    }
                                                    let _e1811 = local_83;
                                                    trans_1 = _e1811;
                                                    let _e1813 = trans_1;
                                                    let _e1814 = lens_tex_1;
                                                    trans_1 = clamp((_e1813 * _e1814), vec3(0.03f), vec3(1f));
                                                    let _e1821 = trans_1;
                                                    out_color = vec4<f32>(_e1821.x, _e1821.y, _e1821.z, 1f);
                                                    return;
                                                }
                                            }
                                            let _e1827 = draw_tint;
                                            base = _e1827.xyz;
                                            let _e1829 = is_red_1;
                                            if _e1829 {
                                                local_85 = 0.06f;
                                            } else {
                                                let _e1831 = is_amber_1;
                                                if _e1831 {
                                                    local_84 = 0.05f;
                                                } else {
                                                    local_84 = 0.08f;
                                                }
                                                let _e1835 = local_84;
                                                local_85 = _e1835;
                                            }
                                            let _e1837 = local_85;
                                            reflectivity = _e1837;
                                            gloss = 0.98f;
                                            let _e1839 = is_red_1;
                                            if _e1839 {
                                                local_87 = 0.65f;
                                            } else {
                                                let _e1841 = is_amber_1;
                                                if _e1841 {
                                                    local_86 = 0.45f;
                                                } else {
                                                    local_86 = 0.16f;
                                                }
                                                let _e1845 = local_86;
                                                local_87 = _e1845;
                                            }
                                            let _e1847 = local_87;
                                            alpha_2 = _e1847;
                                        }
                                    } else {
                                        {
                                            let _e1848 = submat;
                                            is_windshield = (_e1848 == 20u);
                                            let _e1852 = submat;
                                            is_instrument_glass = (_e1852 == 9u);
                                            let _e1856 = frame;
                                            let _e1861 = flags;
                                            cockpit_interior_glass = ((_e1856.shadow_bias.y > 0.5f) && ((_e1861 & kFlagInstanced) == 0u));
                                            let _e1867 = flags;
                                            if ((_e1867 & kFlagInstanced) == 0u) {
                                                let _e1871 = frame;
                                                local_88 = clamp(_e1871.paint_finish.w, 0f, 1f);
                                            } else {
                                                local_88 = 0f;
                                            }
                                            let _e1879 = local_88;
                                            raw_wtint = _e1879;
                                            let _e1881 = is_instrument_glass;
                                            if _e1881 {
                                                local_90 = 0f;
                                            } else {
                                                let _e1883 = is_windshield;
                                                if _e1883 {
                                                    let _e1884 = raw_wtint;
                                                    local_89 = (_e1884 * 0.15f);
                                                } else {
                                                    let _e1887 = raw_wtint;
                                                    local_89 = _e1887;
                                                }
                                                let _e1889 = local_89;
                                                local_90 = _e1889;
                                            }
                                            let _e1891 = local_90;
                                            wtint = _e1891;
                                            let _e1893 = cockpit_interior_glass;
                                            if _e1893 {
                                                {
                                                    let _e1894 = wtint;
                                                    wtint = (_e1894 * 0.25f);
                                                }
                                            }
                                            let _e1905 = wtint;
                                            base = mix(vec3<f32>(0f, 0.01f, 0.0072f), vec3<f32>(0.001f, 0.003f, 0.0025f), vec3(_e1905));
                                            let _e1908 = cockpit_interior_glass;
                                            if _e1908 {
                                                local_91 = 0.018f;
                                            } else {
                                                local_91 = 0.047f;
                                            }
                                            let _e1912 = local_91;
                                            reflectivity = _e1912;
                                            gloss = 0.97f;
                                            let _e1914 = is_instrument_glass;
                                            if _e1914 {
                                                local_93 = 0.1f;
                                            } else {
                                                let _e1916 = is_windshield;
                                                if _e1916 {
                                                    let _e1919 = raw_wtint;
                                                    local_92 = mix(0.18f, 0.28f, _e1919);
                                                } else {
                                                    let _e1923 = wtint;
                                                    local_92 = mix(0.48f, 0.9f, _e1923);
                                                }
                                                let _e1926 = local_92;
                                                local_93 = _e1926;
                                            }
                                            let _e1928 = local_93;
                                            alpha_2 = _e1928;
                                            let _e1929 = cockpit_interior_glass;
                                            if _e1929 {
                                                {
                                                    let _e1930 = alpha_2;
                                                    let _e1931 = is_windshield;
                                                    if _e1931 {
                                                        local_94 = 0.35f;
                                                    } else {
                                                        local_94 = 0.45f;
                                                    }
                                                    let _e1935 = local_94;
                                                    alpha_2 = (_e1930 * _e1935);
                                                }
                                            }
                                            let _e1937 = flags;
                                            if ((_e1937 & kFlagLampEmissive) != 0u) {
                                                {
                                                    let _e1941 = draw_tint;
                                                    emissive = _e1941.xyz;
                                                }
                                            }
                                            let _e1943 = flags;
                                            let _e1947 = submat;
                                            if (((_e1943 & kFlagInstanced) == 0u) && (_e1947 != 9u)) {
                                                {
                                                    let _e1953 = submat;
                                                    if (_e1953 == 20u) {
                                                        {
                                                            let _e1956 = frame;
                                                            let _e1961 = frame;
                                                            win_dmg = max(_e1956.damage_dirt.z, smoothstep(0.25f, 0.92f, _e1961.damage_zones.x));
                                                        }
                                                    } else {
                                                        let _e1966 = submat;
                                                        if (_e1966 == 21u) {
                                                            {
                                                                let _e1971 = frame;
                                                                win_dmg = smoothstep(0.22f, 0.92f, _e1971.damage_zones.y);
                                                            }
                                                        } else {
                                                            let _e1975 = submat;
                                                            if (_e1975 == 22u) {
                                                                {
                                                                    let _e1980 = frame;
                                                                    win_dmg = smoothstep(0.22f, 0.92f, _e1980.damage_zones.z);
                                                                }
                                                            } else {
                                                                let _e1984 = submat;
                                                                if (_e1984 == 23u) {
                                                                    {
                                                                        let _e1989 = frame;
                                                                        win_dmg = smoothstep(0.22f, 0.92f, _e1989.damage_zones.w);
                                                                    }
                                                                } else {
                                                                    let _e1993 = v_uv0_1;
                                                                    if (_e1993.x < 0.5f) {
                                                                        {
                                                                            let _e1997 = frame;
                                                                            let _e2002 = frame;
                                                                            win_dmg = max(_e1997.damage_dirt.z, smoothstep(0.25f, 0.92f, _e2002.damage_zones.x));
                                                                        }
                                                                    } else {
                                                                        let _e2007 = v_local_pos_1;
                                                                        let _e2011 = v_local_pos_1;
                                                                        if ((_e2007.z > 0.55f) && (abs(_e2011.x) < 0.65f)) {
                                                                            {
                                                                                let _e2019 = frame;
                                                                                win_dmg = smoothstep(0.22f, 0.92f, _e2019.damage_zones.y);
                                                                            }
                                                                        } else {
                                                                            let _e2023 = v_local_pos_1;
                                                                            if (_e2023.x < -0.4f) {
                                                                                {
                                                                                    let _e2030 = frame;
                                                                                    win_dmg = smoothstep(0.22f, 0.92f, _e2030.damage_zones.z);
                                                                                }
                                                                            } else {
                                                                                let _e2034 = v_local_pos_1;
                                                                                if (_e2034.x > 0.4f) {
                                                                                    {
                                                                                        let _e2040 = frame;
                                                                                        win_dmg = smoothstep(0.22f, 0.92f, _e2040.damage_zones.w);
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                    let _e2044 = win_dmg;
                                                    if (_e2044 > 0.04f) {
                                                        {
                                                            let _e2047 = v_uv0_1;
                                                            guv = clamp(_e2047, vec2(0.002f), vec2(0.998f));
                                                            let _e2054 = guv;
                                                            let _e2055 = textureSample(shared_glass_crack_tex, shared_glass_crack_smp, _e2054);
                                                            gt = _e2055;
                                                            let _e2057 = submat;
                                                            let _e2060 = submat;
                                                            let _e2064 = submat;
                                                            let _e2068 = guv;
                                                            tempered = ((((_e2057 == 21u) || (_e2060 == 22u)) || (_e2064 == 23u)) || (_e2068.x >= 0.5f));
                                                            let _e2074 = tempered;
                                                            let _e2075 = win_dmg;
                                                            let _e2079 = gt;
                                                            if ((_e2074 && (_e2075 > 0.72f)) && (_e2079.w < 0.5f)) {
                                                                {
                                                                    discard;
                                                                }
                                                            }
                                                            let _e2084 = gt;
                                                            let _e2086 = gt;
                                                            let _e2088 = gt;
                                                            crack_rgb = max(_e2084.x, max(_e2086.y, _e2088.z));
                                                            let _e2093 = tempered;
                                                            let _e2094 = win_dmg;
                                                            if (_e2093 && (_e2094 <= 0.72f)) {
                                                                {
                                                                    let _e2098 = guv;
                                                                    let _e2109 = guv;
                                                                    spider_uv = vec2<f32>(clamp((((_e2098.x - 0.5f) * 0.96f) + 0.02f), 0.004f, 0.496f), _e2109.y);
                                                                    let _e2113 = spider_uv;
                                                                    let _e2114 = textureSample(shared_glass_crack_tex, shared_glass_crack_smp, _e2113);
                                                                    sp = _e2114.xyz;
                                                                    let _e2117 = crack_rgb;
                                                                    let _e2118 = sp;
                                                                    let _e2120 = sp;
                                                                    let _e2122 = sp;
                                                                    crack_rgb = max(_e2117, max(_e2118.x, max(_e2120.y, _e2122.z)));
                                                                }
                                                            }
                                                            let _e2129 = win_dmg;
                                                            dmg_vis = smoothstep(0.04f, 0.85f, _e2129);
                                                            let _e2134 = dmg_vis;
                                                            let _e2137 = crack_rgb;
                                                            let _e2139 = dmg_vis;
                                                            vein = (smoothstep(mix(0.3f, 0.08f, _e2134), 0.6f, _e2137) * _e2139);
                                                            let _e2142 = vein;
                                                            glass_crack_vein = _e2142;
                                                            let _e2143 = base;
                                                            let _e2148 = vein;
                                                            base = mix(_e2143, vec3<f32>(0.46f, 0.54f, 0.52f), vec3((_e2148 * 0.7f)));
                                                            let _e2153 = alpha_2;
                                                            let _e2154 = vein;
                                                            alpha_2 = clamp((_e2153 + (_e2154 * 0.36f)), 0f, 0.88f);
                                                            let _e2161 = gloss;
                                                            let _e2163 = vein;
                                                            gloss = mix(_e2161, 0.3f, _e2163);
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    } else {
                        let _e2165 = kAllowOpaqueMats;
                        let _e2166 = klass;
                        if (_e2165 && (_e2166 == kLamp)) {
                            {
                                let _e2169 = flags;
                                if ((_e2169 & kFlagSlot1_) != 0u) {
                                    let _e2173 = t1_;
                                    local_95 = _e2173.xyz;
                                } else {
                                    let _e2175 = t0_;
                                    local_95 = _e2175.xyz;
                                }
                                let _e2178 = local_95;
                                base = _e2178;
                                let _e2179 = flags;
                                lamp_emissive = ((_e2179 & kFlagLampEmissive) != 0u);
                                let _e2184 = lamp_emissive;
                                if _e2184 {
                                    local_96 = 0.3f;
                                } else {
                                    local_96 = 0.14f;
                                }
                                let _e2188 = local_96;
                                reflectivity = _e2188;
                                let _e2189 = lamp_emissive;
                                if _e2189 {
                                    local_97 = 0.85f;
                                } else {
                                    local_97 = 0.62f;
                                }
                                let _e2193 = local_97;
                                gloss = _e2193;
                                let _e2194 = lamp_emissive;
                                if _e2194 {
                                    local_98 = 0.5f;
                                } else {
                                    local_98 = 0.35f;
                                }
                                let _e2198 = local_98;
                                metal = _e2198;
                                let _e2199 = lamp_emissive;
                                if !(_e2199) {
                                    {
                                        let _e2201 = base;
                                        base = (_e2201 * 0.28f);
                                    }
                                }
                                let _e2206 = kIsInstPass;
                                let _e2208 = flags;
                                if (!(_e2206) && ((_e2208 & kFlagInstanced) == 0u)) {
                                    {
                                        let _e2213 = v_local_pos_1;
                                        is_front = (_e2213.z < 0f);
                                        let _e2218 = v_local_pos_1;
                                        is_left = (_e2218.x < 0f);
                                        let _e2223 = is_front;
                                        if _e2223 {
                                            let _e2224 = is_left;
                                            if _e2224 {
                                                let _e2225 = frame;
                                                local_99 = _e2225.damage_corners.x;
                                            } else {
                                                let _e2228 = frame;
                                                local_99 = _e2228.damage_corners.y;
                                            }
                                            let _e2232 = local_99;
                                            local_101 = _e2232;
                                        } else {
                                            let _e2233 = is_left;
                                            if _e2233 {
                                                let _e2234 = frame;
                                                local_100 = _e2234.damage_corners.z;
                                            } else {
                                                let _e2237 = frame;
                                                local_100 = _e2237.damage_corners.w;
                                            }
                                            let _e2241 = local_100;
                                            local_101 = _e2241;
                                        }
                                        let _e2243 = local_101;
                                        corner_dmg = _e2243;
                                        let _e2245 = corner_dmg;
                                        let _e2248 = frame;
                                        if ((_e2245 <= 0.001f) && (_e2248.damage_dirt.w > 0.01f)) {
                                            {
                                                let _e2256 = v_local_pos_1;
                                                let _e2260 = frame;
                                                lf = (smoothstep(0.55f, 1.75f, -(_e2256.z)) * _e2260.damage_zones.x);
                                                let _e2267 = v_local_pos_1;
                                                let _e2270 = frame;
                                                lr = (smoothstep(0.55f, 1.75f, _e2267.z) * _e2270.damage_zones.y);
                                                let _e2277 = v_local_pos_1;
                                                let _e2281 = frame;
                                                ll = (smoothstep(0.35f, 0.88f, -(_e2277.x)) * _e2281.damage_zones.z);
                                                let _e2288 = v_local_pos_1;
                                                let _e2291 = frame;
                                                lri = (smoothstep(0.35f, 0.88f, _e2288.x) * _e2291.damage_zones.w);
                                                let _e2296 = lf;
                                                let _e2297 = lr;
                                                let _e2301 = ll;
                                                let _e2302 = lri;
                                                let _e2310 = frame;
                                                corner_dmg = (clamp(((max(_e2296, _e2297) * 0.72f) + (max(_e2301, _e2302) * 0.35f)), 0f, 1f) * _e2310.damage_dirt.w);
                                            }
                                        }
                                        let _e2314 = corner_dmg;
                                        if (_e2314 >= 0.45f) {
                                            {
                                                let _e2319 = corner_dmg;
                                                shatter = smoothstep(0.45f, 0.78f, _e2319);
                                                lamp_alive = 0f;
                                                let _e2323 = base;
                                                let _e2326 = shatter;
                                                base = (_e2323 * mix(0.55f, 0.25f, _e2326));
                                                let _e2329 = gloss;
                                                let _e2332 = shatter;
                                                gloss = (_e2329 * mix(0.45f, 0.18f, _e2332));
                                            }
                                        } else {
                                            let _e2335 = corner_dmg;
                                            if (_e2335 > 0.22f) {
                                                {
                                                    let _e2342 = corner_dmg;
                                                    lamp_alive = mix(1f, 0.65f, smoothstep(0.22f, 0.45f, _e2342));
                                                }
                                            }
                                        }
                                    }
                                }
                                let _e2345 = flags;
                                if ((_e2345 & kFlagLampEmissive) != 0u) {
                                    {
                                        let _e2349 = base;
                                        let _e2351 = base;
                                        let _e2353 = base;
                                        peak = max(_e2349.x, max(_e2351.y, _e2353.z));
                                        let _e2362 = peak;
                                        lens_detail = mix(0.65f, 1.3f, smoothstep(0.02f, 0.6f, _e2362));
                                        let _e2368 = nv;
                                        ang = (0.65f + (0.35f * pow(_e2368, 0.85f)));
                                        let _e2376 = frame;
                                        lamp_hdr_gain = mix(1.85f, 3.15f, clamp(_e2376.sky_color.w, 0f, 1f));
                                        let _e2384 = draw_tint;
                                        let _e2386 = lens_detail;
                                        let _e2388 = ang;
                                        if kLinearOut {
                                            let _e2390 = lamp_hdr_gain;
                                            local_102 = _e2390;
                                        } else {
                                            local_102 = 0.95f;
                                        }
                                        let _e2393 = local_102;
                                        let _e2395 = lamp_alive;
                                        emissive = ((((_e2384.xyz * _e2386) * _e2388) * _e2393) * _e2395);
                                    }
                                }
                            }
                        } else {
                            let _e2397 = kAllowOpaqueMats;
                            let _e2398 = klass;
                            let _e2400 = kAllowFullSpecial;
                            let _e2401 = klass;
                            if (_e2397 && ((_e2398 == kInterior) || (_e2400 && (_e2401 == kGauge)))) {
                                {
                                    let _e2406 = flags;
                                    let _e2410 = flags;
                                    let _e2415 = t1_;
                                    if ((((_e2406 & kFlagCutout) != 0u) && ((_e2410 & kFlagSlot1_) != 0u)) && (_e2415.w < 0.5f)) {
                                        discard;
                                    }
                                    let _e2420 = flags;
                                    if ((_e2420 & kFlagSlot1_) != 0u) {
                                        let _e2424 = t1_;
                                        local_103 = _e2424.xyz;
                                    } else {
                                        let _e2426 = t0_;
                                        local_103 = _e2426.xyz;
                                    }
                                    let _e2429 = local_103;
                                    base = _e2429;
                                    let _e2430 = frame;
                                    head_amt = clamp(_e2430.cockpit_mfd_ext.w, 0f, 1f);
                                    let _e2437 = frame;
                                    gauge_scale = clamp((_e2437.paint_shader_d.w / 3f), 0f, 3f);
                                    let _e2448 = frame;
                                    let _e2451 = frame;
                                    gauge_night_atten = mix(1f, 0.12f, clamp(max(_e2448.sky_color.w, _e2451.ground_color.w), 0f, 1f));
                                    let _e2460 = kAllowFullSpecial;
                                    let _e2461 = submat;
                                    if (_e2460 && (_e2461 == 15u)) {
                                        {
                                            let _e2469 = base;
                                            base = mix(vec3<f32>(0.78f, 0.12f, 0.025f), _e2469, vec3(0.25f));
                                            let _e2473 = flags;
                                            if ((_e2473 & kFlagLampEmissive) != 0u) {
                                                let _e2477 = draw_tint;
                                                let _e2479 = draw_tint;
                                                let _e2481 = draw_tint;
                                                local_104 = (max(_e2477.x, max(_e2479.y, _e2481.z)) * 0.35f);
                                            } else {
                                                let _e2487 = head_amt;
                                                let _e2488 = gauge_scale;
                                                local_104 = (_e2487 * _e2488);
                                            }
                                            let _e2491 = local_104;
                                            needle_emit = _e2491;
                                            let _e2497 = needle_emit;
                                            if kLinearOut {
                                                local_105 = 0.85f;
                                            } else {
                                                local_105 = 0.65f;
                                            }
                                            let _e2502 = local_105;
                                            let _e2504 = gauge_night_atten;
                                            emissive = (((vec3<f32>(0.95f, 0.18f, 0.04f) * _e2497) * _e2502) * _e2504);
                                            gloss = 0.35f;
                                        }
                                    } else {
                                        let _e2507 = kAllowFullSpecial;
                                        let _e2508 = submat;
                                        if (_e2507 && (_e2508 == 16u)) {
                                            {
                                                let _e2512 = draw;
                                                let _e2517 = draw;
                                                if ((_e2512.uv1_.y > 0.01f) && (_e2517.uv1_.w > 0.01f)) {
                                                    let _e2523 = v_local_pos_1;
                                                    let _e2525 = draw;
                                                    let _e2529 = draw;
                                                    local_106 = clamp(((_e2523.xy - _e2525.uv1_.xz) * _e2529.uv1_.yw), vec2(0f), vec2(1f));
                                                } else {
                                                    let _e2538 = v_uv0_1;
                                                    local_106 = clamp(_e2538, vec2(0f), vec2(1f));
                                                }
                                                let _e2545 = local_106;
                                                muv_2 = _e2545;
                                                let _e2547 = muv_2;
                                                let _e2548 = eval_cockpit_mfd(_e2547);
                                                mfd_lit = _e2548;
                                                let _e2554 = mfd_lit;
                                                base = (vec3<f32>(0.015f, 0.022f, 0.032f) + (_e2554 * 0.15f));
                                                if kLinearOut {
                                                    local_107 = 0.72f;
                                                } else {
                                                    local_107 = 0.65f;
                                                }
                                                let _e2561 = local_107;
                                                let _e2562 = gauge_night_atten;
                                                mfd_gain = (_e2561 * _e2562);
                                                let _e2565 = mfd_lit;
                                                let _e2566 = mfd_gain;
                                                emissive = (_e2565 * _e2566);
                                                gloss = 0.88f;
                                                reflectivity = 0.06f;
                                            }
                                        } else {
                                            let _e2570 = kAllowFullSpecial;
                                            let _e2571 = submat;
                                            if (_e2570 && (_e2571 == 17u)) {
                                                {
                                                    let _e2575 = flags;
                                                    if ((_e2575 & kFlagNoSlot0_) == 0u) {
                                                        let _e2579 = t0_;
                                                        local_108 = (_e2579.xyz * 0.35f);
                                                    } else {
                                                        local_108 = vec3<f32>(0.015f, 0.016f, 0.018f);
                                                    }
                                                    let _e2588 = local_108;
                                                    dial_bg = _e2588;
                                                    let _e2590 = flags;
                                                    if ((_e2590 & kFlagSlot1_) != 0u) {
                                                        let _e2594 = t1_;
                                                        local_109 = _e2594.xyz;
                                                    } else {
                                                        local_109 = vec3(0f);
                                                    }
                                                    let _e2599 = local_109;
                                                    mark = _e2599;
                                                    let _e2601 = dial_bg;
                                                    let _e2602 = mark;
                                                    base = max(_e2601, (_e2602 * 0.58f));
                                                    let _e2606 = flags;
                                                    if ((_e2606 & kFlagLampEmissive) != 0u) {
                                                        let _e2610 = draw_tint;
                                                        let _e2612 = draw_tint;
                                                        let _e2614 = draw_tint;
                                                        local_110 = (max(_e2610.x, max(_e2612.y, _e2614.z)) * 0.38f);
                                                    } else {
                                                        let _e2620 = head_amt;
                                                        let _e2621 = gauge_scale;
                                                        local_110 = (_e2620 * _e2621);
                                                    }
                                                    let _e2624 = local_110;
                                                    dial_emit = _e2624;
                                                    let _e2626 = mark;
                                                    let _e2627 = dial_emit;
                                                    if kLinearOut {
                                                        local_111 = 1.15f;
                                                    } else {
                                                        local_111 = 0.9f;
                                                    }
                                                    let _e2632 = local_111;
                                                    let _e2634 = gauge_night_atten;
                                                    emissive = (((_e2626 * _e2627) * _e2632) * _e2634);
                                                    gloss = 0.32f;
                                                }
                                            } else {
                                                let _e2637 = kAllowFullSpecial;
                                                let _e2639 = klass;
                                                if (!(_e2637) || (_e2639 == kInterior)) {
                                                    {
                                                        let _e2642 = flags;
                                                        if ((_e2642 & kFlagSlot1_) != 0u) {
                                                            {
                                                                let _e2646 = t1_;
                                                                let _e2648 = draw_tint;
                                                                base = (_e2646.xyz * _e2648.xyz);
                                                            }
                                                        } else {
                                                            {
                                                                let _e2651 = submat;
                                                                if (_e2651 == 5u) {
                                                                    local_112 = vec3<f32>(0.24f, 0.25f, 0.27f);
                                                                } else {
                                                                    local_112 = vec3<f32>(0.045f, 0.048f, 0.052f);
                                                                }
                                                                let _e2663 = local_112;
                                                                fallback_col = _e2663;
                                                                let _e2665 = fallback_col;
                                                                let _e2666 = draw_tint;
                                                                base = (_e2665 * _e2666.xyz);
                                                            }
                                                        }
                                                        let _e2669 = submat;
                                                        if (_e2669 == 5u) {
                                                            {
                                                                metal = 0.35f;
                                                                gloss = 0.4f;
                                                                reflectivity = 0.08f;
                                                            }
                                                        } else {
                                                            let _e2675 = submat;
                                                            if (_e2675 == 19u) {
                                                                {
                                                                    gloss = 0.62f;
                                                                    reflectivity = 0.05f;
                                                                }
                                                            } else {
                                                                let _e2680 = submat;
                                                                if (_e2680 == 23u) {
                                                                    {
                                                                        gloss = 0.04f;
                                                                        reflectivity = 0f;
                                                                    }
                                                                } else {
                                                                    {
                                                                        gloss = 0.14f;
                                                                        reflectivity = 0.02f;
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                } else {
                                                    {
                                                        let _e2687 = flags;
                                                        if ((_e2687 & kFlagSlot1_) != 0u) {
                                                            {
                                                                let _e2693 = t1_;
                                                                surround_a = smoothstep(0.15f, 0.55f, _e2693.w);
                                                                let _e2699 = t1_;
                                                                let _e2701 = t1_;
                                                                let _e2709 = t1_;
                                                                let _e2715 = t1_;
                                                                mint_excess = ((smoothstep(0.04f, 0.16f, (_e2699.y - (_e2701.x * 1.08f))) * smoothstep(0.12f, 0.26f, _e2709.y)) * smoothstep(0.08f, 0.22f, _e2715.z));
                                                                let _e2720 = surround_a;
                                                                let _e2722 = mint_excess;
                                                                keep_dial = (_e2720 * (1f - (_e2722 * 0.94f)));
                                                                let _e2732 = base;
                                                                let _e2733 = keep_dial;
                                                                base = mix(vec3<f32>(0.01f, 0.012f, 0.014f), _e2732, vec3(_e2733));
                                                                let _e2736 = flags;
                                                                if ((_e2736 & kFlagLampEmissive) != 0u) {
                                                                    {
                                                                        let _e2740 = base;
                                                                        let _e2741 = draw_tint;
                                                                        let _e2744 = keep_dial;
                                                                        let _e2746 = gauge_night_atten;
                                                                        emissive = (((_e2740 * _e2741.xyz) * _e2744) * _e2746);
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            let _e2748 = flags;
                                                            if ((_e2748 & kFlagLampEmissive) != 0u) {
                                                                {
                                                                    let _e2752 = base;
                                                                    let _e2753 = draw_tint;
                                                                    let _e2756 = gauge_night_atten;
                                                                    emissive = ((_e2752 * _e2753.xyz) * _e2756);
                                                                }
                                                            }
                                                        }
                                                        gloss = 0.28f;
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            } else {
                                let _e2759 = kAllowOpaqueMats;
                                let _e2760 = klass;
                                if (_e2759 && (_e2760 == kTyre)) {
                                    {
                                        let _e2763 = flags;
                                        if ((_e2763 & kFlagSlot1_) != 0u) {
                                            let _e2767 = t1_;
                                            local_113 = _e2767.xyz;
                                        } else {
                                            local_113 = vec3(0.035f);
                                        }
                                        let _e2772 = local_113;
                                        base = _e2772;
                                        let _e2775 = kIsInstPass;
                                        let _e2777 = flags;
                                        if (!(_e2775) && ((_e2777 & kFlagInstanced) == 0u)) {
                                            {
                                                let _e2782 = frame;
                                                tyre_dirt_amt = _e2782.damage_dirt.y;
                                            }
                                        } else {
                                            let _e2785 = kIsInstPass;
                                            let _e2786 = flags;
                                            if (_e2785 || ((_e2786 & kFlagInstanced) != 0u)) {
                                                {
                                                    let _e2791 = v_instance_1;
                                                    let _e2793 = global.car_instances[_e2791];
                                                    td_bits = u32(round(max(_e2793.pad.w, 0f)));
                                                    let _e2801 = td_bits;
                                                    tyre_dirt_amt = (f32(((_e2801 >> 8u) & 255u)) * 0.003921569f);
                                                }
                                            }
                                        }
                                        let _e2811 = tyre_dirt_amt;
                                        if (_e2811 > 0.01f) {
                                            {
                                                let _e2814 = kIsPlayerDrive;
                                                let _e2815 = kIsInstPass;
                                                if (_e2814 || _e2815) {
                                                    let _e2819 = v_local_pos_1;
                                                    let _e2823 = v_local_pos_1;
                                                    let _e2830 = v_local_pos_1;
                                                    local_114 = (0.5f + ((0.5f * sin(((_e2819.y * 34f) + (_e2823.z * 29f)))) * cos((_e2830.x * 23f))));
                                                } else {
                                                    let _e2837 = v_local_pos_1;
                                                    let _e2841 = v_local_pos_1;
                                                    let _e2845 = v_local_pos_1;
                                                    let _e2852 = fbm(((_e2837.yz * 18f) + vec2<f32>((_e2841.x * 14f), (-(_e2845.x) * 11f))));
                                                    local_114 = _e2852;
                                                }
                                                let _e2854 = local_114;
                                                mud_n = _e2854;
                                                let _e2856 = tyre_dirt_amt;
                                                let _e2859 = mud_n;
                                                mud = clamp((_e2856 * (0.55f + (0.65f * _e2859))), 0f, 0.88f);
                                                let _e2867 = base;
                                                let _e2872 = mud;
                                                base = mix(_e2867, vec3<f32>(0.16f, 0.11f, 0.065f), vec3(_e2872));
                                            }
                                        }
                                        reflectivity = 0.035f;
                                        gloss = 0.18f;
                                    }
                                } else {
                                    let _e2877 = kAllowOpaqueMats;
                                    let _e2878 = kIsGlassBlend;
                                    let _e2880 = klass;
                                    if ((_e2877 || _e2878) && (_e2880 == kRim)) {
                                        {
                                            let _e2883 = submat;
                                            if (_e2883 == 1u) {
                                                local_119 = vec3<f32>(0.76f, 0.78f, 0.82f);
                                            } else {
                                                let _e2890 = submat;
                                                if (_e2890 == 2u) {
                                                    local_118 = vec3<f32>(0.055f, 0.06f, 0.065f);
                                                } else {
                                                    let _e2897 = submat;
                                                    let _e2900 = submat;
                                                    if ((_e2897 == 3u) || (_e2900 == 13u)) {
                                                        local_117 = vec3<f32>(0.36f, 0.37f, 0.39f);
                                                    } else {
                                                        let _e2908 = submat;
                                                        if (_e2908 == 14u) {
                                                            local_116 = vec3<f32>(0.14f, 0.145f, 0.155f);
                                                        } else {
                                                            let _e2915 = submat;
                                                            if (_e2915 == 4u) {
                                                                local_115 = vec3<f32>(0.46f, 0.48f, 0.52f);
                                                            } else {
                                                                local_115 = vec3<f32>(0.56f, 0.58f, 0.62f);
                                                            }
                                                            let _e2927 = local_115;
                                                            local_116 = _e2927;
                                                        }
                                                        let _e2929 = local_116;
                                                        local_117 = _e2929;
                                                    }
                                                    let _e2931 = local_117;
                                                    local_118 = _e2931;
                                                }
                                                let _e2933 = local_118;
                                                local_119 = _e2933;
                                            }
                                            let _e2935 = local_119;
                                            rim_default = _e2935;
                                            let _e2937 = kIsInstPass;
                                            let _e2939 = frame;
                                            let _e2945 = flags;
                                            if ((!(_e2937) && (_e2939.rim_shader.w > 0.5f)) && ((_e2945 & kFlagInstanced) == 0u)) {
                                                let _e2950 = frame;
                                                local_120 = _e2950.rim_tint_dirt.xyz;
                                            } else {
                                                local_120 = vec3(1f);
                                            }
                                            let _e2956 = local_120;
                                            rim_xml_tint = _e2956;
                                            let _e2958 = submat;
                                            let _e2961 = submat;
                                            let _e2965 = submat;
                                            let _e2969 = submat;
                                            is_brake_or_hub = ((((_e2958 == 3u) || (_e2961 == 4u)) || (_e2965 == 13u)) || (_e2969 == 14u));
                                            let _e2974 = is_brake_or_hub;
                                            let _e2976 = submat;
                                            let _e2980 = flags;
                                            is_rim_painted = ((!(_e2974) && (_e2976 != 2u)) && ((_e2980 & kFlagRimPaint) != 0u));
                                            let _e2986 = is_rim_painted;
                                            if _e2986 {
                                                let _e2987 = draw_tint;
                                                let _e2989 = rim_xml_tint;
                                                local_121 = (_e2987.xyz * _e2989);
                                            } else {
                                                let _e2991 = rim_default;
                                                local_121 = _e2991;
                                            }
                                            let _e2993 = local_121;
                                            rim_paint = _e2993;
                                            let _e2995 = draw;
                                            wblur = clamp(_e2995.params.w, 0f, 1f);
                                            let _e3002 = flags;
                                            if ((_e3002 & kFlagBlurRim) != 0u) {
                                                {
                                                    let _e3008 = wblur;
                                                    let _e3010 = draw_tint;
                                                    blur_vis = (smoothstep(0.05f, 0.55f, _e3008) * clamp(_e3010.w, 0f, 1f));
                                                    let _e3017 = blur_vis;
                                                    if (_e3017 <= 0.004f) {
                                                        discard;
                                                    }
                                                    let _e3020 = flags;
                                                    if ((_e3020 & kFlagSlot1_) != 0u) {
                                                        let _e3024 = t1_;
                                                        local_122 = _e3024;
                                                    } else {
                                                        let _e3025 = t0_;
                                                        local_122 = _e3025;
                                                    }
                                                    let _e3027 = local_122;
                                                    btex = _e3027;
                                                    let _e3029 = is_rim_painted;
                                                    if _e3029 {
                                                        {
                                                            let _e3030 = btex;
                                                            bluma = clamp(((dot(_e3030.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                            let _e3045 = rim_paint;
                                                            let _e3046 = bluma;
                                                            let _e3048 = btex;
                                                            let _e3050 = rim_xml_tint;
                                                            base = mix((_e3045 * _e3046), (_e3048.xyz * _e3050), vec3(0.15f));
                                                        }
                                                    } else {
                                                        {
                                                            let _e3055 = btex;
                                                            let _e3057 = rim_xml_tint;
                                                            base = (_e3055.xyz * _e3057);
                                                        }
                                                    }
                                                    let _e3059 = btex;
                                                    let _e3061 = blur_vis;
                                                    alpha_2 = clamp((_e3059.w * _e3061), 0f, 1f);
                                                    let _e3066 = alpha_2;
                                                    if (_e3066 <= 0.01f) {
                                                        discard;
                                                    }
                                                }
                                            } else {
                                                let _e3069 = kAllowOpaqueMats;
                                                let _e3070 = kIsGlassBlend;
                                                if (_e3069 || _e3070) {
                                                    {
                                                        let _e3072 = flags;
                                                        if ((_e3072 & kFlagNoSlot0_) == 0u) {
                                                            {
                                                                let _e3076 = is_brake_or_hub;
                                                                if _e3076 {
                                                                    {
                                                                        let _e3077 = rim_default;
                                                                        let _e3078 = t0_;
                                                                        let _e3080 = t0_;
                                                                        base = mix(_e3077, _e3078.xyz, vec3(_e3080.w));
                                                                    }
                                                                } else {
                                                                    let _e3084 = is_rim_painted;
                                                                    if _e3084 {
                                                                        {
                                                                            let _e3085 = t0_;
                                                                            luma_ao = clamp(((dot(_e3085.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                            let _e3100 = rim_paint;
                                                                            let _e3101 = luma_ao;
                                                                            let _e3103 = t0_;
                                                                            let _e3105 = t0_;
                                                                            base = mix((_e3100 * _e3101), _e3103.xyz, vec3(_e3105.w));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e3109 = t0_;
                                                                            let _e3111 = rim_xml_tint;
                                                                            base = (_e3109.xyz * _e3111);
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3113 = rim_paint;
                                                                base = _e3113;
                                                            }
                                                        }
                                                        let _e3114 = kIsGlassBlend;
                                                        let _e3115 = flags;
                                                        let _e3120 = wblur;
                                                        if ((_e3114 && ((_e3115 & kFlagHasBlurMesh) != 0u)) && (_e3120 > 0.35f)) {
                                                            {
                                                                let _e3127 = wblur;
                                                                alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e3127)), 0f, 1f);
                                                                is_fading_spoke = true;
                                                            }
                                                        }
                                                        let _e3134 = kAllowOpaqueMats;
                                                        let _e3137 = kIsInstPass;
                                                        let _e3140 = flags;
                                                        let _e3145 = wblur;
                                                        let _e3149 = flags;
                                                        if (((((_e3134 && !(kMobileFast)) && !(_e3137)) && ((_e3140 & kFlagHasBlurMesh) == 0u)) && (_e3145 > 0.01f)) && ((_e3149 & kFlagNoSlot0_) == 0u)) {
                                                            {
                                                                let _e3154 = v_uv0_1;
                                                                duv_1 = (_e3154 - vec2(0.5f));
                                                                let _e3159 = base;
                                                                acc = _e3159;
                                                                let _e3161 = wblur;
                                                                span = (_e3161 * 0.52f);
                                                                loop {
                                                                    let _e3168 = k_1;
                                                                    if !((_e3168 <= 3i)) {
                                                                        break;
                                                                    }
                                                                    {
                                                                        let _e3175 = k_1;
                                                                        if (_e3175 == 0i) {
                                                                            continue;
                                                                        }
                                                                        let _e3178 = k_1;
                                                                        let _e3180 = span;
                                                                        a_3 = (f32(_e3178) * (_e3180 / 3f));
                                                                        let _e3185 = a_3;
                                                                        ca = cos(_e3185);
                                                                        let _e3188 = a_3;
                                                                        sa = sin(_e3188);
                                                                        let _e3193 = ca;
                                                                        let _e3194 = duv_1;
                                                                        let _e3197 = sa;
                                                                        let _e3198 = duv_1;
                                                                        let _e3202 = sa;
                                                                        let _e3203 = duv_1;
                                                                        let _e3206 = ca;
                                                                        let _e3207 = duv_1;
                                                                        ruv = (vec2(0.5f) + vec2<f32>(((_e3193 * _e3194.x) - (_e3197 * _e3198.y)), ((_e3202 * _e3203.x) + (_e3206 * _e3207.y))));
                                                                        let _e3214 = ruv;
                                                                        let _e3215 = textureSample(slot0_tex, slot0_smp, _e3214);
                                                                        s0_1 = _e3215;
                                                                        let _e3217 = is_brake_or_hub;
                                                                        if _e3217 {
                                                                            {
                                                                                let _e3218 = acc;
                                                                                let _e3219 = rim_default;
                                                                                let _e3220 = s0_1;
                                                                                let _e3222 = s0_1;
                                                                                acc = (_e3218 + mix(_e3219, _e3220.xyz, vec3(_e3222.w)));
                                                                            }
                                                                        } else {
                                                                            let _e3227 = is_rim_painted;
                                                                            if _e3227 {
                                                                                {
                                                                                    let _e3228 = s0_1;
                                                                                    sluma = clamp(((dot(_e3228.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                                    let _e3243 = acc;
                                                                                    let _e3244 = rim_paint;
                                                                                    let _e3245 = sluma;
                                                                                    let _e3247 = s0_1;
                                                                                    let _e3249 = s0_1;
                                                                                    acc = (_e3243 + mix((_e3244 * _e3245), _e3247.xyz, vec3(_e3249.w)));
                                                                                }
                                                                            } else {
                                                                                {
                                                                                    let _e3254 = acc;
                                                                                    let _e3255 = s0_1;
                                                                                    let _e3257 = rim_xml_tint;
                                                                                    acc = (_e3254 + (_e3255.xyz * _e3257));
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                    continuing {
                                                                        let _e3172 = k_1;
                                                                        k_1 = (_e3172 + 1i);
                                                                    }
                                                                }
                                                                let _e3260 = base;
                                                                let _e3261 = acc;
                                                                let _e3265 = wblur;
                                                                base = mix(_e3260, (_e3261 / vec3(7f)), vec3((_e3265 * 0.92f)));
                                                                let _e3270 = base;
                                                                let _e3271 = base;
                                                                let _e3280 = wblur;
                                                                base = mix(_e3270, (vec3(dot(_e3271, vec3<f32>(0.3f, 0.59f, 0.11f))) * 1.08f), vec3((_e3280 * 0.22f)));
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                            let _e3285 = submat;
                                            if (_e3285 == 1u) {
                                                {
                                                    metal = 0.94f;
                                                    gloss = 0.96f;
                                                    reflectivity = 0.72f;
                                                }
                                            } else {
                                                let _e3291 = submat;
                                                if (_e3291 == 2u) {
                                                    {
                                                        metal = 0.2f;
                                                        gloss = 0.28f;
                                                        reflectivity = 0.04f;
                                                    }
                                                } else {
                                                    let _e3297 = submat;
                                                    let _e3300 = submat;
                                                    if ((_e3297 == 3u) || (_e3300 == 13u)) {
                                                        {
                                                            metal = 0.65f;
                                                            gloss = 0.52f;
                                                            reflectivity = 0.24f;
                                                        }
                                                    } else {
                                                        let _e3307 = submat;
                                                        if (_e3307 == 14u) {
                                                            {
                                                                metal = 0.35f;
                                                                gloss = 0.24f;
                                                                reflectivity = 0.06f;
                                                            }
                                                        } else {
                                                            let _e3313 = submat;
                                                            if (_e3313 == 4u) {
                                                                {
                                                                    metal = 0.72f;
                                                                    gloss = 0.7f;
                                                                    reflectivity = 0.35f;
                                                                }
                                                            } else {
                                                                {
                                                                    let _e3321 = wblur;
                                                                    gloss = mix(0.8f, 0.9f, _e3321);
                                                                    metal = 0.66f;
                                                                    let _e3324 = kIsInstPass;
                                                                    let _e3326 = frame;
                                                                    let _e3332 = flags;
                                                                    if ((!(_e3324) && (_e3326.rim_shader.w > 0.5f)) && ((_e3332 & kFlagInstanced) == 0u)) {
                                                                        let _e3338 = frame;
                                                                        let _e3342 = frame;
                                                                        local_123 = clamp(((0.42f * _e3338.rim_shader.y) * _e3342.rim_shader.z), 0.08f, 0.9f);
                                                                    } else {
                                                                        local_123 = 0.42f;
                                                                    }
                                                                    let _e3351 = local_123;
                                                                    reflectivity = _e3351;
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    } else {
                                        let _e3352 = kAllowOpaqueMats;
                                        let _e3353 = kIsGlassBlend;
                                        let _e3355 = klass;
                                        if ((_e3352 || _e3353) && (_e3355 == kChrome)) {
                                            {
                                                let _e3358 = draw;
                                                wblur_1 = clamp(_e3358.params.w, 0f, 1f);
                                                let _e3365 = flags;
                                                let _e3369 = flags;
                                                if (((_e3365 & kFlagCutout) != 0u) && ((_e3369 & kFlagNoSlot0_) == 0u)) {
                                                    {
                                                        let _e3374 = t0_;
                                                        if (_e3374.w < 0.35f) {
                                                            discard;
                                                        }
                                                        let _e3378 = t0_;
                                                        alpha_2 = _e3378.w;
                                                    }
                                                }
                                                let _e3380 = flags;
                                                if ((_e3380 & kFlagBlurRim) != 0u) {
                                                    {
                                                        let _e3386 = wblur_1;
                                                        let _e3388 = draw_tint;
                                                        blur_vis_1 = (smoothstep(0.05f, 0.55f, _e3386) * clamp(_e3388.w, 0f, 1f));
                                                        let _e3395 = blur_vis_1;
                                                        if (_e3395 <= 0.004f) {
                                                            discard;
                                                        }
                                                        let _e3398 = flags;
                                                        if ((_e3398 & kFlagSlot1_) != 0u) {
                                                            let _e3402 = t1_;
                                                            local_124 = _e3402;
                                                        } else {
                                                            let _e3403 = t0_;
                                                            local_124 = _e3403;
                                                        }
                                                        let _e3405 = local_124;
                                                        btex_1 = _e3405;
                                                        let _e3411 = btex_1;
                                                        base = mix(vec3<f32>(0.76f, 0.78f, 0.82f), _e3411.xyz, vec3(0.75f));
                                                        let _e3416 = btex_1;
                                                        let _e3418 = blur_vis_1;
                                                        alpha_2 = clamp((_e3416.w * _e3418), 0f, 1f);
                                                        let _e3423 = alpha_2;
                                                        if (_e3423 <= 0.01f) {
                                                            discard;
                                                        }
                                                    }
                                                } else {
                                                    let _e3426 = kAllowOpaqueMats;
                                                    let _e3427 = kIsGlassBlend;
                                                    if (_e3426 || _e3427) {
                                                        {
                                                            let _e3429 = kIsGlassBlend;
                                                            let _e3430 = flags;
                                                            let _e3435 = wblur_1;
                                                            if ((_e3429 && ((_e3430 & kFlagHasBlurMesh) != 0u)) && (_e3435 > 0.35f)) {
                                                                {
                                                                    let _e3442 = wblur_1;
                                                                    alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e3442)), 0f, 1f);
                                                                    is_fading_spoke = true;
                                                                }
                                                            }
                                                            let _e3449 = kAllowOpaqueMats;
                                                            let _e3452 = kIsInstPass;
                                                            let _e3455 = flags;
                                                            let _e3460 = wblur_1;
                                                            let _e3464 = flags;
                                                            if (((((_e3449 && !(kMobileFast)) && !(_e3452)) && ((_e3455 & kFlagHasBlurMesh) == 0u)) && (_e3460 > 0.01f)) && ((_e3464 & kFlagNoSlot0_) == 0u)) {
                                                                {
                                                                    let _e3469 = v_uv0_1;
                                                                    duv_2 = (_e3469 - vec2(0.5f));
                                                                    let _e3474 = t0_;
                                                                    acc_1 = _e3474.xyz;
                                                                    let _e3477 = wblur_1;
                                                                    span_1 = (_e3477 * 0.52f);
                                                                    loop {
                                                                        let _e3484 = k_2;
                                                                        if !((_e3484 <= 3i)) {
                                                                            break;
                                                                        }
                                                                        {
                                                                            let _e3491 = k_2;
                                                                            if (_e3491 == 0i) {
                                                                                continue;
                                                                            }
                                                                            let _e3494 = k_2;
                                                                            let _e3496 = span_1;
                                                                            a_4 = (f32(_e3494) * (_e3496 / 3f));
                                                                            let _e3501 = a_4;
                                                                            ca_1 = cos(_e3501);
                                                                            let _e3504 = a_4;
                                                                            sa_1 = sin(_e3504);
                                                                            let _e3509 = ca_1;
                                                                            let _e3510 = duv_2;
                                                                            let _e3513 = sa_1;
                                                                            let _e3514 = duv_2;
                                                                            let _e3518 = sa_1;
                                                                            let _e3519 = duv_2;
                                                                            let _e3522 = ca_1;
                                                                            let _e3523 = duv_2;
                                                                            ruv_1 = (vec2(0.5f) + vec2<f32>(((_e3509 * _e3510.x) - (_e3513 * _e3514.y)), ((_e3518 * _e3519.x) + (_e3522 * _e3523.y))));
                                                                            let _e3530 = acc_1;
                                                                            let _e3531 = ruv_1;
                                                                            let _e3532 = textureSample(slot0_tex, slot0_smp, _e3531);
                                                                            acc_1 = (_e3530 + _e3532.xyz);
                                                                        }
                                                                        continuing {
                                                                            let _e3488 = k_2;
                                                                            k_2 = (_e3488 + 1i);
                                                                        }
                                                                    }
                                                                    let _e3535 = base;
                                                                    let _e3536 = acc_1;
                                                                    let _e3540 = wblur_1;
                                                                    base = mix(_e3535, (_e3536 / vec3(7f)), vec3((_e3540 * 0.88f)));
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3545 = submat;
                                                if (_e3545 == 24u) {
                                                    {
                                                        let _e3548 = flags;
                                                        if ((_e3548 & kFlagSlot1_) != 0u) {
                                                            let _e3552 = t1_;
                                                            local_125 = (_e3552.xyz * 0.55f);
                                                        } else {
                                                            local_125 = vec3<f32>(0.32f, 0.33f, 0.35f);
                                                        }
                                                        let _e3561 = local_125;
                                                        base = _e3561;
                                                        gloss = 0.72f;
                                                        metal = 0.75f;
                                                        reflectivity = 0.3f;
                                                    }
                                                } else {
                                                    {
                                                        gloss = 0.96f;
                                                        metal = 0.92f;
                                                        reflectivity = 0.8f;
                                                    }
                                                }
                                            }
                                        } else {
                                            let _e3568 = kAllowOpaqueMats;
                                            let _e3569 = klass;
                                            if (_e3568 && (_e3569 == kWorld)) {
                                                {
                                                    let _e3572 = draw_tint;
                                                    base = _e3572.xyz;
                                                    reflectivity = 0.02f;
                                                    gloss = 0.05f;
                                                }
                                            } else {
                                                let _e3576 = kAllowOpaqueMats;
                                                let _e3577 = klass;
                                                if (_e3576 && (_e3577 == kCarbon)) {
                                                    {
                                                        let _e3580 = flags;
                                                        if ((_e3580 & kFlagSlot1_) != 0u) {
                                                            let _e3584 = t1_;
                                                            local_126 = _e3584.w;
                                                        } else {
                                                            local_126 = 0.5f;
                                                        }
                                                        let _e3588 = local_126;
                                                        cf_weave = _e3588;
                                                        let _e3594 = cf_weave;
                                                        base = mix(vec3(0.015f), vec3(0.055f), vec3(_e3594));
                                                        is_clearcoat = true;
                                                        coat_uses_smooth_normal = true;
                                                        let _e3599 = submat;
                                                        if (_e3599 == 25u) {
                                                            local_127 = 0.05f;
                                                        } else {
                                                            local_127 = 0.12f;
                                                        }
                                                        let _e3605 = local_127;
                                                        paint_metallic = _e3605;
                                                        paint_scale = 1f;
                                                        let _e3607 = submat;
                                                        if (_e3607 == 25u) {
                                                            local_128 = 0.03f;
                                                        } else {
                                                            local_128 = 0.06f;
                                                        }
                                                        let _e3613 = local_128;
                                                        reflectivity = _e3613;
                                                        let _e3614 = submat;
                                                        if (_e3614 == 25u) {
                                                            local_129 = 0.65f;
                                                        } else {
                                                            local_129 = 0.9f;
                                                        }
                                                        let _e3620 = local_129;
                                                        gloss = _e3620;
                                                    }
                                                } else {
                                                    let _e3621 = kAllowOpaqueMats;
                                                    let _e3622 = klass;
                                                    if (_e3621 && (_e3622 == kOpaque)) {
                                                        {
                                                            let _e3625 = flags;
                                                            let _e3629 = flags;
                                                            let _e3634 = flags;
                                                            if ((((_e3625 & kFlagCutout) != 0u) && ((_e3629 & kFlagGrille) == 0u)) && ((_e3634 & kFlagNoSlot0_) == 0u)) {
                                                                {
                                                                    let _e3639 = t0_;
                                                                    if (_e3639.w < 0.35f) {
                                                                        discard;
                                                                    }
                                                                    let _e3643 = t0_;
                                                                    alpha_2 = _e3643.w;
                                                                }
                                                            }
                                                            let _e3645 = flags;
                                                            if ((_e3645 & kFlagGrille) != 0u) {
                                                                {
                                                                    gloss = 0.25f;
                                                                    reflectivity = 0.04f;
                                                                }
                                                            } else {
                                                                let _e3651 = flags;
                                                                if ((_e3651 & kFlagFlat) != 0u) {
                                                                    {
                                                                        gloss = 0.15f;
                                                                        reflectivity = 0.03f;
                                                                    }
                                                                } else {
                                                                    let _e3657 = submat;
                                                                    if (_e3657 == 26u) {
                                                                        {
                                                                            let _e3660 = flags;
                                                                            if ((_e3660 & kFlagNoSlot0_) == 0u) {
                                                                                let _e3664 = t0_;
                                                                                local_130 = _e3664.xyz;
                                                                            } else {
                                                                                local_130 = vec3(0.75f);
                                                                            }
                                                                            let _e3669 = local_130;
                                                                            base = _e3669;
                                                                            metal = 0.82f;
                                                                            gloss = 0.9f;
                                                                            reflectivity = 0.65f;
                                                                            diffuse_scale = 0.3f;
                                                                        }
                                                                    } else {
                                                                        let _e3674 = submat;
                                                                        if (_e3674 == 27u) {
                                                                            {
                                                                                let _e3677 = flags;
                                                                                if ((_e3677 & kFlagNoSlot0_) == 0u) {
                                                                                    let _e3681 = t0_;
                                                                                    local_131 = _e3681.xyz;
                                                                                } else {
                                                                                    local_131 = vec3(0.4f);
                                                                                }
                                                                                let _e3686 = local_131;
                                                                                base = (_e3686 * 0.3f);
                                                                                metal = 0.45f;
                                                                                gloss = 0.5f;
                                                                                reflectivity = 0.12f;
                                                                            }
                                                                        } else {
                                                                            let _e3692 = submat;
                                                                            if (_e3692 == 28u) {
                                                                                {
                                                                                    let _e3695 = flags;
                                                                                    if ((_e3695 & kFlagNoSlot0_) != 0u) {
                                                                                        base = vec3<f32>(0.045f, 0.047f, 0.05f);
                                                                                    } else {
                                                                                        let _e3705 = t0_;
                                                                                        let _e3707 = t0_;
                                                                                        let _e3711 = draw;
                                                                                        base = (mix(vec3(0f), _e3705.xyz, vec3(_e3707.w)) * _e3711.tint.xyz);
                                                                                    }
                                                                                    gloss = 0.18f;
                                                                                    reflectivity = 0.03f;
                                                                                }
                                                                            } else {
                                                                                let _e3717 = submat;
                                                                                if (_e3717 == 29u) {
                                                                                    {
                                                                                        let _e3720 = flags;
                                                                                        if ((_e3720 & kFlagNoSlot0_) == 0u) {
                                                                                            let _e3726 = t0_;
                                                                                            local_132 = mix(vec3(0.45f), clamp(_e3726.xyz, vec3(0f), vec3(1f)), vec3(0.55f));
                                                                                        } else {
                                                                                            local_132 = vec3(1f);
                                                                                        }
                                                                                        let _e3739 = local_132;
                                                                                        ao_r = _e3739;
                                                                                        let _e3745 = ao_r;
                                                                                        base = (vec3<f32>(0.55f, 0.02f, 0.02f) * _e3745);
                                                                                        gloss = 0.62f;
                                                                                        reflectivity = 0.045f;
                                                                                    }
                                                                                } else {
                                                                                    let _e3749 = submat;
                                                                                    if (_e3749 == 18u) {
                                                                                        {
                                                                                            let _e3752 = flags;
                                                                                            if ((_e3752 & kFlagNoSlot0_) == 0u) {
                                                                                                let _e3758 = t0_;
                                                                                                local_133 = mix(vec3(0.35f), clamp(_e3758.xyz, vec3(0f), vec3(1f)), vec3(0.65f));
                                                                                            } else {
                                                                                                local_133 = vec3(1f);
                                                                                            }
                                                                                            let _e3771 = local_133;
                                                                                            ao = _e3771;
                                                                                            let _e3773 = flags;
                                                                                            if ((_e3773 & kFlagSlot1_) != 0u) {
                                                                                                let _e3781 = t1_;
                                                                                                local_134 = mix(vec3<f32>(0.028f, 0.03f, 0.033f), (_e3781.xyz * 0.35f), vec3(0.7f));
                                                                                            } else {
                                                                                                local_134 = vec3<f32>(0.028f, 0.03f, 0.033f);
                                                                                            }
                                                                                            let _e3793 = local_134;
                                                                                            uc = _e3793;
                                                                                            let _e3795 = uc;
                                                                                            let _e3796 = ao;
                                                                                            base = (_e3795 * _e3796);
                                                                                            gloss = 0.1f;
                                                                                            reflectivity = 0.02f;
                                                                                        }
                                                                                    } else {
                                                                                        let _e3800 = flags;
                                                                                        if ((_e3800 & kFlagNoSlot0_) != 0u) {
                                                                                            {
                                                                                                base = vec3<f32>(0.04f, 0.042f, 0.046f);
                                                                                                gloss = 0.15f;
                                                                                                reflectivity = 0.025f;
                                                                                            }
                                                                                        } else {
                                                                                            let _e3810 = t0_;
                                                                                            let _e3814 = n_geom;
                                                                                            if ((_e3810.w < 0.1f) && (_e3814.y < -0.45f)) {
                                                                                                {
                                                                                                    let _e3826 = t0_;
                                                                                                    base = (vec3<f32>(0.03f, 0.032f, 0.035f) * mix(vec3(0.4f), clamp(_e3826.xyz, vec3(0f), vec3(1f)), vec3(0.6f)));
                                                                                                    gloss = 0.1f;
                                                                                                    reflectivity = 0.02f;
                                                                                                }
                                                                                            }
                                                                                        }
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            let _e3839 = kAllowOpaqueMats;
            let _e3842 = kIsInstPass;
            let _e3846 = klass;
            let _e3848 = klass;
            let _e3851 = klass;
            let _e3854 = klass;
            let _e3857 = klass;
            let _e3859 = flags;
            if (((_e3839 && !(kCarClean)) && !((kMobileFast && _e3842))) && (((((_e3846 == kPaint) || (_e3848 == kOpaque)) || (_e3851 == kCarbon)) || (_e3854 == kRim)) || ((_e3857 == kLamp) && ((_e3859 & kFlagDamageMap) != 0u)))) {
                {
                    let _e3866 = kIsInstPass;
                    let _e3867 = flags;
                    inst_dd = (_e3866 || ((_e3867 & kFlagInstanced) != 0u));
                    let _e3873 = frame;
                    dmg_zones_v = _e3873.damage_zones;
                    let _e3876 = frame;
                    dmg_scratch_v = _e3876.damage_dirt.w;
                    let _e3880 = frame;
                    body_dirt_v = _e3880.damage_dirt.x;
                    let _e3884 = inst_dd;
                    if _e3884 {
                        {
                            let _e3885 = v_instance_1;
                            let _e3887 = global.car_instances[_e3885];
                            zbits = u32(round(max(_e3887.pad.y, 0f)));
                            let _e3895 = zbits;
                            let _e3899 = zbits;
                            let _e3905 = zbits;
                            let _e3911 = zbits;
                            dmg_zones_v = (vec4<f32>(f32((_e3895 & 63u)), f32(((_e3899 >> 6u) & 63u)), f32(((_e3905 >> 12u) & 63u)), f32(((_e3911 >> 18u) & 63u))) * 0.015873017f);
                            let _e3922 = v_instance_1;
                            let _e3924 = global.car_instances[_e3922];
                            dmg_scratch_v = clamp(_e3924.pad.z, 0f, 1f);
                            let _e3930 = v_instance_1;
                            let _e3932 = global.car_instances[_e3930];
                            dbits = u32(round(max(_e3932.pad.w, 0f)));
                            let _e3940 = dbits;
                            body_dirt_v = (f32((_e3940 & 255u)) * 0.003921569f);
                        }
                    }
                    let _e3950 = v_local_pos_1;
                    let _e3954 = dmg_zones_v;
                    z_front = (smoothstep(0.65f, 1.95f, -(_e3950.z)) * _e3954.x);
                    let _e3960 = v_local_pos_1;
                    let _e3963 = dmg_zones_v;
                    z_rear = (smoothstep(0.65f, 1.95f, _e3960.z) * _e3963.y);
                    let _e3969 = v_local_pos_1;
                    let _e3973 = dmg_zones_v;
                    x_left = (smoothstep(0.5f, 0.95f, -(_e3969.x)) * _e3973.z);
                    let _e3979 = v_local_pos_1;
                    let _e3982 = dmg_zones_v;
                    x_right = (smoothstep(0.5f, 0.95f, _e3979.x) * _e3982.w);
                    let _e3986 = z_front;
                    let _e3987 = z_rear;
                    let _e3989 = x_left;
                    let _e3990 = x_right;
                    local_dmg = clamp(max(max(_e3986, _e3987), max(_e3989, _e3990)), 0f, 1f);
                    let _e3997 = local_dmg;
                    let _e4000 = dmg_scratch_v;
                    if ((_e3997 > 0.02f) && (_e4000 > 0.01f)) {
                        {
                            let _e4004 = local_dmg;
                            let _e4005 = dmg_scratch_v;
                            dmg_amt = clamp((_e4004 * _e4005), 0f, 1f);
                            let _e4011 = kIsPlayerDrive;
                            let _e4013 = inst_dd;
                            if ((kMobileFast || _e4011) || _e4013) {
                                local_135 = 0.55f;
                            } else {
                                let _e4018 = v_local_pos_1;
                                let _e4022 = v_local_pos_1;
                                let _e4027 = v_local_pos_1;
                                let _e4032 = fbm(vec2<f32>(((_e4018.z * 7.5f) + (_e4022.x * 3f)), (_e4027.y * 22f)));
                                local_135 = smoothstep(0.48f, 0.84f, _e4032);
                            }
                            let _e4035 = local_135;
                            streak = _e4035;
                            let _e4044 = flags;
                            if ((_e4044 & kFlagDamageMap) != 0u) {
                                {
                                    let _e4048 = v_uv0_1;
                                    let _e4049 = textureSample(damage_map_tex, damage_map_smp, _e4048);
                                    dm = _e4049;
                                    let _e4051 = dm;
                                    let _e4053 = t0_;
                                    alpha_delta = clamp((_e4051.w - _e4053.w), 0f, 1f);
                                    let _e4062 = dm;
                                    let _e4064 = t0_;
                                    let _e4070 = t0_;
                                    let _e4072 = dm;
                                    opaque_delta = (smoothstep(0.08f, 0.35f, length((_e4062.xyz - _e4064.xyz))) * step(0.95f, min(_e4070.w, _e4072.w)));
                                    let _e4078 = alpha_delta;
                                    let _e4079 = opaque_delta;
                                    tex_dmg = max(_e4078, _e4079);
                                    let _e4082 = tex_dmg;
                                    let _e4085 = dmg_amt;
                                    let _e4090 = dmg_amt;
                                    scratch_mask = clamp(((_e4082 * smoothstep(0.02f, 0.55f, _e4085)) * (0.45f + (0.55f * _e4090))), 0f, 0.92f);
                                    let _e4097 = dm;
                                    dm_safe = min(_e4097.xyz, vec3(0.36f));
                                    let _e4113 = tex_dmg;
                                    bare_metal = mix(vec3<f32>(0.1f, 0.105f, 0.115f), vec3<f32>(0.28f, 0.3f, 0.33f), vec3(smoothstep(0.45f, 0.85f, _e4113)));
                                    let _e4118 = dm_safe;
                                    let _e4119 = bare_metal;
                                    let _e4122 = tex_dmg;
                                    dmg_col = mix(_e4118, _e4119, vec3((smoothstep(0.5f, 0.9f, _e4122) * 0.55f)));
                                }
                            } else {
                                {
                                    let _e4128 = v_uv0_1;
                                    let _e4131 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e4128 * 4f));
                                    dp_4 = _e4131.xyz;
                                    let _e4134 = streak;
                                    let _e4135 = dmg_amt;
                                    scratch_mask = clamp(((_e4134 * _e4135) * 0.65f), 0f, 0.65f);
                                    let _e4146 = dp_4;
                                    dmg_col = mix(vec3<f32>(0.12f, 0.125f, 0.135f), min(_e4146, vec3(0.28f)), vec3(0.35f));
                                }
                            }
                            let _e4153 = base;
                            let _e4154 = dmg_col;
                            let _e4155 = scratch_mask;
                            base = mix(_e4153, _e4154, vec3(_e4155));
                            let _e4158 = gloss;
                            let _e4160 = scratch_mask;
                            gloss = mix(_e4158, 0.14f, (_e4160 * 0.85f));
                            let _e4164 = metal;
                            let _e4168 = scratch_mask;
                            metal = mix(_e4164, 0.45f, smoothstep(0.5f, 0.88f, _e4168));
                            let _e4171 = coat_mask;
                            let _e4173 = scratch_mask;
                            coat_mask = (_e4171 * (1f - (_e4173 * 0.92f)));
                        }
                    }
                    let _e4178 = body_dirt_v;
                    if (_e4178 > 0.01f) {
                        {
                            let _e4184 = v_local_pos_1;
                            low_mask = (1f - smoothstep(0.02f, 0.76f, _e4184.y));
                            let _e4189 = v_local_pos_1;
                            let _e4193 = v_local_pos_1;
                            let _e4197 = v_local_pos_1;
                            dirt_uv = ((_e4189.xz * 0.75f) + vec2<f32>((_e4193.y * 0.9f), (_e4197.y * 0.6f)));
                            let _e4204 = dirt_uv;
                            let _e4207 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e4204 * 2.5f));
                            dpat = _e4207;
                            let _e4209 = inst_dd;
                            let _e4211 = frame;
                            has_car_dirt = (!(_e4209) && ((u32((max(_e4211.rim_tint_dirt.w, 0f) + 0.5f)) & 1u) != 0u));
                            let _e4229 = has_car_dirt;
                            let _e4230 = flags;
                            let _e4235 = klass;
                            let _e4238 = klass;
                            if (((_e4229 && ((_e4230 & kFlagNoSlot0_) == 0u)) && (_e4235 != kRim)) && (_e4238 != kCarbon)) {
                                {
                                    let _e4241 = v_uv0_1;
                                    let _e4242 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, _e4241);
                                    dmsk = _e4242;
                                    let _e4244 = dmsk;
                                    let _e4246 = dmsk;
                                    let _e4248 = dmsk;
                                    m_1 = clamp(max(_e4244.x, max(_e4246.y, _e4248.w)), 0.05f, 1f);
                                    let _e4255 = body_dirt_v;
                                    let _e4258 = low_mask;
                                    let _e4261 = m_1;
                                    dirt = clamp(((_e4255 * mix(0.45f, 1.05f, _e4258)) * _e4261), 0f, 0.9f);
                                }
                            } else {
                                {
                                    let _e4266 = dirt_uv;
                                    let _e4269 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, (_e4266 * 1.2f));
                                    dmsk_1 = _e4269;
                                    let _e4271 = dmsk_1;
                                    let _e4273 = dmsk_1;
                                    m_1 = clamp(max(_e4271.x, _e4273.w), 0.15f, 1f);
                                    let _e4279 = body_dirt_v;
                                    let _e4280 = low_mask;
                                    let _e4286 = m_1;
                                    dirt = clamp(((_e4279 * ((_e4280 * 0.85f) + 0.2f)) * _e4286), 0f, 0.88f);
                                }
                            }
                            let _e4295 = dpat;
                            mud_col = mix(vec3<f32>(0.18f, 0.12f, 0.075f), (_e4295.xyz * 0.45f), vec3(0.65f));
                            let _e4303 = base;
                            let _e4304 = mud_col;
                            let _e4305 = dirt;
                            base = mix(_e4303, _e4304, vec3(_e4305));
                            let _e4308 = gloss;
                            let _e4310 = dirt;
                            gloss = mix(_e4308, 0.08f, (_e4310 * 0.92f));
                            let _e4314 = metal;
                            let _e4316 = dirt;
                            metal = mix(_e4314, 0f, (_e4316 * 0.95f));
                            let _e4320 = coat_mask;
                            let _e4322 = dirt;
                            coat_mask = (_e4320 * (1f - (_e4322 * 0.95f)));
                        }
                    }
                }
            }
            let _e4329 = v_occlusion_1;
            occlusion = mix(0.35f, 1f, _e4329);
            let _e4332 = klass;
            let _e4334 = frame;
            ext_cabin = ((_e4332 == kInterior) && (_e4334.shadow_bias.y < 0.5f));
            let _e4341 = klass;
            let _e4343 = klass;
            let _e4346 = klass;
            let _e4348 = submat;
            if (((_e4341 == kInterior) || (_e4343 == kGauge)) || ((_e4346 == kChrome) && (_e4348 == 24u))) {
                {
                    let _e4353 = occlusion;
                    let _e4354 = ext_cabin;
                    if _e4354 {
                        local_136 = 0.44f;
                    } else {
                        local_136 = 0.72f;
                    }
                    let _e4358 = local_136;
                    occlusion = (_e4353 * _e4358);
                }
            }
            let _e4360 = frame;
            let _e4367 = safe_unit(_e4360.key_light.xyz, vec3<f32>(0f, 1f, 0f));
            key = _e4367;
            let _e4369 = view;
            let _e4370 = key;
            let _e4371 = safe_half_vec(_e4369, _e4370);
            h_6 = _e4371;
            let _e4373 = n_6;
            let _e4374 = h_6;
            nh_3 = clamp(dot(_e4373, _e4374), 0f, 1f);
            let _e4380 = n_6;
            let _e4381 = key;
            ndl = clamp(dot(_e4380, _e4381), 0f, 1f);
            let _e4387 = ext_cabin;
            if _e4387 {
                let _e4388 = ndl;
                ndl = (_e4388 * 0.16f);
            }
            let _e4407 = occlusion;
            occ_refl = _e4407;
            let _e4414 = frame;
            if (kDriveMode || (_e4414.drive.w > 0.5f)) {
                {
                    let _e4420 = frame;
                    let _e4423 = frame;
                    if (dot(_e4420.drive.xyz, _e4423.drive.xyz) > 0.000001f) {
                        let _e4429 = frame;
                        local_137 = normalize(_e4429.drive.xyz);
                    } else {
                        local_137 = vec3<f32>(0f, 1f, 0f);
                    }
                    let _e4438 = local_137;
                    up_3 = _e4438;
                    let _e4439 = frame;
                    if (_e4439.car_sun_color.w >= 0f) {
                        let _e4444 = frame;
                        local_139 = _e4444.car_sun_color.xyz;
                    } else {
                        let _e4447 = frame;
                        if (_e4447.sun_color.w >= 0f) {
                            let _e4452 = frame;
                            local_138 = (_e4452.sun_color.xyz * 0.48f);
                        } else {
                            local_138 = vec3<f32>(0.46536f, 0.401184f, 0.28032f);
                        }
                        let _e4468 = local_138;
                        local_139 = _e4468;
                    }
                    let _e4470 = local_139;
                    sun_col_1 = _e4470;
                    let _e4472 = frame;
                    if (_e4472.sun_color.w >= 0f) {
                        let _e4477 = frame;
                        local_140 = _e4477.car_light_top.xyz;
                    } else {
                        local_140 = kSkyColour;
                    }
                    let _e4481 = local_140;
                    sky_col = _e4481;
                    let _e4483 = frame;
                    if (_e4483.sun_color.w >= 0f) {
                        let _e4488 = frame;
                        local_141 = _e4488.car_light_bot.xyz;
                    } else {
                        local_141 = kGroundColour;
                    }
                    let _e4492 = local_141;
                    gnd_col_1 = _e4492;
                    let _e4494 = frame;
                    if (_e4494.ground_color.w >= -0.5f) {
                        let _e4500 = frame;
                        local_142 = (_e4500.ground_color.xyz * 0.16f);
                    } else {
                        local_142 = vec3(0f);
                    }
                    let _e4508 = local_142;
                    world_gnd_bounce = _e4508;
                    let _e4510 = gnd_col_1;
                    let _e4511 = world_gnd_bounce;
                    let _e4512 = sky_col;
                    gnd_col_1 = max(_e4510, max(_e4511, min((_e4512 * 0.08f), vec3(0.018f))));
                    let _e4520 = frame;
                    if (_e4520.sun_color.w >= 0f) {
                        let _e4525 = frame;
                        local_143 = clamp(_e4525.sun_color.w, 0f, 1f);
                    } else {
                        let _e4531 = frame;
                        local_143 = clamp(_e4531.shadow.z, 0f, 1f);
                    }
                    let _e4538 = local_143;
                    shadow_scale = _e4538;
                    let _e4540 = kIsInstPass;
                    let _e4541 = kIsGlassBlend;
                    let _e4543 = flags;
                    fast_car_sh = (_e4540 || ((kMobileFast && _e4541) && ((_e4543 & kFlagInstanced) != 0u)));
                    let _e4550 = shadow_scale;
                    let _e4553 = ndl;
                    if ((_e4550 > 0.001f) && (_e4553 > 0f)) {
                        let _e4557 = v_position_1;
                        let _e4558 = n_geom;
                        let _e4559 = fast_car_sh;
                        let _e4560 = drive_shadow(_e4557, _e4558, _e4559);
                        local_144 = _e4560;
                    } else {
                        local_144 = 1f;
                    }
                    let _e4563 = local_144;
                    raw_lit = _e4563;
                    let _e4567 = ndl;
                    term_w = smoothstep(0.01f, 0.1f, _e4567);
                    let _e4572 = raw_lit;
                    let _e4573 = term_w;
                    let _e4575 = shadow_scale;
                    lit_2 = mix(1f, mix(1f, _e4572, _e4573), _e4575);
                    let _e4583 = n_6;
                    let _e4584 = key;
                    let _e4588 = shadow_scale;
                    sun_hemi = mix(1f, mix(0.56f, 1f, smoothstep(-0.25f, 0.25f, dot(_e4583, _e4584))), _e4588);
                    let _e4592 = n_6;
                    let _e4593 = up_3;
                    sh_t = (pow(clamp((0.5f + (0.5f * dot(_e4592, _e4593))), 0f, 1f), 1.85f) * 0.56f);
                    let _e4606 = lit_2;
                    let _e4607 = sun_hemi;
                    let _e4610 = shadow_scale;
                    let _e4612 = shadow_ambient_tint(((1f - (_e4606 * _e4607)) * _e4610));
                    sh_amb_tint = _e4612;
                    let _e4614 = frame;
                    if (_e4614.sun_color.w >= 0f) {
                        let _e4619 = frame;
                        local_145 = clamp(_e4619.car_light_top.w, 0.55f, 1.45f);
                    } else {
                        local_145 = 1f;
                    }
                    let _e4627 = local_145;
                    car_ibl_amb = _e4627;
                    let _e4629 = sun_col_1;
                    let _e4630 = ndl;
                    let _e4632 = lit_2;
                    let _e4636 = occlusion;
                    let _e4639 = gnd_col_1;
                    let _e4640 = sky_col;
                    let _e4641 = sh_t;
                    let _e4644 = occlusion;
                    let _e4646 = sh_amb_tint;
                    let _e4648 = sun_hemi;
                    let _e4650 = car_ibl_amb;
                    diffuse_light = ((((_e4629 * _e4630) * _e4632) * mix(0.6f, 1f, _e4636)) + ((((mix(_e4639, _e4640, vec3(_e4641)) * _e4644) * _e4646) * _e4648) * _e4650));
                    let _e4653 = kIsGlassBlend;
                    let _e4655 = flags;
                    skip_inst_glass_lights = ((kMobileFast && _e4653) && ((_e4655 & kFlagInstanced) != 0u));
                    if kMobileFast {
                        let _e4661 = kIsInstPass;
                        if _e4661 {
                            local_146 = 2i;
                        } else {
                            local_146 = 4i;
                        }
                        let _e4665 = local_146;
                        local_147 = _e4665;
                    } else {
                        local_147 = 24i;
                    }
                    let _e4668 = local_147;
                    hl_cap = _e4668;
                    let _e4670 = headlights;
                    let _e4676 = hl_cap;
                    hl_count = min(i32((_e4670.count_night.x + 0.5f)), _e4676);
                    let _e4679 = headlights;
                    hl_night = _e4679.count_night.y;
                    let _e4684 = skip_inst_glass_lights;
                    let _e4687 = hl_count;
                    let _e4691 = hl_night;
                    if kMobileFast {
                        local_148 = 0.02f;
                    } else {
                        local_148 = 0.004f;
                    }
                    let _e4695 = local_148;
                    let _e4699 = kIsInstPass;
                    let _e4702 = eye_dist;
                    if ((((!(kCarDayOnly) && !(_e4684)) && (_e4687 > 0i)) && (_e4691 > _e4695)) && ((!(kMobileFast) || !(_e4699)) || (_e4702 < 36f))) {
                        {
                            loop {
                                let _e4712 = i_3;
                                let _e4713 = hl_count;
                                if !((_e4712 < _e4713)) {
                                    break;
                                }
                                {
                                    let _e4719 = i_3;
                                    let _e4722 = headlights.beams[_e4719];
                                    origin = _e4722.origin_range.xyz;
                                    let _e4726 = i_3;
                                    let _e4729 = headlights.beams[_e4726];
                                    range = _e4729.origin_range.w;
                                    let _e4733 = v_position_1;
                                    let _e4734 = origin;
                                    to_p = (_e4733 - _e4734);
                                    let _e4737 = to_p;
                                    let _e4738 = to_p;
                                    d2_1 = dot(_e4737, _e4738);
                                    let _e4741 = d2_1;
                                    let _e4742 = range;
                                    let _e4743 = range;
                                    let _e4746 = d2_1;
                                    if ((_e4741 >= (_e4742 * _e4743)) || (_e4746 < 1.2f)) {
                                        continue;
                                    }
                                    let _e4750 = i_3;
                                    let _e4753 = headlights.beams[_e4750];
                                    bdir = _e4753.dir_power.xyz;
                                    let _e4757 = to_p;
                                    let _e4758 = bdir;
                                    if (dot(_e4757, _e4758) <= 0.35f) {
                                        continue;
                                    }
                                    let _e4762 = i_3;
                                    let _e4765 = headlights.beams[_e4762];
                                    let _e4767 = v_position_1;
                                    c_10 = (_e4765.proj * vec4<f32>(_e4767.x, _e4767.y, _e4767.z, 1f));
                                    let _e4775 = c_10;
                                    if (_e4775.w <= 0.1f) {
                                        continue;
                                    }
                                    let _e4779 = c_10;
                                    let _e4781 = c_10;
                                    buv = (((_e4779.xy / vec2(_e4781.w)) * 0.5f) + vec2(0.5f));
                                    let _e4791 = buv;
                                    let _e4795 = buv;
                                    let _e4800 = buv;
                                    let _e4805 = buv;
                                    if ((((_e4791.x <= 0f) || (_e4795.x >= 1f)) || (_e4800.y <= 0f)) || (_e4805.y >= 1f)) {
                                        continue;
                                    }
                                    let _e4810 = buv;
                                    let _e4811 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e4810);
                                    ck = _e4811;
                                    let _e4813 = ck;
                                    let _e4815 = ck;
                                    let _e4818 = ck;
                                    let _e4821 = ck;
                                    pattern = (max(max(_e4813.x, _e4815.y), _e4818.z) * max(_e4821.w, 0.25f));
                                    let _e4827 = d2_1;
                                    dist = sqrt(_e4827);
                                    let _e4831 = dist;
                                    let _e4832 = range;
                                    att = pow(clamp(f32((1f - (_e4831 / _e4832))), 0f, 1f), 1.45f);
                                    let _e4844 = buv;
                                    let _e4851 = buv;
                                    let _e4859 = buv;
                                    let _e4867 = buv;
                                    edge_1 = (((smoothstep(0f, 0.08f, f32(_e4844.x)) * (1f - smoothstep(0.92f, 1f, f32(_e4851.x)))) * smoothstep(0f, 0.08f, f32(_e4859.y))) * (1f - smoothstep(0.92f, 1f, f32(_e4867.y))));
                                    let _e4874 = n_6;
                                    let _e4875 = to_p;
                                    let _e4877 = dist;
                                    facing = max(dot(_e4874, vec3<f32>((-(_e4875) / vec3(_e4877)))), 0f);
                                    let _e4885 = hl_sum;
                                    let _e4886 = i_3;
                                    let _e4889 = headlights.beams[_e4886];
                                    let _e4892 = pattern;
                                    let _e4894 = att;
                                    let _e4896 = edge_1;
                                    let _e4898 = facing;
                                    let _e4900 = i_3;
                                    let _e4903 = headlights.beams[_e4900];
                                    hl_sum = (_e4885 + (((((_e4889.color.xyz * _e4892) * _e4894) * _e4896) * _e4898) * _e4903.dir_power.w));
                                }
                                continuing {
                                    let _e4716 = i_3;
                                    i_3 = (_e4716 + 1i);
                                }
                            }
                            let _e4908 = diffuse_light;
                            let _e4909 = hl_sum;
                            let _e4910 = hl_night;
                            diffuse_light = (_e4908 + ((_e4909 * _e4910) * 0.85f));
                        }
                    }
                    if kMobileFast {
                        local_149 = 2i;
                    } else {
                        local_149 = 6i;
                    }
                    let _e4918 = local_149;
                    dyn_cap = _e4918;
                    let _e4920 = frame;
                    let _e4927 = dyn_cap;
                    dyn_count = clamp(i32((_e4920.dyn_light_meta.x + 0.5f)), 0i, _e4927);
                    let _e4931 = skip_inst_glass_lights;
                    let _e4934 = dyn_count;
                    if ((!(kCarDayOnly) && !(_e4931)) && (_e4934 > 0i)) {
                        {
                            let _e4943 = gloss;
                            std_pow = mix(12f, 220f, _e4943);
                            let _e4946 = frame;
                            if (_e4946.ground_color.w >= -0.5f) {
                                local_150 = 1f;
                            } else {
                                local_150 = 0f;
                            }
                            let _e4955 = local_150;
                            let _e4958 = up_3;
                            let _e4959 = key;
                            let _e4964 = frame;
                            day_sun_k = ((_e4955 * smoothstep(0.06f, 0.3f, dot(_e4958, _e4959))) * (1f - clamp(_e4964.sky_color.w, 0f, 1f)));
                            loop {
                                let _e4975 = i_4;
                                let _e4976 = dyn_count;
                                if !((_e4975 < _e4976)) {
                                    break;
                                }
                                {
                                    let _e4982 = i_4;
                                    let _e4985 = frame.dyn_light_pos[_e4982];
                                    lpos = _e4985.xyz;
                                    let _e4988 = i_4;
                                    let _e4991 = frame.dyn_light_pos[_e4988];
                                    radius_1 = max(_e4991.w, 0.5f);
                                    let _e4996 = lpos;
                                    let _e4997 = v_position_1;
                                    to_l = (_e4996 - _e4997);
                                    let _e5000 = to_l;
                                    let _e5001 = to_l;
                                    d2_2 = dot(_e5000, _e5001);
                                    let _e5004 = radius_1;
                                    let _e5005 = radius_1;
                                    r2_ = (_e5004 * _e5005);
                                    let _e5008 = d2_2;
                                    let _e5009 = r2_;
                                    let _e5011 = d2_2;
                                    if ((_e5008 >= _e5009) || (_e5011 < 0.0001f)) {
                                        continue;
                                    }
                                    let _e5015 = d2_2;
                                    dist_1 = sqrt(_e5015);
                                    let _e5018 = to_l;
                                    let _e5019 = dist_1;
                                    L = vec3<f32>((_e5018 / vec3(_e5019)));
                                    let _e5024 = n_6;
                                    let _e5025 = L;
                                    ndl_l = max(dot(_e5024, _e5025), 0f);
                                    let _e5030 = ndl_l;
                                    if (_e5030 <= 0.001f) {
                                        continue;
                                    }
                                    let _e5033 = d2_2;
                                    let _e5034 = r2_;
                                    ratio = f32((_e5033 / _e5034));
                                    let _e5039 = ratio;
                                    let _e5040 = ratio;
                                    win = clamp((1f - (_e5039 * _e5040)), 0f, 1f);
                                    let _e5047 = win;
                                    let _e5048 = win;
                                    let _e5052 = d2_2;
                                    att_1 = ((_e5047 * _e5048) / f32((1f + (0.28f * _e5052))));
                                    let _e5058 = i_4;
                                    let _e5061 = frame.dyn_light_col[_e5058];
                                    raw_lc = _e5061.xyz;
                                    let _e5064 = raw_lc;
                                    let _e5066 = raw_lc;
                                    let _e5071 = raw_lc;
                                    let _e5073 = raw_lc;
                                    is_red_brake = ((_e5064.x > (_e5066.y * 4.5f)) && (_e5071.x > (_e5073.z * 6f)));
                                    let _e5080 = is_red_brake;
                                    if _e5080 {
                                        let _e5083 = day_sun_k;
                                        local_151 = mix(1f, 0.05f, _e5083);
                                    } else {
                                        let _e5087 = day_sun_k;
                                        local_151 = mix(1f, 0.65f, _e5087);
                                    }
                                    let _e5090 = local_151;
                                    dyn_day_atten = _e5090;
                                    let _e5092 = raw_lc;
                                    let _e5093 = att_1;
                                    let _e5094 = dyn_day_atten;
                                    lcol = (_e5092 * (_e5093 * _e5094));
                                    let _e5098 = i_4;
                                    let _e5101 = frame.dyn_light_col[_e5098];
                                    spec_s = max(_e5101.w, 0f);
                                    let _e5106 = dyn_diff;
                                    let _e5107 = lcol;
                                    let _e5108 = ndl_l;
                                    dyn_diff = (_e5106 + (_e5107 * _e5108));
                                    if !(kMobileFast) {
                                        {
                                            let _e5112 = L;
                                            let _e5113 = view;
                                            let _e5114 = safe_half_vec(_e5112, _e5113);
                                            H_l = _e5114;
                                            let _e5116 = n_6;
                                            let _e5117 = H_l;
                                            nh_l = clamp(dot(_e5116, _e5117), 0f, 1f);
                                            let _e5123 = dyn_spec_coat;
                                            let _e5124 = lcol;
                                            let _e5125 = nh_l;
                                            let _e5127 = ggx_d(_e5125, 0.09f);
                                            let _e5131 = ndl_l;
                                            let _e5133 = spec_s;
                                            dyn_spec_coat = (_e5123 + (((_e5124 * (_e5127 * 0.045f)) * _e5131) * _e5133));
                                            let _e5136 = dyn_spec_std;
                                            let _e5137 = lcol;
                                            let _e5138 = nh_l;
                                            let _e5139 = std_pow;
                                            let _e5140 = safe_spec_pow(_e5138, _e5139);
                                            let _e5143 = std_pow;
                                            let _e5149 = ndl_l;
                                            let _e5151 = gloss;
                                            let _e5153 = spec_s;
                                            dyn_spec_std = (_e5136 + (((((_e5137 * f32(_e5140)) * ((_e5143 + 8f) * 0.035f)) * _e5149) * _e5151) * _e5153));
                                        }
                                    }
                                }
                                continuing {
                                    let _e4979 = i_4;
                                    i_4 = (_e4979 + 1i);
                                }
                            }
                            let _e5156 = diffuse_light;
                            let _e5157 = dyn_diff;
                            diffuse_light = (_e5156 + _e5157);
                        }
                    }
                    let _e5159 = sun_col_1;
                    direct_col = _e5159;
                    let _e5160 = klass;
                    let _e5162 = submat;
                    if ((_e5160 == kChrome) && (_e5162 != 24u)) {
                        local_152 = 0.5f;
                    } else {
                        local_152 = 0.3f;
                    }
                    let _e5169 = local_152;
                    damp = _e5169;
                    let _e5171 = occlusion;
                    let _e5172 = damp;
                    let _e5174 = lit_2;
                    let _e5175 = sun_hemi;
                    occ_refl = (_e5171 * mix(_e5172, 1f, (_e5174 * _e5175)));
                }
            } else {
                {
                    let _e5179 = frame;
                    fill = normalize(_e5179.fill_light.xyz);
                    let _e5184 = n_6;
                    let _e5186 = env(_e5184, 6f);
                    let _e5187 = frame;
                    let _e5191 = occlusion;
                    let _e5193 = frame;
                    let _e5196 = ndl;
                    let _e5200 = occlusion;
                    let _e5203 = frame;
                    let _e5206 = n_6;
                    let _e5207 = fill;
                    let _e5212 = occlusion;
                    let _e5215 = frame;
                    diffuse_light = (((_e5186 * _e5187.tint_light.xyz) * _e5191) + ((((_e5193.key_light.w * _e5196) * mix(0.5f, 1f, _e5200)) + ((_e5203.fill_light.w * max(dot(_e5206, _e5207), 0f)) * _e5212)) * _e5215.tint_light.xyz));
                    let _e5220 = frame;
                    let _e5223 = frame;
                    direct_col = (_e5220.key_light.w * _e5223.tint_light.xyz);
                }
            }
            let _e5230 = flags;
            if ((kCarPassMode == 0i) && ((_e5230 & kFlagMirror) != 0u)) {
                {
                    let _e5235 = frame;
                    let _e5240 = draw;
                    let _e5246 = draw;
                    if (((_e5235.shadow_far_bias.w > 0.5f) && (_e5240.uv1_.y > 0f)) && (_e5246.uv1_.w > 0f)) {
                        {
                            let _e5256 = submat;
                            if (_e5256 == 10u) {
                                {
                                    u_lo = 0.004f;
                                    u_hi = 0.329f;
                                }
                            } else {
                                let _e5261 = submat;
                                if (_e5261 == 12u) {
                                    {
                                        u_lo = 0.671f;
                                        u_hi = 0.996f;
                                    }
                                }
                            }
                            let _e5266 = draw;
                            mir_mode = u32((max(_e5266.params.w, 0f) + 0.5f));
                            let _e5279 = mir_mode;
                            if ((_e5279 & 1u) != 0u) {
                                {
                                    let _e5284 = v_uv0_1;
                                    let _e5286 = draw;
                                    let _e5290 = draw;
                                    u_loc = clamp(((_e5284.x - _e5286.uv1_.x) * _e5290.uv1_.y), 0f, 1f);
                                    let _e5297 = mir_mode;
                                    if ((_e5297 & 2u) != 0u) {
                                        let _e5303 = u_loc;
                                        u_loc = (1f - _e5303);
                                    }
                                    let _e5305 = v_uv0_1;
                                    let _e5307 = draw;
                                    let _e5311 = draw;
                                    v_loc = clamp(((_e5305.y - _e5307.uv1_.z) * _e5311.uv1_.w), 0f, 1f);
                                    let _e5318 = mir_mode;
                                    if ((_e5318 & 4u) != 0u) {
                                        let _e5324 = v_loc;
                                        v_loc = (1f - _e5324);
                                    }
                                }
                            } else {
                                {
                                    let _e5326 = v_position_1;
                                    let _e5328 = draw;
                                    let _e5332 = draw;
                                    u_loc = clamp(((_e5326.x - _e5328.uv1_.x) * _e5332.uv1_.y), 0f, 1f);
                                    let _e5340 = v_position_1;
                                    let _e5342 = draw;
                                    let _e5346 = draw;
                                    v_loc = clamp((1f - ((_e5340.y - _e5342.uv1_.z) * _e5346.uv1_.w)), 0f, 1f);
                                }
                            }
                            let _e5354 = u_lo;
                            let _e5355 = u_hi;
                            let _e5357 = u_loc;
                            let _e5360 = v_loc;
                            muv_3 = vec2<f32>(mix(_e5354, _e5355, (1f - _e5357)), clamp(_e5360, 0.01f, 0.99f));
                            let _e5366 = muv_3;
                            let _e5367 = textureSample(mirror_map_tex, mirror_map_smp, _e5366);
                            colour_2 = (_e5367.xyz * 0.92f);
                        }
                    } else {
                        {
                            let _e5371 = r;
                            let _e5373 = env(_e5371, 0.25f);
                            colour_2 = (_e5373 * 0.85f);
                        }
                    }
                    alpha_2 = 1f;
                }
            } else {
                let _e5377 = kIsGlassAdd;
                let _e5378 = kIsGlassBlend;
                let _e5382 = klass;
                if (_e5377 || ((_e5378 || (kCarPassMode == 0i)) && (_e5382 == kGlass))) {
                    {
                        let _e5386 = kIsGlassAdd;
                        let _e5387 = flags;
                        let _e5391 = submat;
                        if (_e5386 || (((_e5387 & kFlagCover) != 0u) && (_e5391 == 8u))) {
                            {
                                let _e5396 = occlusion;
                                let _e5399 = lit_2;
                                let _e5400 = sun_hemi;
                                cov_occ = (_e5396 * mix(0.24f, 1f, (_e5399 * _e5400)));
                                let _e5405 = r;
                                let _e5407 = env(_e5405, 0f);
                                let _e5408 = frame;
                                let _e5412 = cov_occ;
                                cov_refl = ((_e5407 * _e5408.reflect_tint.xyz) * _e5412);
                                let _e5415 = direct_col;
                                let _e5416 = nh_3;
                                let _e5418 = safe_spec_pow(_e5416, 128f);
                                let _e5423 = ndl;
                                let _e5425 = lit_2;
                                let _e5427 = dyn_spec_coat;
                                cov_spec = (((((_e5415 * f32(_e5418)) * 1.4f) * _e5423) * _e5425) + (_e5427 * 0.65f));
                                let _e5432 = flags;
                                let _e5436 = draw;
                                if (((_e5432 & kFlagSlot1_) != 0u) && (_e5436.params.w > 0.01f)) {
                                    {
                                        let _e5449 = nv;
                                        F_cov = clamp((0.038f + (0.8177f * pow((1f - _e5449), 5f))), 0.038f, 0.9f);
                                        let _e5459 = draw_tint;
                                        if (_e5459.w > 0.01f) {
                                            let _e5463 = draw_tint;
                                            local_153 = _e5463.w;
                                        } else {
                                            local_153 = 0.7f;
                                        }
                                        let _e5467 = local_153;
                                        lens_ps = _e5467;
                                        let _e5469 = t1_;
                                        let _e5471 = lens_ps;
                                        let _e5473 = diffuse_light;
                                        lens_diff = (((_e5469.xyz * _e5471) * _e5473) * 0.15f);
                                        let _e5481 = flags;
                                        if ((_e5481 & kFlagLampEmissive) != 0u) {
                                            {
                                                let _e5485 = t1_;
                                                let _e5487 = t1_;
                                                let _e5489 = t1_;
                                                peak_1 = max(_e5485.x, max(_e5487.y, _e5489.z));
                                                let _e5498 = peak_1;
                                                lens_detail_1 = mix(0.65f, 1.3f, smoothstep(0.02f, 0.6f, _e5498));
                                                let _e5504 = nv;
                                                ang_1 = (0.65f + (0.35f * pow(_e5504, 0.85f)));
                                                let _e5512 = frame;
                                                cov_hdr_gain = mix(1.85f, 3.15f, clamp(_e5512.sky_color.w, 0f, 1f));
                                                let _e5520 = draw_tint;
                                                let _e5522 = lens_detail_1;
                                                let _e5524 = ang_1;
                                                if kLinearOut {
                                                    let _e5526 = cov_hdr_gain;
                                                    local_154 = _e5526;
                                                } else {
                                                    local_154 = 0.95f;
                                                }
                                                let _e5529 = local_154;
                                                cov_emit = (((_e5520.xyz * _e5522) * _e5524) * _e5529);
                                            }
                                        }
                                        let _e5531 = lens_diff;
                                        let _e5532 = F_cov;
                                        let _e5533 = cov_refl;
                                        let _e5536 = cov_spec;
                                        let _e5538 = cov_emit;
                                        colour_2 = (((_e5531 + (_e5532 * _e5533)) + _e5536) + _e5538);
                                    }
                                } else {
                                    {
                                        let _e5540 = draw_tint;
                                        let _e5544 = draw_tint;
                                        is_red_2 = ((_e5540.x > 0.15f) && (_e5544.y < 0.05f));
                                        let _e5550 = draw_tint;
                                        let _e5554 = draw_tint;
                                        let _e5559 = draw_tint;
                                        is_amber_2 = (((_e5550.x > 0.35f) && (_e5554.y > 0.1f)) && (_e5559.z < 0.05f));
                                        let _e5568 = nv;
                                        F_cov_1 = mix(0.1f, 0.4f, pow((1f - _e5568), 5f));
                                        let _e5574 = is_red_2;
                                        if _e5574 {
                                            let _e5579 = diffuse_light;
                                            local_156 = (vec3<f32>(0.032f, 0.001f, 0.001f) * _e5579);
                                        } else {
                                            let _e5581 = is_amber_2;
                                            if _e5581 {
                                                let _e5586 = diffuse_light;
                                                local_155 = (vec3<f32>(0.095f, 0.036f, 0.003f) * _e5586);
                                            } else {
                                                local_155 = vec3(0f);
                                            }
                                            let _e5591 = local_155;
                                            local_156 = _e5591;
                                        }
                                        let _e5593 = local_156;
                                        lens_diff_1 = _e5593;
                                        let _e5595 = lens_diff_1;
                                        let _e5596 = F_cov_1;
                                        let _e5597 = cov_refl;
                                        let _e5600 = cov_spec;
                                        colour_2 = ((_e5595 + (_e5596 * _e5597)) + _e5600);
                                    }
                                }
                                alpha_2 = 1f;
                            }
                        } else {
                            let _e5603 = submat;
                            if (_e5603 == 6u) {
                                {
                                    let _e5606 = base;
                                    let _e5607 = diffuse_light;
                                    colour_2 = (_e5606 * (_e5607 + vec3(0.02f)));
                                }
                            } else {
                                {
                                    let _e5612 = frame;
                                    let _e5617 = flags;
                                    cockpit_interior_glass_1 = ((_e5612.shadow_bias.y > 0.5f) && ((_e5617 & kFlagInstanced) == 0u));
                                    let _e5623 = cockpit_interior_glass_1;
                                    let _e5625 = frame;
                                    drive_ext_glass = (!(_e5623) && (kDriveMode || (_e5625.drive.w > 0.5f)));
                                    let _e5633 = cockpit_interior_glass_1;
                                    if _e5633 {
                                        let _e5637 = nv;
                                        local_157 = clamp((0.047f + (0.7f * pow((1f - _e5637), 4.35f))), 0.047f, 0.92f);
                                    } else {
                                        let _e5649 = nv;
                                        local_157 = clamp((0.115f + (0.78f * pow((1f - _e5649), 3.2f))), 0.115f, 0.88f);
                                    }
                                    let _e5659 = local_157;
                                    F_glass = _e5659;
                                    let _e5661 = cockpit_interior_glass_1;
                                    if _e5661 {
                                        local_159 = 0.18f;
                                    } else {
                                        let _e5663 = drive_ext_glass;
                                        if _e5663 {
                                            local_158 = 1.05f;
                                        } else {
                                            local_158 = 0.82f;
                                        }
                                        let _e5667 = local_158;
                                        local_159 = _e5667;
                                    }
                                    let _e5669 = local_159;
                                    glass_refl_damp = _e5669;
                                    let _e5671 = r;
                                    let _e5673 = env(_e5671, 0f);
                                    raw_glass_env = _e5673;
                                    let _e5675 = drive_ext_glass;
                                    if _e5675 {
                                        {
                                            let _e5676 = raw_glass_env;
                                            let _e5679 = raw_glass_env;
                                            raw_glass_env = (_e5676 / (vec3(1f) + (_e5679 * 0.04f)));
                                        }
                                    }
                                    let _e5686 = occlusion;
                                    let _e5690 = lit_2;
                                    glass_occ = (mix(0.8f, 1f, _e5686) * mix(0.82f, 1f, _e5690));
                                    let _e5694 = raw_glass_env;
                                    let _e5695 = frame;
                                    let _e5699 = glass_occ;
                                    let _e5702 = glass_crack_vein;
                                    let _e5707 = glass_refl_damp;
                                    glass_refl = ((((_e5694 * _e5695.reflect_tint.xyz) * _e5699) * (1f - (_e5702 * 0.55f))) * _e5707);
                                    let _e5710 = direct_col;
                                    let _e5711 = nh_3;
                                    let _e5713 = safe_spec_pow(_e5711, 280f);
                                    let _e5718 = ndl;
                                    let _e5720 = lit_2;
                                    let _e5723 = glass_crack_vein;
                                    let _e5728 = cockpit_interior_glass_1;
                                    if _e5728 {
                                        local_160 = 0.35f;
                                    } else {
                                        local_160 = 1f;
                                    }
                                    let _e5732 = local_160;
                                    sun_glass_spec = ((((((_e5710 * f32(_e5713)) * 0.45f) * _e5718) * _e5720) * (1f - (_e5723 * 0.6f))) * _e5732);
                                    let _e5735 = sun_glass_spec;
                                    let _e5736 = dyn_spec_coat;
                                    let _e5738 = glass_crack_vein;
                                    glass_spec = (_e5735 + (_e5736 * (1f - (_e5738 * 0.5f))));
                                    let _e5749 = diffuse_light;
                                    let _e5750 = direct_col;
                                    let _e5755 = glass_crack_vein;
                                    crack_scatter = (((vec3<f32>(0.48f, 0.56f, 0.54f) * (_e5749 + (_e5750 * 0.25f))) * _e5755) * 0.42f);
                                    if kLinearOut {
                                        let _e5760 = alpha_2;
                                        local_161 = _e5760;
                                    } else {
                                        let _e5761 = alpha_2;
                                        local_161 = pow(clamp(_e5761, 0f, 1f), 2.2f);
                                    }
                                    let _e5768 = local_161;
                                    glass_premul = _e5768;
                                    let _e5770 = base;
                                    let _e5771 = diffuse_light;
                                    let _e5773 = glass_premul;
                                    let _e5775 = F_glass;
                                    let _e5776 = glass_refl;
                                    let _e5779 = glass_spec;
                                    let _e5781 = crack_scatter;
                                    let _e5783 = emissive;
                                    colour_2 = ((((((_e5770 * _e5771) * _e5773) + (_e5775 * _e5776)) + _e5779) + _e5781) + _e5783);
                                    let _e5785 = alpha_2;
                                    let _e5786 = F_glass;
                                    let _e5787 = cockpit_interior_glass_1;
                                    if _e5787 {
                                        local_162 = 0.18f;
                                    } else {
                                        local_162 = 0.16f;
                                    }
                                    let _e5791 = local_162;
                                    alpha_2 = clamp((_e5785 + (_e5786 * _e5791)), 0f, 0.88f);
                                }
                            }
                        }
                    }
                } else {
                    let _e5797 = kAllowOpaqueMats;
                    let _e5798 = is_clearcoat;
                    if (_e5797 && _e5798) {
                        {
                            let _e5800 = coat_uses_smooth_normal;
                            if _e5800 {
                                let _e5801 = n_smooth;
                                local_163 = _e5801;
                            } else {
                                let _e5802 = n_6;
                                local_163 = _e5802;
                            }
                            let _e5804 = local_163;
                            n_coat = _e5804;
                            let _e5808 = kIsInstPass;
                            let _e5811 = coat_uses_smooth_normal;
                            let _e5814 = frame;
                            let _e5820 = eye_dist;
                            let _e5824 = coat_mask;
                            if ((((((kEnableCarDetail && !(kEnvProbe)) && !(_e5808)) && !(_e5811)) && (_e5814.phase_b_params.x > 0.5f)) && (_e5820 < 4f)) && (_e5824 > 0.05f)) {
                                {
                                    let _e5831 = eye_dist;
                                    let _e5834 = coat_mask;
                                    peel_fade = ((1f - smoothstep(1.8f, 4f, _e5831)) * _e5834);
                                    let _e5837 = n_6;
                                    an_p = abs(_e5837);
                                    let _e5840 = an_p;
                                    let _e5842 = an_p;
                                    let _e5845 = an_p;
                                    let _e5847 = an_p;
                                    if ((_e5840.y >= _e5842.x) && (_e5845.y >= _e5847.z)) {
                                        let _e5851 = v_local_pos_1;
                                        local_165 = _e5851.xz;
                                    } else {
                                        let _e5853 = an_p;
                                        let _e5855 = an_p;
                                        if (_e5853.x >= _e5855.z) {
                                            let _e5858 = v_local_pos_1;
                                            local_164 = _e5858.zy;
                                        } else {
                                            let _e5860 = v_local_pos_1;
                                            local_164 = _e5860.xy;
                                        }
                                        let _e5863 = local_164;
                                        local_165 = _e5863;
                                    }
                                    let _e5865 = local_165;
                                    puv = _e5865;
                                    let _e5867 = puv;
                                    gp_1 = (_e5867 * 115f);
                                    let _e5871 = gp_1;
                                    let _e5872 = vnoise(_e5871);
                                    p0_ = _e5872;
                                    let _e5874 = gp_1;
                                    let _e5879 = vnoise((_e5874 + vec2<f32>(0.35f, 0f)));
                                    let _e5880 = p0_;
                                    let _e5882 = gp_1;
                                    let _e5887 = vnoise((_e5882 + vec2<f32>(0f, 0.35f)));
                                    let _e5888 = p0_;
                                    g_peel = vec2<f32>((_e5879 - _e5880), (_e5887 - _e5888));
                                    let _e5892 = n_6;
                                    let _e5893 = T_frame;
                                    let _e5894 = g_peel;
                                    let _e5897 = B_frame;
                                    let _e5898 = g_peel;
                                    let _e5903 = peel_fade;
                                    n_coat = normalize((_e5892 + (((_e5893 * _e5894.x) + (_e5897 * _e5898.y)) * (0.045f * _e5903))));
                                }
                            }
                            let _e5908 = view;
                            let _e5910 = n_coat;
                            r_coat = reflect(-(_e5908), _e5910);
                            let _e5913 = n_coat;
                            let _e5914 = view;
                            nv_c = clamp(dot(_e5913, _e5914), 0f, 1f);
                            let _e5920 = n_coat;
                            let _e5921 = key;
                            nl_c = clamp(dot(_e5920, _e5921), 0f, 1f);
                            let _e5927 = n_coat;
                            let _e5928 = h_6;
                            nh_c = clamp(dot(_e5927, _e5928), 0f, 1f);
                            let _e5934 = kIsInstPass;
                            let _e5935 = flags;
                            is_inst = (_e5934 || ((_e5935 & kFlagInstanced) != 0u));
                            let _e5947 = klass;
                            if (_e5947 == kCarbon) {
                                {
                                    p_fidx = 1.95f;
                                    let _e5950 = submat;
                                    if (_e5950 == 25u) {
                                        local_166 = 0.25f;
                                    } else {
                                        local_166 = 0.85f;
                                    }
                                    let _e5956 = local_166;
                                    p_fscl = _e5956;
                                    p_cube = 1f;
                                }
                            } else {
                                let _e5958 = is_inst;
                                if !(_e5958) {
                                    {
                                        let _e5960 = frame;
                                        p_fidx = clamp(_e5960.paint_shader_a.x, 1f, 5f);
                                        let _e5966 = frame;
                                        p_fscl = clamp(_e5966.paint_shader_a.y, 0f, 1.5f);
                                        let _e5972 = frame;
                                        p_cube = clamp(_e5972.paint_shader_a.z, 0f, 2f);
                                    }
                                }
                            }
                            let _e5978 = klass;
                            let _e5980 = p_fidx;
                            let _e5983 = p_fscl;
                            is_factory_matte = ((_e5978 != kCarbon) && ((_e5980 <= 1.25f) && (_e5983 <= 0.3f)));
                            let _e5988 = p_fidx;
                            let _e5991 = p_fidx;
                            f0_ratio = ((_e5988 - 1f) / (_e5991 + 1f));
                            let _e5996 = f0_ratio;
                            let _e5997 = f0_ratio;
                            let _e5999 = is_factory_matte;
                            if _e5999 {
                                local_167 = 0.004f;
                            } else {
                                local_167 = 0.038f;
                            }
                            let _e6003 = local_167;
                            F0_coat = clamp((_e5996 * _e5997), _e6003, 0.35f);
                            let _e6008 = nv_c;
                            omv_c = (1f - _e6008);
                            let _e6011 = omv_c;
                            let _e6012 = omv_c;
                            omv_c2_ = (_e6011 * _e6012);
                            let _e6016 = nl_c;
                            oml_c = (1f - _e6016);
                            let _e6019 = oml_c;
                            let _e6020 = oml_c;
                            oml_c2_ = (_e6019 * _e6020);
                            let _e6023 = is_factory_matte;
                            let _e6025 = frame;
                            if (!(_e6023) && (kDriveMode || (_e6025.drive.w > 0.5f))) {
                                let _e6032 = omv_c;
                                local_168 = pow(max(_e6032, 0f), 4.5f);
                            } else {
                                let _e6037 = omv_c2_;
                                let _e6038 = omv_c2_;
                                let _e6040 = omv_c;
                                local_168 = ((_e6037 * _e6038) * _e6040);
                            }
                            let _e6043 = local_168;
                            coat_fres_v = _e6043;
                            let _e6045 = F0_coat;
                            let _e6047 = F0_coat;
                            let _e6049 = p_fscl;
                            let _e6051 = coat_fres_v;
                            let _e6054 = F0_coat;
                            let _e6057 = coat_mask;
                            F_coat_v = (clamp((_e6045 + (((1f - _e6047) * _e6049) * _e6051)), _e6054, 0.9f) * _e6057);
                            let _e6060 = F0_coat;
                            let _e6062 = F0_coat;
                            let _e6064 = p_fscl;
                            let _e6066 = oml_c2_;
                            let _e6067 = oml_c2_;
                            let _e6069 = oml_c;
                            let _e6073 = F0_coat;
                            let _e6076 = coat_mask;
                            F_coat_l = (clamp((_e6060 + (((1f - _e6062) * _e6064) * ((_e6066 * _e6067) * _e6069))), _e6073, 0.9f) * _e6076);
                            let _e6081 = n_coat;
                            let _e6082 = up_3;
                            up_coat = smoothstep(0f, 0.6f, dot(_e6081, _e6082));
                            let _e6086 = frame;
                            if (kDriveMode || (_e6086.drive.w > 0.5f)) {
                                let _e6094 = up_coat;
                                local_169 = mix(0.38f, 1.32f, _e6094);
                            } else {
                                local_169 = 0.72f;
                            }
                            let _e6098 = local_169;
                            let _e6099 = is_factory_matte;
                            if _e6099 {
                                let _e6102 = p_fscl;
                                local_170 = mix(0.18f, 0.65f, clamp((_e6102 / 0.3f), 0f, 1f));
                            } else {
                                local_170 = 1f;
                            }
                            let _e6111 = local_170;
                            coat_env_scale = (_e6098 * _e6111);
                            let _e6114 = is_factory_matte;
                            if _e6114 {
                                local_172 = 3.8f;
                            } else {
                                let _e6116 = klass;
                                let _e6118 = submat;
                                if ((_e6116 == kCarbon) && (_e6118 == 25u)) {
                                    local_171 = 2.2f;
                                } else {
                                    local_171 = 0.2f;
                                }
                                let _e6125 = local_171;
                                local_172 = _e6125;
                            }
                            let _e6127 = local_172;
                            coat_env_lod = _e6127;
                            let _e6129 = r_coat;
                            let _e6130 = coat_env_lod;
                            let _e6131 = env(_e6129, _e6130);
                            let _e6132 = frame;
                            let _e6136 = occ_refl;
                            let _e6138 = coat_env_scale;
                            coat_refl = (((_e6131 * _e6132.reflect_tint.xyz) * _e6136) * _e6138);
                            let _e6141 = is_factory_matte;
                            if _e6141 {
                                local_174 = 0.32f;
                            } else {
                                let _e6143 = klass;
                                let _e6145 = submat;
                                if ((_e6143 == kCarbon) && (_e6145 == 25u)) {
                                    local_173 = 0.16f;
                                } else {
                                    local_173 = 0.065f;
                                }
                                let _e6152 = local_173;
                                local_174 = _e6152;
                            }
                            let _e6154 = local_174;
                            coat_rough = _e6154;
                            let _e6156 = p_fscl;
                            coat_spec_scale = clamp(_e6156, 0f, 1f);
                            let _e6161 = nh_c;
                            let _e6162 = coat_rough;
                            let _e6163 = ggx_d(_e6161, _e6162);
                            let _e6167 = coat_spec_scale;
                            coat_ggx = ((f32(_e6163) * 0.022f) * _e6167);
                            let _e6170 = is_inst;
                            let _e6172 = klass;
                            let _e6175 = frame;
                            if ((!(_e6170) && (_e6172 != kCarbon)) && (_e6175.paint_shader_a.w > 0.001f)) {
                                let _e6181 = nh_c;
                                let _e6182 = frame;
                                let _e6188 = safe_spec_pow(_e6181, clamp(_e6182.paint_shader_d.z, 8f, 256f));
                                let _e6190 = frame;
                                local_175 = ((f32(_e6188) * _e6190.paint_shader_a.w) * 0.35f);
                            } else {
                                local_175 = 0f;
                            }
                            let _e6198 = local_175;
                            xml_spec1_ = _e6198;
                            let _e6200 = direct_col;
                            let _e6201 = coat_ggx;
                            let _e6202 = xml_spec1_;
                            let _e6205 = nl_c;
                            let _e6207 = lit_2;
                            let _e6209 = dyn_spec_coat;
                            let _e6210 = coat_spec_scale;
                            let _e6213 = coat_mask;
                            coat_spec = (((((_e6200 * (_e6201 + _e6202)) * _e6205) * _e6207) + (_e6209 * _e6210)) * _e6213);
                            let _e6217 = F_coat_v;
                            let _e6220 = F_coat_l;
                            base_atten_direct = ((1f - _e6217) * (1f - _e6220));
                            let _e6225 = F_coat_v;
                            base_atten_ibl = (1f - _e6225);
                            let _e6230 = frame;
                            let _e6236 = klass;
                            if ((kDriveMode || (_e6230.drive.w > 0.5f)) && (_e6236 == kPaint)) {
                                {
                                    let _e6243 = v_local_pos_1;
                                    lower_ao = mix(0.62f, 1f, smoothstep(0.05f, 0.78f, _e6243.y));
                                    let _e6250 = ndl;
                                    let _e6251 = lit_2;
                                    sun_face = mix(0.76f, 0.96f, clamp((_e6250 * _e6251), 0f, 1f));
                                    let _e6258 = sun_face;
                                    let _e6259 = lower_ao;
                                    paint_drive_atten = (_e6258 * _e6259);
                                }
                            }
                            let _e6261 = base;
                            let _e6262 = paint_scale;
                            let _e6264 = paint_drive_atten;
                            let _e6266 = diffuse_light;
                            let _e6268 = base_atten_ibl;
                            basecoat = ((((_e6261 * _e6262) * _e6264) * _e6266) * _e6268);
                            let _e6271 = paint_metallic;
                            if (_e6271 > 0.01f) {
                                {
                                    let _e6274 = coat_uses_smooth_normal;
                                    if (kMobileFast && !(_e6274)) {
                                        let _e6277 = coat_refl;
                                        let _e6278 = p_cube;
                                        let _e6279 = coat_env_scale;
                                        local_176 = (_e6277 * (_e6278 / max(_e6279, 0.05f)));
                                    } else {
                                        let _e6284 = r;
                                        let _e6286 = env(_e6284, 3.4f);
                                        let _e6287 = frame;
                                        let _e6291 = occ_refl;
                                        let _e6293 = p_cube;
                                        local_176 = (((_e6286 * _e6287.reflect_tint.xyz) * _e6291) * _e6293);
                                    }
                                    let _e6296 = local_176;
                                    met_cube = _e6296;
                                    let _e6298 = is_inst;
                                    if _e6298 {
                                        local_177 = vec4<f32>(3f, 12f, 2f, 4f);
                                    } else {
                                        let _e6304 = frame;
                                        local_177 = _e6304.paint_shader_b;
                                    }
                                    let _e6307 = local_177;
                                    ps_b = _e6307;
                                    let _e6309 = ps_b;
                                    s2_gain = clamp((_e6309.x / 7f), 0.25f, 2.2f);
                                    let _e6318 = ps_b;
                                    s2_alpha = clamp((sqrt((2f / max((_e6318.y + 2f), 3f))) * 0.52f), 0.14f, 0.45f);
                                    let _e6332 = nh_3;
                                    let _e6333 = s2_alpha;
                                    let _e6334 = ggx_d(_e6332, _e6333);
                                    let _e6338 = s2_gain;
                                    lobe_mid = ((f32(_e6334) * 0.15f) * _e6338);
                                    let _e6343 = is_inst;
                                    if !((kMobileFast && _e6343)) {
                                        {
                                            let _e6346 = ps_b;
                                            s3_gain = clamp((_e6346.z / 6f), 0.25f, 2.2f);
                                            let _e6355 = ps_b;
                                            s3_alpha = clamp((sqrt((2f / max((_e6355.w + 2f), 3f))) * 0.82f), 0.28f, 0.72f);
                                            let _e6369 = nh_3;
                                            let _e6370 = s3_alpha;
                                            let _e6371 = ggx_d(_e6369, _e6370);
                                            let _e6375 = s3_gain;
                                            lobe_broad = ((f32(_e6371) * 0.24f) * _e6375);
                                        }
                                    }
                                    let _e6377 = base;
                                    flake_tint = mix(_e6377, vec3(0.95f), vec3(0.35f));
                                    let _e6384 = basecoat;
                                    let _e6385 = base;
                                    let _e6386 = met_cube;
                                    let _e6389 = paint_drive_atten;
                                    let _e6392 = paint_metallic;
                                    let _e6394 = base_atten_ibl;
                                    basecoat = (_e6384 + ((((_e6385 * _e6386) * (0.36f * _e6389)) * _e6392) * _e6394));
                                    let _e6397 = basecoat;
                                    let _e6398 = base;
                                    let _e6399 = direct_col;
                                    let _e6401 = lobe_mid;
                                    let _e6402 = lobe_broad;
                                    let _e6405 = ndl;
                                    let _e6407 = lit_2;
                                    let _e6409 = paint_metallic;
                                    let _e6411 = base_atten_direct;
                                    basecoat = (_e6397 + ((((((_e6398 * _e6399) * (_e6401 + _e6402)) * _e6405) * _e6407) * _e6409) * _e6411));
                                    let _e6418 = is_inst;
                                    let _e6421 = flake_boost;
                                    if ((((kEnableCarDetail && !(kEnvProbe)) && !(kMobileFast)) && !(_e6418)) && (_e6421 > 0.01f)) {
                                        {
                                            let _e6425 = v_local_pos_1;
                                            let _e6426 = n_6;
                                            let _e6427 = h_6;
                                            let _e6428 = T_frame;
                                            let _e6429 = B_frame;
                                            let _e6431 = frame;
                                            let _e6434 = eval_multiscale_flake(_e6425, _e6426, _e6427, _e6428, _e6429, 220f, _e6431.phase_b_params.x);
                                            glint = _e6434;
                                            let _e6436 = basecoat;
                                            let _e6437 = flake_tint;
                                            let _e6438 = direct_col;
                                            let _e6440 = glint;
                                            let _e6442 = flake_boost;
                                            let _e6444 = ndl;
                                            let _e6446 = lit_2;
                                            let _e6448 = paint_metallic;
                                            let _e6450 = base_atten_direct;
                                            basecoat = (_e6436 + (((((((_e6437 * _e6438) * _e6440) * _e6442) * _e6444) * _e6446) * _e6448) * _e6450));
                                        }
                                    }
                                }
                            }
                            let _e6453 = basecoat;
                            let _e6454 = F_coat_v;
                            let _e6455 = coat_refl;
                            let _e6458 = coat_spec;
                            let _e6460 = emissive;
                            colour_2 = (((_e6453 + (_e6454 * _e6455)) + _e6458) + _e6460);
                        }
                    } else {
                        let _e6462 = kAllowOpaqueMats;
                        let _e6463 = kIsInstPass;
                        let _e6467 = klass;
                        let _e6470 = submat;
                        let _e6473 = submat;
                        if (((_e6462 && !((kMobileFast && _e6463))) && (_e6467 == kRim)) && ((_e6470 == 3u) || (_e6473 == 13u))) {
                            {
                                let _e6478 = v_hub_radial_1;
                                let _e6479 = n_6;
                                let _e6480 = v_hub_radial_1;
                                let _e6481 = n_6;
                                rad_v = (_e6478 - (_e6479 * dot(_e6480, _e6481)));
                                let _e6486 = rad_v;
                                rlen = length(_e6486);
                                let _e6489 = rlen;
                                if (_e6489 > 0.0001f) {
                                    let _e6492 = rad_v;
                                    let _e6493 = rlen;
                                    local_178 = (_e6492 / vec3(_e6493));
                                } else {
                                    let _e6496 = T_frame;
                                    local_178 = _e6496;
                                }
                                let _e6498 = local_178;
                                R_axis = _e6498;
                                let _e6500 = n_6;
                                let _e6501 = R_axis;
                                T_axis = normalize(cross(_e6500, _e6501));
                                let _e6505 = n_6;
                                let _e6506 = h_6;
                                let _e6507 = T_axis;
                                let _e6508 = R_axis;
                                let _e6511 = aniso_ggx_d(_e6505, _e6506, _e6507, _e6508, 0.09f, 0.45f);
                                d_aniso = _e6511;
                                let _e6515 = base;
                                let _e6518 = metal;
                                rotor_f0_ = mix(vec3(0.04f), (_e6515 * 1.15f), vec3(_e6518));
                                let _e6523 = nv;
                                omv_rot = (1f - _e6523);
                                let _e6526 = omv_rot;
                                let _e6527 = omv_rot;
                                omv_rot2_ = (_e6526 * _e6527);
                                let _e6530 = rotor_f0_;
                                let _e6533 = rotor_f0_;
                                let _e6535 = omv_rot2_;
                                let _e6536 = omv_rot2_;
                                let _e6538 = omv_rot;
                                rotor_f = (_e6530 + ((vec3(1f) - _e6533) * ((_e6535 * _e6536) * _e6538)));
                                let _e6543 = direct_col;
                                let _e6544 = rotor_f;
                                let _e6546 = d_aniso;
                                let _e6550 = ndl;
                                let _e6552 = lit_2;
                                let _e6554 = dyn_spec_std;
                                aniso_spec = (((((_e6543 * _e6544) * (_e6546 * 0.18f)) * _e6550) * _e6552) + (_e6554 * 0.45f));
                                let _e6562 = kIsInstPass;
                                if !(_e6562) {
                                    {
                                        let _e6566 = flags;
                                        if ((_e6566 & kFlagInstanced) == 0u) {
                                            {
                                                let _e6570 = v_local_pos_1;
                                                disc_r = length(_e6570.yz);
                                                let _e6574 = draw;
                                                let _e6579 = draw;
                                                if ((_e6574.params.w >= 0.08f) && (_e6579.params.w <= 0.3f)) {
                                                    let _e6585 = draw;
                                                    local_179 = _e6585.params.w;
                                                } else {
                                                    local_179 = 0.175f;
                                                }
                                                let _e6590 = local_179;
                                                rotor_r = _e6590;
                                                let _e6592 = rotor_r;
                                                let _e6595 = rotor_r;
                                                let _e6598 = disc_r;
                                                let _e6601 = rotor_r;
                                                let _e6604 = rotor_r;
                                                let _e6607 = disc_r;
                                                pad_ring = (smoothstep((_e6592 * 0.42f), (_e6595 * 0.64f), _e6598) * (1f - smoothstep((_e6601 * 0.94f), (_e6604 * 1.18f), _e6607)));
                                                let _e6612 = submat;
                                                let _e6615 = v_position_1;
                                                is_rear_rotor = ((_e6612 == 13u) || (_e6615.z > 0.15f));
                                                let _e6621 = frame;
                                                let _e6624 = frame;
                                                front_h = max(_e6621.dyn_light_meta.y, _e6624.phase_b_params.y);
                                                let _e6629 = frame;
                                                let _e6634 = frame;
                                                if ((_e6629.dyn_light_meta.y > 0.0001f) || (_e6634.dyn_light_meta.z > 0.0001f)) {
                                                    let _e6640 = frame;
                                                    local_180 = _e6640.dyn_light_meta.z;
                                                } else {
                                                    let _e6643 = frame;
                                                    local_180 = (_e6643.phase_b_params.y * 0.4286f);
                                                }
                                                let _e6649 = local_180;
                                                rear_h = _e6649;
                                                let _e6651 = is_rear_rotor;
                                                if _e6651 {
                                                    let _e6652 = rear_h;
                                                    local_181 = _e6652;
                                                } else {
                                                    let _e6653 = front_h;
                                                    local_181 = _e6653;
                                                }
                                                let _e6655 = local_181;
                                                rotor_heat = _e6655;
                                                let _e6656 = rotor_heat;
                                                let _e6657 = blackbody_rotor_rgb(_e6656);
                                                let _e6658 = pad_ring;
                                                thermal_glow = (_e6657 * _e6658);
                                            }
                                        }
                                    }
                                }
                                let _e6660 = r;
                                let _e6662 = gloss;
                                let _e6666 = env(_e6660, ((1f - _e6662) * 6f));
                                let _e6667 = frame;
                                let _e6671 = occ_refl;
                                reflection = ((_e6666 * _e6667.reflect_tint.xyz) * _e6671);
                                let _e6674 = base;
                                let _e6676 = metal;
                                let _e6679 = diffuse_light;
                                let _e6681 = rotor_f;
                                let _e6682 = reflection;
                                let _e6687 = aniso_spec;
                                let _e6689 = thermal_glow;
                                let _e6691 = emissive;
                                colour_2 = ((((((_e6674 * (1f - _e6676)) * _e6679) + ((_e6681 * _e6682) * 0.85f)) + _e6687) + _e6689) + _e6691);
                            }
                        } else {
                            {
                                let _e6694 = nv;
                                omv_std = (1f - _e6694);
                                let _e6697 = omv_std;
                                let _e6698 = omv_std;
                                omv_std2_ = (_e6697 * _e6698);
                                let _e6701 = reflectivity;
                                let _e6702 = gloss;
                                let _e6703 = reflectivity;
                                let _e6705 = reflectivity;
                                let _e6707 = omv_std2_;
                                let _e6708 = omv_std2_;
                                let _e6710 = omv_std;
                                fresnel = (_e6701 + ((max(_e6702, _e6703) - _e6705) * ((_e6707 * _e6708) * _e6710)));
                                let _e6715 = fresnel;
                                let _e6717 = base;
                                let _e6720 = fresnel;
                                let _e6723 = metal;
                                specular_colour = mix(vec3(_e6715), (_e6717 * mix(0.5f, 1f, _e6720)), vec3(_e6723));
                                let _e6729 = gloss;
                                let _e6730 = gloss;
                                env_gain = mix(0.12f, 1f, (_e6729 * _e6730));
                                let _e6734 = klass;
                                if (_e6734 == kInterior) {
                                    {
                                        let _e6736 = submat;
                                        if (_e6736 == 23u) {
                                            local_184 = 0f;
                                        } else {
                                            let _e6740 = submat;
                                            if (_e6740 == 19u) {
                                                local_183 = 0.18f;
                                            } else {
                                                let _e6744 = submat;
                                                if (_e6744 == 5u) {
                                                    local_182 = 0.1f;
                                                } else {
                                                    local_182 = 0.02f;
                                                }
                                                let _e6750 = local_182;
                                                local_183 = _e6750;
                                            }
                                            let _e6752 = local_183;
                                            local_184 = _e6752;
                                        }
                                        let _e6754 = local_184;
                                        env_gain = _e6754;
                                    }
                                } else {
                                    let _e6755 = klass;
                                    let _e6757 = submat;
                                    if ((_e6755 == kChrome) && (_e6757 == 24u)) {
                                        {
                                            env_gain = 0.3f;
                                        }
                                    } else {
                                        let _e6762 = is_matte_paint;
                                        let _e6763 = kIsInstPass;
                                        let _e6766 = flags;
                                        if ((_e6762 && !(_e6763)) && ((_e6766 & kFlagInstanced) == 0u)) {
                                            {
                                                let _e6771 = frame;
                                                env_gain = clamp((_e6771.paint_shader_a.z * 0.35f), 0.04f, 0.35f);
                                            }
                                        }
                                    }
                                }
                                let _e6779 = env_gain;
                                if (_e6779 > 0.01f) {
                                    let _e6782 = r;
                                    let _e6784 = gloss;
                                    let _e6788 = env(_e6782, ((1f - _e6784) * 6f));
                                    let _e6789 = frame;
                                    let _e6793 = occ_refl;
                                    let _e6795 = env_gain;
                                    local_185 = (((_e6788 * _e6789.reflect_tint.xyz) * _e6793) * _e6795);
                                } else {
                                    local_185 = vec3(0f);
                                }
                                let _e6800 = local_185;
                                reflection_1 = _e6800;
                                let _e6804 = gloss;
                                spec_exp = mix(8f, 400f, _e6804);
                                let _e6807 = gloss;
                                spec_gain = _e6807;
                                let _e6809 = klass;
                                if (_e6809 == kInterior) {
                                    {
                                        let _e6811 = submat;
                                        if (_e6811 == 23u) {
                                            {
                                                spec_gain = 0f;
                                            }
                                        } else {
                                            let _e6815 = submat;
                                            let _e6818 = submat;
                                            if ((_e6815 == 5u) || (_e6818 == 19u)) {
                                                {
                                                    let _e6824 = gloss;
                                                    spec_exp = mix(16f, 120f, _e6824);
                                                }
                                            } else {
                                                {
                                                    spec_exp = 10f;
                                                    spec_gain = 0.16f;
                                                }
                                            }
                                        }
                                    }
                                } else {
                                    let _e6828 = is_matte_paint;
                                    let _e6829 = kIsInstPass;
                                    let _e6832 = flags;
                                    if ((_e6828 && !(_e6829)) && ((_e6832 & kFlagInstanced) == 0u)) {
                                        {
                                            let _e6837 = frame;
                                            spec_exp = clamp(_e6837.paint_shader_b.y, 4f, 64f);
                                            let _e6843 = frame;
                                            spec_gain = clamp((_e6843.paint_shader_b.x * 0.14f), 0.08f, 0.48f);
                                        }
                                    }
                                }
                                let _e6851 = nh_3;
                                let _e6852 = spec_exp;
                                let _e6853 = safe_spec_pow(_e6851, _e6852);
                                spec_pow_v = f32(_e6853);
                                let _e6856 = frame;
                                if (kDriveMode || (_e6856.drive.w > 0.5f)) {
                                    let _e6862 = direct_col;
                                    let _e6863 = spec_pow_v;
                                    let _e6865 = spec_exp;
                                    let _e6873 = ndl;
                                    let _e6875 = lit_2;
                                    let _e6877 = spec_gain;
                                    let _e6879 = dyn_spec_std;
                                    let _e6880 = klass;
                                    if (_e6880 == kInterior) {
                                        let _e6882 = spec_gain;
                                        local_186 = _e6882;
                                    } else {
                                        local_186 = 1f;
                                    }
                                    let _e6885 = local_186;
                                    local_187 = ((((((_e6862 * _e6863) * min(((_e6865 + 8f) * 0.04f), 12f)) * _e6873) * _e6875) * _e6877) + (_e6879 * _e6885));
                                } else {
                                    let _e6888 = spec_pow_v;
                                    let _e6889 = direct_col;
                                    let _e6891 = spec_gain;
                                    local_187 = ((_e6888 * _e6889) * _e6891);
                                }
                                let _e6894 = local_187;
                                highlight = _e6894;
                                let _e6896 = base;
                                let _e6898 = metal;
                                let _e6901 = diffuse_scale;
                                let _e6903 = diffuse_light;
                                let _e6905 = specular_colour;
                                let _e6906 = reflection_1;
                                let _e6907 = highlight;
                                let _e6911 = emissive;
                                colour_2 = (((((_e6896 * (1f - _e6898)) * _e6901) * _e6903) + (_e6905 * (_e6906 + _e6907))) + _e6911);
                                let _e6913 = kAllowOpaqueMats;
                                let _e6914 = kIsInstPass;
                                let _e6918 = klass;
                                if ((_e6913 && !((kMobileFast && _e6914))) && (_e6918 == kTyre)) {
                                    {
                                        let _e6921 = nh_3;
                                        let _e6922 = nh_3;
                                        nh2_ = (_e6921 * _e6922);
                                        let _e6925 = nh2_;
                                        let _e6926 = nh2_;
                                        let _e6928 = nh_3;
                                        let _e6932 = ndl;
                                        let _e6934 = lit_2;
                                        rubber_spec = (((((_e6925 * _e6926) * _e6928) * 0.16f) * _e6932) * _e6934);
                                        let _e6937 = omv_std2_;
                                        let _e6938 = omv_std;
                                        rubber_rim = ((_e6937 * _e6938) * 0.06f);
                                        if kMobileFast {
                                            let _e6943 = diffuse_light;
                                            local_188 = _e6943;
                                        } else {
                                            let _e6944 = n_6;
                                            let _e6946 = env(_e6944, 5f);
                                            local_188 = _e6946;
                                        }
                                        let _e6948 = local_188;
                                        tyre_env = _e6948;
                                        let _e6950 = colour_2;
                                        let _e6951 = direct_col;
                                        let _e6952 = rubber_spec;
                                        let _e6954 = tyre_env;
                                        let _e6955 = rubber_rim;
                                        let _e6957 = occlusion;
                                        colour_2 = (_e6950 + ((_e6951 * _e6952) + ((_e6954 * _e6955) * _e6957)));
                                    }
                                }
                            }
                        }
                    }
                }
            }
            let _e6961 = frame;
            let _e6969 = flags;
            if ((kDriveMode || (_e6961.drive.w > 0.5f)) && ((kCarPassMode != 0i) || ((_e6969 & kFlagMirror) == 0u))) {
                {
                    let _e6975 = kIsGlassAdd;
                    let _e6976 = klass;
                    let _e6978 = flags;
                    let _e6983 = submat;
                    is_add_pass = (_e6975 || (((_e6976 == kGlass) && ((_e6978 & kFlagCover) != 0u)) && (_e6983 == 8u)));
                    let _e6989 = is_add_pass;
                    let _e6991 = klass;
                    let _e6993 = is_fading_spoke;
                    if (!(_e6989) && ((_e6991 == kGlass) || _e6993)) {
                        let _e6996 = alpha_2;
                        local_189 = _e6996;
                    } else {
                        local_189 = 1f;
                    }
                    let _e6999 = local_189;
                    haze_alpha = _e6999;
                    let _e7001 = colour_2;
                    let _e7002 = eye_dist;
                    let _e7003 = view;
                    let _e7005 = up_3;
                    let _e7006 = key;
                    let _e7007 = haze_alpha;
                    let _e7008 = is_add_pass;
                    let _e7009 = apply_car_haze_dir(_e7001, _e7002, -(_e7003), _e7005, _e7006, _e7007, _e7008);
                    colour_2 = _e7009;
                }
            }
            let _e7010 = colour_2;
            let _e7011 = frame;
            colour_2 = (_e7010 * _e7011.options.x);
            let _e7015 = alpha_2;
            out_a = _e7015;
            let _e7019 = kIsGlassAdd;
            let _e7021 = flags;
            let _e7025 = is_fading_spoke;
            let _e7027 = klass;
            let _e7029 = submat;
            if (!(_e7019) && ((((_e7021 & kFlagBlurRim) != 0u) || _e7025) || ((_e7027 == kGlass) && (_e7029 == 6u)))) {
                {
                    post_premul = true;
                    let _e7036 = alpha_2;
                    out_a = _e7036;
                }
            } else {
                let _e7038 = kAllowOpaqueMats;
                let _e7040 = klass;
                let _e7043 = flags;
                let _e7050 = flags;
                if (((((kLinearOut && kEnableSsr) && _e7038) && (_e7040 != kGlass)) && ((_e7043 & kFlagCutout) == 0u)) && ((kCarPassMode != 0i) || ((_e7050 & kFlagMirror) == 0u))) {
                    {
                        let _e7056 = is_clearcoat;
                        if _e7056 {
                            {
                                let _e7057 = is_factory_matte;
                                if _e7057 {
                                    local_190 = 0f;
                                } else {
                                    let _e7060 = coat_mask;
                                    local_190 = clamp((0.52f * _e7060), 0f, 0.58f);
                                }
                                let _e7066 = local_190;
                                out_a = _e7066;
                            }
                        } else {
                            let _e7067 = klass;
                            let _e7069 = submat;
                            if ((_e7067 == kChrome) && (_e7069 != 24u)) {
                                {
                                    out_a = 0.95f;
                                }
                            } else {
                                let _e7074 = klass;
                                let _e7076 = submat;
                                if ((_e7074 == kOpaque) && (_e7076 == 26u)) {
                                    {
                                        out_a = 0.7f;
                                    }
                                } else {
                                    let _e7081 = klass;
                                    if (_e7081 == kRim) {
                                        {
                                            let _e7083 = submat;
                                            if (_e7083 == 1u) {
                                                local_192 = 0.85f;
                                            } else {
                                                let _e7087 = submat;
                                                let _e7090 = submat;
                                                if ((_e7087 == 2u) || (_e7090 == 14u)) {
                                                    local_191 = 0f;
                                                } else {
                                                    local_191 = 0.45f;
                                                }
                                                let _e7097 = local_191;
                                                local_192 = _e7097;
                                            }
                                            let _e7099 = local_192;
                                            out_a = _e7099;
                                        }
                                    } else {
                                        {
                                            out_a = 0f;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            let _e7101 = colour_2;
            let _e7102 = out_rgb(_e7101);
            encoded_rgb = _e7102;
            let _e7104 = post_premul;
            if _e7104 {
                let _e7105 = encoded_rgb;
                let _e7106 = out_a;
                encoded_rgb = (_e7105 * _e7106);
            }
            let _e7108 = encoded_rgb;
            let _e7109 = out_a;
            out_color = vec4<f32>(_e7108.x, _e7108.y, _e7108.z, _e7109);
            return;
        }
    }
}

@fragment 
fn main(@location(0) v_position: vec3<f32>, @location(1) v_normal: vec3<f32>, @location(2) v_uv0_: vec2<f32>, @location(3) v_uv1_: vec2<f32>, @location(4) v_occlusion: f32, @location(5) @interpolate(flat) v_instance: u32, @location(6) v_tangent: vec3<f32>, @location(7) v_bitangent: vec3<f32>, @location(8) v_local_pos: vec3<f32>, @location(9) v_hub_radial: vec3<f32>, @builtin(position) gl_FragCoord: vec4<f32>) -> FragmentOutput {
    v_position_1 = v_position;
    v_normal_1 = v_normal;
    v_uv0_1 = v_uv0_;
    v_uv1_1 = v_uv1_;
    v_occlusion_1 = v_occlusion;
    v_instance_1 = v_instance;
    v_tangent_1 = v_tangent;
    v_bitangent_1 = v_bitangent;
    v_local_pos_1 = v_local_pos;
    v_hub_radial_1 = v_hub_radial;
    gl_FragCoord_1 = gl_FragCoord;
    main_1();
    let _e318 = out_color;
    return FragmentOutput(_e318);
}
