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
    mat_foliage_water: vec4<f32>,
    mat_water_deep: vec4<f32>,
    mat_water_shallow: vec4<f32>,
    mat_car_scales: vec4<f32>,
    track_road_rotor: vec4<f32>,
    track_shadow_color: vec4<f32>,
    track_light_color: vec4<f32>,
    track_dark_color: vec4<f32>,
    track_crowd_dark: vec4<f32>,
    track_crowd_light: vec4<f32>,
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
    let _e212 = c_1;
    c_1 = max(_e212, vec3(0f));
    let _e216 = c_1;
    let _e220 = c_1;
    let _e232 = c_1;
    return mix((_e216 * 12.92f), ((1.055f * pow(_e220, vec3(0.41666666f))) - vec3(0.055f)), step(vec3(0.0031308f), _e232));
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
    let _e234 = x_1;
    let _e235 = A;
    let _e236 = x_1;
    let _e238 = C;
    let _e239 = B;
    let _e244 = D;
    let _e245 = E;
    let _e249 = x_1;
    let _e250 = A;
    let _e251 = x_1;
    let _e253 = B;
    let _e257 = D;
    let _e258 = F;
    let _e263 = E;
    let _e264 = F;
    num = ((((_e234 * ((_e235 * _e236) + vec3((_e238 * _e239)))) + vec3((_e244 * _e245))) / ((_e249 * ((_e250 * _e251) + vec3(_e253))) + vec3((_e257 * _e258)))) - vec3((_e263 / _e264)));
    let _e271 = w;
    let _e272 = A;
    let _e273 = w;
    let _e275 = C;
    let _e276 = B;
    let _e280 = D;
    let _e281 = E;
    let _e284 = w;
    let _e285 = A;
    let _e286 = w;
    let _e288 = B;
    let _e291 = D;
    let _e292 = F;
    let _e296 = E;
    let _e297 = F;
    den = ((((_e271 * ((_e272 * _e273) + (_e275 * _e276))) + (_e280 * _e281)) / ((_e284 * ((_e285 * _e286) + _e288)) + (_e291 * _e292))) - (_e296 / _e297));
    let _e301 = num;
    let _e302 = den;
    return clamp((_e301 / vec3(_e302)), vec3(0f), vec3(1f));
}

fn sanitize_hdr(c_2: vec3<f32>, hi: f32) -> vec3<f32> {
    var c_3: vec3<f32>;
    var hi_1: f32;

    c_3 = c_2;
    hi_1 = hi;
    let _e226 = c_3;
    let _e227 = c_3;
    c_3 = select(vec3(0f), _e226, (_e227 >= vec3(0f)));
    let _e234 = c_3;
    let _e235 = hi_1;
    let _e238 = c_3;
    return select(vec3(0f), min(_e234, vec3(_e235)), (_e238 < vec3(32768f)));
}

fn safe_unit(v: vec3<f32>, fallback: vec3<f32>) -> vec3<f32> {
    var v_1: vec3<f32>;
    var fallback_1: vec3<f32>;
    var l2_: f32;
    var local: vec3<f32>;

    v_1 = v;
    fallback_1 = fallback;
    let _e224 = v_1;
    let _e225 = v_1;
    l2_ = dot(_e224, _e225);
    let _e228 = l2_;
    if (_e228 > 0.00000001f) {
        let _e231 = v_1;
        let _e232 = l2_;
        local = vec3<f32>((_e231 * inverseSqrt(_e232)));
    } else {
        let _e236 = fallback_1;
        local = _e236;
    }
    let _e238 = local;
    return _e238;
}

fn safe_half_vec(a: vec3<f32>, b: vec3<f32>) -> vec3<f32> {
    var a_1: vec3<f32>;
    var b_1: vec3<f32>;
    var s: vec3<f32>;
    var l2_1: f32;
    var local_1: vec3<f32>;

    a_1 = a;
    b_1 = b;
    let _e224 = a_1;
    let _e225 = b_1;
    s = (_e224 + _e225);
    let _e228 = s;
    let _e229 = s;
    l2_1 = dot(_e228, _e229);
    let _e232 = l2_1;
    if (_e232 > 0.000001f) {
        let _e235 = s;
        let _e236 = l2_1;
        local_1 = vec3<f32>((_e235 * inverseSqrt(_e236)));
    } else {
        local_1 = vec3(0f);
    }
    let _e243 = local_1;
    return _e243;
}

fn safe_spec_pow(x_2: f32, e: f32) -> f32 {
    var x_3: f32;
    var e_1: f32;
    var xc: f32;
    var local_2: f32;

    x_3 = x_2;
    e_1 = e;
    let _e224 = x_3;
    xc = clamp(_e224, 0f, 1f);
    let _e229 = xc;
    if (_e229 > 0.0001f) {
        let _e232 = xc;
        let _e233 = e_1;
        local_2 = pow(_e232, _e233);
    } else {
        local_2 = 0f;
    }
    let _e237 = local_2;
    return _e237;
}

fn out_rgb(c_4: vec3<f32>) -> vec3<f32> {
    var c_5: vec3<f32>;

    c_5 = c_4;
    if kLinearOut {
        let _e222 = c_5;
        let _e224 = sanitize_hdr(_e222, 64f);
        return _e224;
    }
    let _e225 = c_5;
    let _e227 = sanitize_hdr(_e225, 64f);
    c_5 = _e227;
    let _e229 = frame;
    if (!(kDriveMode) && (_e229.drive.w < 0.5f)) {
        let _e235 = c_5;
        let _e238 = filmic_showroom((_e235 * 1.65f));
        let _e239 = encode_srgb(_e238);
        return _e239;
    }
    let _e240 = c_5;
    let _e241 = encode_srgb(_e240);
    return _e241;
}

fn hash21_(p: vec2<f32>) -> f32 {
    var p_1: vec2<f32>;

    p_1 = p;
    let _e228 = p_1;
    p_1 = fract((_e228 * vec2<f32>(123.34f, 456.21f)));
    let _e234 = p_1;
    let _e235 = p_1;
    let _e236 = p_1;
    p_1 = (_e234 + vec2(dot(_e235, (_e236 + vec2(45.32f)))));
    let _e243 = p_1;
    let _e245 = p_1;
    return fract((_e243.x * _e245.y));
}

fn vnoise(p_2: vec2<f32>) -> f32 {
    var p_3: vec2<f32>;
    var i: vec2<f32>;
    var f: vec2<f32>;
    var u: vec2<f32>;

    p_3 = p_2;
    let _e228 = p_3;
    i = floor(_e228);
    let _e231 = p_3;
    f = fract(_e231);
    let _e234 = f;
    let _e235 = f;
    let _e239 = f;
    u = ((_e234 * _e235) * (vec2(3f) - (2f * _e239)));
    let _e245 = i;
    let _e246 = hash21_(_e245);
    let _e247 = i;
    let _e252 = hash21_((_e247 + vec2<f32>(1f, 0f)));
    let _e253 = u;
    let _e256 = i;
    let _e261 = hash21_((_e256 + vec2<f32>(0f, 1f)));
    let _e262 = i;
    let _e267 = hash21_((_e262 + vec2<f32>(1f, 1f)));
    let _e268 = u;
    let _e271 = u;
    return mix(mix(_e246, _e252, _e253.x), mix(_e261, _e267, _e268.x), _e271.y);
}

fn fbm(p_4: vec2<f32>) -> f32 {
    var p_5: vec2<f32>;
    var v_2: f32 = 0f;
    var a_2: f32 = 0.5f;
    var i_1: i32 = 0i;

    p_5 = p_4;
    loop {
        let _e234 = i_1;
        if !((_e234 < 4i)) {
            break;
        }
        {
            let _e241 = v_2;
            let _e242 = a_2;
            let _e243 = p_5;
            let _e244 = vnoise(_e243);
            v_2 = (_e241 + (_e242 * _e244));
            let _e247 = p_5;
            p_5 = (_e247 * 2.07f);
            let _e250 = a_2;
            a_2 = (_e250 * 0.5f);
        }
        continuing {
            let _e238 = i_1;
            i_1 = (_e238 + 1i);
        }
    }
    let _e253 = v_2;
    return _e253;
}

fn hash22_(p_6: vec2<f32>) -> vec2<f32> {
    var p_7: vec2<f32>;
    var p3_: vec3<f32>;

    p_7 = p_6;
    let _e228 = p_7;
    p3_ = fract((vec3<f32>(_e228.xyx) * vec3<f32>(0.1031f, 0.103f, 0.0973f)));
    let _e238 = p3_;
    let _e239 = p3_;
    let _e240 = p3_;
    p3_ = (_e238 + vec3(dot(_e239, (_e240.yzx + vec3(33.33f)))));
    let _e248 = p3_;
    let _e250 = p3_;
    let _e253 = p3_;
    return fract(((_e248.xx + _e250.yz) * _e253.zy));
}

fn ggx_d(nh: f32, alpha: f32) -> f32 {
    var nh_1: f32;
    var alpha_1: f32;
    var nhc: f32;
    var a2_: f32;
    var denom: f32;

    nh_1 = nh;
    alpha_1 = alpha;
    let _e230 = nh_1;
    nhc = clamp(_e230, 0f, 1f);
    let _e235 = alpha_1;
    let _e236 = alpha_1;
    a2_ = (_e235 * _e236);
    let _e239 = nhc;
    let _e240 = nhc;
    let _e242 = a2_;
    denom = (((_e239 * _e240) * (_e242 - 1f)) + 1f);
    let _e249 = a2_;
    let _e251 = denom;
    let _e253 = denom;
    return min((_e249 / max(((3.1415927f * _e251) * _e253), 0.00001f)), 120f);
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
    let _e238 = t_1;
    let _e239 = h_1;
    th = dot(_e238, _e239);
    let _e242 = b_3;
    let _e243 = h_1;
    bh = dot(_e242, _e243);
    let _e246 = n_1;
    let _e247 = h_1;
    nh_2 = clamp(dot(_e246, _e247), 0f, 1f);
    let _e253 = at_1;
    let _e254 = ab_1;
    a2_1 = (_e253 * _e254);
    let _e257 = ab_1;
    let _e258 = th;
    let _e260 = at_1;
    let _e261 = bh;
    let _e263 = a2_1;
    let _e264 = nh_2;
    d = vec3<f32>((_e257 * _e258), (_e260 * _e261), (_e263 * _e264));
    let _e268 = d;
    let _e269 = d;
    d2_ = dot(_e268, _e269);
    let _e272 = a2_1;
    let _e273 = d2_;
    s_1 = (_e272 / max(_e273, 0.000001f));
    let _e278 = a2_1;
    let _e279 = s_1;
    let _e281 = s_1;
    return min((((_e278 * _e279) * _e281) / 3.1415927f), 120f);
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
    let _e240 = n_3;
    an = abs(_e240);
    let _e243 = an;
    let _e245 = an;
    let _e248 = an;
    let _e250 = an;
    if ((_e243.y >= _e245.x) && (_e248.y >= _e250.z)) {
        let _e254 = local_pos_1;
        local_4 = _e254.xz;
    } else {
        let _e256 = an;
        let _e258 = an;
        if (_e256.x >= _e258.z) {
            let _e261 = local_pos_1;
            local_3 = _e261.zy;
        } else {
            let _e263 = local_pos_1;
            local_3 = _e263.xy;
        }
        let _e266 = local_3;
        local_4 = _e266;
    }
    let _e268 = local_4;
    fuv = _e268;
    let _e270 = fuv;
    let _e271 = dpdx(_e270);
    let _e273 = fuv;
    let _e274 = dpdy(_e273);
    duv = max(abs(_e271), abs(_e274));
    let _e278 = duv;
    let _e280 = duv;
    fp = max(_e278.x, _e280.y);
    let _e284 = fp;
    let _e285 = freq_1;
    lod = log2(max((_e284 * _e285), 1f));
    let _e294 = lod;
    vis = (1f - smoothstep(0.25f, 3.2f, _e294));
    let _e298 = vis;
    if (_e298 <= 0.002f) {
        return 0f;
    }
    let _e302 = lod;
    l0_ = floor(clamp(_e302, 0f, 3f));
    let _e308 = l0_;
    l1_ = min((_e308 + 1f), 3f);
    let _e314 = lod;
    let _e315 = l0_;
    frac_l = clamp((_e314 - _e315), 0f, 1f);
    let _e321 = freq_1;
    let _e322 = l0_;
    s0_ = (_e321 / exp2(_e322));
    let _e326 = freq_1;
    let _e327 = l1_;
    s1_ = (_e326 / exp2(_e327));
    let _e331 = fuv;
    let _e332 = s0_;
    let _e335 = hash22_(floor((_e331 * _e332)));
    h0_ = ((_e335 * 2f) - vec2(1f));
    let _e342 = n_3;
    let _e343 = T_1;
    let _e344 = h0_;
    let _e347 = B_2;
    let _e348 = h0_;
    nf0_ = normalize((_e342 + (((_e343 * _e344.x) + (_e347 * _e348.y)) * 0.22f)));
    let _e357 = nf0_;
    let _e358 = h_3;
    let _e363 = ggx_d(max(dot(_e357, _e358), 0f), 0.24f);
    g0_ = min((_e363 * 0.016f), 1.25f);
    let _e369 = detail_on_1;
    if (_e369 < 0.5f) {
        let _e372 = g0_;
        let _e373 = vis;
        return (_e372 * _e373);
    }
    let _e375 = fuv;
    let _e376 = s1_;
    let _e383 = hash22_((floor((_e375 * _e376)) + vec2<f32>(37.1f, 91.7f)));
    h1_ = ((_e383 * 2f) - vec2(1f));
    let _e390 = n_3;
    let _e391 = T_1;
    let _e392 = h1_;
    let _e395 = B_2;
    let _e396 = h1_;
    nf1_ = normalize((_e390 + (((_e391 * _e392.x) + (_e395 * _e396.y)) * 0.18f)));
    let _e405 = nf1_;
    let _e406 = h_3;
    let _e411 = ggx_d(max(dot(_e405, _e406), 0f), 0.28f);
    g1_ = min((_e411 * 0.016f), 1.15f);
    let _e417 = g0_;
    let _e418 = g1_;
    let _e419 = frac_l;
    let _e421 = vis;
    return (mix(_e417, _e418, _e419) * _e421);
}

fn blackbody_rotor_rgb(heat: f32) -> vec3<f32> {
    var heat_1: f32;
    var h_4: f32;
    var t_2: f32;
    var local_5: f32;
    var radiance: f32;
    var tint: vec3<f32>;

    heat_1 = heat;
    let _e228 = heat_1;
    h_4 = clamp(_e228, 0f, 1f);
    let _e233 = h_4;
    if (_e233 <= 0.02f) {
        return vec3(0f);
    }
    let _e238 = h_4;
    t_2 = ((_e238 - 0.02f) / 0.98f);
    let _e244 = t_2;
    let _e245 = t_2;
    if kLinearOut {
        local_5 = 11.5f;
    } else {
        local_5 = 3.2f;
    }
    let _e250 = local_5;
    radiance = ((_e244 * _e245) * _e250);
    let _e255 = t_2;
    let _e263 = t_2;
    let _e265 = t_2;
    let _e273 = t_2;
    let _e275 = t_2;
    let _e277 = t_2;
    tint = vec3<f32>(clamp((0.85f + (0.15f * _e255)), 0f, 1f), clamp((0.06f + ((0.54f * _e263) * _e265)), 0f, 1f), clamp((0.01f + (((0.22f * _e273) * _e275) * _e277)), 0f, 1f));
    let _e285 = tint;
    let _e286 = radiance;
    return (_e285 * _e286);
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
    let _e230 = frame;
    let _e233 = frame;
    if (dot(_e230.drive.xyz, _e233.drive.xyz) > 0.000001f) {
        let _e239 = frame;
        local_6 = normalize(_e239.drive.xyz);
    } else {
        local_6 = vec3<f32>(0f, 1f, 0f);
    }
    let _e248 = local_6;
    up = _e248;
    let _e250 = frame;
    let _e253 = frame;
    if (dot(_e250.key_light.xyz, _e253.key_light.xyz) > 0.000001f) {
        let _e259 = frame;
        local_7 = normalize(_e259.key_light.xyz);
    } else {
        local_7 = vec3<f32>(0f, 1f, 0f);
    }
    let _e268 = local_7;
    sun = _e268;
    let _e270 = lod_2;
    rough = (_e270 / 7f);
    let _e274 = dir_1;
    let _e275 = up;
    h_5 = dot(_e274, _e275);
    let _e278 = frame;
    if (_e278.sun_color.w >= 0f) {
        let _e286 = sun;
        let _e287 = up;
        local_8 = smoothstep(-0.08f, 0.14f, dot(_e286, _e287));
    } else {
        local_8 = 1f;
    }
    let _e292 = local_8;
    sun_vis = _e292;
    let _e294 = frame;
    if (_e294.sun_color.w >= 0f) {
        let _e299 = frame;
        local_9 = _e299.sun_color.xyz;
    } else {
        local_9 = kSunColour;
    }
    let _e303 = local_9;
    sun_col = _e303;
    let _e305 = frame;
    if (_e305.sun_color.w >= 0f) {
        let _e310 = frame;
        let _e315 = frame;
        local_10 = max((_e310.fog_color.xyz * 2f), (_e315.sky_color.xyz * 1.2f));
    } else {
        local_10 = kSkyHorizon;
    }
    let _e322 = local_10;
    hor_col = _e322;
    let _e324 = frame;
    if (_e324.sun_color.w >= 0f) {
        let _e329 = frame;
        local_11 = (_e329.sky_color.xyz * 0.75f);
    } else {
        local_11 = kSkyZenith;
    }
    let _e335 = local_11;
    zen_col = _e335;
    let _e337 = frame;
    if (_e337.sun_color.w >= 0f) {
        let _e342 = frame;
        local_12 = (_e342.ground_color.xyz * 1.6f);
    } else {
        local_12 = kDirtReflect;
    }
    let _e348 = local_12;
    gnd_col = _e348;
    let _e350 = hor_col;
    let _e351 = zen_col;
    let _e352 = h_5;
    sky = mix(_e350, _e351, vec3(pow(clamp(_e352, 0f, 1f), 0.55f)));
    let _e361 = dir_1;
    let _e362 = sun;
    toward = max(dot(_e361, _e362), 0f);
    let _e367 = frame;
    if (_e367.sun_color.w >= 0f) {
        let _e372 = frame;
        local_13 = _e372.fog_scatter.xyz;
    } else {
        local_13 = vec3<f32>(0.8f, 0.7f, 0.55f);
    }
    let _e380 = local_13;
    haze_c = _e380;
    let _e382 = sky;
    let _e383 = haze_c;
    let _e384 = toward;
    let _e388 = h_5;
    let _e396 = sun_vis;
    sky = mix(_e382, _e383, vec3((((pow(_e384, 6f) * (1f - clamp(_e388, 0f, 1f))) * 0.55f) * _e396)));
    let _e400 = sky;
    let _e401 = sun_col;
    let _e402 = toward;
    let _e405 = rough;
    let _e411 = rough;
    let _e414 = sun_vis;
    sky = (_e400 + (((_e401 * pow(_e402, mix(48f, 6f, _e405))) * mix(0.9f, 0.25f, _e411)) * _e414));
    let _e419 = rough;
    edge = mix(0.02f, 0.5f, _e419);
    let _e422 = gnd_col;
    let _e425 = h_5;
    let _e435 = sky;
    let _e436 = edge;
    let _e438 = edge;
    let _e439 = h_5;
    return mix((_e422 * (0.85f + (0.15f * clamp((-(_e425) * 3f), 0f, 1f)))), _e435, vec3(smoothstep(-(_e436), _e438, _e439)));
}

fn ign_shadow() -> f32 {
    var k: vec2<f32> = vec2<f32>(0.06711056f, 0.00583715f);

    let _e233 = gl_FragCoord_1;
    let _e235 = k;
    return fract((52.982918f * fract(dot(_e233.xy, _e235))));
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
    let _e232 = s_3;
    uv = ((_e232.xy * 0.5f) + vec2(0.5f));
    let _e240 = frame;
    if (_e240.shadow.w > 1.5f) {
        {
            let _e245 = frame;
            t_3 = (_e245.shadow.y * 0.75f);
            let _e251 = uv;
            let _e252 = t_3;
            let _e254 = t_3;
            uv0_ = clamp((_e251 + vec2<f32>(-(_e252), -(_e254))), vec2(0.0005f), vec2(0.9995f));
            let _e264 = uv;
            let _e265 = t_3;
            let _e266 = t_3;
            uv1_ = clamp((_e264 + vec2<f32>(_e265, -(_e266))), vec2(0.0005f), vec2(0.9995f));
            let _e276 = uv;
            let _e277 = t_3;
            let _e279 = t_3;
            uv2_ = clamp((_e276 + vec2<f32>(-(_e277), _e279)), vec2(0.0005f), vec2(0.9995f));
            let _e288 = uv;
            let _e289 = t_3;
            let _e290 = t_3;
            uv3_ = clamp((_e288 + vec2<f32>(_e289, _e290)), vec2(0.0005f), vec2(0.9995f));
            let _e300 = uv0_;
            let _e301 = layer_1;
            let _e302 = s_3;
            let _e306 = vec4<f32>(_e300.x, _e300.y, _e301, _e302.z);
            let _e311 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e306.xy, i32(_e306.z), _e306.w);
            let _e312 = uv1_;
            let _e313 = layer_1;
            let _e314 = s_3;
            let _e318 = vec4<f32>(_e312.x, _e312.y, _e313, _e314.z);
            let _e323 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e318.xy, i32(_e318.z), _e318.w);
            let _e325 = uv2_;
            let _e326 = layer_1;
            let _e327 = s_3;
            let _e331 = vec4<f32>(_e325.x, _e325.y, _e326, _e327.z);
            let _e336 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e331.xy, i32(_e331.z), _e331.w);
            let _e338 = uv3_;
            let _e339 = layer_1;
            let _e340 = s_3;
            let _e344 = vec4<f32>(_e338.x, _e338.y, _e339, _e340.z);
            let _e349 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e344.xy, i32(_e344.z), _e344.w);
            return (0.25f * (((_e311 + _e323) + _e336) + _e349));
        }
    }
    let _e352 = uv;
    uvc = clamp(_e352, vec2(0.0005f), vec2(0.9995f));
    let _e359 = uvc;
    let _e360 = layer_1;
    let _e361 = s_3;
    let _e365 = vec4<f32>(_e359.x, _e359.y, _e360, _e361.z);
    let _e370 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e365.xy, i32(_e365.z), _e365.w);
    return _e370;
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
    let _e236 = pcss_mode_1;
    if (kMobileFast || (_e236 < 0.5f)) {
        let _e240 = s_5;
        let _e241 = layer_3;
        let _e242 = sample_cascade_pcf(_e240, _e241);
        return _e242;
    }
    let _e243 = s_5;
    uv_1 = ((_e243.xy * 0.5f) + vec2(0.5f));
    let _e251 = pcss_mode_1;
    if (_e251 > 1.5f) {
        local_14 = 1.85f;
    } else {
        local_14 = 1.5f;
    }
    let _e257 = local_14;
    let _e258 = cascade_scale_1;
    radius = (_e257 * _e258);
    let _e261 = frame;
    let _e264 = radius;
    filter_uv = (_e261.shadow.y * _e264);
    let _e267 = pcss_mode_1;
    if (_e267 > 1.5f) {
        local_15 = 16i;
    } else {
        local_15 = 12i;
    }
    let _e273 = local_15;
    taps = _e273;
    loop {
        let _e281 = i_2;
        let _e282 = taps;
        if !((_e281 < _e282)) {
            break;
        }
        {
            let _e288 = i_2;
            if (_e288 < 4i) {
                local_17 = 1.35f;
            } else {
                let _e292 = i_2;
                if (_e292 < 12i) {
                    local_16 = 0.85f;
                } else {
                    local_16 = 1.05f;
                }
                let _e298 = local_16;
                local_17 = _e298;
            }
            let _e300 = local_17;
            w_1 = _e300;
            let _e302 = i_2;
            let _e306 = local_18[_e302];
            let _e308 = filter_uv;
            o = (vec2<f32>(_e306) * _e308);
            let _e311 = uv_1;
            let _e312 = o;
            suv = clamp((_e311 + _e312), vec2(0.0005f), vec2(0.9995f));
            let _e320 = lit;
            let _e321 = suv;
            let _e322 = layer_3;
            let _e323 = s_5;
            let _e327 = vec4<f32>(_e321.x, _e321.y, _e322, _e323.z);
            let _e332 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e327.xy, i32(_e327.z), _e327.w);
            let _e333 = w_1;
            lit = (_e320 + (_e332 * _e333));
            let _e336 = wsum;
            let _e337 = w_1;
            wsum = (_e336 + _e337);
        }
        continuing {
            let _e285 = i_2;
            i_2 = (_e285 + 1i);
        }
    }
    let _e339 = lit;
    let _e340 = wsum;
    return (_e339 / _e340);
}

fn decode_shadow_color() -> vec3<f32> {
    var bits: u32;

    let _e228 = frame;
    if (_e228.track_shadow_color.w > 0.5f) {
        let _e233 = frame;
        return clamp(_e233.track_shadow_color.xyz, vec3(0f), vec3(1f));
    }
    let _e241 = frame;
    bits = bitcast<u32>(_e241.shadow_bias.w);
    let _e246 = bits;
    if ((_e246 >> 24u) != 63u) {
        return vec3(1f);
    }
    let _e253 = bits;
    let _e257 = bits;
    let _e263 = bits;
    return (vec3<f32>(f32((_e253 & 255u)), f32(((_e257 >> 8u) & 255u)), f32(((_e263 >> 16u) & 255u))) * 0.003921569f);
}

fn shadow_ambient_tint(occluded: f32) -> vec3<f32> {
    var occluded_1: f32;
    var sc: vec3<f32>;
    var luma: f32;
    var local_19: vec3<f32>;
    var chroma: vec3<f32>;
    var depth: f32;

    occluded_1 = occluded;
    let _e230 = occluded_1;
    if (_e230 <= 0.001f) {
        return vec3(1f);
    }
    let _e235 = decode_shadow_color();
    sc = _e235;
    let _e237 = sc;
    luma = dot(_e237, vec3<f32>(0.2126f, 0.7152f, 0.0722f));
    let _e244 = luma;
    if (_e244 > 0.01f) {
        let _e247 = sc;
        let _e248 = luma;
        local_19 = clamp((_e247 / vec3(_e248)), vec3(0.65f), vec3(1.35f));
    } else {
        local_19 = vec3(1f);
    }
    let _e259 = local_19;
    chroma = _e259;
    let _e263 = luma;
    depth = mix(0.76f, 1f, clamp(_e263, 0f, 1f));
    let _e271 = chroma;
    let _e272 = depth;
    let _e274 = occluded_1;
    return mix(vec3(1f), (_e271 * _e272), vec3(clamp(_e274, 0f, 1f)));
}

fn sample_cascade_pcf_fast(s_6: vec4<f32>, layer_4: f32) -> f32 {
    var s_7: vec4<f32>;
    var layer_5: f32;
    var uvc_1: vec2<f32>;

    s_7 = s_6;
    layer_5 = layer_4;
    let _e232 = s_7;
    uvc_1 = clamp(((_e232.xy * 0.5f) + vec2(0.5f)), vec2(0.0005f), vec2(0.9995f));
    let _e245 = uvc_1;
    let _e246 = layer_5;
    let _e247 = s_7;
    let _e251 = vec4<f32>(_e245.x, _e245.y, _e246, _e247.z);
    let _e256 = textureSampleCompare(shadow_map_tex, shadow_map_smp, _e251.xy, i32(_e251.z), _e251.w);
    return _e256;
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
    let _e234 = frame;
    if (_e234.shadow.x < 0.5f) {
        return 1f;
    }
    if (kMobileFast && (kCarPassMode == 1i)) {
        {
            let _e243 = frame;
            let _e245 = p_9;
            let _e246 = n_5;
            let _e248 = frame;
            let _e256 = (_e245 + (vec3<f32>(_e246) * min((_e248.shadow_bias.x * 1.5f), 0.045f)));
            sn_f = (_e243.shadow_matrix * vec4<f32>(_e256.x, _e256.y, _e256.z, 1f));
            let _e264 = sn_f;
            let _e267 = sn_f;
            let _e273 = sn_f;
            let _e278 = sn_f;
            if (((max(abs(_e264.x), abs(_e267.y)) < 0.98f) && (_e273.z > 0f)) && (_e278.z < 1f)) {
                {
                    let _e283 = sn_f;
                    let _e285 = sample_cascade_pcf_fast(_e283, 0f);
                    return _e285;
                }
            }
            let _e286 = frame;
            if (_e286.shadow_far_bias.y > 0.5f) {
                {
                    let _e291 = frame;
                    let _e293 = p_9;
                    let _e294 = n_5;
                    let _e296 = frame;
                    let _e304 = (_e293 + (vec3<f32>(_e294) * min((_e296.shadow_far_bias.x * 1.5f), 0.24f)));
                    sf_f = (_e291.shadow_matrix_far * vec4<f32>(_e304.x, _e304.y, _e304.z, 1f));
                    let _e312 = sf_f;
                    let _e315 = sf_f;
                    let _e321 = sf_f;
                    let _e326 = sf_f;
                    if (((max(abs(_e312.x), abs(_e315.y)) < 0.98f) && (_e321.z > 0f)) && (_e326.z < 1f)) {
                        {
                            let _e331 = sf_f;
                            let _e333 = sample_cascade_pcf_fast(_e331, 1f);
                            return _e333;
                        }
                    }
                }
            }
            return 1f;
        }
    }
    let _e335 = frame;
    three_c = (kThreeCascades && (_e335.shadow_mid_bias.y > 0.5f));
    if kMobileFast {
        local_20 = 0f;
    } else {
        let _e343 = frame;
        local_20 = _e343.shadow_mid_bias.z;
    }
    let _e347 = local_20;
    pcss_mode_2 = _e347;
    let _e349 = frame;
    sun_dir = normalize(_e349.key_light.xyz);
    let _e354 = n_5;
    let _e355 = sun_dir;
    ndl_s = clamp(dot(_e354, _e355), 0f, 1f);
    let _e362 = ndl_s;
    let _e363 = ndl_s;
    sin_t = sqrt(max((1f - (_e362 * _e363)), 0f));
    let _e370 = n_5;
    let _e373 = sin_t;
    let _e377 = sun_dir;
    let _e381 = ndl_s;
    bias_dir = vec3<f32>(((_e370 * (0.95f + (1.35f * _e373))) + (_e377 * (0.85f + (1.25f * (1f - _e381))))));
    let _e389 = bias_dir;
    bias_len = max(length(_e389), 0.0001f);
    let _e394 = bias_dir;
    let _e395 = bias_len;
    bias_unit = (_e394 / vec3(_e395));
    let _e399 = bias_len;
    let _e400 = frame;
    off_n = min((_e399 * _e400.shadow_bias.x), 0.045f);
    let _e407 = bias_len;
    let _e408 = frame;
    off_m = min((_e407 * _e408.shadow_mid_bias.x), 0.1f);
    let _e415 = bias_len;
    let _e416 = frame;
    off_f = min((_e415 * _e416.shadow_far_bias.x), 0.24f);
    let _e423 = frame;
    let _e425 = p_9;
    let _e426 = bias_unit;
    let _e427 = off_n;
    let _e429 = (_e425 + (_e426 * _e427));
    sn = (_e423.shadow_matrix * vec4<f32>(_e429.x, _e429.y, _e429.z, 1f));
    let _e437 = sn;
    let _e440 = sn;
    edge_n = max(abs(_e437.x), abs(_e440.y));
    let _e445 = edge_n;
    let _e448 = sn;
    let _e453 = sn;
    near_ok = (((_e445 < 1f) && (_e448.z > 0f)) && (_e453.z < 1f));
    let _e459 = near_ok;
    if _e459 {
        let _e462 = fast_1tap_1;
        if ((kCarPassMode == 1i) || _e462) {
            let _e464 = sn;
            let _e466 = sample_cascade_pcf_fast(_e464, 0f);
            local_21 = _e466;
        } else {
            let _e467 = sn;
            let _e469 = pcss_mode_2;
            let _e471 = sample_cascade_car(_e467, 0f, _e469, 1f);
            local_21 = _e471;
        }
        let _e473 = local_21;
        local_22 = _e473;
    } else {
        local_22 = 1f;
    }
    let _e476 = local_22;
    lit_n = _e476;
    let _e478 = three_c;
    if (kThreeCascades && _e478) {
        {
            let _e480 = near_ok;
            let _e481 = edge_n;
            if (_e480 && (_e481 < 0.8f)) {
                let _e485 = lit_n;
                return clamp(_e485, 0f, 1f);
            }
            let _e489 = frame;
            let _e491 = p_9;
            let _e492 = bias_unit;
            let _e493 = off_m;
            let _e495 = (_e491 + (_e492 * _e493));
            sm = (_e489.shadow_matrix_mid * vec4<f32>(_e495.x, _e495.y, _e495.z, 1f));
            let _e503 = sm;
            let _e506 = sm;
            edge_m = max(abs(_e503.x), abs(_e506.y));
            let _e511 = edge_m;
            let _e514 = sm;
            let _e519 = sm;
            mid_ok = (((_e511 < 1f) && (_e514.z > 0f)) && (_e519.z < 1f));
            let _e525 = mid_ok;
            if _e525 {
                let _e526 = fast_1tap_1;
                if _e526 {
                    let _e527 = sm;
                    let _e529 = sample_cascade_pcf_fast(_e527, 1f);
                    local_23 = _e529;
                } else {
                    let _e530 = sm;
                    let _e532 = pcss_mode_2;
                    let _e534 = sample_cascade_car(_e530, 1f, _e532, 0.7f);
                    local_23 = _e534;
                }
                let _e536 = local_23;
                local_24 = _e536;
            } else {
                local_24 = 1f;
            }
            let _e539 = local_24;
            lit_m = _e539;
            let _e541 = near_ok;
            if _e541 {
                {
                    let _e544 = edge_n;
                    bn = smoothstep(0.8f, 0.98f, _e544);
                    let _e547 = lit_n;
                    let _e548 = lit_m;
                    let _e549 = bn;
                    return clamp(mix(_e547, _e548, _e549), 0f, 1f);
                }
            }
            let _e554 = mid_ok;
            let _e555 = edge_m;
            if (_e554 && (_e555 < 0.8f)) {
                let _e559 = lit_m;
                return clamp(_e559, 0f, 1f);
            }
            let _e563 = frame;
            let _e565 = p_9;
            let _e566 = bias_unit;
            let _e567 = off_f;
            let _e569 = (_e565 + (_e566 * _e567));
            sf = (_e563.shadow_matrix_far * vec4<f32>(_e569.x, _e569.y, _e569.z, 1f));
            let _e577 = sf;
            let _e580 = sf;
            edge_f = max(abs(_e577.x), abs(_e580.y));
            let _e587 = edge_f;
            let _e590 = sf;
            let _e595 = sf;
            if (((_e587 < 1f) && (_e590.z > 0f)) && (_e595.z < 1f)) {
                {
                    let _e600 = sf;
                    let _e602 = sample_cascade_pcf_fast(_e600, 2f);
                    let _e606 = edge_f;
                    lit_f = mix(_e602, 1f, smoothstep(0.84f, 1f, _e606));
                }
            }
            let _e609 = mid_ok;
            if _e609 {
                let _e612 = edge_m;
                local_25 = smoothstep(0.8f, 0.98f, _e612);
            } else {
                local_25 = 1f;
            }
            let _e616 = local_25;
            bm = _e616;
            let _e618 = lit_m;
            let _e619 = lit_f;
            let _e620 = bm;
            return clamp(mix(_e618, _e619, _e620), 0f, 1f);
        }
    }
    let _e625 = frame;
    if (_e625.shadow_far_bias.y > 0.5f) {
        {
            let _e630 = near_ok;
            let _e631 = edge_n;
            if (_e630 && (_e631 < 0.78f)) {
                let _e635 = lit_n;
                return clamp(_e635, 0f, 1f);
            }
            let _e639 = frame;
            let _e641 = p_9;
            let _e642 = bias_unit;
            let _e643 = off_f;
            let _e645 = (_e641 + (_e642 * _e643));
            sf_1 = (_e639.shadow_matrix_far * vec4<f32>(_e645.x, _e645.y, _e645.z, 1f));
            let _e653 = sf_1;
            let _e656 = sf_1;
            edge_f_1 = max(abs(_e653.x), abs(_e656.y));
            let _e663 = edge_f_1;
            let _e666 = sf_1;
            let _e671 = sf_1;
            if (((_e663 < 1f) && (_e666.z > 0f)) && (_e671.z < 1f)) {
                {
                    let _e676 = sf_1;
                    let _e678 = sample_cascade_pcf_fast(_e676, 1f);
                    let _e682 = edge_f_1;
                    lit_f_1 = mix(_e678, 1f, smoothstep(0.82f, 1f, _e682));
                }
            }
            let _e685 = near_ok;
            if _e685 {
                let _e688 = edge_n;
                local_26 = smoothstep(0.78f, 0.98f, _e688);
            } else {
                local_26 = 1f;
            }
            let _e692 = local_26;
            blend = _e692;
            let _e694 = lit_n;
            let _e695 = lit_f_1;
            let _e696 = blend;
            return clamp(mix(_e694, _e695, _e696), 0f, 1f);
        }
    }
    let _e701 = near_ok;
    if !(_e701) {
        return 1f;
    }
    let _e704 = lit_n;
    let _e708 = edge_n;
    return clamp(mix(_e704, 1f, smoothstep(0.8f, 1f, _e708)), 0f, 1f);
}

fn env(dir_2: vec3<f32>, lod_3: f32) -> vec3<f32> {
    var dir_3: vec3<f32>;
    var lod_4: f32;
    var gdir: vec3<f32>;

    dir_3 = dir_2;
    lod_4 = lod_3;
    let _e232 = frame;
    if (kDriveMode || (_e232.drive.w > 0.5f)) {
        {
            let _e244 = frame;
            if ((kMobileFast && ((kCarPassMode == 1i) || (kCarPassMode == 5i))) || (_e244.shadow_far_bias.z > 0.5f)) {
                {
                    let _e250 = dir_3;
                    let _e251 = frame;
                    let _e255 = dir_3;
                    let _e256 = frame;
                    let _e260 = dir_3;
                    let _e261 = frame;
                    gdir = vec3<f32>(dot(_e250, _e251.env_basis_x.xyz), dot(_e255, _e256.env_basis_y.xyz), dot(_e260, _e261.env_basis_z.xyz));
                    let _e267 = gdir;
                    let _e268 = lod_4;
                    let _e269 = textureSampleLevel(environment_tex, environment_smp, _e267, _e268);
                    let _e272 = sanitize_hdr(_e269.xyz, 32f);
                    return _e272;
                }
            }
            let _e273 = dir_3;
            let _e274 = lod_4;
            let _e275 = drive_env(_e273, _e274);
            let _e277 = sanitize_hdr(_e275, 32f);
            return _e277;
        }
    }
    let _e278 = dir_3;
    let _e279 = lod_4;
    let _e280 = textureSampleLevel(static_environment_tex, static_environment_smp, _e278, _e279);
    let _e282 = frame;
    let _e287 = sanitize_hdr((_e280.xyz * _e282.options.y), 32f);
    return _e287;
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
    let _e236 = p_11;
    let _e237 = c_7;
    d_1 = abs((_e236 - _e237));
    let _e242 = hh_1;
    let _e245 = hh_1;
    let _e246 = d_1;
    let _e251 = hw_1;
    let _e254 = hw_1;
    let _e255 = d_1;
    let _e257 = d_1;
    return ((1f - smoothstep((_e242 * 0.45f), _e245, _e246.y)) * (1f - smoothstep((_e251 * 0.72f), _e254, (_e255.x + (_e257.y * 0.75f)))));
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
    let _e236 = p_13;
    let _e237 = c_9;
    d_2 = abs((_e236 - _e237));
    let _e242 = hw_3;
    let _e245 = hw_3;
    let _e246 = d_2;
    let _e251 = hh_3;
    let _e254 = hh_3;
    let _e255 = d_2;
    let _e257 = d_2;
    return ((1f - smoothstep((_e242 * 0.45f), _e245, _e246.x)) * (1f - smoothstep((_e251 * 0.72f), _e254, (_e255.y + (_e257.x * 0.75f)))));
}

fn mfd_digit(p_14: vec2<f32>, digit: i32) -> f32 {
    var p_15: vec2<f32>;
    var digit_1: i32;
    var kMask: array<i32, 12> = array<i32, 12>(63i, 6i, 91i, 79i, 102i, 109i, 125i, 7i, 127i, 111i, 55i, 80i);
    var m: i32;
    var v_3: f32 = 0f;

    p_15 = p_14;
    digit_1 = digit;
    let _e246 = digit_1;
    let _e251 = kMask[clamp(_e246, 0i, 11i)];
    m = _e251;
    let _e255 = m;
    if ((_e255 & 1i) != 0i) {
        let _e260 = v_3;
        let _e261 = p_15;
        let _e267 = mfd_seg_h(_e261, vec2<f32>(0.5f, 0.88f), 0.34f, 0.075f);
        v_3 = max(_e260, _e267);
    }
    let _e269 = m;
    if ((_e269 & 2i) != 0i) {
        let _e274 = v_3;
        let _e275 = p_15;
        let _e281 = mfd_seg_v(_e275, vec2<f32>(0.84f, 0.69f), 0.09f, 0.21f);
        v_3 = max(_e274, _e281);
    }
    let _e283 = m;
    if ((_e283 & 4i) != 0i) {
        let _e288 = v_3;
        let _e289 = p_15;
        let _e295 = mfd_seg_v(_e289, vec2<f32>(0.84f, 0.31f), 0.09f, 0.21f);
        v_3 = max(_e288, _e295);
    }
    let _e297 = m;
    if ((_e297 & 8i) != 0i) {
        let _e302 = v_3;
        let _e303 = p_15;
        let _e309 = mfd_seg_h(_e303, vec2<f32>(0.5f, 0.12f), 0.34f, 0.075f);
        v_3 = max(_e302, _e309);
    }
    let _e311 = m;
    if ((_e311 & 16i) != 0i) {
        let _e316 = v_3;
        let _e317 = p_15;
        let _e323 = mfd_seg_v(_e317, vec2<f32>(0.16f, 0.31f), 0.09f, 0.21f);
        v_3 = max(_e316, _e323);
    }
    let _e325 = m;
    if ((_e325 & 32i) != 0i) {
        let _e330 = v_3;
        let _e331 = p_15;
        let _e337 = mfd_seg_v(_e331, vec2<f32>(0.16f, 0.69f), 0.09f, 0.21f);
        v_3 = max(_e330, _e337);
    }
    let _e339 = m;
    if ((_e339 & 64i) != 0i) {
        let _e344 = v_3;
        let _e345 = p_15;
        let _e351 = mfd_seg_h(_e345, vec2<f32>(0.5f, 0.5f), 0.34f, 0.075f);
        v_3 = max(_e344, _e351);
    }
    let _e353 = v_3;
    return _e353;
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
    let _e230 = frame;
    spd_n = clamp(_e230.cockpit_mfd.x, 0f, 1f);
    let _e237 = frame;
    rpm_n = clamp(_e237.cockpit_mfd.y, 0.08f, 1f);
    let _e244 = frame;
    fuel_n = clamp(_e244.cockpit_mfd.z, 0.05f, 1f);
    let _e251 = frame;
    boost_n = clamp(_e251.cockpit_mfd.w, 0f, 1f);
    let _e258 = frame;
    mfd_flags = u32((max(_e258.cockpit_mfd_ext.z, 0f) + 0.5f));
    let _e267 = mfd_flags;
    has_live = ((_e267 & 256u) != 0u);
    let _e273 = has_live;
    let _e275 = mfd_flags;
    is_metric = (!(_e273) || ((_e275 & 1u) != 0u));
    let _e282 = mfd_flags;
    warn_abs = ((_e282 & 2u) != 0u);
    let _e288 = mfd_flags;
    warn_tcs = ((_e288 & 4u) != 0u);
    let _e294 = mfd_flags;
    warn_hb = ((_e294 & 8u) != 0u);
    let _e300 = mfd_flags;
    ind_highbeam = ((_e300 & 16u) != 0u);
    let _e306 = mfd_flags;
    ind_turn_l = ((_e306 & 32u) != 0u);
    let _e312 = mfd_flags;
    ind_turn_r = ((_e312 & 64u) != 0u);
    let _e318 = mfd_flags;
    shift_led = ((_e318 & 128u) != 0u);
    let _e324 = muv_1;
    dc = (_e324 - vec2(0.5f));
    let _e329 = dc;
    let _e334 = dc;
    bg_glow = exp((-(dot((_e329 * vec2<f32>(1.4f, 2f)), (_e334 * vec2<f32>(1.4f, 2f)))) * 2.2f));
    let _e347 = muv_1;
    scan = (0.92f + (0.08f * sin((_e347.y * 140f))));
    let _e363 = bg_glow;
    let _e366 = scan;
    col = (mix(vec3<f32>(0.012f, 0.02f, 0.034f), vec3<f32>(0.032f, 0.068f, 0.115f), vec3(_e363)) * _e366);
    let _e369 = muv_1;
    let _e372 = muv_1;
    bx = min(_e369.x, (1f - _e372.x));
    let _e377 = muv_1;
    let _e380 = muv_1;
    by = min(_e377.y, (1f - _e380.y));
    let _e388 = bx;
    let _e389 = by;
    let _e394 = bx;
    let _e395 = by;
    frame_line = ((1f - smoothstep(0.012f, 0.028f, min(_e388, _e389))) * step(0.006f, min(_e394, _e395)));
    let _e400 = col;
    let _e405 = frame_line;
    col = (_e400 + ((vec3<f32>(0.1f, 0.34f, 0.52f) * _e405) * 0.65f));
    let _e413 = muv_1;
    let _e421 = muv_1;
    let _e425 = muv_1;
    div_top = (((1f - smoothstep(0.004f, 0.014f, abs((_e413.y - 0.72f)))) * step(0.05f, _e421.x)) * step(_e425.x, 0.95f));
    let _e434 = muv_1;
    let _e442 = muv_1;
    let _e446 = muv_1;
    div_bot = (((1f - smoothstep(0.004f, 0.014f, abs((_e434.y - 0.24f)))) * step(0.05f, _e442.x)) * step(_e446.x, 0.95f));
    let _e452 = col;
    let _e457 = div_top;
    let _e458 = div_bot;
    col = (_e452 + ((vec3<f32>(0.12f, 0.32f, 0.46f) * max(_e457, _e458)) * 0.55f));
    let _e464 = muv_1;
    let _e468 = muv_1;
    if ((_e464.y > 0.76f) && (_e468.y < 0.91f)) {
        {
            let _e473 = muv_1;
            let _e477 = muv_1;
            if ((_e473.x > 0.04f) && (_e477.x < 0.11f)) {
                {
                    let _e482 = muv_1;
                    let _e488 = muv_1;
                    ap = vec2<f32>(((_e482.x - 0.04f) / 0.07f), ((_e488.y - 0.76f) / 0.15f));
                    let _e496 = ap;
                    let _e503 = ap;
                    tri = step((abs((_e496.y - 0.5f)) * 1.4f), _e503.x);
                    let _e507 = col;
                    let _e508 = ind_turn_l;
                    if _e508 {
                        let _e513 = tri;
                        local_27 = ((vec3<f32>(0.12f, 1.15f, 0.26f) * _e513) * 1.1f);
                    } else {
                        let _e521 = tri;
                        local_27 = (vec3<f32>(0.02f, 0.05f, 0.03f) * _e521);
                    }
                    let _e524 = local_27;
                    col = (_e507 + _e524);
                }
            } else {
                let _e526 = muv_1;
                let _e530 = muv_1;
                if ((_e526.x > 0.89f) && (_e530.x < 0.96f)) {
                    {
                        let _e535 = muv_1;
                        let _e541 = muv_1;
                        ap_1 = vec2<f32>(((_e535.x - 0.89f) / 0.07f), ((_e541.y - 0.76f) / 0.15f));
                        let _e549 = ap_1;
                        let _e557 = ap_1;
                        tri_1 = step((abs((_e549.y - 0.5f)) * 1.4f), (1f - _e557.x));
                        let _e562 = col;
                        let _e563 = ind_turn_r;
                        if _e563 {
                            let _e568 = tri_1;
                            local_28 = ((vec3<f32>(0.12f, 1.15f, 0.26f) * _e568) * 1.1f);
                        } else {
                            let _e576 = tri_1;
                            local_28 = (vec3<f32>(0.02f, 0.05f, 0.03f) * _e576);
                        }
                        let _e579 = local_28;
                        col = (_e562 + _e579);
                    }
                } else {
                    let _e581 = muv_1;
                    let _e585 = muv_1;
                    if ((_e581.x > 0.12f) && (_e585.x < 0.88f)) {
                        {
                            let _e590 = muv_1;
                            tx = ((_e590.x - 0.12f) / 0.76f);
                            let _e597 = tx;
                            seg_f = (_e597 * 16f);
                            let _e601 = seg_f;
                            seg_idx = floor(_e601);
                            let _e604 = seg_f;
                            seg_loc = fract(_e604);
                            let _e608 = seg_loc;
                            let _e610 = seg_loc;
                            in_seg = (step(0.12f, _e608) * step(_e610, 0.88f));
                            let _e615 = seg_idx;
                            seg_t = ((_e615 + 0.5f) / 16f);
                            let _e623 = seg_t;
                            seg_h = mix(0.38f, 1f, _e623);
                            let _e626 = muv_1;
                            ty = ((_e626.y - 0.76f) / 0.15f);
                            let _e633 = in_seg;
                            let _e636 = ty;
                            let _e640 = ty;
                            let _e641 = seg_h;
                            if (((_e633 > 0.5f) && (_e636 >= 0f)) && (_e640 <= _e641)) {
                                {
                                    let _e644 = seg_t;
                                    let _e645 = rpm_n;
                                    lit_1 = (_e644 <= max(_e645, 0.12f));
                                    let _e650 = seg_t;
                                    if (_e650 > 0.84f) {
                                        local_30 = vec3<f32>(1.15f, 0.14f, 0.08f);
                                    } else {
                                        let _e657 = seg_t;
                                        if (_e657 > 0.68f) {
                                            local_29 = vec3<f32>(1.05f, 0.58f, 0.06f);
                                        } else {
                                            local_29 = vec3<f32>(0.24f, 0.86f, 1.08f);
                                        }
                                        let _e669 = local_29;
                                        local_30 = _e669;
                                    }
                                    let _e671 = local_30;
                                    seg_col = _e671;
                                    let _e673 = shift_led;
                                    if _e673 {
                                        {
                                            let _e676 = frame;
                                            pulse = (0.65f + (0.35f * sin((_e676.env_basis_x.w * 28f))));
                                            let _e685 = seg_col;
                                            let _e691 = pulse;
                                            seg_col = mix(_e685, vec3<f32>(1.25f, 0.12f, 0.1f), vec3((0.75f * _e691)));
                                            lit_1 = true;
                                        }
                                    }
                                    let _e696 = col;
                                    let _e697 = lit_1;
                                    if _e697 {
                                        let _e698 = seg_col;
                                        local_31 = (_e698 * 0.95f);
                                    } else {
                                        local_31 = vec3<f32>(0.04f, 0.08f, 0.11f);
                                    }
                                    let _e706 = local_31;
                                    col = (_e696 + _e706);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    let _e708 = has_live;
    if _e708 {
        let _e709 = frame;
        local_32 = i32(clamp(floor((_e709.cockpit_mfd_ext.y + 0.5f)), 0f, 499f));
    } else {
        let _e719 = spd_n;
        local_32 = i32(clamp(floor(((_e719 * 260f) + 0.5f)), 0f, 499f));
    }
    let _e730 = local_32;
    spd_val = _e730;
    let _e732 = spd_val;
    d_h = ((_e732 / 100i) % 10i);
    let _e738 = spd_val;
    d_t = ((_e738 / 10i) % 10i);
    let _e744 = spd_val;
    d_o = (_e744 % 10i);
    let _e748 = muv_1;
    let _e752 = muv_1;
    let _e757 = muv_1;
    let _e762 = muv_1;
    if ((((_e748.y > 0.28f) && (_e752.y < 0.68f)) && (_e757.x > 0.08f)) && (_e762.x < 0.65f)) {
        {
            let _e767 = muv_1;
            ly = ((_e767.y - 0.32f) / 0.34f);
            let _e774 = ly;
            let _e777 = ly;
            if ((_e774 >= 0f) && (_e777 <= 1f)) {
                {
                    let _e785 = muv_1;
                    let _e789 = muv_1;
                    if ((_e785.x >= 0.1f) && (_e789.x <= 0.26f)) {
                        {
                            let _e794 = muv_1;
                            let _e800 = ly;
                            dp = vec2<f32>(((_e794.x - 0.1f) / 0.16f), _e800);
                            let _e803 = dp;
                            let _e805 = mfd_digit(_e803, 8i);
                            ghost = _e805;
                            let _e806 = d_h;
                            if (_e806 > 0i) {
                                let _e809 = dp;
                                let _e810 = d_h;
                                let _e811 = mfd_digit(_e809, _e810);
                                dig = _e811;
                            }
                        }
                    } else {
                        let _e812 = muv_1;
                        let _e816 = muv_1;
                        if ((_e812.x >= 0.28f) && (_e816.x <= 0.44f)) {
                            {
                                let _e821 = muv_1;
                                let _e827 = ly;
                                dp_1 = vec2<f32>(((_e821.x - 0.28f) / 0.16f), _e827);
                                let _e830 = dp_1;
                                let _e832 = mfd_digit(_e830, 8i);
                                ghost = _e832;
                                let _e833 = d_h;
                                let _e836 = d_t;
                                if ((_e833 > 0i) || (_e836 > 0i)) {
                                    let _e840 = dp_1;
                                    let _e841 = d_t;
                                    let _e842 = mfd_digit(_e840, _e841);
                                    dig = _e842;
                                }
                            }
                        } else {
                            let _e843 = muv_1;
                            let _e847 = muv_1;
                            if ((_e843.x >= 0.46f) && (_e847.x <= 0.62f)) {
                                {
                                    let _e852 = muv_1;
                                    let _e858 = ly;
                                    dp_2 = vec2<f32>(((_e852.x - 0.46f) / 0.16f), _e858);
                                    let _e861 = dp_2;
                                    let _e863 = mfd_digit(_e861, 8i);
                                    ghost = _e863;
                                    let _e864 = dp_2;
                                    let _e865 = d_o;
                                    let _e866 = mfd_digit(_e864, _e865);
                                    dig = _e866;
                                }
                            }
                        }
                    }
                    let _e867 = col;
                    let _e872 = ghost;
                    col = (_e867 + (vec3<f32>(0.025f, 0.05f, 0.07f) * _e872));
                    let _e875 = col;
                    let _e880 = dig;
                    col = (_e875 + ((vec3<f32>(0.76f, 0.94f, 1.05f) * _e880) * 1.15f));
                }
            } else {
                let _e885 = muv_1;
                let _e889 = muv_1;
                let _e894 = muv_1;
                let _e899 = muv_1;
                if ((((_e885.y > 0.285f) && (_e889.y < 0.312f)) && (_e894.x >= 0.44f)) && (_e899.x <= 0.62f)) {
                    {
                        let _e904 = col;
                        let _e905 = is_metric;
                        if _e905 {
                            local_33 = vec3<f32>(0.16499999f, 0.54f, 0.7125f);
                        } else {
                            local_33 = vec3<f32>(0.7125f, 0.555f, 0.27f);
                        }
                        let _e927 = local_33;
                        col = (_e904 + _e927);
                    }
                }
            }
        }
    }
    let _e929 = muv_1;
    let _e933 = muv_1;
    let _e938 = muv_1;
    let _e943 = muv_1;
    if ((((_e929.y > 0.28f) && (_e933.y < 0.68f)) && (_e938.x > 0.7f)) && (_e943.x < 0.92f)) {
        {
            let _e948 = muv_1;
            let _e954 = muv_1;
            gp = vec2<f32>(((_e948.x - 0.7f) / 0.22f), ((_e954.y - 0.28f) / 0.4f));
            let _e965 = gp;
            let _e968 = gp;
            let _e972 = gp;
            let _e975 = gp;
            g_box = (1f - smoothstep(0.04f, 0.09f, min(min(_e965.x, (1f - _e968.x)), min(_e972.y, (1f - _e975.y)))));
            let _e983 = shift_led;
            if _e983 {
                local_34 = vec3<f32>(1.15f, 0.12f, 0.08f);
            } else {
                local_34 = vec3<f32>(0.85f, 0.2f, 0.08f);
            }
            let _e993 = local_34;
            box_col = _e993;
            let _e995 = col;
            let _e996 = box_col;
            let _e997 = g_box;
            col = (_e995 + ((_e996 * _e997) * 0.55f));
            let _e1002 = has_live;
            if _e1002 {
                let _e1003 = frame;
                local_35 = i32(round(_e1003.cockpit_mfd_ext.x));
            } else {
                local_35 = 0i;
            }
            let _e1010 = local_35;
            raw_gear = _e1010;
            let _e1012 = raw_gear;
            if (_e1012 < 0i) {
                local_37 = 11i;
            } else {
                let _e1016 = raw_gear;
                if (_e1016 == 0i) {
                    local_36 = 10i;
                } else {
                    let _e1020 = raw_gear;
                    local_36 = clamp(_e1020, 1i, 9i);
                }
                let _e1025 = local_36;
                local_37 = _e1025;
            }
            let _e1027 = local_37;
            gear_glyph = _e1027;
            let _e1029 = gp;
            dp_3 = clamp(((_e1029 - vec2<f32>(0.16f, 0.12f)) / vec2<f32>(0.68f, 0.76f)), vec2(0f), vec2(1f));
            let _e1044 = gp;
            let _e1048 = gp;
            let _e1053 = gp;
            let _e1058 = gp;
            if ((((_e1044.x > 0.16f) && (_e1048.x < 0.84f)) && (_e1053.y > 0.12f)) && (_e1058.y < 0.88f)) {
                {
                    let _e1063 = dp_3;
                    let _e1064 = gear_glyph;
                    let _e1065 = mfd_digit(_e1063, _e1064);
                    gd = _e1065;
                    let _e1067 = raw_gear;
                    if (_e1067 < 0i) {
                        local_38 = vec3<f32>(1.1f, 0.82f, 0.18f);
                    } else {
                        local_38 = vec3<f32>(1.15f, 0.34f, 0.1f);
                    }
                    let _e1079 = local_38;
                    gcol = _e1079;
                    let _e1081 = col;
                    let _e1082 = gcol;
                    let _e1083 = gd;
                    col = (_e1081 + ((_e1082 * _e1083) * 1.25f));
                }
            }
        }
    }
    let _e1088 = muv_1;
    let _e1092 = muv_1;
    if ((_e1088.y > 0.13f) && (_e1092.y < 0.2f)) {
        {
            let _e1097 = muv_1;
            let _e1101 = muv_1;
            if ((_e1097.x > 0.08f) && (_e1101.x < 0.46f)) {
                {
                    let _e1106 = muv_1;
                    fx = ((_e1106.x - 0.08f) / 0.38f);
                    let _e1113 = col;
                    let _e1114 = fx;
                    let _e1115 = fuel_n;
                    if (_e1114 <= _e1115) {
                        local_39 = vec3<f32>(0.135f, 0.585f, 0.315f);
                    } else {
                        local_39 = vec3<f32>(0.03f, 0.06f, 0.08f);
                    }
                    let _e1132 = local_39;
                    col = (_e1113 + _e1132);
                }
            } else {
                let _e1134 = muv_1;
                let _e1138 = muv_1;
                if ((_e1134.x > 0.54f) && (_e1138.x < 0.92f)) {
                    {
                        let _e1143 = muv_1;
                        px = ((_e1143.x - 0.54f) / 0.38f);
                        let _e1150 = boost_n;
                        let _e1151 = rpm_n;
                        bar = max(_e1150, (_e1151 * 0.75f));
                        let _e1156 = col;
                        let _e1157 = px;
                        let _e1158 = bar;
                        if (_e1157 <= _e1158) {
                            local_40 = vec3<f32>(0.78400004f, 0.49600002f, 0.112f);
                        } else {
                            local_40 = vec3<f32>(0.03f, 0.06f, 0.08f);
                        }
                        let _e1175 = local_40;
                        col = (_e1156 + _e1175);
                    }
                }
            }
        }
    } else {
        let _e1177 = muv_1;
        let _e1181 = muv_1;
        if ((_e1177.y > 0.05f) && (_e1181.y < 0.11f)) {
            {
                let _e1186 = muv_1;
                let _e1190 = muv_1;
                if ((_e1186.x > 0.1f) && (_e1190.x < 0.26f)) {
                    {
                        let _e1195 = col;
                        let _e1196 = warn_abs;
                        if _e1196 {
                            local_41 = vec3<f32>(1.0925f, 0.684f, 0.076f);
                        } else {
                            local_41 = vec3<f32>(0.03f, 0.04f, 0.05f);
                        }
                        let _e1212 = local_41;
                        col = (_e1195 + _e1212);
                    }
                } else {
                    let _e1214 = muv_1;
                    let _e1218 = muv_1;
                    if ((_e1214.x > 0.32f) && (_e1218.x < 0.48f)) {
                        {
                            let _e1223 = col;
                            let _e1224 = warn_tcs;
                            if _e1224 {
                                local_42 = vec3<f32>(1.0925f, 0.62700003f, 0.056999996f);
                            } else {
                                local_42 = vec3<f32>(0.03f, 0.04f, 0.05f);
                            }
                            let _e1240 = local_42;
                            col = (_e1223 + _e1240);
                        }
                    } else {
                        let _e1242 = muv_1;
                        let _e1246 = muv_1;
                        if ((_e1242.x > 0.54f) && (_e1246.x < 0.7f)) {
                            {
                                let _e1251 = col;
                                let _e1252 = warn_hb;
                                if _e1252 {
                                    local_43 = vec3<f32>(1.26f, 0.12599999f, 0.105f);
                                } else {
                                    local_43 = vec3<f32>(0.03f, 0.04f, 0.05f);
                                }
                                let _e1268 = local_43;
                                col = (_e1251 + _e1268);
                            }
                        } else {
                            let _e1270 = muv_1;
                            let _e1274 = muv_1;
                            if ((_e1270.x > 0.76f) && (_e1274.x < 0.92f)) {
                                {
                                    let _e1279 = col;
                                    let _e1280 = ind_highbeam;
                                    if _e1280 {
                                        local_44 = vec3<f32>(0.189f, 0.60899997f, 1.4175f);
                                    } else {
                                        local_44 = vec3<f32>(0.03f, 0.04f, 0.05f);
                                    }
                                    let _e1296 = local_44;
                                    col = (_e1279 + _e1296);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    let _e1298 = col;
    return _e1298;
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
    var sun_d: f32;
    var sc_ang: f32;
    var sc_ang_1: f32;

    colour_1 = colour;
    d_4 = d_3;
    view_dir_1 = view_dir;
    up_2 = up_1;
    sun_2 = sun_1;
    alpha_w_1 = alpha_w;
    is_additive_1 = is_additive;
    let _e242 = d_4;
    if (_e242 < 12f) {
        let _e245 = colour_1;
        return _e245;
    }
    let _e253 = frame;
    if (_e253.sun_color.w >= 0f) {
        {
            let _e258 = frame;
            fog_start = _e258.fog_color.w;
            let _e262 = frame;
            fog_dens = max(_e262.fog_params.x, 0f);
            let _e269 = d_4;
            let _e270 = fog_start;
            let _e275 = fog_dens;
            fog_dist = (1f - exp2((-(max((_e269 - _e270), 0f)) * _e275)));
            let _e280 = view_dir_1;
            vd_hp = _e280;
            let _e282 = up_2;
            up_hp = _e282;
            let _e284 = vd_hp;
            let _e285 = up_hp;
            let _e287 = d_4;
            let _e289 = frame;
            world_y = ((dot(_e284, _e285) * _e287) + _e289.car_light_bot.w);
            let _e294 = frame;
            let _e297 = frame;
            h_span = max((_e294.fog_params.z - _e297.fog_params.y), 1f);
            let _e304 = world_y;
            let _e305 = frame;
            let _e309 = h_span;
            h_u = f32(clamp(((_e304 - _e305.fog_params.y) / _e309), 0f, 1f));
            let _e316 = h_u;
            let _e317 = h_u;
            let _e321 = h_u;
            h_smooth = ((_e316 * _e317) * (3f - (2f * _e321)));
            let _e329 = up_2;
            let _e330 = sun_2;
            let _e334 = frame;
            day_haze = (smoothstep(-0.02f, 0.16f, dot(_e329, _e330)) * (1f - clamp(_e334.sky_color.w, 0f, 1f)));
            let _e343 = fog_dist;
            let _e346 = day_haze;
            min_aerial = clamp(((_e343 * 0.3f) * _e346), 0f, 0.42f);
            let _e352 = fog_dist;
            let _e354 = h_smooth;
            let _e355 = frame;
            let _e361 = min_aerial;
            fog_amt = clamp(max((_e352 * (1f - (_e354 * _e355.fog_params.w))), _e361), 0f, 1f);
            let _e366 = fog_amt;
            let _e369 = d_4;
            fog_amt = max(_e366, smoothstep(6500f, 11500f, _e369));
            let _e372 = d_4;
            sc_dist = clamp((_e372 / 10000f), 0f, 1f);
            let _e379 = frame;
            fog_col = _e379.fog_color.xyz;
            let _e383 = fog_amt;
            let _e386 = sc_dist;
            if (!(kMobileFast) || ((_e383 > 0.02f) && (_e386 > 0.02f))) {
                {
                    let _e391 = view_dir_1;
                    let _e392 = sun_2;
                    sun_d = clamp(dot(_e391, _e392), 0f, 1f);
                    let _e399 = sun_d;
                    if (!(kMobileFast) || (_e399 > 0.05f)) {
                        {
                            let _e403 = sun_d;
                            let _e404 = frame;
                            sc_ang = pow(_e403, max(_e404.fog_scatter.w, 1f));
                            let _e411 = fog_col;
                            let _e412 = frame;
                            let _e415 = sc_dist;
                            let _e416 = sc_ang;
                            fog_col = mix(_e411, _e412.fog_scatter.xyz, vec3((_e415 * _e416)));
                        }
                    }
                }
            }
        }
    } else {
        {
            let _e422 = d_4;
            fog_amt = (0.78f * (1f - exp((-(max((_e422 - 60f), 0f)) / 1400f))));
            let _e433 = view_dir_1;
            let _e434 = sun_2;
            sc_ang_1 = pow(clamp(dot(_e433, _e434), 0f, 1f), 6f);
            let _e450 = sc_ang_1;
            fog_col = mix(vec3<f32>(0.46f, 0.54f, 0.66f), vec3<f32>(0.95f, 0.85f, 0.68f), vec3((_e450 * 0.5f)));
        }
    }
    let _e455 = is_additive_1;
    if _e455 {
        let _e456 = colour_1;
        let _e458 = fog_amt;
        return (_e456 * (1f - _e458));
    }
    let _e461 = colour_1;
    let _e463 = fog_amt;
    let _e466 = fog_amt;
    let _e467 = fog_col;
    let _e469 = alpha_w_1;
    return ((_e461 * (1f - _e463)) + ((_e466 * _e467) * _e469));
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
    var sh_u: f32;
    var local_145: f32;
    var sh_t: f32;
    var sh_amb_tint: vec3<f32>;
    var local_146: f32;
    var car_ibl_amb: f32;
    var skip_inst_glass_lights: bool;
    var local_147: i32;
    var local_148: i32;
    var hl_cap: i32;
    var hl_count: i32;
    var hl_night: f32;
    var local_149: f32;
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
    var local_150: i32;
    var dyn_cap: i32;
    var dyn_count: i32;
    var dyn_diff: vec3<f32> = vec3(0f);
    var std_pow: f32;
    var local_151: f32;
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
    var local_152: f32;
    var dyn_day_atten: f32;
    var lcol: vec3<f32>;
    var spec_s: f32;
    var H_l: vec3<f32>;
    var nh_l: f32;
    var local_153: f32;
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
    var local_154: f32;
    var lens_ps: f32;
    var lens_diff: vec3<f32>;
    var cov_emit: vec3<f32> = vec3(0f);
    var peak_1: f32;
    var lens_detail_1: f32;
    var ang_1: f32;
    var cov_hdr_gain: f32;
    var local_155: f32;
    var is_red_2: bool;
    var is_amber_2: bool;
    var F_cov_1: f32;
    var local_156: vec3<f32>;
    var local_157: vec3<f32>;
    var lens_diff_1: vec3<f32>;
    var cockpit_interior_glass_1: bool;
    var drive_ext_glass: bool;
    var omv_g: f32;
    var omv_g2_: f32;
    var local_158: f32;
    var local_159: f32;
    var local_160: f32;
    var F_glass: f32;
    var local_161: f32;
    var glass_spec_s: f32;
    var local_162: f32;
    var local_163: f32;
    var glass_refl_damp: f32;
    var raw_glass_env: vec3<f32>;
    var glass_occ: f32;
    var glass_refl: vec3<f32>;
    var local_164: f32;
    var sun_glass_spec: vec3<f32>;
    var glass_spec: vec3<f32>;
    var crack_scatter: vec3<f32>;
    var local_165: f32;
    var glass_premul: f32;
    var local_166: f32;
    var local_167: vec3<f32>;
    var n_coat: vec3<f32>;
    var peel_fade: f32;
    var an_p: vec3<f32>;
    var local_168: vec2<f32>;
    var local_169: vec2<f32>;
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
    var local_170: f32;
    var f0_ratio: f32;
    var local_171: f32;
    var F0_coat: f32;
    var omv_c: f32;
    var omv_c2_: f32;
    var oml_c: f32;
    var oml_c2_: f32;
    var local_172: f32;
    var coat_fres_v: f32;
    var F_coat_v: f32;
    var F_coat_l: f32;
    var up_coat: f32;
    var local_173: f32;
    var mat_cc_scale: f32;
    var local_174: f32;
    var local_175: f32;
    var coat_env_scale: f32;
    var local_176: f32;
    var local_177: f32;
    var coat_env_lod: f32;
    var local_178: vec3<f32>;
    var coat_refl: vec3<f32>;
    var local_179: f32;
    var local_180: f32;
    var coat_rough: f32;
    var coat_spec_scale: f32;
    var coat_ggx: f32;
    var local_181: f32;
    var xml_spec1_: f32;
    var coat_spec: vec3<f32>;
    var base_atten_direct: f32;
    var base_atten_ibl: f32;
    var paint_drive_atten: f32 = 1f;
    var lower_ao: f32;
    var sun_face: f32;
    var basecoat: vec3<f32>;
    var local_182: vec3<f32>;
    var met_cube: vec3<f32>;
    var local_183: vec4<f32>;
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
    var local_184: vec3<f32>;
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
    var local_185: f32;
    var rotor_r: f32;
    var pad_ring: f32;
    var is_rear_rotor: bool;
    var front_h: f32;
    var local_186: f32;
    var rear_h: f32;
    var local_187: f32;
    var reflection: vec3<f32>;
    var omv_std: f32;
    var omv_std2_: f32;
    var fresnel: f32;
    var specular_colour: vec3<f32>;
    var env_gain: f32;
    var local_188: f32;
    var local_189: f32;
    var local_190: f32;
    var local_191: vec3<f32>;
    var reflection_1: vec3<f32>;
    var spec_exp: f32;
    var spec_gain: f32;
    var spec_pow_v: f32;
    var local_192: f32;
    var local_193: vec3<f32>;
    var highlight: vec3<f32>;
    var nh2_: f32;
    var rubber_spec: f32;
    var rubber_rim: f32;
    var local_194: vec3<f32>;
    var tyre_env: vec3<f32>;
    var is_add_pass: bool;
    var local_195: f32;
    var haze_alpha: f32;
    var out_a: f32;
    var post_premul: bool = false;
    var local_196: f32;
    var local_197: f32;
    var local_198: f32;
    var encoded_rgb: vec3<f32>;

    let _e228 = draw;
    klass = u32(round(_e228.params.x));
    let _e234 = draw;
    flags = u32(round(_e234.params.y));
    let _e240 = draw;
    draw_tint = _e240.tint;
    if (kCarPassMode == 2i) {
        {
            let _e245 = flags;
            let _e249 = draw;
            if (((_e245 & kFlagSlot1_) != 0u) && (_e249.params.w > 0.01f)) {
                {
                    let _e255 = v_uv0_1;
                    let _e256 = textureSample(slot1_tex, slot1_smp, _e255);
                    tex1_ = _e256.xyz;
                    let _e259 = draw;
                    opacity = clamp(_e259.params.w, 0f, 1f);
                    let _e266 = tex1_;
                    let _e269 = opacity;
                    let _e276 = clamp((_e266 * mix(1f, 0.28f, _e269)), vec3(0.02f), vec3(1f));
                    out_color = vec4<f32>(_e276.x, _e276.y, _e276.z, 1f);
                    return;
                }
            } else {
                {
                    let _e282 = flags;
                    if ((_e282 & kFlagSlot1_) != 0u) {
                        let _e288 = v_uv0_1;
                        let _e289 = textureSample(slot1_tex, slot1_smp, _e288);
                        local_45 = mix(vec3(1f), _e289.xyz, vec3(0.25f));
                    } else {
                        local_45 = vec3(1f);
                    }
                    let _e297 = local_45;
                    lens_tex = _e297;
                    let _e299 = draw_tint;
                    let _e303 = draw_tint;
                    is_red = ((_e299.x > 0.15f) && (_e303.y < 0.05f));
                    let _e309 = draw_tint;
                    let _e313 = draw_tint;
                    let _e318 = draw_tint;
                    is_amber = (((_e309.x > 0.35f) && (_e313.y > 0.1f)) && (_e318.z < 0.05f));
                    let _e324 = is_red;
                    if _e324 {
                        local_47 = vec3<f32>(0.62f, 0.06f, 0.04f);
                    } else {
                        let _e329 = is_amber;
                        if _e329 {
                            local_46 = vec3<f32>(0.76f, 0.38f, 0.06f);
                        } else {
                            local_46 = vec3<f32>(0.88f, 0.9f, 0.93f);
                        }
                        let _e339 = local_46;
                        local_47 = _e339;
                    }
                    let _e341 = local_47;
                    trans = _e341;
                    let _e343 = trans;
                    let _e344 = lens_tex;
                    let _e350 = clamp((_e343 * _e344), vec3(0.03f), vec3(1f));
                    out_color = vec4<f32>(_e350.x, _e350.y, _e350.z, 1f);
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
            let _e389 = frame;
            stripe_rgb = _e389.stripe.xyz;
            let _e393 = draw;
            submat = u32((max(_e393.params.z, 0f) + 0.5f));
            let _e402 = kIsInstPass;
            let _e403 = kIsPlayerDrive;
            let _e405 = flags;
            if (_e402 || (!(_e403) && ((_e405 & kFlagInstanced) != 0u))) {
                {
                    let _e411 = v_instance_1;
                    let _e413 = global.car_instances[_e411];
                    stripe_rgb = _e413.stripe.xyz;
                    let _e416 = flags;
                    ch = ((_e416 >> 14u) & 31u);
                    let _e422 = ch;
                    let _e425 = ch;
                    if ((_e422 > 0u) && (_e425 < 30u)) {
                        {
                            let _e429 = ch;
                            let _e430 = v_instance_1;
                            let _e434 = global.car_instances[_e430].lamp_rgb[_e429];
                            lrgb = _e434.xyz;
                            let _e437 = lrgb;
                            let _e439 = lrgb;
                            let _e441 = lrgb;
                            if (max(_e437.x, max(_e439.y, _e441.z)) > 0.0001f) {
                                {
                                    let _e447 = draw_tint;
                                    let _e449 = lrgb;
                                    draw_tint.x = _e449.x;
                                    draw_tint.y = _e449.y;
                                    draw_tint.z = _e449.z;
                                    let _e456 = flags;
                                    flags = (_e456 | kFlagLampEmissive);
                                }
                            }
                        }
                    }
                }
            }
            let _e458 = kIsGlassAdd;
            let _e459 = flags;
            if (_e458 || ((_e459 & kFlagNoSlot0_) != 0u)) {
                local_48 = vec4<f32>(1f, 1f, 1f, 0f);
            } else {
                let _e469 = v_uv0_1;
                let _e470 = textureSample(slot0_tex, slot0_smp, _e469);
                local_48 = _e470;
            }
            let _e472 = local_48;
            t0_ = _e472;
            let _e477 = submat;
            if (_e477 == 25u) {
                local_49 = 1f;
            } else {
                local_49 = 1.5f;
            }
            let _e483 = local_49;
            cf_scale = _e483;
            let _e485 = flags;
            if ((_e485 & kFlagNormalUv1_) != 0u) {
                let _e489 = v_uv1_1;
                local_50 = _e489;
            } else {
                let _e490 = v_uv0_1;
                local_50 = _e490;
            }
            let _e492 = local_50;
            let _e493 = cf_scale;
            cf_uv_tex = (_e492 * _e493);
            let _e496 = kIsGlassAdd;
            let _e498 = draw;
            let _e504 = flags;
            if ((!(_e496) || (_e498.params.w > 0.01f)) && ((_e504 & kFlagSlot1_) != 0u)) {
                {
                    let _e509 = kAllowOpaqueMats;
                    let _e510 = klass;
                    if (_e509 && (_e510 == kCarbon)) {
                        let _e513 = cf_uv_tex;
                        local_51 = _e513;
                    } else {
                        let _e514 = v_uv0_1;
                        local_51 = _e514;
                    }
                    let _e516 = local_51;
                    uv1_s = _e516;
                    let _e518 = uv1_s;
                    let _e519 = textureSample(slot1_tex, slot1_smp, _e518);
                    t1_ = _e519;
                }
            }
            let _e520 = frame;
            let _e523 = v_position_1;
            to_eye_car = (_e520.eye.xyz - _e523);
            let _e526 = to_eye_car;
            eye_dist = length(_e526);
            let _e529 = to_eye_car;
            let _e530 = eye_dist;
            view = vec3<f32>((_e529 / vec3(max(_e530, 0.0001f))));
            let _e537 = v_normal_1;
            let _e542 = safe_unit(_e537, vec3<f32>(0f, 1f, 0f));
            n_geom = _e542;
            let _e544 = n_geom;
            let _e545 = view;
            if (dot(_e544, _e545) < 0f) {
                local_52 = -1f;
            } else {
                local_52 = 1f;
            }
            let _e553 = local_52;
            flip_n = _e553;
            let _e555 = n_geom;
            let _e556 = flip_n;
            n_smooth = (_e555 * _e556);
            let _e559 = n_smooth;
            n_6 = _e559;
            let _e571 = flags;
            let _e575 = kIsInstPass;
            need_tb_nm = (((_e571 & kFlagNormalMap) != 0u) && !((kMobileFast && _e575)));
            let _e580 = kAllowOpaqueMats;
            let _e581 = kIsInstPass;
            let _e585 = need_tb_nm;
            let _e586 = klass;
            let _e590 = kIsInstPass;
            let _e592 = flags;
            let _e600 = klass;
            let _e603 = klass;
            let _e605 = submat;
            let _e608 = submat;
            if ((_e580 && !((kMobileFast && _e581))) && (((_e585 || ((_e586 == kPaint) && ((!(kMobileFast) && kEnableCarDetail) || (!(_e590) && ((_e592 & kFlagCarbonTex) != 0u))))) || (_e600 == kCarbon)) || ((_e603 == kRim) && ((_e605 == 3u) || (_e608 == 13u))))) {
                {
                    let _e615 = n_6;
                    if (abs(_e615.y) < 0.95f) {
                        local_53 = vec3<f32>(0f, 1f, 0f);
                    } else {
                        local_53 = vec3<f32>(1f, 0f, 0f);
                    }
                    let _e629 = local_53;
                    up_ref = _e629;
                    let _e631 = up_ref;
                    let _e632 = n_6;
                    let _e638 = safe_unit(cross(_e631, _e632), vec3<f32>(1f, 0f, 0f));
                    T_fb = _e638;
                    let _e640 = n_6;
                    let _e641 = T_fb;
                    B_fb = cross(_e640, _e641);
                    let _e644 = v_tangent_1;
                    let _e645 = v_tangent_1;
                    let _e649 = v_bitangent_1;
                    let _e650 = v_bitangent_1;
                    if ((dot(_e644, _e645) > 0.0001f) && (dot(_e649, _e650) > 0.0001f)) {
                        {
                            let _e655 = v_tangent_1;
                            let _e656 = n_6;
                            let _e657 = v_tangent_1;
                            let _e658 = n_6;
                            let _e662 = T_fb;
                            let _e663 = safe_unit((_e655 - (_e656 * dot(_e657, _e658))), _e662);
                            T_frame = _e663;
                            let _e664 = v_bitangent_1;
                            let _e665 = n_6;
                            let _e666 = v_bitangent_1;
                            let _e667 = n_6;
                            let _e671 = B_fb;
                            let _e672 = safe_unit((_e664 - (_e665 * dot(_e666, _e667))), _e671);
                            B_frame = _e672;
                        }
                    } else {
                        {
                            let _e673 = T_fb;
                            T_frame = _e673;
                            let _e674 = B_fb;
                            B_frame = _e674;
                        }
                    }
                }
            }
            let _e675 = kAllowOpaqueMats;
            let _e678 = need_tb_nm;
            if ((_e675 && !(kEnvProbe)) && _e678) {
                {
                    let _e680 = klass;
                    if (_e680 == kCarbon) {
                        let _e682 = cf_uv_tex;
                        local_55 = _e682;
                    } else {
                        let _e683 = flags;
                        if ((_e683 & kFlagNormalUv1_) != 0u) {
                            let _e687 = v_uv1_1;
                            local_54 = _e687;
                        } else {
                            let _e688 = v_uv0_1;
                            local_54 = _e688;
                        }
                        let _e690 = local_54;
                        local_55 = _e690;
                    }
                    let _e692 = local_55;
                    nm_uv = _e692;
                    let _e694 = nm_uv;
                    let _e695 = textureSample(normal_map_tex, normal_map_smp, _e694);
                    nm_xy = ((_e695.xy * 2f) - vec2(1f));
                    let _e703 = klass;
                    if (_e703 == kInterior) {
                        local_57 = 0.5f;
                    } else {
                        let _e706 = klass;
                        if (_e706 == kTyre) {
                            local_56 = 1.15f;
                        } else {
                            local_56 = 1f;
                        }
                        let _e711 = local_56;
                        local_57 = _e711;
                    }
                    let _e713 = local_57;
                    nm_strength = _e713;
                    let _e715 = nm_xy;
                    let _e716 = nm_strength;
                    nm_xy = (_e715 * _e716);
                    let _e719 = nm_xy;
                    let _e720 = nm_xy;
                    nz = sqrt(max((1f - dot(_e719, _e720)), 0.04f));
                    let _e727 = T_frame;
                    let _e728 = nm_xy;
                    let _e731 = B_frame;
                    let _e732 = nm_xy;
                    let _e736 = n_6;
                    let _e737 = nz;
                    n_6 = normalize((((_e727 * _e728.x) + (_e731 * _e732.y)) + (_e736 * _e737)));
                }
            }
            let _e741 = view;
            let _e743 = n_6;
            r = reflect(-(_e741), _e743);
            let _e746 = n_6;
            let _e747 = view;
            nv = clamp(dot(_e746, _e747), 0f, 1f);
            let _e753 = flags;
            if ((_e753 & kFlagFlat) != 0u) {
                let _e757 = draw_tint;
                local_58 = _e757.xyz;
            } else {
                let _e759 = t0_;
                local_58 = _e759.xyz;
            }
            let _e762 = local_58;
            base = _e762;
            let _e797 = kAllowOpaqueMats;
            let _e798 = flags;
            if (_e797 && ((_e798 & kFlagGrille) != 0u)) {
                {
                    let _e803 = flags;
                    if ((_e803 & kFlagCutout) != 0u) {
                        {
                            let _e807 = t1_;
                            if (_e807.w < 0.35f) {
                                discard;
                            }
                            let _e811 = t1_;
                            alpha_2 = _e811.w;
                        }
                    }
                    let _e813 = t1_;
                    base = _e813.xyz;
                }
            }
            let _e815 = kAllowOpaqueMats;
            let _e816 = klass;
            if (_e815 && (_e816 == kPaint)) {
                {
                    let _e819 = draw_tint;
                    paint_col = _e819.xyz;
                    let _e822 = kIsInstPass;
                    let _e823 = flags;
                    is_inst_paint = (_e822 || ((_e823 & kFlagInstanced) != 0u));
                    let _e829 = is_inst_paint;
                    let _e831 = v_instance_1;
                    let _e835 = global.car_instances[_e831].lamp_rgb[0];
                    if (_e829 && (_e835.w > 0.5f)) {
                        {
                            let _e841 = v_instance_1;
                            let _e845 = global.car_instances[_e841].lamp_rgb[0];
                            paint_col = _e845.xyz;
                        }
                    }
                    let _e847 = is_inst_paint;
                    if _e847 {
                        let _e848 = v_instance_1;
                        let _e850 = global.car_instances[_e848];
                        local_59 = _e850.stripe.w;
                    } else {
                        local_59 = 0f;
                    }
                    let _e855 = local_59;
                    inst_fin_enc = _e855;
                    let _e857 = kIsInstPass;
                    let _e859 = flags;
                    let _e864 = frame;
                    let _e872 = submat;
                    let _e876 = submat;
                    let _e880 = submat;
                    let _e885 = frame.region_finish[(_e880 - 1u)];
                    use_reg = ((((!(_e857) && (((_e859 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e864.drive.w < 0.5f)))) && (_e872 >= 1u)) && (_e876 <= 3u)) && (_e885.w > 0.5f));
                    let _e891 = use_reg;
                    if _e891 {
                        let _e892 = submat;
                        let _e897 = frame.region_finish[(_e892 - 1u)];
                        local_60 = _e897;
                    } else {
                        let _e898 = frame;
                        local_60 = _e898.paint_finish;
                    }
                    let _e901 = local_60;
                    reg_fin = _e901;
                    let _e903 = use_reg;
                    if _e903 {
                        let _e904 = submat;
                        let _e909 = frame.region_two_tone[(_e904 - 1u)];
                        local_61 = _e909;
                    } else {
                        let _e910 = frame;
                        local_61 = _e910.paint_two_tone;
                    }
                    let _e913 = local_61;
                    reg_tt = _e913;
                    let _e915 = kIsInstPass;
                    if _e915 {
                        let _e916 = inst_fin_enc;
                        if (_e916 > 0.5f) {
                            let _e919 = inst_fin_enc;
                            local_64 = (i32((_e919 + 0.5f)) - 1i);
                        } else {
                            let _e925 = draw;
                            if (_e925.params.w > 0.5f) {
                                let _e930 = draw;
                                local_63 = (i32((_e930.params.w + 0.5f)) - 1i);
                            } else {
                                let _e938 = flags;
                                if ((_e938 & kFlagMetallic) != 0u) {
                                    local_62 = 1i;
                                } else {
                                    local_62 = 0i;
                                }
                                let _e945 = local_62;
                                local_63 = _e945;
                            }
                            let _e947 = local_63;
                            local_64 = _e947;
                        }
                        let _e949 = local_64;
                        local_70 = _e949;
                    } else {
                        let _e950 = use_reg;
                        if _e950 {
                            let _e951 = reg_fin;
                            local_69 = i32((_e951.x + 0.5f));
                        } else {
                            let _e956 = draw;
                            if (_e956.params.w > 0.5f) {
                                let _e961 = draw;
                                local_68 = (i32((_e961.params.w + 0.5f)) - 1i);
                            } else {
                                let _e969 = flags;
                                let _e974 = frame;
                                if (((_e969 & kFlagInstanced) == 0u) || (!(kDriveMode) && (_e974.drive.w < 0.5f))) {
                                    let _e981 = frame;
                                    local_67 = i32((_e981.paint_finish.x + 0.5f));
                                } else {
                                    let _e987 = inst_fin_enc;
                                    if (_e987 > 0.5f) {
                                        let _e990 = inst_fin_enc;
                                        local_66 = (i32((_e990 + 0.5f)) - 1i);
                                    } else {
                                        let _e996 = flags;
                                        if ((_e996 & kFlagMetallic) != 0u) {
                                            local_65 = 1i;
                                        } else {
                                            local_65 = 0i;
                                        }
                                        let _e1003 = local_65;
                                        local_66 = _e1003;
                                    }
                                    let _e1005 = local_66;
                                    local_67 = _e1005;
                                }
                                let _e1007 = local_67;
                                local_68 = _e1007;
                            }
                            let _e1009 = local_68;
                            local_69 = _e1009;
                        }
                        let _e1011 = local_69;
                        local_70 = _e1011;
                    }
                    let _e1013 = local_70;
                    finish = _e1013;
                    let _e1015 = draw_tint;
                    xml_paint_scale = clamp(_e1015.w, 0.15f, 1.85f);
                    let _e1021 = finish;
                    if (_e1021 == 1i) {
                        {
                            flake_boost = 1f;
                            is_clearcoat = true;
                            paint_metallic = 1f;
                            paint_scale = 0.5f;
                            gloss = 0.94f;
                            reflectivity = 0.0465f;
                        }
                    } else {
                        let _e1030 = finish;
                        if (_e1030 == 2i) {
                            {
                                is_matte_paint = true;
                                let _e1034 = is_inst_paint;
                                let _e1036 = use_reg;
                                use_matte_ubo = (!(_e1034) && !(_e1036));
                                let _e1040 = use_matte_ubo;
                                if _e1040 {
                                    let _e1041 = frame;
                                    local_71 = clamp(_e1041.paint_shader_a.x, 1.05f, 2.6f);
                                } else {
                                    local_71 = 1.32f;
                                }
                                let _e1049 = local_71;
                                m_fidx = _e1049;
                                let _e1051 = use_matte_ubo;
                                if _e1051 {
                                    let _e1052 = frame;
                                    local_72 = clamp(_e1052.paint_shader_a.y, 0f, 1.2f);
                                } else {
                                    local_72 = 0.3f;
                                }
                                let _e1060 = local_72;
                                m_fscl = _e1060;
                                let _e1062 = use_matte_ubo;
                                if _e1062 {
                                    let _e1063 = frame;
                                    local_73 = clamp(_e1063.paint_shader_a.z, 0.05f, 1.2f);
                                } else {
                                    local_73 = 0.25f;
                                }
                                let _e1071 = local_73;
                                m_cube = _e1071;
                                let _e1073 = m_fidx;
                                let _e1076 = m_fidx;
                                m_f0_ = ((_e1073 - 1f) / (_e1076 + 1f));
                                let _e1081 = use_matte_ubo;
                                if _e1081 {
                                    let _e1082 = frame;
                                    local_74 = clamp(_e1082.paint_shader_b.y, 2f, 64f);
                                } else {
                                    local_74 = 12f;
                                }
                                let _e1090 = local_74;
                                m_p2_ = _e1090;
                                metal = 0.04f;
                                let _e1094 = m_p2_;
                                gloss = clamp((0.14f + (sqrt(_e1094) * 0.032f)), 0.14f, 0.42f);
                                let _e1102 = m_f0_;
                                let _e1103 = m_f0_;
                                let _e1105 = m_fscl;
                                let _e1109 = m_cube;
                                reflectivity = clamp(((((_e1102 * _e1103) * max(_e1105, 0.18f)) * max(_e1109, 0.2f)) * 1.4f), 0.012f, 0.065f);
                            }
                        } else {
                            let _e1118 = kIsInstPass;
                            let _e1120 = finish;
                            if (!(_e1118) && (_e1120 == 3i)) {
                                {
                                    let _e1125 = nv;
                                    let _e1126 = nv;
                                    sin2_t = (max((1f - (_e1125 * _e1126)), 0f) / 2.4025f);
                                    let _e1137 = sin2_t;
                                    cos_t = sqrt(max((1f - _e1137), 0f));
                                    let _e1143 = reg_fin;
                                    tt_scale = max(_e1143.y, 0.15f);
                                    let _e1148 = reg_fin;
                                    tt_bias = _e1148.z;
                                    let _e1151 = reg_tt;
                                    tt_pow = max(_e1151.w, 1f);
                                    let _e1157 = cos_t;
                                    let _e1159 = tt_pow;
                                    let _e1167 = tt_scale;
                                    let _e1172 = tt_bias;
                                    fres = clamp(((pow((1f - _e1157), clamp((_e1159 * 0.25f), 0.8f, 5f)) * (1.35f + (_e1167 * 2.2f))) + _e1172), 0f, 1f);
                                    let _e1178 = paint_col;
                                    let _e1179 = reg_tt;
                                    let _e1181 = fres;
                                    paint_col = mix(_e1178, _e1179.xyz, vec3(_e1181));
                                    flake_boost = 1.15f;
                                    is_clearcoat = true;
                                    paint_metallic = 1f;
                                    paint_scale = 0.5f;
                                    gloss = 0.95f;
                                    reflectivity = 0.0465f;
                                }
                            } else {
                                let _e1190 = finish;
                                if (_e1190 == 4i) {
                                    {
                                        metal = 0.94f;
                                        gloss = 0.97f;
                                        reflectivity = 0.72f;
                                    }
                                } else {
                                    let _e1196 = kIsInstPass;
                                    let _e1198 = finish;
                                    if (!(_e1196) && (_e1198 == 5i)) {
                                        {
                                            let _e1202 = n_6;
                                            an_c = abs(_e1202);
                                            let _e1205 = an_c;
                                            let _e1207 = an_c;
                                            let _e1210 = an_c;
                                            let _e1212 = an_c;
                                            if ((_e1205.y >= _e1207.x) && (_e1210.y >= _e1212.z)) {
                                                let _e1216 = v_local_pos_1;
                                                local_76 = _e1216.xz;
                                            } else {
                                                let _e1218 = an_c;
                                                let _e1220 = an_c;
                                                if (_e1218.x >= _e1220.z) {
                                                    let _e1223 = v_local_pos_1;
                                                    local_75 = _e1223.zy;
                                                } else {
                                                    let _e1225 = v_local_pos_1;
                                                    local_75 = _e1225.xy;
                                                }
                                                let _e1228 = local_75;
                                                local_76 = _e1228;
                                            }
                                            let _e1230 = local_76;
                                            cuv = _e1230;
                                            let _e1232 = flags;
                                            if ((_e1232 & kFlagCarbonTex) != 0u) {
                                                {
                                                    let _e1236 = cuv;
                                                    cf_uv = (_e1236 * 12f);
                                                    let _e1240 = cf_uv;
                                                    let _e1241 = textureSample(slot1_tex, slot1_smp, _e1240);
                                                    cf_tex = _e1241;
                                                    let _e1243 = cf_uv;
                                                    let _e1244 = textureSample(normal_map_tex, normal_map_smp, _e1243);
                                                    cf_nm = (((_e1244.xy * 2f) - vec2(1f)) * 0.85f);
                                                    let _e1255 = cf_nm;
                                                    let _e1256 = cf_nm;
                                                    cf_nz = sqrt(max((1f - dot(_e1255, _e1256)), 0.04f));
                                                    let _e1263 = T_frame;
                                                    let _e1264 = cf_nm;
                                                    let _e1267 = B_frame;
                                                    let _e1268 = cf_nm;
                                                    let _e1272 = n_6;
                                                    let _e1273 = cf_nz;
                                                    n_6 = normalize((((_e1263 * _e1264.x) + (_e1267 * _e1268.y)) + (_e1272 * _e1273)));
                                                    let _e1277 = view;
                                                    let _e1279 = n_6;
                                                    r = reflect(-(_e1277), _e1279);
                                                    let _e1281 = n_6;
                                                    let _e1282 = view;
                                                    nv = clamp(dot(_e1281, _e1282), 0f, 1f);
                                                    let _e1287 = paint_col;
                                                    let _e1290 = paint_col;
                                                    let _e1293 = cf_tex;
                                                    paint_col = mix((_e1287 * 0.22f), (_e1290 * 0.62f), vec3(_e1293.w));
                                                }
                                            } else {
                                                {
                                                    let _e1297 = v_local_pos_1;
                                                    let _e1301 = v_local_pos_1;
                                                    wuv = ((_e1297.xz * 55f) + (_e1301.yy * 55f));
                                                    let _e1307 = wuv;
                                                    let _e1310 = wuv;
                                                    weave = (sin(_e1307.x) * cos(_e1310.y));
                                                    let _e1315 = paint_col;
                                                    let _e1318 = paint_col;
                                                    let _e1323 = weave;
                                                    paint_col = mix((_e1315 * 0.22f), (_e1318 * 0.52f), vec3((0.5f + (0.5f * _e1323))));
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
                                        let _e1334 = kAllowFullSpecial;
                                        let _e1335 = finish;
                                        if (_e1334 && (_e1335 == 6i)) {
                                            {
                                                let _e1339 = v_local_pos_1;
                                                let _e1343 = v_local_pos_1;
                                                let _e1347 = fbm((_e1343.xz * 6f));
                                                ring = sin((((_e1339.z * 16f) + (_e1347 * 4f)) * 3.14159f));
                                                let _e1355 = paint_col;
                                                let _e1358 = paint_col;
                                                let _e1363 = ring;
                                                paint_col = mix((_e1355 * 0.45f), (_e1358 * 1.05f), vec3((0.5f + (0.5f * _e1363))));
                                                is_clearcoat = true;
                                                paint_metallic = 0f;
                                                paint_scale = 1f;
                                                gloss = 0.78f;
                                                reflectivity = 0.047f;
                                            }
                                        } else {
                                            let _e1373 = kAllowFullSpecial;
                                            let _e1374 = finish;
                                            if (_e1373 && (_e1374 == 7i)) {
                                                {
                                                    let _e1378 = v_local_pos_1;
                                                    let _e1382 = v_local_pos_1;
                                                    let _e1388 = fbm(((_e1378.xz * 3.2f) + vec2((_e1382.y * 2.4f))));
                                                    c1_ = _e1388;
                                                    let _e1390 = v_local_pos_1;
                                                    let _e1394 = v_local_pos_1;
                                                    let _e1403 = fbm((((_e1390.xz * 5.8f) - vec2((_e1394.y * 3.1f))) + vec2(7.3f)));
                                                    c2_ = _e1403;
                                                    let _e1405 = paint_col;
                                                    dark_c = (_e1405 * 0.3f);
                                                    let _e1409 = paint_col;
                                                    let _e1410 = reg_tt;
                                                    mid_c = mix(_e1409, _e1410.xyz, vec3(0.6f));
                                                    let _e1416 = c1_;
                                                    if (_e1416 < 0.42f) {
                                                        let _e1419 = dark_c;
                                                        local_78 = _e1419;
                                                    } else {
                                                        let _e1420 = c2_;
                                                        if (_e1420 > 0.56f) {
                                                            let _e1423 = mid_c;
                                                            local_77 = _e1423;
                                                        } else {
                                                            let _e1424 = paint_col;
                                                            local_77 = _e1424;
                                                        }
                                                        let _e1426 = local_77;
                                                        local_78 = _e1426;
                                                    }
                                                    let _e1428 = local_78;
                                                    paint_col = _e1428;
                                                    metal = 0f;
                                                    gloss = 0.18f;
                                                    reflectivity = 0.02f;
                                                }
                                            } else {
                                                {
                                                    is_clearcoat = true;
                                                    reflectivity = 0.047f;
                                                    gloss = 0.95f;
                                                    let _e1435 = flags;
                                                    if ((_e1435 & kFlagMetallic) != 0u) {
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
                    let _e1442 = use_reg;
                    let _e1444 = finish;
                    let _e1447 = finish;
                    let _e1451 = finish;
                    if (!(_e1442) && (((_e1444 == 0i) || (_e1447 == 1i)) || (_e1451 == 2i))) {
                        {
                            let _e1456 = kIsInstPass;
                            let _e1458 = flags;
                            if (!(_e1456) && ((_e1458 & kFlagInstanced) == 0u)) {
                                {
                                    let _e1463 = frame;
                                    m_scale = _e1463.paint_shader_d.y;
                                    let _e1467 = m_scale;
                                    if (_e1467 > 0.001f) {
                                        {
                                            let _e1470 = frame;
                                            m_pow = clamp(_e1470.paint_shader_c.w, 0.25f, 16f);
                                            let _e1477 = frame;
                                            m_bias = _e1477.paint_shader_d.x;
                                            let _e1482 = nv;
                                            let _e1484 = m_pow;
                                            let _e1486 = m_scale;
                                            let _e1488 = m_bias;
                                            m_t = clamp(((pow((1f - _e1482), _e1484) * _e1486) + _e1488), 0f, 1f);
                                            let _e1494 = paint_col;
                                            let _e1495 = frame;
                                            let _e1498 = m_t;
                                            let _e1500 = t0_;
                                            paint_col = mix(_e1494, _e1495.paint_shader_c.xyz, vec3((_e1498 * (1f - _e1500.w))));
                                        }
                                    }
                                }
                            } else {
                                let _e1506 = finish;
                                if (_e1506 == 1i) {
                                    {
                                        let _e1509 = paint_col;
                                        inst_flop = (_e1509 * vec3<f32>(0.58f, 0.6f, 0.68f));
                                        let _e1517 = nv;
                                        m_t_1 = clamp((pow((1f - _e1517), 3.2f) * 0.28f), 0f, 0.45f);
                                        let _e1527 = paint_col;
                                        let _e1528 = inst_flop;
                                        let _e1529 = m_t_1;
                                        let _e1531 = t0_;
                                        paint_col = mix(_e1527, _e1528, vec3((_e1529 * (1f - _e1531.w))));
                                    }
                                }
                            }
                        }
                    }
                    let _e1537 = flags;
                    if ((_e1537 & kFlagStripe) != 0u) {
                        let _e1541 = t0_;
                        let _e1543 = stripe_rgb;
                        local_79 = (_e1541.xyz * _e1543);
                    } else {
                        let _e1545 = t0_;
                        local_79 = _e1545.xyz;
                    }
                    let _e1548 = local_79;
                    texel = _e1548;
                    let _e1550 = paint_col;
                    let _e1551 = texel;
                    let _e1552 = t0_;
                    base = mix(_e1550, _e1551, vec3(_e1552.w));
                    let _e1556 = use_reg;
                    let _e1558 = draw;
                    let _e1564 = finish;
                    let _e1567 = finish;
                    let _e1571 = finish;
                    let _e1576 = xml_paint_scale;
                    if (((!(_e1556) && (_e1558.params.w <= 0.5f)) && (((_e1564 == 0i) || (_e1567 == 1i)) || (_e1571 == 2i))) && (abs((_e1576 - 1f)) > 0.01f)) {
                        {
                            let _e1583 = xml_paint_scale;
                            paint_scale = _e1583;
                        }
                    }
                    let _e1584 = paint_metallic;
                    let _e1586 = t0_;
                    paint_metallic = (_e1584 * (1f - _e1586.w));
                    let _e1590 = paint_scale;
                    let _e1592 = t0_;
                    paint_scale = mix(_e1590, 1f, _e1592.w);
                    let _e1595 = flags;
                    if ((_e1595 & kFlagRaceLivery) != 0u) {
                        {
                            let _e1599 = t0_;
                            base = _e1599.xyz;
                            paint_metallic = 0f;
                            paint_scale = 1f;
                        }
                    }
                    let _e1603 = kIsInstPass;
                    if !(_e1603) {
                        {
                            let _e1605 = flags;
                            let _e1609 = frame;
                            if (((_e1605 & kFlagLivery) != 0u) && (_e1609.options.z > 1.5f)) {
                                {
                                    let _e1615 = v_uv0_1;
                                    let _e1616 = textureSample(livery_tex, livery_smp, _e1615);
                                    liv = _e1616;
                                    let _e1618 = liv;
                                    let _e1621 = t0_;
                                    mask_a = (_e1618.w * (1f - _e1621.w));
                                    let _e1626 = base;
                                    let _e1627 = liv;
                                    let _e1629 = mask_a;
                                    base = mix(_e1626, _e1627.xyz, vec3(_e1629));
                                    let _e1632 = paint_metallic;
                                    let _e1634 = mask_a;
                                    paint_metallic = (_e1632 * (1f - (_e1634 * 0.85f)));
                                    let _e1639 = paint_scale;
                                    let _e1641 = mask_a;
                                    paint_scale = mix(_e1639, 1f, _e1641);
                                    let _e1643 = metal;
                                    let _e1645 = mask_a;
                                    metal = mix(_e1643, 0.04f, (_e1645 * 0.85f));
                                    let _e1649 = gloss;
                                    let _e1651 = mask_a;
                                    gloss = mix(_e1649, 0.9f, (_e1651 * 0.75f));
                                }
                            } else {
                                let _e1655 = flags;
                                let _e1659 = frame;
                                if (((_e1655 & kFlagLivery) != 0u) && (_e1659.options.z > 0.5f)) {
                                    {
                                        let _e1665 = base;
                                        let _e1671 = v_uv0_1;
                                        let _e1672 = textureSample(livery_tex, livery_smp, _e1671);
                                        let _e1676 = t0_;
                                        base = mix(_e1665, vec3<f32>(1f, 0f, 1f), vec3(((0.5f * _e1672.x) * (1f - _e1676.w))));
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                let _e1682 = kAllowOpaqueMats;
                let _e1683 = klass;
                if (_e1682 && (_e1683 == kCaliper)) {
                    {
                        let _e1686 = draw_tint;
                        let _e1688 = t0_;
                        let _e1690 = t0_;
                        base = mix(_e1686.xyz, _e1688.xyz, vec3(_e1690.w));
                        gloss = 0.65f;
                    }
                } else {
                    let _e1695 = kIsGlassAdd;
                    let _e1696 = kIsGlassBlend;
                    let _e1701 = klass;
                    if (((_e1695 || _e1696) || (kCarPassMode == 0i)) && (_e1701 == kGlass)) {
                        {
                            let _e1704 = kIsGlassAdd;
                            if _e1704 {
                                {
                                    let _e1705 = draw_tint;
                                    base = _e1705.xyz;
                                    gloss = 0.98f;
                                    alpha_2 = 1f;
                                }
                            } else {
                                let _e1709 = submat;
                                if (_e1709 == 6u) {
                                    {
                                        base = vec3<f32>(0.04f, 0.028f, 0.018f);
                                        reflectivity = 0.02f;
                                        gloss = 0.35f;
                                        let _e1718 = flags;
                                        if ((_e1718 & kFlagSlot1_) != 0u) {
                                            let _e1722 = t1_;
                                            local_80 = (_e1722.w * 0.18f);
                                        } else {
                                            local_80 = 0.025f;
                                        }
                                        let _e1728 = local_80;
                                        alpha_2 = _e1728;
                                        let _e1729 = alpha_2;
                                        if (_e1729 <= 0.005f) {
                                            discard;
                                        }
                                    }
                                } else {
                                    let _e1732 = flags;
                                    if ((_e1732 & kFlagCover) != 0u) {
                                        {
                                            let _e1736 = draw_tint;
                                            let _e1740 = draw_tint;
                                            is_red_1 = ((_e1736.x > 0.15f) && (_e1740.y < 0.05f));
                                            let _e1746 = draw_tint;
                                            let _e1750 = draw_tint;
                                            let _e1755 = draw_tint;
                                            is_amber_1 = (((_e1746.x > 0.35f) && (_e1750.y > 0.1f)) && (_e1755.z < 0.05f));
                                            let _e1761 = submat;
                                            if (_e1761 == 7u) {
                                                {
                                                    let _e1764 = flags;
                                                    let _e1768 = draw;
                                                    if (((_e1764 & kFlagSlot1_) != 0u) && (_e1768.params.w > 0.01f)) {
                                                        {
                                                            let _e1774 = draw;
                                                            opacity_1 = clamp(_e1774.params.w, 0f, 1f);
                                                            let _e1781 = t1_;
                                                            let _e1785 = opacity_1;
                                                            let _e1792 = clamp((_e1781.xyz * mix(1f, 0.16f, _e1785)), vec3(0.02f), vec3(1f));
                                                            out_color = vec4<f32>(_e1792.x, _e1792.y, _e1792.z, 1f);
                                                            return;
                                                        }
                                                    }
                                                    let _e1798 = flags;
                                                    if ((_e1798 & kFlagSlot1_) != 0u) {
                                                        let _e1804 = t1_;
                                                        local_81 = mix(vec3(1f), _e1804.xyz, vec3(0.25f));
                                                    } else {
                                                        local_81 = vec3(1f);
                                                    }
                                                    let _e1812 = local_81;
                                                    lens_tex_1 = _e1812;
                                                    let _e1814 = is_red_1;
                                                    if _e1814 {
                                                        local_83 = vec3<f32>(0.62f, 0.06f, 0.04f);
                                                    } else {
                                                        let _e1819 = is_amber_1;
                                                        if _e1819 {
                                                            local_82 = vec3<f32>(0.76f, 0.38f, 0.06f);
                                                        } else {
                                                            local_82 = vec3<f32>(0.88f, 0.9f, 0.93f);
                                                        }
                                                        let _e1829 = local_82;
                                                        local_83 = _e1829;
                                                    }
                                                    let _e1831 = local_83;
                                                    trans_1 = _e1831;
                                                    let _e1833 = trans_1;
                                                    let _e1834 = lens_tex_1;
                                                    trans_1 = clamp((_e1833 * _e1834), vec3(0.03f), vec3(1f));
                                                    let _e1841 = trans_1;
                                                    out_color = vec4<f32>(_e1841.x, _e1841.y, _e1841.z, 1f);
                                                    return;
                                                }
                                            }
                                            let _e1847 = draw_tint;
                                            base = _e1847.xyz;
                                            let _e1849 = is_red_1;
                                            if _e1849 {
                                                local_85 = 0.06f;
                                            } else {
                                                let _e1851 = is_amber_1;
                                                if _e1851 {
                                                    local_84 = 0.05f;
                                                } else {
                                                    local_84 = 0.08f;
                                                }
                                                let _e1855 = local_84;
                                                local_85 = _e1855;
                                            }
                                            let _e1857 = local_85;
                                            reflectivity = _e1857;
                                            gloss = 0.98f;
                                            let _e1859 = is_red_1;
                                            if _e1859 {
                                                local_87 = 0.65f;
                                            } else {
                                                let _e1861 = is_amber_1;
                                                if _e1861 {
                                                    local_86 = 0.45f;
                                                } else {
                                                    local_86 = 0.16f;
                                                }
                                                let _e1865 = local_86;
                                                local_87 = _e1865;
                                            }
                                            let _e1867 = local_87;
                                            alpha_2 = _e1867;
                                        }
                                    } else {
                                        {
                                            let _e1868 = submat;
                                            is_windshield = (_e1868 == 20u);
                                            let _e1872 = submat;
                                            is_instrument_glass = (_e1872 == 9u);
                                            let _e1876 = frame;
                                            let _e1881 = flags;
                                            cockpit_interior_glass = ((_e1876.shadow_bias.y > 0.5f) && ((_e1881 & kFlagInstanced) == 0u));
                                            let _e1887 = flags;
                                            if ((_e1887 & kFlagInstanced) == 0u) {
                                                let _e1891 = frame;
                                                local_88 = clamp(_e1891.paint_finish.w, 0f, 1f);
                                            } else {
                                                local_88 = 0f;
                                            }
                                            let _e1899 = local_88;
                                            raw_wtint = _e1899;
                                            let _e1901 = is_instrument_glass;
                                            if _e1901 {
                                                local_90 = 0f;
                                            } else {
                                                let _e1903 = is_windshield;
                                                if _e1903 {
                                                    let _e1904 = raw_wtint;
                                                    local_89 = (_e1904 * 0.15f);
                                                } else {
                                                    let _e1907 = raw_wtint;
                                                    local_89 = _e1907;
                                                }
                                                let _e1909 = local_89;
                                                local_90 = _e1909;
                                            }
                                            let _e1911 = local_90;
                                            wtint = _e1911;
                                            let _e1913 = cockpit_interior_glass;
                                            if _e1913 {
                                                {
                                                    let _e1914 = wtint;
                                                    wtint = (_e1914 * 0.25f);
                                                }
                                            }
                                            let _e1925 = wtint;
                                            base = mix(vec3<f32>(0f, 0.01f, 0.0072f), vec3<f32>(0.001f, 0.003f, 0.0025f), vec3(_e1925));
                                            let _e1928 = cockpit_interior_glass;
                                            if _e1928 {
                                                local_91 = 0.018f;
                                            } else {
                                                local_91 = 0.047f;
                                            }
                                            let _e1932 = local_91;
                                            reflectivity = _e1932;
                                            gloss = 0.97f;
                                            let _e1934 = is_instrument_glass;
                                            if _e1934 {
                                                local_93 = 0.1f;
                                            } else {
                                                let _e1936 = is_windshield;
                                                if _e1936 {
                                                    let _e1939 = raw_wtint;
                                                    local_92 = mix(0.18f, 0.28f, _e1939);
                                                } else {
                                                    let _e1943 = wtint;
                                                    local_92 = mix(0.48f, 0.9f, _e1943);
                                                }
                                                let _e1946 = local_92;
                                                local_93 = _e1946;
                                            }
                                            let _e1948 = local_93;
                                            alpha_2 = _e1948;
                                            let _e1949 = is_instrument_glass;
                                            let _e1951 = cockpit_interior_glass;
                                            if (!(_e1949) && !(_e1951)) {
                                                {
                                                    let _e1954 = alpha_2;
                                                    let _e1955 = frame;
                                                    alpha_2 = clamp((_e1954 * clamp(_e1955.mat_car_scales.z, 0.5f, 1.6f)), 0.12f, 0.92f);
                                                }
                                            }
                                            let _e1965 = cockpit_interior_glass;
                                            if _e1965 {
                                                {
                                                    let _e1966 = alpha_2;
                                                    let _e1967 = is_windshield;
                                                    if _e1967 {
                                                        local_94 = 0.35f;
                                                    } else {
                                                        local_94 = 0.45f;
                                                    }
                                                    let _e1971 = local_94;
                                                    alpha_2 = (_e1966 * _e1971);
                                                }
                                            }
                                            let _e1973 = flags;
                                            if ((_e1973 & kFlagLampEmissive) != 0u) {
                                                {
                                                    let _e1977 = draw_tint;
                                                    emissive = _e1977.xyz;
                                                }
                                            }
                                            let _e1979 = flags;
                                            let _e1983 = submat;
                                            if (((_e1979 & kFlagInstanced) == 0u) && (_e1983 != 9u)) {
                                                {
                                                    let _e1989 = submat;
                                                    if (_e1989 == 20u) {
                                                        {
                                                            let _e1992 = frame;
                                                            let _e1997 = frame;
                                                            win_dmg = max(_e1992.damage_dirt.z, smoothstep(0.25f, 0.92f, _e1997.damage_zones.x));
                                                        }
                                                    } else {
                                                        let _e2002 = submat;
                                                        if (_e2002 == 21u) {
                                                            {
                                                                let _e2007 = frame;
                                                                win_dmg = smoothstep(0.22f, 0.92f, _e2007.damage_zones.y);
                                                            }
                                                        } else {
                                                            let _e2011 = submat;
                                                            if (_e2011 == 22u) {
                                                                {
                                                                    let _e2016 = frame;
                                                                    win_dmg = smoothstep(0.22f, 0.92f, _e2016.damage_zones.z);
                                                                }
                                                            } else {
                                                                let _e2020 = submat;
                                                                if (_e2020 == 23u) {
                                                                    {
                                                                        let _e2025 = frame;
                                                                        win_dmg = smoothstep(0.22f, 0.92f, _e2025.damage_zones.w);
                                                                    }
                                                                } else {
                                                                    let _e2029 = v_uv0_1;
                                                                    if (_e2029.x < 0.5f) {
                                                                        {
                                                                            let _e2033 = frame;
                                                                            let _e2038 = frame;
                                                                            win_dmg = max(_e2033.damage_dirt.z, smoothstep(0.25f, 0.92f, _e2038.damage_zones.x));
                                                                        }
                                                                    } else {
                                                                        let _e2043 = v_local_pos_1;
                                                                        let _e2047 = v_local_pos_1;
                                                                        if ((_e2043.z > 0.55f) && (abs(_e2047.x) < 0.65f)) {
                                                                            {
                                                                                let _e2055 = frame;
                                                                                win_dmg = smoothstep(0.22f, 0.92f, _e2055.damage_zones.y);
                                                                            }
                                                                        } else {
                                                                            let _e2059 = v_local_pos_1;
                                                                            if (_e2059.x < -0.4f) {
                                                                                {
                                                                                    let _e2066 = frame;
                                                                                    win_dmg = smoothstep(0.22f, 0.92f, _e2066.damage_zones.z);
                                                                                }
                                                                            } else {
                                                                                let _e2070 = v_local_pos_1;
                                                                                if (_e2070.x > 0.4f) {
                                                                                    {
                                                                                        let _e2076 = frame;
                                                                                        win_dmg = smoothstep(0.22f, 0.92f, _e2076.damage_zones.w);
                                                                                    }
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                    let _e2080 = win_dmg;
                                                    if (_e2080 > 0.04f) {
                                                        {
                                                            let _e2083 = v_uv0_1;
                                                            guv = clamp(_e2083, vec2(0.002f), vec2(0.998f));
                                                            let _e2090 = guv;
                                                            let _e2091 = textureSample(shared_glass_crack_tex, shared_glass_crack_smp, _e2090);
                                                            gt = _e2091;
                                                            let _e2093 = submat;
                                                            let _e2096 = submat;
                                                            let _e2100 = submat;
                                                            let _e2104 = guv;
                                                            tempered = ((((_e2093 == 21u) || (_e2096 == 22u)) || (_e2100 == 23u)) || (_e2104.x >= 0.5f));
                                                            let _e2110 = tempered;
                                                            let _e2111 = win_dmg;
                                                            let _e2115 = gt;
                                                            if ((_e2110 && (_e2111 > 0.72f)) && (_e2115.w < 0.5f)) {
                                                                {
                                                                    discard;
                                                                }
                                                            }
                                                            let _e2120 = gt;
                                                            let _e2122 = gt;
                                                            let _e2124 = gt;
                                                            crack_rgb = max(_e2120.x, max(_e2122.y, _e2124.z));
                                                            let _e2129 = tempered;
                                                            let _e2130 = win_dmg;
                                                            if (_e2129 && (_e2130 <= 0.72f)) {
                                                                {
                                                                    let _e2134 = guv;
                                                                    let _e2145 = guv;
                                                                    spider_uv = vec2<f32>(clamp((((_e2134.x - 0.5f) * 0.96f) + 0.02f), 0.004f, 0.496f), _e2145.y);
                                                                    let _e2149 = spider_uv;
                                                                    let _e2150 = textureSample(shared_glass_crack_tex, shared_glass_crack_smp, _e2149);
                                                                    sp = _e2150.xyz;
                                                                    let _e2153 = crack_rgb;
                                                                    let _e2154 = sp;
                                                                    let _e2156 = sp;
                                                                    let _e2158 = sp;
                                                                    crack_rgb = max(_e2153, max(_e2154.x, max(_e2156.y, _e2158.z)));
                                                                }
                                                            }
                                                            let _e2165 = win_dmg;
                                                            dmg_vis = smoothstep(0.04f, 0.85f, _e2165);
                                                            let _e2170 = dmg_vis;
                                                            let _e2173 = crack_rgb;
                                                            let _e2175 = dmg_vis;
                                                            vein = (smoothstep(mix(0.3f, 0.08f, _e2170), 0.6f, _e2173) * _e2175);
                                                            let _e2178 = vein;
                                                            glass_crack_vein = _e2178;
                                                            let _e2179 = base;
                                                            let _e2184 = vein;
                                                            base = mix(_e2179, vec3<f32>(0.46f, 0.54f, 0.52f), vec3((_e2184 * 0.7f)));
                                                            let _e2189 = alpha_2;
                                                            let _e2190 = vein;
                                                            alpha_2 = clamp((_e2189 + (_e2190 * 0.36f)), 0f, 0.88f);
                                                            let _e2197 = gloss;
                                                            let _e2199 = vein;
                                                            gloss = mix(_e2197, 0.3f, _e2199);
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
                        let _e2201 = kAllowOpaqueMats;
                        let _e2202 = klass;
                        if (_e2201 && (_e2202 == kLamp)) {
                            {
                                let _e2205 = flags;
                                if ((_e2205 & kFlagSlot1_) != 0u) {
                                    let _e2209 = t1_;
                                    local_95 = _e2209.xyz;
                                } else {
                                    let _e2211 = t0_;
                                    local_95 = _e2211.xyz;
                                }
                                let _e2214 = local_95;
                                base = _e2214;
                                let _e2215 = flags;
                                lamp_emissive = ((_e2215 & kFlagLampEmissive) != 0u);
                                let _e2220 = lamp_emissive;
                                if _e2220 {
                                    local_96 = 0.3f;
                                } else {
                                    local_96 = 0.14f;
                                }
                                let _e2224 = local_96;
                                reflectivity = _e2224;
                                let _e2225 = lamp_emissive;
                                if _e2225 {
                                    local_97 = 0.85f;
                                } else {
                                    local_97 = 0.62f;
                                }
                                let _e2229 = local_97;
                                gloss = _e2229;
                                let _e2230 = lamp_emissive;
                                if _e2230 {
                                    local_98 = 0.5f;
                                } else {
                                    local_98 = 0.35f;
                                }
                                let _e2234 = local_98;
                                metal = _e2234;
                                let _e2235 = lamp_emissive;
                                if !(_e2235) {
                                    {
                                        let _e2237 = base;
                                        base = (_e2237 * 0.28f);
                                    }
                                }
                                let _e2242 = kIsInstPass;
                                let _e2244 = flags;
                                if (!(_e2242) && ((_e2244 & kFlagInstanced) == 0u)) {
                                    {
                                        let _e2249 = v_local_pos_1;
                                        is_front = (_e2249.z < 0f);
                                        let _e2254 = v_local_pos_1;
                                        is_left = (_e2254.x < 0f);
                                        let _e2259 = is_front;
                                        if _e2259 {
                                            let _e2260 = is_left;
                                            if _e2260 {
                                                let _e2261 = frame;
                                                local_99 = _e2261.damage_corners.x;
                                            } else {
                                                let _e2264 = frame;
                                                local_99 = _e2264.damage_corners.y;
                                            }
                                            let _e2268 = local_99;
                                            local_101 = _e2268;
                                        } else {
                                            let _e2269 = is_left;
                                            if _e2269 {
                                                let _e2270 = frame;
                                                local_100 = _e2270.damage_corners.z;
                                            } else {
                                                let _e2273 = frame;
                                                local_100 = _e2273.damage_corners.w;
                                            }
                                            let _e2277 = local_100;
                                            local_101 = _e2277;
                                        }
                                        let _e2279 = local_101;
                                        corner_dmg = _e2279;
                                        let _e2281 = corner_dmg;
                                        let _e2284 = frame;
                                        if ((_e2281 <= 0.001f) && (_e2284.damage_dirt.w > 0.01f)) {
                                            {
                                                let _e2292 = v_local_pos_1;
                                                let _e2296 = frame;
                                                lf = (smoothstep(0.55f, 1.75f, -(_e2292.z)) * _e2296.damage_zones.x);
                                                let _e2303 = v_local_pos_1;
                                                let _e2306 = frame;
                                                lr = (smoothstep(0.55f, 1.75f, _e2303.z) * _e2306.damage_zones.y);
                                                let _e2313 = v_local_pos_1;
                                                let _e2317 = frame;
                                                ll = (smoothstep(0.35f, 0.88f, -(_e2313.x)) * _e2317.damage_zones.z);
                                                let _e2324 = v_local_pos_1;
                                                let _e2327 = frame;
                                                lri = (smoothstep(0.35f, 0.88f, _e2324.x) * _e2327.damage_zones.w);
                                                let _e2332 = lf;
                                                let _e2333 = lr;
                                                let _e2337 = ll;
                                                let _e2338 = lri;
                                                let _e2346 = frame;
                                                corner_dmg = (clamp(((max(_e2332, _e2333) * 0.72f) + (max(_e2337, _e2338) * 0.35f)), 0f, 1f) * _e2346.damage_dirt.w);
                                            }
                                        }
                                        let _e2350 = corner_dmg;
                                        if (_e2350 >= 0.45f) {
                                            {
                                                let _e2355 = corner_dmg;
                                                shatter = smoothstep(0.45f, 0.78f, _e2355);
                                                lamp_alive = 0f;
                                                let _e2359 = base;
                                                let _e2362 = shatter;
                                                base = (_e2359 * mix(0.55f, 0.25f, _e2362));
                                                let _e2365 = gloss;
                                                let _e2368 = shatter;
                                                gloss = (_e2365 * mix(0.45f, 0.18f, _e2368));
                                            }
                                        } else {
                                            let _e2371 = corner_dmg;
                                            if (_e2371 > 0.22f) {
                                                {
                                                    let _e2378 = corner_dmg;
                                                    lamp_alive = mix(1f, 0.65f, smoothstep(0.22f, 0.45f, _e2378));
                                                }
                                            }
                                        }
                                    }
                                }
                                let _e2381 = flags;
                                if ((_e2381 & kFlagLampEmissive) != 0u) {
                                    {
                                        let _e2385 = base;
                                        let _e2387 = base;
                                        let _e2389 = base;
                                        peak = max(_e2385.x, max(_e2387.y, _e2389.z));
                                        let _e2398 = peak;
                                        lens_detail = mix(0.65f, 1.3f, smoothstep(0.02f, 0.6f, _e2398));
                                        let _e2404 = nv;
                                        ang = (0.65f + (0.35f * pow(_e2404, 0.85f)));
                                        let _e2412 = frame;
                                        lamp_hdr_gain = mix(1.85f, 3.15f, clamp(_e2412.sky_color.w, 0f, 1f));
                                        let _e2420 = draw_tint;
                                        let _e2422 = lens_detail;
                                        let _e2424 = ang;
                                        if kLinearOut {
                                            let _e2426 = lamp_hdr_gain;
                                            local_102 = _e2426;
                                        } else {
                                            local_102 = 0.95f;
                                        }
                                        let _e2429 = local_102;
                                        let _e2431 = lamp_alive;
                                        emissive = ((((_e2420.xyz * _e2422) * _e2424) * _e2429) * _e2431);
                                    }
                                }
                            }
                        } else {
                            let _e2433 = kAllowOpaqueMats;
                            let _e2434 = klass;
                            let _e2436 = kAllowFullSpecial;
                            let _e2437 = klass;
                            if (_e2433 && ((_e2434 == kInterior) || (_e2436 && (_e2437 == kGauge)))) {
                                {
                                    let _e2442 = flags;
                                    let _e2446 = flags;
                                    let _e2451 = t1_;
                                    if ((((_e2442 & kFlagCutout) != 0u) && ((_e2446 & kFlagSlot1_) != 0u)) && (_e2451.w < 0.5f)) {
                                        discard;
                                    }
                                    let _e2456 = flags;
                                    if ((_e2456 & kFlagSlot1_) != 0u) {
                                        let _e2460 = t1_;
                                        local_103 = _e2460.xyz;
                                    } else {
                                        let _e2462 = t0_;
                                        local_103 = _e2462.xyz;
                                    }
                                    let _e2465 = local_103;
                                    base = _e2465;
                                    let _e2466 = frame;
                                    head_amt = clamp(_e2466.cockpit_mfd_ext.w, 0f, 1f);
                                    let _e2473 = frame;
                                    gauge_scale = clamp((_e2473.paint_shader_d.w / 3f), 0f, 3f);
                                    let _e2484 = frame;
                                    let _e2487 = frame;
                                    gauge_night_atten = mix(1f, 0.12f, clamp(max(_e2484.sky_color.w, _e2487.ground_color.w), 0f, 1f));
                                    let _e2496 = kAllowFullSpecial;
                                    let _e2497 = submat;
                                    if (_e2496 && (_e2497 == 15u)) {
                                        {
                                            let _e2505 = base;
                                            base = mix(vec3<f32>(0.78f, 0.12f, 0.025f), _e2505, vec3(0.25f));
                                            let _e2509 = flags;
                                            if ((_e2509 & kFlagLampEmissive) != 0u) {
                                                let _e2513 = draw_tint;
                                                let _e2515 = draw_tint;
                                                let _e2517 = draw_tint;
                                                local_104 = (max(_e2513.x, max(_e2515.y, _e2517.z)) * 0.35f);
                                            } else {
                                                let _e2523 = head_amt;
                                                let _e2524 = gauge_scale;
                                                local_104 = (_e2523 * _e2524);
                                            }
                                            let _e2527 = local_104;
                                            needle_emit = _e2527;
                                            let _e2533 = needle_emit;
                                            if kLinearOut {
                                                local_105 = 0.85f;
                                            } else {
                                                local_105 = 0.65f;
                                            }
                                            let _e2538 = local_105;
                                            let _e2540 = gauge_night_atten;
                                            emissive = (((vec3<f32>(0.95f, 0.18f, 0.04f) * _e2533) * _e2538) * _e2540);
                                            gloss = 0.35f;
                                        }
                                    } else {
                                        let _e2543 = kAllowFullSpecial;
                                        let _e2544 = submat;
                                        if (_e2543 && (_e2544 == 16u)) {
                                            {
                                                let _e2548 = draw;
                                                let _e2553 = draw;
                                                if ((_e2548.uv1_.y > 0.01f) && (_e2553.uv1_.w > 0.01f)) {
                                                    let _e2559 = v_local_pos_1;
                                                    let _e2561 = draw;
                                                    let _e2565 = draw;
                                                    local_106 = clamp(((_e2559.xy - _e2561.uv1_.xz) * _e2565.uv1_.yw), vec2(0f), vec2(1f));
                                                } else {
                                                    let _e2574 = v_uv0_1;
                                                    local_106 = clamp(_e2574, vec2(0f), vec2(1f));
                                                }
                                                let _e2581 = local_106;
                                                muv_2 = _e2581;
                                                let _e2583 = muv_2;
                                                let _e2584 = eval_cockpit_mfd(_e2583);
                                                mfd_lit = _e2584;
                                                let _e2590 = mfd_lit;
                                                base = (vec3<f32>(0.015f, 0.022f, 0.032f) + (_e2590 * 0.15f));
                                                if kLinearOut {
                                                    local_107 = 0.72f;
                                                } else {
                                                    local_107 = 0.65f;
                                                }
                                                let _e2597 = local_107;
                                                let _e2598 = gauge_night_atten;
                                                mfd_gain = (_e2597 * _e2598);
                                                let _e2601 = mfd_lit;
                                                let _e2602 = mfd_gain;
                                                emissive = (_e2601 * _e2602);
                                                gloss = 0.88f;
                                                reflectivity = 0.06f;
                                            }
                                        } else {
                                            let _e2606 = kAllowFullSpecial;
                                            let _e2607 = submat;
                                            if (_e2606 && (_e2607 == 17u)) {
                                                {
                                                    let _e2611 = flags;
                                                    if ((_e2611 & kFlagNoSlot0_) == 0u) {
                                                        let _e2615 = t0_;
                                                        local_108 = (_e2615.xyz * 0.35f);
                                                    } else {
                                                        local_108 = vec3<f32>(0.015f, 0.016f, 0.018f);
                                                    }
                                                    let _e2624 = local_108;
                                                    dial_bg = _e2624;
                                                    let _e2626 = flags;
                                                    if ((_e2626 & kFlagSlot1_) != 0u) {
                                                        let _e2630 = t1_;
                                                        local_109 = _e2630.xyz;
                                                    } else {
                                                        local_109 = vec3(0f);
                                                    }
                                                    let _e2635 = local_109;
                                                    mark = _e2635;
                                                    let _e2637 = dial_bg;
                                                    let _e2638 = mark;
                                                    base = max(_e2637, (_e2638 * 0.58f));
                                                    let _e2642 = flags;
                                                    if ((_e2642 & kFlagLampEmissive) != 0u) {
                                                        let _e2646 = draw_tint;
                                                        let _e2648 = draw_tint;
                                                        let _e2650 = draw_tint;
                                                        local_110 = (max(_e2646.x, max(_e2648.y, _e2650.z)) * 0.38f);
                                                    } else {
                                                        let _e2656 = head_amt;
                                                        let _e2657 = gauge_scale;
                                                        local_110 = (_e2656 * _e2657);
                                                    }
                                                    let _e2660 = local_110;
                                                    dial_emit = _e2660;
                                                    let _e2662 = mark;
                                                    let _e2663 = dial_emit;
                                                    if kLinearOut {
                                                        local_111 = 1.15f;
                                                    } else {
                                                        local_111 = 0.9f;
                                                    }
                                                    let _e2668 = local_111;
                                                    let _e2670 = gauge_night_atten;
                                                    emissive = (((_e2662 * _e2663) * _e2668) * _e2670);
                                                    gloss = 0.32f;
                                                }
                                            } else {
                                                let _e2673 = kAllowFullSpecial;
                                                let _e2675 = klass;
                                                if (!(_e2673) || (_e2675 == kInterior)) {
                                                    {
                                                        let _e2678 = flags;
                                                        if ((_e2678 & kFlagSlot1_) != 0u) {
                                                            {
                                                                let _e2682 = t1_;
                                                                let _e2684 = draw_tint;
                                                                base = (_e2682.xyz * _e2684.xyz);
                                                            }
                                                        } else {
                                                            {
                                                                let _e2687 = submat;
                                                                if (_e2687 == 5u) {
                                                                    local_112 = vec3<f32>(0.24f, 0.25f, 0.27f);
                                                                } else {
                                                                    local_112 = vec3<f32>(0.045f, 0.048f, 0.052f);
                                                                }
                                                                let _e2699 = local_112;
                                                                fallback_col = _e2699;
                                                                let _e2701 = fallback_col;
                                                                let _e2702 = draw_tint;
                                                                base = (_e2701 * _e2702.xyz);
                                                            }
                                                        }
                                                        let _e2705 = submat;
                                                        if (_e2705 == 5u) {
                                                            {
                                                                metal = 0.35f;
                                                                gloss = 0.4f;
                                                                reflectivity = 0.08f;
                                                            }
                                                        } else {
                                                            let _e2711 = submat;
                                                            if (_e2711 == 19u) {
                                                                {
                                                                    gloss = 0.62f;
                                                                    reflectivity = 0.05f;
                                                                }
                                                            } else {
                                                                let _e2716 = submat;
                                                                if (_e2716 == 23u) {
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
                                                        let _e2723 = flags;
                                                        if ((_e2723 & kFlagSlot1_) != 0u) {
                                                            {
                                                                let _e2729 = t1_;
                                                                surround_a = smoothstep(0.15f, 0.55f, _e2729.w);
                                                                let _e2735 = t1_;
                                                                let _e2737 = t1_;
                                                                let _e2745 = t1_;
                                                                let _e2751 = t1_;
                                                                mint_excess = ((smoothstep(0.04f, 0.16f, (_e2735.y - (_e2737.x * 1.08f))) * smoothstep(0.12f, 0.26f, _e2745.y)) * smoothstep(0.08f, 0.22f, _e2751.z));
                                                                let _e2756 = surround_a;
                                                                let _e2758 = mint_excess;
                                                                keep_dial = (_e2756 * (1f - (_e2758 * 0.94f)));
                                                                let _e2768 = base;
                                                                let _e2769 = keep_dial;
                                                                base = mix(vec3<f32>(0.01f, 0.012f, 0.014f), _e2768, vec3(_e2769));
                                                                let _e2772 = flags;
                                                                if ((_e2772 & kFlagLampEmissive) != 0u) {
                                                                    {
                                                                        let _e2776 = base;
                                                                        let _e2777 = draw_tint;
                                                                        let _e2780 = keep_dial;
                                                                        let _e2782 = gauge_night_atten;
                                                                        emissive = (((_e2776 * _e2777.xyz) * _e2780) * _e2782);
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            let _e2784 = flags;
                                                            if ((_e2784 & kFlagLampEmissive) != 0u) {
                                                                {
                                                                    let _e2788 = base;
                                                                    let _e2789 = draw_tint;
                                                                    let _e2792 = gauge_night_atten;
                                                                    emissive = ((_e2788 * _e2789.xyz) * _e2792);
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
                                let _e2795 = kAllowOpaqueMats;
                                let _e2796 = klass;
                                if (_e2795 && (_e2796 == kTyre)) {
                                    {
                                        let _e2799 = flags;
                                        if ((_e2799 & kFlagSlot1_) != 0u) {
                                            let _e2803 = t1_;
                                            local_113 = _e2803.xyz;
                                        } else {
                                            local_113 = vec3(0.035f);
                                        }
                                        let _e2808 = local_113;
                                        base = _e2808;
                                        let _e2811 = kIsInstPass;
                                        let _e2813 = flags;
                                        if (!(_e2811) && ((_e2813 & kFlagInstanced) == 0u)) {
                                            {
                                                let _e2818 = frame;
                                                tyre_dirt_amt = _e2818.damage_dirt.y;
                                            }
                                        } else {
                                            let _e2821 = kIsInstPass;
                                            let _e2822 = flags;
                                            if (_e2821 || ((_e2822 & kFlagInstanced) != 0u)) {
                                                {
                                                    let _e2827 = v_instance_1;
                                                    let _e2829 = global.car_instances[_e2827];
                                                    td_bits = u32(round(max(_e2829.pad.w, 0f)));
                                                    let _e2837 = td_bits;
                                                    tyre_dirt_amt = (f32(((_e2837 >> 8u) & 255u)) * 0.003921569f);
                                                }
                                            }
                                        }
                                        let _e2847 = tyre_dirt_amt;
                                        if (_e2847 > 0.01f) {
                                            {
                                                let _e2850 = kIsPlayerDrive;
                                                let _e2851 = kIsInstPass;
                                                if (_e2850 || _e2851) {
                                                    let _e2855 = v_local_pos_1;
                                                    let _e2859 = v_local_pos_1;
                                                    let _e2866 = v_local_pos_1;
                                                    local_114 = (0.5f + ((0.5f * sin(((_e2855.y * 34f) + (_e2859.z * 29f)))) * cos((_e2866.x * 23f))));
                                                } else {
                                                    let _e2873 = v_local_pos_1;
                                                    let _e2877 = v_local_pos_1;
                                                    let _e2881 = v_local_pos_1;
                                                    let _e2888 = fbm(((_e2873.yz * 18f) + vec2<f32>((_e2877.x * 14f), (-(_e2881.x) * 11f))));
                                                    local_114 = _e2888;
                                                }
                                                let _e2890 = local_114;
                                                mud_n = _e2890;
                                                let _e2892 = tyre_dirt_amt;
                                                let _e2895 = mud_n;
                                                mud = clamp((_e2892 * (0.55f + (0.65f * _e2895))), 0f, 0.88f);
                                                let _e2903 = base;
                                                let _e2908 = mud;
                                                base = mix(_e2903, vec3<f32>(0.16f, 0.11f, 0.065f), vec3(_e2908));
                                            }
                                        }
                                        reflectivity = 0.035f;
                                        gloss = 0.18f;
                                    }
                                } else {
                                    let _e2913 = kAllowOpaqueMats;
                                    let _e2914 = kIsGlassBlend;
                                    let _e2916 = klass;
                                    if ((_e2913 || _e2914) && (_e2916 == kRim)) {
                                        {
                                            let _e2919 = submat;
                                            if (_e2919 == 1u) {
                                                local_119 = vec3<f32>(0.76f, 0.78f, 0.82f);
                                            } else {
                                                let _e2926 = submat;
                                                if (_e2926 == 2u) {
                                                    local_118 = vec3<f32>(0.055f, 0.06f, 0.065f);
                                                } else {
                                                    let _e2933 = submat;
                                                    let _e2936 = submat;
                                                    if ((_e2933 == 3u) || (_e2936 == 13u)) {
                                                        local_117 = vec3<f32>(0.36f, 0.37f, 0.39f);
                                                    } else {
                                                        let _e2944 = submat;
                                                        if (_e2944 == 14u) {
                                                            local_116 = vec3<f32>(0.14f, 0.145f, 0.155f);
                                                        } else {
                                                            let _e2951 = submat;
                                                            if (_e2951 == 4u) {
                                                                local_115 = vec3<f32>(0.46f, 0.48f, 0.52f);
                                                            } else {
                                                                local_115 = vec3<f32>(0.56f, 0.58f, 0.62f);
                                                            }
                                                            let _e2963 = local_115;
                                                            local_116 = _e2963;
                                                        }
                                                        let _e2965 = local_116;
                                                        local_117 = _e2965;
                                                    }
                                                    let _e2967 = local_117;
                                                    local_118 = _e2967;
                                                }
                                                let _e2969 = local_118;
                                                local_119 = _e2969;
                                            }
                                            let _e2971 = local_119;
                                            rim_default = _e2971;
                                            let _e2973 = kIsInstPass;
                                            let _e2975 = frame;
                                            let _e2981 = flags;
                                            if ((!(_e2973) && (_e2975.rim_shader.w > 0.5f)) && ((_e2981 & kFlagInstanced) == 0u)) {
                                                let _e2986 = frame;
                                                local_120 = _e2986.rim_tint_dirt.xyz;
                                            } else {
                                                local_120 = vec3(1f);
                                            }
                                            let _e2992 = local_120;
                                            rim_xml_tint = _e2992;
                                            let _e2994 = submat;
                                            let _e2997 = submat;
                                            let _e3001 = submat;
                                            let _e3005 = submat;
                                            is_brake_or_hub = ((((_e2994 == 3u) || (_e2997 == 4u)) || (_e3001 == 13u)) || (_e3005 == 14u));
                                            let _e3010 = is_brake_or_hub;
                                            let _e3012 = submat;
                                            let _e3016 = flags;
                                            is_rim_painted = ((!(_e3010) && (_e3012 != 2u)) && ((_e3016 & kFlagRimPaint) != 0u));
                                            let _e3022 = is_rim_painted;
                                            if _e3022 {
                                                let _e3023 = draw_tint;
                                                let _e3025 = rim_xml_tint;
                                                local_121 = (_e3023.xyz * _e3025);
                                            } else {
                                                let _e3027 = rim_default;
                                                local_121 = _e3027;
                                            }
                                            let _e3029 = local_121;
                                            rim_paint = _e3029;
                                            let _e3031 = draw;
                                            wblur = clamp(_e3031.params.w, 0f, 1f);
                                            let _e3038 = flags;
                                            if ((_e3038 & kFlagBlurRim) != 0u) {
                                                {
                                                    let _e3044 = wblur;
                                                    let _e3046 = draw_tint;
                                                    blur_vis = (smoothstep(0.05f, 0.55f, _e3044) * clamp(_e3046.w, 0f, 1f));
                                                    let _e3053 = blur_vis;
                                                    if (_e3053 <= 0.004f) {
                                                        discard;
                                                    }
                                                    let _e3056 = flags;
                                                    if ((_e3056 & kFlagSlot1_) != 0u) {
                                                        let _e3060 = t1_;
                                                        local_122 = _e3060;
                                                    } else {
                                                        let _e3061 = t0_;
                                                        local_122 = _e3061;
                                                    }
                                                    let _e3063 = local_122;
                                                    btex = _e3063;
                                                    let _e3065 = is_rim_painted;
                                                    if _e3065 {
                                                        {
                                                            let _e3066 = btex;
                                                            bluma = clamp(((dot(_e3066.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                            let _e3081 = rim_paint;
                                                            let _e3082 = bluma;
                                                            let _e3084 = btex;
                                                            let _e3086 = rim_xml_tint;
                                                            base = mix((_e3081 * _e3082), (_e3084.xyz * _e3086), vec3(0.15f));
                                                        }
                                                    } else {
                                                        {
                                                            let _e3091 = btex;
                                                            let _e3093 = rim_xml_tint;
                                                            base = (_e3091.xyz * _e3093);
                                                        }
                                                    }
                                                    let _e3095 = btex;
                                                    let _e3097 = blur_vis;
                                                    alpha_2 = clamp((_e3095.w * _e3097), 0f, 1f);
                                                    let _e3102 = alpha_2;
                                                    if (_e3102 <= 0.01f) {
                                                        discard;
                                                    }
                                                }
                                            } else {
                                                let _e3105 = kAllowOpaqueMats;
                                                let _e3106 = kIsGlassBlend;
                                                if (_e3105 || _e3106) {
                                                    {
                                                        let _e3108 = flags;
                                                        if ((_e3108 & kFlagNoSlot0_) == 0u) {
                                                            {
                                                                let _e3112 = is_brake_or_hub;
                                                                if _e3112 {
                                                                    {
                                                                        let _e3113 = rim_default;
                                                                        let _e3114 = t0_;
                                                                        let _e3116 = t0_;
                                                                        base = mix(_e3113, _e3114.xyz, vec3(_e3116.w));
                                                                    }
                                                                } else {
                                                                    let _e3120 = is_rim_painted;
                                                                    if _e3120 {
                                                                        {
                                                                            let _e3121 = t0_;
                                                                            luma_ao = clamp(((dot(_e3121.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                            let _e3136 = rim_paint;
                                                                            let _e3137 = luma_ao;
                                                                            let _e3139 = t0_;
                                                                            let _e3141 = t0_;
                                                                            base = mix((_e3136 * _e3137), _e3139.xyz, vec3(_e3141.w));
                                                                        }
                                                                    } else {
                                                                        {
                                                                            let _e3145 = t0_;
                                                                            let _e3147 = rim_xml_tint;
                                                                            base = (_e3145.xyz * _e3147);
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        } else {
                                                            {
                                                                let _e3149 = rim_paint;
                                                                base = _e3149;
                                                            }
                                                        }
                                                        let _e3150 = kIsGlassBlend;
                                                        let _e3151 = flags;
                                                        let _e3156 = wblur;
                                                        if ((_e3150 && ((_e3151 & kFlagHasBlurMesh) != 0u)) && (_e3156 > 0.35f)) {
                                                            {
                                                                let _e3163 = wblur;
                                                                alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e3163)), 0f, 1f);
                                                                is_fading_spoke = true;
                                                            }
                                                        }
                                                        let _e3170 = kAllowOpaqueMats;
                                                        let _e3173 = kIsInstPass;
                                                        let _e3176 = flags;
                                                        let _e3181 = wblur;
                                                        let _e3185 = flags;
                                                        if (((((_e3170 && !(kMobileFast)) && !(_e3173)) && ((_e3176 & kFlagHasBlurMesh) == 0u)) && (_e3181 > 0.01f)) && ((_e3185 & kFlagNoSlot0_) == 0u)) {
                                                            {
                                                                let _e3190 = v_uv0_1;
                                                                duv_1 = (_e3190 - vec2(0.5f));
                                                                let _e3195 = base;
                                                                acc = _e3195;
                                                                let _e3197 = wblur;
                                                                span = (_e3197 * 0.52f);
                                                                loop {
                                                                    let _e3204 = k_1;
                                                                    if !((_e3204 <= 3i)) {
                                                                        break;
                                                                    }
                                                                    {
                                                                        let _e3211 = k_1;
                                                                        if (_e3211 == 0i) {
                                                                            continue;
                                                                        }
                                                                        let _e3214 = k_1;
                                                                        let _e3216 = span;
                                                                        a_3 = (f32(_e3214) * (_e3216 / 3f));
                                                                        let _e3221 = a_3;
                                                                        ca = cos(_e3221);
                                                                        let _e3224 = a_3;
                                                                        sa = sin(_e3224);
                                                                        let _e3229 = ca;
                                                                        let _e3230 = duv_1;
                                                                        let _e3233 = sa;
                                                                        let _e3234 = duv_1;
                                                                        let _e3238 = sa;
                                                                        let _e3239 = duv_1;
                                                                        let _e3242 = ca;
                                                                        let _e3243 = duv_1;
                                                                        ruv = (vec2(0.5f) + vec2<f32>(((_e3229 * _e3230.x) - (_e3233 * _e3234.y)), ((_e3238 * _e3239.x) + (_e3242 * _e3243.y))));
                                                                        let _e3250 = ruv;
                                                                        let _e3251 = textureSample(slot0_tex, slot0_smp, _e3250);
                                                                        s0_1 = _e3251;
                                                                        let _e3253 = is_brake_or_hub;
                                                                        if _e3253 {
                                                                            {
                                                                                let _e3254 = acc;
                                                                                let _e3255 = rim_default;
                                                                                let _e3256 = s0_1;
                                                                                let _e3258 = s0_1;
                                                                                acc = (_e3254 + mix(_e3255, _e3256.xyz, vec3(_e3258.w)));
                                                                            }
                                                                        } else {
                                                                            let _e3263 = is_rim_painted;
                                                                            if _e3263 {
                                                                                {
                                                                                    let _e3264 = s0_1;
                                                                                    sluma = clamp(((dot(_e3264.xyz, vec3<f32>(0.2126f, 0.7152f, 0.0722f)) * 1.45f) + 0.12f), 0.2f, 1.15f);
                                                                                    let _e3279 = acc;
                                                                                    let _e3280 = rim_paint;
                                                                                    let _e3281 = sluma;
                                                                                    let _e3283 = s0_1;
                                                                                    let _e3285 = s0_1;
                                                                                    acc = (_e3279 + mix((_e3280 * _e3281), _e3283.xyz, vec3(_e3285.w)));
                                                                                }
                                                                            } else {
                                                                                {
                                                                                    let _e3290 = acc;
                                                                                    let _e3291 = s0_1;
                                                                                    let _e3293 = rim_xml_tint;
                                                                                    acc = (_e3290 + (_e3291.xyz * _e3293));
                                                                                }
                                                                            }
                                                                        }
                                                                    }
                                                                    continuing {
                                                                        let _e3208 = k_1;
                                                                        k_1 = (_e3208 + 1i);
                                                                    }
                                                                }
                                                                let _e3296 = base;
                                                                let _e3297 = acc;
                                                                let _e3301 = wblur;
                                                                base = mix(_e3296, (_e3297 / vec3(7f)), vec3((_e3301 * 0.92f)));
                                                                let _e3306 = base;
                                                                let _e3307 = base;
                                                                let _e3316 = wblur;
                                                                base = mix(_e3306, (vec3(dot(_e3307, vec3<f32>(0.3f, 0.59f, 0.11f))) * 1.08f), vec3((_e3316 * 0.22f)));
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                            let _e3321 = submat;
                                            if (_e3321 == 1u) {
                                                {
                                                    metal = 0.94f;
                                                    gloss = 0.96f;
                                                    reflectivity = 0.72f;
                                                }
                                            } else {
                                                let _e3327 = submat;
                                                if (_e3327 == 2u) {
                                                    {
                                                        metal = 0.2f;
                                                        gloss = 0.28f;
                                                        reflectivity = 0.04f;
                                                    }
                                                } else {
                                                    let _e3333 = submat;
                                                    let _e3336 = submat;
                                                    if ((_e3333 == 3u) || (_e3336 == 13u)) {
                                                        {
                                                            metal = 0.65f;
                                                            gloss = 0.52f;
                                                            reflectivity = 0.24f;
                                                        }
                                                    } else {
                                                        let _e3343 = submat;
                                                        if (_e3343 == 14u) {
                                                            {
                                                                metal = 0.35f;
                                                                gloss = 0.24f;
                                                                reflectivity = 0.06f;
                                                            }
                                                        } else {
                                                            let _e3349 = submat;
                                                            if (_e3349 == 4u) {
                                                                {
                                                                    metal = 0.72f;
                                                                    gloss = 0.7f;
                                                                    reflectivity = 0.35f;
                                                                }
                                                            } else {
                                                                {
                                                                    let _e3357 = wblur;
                                                                    gloss = mix(0.8f, 0.9f, _e3357);
                                                                    metal = 0.66f;
                                                                    let _e3360 = kIsInstPass;
                                                                    let _e3362 = frame;
                                                                    let _e3368 = flags;
                                                                    if ((!(_e3360) && (_e3362.rim_shader.w > 0.5f)) && ((_e3368 & kFlagInstanced) == 0u)) {
                                                                        let _e3374 = frame;
                                                                        let _e3378 = frame;
                                                                        local_123 = clamp(((0.42f * _e3374.rim_shader.y) * _e3378.rim_shader.z), 0.08f, 0.9f);
                                                                    } else {
                                                                        local_123 = 0.42f;
                                                                    }
                                                                    let _e3387 = local_123;
                                                                    reflectivity = _e3387;
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    } else {
                                        let _e3388 = kAllowOpaqueMats;
                                        let _e3389 = kIsGlassBlend;
                                        let _e3391 = klass;
                                        if ((_e3388 || _e3389) && (_e3391 == kChrome)) {
                                            {
                                                let _e3394 = draw;
                                                wblur_1 = clamp(_e3394.params.w, 0f, 1f);
                                                let _e3401 = flags;
                                                let _e3405 = flags;
                                                if (((_e3401 & kFlagCutout) != 0u) && ((_e3405 & kFlagNoSlot0_) == 0u)) {
                                                    {
                                                        let _e3410 = t0_;
                                                        if (_e3410.w < 0.35f) {
                                                            discard;
                                                        }
                                                        let _e3414 = t0_;
                                                        alpha_2 = _e3414.w;
                                                    }
                                                }
                                                let _e3416 = flags;
                                                if ((_e3416 & kFlagBlurRim) != 0u) {
                                                    {
                                                        let _e3422 = wblur_1;
                                                        let _e3424 = draw_tint;
                                                        blur_vis_1 = (smoothstep(0.05f, 0.55f, _e3422) * clamp(_e3424.w, 0f, 1f));
                                                        let _e3431 = blur_vis_1;
                                                        if (_e3431 <= 0.004f) {
                                                            discard;
                                                        }
                                                        let _e3434 = flags;
                                                        if ((_e3434 & kFlagSlot1_) != 0u) {
                                                            let _e3438 = t1_;
                                                            local_124 = _e3438;
                                                        } else {
                                                            let _e3439 = t0_;
                                                            local_124 = _e3439;
                                                        }
                                                        let _e3441 = local_124;
                                                        btex_1 = _e3441;
                                                        let _e3447 = btex_1;
                                                        base = mix(vec3<f32>(0.76f, 0.78f, 0.82f), _e3447.xyz, vec3(0.75f));
                                                        let _e3452 = btex_1;
                                                        let _e3454 = blur_vis_1;
                                                        alpha_2 = clamp((_e3452.w * _e3454), 0f, 1f);
                                                        let _e3459 = alpha_2;
                                                        if (_e3459 <= 0.01f) {
                                                            discard;
                                                        }
                                                    }
                                                } else {
                                                    let _e3462 = kAllowOpaqueMats;
                                                    let _e3463 = kIsGlassBlend;
                                                    if (_e3462 || _e3463) {
                                                        {
                                                            let _e3465 = kIsGlassBlend;
                                                            let _e3466 = flags;
                                                            let _e3471 = wblur_1;
                                                            if ((_e3465 && ((_e3466 & kFlagHasBlurMesh) != 0u)) && (_e3471 > 0.35f)) {
                                                                {
                                                                    let _e3478 = wblur_1;
                                                                    alpha_2 = clamp((1f - smoothstep(0.35f, 0.85f, _e3478)), 0f, 1f);
                                                                    is_fading_spoke = true;
                                                                }
                                                            }
                                                            let _e3485 = kAllowOpaqueMats;
                                                            let _e3488 = kIsInstPass;
                                                            let _e3491 = flags;
                                                            let _e3496 = wblur_1;
                                                            let _e3500 = flags;
                                                            if (((((_e3485 && !(kMobileFast)) && !(_e3488)) && ((_e3491 & kFlagHasBlurMesh) == 0u)) && (_e3496 > 0.01f)) && ((_e3500 & kFlagNoSlot0_) == 0u)) {
                                                                {
                                                                    let _e3505 = v_uv0_1;
                                                                    duv_2 = (_e3505 - vec2(0.5f));
                                                                    let _e3510 = t0_;
                                                                    acc_1 = _e3510.xyz;
                                                                    let _e3513 = wblur_1;
                                                                    span_1 = (_e3513 * 0.52f);
                                                                    loop {
                                                                        let _e3520 = k_2;
                                                                        if !((_e3520 <= 3i)) {
                                                                            break;
                                                                        }
                                                                        {
                                                                            let _e3527 = k_2;
                                                                            if (_e3527 == 0i) {
                                                                                continue;
                                                                            }
                                                                            let _e3530 = k_2;
                                                                            let _e3532 = span_1;
                                                                            a_4 = (f32(_e3530) * (_e3532 / 3f));
                                                                            let _e3537 = a_4;
                                                                            ca_1 = cos(_e3537);
                                                                            let _e3540 = a_4;
                                                                            sa_1 = sin(_e3540);
                                                                            let _e3545 = ca_1;
                                                                            let _e3546 = duv_2;
                                                                            let _e3549 = sa_1;
                                                                            let _e3550 = duv_2;
                                                                            let _e3554 = sa_1;
                                                                            let _e3555 = duv_2;
                                                                            let _e3558 = ca_1;
                                                                            let _e3559 = duv_2;
                                                                            ruv_1 = (vec2(0.5f) + vec2<f32>(((_e3545 * _e3546.x) - (_e3549 * _e3550.y)), ((_e3554 * _e3555.x) + (_e3558 * _e3559.y))));
                                                                            let _e3566 = acc_1;
                                                                            let _e3567 = ruv_1;
                                                                            let _e3568 = textureSample(slot0_tex, slot0_smp, _e3567);
                                                                            acc_1 = (_e3566 + _e3568.xyz);
                                                                        }
                                                                        continuing {
                                                                            let _e3524 = k_2;
                                                                            k_2 = (_e3524 + 1i);
                                                                        }
                                                                    }
                                                                    let _e3571 = base;
                                                                    let _e3572 = acc_1;
                                                                    let _e3576 = wblur_1;
                                                                    base = mix(_e3571, (_e3572 / vec3(7f)), vec3((_e3576 * 0.88f)));
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                                let _e3581 = submat;
                                                if (_e3581 == 24u) {
                                                    {
                                                        let _e3584 = flags;
                                                        if ((_e3584 & kFlagSlot1_) != 0u) {
                                                            let _e3588 = t1_;
                                                            local_125 = (_e3588.xyz * 0.55f);
                                                        } else {
                                                            local_125 = vec3<f32>(0.32f, 0.33f, 0.35f);
                                                        }
                                                        let _e3597 = local_125;
                                                        base = _e3597;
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
                                            let _e3604 = kAllowOpaqueMats;
                                            let _e3605 = klass;
                                            if (_e3604 && (_e3605 == kWorld)) {
                                                {
                                                    let _e3608 = draw_tint;
                                                    base = _e3608.xyz;
                                                    reflectivity = 0.02f;
                                                    gloss = 0.05f;
                                                }
                                            } else {
                                                let _e3612 = kAllowOpaqueMats;
                                                let _e3613 = klass;
                                                if (_e3612 && (_e3613 == kCarbon)) {
                                                    {
                                                        let _e3616 = flags;
                                                        if ((_e3616 & kFlagSlot1_) != 0u) {
                                                            let _e3620 = t1_;
                                                            local_126 = _e3620.w;
                                                        } else {
                                                            local_126 = 0.5f;
                                                        }
                                                        let _e3624 = local_126;
                                                        cf_weave = _e3624;
                                                        let _e3630 = cf_weave;
                                                        base = mix(vec3(0.015f), vec3(0.055f), vec3(_e3630));
                                                        is_clearcoat = true;
                                                        coat_uses_smooth_normal = true;
                                                        let _e3635 = submat;
                                                        if (_e3635 == 25u) {
                                                            local_127 = 0.05f;
                                                        } else {
                                                            local_127 = 0.12f;
                                                        }
                                                        let _e3641 = local_127;
                                                        paint_metallic = _e3641;
                                                        paint_scale = 1f;
                                                        let _e3643 = submat;
                                                        if (_e3643 == 25u) {
                                                            local_128 = 0.03f;
                                                        } else {
                                                            local_128 = 0.06f;
                                                        }
                                                        let _e3649 = local_128;
                                                        reflectivity = _e3649;
                                                        let _e3650 = submat;
                                                        if (_e3650 == 25u) {
                                                            local_129 = 0.65f;
                                                        } else {
                                                            local_129 = 0.9f;
                                                        }
                                                        let _e3656 = local_129;
                                                        gloss = _e3656;
                                                    }
                                                } else {
                                                    let _e3657 = kAllowOpaqueMats;
                                                    let _e3658 = klass;
                                                    if (_e3657 && (_e3658 == kOpaque)) {
                                                        {
                                                            let _e3661 = flags;
                                                            let _e3665 = flags;
                                                            let _e3670 = flags;
                                                            if ((((_e3661 & kFlagCutout) != 0u) && ((_e3665 & kFlagGrille) == 0u)) && ((_e3670 & kFlagNoSlot0_) == 0u)) {
                                                                {
                                                                    let _e3675 = t0_;
                                                                    if (_e3675.w < 0.35f) {
                                                                        discard;
                                                                    }
                                                                    let _e3679 = t0_;
                                                                    alpha_2 = _e3679.w;
                                                                }
                                                            }
                                                            let _e3681 = flags;
                                                            if ((_e3681 & kFlagGrille) != 0u) {
                                                                {
                                                                    gloss = 0.25f;
                                                                    reflectivity = 0.04f;
                                                                }
                                                            } else {
                                                                let _e3687 = flags;
                                                                if ((_e3687 & kFlagFlat) != 0u) {
                                                                    {
                                                                        gloss = 0.15f;
                                                                        reflectivity = 0.03f;
                                                                    }
                                                                } else {
                                                                    let _e3693 = submat;
                                                                    if (_e3693 == 26u) {
                                                                        {
                                                                            let _e3696 = flags;
                                                                            if ((_e3696 & kFlagNoSlot0_) == 0u) {
                                                                                let _e3700 = t0_;
                                                                                local_130 = _e3700.xyz;
                                                                            } else {
                                                                                local_130 = vec3(0.75f);
                                                                            }
                                                                            let _e3705 = local_130;
                                                                            base = _e3705;
                                                                            metal = 0.82f;
                                                                            gloss = 0.9f;
                                                                            reflectivity = 0.65f;
                                                                            diffuse_scale = 0.3f;
                                                                        }
                                                                    } else {
                                                                        let _e3710 = submat;
                                                                        if (_e3710 == 27u) {
                                                                            {
                                                                                let _e3713 = flags;
                                                                                if ((_e3713 & kFlagNoSlot0_) == 0u) {
                                                                                    let _e3717 = t0_;
                                                                                    local_131 = _e3717.xyz;
                                                                                } else {
                                                                                    local_131 = vec3(0.4f);
                                                                                }
                                                                                let _e3722 = local_131;
                                                                                base = (_e3722 * 0.3f);
                                                                                metal = 0.45f;
                                                                                gloss = 0.5f;
                                                                                reflectivity = 0.12f;
                                                                            }
                                                                        } else {
                                                                            let _e3728 = submat;
                                                                            if (_e3728 == 28u) {
                                                                                {
                                                                                    let _e3731 = flags;
                                                                                    if ((_e3731 & kFlagNoSlot0_) != 0u) {
                                                                                        base = vec3<f32>(0.045f, 0.047f, 0.05f);
                                                                                    } else {
                                                                                        let _e3741 = t0_;
                                                                                        let _e3743 = t0_;
                                                                                        let _e3747 = draw;
                                                                                        base = (mix(vec3(0f), _e3741.xyz, vec3(_e3743.w)) * _e3747.tint.xyz);
                                                                                    }
                                                                                    gloss = 0.18f;
                                                                                    reflectivity = 0.03f;
                                                                                }
                                                                            } else {
                                                                                let _e3753 = submat;
                                                                                if (_e3753 == 29u) {
                                                                                    {
                                                                                        let _e3756 = flags;
                                                                                        if ((_e3756 & kFlagNoSlot0_) == 0u) {
                                                                                            let _e3762 = t0_;
                                                                                            local_132 = mix(vec3(0.45f), clamp(_e3762.xyz, vec3(0f), vec3(1f)), vec3(0.55f));
                                                                                        } else {
                                                                                            local_132 = vec3(1f);
                                                                                        }
                                                                                        let _e3775 = local_132;
                                                                                        ao_r = _e3775;
                                                                                        let _e3781 = ao_r;
                                                                                        base = (vec3<f32>(0.55f, 0.02f, 0.02f) * _e3781);
                                                                                        gloss = 0.62f;
                                                                                        reflectivity = 0.045f;
                                                                                    }
                                                                                } else {
                                                                                    let _e3785 = submat;
                                                                                    if (_e3785 == 18u) {
                                                                                        {
                                                                                            let _e3788 = flags;
                                                                                            if ((_e3788 & kFlagNoSlot0_) == 0u) {
                                                                                                let _e3794 = t0_;
                                                                                                local_133 = mix(vec3(0.35f), clamp(_e3794.xyz, vec3(0f), vec3(1f)), vec3(0.65f));
                                                                                            } else {
                                                                                                local_133 = vec3(1f);
                                                                                            }
                                                                                            let _e3807 = local_133;
                                                                                            ao = _e3807;
                                                                                            let _e3809 = flags;
                                                                                            if ((_e3809 & kFlagSlot1_) != 0u) {
                                                                                                let _e3817 = t1_;
                                                                                                local_134 = mix(vec3<f32>(0.028f, 0.03f, 0.033f), (_e3817.xyz * 0.35f), vec3(0.7f));
                                                                                            } else {
                                                                                                local_134 = vec3<f32>(0.028f, 0.03f, 0.033f);
                                                                                            }
                                                                                            let _e3829 = local_134;
                                                                                            uc = _e3829;
                                                                                            let _e3831 = uc;
                                                                                            let _e3832 = ao;
                                                                                            base = (_e3831 * _e3832);
                                                                                            gloss = 0.1f;
                                                                                            reflectivity = 0.02f;
                                                                                        }
                                                                                    } else {
                                                                                        let _e3836 = flags;
                                                                                        if ((_e3836 & kFlagNoSlot0_) != 0u) {
                                                                                            {
                                                                                                base = vec3<f32>(0.04f, 0.042f, 0.046f);
                                                                                                gloss = 0.15f;
                                                                                                reflectivity = 0.025f;
                                                                                            }
                                                                                        } else {
                                                                                            let _e3846 = t0_;
                                                                                            let _e3850 = n_geom;
                                                                                            if ((_e3846.w < 0.1f) && (_e3850.y < -0.45f)) {
                                                                                                {
                                                                                                    let _e3862 = t0_;
                                                                                                    base = (vec3<f32>(0.03f, 0.032f, 0.035f) * mix(vec3(0.4f), clamp(_e3862.xyz, vec3(0f), vec3(1f)), vec3(0.6f)));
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
            let _e3875 = kAllowOpaqueMats;
            let _e3878 = kIsInstPass;
            let _e3882 = klass;
            let _e3884 = klass;
            let _e3887 = klass;
            let _e3890 = klass;
            let _e3893 = klass;
            let _e3895 = flags;
            if (((_e3875 && !(kCarClean)) && !((kMobileFast && _e3878))) && (((((_e3882 == kPaint) || (_e3884 == kOpaque)) || (_e3887 == kCarbon)) || (_e3890 == kRim)) || ((_e3893 == kLamp) && ((_e3895 & kFlagDamageMap) != 0u)))) {
                {
                    let _e3902 = kIsInstPass;
                    let _e3903 = flags;
                    inst_dd = (_e3902 || ((_e3903 & kFlagInstanced) != 0u));
                    let _e3909 = frame;
                    dmg_zones_v = _e3909.damage_zones;
                    let _e3912 = frame;
                    dmg_scratch_v = _e3912.damage_dirt.w;
                    let _e3916 = frame;
                    body_dirt_v = _e3916.damage_dirt.x;
                    let _e3920 = inst_dd;
                    if _e3920 {
                        {
                            let _e3921 = v_instance_1;
                            let _e3923 = global.car_instances[_e3921];
                            zbits = u32(round(max(_e3923.pad.y, 0f)));
                            let _e3931 = zbits;
                            let _e3935 = zbits;
                            let _e3941 = zbits;
                            let _e3947 = zbits;
                            dmg_zones_v = (vec4<f32>(f32((_e3931 & 63u)), f32(((_e3935 >> 6u) & 63u)), f32(((_e3941 >> 12u) & 63u)), f32(((_e3947 >> 18u) & 63u))) * 0.015873017f);
                            let _e3958 = v_instance_1;
                            let _e3960 = global.car_instances[_e3958];
                            dmg_scratch_v = clamp(_e3960.pad.z, 0f, 1f);
                            let _e3966 = v_instance_1;
                            let _e3968 = global.car_instances[_e3966];
                            dbits = u32(round(max(_e3968.pad.w, 0f)));
                            let _e3976 = dbits;
                            body_dirt_v = (f32((_e3976 & 255u)) * 0.003921569f);
                        }
                    }
                    let _e3986 = v_local_pos_1;
                    let _e3990 = dmg_zones_v;
                    z_front = (smoothstep(0.65f, 1.95f, -(_e3986.z)) * _e3990.x);
                    let _e3996 = v_local_pos_1;
                    let _e3999 = dmg_zones_v;
                    z_rear = (smoothstep(0.65f, 1.95f, _e3996.z) * _e3999.y);
                    let _e4005 = v_local_pos_1;
                    let _e4009 = dmg_zones_v;
                    x_left = (smoothstep(0.5f, 0.95f, -(_e4005.x)) * _e4009.z);
                    let _e4015 = v_local_pos_1;
                    let _e4018 = dmg_zones_v;
                    x_right = (smoothstep(0.5f, 0.95f, _e4015.x) * _e4018.w);
                    let _e4022 = z_front;
                    let _e4023 = z_rear;
                    let _e4025 = x_left;
                    let _e4026 = x_right;
                    local_dmg = clamp(max(max(_e4022, _e4023), max(_e4025, _e4026)), 0f, 1f);
                    let _e4033 = local_dmg;
                    let _e4036 = dmg_scratch_v;
                    if ((_e4033 > 0.02f) && (_e4036 > 0.01f)) {
                        {
                            let _e4040 = local_dmg;
                            let _e4041 = dmg_scratch_v;
                            dmg_amt = clamp((_e4040 * _e4041), 0f, 1f);
                            let _e4047 = kIsPlayerDrive;
                            let _e4049 = inst_dd;
                            if ((kMobileFast || _e4047) || _e4049) {
                                local_135 = 0.55f;
                            } else {
                                let _e4054 = v_local_pos_1;
                                let _e4058 = v_local_pos_1;
                                let _e4063 = v_local_pos_1;
                                let _e4068 = fbm(vec2<f32>(((_e4054.z * 7.5f) + (_e4058.x * 3f)), (_e4063.y * 22f)));
                                local_135 = smoothstep(0.48f, 0.84f, _e4068);
                            }
                            let _e4071 = local_135;
                            streak = _e4071;
                            let _e4080 = flags;
                            if ((_e4080 & kFlagDamageMap) != 0u) {
                                {
                                    let _e4084 = v_uv0_1;
                                    let _e4085 = textureSample(damage_map_tex, damage_map_smp, _e4084);
                                    dm = _e4085;
                                    let _e4087 = dm;
                                    let _e4089 = t0_;
                                    alpha_delta = clamp((_e4087.w - _e4089.w), 0f, 1f);
                                    let _e4098 = dm;
                                    let _e4100 = t0_;
                                    let _e4106 = t0_;
                                    let _e4108 = dm;
                                    opaque_delta = (smoothstep(0.08f, 0.35f, length((_e4098.xyz - _e4100.xyz))) * step(0.95f, min(_e4106.w, _e4108.w)));
                                    let _e4114 = alpha_delta;
                                    let _e4115 = opaque_delta;
                                    tex_dmg = max(_e4114, _e4115);
                                    let _e4118 = tex_dmg;
                                    let _e4121 = dmg_amt;
                                    let _e4126 = dmg_amt;
                                    scratch_mask = clamp(((_e4118 * smoothstep(0.02f, 0.55f, _e4121)) * (0.45f + (0.55f * _e4126))), 0f, 0.92f);
                                    let _e4133 = dm;
                                    dm_safe = min(_e4133.xyz, vec3(0.36f));
                                    let _e4149 = tex_dmg;
                                    bare_metal = mix(vec3<f32>(0.1f, 0.105f, 0.115f), vec3<f32>(0.28f, 0.3f, 0.33f), vec3(smoothstep(0.45f, 0.85f, _e4149)));
                                    let _e4154 = dm_safe;
                                    let _e4155 = bare_metal;
                                    let _e4158 = tex_dmg;
                                    dmg_col = mix(_e4154, _e4155, vec3((smoothstep(0.5f, 0.9f, _e4158) * 0.55f)));
                                }
                            } else {
                                {
                                    let _e4164 = v_uv0_1;
                                    let _e4167 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e4164 * 4f));
                                    dp_4 = _e4167.xyz;
                                    let _e4170 = streak;
                                    let _e4171 = dmg_amt;
                                    scratch_mask = clamp(((_e4170 * _e4171) * 0.65f), 0f, 0.65f);
                                    let _e4182 = dp_4;
                                    dmg_col = mix(vec3<f32>(0.12f, 0.125f, 0.135f), min(_e4182, vec3(0.28f)), vec3(0.35f));
                                }
                            }
                            let _e4189 = base;
                            let _e4190 = dmg_col;
                            let _e4191 = scratch_mask;
                            base = mix(_e4189, _e4190, vec3(_e4191));
                            let _e4194 = gloss;
                            let _e4196 = scratch_mask;
                            gloss = mix(_e4194, 0.14f, (_e4196 * 0.85f));
                            let _e4200 = metal;
                            let _e4204 = scratch_mask;
                            metal = mix(_e4200, 0.45f, smoothstep(0.5f, 0.88f, _e4204));
                            let _e4207 = coat_mask;
                            let _e4209 = scratch_mask;
                            coat_mask = (_e4207 * (1f - (_e4209 * 0.92f)));
                        }
                    }
                    let _e4214 = body_dirt_v;
                    if (_e4214 > 0.01f) {
                        {
                            let _e4220 = v_local_pos_1;
                            low_mask = (1f - smoothstep(0.02f, 0.76f, _e4220.y));
                            let _e4225 = v_local_pos_1;
                            let _e4229 = v_local_pos_1;
                            let _e4233 = v_local_pos_1;
                            dirt_uv = ((_e4225.xz * 0.75f) + vec2<f32>((_e4229.y * 0.9f), (_e4233.y * 0.6f)));
                            let _e4240 = dirt_uv;
                            let _e4243 = textureSample(shared_dirt_pattern_tex, shared_dirt_pattern_smp, (_e4240 * 2.5f));
                            dpat = _e4243;
                            let _e4245 = inst_dd;
                            let _e4247 = frame;
                            has_car_dirt = (!(_e4245) && ((u32((max(_e4247.rim_tint_dirt.w, 0f) + 0.5f)) & 1u) != 0u));
                            let _e4265 = has_car_dirt;
                            let _e4266 = flags;
                            let _e4271 = klass;
                            let _e4274 = klass;
                            if (((_e4265 && ((_e4266 & kFlagNoSlot0_) == 0u)) && (_e4271 != kRim)) && (_e4274 != kCarbon)) {
                                {
                                    let _e4277 = v_uv0_1;
                                    let _e4278 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, _e4277);
                                    dmsk = _e4278;
                                    let _e4280 = dmsk;
                                    let _e4282 = dmsk;
                                    let _e4284 = dmsk;
                                    m_1 = clamp(max(_e4280.x, max(_e4282.y, _e4284.w)), 0.05f, 1f);
                                    let _e4291 = body_dirt_v;
                                    let _e4294 = low_mask;
                                    let _e4297 = m_1;
                                    dirt = clamp(((_e4291 * mix(0.45f, 1.05f, _e4294)) * _e4297), 0f, 0.9f);
                                }
                            } else {
                                {
                                    let _e4302 = dirt_uv;
                                    let _e4305 = textureSample(shared_dirt_mask_tex, shared_dirt_mask_smp, (_e4302 * 1.2f));
                                    dmsk_1 = _e4305;
                                    let _e4307 = dmsk_1;
                                    let _e4309 = dmsk_1;
                                    m_1 = clamp(max(_e4307.x, _e4309.w), 0.15f, 1f);
                                    let _e4315 = body_dirt_v;
                                    let _e4316 = low_mask;
                                    let _e4322 = m_1;
                                    dirt = clamp(((_e4315 * ((_e4316 * 0.85f) + 0.2f)) * _e4322), 0f, 0.88f);
                                }
                            }
                            let _e4331 = dpat;
                            mud_col = mix(vec3<f32>(0.18f, 0.12f, 0.075f), (_e4331.xyz * 0.45f), vec3(0.65f));
                            let _e4339 = base;
                            let _e4340 = mud_col;
                            let _e4341 = dirt;
                            base = mix(_e4339, _e4340, vec3(_e4341));
                            let _e4344 = gloss;
                            let _e4346 = dirt;
                            gloss = mix(_e4344, 0.08f, (_e4346 * 0.92f));
                            let _e4350 = metal;
                            let _e4352 = dirt;
                            metal = mix(_e4350, 0f, (_e4352 * 0.95f));
                            let _e4356 = coat_mask;
                            let _e4358 = dirt;
                            coat_mask = (_e4356 * (1f - (_e4358 * 0.95f)));
                        }
                    }
                }
            }
            let _e4365 = v_occlusion_1;
            occlusion = mix(0.35f, 1f, _e4365);
            let _e4368 = klass;
            let _e4370 = frame;
            ext_cabin = ((_e4368 == kInterior) && (_e4370.shadow_bias.y < 0.5f));
            let _e4377 = klass;
            let _e4379 = klass;
            let _e4382 = klass;
            let _e4384 = submat;
            if (((_e4377 == kInterior) || (_e4379 == kGauge)) || ((_e4382 == kChrome) && (_e4384 == 24u))) {
                {
                    let _e4389 = occlusion;
                    let _e4390 = ext_cabin;
                    if _e4390 {
                        local_136 = 0.44f;
                    } else {
                        local_136 = 0.72f;
                    }
                    let _e4394 = local_136;
                    occlusion = (_e4389 * _e4394);
                }
            }
            let _e4396 = frame;
            let _e4403 = safe_unit(_e4396.key_light.xyz, vec3<f32>(0f, 1f, 0f));
            key = _e4403;
            let _e4405 = view;
            let _e4406 = key;
            let _e4407 = safe_half_vec(_e4405, _e4406);
            h_6 = _e4407;
            let _e4409 = n_6;
            let _e4410 = h_6;
            nh_3 = clamp(dot(_e4409, _e4410), 0f, 1f);
            let _e4416 = n_6;
            let _e4417 = key;
            ndl = clamp(dot(_e4416, _e4417), 0f, 1f);
            let _e4423 = ext_cabin;
            if _e4423 {
                let _e4424 = ndl;
                ndl = (_e4424 * 0.16f);
            }
            let _e4443 = occlusion;
            occ_refl = _e4443;
            let _e4450 = frame;
            if (kDriveMode || (_e4450.drive.w > 0.5f)) {
                {
                    let _e4456 = frame;
                    let _e4459 = frame;
                    if (dot(_e4456.drive.xyz, _e4459.drive.xyz) > 0.000001f) {
                        let _e4465 = frame;
                        local_137 = normalize(_e4465.drive.xyz);
                    } else {
                        local_137 = vec3<f32>(0f, 1f, 0f);
                    }
                    let _e4474 = local_137;
                    up_3 = _e4474;
                    let _e4475 = frame;
                    if (_e4475.car_sun_color.w >= 0f) {
                        let _e4480 = frame;
                        local_139 = _e4480.car_sun_color.xyz;
                    } else {
                        let _e4483 = frame;
                        if (_e4483.sun_color.w >= 0f) {
                            let _e4488 = frame;
                            local_138 = (_e4488.sun_color.xyz * 0.48f);
                        } else {
                            local_138 = vec3<f32>(0.46536f, 0.401184f, 0.28032f);
                        }
                        let _e4504 = local_138;
                        local_139 = _e4504;
                    }
                    let _e4506 = local_139;
                    sun_col_1 = _e4506;
                    let _e4508 = frame;
                    if (_e4508.sun_color.w >= 0f) {
                        let _e4513 = frame;
                        local_140 = _e4513.car_light_top.xyz;
                    } else {
                        local_140 = kSkyColour;
                    }
                    let _e4517 = local_140;
                    sky_col = _e4517;
                    let _e4519 = frame;
                    if (_e4519.sun_color.w >= 0f) {
                        let _e4524 = frame;
                        local_141 = _e4524.car_light_bot.xyz;
                    } else {
                        local_141 = kGroundColour;
                    }
                    let _e4528 = local_141;
                    gnd_col_1 = _e4528;
                    let _e4530 = frame;
                    if (_e4530.track_light_color.w > 0.5f) {
                        let _e4535 = sun_col_1;
                        let _e4536 = frame;
                        sun_col_1 = (_e4535 * _e4536.track_light_color.xyz);
                    }
                    let _e4540 = frame;
                    if (_e4540.track_dark_color.w > 0.001f) {
                        {
                            let _e4545 = gnd_col_1;
                            let _e4546 = frame;
                            let _e4549 = frame;
                            gnd_col_1 = mix(_e4545, _e4546.track_dark_color.xyz, vec3(clamp(_e4549.track_dark_color.w, 0f, 1f)));
                        }
                    }
                    let _e4557 = frame;
                    if (_e4557.ground_color.w >= -0.5f) {
                        let _e4563 = frame;
                        local_142 = (_e4563.ground_color.xyz * 0.16f);
                    } else {
                        local_142 = vec3(0f);
                    }
                    let _e4571 = local_142;
                    world_gnd_bounce = _e4571;
                    let _e4573 = gnd_col_1;
                    let _e4574 = world_gnd_bounce;
                    let _e4575 = sky_col;
                    gnd_col_1 = max(_e4573, max(_e4574, min((_e4575 * 0.08f), vec3(0.018f))));
                    let _e4583 = frame;
                    if (_e4583.sun_color.w >= 0f) {
                        let _e4588 = frame;
                        local_143 = clamp(_e4588.sun_color.w, 0f, 1f);
                    } else {
                        let _e4594 = frame;
                        local_143 = clamp(_e4594.shadow.z, 0f, 1f);
                    }
                    let _e4601 = local_143;
                    shadow_scale = _e4601;
                    let _e4603 = kIsInstPass;
                    let _e4604 = kIsGlassBlend;
                    let _e4606 = flags;
                    fast_car_sh = (_e4603 || ((kMobileFast && _e4604) && ((_e4606 & kFlagInstanced) != 0u)));
                    let _e4613 = shadow_scale;
                    let _e4616 = ndl;
                    if ((_e4613 > 0.001f) && (_e4616 > 0f)) {
                        let _e4620 = v_position_1;
                        let _e4621 = n_geom;
                        let _e4622 = fast_car_sh;
                        let _e4623 = drive_shadow(_e4620, _e4621, _e4622);
                        local_144 = _e4623;
                    } else {
                        local_144 = 1f;
                    }
                    let _e4626 = local_144;
                    raw_lit = _e4626;
                    let _e4630 = ndl;
                    term_w = smoothstep(0.01f, 0.1f, _e4630);
                    let _e4635 = raw_lit;
                    let _e4636 = term_w;
                    let _e4638 = shadow_scale;
                    lit_2 = mix(1f, mix(1f, _e4635, _e4636), _e4638);
                    let _e4646 = n_6;
                    let _e4647 = key;
                    let _e4651 = shadow_scale;
                    sun_hemi = mix(1f, mix(0.56f, 1f, smoothstep(-0.25f, 0.25f, dot(_e4646, _e4647))), _e4651);
                    let _e4655 = n_6;
                    let _e4656 = up_3;
                    sh_u = clamp((0.5f + (0.5f * dot(_e4655, _e4656))), 0f, 1f);
                    if kMobileFast {
                        let _e4664 = sh_u;
                        let _e4665 = sh_u;
                        local_145 = (_e4664 * _e4665);
                    } else {
                        let _e4667 = sh_u;
                        local_145 = pow(_e4667, 1.85f);
                    }
                    let _e4671 = local_145;
                    sh_t = (_e4671 * 0.56f);
                    let _e4676 = lit_2;
                    let _e4677 = sun_hemi;
                    let _e4680 = shadow_scale;
                    let _e4682 = shadow_ambient_tint(((1f - (_e4676 * _e4677)) * _e4680));
                    sh_amb_tint = _e4682;
                    let _e4684 = frame;
                    if (_e4684.sun_color.w >= 0f) {
                        let _e4689 = frame;
                        local_146 = clamp(_e4689.car_light_top.w, 0.55f, 1.45f);
                    } else {
                        local_146 = 1f;
                    }
                    let _e4697 = local_146;
                    car_ibl_amb = _e4697;
                    let _e4699 = sun_col_1;
                    let _e4700 = ndl;
                    let _e4702 = lit_2;
                    let _e4706 = occlusion;
                    let _e4709 = gnd_col_1;
                    let _e4710 = sky_col;
                    let _e4711 = sh_t;
                    let _e4714 = occlusion;
                    let _e4716 = sh_amb_tint;
                    let _e4718 = sun_hemi;
                    let _e4720 = car_ibl_amb;
                    diffuse_light = ((((_e4699 * _e4700) * _e4702) * mix(0.6f, 1f, _e4706)) + ((((mix(_e4709, _e4710, vec3(_e4711)) * _e4714) * _e4716) * _e4718) * _e4720));
                    let _e4723 = kIsGlassBlend;
                    let _e4725 = flags;
                    skip_inst_glass_lights = ((kMobileFast && _e4723) && ((_e4725 & kFlagInstanced) != 0u));
                    if kMobileFast {
                        let _e4731 = kIsInstPass;
                        if _e4731 {
                            local_147 = 2i;
                        } else {
                            local_147 = 4i;
                        }
                        let _e4735 = local_147;
                        local_148 = _e4735;
                    } else {
                        local_148 = 24i;
                    }
                    let _e4738 = local_148;
                    hl_cap = _e4738;
                    let _e4740 = headlights;
                    let _e4746 = hl_cap;
                    hl_count = min(i32((_e4740.count_night.x + 0.5f)), _e4746);
                    let _e4749 = headlights;
                    hl_night = _e4749.count_night.y;
                    let _e4754 = skip_inst_glass_lights;
                    let _e4757 = hl_count;
                    let _e4761 = hl_night;
                    if kMobileFast {
                        local_149 = 0.02f;
                    } else {
                        local_149 = 0.004f;
                    }
                    let _e4765 = local_149;
                    let _e4769 = kIsInstPass;
                    let _e4772 = eye_dist;
                    if ((((!(kCarDayOnly) && !(_e4754)) && (_e4757 > 0i)) && (_e4761 > _e4765)) && ((!(kMobileFast) || !(_e4769)) || (_e4772 < 36f))) {
                        {
                            loop {
                                let _e4782 = i_3;
                                let _e4783 = hl_count;
                                if !((_e4782 < _e4783)) {
                                    break;
                                }
                                {
                                    let _e4789 = i_3;
                                    let _e4792 = headlights.beams[_e4789];
                                    origin = _e4792.origin_range.xyz;
                                    let _e4796 = i_3;
                                    let _e4799 = headlights.beams[_e4796];
                                    range = _e4799.origin_range.w;
                                    let _e4803 = v_position_1;
                                    let _e4804 = origin;
                                    to_p = (_e4803 - _e4804);
                                    let _e4807 = to_p;
                                    let _e4808 = to_p;
                                    d2_1 = dot(_e4807, _e4808);
                                    let _e4811 = d2_1;
                                    let _e4812 = range;
                                    let _e4813 = range;
                                    let _e4816 = d2_1;
                                    if ((_e4811 >= (_e4812 * _e4813)) || (_e4816 < 1.2f)) {
                                        continue;
                                    }
                                    let _e4820 = i_3;
                                    let _e4823 = headlights.beams[_e4820];
                                    bdir = _e4823.dir_power.xyz;
                                    let _e4827 = to_p;
                                    let _e4828 = bdir;
                                    if (dot(_e4827, _e4828) <= 0.35f) {
                                        continue;
                                    }
                                    let _e4832 = i_3;
                                    let _e4835 = headlights.beams[_e4832];
                                    let _e4837 = v_position_1;
                                    c_10 = (_e4835.proj * vec4<f32>(_e4837.x, _e4837.y, _e4837.z, 1f));
                                    let _e4845 = c_10;
                                    if (_e4845.w <= 0.1f) {
                                        continue;
                                    }
                                    let _e4849 = c_10;
                                    let _e4851 = c_10;
                                    buv = (((_e4849.xy / vec2(_e4851.w)) * 0.5f) + vec2(0.5f));
                                    let _e4861 = buv;
                                    let _e4865 = buv;
                                    let _e4870 = buv;
                                    let _e4875 = buv;
                                    if ((((_e4861.x <= 0f) || (_e4865.x >= 1f)) || (_e4870.y <= 0f)) || (_e4875.y >= 1f)) {
                                        continue;
                                    }
                                    let _e4880 = buv;
                                    let _e4881 = textureSample(headlight_cookie_tex, headlight_cookie_smp, _e4880);
                                    ck = _e4881;
                                    let _e4883 = ck;
                                    let _e4885 = ck;
                                    let _e4888 = ck;
                                    let _e4891 = ck;
                                    pattern = (max(max(_e4883.x, _e4885.y), _e4888.z) * max(_e4891.w, 0.25f));
                                    let _e4897 = d2_1;
                                    dist = sqrt(_e4897);
                                    let _e4901 = dist;
                                    let _e4902 = range;
                                    att = pow(clamp(f32((1f - (_e4901 / _e4902))), 0f, 1f), 1.45f);
                                    let _e4914 = buv;
                                    let _e4921 = buv;
                                    let _e4929 = buv;
                                    let _e4937 = buv;
                                    edge_1 = (((smoothstep(0f, 0.08f, f32(_e4914.x)) * (1f - smoothstep(0.92f, 1f, f32(_e4921.x)))) * smoothstep(0f, 0.08f, f32(_e4929.y))) * (1f - smoothstep(0.92f, 1f, f32(_e4937.y))));
                                    let _e4944 = n_6;
                                    let _e4945 = to_p;
                                    let _e4947 = dist;
                                    facing = max(dot(_e4944, vec3<f32>((-(_e4945) / vec3(_e4947)))), 0f);
                                    let _e4955 = hl_sum;
                                    let _e4956 = i_3;
                                    let _e4959 = headlights.beams[_e4956];
                                    let _e4962 = pattern;
                                    let _e4964 = att;
                                    let _e4966 = edge_1;
                                    let _e4968 = facing;
                                    let _e4970 = i_3;
                                    let _e4973 = headlights.beams[_e4970];
                                    hl_sum = (_e4955 + (((((_e4959.color.xyz * _e4962) * _e4964) * _e4966) * _e4968) * _e4973.dir_power.w));
                                }
                                continuing {
                                    let _e4786 = i_3;
                                    i_3 = (_e4786 + 1i);
                                }
                            }
                            let _e4978 = diffuse_light;
                            let _e4979 = hl_sum;
                            let _e4980 = hl_night;
                            diffuse_light = (_e4978 + ((_e4979 * _e4980) * 0.85f));
                        }
                    }
                    if kMobileFast {
                        local_150 = 2i;
                    } else {
                        local_150 = 6i;
                    }
                    let _e4988 = local_150;
                    dyn_cap = _e4988;
                    let _e4990 = frame;
                    let _e4997 = dyn_cap;
                    dyn_count = clamp(i32((_e4990.dyn_light_meta.x + 0.5f)), 0i, _e4997);
                    let _e5001 = skip_inst_glass_lights;
                    let _e5004 = dyn_count;
                    if ((!(kCarDayOnly) && !(_e5001)) && (_e5004 > 0i)) {
                        {
                            let _e5013 = gloss;
                            std_pow = mix(12f, 220f, _e5013);
                            let _e5016 = frame;
                            if (_e5016.ground_color.w >= -0.5f) {
                                local_151 = 1f;
                            } else {
                                local_151 = 0f;
                            }
                            let _e5025 = local_151;
                            let _e5028 = up_3;
                            let _e5029 = key;
                            let _e5034 = frame;
                            day_sun_k = ((_e5025 * smoothstep(0.06f, 0.3f, dot(_e5028, _e5029))) * (1f - clamp(_e5034.sky_color.w, 0f, 1f)));
                            loop {
                                let _e5045 = i_4;
                                let _e5046 = dyn_count;
                                if !((_e5045 < _e5046)) {
                                    break;
                                }
                                {
                                    let _e5052 = i_4;
                                    let _e5055 = frame.dyn_light_pos[_e5052];
                                    lpos = _e5055.xyz;
                                    let _e5058 = i_4;
                                    let _e5061 = frame.dyn_light_pos[_e5058];
                                    radius_1 = max(_e5061.w, 0.5f);
                                    let _e5066 = lpos;
                                    let _e5067 = v_position_1;
                                    to_l = (_e5066 - _e5067);
                                    let _e5070 = to_l;
                                    let _e5071 = to_l;
                                    d2_2 = dot(_e5070, _e5071);
                                    let _e5074 = radius_1;
                                    let _e5075 = radius_1;
                                    r2_ = (_e5074 * _e5075);
                                    let _e5078 = d2_2;
                                    let _e5079 = r2_;
                                    let _e5081 = d2_2;
                                    if ((_e5078 >= _e5079) || (_e5081 < 0.0001f)) {
                                        continue;
                                    }
                                    let _e5085 = d2_2;
                                    dist_1 = sqrt(_e5085);
                                    let _e5088 = to_l;
                                    let _e5089 = dist_1;
                                    L = vec3<f32>((_e5088 / vec3(_e5089)));
                                    let _e5094 = n_6;
                                    let _e5095 = L;
                                    ndl_l = max(dot(_e5094, _e5095), 0f);
                                    let _e5100 = ndl_l;
                                    if (_e5100 <= 0.001f) {
                                        continue;
                                    }
                                    let _e5103 = d2_2;
                                    let _e5104 = r2_;
                                    ratio = f32((_e5103 / _e5104));
                                    let _e5109 = ratio;
                                    let _e5110 = ratio;
                                    win = clamp((1f - (_e5109 * _e5110)), 0f, 1f);
                                    let _e5117 = win;
                                    let _e5118 = win;
                                    let _e5122 = d2_2;
                                    att_1 = ((_e5117 * _e5118) / f32((1f + (0.28f * _e5122))));
                                    let _e5128 = i_4;
                                    let _e5131 = frame.dyn_light_col[_e5128];
                                    raw_lc = _e5131.xyz;
                                    let _e5134 = raw_lc;
                                    let _e5136 = raw_lc;
                                    let _e5141 = raw_lc;
                                    let _e5143 = raw_lc;
                                    is_red_brake = ((_e5134.x > (_e5136.y * 4.5f)) && (_e5141.x > (_e5143.z * 6f)));
                                    let _e5150 = is_red_brake;
                                    if _e5150 {
                                        let _e5153 = day_sun_k;
                                        local_152 = mix(1f, 0.05f, _e5153);
                                    } else {
                                        let _e5157 = day_sun_k;
                                        local_152 = mix(1f, 0.65f, _e5157);
                                    }
                                    let _e5160 = local_152;
                                    dyn_day_atten = _e5160;
                                    let _e5162 = raw_lc;
                                    let _e5163 = att_1;
                                    let _e5164 = dyn_day_atten;
                                    lcol = (_e5162 * (_e5163 * _e5164));
                                    let _e5168 = i_4;
                                    let _e5171 = frame.dyn_light_col[_e5168];
                                    spec_s = max(_e5171.w, 0f);
                                    let _e5176 = dyn_diff;
                                    let _e5177 = lcol;
                                    let _e5178 = ndl_l;
                                    dyn_diff = (_e5176 + (_e5177 * _e5178));
                                    if !(kMobileFast) {
                                        {
                                            let _e5182 = L;
                                            let _e5183 = view;
                                            let _e5184 = safe_half_vec(_e5182, _e5183);
                                            H_l = _e5184;
                                            let _e5186 = n_6;
                                            let _e5187 = H_l;
                                            nh_l = clamp(dot(_e5186, _e5187), 0f, 1f);
                                            let _e5193 = dyn_spec_coat;
                                            let _e5194 = lcol;
                                            let _e5195 = nh_l;
                                            let _e5197 = ggx_d(_e5195, 0.09f);
                                            let _e5201 = ndl_l;
                                            let _e5203 = spec_s;
                                            dyn_spec_coat = (_e5193 + (((_e5194 * (_e5197 * 0.045f)) * _e5201) * _e5203));
                                            let _e5206 = dyn_spec_std;
                                            let _e5207 = lcol;
                                            let _e5208 = nh_l;
                                            let _e5209 = std_pow;
                                            let _e5210 = safe_spec_pow(_e5208, _e5209);
                                            let _e5213 = std_pow;
                                            let _e5219 = ndl_l;
                                            let _e5221 = gloss;
                                            let _e5223 = spec_s;
                                            dyn_spec_std = (_e5206 + (((((_e5207 * f32(_e5210)) * ((_e5213 + 8f) * 0.035f)) * _e5219) * _e5221) * _e5223));
                                        }
                                    }
                                }
                                continuing {
                                    let _e5049 = i_4;
                                    i_4 = (_e5049 + 1i);
                                }
                            }
                            let _e5226 = diffuse_light;
                            let _e5227 = dyn_diff;
                            diffuse_light = (_e5226 + _e5227);
                        }
                    }
                    let _e5229 = sun_col_1;
                    direct_col = _e5229;
                    let _e5230 = klass;
                    let _e5232 = submat;
                    if ((_e5230 == kChrome) && (_e5232 != 24u)) {
                        local_153 = 0.5f;
                    } else {
                        local_153 = 0.3f;
                    }
                    let _e5239 = local_153;
                    damp = _e5239;
                    let _e5241 = occlusion;
                    let _e5242 = damp;
                    let _e5244 = lit_2;
                    let _e5245 = sun_hemi;
                    occ_refl = (_e5241 * mix(_e5242, 1f, (_e5244 * _e5245)));
                }
            } else {
                {
                    let _e5249 = frame;
                    fill = normalize(_e5249.fill_light.xyz);
                    let _e5254 = n_6;
                    let _e5256 = env(_e5254, 6f);
                    let _e5257 = frame;
                    let _e5261 = occlusion;
                    let _e5263 = frame;
                    let _e5266 = ndl;
                    let _e5270 = occlusion;
                    let _e5273 = frame;
                    let _e5276 = n_6;
                    let _e5277 = fill;
                    let _e5282 = occlusion;
                    let _e5285 = frame;
                    diffuse_light = (((_e5256 * _e5257.tint_light.xyz) * _e5261) + ((((_e5263.key_light.w * _e5266) * mix(0.5f, 1f, _e5270)) + ((_e5273.fill_light.w * max(dot(_e5276, _e5277), 0f)) * _e5282)) * _e5285.tint_light.xyz));
                    let _e5290 = frame;
                    let _e5293 = frame;
                    direct_col = (_e5290.key_light.w * _e5293.tint_light.xyz);
                }
            }
            let _e5300 = flags;
            if ((kCarPassMode == 0i) && ((_e5300 & kFlagMirror) != 0u)) {
                {
                    let _e5305 = frame;
                    let _e5310 = draw;
                    let _e5316 = draw;
                    if (((_e5305.shadow_far_bias.w > 0.5f) && (_e5310.uv1_.y > 0f)) && (_e5316.uv1_.w > 0f)) {
                        {
                            let _e5326 = submat;
                            if (_e5326 == 10u) {
                                {
                                    u_lo = 0.004f;
                                    u_hi = 0.329f;
                                }
                            } else {
                                let _e5331 = submat;
                                if (_e5331 == 12u) {
                                    {
                                        u_lo = 0.671f;
                                        u_hi = 0.996f;
                                    }
                                }
                            }
                            let _e5336 = draw;
                            mir_mode = u32((max(_e5336.params.w, 0f) + 0.5f));
                            let _e5349 = mir_mode;
                            if ((_e5349 & 1u) != 0u) {
                                {
                                    let _e5354 = v_uv0_1;
                                    let _e5356 = draw;
                                    let _e5360 = draw;
                                    u_loc = clamp(((_e5354.x - _e5356.uv1_.x) * _e5360.uv1_.y), 0f, 1f);
                                    let _e5367 = mir_mode;
                                    if ((_e5367 & 2u) != 0u) {
                                        let _e5373 = u_loc;
                                        u_loc = (1f - _e5373);
                                    }
                                    let _e5375 = v_uv0_1;
                                    let _e5377 = draw;
                                    let _e5381 = draw;
                                    v_loc = clamp(((_e5375.y - _e5377.uv1_.z) * _e5381.uv1_.w), 0f, 1f);
                                    let _e5388 = mir_mode;
                                    if ((_e5388 & 4u) != 0u) {
                                        let _e5394 = v_loc;
                                        v_loc = (1f - _e5394);
                                    }
                                }
                            } else {
                                {
                                    let _e5396 = v_position_1;
                                    let _e5398 = draw;
                                    let _e5402 = draw;
                                    u_loc = clamp(((_e5396.x - _e5398.uv1_.x) * _e5402.uv1_.y), 0f, 1f);
                                    let _e5410 = v_position_1;
                                    let _e5412 = draw;
                                    let _e5416 = draw;
                                    v_loc = clamp((1f - ((_e5410.y - _e5412.uv1_.z) * _e5416.uv1_.w)), 0f, 1f);
                                }
                            }
                            let _e5424 = u_lo;
                            let _e5425 = u_hi;
                            let _e5427 = u_loc;
                            let _e5430 = v_loc;
                            muv_3 = vec2<f32>(mix(_e5424, _e5425, (1f - _e5427)), clamp(_e5430, 0.01f, 0.99f));
                            let _e5436 = muv_3;
                            let _e5437 = textureSample(mirror_map_tex, mirror_map_smp, _e5436);
                            colour_2 = (_e5437.xyz * 0.92f);
                        }
                    } else {
                        {
                            let _e5441 = r;
                            let _e5443 = env(_e5441, 0.25f);
                            colour_2 = (_e5443 * 0.85f);
                        }
                    }
                    alpha_2 = 1f;
                }
            } else {
                let _e5447 = kIsGlassAdd;
                let _e5448 = kIsGlassBlend;
                let _e5452 = klass;
                if (_e5447 || ((_e5448 || (kCarPassMode == 0i)) && (_e5452 == kGlass))) {
                    {
                        let _e5456 = kIsGlassAdd;
                        let _e5457 = flags;
                        let _e5461 = submat;
                        if (_e5456 || (((_e5457 & kFlagCover) != 0u) && (_e5461 == 8u))) {
                            {
                                let _e5466 = occlusion;
                                let _e5469 = lit_2;
                                let _e5470 = sun_hemi;
                                cov_occ = (_e5466 * mix(0.24f, 1f, (_e5469 * _e5470)));
                                let _e5475 = r;
                                let _e5477 = env(_e5475, 0f);
                                let _e5478 = frame;
                                let _e5482 = cov_occ;
                                cov_refl = ((_e5477 * _e5478.reflect_tint.xyz) * _e5482);
                                let _e5485 = direct_col;
                                let _e5486 = nh_3;
                                let _e5488 = safe_spec_pow(_e5486, 128f);
                                let _e5493 = ndl;
                                let _e5495 = lit_2;
                                let _e5497 = dyn_spec_coat;
                                cov_spec = (((((_e5485 * f32(_e5488)) * 1.4f) * _e5493) * _e5495) + (_e5497 * 0.65f));
                                let _e5502 = flags;
                                let _e5506 = draw;
                                if (((_e5502 & kFlagSlot1_) != 0u) && (_e5506.params.w > 0.01f)) {
                                    {
                                        let _e5519 = nv;
                                        F_cov = clamp((0.038f + (0.8177f * pow((1f - _e5519), 5f))), 0.038f, 0.9f);
                                        let _e5529 = draw_tint;
                                        if (_e5529.w > 0.01f) {
                                            let _e5533 = draw_tint;
                                            local_154 = _e5533.w;
                                        } else {
                                            local_154 = 0.7f;
                                        }
                                        let _e5537 = local_154;
                                        lens_ps = _e5537;
                                        let _e5539 = t1_;
                                        let _e5541 = lens_ps;
                                        let _e5543 = diffuse_light;
                                        lens_diff = (((_e5539.xyz * _e5541) * _e5543) * 0.15f);
                                        let _e5551 = flags;
                                        if ((_e5551 & kFlagLampEmissive) != 0u) {
                                            {
                                                let _e5555 = t1_;
                                                let _e5557 = t1_;
                                                let _e5559 = t1_;
                                                peak_1 = max(_e5555.x, max(_e5557.y, _e5559.z));
                                                let _e5568 = peak_1;
                                                lens_detail_1 = mix(0.65f, 1.3f, smoothstep(0.02f, 0.6f, _e5568));
                                                let _e5574 = nv;
                                                ang_1 = (0.65f + (0.35f * pow(_e5574, 0.85f)));
                                                let _e5582 = frame;
                                                cov_hdr_gain = mix(1.85f, 3.15f, clamp(_e5582.sky_color.w, 0f, 1f));
                                                let _e5590 = draw_tint;
                                                let _e5592 = lens_detail_1;
                                                let _e5594 = ang_1;
                                                if kLinearOut {
                                                    let _e5596 = cov_hdr_gain;
                                                    local_155 = _e5596;
                                                } else {
                                                    local_155 = 0.95f;
                                                }
                                                let _e5599 = local_155;
                                                cov_emit = (((_e5590.xyz * _e5592) * _e5594) * _e5599);
                                            }
                                        }
                                        let _e5601 = lens_diff;
                                        let _e5602 = F_cov;
                                        let _e5603 = cov_refl;
                                        let _e5606 = cov_spec;
                                        let _e5608 = cov_emit;
                                        colour_2 = (((_e5601 + (_e5602 * _e5603)) + _e5606) + _e5608);
                                    }
                                } else {
                                    {
                                        let _e5610 = draw_tint;
                                        let _e5614 = draw_tint;
                                        is_red_2 = ((_e5610.x > 0.15f) && (_e5614.y < 0.05f));
                                        let _e5620 = draw_tint;
                                        let _e5624 = draw_tint;
                                        let _e5629 = draw_tint;
                                        is_amber_2 = (((_e5620.x > 0.35f) && (_e5624.y > 0.1f)) && (_e5629.z < 0.05f));
                                        let _e5638 = nv;
                                        F_cov_1 = mix(0.1f, 0.4f, pow((1f - _e5638), 5f));
                                        let _e5644 = is_red_2;
                                        if _e5644 {
                                            let _e5649 = diffuse_light;
                                            local_157 = (vec3<f32>(0.032f, 0.001f, 0.001f) * _e5649);
                                        } else {
                                            let _e5651 = is_amber_2;
                                            if _e5651 {
                                                let _e5656 = diffuse_light;
                                                local_156 = (vec3<f32>(0.095f, 0.036f, 0.003f) * _e5656);
                                            } else {
                                                local_156 = vec3(0f);
                                            }
                                            let _e5661 = local_156;
                                            local_157 = _e5661;
                                        }
                                        let _e5663 = local_157;
                                        lens_diff_1 = _e5663;
                                        let _e5665 = lens_diff_1;
                                        let _e5666 = F_cov_1;
                                        let _e5667 = cov_refl;
                                        let _e5670 = cov_spec;
                                        colour_2 = ((_e5665 + (_e5666 * _e5667)) + _e5670);
                                    }
                                }
                                alpha_2 = 1f;
                            }
                        } else {
                            let _e5673 = submat;
                            if (_e5673 == 6u) {
                                {
                                    let _e5676 = base;
                                    let _e5677 = diffuse_light;
                                    colour_2 = (_e5676 * (_e5677 + vec3(0.02f)));
                                }
                            } else {
                                {
                                    let _e5682 = frame;
                                    let _e5687 = flags;
                                    cockpit_interior_glass_1 = ((_e5682.shadow_bias.y > 0.5f) && ((_e5687 & kFlagInstanced) == 0u));
                                    let _e5693 = cockpit_interior_glass_1;
                                    let _e5695 = frame;
                                    drive_ext_glass = (!(_e5693) && (kDriveMode || (_e5695.drive.w > 0.5f)));
                                    let _e5704 = nv;
                                    omv_g = clamp((1f - _e5704), 0f, 1f);
                                    let _e5710 = omv_g;
                                    let _e5711 = omv_g;
                                    omv_g2_ = (_e5710 * _e5711);
                                    let _e5714 = cockpit_interior_glass_1;
                                    if _e5714 {
                                        if kMobileFast {
                                            let _e5717 = omv_g2_;
                                            let _e5718 = omv_g2_;
                                            local_158 = (_e5717 * _e5718);
                                        } else {
                                            let _e5720 = omv_g;
                                            local_158 = pow(_e5720, 4.35f);
                                        }
                                        let _e5724 = local_158;
                                        local_160 = clamp((0.047f + (0.7f * _e5724)), 0.047f, 0.92f);
                                    } else {
                                        if kMobileFast {
                                            let _e5732 = omv_g2_;
                                            let _e5733 = omv_g;
                                            local_159 = (_e5732 * _e5733);
                                        } else {
                                            let _e5735 = omv_g;
                                            local_159 = pow(_e5735, 3.2f);
                                        }
                                        let _e5739 = local_159;
                                        local_160 = clamp((0.115f + (0.78f * _e5739)), 0.115f, 0.88f);
                                    }
                                    let _e5746 = local_160;
                                    F_glass = _e5746;
                                    let _e5748 = cockpit_interior_glass_1;
                                    if _e5748 {
                                        local_161 = 1f;
                                    } else {
                                        let _e5750 = frame;
                                        local_161 = clamp(_e5750.mat_car_scales.w, 0.5f, 1.6f);
                                    }
                                    let _e5757 = local_161;
                                    glass_spec_s = _e5757;
                                    let _e5759 = cockpit_interior_glass_1;
                                    if _e5759 {
                                        local_163 = 0.18f;
                                    } else {
                                        let _e5761 = drive_ext_glass;
                                        if _e5761 {
                                            local_162 = 1.05f;
                                        } else {
                                            local_162 = 0.82f;
                                        }
                                        let _e5765 = local_162;
                                        local_163 = _e5765;
                                    }
                                    let _e5767 = local_163;
                                    let _e5769 = glass_spec_s;
                                    glass_refl_damp = (_e5767 * mix(1f, _e5769, 0.5f));
                                    let _e5774 = r;
                                    let _e5776 = env(_e5774, 0f);
                                    raw_glass_env = _e5776;
                                    let _e5778 = drive_ext_glass;
                                    if _e5778 {
                                        {
                                            let _e5779 = raw_glass_env;
                                            let _e5782 = raw_glass_env;
                                            raw_glass_env = (_e5779 / (vec3(1f) + (_e5782 * 0.04f)));
                                        }
                                    }
                                    let _e5789 = occlusion;
                                    let _e5793 = lit_2;
                                    glass_occ = (mix(0.8f, 1f, _e5789) * mix(0.82f, 1f, _e5793));
                                    let _e5797 = raw_glass_env;
                                    let _e5798 = frame;
                                    let _e5802 = glass_occ;
                                    let _e5805 = glass_crack_vein;
                                    let _e5810 = glass_refl_damp;
                                    glass_refl = ((((_e5797 * _e5798.reflect_tint.xyz) * _e5802) * (1f - (_e5805 * 0.55f))) * _e5810);
                                    let _e5813 = direct_col;
                                    let _e5814 = nh_3;
                                    let _e5816 = safe_spec_pow(_e5814, 280f);
                                    let _e5821 = ndl;
                                    let _e5823 = lit_2;
                                    let _e5826 = glass_crack_vein;
                                    let _e5831 = cockpit_interior_glass_1;
                                    if _e5831 {
                                        local_164 = 0.35f;
                                    } else {
                                        let _e5833 = glass_spec_s;
                                        local_164 = _e5833;
                                    }
                                    let _e5835 = local_164;
                                    sun_glass_spec = ((((((_e5813 * f32(_e5816)) * 0.45f) * _e5821) * _e5823) * (1f - (_e5826 * 0.6f))) * _e5835);
                                    let _e5838 = sun_glass_spec;
                                    let _e5839 = dyn_spec_coat;
                                    let _e5841 = glass_crack_vein;
                                    glass_spec = (_e5838 + (_e5839 * (1f - (_e5841 * 0.5f))));
                                    let _e5852 = diffuse_light;
                                    let _e5853 = direct_col;
                                    let _e5858 = glass_crack_vein;
                                    crack_scatter = (((vec3<f32>(0.48f, 0.56f, 0.54f) * (_e5852 + (_e5853 * 0.25f))) * _e5858) * 0.42f);
                                    if kLinearOut {
                                        let _e5863 = alpha_2;
                                        local_165 = _e5863;
                                    } else {
                                        let _e5864 = alpha_2;
                                        local_165 = pow(clamp(_e5864, 0f, 1f), 2.2f);
                                    }
                                    let _e5871 = local_165;
                                    glass_premul = _e5871;
                                    let _e5873 = base;
                                    let _e5874 = diffuse_light;
                                    let _e5876 = glass_premul;
                                    let _e5878 = F_glass;
                                    let _e5879 = glass_refl;
                                    let _e5882 = glass_spec;
                                    let _e5884 = crack_scatter;
                                    let _e5886 = emissive;
                                    colour_2 = ((((((_e5873 * _e5874) * _e5876) + (_e5878 * _e5879)) + _e5882) + _e5884) + _e5886);
                                    let _e5888 = alpha_2;
                                    let _e5889 = F_glass;
                                    let _e5890 = cockpit_interior_glass_1;
                                    if _e5890 {
                                        local_166 = 0.18f;
                                    } else {
                                        local_166 = 0.16f;
                                    }
                                    let _e5894 = local_166;
                                    alpha_2 = clamp((_e5888 + (_e5889 * _e5894)), 0f, 0.88f);
                                }
                            }
                        }
                    }
                } else {
                    let _e5900 = kAllowOpaqueMats;
                    let _e5901 = is_clearcoat;
                    if (_e5900 && _e5901) {
                        {
                            let _e5903 = coat_uses_smooth_normal;
                            if _e5903 {
                                let _e5904 = n_smooth;
                                local_167 = _e5904;
                            } else {
                                let _e5905 = n_6;
                                local_167 = _e5905;
                            }
                            let _e5907 = local_167;
                            n_coat = _e5907;
                            let _e5911 = kIsInstPass;
                            let _e5914 = coat_uses_smooth_normal;
                            let _e5917 = frame;
                            let _e5923 = eye_dist;
                            let _e5927 = coat_mask;
                            if ((((((kEnableCarDetail && !(kEnvProbe)) && !(_e5911)) && !(_e5914)) && (_e5917.phase_b_params.x > 0.5f)) && (_e5923 < 4f)) && (_e5927 > 0.05f)) {
                                {
                                    let _e5934 = eye_dist;
                                    let _e5937 = coat_mask;
                                    peel_fade = ((1f - smoothstep(1.8f, 4f, _e5934)) * _e5937);
                                    let _e5940 = n_6;
                                    an_p = abs(_e5940);
                                    let _e5943 = an_p;
                                    let _e5945 = an_p;
                                    let _e5948 = an_p;
                                    let _e5950 = an_p;
                                    if ((_e5943.y >= _e5945.x) && (_e5948.y >= _e5950.z)) {
                                        let _e5954 = v_local_pos_1;
                                        local_169 = _e5954.xz;
                                    } else {
                                        let _e5956 = an_p;
                                        let _e5958 = an_p;
                                        if (_e5956.x >= _e5958.z) {
                                            let _e5961 = v_local_pos_1;
                                            local_168 = _e5961.zy;
                                        } else {
                                            let _e5963 = v_local_pos_1;
                                            local_168 = _e5963.xy;
                                        }
                                        let _e5966 = local_168;
                                        local_169 = _e5966;
                                    }
                                    let _e5968 = local_169;
                                    puv = _e5968;
                                    let _e5970 = puv;
                                    gp_1 = (_e5970 * 115f);
                                    let _e5974 = gp_1;
                                    let _e5975 = vnoise(_e5974);
                                    p0_ = _e5975;
                                    let _e5977 = gp_1;
                                    let _e5982 = vnoise((_e5977 + vec2<f32>(0.35f, 0f)));
                                    let _e5983 = p0_;
                                    let _e5985 = gp_1;
                                    let _e5990 = vnoise((_e5985 + vec2<f32>(0f, 0.35f)));
                                    let _e5991 = p0_;
                                    g_peel = vec2<f32>((_e5982 - _e5983), (_e5990 - _e5991));
                                    let _e5995 = n_6;
                                    let _e5996 = T_frame;
                                    let _e5997 = g_peel;
                                    let _e6000 = B_frame;
                                    let _e6001 = g_peel;
                                    let _e6006 = peel_fade;
                                    n_coat = normalize((_e5995 + (((_e5996 * _e5997.x) + (_e6000 * _e6001.y)) * (0.045f * _e6006))));
                                }
                            }
                            let _e6011 = view;
                            let _e6013 = n_coat;
                            r_coat = reflect(-(_e6011), _e6013);
                            let _e6016 = n_coat;
                            let _e6017 = view;
                            nv_c = clamp(dot(_e6016, _e6017), 0f, 1f);
                            let _e6023 = n_coat;
                            let _e6024 = key;
                            nl_c = clamp(dot(_e6023, _e6024), 0f, 1f);
                            let _e6030 = n_coat;
                            let _e6031 = h_6;
                            nh_c = clamp(dot(_e6030, _e6031), 0f, 1f);
                            let _e6037 = kIsInstPass;
                            let _e6038 = flags;
                            is_inst = (_e6037 || ((_e6038 & kFlagInstanced) != 0u));
                            let _e6050 = klass;
                            if (_e6050 == kCarbon) {
                                {
                                    p_fidx = 1.95f;
                                    let _e6053 = submat;
                                    if (_e6053 == 25u) {
                                        local_170 = 0.25f;
                                    } else {
                                        local_170 = 0.85f;
                                    }
                                    let _e6059 = local_170;
                                    p_fscl = _e6059;
                                    p_cube = 1f;
                                }
                            } else {
                                let _e6061 = is_inst;
                                if !(_e6061) {
                                    {
                                        let _e6063 = frame;
                                        p_fidx = clamp(_e6063.paint_shader_a.x, 1f, 5f);
                                        let _e6069 = frame;
                                        p_fscl = clamp(_e6069.paint_shader_a.y, 0f, 1.5f);
                                        let _e6075 = frame;
                                        p_cube = clamp(_e6075.paint_shader_a.z, 0f, 2f);
                                    }
                                }
                            }
                            let _e6081 = klass;
                            let _e6083 = p_fidx;
                            let _e6086 = p_fscl;
                            is_factory_matte = ((_e6081 != kCarbon) && ((_e6083 <= 1.25f) && (_e6086 <= 0.3f)));
                            let _e6091 = p_fidx;
                            let _e6094 = p_fidx;
                            f0_ratio = ((_e6091 - 1f) / (_e6094 + 1f));
                            let _e6099 = f0_ratio;
                            let _e6100 = f0_ratio;
                            let _e6102 = is_factory_matte;
                            if _e6102 {
                                local_171 = 0.004f;
                            } else {
                                local_171 = 0.038f;
                            }
                            let _e6106 = local_171;
                            F0_coat = clamp((_e6099 * _e6100), _e6106, 0.35f);
                            let _e6111 = nv_c;
                            omv_c = (1f - _e6111);
                            let _e6114 = omv_c;
                            let _e6115 = omv_c;
                            omv_c2_ = (_e6114 * _e6115);
                            let _e6119 = nl_c;
                            oml_c = (1f - _e6119);
                            let _e6122 = oml_c;
                            let _e6123 = oml_c;
                            oml_c2_ = (_e6122 * _e6123);
                            let _e6127 = is_factory_matte;
                            let _e6130 = frame;
                            if ((!(kMobileFast) && !(_e6127)) && (kDriveMode || (_e6130.drive.w > 0.5f))) {
                                let _e6137 = omv_c;
                                local_172 = pow(max(_e6137, 0f), 4.5f);
                            } else {
                                let _e6142 = omv_c2_;
                                let _e6143 = omv_c2_;
                                let _e6145 = omv_c;
                                local_172 = ((_e6142 * _e6143) * _e6145);
                            }
                            let _e6148 = local_172;
                            coat_fres_v = _e6148;
                            let _e6150 = F0_coat;
                            let _e6152 = F0_coat;
                            let _e6154 = p_fscl;
                            let _e6156 = coat_fres_v;
                            let _e6159 = F0_coat;
                            let _e6162 = coat_mask;
                            F_coat_v = (clamp((_e6150 + (((1f - _e6152) * _e6154) * _e6156)), _e6159, 0.9f) * _e6162);
                            let _e6165 = F0_coat;
                            let _e6167 = F0_coat;
                            let _e6169 = p_fscl;
                            let _e6171 = oml_c2_;
                            let _e6172 = oml_c2_;
                            let _e6174 = oml_c;
                            let _e6178 = F0_coat;
                            let _e6181 = coat_mask;
                            F_coat_l = (clamp((_e6165 + (((1f - _e6167) * _e6169) * ((_e6171 * _e6172) * _e6174))), _e6178, 0.9f) * _e6181);
                            let _e6186 = n_coat;
                            let _e6187 = up_3;
                            up_coat = smoothstep(0f, 0.6f, dot(_e6186, _e6187));
                            let _e6191 = klass;
                            let _e6193 = is_factory_matte;
                            if ((_e6191 == kPaint) && !(_e6193)) {
                                let _e6196 = frame;
                                local_173 = clamp(_e6196.mat_car_scales.x, 0.4f, 1.8f);
                            } else {
                                local_173 = 1f;
                            }
                            let _e6204 = local_173;
                            mat_cc_scale = _e6204;
                            let _e6206 = frame;
                            if (kDriveMode || (_e6206.drive.w > 0.5f)) {
                                let _e6214 = up_coat;
                                local_174 = mix(0.38f, 1.32f, _e6214);
                            } else {
                                local_174 = 0.72f;
                            }
                            let _e6218 = local_174;
                            let _e6219 = is_factory_matte;
                            if _e6219 {
                                let _e6222 = p_fscl;
                                local_175 = mix(0.18f, 0.65f, clamp((_e6222 / 0.3f), 0f, 1f));
                            } else {
                                local_175 = 1f;
                            }
                            let _e6231 = local_175;
                            let _e6233 = mat_cc_scale;
                            coat_env_scale = ((_e6218 * _e6231) * _e6233);
                            let _e6236 = is_factory_matte;
                            if _e6236 {
                                local_177 = 3.8f;
                            } else {
                                let _e6238 = klass;
                                let _e6240 = submat;
                                if ((_e6238 == kCarbon) && (_e6240 == 25u)) {
                                    local_176 = 2.2f;
                                } else {
                                    local_176 = 0.2f;
                                }
                                let _e6247 = local_176;
                                local_177 = _e6247;
                            }
                            let _e6249 = local_177;
                            coat_env_lod = _e6249;
                            let _e6251 = is_inst;
                            let _e6253 = eye_dist;
                            if ((kMobileFast && _e6251) && (_e6253 > 75f)) {
                                let _e6257 = frame;
                                let _e6260 = frame;
                                let _e6265 = up_coat;
                                let _e6270 = occ_refl;
                                let _e6272 = coat_env_scale;
                                local_178 = ((mix(_e6257.ground_color.xyz, _e6260.sky_color.xyz, vec3((0.35f + (0.65f * _e6265)))) * _e6270) * _e6272);
                            } else {
                                let _e6274 = r_coat;
                                let _e6275 = coat_env_lod;
                                let _e6276 = env(_e6274, _e6275);
                                let _e6277 = frame;
                                let _e6281 = occ_refl;
                                let _e6283 = coat_env_scale;
                                local_178 = (((_e6276 * _e6277.reflect_tint.xyz) * _e6281) * _e6283);
                            }
                            let _e6286 = local_178;
                            coat_refl = _e6286;
                            let _e6288 = is_factory_matte;
                            if _e6288 {
                                local_180 = 0.32f;
                            } else {
                                let _e6290 = klass;
                                let _e6292 = submat;
                                if ((_e6290 == kCarbon) && (_e6292 == 25u)) {
                                    local_179 = 0.16f;
                                } else {
                                    local_179 = 0.065f;
                                }
                                let _e6299 = local_179;
                                local_180 = _e6299;
                            }
                            let _e6301 = local_180;
                            coat_rough = _e6301;
                            let _e6303 = p_fscl;
                            let _e6304 = mat_cc_scale;
                            coat_spec_scale = clamp((_e6303 * _e6304), 0f, 1.5f);
                            let _e6310 = nh_c;
                            let _e6311 = coat_rough;
                            let _e6312 = ggx_d(_e6310, _e6311);
                            let _e6316 = coat_spec_scale;
                            coat_ggx = ((f32(_e6312) * 0.022f) * _e6316);
                            let _e6319 = is_inst;
                            let _e6321 = klass;
                            let _e6324 = frame;
                            if ((!(_e6319) && (_e6321 != kCarbon)) && (_e6324.paint_shader_a.w > 0.001f)) {
                                let _e6330 = nh_c;
                                let _e6331 = frame;
                                let _e6337 = safe_spec_pow(_e6330, clamp(_e6331.paint_shader_d.z, 8f, 256f));
                                let _e6339 = frame;
                                local_181 = ((f32(_e6337) * _e6339.paint_shader_a.w) * 0.35f);
                            } else {
                                local_181 = 0f;
                            }
                            let _e6347 = local_181;
                            xml_spec1_ = _e6347;
                            let _e6349 = direct_col;
                            let _e6350 = coat_ggx;
                            let _e6351 = xml_spec1_;
                            let _e6354 = nl_c;
                            let _e6356 = lit_2;
                            let _e6358 = dyn_spec_coat;
                            let _e6359 = coat_spec_scale;
                            let _e6362 = coat_mask;
                            coat_spec = (((((_e6349 * (_e6350 + _e6351)) * _e6354) * _e6356) + (_e6358 * _e6359)) * _e6362);
                            let _e6366 = F_coat_v;
                            let _e6369 = F_coat_l;
                            base_atten_direct = ((1f - _e6366) * (1f - _e6369));
                            let _e6374 = F_coat_v;
                            base_atten_ibl = (1f - _e6374);
                            let _e6379 = frame;
                            let _e6385 = klass;
                            if ((kDriveMode || (_e6379.drive.w > 0.5f)) && (_e6385 == kPaint)) {
                                {
                                    let _e6392 = v_local_pos_1;
                                    lower_ao = mix(0.62f, 1f, smoothstep(0.05f, 0.78f, _e6392.y));
                                    let _e6399 = ndl;
                                    let _e6400 = lit_2;
                                    sun_face = mix(0.76f, 0.96f, clamp((_e6399 * _e6400), 0f, 1f));
                                    let _e6407 = sun_face;
                                    let _e6408 = lower_ao;
                                    paint_drive_atten = (_e6407 * _e6408);
                                }
                            }
                            let _e6410 = base;
                            let _e6411 = paint_scale;
                            let _e6413 = paint_drive_atten;
                            let _e6415 = diffuse_light;
                            let _e6417 = base_atten_ibl;
                            basecoat = ((((_e6410 * _e6411) * _e6413) * _e6415) * _e6417);
                            let _e6420 = paint_metallic;
                            if (_e6420 > 0.01f) {
                                {
                                    let _e6423 = coat_uses_smooth_normal;
                                    if (kMobileFast && !(_e6423)) {
                                        let _e6426 = coat_refl;
                                        let _e6427 = p_cube;
                                        let _e6428 = coat_env_scale;
                                        local_182 = (_e6426 * (_e6427 / max(_e6428, 0.05f)));
                                    } else {
                                        let _e6433 = r;
                                        let _e6435 = env(_e6433, 3.4f);
                                        let _e6436 = frame;
                                        let _e6440 = occ_refl;
                                        let _e6442 = p_cube;
                                        local_182 = (((_e6435 * _e6436.reflect_tint.xyz) * _e6440) * _e6442);
                                    }
                                    let _e6445 = local_182;
                                    met_cube = _e6445;
                                    let _e6447 = is_inst;
                                    if _e6447 {
                                        local_183 = vec4<f32>(3f, 12f, 2f, 4f);
                                    } else {
                                        let _e6453 = frame;
                                        local_183 = _e6453.paint_shader_b;
                                    }
                                    let _e6456 = local_183;
                                    ps_b = _e6456;
                                    let _e6458 = ps_b;
                                    s2_gain = clamp((_e6458.x / 7f), 0.25f, 2.2f);
                                    let _e6467 = ps_b;
                                    s2_alpha = clamp((sqrt((2f / max((_e6467.y + 2f), 3f))) * 0.52f), 0.14f, 0.45f);
                                    let _e6481 = nh_3;
                                    let _e6482 = s2_alpha;
                                    let _e6483 = ggx_d(_e6481, _e6482);
                                    let _e6487 = s2_gain;
                                    lobe_mid = ((f32(_e6483) * 0.15f) * _e6487);
                                    let _e6492 = is_inst;
                                    if !((kMobileFast && _e6492)) {
                                        {
                                            let _e6495 = ps_b;
                                            s3_gain = clamp((_e6495.z / 6f), 0.25f, 2.2f);
                                            let _e6504 = ps_b;
                                            s3_alpha = clamp((sqrt((2f / max((_e6504.w + 2f), 3f))) * 0.82f), 0.28f, 0.72f);
                                            let _e6518 = nh_3;
                                            let _e6519 = s3_alpha;
                                            let _e6520 = ggx_d(_e6518, _e6519);
                                            let _e6524 = s3_gain;
                                            lobe_broad = ((f32(_e6520) * 0.24f) * _e6524);
                                        }
                                    }
                                    let _e6526 = base;
                                    flake_tint = mix(_e6526, vec3(0.95f), vec3(0.35f));
                                    let _e6533 = basecoat;
                                    let _e6534 = base;
                                    let _e6535 = met_cube;
                                    let _e6538 = paint_drive_atten;
                                    let _e6541 = paint_metallic;
                                    let _e6543 = base_atten_ibl;
                                    basecoat = (_e6533 + ((((_e6534 * _e6535) * (0.36f * _e6538)) * _e6541) * _e6543));
                                    let _e6546 = basecoat;
                                    let _e6547 = base;
                                    let _e6548 = direct_col;
                                    let _e6550 = lobe_mid;
                                    let _e6551 = lobe_broad;
                                    let _e6554 = ndl;
                                    let _e6556 = lit_2;
                                    let _e6558 = paint_metallic;
                                    let _e6560 = base_atten_direct;
                                    basecoat = (_e6546 + ((((((_e6547 * _e6548) * (_e6550 + _e6551)) * _e6554) * _e6556) * _e6558) * _e6560));
                                    let _e6567 = is_inst;
                                    let _e6570 = flake_boost;
                                    if ((((kEnableCarDetail && !(kEnvProbe)) && !(kMobileFast)) && !(_e6567)) && (_e6570 > 0.01f)) {
                                        {
                                            let _e6574 = v_local_pos_1;
                                            let _e6575 = n_6;
                                            let _e6576 = h_6;
                                            let _e6577 = T_frame;
                                            let _e6578 = B_frame;
                                            let _e6580 = frame;
                                            let _e6583 = eval_multiscale_flake(_e6574, _e6575, _e6576, _e6577, _e6578, 220f, _e6580.phase_b_params.x);
                                            glint = _e6583;
                                            let _e6585 = basecoat;
                                            let _e6586 = flake_tint;
                                            let _e6587 = direct_col;
                                            let _e6589 = glint;
                                            let _e6591 = flake_boost;
                                            let _e6592 = frame;
                                            let _e6600 = ndl;
                                            let _e6602 = lit_2;
                                            let _e6604 = paint_metallic;
                                            let _e6606 = base_atten_direct;
                                            basecoat = (_e6585 + (((((((_e6586 * _e6587) * _e6589) * (_e6591 * clamp(_e6592.mat_car_scales.y, 0f, 2.5f))) * _e6600) * _e6602) * _e6604) * _e6606));
                                        }
                                    }
                                }
                            }
                            let _e6609 = basecoat;
                            let _e6610 = F_coat_v;
                            let _e6611 = coat_refl;
                            let _e6614 = coat_spec;
                            let _e6616 = emissive;
                            colour_2 = (((_e6609 + (_e6610 * _e6611)) + _e6614) + _e6616);
                        }
                    } else {
                        let _e6618 = kAllowOpaqueMats;
                        let _e6619 = kIsInstPass;
                        let _e6623 = klass;
                        let _e6626 = submat;
                        let _e6629 = submat;
                        if (((_e6618 && !((kMobileFast && _e6619))) && (_e6623 == kRim)) && ((_e6626 == 3u) || (_e6629 == 13u))) {
                            {
                                let _e6634 = v_hub_radial_1;
                                let _e6635 = n_6;
                                let _e6636 = v_hub_radial_1;
                                let _e6637 = n_6;
                                rad_v = (_e6634 - (_e6635 * dot(_e6636, _e6637)));
                                let _e6642 = rad_v;
                                rlen = length(_e6642);
                                let _e6645 = rlen;
                                if (_e6645 > 0.0001f) {
                                    let _e6648 = rad_v;
                                    let _e6649 = rlen;
                                    local_184 = (_e6648 / vec3(_e6649));
                                } else {
                                    let _e6652 = T_frame;
                                    local_184 = _e6652;
                                }
                                let _e6654 = local_184;
                                R_axis = _e6654;
                                let _e6656 = n_6;
                                let _e6657 = R_axis;
                                T_axis = normalize(cross(_e6656, _e6657));
                                let _e6661 = n_6;
                                let _e6662 = h_6;
                                let _e6663 = T_axis;
                                let _e6664 = R_axis;
                                let _e6667 = aniso_ggx_d(_e6661, _e6662, _e6663, _e6664, 0.09f, 0.45f);
                                d_aniso = _e6667;
                                let _e6671 = base;
                                let _e6674 = metal;
                                rotor_f0_ = mix(vec3(0.04f), (_e6671 * 1.15f), vec3(_e6674));
                                let _e6679 = nv;
                                omv_rot = (1f - _e6679);
                                let _e6682 = omv_rot;
                                let _e6683 = omv_rot;
                                omv_rot2_ = (_e6682 * _e6683);
                                let _e6686 = rotor_f0_;
                                let _e6689 = rotor_f0_;
                                let _e6691 = omv_rot2_;
                                let _e6692 = omv_rot2_;
                                let _e6694 = omv_rot;
                                rotor_f = (_e6686 + ((vec3(1f) - _e6689) * ((_e6691 * _e6692) * _e6694)));
                                let _e6699 = direct_col;
                                let _e6700 = rotor_f;
                                let _e6702 = d_aniso;
                                let _e6706 = ndl;
                                let _e6708 = lit_2;
                                let _e6710 = dyn_spec_std;
                                aniso_spec = (((((_e6699 * _e6700) * (_e6702 * 0.18f)) * _e6706) * _e6708) + (_e6710 * 0.45f));
                                let _e6718 = kIsInstPass;
                                if !(_e6718) {
                                    {
                                        let _e6722 = flags;
                                        if ((_e6722 & kFlagInstanced) == 0u) {
                                            {
                                                let _e6726 = v_local_pos_1;
                                                disc_r = length(_e6726.yz);
                                                let _e6730 = draw;
                                                let _e6735 = draw;
                                                if ((_e6730.params.w >= 0.08f) && (_e6735.params.w <= 0.3f)) {
                                                    let _e6741 = draw;
                                                    local_185 = _e6741.params.w;
                                                } else {
                                                    local_185 = 0.175f;
                                                }
                                                let _e6746 = local_185;
                                                rotor_r = _e6746;
                                                let _e6748 = rotor_r;
                                                let _e6751 = rotor_r;
                                                let _e6754 = disc_r;
                                                let _e6757 = rotor_r;
                                                let _e6760 = rotor_r;
                                                let _e6763 = disc_r;
                                                pad_ring = (smoothstep((_e6748 * 0.42f), (_e6751 * 0.64f), _e6754) * (1f - smoothstep((_e6757 * 0.94f), (_e6760 * 1.18f), _e6763)));
                                                let _e6768 = submat;
                                                let _e6771 = v_position_1;
                                                is_rear_rotor = ((_e6768 == 13u) || (_e6771.z > 0.15f));
                                                let _e6777 = frame;
                                                let _e6780 = frame;
                                                front_h = max(_e6777.dyn_light_meta.y, _e6780.phase_b_params.y);
                                                let _e6785 = frame;
                                                let _e6790 = frame;
                                                if ((_e6785.dyn_light_meta.y > 0.0001f) || (_e6790.dyn_light_meta.z > 0.0001f)) {
                                                    let _e6796 = frame;
                                                    local_186 = _e6796.dyn_light_meta.z;
                                                } else {
                                                    let _e6799 = frame;
                                                    local_186 = (_e6799.phase_b_params.y * 0.4286f);
                                                }
                                                let _e6805 = local_186;
                                                rear_h = _e6805;
                                                let _e6807 = is_rear_rotor;
                                                if _e6807 {
                                                    let _e6808 = rear_h;
                                                    local_187 = _e6808;
                                                } else {
                                                    let _e6809 = front_h;
                                                    local_187 = _e6809;
                                                }
                                                let _e6811 = local_187;
                                                rotor_heat = _e6811;
                                                let _e6812 = rotor_heat;
                                                let _e6813 = blackbody_rotor_rgb(_e6812);
                                                let _e6814 = pad_ring;
                                                let _e6816 = frame;
                                                thermal_glow = ((_e6813 * _e6814) * clamp(_e6816.track_road_rotor.w, 0f, 2.5f));
                                            }
                                        }
                                    }
                                }
                                let _e6823 = r;
                                let _e6825 = gloss;
                                let _e6829 = env(_e6823, ((1f - _e6825) * 6f));
                                let _e6830 = frame;
                                let _e6834 = occ_refl;
                                reflection = ((_e6829 * _e6830.reflect_tint.xyz) * _e6834);
                                let _e6837 = base;
                                let _e6839 = metal;
                                let _e6842 = diffuse_light;
                                let _e6844 = rotor_f;
                                let _e6845 = reflection;
                                let _e6850 = aniso_spec;
                                let _e6852 = thermal_glow;
                                let _e6854 = emissive;
                                colour_2 = ((((((_e6837 * (1f - _e6839)) * _e6842) + ((_e6844 * _e6845) * 0.85f)) + _e6850) + _e6852) + _e6854);
                            }
                        } else {
                            {
                                let _e6857 = nv;
                                omv_std = (1f - _e6857);
                                let _e6860 = omv_std;
                                let _e6861 = omv_std;
                                omv_std2_ = (_e6860 * _e6861);
                                let _e6864 = reflectivity;
                                let _e6865 = gloss;
                                let _e6866 = reflectivity;
                                let _e6868 = reflectivity;
                                let _e6870 = omv_std2_;
                                let _e6871 = omv_std2_;
                                let _e6873 = omv_std;
                                fresnel = (_e6864 + ((max(_e6865, _e6866) - _e6868) * ((_e6870 * _e6871) * _e6873)));
                                let _e6878 = fresnel;
                                let _e6880 = base;
                                let _e6883 = fresnel;
                                let _e6886 = metal;
                                specular_colour = mix(vec3(_e6878), (_e6880 * mix(0.5f, 1f, _e6883)), vec3(_e6886));
                                let _e6892 = gloss;
                                let _e6893 = gloss;
                                env_gain = mix(0.12f, 1f, (_e6892 * _e6893));
                                let _e6897 = klass;
                                if (_e6897 == kInterior) {
                                    {
                                        let _e6899 = submat;
                                        if (_e6899 == 23u) {
                                            local_190 = 0f;
                                        } else {
                                            let _e6903 = submat;
                                            if (_e6903 == 19u) {
                                                local_189 = 0.18f;
                                            } else {
                                                let _e6907 = submat;
                                                if (_e6907 == 5u) {
                                                    local_188 = 0.1f;
                                                } else {
                                                    local_188 = 0.02f;
                                                }
                                                let _e6913 = local_188;
                                                local_189 = _e6913;
                                            }
                                            let _e6915 = local_189;
                                            local_190 = _e6915;
                                        }
                                        let _e6917 = local_190;
                                        env_gain = _e6917;
                                    }
                                } else {
                                    let _e6918 = klass;
                                    let _e6920 = submat;
                                    if ((_e6918 == kChrome) && (_e6920 == 24u)) {
                                        {
                                            env_gain = 0.3f;
                                        }
                                    } else {
                                        let _e6925 = is_matte_paint;
                                        let _e6926 = kIsInstPass;
                                        let _e6929 = flags;
                                        if ((_e6925 && !(_e6926)) && ((_e6929 & kFlagInstanced) == 0u)) {
                                            {
                                                let _e6934 = frame;
                                                env_gain = clamp((_e6934.paint_shader_a.z * 0.35f), 0.04f, 0.35f);
                                            }
                                        }
                                    }
                                }
                                let _e6942 = env_gain;
                                if (_e6942 > 0.01f) {
                                    let _e6945 = r;
                                    let _e6947 = gloss;
                                    let _e6951 = env(_e6945, ((1f - _e6947) * 6f));
                                    let _e6952 = frame;
                                    let _e6956 = occ_refl;
                                    let _e6958 = env_gain;
                                    local_191 = (((_e6951 * _e6952.reflect_tint.xyz) * _e6956) * _e6958);
                                } else {
                                    local_191 = vec3(0f);
                                }
                                let _e6963 = local_191;
                                reflection_1 = _e6963;
                                let _e6967 = gloss;
                                spec_exp = mix(8f, 400f, _e6967);
                                let _e6970 = gloss;
                                spec_gain = _e6970;
                                let _e6972 = klass;
                                if (_e6972 == kInterior) {
                                    {
                                        let _e6974 = submat;
                                        if (_e6974 == 23u) {
                                            {
                                                spec_gain = 0f;
                                            }
                                        } else {
                                            let _e6978 = submat;
                                            let _e6981 = submat;
                                            if ((_e6978 == 5u) || (_e6981 == 19u)) {
                                                {
                                                    let _e6987 = gloss;
                                                    spec_exp = mix(16f, 120f, _e6987);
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
                                    let _e6991 = is_matte_paint;
                                    let _e6992 = kIsInstPass;
                                    let _e6995 = flags;
                                    if ((_e6991 && !(_e6992)) && ((_e6995 & kFlagInstanced) == 0u)) {
                                        {
                                            let _e7000 = frame;
                                            spec_exp = clamp(_e7000.paint_shader_b.y, 4f, 64f);
                                            let _e7006 = frame;
                                            spec_gain = clamp((_e7006.paint_shader_b.x * 0.14f), 0.08f, 0.48f);
                                        }
                                    }
                                }
                                let _e7014 = nh_3;
                                let _e7015 = spec_exp;
                                let _e7016 = safe_spec_pow(_e7014, _e7015);
                                spec_pow_v = f32(_e7016);
                                let _e7019 = frame;
                                if (kDriveMode || (_e7019.drive.w > 0.5f)) {
                                    let _e7025 = direct_col;
                                    let _e7026 = spec_pow_v;
                                    let _e7028 = spec_exp;
                                    let _e7036 = ndl;
                                    let _e7038 = lit_2;
                                    let _e7040 = spec_gain;
                                    let _e7042 = dyn_spec_std;
                                    let _e7043 = klass;
                                    if (_e7043 == kInterior) {
                                        let _e7045 = spec_gain;
                                        local_192 = _e7045;
                                    } else {
                                        local_192 = 1f;
                                    }
                                    let _e7048 = local_192;
                                    local_193 = ((((((_e7025 * _e7026) * min(((_e7028 + 8f) * 0.04f), 12f)) * _e7036) * _e7038) * _e7040) + (_e7042 * _e7048));
                                } else {
                                    let _e7051 = spec_pow_v;
                                    let _e7052 = direct_col;
                                    let _e7054 = spec_gain;
                                    local_193 = ((_e7051 * _e7052) * _e7054);
                                }
                                let _e7057 = local_193;
                                highlight = _e7057;
                                let _e7059 = base;
                                let _e7061 = metal;
                                let _e7064 = diffuse_scale;
                                let _e7066 = diffuse_light;
                                let _e7068 = specular_colour;
                                let _e7069 = reflection_1;
                                let _e7070 = highlight;
                                let _e7074 = emissive;
                                colour_2 = (((((_e7059 * (1f - _e7061)) * _e7064) * _e7066) + (_e7068 * (_e7069 + _e7070))) + _e7074);
                                let _e7076 = kAllowOpaqueMats;
                                let _e7077 = kIsInstPass;
                                let _e7081 = klass;
                                if ((_e7076 && !((kMobileFast && _e7077))) && (_e7081 == kTyre)) {
                                    {
                                        let _e7084 = nh_3;
                                        let _e7085 = nh_3;
                                        nh2_ = (_e7084 * _e7085);
                                        let _e7088 = nh2_;
                                        let _e7089 = nh2_;
                                        let _e7091 = nh_3;
                                        let _e7095 = ndl;
                                        let _e7097 = lit_2;
                                        rubber_spec = (((((_e7088 * _e7089) * _e7091) * 0.16f) * _e7095) * _e7097);
                                        let _e7100 = omv_std2_;
                                        let _e7101 = omv_std;
                                        rubber_rim = ((_e7100 * _e7101) * 0.06f);
                                        if kMobileFast {
                                            let _e7106 = diffuse_light;
                                            local_194 = _e7106;
                                        } else {
                                            let _e7107 = n_6;
                                            let _e7109 = env(_e7107, 5f);
                                            local_194 = _e7109;
                                        }
                                        let _e7111 = local_194;
                                        tyre_env = _e7111;
                                        let _e7113 = colour_2;
                                        let _e7114 = direct_col;
                                        let _e7115 = rubber_spec;
                                        let _e7117 = tyre_env;
                                        let _e7118 = rubber_rim;
                                        let _e7120 = occlusion;
                                        colour_2 = (_e7113 + ((_e7114 * _e7115) + ((_e7117 * _e7118) * _e7120)));
                                    }
                                }
                            }
                        }
                    }
                }
            }
            let _e7124 = frame;
            let _e7132 = flags;
            if ((kDriveMode || (_e7124.drive.w > 0.5f)) && ((kCarPassMode != 0i) || ((_e7132 & kFlagMirror) == 0u))) {
                {
                    let _e7138 = kIsGlassAdd;
                    let _e7139 = klass;
                    let _e7141 = flags;
                    let _e7146 = submat;
                    is_add_pass = (_e7138 || (((_e7139 == kGlass) && ((_e7141 & kFlagCover) != 0u)) && (_e7146 == 8u)));
                    let _e7152 = is_add_pass;
                    let _e7154 = klass;
                    let _e7156 = is_fading_spoke;
                    if (!(_e7152) && ((_e7154 == kGlass) || _e7156)) {
                        let _e7159 = alpha_2;
                        local_195 = _e7159;
                    } else {
                        local_195 = 1f;
                    }
                    let _e7162 = local_195;
                    haze_alpha = _e7162;
                    let _e7164 = colour_2;
                    let _e7165 = eye_dist;
                    let _e7166 = view;
                    let _e7168 = up_3;
                    let _e7169 = key;
                    let _e7170 = haze_alpha;
                    let _e7171 = is_add_pass;
                    let _e7172 = apply_car_haze_dir(_e7164, _e7165, -(_e7166), _e7168, _e7169, _e7170, _e7171);
                    colour_2 = _e7172;
                }
            }
            let _e7173 = colour_2;
            let _e7174 = frame;
            colour_2 = (_e7173 * _e7174.options.x);
            let _e7178 = alpha_2;
            out_a = _e7178;
            let _e7182 = kIsGlassAdd;
            let _e7184 = flags;
            let _e7188 = is_fading_spoke;
            let _e7190 = klass;
            let _e7192 = submat;
            if (!(_e7182) && ((((_e7184 & kFlagBlurRim) != 0u) || _e7188) || ((_e7190 == kGlass) && (_e7192 == 6u)))) {
                {
                    post_premul = true;
                    let _e7199 = alpha_2;
                    out_a = _e7199;
                }
            } else {
                let _e7201 = kAllowOpaqueMats;
                let _e7203 = klass;
                let _e7206 = flags;
                let _e7213 = flags;
                if (((((kLinearOut && kEnableSsr) && _e7201) && (_e7203 != kGlass)) && ((_e7206 & kFlagCutout) == 0u)) && ((kCarPassMode != 0i) || ((_e7213 & kFlagMirror) == 0u))) {
                    {
                        let _e7219 = is_clearcoat;
                        if _e7219 {
                            {
                                let _e7220 = is_factory_matte;
                                if _e7220 {
                                    local_196 = 0f;
                                } else {
                                    let _e7223 = coat_mask;
                                    local_196 = clamp((0.52f * _e7223), 0f, 0.58f);
                                }
                                let _e7229 = local_196;
                                out_a = _e7229;
                            }
                        } else {
                            let _e7230 = klass;
                            let _e7232 = submat;
                            if ((_e7230 == kChrome) && (_e7232 != 24u)) {
                                {
                                    out_a = 0.95f;
                                }
                            } else {
                                let _e7237 = klass;
                                let _e7239 = submat;
                                if ((_e7237 == kOpaque) && (_e7239 == 26u)) {
                                    {
                                        out_a = 0.7f;
                                    }
                                } else {
                                    let _e7244 = klass;
                                    if (_e7244 == kRim) {
                                        {
                                            let _e7246 = submat;
                                            if (_e7246 == 1u) {
                                                local_198 = 0.85f;
                                            } else {
                                                let _e7250 = submat;
                                                let _e7253 = submat;
                                                if ((_e7250 == 2u) || (_e7253 == 14u)) {
                                                    local_197 = 0f;
                                                } else {
                                                    local_197 = 0.45f;
                                                }
                                                let _e7260 = local_197;
                                                local_198 = _e7260;
                                            }
                                            let _e7262 = local_198;
                                            out_a = _e7262;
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
            let _e7264 = colour_2;
            let _e7265 = out_rgb(_e7264);
            encoded_rgb = _e7265;
            let _e7267 = post_premul;
            if _e7267 {
                let _e7268 = encoded_rgb;
                let _e7269 = out_a;
                encoded_rgb = (_e7268 * _e7269);
            }
            let _e7271 = encoded_rgb;
            let _e7272 = out_a;
            out_color = vec4<f32>(_e7271.x, _e7271.y, _e7271.z, _e7272);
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
    let _e338 = out_color;
    return FragmentOutput(_e338);
}
