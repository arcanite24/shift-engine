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
    var local_80: vec3<f32>;
    var lamp_emissive: bool;
    var local_81: f32;
    var local_82: f32;
    var local_83: f32;
    var lamp_alive: f32 = 1f;
    var is_front: bool;
    var is_left: bool;
    var local_84: f32;
    var local_85: f32;
    var local_86: f32;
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
    var local_87: f32;
    var local_88: vec3<f32>;
    var head_amt: f32;
    var gauge_scale: f32;
    var gauge_night_atten: f32;
    var local_89: f32;
    var needle_emit: f32;
    var local_90: f32;
    var local_91: vec2<f32>;
    var muv_2: vec2<f32>;
    var mfd_lit: vec3<f32>;
    var local_92: f32;
    var mfd_gain: f32;
    var local_93: vec3<f32>;
    var dial_bg: vec3<f32>;
    var local_94: vec3<f32>;
    var mark: vec3<f32>;
    var local_95: f32;
    var dial_emit: f32;
    var local_96: f32;
    var local_97: vec3<f32>;
    var fallback_col: vec3<f32>;
    var surround_a: f32;
    var mint_excess: f32;
    var keep_dial: f32;
    var local_98: vec3<f32>;
    var tyre_dirt_amt: f32 = 0f;
    var td_bits: u32;
    var local_99: f32;
    var mud_n: f32;
    var mud: f32;
    var local_100: vec3<f32>;
    var local_101: vec3<f32>;
    var local_102: vec3<f32>;
    var local_103: vec3<f32>;
    var local_104: vec3<f32>;
    var rim_default: vec3<f32>;
    var local_105: vec3<f32>;
    var rim_xml_tint: vec3<f32>;
    var is_brake_or_hub: bool;
    var is_rim_painted: bool;
    var local_106: vec3<f32>;
    var rim_paint: vec3<f32>;
    var wblur: f32;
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
    var local_107: f32;
    var wblur_1: f32;
    var duv_2: vec2<f32>;
    var acc_1: vec3<f32>;
    var span_1: f32;
    var k_2: i32 = -3i;
    var a_4: f32;
    var ca_1: f32;
    var sa_1: f32;
    var ruv_1: vec2<f32>;
    var local_108: vec3<f32>;
    var local_109: f32;
    var cf_weave: f32;
    var local_110: f32;
    var local_111: f32;
    var local_112: f32;
    var local_113: vec3<f32>;
    var local_114: vec3<f32>;
    var local_115: vec3<f32>;
    var ao_r: vec3<f32>;
    var local_116: vec3<f32>;
    var ao: vec3<f32>;
    var local_117: vec3<f32>;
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
    var local_118: f32;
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
    var local_119: f32;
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
    var local_120: vec3<f32>;
    var local_121: vec3<f32>;
    var local_122: vec3<f32>;
    var sun_col_1: vec3<f32>;
    var local_123: vec3<f32>;
    var sky_col: vec3<f32>;
    var local_124: vec3<f32>;
    var gnd_col_1: vec3<f32>;
    var local_125: vec3<f32>;
    var world_gnd_bounce: vec3<f32>;
    var local_126: f32;
    var shadow_scale: f32;
    var fast_car_sh: bool;
    var local_127: f32;
    var raw_lit: f32;
    var term_w: f32;
    var sh_t: f32;
    var sh_amb_tint: vec3<f32>;
    var local_128: f32;
    var car_ibl_amb: f32;
    var skip_inst_glass_lights: bool;
    var local_129: i32;
    var local_130: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_131: f32;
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
    var local_132: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var std_pow: f32;
    var local_133: f32;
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
    var local_134: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var spec_s: f32;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var local_135: f32;
    var damp: f32;
    var fill: vec3<f32>;
    var colour_2: vec3<f32>;
    var u_lo: f32 = 0.338f;
    var u_hi: f32 = 0.662f;
    var mir_mode: u32;
    var u_loc: f32 = 0.5f;
    var v_loc: f32 = 0.5f;
    var muv_3: vec2<f32>;
    var local_136: vec3<f32>;
    var n_coat: vec3<f32>;
    var peel_fade: f32;
    var an_p: vec3<f32>;
    var local_137: vec2<f32>;
    var local_138: vec2<f32>;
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
    var local_139: f32;
    var f0_ratio: f32;
    var local_140: f32;
    var F0_coat: f32;
    var omv_c: f32;
    var omv_c2_: f32;
    var oml_c: f32;
    var oml_c2_: f32;
    var local_141: f32;
    var coat_fres_v: f32;
    var F_coat_v: f32;
    var F_coat_l: f32;
    var up_coat: f32;
    var local_142: f32;
    var local_143: f32;
    var coat_env_scale: f32;
    var local_144: f32;
    var local_145: f32;
    var coat_env_lod: f32;
    var coat_refl: vec3<f32>;
    var local_146: f32;
    var local_147: f32;
    var coat_rough: f32;
    var coat_spec_scale: f32;
    var coat_ggx: f32;
    var local_148: f32;
    var xml_spec1_: f32;
    var coat_spec: vec3<f32>;
    var base_atten_direct: f32;
    var base_atten_ibl: f32;
    var paint_drive_atten: f32 = 1f;
    var lower_ao: f32;
    var sun_face: f32;
    var basecoat: vec3<f32>;
    var local_149: vec3<f32>;
    var met_cube: vec3<f32>;
    var local_150: vec4<f32>;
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
    var local_151: vec3<f32>;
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
    var local_152: f32;
    var rotor_r: f32;
    var pad_ring: f32;
    var is_rear_rotor: bool;
    var front_h: f32;
    var local_153: f32;
    var rear_h: f32;
    var local_154: f32;
    var reflection: vec3<f32>;
    var omv_std: f32;
    var omv_std2_: f32;
    var fresnel: f32;
    var specular_colour: vec3<f32>;
    var env_gain: f32;
    var local_155: f32;
    var local_156: f32;
    var local_157: f32;
    var local_158: vec3<f32>;
    var reflection_1: vec3<f32>;
    var spec_exp: f32;
    var spec_gain: f32;
    var spec_pow_v: f32;
    var local_159: f32;
    var local_160: vec3<f32>;
    var highlight: vec3<f32>;
    var nh2_: f32;
    var rubber_spec: f32;
    var rubber_rim: f32;
    var local_161: vec3<f32>;
    var tyre_env: vec3<f32>;
    var out_a: f32;
    var post_premul: bool = false;
    var local_162: f32;
    var local_163: f32;
    var local_164: f32;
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
                    let _e783 = t1_;
                    base = _e783.xyz;
                }
            }
            let _e785 = kAllowOpaqueMats;
            let _e786 = klass;
            if (_e785 && (_e786 == kPaint)) {
                {
                    let _e789 = draw_tint;
                    paint_col = _e789.xyz;
                    let _e792 = kIsInstPass;
                    let _e793 = flags;
                    is_inst_paint = (_e792 || ((_e793 & kFlagInstanced) != 0u));
                    let _e799 = is_inst_paint;
                    let _e801 = v_instance_1;
                    let _e805 = global.car_instances[_e801].lamp_rgb[0];
                    if (_e799 && (_e805.w > 0.5f)) {
                        {
                            let _e811 = v_instance_1;
                            let _e815 = global.car_instances[_e811].lamp_rgb[0];
                            paint_col = _e815.xyz;
                        }
                    }
                    let _e817 = is_inst_paint;
                    if _e817 {
                        let _e818 = v_instance_1;
                        let _e820 = global.car_instances[_e818];
                        local_59 = _e820.stripe.w;
                    } else {
                        local_59 = 0f;
                    }
                    let _e825 = local_59;
                    inst_fin_enc = _e825;
                    let _e827 = kIsInstPass;
                    let _e829 = flags;
                    let _e834 = frame;
                    let _e842 = submat;
                    let _e846 = submat;
                    let _e850 = submat;
                    let _e855 = frame.region_finish[(_e850 - 1u)];
                    use_reg = ((((!(_e827) && (((_e829 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e834.drive.w < 0.5f)))) && (_e842 >= 1u)) && (_e846 <= 3u)) && (_e855.w > 0.5f));
                    let _e861 = use_reg;
                    if _e861 {
                        let _e862 = submat;
                        let _e867 = frame.region_finish[(_e862 - 1u)];
                        local_60 = _e867;
                    } else {
                        let _e868 = frame;
                        local_60 = _e868.paint_finish;
                    }
                    let _e871 = local_60;
                    reg_fin = _e871;
                    let _e873 = use_reg;
                    if _e873 {
                        let _e874 = submat;
                        let _e879 = frame.region_two_tone[(_e874 - 1u)];
                        local_61 = _e879;
                    } else {
                        let _e880 = frame;
                        local_61 = _e880.paint_two_tone;
                    }
                    let _e883 = local_61;
                    reg_tt = _e883;
                    let _e885 = kIsInstPass;
                    if _e885 {
                        let _e886 = inst_fin_enc;
                        if (_e886 > 0.5f) {
                            let _e889 = inst_fin_enc;
                            local_64 = (i32((_e889 + 0.5f)) - 1i);
                        } else {
                            let _e895 = draw;
                            if (_e895.params.w > 0.5f) {
                                let _e900 = draw;
                                local_63 = (i32((_e900.params.w + 0.5f)) - 1i);
                            } else {
                                let _e908 = flags;
                                if ((_e908 & kFlagMetallic) != 0u) {
                                    local_62 = 1i;
                                } else {
                                    local_62 = 0i;
                                }
                                let _e915 = local_62;
                                local_63 = _e915;
                            }
                            let _e917 = local_63;
                            local_64 = _e917;
                        }
                        let _e919 = local_64;
                        local_70 = _e919;
                    } else {
                        let _e920 = use_reg;
                        if _e920 {
                            let _e921 = reg_fin;
                            local_69 = i32((_e921.x + 0.5f));
                        } else {
                            let _e926 = draw;
                            if (_e926.params.w > 0.5f) {
                                let _e931 = draw;
                                local_68 = (i32((_e931.params.w + 0.5f)) - 1i);
                            } else {
                                let _e939 = flags;
                                let _e944 = frame;
                                if (((_e939 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e944.drive.w < 0.5f))) {
                                    let _e951 = frame;
                                    local_67 = i32((_e951.paint_finish.x + 0.5f));
                                } else {
                                    let _e957 = inst_fin_enc;
                                    if (_e957 > 0.5f) {
                                        let _e960 = inst_fin_enc;
                                        local_66 = (i32((_e960 + 0.5f)) - 1i);
                                    } else {
                                        let _e966 = flags;
                                        if ((_e966 & kFlagMetallic) != 0u) {
                                            local_65 = 1i;
                                        } else {
                                            local_65 = 0i;
                                        }
                                        let _e973 = local_65;
                                        local_66 = _e973;
                                    }
                                    let _e975 = local_66;
                                    local_67 = _e975;
                                }
                                let _e977 = local_67;
                                local_68 = _e977;
                            }
                            let _e979 = local_68;
                            local_69 = _e979;
                        }
                        let _e981 = local_69;
                        local_70 = _e981;
                    }
                    let _e983 = local_70;
                    finish = _e983;
                    let _e985 = draw_tint;
                    xml_paint_scale = clamp(_e985.w, 0.15f, 1.85f);
                    let _e991 = finish;
                    if (_e991 == 1i) {
                        {
                            flake_boost = 1f;
                            is_clearcoat = true;
                            paint_metallic = 1f;
                            paint_scale = 0.5f;
                            gloss = 0.94f;
                            reflectivity = 0.0465f;
                        }
                    } else {
                        let _e1000 = finish;
                        if (_e1000 == 2i) {
                            {
                                is_matte_paint = true;
                                let _e1004 = is_inst_paint;
                                let _e1006 = use_reg;
                                use_matte_ubo = (!(_e1004) && !(_e1006));
                                let _e1010 = use_matte_ubo;
                                if _e1010 {
                                    let _e1011 = frame;
                                    local_71 = clamp(_e1011.paint_shader_a.x, 1.05f, 2.6f);
                                } else {
                                    local_71 = 1.32f;
                                }
                                let _e1019 = local_71;
                                m_fidx = _e1019;
                                let _e1021 = use_matte_ubo;
                                if _e1021 {
                                    let _e1022 = frame;
                                    local_72 = clamp(_e1022.paint_shader_a.y, 0f, 1.2f);
                                } else {
                                    local_72 = 0.3f;
                                }
                                let _e1030 = local_72;
                                m_fscl = _e1030;
                                let _e1032 = use_matte_ubo;
                                if _e1032 {
                                    let _e1033 = frame;
                                    local_73 = clamp(_e1033.paint_shader_a.z, 0.05f, 1.2f);
                                } else {
                                    local_73 = 0.25f;
                                }
                                let _e1041 = local_73;
                                m_cube = _e1041;
                                let _e1043 = m_fidx;
                                let _e1046 = m_fidx;
                                m_f0_ = ((_e1043 - 1f) / (_e1046 + 1f));
                                let _e1051 = use_matte_ubo;
                                if _e1051 {
                                    let _e1052 = frame;
                                    local_74 = clamp(_e1052.paint_shader_b.y, 2f, 64f);
                                } else {
                                    local_74 = 12f;
                                }
                                let _e1060 = local_74;
                                m_p2_ = _e1060;
                                metal = 0.04f;
                                let _e1064 = m_p2_;
                                gloss = clamp((0.14f + (sqrt(_e1064) * 0.032f)), 0.14f, 0.42f);
                                let _e1072 = m_f0_;
                                let _e1073 = m_f0_;
                                let _e1075 = m_fscl;
                                let _e1079 = m_cube;
                                reflectivity = clamp(((((_e1072 * _e1073) * max(_e1075, 0.18f)) * max(_e1079, 0.2f)) * 1.4f), 0.012f, 0.065f);
                            }
                        } else {
                            let _e1088 = kIsInstPass;
                            let _e1090 = finish;
                            if (!(_e1088) && (_e1090 == 3i)) {
                                {
                                    let _e1095 = nv;
                                    let _e1096 = nv;
                                    sin2_t = (max((1f - (_e1095 * _e1096)), 0f) / 2.4025f);
                                    let _e1107 = sin2_t;
                                    cos_t = sqrt(max((1f - _e1107), 0f));
                                    let _e1113 = reg_fin;
                                    tt_scale = max(_e1113.y, 0.15f);
                                    let _e1118 = reg_fin;
                                    tt_bias = _e1118.z;
                                    let _e1121 = reg_tt;
                                    tt_pow = max(_e1121.w, 1f);
                                    let _e1127 = cos_t;
                                    let _e1129 = tt_pow;
                                    let _e1137 = tt_scale;
                                    let _e1142 = tt_bias;
                                    fres = clamp(((pow((1f - _e1127), clamp((_e1129 * 0.25f), 0.8f, 5f)) * (1.35f + (_e1137 * 2.2f))) + _e1142), 0f, 1f);
                                    let _e1148 = paint_col;
                                    let _e1149 = reg_tt;
                                    let _e1151 = fres;
                                    paint_col = mix(_e1148, _e1149.xyz, vec3(_e1151));
                                    flake_boost = 1.15f;
                                    is_clearcoat = true;
                                    paint_metallic = 1f;
                                    paint_scale = 0.5f;
                                    gloss = 0.95f;
                                    reflectivity = 0.0465f;
                                }
                            } else {
                                let _e1160 = finish;
                                if (_e1160 == 4i) {
                                    {
                                        metal = 0.94f;
                                        gloss = 0.97f;
                                        reflectivity = 0.72f;
                                    }
                                } else {
                                    let _e1166 = kIsInstPass;
                                    let _e1168 = finish;
                                    if (!(_e1166) && (_e1168 == 5i)) {
                                        {
                                            let _e1172 = n_6;
                                            an_c = abs(_e1172);
                                            let _e1175 = an_c;
                                            let _e1177 = an_c;
                                            let _e1180 = an_c;
                                            let _e1182 = an_c;
                                            if ((_e1175.y >= _e1177.x) && (_e1180.y >= _e1182.z)) {
                                                let _e1186 = v_local_pos_1;
                                                local_76 = _e1186.xz;
                                            } else {
                                                let _e1188 = an_c;
                                                let _e1190 = an_c;
                                                if (_e1188.x >= _e1190.z) {
                                                    let _e1193 = v_local_pos_1;
                                                    local_75 = _e1193.zy;
                                                } else {
                                                    let _e1195 = v_local_pos_1;
                                                    local_75 = _e1195.xy;
                                                }
                                                let _e1198 = local_75;
                                                local_76 = _e1198;
                                            }
                                            let _e1200 = local_76;
                                            cuv = _e1200;
                                            let _e1202 = flags;
                                            if ((_e1202 & kFlagCarbonTex) != 0u) {
                                                {
                                                    let _e1206 = cuv;
                                                    cf_uv = (_e1206 * 12f);
                                                    let _e1210 = cf_uv;
                                                    let _e1211 = textureSample(slot1_tex, slot1_smp, _e1210);
                                                    cf_tex = _e1211;
                                                    let _e1213 = cf_uv;
                                                    let _e1214 = textureSample(normal_map_tex, normal_map_smp, _e1213);
                                                    cf_nm = (((_e1214.xy * 2f) - vec2(1f)) * 0.85f);
                                                    let _e1225 = cf_nm;
                                                    let _e1226 = cf_nm;
                                                    cf_nz = sqrt(max((1f - dot(_e1225, _e1226)), 0.04f));
                                                    let _e1233 = T_frame;
                                                    let _e1234 = cf_nm;
                                                    let _e1237 = B_frame;
                                                    let _e1238 = cf_nm;
                                                    let _e1242 = n_6;
                                                    let _e1243 = cf_nz;
                                                    n_6 = normalize((((_e1233 * _e1234.x) + (_e1237 * _e1238.y)) + (_e1242 * _e1243)));
                                                    let _e1247 = view;
                                                    let _e1249 = n_6;
                                                    r = reflect(-(_e1247), _e1249);
                                                    let _e1251 = n_6;
                                                    let _e1252 = view;
                                                    nv = clamp(dot(_e1251, _e1252), 0f, 1f);
                                                    let _e1257 = paint_col;
                                                    let _e1260 = paint_col;
                                                    let _e1263 = cf_tex;
                                                    paint_col = mix((_e1257 * 0.22f), (_e1260 * 0.62f), vec3(_e1263.w));
                                                }
                                            } else {
                                                {
                                                    let _e1267 = v_local_pos_1;
                                                    let _e1271 = v_local_pos_1;
                                                    wuv = ((_e1267.xz * 55f) + (_e1271.yy * 55f));
                                                    let _e1277 = wuv;
                                                    let _e1280 = wuv;
                                                    weave = (sin(_e1277.x) * cos(_e1280.y));
                                                    let _e1285 = paint_col;
                                                    let _e1288 = paint_col;
                                                    let _e1293 = weave;
                                                    paint_col = mix((_e1285 * 0.22f), (_e1288 * 0.52f), vec3((0.5f + (0.5f * _e1293))));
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
                                        let _e1304 = kAllowFullSpecial;
                                        let _e1305 = finish;
                                        if (_e1304 && (_e1305 == 6i)) {
                                            {
                                                let _e1309 = v_local_pos_1;
                                                let _e1313 = v_local_pos_1;
                                                let _e1317 = fbm((_e1313.xz * 6f));
                                                ring = sin((((_e1309.z * 16f) + (_e1317 * 4f)) * 3.14159f));
                                                let _e1325 = paint_col;
                                                let _e1328 = paint_col;
                                                let _e1333 = ring;
                                                paint_col = mix((_e1325 * 0.45f), (_e1328 * 1.05f), vec3((0.5f + (0.5f * _e1333))));
                                                is_clearcoat = true;
                                                paint_metallic = 0f;
                                                paint_scale = 1f;
                                                gloss = 0.78f;
                                                reflectivity = 0.047f;
                                            }
                                        } else {
                                            let _e1343 = kAllowFullSpecial;
                                            let _e1344 = finish;
                                            if (_e1343 && (_e1344 == 7i)) {
                                                {
                                                    let _e1348 = v_local_pos_1;
                                                    let _e1352 = v_local_pos_1;
                                                    let _e1358 = fbm(((_e1348.xz * 3.2f) + vec2((_e1352.y * 2.4f))));
                                                    c1_ = _e1358;
                                                    let _e1360 = v_local_pos_1;
                                                    let _e1364 = v_local_pos_1;
                                                    let _e1373 = fbm((((_e1360.xz * 5.8f) - vec2((_e1364.y * 3.1f))) + vec2(7.3f)));
                                                    c2_ = _e1373;
                                                    let _e1375 = paint_col;
                                                    dark_c = (_e1375 * 0.3f);
                                                    let _e1379 = paint_col;
                                                    let _e1380 = reg_tt;
                                                    mid_c = mix(_e1379, _e1380.xyz, vec3(0.6f));
                                                    let _e1386 = c1_;
                                                    if (_e1386 < 0.42f) {
                                                        let _e1389 = dark_c;
                                                        local_78 = _e1389;
                                                    } else {
                                                        let _e1390 = c2_;
                                                        if (_e1390 > 0.56f) {
                                                            let _e1393 = mid_c;
                                                            local_77 = _e1393;
                                                        } else {
                                                            let _e1394 = paint_col;
                                                            local_77 = _e1394;
                                                        }
                                                        let _e1396 = local_77;
                                                        local_78 = _e1396;
                                                    }
                                                    let _e1398 = local_78;
                                                    paint_col = _e1398;
                                                    metal = 0f;
                                                    gloss = 0.18f;
                                                    reflectivity = 0.02f;
                                                }
                                            } else {
                                                {
                                                    is_clearcoat = true;
                                                    reflectivity = 0.047f;
                                                    gloss = 0.95f;
                                                    let _e1405 = flags;
                                                    if ((_e1405 & kFlagMetallic) != 0u) {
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
                    let _e1412 = use_reg;
                    let _e1414 = finish;
                    let _e1417 = finish;
                    let _e1421 = finish;
                    if (!(_e1412) && (((_e1414 == 0i) || (_e1417 == 1i)) || (_e1421 == 2i))) {
                        {
                            let _e1426 = kIsInstPass;
                            let _e1428 = flags;
                            if (!(_e1426) && ((_e1428 & kFlagInstanced) == 0u)) {
                                {
                                    let _e1433 = frame;
                                    m_scale = _e1433.paint_shader_d.y;
                                    let _e1437 = m_scale;
                                    if (_e1437 > 0.001f) {
                                        {
                                            let _e1440 = frame;
                                            m_pow = clamp(_e1440.paint_shader_c.w, 0.25f, 16f);
                                            let _e1447 = frame;
                                            m_bias = _e1447.paint_shader_d.x;
                                            let _e1452 = nv;
                                            let _e1454 = m_pow;
                                            let _e1456 = m_scale;
                                            let _e1458 = m_bias;
                                            m_t = clamp(((pow((1f - _e1452), _e1454) * _e1456) + _e1458), 0f, 1f);
                                            let _e1464 = paint_col;
                                            let _e1465 = frame;
                                            let _e1468 = m_t;
                                            let _e1470 = t0_;
                                            paint_col = mix(_e1464, _e1465.paint_shader_c.xyz, vec3((_e1468 * (1f - _e1470.w))));
                                        }
                                    }
                                }
                            } else {
                                let _e1476 = finish;
                                if (_e1476 == 1i) {
                                    {
                                        let _e1479 = paint_col;
                                        inst_flop = (_e1479 * vec3<f32>(0.58f, 0.6f, 0.68f));
                                        let _e1487 = nv;
                                        m_t_1 = clamp((pow((1f - _e1487), 3.2f) * 0.28f), 0f, 0.45f);
                                        let _e1497 = paint_col;
                                        let _e1498 = inst_flop;
                                        let _e1499 = m_t_1;
                                        let _e1501 = t0_;
                                        paint_col = mix(_e1497, _e1498, vec3((_e1499 * (1f - _e1501.w))));
                                    }
                                }
                            }
                        }
                    }
                    let _e1507 = flags;
                    if ((_e1507 & kFlagStripe) != 0u) {
                        let _e1511 = t0_;
                        let _e1513 = stripe_rgb;
                        local_79 = (_e1511.xyz * _e1513);
                    } else {
                        let _e1515 = t0_;
                        local_79 = _e1515.xyz;
                    }
                    let _e1518 = local_79;
                    texel = _e1518;
                    let _e1520 = paint_col;
                    let _e1521 = texel;
                    let _e1522 = t0_;
                    base = mix(_e1520, _e1521, vec3(_e1522.w));
                    let _e1526 = use_reg;
                    let _e1528 = draw;
                    let _e1534 = finish;
                    let _e1537 = finish;
                    let _e1541 = finish;
                    let _e1546 = xml_paint_scale;
                    if (((!(_e1526) && (_e1528.params.w <= 0.5f)) && (((_e1534 == 0i) || (_e1537 == 1i)) || (_e1541 == 2i))) && (abs((_e1546 - 1f)) > 0.01f)) {
                        {
                            let _e1553 = xml_paint_scale;
                            paint_scale = _e1553;
                        }
                    }
                    let _e1554 = paint_metallic;
                    let _e1556 = t0_;
                    paint_metallic = (_e1554 * (1f - _e1556.w));
                    let _e1560 = paint_scale;
                    let _e1562 = t0_;
                    paint_scale = mix(_e1560, 1f, _e1562.w);
                    let _e1565 = flags;
                    if ((_e1565 & kFlagRaceLivery) != 0u) {
                        {
                            let _e1569 = t0_;
                            base = _e1569.xyz;
                            paint_metallic = 0f;
                            paint_scale = 1f;
                        }
                    }
                    let _e1573 = kIsInstPass;
                    if !(_e1573) {
                        {
                            let _e1575 = flags;
                            let _e1579 = frame;
                            if (((_e1575 & kFlagLivery) != 0u) && (_e1579.options.z > 1.5f)) {
                                {
                                    let _e1585 = v_uv0_1;
                                    let _e1586 = textureSample(livery_tex, livery_smp, _e1585);
                                    liv = _e1586;
                                    let _e1588 = liv;
                                    let _e1591 = t0_;
                                    mask_a = (_e1588.w * (1f - _e1591.w));
                                    let _e1596 = base;
                                    let _e1597 = liv;
                                    let _e1599 = mask_a;
                                    base = mix(_e1596, _e1597.xyz, vec3(_e1599));
                                    let _e1602 = paint_metallic;
                                    let _e1604 = mask_a;
                                    paint_metallic = (_e1602 * (1f - (_e1604 * 0.85f)));
                                    let _e1609 = paint_scale;
                                    let _e1611 = mask_a;
                                    paint_scale = mix(_e1609, 1f, _e1611);
                                    let _e1613 = metal;
                                    let _e1615 = mask_a;
                                    metal = mix(_e1613, 0.04f, (_e1615 * 0.85f));
                                    let _e1619 = gloss;
                                    let _e1621 = mask_a;
                                    gloss = mix(_e1619, 0.9f, (_e1621 * 0.75f));
                                }
                            } else {
                                let _e1625 = flags;
                                let _e1629 = frame;
                                if (((_e1625 & kFlagLivery) != 0u) && (_e1629.options.z > 0.5f)) {
                                    {
                                        let _e1635 = base;
                                        let _e1641 = v_uv0_1;
                                        let _e1642 = textureSample(livery_tex, livery_smp, _e1641);
                                        let _e1646 = t0_;
                                        base = mix(_e1635, vec3<f32>(1f, 0f, 1f), vec3(((0.5f * _e1642.x) * (1f - _e1646.w))));
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                let _e1652 = kAllowOpaqueMats;
                let _e1653 = klass;
                if (_e1652 && (_e1653 == kCaliper)) {
                    {
                        let _e1656 = draw_tint;
                        let _e1658 = t0_;
                        let _e1660 = t0_;
                        base = mix(_e1656.xyz, _e1658.xyz, vec3(_e1660.w));
                        gloss = 0.65f;
                    }
                } else {
                    let _e1665 = kAllowOpaqueMats;
                    let _e1666 = klass;
                    if (_e1665 && (_e1666 == kLamp)) {
                        {
                            let _e1669 = flags;
                            if ((_e1669 & kFlagSlot1_) != 0u) {
                                let _e1673 = t1_;
                                local_80 = _e1673.xyz;
                            } else {
                                let _e1675 = t0_;
                                local_80 = _e1675.xyz;
                            }
                            let _e1678 = local_80;
                            base = _e1678;
                            let _e1679 = flags;
                            lamp_emissive = ((_e1679 & kFlagLampEmissive) != 0u);
                            let _e1684 = lamp_emissive;
                            if _e1684 {
                                local_81 = 0.3f;
                            } else {
                                local_81 = 0.14f;
                            }
                            let _e1688 = local_81;
                            reflectivity = _e1688;
                            let _e1689 = lamp_emissive;
                            if _e1689 {
                                local_82 = 0.85f;
                            } else {
                                local_82 = 0.62f;
                            }
                            let _e1693 = local_82;
                            gloss = _e1693;
                            let _e1694 = lamp_emissive;
                            if _e1694 {
                                local_83 = 0.5f;
                            } else {
                                local_83 = 0.35f;
                            }
                            let _e1698 = local_83;
                            metal = _e1698;
                            let _e1699 = lamp_emissive;
                            if !(_e1699) {
                                {
                                    let _e1701 = base;
                                    base = (_e1701 * 0.28f);
                                }
                            }
                            let _e1706 = kIsInstPass;
                            let _e1708 = flags;
                            if (!(_e1706) && ((_e1708 & kFlagInstanced) == 0u)) {
                                {
                                    let _e1713 = v_local_pos_1;
                                    is_front = (_e1713.z < 0f);
                                    let _e1718 = v_local_pos_1;
                                    is_left = (_e1718.x < 0f);
                                    let _e1723 = is_front;
                                    if _e1723 {
                                        let _e1724 = is_left;
                                        if _e1724 {
                                            let _e1725 = frame;
                                            local_84 = _e1725.damage_corners.x;
                                        } else {
                                            let _e1728 = frame;
                                            local_84 = _e1728.damage_corners.y;
                                        }
                                        let _e1732 = local_84;
                                        local_86 = _e1732;
                                    } else {
                                        let _e1733 = is_left;
                                        if _e1733 {
                                            let _e1734 = frame;
                                            local_85 = _e1734.damage_corners.z;
                                        } else {
                                            let _e1737 = frame;
                                            local_85 = _e1737.damage_corners.w;
                                        }
                                        let _e1741 = local_85;
                                        local_86 = _e1741;
                                    }
                                    let _e1743 = local_86;
                                    corner_dmg = _e1743;
                                    let _e1745 = corner_dmg;
                                    let _e1748 = frame;
                                    if ((_e1745 <= 0.001f) && (_e1748.damage_dirt.w > 0.01f)) {
                                        {
                                            let _e1756 = v_local_pos_1;
                                            let _e1760 = frame;
                                            lf = (smoothstep(0.55f, 1.75f, -(_e1756.z)) * _e1760.damage_zones.x);
                                            let _e1767 = v_local_pos_1;
                                            let _e1770 = frame;
                                            lr = (smoothstep(0.55f, 1.75f, _e1767.z) * _e1770.damage_zones.y);
                                            let _e1777 = v_local_pos_1;
                                            let _e1781 = frame;
                                            ll = (smoothstep(0.35f, 0.88f, -(_e1777.x)) * _e1781.damage_zones.z);
                                            let _e1788 = v_local_pos_1;
                                            let _e1791 = frame;
                                            lri = (smoothstep(0.35f, 0.88f, _e1788.x) * _e1791.damage_zones.w);
                                            let _e1796 = lf;
                                            let _e1797 = lr;
                                            let _e1801 = ll;
                                            let _e1802 = lri;
                                            let _e1810 = frame;
                                            corner_dmg = (clamp(((max(_e1796, _e1797) * 0.72f) + (max(_e1801, _e1802) * 0.35f)), 0f, 1f) * _e1810.damage_dirt.w);
                                        }
                                    }
                                    let _e1814 = corner_dmg;
                                    if (_e1814 >= 0.45f) {
                                        {
                                            let _e1819 = corner_dmg;
                                            shatter = smoothstep(0.45f, 0.78f, _e1819);
                                            lamp_alive = 0f;
                                            let _e1823 = base;
                                            let _e1826 = shatter;
                                            base = (_e1823 * mix(0.55f, 0.25f, _e1826));
                                            let _e1829 = gloss;
                                            let _e1832 = shatter;
                                            gloss = (_e1829 * mix(0.45f, 0.18f, _e1832));
                                        }
                                    } else {
                                        let _e1835 = corner_dmg;
                                        if (_e1835 > 0.22f) {
                                            {
                                                let _e1842 = corner_dmg;
                                                lamp_alive = mix(1f, 0.65f, smoothstep(0.22f, 0.45f, _e1842));
                                            }
                                        }
                                    }
                                }
                            }
                            let _e1845 = flags;
                            if ((_e1845 & kFlagLampEmissive) != 0u) {
                                {
                                    let _e1849 = base;
                                    let _e1851 = base;
                                    let _e1853 = base;
                                    peak = max(_e1849.x, max(_e1851.y, _e1853.z));
                                    let _e1862 = peak;
                                    lens_detail = mix(0.65f, 1.3f, smoothstep(0.02f, 0.6f, _e1862));
                                    let _e1868 = nv;
                                    ang = (0.65f + (0.35f * pow(_e1868, 0.85f)));
                                    let _e1876 = frame;
                                    lamp_hdr_gain = mix(1.85f, 3.15f, clamp(_e1876.sky_color.w, 0f, 1f));
                                    let _e1884 = draw_tint;
                                    let _e1886 = lens_detail;
                                    let _e1888 = ang;
                                    if kLinearOut {
                                        let _e1890 = lamp_hdr_gain;
                                        local_87 = _e1890;
                                    } else {
                                        local_87 = 0.95f;
                                    }
                                    let _e1893 = local_87;
                                    let _e1895 = lamp_alive;
                                    emissive = ((((_e1884.xyz * _e1886) * _e1888) * _e1893) * _e1895);
                                }
                            }
                        }
                    } else {
                        let _e1897 = kAllowOpaqueMats;
                        let _e1898 = klass;
                        let _e1900 = kAllowFullSpecial;
                        let _e1901 = klass;
                        if (_e1897 && ((_e1898 == kInterior) || (_e1900 && (_e1901 == kGauge)))) {
                            {
                                let _e1906 = flags;
                                if ((_e1906 & kFlagSlot1_) != 0u) {
                                    let _e1910 = t1_;
                                    local_88 = _e1910.xyz;
                                } else {
                                    let _e1912 = t0_;
                                    local_88 = _e1912.xyz;
                                }
                                let _e1915 = local_88;
                                base = _e1915;
                                let _e1916 = frame;
                                head_amt = clamp(_e1916.cockpit_mfd_ext.w, 0f, 1f);
                                let _e1923 = frame;
                                gauge_scale = clamp((_e1923.paint_shader_d.w / 3f), 0f, 3f);
                                let _e1934 = frame;
                                let _e1937 = frame;
                                gauge_night_atten = mix(1f, 0.12f, clamp(max(_e1934.sky_color.w, _e1937.ground_color.w), 0f, 1f));
                                let _e1946 = kAllowFullSpecial;
                                let _e1947 = submat;
                                if (_e1946 && (_e1947 == 15u)) {
                                    {
                                        let _e1955 = base;
                                        base = mix(vec3<f32>(0.78f, 0.12f, 0.025f), _e1955, vec3(0.25f));
                                        let _e1959 = flags;
                                        if ((_e1959 & kFlagLampEmissive) != 0u) {
                                            let _e1963 = draw_tint;
                                            let _e1965 = draw_tint;
                                            let _e1967 = draw_tint;
                                            local_89 = (max(_e1963.x, max(_e1965.y, _e1967.z)) * 0.35f);
                                        } else {
                                            let _e1973 = head_amt;
                                            let _e1974 = gauge_scale;
                                            local_89 = (_e1973 * _e1974);
                                        }
                                        let _e1977 = local_89;
                                        needle_emit = _e1977;
                                        let _e1983 = needle_emit;
                                        if kLinearOut {
                                            local_90 = 0.85f;
                                        } else {
                                            local_90 = 0.65f;
                                        }
                                        let _e1988 = local_90;
                                        let _e1990 = gauge_night_atten;
                                        emissive = (((vec3<f32>(0.95f, 0.18f, 0.04f) * _e1983) * _e1988) * _e1990);
                                        gloss = 0.35f;
                                    }
                                } else {
                                    let _e1993 = kAllowFullSpecial;
                                    let _e1994 = submat;
                                    if (_e1993 && (_e1994 == 16u)) {
                                        {
                                            let _e1998 = draw;
                                            let _e2003 = draw;
                                            if ((_e1998.uv1_.y > 0.01f) && (_e2003.uv1_.w > 0.01f)) {
                                                let _e2009 = v_local_pos_1;
                                                let _e2011 = draw;
                                                let _e2015 = draw;
                                                local_91 = clamp(((_e2009.xy - _e2011.uv1_.xz) * _e2015.uv1_.yw), vec2(0f), vec2(1f));
                                            } else {
                                                let _e2024 = v_uv0_1;
                                                local_91 = clamp(_e2024, vec2(0f), vec2(1f));
                                            }
                                            let _e2031 = local_91;
                                            muv_2 = _e2031;
                                            let _e2033 = muv_2;
                                            let _e2034 = eval_cockpit_mfd(_e2033);
                                            mfd_lit = _e2034;
                                            let _e2040 = mfd_lit;
                                            base = (vec3<f32>(0.015f, 0.022f, 0.032f) + (_e2040 * 0.15f));
                                            if kLinearOut {
                                                local_92 = 0.72f;
                                            } else {
                                                local_92 = 0.65f;
                                            }
                                            let _e2047 = local_92;
                                            let _e2048 = gauge_night_atten;
                                            mfd_gain = (_e2047 * _e2048);
                                            let _e2051 = mfd_lit;
                                            let _e2052 = mfd_gain;
                                            emissive = (_e2051 * _e2052);
                                            gloss = 0.88f;
                                            reflectivity = 0.06f;
                                        }
                                    } else {
                                        let _e2056 = kAllowFullSpecial;
                                        let _e2057 = submat;
                                        if (_e2056 && (_e2057 == 17u)) {
                                            {
                                                let _e2061 = flags;
                                                if ((_e2061 & kFlagNoSlot0_) == 0u) {
                                                    let _e2065 = t0_;
                                                    local_93 = (_e2065.xyz * 0.35f);
                                                } else {
                                                    local_93 = vec3<f32>(0.015f, 0.016f, 0.018f);
                                                }
                                                let _e2074 = local_93;
                                                dial_bg = _e2074;
                                                let _e2076 = flags;
                                                if ((_e2076 & kFlagSlot1_) != 0u) {
                                                    let _e2080 = t1_;
                                                    local_94 = _e2080.xyz;
                                                } else {
                                                    local_94 = vec3(0f);
                                                }
                                                let _e2085 = local_94;
                                                mark = _e2085;
                                                let _e2087 = dial_bg;
                                                let _e2088 = mark;
                                                base = max(_e2087, (_e2088 * 0.58f));
                                                let _e2092 = flags;
                                                if ((_e2092 & kFlagLampEmissive) != 0u) {
                                                    let _e2096 = draw_tint;
                                                    let _e2098 = draw_tint;
                                                    let _e2100 = draw_tint;
                                                    local_95 = (max(_e2096.x, max(_e2098.y, _e2100.z)) * 0.38f);
                                                } else {
                                                    let _e2106 = head_amt;
                                                    let _e2107 = gauge_scale;
                                                    local_95 = (_e2106 * _e2107);
                                                }
                                                let _e2110 = local_95;
                                                dial_emit = _e2110;
                                                let _e2112 = mark;
                                                let _e2113 = dial_emit;
                                                if kLinearOut {
                                                    local_96 = 1.15f;
                                                } else {
                                                    local_96 = 0.9f;
                                                }
                                                let _e2118 = local_96;
                                                let _e2120 = gauge_night_atten;
                                                emissive = (((_e2112 * _e2113) * _e2118) * _e2120);
                                                gloss = 0.32f;
                                            }
                                        } else {
                                            let _e2123 = kAllowFullSpecial;
                                            let _e2125 = klass;
                                            if (!(_e2123) || (_e2125 == kInterior)) {
                                                {
                                                    let _e2128 = flags;
                                                    if ((_e2128 & kFlagSlot1_) != 0u) {
                                                        {
                                                            let _e2132 = t1_;
                                                            let _e2134 = draw_tint;
                                                            base = (_e2132.xyz * _e2134.xyz);
                                                        }
                                                    } else {
                                                        {
                                                            let _e2137 = submat;
                                                            if (_e2137 == 5u) {
                                                                local_97 = vec3<f32>(0.24f, 0.25f, 0.27f);
                                                            } else {
                                                                local_97 = vec3<f32>(0.045f, 0.048f, 0.052f);
                                                            }
                                                            let _e2149 = local_97;
                                                            fallback_col = _e2149;
                                                            let _e2151 = fallback_col;
                                                            let _e2152 = draw_tint;
                                                            base = (_e2151 * _e2152.xyz);
                                                        }
                                                    }
                                                    let _e2155 = submat;
                                                    if (_e2155 == 5u) {
                                                        {
                                                            metal = 0.35f;
                                                            gloss = 0.4f;
                                                            reflectivity = 0.08f;
                                                        }
                                                    } else {
                                                        let _e2161 = submat;
                                                        if (_e2161 == 19u) {
                                                            {
                                                                gloss = 0.62f;
                                                                reflectivity = 0.05f;
                                                            }
                                                        } else {
                                                            let _e2166 = submat;
                                                            if (_e2166 == 23u) {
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
                                                    let _e2173 = flags;
                                                    if ((_e2173 & kFlagSlot1_) != 0u) {
                                                        {
                                                            let _e2179 = t1_;
                                                            surround_a = smoothstep(0.15f, 0.55f, _e2179.w);
                                                            let _e2185 = t1_;
                                                            let _e2187 = t1_;
                                                            let _e2195 = t1_;
                                                            let _e2201 = t1_;
                                                            mint_excess = ((smoothstep(0.04f, 0.16f, (_e2185.y - (_e2187.x * 1.08f))) * smoothstep(0.12f, 0.26f, _e2195.y)) * smoothstep(0.08f, 0.22f, _e2201.z));
                                                            let _e2206 = surround_a;
                                                            let _e2208 = mint_excess;
                                                            keep_dial = (_e2206 * (1f - (_e2208 * 0.94f)));
                                                            let _e2218 = base;
                                                            let _e2219 = keep_dial;
                                                            base = mix(vec3<f32>(0.01f, 0.012f, 0.014f), _e2218, vec3(_e2219));
                                                            let _e2222 = flags;
                                                            if ((_e2222 & kFlagLampEmissive) != 0u) {
                                                                {
                                                                    let _e2226 = base;
                                                                    let _e2227 = draw_tint;
                                                                    let _e2230 = keep_dial;
                                                                    let _e2232 = gauge_night_atten;
                                                                    emissive = (((_e2226 * _e2227.xyz) * _e2230) * _e2232);
                                                                }
                                                            }
                                                        }
                                                    } else {
                                                        let _e2234 = flags;
                                                        if ((_e2234 & kFlagLampEmissive) != 0u) {
                                                            {
                                                                let _e2238 = base;
                                                                let _e2239 = draw_tint;
                                                                let _e2242 = gauge_night_atten;
                                                                emissive = ((_e2238 * _e2239.xyz) * _e2242);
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
                            let _e2245 = kAllowOpaqueMats;
                            let _e2246 = klass;
                            if (_e2245 && (_e2246 == kTyre)) {
                                {
                                    let _e2249 = flags;
                                    if ((_e2249 & kFlagSlot1_) != 0u) {
                                        let _e2253 = t1_;
                                        local_98 = _e2253.xyz;
                                    } else {
                                        local_98 = vec3(0.035f);
                                    }
                                    let _e2258 = local_98;
                                    base = _e2258;
                                    let _e2261 = kIsInstPass;
                                    let _e2263 = flags;
                                    if (!(_e2261) && ((_e2263 & kFlagInstanced) == 0u)) {
                                        {
                                            let _e2268 = frame;
                                            tyre_dirt_amt = _e2268.damage_dirt.y;
                                        }
                                    } else {
                                        let _e2271 = kIsInstPass;
                                        let _e2272 = flags;
                                        if (_e2271 || ((_e2272 & kFlagInstanced) != 0u)) {
                                            {
                                                let _e2277 = v_instance_1;
                                                let _e2279 = global.car_instances[_e2277];
                                                td_bits = u32(round(max(_e2279.pad.w, 0f)));
                                                let _e2287 = td_bits;
                                                tyre_dirt_amt = (f32(((_e2287 >> 8u) & 255u)) * 0.003921569f);
                                            }
                                        }
                                    }
                                    let _e2297 = tyre_dirt_amt;
                                    if (_e2297 > 0.01f) {
                                        {
                                            let _e2300 = kIsPlayerDrive;
                                            let _e2301 = kIsInstPass;
                                            if (_e2300 || _e2301) {
                                                let _e2305 = v_local_pos_1;
                                                let _e2309 = v_local_pos_1;
                                                let _e2316 = v_local_pos_1;
                                                local_99 = (0.5f + ((0.5f * sin(((_e2305.y * 34f) + (_e2309.z * 29f)))) * cos((_e2316.x * 23f))));
                                            } else {
                                                let _e2323 = v_local_pos_1;
                                                let _e2327 = v_local_pos_1;
                                                let _e2331 = v_local_pos_1;
                                                let _e2338 = fbm(((_e2323.yz * 18f) + vec2<f32>((_e2327.x * 14f), (-(_e2331.x) * 11f))));
                                                local_99 = _e2338;
                                            }
                                            let _e2340 = local_99;
                                            mud_n = _e2340;
                                            let _e2342 = tyre_dirt_amt;
                                            let _e2345 = mud_n;
                                            mud = clamp((_e2342 * (0.55f + (0.65f * _e2345))), 0f, 0.88f);
                                            let _e2353 = base;
                                            let _e2358 = mud;
                                            base = mix(_e2353, vec3<f32>(0.16f, 0.11f, 0.065f), vec3(_e2358));
                                        }
                                    }
                                    reflectivity = 0.035f;
                                    gloss = 0.18f;
                                }
                            } else {
                                let _e2363 = kAllowOpaqueMats;
                                let _e2364 = kIsGlassBlend;
                                let _e2366 = klass;
                                if ((_e2363 || _e2364) && (_e2366 == kRim)) {
                                    {
                                        let _e2369 = submat;
                                        if (_e2369 == 1u) {
                                            local_104 = vec3<f32>(0.76f, 0.78f, 0.82f);
                                        } else {
                                            let _e2376 = submat;
                                            if (_e2376 == 2u) {
                                                local_103 = vec3<f32>(0.055f, 0.06f, 0.065f);
                                            } else {
                                                let _e2383 = submat;
                                                let _e2386 = submat;
                                                if ((_e2383 == 3u) || (_e2386 == 13u)) {
                                                    local_102 = vec3<f32>(0.36f, 0.37f, 0.39f);
                                                } else {
                                                    let _e2394 = submat;
                                                    if (_e2394 == 14u) {
                                                        local_101 = vec3<f32>(0.14f, 0.145f, 0.155f);
                                                    } else {
                                                        let _e2401 = submat;
                                                        if (_e2401 == 4u) {
                                                            local_100 = vec3<f32>(0.46f, 0.48f, 0.52f);
                                                        } else {
                                                            local_100 = vec3<f32>(0.56f, 0.58f, 0.62f);
                                                        }
                                                        let _e2413 = local_100;
                                                        local_101 = _e2413;
                                                    }
                                                    let _e2415 = local_101;
                                                    local_102 = _e2415;
                                                }
                                                let _e2417 = local_102;
                                                local_103 = _e2417;
                                            }
                                            let _e2419 = local_103;
                                            local_104 = _e2419;
                                        }
                                        let _e2421 = local_104;
                                        rim_default = _e2421;
                                        let _e2423 = kIsInstPass;
                                        let _e2425 = frame;
                                        let _e2431 = flags;
                                        if ((!(_e2423) && (_e2425.rim_shader.w > 0.5f)) && ((_e2431 & kFlagInstanced) == 0u)) {
                                            let _e2436 = frame;
                                            local_105 = _e2436.rim_tint_dirt.xyz;
                                        } else {
                                            local_105 = vec3(1f);
                                        }
                                        let _e2442 = local_105;
                                        rim_xml_tint = _e2442;
                                        let _e2444 = submat;
                                        let _e2447 = submat;
                                        let _e2451 = submat;
                                        let _e2455 = submat;
                                        is_brake_or_hub = ((((_e2444 == 3u) || (_e2447 == 4u)) || (_e2451 == 13u)) || (_e2455 == 14u));
                                        let _e2460 = is_brake_or_hub;
                                        let _e2462 = submat;
                                        let _e2466 = flags;
                                        is_rim_painted = ((!(_e2460) && (_e2462 != 2u)) && ((_e2466 & kFlagRimPaint) != 0u));
                                        let _e2472 = is_rim_painted;
                                        if _e2472 {
                                            let _e2473 = draw_tint;
                                            let _e2475 = rim_xml_tint;
                                            local_106 = (_e2473.xyz * _e2475);
                                        } else {
                                            let _e2477 = rim_default;
                                            local_106 = _e2477;
                                        }
                                        let _e2479 = local_106;
                                        rim_paint = _e2479;
                                        let _e2481 = draw;
                                        wblur = clamp(_e2481.params.w, 0f, 1f);
                                        let _e2488 = kAllowOpaqueMats;
                                        let _e2489 = kIsGlassBlend;
                                        if (_e2488 || _e2489) {
                                            {
                                                let _e2491 = flags;
                                                if ((_e2491 & kFlagNoSlot0_) == 0u) {
                                                    {
                                                        let _e2495 = is_brake_or_hub;
                                                        if _e2495 {
                                                            {
                                                                let _e2496 = rim_default;
                                                                let _e2497 = t0_;
                                                                let _e2499 = t0_;
                                                                base = mix(_e2496, _e2497.xyz, vec3(_e2499.w));
                                                            }
                                                        } else {
                                                            let _e2503 = is_rim_painted;
                                                            if _e2503 {
                                                                {
                                                                    let _e2504 = t0_;
                                                                    luma_ao = clamp(((dot(_e2504.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                    let _e2519 = rim_paint;
                                                                    let _e2520 = luma_ao;
                                                                    let _e2522 = t0_;
                                                                    let _e2524 = t0_;
                                                                    base = mix((_e2519 * _e2520), _e2522.xyz, vec3(_e2524.w));
                                                                }
                                                            } else {
                                                                {
                                                                    let _e2528 = t0_;
                                                                    let _e2530 = rim_xml_tint;
                                                                    base = (_e2528.xyz * _e2530);
                                                                }
                                                            }
                                                        }
                                                    }
                                                } else {
                                                    {
                                                        let _e2532 = rim_paint;
                                                        base = _e2532;
                                                    }
                                                }
                                                let _e2533 = kIsGlassBlend;
                                                let _e2534 = flags;
                                                let _e2539 = wblur;
                                                if ((_e2533 && ((_e2534 & kFlagHasBlurMesh) != 0u)) && (_e2539 > 0.35f)) {
                                                    {
                                                        let _e2546 = wblur;
                                                        alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e2546)), 0f, 1f);
                                                        is_fading_spoke = true;
                                                    }
                                                }
                                                let _e2553 = kAllowOpaqueMats;
                                                let _e2556 = kIsInstPass;
                                                let _e2559 = flags;
                                                let _e2564 = wblur;
                                                let _e2568 = flags;
                                                if (((((_e2553 && !(kMobileFast)) && !(_e2556)) && ((_e2559 & kFlagHasBlurMesh) == 0u)) && (_e2564 > 0.01f)) && ((_e2568 & kFlagNoSlot0_) == 0u)) {
                                                    {
                                                        let _e2573 = v_uv0_1;
                                                        duv_1 = (_e2573 - vec2(0.5f));
                                                        let _e2578 = base;
                                                        acc = _e2578;
                                                        let _e2580 = wblur;
                                                        span = (_e2580 * 0.52f);
                                                        loop {
                                                            let _e2587 = k_1;
                                                            if !((_e2587 <= 3i)) {
                                                                break;
                                                            }
                                                            {
                                                                let _e2594 = k_1;
                                                                if (_e2594 == 0i) {
                                                                    continue;
                                                                }
                                                                let _e2597 = k_1;
                                                                let _e2599 = span;
                                                                a_3 = (f32(_e2597) * (_e2599 / 3f));
                                                                let _e2604 = a_3;
                                                                ca = cos(_e2604);
                                                                let _e2607 = a_3;
                                                                sa = sin(_e2607);
                                                                let _e2612 = ca;
                                                                let _e2613 = duv_1;
                                                                let _e2616 = sa;
                                                                let _e2617 = duv_1;
                                                                let _e2621 = sa;
                                                                let _e2622 = duv_1;
                                                                let _e2625 = ca;
                                                                let _e2626 = duv_1;
                                                                ruv = (vec2(0.5f) + vec2<f32>(((_e2612 * _e2613.x) - (_e2616 * _e2617.y)), ((_e2621 * _e2622.x) + (_e2625 * _e2626.y))));
                                                                let _e2633 = ruv;
                                                                let _e2634 = textureSample(slot0_tex, slot0_smp, _e2633);
                                                                s0_1 = _e2634;
                                                                let _e2636 = is_brake_or_hub;
                                                                if _e2636 {
                                                                    {
                                                                        let _e2637 = acc;
                                                                        let _e2638 = rim_default;
                                                                        let _e2639 = s0_1;
                                                                        let _e2641 = s0_1;
                                                                        acc = (_e2637 + mix(_e2638, _e2639.xyz, vec3(_e2641.w)));
                                                                    }
                                                                } else {
                                                                    let _e2646 = is_rim_painted;
                                                                    if _e2646 {
                                                                        {
                                                                            let _e2647 = s0_1;
                                                                            sluma = clamp(((dot(_e2647.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                            let _e2662 = acc;
                                                                            let _e2663 = rim_paint;
                                                                            let _e2664 = sluma;
                                                                            let _e2666 = s0_1;
                                                                            let _e2668 = s0_1;
                                                                            acc = (_e2662 + mix((_e2663 * _e2664), _e2666.xyz, vec3(_e2668.w)));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e2673 = acc;
                                                                            let _e2674 = s0_1;
                                                                            let _e2676 = rim_xml_tint;
                                                                            acc = (_e2673 + (_e2674.xyz * _e2676));
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                            continuing {
                                                                let _e2591 = k_1;
                                                                k_1 = (_e2591 + 1i);
                                                            }
                                                        }
                                                        let _e2679 = base;
                                                        let _e2680 = acc;
                                                        let _e2684 = wblur;
                                                        base = mix(_e2679, (_e2680 / vec3(7f)), vec3((_e2684 * 0.92f)));
                                                        let _e2689 = base;
                                                        let _e2690 = base;
                                                        let _e2699 = wblur;
                                                        base = mix(_e2689, (vec3(dot(_e2690, vec3<f32>(0.3f, 0.59f, 0.11f))) * 1.08f), vec3((_e2699 * 0.22f)));
                                                    }
                                                }
                                            }
                                        }
                                        let _e2704 = submat;
                                        if (_e2704 == 1u) {
                                            {
                                                metal = 0.94f;
                                                gloss = 0.96f;
                                                reflectivity = 0.72f;
                                            }
                                        } else {
                                            let _e2710 = submat;
                                            if (_e2710 == 2u) {
                                                {
                                                    metal = 0.2f;
                                                    gloss = 0.28f;
                                                    reflectivity = 0.04f;
                                                }
                                            } else {
                                                let _e2716 = submat;
                                                let _e2719 = submat;
                                                if ((_e2716 == 3u) || (_e2719 == 13u)) {
                                                    {
                                                        metal = 0.65f;
                                                        gloss = 0.52f;
                                                        reflectivity = 0.24f;
                                                    }
                                                } else {
                                                    let _e2726 = submat;
                                                    if (_e2726 == 14u) {
                                                        {
                                                            metal = 0.35f;
                                                            gloss = 0.24f;
                                                            reflectivity = 0.06f;
                                                        }
                                                    } else {
                                                        let _e2732 = submat;
                                                        if (_e2732 == 4u) {
                                                            {
                                                                metal = 0.72f;
                                                                gloss = 0.7f;
                                                                reflectivity = 0.35f;
                                                            }
                                                        } else {
                                                            {
                                                                let _e2740 = wblur;
                                                                gloss = mix(0.8f, 0.9f, _e2740);
                                                                metal = 0.66f;
                                                                let _e2743 = kIsInstPass;
                                                                let _e2745 = frame;
                                                                let _e2751 = flags;
                                                                if ((!(_e2743) && (_e2745.rim_shader.w > 0.5f)) && ((_e2751 & kFlagInstanced) == 0u)) {
                                                                    let _e2757 = frame;
                                                                    let _e2761 = frame;
                                                                    local_107 = clamp(((0.42f * _e2757.rim_shader.y) * _e2761.rim_shader.z), 0.08f, 0.9f);
                                                                } else {
                                                                    local_107 = 0.42f;
                                                                }
                                                                let _e2770 = local_107;
                                                                reflectivity = _e2770;
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                } else {
                                    let _e2771 = kAllowOpaqueMats;
                                    let _e2772 = kIsGlassBlend;
                                    let _e2774 = klass;
                                    if ((_e2771 || _e2772) && (_e2774 == kChrome)) {
                                        {
                                            let _e2777 = draw;
                                            wblur_1 = clamp(_e2777.params.w, 0f, 1f);
                                            let _e2784 = kAllowOpaqueMats;
                                            let _e2785 = kIsGlassBlend;
                                            if (_e2784 || _e2785) {
                                                {
                                                    let _e2787 = kIsGlassBlend;
                                                    let _e2788 = flags;
                                                    let _e2793 = wblur_1;
                                                    if ((_e2787 && ((_e2788 & kFlagHasBlurMesh) != 0u)) && (_e2793 > 0.35f)) {
                                                        {
                                                            let _e2800 = wblur_1;
                                                            alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e2800)), 0f, 1f);
                                                            is_fading_spoke = true;
                                                        }
                                                    }
                                                    let _e2807 = kAllowOpaqueMats;
                                                    let _e2810 = kIsInstPass;
                                                    let _e2813 = flags;
                                                    let _e2818 = wblur_1;
                                                    let _e2822 = flags;
                                                    if (((((_e2807 && !(kMobileFast)) && !(_e2810)) && ((_e2813 & kFlagHasBlurMesh) == 0u)) && (_e2818 > 0.01f)) && ((_e2822 & kFlagNoSlot0_) == 0u)) {
                                                        {
                                                            let _e2827 = v_uv0_1;
                                                            duv_2 = (_e2827 - vec2(0.5f));
                                                            let _e2832 = t0_;
                                                            acc_1 = _e2832.xyz;
                                                            let _e2835 = wblur_1;
                                                            span_1 = (_e2835 * 0.52f);
                                                            loop {
                                                                let _e2842 = k_2;
                                                                if !((_e2842 <= 3i)) {
                                                                    break;
                                                                }
                                                                {
                                                                    let _e2849 = k_2;
                                                                    if (_e2849 == 0i) {
                                                                        continue;
                                                                    }
                                                                    let _e2852 = k_2;
                                                                    let _e2854 = span_1;
                                                                    a_4 = (f32(_e2852) * (_e2854 / 3f));
                                                                    let _e2859 = a_4;
                                                                    ca_1 = cos(_e2859);
                                                                    let _e2862 = a_4;
                                                                    sa_1 = sin(_e2862);
                                                                    let _e2867 = ca_1;
                                                                    let _e2868 = duv_2;
                                                                    let _e2871 = sa_1;
                                                                    let _e2872 = duv_2;
                                                                    let _e2876 = sa_1;
                                                                    let _e2877 = duv_2;
                                                                    let _e2880 = ca_1;
                                                                    let _e2881 = duv_2;
                                                                    ruv_1 = (vec2(0.5f) + vec2<f32>(((_e2867 * _e2868.x) - (_e2871 * _e2872.y)), ((_e2876 * _e2877.x) + (_e2880 * _e2881.y))));
                                                                    let _e2888 = acc_1;
                                                                    let _e2889 = ruv_1;
                                                                    let _e2890 = textureSample(slot0_tex, slot0_smp, _e2889);
                                                                    acc_1 = (_e2888 + _e2890.xyz);
                                                                }
                                                                continuing {
                                                                    let _e2846 = k_2;
                                                                    k_2 = (_e2846 + 1i);
                                                                }
                                                            }
                                                            let _e2893 = base;
                                                            let _e2894 = acc_1;
                                                            let _e2898 = wblur_1;
                                                            base = mix(_e2893, (_e2894 / vec3(7f)), vec3((_e2898 * 0.88f)));
                                                        }
                                                    }
                                                }
                                            }
                                            let _e2903 = submat;
                                            if (_e2903 == 24u) {
                                                {
                                                    let _e2906 = flags;
                                                    if ((_e2906 & kFlagSlot1_) != 0u) {
                                                        let _e2910 = t1_;
                                                        local_108 = (_e2910.xyz * 0.55f);
                                                    } else {
                                                        local_108 = vec3<f32>(0.32f, 0.33f, 0.35f);
                                                    }
                                                    let _e2919 = local_108;
                                                    base = _e2919;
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
                                        let _e2926 = kAllowOpaqueMats;
                                        let _e2927 = klass;
                                        if (_e2926 && (_e2927 == kWorld)) {
                                            {
                                                let _e2930 = draw_tint;
                                                base = _e2930.xyz;
                                                reflectivity = 0.02f;
                                                gloss = 0.05f;
                                            }
                                        } else {
                                            let _e2934 = kAllowOpaqueMats;
                                            let _e2935 = klass;
                                            if (_e2934 && (_e2935 == kCarbon)) {
                                                {
                                                    let _e2938 = flags;
                                                    if ((_e2938 & kFlagSlot1_) != 0u) {
                                                        let _e2942 = t1_;
                                                        local_109 = _e2942.w;
                                                    } else {
                                                        local_109 = 0.5f;
                                                    }
                                                    let _e2946 = local_109;
                                                    cf_weave = _e2946;
                                                    let _e2952 = cf_weave;
                                                    base = mix(vec3(0.015f), vec3(0.055f), vec3(_e2952));
                                                    is_clearcoat = true;
                                                    coat_uses_smooth_normal = true;
                                                    let _e2957 = submat;
                                                    if (_e2957 == 25u) {
                                                        local_110 = 0.05f;
                                                    } else {
                                                        local_110 = 0.12f;
                                                    }
                                                    let _e2963 = local_110;
                                                    paint_metallic = _e2963;
                                                    paint_scale = 1f;
                                                    let _e2965 = submat;
                                                    if (_e2965 == 25u) {
                                                        local_111 = 0.03f;
                                                    } else {
                                                        local_111 = 0.06f;
                                                    }
                                                    let _e2971 = local_111;
                                                    reflectivity = _e2971;
                                                    let _e2972 = submat;
                                                    if (_e2972 == 25u) {
                                                        local_112 = 0.65f;
                                                    } else {
                                                        local_112 = 0.9f;
                                                    }
                                                    let _e2978 = local_112;
                                                    gloss = _e2978;
                                                }
                                            } else {
                                                let _e2979 = kAllowOpaqueMats;
                                                let _e2980 = klass;
                                                if (_e2979 && (_e2980 == kOpaque)) {
                                                    {
                                                        let _e2983 = flags;
                                                        if ((_e2983 & kFlagGrille) != 0u) {
                                                            {
                                                                gloss = 0.25f;
                                                                reflectivity = 0.04f;
                                                            }
                                                        } else {
                                                            let _e2989 = flags;
                                                            if ((_e2989 & kFlagFlat) != 0u) {
                                                                {
                                                                    gloss = 0.15f;
                                                                    reflectivity = 0.03f;
                                                                }
                                                            } else {
                                                                let _e2995 = submat;
                                                                if (_e2995 == 26u) {
                                                                    {
                                                                        let _e2998 = flags;
                                                                        if ((_e2998 & kFlagNoSlot0_) == 0u) {
                                                                            let _e3002 = t0_;
                                                                            local_113 = _e3002.xyz;
                                                                        } else {
                                                                            local_113 = vec3(0.75f);
                                                                        }
                                                                        let _e3007 = local_113;
                                                                        base = _e3007;
                                                                        metal = 0.82f;
                                                                        gloss = 0.9f;
                                                                        reflectivity = 0.65f;
                                                                        diffuse_scale = 0.3f;
                                                                    }
                                                                } else {
                                                                    let _e3012 = submat;
                                                                    if (_e3012 == 27u) {
                                                                        {
                                                                            let _e3015 = flags;
                                                                            if ((_e3015 & kFlagNoSlot0_) == 0u) {
                                                                                let _e3019 = t0_;
                                                                                local_114 = _e3019.xyz;
                                                                            } else {
                                                                                local_114 = vec3(0.4f);
                                                                            }
                                                                            let _e3024 = local_114;
                                                                            base = (_e3024 * 0.3f);
                                                                            metal = 0.45f;
                                                                            gloss = 0.5f;
                                                                            reflectivity = 0.12f;
                                                                        }
                                                                    } else {
                                                                        let _e3030 = submat;
                                                                        if (_e3030 == 28u) {
                                                                            {
                                                                                let _e3033 = flags;
                                                                                if ((_e3033 & kFlagNoSlot0_) != 0u) {
                                                                                    base = vec3<f32>(0.045f, 0.047f, 0.05f);
                                                                                } else {
                                                                                    let _e3043 = t0_;
                                                                                    let _e3045 = t0_;
                                                                                    let _e3049 = draw;
                                                                                    base = (mix(vec3(0f), _e3043.xyz, vec3(_e3045.w)) * _e3049.tint.xyz);
                                                                                }
                                                                                gloss = 0.18f;
                                                                                reflectivity = 0.03f;
                                                                            }
                                                                        } else {
                                                                            let _e3055 = submat;
                                                                            if (_e3055 == 29u) {
                                                                                {
                                                                                    let _e3058 = flags;
                                                                                    if ((_e3058 & kFlagNoSlot0_) == 0u) {
                                                                                        let _e3064 = t0_;
                                                                                        local_115 = mix(vec3(0.45f), clamp(_e3064.xyz, vec3(0f), vec3(1f)), vec3(0.55f));
                                                                                    } else {
                                                                                        local_115 = vec3(1f);
                                                                                    }
                                                                                    let _e3077 = local_115;
                                                                                    ao_r = _e3077;
                                                                                    let _e3083 = ao_r;
                                                                                    base = (vec3<f32>(0.55f, 0.02f, 0.02f) * _e3083);
                                                                                    gloss = 0.62f;
                                                                                    reflectivity = 0.045f;
                                                                                }
                                                                            } else {
                                                                                let _e3087 = submat;
                                                                                if (_e3087 == 18u) {
                                                                                    {
                                                                                        let _e3090 = flags;
                                                                                        if ((_e3090 & kFlagNoSlot0_) == 0u) {
                                                                                            let _e3096 = t0_;
                                                                                            local_116 = mix(vec3(0.35f), clamp(_e3096.xyz, vec3(0f), vec3(1f)), vec3(0.65f));
                                                                                        } else {
                                                                                            local_116 = vec3(1f);
                                                                                        }
                                                                                        let _e3109 = local_116;
                                                                                        ao = _e3109;
                                                                                        let _e3111 = flags;
                                                                                        if ((_e3111 & kFlagSlot1_) != 0u) {
                                                                                            let _e3119 = t1_;
                                                                                            local_117 = mix(vec3<f32>(0.028f, 0.03f, 0.033f), (_e3119.xyz * 0.35f), vec3(0.7f));
                                                                                        } else {
                                                                                            local_117 = vec3<f32>(0.028f, 0.03f, 0.033f);
                                                                                        }
                                                                                        let _e3131 = local_117;
                                                                                        uc = _e3131;
                                                                                        let _e3133 = uc;
                                                                                        let _e3134 = ao;
                                                                                        base = (_e3133 * _e3134);
                                                                                        gloss = 0.1f;
                                                                                        reflectivity = 0.02f;
                                                                                    }
                                                                                } else {
                                                                                    let _e3138 = flags;
                                                                                    if ((_e3138 & kFlagNoSlot0_) != 0u) {
                                                                                        {
                                                                                            base = vec3<f32>(0.04f, 0.042f, 0.046f);
                                                                                            gloss = 0.15f;
                                                                                            reflectivity = 0.025f;
                                                                                        }
                                                                                    } else {
                                                                                        let _e3148 = t0_;
                                                                                        let _e3152 = n_geom;
                                                                                        if ((_e3148.w < 0.1f) && (_e3152.y < -0.45f)) {
                                                                                            {
                                                                                                let _e3164 = t0_;
                                                                                                base = (vec3<f32>(0.03f, 0.032f, 0.035f) * mix(vec3(0.4f), clamp(_e3164.xyz, vec3(0f), vec3(1f)), vec3(0.6f)));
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
            let _e3177 = kAllowOpaqueMats;
            let _e3180 = kIsInstPass;
            let _e3184 = klass;
            let _e3186 = klass;
            let _e3189 = klass;
            let _e3192 = klass;
            let _e3195 = klass;
            let _e3197 = flags;
            if (((_e3177 && !(kCarClean)) && !((kMobileFast && _e3180))) && (((((_e3184 == kPaint) || (_e3186 == kOpaque)) || (_e3189 == kCarbon)) || (_e3192 == kRim)) || ((_e3195 == kLamp) && ((_e3197 & kFlagDamageMap) != 0u)))) {
                {
                    let _e3204 = kIsInstPass;
                    let _e3205 = flags;
                    inst_dd = (_e3204 || ((_e3205 & kFlagInstanced) != 0u));
                    let _e3211 = frame;
                    dmg_zones_v = _e3211.damage_zones;
                    let _e3214 = frame;
                    dmg_scratch_v = _e3214.damage_dirt.w;
                    let _e3218 = frame;
                    body_dirt_v = _e3218.damage_dirt.x;
                    let _e3222 = inst_dd;
                    if _e3222 {
                        {
                            let _e3223 = v_instance_1;
                            let _e3225 = global.car_instances[_e3223];
                            zbits = u32(round(max(_e3225.pad.y, 0f)));
                            let _e3233 = zbits;
                            let _e3237 = zbits;
                            let _e3243 = zbits;
                            let _e3249 = zbits;
                            dmg_zones_v = (vec4<f32>(f32((_e3233 & 63u)), f32(((_e3237 >> 6u) & 63u)), f32(((_e3243 >> 12u) & 63u)), f32(((_e3249 >> 18u) & 63u))) * 0.015873017f);
                            let _e3260 = v_instance_1;
                            let _e3262 = global.car_instances[_e3260];
                            dmg_scratch_v = clamp(_e3262.pad.z, 0f, 1f);
                            let _e3268 = v_instance_1;
                            let _e3270 = global.car_instances[_e3268];
                            dbits = u32(round(max(_e3270.pad.w, 0f)));
                            let _e3278 = dbits;
                            body_dirt_v = (f32((_e3278 & 255u)) * 0.003921569f);
                        }
                    }
                    let _e3288 = v_local_pos_1;
                    let _e3292 = dmg_zones_v;
                    z_front = (smoothstep(0.65f, 1.95f, -(_e3288.z)) * _e3292.x);
                    let _e3298 = v_local_pos_1;
                    let _e3301 = dmg_zones_v;
                    z_rear = (smoothstep(0.65f, 1.95f, _e3298.z) * _e3301.y);
                    let _e3307 = v_local_pos_1;
                    let _e3311 = dmg_zones_v;
                    x_left = (smoothstep(0.5f, 0.95f, -(_e3307.x)) * _e3311.z);
                    let _e3317 = v_local_pos_1;
                    let _e3320 = dmg_zones_v;
                    x_right = (smoothstep(0.5f, 0.95f, _e3317.x) * _e3320.w);
                    let _e3324 = z_front;
                    let _e3325 = z_rear;
                    let _e3327 = x_left;
                    let _e3328 = x_right;
                    local_dmg = clamp(max(max(_e3324, _e3325), max(_e3327, _e3328)), 0f, 1f);
                    let _e3335 = local_dmg;
                    let _e3338 = dmg_scratch_v;
                    if ((_e3335 > 0.02f) && (_e3338 > 0.01f)) {
                        {
                            let _e3342 = local_dmg;
                            let _e3343 = dmg_scratch_v;
                            dmg_amt = clamp((_e3342 * _e3343), 0f, 1f);
                            let _e3349 = kIsPlayerDrive;
                            let _e3351 = inst_dd;
                            if ((kMobileFast || _e3349) || _e3351) {
                                local_118 = 0.55f;
                            } else {
                                let _e3356 = v_local_pos_1;
                                let _e3360 = v_local_pos_1;
                                let _e3365 = v_local_pos_1;
                                let _e3370 = fbm(vec2<f32>(((_e3356.z * 7.5f) + (_e3360.x * 3f)), (_e3365.y * 22f)));
                                local_118 = smoothstep(0.48f, 0.84f, _e3370);
                            }
                            let _e3373 = local_118;
                            streak = _e3373;
                            let _e3382 = flags;
                            if ((_e3382 & kFlagDamageMap) != 0u) {
                                {
                                    let _e3386 = v_uv0_1;
                                    let _e3387 = textureSample(damage_map_tex, damage_map_smp, _e3386);
                                    dm = _e3387;
                                    let _e3389 = dm;
                                    let _e3391 = t0_;
                                    alpha_delta = clamp((_e3389.w - _e3391.w), 0f, 1f);
                                    let _e3400 = dm;
                                    let _e3402 = t0_;
                                    let _e3408 = t0_;
                                    let _e3410 = dm;
                                    opaque_delta = (smoothstep(0.08f, 0.35f, length((_e3400.xyz - _e3402.xyz))) * step(0.95f, min(_e3408.w, _e3410.w)));
                                    let _e3416 = alpha_delta;
                                    let _e3417 = opaque_delta;
                                    tex_dmg = max(_e3416, _e3417);
                                    let _e3420 = tex_dmg;
                                    let _e3423 = dmg_amt;
                                    let _e3428 = dmg_amt;
                                    scratch_mask = clamp(((_e3420 * smoothstep(0.02f, 0.55f, _e3423)) * (0.45f + (0.55f * _e3428))), 0f, 0.92f);
                                    let _e3435 = dm;
                                    dm_safe = min(_e3435.xyz, vec3(0.36f));
                                    let _e3451 = tex_dmg;
                                    bare_metal = mix(vec3<f32>(0.1f, 0.105f, 0.115f), vec3<f32>(0.28f, 0.3f, 0.33f), vec3(smoothstep(0.45f, 0.85f, _e3451)));
                                    let _e3456 = dm_safe;
                                    let _e3457 = bare_metal;
                                    let _e3460 = tex_dmg;
                                    dmg_col = mix(_e3456, _e3457, vec3((smoothstep(0.5f, 0.9f, _e3460) * 0.55f)));
                                }
                            } else {
                                {
                                    let _e3466 = v_uv0_1;
                                    let _e3469 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e3466 * 4f));
                                    dp_4 = _e3469.xyz;
                                    let _e3472 = streak;
                                    let _e3473 = dmg_amt;
                                    scratch_mask = clamp(((_e3472 * _e3473) * 0.65f), 0f, 0.65f);
                                    let _e3484 = dp_4;
                                    dmg_col = mix(vec3<f32>(0.12f, 0.125f, 0.135f), min(_e3484, vec3(0.28f)), vec3(0.35f));
                                }
                            }
                            let _e3491 = base;
                            let _e3492 = dmg_col;
                            let _e3493 = scratch_mask;
                            base = mix(_e3491, _e3492, vec3(_e3493));
                            let _e3496 = gloss;
                            let _e3498 = scratch_mask;
                            gloss = mix(_e3496, 0.14f, (_e3498 * 0.85f));
                            let _e3502 = metal;
                            let _e3506 = scratch_mask;
                            metal = mix(_e3502, 0.45f, smoothstep(0.5f, 0.88f, _e3506));
                            let _e3509 = coat_mask;
                            let _e3511 = scratch_mask;
                            coat_mask = (_e3509 * (1f - (_e3511 * 0.92f)));
                        }
                    }
                    let _e3516 = body_dirt_v;
                    if (_e3516 > 0.01f) {
                        {
                            let _e3522 = v_local_pos_1;
                            low_mask = (1f - smoothstep(0.02f, 0.76f, _e3522.y));
                            let _e3527 = v_local_pos_1;
                            let _e3531 = v_local_pos_1;
                            let _e3535 = v_local_pos_1;
                            dirt_uv = ((_e3527.xz * 0.75f) + vec2<f32>((_e3531.y * 0.9f), (_e3535.y * 0.6f)));
                            let _e3542 = dirt_uv;
                            let _e3545 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e3542 * 2.5f));
                            dpat = _e3545;
                            let _e3547 = inst_dd;
                            let _e3549 = frame;
                            has_car_dirt = (!(_e3547) && ((u32((max(_e3549.rim_tint_dirt.w, 0f) + 0.5f)) & 1u) != 0u));
                            let _e3567 = has_car_dirt;
                            let _e3568 = flags;
                            let _e3573 = klass;
                            let _e3576 = klass;
                            if (((_e3567 && ((_e3568 & kFlagNoSlot0_) == 0u)) && (_e3573 != kRim)) && (_e3576 != kCarbon)) {
                                {
                                    let _e3579 = v_uv0_1;
                                    let _e3580 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, _e3579);
                                    dmsk = _e3580;
                                    let _e3582 = dmsk;
                                    let _e3584 = dmsk;
                                    let _e3586 = dmsk;
                                    m_1 = clamp(max(_e3582.x, max(_e3584.y, _e3586.w)), 0.05f, 1f);
                                    let _e3593 = body_dirt_v;
                                    let _e3596 = low_mask;
                                    let _e3599 = m_1;
                                    dirt = clamp(((_e3593 * mix(0.45f, 1.05f, _e3596)) * _e3599), 0f, 0.9f);
                                }
                            } else {
                                {
                                    let _e3604 = dirt_uv;
                                    let _e3607 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, (_e3604 * 1.2f));
                                    dmsk_1 = _e3607;
                                    let _e3609 = dmsk_1;
                                    let _e3611 = dmsk_1;
                                    m_1 = clamp(max(_e3609.x, _e3611.w), 0.15f, 1f);
                                    let _e3617 = body_dirt_v;
                                    let _e3618 = low_mask;
                                    let _e3624 = m_1;
                                    dirt = clamp(((_e3617 * ((_e3618 * 0.85f) + 0.2f)) * _e3624), 0f, 0.88f);
                                }
                            }
                            let _e3633 = dpat;
                            mud_col = mix(vec3<f32>(0.18f, 0.12f, 0.075f), (_e3633.xyz * 0.45f), vec3(0.65f));
                            let _e3641 = base;
                            let _e3642 = mud_col;
                            let _e3643 = dirt;
                            base = mix(_e3641, _e3642, vec3(_e3643));
                            let _e3646 = gloss;
                            let _e3648 = dirt;
                            gloss = mix(_e3646, 0.08f, (_e3648 * 0.92f));
                            let _e3652 = metal;
                            let _e3654 = dirt;
                            metal = mix(_e3652, 0f, (_e3654 * 0.95f));
                            let _e3658 = coat_mask;
                            let _e3660 = dirt;
                            coat_mask = (_e3658 * (1f - (_e3660 * 0.95f)));
                        }
                    }
                }
            }
            let _e3667 = v_occlusion_1;
            occlusion = mix(0.35f, 1f, _e3667);
            let _e3670 = klass;
            let _e3672 = frame;
            ext_cabin = ((_e3670 == kInterior) && (_e3672.shadow_bias.y < 0.5f));
            let _e3679 = klass;
            let _e3681 = klass;
            let _e3684 = klass;
            let _e3686 = submat;
            if (((_e3679 == kInterior) || (_e3681 == kGauge)) || ((_e3684 == kChrome) && (_e3686 == 24u))) {
                {
                    let _e3691 = occlusion;
                    let _e3692 = ext_cabin;
                    if _e3692 {
                        local_119 = 0.44f;
                    } else {
                        local_119 = 0.72f;
                    }
                    let _e3696 = local_119;
                    occlusion = (_e3691 * _e3696);
                }
            }
            let _e3698 = frame;
            let _e3705 = safe_unit(_e3698.key_light.xyz, vec3<f32>(0f, 1f, 0f));
            key = _e3705;
            let _e3707 = view;
            let _e3708 = key;
            let _e3709 = safe_half_vec(_e3707, _e3708);
            h_6 = _e3709;
            let _e3711 = n_6;
            let _e3712 = h_6;
            nh_3 = clamp(dot(_e3711, _e3712), 0f, 1f);
            let _e3718 = n_6;
            let _e3719 = key;
            ndl = clamp(dot(_e3718, _e3719), 0f, 1f);
            let _e3725 = ext_cabin;
            if _e3725 {
                let _e3726 = ndl;
                ndl = (_e3726 * 0.16f);
            }
            let _e3745 = occlusion;
            occ_refl = _e3745;
            let _e3752 = frame;
            if (kDriveMode || (_e3752.drive.w > 0.5f)) {
                {
                    let _e3758 = frame;
                    let _e3761 = frame;
                    if (dot(_e3758.drive.xyz, _e3761.drive.xyz) > 0.000001f) {
                        let _e3767 = frame;
                        local_120 = normalize(_e3767.drive.xyz);
                    } else {
                        local_120 = vec3<f32>(0f, 1f, 0f);
                    }
                    let _e3776 = local_120;
                    up_3 = _e3776;
                    let _e3777 = frame;
                    if (_e3777.car_sun_color.w >= 0f) {
                        let _e3782 = frame;
                        local_122 = _e3782.car_sun_color.xyz;
                    } else {
                        let _e3785 = frame;
                        if (_e3785.sun_color.w >= 0f) {
                            let _e3790 = frame;
                            local_121 = (_e3790.sun_color.xyz * 0.48f);
                        } else {
                            local_121 = vec3<f32>(0.46536f, 0.401184f, 0.28032f);
                        }
                        let _e3806 = local_121;
                        local_122 = _e3806;
                    }
                    let _e3808 = local_122;
                    sun_col_1 = _e3808;
                    let _e3810 = frame;
                    if (_e3810.sun_color.w >= 0f) {
                        let _e3815 = frame;
                        local_123 = _e3815.car_light_top.xyz;
                    } else {
                        local_123 = kSkyColour;
                    }
                    let _e3819 = local_123;
                    sky_col = _e3819;
                    let _e3821 = frame;
                    if (_e3821.sun_color.w >= 0f) {
                        let _e3826 = frame;
                        local_124 = _e3826.car_light_bot.xyz;
                    } else {
                        local_124 = kGroundColour;
                    }
                    let _e3830 = local_124;
                    gnd_col_1 = _e3830;
                    let _e3832 = frame;
                    if (_e3832.ground_color.w >= -0.5f) {
                        let _e3838 = frame;
                        local_125 = (_e3838.ground_color.xyz * 0.16f);
                    } else {
                        local_125 = vec3(0f);
                    }
                    let _e3846 = local_125;
                    world_gnd_bounce = _e3846;
                    let _e3848 = gnd_col_1;
                    let _e3849 = world_gnd_bounce;
                    let _e3850 = sky_col;
                    gnd_col_1 = max(_e3848, max(_e3849, min((_e3850 * 0.08f), vec3(0.018f))));
                    let _e3858 = frame;
                    if (_e3858.sun_color.w >= 0f) {
                        let _e3863 = frame;
                        local_126 = clamp(_e3863.sun_color.w, 0f, 1f);
                    } else {
                        let _e3869 = frame;
                        local_126 = clamp(_e3869.shadow.z, 0f, 1f);
                    }
                    let _e3876 = local_126;
                    shadow_scale = _e3876;
                    let _e3878 = kIsInstPass;
                    let _e3879 = kIsGlassBlend;
                    let _e3881 = flags;
                    fast_car_sh = (_e3878 || ((kMobileFast && _e3879) && ((_e3881 & kFlagInstanced) != 0u)));
                    let _e3888 = shadow_scale;
                    let _e3891 = ndl;
                    if ((_e3888 > 0.001f) && (_e3891 > 0f)) {
                        let _e3895 = v_position_1;
                        let _e3896 = n_geom;
                        let _e3897 = fast_car_sh;
                        let _e3898 = drive_shadow(_e3895, _e3896, _e3897);
                        local_127 = _e3898;
                    } else {
                        local_127 = 1f;
                    }
                    let _e3901 = local_127;
                    raw_lit = _e3901;
                    let _e3905 = ndl;
                    term_w = smoothstep(0.01f, 0.1f, _e3905);
                    let _e3910 = raw_lit;
                    let _e3911 = term_w;
                    let _e3913 = shadow_scale;
                    lit_2 = mix(1f, mix(1f, _e3910, _e3911), _e3913);
                    let _e3921 = n_6;
                    let _e3922 = key;
                    let _e3926 = shadow_scale;
                    sun_hemi = mix(1f, mix(0.56f, 1f, smoothstep(-0.25f, 0.25f, dot(_e3921, _e3922))), _e3926);
                    let _e3930 = n_6;
                    let _e3931 = up_3;
                    sh_t = (pow(clamp((0.5f + (0.5f * dot(_e3930, _e3931))), 0f, 1f), 1.85f) * 0.56f);
                    let _e3944 = lit_2;
                    let _e3945 = sun_hemi;
                    let _e3948 = shadow_scale;
                    let _e3950 = shadow_ambient_tint(((1f - (_e3944 * _e3945)) * _e3948));
                    sh_amb_tint = _e3950;
                    let _e3952 = frame;
                    if (_e3952.sun_color.w >= 0f) {
                        let _e3957 = frame;
                        local_128 = clamp(_e3957.car_light_top.w, 0.55f, 1.45f);
                    } else {
                        local_128 = 1f;
                    }
                    let _e3965 = local_128;
                    car_ibl_amb = _e3965;
                    let _e3967 = sun_col_1;
                    let _e3968 = ndl;
                    let _e3970 = lit_2;
                    let _e3974 = occlusion;
                    let _e3977 = gnd_col_1;
                    let _e3978 = sky_col;
                    let _e3979 = sh_t;
                    let _e3982 = occlusion;
                    let _e3984 = sh_amb_tint;
                    let _e3986 = sun_hemi;
                    let _e3988 = car_ibl_amb;
                    diffuse_light = ((((_e3967 * _e3968) * _e3970) * mix(0.6f, 1f, _e3974)) + ((((mix(_e3977, _e3978, vec3(_e3979)) * _e3982) * _e3984) * _e3986) * _e3988));
                    let _e3991 = kIsGlassBlend;
                    let _e3993 = flags;
                    skip_inst_glass_lights = ((kMobileFast && _e3991) && ((_e3993 & kFlagInstanced) != 0u));
                    if kMobileFast {
                        let _e3999 = kIsInstPass;
                        if _e3999 {
                            local_129 = 2i;
                        } else {
                            local_129 = 4i;
                        }
                        let _e4003 = local_129;
                        local_130 = _e4003;
                    } else {
                        local_130 = 24i;
                    }
                    let _e4006 = local_130;
                    hl_cap = _e4006;
                    let _e4008 = headlights;
                    let _e4014 = hl_cap;
                    hl_count = min(i32((_e4008.count_night.x + 0.5f)), _e4014);
                    let _e4017 = headlights;
                    hl_night = _e4017.count_night.y;
                    let _e4022 = skip_inst_glass_lights;
                    let _e4025 = hl_count;
                    let _e4029 = hl_night;
                    if kMobileFast {
                        local_131 = 0.02f;
                    } else {
                        local_131 = 0.004f;
                    }
                    let _e4033 = local_131;
                    let _e4037 = kIsInstPass;
                    let _e4040 = eye_dist;
                    if ((((!(kCarDayOnly) && !(_e4022)) && (_e4025 > 0i)) && (_e4029 > _e4033)) && ((!(kMobileFast) || !(_e4037)) || (_e4040 < 36f))) {
                        {
                            loop {
                                let _e4050 = i_3;
                                let _e4051 = hl_count;
                                if !((_e4050 < _e4051)) {
                                    break;
                                }
                                {
                                    let _e4057 = i_3;
                                    let _e4060 = headlights.beams[_e4057];
                                    origin = _e4060.origin_range.xyz;
                                    let _e4064 = i_3;
                                    let _e4067 = headlights.beams[_e4064];
                                    range = _e4067.origin_range.w;
                                    let _e4071 = v_position_1;
                                    let _e4072 = origin;
                                    to_p = (_e4071 - _e4072);
                                    let _e4075 = to_p;
                                    let _e4076 = to_p;
                                    d2_1 = dot(_e4075, _e4076);
                                    let _e4079 = d2_1;
                                    let _e4080 = range;
                                    let _e4081 = range;
                                    let _e4084 = d2_1;
                                    if ((_e4079 >= (_e4080 * _e4081)) || (_e4084 < 1.2f)) {
                                        continue;
                                    }
                                    let _e4088 = i_3;
                                    let _e4091 = headlights.beams[_e4088];
                                    bdir = _e4091.dir_power.xyz;
                                    let _e4095 = to_p;
                                    let _e4096 = bdir;
                                    if (dot(_e4095, _e4096) <= 0.35f) {
                                        continue;
                                    }
                                    let _e4100 = i_3;
                                    let _e4103 = headlights.beams[_e4100];
                                    let _e4105 = v_position_1;
                                    c_10 = (_e4103.proj * vec4<f32>(_e4105.x, _e4105.y, _e4105.z, 1f));
                                    let _e4113 = c_10;
                                    if (_e4113.w <= 0.1f) {
                                        continue;
                                    }
                                    let _e4117 = c_10;
                                    let _e4119 = c_10;
                                    buv = (((_e4117.xy / vec2(_e4119.w)) * 0.5f) + vec2(0.5f));
                                    let _e4129 = buv;
                                    let _e4133 = buv;
                                    let _e4138 = buv;
                                    let _e4143 = buv;
                                    if ((((_e4129.x <= 0f) || (_e4133.x >= 1f)) || (_e4138.y <= 0f)) || (_e4143.y >= 1f)) {
                                        continue;
                                    }
                                    let _e4148 = buv;
                                    let _e4149 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e4148);
                                    ck = _e4149;
                                    let _e4151 = ck;
                                    let _e4153 = ck;
                                    let _e4156 = ck;
                                    let _e4159 = ck;
                                    pattern = (max(max(_e4151.x, _e4153.y), _e4156.z) * max(_e4159.w, 0.25f));
                                    let _e4165 = d2_1;
                                    dist = sqrt(_e4165);
                                    let _e4169 = dist;
                                    let _e4170 = range;
                                    att = pow(clamp(f32((1f - (_e4169 / _e4170))), 0f, 1f), 1.45f);
                                    let _e4182 = buv;
                                    let _e4189 = buv;
                                    let _e4197 = buv;
                                    let _e4205 = buv;
                                    edge_1 = (((smoothstep(0f, 0.08f, f32(_e4182.x)) * (1f - smoothstep(0.92f, 1f, f32(_e4189.x)))) * smoothstep(0f, 0.08f, f32(_e4197.y))) * (1f - smoothstep(0.92f, 1f, f32(_e4205.y))));
                                    let _e4212 = n_6;
                                    let _e4213 = to_p;
                                    let _e4215 = dist;
                                    facing = max(dot(_e4212, vec3<f32>((-(_e4213) / vec3(_e4215)))), 0f);
                                    let _e4223 = hl_sum;
                                    let _e4224 = i_3;
                                    let _e4227 = headlights.beams[_e4224];
                                    let _e4230 = pattern;
                                    let _e4232 = att;
                                    let _e4234 = edge_1;
                                    let _e4236 = facing;
                                    let _e4238 = i_3;
                                    let _e4241 = headlights.beams[_e4238];
                                    hl_sum = (_e4223 + (((((_e4227.color.xyz * _e4230) * _e4232) * _e4234) * _e4236) * _e4241.dir_power.w));
                                }
                                continuing {
                                    let _e4054 = i_3;
                                    i_3 = (_e4054 + 1i);
                                }
                            }
                            let _e4246 = diffuse_light;
                            let _e4247 = hl_sum;
                            let _e4248 = hl_night;
                            diffuse_light = (_e4246 + ((_e4247 * _e4248) * 0.85f));
                        }
                    }
                    if kMobileFast {
                        local_132 = 2i;
                    } else {
                        local_132 = 6i;
                    }
                    let _e4256 = local_132;
                    dyn_cap = _e4256;
                    let _e4258 = frame;
                    let _e4265 = dyn_cap;
                    dyn_count = clamp(i32((_e4258.dyn_light_meta.x + 0.5f)), 0i, _e4265);
                    let _e4269 = skip_inst_glass_lights;
                    let _e4272 = dyn_count;
                    if ((!(kCarDayOnly) && !(_e4269)) && (_e4272 > 0i)) {
                        {
                            let _e4281 = gloss;
                            std_pow = mix(12f, 220f, _e4281);
                            let _e4284 = frame;
                            if (_e4284.ground_color.w >= -0.5f) {
                                local_133 = 1f;
                            } else {
                                local_133 = 0f;
                            }
                            let _e4293 = local_133;
                            let _e4296 = up_3;
                            let _e4297 = key;
                            let _e4302 = frame;
                            day_sun_k = ((_e4293 * smoothstep(0.06f, 0.3f, dot(_e4296, _e4297))) * (1f - clamp(_e4302.sky_color.w, 0f, 1f)));
                            loop {
                                let _e4313 = i_4;
                                let _e4314 = dyn_count;
                                if !((_e4313 < _e4314)) {
                                    break;
                                }
                                {
                                    let _e4320 = i_4;
                                    let _e4323 = frame.dyn_light_pos[_e4320];
                                    lpos = _e4323.xyz;
                                    let _e4326 = i_4;
                                    let _e4329 = frame.dyn_light_pos[_e4326];
                                    radius_1 = max(_e4329.w, 0.5f);
                                    let _e4334 = lpos;
                                    let _e4335 = v_position_1;
                                    to_l = (_e4334 - _e4335);
                                    let _e4338 = to_l;
                                    let _e4339 = to_l;
                                    d2_2 = dot(_e4338, _e4339);
                                    let _e4342 = radius_1;
                                    let _e4343 = radius_1;
                                    r2_ = (_e4342 * _e4343);
                                    let _e4346 = d2_2;
                                    let _e4347 = r2_;
                                    let _e4349 = d2_2;
                                    if ((_e4346 >= _e4347) || (_e4349 < 0.0001f)) {
                                        continue;
                                    }
                                    let _e4353 = d2_2;
                                    dist_1 = sqrt(_e4353);
                                    let _e4356 = to_l;
                                    let _e4357 = dist_1;
                                    L = vec3<f32>((_e4356 / vec3(_e4357)));
                                    let _e4362 = n_6;
                                    let _e4363 = L;
                                    ndl_l = max(dot(_e4362, _e4363), 0f);
                                    let _e4368 = ndl_l;
                                    if (_e4368 <= 0.001f) {
                                        continue;
                                    }
                                    let _e4371 = d2_2;
                                    let _e4372 = r2_;
                                    ratio = f32((_e4371 / _e4372));
                                    let _e4377 = ratio;
                                    let _e4378 = ratio;
                                    win = clamp((1f - (_e4377 * _e4378)), 0f, 1f);
                                    let _e4385 = win;
                                    let _e4386 = win;
                                    let _e4390 = d2_2;
                                    att_1 = ((_e4385 * _e4386) / f32((1f + (0.28f * _e4390))));
                                    let _e4396 = i_4;
                                    let _e4399 = frame.dyn_light_col[_e4396];
                                    raw_lc = _e4399.xyz;
                                    let _e4402 = raw_lc;
                                    let _e4404 = raw_lc;
                                    let _e4409 = raw_lc;
                                    let _e4411 = raw_lc;
                                    is_red_brake = ((_e4402.x > (_e4404.y * 4.5f)) && (_e4409.x > (_e4411.z * 6f)));
                                    let _e4418 = is_red_brake;
                                    if _e4418 {
                                        let _e4421 = day_sun_k;
                                        local_134 = mix(1f, 0.05f, _e4421);
                                    } else {
                                        let _e4425 = day_sun_k;
                                        local_134 = mix(1f, 0.65f, _e4425);
                                    }
                                    let _e4428 = local_134;
                                    dyn_day_atten = _e4428;
                                    let _e4430 = raw_lc;
                                    let _e4431 = att_1;
                                    let _e4432 = dyn_day_atten;
                                    lcol = (_e4430 * (_e4431 * _e4432));
                                    let _e4436 = i_4;
                                    let _e4439 = frame.dyn_light_col[_e4436];
                                    spec_s = max(_e4439.w, 0f);
                                    let _e4444 = dyn_diff;
                                    let _e4445 = lcol;
                                    let _e4446 = ndl_l;
                                    dyn_diff = (_e4444 + (_e4445 * _e4446));
                                    if !(kMobileFast) {
                                        {
                                            let _e4450 = L;
                                            let _e4451 = view;
                                            let _e4452 = safe_half_vec(_e4450, _e4451);
                                            H_l = _e4452;
                                            let _e4454 = n_6;
                                            let _e4455 = H_l;
                                            nh_l = clamp(dot(_e4454, _e4455), 0f, 1f);
                                            let _e4461 = dyn_spec_coat;
                                            let _e4462 = lcol;
                                            let _e4463 = nh_l;
                                            let _e4465 = ggx_d(_e4463, 0.09f);
                                            let _e4469 = ndl_l;
                                            let _e4471 = spec_s;
                                            dyn_spec_coat = (_e4461 + (((_e4462 * (_e4465 * 0.045f)) * _e4469) * _e4471));
                                            let _e4474 = dyn_spec_std;
                                            let _e4475 = lcol;
                                            let _e4476 = nh_l;
                                            let _e4477 = std_pow;
                                            let _e4478 = safe_spec_pow(_e4476, _e4477);
                                            let _e4481 = std_pow;
                                            let _e4487 = ndl_l;
                                            let _e4489 = gloss;
                                            let _e4491 = spec_s;
                                            dyn_spec_std = (_e4474 + (((((_e4475 * f32(_e4478)) * ((_e4481 + 8f) * 0.035f)) * _e4487) * _e4489) * _e4491));
                                        }
                                    }
                                }
                                continuing {
                                    let _e4317 = i_4;
                                    i_4 = (_e4317 + 1i);
                                }
                            }
                            let _e4494 = diffuse_light;
                            let _e4495 = dyn_diff;
                            diffuse_light = (_e4494 + _e4495);
                        }
                    }
                    let _e4497 = sun_col_1;
                    direct_col = _e4497;
                    let _e4498 = klass;
                    let _e4500 = submat;
                    if ((_e4498 == kChrome) && (_e4500 != 24u)) {
                        local_135 = 0.5f;
                    } else {
                        local_135 = 0.3f;
                    }
                    let _e4507 = local_135;
                    damp = _e4507;
                    let _e4509 = occlusion;
                    let _e4510 = damp;
                    let _e4512 = lit_2;
                    let _e4513 = sun_hemi;
                    occ_refl = (_e4509 * mix(_e4510, 1f, (_e4512 * _e4513)));
                }
            } else {
                {
                    let _e4517 = frame;
                    fill = normalize(_e4517.fill_light.xyz);
                    let _e4522 = n_6;
                    let _e4524 = env(_e4522, 6f);
                    let _e4525 = frame;
                    let _e4529 = occlusion;
                    let _e4531 = frame;
                    let _e4534 = ndl;
                    let _e4538 = occlusion;
                    let _e4541 = frame;
                    let _e4544 = n_6;
                    let _e4545 = fill;
                    let _e4550 = occlusion;
                    let _e4553 = frame;
                    diffuse_light = (((_e4524 * _e4525.tint_light.xyz) * _e4529) + ((((_e4531.key_light.w * _e4534) * mix(0.5f, 1f, _e4538)) + ((_e4541.fill_light.w * max(dot(_e4544, _e4545), 0f)) * _e4550)) * _e4553.tint_light.xyz));
                    let _e4558 = frame;
                    let _e4561 = frame;
                    direct_col = (_e4558.key_light.w * _e4561.tint_light.xyz);
                }
            }
            let _e4568 = flags;
            if ((kCarPassMode == 0i) && ((_e4568 & kFlagMirror) != 0u)) {
                {
                    let _e4573 = frame;
                    let _e4578 = draw;
                    let _e4584 = draw;
                    if (((_e4573.shadow_far_bias.w > 0.5f) && (_e4578.uv1_.y > 0f)) && (_e4584.uv1_.w > 0f)) {
                        {
                            let _e4594 = submat;
                            if (_e4594 == 10u) {
                                {
                                    u_lo = 0.004f;
                                    u_hi = 0.329f;
                                }
                            } else {
                                let _e4599 = submat;
                                if (_e4599 == 12u) {
                                    {
                                        u_lo = 0.671f;
                                        u_hi = 0.996f;
                                    }
                                }
                            }
                            let _e4604 = draw;
                            mir_mode = u32((max(_e4604.params.w, 0f) + 0.5f));
                            let _e4617 = mir_mode;
                            if ((_e4617 & 1u) != 0u) {
                                {
                                    let _e4622 = v_uv0_1;
                                    let _e4624 = draw;
                                    let _e4628 = draw;
                                    u_loc = clamp(((_e4622.x - _e4624.uv1_.x) * _e4628.uv1_.y), 0f, 1f);
                                    let _e4635 = mir_mode;
                                    if ((_e4635 & 2u) != 0u) {
                                        let _e4641 = u_loc;
                                        u_loc = (1f - _e4641);
                                    }
                                    let _e4643 = v_uv0_1;
                                    let _e4645 = draw;
                                    let _e4649 = draw;
                                    v_loc = clamp(((_e4643.y - _e4645.uv1_.z) * _e4649.uv1_.w), 0f, 1f);
                                    let _e4656 = mir_mode;
                                    if ((_e4656 & 4u) != 0u) {
                                        let _e4662 = v_loc;
                                        v_loc = (1f - _e4662);
                                    }
                                }
                            } else {
                                {
                                    let _e4664 = v_position_1;
                                    let _e4666 = draw;
                                    let _e4670 = draw;
                                    u_loc = clamp(((_e4664.x - _e4666.uv1_.x) * _e4670.uv1_.y), 0f, 1f);
                                    let _e4678 = v_position_1;
                                    let _e4680 = draw;
                                    let _e4684 = draw;
                                    v_loc = clamp((1f - ((_e4678.y - _e4680.uv1_.z) * _e4684.uv1_.w)), 0f, 1f);
                                }
                            }
                            let _e4692 = u_lo;
                            let _e4693 = u_hi;
                            let _e4695 = u_loc;
                            let _e4698 = v_loc;
                            muv_3 = vec2<f32>(mix(_e4692, _e4693, (1f - _e4695)), clamp(_e4698, 0.01f, 0.99f));
                            let _e4704 = muv_3;
                            let _e4705 = textureSample(mirror_map_tex, mirror_map_smp, _e4704);
                            colour_2 = (_e4705.xyz * 0.92f);
                        }
                    } else {
                        {
                            let _e4709 = r;
                            let _e4711 = env(_e4709, 0.25f);
                            colour_2 = (_e4711 * 0.85f);
                        }
                    }
                    alpha_2 = 1f;
                }
            } else {
                let _e4715 = kAllowOpaqueMats;
                let _e4716 = is_clearcoat;
                if (_e4715 && _e4716) {
                    {
                        let _e4718 = coat_uses_smooth_normal;
                        if _e4718 {
                            let _e4719 = n_smooth;
                            local_136 = _e4719;
                        } else {
                            let _e4720 = n_6;
                            local_136 = _e4720;
                        }
                        let _e4722 = local_136;
                        n_coat = _e4722;
                        let _e4726 = kIsInstPass;
                        let _e4729 = coat_uses_smooth_normal;
                        let _e4732 = frame;
                        let _e4738 = eye_dist;
                        let _e4742 = coat_mask;
                        if ((((((kEnableCarDetail && !(kEnvProbe)) && !(_e4726)) && !(_e4729)) && (_e4732.phase_b_params.x > 0.5f)) && (_e4738 < 4f)) && (_e4742 > 0.05f)) {
                            {
                                let _e4749 = eye_dist;
                                let _e4752 = coat_mask;
                                peel_fade = ((1f - smoothstep(1.8f, 4f, _e4749)) * _e4752);
                                let _e4755 = n_6;
                                an_p = abs(_e4755);
                                let _e4758 = an_p;
                                let _e4760 = an_p;
                                let _e4763 = an_p;
                                let _e4765 = an_p;
                                if ((_e4758.y >= _e4760.x) && (_e4763.y >= _e4765.z)) {
                                    let _e4769 = v_local_pos_1;
                                    local_138 = _e4769.xz;
                                } else {
                                    let _e4771 = an_p;
                                    let _e4773 = an_p;
                                    if (_e4771.x >= _e4773.z) {
                                        let _e4776 = v_local_pos_1;
                                        local_137 = _e4776.zy;
                                    } else {
                                        let _e4778 = v_local_pos_1;
                                        local_137 = _e4778.xy;
                                    }
                                    let _e4781 = local_137;
                                    local_138 = _e4781;
                                }
                                let _e4783 = local_138;
                                puv = _e4783;
                                let _e4785 = puv;
                                gp_1 = (_e4785 * 115f);
                                let _e4789 = gp_1;
                                let _e4790 = vnoise(_e4789);
                                p0_ = _e4790;
                                let _e4792 = gp_1;
                                let _e4797 = vnoise((_e4792 + vec2<f32>(0.35f, 0f)));
                                let _e4798 = p0_;
                                let _e4800 = gp_1;
                                let _e4805 = vnoise((_e4800 + vec2<f32>(0f, 0.35f)));
                                let _e4806 = p0_;
                                g_peel = vec2<f32>((_e4797 - _e4798), (_e4805 - _e4806));
                                let _e4810 = n_6;
                                let _e4811 = T_frame;
                                let _e4812 = g_peel;
                                let _e4815 = B_frame;
                                let _e4816 = g_peel;
                                let _e4821 = peel_fade;
                                n_coat = normalize((_e4810 + (((_e4811 * _e4812.x) + (_e4815 * _e4816.y)) * (0.045f * _e4821))));
                            }
                        }
                        let _e4826 = view;
                        let _e4828 = n_coat;
                        r_coat = reflect(-(_e4826), _e4828);
                        let _e4831 = n_coat;
                        let _e4832 = view;
                        nv_c = clamp(dot(_e4831, _e4832), 0f, 1f);
                        let _e4838 = n_coat;
                        let _e4839 = key;
                        nl_c = clamp(dot(_e4838, _e4839), 0f, 1f);
                        let _e4845 = n_coat;
                        let _e4846 = h_6;
                        nh_c = clamp(dot(_e4845, _e4846), 0f, 1f);
                        let _e4852 = kIsInstPass;
                        let _e4853 = flags;
                        is_inst = (_e4852 || ((_e4853 & kFlagInstanced) != 0u));
                        let _e4865 = klass;
                        if (_e4865 == kCarbon) {
                            {
                                p_fidx = 1.95f;
                                let _e4868 = submat;
                                if (_e4868 == 25u) {
                                    local_139 = 0.25f;
                                } else {
                                    local_139 = 0.85f;
                                }
                                let _e4874 = local_139;
                                p_fscl = _e4874;
                                p_cube = 1f;
                            }
                        } else {
                            let _e4876 = is_inst;
                            if !(_e4876) {
                                {
                                    let _e4878 = frame;
                                    p_fidx = clamp(_e4878.paint_shader_a.x, 1f, 5f);
                                    let _e4884 = frame;
                                    p_fscl = clamp(_e4884.paint_shader_a.y, 0f, 1.5f);
                                    let _e4890 = frame;
                                    p_cube = clamp(_e4890.paint_shader_a.z, 0f, 2f);
                                }
                            }
                        }
                        let _e4896 = klass;
                        let _e4898 = p_fidx;
                        let _e4901 = p_fscl;
                        is_factory_matte = ((_e4896 != kCarbon) && ((_e4898 <= 1.25f) && (_e4901 <= 0.3f)));
                        let _e4906 = p_fidx;
                        let _e4909 = p_fidx;
                        f0_ratio = ((_e4906 - 1f) / (_e4909 + 1f));
                        let _e4914 = f0_ratio;
                        let _e4915 = f0_ratio;
                        let _e4917 = is_factory_matte;
                        if _e4917 {
                            local_140 = 0.004f;
                        } else {
                            local_140 = 0.038f;
                        }
                        let _e4921 = local_140;
                        F0_coat = clamp((_e4914 * _e4915), _e4921, 0.35f);
                        let _e4926 = nv_c;
                        omv_c = (1f - _e4926);
                        let _e4929 = omv_c;
                        let _e4930 = omv_c;
                        omv_c2_ = (_e4929 * _e4930);
                        let _e4934 = nl_c;
                        oml_c = (1f - _e4934);
                        let _e4937 = oml_c;
                        let _e4938 = oml_c;
                        oml_c2_ = (_e4937 * _e4938);
                        let _e4941 = is_factory_matte;
                        let _e4943 = frame;
                        if (!(_e4941) && (kDriveMode || (_e4943.drive.w > 0.5f))) {
                            let _e4950 = omv_c;
                            local_141 = pow(max(_e4950, 0f), 4.5f);
                        } else {
                            let _e4955 = omv_c2_;
                            let _e4956 = omv_c2_;
                            let _e4958 = omv_c;
                            local_141 = ((_e4955 * _e4956) * _e4958);
                        }
                        let _e4961 = local_141;
                        coat_fres_v = _e4961;
                        let _e4963 = F0_coat;
                        let _e4965 = F0_coat;
                        let _e4967 = p_fscl;
                        let _e4969 = coat_fres_v;
                        let _e4972 = F0_coat;
                        let _e4975 = coat_mask;
                        F_coat_v = (clamp((_e4963 + (((1f - _e4965) * _e4967) * _e4969)), _e4972, 0.9f) * _e4975);
                        let _e4978 = F0_coat;
                        let _e4980 = F0_coat;
                        let _e4982 = p_fscl;
                        let _e4984 = oml_c2_;
                        let _e4985 = oml_c2_;
                        let _e4987 = oml_c;
                        let _e4991 = F0_coat;
                        let _e4994 = coat_mask;
                        F_coat_l = (clamp((_e4978 + (((1f - _e4980) * _e4982) * ((_e4984 * _e4985) * _e4987))), _e4991, 0.9f) * _e4994);
                        let _e4999 = n_coat;
                        let _e5000 = up_3;
                        up_coat = smoothstep(0f, 0.6f, dot(_e4999, _e5000));
                        let _e5004 = frame;
                        if (kDriveMode || (_e5004.drive.w > 0.5f)) {
                            let _e5012 = up_coat;
                            local_142 = mix(0.38f, 1.32f, _e5012);
                        } else {
                            local_142 = 0.72f;
                        }
                        let _e5016 = local_142;
                        let _e5017 = is_factory_matte;
                        if _e5017 {
                            let _e5020 = p_fscl;
                            local_143 = mix(0.18f, 0.65f, clamp((_e5020 / 0.3f), 0f, 1f));
                        } else {
                            local_143 = 1f;
                        }
                        let _e5029 = local_143;
                        coat_env_scale = (_e5016 * _e5029);
                        let _e5032 = is_factory_matte;
                        if _e5032 {
                            local_145 = 3.8f;
                        } else {
                            let _e5034 = klass;
                            let _e5036 = submat;
                            if ((_e5034 == kCarbon) && (_e5036 == 25u)) {
                                local_144 = 2.2f;
                            } else {
                                local_144 = 0.2f;
                            }
                            let _e5043 = local_144;
                            local_145 = _e5043;
                        }
                        let _e5045 = local_145;
                        coat_env_lod = _e5045;
                        let _e5047 = r_coat;
                        let _e5048 = coat_env_lod;
                        let _e5049 = env(_e5047, _e5048);
                        let _e5050 = frame;
                        let _e5054 = occ_refl;
                        let _e5056 = coat_env_scale;
                        coat_refl = (((_e5049 * _e5050.reflect_tint.xyz) * _e5054) * _e5056);
                        let _e5059 = is_factory_matte;
                        if _e5059 {
                            local_147 = 0.32f;
                        } else {
                            let _e5061 = klass;
                            let _e5063 = submat;
                            if ((_e5061 == kCarbon) && (_e5063 == 25u)) {
                                local_146 = 0.16f;
                            } else {
                                local_146 = 0.065f;
                            }
                            let _e5070 = local_146;
                            local_147 = _e5070;
                        }
                        let _e5072 = local_147;
                        coat_rough = _e5072;
                        let _e5074 = p_fscl;
                        coat_spec_scale = clamp(_e5074, 0f, 1f);
                        let _e5079 = nh_c;
                        let _e5080 = coat_rough;
                        let _e5081 = ggx_d(_e5079, _e5080);
                        let _e5085 = coat_spec_scale;
                        coat_ggx = ((f32(_e5081) * 0.022f) * _e5085);
                        let _e5088 = is_inst;
                        let _e5090 = klass;
                        let _e5093 = frame;
                        if ((!(_e5088) && (_e5090 != kCarbon)) && (_e5093.paint_shader_a.w > 0.001f)) {
                            let _e5099 = nh_c;
                            let _e5100 = frame;
                            let _e5106 = safe_spec_pow(_e5099, clamp(_e5100.paint_shader_d.z, 8f, 256f));
                            let _e5108 = frame;
                            local_148 = ((f32(_e5106) * _e5108.paint_shader_a.w) * 0.35f);
                        } else {
                            local_148 = 0f;
                        }
                        let _e5116 = local_148;
                        xml_spec1_ = _e5116;
                        let _e5118 = direct_col;
                        let _e5119 = coat_ggx;
                        let _e5120 = xml_spec1_;
                        let _e5123 = nl_c;
                        let _e5125 = lit_2;
                        let _e5127 = dyn_spec_coat;
                        let _e5128 = coat_spec_scale;
                        let _e5131 = coat_mask;
                        coat_spec = (((((_e5118 * (_e5119 + _e5120)) * _e5123) * _e5125) + (_e5127 * _e5128)) * _e5131);
                        let _e5135 = F_coat_v;
                        let _e5138 = F_coat_l;
                        base_atten_direct = ((1f - _e5135) * (1f - _e5138));
                        let _e5143 = F_coat_v;
                        base_atten_ibl = (1f - _e5143);
                        let _e5148 = frame;
                        let _e5154 = klass;
                        if ((kDriveMode || (_e5148.drive.w > 0.5f)) && (_e5154 == kPaint)) {
                            {
                                let _e5161 = v_local_pos_1;
                                lower_ao = mix(0.62f, 1f, smoothstep(0.05f, 0.78f, _e5161.y));
                                let _e5168 = ndl;
                                let _e5169 = lit_2;
                                sun_face = mix(0.76f, 0.96f, clamp((_e5168 * _e5169), 0f, 1f));
                                let _e5176 = sun_face;
                                let _e5177 = lower_ao;
                                paint_drive_atten = (_e5176 * _e5177);
                            }
                        }
                        let _e5179 = base;
                        let _e5180 = paint_scale;
                        let _e5182 = paint_drive_atten;
                        let _e5184 = diffuse_light;
                        let _e5186 = base_atten_ibl;
                        basecoat = ((((_e5179 * _e5180) * _e5182) * _e5184) * _e5186);
                        let _e5189 = paint_metallic;
                        if (_e5189 > 0.01f) {
                            {
                                let _e5192 = coat_uses_smooth_normal;
                                if (kMobileFast && !(_e5192)) {
                                    let _e5195 = coat_refl;
                                    let _e5196 = p_cube;
                                    let _e5197 = coat_env_scale;
                                    local_149 = (_e5195 * (_e5196 / max(_e5197, 0.05f)));
                                } else {
                                    let _e5202 = r;
                                    let _e5204 = env(_e5202, 3.4f);
                                    let _e5205 = frame;
                                    let _e5209 = occ_refl;
                                    let _e5211 = p_cube;
                                    local_149 = (((_e5204 * _e5205.reflect_tint.xyz) * _e5209) * _e5211);
                                }
                                let _e5214 = local_149;
                                met_cube = _e5214;
                                let _e5216 = is_inst;
                                if _e5216 {
                                    local_150 = vec4<f32>(3f, 12f, 2f, 4f);
                                } else {
                                    let _e5222 = frame;
                                    local_150 = _e5222.paint_shader_b;
                                }
                                let _e5225 = local_150;
                                ps_b = _e5225;
                                let _e5227 = ps_b;
                                s2_gain = clamp((_e5227.x / 7f), 0.25f, 2.2f);
                                let _e5236 = ps_b;
                                s2_alpha = clamp((sqrt((2f / max((_e5236.y + 2f), 3f))) * 0.52f), 0.14f, 0.45f);
                                let _e5250 = nh_3;
                                let _e5251 = s2_alpha;
                                let _e5252 = ggx_d(_e5250, _e5251);
                                let _e5256 = s2_gain;
                                lobe_mid = ((f32(_e5252) * 0.15f) * _e5256);
                                let _e5261 = is_inst;
                                if !((kMobileFast && _e5261)) {
                                    {
                                        let _e5264 = ps_b;
                                        s3_gain = clamp((_e5264.z / 6f), 0.25f, 2.2f);
                                        let _e5273 = ps_b;
                                        s3_alpha = clamp((sqrt((2f / max((_e5273.w + 2f), 3f))) * 0.82f), 0.28f, 0.72f);
                                        let _e5287 = nh_3;
                                        let _e5288 = s3_alpha;
                                        let _e5289 = ggx_d(_e5287, _e5288);
                                        let _e5293 = s3_gain;
                                        lobe_broad = ((f32(_e5289) * 0.24f) * _e5293);
                                    }
                                }
                                let _e5295 = base;
                                flake_tint = mix(_e5295, vec3(0.95f), vec3(0.35f));
                                let _e5302 = basecoat;
                                let _e5303 = base;
                                let _e5304 = met_cube;
                                let _e5307 = paint_drive_atten;
                                let _e5310 = paint_metallic;
                                let _e5312 = base_atten_ibl;
                                basecoat = (_e5302 + ((((_e5303 * _e5304) * (0.36f * _e5307)) * _e5310) * _e5312));
                                let _e5315 = basecoat;
                                let _e5316 = base;
                                let _e5317 = direct_col;
                                let _e5319 = lobe_mid;
                                let _e5320 = lobe_broad;
                                let _e5323 = ndl;
                                let _e5325 = lit_2;
                                let _e5327 = paint_metallic;
                                let _e5329 = base_atten_direct;
                                basecoat = (_e5315 + ((((((_e5316 * _e5317) * (_e5319 + _e5320)) * _e5323) * _e5325) * _e5327) * _e5329));
                                let _e5336 = is_inst;
                                let _e5339 = flake_boost;
                                if ((((kEnableCarDetail && !(kEnvProbe)) && !(kMobileFast)) && !(_e5336)) && (_e5339 > 0.01f)) {
                                    {
                                        let _e5343 = v_local_pos_1;
                                        let _e5344 = n_6;
                                        let _e5345 = h_6;
                                        let _e5346 = T_frame;
                                        let _e5347 = B_frame;
                                        let _e5349 = frame;
                                        let _e5352 = eval_multiscale_flake(_e5343, _e5344, _e5345, _e5346, _e5347, 220f, _e5349.phase_b_params.x);
                                        glint = _e5352;
                                        let _e5354 = basecoat;
                                        let _e5355 = flake_tint;
                                        let _e5356 = direct_col;
                                        let _e5358 = glint;
                                        let _e5360 = flake_boost;
                                        let _e5362 = ndl;
                                        let _e5364 = lit_2;
                                        let _e5366 = paint_metallic;
                                        let _e5368 = base_atten_direct;
                                        basecoat = (_e5354 + (((((((_e5355 * _e5356) * _e5358) * _e5360) * _e5362) * _e5364) * _e5366) * _e5368));
                                    }
                                }
                            }
                        }
                        let _e5371 = basecoat;
                        let _e5372 = F_coat_v;
                        let _e5373 = coat_refl;
                        let _e5376 = coat_spec;
                        let _e5378 = emissive;
                        colour_2 = (((_e5371 + (_e5372 * _e5373)) + _e5376) + _e5378);
                    }
                } else {
                    let _e5380 = kAllowOpaqueMats;
                    let _e5381 = kIsInstPass;
                    let _e5385 = klass;
                    let _e5388 = submat;
                    let _e5391 = submat;
                    if (((_e5380 && !((kMobileFast && _e5381))) && (_e5385 == kRim)) && ((_e5388 == 3u) || (_e5391 == 13u))) {
                        {
                            let _e5396 = v_hub_radial_1;
                            let _e5397 = n_6;
                            let _e5398 = v_hub_radial_1;
                            let _e5399 = n_6;
                            rad_v = (_e5396 - (_e5397 * dot(_e5398, _e5399)));
                            let _e5404 = rad_v;
                            rlen = length(_e5404);
                            let _e5407 = rlen;
                            if (_e5407 > 0.0001f) {
                                let _e5410 = rad_v;
                                let _e5411 = rlen;
                                local_151 = (_e5410 / vec3(_e5411));
                            } else {
                                let _e5414 = T_frame;
                                local_151 = _e5414;
                            }
                            let _e5416 = local_151;
                            R_axis = _e5416;
                            let _e5418 = n_6;
                            let _e5419 = R_axis;
                            T_axis = normalize(cross(_e5418, _e5419));
                            let _e5423 = n_6;
                            let _e5424 = h_6;
                            let _e5425 = T_axis;
                            let _e5426 = R_axis;
                            let _e5429 = aniso_ggx_d(_e5423, _e5424, _e5425, _e5426, 0.09f, 0.45f);
                            d_aniso = _e5429;
                            let _e5433 = base;
                            let _e5436 = metal;
                            rotor_f0_ = mix(vec3(0.04f), (_e5433 * 1.15f), vec3(_e5436));
                            let _e5441 = nv;
                            omv_rot = (1f - _e5441);
                            let _e5444 = omv_rot;
                            let _e5445 = omv_rot;
                            omv_rot2_ = (_e5444 * _e5445);
                            let _e5448 = rotor_f0_;
                            let _e5451 = rotor_f0_;
                            let _e5453 = omv_rot2_;
                            let _e5454 = omv_rot2_;
                            let _e5456 = omv_rot;
                            rotor_f = (_e5448 + ((vec3(1f) - _e5451) * ((_e5453 * _e5454) * _e5456)));
                            let _e5461 = direct_col;
                            let _e5462 = rotor_f;
                            let _e5464 = d_aniso;
                            let _e5468 = ndl;
                            let _e5470 = lit_2;
                            let _e5472 = dyn_spec_std;
                            aniso_spec = (((((_e5461 * _e5462) * (_e5464 * 0.18f)) * _e5468) * _e5470) + (_e5472 * 0.45f));
                            let _e5480 = kIsInstPass;
                            if !(_e5480) {
                                {
                                    let _e5484 = flags;
                                    if ((_e5484 & kFlagInstanced) == 0u) {
                                        {
                                            let _e5488 = v_local_pos_1;
                                            disc_r = length(_e5488.yz);
                                            let _e5492 = draw;
                                            let _e5497 = draw;
                                            if ((_e5492.params.w >= 0.08f) && (_e5497.params.w <= 0.3f)) {
                                                let _e5503 = draw;
                                                local_152 = _e5503.params.w;
                                            } else {
                                                local_152 = 0.175f;
                                            }
                                            let _e5508 = local_152;
                                            rotor_r = _e5508;
                                            let _e5510 = rotor_r;
                                            let _e5513 = rotor_r;
                                            let _e5516 = disc_r;
                                            let _e5519 = rotor_r;
                                            let _e5522 = rotor_r;
                                            let _e5525 = disc_r;
                                            pad_ring = (smoothstep((_e5510 * 0.42f), (_e5513 * 0.64f), _e5516) * (1f - smoothstep((_e5519 * 0.94f), (_e5522 * 1.18f), _e5525)));
                                            let _e5530 = submat;
                                            let _e5533 = v_position_1;
                                            is_rear_rotor = ((_e5530 == 13u) || (_e5533.z > 0.15f));
                                            let _e5539 = frame;
                                            let _e5542 = frame;
                                            front_h = max(_e5539.dyn_light_meta.y, _e5542.phase_b_params.y);
                                            let _e5547 = frame;
                                            let _e5552 = frame;
                                            if ((_e5547.dyn_light_meta.y > 0.0001f) || (_e5552.dyn_light_meta.z > 0.0001f)) {
                                                let _e5558 = frame;
                                                local_153 = _e5558.dyn_light_meta.z;
                                            } else {
                                                let _e5561 = frame;
                                                local_153 = (_e5561.phase_b_params.y * 0.4286f);
                                            }
                                            let _e5567 = local_153;
                                            rear_h = _e5567;
                                            let _e5569 = is_rear_rotor;
                                            if _e5569 {
                                                let _e5570 = rear_h;
                                                local_154 = _e5570;
                                            } else {
                                                let _e5571 = front_h;
                                                local_154 = _e5571;
                                            }
                                            let _e5573 = local_154;
                                            rotor_heat = _e5573;
                                            let _e5574 = rotor_heat;
                                            let _e5575 = blackbody_rotor_rgb(_e5574);
                                            let _e5576 = pad_ring;
                                            thermal_glow = (_e5575 * _e5576);
                                        }
                                    }
                                }
                            }
                            let _e5578 = r;
                            let _e5580 = gloss;
                            let _e5584 = env(_e5578, ((1f - _e5580) * 6f));
                            let _e5585 = frame;
                            let _e5589 = occ_refl;
                            reflection = ((_e5584 * _e5585.reflect_tint.xyz) * _e5589);
                            let _e5592 = base;
                            let _e5594 = metal;
                            let _e5597 = diffuse_light;
                            let _e5599 = rotor_f;
                            let _e5600 = reflection;
                            let _e5605 = aniso_spec;
                            let _e5607 = thermal_glow;
                            let _e5609 = emissive;
                            colour_2 = ((((((_e5592 * (1f - _e5594)) * _e5597) + ((_e5599 * _e5600) * 0.85f)) + _e5605) + _e5607) + _e5609);
                        }
                    } else {
                        {
                            let _e5612 = nv;
                            omv_std = (1f - _e5612);
                            let _e5615 = omv_std;
                            let _e5616 = omv_std;
                            omv_std2_ = (_e5615 * _e5616);
                            let _e5619 = reflectivity;
                            let _e5620 = gloss;
                            let _e5621 = reflectivity;
                            let _e5623 = reflectivity;
                            let _e5625 = omv_std2_;
                            let _e5626 = omv_std2_;
                            let _e5628 = omv_std;
                            fresnel = (_e5619 + ((max(_e5620, _e5621) - _e5623) * ((_e5625 * _e5626) * _e5628)));
                            let _e5633 = fresnel;
                            let _e5635 = base;
                            let _e5638 = fresnel;
                            let _e5641 = metal;
                            specular_colour = mix(vec3(_e5633), (_e5635 * mix(0.5f, 1f, _e5638)), vec3(_e5641));
                            let _e5647 = gloss;
                            let _e5648 = gloss;
                            env_gain = mix(0.12f, 1f, (_e5647 * _e5648));
                            let _e5652 = klass;
                            if (_e5652 == kInterior) {
                                {
                                    let _e5654 = submat;
                                    if (_e5654 == 23u) {
                                        local_157 = 0f;
                                    } else {
                                        let _e5658 = submat;
                                        if (_e5658 == 19u) {
                                            local_156 = 0.18f;
                                        } else {
                                            let _e5662 = submat;
                                            if (_e5662 == 5u) {
                                                local_155 = 0.1f;
                                            } else {
                                                local_155 = 0.02f;
                                            }
                                            let _e5668 = local_155;
                                            local_156 = _e5668;
                                        }
                                        let _e5670 = local_156;
                                        local_157 = _e5670;
                                    }
                                    let _e5672 = local_157;
                                    env_gain = _e5672;
                                }
                            } else {
                                let _e5673 = klass;
                                let _e5675 = submat;
                                if ((_e5673 == kChrome) && (_e5675 == 24u)) {
                                    {
                                        env_gain = 0.3f;
                                    }
                                } else {
                                    let _e5680 = is_matte_paint;
                                    let _e5681 = kIsInstPass;
                                    let _e5684 = flags;
                                    if ((_e5680 && !(_e5681)) && ((_e5684 & kFlagInstanced) == 0u)) {
                                        {
                                            let _e5689 = frame;
                                            env_gain = clamp((_e5689.paint_shader_a.z * 0.35f), 0.04f, 0.35f);
                                        }
                                    }
                                }
                            }
                            let _e5697 = env_gain;
                            if (_e5697 > 0.01f) {
                                let _e5700 = r;
                                let _e5702 = gloss;
                                let _e5706 = env(_e5700, ((1f - _e5702) * 6f));
                                let _e5707 = frame;
                                let _e5711 = occ_refl;
                                let _e5713 = env_gain;
                                local_158 = (((_e5706 * _e5707.reflect_tint.xyz) * _e5711) * _e5713);
                            } else {
                                local_158 = vec3(0f);
                            }
                            let _e5718 = local_158;
                            reflection_1 = _e5718;
                            let _e5722 = gloss;
                            spec_exp = mix(8f, 400f, _e5722);
                            let _e5725 = gloss;
                            spec_gain = _e5725;
                            let _e5727 = klass;
                            if (_e5727 == kInterior) {
                                {
                                    let _e5729 = submat;
                                    if (_e5729 == 23u) {
                                        {
                                            spec_gain = 0f;
                                        }
                                    } else {
                                        let _e5733 = submat;
                                        let _e5736 = submat;
                                        if ((_e5733 == 5u) || (_e5736 == 19u)) {
                                            {
                                                let _e5742 = gloss;
                                                spec_exp = mix(16f, 120f, _e5742);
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
                                let _e5746 = is_matte_paint;
                                let _e5747 = kIsInstPass;
                                let _e5750 = flags;
                                if ((_e5746 && !(_e5747)) && ((_e5750 & kFlagInstanced) == 0u)) {
                                    {
                                        let _e5755 = frame;
                                        spec_exp = clamp(_e5755.paint_shader_b.y, 4f, 64f);
                                        let _e5761 = frame;
                                        spec_gain = clamp((_e5761.paint_shader_b.x * 0.14f), 0.08f, 0.48f);
                                    }
                                }
                            }
                            let _e5769 = nh_3;
                            let _e5770 = spec_exp;
                            let _e5771 = safe_spec_pow(_e5769, _e5770);
                            spec_pow_v = f32(_e5771);
                            let _e5774 = frame;
                            if (kDriveMode || (_e5774.drive.w > 0.5f)) {
                                let _e5780 = direct_col;
                                let _e5781 = spec_pow_v;
                                let _e5783 = spec_exp;
                                let _e5791 = ndl;
                                let _e5793 = lit_2;
                                let _e5795 = spec_gain;
                                let _e5797 = dyn_spec_std;
                                let _e5798 = klass;
                                if (_e5798 == kInterior) {
                                    let _e5800 = spec_gain;
                                    local_159 = _e5800;
                                } else {
                                    local_159 = 1f;
                                }
                                let _e5803 = local_159;
                                local_160 = ((((((_e5780 * _e5781) * min(((_e5783 + 8f) * 0.04f), 12f)) * _e5791) * _e5793) * _e5795) + (_e5797 * _e5803));
                            } else {
                                let _e5806 = spec_pow_v;
                                let _e5807 = direct_col;
                                let _e5809 = spec_gain;
                                local_160 = ((_e5806 * _e5807) * _e5809);
                            }
                            let _e5812 = local_160;
                            highlight = _e5812;
                            let _e5814 = base;
                            let _e5816 = metal;
                            let _e5819 = diffuse_scale;
                            let _e5821 = diffuse_light;
                            let _e5823 = specular_colour;
                            let _e5824 = reflection_1;
                            let _e5825 = highlight;
                            let _e5829 = emissive;
                            colour_2 = (((((_e5814 * (1f - _e5816)) * _e5819) * _e5821) + (_e5823 * (_e5824 + _e5825))) + _e5829);
                            let _e5831 = kAllowOpaqueMats;
                            let _e5832 = kIsInstPass;
                            let _e5836 = klass;
                            if ((_e5831 && !((kMobileFast && _e5832))) && (_e5836 == kTyre)) {
                                {
                                    let _e5839 = nh_3;
                                    let _e5840 = nh_3;
                                    nh2_ = (_e5839 * _e5840);
                                    let _e5843 = nh2_;
                                    let _e5844 = nh2_;
                                    let _e5846 = nh_3;
                                    let _e5850 = ndl;
                                    let _e5852 = lit_2;
                                    rubber_spec = (((((_e5843 * _e5844) * _e5846) * 0.16f) * _e5850) * _e5852);
                                    let _e5855 = omv_std2_;
                                    let _e5856 = omv_std;
                                    rubber_rim = ((_e5855 * _e5856) * 0.06f);
                                    if kMobileFast {
                                        let _e5861 = diffuse_light;
                                        local_161 = _e5861;
                                    } else {
                                        let _e5862 = n_6;
                                        let _e5864 = env(_e5862, 5f);
                                        local_161 = _e5864;
                                    }
                                    let _e5866 = local_161;
                                    tyre_env = _e5866;
                                    let _e5868 = colour_2;
                                    let _e5869 = direct_col;
                                    let _e5870 = rubber_spec;
                                    let _e5872 = tyre_env;
                                    let _e5873 = rubber_rim;
                                    let _e5875 = occlusion;
                                    colour_2 = (_e5868 + ((_e5869 * _e5870) + ((_e5872 * _e5873) * _e5875)));
                                }
                            }
                        }
                    }
                }
            }
            let _e5879 = frame;
            let _e5887 = flags;
            if ((kDriveMode || (_e5879.drive.w > 0.5f)) && ((kCarPassMode != 0i) || ((_e5887 & kFlagMirror) == 0u))) {
                {
                    let _e5893 = colour_2;
                    let _e5894 = eye_dist;
                    let _e5895 = view;
                    let _e5897 = up_3;
                    let _e5898 = key;
                    let _e5901 = apply_car_haze_dir(_e5893, _e5894, -(_e5895), _e5897, _e5898, 1f, false);
                    colour_2 = _e5901;
                }
            }
            let _e5902 = colour_2;
            let _e5903 = frame;
            colour_2 = (_e5902 * _e5903.options.x);
            let _e5907 = alpha_2;
            out_a = _e5907;
            let _e5912 = kAllowOpaqueMats;
            let _e5914 = klass;
            let _e5917 = flags;
            let _e5924 = flags;
            if (((((kLinearOut && kEnableSsr) && _e5912) && (_e5914 != kGlass)) && ((_e5917 & kFlagCutout) == 0u)) && ((kCarPassMode != 0i) || ((_e5924 & kFlagMirror) == 0u))) {
                {
                    let _e5930 = is_clearcoat;
                    if _e5930 {
                        {
                            let _e5931 = is_factory_matte;
                            if _e5931 {
                                local_162 = 0f;
                            } else {
                                let _e5934 = coat_mask;
                                local_162 = clamp((0.52f * _e5934), 0f, 0.58f);
                            }
                            let _e5940 = local_162;
                            out_a = _e5940;
                        }
                    } else {
                        let _e5941 = klass;
                        let _e5943 = submat;
                        if ((_e5941 == kChrome) && (_e5943 != 24u)) {
                            {
                                out_a = 0.95f;
                            }
                        } else {
                            let _e5948 = klass;
                            let _e5950 = submat;
                            if ((_e5948 == kOpaque) && (_e5950 == 26u)) {
                                {
                                    out_a = 0.7f;
                                }
                            } else {
                                let _e5955 = klass;
                                if (_e5955 == kRim) {
                                    {
                                        let _e5957 = submat;
                                        if (_e5957 == 1u) {
                                            local_164 = 0.85f;
                                        } else {
                                            let _e5961 = submat;
                                            let _e5964 = submat;
                                            if ((_e5961 == 2u) || (_e5964 == 14u)) {
                                                local_163 = 0f;
                                            } else {
                                                local_163 = 0.45f;
                                            }
                                            let _e5971 = local_163;
                                            local_164 = _e5971;
                                        }
                                        let _e5973 = local_164;
                                        out_a = _e5973;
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
            let _e5975 = colour_2;
            let _e5976 = out_rgb(_e5975);
            encoded_rgb = _e5976;
            let _e5978 = post_premul;
            if _e5978 {
                let _e5979 = encoded_rgb;
                let _e5980 = out_a;
                encoded_rgb = (_e5979 * _e5980);
            }
            let _e5982 = encoded_rgb;
            let _e5983 = out_a;
            out_color = vec4<f32>(_e5982.x, _e5982.y, _e5982.z, _e5983);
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
